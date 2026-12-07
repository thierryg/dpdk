/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 03-l2fwd-rss.c - multi-queue, multi-core run-to-completion forwarder.
 *
 *   NIC --RSS--> RX queue q  --> worker lcore q --> MAC swap --> TX queue q
 *
 * Each worker lcore owns queue number q on every port: no locks, no shared
 * state on the fast path ("one core <-> one queue <-> local memory").
 * The main lcore prints per-lcore rates every second and exposes them over
 * the telemetry socket as the command /l2fwd/stats.
 *
 * Application options (after "--"):
 *   -x    dump the extended statistics (xstats) of every port at exit
 *
 * Run (one queue per worker lcore, here 3 workers -> 3 queues):
 *   sudo ./03-l2fwd-rss -l 0-3 -a 0000:01:00.0 -- -x
 *   sudo ./03-l2fwd-rss -l 0-3 --no-huge --no-pci --vdev=net_null0,copy=1
 * Query while running:
 *   sudo dpdk-telemetry.py   then   --> /l2fwd/stats
 */
#include "common.h"

#include <getopt.h>
#include <rte_ether.h>
#include <rte_telemetry.h>

#define MAX_WORKERS 64

/* One counter block per lcore, each on its own cache line(s) so that two
 * workers never write to the same line (no false sharing). */
struct lcore_stats {
	uint64_t rx;
	uint64_t tx;
	uint64_t dropped;
} __rte_cache_aligned;

static struct lcore_stats stats[RTE_MAX_LCORE];
static unsigned int worker_lcores[MAX_WORKERS];
static uint16_t nb_workers;
static bool dump_xstats;

static inline void
mac_swap(struct rte_mbuf *m)
{
	struct rte_ether_hdr *eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr *);
	struct rte_ether_addr tmp;

	rte_ether_addr_copy(&eth->src_addr, &tmp);
	rte_ether_addr_copy(&eth->dst_addr, &eth->src_addr);
	rte_ether_addr_copy(&tmp, &eth->dst_addr);
}

/* Worker: queue index = rank of this lcore among the workers. */
static int
worker_main(void *arg)
{
	uint16_t q = (uint16_t)(uintptr_t)arg;
	unsigned int lcore = rte_lcore_id();
	struct lcore_stats *st = &stats[lcore];
	uint16_t port;

	printf("lcore %u polls queue %u of every port\n", lcore, q);
	while (!force_quit) {
		RTE_ETH_FOREACH_DEV(port) {
			struct rte_mbuf *pkts[BURST_SIZE];
			uint16_t nb_rx = rte_eth_rx_burst(port, q, pkts, BURST_SIZE);

			if (nb_rx == 0)
				continue;
			/* Prefetch the next headers while working on the current one. */
			for (uint16_t i = 0; i < nb_rx; i++) {
				if (i + 1 < nb_rx)
					rte_prefetch0(rte_pktmbuf_mtod(pkts[i + 1], void *));
				mac_swap(pkts[i]);
			}
			uint16_t nb_tx = tx_burst_or_free(port, q, pkts, nb_rx);
			st->rx += nb_rx;
			st->tx += nb_tx;
			st->dropped += nb_rx - nb_tx;
		}
	}
	return 0;
}

/* Telemetry callback: {"lcore_3": {"rx": .., "tx": .., "dropped": ..}, ...} */
static int
telemetry_stats(const char *cmd, const char *params, struct rte_tel_data *d)
{
	(void)cmd;
	(void)params;
	rte_tel_data_start_dict(d);
	for (uint16_t w = 0; w < nb_workers; w++) {
		struct rte_tel_data *c = rte_tel_data_alloc();
		char key[32];

		if (c == NULL)
			return -ENOMEM;
		rte_tel_data_start_dict(c);
		rte_tel_data_add_dict_uint(c, "rx", stats[worker_lcores[w]].rx);
		rte_tel_data_add_dict_uint(c, "tx", stats[worker_lcores[w]].tx);
		rte_tel_data_add_dict_uint(c, "dropped", stats[worker_lcores[w]].dropped);
		snprintf(key, sizeof(key), "lcore_%u", worker_lcores[w]);
		rte_tel_data_add_dict_container(d, key, c, 0);  /* d takes ownership */
	}
	return 0;
}

