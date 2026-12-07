/* SPDX-License-Identifier: BSD-3-Clause
 *
 * dpdk_shim.c - implementation of dpdk_shim.h on top of examples/c/common.h.
 * Build: cc $(pkg-config --cflags libdpdk) -I../c -c dpdk_shim.c
 */
#include "dpdk_shim.h"
#include "common.h"

#include <rte_errno.h>
#include <rte_version.h>

int shim_eal_init(int argc, char **argv) { return rte_eal_init(argc, argv); }
void shim_eal_cleanup(void) { rte_eal_cleanup(); }
const char *shim_strerror_last(void) { return rte_strerror(rte_errno); }
const char *shim_version(void) { return rte_version(); }

struct rte_mempool *
shim_pool_create(const char *name, unsigned int n, int socket)
{
	return rte_pktmbuf_pool_create(name, n, MBUF_CACHE, 0,
				       RTE_MBUF_DEFAULT_BUF_SIZE,
				       socket < 0 ? (int)rte_socket_id() : socket);
}

uint16_t shim_port_count(void) { return rte_eth_dev_count_avail(); }
int shim_port_socket(uint16_t port) { return port_socket(port); }

int
shim_port_init(uint16_t port, struct rte_mempool *pool, uint16_t nb_queues)
{
	return port_init(port, pool, nb_queues);
}

int
shim_port_mac(uint16_t port, uint8_t mac[6])
{
	struct rte_ether_addr a;
	int ret = rte_eth_macaddr_get(port, &a);

	if (ret == 0)
		memcpy(mac, a.addr_bytes, 6);
	return ret;
}

int
shim_port_stats(uint16_t port, uint64_t out[4])
{
	struct rte_eth_stats st;
	int ret = rte_eth_stats_get(port, &st);

	if (ret == 0) {
		out[0] = st.ipackets;
		out[1] = st.opackets;
		out[2] = st.imissed;
		out[3] = st.rx_nombuf;
	}
	return ret;
}

void shim_port_close_all(void) { port_close_all(); }

uint16_t
shim_rx_burst(uint16_t port, uint16_t queue, struct rte_mbuf **pkts, uint16_t n)
{
	return rte_eth_rx_burst(port, queue, pkts, n);
}

uint16_t
shim_tx_burst(uint16_t port, uint16_t queue, struct rte_mbuf **pkts, uint16_t n)
{
	return tx_burst_or_free(port, queue, pkts, n);
}

uint8_t *
shim_mbuf_data(struct rte_mbuf *m, uint16_t *len)
{
	*len = rte_pktmbuf_data_len(m);
	return rte_pktmbuf_mtod(m, uint8_t *);
}

void
shim_mbuf_free_bulk(struct rte_mbuf **pkts, unsigned int n)
{
	rte_pktmbuf_free_bulk(pkts, n);
}

void
shim_mac_swap_burst(struct rte_mbuf **pkts, uint16_t n)
{
	for (uint16_t i = 0; i < n; i++) {
		struct rte_ether_hdr *eth = rte_pktmbuf_mtod(pkts[i], struct rte_ether_hdr *);
		struct rte_ether_addr tmp = eth->src_addr;

		eth->src_addr = eth->dst_addr;
		eth->dst_addr = tmp;
	}
}

uint64_t shim_tsc(void) { return rte_rdtsc(); }
uint64_t shim_tsc_hz(void) { return rte_get_tsc_hz(); }
