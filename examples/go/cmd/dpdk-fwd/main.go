// SPDX-License-Identifier: BSD-3-Clause

// dpdk-fwd: two-port forwarder written in Go on top of the cgo binding.
//
// Packets are parsed in Go through zero-copy byte slices (EtherType and IP
// protocol counters), then the MAC addresses are swapped either in Go
// (default) or in C with one call per burst (-c), to compare the costs.
//
//	sudo ./dpdk-fwd -l 1 -a 0000:01:00.0 -a 0000:01:00.1 -- [-c]
//	sudo ./dpdk-fwd -l 1 --no-huge --no-pci --vdev=net_null0 --vdev=net_null1
package main

import (
	"encoding/binary"
	"flag"
	"fmt"
	"os"
	"os/signal"
	"runtime"
	"sync/atomic"
	"syscall"

	"example.org/dpdk-examples/dpdk"
)

func init() {
	// The EAL pins the calling OS thread to the main lcore: stay on it.
	runtime.LockOSThread()
}

func main() {
	rest, err := dpdk.Init(os.Args)
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	defer dpdk.Cleanup()

	fs := flag.NewFlagSet("dpdk-fwd", flag.ExitOnError)
	swapInC := fs.Bool("c", false, "swap MAC addresses in C (one cgo call per burst)")
	_ = fs.Parse(rest)

	var quit atomic.Bool
	sig := make(chan os.Signal, 1)
	signal.Notify(sig, syscall.SIGINT, syscall.SIGTERM)
	go func() { <-sig; quit.Store(true) }()

	n := dpdk.PortCount()
	if n != 2 {
		fmt.Fprintf(os.Stderr, "need exactly 2 ports, got %d\n", n)
		os.Exit(1)
	}
	pool, err := dpdk.NewPool("pool", 16383, -1)
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	for p := uint16(0); p < uint16(n); p++ {
		if err := dpdk.PortInit(p, pool, 1); err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		mac, _ := dpdk.PortMAC(p)
		fmt.Printf("port %d: %x\n", p, mac)
	}
	fmt.Println(dpdk.Version(), "- forwarding, MAC swap in", map[bool]string{true: "C", false: "Go"}[*swapInC])

	var b dpdk.Burst
	var fwd, lastFwd uint64
	etherTypes := map[uint16]uint64{}
	var ipProto [256]uint64
	hz, last := dpdk.TSCHz(), dpdk.TSC()

	for !quit.Load() {
		for p := uint16(0); p < 2; p++ {
			if b.RX(p, 0) == 0 {
				continue
			}
			for i := 0; i < b.N; i++ {
				pkt := b.Data(i) // zero-copy view of the frame
				if len(pkt) < 14 {
					continue
				}
				et := binary.BigEndian.Uint16(pkt[12:14])
				etherTypes[et]++
				if et == 0x0800 && len(pkt) >= 34 {
					ipProto[pkt[23]]++
				}
				if !*swapInC {
					var tmp [6]byte
					copy(tmp[:], pkt[0:6])
					copy(pkt[0:6], pkt[6:12])
					copy(pkt[6:12], tmp[:])
				}
			}
			if *swapInC {
				b.MACSwapC()
			}
			fwd += uint64(b.TX(p^1, 0))
		}
		if now := dpdk.TSC(); now-last >= hz {
			fmt.Printf("%.3f Mpps\n", float64(fwd-lastFwd)/1e6)
			last, lastFwd = now, fwd
		}
	}

	for et, c := range etherTypes {
		fmt.Printf("ethertype 0x%04x: %d\n", et, c)
	}
	fmt.Printf("ipv4 tcp %d udp %d icmp %d\n", ipProto[6], ipProto[17], ipProto[1])
	dpdk.CloseAll()
}
