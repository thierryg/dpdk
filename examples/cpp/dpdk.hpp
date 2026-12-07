// SPDX-License-Identifier: BSD-3-Clause
//
// dpdk.hpp - a thin, header-only C++23 layer over the DPDK C API.
//
// DPDK headers are C++-compatible (extern "C" guards, checked by the DPDK
// CI), so C++ calls the static inline fast-path functions directly: no
// shim, no overhead. This header only adds what C++ is good at:
//   - RAII: the EAL, mempools, rings and ports are released in reverse order
//     of creation, also when an exception or an early return happens;
//   - std::expected<T, Error> instead of "negative errno + rte_errno";
//   - std::span views over bursts and packet bytes (bounds-checked in
//     debug builds, zero-cost in release builds);
//   - a typed Ring<T> on top of rte_ring (void * in C).
// Nothing here allocates on the fast path.
#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <rte_eal.h>
#include <rte_errno.h>
#include <rte_ethdev.h>
#include <rte_lcore.h>
#include <rte_mbuf.h>
#include <rte_ring.h>

namespace dpdk {

// ---------------------------------------------------------------- errors
struct Error {
    int code;              // positive errno value
    std::string what;
    std::string message() const { return std::format("{}: {}", what, rte_strerror(code)); }
};

template <typename T>
using Result = std::expected<T, Error>;

inline std::unexpected<Error> fail(int code, std::string what) {
    return std::unexpected(Error{code < 0 ? -code : code, std::move(what)});
}

// ---------------------------------------------------------------- EAL
// Owns the EAL: rte_eal_cleanup() runs in the destructor. Keep it the first
// object created and the last destroyed (declare it first in main()).
class Eal {
public:
    // Takes argv as given to main(); returns the arguments after "--".
    static Result<std::pair<Eal, std::vector<std::string_view>>> init(int argc, char** argv) {
        int n = rte_eal_init(argc, argv);
        if (n < 0)
            return fail(rte_errno, "rte_eal_init");
        std::vector<std::string_view> rest;
        for (int i = n + 1; i < argc; ++i)   // argv[n] is the program name again
            rest.emplace_back(argv[i]);
        return std::pair{Eal{}, std::move(rest)};
    }
    Eal(Eal&& o) noexcept : owner_{std::exchange(o.owner_, false)} {}
    Eal(const Eal&) = delete;
    Eal& operator=(const Eal&) = delete;
    ~Eal() { if (owner_) rte_eal_cleanup(); }

private:
    Eal() = default;
    bool owner_ = true;
};

// ---------------------------------------------------------------- mempool
class PktPool {
public:
    static Result<PktPool> create(const char* name, unsigned n, int socket,
                                  unsigned cache = 256,
                                  uint16_t room = RTE_MBUF_DEFAULT_BUF_SIZE) {
        rte_mempool* mp = rte_pktmbuf_pool_create(name, n, cache, 0, room, socket);
        if (mp == nullptr)
            return fail(rte_errno, std::format("mempool {}", name));
        return PktPool{mp};
    }
    PktPool(PktPool&& o) noexcept : mp_{std::exchange(o.mp_, nullptr)} {}
    PktPool(const PktPool&) = delete;
    ~PktPool() { rte_mempool_free(mp_); }   // NULL is accepted
    rte_mempool* get() const { return mp_; }
    unsigned in_use() const { return rte_mempool_in_use_count(mp_); }

private:
    explicit PktPool(rte_mempool* mp) : mp_{mp} {}
    rte_mempool* mp_;
};

// ---------------------------------------------------------------- packets
// Byte view of the first segment of an mbuf.
inline std::span<std::byte> bytes(rte_mbuf* m) {
    return {rte_pktmbuf_mtod(m, std::byte*), rte_pktmbuf_data_len(m)};
}

// Typed header access at an offset, if the segment is long enough.
template <typename Hdr>
Hdr* header(rte_mbuf* m, std::size_t offset = 0) {
    if (offset + sizeof(Hdr) > rte_pktmbuf_data_len(m))
        return nullptr;
    return rte_pktmbuf_mtod_offset(m, Hdr*, offset);
}

// A burst: fixed-size array of mbuf pointers + count. Frees what is left
// in it when destroyed, so a packet can never leak on an early return.
template <std::size_t N = 32>
class Burst {
public:
    Burst() = default;
    Burst(const Burst&) = delete;
    ~Burst() { clear(); }
    std::span<rte_mbuf*> packets() { return {pkts_.data(), n_}; }
    std::size_t size() const { return n_; }
    bool empty() const { return n_ == 0; }
    void clear() { if (n_) rte_pktmbuf_free_bulk(pkts_.data(), n_); n_ = 0; }
    // Give up ownership (e.g. the packets were handed to a ring): the
    // returned view stays valid until the next rx() into this burst.
    std::span<rte_mbuf*> release() { auto s = packets(); n_ = 0; return s; }

