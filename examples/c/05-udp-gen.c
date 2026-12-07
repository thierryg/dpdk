/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 05-udp-gen.c - small UDP traffic generator ("Application 1" of the slides).
 *
 * Builds Ethernet/IPv4/UDP frames in mbufs, lets the NIC compute the IPv4
 * and UDP checksums when it can (TX offload), falls back to software
 * checksums otherwise, and paces the output with the TSC.
 *
 * Application options (after "--"):
 *   -r PPS      target rate in packets/s (0 = as fast as possible, default)
 *   -s SIZE     frame size without FCS, 60..1514 (default 60 -> 64 on the wire)
 *   -f FLOWS    number of UDP source ports to cycle through (default 1),
 *               so that RSS on the receiver spreads the flows over queues
 *   -d MAC      destination MAC (default ff:ff:ff:ff:ff:ff)
 *
 * Run:
 *   sudo ./05-udp-gen -l 1 -a 0000:01:00.0 -- -r 1000000 -f 64
 *   sudo ./05-udp-gen -l 1 --no-huge --no-pci --vdev=net_null0 -- -s 128
 */
#include "common.h"

#include <getopt.h>
#include <rte_ip.h>
#include <rte_udp.h>

static uint64_t rate_pps;
static uint16_t frame_size = 60;
static uint16_t nb_flows = 1;
static struct rte_ether_addr dst_mac = {{0xff, 0xff, 0xff, 0xff, 0xff, 0xff}};
static bool hw_cksum;

static void
parse_args(int argc, char **argv)
{
	int opt;

	while ((opt = getopt(argc, argv, "r:s:f:d:")) != -1) {
		switch (opt) {
		case 'r': rate_pps = strtoull(optarg, NULL, 0); break;
		case 's': frame_size = (uint16_t)atoi(optarg); break;
		case 'f': nb_flows = (uint16_t)RTE_MAX(atoi(optarg), 1); break;
		case 'd':
			if (rte_ether_unformat_addr(optarg, &dst_mac) != 0)
				rte_exit(EXIT_FAILURE, "bad MAC %s\n", optarg);
			break;
		default:
			rte_exit(EXIT_FAILURE, "usage: %s [EAL] -- [-r pps] [-s size] "
				 "[-f flows] [-d mac]\n", argv[0]);
		}
	}
	if (frame_size < 60 || frame_size > 1514)
		rte_exit(EXIT_FAILURE, "frame size must be 60..1514\n");
}

/* Fill one mbuf with Ethernet + IPv4 + UDP headers and a zeroed payload. */
static void
build_packet(struct rte_mbuf *m, const struct rte_ether_addr *src_mac, uint16_t sport)
{
	const uint16_t l2 = sizeof(struct rte_ether_hdr);
	const uint16_t l3 = sizeof(struct rte_ipv4_hdr);

	char *p = rte_pktmbuf_append(m, frame_size);  /* sets data_len/pkt_len */
	memset(p, 0, frame_size);

	struct rte_ether_hdr *eth = (struct rte_ether_hdr *)p;
	rte_ether_addr_copy(&dst_mac, &eth->dst_addr);
	rte_ether_addr_copy(src_mac, &eth->src_addr);
	eth->ether_type = rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4);

	struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr *)(p + l2);
	ip->version_ihl = RTE_IPV4_VHL_DEF;               /* version 4, IHL 5 */
	ip->time_to_live = 64;
	ip->next_proto_id = IPPROTO_UDP;
	ip->total_length = rte_cpu_to_be_16(frame_size - l2);
	ip->src_addr = rte_cpu_to_be_32(RTE_IPV4(198, 18, 0, 1));  /* RFC 2544 range */
	ip->dst_addr = rte_cpu_to_be_32(RTE_IPV4(198, 19, 0, 1));

	struct rte_udp_hdr *udp = (struct rte_udp_hdr *)(p + l2 + l3);
	udp->src_port = rte_cpu_to_be_16(sport);
	udp->dst_port = rte_cpu_to_be_16(9);               /* discard */
	udp->dgram_len = rte_cpu_to_be_16(frame_size - l2 - l3);

	m->l2_len = l2;
	m->l3_len = l3;
	if (hw_cksum) {
		/* NIC computes both checksums; the UDP field must hold the
		 * pseudo-header checksum (see rte_ipv4_phdr_cksum). */
		m->ol_flags |= RTE_MBUF_F_TX_IPV4 | RTE_MBUF_F_TX_IP_CKSUM |
			       RTE_MBUF_F_TX_UDP_CKSUM;
		udp->dgram_cksum = rte_ipv4_phdr_cksum(ip, m->ol_flags);
	} else {
		ip->hdr_checksum = rte_ipv4_cksum(ip);
		udp->dgram_cksum = rte_ipv4_udptcp_cksum(ip, udp);
	}
}

