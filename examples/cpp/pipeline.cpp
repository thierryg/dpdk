// SPDX-License-Identifier: BSD-3-Clause
//
// pipeline.cpp - C++23 pipeline: RX lcore -> typed ring -> worker lcore(s).
//
//   [main lcore: RX] --Ring<rte_mbuf> (SP/MC)--> [workers: count UDP ports] -> free
//
// Each worker keeps a private histogram (no sharing on the fast path); the
// histograms are merged once at exit. Lambdas run on lcores through
// dpdk::launch().
//
//   sudo ./pipeline -l 0-2 -a 0000:01:00.0
//   sudo ./pipeline -l 0-2 --no-huge --no-pci --vdev=net_pcap0,rx_pcap=t.pcap,infinite_rx=1
#include "dpdk.hpp"

#include <algorithm>
#include <atomic>
#include <csignal>
#include <functional>
#include <print>
#include <ranges>
#include <unordered_map>

#include <rte_ether.h>
#include <rte_ip.h>
#include <rte_udp.h>

namespace {
std::atomic<bool> quit{false};

struct alignas(RTE_CACHE_LINE_SIZE) WorkerState {
    std::unordered_map<uint16_t, uint64_t> udp_dst_ports;
    uint64_t packets = 0;
};

uint16_t udp_dst_port(rte_mbuf* m) {
    auto* eth = dpdk::header<rte_ether_hdr>(m);
    if (!eth || eth->ether_type != rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4)) return 0;
    auto* ip = dpdk::header<rte_ipv4_hdr>(m, sizeof(rte_ether_hdr));
    if (!ip || ip->next_proto_id != IPPROTO_UDP) return 0;
    auto* udp = dpdk::header<rte_udp_hdr>(m, sizeof(rte_ether_hdr) + rte_ipv4_hdr_len(ip));
    return udp ? rte_be_to_cpu_16(udp->dst_port) : 0;
}
}  // namespace

int main(int argc, char** argv) {
    auto eal = dpdk::Eal::init(argc, argv);
    if (!eal) { std::println(stderr, "{}", eal.error().message()); return 1; }
    std::signal(SIGINT, [](int) { quit = true; });

    auto workers = dpdk::worker_lcores();
    if (workers.empty()) { std::println(stderr, "need >= 2 lcores"); return 1; }

    auto pool = dpdk::PktPool::create("pool", 16383, static_cast<int>(rte_socket_id()));
    auto ring = dpdk::Ring<rte_mbuf>::create("rx_to_w", 4096,
                                             dpdk::Ring<rte_mbuf>::Sync::SingleProdMultiCons);
    if (!pool || !ring) { std::println(stderr, "pool/ring creation failed"); return 1; }
    auto port = dpdk::Port::open(0, *pool);
    if (!port) { std::println(stderr, "{}", port.error().message()); return 1; }

    std::vector<WorkerState> state(workers.size());
    std::vector<std::function<int()>> jobs;
    jobs.reserve(workers.size());          // no reallocation: launch() keeps pointers
    for (std::size_t w = 0; w < workers.size(); ++w) {
        jobs.emplace_back([&r = *ring, &st = state[w]] {
            std::array<rte_mbuf*, 32> pkts{};
            while (!quit) {
                unsigned n = r.pop(pkts);
                for (rte_mbuf* m : std::span(pkts).first(n)) {
                    ++st.udp_dst_ports[udp_dst_port(m)];   // 0 = not UDP
                    ++st.packets;
                }
                if (n) rte_pktmbuf_free_bulk(pkts.data(), n);
            }
            return 0;
        });
        dpdk::launch(workers[w], &jobs[w]);
    }

    // RX stage on the main lcore.
    dpdk::Burst<32> burst;
    uint64_t ring_full = 0;
    while (!quit) {
        if (port->rx(burst) == 0) continue;
        auto pkts = burst.release();           // the ring takes ownership
        unsigned q = ring->push(pkts);
        if (q < pkts.size()) {                 // ring full: free the rest
            ring_full += pkts.size() - q;
            rte_pktmbuf_free_bulk(&pkts[q], pkts.size() - q);
        }
    }
    rte_eal_mp_wait_lcore();

    std::unordered_map<uint16_t, uint64_t> total;
    for (auto& st : state)
        for (auto [p, n] : st.udp_dst_ports) total[p] += n;
    std::vector<std::pair<uint16_t, uint64_t>> top(total.begin(), total.end());
    std::ranges::sort(top, std::greater{}, &std::pair<uint16_t, uint64_t>::second);
    std::println("ring full drops: {}", ring_full);
    for (std::size_t w = 0; w < workers.size(); ++w)
        std::println("worker lcore {}: {} packets", workers[w], state[w].packets);
    std::println("top UDP destination ports (0 = not UDP):");
    for (auto [p, n] : top | std::views::take(5))
        std::println("  {:>5}  {}", p, n);
    return 0;
}
