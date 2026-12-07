/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 01-hello-eal.c - what the EAL sees after rte_eal_init().
 *
 * Prints the process type, IOVA mode, hugepage use, every enabled lcore with
 * its CPU and NUMA node, the memory available per NUMA node, and the probed
 * ethdev ports; then runs a function on every worker lcore.
 *
 * Run (no NIC, no hugepages needed):
 *   sudo ./01-hello-eal -l 0-3 --no-huge --no-pci --vdev=net_null0
 * On a real host with hugepages and a NIC bound to vfio-pci:
 *   sudo ./01-hello-eal -l 0-3 -a 0000:01:00.0
 */
#include "common.h"

#include <rte_malloc.h>
#include <rte_version.h>

static int
lcore_hello(void *arg)
{
	(void)arg;
	unsigned int lcore = rte_lcore_id();

	printf("  hello from lcore %2u  core %2d  numa %u  %s\n", lcore,
	       rte_lcore_to_cpu_id((int)lcore), rte_lcore_to_socket_id(lcore),
	       lcore == rte_get_main_lcore() ? "(main)" : "(worker)");
	return 0;
}

static const char *
iova_mode_str(enum rte_iova_mode m)
{
	switch (m) {
	case RTE_IOVA_PA: return "PA (physical addresses)";
	case RTE_IOVA_VA: return "VA (device addresses = virtual addresses)";
	case RTE_IOVA_DC: return "DC (don't care)";
	default:          return "unknown";
	}
}

int
main(int argc, char **argv)
{
	unsigned int lcore;
	uint16_t port;

	int ret = rte_eal_init(argc, argv);
	if (ret < 0)
		rte_exit(EXIT_FAILURE, "rte_eal_init failed: %s\n",
			 rte_strerror(rte_errno));

	printf("%s\n", rte_version());
	printf("process type : %s\n",
	       rte_eal_process_type() == RTE_PROC_PRIMARY ? "primary" : "secondary");
	printf("IOVA mode    : %s\n", iova_mode_str(rte_eal_iova_mode()));
	printf("hugepages    : %s\n", rte_eal_has_hugepages() ? "yes" : "no (--no-huge)");
	printf("TSC          : %" PRIu64 " Hz\n", rte_get_tsc_hz());
	printf("lcores       : %u enabled, main lcore %u\n", rte_lcore_count(),
	       rte_get_main_lcore());

	/* Heap statistics per NUMA node that has memory. */
	for (unsigned int i = 0; i < rte_socket_count(); i++) {
		struct rte_malloc_socket_stats st;
		int node = rte_socket_id_by_idx(i);

		if (rte_malloc_get_socket_stats(node, &st) == 0)
			printf("numa node %d : heap %zu MiB, free %zu MiB\n", node,
			       st.heap_totalsz_bytes >> 20, st.heap_freesz_bytes >> 20);
	}

	printf("ports        : %u available\n", rte_eth_dev_count_avail());
	RTE_ETH_FOREACH_DEV(port)
		print_port(port);

	/* Launch lcore_hello on every worker, then run it on the main lcore. */
	RTE_LCORE_FOREACH_WORKER(lcore)
		rte_eal_remote_launch(lcore_hello, NULL, lcore);
	lcore_hello(NULL);
	rte_eal_mp_wait_lcore();

	rte_eal_cleanup();
	return 0;
}
