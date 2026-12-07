/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 04-pipeline-ring.c - the multi-core pipeline model of the slides:
 *
 *   [RX lcore] --ring rx_to_w (SP/MC)--> [worker lcores] --ring w_to_tx (MP/SC)--> [TX lcore]
 *
 * - The RX lcore is the only producer of rx_to_w  -> single-producer enqueue.
 * - Several workers dequeue from it                -> multi-consumer dequeue.
 * - Several workers enqueue into w_to_tx           -> multi-producer enqueue.
 * - The TX lcore is the only consumer of w_to_tx   -> single-consumer dequeue.
 * The ring flags encode exactly that, so each side uses the cheapest
 * synchronization that is still correct.
 *
 * The worker stage parses Ethernet/IPv4, drops non-IPv4 frames and
 * decrements the TTL (with incremental checksum update): a stand-in for
 * "firewall -> NAT -> ...".
 *
 * Needs >= 3 lcores: main = RX, last = TX, the others are workers.
 *   sudo ./04-pipeline-ring -l 0-3 -a 0000:01:00.0
 *   sudo ./04-pipeline-ring -l 0-3 --no-huge --no-pci --vdev=net_null0
 */
#include "common.h"

#include <rte_ip.h>
#include <rte_ring.h>

#define RING_SIZE 4096

static struct rte_ring *rx_to_w, *w_to_tx;
static uint64_t cnt_rx, cnt_tx, cnt_drop_ring, cnt_drop_parse, cnt_drop_tx;

/* RFC 1624 incremental update: TTL is the high byte of a 16-bit word. */
static inline void
ipv4_dec_ttl(struct rte_ipv4_hdr *ip)
{
	uint32_t sum = (uint16_t)~rte_be_to_cpu_16(ip->hdr_checksum) +
		       (uint16_t)~0x0100u;  /* ~m + m' = ~0x0100 */
	ip->time_to_live--;
	sum = (sum & 0xffff) + (sum >> 16);
	sum = (sum & 0xffff) + (sum >> 16);
	ip->hdr_checksum = rte_cpu_to_be_16((uint16_t)~sum);
}

/* Stage 1: NIC -> ring. Single producer of rx_to_w. */
static void
rx_stage(void)
{
	uint16_t port, nb_ports = rte_eth_dev_count_avail();

	while (!force_quit) {
		for (port = 0; port < nb_ports; port++) {
			struct rte_mbuf *pkts[BURST_SIZE];
			uint16_t n = rte_eth_rx_burst(port, 0, pkts, BURST_SIZE);

			if (n == 0)
				continue;
			for (uint16_t i = 0; i < n; i++)
				pkts[i]->port = port;   /* remember the ingress port */
			unsigned int q = rte_ring_sp_enqueue_burst(rx_to_w, (void **)pkts, n, NULL);
			cnt_rx += n;
			if (q < n) {                    /* ring full: back-pressure = drop */
				__atomic_fetch_add(&cnt_drop_ring, n - q, __ATOMIC_RELAXED);
				rte_pktmbuf_free_bulk(&pkts[q], n - q);
			}
		}
	}
}

/* Stage 2: ring -> process -> ring. Multi-consumer / multi-producer. */
static int
worker_stage(void *arg)
{
	(void)arg;
	struct rte_mbuf *in[BURST_SIZE], *out[BURST_SIZE];

	while (!force_quit) {
		unsigned int n = rte_ring_mc_dequeue_burst(rx_to_w, (void **)in,
							   BURST_SIZE, NULL);
		unsigned int k = 0;

		for (unsigned int i = 0; i < n; i++) {
			struct rte_mbuf *m = in[i];
			struct rte_ether_hdr *eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr *);

			if (m->data_len < sizeof(*eth) + sizeof(struct rte_ipv4_hdr) ||
			    eth->ether_type != rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4)) {
				__atomic_fetch_add(&cnt_drop_parse, 1, __ATOMIC_RELAXED);
				rte_pktmbuf_free(m);
				continue;
			}
			struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr *)(eth + 1);
			if (ip->time_to_live <= 1) {
				__atomic_fetch_add(&cnt_drop_parse, 1, __ATOMIC_RELAXED);
				rte_pktmbuf_free(m);
				continue;
			}
			ipv4_dec_ttl(ip);
			out[k++] = m;
		}
		if (k) {
			unsigned int q = rte_ring_mp_enqueue_burst(w_to_tx, (void **)out, k, NULL);
			if (q < k) {                    /* TX stage too slow */
				__atomic_fetch_add(&cnt_drop_ring, k - q, __ATOMIC_RELAXED);
				rte_pktmbuf_free_bulk(&out[q], k - q);
			}
		}
	}
	return 0;
}