static void
print_xstats(uint16_t port)
{
	int n = rte_eth_xstats_get_names(port, NULL, 0);
	if (n <= 0)
		return;
	struct rte_eth_xstat_name *names = calloc(n, sizeof(*names));
	struct rte_eth_xstat *values = calloc(n, sizeof(*values));

	if (names && values &&
	    rte_eth_xstats_get_names(port, names, n) == n &&
	    rte_eth_xstats_get(port, values, n) == n) {
		printf("xstats of port %u (non-zero):\n", port);
		for (int i = 0; i < n; i++)
			if (values[i].value)
				printf("  %-40s %" PRIu64 "\n",
				       names[values[i].id].name, values[i].value);
	}
	free(names);
	free(values);
}

static void
parse_args(int argc, char **argv)
{
	int opt;

	while ((opt = getopt(argc, argv, "x")) != -1) {
		switch (opt) {
		case 'x': dump_xstats = true; break;
		default:
			rte_exit(EXIT_FAILURE, "usage: %s [EAL options] -- [-x]\n", argv[0]);
		}
	}
}

int
main(int argc, char **argv)
{
	unsigned int lcore;
	uint16_t port;
	struct rte_mempool *pool;

	int ret = rte_eal_init(argc, argv);
	if (ret < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	parse_args(argc - ret, argv + ret);   /* what follows "--" */
	install_signal_handlers();

	RTE_LCORE_FOREACH_WORKER(lcore) {
		if (nb_workers == MAX_WORKERS)
			break;
		worker_lcores[nb_workers++] = lcore;
	}
	if (nb_workers == 0)
		rte_exit(EXIT_FAILURE, "need at least one worker lcore (e.g. -l 0-1)\n");
	if (rte_eth_dev_count_avail() == 0)
		rte_exit(EXIT_FAILURE, "no ethdev port\n");

	/* Enough mbufs for every RX ring + TX ring + per-lcore caches + bursts. */
	unsigned int nb_mbufs = RTE_MAX(rte_eth_dev_count_avail() * nb_workers *
			(RX_RING_SIZE + TX_RING_SIZE + BURST_SIZE) +
			rte_lcore_count() * MBUF_CACHE, 8192u);
	pool = rte_pktmbuf_pool_create("MBUF_POOL", nb_mbufs, MBUF_CACHE, 0,
				       RTE_MBUF_DEFAULT_BUF_SIZE, rte_socket_id());
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "mbuf pool: %s\n", rte_strerror(rte_errno));

	RTE_ETH_FOREACH_DEV(port) {
		ret = port_init(port, pool, nb_workers);
		if (ret != 0)
			rte_exit(EXIT_FAILURE, "port %u: cannot set up %u queues: %s\n",
				 port, nb_workers, rte_strerror(-ret));
		print_port(port);
	}

	rte_telemetry_register_cmd("/l2fwd/stats", telemetry_stats,
				   "Per-lcore rx/tx/dropped counters of 03-l2fwd-rss");

	for (uint16_t w = 0; w < nb_workers; w++)
		rte_eal_remote_launch(worker_main, (void *)(uintptr_t)w, worker_lcores[w]);

	/* Main lcore: once-per-second report. */
	uint64_t prev[RTE_MAX_LCORE] = {0};
	while (!force_quit) {
		rte_delay_ms(1000);
		uint64_t sum = 0;
		for (uint16_t w = 0; w < nb_workers; w++) {
			unsigned int l = worker_lcores[w];
			uint64_t rx = stats[l].rx;   /* single 64-bit load, no lock */
			printf("lcore %2u: %10.3f Mpps  ", l, (rx - prev[l]) / 1e6);
			sum += rx - prev[l];
			prev[l] = rx;
		}
		printf("| total %.3f Mpps\n", sum / 1e6);
	}

	rte_eal_mp_wait_lcore();
	if (dump_xstats)
		RTE_ETH_FOREACH_DEV(port)
			print_xstats(port);
	port_close_all();
	rte_eal_cleanup();
	return 0;
}
