// SPDX-License-Identifier: BSD-3-Clause
//
// fwd.cpp - C++23 version of the two-port forwarder, with per-EtherType and
// per-IP-protocol counters computed on the fly.
//
//   sudo ./fwd -l 1 -a 0000:01:00.0 -a 0000:01:00.1
//   sudo ./fwd -l 1 --no-huge --no-pci --vdev=net_null0
//              --vdev=net_pcap0,rx_pcap=t.pcap,infinite_rx=1     (one line)
//
// Shows: RAII (every object below is released in reverse order, also on
// error paths), std::expected error handling, std::span over packet bytes,
// std::print (C++23) for output.
#include "dpdk.hpp"

#include <atomic>
#include <csignal>
#include <map>
#include <print>

#include <rte_cycles.h>
#include <rte_ether.h>
#include <rte_ip.h>

namespace {

std::atomic<bool> quit{false};

struct Counters {
    std::map<uint16_t, uint64_t> ether_types;   // printed at exit only
    std::array<uint64_t, 256> ip_protos{};
    uint64_t forwarded = 0;
};

void classify(rte_mbuf* m, Counters& c) {
    auto* eth = dpdk::header<rte_ether_hdr>(m);
    if (eth == nullptr) return;
    uint16_t type = rte_be_to_cpu_16(eth->ether_type);
    ++c.ether_types[type];
    if (type == RTE_ETHER_TYPE_IPV4)
        if (auto* ip = dpdk::header<rte_ipv4_hdr>(m, sizeof(rte_ether_hdr)))
            ++c.ip_protos[ip->next_proto_id];
}

void mac_swap(rte_mbuf* m) {
    if (auto* eth = dpdk::header<rte_ether_hdr>(m))
        std::swap(eth->src_addr, eth->dst_addr);
}

int run(int argc, char** argv) {
    auto eal = dpdk::Eal::init(argc, argv);
    if (!eal) { std::println(stderr, "{}", eal.error().message()); return 1; }

    std::signal(SIGINT, [](int) { quit = true; });
    std::signal(SIGTERM, [](int) { quit = true; });

    uint16_t nb = rte_eth_dev_count_avail();
    if (nb != 2) { std::println(stderr, "need exactly 2 ports, got {}", nb); return 1; }

    auto pool = dpdk::PktPool::create("pool", 16383, static_cast<int>(rte_socket_id()));
    if (!pool) { std::println(stderr, "{}", pool.error().message()); return 1; }

    std::vector<dpdk::Port> ports;
    for (uint16_t id = 0; id < nb; ++id) {
        auto p = dpdk::Port::open(id, *pool);
        if (!p) { std::println(stderr, "{}", p.error().message()); return 1; }
        std::println("port {}: {} driver {}", id, p->mac(), p->driver());
        ports.push_back(std::move(*p));
    }

    Counters c;
    dpdk::Burst<32> burst;
    const uint64_t hz = rte_get_tsc_hz();
    uint64_t last = rte_rdtsc(), last_fwd = 0;

    while (!quit) {
        for (std::size_t i = 0; i < ports.size(); ++i) {
            if (ports[i].rx(burst) == 0) continue;
            for (rte_mbuf* m : burst.packets()) {
                classify(m, c);
                mac_swap(m);
            }
            c.forwarded += ports[i ^ 1].tx(burst);
        }
        if (uint64_t now = rte_rdtsc(); now - last >= hz) {
            std::println("{:.3f} Mpps forwarded, mbufs in use {}",
                         (c.forwarded - last_fwd) / 1e6, pool->in_use());
            last = now;
            last_fwd = c.forwarded;
        }
    }

    std::println("EtherTypes seen:");
    for (auto [type, n] : c.ether_types)
        std::println("  0x{:04x}  {}", type, n);
    for (int proto : {1, 6, 17})
        std::println("  IPv4 proto {:>3}  {}", proto, c.ip_protos[proto]);
    for (auto& p : ports)
        if (auto st = p.stats())
            std::println("port {}: rx {} tx {} missed {}", p.id(), st->rx, st->tx, st->missed);
    return 0;   // ports, pool, then EAL are released here, in that order
}

}  // namespace

int main(int argc, char** argv) { return run(argc, argv); }
