/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 10-exception-path.c - what replaced KNI (removed in DPDK 23.11):
 * exchange packets with the Linux network stack through a virtual device.
 *
 *   NIC (port 0) --rx--> classify --+--> fast path: handled here (UDP 4789 counted, then dropped)
 *                                   +--> slow path: everything else to the kernel via port 1
 *   kernel --> port 1 --rx--> NIC (port 0) tx
 *
 * Port 1 is a virtual device, chosen on the command line:
 *   --vdev=net_tap0,iface=dpdk0                    TAP PMD (simple, ~1-2 Mpps)
 *   --vdev=virtio_user0,path=/dev/vhost-net,queues=1,queue_size=1024,iface=dpdk0
 *                                                  virtio-user + vhost-net (faster,
 *                                                  the documented KNI replacement)
 * The kernel then sees an interface "dpdk0": give it the address of the
 * NIC and ARP, ICMP, SSH, BGP... work through the kernel, while the bulk
 * traffic stays on the DPDK fast path.
 *
 *   sudo ./10-exception-path -l 1 -a 0000:01:00.0 --vdev=net_tap0,iface=dpdk0
 *   sudo ip addr add 192.0.2.10/24 dev dpdk0 && sudo ip link set dpdk0 up
 *   tcpdump -ni dpdk0      (the kernel only sees the slow-path packets)
 */
#include "common.h"

#include <rte_ip.h>
#include <rte_udp.h>

#define PHY_PORT 0
#define EXC_PORT 1
#define FAST_UDP_PORT 4789          /* e.g. VXLAN: handled by the data plane */

static uint64_t fast, slow, from_kernel;

/* Fast path = IPv4/UDP to FAST_UDP_PORT; everything else is "exception". */
static inline bool
is_fast_path(struct rte_mbuf *m)
{
	struct rte_ether_hdr *eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr *);
	if (eth->ether_type != RTE_BE16(RTE_ETHER_TYPE_IPV4))
		return false;              /* ARP, IPv6, LLDP... -> kernel */
	struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr *)(eth + 1);
	if (ip->next_proto_id != IPPROTO_UDP)
		return false;
	struct rte_udp_hdr *udp = (struct rte_udp_hdr *)((uint8_t *)ip + rte_ipv4_hdr_len(ip));
	return udp->dst_port == RTE_BE16(FAST_UDP_PORT);
}

int
main(int argc, char **argv)
{
	if (rte_eal_init(argc, argv) < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	install_signal_handlers();
	if (rte_eth_dev_count_avail() != 2)
		rte_exit(EXIT_FAILURE, "need exactly 2 ports: the NIC and a "
			 "--vdev=net_tap0 or virtio_user0\n");

	struct rte_mempool *pool = rte_pktmbuf_pool_create("MBUF_POOL", NUM_MBUFS * 2,
			MBUF_CACHE, 0, RTE_MBUF_DEFAULT_BUF_SIZE, port_socket(PHY_PORT));
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "mbuf pool\n");
	for (uint16_t p = 0; p < 2; p++) {
		if (port_init(p, pool, 1) != 0)
			rte_exit(EXIT_FAILURE, "port %u init failed\n", p);
		print_port(p);
	}

	uint64_t last = rte_rdtsc(), hz = rte_get_tsc_hz();
	while (!force_quit) {
		struct rte_mbuf *pkts[BURST_SIZE], *to_kernel[BURST_SIZE];
		uint16_t n, nk = 0;

		/* NIC -> classify */
		n = rte_eth_rx_burst(PHY_PORT, 0, pkts, BURST_SIZE);
		for (uint16_t i = 0; i < n; i++) {
			if (is_fast_path(pkts[i])) {
				fast++;
				rte_pktmbuf_free(pkts[i]);  /* real app: decap, forward... */
			} else {
				to_kernel[nk++] = pkts[i];
			}
		}
		if (nk)
			slow += tx_burst_or_free(EXC_PORT, 0, to_kernel, nk);

		/* kernel -> NIC (ARP replies, ICMP, TCP of local daemons...) */
		n = rte_eth_rx_burst(EXC_PORT, 0, pkts, BURST_SIZE);
		if (n)
			from_kernel += tx_burst_or_free(PHY_PORT, 0, pkts, n);

		if (rte_rdtsc() - last > hz) {
			last = rte_rdtsc();
			printf("fast path %" PRIu64 "  to kernel %" PRIu64
			       "  from kernel %" PRIu64 "\n", fast, slow, from_kernel);
		}
	}

	port_close_all();
	rte_eal_cleanup();
	return 0;
}