    // Remove packets for which keep(m) is false (they are freed).
    template <typename Pred>
    void filter(Pred keep) {
        std::size_t k = 0;
        for (std::size_t i = 0; i < n_; ++i) {
            if (keep(pkts_[i])) pkts_[k++] = pkts_[i];
            else rte_pktmbuf_free(pkts_[i]);
        }
        n_ = k;
    }

private:
    friend class Port;
    std::array<rte_mbuf*, N> pkts_{};
    std::size_t n_ = 0;
};

// ---------------------------------------------------------------- ports
struct PortStats { uint64_t rx, tx, missed, nombuf; };

// A started port; stops and closes it in the destructor.
class Port {
public:
    static Result<Port> open(uint16_t id, const PktPool& pool, uint16_t queues = 1,
                             uint16_t nb_desc = 1024) {
        if (!rte_eth_dev_is_valid_port(id))
            return fail(ENODEV, std::format("port {}", id));
        rte_eth_dev_info info{};
        if (int r = rte_eth_dev_info_get(id, &info); r != 0)
            return fail(r, "rte_eth_dev_info_get");
        rte_eth_conf conf{};
        if (queues > 1) {
            conf.rxmode.mq_mode = RTE_ETH_MQ_RX_RSS;
            conf.rx_adv_conf.rss_conf.rss_hf =
                (RTE_ETH_RSS_IP | RTE_ETH_RSS_TCP | RTE_ETH_RSS_UDP) & info.flow_type_rss_offloads;
        }
        if (info.tx_offload_capa & RTE_ETH_TX_OFFLOAD_MBUF_FAST_FREE)
            conf.txmode.offloads |= RTE_ETH_TX_OFFLOAD_MBUF_FAST_FREE;
        if (int r = rte_eth_dev_configure(id, queues, queues, &conf); r != 0)
            return fail(r, "rte_eth_dev_configure");
        uint16_t nrx = nb_desc, ntx = nb_desc;
        if (int r = rte_eth_dev_adjust_nb_rx_tx_desc(id, &nrx, &ntx); r != 0)
            return fail(r, "adjust_nb_rx_tx_desc");
        int socket = rte_eth_dev_socket_id(id);
        if (socket < 0) socket = static_cast<int>(rte_socket_id());
        rte_eth_txconf txc = info.default_txconf;
        txc.offloads = conf.txmode.offloads;
        for (uint16_t q = 0; q < queues; ++q) {
            if (int r = rte_eth_rx_queue_setup(id, q, nrx, socket, nullptr, pool.get()); r < 0)
                return fail(r, std::format("rx queue {}", q));
            if (int r = rte_eth_tx_queue_setup(id, q, ntx, socket, &txc); r < 0)
                return fail(r, std::format("tx queue {}", q));
        }
        if (int r = rte_eth_dev_start(id); r < 0)
            return fail(r, "rte_eth_dev_start");
        (void)rte_eth_promiscuous_enable(id);
        return Port{id, std::string(info.driver_name)};
    }

