/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 06-flow-rules.c - the rte_flow API: program the NIC classifier.
 *
 * Installs three rules on port 0 (4 RX queues):
 *   1. ETH / IPV4 / UDP dst 53          -> QUEUE 1 + MARK 0x53 + COUNT
 *   2. ETH / IPV4 src 192.0.2.0/24      -> DROP + COUNT       (block a subnet)
 *   3. ETH / IPV4 / TCP dst 80          -> RSS over queues 2..3
 * Every rule is first checked with rte_flow_validate(): a PMD rejects what
 * its hardware cannot do, and the error message says why. Rules that do not
 * validate are skipped, so the program also runs on PMDs without rte_flow
 * support (it then just reports the errors).
 *
 * The RX loop prints the MARK value carried by matched packets and, every
 * second, the hit counters of the rules.
 *
 *   sudo ./06-flow-rules -l 0-1 -a 0000:01:00.0
 * testpmd equivalent of rule 1:
 *   testpmd> flow create 0 ingress pattern eth / ipv4 / udp dst is 53 / end
 *            actions queue index 1 / mark id 0x53 / count / end
 */
#include "common.h"

#include <rte_flow.h>

#define NB_QUEUES 4

struct rule {
	const char *name;
	struct rte_flow *flow;
	bool has_count;
};

static void
report(const char *what, int ret, const struct rte_flow_error *err)
{
	if (ret == 0)
		printf("  %-28s ok\n", what);
	else
		printf("  %-28s FAILED: %s\n", what,
		       err->message ? err->message : rte_strerror(-ret));
}

/* Validate then create; returns NULL when the PMD refuses the rule. */
static struct rte_flow *
install(uint16_t port, const char *name, const struct rte_flow_attr *attr,
	const struct rte_flow_item pattern[], const struct rte_flow_action actions[])
{
	struct rte_flow_error err = {0};
	int ret = rte_flow_validate(port, attr, pattern, actions, &err);

	report(name, ret, &err);
	if (ret != 0)
		return NULL;
	struct rte_flow *f = rte_flow_create(port, attr, pattern, actions, &err);
	if (f == NULL)
		report("  create", -rte_errno, &err);
	return f;
}

