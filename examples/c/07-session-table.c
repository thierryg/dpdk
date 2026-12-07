/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 07-session-table.c - stateful flow tracking with rte_hash (5-tuple key),
 * the building block of firewalls, NAT, load balancers and probes
 * ("Replace connection/session handling" in the migration chapter).
 *
 * - Key: IPv4 5-tuple, normalized so both directions of a flow hit the
 *   same entry (lower address/port first).
 * - Value: per-session packet/byte counters and a last-seen timestamp,
 *   stored in a preallocated array indexed by the position rte_hash returns
 *   (no malloc on the fast path).
 * - Lookups are done in bulk (rte_hash_lookup_bulk) for a whole RX burst.
 * - Sessions idle for more than IDLE_SEC are aged out once per second.
 *
 *   sudo ./07-session-table -l 1 -a 0000:01:00.0
 *   sudo ./07-session-table -l 1 --no-huge --no-pci \
 *        --vdev=net_pcap0,rx_pcap=test.pcap,infinite_rx=1
 */
#include "common.h"

#include <assert.h>
#include <rte_hash.h>
#include <rte_hash_crc.h>
#include <rte_malloc.h>
#include <rte_ip.h>
#include <rte_tcp.h>
#include <rte_udp.h>

#define MAX_SESSIONS (1 << 20)
#define IDLE_SEC     30

struct flow_key {            /* 16 bytes, no padding: safe to hash as bytes */
	uint32_t ip_lo, ip_hi;
	uint16_t port_lo, port_hi;
	uint8_t  proto;
	uint8_t  pad[3];
};
static_assert(sizeof(struct flow_key) == 16, "flow_key must not contain padding");

struct session {
	uint64_t packets, bytes;
	uint64_t last_tsc;
};

static struct rte_hash *table;
static struct session *sessions;      /* indexed by rte_hash position */

/* Extract and normalize the 5-tuple. Returns false for non IPv4 TCP/UDP. */
static inline bool
make_key(struct rte_mbuf *m, struct flow_key *k)
{
	struct rte_ether_hdr *eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr *);
	if (eth->ether_type != RTE_BE16(RTE_ETHER_TYPE_IPV4))
		return false;
	struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr *)(eth + 1);
	if (ip->next_proto_id != IPPROTO_TCP && ip->next_proto_id != IPPROTO_UDP)
		return false;
	/* TCP and UDP both start with source port, destination port. */
	const uint16_t *ports = (const uint16_t *)((const uint8_t *)ip + rte_ipv4_hdr_len(ip));
	uint32_t sa = ip->src_addr, da = ip->dst_addr;
	uint16_t sp = ports[0], dp = ports[1];

	memset(k, 0, sizeof(*k));
	k->proto = ip->next_proto_id;
	if (sa < da || (sa == da && sp <= dp)) {
		k->ip_lo = sa; k->ip_hi = da; k->port_lo = sp; k->port_hi = dp;
	} else {
		k->ip_lo = da; k->ip_hi = sa; k->port_lo = dp; k->port_hi = sp;
	}
	return true;
}

static void
process_burst(struct rte_mbuf **pkts, uint16_t n, uint64_t now)
{
	struct flow_key keys[BURST_SIZE];
	const void *key_ptrs[BURST_SIZE];
	int32_t pos[BURST_SIZE];
	struct rte_mbuf *valid[BURST_SIZE];
	uint16_t nv = 0;

	for (uint16_t i = 0; i < n; i++)
		if (make_key(pkts[i], &keys[nv])) {
			key_ptrs[nv] = &keys[nv];
			valid[nv++] = pkts[i];
		}
	if (nv == 0)
		return;

	/* One call for the whole burst: the library pipelines the bucket
	 * prefetches, which hides most of the cache-miss latency. */
	rte_hash_lookup_bulk(table, key_ptrs, nv, pos);

	for (uint16_t i = 0; i < nv; i++) {
		if (pos[i] < 0) {                   /* new session */
			pos[i] = rte_hash_add_key(table, &keys[i]);
			if (pos[i] < 0)
				continue;                   /* table full */
			memset(&sessions[pos[i]], 0, sizeof(struct session));
		}
		struct session *s = &sessions[pos[i]];
		s->packets++;
		s->bytes += valid[i]->pkt_len;
		s->last_tsc = now;
	}
}