int
main(int argc, char **argv)
{
	const uint16_t port = 0;
	struct rte_eth_dev_info info;
	struct rte_ether_addr src_mac;

	int ret = rte_eal_init(argc, argv);
	if (ret < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	parse_args(argc - ret, argv + ret);
	install_signal_handlers();
	if (!rte_eth_dev_is_valid_port(port))
		rte_exit(EXIT_FAILURE, "no port 0\n");

	struct rte_mempool *pool = rte_pktmbuf_pool_create("MBUF_POOL", NUM_MBUFS,
			MBUF_CACHE, 0, RTE_MBUF_DEFAULT_BUF_SIZE, port_socket(port));
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "mbuf pool: %s\n", rte_strerror(rte_errno));

	/* port_init() does not request checksum offloads: do it here. */
	if (rte_eth_dev_info_get(port, &info) != 0)
		rte_exit(EXIT_FAILURE, "cannot get info of port %u\n", port);
	const uint64_t want = RTE_ETH_TX_OFFLOAD_IPV4_CKSUM | RTE_ETH_TX_OFFLOAD_UDP_CKSUM;
	hw_cksum = (info.tx_offload_capa & want) == want;
	{
		struct rte_eth_conf conf = {0};
		struct rte_eth_txconf txc = info.default_txconf;
		uint16_t nrx = RX_RING_SIZE, ntx = TX_RING_SIZE;

		if (hw_cksum)
			conf.txmode.offloads |= want;
		txc.offloads = conf.txmode.offloads;
		if (rte_eth_dev_configure(port, 1, 1, &conf) != 0 ||
		    rte_eth_dev_adjust_nb_rx_tx_desc(port, &nrx, &ntx) != 0 ||
		    rte_eth_rx_queue_setup(port, 0, nrx, port_socket(port), NULL, pool) != 0 ||
		    rte_eth_tx_queue_setup(port, 0, ntx, port_socket(port), &txc) != 0 ||
		    rte_eth_dev_start(port) != 0)
			rte_exit(EXIT_FAILURE, "port %u setup failed\n", port);
	}
	if (rte_eth_macaddr_get(port, &src_mac) != 0)
		rte_exit(EXIT_FAILURE, "cannot get MAC of port %u\n", port);
	print_port(port);
	printf("checksums: %s, size %u, flows %u, rate %s\n",
	       hw_cksum ? "NIC offload" : "software", frame_size, nb_flows,
	       rate_pps ? "paced" : "line rate");

	const uint64_t hz = rte_get_tsc_hz();
	/* TSC ticks between two bursts at the requested rate. */
	const uint64_t gap = rate_pps ? hz * BURST_SIZE / rate_pps : 0;
	uint64_t next = rte_rdtsc(), last_report = next, sent = 0, prev_sent = 0;
	uint16_t flow = 0;

	while (!force_quit) {
		struct rte_mbuf *pkts[BURST_SIZE];

		if (gap) {
			while (rte_rdtsc() < next)
				rte_pause();
			next += gap;
		}
		if (rte_pktmbuf_alloc_bulk(pool, pkts, BURST_SIZE) != 0)
			continue;                    /* pool empty: TX ring is full */
		for (int i = 0; i < BURST_SIZE; i++) {
			build_packet(pkts[i], &src_mac, 1024 + flow);
			flow = (uint16_t)((flow + 1) % nb_flows);
		}
		sent += tx_burst_or_free(port, 0, pkts, BURST_SIZE);

		uint64_t now = rte_rdtsc();
		if (now - last_report >= hz) {
			double mpps = (sent - prev_sent) * (double)hz / (now - last_report) / 1e6;
			/* +24 bytes per frame on the wire: FCS 4 + preamble/SFD 8 + IFG 12 */
			printf("%.3f Mpps  %.3f Gbit/s on the wire\n", mpps,
			       mpps * (frame_size + 24) * 8 / 1e3);
			prev_sent = sent;
			last_report = now;
		}
	}

	port_close_all();
	rte_eal_cleanup();
	return 0;
}
