/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 08-lpm-router.c - IPv4 forwarding with a longest-prefix-match table
 * ("Application 2 - Router" of the slides, the data plane of l3fwd).
 *
 * - Routes live in an rte_lpm (DIR-24-8: one memory access for prefixes up
 *   to /24, two for longer ones).
 * - The next hop is an index into a small table that holds the output port
 *   and the destination MAC (what ARP/ND would have resolved).
 * - The burst is looked up with rte_lpm_lookup_bulk(), TTL is decremented,
 *   the checksum recomputed, the MAC addresses rewritten, and packets are
 *   grouped per output port before rte_eth_tx_burst().
 * - Unroutable packets (with DEFAULT_NH = -1), TTL <= 1 and non-IPv4 frames are dropped and
 *   counted (a real router would punt them to the kernel, see 10-exception-path).
 *
 * Routes are hard-coded below; a control plane (FRR, BIRD...) would feed
 * them from the kernel routing table through Netlink.
 *
 *   sudo ./08-lpm-router -l 1 -a 0000:01:00.0 -a 0000:01:00.1
 */
#include "common.h"

#include <rte_ip.h>
#include <rte_lpm.h>

#define MAX_PORTS 16

struct next_hop {
	uint16_t port;
	struct rte_ether_addr mac;     /* MAC of the neighbor */
};

static struct next_hop next_hops[] = {
	{0, {{0x02, 0, 0, 0, 0, 0x01}}},   /* 0: via port 0 */
	{1, {{0x02, 0, 0, 0, 0, 0x02}}},   /* 1: via port 1 */
	{1, {{0x02, 0, 0, 0, 0, 0x03}}},   /* 2: other gateway on port 1 */
};

static const struct {
	uint8_t a, b, c, d, depth;
	uint32_t nh;
} routes[] = {
	{198, 18, 0, 0, 15, 0},        /* 198.18.0.0/15 -> nh 0 */
	{10, 0, 0, 0, 8, 1},           /* 10.0.0.0/8    -> nh 1 */
	{10, 1, 2, 0, 24, 2},          /* 10.1.2.0/24   -> nh 2 (more specific) */
};
/* rte_lpm accepts depths 1..32 only: the default route (0.0.0.0/0) is
 * applied on a lookup miss. Set to -1 to drop unroutable packets. */
#define DEFAULT_NH 1

static struct rte_ether_addr port_mac[MAX_PORTS];
static uint64_t dropped;

static void
route_burst(struct rte_lpm *lpm, struct rte_mbuf **pkts, uint16_t n)
{
	uint32_t dst[BURST_SIZE], hop[BURST_SIZE];
	struct rte_mbuf *out[MAX_PORTS][BURST_SIZE];
	uint16_t nb_out[MAX_PORTS] = {0};

	/* 1. Collect the destination addresses (host order for rte_lpm). */
	for (uint16_t i = 0; i < n; i++) {
		struct rte_ether_hdr *eth = rte_pktmbuf_mtod(pkts[i], struct rte_ether_hdr *);
		struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr *)(eth + 1);

		dst[i] = (eth->ether_type == RTE_BE16(RTE_ETHER_TYPE_IPV4))
			 ? rte_be_to_cpu_32(ip->dst_addr) : 0;
	}
	/* 2. One bulk lookup; misses are flagged without the VALID bit. */
	rte_lpm_lookup_bulk(lpm, dst, hop, n);

	/* 3. Rewrite and sort per output port. */
	for (uint16_t i = 0; i < n; i++) {
		struct rte_mbuf *m = pkts[i];
		struct rte_ether_hdr *eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr *);
		struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr *)(eth + 1);

		int nh_idx = (hop[i] & RTE_LPM_LOOKUP_SUCCESS) ? (int)(hop[i] & 0x00ffffff)
							       : DEFAULT_NH;
		if (dst[i] == 0 || nh_idx < 0 || ip->time_to_live <= 1) {
			dropped++;
			rte_pktmbuf_free(m);
			continue;
		}
		const struct next_hop *nh = &next_hops[nh_idx];
		ip->time_to_live--;
		ip->hdr_checksum = 0;
		ip->hdr_checksum = rte_ipv4_cksum(ip);
		rte_ether_addr_copy(&nh->mac, &eth->dst_addr);
		rte_ether_addr_copy(&port_mac[nh->port], &eth->src_addr);
		out[nh->port][nb_out[nh->port]++] = m;
	}
	for (uint16_t p = 0; p < MAX_PORTS; p++)
		if (nb_out[p])
			tx_burst_or_free(p, 0, out[p], nb_out[p]);
}

int
main(int argc, char **argv)
{
	uint16_t port;

	if (rte_eal_init(argc, argv) < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	install_signal_handlers();
	uint16_t nb_ports = rte_eth_dev_count_avail();
	if (nb_ports < 2 || nb_ports > MAX_PORTS)
		rte_exit(EXIT_FAILURE, "need 2..%d ports\n", MAX_PORTS);

	struct rte_lpm_config cfg = {
		.max_rules = 1024,
		.number_tbl8s = 256,       /* one tbl8 group per prefix longer than /24 */
	};
	struct rte_lpm *lpm = rte_lpm_create("routes", (int)rte_socket_id(), &cfg);
	if (lpm == NULL)
		rte_exit(EXIT_FAILURE, "rte_lpm_create: %s\n", rte_strerror(rte_errno));
	for (unsigned int r = 0; r < RTE_DIM(routes); r++) {
		uint32_t ip = RTE_IPV4(routes[r].a, routes[r].b, routes[r].c, routes[r].d);
		if (rte_lpm_add(lpm, ip, routes[r].depth, routes[r].nh) < 0)
			rte_exit(EXIT_FAILURE, "cannot add route %u\n", r);
		printf("route %u.%u.%u.%u/%u -> port %u\n", routes[r].a, routes[r].b,
		       routes[r].c, routes[r].d, routes[r].depth,
		       next_hops[routes[r].nh].port);
	}
	if (DEFAULT_NH >= 0)
		printf("route 0.0.0.0/0 -> port %u (on lookup miss)\n",
		       next_hops[DEFAULT_NH].port);

	struct rte_mempool *pool = rte_pktmbuf_pool_create("MBUF_POOL", NUM_MBUFS * nb_ports,
			MBUF_CACHE, 0, RTE_MBUF_DEFAULT_BUF_SIZE, rte_socket_id());
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "mbuf pool\n");
	RTE_ETH_FOREACH_DEV(port) {
		if (port_init(port, pool, 1) != 0 ||
		    rte_eth_macaddr_get(port, &port_mac[port]) != 0)
			rte_exit(EXIT_FAILURE, "port %u init failed\n", port);
		print_port(port);
	}

	/* A quick self-test of the table before forwarding. */
	uint32_t nh;
	if (rte_lpm_lookup(lpm, RTE_IPV4(10, 1, 2, 3), &nh) == 0)
		printf("lookup 10.1.2.3 -> next hop %u (expected 2)\n", nh);

	while (!force_quit) {
		RTE_ETH_FOREACH_DEV(port) {
			struct rte_mbuf *pkts[BURST_SIZE];
			uint16_t n = rte_eth_rx_burst(port, 0, pkts, BURST_SIZE);
			if (n)
				route_burst(lpm, pkts, n);
		}
	}

	printf("dropped (no route / ttl / not ipv4): %" PRIu64 "\n", dropped);
	port_close_all();
	rte_lpm_free(lpm);
	rte_eal_cleanup();
	return 0;
}