/* Remove idle sessions; print the table size. */
static void
age_sessions(uint64_t now, uint64_t hz)
{
	const void *key;
	void *data;
	uint32_t iter = 0;
	int32_t pos, removed = 0;

	while ((pos = rte_hash_iterate(table, &key, &data, &iter)) >= 0) {
		if (now - sessions[pos].last_tsc > IDLE_SEC * hz) {
			rte_hash_del_key(table, key);
			removed++;
		}
	}
	printf("sessions: %d active, %d aged out\n", rte_hash_count(table), removed);
}

int
main(int argc, char **argv)
{
	const uint16_t port = 0;

	if (rte_eal_init(argc, argv) < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	install_signal_handlers();

	struct rte_hash_parameters hp = {
		.name = "sessions",
		.entries = MAX_SESSIONS,
		.key_len = sizeof(struct flow_key),
		.hash_func = rte_hash_crc,          /* SSE4.2/ARMv8 CRC32 instruction */
		.hash_func_init_val = 0,
		.socket_id = (int)rte_socket_id(),
	};
	table = rte_hash_create(&hp);
	sessions = rte_zmalloc_socket("sessions", sizeof(struct session) * MAX_SESSIONS,
				      RTE_CACHE_LINE_SIZE, (int)rte_socket_id());
	if (table == NULL || sessions == NULL)
		rte_exit(EXIT_FAILURE, "cannot allocate the session table\n");

	struct rte_mempool *pool = rte_pktmbuf_pool_create("MBUF_POOL", NUM_MBUFS,
			MBUF_CACHE, 0, RTE_MBUF_DEFAULT_BUF_SIZE, port_socket(port));
	if (pool == NULL || port_init(port, pool, 1) != 0)
		rte_exit(EXIT_FAILURE, "port %u init failed\n", port);
	print_port(port);

	uint64_t hz = rte_get_tsc_hz(), last = rte_rdtsc();
	while (!force_quit) {
		struct rte_mbuf *pkts[BURST_SIZE];
		uint16_t n = rte_eth_rx_burst(port, 0, pkts, BURST_SIZE);
		uint64_t now = rte_rdtsc();

		if (n) {
			process_burst(pkts, n, now);
			rte_pktmbuf_free_bulk(pkts, n);   /* probe: consume the packets */
		}
		if (now - last > hz) {
			age_sessions(now, hz);
			last = now;
		}
	}

	/* Show the five busiest sessions. */
	const void *key;
	void *data;
	uint32_t iter = 0;
	int32_t pos, top[5] = {-1, -1, -1, -1, -1};
	while ((pos = rte_hash_iterate(table, &key, &data, &iter)) >= 0)
		for (int t = 0; t < 5; t++)
			if (top[t] < 0 || sessions[pos].packets > sessions[top[t]].packets) {
				memmove(&top[t + 1], &top[t], (4 - t) * sizeof(top[0]));
				top[t] = pos;
				break;
			}
	for (int t = 0; t < 5 && top[t] >= 0; t++) {
		const struct flow_key *k;
		if (rte_hash_get_key_with_position(table, top[t], (void **)&k) != 0)
			continue;
		uint32_t a = rte_be_to_cpu_32(k->ip_lo), b = rte_be_to_cpu_32(k->ip_hi);
		printf("%s %u.%u.%u.%u:%u <-> %u.%u.%u.%u:%u  %" PRIu64 " pkts %" PRIu64 " bytes\n",
		       k->proto == IPPROTO_TCP ? "tcp" : "udp",
		       a >> 24, (a >> 16) & 255, (a >> 8) & 255, a & 255,
		       rte_be_to_cpu_16(k->port_lo),
		       b >> 24, (b >> 16) & 255, (b >> 8) & 255, b & 255,
		       rte_be_to_cpu_16(k->port_hi),
		       sessions[top[t]].packets, sessions[top[t]].bytes);
	}

	port_close_all();
	rte_hash_free(table);
	rte_free(sessions);
	rte_eal_cleanup();
	return 0;
}
