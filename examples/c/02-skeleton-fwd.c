/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 02-skeleton-fwd.c - the minimal RX -> TX program of the 2025 slides,
 * completed: ports are forwarded in pairs (0 <-> 1, 2 <-> 3, ...), one
 * queue per port, on the main lcore only (run-to-completion).
 *
 * Differences with the slide version:
 *   - every return code is checked;
 *   - packets are sent as a burst (one tx_burst per rx_burst, not per packet);
 *   - mbufs the TX ring could not take are freed (no mempool leak);
 *   - the mempool is created on the NUMA node of the ports;
 *   - Ctrl-C stops the loop and the ports are closed cleanly.
 *
 * Run:
 *   sudo ./02-skeleton-fwd -l 1 -a 0000:01:00.0 -a 0000:01:00.1
 *   sudo ./02-skeleton-fwd -l 1 --no-huge --no-pci --vdev=net_null0 --vdev=net_null1
 */
#include "common.h"

static void
forward_loop(void)
{
	uint16_t nb_ports = rte_eth_dev_count_avail();
	uint64_t total = 0, last_tsc = rte_rdtsc(), hz = rte_get_tsc_hz();

	printf("forwarding on lcore %u, Ctrl-C to stop\n", rte_lcore_id());
	while (!force_quit) {
		for (uint16_t port = 0; port < nb_ports; port++) {
			struct rte_mbuf *pkts[BURST_SIZE];
			uint16_t nb_rx = rte_eth_rx_burst(port, 0, pkts, BURST_SIZE);

			if (nb_rx == 0)
				continue;
			/* port ^ 1: 0 -> 1, 1 -> 0, 2 -> 3, ... */
			total += tx_burst_or_free(port ^ 1, 0, pkts, nb_rx);
		}
		uint64_t now = rte_rdtsc();
		if (now - last_tsc > hz) {           /* once per second */
			printf("forwarded %" PRIu64 " packets\n", total);
			last_tsc = now;
		}
	}
}

int
main(int argc, char **argv)
{
	uint16_t port, nb_ports;
	struct rte_mempool *pool;

	if (rte_eal_init(argc, argv) < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	install_signal_handlers();

	nb_ports = rte_eth_dev_count_avail();
	if (nb_ports < 2 || (nb_ports & 1))
		rte_exit(EXIT_FAILURE, "need an even number of ports (got %u)\n", nb_ports);

	/* One pool for all ports, on the node of port 0. */
	pool = rte_pktmbuf_pool_create("MBUF_POOL", NUM_MBUFS * nb_ports, MBUF_CACHE,
				       0, RTE_MBUF_DEFAULT_BUF_SIZE, port_socket(0));
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "cannot create mbuf pool: %s\n",
			 rte_strerror(rte_errno));

	RTE_ETH_FOREACH_DEV(port) {
		int ret = port_init(port, pool, 1);
		if (ret != 0)
			rte_exit(EXIT_FAILURE, "port %u init failed: %s\n", port,
				 rte_strerror(-ret));
		print_port(port);
		if (port_socket(port) != (int)rte_socket_id())
			printf("WARNING: port %u is on another NUMA node than lcore %u\n",
			       port, rte_lcore_id());
	}

	forward_loop();

	port_close_all();
	rte_eal_cleanup();
	return 0;
}
