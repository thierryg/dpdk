/* SPDX-License-Identifier: BSD-3-Clause
 *
 * dpdk_shim.h - a small, stable C ABI over DPDK for other languages.
 *
 * Why a shim: the fast-path functions of DPDK (rte_eth_rx_burst,
 * rte_eth_tx_burst, rte_pktmbuf_mtod, rte_pktmbuf_free...) are static
 * inline functions in the headers. They have no symbol in librte_*.so, so
 * Go (cgo), Rust (FFI), Python (ctypes/cffi), Zig, C#... cannot call them
 * directly. The shim compiles them into real functions; the per-call
 * overhead is paid once per burst of packets, not once per packet.
 *
 * Used by examples/go (cgo includes dpdk_shim.c) and examples/rust
 * (build.rs compiles it with the cc crate).
 */
#ifndef DPDK_SHIM_H
#define DPDK_SHIM_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct rte_mempool;   /* opaque for the callers */
struct rte_mbuf;

/* EAL. Returns the number of parsed arguments (>= 0) or -1. */
int      shim_eal_init(int argc, char **argv);
void     shim_eal_cleanup(void);
const char *shim_strerror_last(void);   /* rte_strerror(rte_errno) */
const char *shim_version(void);

/* Memory */
struct rte_mempool *shim_pool_create(const char *name, unsigned int n, int socket);

/* Ports */
uint16_t shim_port_count(void);
int      shim_port_socket(uint16_t port);
int      shim_port_init(uint16_t port, struct rte_mempool *pool, uint16_t nb_queues);
int      shim_port_mac(uint16_t port, uint8_t mac[6]);
/* out[0..3] = ipackets, opackets, imissed, rx_nombuf */
int      shim_port_stats(uint16_t port, uint64_t out[4]);
void     shim_port_close_all(void);

/* Fast path: one call per burst */
uint16_t shim_rx_burst(uint16_t port, uint16_t queue, struct rte_mbuf **pkts, uint16_t n);
/* Sends, frees what could not be sent, returns the number sent. */
uint16_t shim_tx_burst(uint16_t port, uint16_t queue, struct rte_mbuf **pkts, uint16_t n);
/* Data pointer and length of the first segment. */
uint8_t *shim_mbuf_data(struct rte_mbuf *m, uint16_t *len);
void     shim_mbuf_free_bulk(struct rte_mbuf **pkts, unsigned int n);
/* MAC swap of a whole burst, in C (the hot loop stays in C). */
void     shim_mac_swap_burst(struct rte_mbuf **pkts, uint16_t n);

/* Time */
uint64_t shim_tsc(void);
uint64_t shim_tsc_hz(void);

#ifdef __cplusplus
}
#endif
#endif /* DPDK_SHIM_H */
