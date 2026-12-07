/* SPDX-License-Identifier: BSD-3-Clause
 *
 * common.h - helpers shared by the examples of "DPDK on Linux".
 *
 * Header-only on purpose: every example stays a single .c file plus this
 * header, and the document can show both in full.
 *
 * Written against the DPDK 25.11 LTS API (also builds with 24.11).
 */
#ifndef DPDK_EXAMPLES_COMMON_H
#define DPDK_EXAMPLES_COMMON_H

#include <inttypes.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <rte_common.h>
#include <rte_cycles.h>
#include <rte_eal.h>
#include <rte_ethdev.h>
#include <rte_lcore.h>
#include <rte_mbuf.h>
#include <rte_mempool.h>

#define NUM_MBUFS      8191   /* per pool; 2^n - 1 is optimal for rte_mempool */
#define MBUF_CACHE     256    /* per-lcore object cache, must be <= 512 */
#define RX_RING_SIZE   1024   /* descriptors per RX queue */
#define TX_RING_SIZE   1024   /* descriptors per TX queue */
#define BURST_SIZE     32

/* Set by SIGINT/SIGTERM; the polling loops test it once per iteration. */
static volatile bool force_quit;

static void
signal_handler(int signum)
{
	if (signum == SIGINT || signum == SIGTERM) {
		printf("\nSignal %d received, stopping...\n", signum);
		force_quit = true;
	}
}

static inline void
install_signal_handlers(void)
{
	force_quit = false;
	signal(SIGINT, signal_handler);
	signal(SIGTERM, signal_handler);
}

/* NUMA node of a port; SOCKET_ID_ANY (-1) for virtual devices maps to the
 * node of the calling lcore. */
static inline int
port_socket(uint16_t port)
{
	int s = rte_eth_dev_socket_id(port);
	return s >= 0 ? s : (int)rte_socket_id();
}

/* Print "port N: name, MAC, driver, NUMA node". */
static inline void
print_port(uint16_t port)
{
	struct rte_eth_dev_info info;
	struct rte_ether_addr mac;
	char name[RTE_ETH_NAME_MAX_LEN];

	if (rte_eth_dev_info_get(port, &info) != 0 ||
	    rte_eth_macaddr_get(port, &mac) != 0 ||
	    rte_eth_dev_get_name_by_port(port, name) != 0)
		return;
	printf("port %u: %s  mac " RTE_ETHER_ADDR_PRT_FMT "  driver %s  numa %d  "
	       "max rxq %u txq %u\n",
	       port, name, RTE_ETHER_ADDR_BYTES(&mac), info.driver_name,
	       rte_eth_dev_socket_id(port), info.max_rx_queues, info.max_tx_queues);
}

/*
 * Configure and start one port with nb_q RX and nb_q TX queues.
 * - RSS is enabled when nb_q > 1, restricted to the hash types the PMD offers.
 * - MBUF_FAST_FREE is enabled when offered (all mbufs of a TX queue come
 *   from one pool and have refcnt 1, so the PMD may free them in bulk).
 * Returns 0 or a negative errno value.
 */
static inline int
port_init(uint16_t port, struct rte_mempool *pool, uint16_t nb_q)
{
	struct rte_eth_conf conf;
	struct rte_eth_dev_info info;
	struct rte_eth_txconf txconf;
	uint16_t nb_rxd = RX_RING_SIZE, nb_txd = TX_RING_SIZE;
	int ret;

	if (!rte_eth_dev_is_valid_port(port))
		return -EINVAL;
	memset(&conf, 0, sizeof(conf));

	ret = rte_eth_dev_info_get(port, &info);
	if (ret != 0)
		return ret;
	if (nb_q > info.max_rx_queues || nb_q > info.max_tx_queues)
		return -ENOTSUP;

	if (nb_q > 1) {
		conf.rxmode.mq_mode = RTE_ETH_MQ_RX_RSS;
		conf.rx_adv_conf.rss_conf.rss_key = NULL;  /* PMD default key */
		conf.rx_adv_conf.rss_conf.rss_hf =
			(RTE_ETH_RSS_IP | RTE_ETH_RSS_TCP | RTE_ETH_RSS_UDP) &
			info.flow_type_rss_offloads;
	}
	if (info.tx_offload_capa & RTE_ETH_TX_OFFLOAD_MBUF_FAST_FREE)
		conf.txmode.offloads |= RTE_ETH_TX_OFFLOAD_MBUF_FAST_FREE;

	ret = rte_eth_dev_configure(port, nb_q, nb_q, &conf);
	if (ret != 0)
		return ret;
	/* Clamp the ring sizes to the limits of the device. */
	ret = rte_eth_dev_adjust_nb_rx_tx_desc(port, &nb_rxd, &nb_txd);
	if (ret != 0)
		return ret;

	txconf = info.default_txconf;
	txconf.offloads = conf.txmode.offloads;
	for (uint16_t q = 0; q < nb_q; q++) {
		ret = rte_eth_rx_queue_setup(port, q, nb_rxd, port_socket(port),
					     NULL, pool);
		if (ret < 0)
			return ret;
		ret = rte_eth_tx_queue_setup(port, q, nb_txd, port_socket(port),
					     &txconf);
		if (ret < 0)
			return ret;
	}

	ret = rte_eth_dev_start(port);
	if (ret < 0)
		return ret;
	/* Not every PMD supports promiscuous mode (e.g. some VFs): not fatal. */
	if (rte_eth_promiscuous_enable(port) != 0)
		printf("port %u: promiscuous mode not supported\n", port);
	return 0;
}

static inline void
port_close_all(void)
{
	uint16_t port;

	RTE_ETH_FOREACH_DEV(port) {
		struct rte_eth_stats st;

		if (rte_eth_stats_get(port, &st) == 0)
			printf("port %u: rx %" PRIu64 " tx %" PRIu64 " missed %" PRIu64
			       " rx_nombuf %" PRIu64 "\n", port, st.ipackets,
			       st.opackets, st.imissed, st.rx_nombuf);
		rte_eth_dev_stop(port);
		rte_eth_dev_close(port);
	}
}

/* Send a burst, then free whatever the TX ring could not take. */
static inline uint16_t
tx_burst_or_free(uint16_t port, uint16_t q, struct rte_mbuf **pkts, uint16_t n)
{
	uint16_t sent = rte_eth_tx_burst(port, q, pkts, n);

	if (unlikely(sent < n))
		rte_pktmbuf_free_bulk(&pkts[sent], n - sent);
	return sent;
}

#endif /* DPDK_EXAMPLES_COMMON_H */