    Port(Port&& o) noexcept : id_{o.id_}, driver_{std::move(o.driver_)}, open_{std::exchange(o.open_, false)} {}
    Port(const Port&) = delete;
    ~Port() {
        if (open_) {
            (void)rte_eth_dev_stop(id_);
            (void)rte_eth_dev_close(id_);
        }
    }

    uint16_t id() const { return id_; }
    std::string_view driver() const { return driver_; }

    // Fill b (must be empty) from queue q; returns the number received.
    template <std::size_t N>
    std::size_t rx(Burst<N>& b, uint16_t q = 0) {
        b.n_ = rte_eth_rx_burst(id_, q, b.pkts_.data(), N);
        return b.n_;
    }
    // Send everything in b; unsent packets are freed; b is empty afterwards.
    template <std::size_t N>
    std::size_t tx(Burst<N>& b, uint16_t q = 0) {
        auto sent = rte_eth_tx_burst(id_, q, b.pkts_.data(), static_cast<uint16_t>(b.n_));
        if (sent < b.n_)
            rte_pktmbuf_free_bulk(&b.pkts_[sent], b.n_ - sent);
        b.n_ = 0;
        return sent;
    }

    Result<PortStats> stats() const {
        rte_eth_stats st{};
        if (int r = rte_eth_stats_get(id_, &st); r != 0)
            return fail(r, "rte_eth_stats_get");
        return PortStats{st.ipackets, st.opackets, st.imissed, st.rx_nombuf};
    }

    std::string mac() const {
        rte_ether_addr a{};
        (void)rte_eth_macaddr_get(id_, &a);
        auto& b = a.addr_bytes;
        return std::format("{:02x}:{:02x}:{:02x}:{:02x}:{:02x}:{:02x}", b[0], b[1], b[2], b[3], b[4], b[5]);
    }

private:
    Port(uint16_t id, std::string driver) : id_{id}, driver_{std::move(driver)} {}
    uint16_t id_;
    std::string driver_;
    bool open_ = true;
};

// ---------------------------------------------------------------- ring
// Typed lock-free ring of T* (rte_ring stores void *).
template <typename T>
class Ring {
public:
    enum class Sync { MultiMulti = 0, SingleSingle = RING_F_SP_ENQ | RING_F_SC_DEQ,
                      SingleProdMultiCons = RING_F_SP_ENQ, MultiProdSingleCons = RING_F_SC_DEQ };

    static Result<Ring> create(const char* name, unsigned count, Sync sync = Sync::SingleSingle) {
        rte_ring* r = rte_ring_create(name, count, static_cast<int>(rte_socket_id()),
                                      static_cast<unsigned>(sync));
        if (r == nullptr)
            return fail(rte_errno, std::format("ring {}", name));
        return Ring{r};
    }
    Ring(Ring&& o) noexcept : r_{std::exchange(o.r_, nullptr)} {}
    Ring(const Ring&) = delete;
    ~Ring() { rte_ring_free(r_); }

    // Burst operations use the sync mode chosen at creation.
    unsigned push(std::span<T*> objs) {
        return rte_ring_enqueue_burst(r_, reinterpret_cast<void* const*>(objs.data()),
                                      static_cast<unsigned>(objs.size()), nullptr);
    }
    unsigned pop(std::span<T*> out) {
        return rte_ring_dequeue_burst(r_, reinterpret_cast<void**>(out.data()),
                                      static_cast<unsigned>(out.size()), nullptr);
    }
    unsigned count() const { return rte_ring_count(r_); }

private:
    explicit Ring(rte_ring* r) : r_{r} {}
    rte_ring* r_;
};

// ---------------------------------------------------------------- lcores
// Launch f(arg...) on a worker lcore. f must outlive the run: pass a
// pointer to a callable that lives in main().
template <typename F>
int launch(unsigned lcore, F* f) {
    return rte_eal_remote_launch([](void* p) -> int { return (*static_cast<F*>(p))(); }, f, lcore);
}

inline std::vector<unsigned> worker_lcores() {
    std::vector<unsigned> v;
    unsigned l;
    RTE_LCORE_FOREACH_WORKER(l) v.push_back(l);
    return v;
}

}  // namespace dpdk