int
main(int argc, char **argv)
{
	const uint16_t port = 0;
	struct rule rules[3] = {{.name = "udp dst 53 -> q1 + mark"},
				{.name = "src 192.0.2.0/24 -> drop"},
				{.name = "tcp dst 80 -> rss q2..q3"}};

	if (rte_eal_init(argc, argv) < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	install_signal_handlers();

	struct rte_mempool *pool = rte_pktmbuf_pool_create("MBUF_POOL", NUM_MBUFS * 2,
			MBUF_CACHE, 0, RTE_MBUF_DEFAULT_BUF_SIZE, port_socket(port));
	if (pool == NULL || port_init(port, pool, NB_QUEUES) != 0)
		rte_exit(EXIT_FAILURE, "port %u: init with %d queues failed\n", port, NB_QUEUES);
	print_port(port);

	/* Common pieces. A NULL spec means "any value of this header". */
	const struct rte_flow_attr attr = {.ingress = 1, .priority = 0};
	struct rte_flow_action_count count = {0};

	/* --- Rule 1: UDP destination port 53 -> queue 1, mark 0x53 --- */
	struct rte_flow_item_udp udp_spec = {.hdr.dst_port = RTE_BE16(53)};
	struct rte_flow_item_udp udp_mask = {.hdr.dst_port = RTE_BE16(0xffff)};
	struct rte_flow_item p1[] = {
		{.type = RTE_FLOW_ITEM_TYPE_ETH},
		{.type = RTE_FLOW_ITEM_TYPE_IPV4},
		{.type = RTE_FLOW_ITEM_TYPE_UDP, .spec = &udp_spec, .mask = &udp_mask},
		{.type = RTE_FLOW_ITEM_TYPE_END},
	};
	struct rte_flow_action_queue q1 = {.index = 1};
	struct rte_flow_action_mark mark = {.id = 0x53};
	struct rte_flow_action a1[] = {
		{.type = RTE_FLOW_ACTION_TYPE_QUEUE, .conf = &q1},
		{.type = RTE_FLOW_ACTION_TYPE_MARK, .conf = &mark},
		{.type = RTE_FLOW_ACTION_TYPE_COUNT, .conf = &count},
		{.type = RTE_FLOW_ACTION_TYPE_END},
	};

	/* --- Rule 2: IPv4 source 192.0.2.0/24 -> drop --- */
	struct rte_flow_item_ipv4 ip_spec = {.hdr.src_addr = RTE_BE32(RTE_IPV4(192, 0, 2, 0))};
	struct rte_flow_item_ipv4 ip_mask = {.hdr.src_addr = RTE_BE32(0xffffff00)};
	struct rte_flow_item p2[] = {
		{.type = RTE_FLOW_ITEM_TYPE_ETH},
		{.type = RTE_FLOW_ITEM_TYPE_IPV4, .spec = &ip_spec, .mask = &ip_mask},
		{.type = RTE_FLOW_ITEM_TYPE_END},
	};
	struct rte_flow_action a2[] = {
		{.type = RTE_FLOW_ACTION_TYPE_DROP},
		{.type = RTE_FLOW_ACTION_TYPE_COUNT, .conf = &count},
		{.type = RTE_FLOW_ACTION_TYPE_END},
	};

	/* --- Rule 3: TCP destination port 80 -> RSS over queues 2 and 3 --- */
	struct rte_flow_item_tcp tcp_spec = {.hdr.dst_port = RTE_BE16(80)};
	struct rte_flow_item_tcp tcp_mask = {.hdr.dst_port = RTE_BE16(0xffff)};
	struct rte_flow_item p3[] = {
		{.type = RTE_FLOW_ITEM_TYPE_ETH},
		{.type = RTE_FLOW_ITEM_TYPE_IPV4},
		{.type = RTE_FLOW_ITEM_TYPE_TCP, .spec = &tcp_spec, .mask = &tcp_mask},
		{.type = RTE_FLOW_ITEM_TYPE_END},
	};
	static const uint16_t rss_queues[] = {2, 3};
	struct rte_flow_action_rss rss = {
		.func = RTE_ETH_HASH_FUNCTION_DEFAULT,
		.types = RTE_ETH_RSS_NONFRAG_IPV4_TCP,
		.queue_num = RTE_DIM(rss_queues),
		.queue = rss_queues,
	};
	struct rte_flow_action a3[] = {
		{.type = RTE_FLOW_ACTION_TYPE_RSS, .conf = &rss},
		{.type = RTE_FLOW_ACTION_TYPE_END},
	};

	printf("installing flow rules on port %u:\n", port);
	rules[0].flow = install(port, rules[0].name, &attr, p1, a1);
	rules[0].has_count = true;
	rules[1].flow = install(port, rules[1].name, &attr, p2, a2);
	rules[1].has_count = true;
	rules[2].flow = install(port, rules[2].name, &attr, p3, a3);

	/* Poll every queue on the main lcore (enough for a demonstration). */
	uint64_t last = rte_rdtsc(), hz = rte_get_tsc_hz();
	while (!force_quit) {
		for (uint16_t q = 0; q < NB_QUEUES; q++) {
			struct rte_mbuf *pkts[BURST_SIZE];
			uint16_t n = rte_eth_rx_burst(port, q, pkts, BURST_SIZE);

			for (uint16_t i = 0; i < n; i++) {
				/* MARK -> RTE_MBUF_F_RX_FDIR_ID, value in hash.fdir.hi */
				if (pkts[i]->ol_flags & RTE_MBUF_F_RX_FDIR_ID)
					printf("queue %u: packet marked 0x%x\n", q,
					       pkts[i]->hash.fdir.hi);
			}
			if (n)
				rte_pktmbuf_free_bulk(pkts, n);
		}
		if (rte_rdtsc() - last > hz) {
			last = rte_rdtsc();
			for (unsigned int r = 0; r < RTE_DIM(rules); r++) {
				struct rte_flow_query_count qc = {.reset = 0};
				struct rte_flow_action qa = {.type = RTE_FLOW_ACTION_TYPE_COUNT};
				struct rte_flow_error err;

				if (rules[r].flow && rules[r].has_count &&
				    rte_flow_query(port, rules[r].flow, &qa, &qc, &err) == 0)
					printf("rule \"%s\": %" PRIu64 " hits\n",
					       rules[r].name, qc.hits);
			}
		}
	}

	struct rte_flow_error err;
	rte_flow_flush(port, &err);      /* destroy every rule of the port */
	port_close_all();
	rte_eal_cleanup();
	return 0;
}
