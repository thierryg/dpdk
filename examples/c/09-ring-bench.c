/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 09-ring-bench.c - measure what the slides only state: the cost in CPU
 * cycles of the building blocks, with rte_rdtsc().
 *
 *   1. rte_mempool get/put, with and without the per-lcore cache
 *   2. rte_ring enqueue/dequeue, single vs multi producer/consumer,
 *      one object at a time vs bursts of 32
 *   3. a two-lcore ping-pong through a ring (cross-core cache-line transfer)
 *
 * Needs no NIC:
 *   sudo ./09-ring-bench -l 2,4 --no-huge --no-pci
 * Pick two lcores on the same physical socket, then on two sockets, and
 * compare the ping-pong numbers (NUMA effect).
 */
#include "common.h"

#include <rte_ring.h>

#define ITER 2000000u

static double
cycles_per_op(uint64_t start, uint64_t end, uint64_t ops)
{
	return (double)(end - start) / (double)ops;
}

static void
bench_mempool(struct rte_mempool *mp, const char *label, bool use_cache)
{
	void *objs[BURST_SIZE];
	struct rte_mempool_cache *cache = use_cache
		? rte_mempool_default_cache(mp, rte_lcore_id()) : NULL;

	uint64_t t0 = rte_rdtsc_precise();
	for (unsigned int i = 0; i < ITER / BURST_SIZE; i++) {
		rte_mempool_generic_get(mp, objs, BURST_SIZE, cache);
		rte_mempool_generic_put(mp, objs, BURST_SIZE, cache);
	}
	uint64_t t1 = rte_rdtsc_precise();
	printf("  %-38s %6.1f cycles/object\n", label,
	       cycles_per_op(t0, t1, (uint64_t)ITER / BURST_SIZE * BURST_SIZE));
}

static void
bench_ring(const char *label, unsigned int flags, unsigned int burst)
{
	struct rte_ring *r = rte_ring_create("bench", 1024, rte_socket_id(), flags);
	void *objs[BURST_SIZE];

	if (r == NULL)
		rte_exit(EXIT_FAILURE, "ring: %s\n", rte_strerror(rte_errno));
	for (unsigned int i = 0; i < BURST_SIZE; i++)
		objs[i] = (void *)(uintptr_t)(i + 1);

	uint64_t t0 = rte_rdtsc_precise();
	for (unsigned int i = 0; i < ITER / burst; i++) {
		rte_ring_enqueue_burst(r, objs, burst, NULL);   /* mode from flags */
		rte_ring_dequeue_burst(r, objs, burst, NULL);
	}
	uint64_t t1 = rte_rdtsc_precise();
	printf("  %-38s %6.1f cycles/object (enq+deq)\n", label,
	       cycles_per_op(t0, t1, (uint64_t)ITER / burst * burst));
	rte_ring_free(r);
}

/* Ping-pong: main sends one object, the other lcore sends it back. */
static struct rte_ring *ping, *pong;

static int
pong_lcore(void *arg)
{
	(void)arg;
	void *obj;

	for (unsigned int i = 0; i < ITER / 10; i++) {
		while (rte_ring_sc_dequeue(ping, &obj) != 0)
			rte_pause();
		while (rte_ring_sp_enqueue(pong, obj) != 0)
			rte_pause();
	}
	return 0;
}

int
main(int argc, char **argv)
{
	if (rte_eal_init(argc, argv) < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");

	printf("TSC %.2f GHz, %u iterations\n", rte_get_tsc_hz() / 1e9, ITER);

	/* Pool of small objects (no mbuf here: the mempool itself). */
	struct rte_mempool *mp = rte_mempool_create("bench_pool", 8191, 64, 256, 0,
			NULL, NULL, NULL, NULL, (int)rte_socket_id(), 0);
	if (mp == NULL)
		rte_exit(EXIT_FAILURE, "mempool: %s\n", rte_strerror(rte_errno));
	printf("mempool (bursts of %d):\n", BURST_SIZE);
	bench_mempool(mp, "with per-lcore cache", true);
	bench_mempool(mp, "without cache (ring operations)", false);
	rte_mempool_free(mp);

	printf("ring:\n");
	bench_ring("MP/MC, 1 object", 0, 1);
	bench_ring("SP/SC, 1 object", RING_F_SP_ENQ | RING_F_SC_DEQ, 1);
	bench_ring("MP/MC, burst 32", 0, 32);
	bench_ring("SP/SC, burst 32", RING_F_SP_ENQ | RING_F_SC_DEQ, 32);
	bench_ring("MP_RTS/MC_RTS, burst 32", RING_F_MP_RTS_ENQ | RING_F_MC_RTS_DEQ, 32);
	bench_ring("MP_HTS/MC_HTS, burst 32", RING_F_MP_HTS_ENQ | RING_F_MC_HTS_DEQ, 32);

	unsigned int other = rte_get_next_lcore(-1, 1, 0);
	if (other < RTE_MAX_LCORE) {
		ping = rte_ring_create("ping", 64, rte_socket_id(), RING_F_SP_ENQ | RING_F_SC_DEQ);
		pong = rte_ring_create("pong", 64, rte_socket_id(), RING_F_SP_ENQ | RING_F_SC_DEQ);
		rte_eal_remote_launch(pong_lcore, NULL, other);
		void *obj = (void *)1;
		uint64_t t0 = rte_rdtsc_precise();
		for (unsigned int i = 0; i < ITER / 10; i++) {
			while (rte_ring_sp_enqueue(ping, obj) != 0)
				rte_pause();
			while (rte_ring_sc_dequeue(pong, &obj) != 0)
				rte_pause();
		}
		uint64_t t1 = rte_rdtsc_precise();
		rte_eal_wait_lcore(other);
		printf("ping-pong lcore %u <-> lcore %u (numa %u <-> %u): %.0f cycles round trip\n",
		       rte_lcore_id(), other, rte_socket_id(), rte_lcore_to_socket_id(other),
		       cycles_per_op(t0, t1, ITER / 10));
	} else {
		printf("ping-pong skipped: give two lcores (-l 2,4)\n");
	}

	rte_eal_cleanup();
	return 0;
}
