// SPDX-License-Identifier: BSD-3-Clause

// dpdk-telemetry: pure-Go client of the DPDK telemetry socket (no cgo,
// no DPDK library needed). Every DPDK process exposes
//
//	/var/run/dpdk/<file-prefix>/dpdk_telemetry.v2     (root)
//	$XDG_RUNTIME_DIR/dpdk/<file-prefix>/...            (non-root)
//
// a SOCK_SEQPACKET Unix socket. On connect the server sends a JSON
// greeting; then each command ("/ethdev/stats,0", "/l2fwd/stats", ...)
// gets one JSON reply.
//
//	sudo ./dpdk-telemetry                       list the commands
//	sudo ./dpdk-telemetry /ethdev/list /ethdev/stats,0
//	sudo ./dpdk-telemetry -p rte -i 1 /ethdev/stats,0     poll every second
package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"net"
	"os"
	"path/filepath"
	"time"
)

func socketPath(prefix string) string {
	base := "/var/run/dpdk"
	if os.Geteuid() != 0 {
		if x := os.Getenv("XDG_RUNTIME_DIR"); x != "" {
			base = filepath.Join(x, "dpdk")
		} else {
			base = "/tmp/dpdk"
		}
	}
	return filepath.Join(base, prefix, "dpdk_telemetry.v2")
}

func query(c net.Conn, cmd string, bufLen int) (any, error) {
	if _, err := c.Write([]byte(cmd)); err != nil {
		return nil, err
	}
	buf := make([]byte, bufLen)
	n, err := c.Read(buf)
	if err != nil {
		return nil, err
	}
	var v any
	return v, json.Unmarshal(buf[:n], &v)
}

func main() {
	prefix := flag.String("p", "rte", "EAL --file-prefix of the target process")
	interval := flag.Duration("i", 0, "repeat every interval (e.g. 1s)")
	flag.Parse()

	path := socketPath(*prefix)
	c, err := net.Dial("unixpacket", path) // unixpacket = SOCK_SEQPACKET
	if err != nil {
		fmt.Fprintf(os.Stderr, "connect %s: %v\n", path, err)
		os.Exit(1)
	}
	defer c.Close()

	// Greeting: {"version": "...", "pid": N, "max_output_len": N}
	buf := make([]byte, 4096)
	n, err := c.Read(buf)
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	var hello struct {
		Version string `json:"version"`
		PID     int    `json:"pid"`
		MaxLen  int    `json:"max_output_len"`
	}
	_ = json.Unmarshal(buf[:n], &hello)
	fmt.Printf("connected to %s (pid %d)\n", hello.Version, hello.PID)
	if hello.MaxLen == 0 {
		hello.MaxLen = 16384
	}

	cmds := flag.Args()
	if len(cmds) == 0 {
		cmds = []string{"/"} // "/" lists every registered command
	}
	for {
		for _, cmd := range cmds {
			v, err := query(c, cmd, hello.MaxLen)
			if err != nil {
				fmt.Fprintln(os.Stderr, cmd, err)
				os.Exit(1)
			}
			out, _ := json.MarshalIndent(v, "", "  ")
			fmt.Println(string(out))
		}
		if *interval == 0 {
			return
		}
		time.Sleep(*interval)
	}
}