/* Stage 3: ring -> NIC. Single consumer of w_to_tx. Sends back on the
 * ingress port (port ^ 1 would give a two-port forwarder). */
static int
tx_stage(void *arg)
{
	(void)arg;
	struct rte_mbuf *pkts[BURST_SIZE];

	while (!force_quit) {
		unsigned int n = rte_ring_sc_dequeue_burst(w_to_tx, (void **)pkts,
							   BURST_SIZE, NULL);
		/* Group consecutive packets with the same output port. */
		unsigned int start = 0;
		for (unsigned int i = 1; i <= n; i++) {
			if (i == n || pkts[i]->port != pkts[start]->port) {
				uint16_t sent = tx_burst_or_free(pkts[start]->port, 0,
								 &pkts[start], i - start);
				cnt_tx += sent;
				cnt_drop_tx += i - start - sent;   /* TX ring full */
				start = i;
			}
		}
	}
	return 0;
}

int
main(int argc, char **argv)
{
	uint16_t port;
	unsigned int lcore, tx_lcore = RTE_MAX_LCORE;

	if (rte_eal_init(argc, argv) < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	install_signal_handlers();
	if (rte_lcore_count() < 3)
		rte_exit(EXIT_FAILURE, "need >= 3 lcores: RX, worker(s), TX\n");
	if (rte_eth_dev_count_avail() == 0)
		rte_exit(EXIT_FAILURE, "no port\n");

	struct rte_mempool *pool = rte_pktmbuf_pool_create("MBUF_POOL",
			NUM_MBUFS * 2 + 2 * RING_SIZE, MBUF_CACHE, 0,
			RTE_MBUF_DEFAULT_BUF_SIZE, rte_socket_id());
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "mbuf pool: %s\n", rte_strerror(rte_errno));

	/* Ring sizes must be powers of 2 (usable size = count - 1) unless
	 * RING_F_EXACT_SZ is given. Flags give the default enqueue/dequeue mode;
	 * the explicit sp_/mc_/mp_/sc_ calls above make the intent visible. */
	rx_to_w = rte_ring_create("rx_to_w", RING_SIZE, rte_socket_id(), RING_F_SP_ENQ);
	w_to_tx = rte_ring_create("w_to_tx", RING_SIZE, rte_socket_id(), RING_F_SC_DEQ);
	if (rx_to_w == NULL || w_to_tx == NULL)
		rte_exit(EXIT_FAILURE, "ring create: %s\n", rte_strerror(rte_errno));

	RTE_ETH_FOREACH_DEV(port) {
		if (port_init(port, pool, 1) != 0)
			rte_exit(EXIT_FAILURE, "port %u init failed\n", port);
		print_port(port);
	}

	/* Last worker lcore = TX stage, the others = processing workers. */
	RTE_LCORE_FOREACH_WORKER(lcore)
		tx_lcore = lcore;
	RTE_LCORE_FOREACH_WORKER(lcore) {
		if (lcore == tx_lcore)
			rte_eal_remote_launch(tx_stage, NULL, lcore);
		else
			rte_eal_remote_launch(worker_stage, NULL, lcore);
		printf("lcore %u: %s\n", lcore, lcore == tx_lcore ? "TX" : "worker");
	}
	printf("lcore %u: RX (main)\n", rte_lcore_id());
	rx_stage();

	rte_eal_mp_wait_lcore();
	printf("rx %" PRIu64 "  tx %" PRIu64 "  drop(ring full) %" PRIu64
	       "  drop(parse/ttl) %" PRIu64 "  drop(tx full) %" PRIu64 "\n",
	       cnt_rx, cnt_tx, cnt_drop_ring, cnt_drop_parse, cnt_drop_tx);
	port_close_all();
	rte_ring_free(rx_to_w);
	rte_ring_free(w_to_tx);
	rte_eal_cleanup();
	return 0;
}
