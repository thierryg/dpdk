# DPDK on Linux

A technical reference on the Data Plane Development Kit (DPDK 25.11 LTS) on
current Linux kernels. It is a US-English translation and expansion of the
French talk *"DPDK"* given by Thierry GAYET at LinuxMaine (Le Mans,
December 13, 2025), license CC BY-SA 3.0.

Every slide is translated and quoted, then updated and detailed in
*[2026 note]* paragraphs. The document adds:

- kernel configuration and the kernel command line, for each bootloader
  (GRUB, grubby/BLS, systemd-boot, UKI, U-Boot, Raspberry Pi);
- the DPDK API in practice, with runnable examples in C, C++23, Go, Rust,
  Python and Lua, and a list of language bindings;
- diagrams, sequence diagrams and illustrations;
- host configuration files and helper scripts;
- annexes: glossary, EAL options, a testpmd cheat sheet, a kernel command
  line cheat sheet, an API reference, and a table of renamed identifiers.

## Layout

| Path | Content |
|---|---|
| `docs/dpdk.md` | The source of the document (Markdown) |
| `docs/dpdk.pdf` | The built document |
| `docs/build-pdf.sh` | Markdown → HTML → PDF (pandoc, graphviz, Chrome or WeasyPrint) |
| `docs/diagrams/` | Graphviz (`.dot`) and sequence (`.seq`, rendered by `mkseq.py`) sources |
| `docs/mkillust.py` | Generated illustrations (line rate, latency ladder, TLB reach, ring, descriptor ring, mbuf) |
| `docs/fr/dpdk.fr.pdf` | The original French slides |
| `examples/c/` | Ten C examples (EAL, forwarding, RSS, pipeline, generator, rte_flow, rte_hash, rte_lpm, ring benchmark, exception path) |
| `examples/cpp/` | Header-only C++23 layer (`dpdk.hpp`) and two programs |
| `examples/shim/` | C shim exposing DPDK's inline fast path to other languages |
| `examples/go/`, `examples/rust/` | cgo and Rust bindings over the shim, with programs |
| `examples/python/`, `examples/lua/` | Test capture generator, Prometheus exporter, Scapy traffic, pktgen script |
| `config/` | Kconfig fragment, bootloader examples, systemd units, sysctl, modprobe, tuned |
| `scripts/` | Host checks, hugepages, NIC binding, kernel command line, IRQ affinity, testpmd |
| `docker/` | Container image with DPDK 25.11 and the toolchains, and the test runner |

## Build

```
make            # docs/dpdk.pdf: needs pandoc, graphviz, python3, and Chrome/Chromium or WeasyPrint
make examples   # needs DPDK installed (pkg-config libdpdk), g++ 14+, go, cargo
make lint       # shellcheck, python byte-compile, gofmt
```

## Test without a NIC

```
make docker-image   # DPDK 25.11.x from source, plus g++, Go and Rust
make docker-test    # builds every example and runs it on virtual devices
```

The tests use `net_null`, `net_pcap`, `net_ring` and `net_tap` ports, with
`--no-huge`. No NIC, no hugepages and no root on the host are needed (the
container gets `NET_ADMIN` and `/dev/net/tun` for the TAP test). Running on
real hardware needs the host setup described in chapters 5, 6 and 9 of the
document; `scripts/check-host.sh` reports what is missing.

## License

The text is derived from slides published under CC BY-SA 3.0, and is
distributed under the same license. The example code, scripts and
configuration files are under BSD-3-Clause, the license of DPDK itself (the
C, C++ and Go sources carry an SPDX header).
