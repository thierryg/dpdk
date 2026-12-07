// SPDX-License-Identifier: BSD-3-Clause

// Package dpdk is a minimal cgo binding to DPDK, built on the C shim of
// examples/shim (DPDK's fast-path functions are static inline in C, so they
// must be wrapped in real functions to be callable from Go).
//
// Design rules for Go + DPDK:
//   - Call runtime.LockOSThread() before EAL init and keep the polling loop
//     on that goroutine: rte_eal_init() pins the calling OS thread to the
//     main lcore, and Go must not move the goroutine to another thread.
//   - Cross the cgo boundary once per burst (~32 packets), never per packet:
//     a cgo call costs tens of nanoseconds, a 64-byte packet at 10 Gbit/s
//     leaves 67 ns in total.
//   - Packet memory is C memory (hugepages): the Go GC never sees it, and
//     a []byte made with unsafe.Slice over it must not outlive the mbuf.
//   - Signals: let Go own them (os/signal); do not install C handlers.
//
// Build note: cgo only accepts compiler flags from an allowlist, and the
// pkg-config flags of DPDK on x86 include -mrtm (not in it). Allow it:
//
//	CGO_CFLAGS_ALLOW='-mrtm' go build ./...
package dpdk

/*
#cgo pkg-config: libdpdk
#cgo CFLAGS: -I${SRCDIR}/../../shim -I${SRCDIR}/../../c -O3 -Wno-unused-function
#include <stdlib.h>
#include "dpdk_shim.c"
*/
import "C"

import (
	"errors"
	"fmt"
	"unsafe"
)

// BurstSize is the number of packets moved per rx/tx call.
const BurstSize = 32

// Mbuf is an opaque packet buffer owned by DPDK.
type Mbuf C.struct_rte_mbuf

// Pool is an mbuf mempool.
type Pool struct{ p *C.struct_rte_mempool }

// Burst holds up to BurstSize packets. Its array lives in Go memory but
// only contains C pointers, which cgo allows passing to C.
type Burst struct {
	pkts [BurstSize]*C.struct_rte_mbuf
	N    int
}

// Init initializes the EAL with the given arguments (args[0] = program
// name) and returns the arguments that follow "--".
func Init(args []string) ([]string, error) {
	argc := C.int(len(args))
	argv := (**C.char)(C.malloc(C.size_t(len(args)+1) * C.size_t(unsafe.Sizeof(uintptr(0)))))
	av := unsafe.Slice(argv, len(args)+1)
	for i, a := range args {
		av[i] = C.CString(a) // kept for the life of the process: EAL may keep pointers
	}
	av[len(args)] = nil
	n := int(C.shim_eal_init(argc, argv))
	if n < 0 {
		return nil, fmt.Errorf("rte_eal_init: %s", C.GoString(C.shim_strerror_last()))
	}
	if n+1 < len(args) {
		return args[n+1:], nil
	}
	return nil, nil
}

// Cleanup releases the EAL resources (call once, at the very end).
func Cleanup() { C.shim_eal_cleanup() }

// Version returns the DPDK version string.
func Version() string { return C.GoString(C.shim_version()) }

// NewPool creates a packet mempool of n mbufs on a NUMA node (-1 = local).
func NewPool(name string, n uint, socket int) (*Pool, error) {
	cname := C.CString(name)
	defer C.free(unsafe.Pointer(cname))
	p := C.shim_pool_create(cname, C.uint(n), C.int(socket))
	if p == nil {
		return nil, fmt.Errorf("mempool %s: %s", name, C.GoString(C.shim_strerror_last()))
	}
	return &Pool{p}, nil
}

// PortCount returns the number of usable ethdev ports.
func PortCount() int { return int(C.shim_port_count()) }

// PortInit configures and starts a port with nq RX and TX queues (RSS if nq > 1).
func PortInit(port uint16, pool *Pool, nq uint16) error {
	if r := C.shim_port_init(C.uint16_t(port), pool.p, C.uint16_t(nq)); r != 0 {
		return fmt.Errorf("port %d: %w", port, errnoErr(-int(r)))
	}
	return nil
}

// PortMAC returns the MAC address of a port.
func PortMAC(port uint16) ([6]byte, error) {
	var mac [6]byte
	if r := C.shim_port_mac(C.uint16_t(port), (*C.uint8_t)(&mac[0])); r != 0 {
		return mac, errnoErr(-int(r))
	}
	return mac, nil
}

// Stats are the basic counters of a port.
type Stats struct{ RX, TX, Missed, NoMbuf uint64 }

// PortStats reads the basic counters of a port.
func PortStats(port uint16) (Stats, error) {
	var out [4]C.uint64_t
	if r := C.shim_port_stats(C.uint16_t(port), &out[0]); r != 0 {
		return Stats{}, errnoErr(-int(r))
	}
	return Stats{uint64(out[0]), uint64(out[1]), uint64(out[2]), uint64(out[3])}, nil
}

// CloseAll stops and closes every port, printing their counters.
func CloseAll() { C.shim_port_close_all() }

// RX fills b from (port, queue) and returns the number of packets.
func (b *Burst) RX(port, queue uint16) int {
	b.N = int(C.shim_rx_burst(C.uint16_t(port), C.uint16_t(queue), &b.pkts[0], BurstSize))
	return b.N
}

// TX sends the packets of b; the ones the NIC did not take are freed.
// b is empty afterwards. Returns the number sent.
func (b *Burst) TX(port, queue uint16) int {
	if b.N == 0 {
		return 0
	}
	n := int(C.shim_tx_burst(C.uint16_t(port), C.uint16_t(queue), &b.pkts[0], C.uint16_t(b.N)))
	b.N = 0
	return n
}

// Free releases every packet of b.
func (b *Burst) Free() {
	if b.N > 0 {
		C.shim_mbuf_free_bulk(&b.pkts[0], C.uint(b.N))
		b.N = 0
	}
}

// Data returns the bytes of packet i (first segment), without copying.
// The slice aliases DPDK memory: do not keep it after TX/Free.
func (b *Burst) Data(i int) []byte {
	var l C.uint16_t
	p := C.shim_mbuf_data(b.pkts[i], &l)
	return unsafe.Slice((*byte)(unsafe.Pointer(p)), int(l))
}

// MACSwapC swaps the Ethernet addresses of the whole burst in C (one cgo call).
func (b *Burst) MACSwapC() { C.shim_mac_swap_burst(&b.pkts[0], C.uint16_t(b.N)) }

// TSC returns the CPU time-stamp counter and its frequency.
func TSC() uint64   { return uint64(C.shim_tsc()) }
func TSCHz() uint64 { return uint64(C.shim_tsc_hz()) }

func errnoErr(e int) error {
	if e == 0 {
		return nil
	}
	return errors.New(C.GoString(C.rte_strerror(C.int(e))))
}
