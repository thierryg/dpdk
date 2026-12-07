---
title: "DPDK on Linux"
subtitle: "The Data Plane Development Kit: architecture, kernel configuration, boot parameters, APIs and code in C, C++23, Go, Rust and Python"
author: "Thierry GAYET"
date: "December 2026 edition (DPDK 25.11 LTS, Linux 7.x), based on the LinuxMaine talk of December 13, 2025 (Le Mans)"
lang: en-US
---

# About This Edition

This document is the US-English translation of the French talk *"DPDK"*
given by Thierry GAYET at LinuxMaine (Le Mans, December 13, 2025; 184
slides). Every slide has been translated, and most have been extended so
that the document can serve as a technical reference rather than a slide
deck. The original French slides are in `docs/fr/dpdk.fr.pdf`.

Conventions used throughout:

- **Slide text.** The translated text of a slide is shown as a quotation,
  introduced by its slide number:

  > *Slide 8.* DPDK is a user-space framework...

  Slides that only hold a picture are described in words, and the picture is
  redrawn as a diagram when it carries information.
- ***[2026 note]***. A note in this form corrects or updates a slide: APIs
  renamed since the talk, features removed (KNI), new tools, current numbers.
- **Code.** Every program shown in full is a real file in `examples/`, inserted
  into this document at build time. They were compiled and run against
  DPDK 25.11.1 (see *Testing the examples* below). Short fragments inside
  the text are not compiled separately.
- **Commands.** `$` is a normal user prompt and `#` is a root prompt.
  `0000:01:00.0` is an example PCI address; replace it with yours
  (`lspci -D | grep -i ethernet`).

## Versions covered

| Component | Version used in this edition | Notes |
|---|---|---|
| DPDK | **25.11 LTS** (25.11.1) | Released November 30, 2025. LTS releases are maintained for three years. 26.03 and 26.07 followed, and 26.11 (the next LTS) was scheduled for November 2026. |
| Linux kernel | 6.1 LTS to 7.x | DPDK only needs stable user-space interfaces (hugetlbfs, VFIO, sysfs). Some PMDs need newer kernels: check each NIC guide. |
| Distributions | Debian 13, Ubuntu 24.04/26.04, RHEL 9/10, Fedora | Debian 13 ships DPDK 24.11 LTS packages. |
| Compilers | GCC 12-16, Clang 15-21 | C11 is required since DPDK 23.11. The C++23 examples need GCC 14+ or Clang 18+. |
| Go / Rust | Go 1.22+ / Rust 1.75+ | Tested with Go 1.24 and Rust 1.85 (Debian 13). |

***[2026 note]*** DPDK numbers its releases `YY.MM`. Since 2024 there are
three releases per year (`.03`, `.07`, `.11`). Every `.11` release is a
long-term-support (LTS) release with a stable ABI (25.11 ships `librte_*.so.26`).
For production, use the latest LTS and its stable point releases (`25.11.x`).

## Slide map

| Slides | Topic | Chapter |
|---|---|---|
| 1-3 | Title, outline | - |
| 4-13 | Introduction, history, architecture | 1 |
| 14-29 | Use cases, OSI model refresher | 2 |
| 30-35 | Supported network cards | 3 |
| 36-41 | Prerequisites | 4, 5, 6 |
| 42-54 | Building from source, meson options | 7 |
| 55-65 | Migrating a socket application | 8 |
| 66-68 | Detaching a NIC from the kernel | 9 |
| 69 | 100 Mpps reference architecture | 10 |
| 70-82 | EAL, hugepages, NUMA, DMA, lcores | 11 |
| 83-88 | Polling versus interrupts | 12 |
| 89-98 | Poll Mode Drivers and offloads | 13 |
| 99-102 | Queues and pipelines | 14 |
| 103-104 | Flow API | 15 |
| 105-108 | CPU, cache, prefetch optimizations | 16 |
| 109-111 | Measuring performance | 17 |
| 112-117 | KNI and its replacements | 18 |
| 118-121 | Code examples | 19, 20 |
| 122-152 | Under the hood (timings, rings, DMA, SR-IOV, applications) | 21 |
| 153-154 | Labs | 22 |
| 155-168 | Tools | 23 |
| 169-175 | Glossary | Annex A |
| 176-183 | Links and further reading | 26 |
| 184 | License | below |

Chapters 5 (kernel configuration), 6 (kernel command line and bootloaders),
20 (other languages and bindings), 24 (troubleshooting), 25 (security) and
annexes B to H are new in this edition.

## Building this document and testing the examples

```
$ make                 # docs/dpdk.pdf: pandoc + graphviz + headless Chrome
$ make docker-image    # lab/dpdk:25.11: DPDK compiled from source + toolchains
$ make docker-test     # builds every example and runs it on virtual devices
```

`make docker-test` runs each program for a few seconds on DPDK virtual
devices: `net_null` (endless source or sink), `net_pcap` (reads a capture
file) and `net_tap` (a Linux TAP interface). No NIC, no hugepages and no root
access on the host are needed. Rules installed with the Flow API are only
validated, because virtual devices do not implement them. Results of the
run used for this edition: 19 tests passed, 0 failed (C, C++23, Go, Rust,
and Python against a running forwarder).

The original slides are published under the Creative Commons
Attribution-ShareAlike 3.0 Unported license, and use works of Mateus Machado
Luna (slide 184). This translation and its examples keep the same license
for the text. The code is BSD-3-Clause, like DPDK.

# Introduction to DPDK

> *Slide 4.* DPDK: a simple and complete framework for fast packet processing.

## History

> *Slide 5.* **Origins at Intel (2010).** DPDK was created in 2010 by Intel
> engineers, led notably by Venky Venkatesan, often called the "father of
> DPDK".
>
> **Opening of the project (2013).** In 2013 the team built an open-source
> community around DPDK and created the DPDK.org site, with the early help of
> 6WIND to bring in a wider set of contributors.
>
> **Move to the Linux Foundation (2017).** In 2017 DPDK became an official
> Linux Foundation project. This gave the community a neutral home for
> governance and for collaboration between many industrial contributors
> (Intel, Red Hat, Arm, and others).
>
> Since then the community has kept growing, in contributors and patches as
> well as in participating organizations. Five major releases were
> published with contributions from more than 160 people from 25
> organizations. DPDK now supports all major processor architectures and
> network cards from many vendors, which makes it a good fit for
> applications that must be portable across platforms.

***[2026 note]*** The "five releases, 160 people, 25 organizations" figures
describe the early years (around 2015). A single release now has more than
that: DPDK 26.07 alone gathered 868 commits from 132 authors. The sentence on
portability still holds. DPDK runs on x86-64, Arm64 (Neoverse, Graviton,
Ampere, OCTEON, BlueField), POWER (ppc64le), RISC-V and LoongArch. It runs on Linux, FreeBSD and Windows (a subset).

> *Slide 6 (picture, from devopedia.org/dpdk).* A timeline, 2014 to 2017,
> shows how the project left Intel: 2014, first contributions from non-Intel
> authors; 2015, support for non-Intel NICs (Cisco enic, Broadcom bnx2x,
> Mellanox mlx4/mlx5, IBM POWER8, EZchip TILE-Gx); 2016, Arm vendors join
> (Cavium, NXP, Chelsio, QLogic qede, Netronome nfp); 2017, SoC
> enhancements and non-Intel crypto (ARMv8 crypto, NXP DPAA2, Wind River
> AVP, Atomic Rules ARK).

![DPDK milestones, 2010-2026](build/diagrams/ch01-timeline.svg)

The changes that most affect code written before 2023 are:

- **20.11.** The `make` build system was removed, so only Meson remains.
  `igb_uio` moved to the separate `dpdk-kmods` repository. "master" and
  "slave" lcores became "main" and "worker" (`RTE_LCORE_FOREACH_WORKER`,
  `--main-lcore`). The `-w` and `-b` device options became `-a` (allow) and
  `-b` (block).
- **21.11.** Public macros got an `RTE_` prefix: `RTE_ETH_RX_OFFLOAD_*`,
  `RTE_MBUF_F_*` (formerly `PKT_RX_*`), `RTE_ETH_RSS_*`. The
  `struct rte_ether_hdr` fields `d_addr`/`s_addr` became
  `dst_addr`/`src_addr`. dmadev and gpudev were added.
- **23.11.** The KNI library and `rte_kni.ko` were removed (chapter 18). C11
  became mandatory.
- **25.11.** The per-queue fields of `struct rte_eth_stats` were removed
  (use xstats). The `-c` coremask option is deprecated in favor of `-l`.
  `--numa-mem` became the main name of `--socket-mem`. The `enable_kmods`
  build option is gone, because no Linux kernel module is built any more.

> *Slide 7.* **Open-source projects based on DPDK** (list from Wikipedia):
> ANS (accelerated network stack), BESS (Berkeley Extensible Software
> Switch), Butterfly (connects virtual machines), Catnip (TCP stack in Rust),
> DPVS (layer-4 load balancer), dperf (network load tester), FastClick
> (high-speed data plane), F-Stack (TCP stack), Gatekeeper (DDoS protection),
> IMTL (real-time, low-latency media transport), Lagopus (OpenFlow 1.3
> switch), Metronome (adaptive packet retrieval), MoonGen (packet
> generator), mTCP (user-level TCP stack), OPNFV (open platform for NFV),
> OpenDataPlane (DPDK-based implementation), Open vSwitch (multilayer
> virtual switch), Packet-journey (user-land router), Pktgen-dpdk (packet
> generator), PcapPlusPlus (C++ packet-parsing framework), Ruru (real-time
> TCP latency monitoring), Seastar (C++ framework), SPDK (Storage
> Performance Development Kit), TLDK (TCP stack), TRex (stateful traffic
> generator), VPP (Fast Data project), WARP17 (stateful traffic generator),
> YANFF (NFF-Go, network function framework for Go), YAStack (DPDK with an
> L7 Envoy proxy).

***[2026 note]*** Several of these projects are archived or dormant: NFF-Go,
OPNFV (merged into Anuket), Lagopus, ANS, TLDK and Packet-journey. The
active ones in 2026 include Open vSwitch, VPP (FD.io), SPDK, TRex,
pktgen-dpdk, F-Stack, DPVS, Seastar, PcapPlusPlus, FastClick, dperf and
Gatekeeper. *grout*, a graph-based router built on the DPDK `graph` library,
is hosted in the DPDK GitHub organization. Other users of DPDK include
5G user-plane functions (open source: OAI, free5GC with a DPDK UPF, Open5GS
variants) and Suricata (DPDK capture mode since 7.0).

## What is DPDK?

> *Slide 8.* **DPDK (Data Plane Development Kit)** is a user-space framework
> for intensive packet processing. Its goals:
>
> - accelerate the *data plane*, the part of the network that actually
>   processes the packets (forwarding, switching, firewalling, load
>   balancing...), as opposed to the *control plane* (routes,
>   configuration...);
> - ultra-low latency (< 10 µs);
> - very high throughput (40-400 Gbit/s depending on the NIC);
> - heavy use of the CPU;
> - complete bypass of the kernel networking stack.
>
> DPDK replaces the following kernel infrastructure:
>
> | Kernel component | DPDK equivalent |
> |---|---|
> | Netfilter/iptables | Flow API |
> | Kernel NIC driver | Poll Mode Drivers (PMD) |
> | Socket API | zero-copy mbuf buffers |
> | Interrupt service routine | polling busy loop |

***[2026 note]*** The table is a good summary, with two caveats:

1. **The Flow API does not replace netfilter.** It programs the NIC's
   hardware classifier (match plus action: steer, drop, mark, count,
   encapsulate). Stateful filtering (connection tracking, NAT) is written by
   the application with DPDK libraries (`rte_hash`, `rte_acl`), or offloaded
   on NICs that support it (`RTE_FLOW_ACTION_TYPE_CONNTRACK` on mlx5).
2. **"Zero-copy" means no copy between the kernel and user space.** The NIC
   writes packets by DMA straight into `rte_mbuf` buffers that the
   application reads in place. Since 2018 the kernel itself offers a similar
   path with AF_XDP (zero-copy mode). DPDK can use AF_XDP as a driver
   (chapter 18).

Today the 400 Gbit/s ceiling is 800 Gbit/s (ConnectX-8, BlueField-3 at
2 x 400G).

> *Slide 9 (picture).* Two stacks side by side. On the left, *Linux kernel
> without DPDK*: the application in user space talks through the kernel
> network driver to the network controller. On the right, *Linux kernel with
> DPDK*: the application is linked with the DPDK libraries and talks to the
> network controller directly. The kernel driver (vfio-pci) only takes part
> in the setup. A text column lists the DPDK runtime: EAL, mempools, mbufs,
> rings/rwlocks, timers/logs, PMD drivers, and the NIC (Intel, Mellanox)
> with its Poll Mode Driver.

![Kernel networking versus DPDK](build/diagrams/ch01-kernel-vs-dpdk.svg)

## Architecture

> *Slide 10.* DPDK is essentially a set of libraries and drivers for fast
> packet processing on many hardware and software environments. It includes
> an Environment Abstraction Layer (EAL) that hides hardware specifics from
> applications, so developers write portable, efficient code for x86, ARM
> and PowerPC processors:
>
> - **EAL (Environment Abstraction Layer)**: the basic interface between
>   DPDK applications and the hardware. It hides the specifics of the
>   operating system and of the hardware.
> - **Memory management**: hugepages, memory pools and buffer management,
>   which are essential for efficient packet processing.
> - **Poll Mode Drivers (PMD)**: drivers optimized for many network
>   interfaces, bypassing the kernel network stack to cut latency and raise
>   throughput.
> - **Ring buffers**: efficient queuing mechanisms for high-rate
>   communication between threads or processes.
> - **Packet-processing APIs**: functions and libraries to manipulate
>   packets, including header parsing, classification and forwarding.
> - **Cryptography and security**: libraries and drivers for cryptographic
>   operations and secure communications.
> - **Event-driven programming and time management**: for event-driven
>   designs and timers, to schedule and run tasks on time.

> *Slide 11 (picture).* The DPDK model: a kernel box (hardware management
> of memory, threads and devices), "performance and compatibility across
> CPUs, kernels and C libraries", the *mempool* and *mbuf* blocks, the
> drivers with TX and "RX polling / event mode", running on hardware, in a
> VM or in a container. A column lists the packet-processing functions:
> Ethernet, IP fragmentation, TCP segmentation, flow offload, tunnels,
> classification, distribution, QoS, crypto, baseband, compression.

> *Slide 12.* By using the DPDK libraries, developers build optimized
> packet-processing paths, manage timers for asynchronous functions, and use
> a wide range of drivers and libraries designed for fast packet handling:
>
> - **librte_eal**, Environment Abstraction Layer: the base API, giving
>   access to hardware resources such as memory, timers and logs.
> - **librte_mempool**, memory pool manager: fast fixed-size object pools.
> - **librte_ring**, ring manager: lock-free FIFO queues for high-rate
>   communication between DPDK components.
> - **librte_mbuf**, packet buffer management: the buffers that carry
>   packets on reception and transmission.
> - **librte_ethdev**, Ethernet device API: configuring and querying
>   Ethernet devices, sending and receiving packets.
> - **librte_net**, network helper library: helpers for network protocols.
> - **librte_ip_frag**, IP fragmentation and reassembly, IPv4 and IPv6.
> - **librte_kni**, Kernel NIC Interface: exchanges packets between DPDK
>   applications and the Linux network stack; mostly used for debugging or
>   to interact with existing Linux network services.

***[2026 note]*** `librte_kni` no longer exists. It was deprecated in 22.11
and removed in 23.11. Chapter 18 covers its replacements. The library list
of a 25.11 installation (`ls /usr/local/lib/*/librte_*.so`) has about 60
entries. The groups that matter in practice:

| Group | Libraries |
|---|---|
| Core | `eal`, `log`, `kvargs`, `telemetry`, `argparse` |
| Memory and queues | `mempool`, `mbuf`, `ring`, `stack`, `rcu` |
| Devices (generic class APIs) | `ethdev` (with `rte_flow`, `rte_mtr`, `rte_tm`), `cryptodev`, `security`, `eventdev`, `dmadev`, `compressdev`, `regexdev`, `bbdev` (5G baseband), `mldev`, `gpudev`, `rawdev` |
| Lookup tables | `hash`, `lpm` (IPv4/IPv6 LPM), `fib`, `rib`, `acl`, `member`, `efd` |
| Protocols | `net` (headers, checksums), `ip_frag`, `gro`, `gso`, `ipsec`, `pdcp`, `reorder` |
| Frameworks | `graph` + `node` (packet graph), `pipeline` + `port` + `table`, `sched` (QoS), `meter`, `distributor`, `dispatcher` |
| Observability | `pdump`, `pcapng`, `latencystats`, `bitratestats`, `metrics`, `jobstats`, trace |
| Power | `power` (frequency scaling, PMD power management with `UMWAIT`/`TPAUSE`) |

![DPDK architecture: applications, device classes, libraries, EAL, drivers](build/diagrams/ch01-architecture.svg)

> *Slide 13 (picture, from benisontech.com).* The "DPDK framework" poster:
> the core libraries (EAL, MALLOC, MBUF, MEMPOOL, RING, TIMER), the platform
> and QoS blocks (KNI, POWER, IVSHMEM, METER, SCHED), packet access
> (ETHDEV: e1000, ixgbe, i40e, bonding, af_pkt, virtio, xenvirt, mlx4/5...)
> and the classification/utility libraries (LPM, HASH, ACL, IP fragmentation,
> reorder). It also shows the "acceleration enhancements": crypto
> (AES-NI, QAT, third-party), programmable classifier/parser, compression,
> SoC PMDs and external mempool managers. On top are the users: traffic
> generators (pktgen, T-Rex, MoonGen), vSwitches (OVS, Lagopus), DPDK sample
> applications, network stacks (libUNS, mTCP, SeaStar, libuinet, TLDK), VNF
> applications, IPsec, DPI (Hyperscan) and proxy applications.

***[2026 note]*** IVSHMEM, xenvirt and KNI are gone from that poster. The
crypto block is now `cryptodev` with the `ipsec_mb` (Intel multi-buffer),
`qat`, `mlx5`, `cnxk`, `openssl` and `armv8` drivers. Hyperscan, used by
many DPI engines, has an open-source fork named Vectorscan (Arm support).

# Use Cases

> *Slide 14.* Usages (what can DPDK be used for?)

## Very fast software routers and switches

> *Slide 15.* DPDK is widely used to build virtual routers and switches
> that reach tens of millions of packets per second. Examples: Open vSwitch
> with DPDK (OVS-DPDK); virtual routers in OpenStack and Kubernetes
> (Tungsten Fabric, VPP). Typical uses:
>
> - in public or private cloud data centers, where these software data
>   planes act as a "virtual fabric" that interconnects workloads and
>   implements multi-tenant overlay networks;
> - in NFV (Network Functions Virtualization) infrastructure: vRouters,
>   vFW, vLB, virtualized EPC/5G core, where VNFs use a DPDK/OVS/VPP data
>   plane to get close to wire speed on generic x86/ARM hardware;
> - in SDN (Software-Defined Networking) architectures: these blocks are the
>   programmable data plane, driven by a central controller that pushes the
>   forwarding rules.

***[2026 note]*** In Kubernetes the usual pieces are the SR-IOV network
device plugin and Multus, which give a pod a VF or a vhost-user socket, plus
userspace CNIs with OVS-DPDK or VPP. Calico also offers a VPP data plane.
Tungsten Fabric continues as OpenSDN.

## Refresher: the OSI and TCP/IP models (slides 16-19)

> *Slides 16-19 (pictures).* Four diagrams recall the layered models:
> encapsulation of an HTTP request from device A to device B (TCP segment,
> IP datagram, Ethernet frame, bits); the data units per layer (data,
> segments, packets, frames, bits) and their split into "host layers" (7 to
> 4) and "media layers" (3 to 1); the role of each OSI layer; and the
> mapping of the 7 OSI layers to the 4 TCP/IP layers (application,
> transport, internet, link).

Where DPDK sits in these models:

| Layer | Kernel path | DPDK path |
|---|---|---|
| 1-2 (PHY, MAC) | NIC + kernel driver | NIC + PMD. The application sees whole Ethernet frames (`rte_ether_hdr`). |
| 2.5 (VLAN, MPLS) | kernel (802.1Q, mpls) | application, or NIC offload (VLAN strip/insert, rte_flow) |
| 3 (IP) | kernel routing, netfilter | application (`rte_ip.h`, `rte_lpm`, `rte_fib`, `rte_ip_frag`) |
| 4 (TCP/UDP) | kernel sockets | application: stateless parsing, or a user-space TCP stack (F-Stack, mTCP, Seastar, TLDK) |
| 5-7 | application | application |

The consequence is in chapter 8. A DPDK application receives raw frames
and must do everything the kernel did below layer 7: answer ARP, reply to
ICMP, reassemble fragments, and run TCP if it needs it.

## Network function virtualization (NFV / VNF)

> *Slide 20.* DPDK is a pillar of network virtualization for building
> efficient functions:
>
> - **vFirewall**: a software firewall in a VM, a container or a dedicated
>   process. It applies L3/L4 (sometimes L7) filtering policies (ACLs,
>   connection states, rules per IP/port/protocol). It plugs into the virtual
>   data plane (OVS-DPDK, VPP, SR-IOV...) to inspect and allow or block
>   high-rate traffic between segments or tenants.
> - **vRouter**: a virtualized IP router doing L3 routing, sometimes with
>   overlays (VXLAN/GRE), VRFs, BGP and related services (NAT, QoS,
>   policies). It runs on a general-purpose server and handles packets
>   through an optimized data plane (DPDK, OVS, VPP) to connect VMs/pods and
>   external networks in clouds or NFV infrastructures.
> - **vLoad Balancer**: a software load balancer that spreads traffic over
>   several back ends with various policies (round-robin, hash, instance
>   health...). It works at L4 (TCP/UDP) or L7 (HTTP, HTTPS) and is often
>   used to expose application services in cloud or microservice
>   architectures.
> - **vIDS / vIPS**: a virtual Intrusion Detection System analyzes traffic
>   to detect attack signatures or abnormal behavior, without necessarily
>   blocking it. A virtual Intrusion Prevention System goes further: it
>   blocks or modifies suspicious flows in real time, sitting in the virtual
>   data path.

> *Slide 21.*
>
> - **High-performance NAT**: address and port translation at large scale
>   (CGNAT, multi-tenant), keeping huge state tables while staying close to
>   wire speed. Implemented as a VNF on a server with DPDK, it is used by
>   ISPs and mobile operators to cope with IPv4 exhaustion and mixed
>   IPv4/IPv6 topologies.
> - **vDPI (Deep Packet Inspection)**: inspects packet contents beyond the
>   headers (up to the application layer) to classify flows, apply policies,
>   and detect applications or threats. It is very CPU- and memory-hungry
>   and benefits from an accelerated data plane (DPDK, hardware offloads) to
>   stay inline at high rates.
> - **vVPN / IPsec gateway**: a software VPN gateway that sets up and
>   terminates encrypted tunnels (often IPsec) between sites, remote users or
>   VPCs. It encrypts and decrypts traffic, manages SAs, authentication and
>   negotiation (IKE), and can be built on a DPDK or SR-IOV stack to carry
>   many high-rate tunnels on standard hardware.
>
> DPDK lets a VNF avoid the kernel and reach the throughput the network
> core needs.

***[2026 note]*** The DPDK sample application `ipsec-secgw` is a complete
IPsec gateway (ESP tunnel/transport, inline crypto offload,
`librte_ipsec`). Example `07-session-table.c` in chapter 19 shows the core
of a stateful function: a 5-tuple session table.

## Telco: 4G/5G core and edge

> *Slide 22.* DPDK is unavoidable in mobile networks, notably for the 5G UPF
> (User Plane Function), the 4G EPC/PGW/SGW, and MEC (Multi-access Edge
> Computing). Operators use DPDK massively to reach the required latency.

***[2026 note]*** The UPF processes GTP-U tunnels (UDP port 2152). NICs
with GTP-aware RSS and rte_flow GTP items (ice, mlx5) spread the tunnels over
cores by inner flow (chapter 13). The radio side (vRAN/O-RAN DU) also uses
DPDK, with `bbdev` for LDPC/FEC accelerators and the eCPRI front-haul.

## High-throughput security appliances

> *Slide 23.* DPDK is used in many security products that must analyze or
> manipulate huge volumes: intrusion detection and prevention systems
> (Suricata, Snort++), next-generation firewalls, DDoS mitigation, anomaly
> detection, and network monitoring probes (e.g. testtree, developed in
> Rennes). Why DPDK? Zero copy and kernel bypass.

***[2026 note]*** Suricata supports DPDK capture natively since version 7
(`suricata --dpdk`, configured in the `dpdk:` section of `suricata.yaml`).
Snort 3 uses DAQ modules, and a DPDK DAQ exists outside the main tree.

## Load balancers

> *Slide 24.* DPDK makes it possible to build ultra-fast L4 load balancers,
> HTTP/TCP gateways using RSS and multiple queues, and very high-capacity
> reverse proxies. HAProxy can use DPDK to reach throughputs well beyond
> classic stacks.

***[2026 note]*** HAProxy does not use DPDK natively. Builds over
user-space stacks have been shown (HAProxy on F-Stack), but they are not
mainstream. DPVS (from iQiyi) is a production DPDK L4 load balancer
(based on LVS). For L7, kernel-bypass designs generally use Seastar
(ScyllaDB) or F-Stack.

## Probes and high-precision monitoring

> *Slide 25.* DPDK is used for high-performance NetFlow/IPFIX exporters,
> massive packet capture (replacing PF_RING, AF_PACKET, etc.) and real-time
> network analysis with precise timestamping. It is useful for SOCs, NOCs,
> and traffic analysis that requires zero loss.

***[2026 note]*** Hardware timestamps are read with
`rte_eth_timesync_read_rx_timestamp()` (PTP frames) or, for all packets,
through the `rte_mbuf_dynfield` timestamp field when the NIC offers the
`RTE_ETH_RX_OFFLOAD_TIMESTAMP` offload. `dpdk-dumpcap` writes pcapng
captures from a running application (chapter 17).

## Network function offload: SmartNICs, DPUs, FPGAs

> *Slide 26.* DPDK is the link between SmartNICs/DPUs and applications:
> NVIDIA BlueField, Intel IPU, Mellanox ConnectX, FPGA-offloaded packet
> processing. DPDK exposes the card's RX/TX queues to user space very
> efficiently.

***[2026 note]*** On a DPU, DPDK runs *on the card's Arm cores* (BlueField-3,
OCTEON 10, Intel IPU E2100). It drives the embedded switch through
`rte_flow` with `transfer` rules and port representors. The host sees
virtio-net or VF devices. The `cpfl` and `idpf` PMDs drive Intel IPUs.

## Real-time video and industrial Ethernet

> *Slide 27.* Outside telecoms, DPDK is used for real-time video transport
> (SMPTE 2110, SDI over IP), industrial systems (TSN, Time-Sensitive
> Networking), robotics and broadcast TV. Why? Very low latency, precise
> control of scheduling, and no interrupts.

***[2026 note]*** The Intel Media Transport Library (IMTL, listed on
slide 7) implements SMPTE ST 2110 over DPDK or AF_XDP. TSN features
(time-aware shaping, launch time) are exposed by some PMDs through
`rte_eth_timesync_*` and the TX timestamp dynamic field.

## Capture, rewriting and middleboxes

> *Slide 28.* DPDK is used to build middleboxes: packet brokers, network
> duplicators/mirroring, replay tools, packet modifiers (header rewriting),
> and very fast VXLAN/GRE/GTP-U encapsulation.

## Research and network prototypes

> *Slide 29.* In research: network benchmarks, SDN experiments, prototypes
> of network architectures, very high-rate simulators. DPDK is valued
> because it gives a neutral, predictable base to test new ideas.

# Supported Network Cards

> *Slide 30.* List of network cards compatible with DPDK.

> *Slide 31.* **Intel: Ethernet cards and server NICs.**
>
> - Classic controllers: e1000 (82540, 82545, 82546); e1000e (82571, 82572,
>   82573, 82574, 82583, ICH8/9/10, PCH, PCH2, I217, I218, I219).
> - More modern server controllers, 1-10 Gbit/s: igb series (82575, 82576,
>   82580, I210, I211, I350, I354, DH89xx).
> - High-performance 10/25/40/50/100 GbE cards: ixgbe series (82598/82599,
>   X540, X550, X520...), i40e (XL710, X710, X722), E810, E822/E823, etc.
>
> These cards are often used for high-speed DPDK environments.
> (doc.dpdk.org/guides-25.07/linux_gsg/nic_perf_intel_platform.html)

> *Slide 32.* **Mellanox / NVIDIA: data-center cards, 10 to 200 Gbit/s and
> beyond.** The ConnectX family: ConnectX-4, ConnectX-4 Lx, ConnectX-5,
> ConnectX-5 Ex, ConnectX-6, ConnectX-6 Dx, and ConnectX-7 in recent
> versions. Examples: ConnectX-4 10G/25G/40G/50G, ConnectX-5 100G,
> ConnectX-6 Dx 100G, ConnectX-7 200G. NVIDIA DPU/SmartNIC BlueField cards
> are also officially supported.

> *Slide 33.* **Broadcom and other vendors.** Broadcom NetXtreme-C,
> NetXtreme-E and NetXtreme controllers (and variants) are in the supported
> list. Other vendors: Chelsio (cxgbe), QLogic/Cavium (bnx2x, qede,
> liquidio, thunderx/octeontx, depending on the model), Cisco (enic), etc.

***[2026 note]*** The supported-NIC list is maintained per release at
`doc.dpdk.org/guides/nics/` (one page per PMD, with a feature matrix in
`nics/overview.html`). Some names on the slides have changed:

| Vendor | PMD (`net_*`) | Hardware (examples) | Notes |
|---|---|---|---|
| Intel | `e1000` (em/igb), `igc`, `ixgbe`, `i40e`, `ice`, `iavf`, `idpf`, `cpfl` | 82540-I219, I210/I350, I225/I226, 82599/X540/X550, X710/XL710/XXV710/X722, E810/E82x/E830, VFs, IPU | `iavf` is the common VF driver of i40e/ice. `idpf`/`cpfl` target the IPU. |
| NVIDIA | `mlx5` | ConnectX-4 Lx to ConnectX-8, BlueField-2/3 | Bifurcated driver: it works over the kernel `mlx5_core` and rdma-core, so no vfio binding is needed. |
| Broadcom | `bnxt` | NetXtreme-C/E (BCM573xx/574xx), Thor (BCM575xx) | |
| Marvell | `cnxk`, `octeon_ep`, `qede` | OCTEON 9/10 SoCs and DPUs, FastLinQ 41000/45000 | `liquidio` was removed (23.07). |
| AMD | `sfc`, `ionic` | Solarflare X2/X5, Pensando DSC | |
| Cloud | `ena`, `gve`, `mana`, `netvsc` | AWS ENA, Google gVNIC, Azure MANA and Hyper-V | Used by DPDK VMs in the clouds. |
| Virtual | `virtio`, `vmxnet3`, `vhost`, `af_xdp`, `af_packet`, `tap`, `pcap`, `null`, `ring`, `memif` | | No special hardware. Used by the tests of this document. |
| Others | `cxgbe`, `enic`, `hns3`, `nfp`, `txgbe`/`ngbe`, `dpaa`/`dpaa2`/`enetc`, `ark` | Chelsio T5/T6, Cisco VIC, HiSilicon, Corigine, Wangxun, NXP, Atomic Rules | |

> *Slide 34.* **Why compatibility often depends on driver, firmware and
> version.** For high-speed cards (10G, 25G, 40G, 100G...) you usually need
> up-to-date firmware and the matching DPDK PMDs enabled. For Mellanox cards
> (mlx5 PMD), for example, the OFED/firmware version matters. Some OEM or
> rebadged variants of a card may not be tested, so real compatibility may
> vary. For very high speeds (25/40/100 Gbit/s and above), a PCIe 3.0 x8
> slot or better is recommended for enough bandwidth.

***[2026 note]*** Each NIC guide lists the tested firmware per DPDK release
(for example the "Recommended Matching List" in `nics/ice.html` pairs DPDK,
kernel driver, firmware (NVM) and DDP package versions). For mlx5, the
inbox rdma-core of the distribution is enough on current kernels, and
MLNX_OFED/DOCA is optional. PCIe bandwidth per direction, after encoding:

| Link | x8 | x16 |
|---|---|---|
| PCIe 3.0 (8 GT/s) | ~7.9 GB/s (63 Gbit/s) | ~15.8 GB/s (126 Gbit/s) |
| PCIe 4.0 (16 GT/s) | ~15.8 GB/s | ~31.5 GB/s (252 Gbit/s) |
| PCIe 5.0 (32 GT/s) | ~31.5 GB/s | ~63 GB/s (504 Gbit/s) |

A 2 x 100G card therefore needs at least PCIe 4.0 x16. TLP and descriptor
overhead take another 10 to 20 % of the bandwidth, and more with small
packets. Check the negotiated link with
`lspci -vv -s 01:00.0 | grep LnkSta` or `scripts/check-host.sh`.

> *Slide 35.* **How to check compatibility on your machine.** Check the exact
> model of your NIC (lspci, ethtool...) and compare it with the DPDK
> supported-NIC matrix. Check that the card's firmware is up to date,
> especially for 10G+ and SmartNICs. Check that the matching DPDK PMD is
> enabled in your DPDK build. For virtual or "non-standard" NICs (USB
> Ethernet, Wi-Fi cards, low-end chipsets...), do not expect reliable
> DPDK compatibility.

In practice:

```
$ lspci -Dnn | grep -i ethernet
0000:01:00.0 Ethernet controller [0200]: Intel Corporation Ethernet Controller E810-C for QSFP [8086:1592] (rev 02)
$ ethtool -i ens1f0 | grep -E 'driver|firmware'
driver: ice
firmware-version: 4.40 0x8001c967 1.3534.0
$ dpdk-pmdinfo.py /usr/local/lib/x86_64-linux-gnu/dpdk/pmds-26.0/librte_net_ice.so | grep -i 1592
$ scripts/check-host.sh        # driver, NUMA node, IOMMU group, PCIe link of every NIC
```

`dpdk-pmdinfo.py` reads the table of PCI IDs that each driver embeds. If the
vendor:device pair of your card is in it, the PMD will probe the card.

# Prerequisites

> *Slide 36.* **Hardware: CPU and RAM.**
>
> - An x86_64 CPU of the Xeon class or equivalent (Ivy Bridge/Haswell or
>   newer recommended for good performance).
> - Support for 2 MiB and ideally 1 GiB hugepages, through the CPU flags
>   `pse` (2M) and `pdpe1gb` (1G).
> - A NUMA platform (2 sockets or more) is strongly recommended for high
>   throughput.
> - Enough RAM, with at least one DIMM per memory channel (typically
>   ≥ 4 GB per channel) to saturate the bandwidth.

***[2026 note]*** The minimum CPU for x86 builds is set by the build
platform: `-Dplatform=generic` targets `corei7` (SSE4.2, Nehalem class), and
the default `native` targets the build machine. NUMA is *not* a requirement:
a single-socket EPYC or Xeon gives the best results when NIC, memory and
lcores are on the same node (chapter 16). On recent AMD EPYC, the BIOS NPS
setting (NUMA nodes per socket) and "L3 as NUMA" change the topology DPDK
sees. Arm64 servers (Neoverse N1/V1/V2) and Arm DPUs are first-class
platforms.

> *Slide 37.* **Network cards (NICs).** NICs supported by the DPDK PMDs
> (Intel 82599, X540/X550, i40e/ice, E810, Mellanox ConnectX-4/5/6, Broadcom
> NetXtreme...). Up-to-date firmware and a suitable PCIe configuration (x8
> or x16, Gen3/4/5, for 25-100G). Direct PCIe access from the host (no
> exotic bridged mode, no USB or Wi-Fi NIC: very poorly supported).

> *Slide 38.* **Kernel and OS.** Linux kernel ≥ 3.16 for old versions;
> recent releases are validated on more modern kernels (RHEL/CentOS 7+,
> Ubuntu 20.04/22.04, Fedora, etc.). glibc ≥ 2.7 for cpuset management and
> the needed features. libnuma (`libnuma-dev` / `numactl-devel`)
> recommended, or even required, for the default memory mode on NUMA
> systems.

***[2026 note]*** The Getting Started Guide of each release says that the
oldest kernel tested is the oldest LTS kernel maintained when the release
came out. Some PMDs need newer kernels (VFIO features, AF_XDP zero-copy
modes, mlx5 steering). CentOS 7 and Ubuntu 20.04 are end of life. libnuma is
required to build with NUMA support on Linux.

> *Slide 39.* **Kernel and boot configuration.**
>
> - Hugepages enabled in the kernel (`CONFIG_HUGETLBFS`,
>   `CONFIG_HUGETLB_PAGE`) and mounted (e.g. `/dev/hugepages` or
>   `/mnt/huge`).
> - Reservation of 2M or 1G hugepages, either at run time through
>   `/sys/kernel/mm/hugepages/.../nr_hugepages`, or at boot through
>   `hugepages=`, `hugepagesz=` and `default_hugepagesz=`.
> - For VFIO: IOMMU enabled and configured in passthrough mode, typically
>   `intel_iommu=on iommu=pt` (or the AMD equivalent) on the kernel command
>   line.
> - Isolation of the cores reserved for DPDK with `isolcpus`, `nohz_full`
>   and `irqaffinity`, to keep IRQs and kernel tasks off those cores.

These four points are the subject of chapters 5 (kernel configuration) and
6 (kernel command line and bootloaders).

> *Slide 40.* **User space and drivers.** The NIC must be bindable to a
> user-space driver (VFIO recommended; UIO `igb_uio` or `uio_pci_generic`
> possible). DPDK must be compiled with a C11 compiler (since 23.11, C11
> support is mandatory, notably for atomics).

> *Slide 41.* In practice, a modern x86_64 Xeon/EPYC server running Ubuntu
> 22.04 or RHEL 8/9, with a 10-100G Intel or Mellanox NIC, hugepages
> configured and the IOMMU enabled, meets every hardware and kernel
> prerequisite of DPDK.

A quick read-only check of all of this is `scripts/check-host.sh`. It
reports the CPU flags, NUMA nodes, hugepages per node, the IOMMU state,
VFIO/UIO modules, isolated CPUs and each NIC with its driver, NUMA node,
IOMMU group and PCIe link. It also checks the kernel configuration (next
chapter). It is listed in Annex H.

# Kernel Configuration

DPDK drives the NIC from user space, but it relies on the kernel for
everything around the data path: memory (hugetlbfs), device access and DMA
protection (VFIO and the IOMMU), CPU isolation, and the exception path
(TAP, vhost-net, AF_XDP). This chapter lists the kernel options involved and
how to check or enable them. The next chapter covers the run-time side: the
command line the bootloader passes to the kernel.

> *Slide 44.* **Prerequisites** (from the Getting Started Guide).
> Kernel version ≥ 5.4: the Linux user-space API is compatible across
> versions, with some restrictions. The oldest kernel tested by the DPDK
> test infrastructure is the oldest long-term stable (LTS) kernel maintained
> at release time. Some drivers and hardware components may need newer
> kernels; see the documentation. The kernel version is checked with
> `uname -r`. glibc ≥ 2.7 (for cpuset-related features): check with
> `ldd --version`. **Kernel configuration:** on Fedora and other common
> distributions such as Ubuntu or Red Hat Enterprise Linux, the vendor
> kernel configurations can run most DPDK applications. For other kernels,
> the options to enable for DPDK are the following:

> *Slide 45.* **HUGETLBFS**: use of hugepages in the Linux environment.
> Hugepage support is required for the large memory allocations used for
> packet buffers (the HUGETLBFS option must be enabled in the running
> kernel, as shown in the previous section). Hugepages improve performance
> because fewer pages are needed, and therefore fewer Translation Lookaside
> Buffer entries (TLBs, high-speed translation caches), which cuts the time
> to translate a virtual page address into a physical one. With the
> standard 4 KiB page size, the TLB miss rate would be high and would slow
> performance down.

## Options, by function

`scripts/check-kconfig.sh` checks all of these on the running kernel. It
reads `/proc/config.gz` or `/boot/config-$(uname -r)`.

| Option | Level | Why DPDK needs it |
|---|---|---|
| `CONFIG_HUGETLBFS`, `CONFIG_HUGETLB_PAGE` | required | Hugepage memory: mempools, descriptor rings, every DMA buffer. |
| `CONFIG_PROC_PAGE_MONITOR` | required (PA mode) | `/proc/self/pagemap` gives the physical address of each page. EAL needs it in IOVA-as-PA mode (UIO, or VFIO without IOMMU). Reading physical addresses there needs `CAP_SYS_ADMIN`. |
| `CONFIG_PCI` | required | Physical NICs. |
| `CONFIG_NUMA` | recommended | NUMA-aware allocation, `libnuma`, per-node hugepages. |
| `CONFIG_VFIO`, `CONFIG_VFIO_PCI`, `CONFIG_VFIO_IOMMU_TYPE1` | recommended | The `vfio-pci` driver: BAR mapping, DMA mapping through the IOMMU, MSI-X to eventfd. |
| `CONFIG_VFIO_CONTAINER`, `CONFIG_VFIO_GROUP` | recommended | The container/group interface (`/dev/vfio/vfio`, `/dev/vfio/<group>`) that EAL uses. Both default to `y`. With iommufd the container can also be emulated (`CONFIG_IOMMUFD_VFIO_CONTAINER`). |
| `CONFIG_IOMMUFD`, `CONFIG_VFIO_DEVICE_CDEV` | optional | The newer iommufd interface (`/dev/iommu`, `/dev/vfio/devices/vfioN`, kernel ≥ 6.6). |
| `CONFIG_VFIO_NOIOMMU` | optional | VFIO without an IOMMU (guests without a vIOMMU). There is no DMA protection, and the kernel is tainted. |
| `CONFIG_IOMMU_SUPPORT` + `CONFIG_INTEL_IOMMU` / `CONFIG_AMD_IOMMU` / `CONFIG_ARM_SMMU_V3` | recommended | The IOMMU hardware drivers. |
| `CONFIG_UIO`, `CONFIG_UIO_PCI_GENERIC` | fallback | `uio_pci_generic`. `igb_uio` is built from the separate dpdk-kmods repository. |
| `CONFIG_PCI_IOV` | SR-IOV | Creating VFs (`sriov_numvfs`). |
| `CONFIG_TUN` | exception path | The TAP PMD (`net_tap`), and virtio-user with vhost-net. |
| `CONFIG_VHOST_NET` | exception path | virtio-user + vhost-net, the recommended KNI replacement. |
| `CONFIG_XDP_SOCKETS`, `CONFIG_BPF_SYSCALL` | AF_XDP | The `net_af_xdp` PMD. |
| `CONFIG_PACKET` | AF_PACKET | The `net_af_packet` PMD. |
| `CONFIG_MLX5_CORE`, `CONFIG_MLX5_INFINIBAND`, `CONFIG_INFINIBAND_USER_ACCESS` | NVIDIA | The `mlx5` PMD works through the kernel driver and verbs (bifurcated). |
| `CONFIG_CPU_ISOLATION` | isolation | `isolcpus=` and housekeeping masks. |
| `CONFIG_NO_HZ_FULL` | isolation | `nohz_full=`: no scheduler tick on a CPU that runs a single task. |
| `CONFIG_RCU_NOCB_CPU` | isolation | `rcu_nocbs=`: RCU callbacks run elsewhere. |
| `CONFIG_CPUSETS` | isolation | cgroup cpusets (systemd `AllowedCPUs=`, isolated partitions). |
| `CONFIG_PREEMPT_RT` | optional | Real-time kernel, in mainline since 6.12. It gives deterministic latency to *other* tasks and changes nothing for a busy-polling lcore. |
| `CONFIG_HPET_MMAP` | optional | HPET from user space, only if DPDK is built with `-Duse_hpet=true`. The TSC is the normal time source. |

![What the kernel provides to a DPDK process](build/diagrams/ch09-vfio-stack.svg)

## Checking a kernel

```
$ scripts/check-kconfig.sh
  [info] kernel config: /boot/config-6.8.0-149-generic
  [ ok ] need CONFIG_HUGETLBFS=y  hugetlbfs, the memory of DPDK
  [ ok ] need CONFIG_HUGETLB_PAGE=y  huge page support
  [ ok ] need CONFIG_PROC_PAGE_MONITOR=y  /proc/self/pagemap ...
  [ ok ] want CONFIG_VFIO=y  VFIO framework (recommended user-space driver)
  [ ok ] want CONFIG_VFIO_PCI=m  vfio-pci driver
  ...
  [info] tune CONFIG_PREEMPT_RT is not set  (real-time kernel ...)
  [ ok ] every required option is set
```

The output above comes from a stock Ubuntu 22.04 kernel (6.8). Distribution
kernels enable everything except `PREEMPT_RT`. Some set `NO_HZ_FULL` or
`RCU_NOCB_CPU` without enabling them at boot, which is what the command
line is for.

## Building a kernel with the DPDK options

The fragment `config/kernel/dpdk.config` holds the whole list. Merge it
into the configuration of a kernel source tree:

```
$ cd linux-7.3
$ cp /boot/config-$(uname -r) .config          # start from the distribution
$ ./scripts/kconfig/merge_config.sh -m .config ../dpdk/config/kernel/dpdk.config
$ make olddefconfig                             # resolve dependencies
$ grep -E 'VFIO_PCI|HUGETLBFS|NO_HZ_FULL' .config
$ make -j"$(nproc)" bindeb-pkg                  # or: binrpm-pkg, or make && make modules_install install
```

Or option by option with the `scripts/config` helper:

```
$ ./scripts/config --file .config --enable HUGETLBFS --enable PROC_PAGE_MONITOR \
      --module VFIO_PCI --enable VFIO_NOIOMMU --enable NO_HZ_FULL --enable RCU_NOCB_CPU
$ make olddefconfig
```

````{.ini .listing}
# dpdk.config - kernel configuration fragment for a DPDK host.
#
# Merge into an existing .config (kernel source tree):
#   ./scripts/kconfig/merge_config.sh -m .config /path/to/dpdk.config
#   make olddefconfig
# or apply option by option:
#   ./scripts/config --file .config --enable HUGETLBFS --module VFIO_PCI ...
# Check a running kernel: scripts/check-kconfig.sh
#
# Distribution kernels (Debian, Ubuntu, Fedora, RHEL, SUSE) already enable
# everything below except the real-time and some isolation options.

# --- required ---------------------------------------------------------
CONFIG_PCI=y
CONFIG_HUGETLBFS=y
CONFIG_HUGETLB_PAGE=y
# /proc/self/pagemap: virtual -> physical translation, used in IOVA-as-PA mode
CONFIG_PROC_PAGE_MONITOR=y
CONFIG_NUMA=y

# --- user-space drivers: VFIO (recommended) -----------------------------
CONFIG_IOMMU_SUPPORT=y
CONFIG_INTEL_IOMMU=y
CONFIG_AMD_IOMMU=y
# arm64: CONFIG_ARM_SMMU_V3=y
CONFIG_VFIO=m
CONFIG_VFIO_PCI=m
CONFIG_VFIO_IOMMU_TYPE1=m
# Legacy container/group API, still used by DPDK (default y; with iommufd
# the container can also be provided by IOMMUFD_VFIO_CONTAINER)
CONFIG_VFIO_CONTAINER=y
CONFIG_VFIO_GROUP=y
# Only for guests without a virtual IOMMU (no DMA protection):
CONFIG_VFIO_NOIOMMU=y
# iommufd and the VFIO device cdev (/dev/vfio/devices/vfioN), kernel >= 6.6
CONFIG_IOMMUFD=m
CONFIG_VFIO_DEVICE_CDEV=y

# --- user-space drivers: UIO (fallback; igb_uio is out of tree: dpdk-kmods) ---
CONFIG_UIO=m
CONFIG_UIO_PCI_GENERIC=m

# --- SR-IOV, virtio, exception path ---------------------------------------
CONFIG_PCI_IOV=y
CONFIG_VIRTIO_PCI=y
CONFIG_TUN=m
CONFIG_VHOST_NET=m
CONFIG_PACKET=y
# AF_XDP PMD
CONFIG_BPF_SYSCALL=y
CONFIG_XDP_SOCKETS=y

# --- NVIDIA/Mellanox mlx5 PMD (bifurcated: kernel driver stays bound) -----
CONFIG_MLX5_CORE=m
CONFIG_MLX5_CORE_EN=y
CONFIG_INFINIBAND=m
CONFIG_INFINIBAND_USER_ACCESS=m
CONFIG_MLX5_INFINIBAND=m

# --- CPU isolation and latency ---------------------------------------------
CONFIG_CPU_ISOLATION=y
CONFIG_NO_HZ_FULL=y
CONFIG_RCU_NOCB_CPU=y
CONFIG_CPUSETS=y
CONFIG_HIGH_RES_TIMERS=y
# Optional: real-time preemption (mainline since 6.12)
# CONFIG_PREEMPT_RT=y
# Optional: HPET from user space (DPDK built with use_hpet=true)
# CONFIG_HPET_MMAP=y
````

# Kernel Command Line and Bootloaders

Some resources cannot be set up reliably after boot: large hugepage
reservations (memory fragments as soon as the system runs), CPU isolation
(the scheduler domains and the tick are set at boot), and the IOMMU mode.
They are given to the kernel on its command line. The firmware starts the
bootloader, and the bootloader passes that line to the kernel. The running
value is in `/proc/cmdline`.

![Boot chain: where each DPDK prerequisite is set](build/diagrams/ch05-boot-chain.svg)

![Sequence from power-on to the first packet](build/diagrams/seq-boot.svg)

## Hugepage reservation (slides 46-49)

> *Slide 46.* **Reserving hugepages for DPDK.** Hugepages can be reserved at
> run time, by writing the number of pages needed into the `nr_hugepages`
> file of the `/sys/kernel/` directory for a given page size (in
> kilobytes). On a single-node system, the command is (assuming 1024 pages
> of 2 MB are needed):
>
> `# echo 1024 > /sys/kernel/mm/hugepages/hugepages-2048kB/nr_hugepages`
>
> On a NUMA machine the command above usually spreads the hugepages evenly
> over all NUMA nodes (assuming each node has enough memory). Pages can also
> be reserved explicitly on each NUMA node with the `nr_hugepages` file under
> `/sys/devices/`:
>
> `# echo 1024 > /sys/devices/system/node/node0/hugepages/hugepages-2048kB/nr_hugepages`
>
> `# echo 1024 > /sys/devices/system/node/node1/hugepages/hugepages-2048kB/nr_hugepages`
>
> The `dpdk-hugepages.py` tool can be used to manage hugepages.

> *Slide 47.* Some kernel versions may not allow 1 GB pages to be reserved at
> run time, so reserving them at boot may be the only option. In most cases
> reserving hugepages at run time is fine. But when a large amount of
> physically contiguous memory is needed, reserving them at boot is better,
> because it avoids heavy fragmentation of physical memory. To reserve
> hugepages at boot, a parameter is passed on the kernel command line. For
> 2 MB pages, just pass the `hugepages` option; for example, to reserve
> 1024 pages of 2 MB: `hugepages=1024`. For other sizes, such as 1 GB pages,
> the size must be given explicitly, and it can also be set as the default
> hugepage size of the system. For example, to reserve 4 GB of hugepage
> memory as four 1 GB pages:
>
> `default_hugepagesz=1G hugepagesz=1G hugepages=4`

> *Slide 48.* On Intel architecture, the hugepage sizes a processor supports
> are given by its CPU flags: if `pse` is present, 2 MB pages are supported;
> if `pdpe1gb` is present, 1 GB pages are supported. On IBM Power, the
> supported sizes are 16 MB and 16 GB. For 64-bit applications, 1 GB pages
> are recommended when the platform supports them. On a two-socket NUMA
> system, the hugepages reserved at boot are usually split evenly between
> the two sockets (assuming enough memory on both).

> *Slide 49.* **Using hugepages with DPDK.** If secondary-process support is
> not needed, DPDK can use hugepages without any configuration thanks to the
> "in-memory" mode (see the EAL parameters). If secondary-process support is
> needed, hugepage mount points must exist. On modern Linux distributions a
> default mount point is provided by the system at `/dev/hugepages`. That
> mount point uses the default hugepage size set by the kernel parameters
> described above. To use other sizes, mount points must be created by hand
> for those sizes (for example 1 GB pages):
>
> `# mkdir /mnt/huge`
>
> `# mount -t hugetlbfs pagesize=1GB /mnt/huge`
>
> The mount point can be made permanent across reboots by adding a line to
> `/etc/fstab`.

***[2026 note]*** Corrections and additions:

- The mount command on the slide misses the `-o`:
  `mount -t hugetlbfs -o pagesize=1G nodev /mnt/huge`. The `/etc/fstab`
  line is `nodev /mnt/huge hugetlbfs pagesize=1G 0 0`, and a systemd
  `.mount` unit (`config/systemd/dev-hugepages1G.mount`) works the same
  way.
- **Arm64** with 4 KiB base pages supports 64 KiB, 2 MiB, 32 MiB and
  1 GiB hugepages. With 64 KiB base pages, the sizes are 2 MiB, 512 MiB and
  16 GiB. Check `ls /sys/kernel/mm/hugepages/`.
- Several sizes can be reserved at once:
  `hugepagesz=1G hugepages=16 hugepagesz=2M hugepages=2048`. Each
  `hugepages=` applies to the `hugepagesz=` before it.
- Recent kernels also accept a per-node form: `hugepages=0:8,1:8`. Check
  `Documentation/admin-guide/kernel-parameters.txt` of your kernel. On
  older kernels, set the split at boot with a systemd unit
  (`config/systemd/dpdk-hugepages.service`).
- `--in-memory` (or `--no-shconf` plus `--huge-unlink=always`) needs no
  mount point at all. EAL then uses `memfd_create()` with hugetlb flags.
- `scripts/setup-hugepages.sh` and `dpdk-hugepages.py` both do the run-time
  reservation:

```
# dpdk-hugepages.py --pagesize 1G --setup 8G       # reserve and mount
# dpdk-hugepages.py --show
Node Pages Size Total
0    4     1Gb  4Gb
1    4     1Gb  4Gb
Hugepages mounted on /dev/hugepages
# scripts/setup-hugepages.sh -s 2M -n 512 -N 0      # 512 x 2 MiB on node 0 only
```

## Parameter reference

All the parameters below are standard Linux parameters, documented in the
kernel tree (`Documentation/admin-guide/kernel-parameters.txt`). The
"typical value" column assumes a host with 8 CPUs, where CPUs 0-1 stay with
the system and CPUs 2-7 are dedicated to DPDK.

| Parameter | Typical value | Effect | Notes |
|---|---|---|---|
| `default_hugepagesz=` | `1G` | Default size for `/dev/hugepages` and `HugePages_*` in `/proc/meminfo` | Set it when only 1G pages are used. |
| `hugepagesz=` | `1G` / `2M` | Selects the size for the next `hugepages=` | |
| `hugepages=` | `8`, or `0:4,1:4` | Pages reserved at boot | Reserved early, so they are physically contiguous. |
| `hugetlb_free_vmemmap=` | `on` | Saves struct page memory for hugepages | Optional (`CONFIG_HUGETLB_PAGE_OPTIMIZE_VMEMMAP`). |
| `transparent_hugepage=` | `never` or `madvise` | THP policy | THP is not used by DPDK. `never` avoids khugepaged scans on isolated CPUs. |
| `intel_iommu=` | `on` | Enables VT-d | Many distributions already default to `on` (`CONFIG_INTEL_IOMMU_DEFAULT_ON`). |
| `amd_iommu=` | (on by default) | AMD-Vi | Use `amd_iommu=off` only to debug. |
| `iommu=` | `pt` | Passthrough for devices left to kernel drivers | VFIO devices still get translated (isolated) DMA. `pt` removes the IOMMU cost for the rest of the system. |
| `iommu.passthrough=` | `1` | Same as `iommu=pt` on arm64 (SMMU) | |
| `iommu.strict=` | `0` | Lazy IOTLB invalidation for kernel drivers | Optional, a performance/security trade-off. |
| `isolcpus=` | `managed_irq,domain,2-7` | Removes CPUs from scheduler load balancing (`domain`) and from managed IRQ affinity (`managed_irq`) | The modern form of isolation. DPDK pins its lcores explicitly, so the scheduler is never needed there. |
| `nohz_full=` | `2-7` | Stops the periodic tick on CPUs that run one task | Needs `CONFIG_NO_HZ_FULL`. Removes ~1000 interruptions per second per core. |
| `rcu_nocbs=` | `2-7` | Runs RCU callbacks on housekeeping CPUs | Implied by `nohz_full` on recent kernels. Harmless to state. |
| `rcu_nocb_poll` | (flag) | RCU offload threads poll instead of waking the CPU | Optional. |
| `irqaffinity=` | `0-1` | Default affinity of IRQs | Run `scripts/irq-affinity.sh 0-1` for IRQs that already exist. |
| `kthread_cpus=` | `0-1` | Where unbound kernel threads run | |
| `nosoftlockup` | (flag) | No soft-lockup detector | A polling lcore never sleeps. Without this, the detector can complain on CPUs that are not isolated. |
| `nmi_watchdog=` | `0` | Disables the NMI watchdog | It fires periodic NMIs on every CPU. |
| `nowatchdog` | (flag) | Disables both watchdogs | |
| `tsc=` | `reliable` | Skips TSC stability checks (clocksource watchdog) | Only on platforms with an invariant TSC (`constant_tsc nonstop_tsc`). |
| `processor.max_cstate=` / `intel_idle.max_cstate=` | `1` | Limits deep C-states | Lower wake-up latency for the cores that do sleep. It costs power. |
| `idle=` | `poll` | Never idle | Not recommended: very high power use. DPDK lcores already never idle. |
| `intel_pstate=` | `disable` / `passive` | P-state driver mode | Use it with `rte_power` or cpupower to pin frequencies. |
| `skew_tick=` | `1` | Offsets the ticks of CPUs | Fewer lock contentions on large systems (real-time tuning). |
| `numa_balancing=` | `disable` | No automatic NUMA page migration | Also `sysctl kernel.numa_balancing=0`. |
| `vfio.enable_unsafe_noiommu_mode=` | `1` | VFIO without an IOMMU | For VMs without a vIOMMU only. It taints the kernel. |
| `vfio-pci.ids=` | `8086:1592` | vfio-pci claims these devices at boot | Needs `vfio-pci` built in or loaded early (initramfs). |
| `modprobe.blacklist=` | `ixgbe` | Prevents a module from loading | Every port of that model is then lost to the kernel. |
| `pci=` | `realloc`, `assign-busses` | PCI resource allocation fixes | Sometimes needed for SR-IOV BARs on older BIOSes. |
| `pcie_aspm=` | `off` | Disables PCIe active-state power management | Removes link wake-up latency. It costs power. |
| `mitigations=` | (default) | CPU vulnerability mitigations | DPDK does no system calls on the fast path, so mitigations cost it little. Do not disable them on shared or exposed hosts. |
| `preempt=` | `none` / `full` | Preemption model (`CONFIG_PREEMPT_DYNAMIC`) | Mostly irrelevant for isolated pollers. |

A complete line for a two-socket host is in
`config/grub/grub.default.example`:

````{.bash .listing}
# /etc/default/grub - excerpt for a dedicated DPDK host
# (Debian/Ubuntu: then run "update-grub";
#  Fedora/RHEL without BLS: "grub2-mkconfig -o /boot/grub2/grub.cfg";
#  Fedora/RHEL with BLS: prefer "grubby --update-kernel=ALL --args=...")
#
# Machine: 2 sockets x 8 cores, SMT on (32 CPUs). Node 0 = CPUs 0-7,16-23.
# Housekeeping (system, IRQs, control plane): CPUs 0,16 and 8,24.
# DPDK lcores: 1-7,17-23 (node 0) and 9-15,25-31 (node 1).

GRUB_CMDLINE_LINUX="default_hugepagesz=1G hugepagesz=1G hugepages=16 \
hugepagesz=2M hugepages=2048 \
intel_iommu=on iommu=pt \
isolcpus=managed_irq,domain,1-7,9-15,17-23,25-31 \
nohz_full=1-7,9-15,17-23,25-31 rcu_nocbs=1-7,9-15,17-23,25-31 \
irqaffinity=0,8,16,24 \
processor.max_cstate=1 intel_idle.max_cstate=1 \
nosoftlockup nmi_watchdog=0 tsc=reliable \
transparent_hugepage=never"
````

![CPU partitioning: housekeeping CPUs and isolated DPDK lcores on the NUMA node of the NIC](build/diagrams/ch06-cpu-partition.svg)

## Setting the command line, bootloader by bootloader

`scripts/set-kernel-cmdline.sh` detects the bootloader and prints (or, with
`--apply`, runs) the commands below. A reboot is always needed.

**GRUB 2, Debian/Ubuntu/Arch.** Edit `/etc/default/grub`, then regenerate
`grub.cfg`:

```
# sed -i 's/^GRUB_CMDLINE_LINUX="\(.*\)"/GRUB_CMDLINE_LINUX="\1 default_hugepagesz=1G hugepagesz=1G hugepages=8 intel_iommu=on iommu=pt isolcpus=managed_irq,domain,2-7 nohz_full=2-7 rcu_nocbs=2-7 irqaffinity=0-1"/' /etc/default/grub
# update-grub                                   # Debian/Ubuntu
# grub-mkconfig -o /boot/grub/grub.cfg          # Arch and others
```

`GRUB_CMDLINE_LINUX` applies to every entry, including recovery.
`GRUB_CMDLINE_LINUX_DEFAULT` applies only to normal entries.

**GRUB 2 with BLS entries (Fedora, RHEL 8+, CentOS Stream, SUSE).** The
entries live in `/boot/loader/entries/*.conf`, and `grubby` edits them:

```
# grubby --update-kernel=ALL --args="default_hugepagesz=1G hugepagesz=1G hugepages=8 intel_iommu=on iommu=pt"
# grubby --update-kernel=ALL --remove-args="quiet"
# grubby --info=DEFAULT | grep args
```

On RHEL, the `cpu-partitioning` tuned profile writes the isolation
parameters for you (`config/tuned/cpu-partitioning-variables.conf`):

```
# dnf install tuned-profiles-cpu-partitioning
# echo "isolated_cores=2-7" > /etc/tuned/cpu-partitioning-variables.conf
# tuned-adm profile cpu-partitioning && reboot
```

**systemd-boot with kernel-install.** The command line is read from
`/etc/kernel/cmdline` when entries are generated:

```
# cat /etc/kernel/cmdline
root=UUID=... ro quiet default_hugepagesz=1G hugepagesz=1G hugepages=8 intel_iommu=on iommu=pt isolcpus=managed_irq,domain,2-7 nohz_full=2-7 rcu_nocbs=2-7 irqaffinity=0-1
# kernel-install add "$(uname -r)" /lib/modules/"$(uname -r)"/vmlinuz
```

With hand-written Type #1 entries, edit the `options` line
(`config/systemd-boot/dpdk.conf.example`). Pop!_OS uses
`kernelstub -a "intel_iommu=on"`.

**Unified Kernel Images (UKI).** The command line is a section of the
signed EFI binary (`.cmdline`), so the bootloader cannot change it. Rebuild
the UKI (`ukify build --cmdline @/etc/kernel/cmdline ...`, or
`dracut --uefi` / `kernel-install` with `layout=uki`). Alternatively, use
systemd-stub's signed command-line add-ons if your distribution supports
them. Under Secure Boot, an unsigned edit is ignored.

**U-Boot (Arm boards and DPUs).** U-Boot passes `bootargs`. With the
standard "distro boot", it is the `append` line of
`/boot/extlinux/extlinux.conf` (`config/uboot/extlinux.conf.example`).
Without extlinux, set it in the U-Boot shell:

```
=> setenv bootargs "${bootargs} default_hugepagesz=1G hugepagesz=1G hugepages=2 iommu.passthrough=1 isolcpus=managed_irq,domain,2-3"
=> saveenv
```

From Linux, `fw_printenv bootargs` and `fw_setenv` (u-boot-tools /
libubootenv) do the same, if `/etc/fw_env.config` describes where the
environment is stored.

**Raspberry Pi firmware.** The whole command line is the single line of
`/boot/firmware/cmdline.txt`. On a Raspberry Pi, DPDK can run with the
`af_packet`/`af_xdp` PMDs on the onboard Ethernet, or a PCIe NIC on a
CM4/Pi 5.

**Virtual machines and clouds.** The guest's own bootloader holds the line,
as above. In addition: give the VM a virtual IOMMU (QEMU
`-device intel-iommu,intremap=on,caching-mode=on` with q35) to use VFIO with
protection inside the guest. Otherwise use `vfio.enable_unsafe_noiommu_mode=1`
in the guest. Back guest memory with host hugepages
(`-object memory-backend-file,mem-path=/dev/hugepages,share=on`). On AWS,
Azure and GCP, follow the provider's DPDK guide (ENA, MANA/netvsc, gVNIC).

**kexec.** `kexec -l /boot/vmlinuz --initrd=/boot/initrd.img --append="$(cat /proc/cmdline) hugepages=8"`
loads a kernel with a new line, and `kexec -e` switches to it without
firmware POST. This is handy while tuning, but the reservation of large
hugepages is less reliable after a kexec, because memory may already be
fragmented.

## Verifying after reboot

```
$ cat /proc/cmdline
$ grep -E 'HugePages_(Total|Free)|Hugepagesize' /proc/meminfo
$ cat /sys/devices/system/node/node*/hugepages/hugepages-1048576kB/nr_hugepages
$ cat /sys/devices/system/cpu/isolated /sys/devices/system/cpu/nohz_full
$ ls /sys/kernel/iommu_groups | wc -l           # > 0 when the IOMMU is active
$ dmesg | grep -iE 'DMAR|IOMMU|AMD-Vi' | head
$ ps -eLo psr,comm | awk '$1 >= 2' | sort | uniq -c   # what still runs on CPUs 2-7
$ scripts/check-host.sh
```

On an isolated CPU, the last command should only show per-CPU kernel
threads (`cpuhp/N`, `migration/N`, `ksoftirqd/N`, `kworker/N:*`) and the
DPDK lcores once the application runs.

## What cannot be done from the command line

Some settings are runtime only, and the provided files apply them at boot:

| Setting | Where | File |
|---|---|---|
| IRQs that already exist | `/proc/irq/*/smp_affinity_list` | `scripts/irq-affinity.sh` |
| irqbalance | `IRQBALANCE_BANNED_CPULIST=2-7` | `/etc/default/irqbalance` |
| NUMA balancing, vmstat, watchdog mask | sysctl | `config/sysctl.d/80-dpdk.conf` |
| Per-node hugepage split | sysfs | `config/systemd/dpdk-hugepages.service` |
| vfio-pci binding at boot | modprobe options, softdep | `config/modprobe.d/dpdk-vfio.conf` |
| Service CPU affinity, capabilities | systemd unit | `config/systemd/dpdk-app.service` |

````{.ini .listing}
# /etc/sysctl.d/80-dpdk.conf - run-time knobs for a host with isolated cores.
# Apply: sysctl --system

# Do not migrate memory between NUMA nodes behind DPDK's back
kernel.numa_balancing = 0
# Fewer vmstat updates on isolated CPUs (seconds)
vm.stat_interval = 10
# Soft-lockup / NMI watchdogs only on housekeeping CPUs
kernel.watchdog_cpumask = 0-1
# No real-time throttling: a SCHED_FIFO poller may use 100 % of its CPU
# (only if DPDK threads are made real-time, which is rarely needed)
# kernel.sched_rt_runtime_us = -1
# Reserve 2 MiB pages at boot via sysctl (alternative to the command line)
# vm.nr_hugepages = 2048
````

# Building DPDK from Source

> *Slide 42.* Building the DPDK target from source.

> *Slide 43.* **Official GitHub.**
> `git clone https://github.com/DPDK/dpdk.git`. The DPDK GitHub
> organization holds a few other repositories related to the project (for
> example grout, dpdk-stable, etc.), but the main one is `dpdk/dpdk`.
> Official development (patch submission, review, etc.) happens mainly
> through the mailing list and the project's Git tools, not only through
> GitHub pull requests as in many other open-source projects. For the
> "official" link hosted by the project (which often redirects to tags and
> archives): `https://core.dpdk.org/` provides sources, documentation and
> downloads.

***[2026 note]*** The reference repository is `https://dpdk.org/git/dpdk`
(GitHub is a mirror). Stable releases are in `dpdk-stable`
(`https://dpdk.org/git/dpdk-stable`, tags `v25.11.1`...). Tarballs are at
`https://fast.dpdk.org/rel/`. Patches go to `dev@dpdk.org` with
`git send-email`, and are tracked in Patchwork (`patches.dpdk.org`). CI
results appear there too.

## Build dependencies

| Need | Debian/Ubuntu | Fedora/RHEL |
|---|---|---|
| Compiler, Meson, Ninja | `build-essential meson ninja-build pkg-config` | `gcc meson ninja-build pkgconf` |
| Python tools (build scripts, `dpdk-pmdinfo.py`) | `python3 python3-pyelftools` | `python3 python3-pyelftools` |
| NUMA | `libnuma-dev` | `numactl-devel` |
| Optional: pcap PMD, dumpcap | `libpcap-dev` | `libpcap-devel` |
| Optional: AF_XDP PMD | `libxdp-dev libbpf-dev` | `libxdp-devel libbpf-devel` |
| Optional: mlx5 | `rdma-core libibverbs-dev` | `rdma-core-devel` |
| Optional: crypto | `libipsec-mb-dev`, `libssl-dev` | `intel-ipsec-mb-devel`, `openssl-devel` |
| Optional: telemetry JSON in some apps, compression | `libjansson-dev`, `libarchive-dev`, `zlib1g-dev` | `jansson-devel`, `libarchive-devel`, `zlib-devel` |

Or just use the distribution packages (`apt install dpdk dpdk-dev`,
`dnf install dpdk dpdk-devel dpdk-tools`). They are LTS releases (Debian 13:
24.11). The rest of this chapter builds from source.

> *Slide 50.* **Download and unpack.** Start by unpacking the archive and
> entering the unpacked DPDK source directory:
>
> `$ tar xJf dpdk-<version>.tar.xz`
>
> `$ cd dpdk-<version>`
>
> DPDK is made of several directories, including: `doc` (DPDK
> documentation), `license` (DPDK license information), `lib` (source code
> of the DPDK libraries), `drivers` (source code of the DPDK poll-mode
> drivers), `app` (source code of DPDK applications, automated tests),
> `examples` (source code of DPDK sample applications), `config`,
> `buildtools` (framework-related scripts and configuration), `usertools`
> (utility scripts for end users of DPDK applications), `devtools` (scripts
> for DPDK developers), `kernel` (kernel modules needed by some operating
> systems).

***[2026 note]*** In 25.11, `kernel/` only holds FreeBSD modules
(`contigmem`, `nic_uio`) and Linux UAPI headers. No Linux kernel module is
built any more.

> *Slide 51.* **Configuring DPDK.** To configure a DPDK build, use:
>
> `$ meson setup <options> build`
>
> where "build" is the desired build directory and "<options>" can be empty
> or contain any of the Meson- or DPDK-specific build options described
> later. The configuration ends with a summary of the DPDK libraries and
> drivers to build and install, and the reason each one was disabled. This
> helps, for example, to spot the packages missing for a driver. Once
> configured, to build and install DPDK system-wide:
>
> `$ cd build`
>
> `$ ninja`
>
> `$ sudo meson install`
>
> `$ sudo ldconfig`
>
> The last two commands must usually be run as root. The meson install step
> copies the built objects to their final system-wide locations, and the
> last step makes the dynamic loader `ld.so` update its cache to see the new
> objects. On some Linux distributions, such as Fedora or Red Hat, paths in
> `/usr/local` are not in the default loader paths. On those distributions,
> `/usr/local/lib` and `/usr/local/lib64` must be added to a file in
> `/etc/ld.so.conf.d/` before running `ldconfig`.

The full sequence used by `docker/Dockerfile` for this document:

```
$ curl -fsSLO https://fast.dpdk.org/rel/dpdk-25.11.1.tar.xz
$ tar xf dpdk-25.11.1.tar.xz && cd dpdk-stable-25.11.1
$ meson setup build -Dplatform=generic -Dbuildtype=release \
      -Denable_drivers=bus/pci,bus/vdev,mempool/ring,net/null,net/tap,net/pcap,net/ice,net/iavf \
      -Dexamples=helloworld,skeleton,l2fwd
$ ninja -C build
# ninja -C build install && ldconfig
$ pkg-config --modversion libdpdk
25.11.1
```

## Configuration options (slides 52-54)

> *Slides 52-54 (tables).* `buildtype`: sets the build type (optimization,
> debug symbols...); e.g. `meson setup -Dbuildtype=debug build` or
> `meson configure -Dbuildtype=debug`; default `debugoptimized`, can switch
> to a pure debug build. General Meson options: all the generic options of
> the Meson tool used by DPDK (paths, warnings, optimization...), set with
> `meson configure` in the build directory; see the Meson documentation
> ("built-in options"). `platform`: chooses a global configuration profile
> (CPU flags, DPDK options...); `-Dplatform=native`, `-Dplatform=generic`,
> `-Dplatform=<SoC>`; it drives the configuration of other options depending
> on the platform. `platform=native`: adapts the configuration to the build
> machine ("native" profile); automatically sets the CPU instruction set in
> native mode. `platform=generic`: a generic configuration compatible with
> all machines of the same architecture; targets a minimal common
> instruction set for portability. `platform=<SoC>`: optimizes for a given
> Arm SoC (e.g. `-Dplatform=thunderx`); the list of SoCs is defined in the
> `socs` dictionary of `config/arm/meson.build`. `cpu_instruction_set`:
> explicitly sets the CPU instruction set used for the build (x86, Power,
> etc.); e.g. `meson configure -Dcpu_instruction_set=corei7`; on
> x86/Power it lets you target `march`, `mcpu`, `mtune`; not recommended
> alone on Arm. `max_lcores`: maximum number of lcores DPDK can use, e.g.
> `meson setup -Dmax_lcores=256 build`; adapts DPDK to platforms with many
> logical cores. `examples`: list of example applications to build
> automatically with DPDK, e.g. `meson setup -Dexamples=l2fwd,l3fwd build`;
> several values separated by commas, also managed later through
> `meson configure -Dexamples=...`. `examples=all`: builds every example
> compatible with the current system; Meson checks the dependencies and
> only adds the examples that can be built to the Ninja targets.

The options of DPDK 25.11 (`meson_options.txt`), with the ones that matter
in practice first:

| Option | Default | Use |
|---|---|---|
| `platform` | `native` | `generic` for binaries that must run on other machines (packaging, containers), or an Arm SoC name (`cn10k`, `bluefield3`, `graviton3`...). |
| `cpu_instruction_set` | `auto` | Overrides `-march` (e.g. `x86-64-v3` for AVX2 hosts). |
| `buildtype` (Meson) | `release` in examples, `debugoptimized` by default | `debug` for development. Add `-Db_sanitize=address` for ASan. |
| `enable_drivers` / `disable_drivers` | all | Lists with wildcards (`net/*`, `crypto/qat`). They shrink build time a lot. |
| `enable_libs` / `disable_libs` | all | Optional libraries only. Core libraries cannot be disabled. |
| `enable_apps` / `disable_apps` | all | e.g. `-Denable_apps=test-pmd,dumpcap,proc-info`. |
| `examples` | none | `all`, or a list. |
| `max_lcores` | `default` (128 on x86) | `detect` uses the build machine. Raise it for 192-core hosts. |
| `max_numa_nodes` | `default` (32) | |
| `max_ethports` | 32 | Raise it for many VFs or representors. |
| `pkt_mbuf_headroom` | 128 | Room in front of packet data for encapsulation. |
| `enable_iova_as_pa` | `true` | `false` removes the `buf_iova` field from mbufs (IOVA-as-VA only, saves cycles). |
| `mbuf_refcnt_atomic` | `true` | `false` when mbufs are never shared between lcores. |
| `enable_stdatomic` | `false` | Use C11 `<stdatomic.h>` instead of GCC builtins (needed for MSVC). |
| `enable_trace_fp` | `false` | Fast-path trace points (cost on every burst). |
| `use_hpet` | `false` | HPET timer support. |
| `tests` | `true` | Builds `dpdk-test` (unit tests). |
| `developer_mode` | auto (on in a git checkout) | Extra warnings as errors. |
| `enable_docs` | `false` | Builds the HTML guides (sphinx, doxygen). |
| `ibverbs_link` | `shared` | `dlopen` lets mlx PMD binaries run without rdma-core installed. |

```
$ meson configure build | less        # every option with its current value
$ meson configure build -Dbuildtype=debug -Dexamples=l3fwd && ninja -C build
```

## Building an application against DPDK

DPDK installs a `libdpdk.pc` file, and applications build with
pkg-config. The Makefile of the C examples (in Annex H) does exactly this:

```
$ cc -O3 $(pkg-config --cflags libdpdk) app.c -o app $(pkg-config --libs libdpdk)
$ cc -O3 $(pkg-config --cflags libdpdk) app.c -o app $(pkg-config --static --libs libdpdk)   # static
```

`--cflags` contains `-include rte_config.h` and the `-march` that DPDK was
built with. An application must be compiled for the same instruction set,
because many fast-path functions are inline. With shared libraries, PMDs
are loaded at run time from the driver directory
(`<libdir>/dpdk/pmds-26.0/`), so new drivers need no relinking. A static
binary contains the drivers it was linked with.

With Meson, `dependency('libdpdk')` is enough (`examples/c/meson.build`).
For cross-compiling to arm64, DPDK provides cross files:
`meson setup build --cross-file config/arm/arm64_armv8_linux_gcc`.

# Migrating an Existing Application

> *Slide 55.* Migrating an existing application.

> *Slide 56.* **Clarifying the scope of the migration.** To migrate a
> classic socket application to DPDK, in practice you must rewrite the whole
> data plane and change model (kernel → user-space PMD). The realistic
> approach is therefore a progressive migration by layers, not a simple
> refactoring of the `socket()` calls. DPDK only replaces the data plane
> (packet I/O, parsing, forwarding), not the business logic nor the control
> plane (REST, CLI, etc.). The `socket()`/`send()`/`recv()` calls disappear
> from the data plane and are replaced by `rte_eth_rx_burst()` /
> `rte_eth_tx_burst()` on NICs bound to DPDK. Ideally, identify a "network
> I/O" module in your application and replace it with a DPDK implementation,
> keeping the internal interfaces as unchanged as possible.

> *Slide 57.* **Prepare the DPDK environment.** Before touching the
> application code: choose and validate a compatible NIC, bind the DPDK
> driver (vfio-pci or uio), and reserve hugepages correctly. Build DPDK and
> an example (l2fwd, testpmd) and check that you reach the expected
> throughput on your machine.

> *Slide 58.* **Extract and isolate the existing data plane.** In the current
> socket application, find the main network loop (often
> `epoll()`/`select()`/`poll()`, or `recvfrom()`/`sendto()` in a thread).
> Isolate the parts: parsing/protocol (L2/L3/L4 or application), decision
> (routing, ACL, LB, etc.), and I/O (network system calls). Goal: turn the
> loop into three separate blocks, `receive() -> process() -> send()`, so
> that only `receive()`/`send()` are replaced by DPDK.

> *Slide 59.* **Design the target DPDK architecture.** Choose a model:
> single-core run-to-completion, one loop RX → processing → TX on a single
> lcore; or a multi-core pipeline, one RX core, one or more processing
> cores, one TX core, communicating through `rte_ring`. For a direct
> migration of a socket application, a first port in run-to-completion on
> 1-2 cores is often simpler, and you can move to a pipeline later.

> *Slide 60.* **Implement a minimal DPDK skeleton.** Create a new binary or
> reorganize: 1) EAL initialization (`rte_eal_init`) with cores and
> hugepages; 2) creation of an mbuf mempool for packets; 3) Ethernet port
> configuration: `rte_eth_dev_configure`, `rte_eth_rx_queue_setup`,
> `rte_eth_tx_queue_setup`, `rte_eth_dev_start`; 4) processing loop:
> `rte_eth_rx_burst(port, queue, pkts, BURST)`; for each mbuf, call the
> existing business logic (adapted to DPDK buffers); `rte_eth_tx_burst()` to
> send the packets back. At this point you have a "DPDK hello world" that can
> roughly replace the `recv()`/`send()` flow.

> *Slide 61.* **Adapt parsing and protocol logic.** In the socket
> application you work on `char *buf` buffers filled by `recv()`. With
> DPDK, you get a `struct rte_mbuf *m`. The data pointer is
> `rte_pktmbuf_mtod(m, void *)` and the length `rte_pktmbuf_data_len(m)`
> (or `pkt_len`). So: adapt the parsing functions to work on these buffers
> (or wrap them in an internal `packet_view` API that abstracts DPDK), and
> manage the header offsets yourself (Ethernet/IP/TCP/UDP) instead of
> letting the kernel parse and hand you only the payload. If your
> application is purely L7 (HTTP, etc.), it may be better to keep the TCP
> stack...

***[2026 note]*** Two details matter when moving from `char *buf`:

1. **Segments.** `data_len` is the length of the *first segment*, and
   `pkt_len` is the whole packet. With jumbo frames, `RTE_ETH_RX_OFFLOAD_SCATTER`
   or LRO, a packet is a chain (`m->next`), so read it with
   `rte_pktmbuf_read(m, off, len, buf)`. That function returns a pointer
   into the mbuf when the bytes are contiguous, and copies them otherwise.
2. **Lifetime.** A pointer into an mbuf is valid until the mbuf is sent or
   freed. After `rte_eth_tx_burst()` the NIC owns it. The C++ (`Burst`) and
   Rust (`Burst::tx(&mut self)`) wrappers of chapter 20 encode that rule in
   types.

> *Slide 62.* **Replace connection/session handling.** With BSD sockets the
> kernel handles TCP connections, states, retransmissions, congestion,
> session tables, timeouts, the 4-tuple, etc. In pure DPDK you must either
> implement your own session handling (hash table keyed by the 5-tuple,
> application state, timers) for firewall-, LB- or "stateless TCP"-type
> applications; or integrate a user-space TCP stack (mTCP, F-Stack,
> Seastar, etc.) that runs on top of DPDK. This is where the migration gets
> heavy: a classic HTTP/TCP application becomes, in practice, a project with
> a full user-space TCP stack if you want to stay full-bypass.

`examples/c/07-session-table.c` (chapter 19) is the first option: an
`rte_hash` keyed by the normalized 5-tuple, bulk lookups per burst, and
aging of idle sessions.

> *Slide 63.* **Ensure interoperability with the kernel (if needed).** If
> your application must keep talking to classic processes (kernel sockets):
> use KNI, the TAP PMD or the PCAP PMD to re-inject some flows into the
> kernel stack; or dedicate one NIC to DPDK and a separate NIC (or a VF) to
> the rest of the system. This allows a progressive migration: some flows
> go through DPDK, others keep using the kernel stack.

***[2026 note]*** KNI no longer exists. Use virtio-user/vhost-net, TAP,
AF_XDP or a bifurcated driver (chapter 18 and `10-exception-path.c`).

> *Slide 64.* **Threads, CPUs and NUMA.** A classic socket application
> relies on the Linux scheduler. With DPDK: you set your threads/lcores
> through CPU masks, `rte_lcore_foreach()`, `rte_eal_remote_launch()`; you
> pin the threads on dedicated cores and make sure the mempools and queues
> are on the right NUMA node. So remove the `pthread_create()` calls that
> handled blocking I/O and replace them with the DPDK lcore model.

***[2026 note]*** The iteration macros are `RTE_LCORE_FOREACH(i)` and
`RTE_LCORE_FOREACH_WORKER(i)`. Non-EAL threads (for example a control-plane
thread created with `pthread_create`) can still call most DPDK functions.
`rte_thread_register()` gives them an lcore id, which they need for
mempool caches. `rte_thread_create_control()` creates named control threads
whose affinity follows the EAL's control CPU set.

> *Slide 65.* **Test and compare.** To validate the migration, measure
> pps/latency with the old version (sockets) and the new one (DPDK) under
> synthetic traffic (TRex, pktgen, testpmd). Check stability (no drops, no
> mbuf leaks, no CPU starvation). The benefit of DPDK shows mainly beyond a
> few million packets per second, or with very strict latency constraints.

A leak check that costs nothing: `rte_mempool_in_use_count(pool)` must
come back to the number of mbufs held by the RX rings when traffic stops.
The C++ `fwd` example prints it every second.

# Detaching a NIC from the Kernel

> *Slide 66.* How to isolate a NIC from the kernel.

> *Slide 67.* By default your NIC uses a kernel driver (e.g. ixgbe, i40e,
> mlx5_core). To use it with DPDK you must "detach" it from the kernel and
> bind it to vfio-pci or uio_pci_generic. Check the state of the NICs:
>
> ```
> $ sudo dpdk-devbind.py --status
> Network devices using kernel driver
>   0000:04:00.0 '82599ES 10-Gigabit' if=eth1 drv=ixgbe
> Network devices not managed by kernel
>   (empty for now)
> ```
>
> Load the vfio-pci driver (recommended): `$ sudo modprobe vfio-pci`. If the
> IOMMU is disabled:

> *Slide 68.*
>
> ```
> $ sudo modprobe vfio enable_unsafe_noiommu_mode=1
> ```
>
> Bind the NIC with dpdk-devbind.py:
>
> ```
> $ sudo dpdk-devbind.py --bind=vfio-pci 0000:04:00.0
> Network devices using DPDK-compatible driver
>  0000:04:00.0 '82599ES 10-Gigabit' drv=vfio-pci
> ```
>
> The NIC no longer has a Linux interface (no more eth1). Another solution,
> disabling the IRQs: `/etc/modprobe.d/blacklist-ixgbe.conf` containing
> `blacklist ixgbe`. Unbind (to give it back to the kernel):
> `$ sudo dpdk-devbind.py --bind=ixgbe 0000:04:00.0`.

***[2026 note]*** Corrections and details:

- The option is `--status` (two hyphens). The slide shows a typographic
  dash.
- Bring the interface down first (`ip link set eth1 down`).
  `dpdk-devbind.py` refuses to unbind an interface that has active routes,
  unless you add `--force`. Never bind the interface you are logged in
  through.
- Blacklisting the module does not "disable IRQs". It keeps the kernel
  driver from loading at all, so *every* port of that model is lost to the
  kernel. `driver_override` binds one device only.
- **mlx5 (NVIDIA)**: do *not* bind anything. The PMD works alongside
  `mlx5_core` (bifurcated model). Just pass `-a 0000:01:00.0` to the
  application.
- To make the binding persistent: `driverctl set-override 0000:04:00.0 vfio-pci`
  (driverctl package, applied by udev at every boot), or
  `config/modprobe.d/dpdk-vfio.conf` (`options vfio-pci ids=...` plus
  `softdep`).
- **IOMMU groups.** VFIO grants access per group. Every device of the group
  must be bound to vfio-pci (or to no driver). Check
  `ls /sys/bus/pci/devices/0000:04:00.0/iommu_group/devices`.

![NIC driver states and transitions](build/diagrams/ch09-nic-binding.svg)

What `dpdk-devbind.py` does is plain sysfs. `scripts/bind-nic.sh` does it
step by step, with safety checks:

![Sequence: handing a NIC to DPDK with VFIO](build/diagrams/seq-vfio-bind.svg)

```
# scripts/bind-nic.sh status
BDF            ID          DRIVER           NUMA   INTERFACE
0000:04:00.0   8086:10fb   ixgbe            0      eth1
# ip link set eth1 down
# scripts/bind-nic.sh bind 0000:04:00.0
0000:04:00.0: ixgbe -> vfio-pci
IOMMU group 27: 0000:04:00.0
# scripts/bind-nic.sh unbind 0000:04:00.0
0000:04:00.0: -> ixgbe (was ixgbe)
```

Run as non-root: VFIO needs read/write access to `/dev/vfio/<group>`, plus
`CAP_IPC_LOCK` (or a large `RLIMIT_MEMLOCK`) to pin hugepages for DMA.
Access to the hugepage mount is needed too. `config/systemd/dpdk-app.service`
shows the capabilities and limits. A udev rule such as
`SUBSYSTEM=="vfio", GROUP="dpdk", MODE="0660"` gives the group node to a
service account.

**UIO instead of VFIO.** `uio_pci_generic` (in the mainline kernel) or
`igb_uio` (dpdk-kmods) map the BARs through `/dev/uioN` with no IOMMU
protection. A bug or a malicious packet path can then make the NIC DMA
anywhere in memory. They also need IOVA-as-PA mode (physical addresses
from `/proc/self/pagemap`, root only). Use them only when VFIO is
impossible.

![Device access from user space: BARs, config space, UIO maps](build/diagrams/ch20-kernel-path.svg)

# A 100 Mpps Reference Architecture

> *Slide 69.* **High-performance reference architecture (100 Mpps).**
> Core 1: RX → classify → distribute. Cores 2-5: worker cores (NAT,
> firewall, L7 parsing). Core 6: TX aggregator. Core 0: management (stats,
> health).

***[2026 note]*** The budget explains the design. 100 Mpps on one RX core
leaves 10 ns per packet, about 30 cycles at 3 GHz. That is enough to move
mbuf pointers into rings, and nothing more. In practice:

- **Let the NIC distribute**, not a core. RSS or rte_flow spreads flows over
  N queues, and each worker polls its own queue (run-to-completion, chapter
  14). This removes the RX core bottleneck and the ring hop. The software
  distributor (`rte_distributor`) is only for NICs that cannot steer the
  way you need.
- **One TX queue per worker**, rather than a TX aggregator core: TX queues
  are cheap, and the aggregator would add a ring hop and a second bottleneck.
- **Keep core 0 for the OS** and put management on the main lcore, or on a
  control thread on a housekeeping CPU.
- 100 Mpps of 64-byte frames is 67 Gbit/s, so a single 100G port at 64 bytes
  needs 148.8 Mpps. Mellanox and Intel report 100-200 Mpps for `testpmd` io
  forwarding on 8-16 cores of a recent server. Each release publishes its
  results in the per-NIC performance reports at `core.dpdk.org/perf-reports/`.

![The time budget per packet at line rate](build/diagrams/ill-line-rate.svg)

# The EAL, Core of the Framework

> *Slide 70.* DPDK EAL: the core of the framework.

> *Slide 71.* **EAL (Environment Abstraction Layer).** The EAL is in charge
> of memory reservation: 2 MB or 1 GB hugepages, NUMA-aware mapping,
> DMA-coherent memory. Example configuration:
>
> `$ echo 4096 > /sys/kernel/mm/hugepages/hugepages-2048kB/nr_hugepages`
>
> `$ mount -t hugetlbfs nodev /mnt/huge`

The EAL hides the operating system from the rest of DPDK. It also runs on
FreeBSD and Windows. `rte_eal_init()` is the first call of every
application, and it does most of the work you would otherwise write
yourself:

![What rte_eal_init() does, in order](build/diagrams/seq-eal-init.svg)

1. **Parse the EAL arguments** (everything before `--`) and return how many
   it consumed. The application then parses the rest.
2. **Choose the process type**: primary or secondary (`--proc-type`).
   Secondaries attach to the shared memory of a running primary, which is
   how `dpdk-proc-info`, `dpdk-pdump` and `dpdk-dumpcap` work.
3. **Set up the runtime directory**, `/var/run/dpdk/<file-prefix>/` for root
   or `$XDG_RUNTIME_DIR/dpdk/<prefix>/` otherwise. It holds the shared
   configuration, the memory segment list (fbarray) files, the multi-process
   socket (`mp_socket`) and the telemetry socket.
4. **Detect CPUs and NUMA nodes** and build the lcore table from `-l`/
   `--lcores`.
5. **Scan the buses** (PCI, vdev, auxiliary, vmbus, fslmc...). Devices are
   matched against the allow (`-a`) or block (`-b`) lists.
6. **Choose the IOVA mode.** VA when every device and the IOMMU allow it,
   PA otherwise. `--iova-mode` forces it.
7. **Set up memory**: find the hugepage sizes and mount points, reserve
   virtual address space for each memseg list, map `-m`/`--numa-mem`
   hugepages up front (or none, with dynamic memory), and register the
   DMA mappings with VFIO.
8. **Start the service threads**: interrupt thread (`dpdk-intr`), multi-
   process thread (`dpdk-mp-msg`), telemetry (`dpdk-telemet-v2`).
9. **Probe the devices**: each matched device is handed to its driver (PMD).
10. **Launch worker threads** pinned to their CPUs, which then wait for
    `rte_eal_remote_launch()`.

## Hugepages and the TLB (slide 72)

> *Slide 72.* **Hugepages: 2 MB or 1 GB.** Hugepages are large memory pages
> used by the Linux kernel. Linux normally uses 4 KB pages, but for
> demanding applications (DPDK, databases, VMs...) this becomes inefficient.
> DPDK prefers hugepages for several reasons. Why 2 MB or 1 GB? Linux
> supports several sizes: 2 MB (standard hugepages) and 1 GB (gigapages).
> Benefits for DPDK: fewer pages → fewer entries in the page table → fewer
> TLB misses; better DMA performance.

Each TLB entry maps one page, whatever its size. A recent x86 core has
about 1500-3000 second-level TLB entries. With 4 KiB pages, they cover a
few MiB: less than the packet buffers of a single port. With 1 GiB pages, a
few entries cover all DPDK memory, so address translation never misses.
The second gain is for DMA. The NIC needs physical (IOVA) addresses, and
a hugepage is physically contiguous, so one hugepage holds many mbufs that
are DMA-contiguous.

![Memory covered by the TLB, by page size](build/diagrams/ill-tlb-reach.svg)

## NUMA (slides 73-78)

> *Slide 73.* **NUMA-aware mapping.** Modern processors have several NUMA
> (Non-Uniform Memory Access) nodes. Each node includes CPU cores, a memory
> controller, and its own local RAM. NUMA-aware mapping means DPDK allocates
> memory according to the NUMA node of the CPU that will process the
> traffic. Why? A CPU accessing its local memory is much faster, and it
> limits cross-node accesses (cross-NUMA), which increase latency.

> *Slide 74.* **NUMA: principle and architecture.** A memory architecture
> used on multi-core / multi-socket servers. Memory is physically
> distributed across NUMA nodes. Each NUMA node = 1 CPU (or socket), its
> cores, and its local memory. Memory access: local memory → fast access;
> remote memory (another node) → slower (more latency, less bandwidth). Why
> NUMA? Scalability (many cores).

> *Slide 75.* **NUMA: impact and good practices.** Performance impact:
> remote memory access = +30 % to +100 % latency! Bad CPU/memory affinity →
> a massive performance loss. Critical for DPDK, databases, virtualization,
> HPC. Good practices: bind threads to a CPU (CPU pinning), allocate memory
> on the local node, avoid sharing memory between nodes. Linux tools:
> `numactl --hardware`, `numactl --cpunodebind=0 --membind=0 ./app`,
> `lscpu | grep NUMA`. A well-mastered NUMA = maximum performance. One core
> ↔ one queue ↔ local memory (DPDK).

> *Slides 76-78 (figures).* From UMA to NUMA: in UMA, all CPUs share one
> memory controller through a common bus; in NUMA, each socket has its own
> memory controller and they are linked by a point-to-point interconnect
> (QPI/UPI on Intel, Infinity Fabric on AMD). Slide 77: with
> "node interleaving" enabled in the BIOS, memory is interleaved across
> nodes at cache-line granularity and the OS sees a single node (SUMA,
> sufficiently uniform memory access): simpler, but every access is on
> average half remote.

***[2026 note]*** What matters in practice is the *PCIe* NUMA node: the NIC
is attached to one socket's root complex. The NIC's DMA writes, its
descriptors and the cores that poll it should all be on that node:

```
$ cat /sys/bus/pci/devices/0000:17:00.0/numa_node        # -1 = single node or unknown
0
$ lscpu -e=CPU,NODE,SOCKET,CORE | head                    # CPUs of node 0
$ numactl --hardware                                      # nodes, memory, distances
node distances:
node   0   1
  0:  10  21
  1:  21  10
```

Today, a single socket is often split into several NUMA nodes too: AMD EPYC
NPS2/NPS4 and Intel SNC2/SNC4 (sub-NUMA clustering). Then the "right" node
is smaller than a socket. In DPDK, `rte_eth_dev_socket_id(port)` returns
the node of a port, and every allocation function takes a `socket_id`:
`rte_pktmbuf_pool_create(..., socket)`, `rte_eth_rx_queue_setup(..., socket, ...)`,
`rte_malloc_socket()`, `rte_ring_create(..., socket, ...)`. EAL `--numa-mem`
(alias `--socket-mem`) reserves memory per node, for example
`--numa-mem=2048,0` (2 GiB on node 0, nothing on node 1). The examples of
chapter 19 use `port_socket()` in `common.h` for this.

![EAL memory: hugepages, memseg lists, heaps, memzones, mempools and mbufs](build/diagrams/ch11-memory.svg)

## DMA-coherent memory (slides 79-80)

> *Slide 79.* **DMA-coherent memory.** DMA (Direct Memory Access) lets the
> network card (NIC) read/write RAM directly, without going through the CPU
> (it frees the motherboard data bus). DMA-coherent memory means: a memory
> area where the CPU and the NIC see the same version of the data, the
> hardware does not need cache flushes/invalidations, and CPU ↔ NIC
> synchronization is immediate. This memory must be: physically contiguous,
> non-paged, DMA-safe. This is why DPDK uses hugepages + the EAL allocator.
> In DPDK, DMA memory is used heavily for: RX/TX descriptors, ring buffers,
> mbufs.

> *Slide 80 (figure).* Direct Memory Access: the device masters the bus and
> transfers data between its own buffers and RAM, while the CPU only
> programs the transfer and gets a notification at the end.

***[2026 note]*** Three refinements:

- **"Coherent"** comes from the hardware. On x86 and on server-class Arm,
  PCIe DMA is cache-coherent: the NIC's writes snoop (or update) the CPU
  caches. Intel DDIO even writes incoming packets directly into the
  last-level cache. On some embedded SoCs DMA is not coherent, and the PMD
  must handle it. DPDK uses `rte_io_wmb()` / `rte_io_rmb()` barriers
  between writing a descriptor and ringing the doorbell register.
- **"Physically contiguous"** is no longer required with an IOMMU. In
  IOVA-as-VA mode, VFIO programs the IOMMU so that DPDK's *virtual*
  addresses are also the device's addresses (IOVA). Any memory, even
  4 KiB pages with `--no-huge`, then looks contiguous to the NIC. The
  `rte_mbuf::buf_iova` field holds the address the NIC must use.
- **"Non-paged"** means pinned: VFIO pins every page it maps for DMA. This
  is why the process needs `CAP_IPC_LOCK` or a large `RLIMIT_MEMLOCK`.

```c
/* The three memory APIs, from the lowest level to the highest. */
const struct rte_memzone *mz = rte_memzone_reserve_aligned("my_ring", 1 << 20,
        rte_socket_id(), RTE_MEMZONE_IOVA_CONTIG, RTE_CACHE_LINE_SIZE);
/* mz->addr is the virtual address, mz->iova the bus address for the device */

void *p = rte_zmalloc_socket("table", 64 << 20, RTE_CACHE_LINE_SIZE, numa_node);
rte_iova_t iova = rte_malloc_virt2iova(p);      /* only if you DMA to it */
rte_free(p);

struct rte_mempool *mp = rte_pktmbuf_pool_create("pkts", 8191, 256, 0,
        RTE_MBUF_DEFAULT_BUF_SIZE, numa_node);  /* objects + per-lcore caches */
```

## lcores (slide 81)

> *Slide 81.* **EAL: lcore management.** DPDK does not create classic
> threads. It uses an abstract lcore system: lcore0 = master, lcore1..n =
> workers, mapped via CPU masks. Example:
> `$ dpdk-app -l 1,2,3 --socket-mem=1024,1024`

***[2026 note]*** EAL does create POSIX threads (one per worker lcore,
named `dpdk-worker<N>`), and pins each of them to its CPU. An *lcore* is
the EAL's id for such a thread. The terms changed in 20.11: *main* lcore
and *worker* lcores (`--main-lcore`, `RTE_LCORE_FOREACH_WORKER`,
`rte_get_main_lcore()`). The main lcore is the first one of `-l`, unless
`--main-lcore` says otherwise. It runs `main()` after `rte_eal_init()`.

| EAL syntax | Meaning |
|---|---|
| `-l 2-5` | lcores 2,3,4,5 on CPUs 2,3,4,5 |
| `-l 2,4,6` | a list |
| `--lcores='0@2,(1-3)@(4-5)'` | lcore 0 on CPU 2; lcores 1-3 each allowed on CPUs 4-5 |
| `-l 2-5 -R` (`--remap-lcore-ids`) | lcore ids 0-3 on CPUs 2-5 (keeps ids small) |
| `-c 0x3c` | **deprecated** hexadecimal coremask |
| `--main-lcore 5` | lcore 5 is the main one |

Running one function on every worker and waiting:

```c
static int worker(void *arg)
{
    unsigned lcore = rte_lcore_id();
    unsigned node  = rte_socket_id();         /* NUMA node of this lcore */
    printf("lcore %u on node %u\n", lcore, node);
    return 0;
}

unsigned id;
RTE_LCORE_FOREACH_WORKER(id)
    rte_eal_remote_launch(worker, NULL, id);  /* non-blocking */
worker(NULL);                                 /* the main lcore works too */
rte_eal_mp_wait_lcore();                      /* join all workers */
```

`rte_eal_mp_remote_launch(worker, NULL, CALL_MAIN)` does the same in one
call. To assign roles (RX, workers, TX), keep a table of lcore ids and
launch a different function on each one, as `04-pipeline-ring.c` does.

## Device probing (slide 82)

> *Slide 82.* **EAL: PCIe management / probing.** The EAL automatically
> scans the PCI devices and loads the matching PMDs. This sometimes requires
> isolating the NIC from the kernel.

The PCI bus driver reads `/sys/bus/pci/devices/*` and keeps devices whose
vendor/device id matches a PMD's table and that are bound to a compatible
kernel driver: `vfio-pci`, `uio_pci_generic`, `igb_uio`, or `mlx5_core` for
the bifurcated drivers. Then it calls the PMD's probe function. Devices
can also come from other buses:

```
-a 0000:17:00.0                         # PCI, allow-list (anything not listed is ignored)
-a 0000:17:00.0,rx_low_latency=1        # with driver arguments (devargs)
-b 0000:17:00.1                         # block-list
--vdev=net_tap0,iface=dtap0             # virtual device: TAP
--vdev=net_af_xdp0,iface=eth1,start_queue=0,queue_count=2
--vdev=net_pcap0,rx_pcap=in.pcap,tx_pcap=out.pcap
--vdev=net_virtio_user0,path=/dev/vhost-net,queues=1,queue_size=1024,iface=dpdk0
--vdev=net_ring0 --vdev=net_null0       # in-memory test ports
-a auxiliary:mlx5_core.sf.2             # auxiliary bus (sub-functions)
--no-pci                                # skip the PCI scan entirely
```

Ports are then numbered in probe order. Applications should not assume port
0 is a given device: use `rte_eth_dev_get_port_by_name("0000:17:00.0", &id)`,
or iterate with `RTE_ETH_FOREACH_DEV`. Hot-plug at run time is
`rte_dev_probe("0000:18:00.0")` and `rte_dev_remove()`.

`examples/c/01-hello-eal.c` shows all of the above (version, process type,
IOVA mode, hugepages, NUMA heaps, TSC, ports, lcore launch). This run is
from the test container, on a laptop CPU:

```
$ ./01-hello-eal -l 0-3 --no-huge -m 256 --no-pci --no-telemetry \
      --log-level='*:warning' --vdev=net_null0 --vdev=net_null1
DPDK 25.11.1
process type : primary
IOVA mode    : VA (device addresses = virtual addresses)
hugepages    : no (--no-huge)
TSC          : 2611200000 Hz
lcores       : 4 enabled, main lcore 0
numa node 0 : heap 256 MiB, free 255 MiB
ports        : 2 available
port 0: net_null0  mac BA:87:67:3D:48:37  driver net_null  numa 0  max rxq 1024 txq 1024
port 1: net_null1  mac 62:A6:CF:5C:7F:3F  driver net_null  numa 0  max rxq 1024 txq 1024
  hello from lcore  1  core  0  numa 0  (worker)
  hello from lcore  2  core  4  numa 0  (worker)
  hello from lcore  3  core  4  numa 0  (worker)
  hello from lcore  0  core  0  numa 0  (main)
```

# Memory Management and Polling

> *Slide 83.* Memory management: hugepages, memzones, mempools, mbufs.

## The memory stack

![Memory objects from hugepage to packet buffer](build/diagrams/ch11-memory.svg)

| Layer | API | What it is |
|---|---|---|
| Hugepages | (kernel) | 2 MiB / 1 GiB pages, mapped by EAL from hugetlbfs or memfd. |
| Memseg lists | `rte_memseg_walk()`, `rte_mem_virt2iova()` | Virtual areas reserved at start, filled with hugepages as needed (dynamic memory), registered with VFIO. |
| Heaps (malloc) | `rte_malloc_socket()`, `rte_zmalloc()`, `rte_free()` | One heap per NUMA node, a general allocator over memsegs. Also external heaps (`rte_malloc_heap_create`) for memory the application brings, such as GPU or CXL memory. |
| Memzones | `rte_memzone_reserve()`, `rte_memzone_lookup()` | Named, never freed (in practice) blocks, shared with secondary processes by name. Descriptor rings live here. |
| Mempools | `rte_mempool_create()`, `rte_mempool_get_bulk()` | Fixed-size objects with per-lcore caches. The handler (ring, stack, or a hardware pool on some SoCs) is pluggable. |
| mbufs | `rte_pktmbuf_pool_create()`, `rte_pktmbuf_alloc()` | A mempool whose objects are packet buffers: a 128-byte `rte_mbuf` header, the headroom, and the data room. |

## The rte_mbuf

![Layout of an rte_mbuf (not to scale)](build/diagrams/ill-mbuf-layout.svg)

The first cache line of `struct rte_mbuf` holds what the RX/TX fast path
needs: `buf_addr`, `data_off`, `refcnt`, `nb_segs`, `port`, `ol_flags`,
`packet_type`, `pkt_len`, `data_len`, `vlan_tci`, `hash` (RSS hash or
flow-director mark). The second line holds `next` (chaining), `pool`,
`tx_offload` (the `l2_len`/`l3_len`/`l4_len`/`tso_segsz` bit fields) and
the dynamic fields area. The packet data starts at
`buf_addr + data_off`; by default `data_off` = 128 (`RTE_PKTMBUF_HEADROOM`).

| Function | Effect |
|---|---|
| `rte_pktmbuf_mtod(m, T)` | Pointer to the first byte of data, cast to T |
| `rte_pktmbuf_mtod_offset(m, T, off)` | Same, at an offset |
| `rte_pktmbuf_data_len(m)` / `rte_pktmbuf_pkt_len(m)` | Segment length / whole packet length |
| `rte_pktmbuf_prepend(m, n)` | Grows the packet at the front (into the headroom), returns the new start, e.g. to push a tunnel header |
| `rte_pktmbuf_adj(m, n)` | Removes n bytes at the front (pop a header) |
| `rte_pktmbuf_append(m, n)` / `rte_pktmbuf_trim(m, n)` | Grows / shrinks at the end |
| `rte_pktmbuf_read(m, off, len, buf)` | Reads bytes that may span segments |
| `rte_pktmbuf_chain(head, tail)` | Builds a multi-segment packet |
| `rte_pktmbuf_clone(m, pool)` / `rte_pktmbuf_copy(...)` | Indirect clone (shared data, refcount) / deep copy |
| `rte_mbuf_refcnt_update(m, 1)` | Keeps a packet after sending it (multicast, retransmit) |
| `rte_pktmbuf_free(m)` / `rte_pktmbuf_free_bulk(pkts, n)` | Returns segments to their pools |

**Dynamic fields and flags** replace the old fixed `userdata` and `udata64`
fields. A library or application registers a named field once, and all
mbufs then have it:

```c
static int ts_off;                               /* offset of our field */
static const struct rte_mbuf_dynfield ts_desc = {
    .name = "example_rx_tsc", .size = sizeof(uint64_t), .align = alignof(uint64_t),
};
ts_off = rte_mbuf_dynfield_register(&ts_desc);   /* once, after rte_eal_init */
*RTE_MBUF_DYNFIELD(m, ts_off, uint64_t *) = rte_rdtsc();   /* per packet */
```

## Mempool caches

`rte_mempool_get()` takes an object from the per-lcore cache when it can
(no atomic operation), and from the shared ring otherwise, a bulk at a
time. The cache size (here 256) must be at most
`RTE_MEMPOOL_CACHE_MAX_SIZE` (512). The rule from the DPDK guide: the pool
size should be a multiple of the cache size times 1.5, and the cache must
be able to hold at least a few bursts. The ring benchmark
(`09-ring-bench.c`) measured, inside the Docker image:

| Operation (per object, bulk 32) | Cycles |
|---|---|
| mempool get+put, with cache | 0.5 |
| mempool get+put, cache 0 (straight to the ring) | 1.7 |

Size the pool for the worst case:
`RX descriptors × RX queues + TX descriptors × TX queues + per-lcore cache × lcores + packets held by the application`.
When the pool runs dry, RX drops packets and counts them in
`rx_nombuf`, not in `imissed`.

## Polling instead of interrupts (slides 84-88)

> *Slide 84.* **Memory management.** DPDK removes NIC interrupts: threads
> run in a loop (busy loop) and scan the RX queues. Advantages: minimal
> latency, no softirqs, predictable under extreme load. Drawbacks: 100 %
> CPU use, heat/energy.

> *Slide 85.* **Classic networking: the interrupt (IRQ) model.** In a
> standard Linux system: the NIC receives a packet, it triggers a hardware
> interrupt (IRQ), the CPU interrupts what it was doing, the driver reads the
> packet, and network processing continues. Advantage: the CPU is barely
> used when there is no traffic. Drawbacks: the high cost of interrupts,
> frequent context switches.

> *Slide 86.* **DPDK: removing NIC interrupts.** DPDK disables network IRQs
> and adopts a polling model. What DPDK does: each DPDK thread is attached to
> a CPU core, runs an infinite loop (busy loop), and constantly scans the
> NIC's RX queues. Simplified pseudo-code:
>
> ```c
> while (1) {
>     nb_rx = rte_eth_rx_burst(port, queue, pkts, BURST_SIZE);
>     if (nb_rx > 0)
>         process_packets(pkts, nb_rx);
> }
> ```
>
> The thread never sleeps. It never gives the CPU back to the scheduler.

> *Slide 87.* **Why is this choice deliberate?** 1. Eliminate the cost of
> interrupts: no IRQ, no thread wake-up, no context switch. 2. Minimal
> latency: the packet is processed as soon as it arrives, with no waiting for
> an interrupt; latency is predictable and very low. 3. Maximum throughput:
> tens of Mpps are reachable; linear scalability: 1 core = 1 queue.

> *Slide 88.* **Why is the CPU at 100 % even without traffic?** Even without
> packets: the loop runs, the polling continues, the CPU executes empty
> instructions. So `top`/`htop` show 100 %, but it is not useful work, it is
> active waiting. This is an intentional design, not a CPU leak.

![Kernel receive path versus DPDK receive path](build/diagrams/ch01-kernel-vs-dpdk.svg)

![Sequence: kernel interrupt-driven receive (NAPI)](build/diagrams/seq-kernel-rx.svg)

![Sequence: DPDK polled receive through the descriptor ring](build/diagrams/seq-rx-dma.svg)

***[2026 note]*** Linux itself polls under load: NAPI switches from
interrupts to polling as soon as packets arrive, and since 6.x the kernel
has busy-poll (`SO_BUSY_POLL`, `SO_PREFER_BUSY_POLL`, per-NAPI
`napi_defer_hard_irqs`, `irq-suspend-timeout` in 6.13). The real
differences of DPDK are: no system call per batch, no `sk_buff` allocation,
no protocol layers, and a dedicated core. To see how much of the 100 % is
useful, measure *busy cycles*:

- **Telemetry**: `/eal/lcore/usage` reports busy vs. total cycles per lcore,
  when the application registers a usage callback
  (`rte_lcore_register_usage_cb`). testpmd does this.
- **Empty-poll counting**: count `rx_burst` calls that return 0 next to
  the packet counters. `03-l2fwd-rss.c` exports its per-lcore counters
  through its own telemetry command (`/l2fwd/stats`), and adding an
  `empty_polls` counter there takes three lines.

When latency allows, **save power** while idle:

| Technique | API | Effect |
|---|---|---|
| Pause in the loop | `rte_pause()` (x86 `PAUSE`, Arm `YIELD`) | A little less power, frees resources for the hyper-thread sibling |
| Monitor/wait | `rte_power_monitor()` (x86 `UMONITOR/UMWAIT`, Arm `WFE`) | Sleeps until the next RX descriptor is written by the NIC |
| PMD power management | `rte_power_ethdev_pmgmt_queue_enable(lcore, port, q, RTE_POWER_MGMT_TYPE_MONITOR / PAUSE / SCALE)` | Library mode: after N empty polls, monitor, pause, or lower the frequency |
| Rx interrupts | `rte_eth_dev_rx_intr_enable()` + `rte_epoll_wait()` | Back to interrupts when idle (`l3fwd-power` example) |
| Frequency scaling | `rte_power_set_freq()`, `rte_power_freq_max()` | Through cpufreq, amd-pstate or intel_pstate |

# Poll Mode Drivers and NIC Offloads

> *Slide 89.* **How an Intel/Mellanox PMD works (internals).** A PMD (Poll
> Mode Driver) is a DPDK network driver in user space, fully independent
> from the kernel. It is made of four main layers.

![The layers of a PMD](build/diagrams/ch13-pmd-layers.svg)

The four layers, from the top: the **ethdev API** (`rte_eth_*`, generic);
the **ops table** (`struct eth_dev_ops`: configure, queue setup, start,
stats, flow ops...) plus the fast-path function pointers
(`rx_pkt_burst`, `tx_pkt_burst`, `tx_pkt_prepare`) that the PMD sets in
`rte_eth_fp_ops[port]`; the **vendor code** (descriptor formats, the
vectorized RX/TX routines in SSE/AVX2/AVX-512/NEON/SVE, the control
admin queue); and the **base code** shared with the kernel driver
(register definitions, PHY/firmware commands), in `drivers/net/<pmd>/base/`.
`rte_eth_rx_burst()` is a static inline function that calls
`rte_eth_fp_ops[port].rx_pkt_burst(qdata, pkts, n)` directly: one indirect
call per burst.

## Initialization (slide 90)

> *Slide 90.* **Internal pipeline of a PMD (simplified).** Initialization:
> during `rte_eth_dev_configure()`, the PMD reads the PCIe registers,
> configures the RX/TX queues, allocates the rings (descriptor rings)
> directly in hugepages, and does the DMA mappings. Example (Intel ixgbe,
> i40e): RX descriptor ring = an array of `struct ixgbe_rx_desc`; TX
> descriptor ring = an array of `struct ixgbe_tx_desc`.

***[2026 note]*** The work is spread over several calls, as the sequence
shows. Probe maps the BARs and resets the device. `configure` only records
the number of queues and the offloads. `rx/tx_queue_setup` allocates each
ring (a memzone on the NIC's NUMA node). `start` fills the RX rings with
mbufs, writes the ring addresses into the NIC, enables the queues and the
MAC:

![Sequence: setting up and starting a port](build/diagrams/seq-port-setup.svg)

```c
struct rte_eth_dev_info info;
rte_eth_dev_info_get(port, &info);                 /* limits and capabilities */

struct rte_eth_conf conf = {
    .rxmode = { .mq_mode = RTE_ETH_MQ_RX_RSS,
                .offloads = RTE_ETH_RX_OFFLOAD_CHECKSUM & info.rx_offload_capa,
                .mtu = 9000 },                         /* jumbo: check info.max_mtu */
    .rx_adv_conf.rss_conf = { .rss_hf = RTE_ETH_RSS_IP | RTE_ETH_RSS_TCP | RTE_ETH_RSS_UDP },
    .txmode = { .offloads = (RTE_ETH_TX_OFFLOAD_IPV4_CKSUM | RTE_ETH_TX_OFFLOAD_UDP_CKSUM |
                             RTE_ETH_TX_OFFLOAD_MBUF_FAST_FREE) & info.tx_offload_capa },
};
conf.rx_adv_conf.rss_conf.rss_hf &= info.flow_type_rss_offloads;
rte_eth_dev_configure(port, nq, nq, &conf);

uint16_t nrx = 1024, ntx = 1024;
rte_eth_dev_adjust_nb_rx_tx_desc(port, &nrx, &ntx);  /* clamp to the NIC limits */
int node = rte_eth_dev_socket_id(port);
for (uint16_t q = 0; q < nq; q++) {
    rte_eth_rx_queue_setup(port, q, nrx, node, NULL, pool);   /* NULL = default rxconf */
    struct rte_eth_txconf txc = info.default_txconf;
    txc.offloads = conf.txmode.offloads;
    rte_eth_tx_queue_setup(port, q, ntx, node, &txc);
}
rte_eth_dev_start(port);
```

`common.h::port_init()` is the full version, used by all the C examples.

## RX and TX (slides 91-92)

> *Slide 91.* **RX — receiving packets.** The PMD: 1. reads the state of the
> RX ring's tail pointer in the NIC register; 2. checks which descriptors
> contain a packet; 3. fills `rte_mbuf`s with the DMA address → `buf_addr`,
> the length → `data_len`, the metadata (RSS hash, VLAN, offloads);
> 4. advances the tail in the hardware RX ring; 5. returns a burst of mbufs
> through `rte_eth_rx_burst()`.

***[2026 note]*** In detail, a modern PMD does *not* read a NIC register on
each burst: register reads across PCIe cost about 1 µs. It reads the
**descriptor write-back** instead. The NIC writes the received length and
status (a "DD", descriptor done, bit) into the descriptor in host memory,
so the PMD only polls RAM, usually the L3 cache thanks to DDIO. For each
completed descriptor, it takes the mbuf that was posted there, sets its
lengths, `packet_type`, `ol_flags` and `hash.rss`, then refills the slot with
a fresh mbuf from the pool. It writes the tail register (the doorbell)
only once every few dozen descriptors (`rx_free_thresh`), to give the slots
back to the NIC.

![RX descriptor ring: head owned by the NIC, tail written by the driver](build/diagrams/ill-descriptor-ring.svg)

> *Slide 92.* **TX — sending packets.** During a TX: 1. the PMD writes the
> address and the size into a TX descriptor; 2. it pushes the tail pointer to
> the hardware; 3. the NIC reads the buffers by DMA; 4. once sent, the NIC
> advances its head pointer. The PMD then cleans up (frees the mbufs).

![Sequence: transmit and completion](build/diagrams/seq-tx-dma.svg)

***[2026 note]*** TX completion is lazy too. The PMD asks for a write-back
only every `tx_rs_thresh` descriptors (RS bit), and frees the sent mbufs
when the ring runs low (`tx_free_thresh`), from inside a later
`tx_burst`. `rte_eth_tx_done_cleanup(port, q, n)` forces it, for
applications that need their mbufs back. `rte_eth_tx_burst()` may send
fewer packets than asked when the ring is full: the caller owns the rest,
and must retry or free them (`tx_burst_or_free()` in `common.h`, or
`rte_eth_tx_buffer` which buffers and flushes).

## What "PMD" means (slides 93-95)

> *Slide 93.* **Poll Mode Driver (PMD).** In DPDK, a PMD is a network (or
> crypto, or event, etc.) driver working in polling mode, i.e. without
> interrupts. It is designed to run entirely in user space, with no hardware
> interrupt, using a continuous polling mechanism (active scanning).
> **P: Poll**: the driver does not rely on NIC interrupts; it runs in an
> infinite loop (busy loop) and constantly queries the RX/TX queues →
> which removes the cost of interrupts (ISR), softirqs and the kernel
> scheduler. **M: Mode**: this is not a classic API; the driver works in a
> particular mode, optimized for high throughput, low latency, batch
> processing (burst). **D: Driver**: the PMD fully replaces the GNU/Linux
> kernel driver (e.g. ixgbe, ice, mlx5). It accesses the hardware directly
> over PCIe thanks to the memory mapping done by DPDK.

> *Slide 94.* **Intel / Mellanox PMDs.** Why does DPDK use PMDs? Ultra-low
> latency, extreme throughput (10–400 Gbps), zero interrupts, no useless
> copy, an optimized user-space pipeline. Examples: ixgbe: 10GbE; i40e:
> 40GbE; ice: 100GbE; mlx5: Mellanox ConnectX-5+. Vendor-specific features:
> Intel ixgbe/i40e/ice: flexible RSS engine, Flow Director, moderate tunnel
> support. Mellanox mlx5 (ConnectX-4/5/6): the PMD relies on `mlx5dv_devx`,
> hardware flow-table acceleration (TCAM + steering), hardware VXLAN/Geneve
> support, much better performance for SR-IOV, virtio, OVS-DPDK.

> *Slide 95.* **Offloads / accelerations.** Intel/Mellanox PMDs support: IP/
> UDP/TCP checksum offload, TSO/GSO, VLAN add/remove, RSS (distributed
> hash), Flow Director (Intel), Mellanox RegEx, advanced parsing, hardware
> steering, massive multi-queue (up to 64–128 queues).

***[2026 note]*** Updates: `mlx5` does *not* replace `mlx5_core`; it works
next to it (bifurcated, through rdma-core/DevX), which is why no binding is
needed. "Flow Director" is the old Intel name: on `ice` (E810) it is
reached through rte_flow, with the DDP packages (Dynamic Device
Personalization, `ice.pkg`) defining which protocols the parser knows.
The RegEx offload (`regexdev` class, `dpdk-test-regex`) remains a niche
feature of a few DPUs. Queue counts are now in the hundreds or thousands (E810:
256 per PF; ConnectX-7: thousands, with sub-functions). Current flagship
NICs: Intel E810/E830 (ice, 100/200G), NVIDIA ConnectX-7/-8 and BlueField-3
(mlx5, 400/800G), Broadcom Thor 2 (bnxt), AMD Pensando (ionic), Marvell
OCTEON 10 (cnxk), Google gVNIC, AWS ENA, Microsoft MANA.

## Offloads in detail (slides 96-98)

> *Slide 96.* **NIC offloads.** DPDK exposes all modern offloads.
> **LRO / GRO**: LRO (Large Receive Offload): the NIC merges several
> consecutive TCP segments received for the same flow into one big packet
> before delivering them to the CPU, which reduces the number of packets to
> process and thus the interrupts and the IP/TCP work. GRO (Generic Receive
> Offload): same goal but in software on the DPDK side; DPDK provides a
> library that merges several small packets into a larger mbuf, giving an
> effect similar to LRO even if the card does not support it.
> **TSO / GSO**: TSO (TCP Segmentation Offload): on transmit, the
> application sends a large TCP segment (for example 64 KB), and the NIC
> cuts it into MSS-sized segments, updating headers and checksums, which
> spares the CPU the segmentation. GSO (Generic Segmentation Offload): a
> software implementation in DPDK that segments a large packet into several
> smaller ones (TCP/UDP/VXLAN...) when the card provides no hardware TSO,
> with similar DPDK APIs. **IP/UDP/TCP checksum**: on RX, the NIC computes
> the IP/L4 checksums and sets a "checksum OK/KO" state in the mbuf, which
> spares the CPU recomputing each checksum: it only checks a flag. On TX,
> the application prepares the headers with the checksum fields at zero or
> pseudo-filled, and the NIC computes/inserts the final values when
> sending, which reduces the CPU load on outgoing packets.

> *Slide 97.* **VLAN strip/insertion**: VLAN stripping (RX): the NIC removes
> the 802.1Q/802.1ad tag from the Ethernet header and puts the VLAN ID and
> flags in dedicated mbuf fields, which simplifies data-plane processing.
> VLAN insertion (TX): conversely, the application fills the VLAN ID into the
> mbuf and the NIC inserts the VLAN tag into the Ethernet frame at transmit
> time. **RSS (hash distributed over queues)**: RSS (Receive Side Scaling)
> computes a hash over some fields (IP 5-tuple, ports, possibly tunnel) and
> chooses the hardware RX queue from this hash, typically through a
> redirection table. Each queue is then polled by a different DPDK core,
> which parallelizes flow processing while keeping the "one flow → one queue
> → one core" affinity to limit reordering. **Flow director**: the flow
> director is a hardware classification engine programmable by DPDK: you
> install rules (match on 5-tuple, VLAN, tunnel, etc.) to direct a flow to
> a precise queue, apply a mark or a drop. Unlike RSS, which only does a
> "static" hash, the flow director allows fine-grained redirection by rules,
> useful for flow isolation, advanced load balancing or some NFV use cases.

> *Slide 98.* **GTP-U/C parsing (Mellanox)**: modern Mellanox NICs can parse
> the GTP-U/GTP-C headers of mobile networks, extract the key fields (TEID,
> ports, inner IP) and expose them to the RSS / flow director logic. DPDK
> relies on these capabilities: GTP packets can be distributed correctly
> over the queues (GTP-aware RSS) or matched by hardware rules, which is
> crucial for very high-throughput 4G/5G data planes.

The API side of each offload (the device must advertise it in
`rx_offload_capa` / `tx_offload_capa`; enable it per port in
`rte_eth_conf` or per queue in `rxconf`/`txconf`):

| Offload | Enable | Per-packet use |
|---|---|---|
| RX checksum | `RTE_ETH_RX_OFFLOAD_CHECKSUM` (IPv4, UDP, TCP) | Read `m->ol_flags & RTE_MBUF_F_RX_IP_CKSUM_MASK` (`_GOOD`, `_BAD`, `_NONE`, `_UNKNOWN`), and the same for `L4_CKSUM` |
| TX checksum | `RTE_ETH_TX_OFFLOAD_IPV4_CKSUM`, `_UDP_CKSUM`, `_TCP_CKSUM` | Set `m->l2_len`, `m->l3_len`, `ol_flags |= RTE_MBUF_F_TX_IPV4 \| RTE_MBUF_F_TX_IP_CKSUM \| RTE_MBUF_F_TX_UDP_CKSUM`; IP checksum = 0; L4 checksum = pseudo-header sum (`rte_ipv4_phdr_cksum(ip, m->ol_flags)`) |
| TSO | `RTE_ETH_TX_OFFLOAD_TCP_TSO` | Plus `m->l4_len`, `m->tso_segsz = MSS`, `RTE_MBUF_F_TX_TCP_SEG` |
| Tunnel TSO/checksum | `RTE_ETH_TX_OFFLOAD_VXLAN_TNL_TSO`, `_OUTER_IPV4_CKSUM` | `outer_l2_len`, `outer_l3_len`, `RTE_MBUF_F_TX_TUNNEL_VXLAN`, `RTE_MBUF_F_TX_OUTER_IPV4` |
| VLAN strip | `RTE_ETH_RX_OFFLOAD_VLAN_STRIP` | `RTE_MBUF_F_RX_VLAN_STRIPPED`, tag in `m->vlan_tci` |
| VLAN insert | `RTE_ETH_TX_OFFLOAD_VLAN_INSERT` | `m->vlan_tci = id`, `RTE_MBUF_F_TX_VLAN` |
| LRO | `RTE_ETH_RX_OFFLOAD_TCP_LRO` | `RTE_MBUF_F_RX_LRO`, `m->tso_segsz`, multi-segment packets |
| Scatter (jumbo) | `RTE_ETH_RX_OFFLOAD_SCATTER` | Chained mbufs |
| RSS hash | `mq_mode = RTE_ETH_MQ_RX_RSS`, `rss_hf` | `RTE_MBUF_F_RX_RSS_HASH`, `m->hash.rss` |
| Timestamp | `RTE_ETH_RX_OFFLOAD_TIMESTAMP` | Dynamic field `rte_mbuf_timestamp_t`, `rte_eth_read_clock()` |
| Fast free | `RTE_ETH_TX_OFFLOAD_MBUF_FAST_FREE` | Promise: one pool per queue, refcnt 1, no chains |
| Buffer split | `RTE_ETH_RX_OFFLOAD_BUFFER_SPLIT` | Headers and payload in mbufs from different pools (e.g. payload in GPU memory) |

Software helpers: `rte_net_get_ptype()` parses headers when the NIC does
not; `rte_eth_tx_prepare()` fixes up pseudo-header checksums and checks
limits for the PMD; `librte_gro` (`rte_gro_reassemble_burst()`) and
`librte_gso` (`rte_gso_segment()`) do GRO/GSO in software; `rte_ip_frag`
fragments and reassembles IPv4/IPv6.

`05-udp-gen.c` builds UDP packets with the TX checksum offload when the
port supports it, and in software otherwise:

```c
if (hw_cksum) {      /* set once: the port advertises IPv4 + UDP TX checksum */
    m->l2_len = sizeof(struct rte_ether_hdr);
    m->l3_len = sizeof(struct rte_ipv4_hdr);
    m->ol_flags |= RTE_MBUF_F_TX_IPV4 | RTE_MBUF_F_TX_IP_CKSUM | RTE_MBUF_F_TX_UDP_CKSUM;
    ip->hdr_checksum = 0;
    udp->dgram_cksum = rte_ipv4_phdr_cksum(ip, m->ol_flags);   /* pseudo-header only */
} else {
    ip->hdr_checksum = rte_ipv4_cksum(ip);
    udp->dgram_cksum = rte_ipv4_udptcp_cksum(ip, udp);
}
```

## Inspecting a port

```
testpmd> show port info 0                # driver, MTU, queues, offload capabilities
testpmd> show port 0 rx_offload capabilities
testpmd> show port 0 rss-hash key
testpmd> show port xstats 0              # every extended counter the NIC has
```

From C: `rte_eth_dev_info_get()`, `rte_eth_dev_get_supported_ptypes()`,
`rte_eth_xstats_get_names()` + `rte_eth_xstats_get()` (`03-l2fwd-rss -x`
prints them), `rte_eth_dev_rss_reta_query()`, `rte_eth_dev_fw_version_get()`,
`rte_eth_link_get_nowait()`, `rte_eth_dev_get_module_info()` (SFP/QSFP
EEPROM).

# Queues, Bursts and Pipelines

> *Slide 99.* RX/TX queues & pipelines.

> *Slide 100.* **Multiple RX/TX queues.** Each queue corresponds to a
> hardware ring of the NIC. Usually 1 queue ↔ 1 lcore. Typical pipeline:
> NIC RX queue → PMD → RX burst → processing → TX burst → PMD → NIC TX
> queue.

> *Slide 101.* **Burst mode.** DPDK works in batches:
> `uint16_t nb_rx = rte_eth_rx_burst(port_id, queue_id, pkts, BURST_SIZE);`
> No packet? → 0 filled, the loop continues.

> *Slide 102.* **Multi-core pipeline model.** [Core 1] RX → Parse →
> Classify → Ring → [Core 2] Firewall → NAT → [Core 3] TX. Inter-lcore
> communication through a lockless ring (`rte_ring`).

![Run-to-completion versus pipeline](build/diagrams/ch14-models.svg)

## Why bursts

A burst spreads fixed costs over many packets: the indirect call into the
PMD, the doorbell write, a cache line of descriptor status that holds
4-8 completions, and the instruction cache warm-up. It also lets the PMD
use vector instructions on 4-8 descriptors at once. 32 is the usual size;
there is rarely a gain above 64. Inside the application, process in
batches too: prefetch packet `i + 3` while working on packet `i`, and do
bulk lookups (`rte_hash_lookup_bulk`, `rte_lpm_lookup_bulk`, as in
examples 07 and 08).

## Run-to-completion with RSS

Each lcore owns one RX queue and one TX queue per port and does everything
for the packets it receives. There is no sharing, so nothing to lock. The
NIC distributes the flows with RSS:

![RSS: hash, redirection table, queue, lcore](build/diagrams/ch14-rss.svg)

The **redirection table** (RETA, 128 to 2048 entries) maps
`hash & (reta_size - 1)` to a queue. Reprogram it at run time to rebalance
(`rte_eth_dev_rss_reta_update()`). The default Toeplitz key gives a
different hash for each direction of a flow. For a stateful application
that needs both directions on the same core, use a **symmetric** key (the
repeated `0x6d5a` pattern) or the symmetric Toeplitz function
(`.algorithm = RTE_ETH_HASH_FUNCTION_SYMMETRIC_TOEPLITZ` in 23.11+).
`dpdk-rss-flows.py` computes which flows land on which queue for a given
key.

`03-l2fwd-rss.c` is this model. Its worker loop:

```c
static int worker_main(void *arg)
{
    uint16_t q = (uint16_t)(uintptr_t)arg;           /* this lcore's queue */
    struct lcore_stats *st = &stats[rte_lcore_id()];  /* cache-aligned, per lcore */
    uint16_t port;

    while (!force_quit) {
        RTE_ETH_FOREACH_DEV(port) {
            struct rte_mbuf *pkts[BURST_SIZE];
            uint16_t nb_rx = rte_eth_rx_burst(port, q, pkts, BURST_SIZE);
            if (nb_rx == 0)
                continue;
            for (uint16_t i = 0; i < nb_rx; i++) {
                if (i + 1 < nb_rx)        /* prefetch the next header */
                    rte_prefetch0(rte_pktmbuf_mtod(pkts[i + 1], void *));
                mac_swap(pkts[i]);
            }
            uint16_t nb_tx = tx_burst_or_free(port, q, pkts, nb_rx);
            st->rx += nb_rx;
            st->tx += nb_tx;
            st->dropped += nb_rx - nb_tx;
        }
    }
    return 0;
}
```

## Pipelines with rte_ring

A pipeline splits the work into stages on separate lcores, connected by
rings. It suits heavy stages that cannot be parallelized by flow, or
hardware without RSS. Each hop costs an enqueue, a dequeue and a cache-line
transfer between cores (the ping-pong benchmark below measures that).

![Sequence: packets through an RX → worker → TX pipeline](build/diagrams/seq-pipeline.svg)

`rte_ring` is a fixed-size FIFO of pointers, lock-free, built on
compare-and-swap of head/tail indexes. Its synchronization mode is chosen
per ring at creation (flags) or per call (`_sp_`/`_mp_` variants):

![The producer and consumer modes of rte_ring](build/diagrams/ill-ring-states.svg)

| Mode | Flag | Use |
|---|---|---|
| Single producer / single consumer | `RING_F_SP_ENQ \| RING_F_SC_DEQ` | One lcore on each side. Fastest. |
| Multi-producer / multi-consumer | (default) | CAS loop on the head. |
| RTS (relaxed tail sync) | `RING_F_MP_RTS_ENQ \| RING_F_MC_RTS_DEQ` | MP/MC that resists preemption better (overcommitted CPUs, VMs). |
| HTS (head/tail sync) | `RING_F_MP_HTS_ENQ \| RING_F_MC_HTS_DEQ` | Serialized; supports peek (`rte_ring_dequeue_bulk_start`). |
| Exact size | `RING_F_EXACT_SZ` | Size not rounded to a power of 2. |

Measured with `09-ring-bench.c` in the Docker container (one lcore, cycles
per object; cross-core figures depend on the CPU):

| Operation | Cycles/object |
|---|---|
| SP/SC enqueue+dequeue, 1 object | 6.2 |
| MP/MC enqueue+dequeue, 1 object | 28.2 |
| SP/SC, burst 32 | 1.1 |
| MP/MC, burst 32 | 1.5 |
| RTS, burst 32 | 3.2 |
| HTS, burst 32 | 1.7 |
| Ping-pong between two lcores (one round trip) | ~617 |

The lesson: always move objects in bursts. With bursts, even MP/MC costs
almost nothing. The real cost of a pipeline stage is the cache-line transfer
between cores (the ping-pong), so pipeline stages must do enough work per
packet to be worth it.

`04-pipeline-ring.c` is a three-stage pipeline: one RX lcore, N workers that
decrement the IPv4 TTL (with an RFC 1624 incremental checksum update), one TX
lcore. Its interesting parts:

```c
/* RX lcore: single producer into rx_to_w, workers consume it (MC). */
rx_to_w = rte_ring_create("rx_to_w", RING_SIZE, rte_socket_id(), RING_F_SP_ENQ);
/* Workers produce into w_to_tx (MP), TX lcore is the single consumer. */
w_to_tx = rte_ring_create("w_to_tx", RING_SIZE, rte_socket_id(), RING_F_SC_DEQ);

/* RX stage */
uint16_t n = rte_eth_rx_burst(port, 0, pkts, BURST_SIZE);
unsigned int q = rte_ring_sp_enqueue_burst(rx_to_w, (void **)pkts, n, NULL);
if (q < n) {                       /* ring full: drop the rest, and count it */
    rte_pktmbuf_free_bulk(&pkts[q], n - q);
    __atomic_fetch_add(&cnt_drop_ring, n - q, __ATOMIC_RELAXED);
}
```

Other inter-lcore libraries: `rte_distributor` (dynamic flow-aware load
balancing over workers), `rte_eventdev` (scheduling with atomic/ordered/
parallel queues, in hardware on some SoCs, or the software `event_sw`/
`event_dsw` drivers), `rte_reorder` (puts packets back in sequence after
parallel processing), `rte_graph` (a graph of processing nodes, as in
VPP; see the `dpdk-graph` app and `examples/l3fwd-graph`), and `rte_stack`.

# The Flow API

> *Slide 103.* The Flow API: SDN and hardware offload.

> *Slide 104.* **The Flow API.** The Flow API lets you program pipelines in
> the NIC. Example (simple flow rule, match + action):
>
> ```c
> struct rte_flow_attr attr = { .ingress = 1 };
> struct rte_flow_action actions[] = {
>     { .type = RTE_FLOW_ACTION_TYPE_DROP },
>     { .type = RTE_FLOW_ACTION_TYPE_END }
> };
> ```
>
> Supported match types: IPv4, IPv6; TCP, UDP, SCTP; VLAN; MPLS; tunnel
> (VXLAN, Geneve); RSS metadata; Flow Director (Intel); Mellanox hardware
> registers (GID, vport).

A flow rule has three parts: **attributes** (group, priority, ingress/
egress/transfer), a **pattern** (a list of items from the outermost header
inward, each with `spec`, `mask` and optionally `last` for ranges), and
**actions**. The slide's example has no pattern, so the full rule would drop
all traffic. A real rule:

![rte_flow: attributes, pattern, actions, and where the NIC applies them](build/diagrams/ch15-flow.svg)

```c
/* Drop UDP to port 53 from 192.0.2.0/24, count the drops. */
struct rte_flow_attr attr = { .ingress = 1, .priority = 0 };

struct rte_flow_item_ipv4 ip_spec = { .hdr.src_addr = RTE_BE32(RTE_IPV4(192, 0, 2, 0)),
                                      .hdr.next_proto_id = IPPROTO_UDP };
struct rte_flow_item_ipv4 ip_mask = { .hdr.src_addr = RTE_BE32(0xffffff00),
                                      .hdr.next_proto_id = 0xff };
struct rte_flow_item_udp udp_spec = { .hdr.dst_port = RTE_BE16(53) };
struct rte_flow_item_udp udp_mask = { .hdr.dst_port = RTE_BE16(0xffff) };

struct rte_flow_item pattern[] = {
    { .type = RTE_FLOW_ITEM_TYPE_ETH },                 /* any Ethernet */
    { .type = RTE_FLOW_ITEM_TYPE_IPV4, .spec = &ip_spec, .mask = &ip_mask },
    { .type = RTE_FLOW_ITEM_TYPE_UDP,  .spec = &udp_spec, .mask = &udp_mask },
    { .type = RTE_FLOW_ITEM_TYPE_END },
};
struct rte_flow_action_count count = { 0 };
struct rte_flow_action actions[] = {
    { .type = RTE_FLOW_ACTION_TYPE_COUNT, .conf = &count },
    { .type = RTE_FLOW_ACTION_TYPE_DROP },
    { .type = RTE_FLOW_ACTION_TYPE_END },
};

struct rte_flow_error err;
if (rte_flow_validate(port, &attr, pattern, actions, &err) == 0) {
    struct rte_flow *f = rte_flow_create(port, &attr, pattern, actions, &err);
    ...
    struct rte_flow_query_count q = { .reset = 0 };
    rte_flow_query(port, f, actions, &q, &err);       /* q.hits, q.bytes */
    rte_flow_destroy(port, f, &err);
} else
    printf("rule rejected: %s\n", err.message ? err.message : "(no reason)");
```

![Sequence: validating, creating and querying a flow rule](build/diagrams/seq-flow-create.svg)

The most used actions: `QUEUE` (steer to an RX queue), `RSS` (spread over
a subset of queues with its own hash fields), `DROP`, `MARK` (a 32-bit
value delivered in `m->hash.fdir.hi` with `RTE_MBUF_F_RX_FDIR_ID`), `FLAG`,
`COUNT`, `METER` / `METER_MARK` (rate limiting), `JUMP` (to another group:
multi-table pipelines), `VXLAN_ENCAP` / `RAW_DECAP` (tunnels), `SET_IPV4_SRC`,
`MODIFY_FIELD` (header rewrite for NAT), `PORT_REPRESENTOR` /
`REPRESENTED_PORT` (switching between VFs in `transfer` rules, which is how
OVS offloads to the embedded switch), `AGE` (notification of idle flows),
`CONNTRACK`.

Two practical points:

- **Isolated mode.** `rte_flow_isolate(port, 1, &err)` before configuring
  the port: only traffic matched by rules reaches the application, and the
  rest goes to the kernel (on bifurcated mlx5). This is how a DPDK
  application takes one TCP port of an interface that the kernel keeps
  using.
- **Insertion rate.** Classic `rte_flow_create()` is synchronous, around
  thousands to tens of thousands of rules per second. The **template API**
  (`rte_flow_configure()`, `rte_flow_pattern_template_create()`,
  `rte_flow_actions_template_create()`, `rte_flow_template_table_create()`,
  then `rte_flow_async_create()` + `rte_flow_push()` + `rte_flow_pull()`)
  precompiles rule shapes and reaches millions of insertions per second on
  mlx5 HW steering. Use it for connection tracking or NAT offload.

testpmd parses the same rules from text, which is the fastest way to find
out what a NIC accepts:

```
testpmd> flow validate 0 ingress pattern eth / ipv4 src spec 192.0.2.0 src mask 255.255.255.0 / udp dst is 53 / end actions count / drop / end
Flow rule validated
testpmd> flow create 0 ingress pattern eth / ipv4 / tcp dst is 80 / end actions rss queues 2 3 end / end
Flow rule #1 created
testpmd> flow query 0 0 count
testpmd> flow list 0
testpmd> flow flush 0
```

`06-flow-rules.c` creates three rules (DNS to queue 1 with a MARK and a
counter, a /24 drop with a counter, HTTP spread by RSS over queues 2-3),
prints the MARK of received packets and the counters every second. On
virtual devices, validation fails and the program reports which rule and
why. It needs a NIC with rte_flow support (ice, i40e, mlx5, ixgbe for
simple rules, bnxt, cnxk...).

# CPU, NUMA, Cache and Prefetch

> *Slide 105.* Optimizations: CPU, NUMA, cache & prefetch.

> *Slide 106.* **Pinning / CPU affinity.** Essential to avoid migrations:
> `rte_cpuset_t cpuset;` is a DPDK type compatible with the standard CPU set
> macros (equivalent to `cpu_set_t`). It represents a set of cores on which a
> thread is allowed to run. `CPU_ZERO(&cpuset);` initializes the structure
> by emptying the set, so no CPU is allowed at first. `CPU_SET(2, &cpuset);`
> adds logical CPU number 2 to the set; we therefore ask for "only CPU 2".

> *Slide 107.* **Using prefetch.** `rte_prefetch0(rte_pktmbuf_mtod(m, void *));`
> preloads the start of the packet data pointed to by m into the cache
> before processing it. `pthread_setaffinity_np(pthread_self(), sizeof(cpuset), &cpuset);`
> calls the POSIX API to restrict the current thread (`pthread_self()`) to
> the set of cores described by `cpuset`, here only CPU 2. In practice, in a
> data plane (DPDK, RT, etc.) this binds a thread to a precise core to better
> control latency, avoid context migrations between cores and make the best
> use of that core's L1/L2 caches.

***[2026 note]*** EAL lcores are already pinned: there is no need to call
`pthread_setaffinity_np()` on them. The call is for threads that the
application creates itself. The DPDK way, portable to Windows and FreeBSD:

```c
rte_cpuset_t set;
CPU_ZERO(&set);
CPU_SET(1, &set);                                   /* a housekeeping CPU */
rte_thread_t tid;
rte_thread_attr_t attr;
rte_thread_attr_init(&attr);
rte_thread_attr_set_affinity(&attr, &set);
rte_thread_create(&tid, &attr, ctrl_loop, NULL);    /* or rte_thread_create_control() */

rte_thread_get_affinity(&set);                      /* affinity of the calling thread */
```

`rte_prefetch0/1/2` map to `prefetcht0/t1/t2` on x86 (all cache levels / L2
and up / L3) and `PRFM PLDL1KEEP...` on Arm. `rte_prefetch_non_temporal`
avoids polluting the cache. Prefetch is useful only when there is
independent work to do meanwhile (the next packets of the burst), and the
right distance is found by measuring: start with 1-4 packets ahead.

> *Slide 108.* **Basic optimizations.** Avoid locks; use SP/SC rings
> whenever possible; 64-byte memory alignment; minimize branches
> (likely/unlikely); group actions (batch processing).

What each rule means in DPDK code:

| Rule | DPDK tool | Example |
|---|---|---|
| No locks on the fast path | Per-lcore data, `rte_ring`, RCU (`rte_rcu_qsbr`) for tables read by the data plane and updated by the control plane | `03-l2fwd-rss.c`: one stats struct per lcore |
| No false sharing | `__rte_cache_aligned` / `alignas(RTE_CACHE_LINE_SIZE)`, `RTE_CACHE_GUARD` | Per-lcore counters on separate lines |
| Few branches | `likely()`, `unlikely()`, lookup tables, `packet_type` from the NIC instead of parsing | |
| Batches | Bulk lookups, `rte_pktmbuf_free_bulk`, `rte_mempool_get_bulk` | Examples 07, 08 |
| Vector code | `rte_vect.h`, SSE/AVX2/AVX-512/NEON/SVE intrinsics, `--force-max-simd-bitwidth=512` | The PMDs' vector RX paths |
| Atomics | C11 `rte_atomic_*_explicit` (`rte_stdatomic.h`), with relaxed ordering for statistics | |
| No system calls | No `printf`, `malloc`, `clock_gettime` in the loop: `rte_rdtsc()`, `rte_get_tsc_hz()` | |
| Local memory | `socket_id` everywhere, `--numa-mem` | `port_socket()` in `common.h` |
| Fewer PCIe writes | Burst size, `rx_free_thresh`, `tx_rs_thresh` | |

Hyper-threads share the L1/L2 caches and the execution units of a core:
two pollers on the sibling threads of one core slow each other down. Either
disable SMT on the DPDK cores, or put the polling lcore and a light control
thread on sibling threads. `cpu_layout.py` (in `usertools`) shows which
CPUs are siblings. Cache allocation technology (Intel RDT CAT, Arm MPAM,
through `resctrl`) can reserve L3 ways for the DPDK cores.

# Measuring Performance

> *Slide 109.* Measuring performance.

> *Slide 110.* **Cycle counters:**
>
> ```c
> uint64_t t0 = rte_rdtsc();
> ...
> uint64_t t1 = rte_rdtsc();
> printf("cycles = %lu\n", t1 - t0);
> ```
>
> **PMD stats:** `rte_eth_stats_get(portid, &stats);` Useful stats:
> `ipackets`: received; `opackets`: sent; `ierrors`, `oerrors`;
> `rx_nombuf`: lack of mbufs → enlarge the mempool.

> *Slide 111.* **Perf tools:** `rte_latencystats`, `rte_pdump`, `top`,
> `htop`, `perf` (cycles, LLC misses).

***[2026 note]*** Precise timing: `rte_rdtsc()` is not serializing, so the
CPU can reorder it around the measured code. Use `rte_rdtsc_precise()`
(with a barrier) for short sections, and print `uint64_t` with `PRIu64`.
The TSC counts at a constant rate (`rte_get_tsc_hz()`), not in core cycles:
when the core runs at another frequency, "TSC cycles" are not CPU cycles.
`rte_get_timer_cycles()` uses the same source.

The counters of a port:

| Field of `rte_eth_stats` | Meaning |
|---|---|
| `ipackets`, `ibytes` | Received and delivered to the application |
| `imissed` | Dropped by the NIC because the RX ring was full: **the application is too slow** |
| `rx_nombuf` | RX could not refill: **the mempool is empty** (too small, or a leak) |
| `ierrors` | Bad frames (CRC, length) |
| `opackets`, `obytes`, `oerrors` | Sent / failed |

Since 25.11, the per-queue arrays (`q_ipackets[]`...) are no longer in
`rte_eth_stats`. Use xstats: every PMD exposes its own detailed counters
(`rx_q0_packets`, `rx_good_bytes`, `rx_crc_errors`, `tx_size_64_packets`...)
by name:

```c
int n = rte_eth_xstats_get_names(port, NULL, 0);
struct rte_eth_xstat_name *names = calloc(n, sizeof(*names));
struct rte_eth_xstat *vals = calloc(n, sizeof(*vals));
rte_eth_xstats_get_names(port, names, n);
rte_eth_xstats_get(port, vals, n);
for (int i = 0; i < n; i++)
    if (vals[i].value)
        printf("%-40s %" PRIu64 "\n", names[vals[i].id].name, vals[i].value);

uint64_t id;                                            /* one counter, cheaply */
rte_eth_xstats_get_id_by_name(port, "rx_missed_errors", &id);
```

**Telemetry** exposes all of it to other processes, with no code in the
application: the EAL opens `/var/run/dpdk/<prefix>/dpdk_telemetry.v2`, a
`SOCK_SEQPACKET` Unix socket that answers JSON. Libraries register their
commands (`/ethdev/stats,0`, `/ethdev/xstats,0`, `/eal/heap_info,0`,
`/mempool/info,MBUF_POOL`, `/ring/list`...), and applications can add
theirs (`03-l2fwd-rss.c` registers `/l2fwd/stats`).

![Sequence: a telemetry client and the EAL telemetry thread](build/diagrams/seq-telemetry.svg)

```
$ dpdk-telemetry.py -f tt
--> /ethdev/list
{"/ethdev/list": [0, 1]}
--> /ethdev/stats,0
{"/ethdev/stats": {"ipackets": 98123456, "opackets": 98123456, "imissed": 0, ...}}
--> /l2fwd/stats
{"/l2fwd/stats": {"lcore_1": {"rx": ..., "tx": ..., "dropped": 0}, ...}}
```

The protocol is simple enough to implement in any language. Three clients
come with this document: Go (`examples/go/cmd/dpdk-telemetry`), Python
(`examples/python/telemetry-exporter.py`, a Prometheus exporter), and
`socat`:

```
$ echo /ethdev/stats,0 | socat - UNIX-CONNECT:/var/run/dpdk/rte/dpdk_telemetry.v2,type=5
```

DPDK 25.11 installs its own Prometheus exporter,
`dpdk-telemetry-exporter.py`, too.

**Other measurement tools:**

| Tool | What it measures | How |
|---|---|---|
| `rte_latencystats` | RX→TX latency per packet, inside the application | `rte_latencystats_init()`. Read with `dpdk-proc-info --metrics`. testpmd: `--latencystats=<lcore>` |
| `rte_bitratestats` | Per-port bit rates | testpmd `--bitrate-stats=<lcore>` |
| `dpdk-proc-info` | Stats, xstats, mempools, rings of a running primary | Secondary process: `dpdk-proc-info -- --stats --xstats` |
| `dpdk-dumpcap`, `dpdk-pdump` | Packet capture from a running application | Secondary process, pcapng output. Needs `rte_pdump_init()` in the app |
| `perf top -C 2-7` / `perf stat -e cycles,instructions,LLC-load-misses -C 3` | Hot functions, IPC, cache misses on the DPDK cores | Build with `-g -fno-omit-frame-pointer` |
| `perf record -g` + FlameGraph | Where cycles go | Polling shows `rx_burst` as hot. Look at what is under the application functions |
| Intel VTune, AMD uProf, `pcm` | Memory bandwidth, PCIe, UPI traffic | |
| DPDK trace (`--trace=lib.ethdev.*`) | Trace points, CTF format | Read with babeltrace or Trace Compass |

**Measure in the right order:** first the NIC counters (does the NIC drop:
`imissed`?), then the pool (`rx_nombuf`), then the core (`perf`), and only
then the code. And always compare with `testpmd` in `io` mode on the same
host. That gives the ceiling of the hardware, so you know how much the
application costs.

# The Exception Path: from KNI to virtio-user

> *Slide 112.* KNI interface.

> *Slide 113.* **Why does KNI exist?** A KNI (Kernel NIC Interface) in DPDK
> is a mechanism that lets a user-space DPDK application create a network
> interface visible to the Linux kernel, as if it were a classic network
> interface (ethX). It lets the user-space DPDK world (which processes
> packets very fast by bypassing the kernel) communicate with the Linux
> network stack (iproute2, netfilter/iptables, system services, etc.). DPDK
> uses poll-mode drivers (PMD) and avoids the kernel to get high
> performance. But sometimes you need the kernel to see the packets, for
> example to: use tcpdump or wireshark; let NetworkManager configure an
> interface; pass some packets through iptables / nftables; expose
> statistics through /sys.

> *Slide 114.* **Simplified operation.** The DPDK application creates a KNI
> interface (e.g. vEth0). This interface appears in Linux through `ip link`:
> `$ ip link show vEth0`. The DPDK application can send packets to the kernel
> (for it to process them with its network stack) and receive packets that
> the kernel sends on this interface. Technically, it uses a KNI kernel
> module provided by DPDK and a ring buffer shared between user space and
> the kernel.

> *Slide 115 (figure).* **Mixed use (modern cards).** The NIC has RX queues
> 0..N-1 for the kernel and queues N..M for DPDK. Hardware filters (set by
> "tools to program filters" through the kernel driver) steer flows to a
> chosen queue index: some go up through the kernel PF driver to the socket
> applications, others go straight to the DPDK application.

> *Slide 116 (figure).* **Architecture.** The DPDK application (user space)
> and the Linux kernel (network stack + tools) exchange packets through ring
> buffers in shared memory: the KNI module.

> *Slide 117.* **Differences with other recent solutions.** KNI has several
> more modern alternatives. **AF_XDP (XDP / eBPF)**: see my previous talk! It
> allows fast communication between user space and the kernel, often more
> efficient and natively supported. **TAP / TUN**: simpler but much slower
> than KNI. TUN (for TUNnel) works at layer 3: it carries IP packets
> (IPv4/IPv6) only. It is typically used for "routed" VPNs: IP traffic is
> encapsulated in a point-to-point tunnel between two machines, without
> carrying all the Ethernet traffic (no broadcast, no MAC). TAP (as in
> "network TAP") works at layer 2: it carries complete Ethernet frames (MAC
> headers + payload). It is mostly used to "extend" or virtualize an
> Ethernet network: bridging with a Linux bridge, connecting VMs...

***[2026 note]*** **KNI was removed in DPDK 23.11** (deprecated since
22.11): `rte_kni` and the `rte_kni.ko` module are gone. The module was out of
tree, broke with each kernel release and could crash the kernel. The
replacements:

![Exception path options in 2026](build/diagrams/ch18-exception.svg)

| Option | How | Speed | Use |
|---|---|---|---|
| **virtio-user + vhost-net** | `--vdev=net_virtio_user0,path=/dev/vhost-net,queues=1,queue_size=1024,iface=dpdk0` | Highest of the "software" options (the kernel's vhost thread does the copy; multiqueue, offloads) | **The official KNI replacement.** A `dpdk0` tap interface appears in Linux |
| **TAP PMD** | `--vdev=net_tap0,iface=dtap0` | Lower (a `read`/`write` system call per packet, with batching via `writev`) | Simple. Also supports rte_flow with TC eBPF for RSS |
| **AF_XDP PMD** | `--vdev=net_af_xdp0,iface=eth1` | Close to native on zero-copy drivers | DPDK *receives* through the kernel driver: the interface stays a kernel interface; XDP picks which packets DPDK gets |
| **Bifurcated driver / flow isolation** | mlx5 with `rte_flow_isolate()`, or SR-IOV VFs for DPDK and the PF for the kernel | Line rate on both sides | The NIC itself splits traffic between the kernel and DPDK (slide 115) |
| **AF_PACKET PMD** | `--vdev=net_af_packet0,iface=eth1` | Low | Tests, very old kernels |

`10-exception-path.c` implements the virtio-user approach. Packets that the
data plane does not handle (here everything except VXLAN, UDP 4789, which the example only counts) are
sent to the kernel through the exception port, and what the kernel sends
back (ARP replies, ICMP, routing protocols) goes out on the NIC:

```
$ sudo ./10-exception-path -l 1 -a 0000:01:00.0 \
      --vdev=net_virtio_user0,path=/dev/vhost-net,queues=1,queue_size=1024,iface=dpdk0
# ip addr add 192.0.2.1/24 dev dpdk0 && ip link set dpdk0 up
# tcpdump -ni dpdk0            # sees the exception traffic
# ping 192.0.2.2               # ARP and ICMP go through the kernel, then DPDK, then the wire
```

To make the kernel interface carry the NIC's MAC address, give the
virtio-user device `mac=` from `rte_eth_macaddr_get()` of the physical port.
That way the kernel answers ARP for the address of the DPDK port. In the
Docker tests, `--vdev=net_tap0` replaces virtio-user (no `/dev/vhost-net`).

# Code Examples in C

> *Slide 118.* Code examples.

> *Slide 119.* **Minimal optimized program.**
>
> ```c
> int main(int argc, char *argv[]) {
>     rte_eal_init(argc, argv);
>     rte_eth_dev_configure(port, 1, 1, &port_conf);
>     rte_eth_rx_queue_setup(port, 0, nb_rxd, socket_id, NULL, mbuf_pool);
>     rte_eth_tx_queue_setup(port, 0, nb_txd, socket_id, NULL);
>     rte_eth_dev_start(port);
>     while (1) {
>         uint16_t nb_rx = rte_eth_rx_burst(port, 0, pkt_burst, BURST_SIZE);
>         for (i = 0; i < nb_rx; i++) {
>             struct rte_mbuf *m = pkt_burst[i];
>             ...
> ```

> *Slides 120-121.* **Minimal example of C code using a PMD (RX → TX).**
>
> ```c
> #include <rte_eal.h>
> #include <rte_ethdev.h>
> #include <rte_mempool.h>
> #include <rte_mbuf.h>
>
> #define NB_MBUFS 8192
> #define MBUF_CACHE_SIZE 250
> #define BURST_SIZE 32
>
> int main(int argc, char *argv[], char *env[])
> {
>     int ret = rte_eal_init(argc, argv);
>     if (ret < 0)
>         rte_exit(EXIT_FAILURE, "EAL error\n");
>     uint16_t portid = 0;
>     // Create the mempool
>     struct rte_mempool *mbuf_pool = rte_pktmbuf_pool_create("MBUF_POOL",
>         NB_MBUFS, MBUF_CACHE_SIZE, 0, RTE_MBUF_DEFAULT_BUF_SIZE, rte_socket_id());
>     // Configure the port
>     struct rte_eth_conf port_conf = {0};
>     rte_eth_dev_configure(portid, 1, 1, &port_conf);
>     // Set up the RX/TX queue
>     rte_eth_rx_queue_setup(portid, 0, 128, rte_socket_id(), NULL, mbuf_pool);
>     rte_eth_tx_queue_setup(portid, 0, 128, rte_socket_id(), NULL);
>     rte_eth_dev_start(portid);
>     printf("DPDK PMD started.\n");
>     struct rte_mbuf *pkts[BURST_SIZE];
>     while (1) {
>         uint16_t nb_rx = rte_eth_rx_burst(portid, 0, pkts, BURST_SIZE);
>         for (int i = 0; i < nb_rx; i++) {
>             // optional processing here
>             rte_eth_tx_burst(portid, 0, &pkts[i], 1);
>         }
>     }
>     return 0;
> }
> ```

***[2026 note]*** The slide code shows the call sequence, but it has bugs
that a real program must avoid:

1. **Return values are ignored.** `rte_pktmbuf_pool_create()` returns NULL
   when hugepages are missing, and each setup call can fail.
2. **Packets that `tx_burst` does not take are leaked.** Each one stays
   allocated, and the pool empties after a few seconds at full rate (then
   `rx_nombuf` climbs and RX stops).
3. **Sending one packet per call** pays the doorbell and the call overhead
   per packet. Send the burst at once.
4. **No NUMA awareness**: `rte_socket_id()` is the node of the *current
   lcore*, not of the NIC. Use `rte_eth_dev_socket_id(portid)`.
5. **No exit path**: no signal handling, `rte_eth_dev_stop()`/`close()` and
   `rte_eal_cleanup()` are never called. Some PMDs need them to release
   hardware resources.
6. `NB_MBUFS` 8192: the mempool guide recommends 2^q − 1 (8191) for the ring
   handler. 250 for the cache is fine; 256 is more usual.

`examples/c/02-skeleton-fwd.c` is the same program with these fixes.

## The examples of this document

All C examples share `common.h` (port setup, signal handling, TX helper).
They build with make or meson, and they all run on virtual devices, so no
NIC is needed to try them:

```
$ cd examples/c && make                      # or: meson setup build && ninja -C build
$ sudo ./02-skeleton-fwd -l 1 --no-huge -m 512 --no-pci \
      --vdev=net_ring0 --vdev=net_ring1      # two in-memory ports
$ make -C .. docker-test                     # build and run everything in a container
```

| File | Shows | Slides |
|---|---|---|
| `01-hello-eal.c` | EAL init, process type, IOVA mode, hugepages, NUMA heaps, TSC, ports, launching on lcores | 70-82 |
| `02-skeleton-fwd.c` | Port setup, RX → TX loop between port pairs, the fixed version of slides 119-121 | 119-121 |
| `03-l2fwd-rss.c` | Multi-queue RSS, one queue per lcore, MAC swap, prefetch, per-lcore stats, a telemetry command, xstats | 97, 100-101, 107 |
| `04-pipeline-ring.c` | RX → workers → TX with `rte_ring`, SP/MC and MP/SC modes, drop accounting, incremental checksum | 102, 138-140 |
| `05-udp-gen.c` | Traffic generator: building packets, TX checksum offload or software checksums, TSC rate pacing | 96, 150 |
| `06-flow-rules.c` | `rte_flow`: queue + mark + count, drop, RSS on a queue subset; query; flush | 103-104 |
| `07-session-table.c` | Stateful tracking: `rte_hash` keyed by a normalized 5-tuple, bulk lookup, aging, top talkers | 62, 152 |
| `08-lpm-router.c` | IPv4 router: `rte_lpm`, bulk lookup, TTL/checksum, MAC rewrite, per-port TX batching | 151 |
| `09-ring-bench.c` | Cycle cost of ring and mempool operations, and a ping-pong between lcores | 108, 138-140 |
| `10-exception-path.c` | Sending unhandled traffic to the kernel through virtio-user (KNI replacement) | 112-117 |

### common.h

````{.c .listing}
/* SPDX-License-Identifier: BSD-3-Clause
 *
 * common.h - helpers shared by the examples of "DPDK on Linux".
 *
 * Header-only on purpose: every example stays a single .c file plus this
 * header, and the document can show both in full.
 *
 * Written against the DPDK 25.11 LTS API (also builds with 24.11).
 */
#ifndef DPDK_EXAMPLES_COMMON_H
#define DPDK_EXAMPLES_COMMON_H

#include <inttypes.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <rte_common.h>
#include <rte_cycles.h>
#include <rte_eal.h>
#include <rte_ethdev.h>
#include <rte_lcore.h>
#include <rte_mbuf.h>
#include <rte_mempool.h>

#define NUM_MBUFS      8191   /* per pool; 2^n - 1 is optimal for rte_mempool */
#define MBUF_CACHE     256    /* per-lcore object cache, must be <= 512 */
#define RX_RING_SIZE   1024   /* descriptors per RX queue */
#define TX_RING_SIZE   1024   /* descriptors per TX queue */
#define BURST_SIZE     32

/* Set by SIGINT/SIGTERM; the polling loops test it once per iteration. */
static volatile bool force_quit;

static void
signal_handler(int signum)
{
	if (signum == SIGINT || signum == SIGTERM) {
		printf("\nSignal %d received, stopping...\n", signum);
		force_quit = true;
	}
}

static inline void
install_signal_handlers(void)
{
	force_quit = false;
	signal(SIGINT, signal_handler);
	signal(SIGTERM, signal_handler);
}

/* NUMA node of a port; SOCKET_ID_ANY (-1) for virtual devices maps to the
 * node of the calling lcore. */
static inline int
port_socket(uint16_t port)
{
	int s = rte_eth_dev_socket_id(port);
	return s >= 0 ? s : (int)rte_socket_id();
}

/* Print "port N: name, MAC, driver, NUMA node". */
static inline void
print_port(uint16_t port)
{
	struct rte_eth_dev_info info;
	struct rte_ether_addr mac;
	char name[RTE_ETH_NAME_MAX_LEN];

	if (rte_eth_dev_info_get(port, &info) != 0 ||
	    rte_eth_macaddr_get(port, &mac) != 0 ||
	    rte_eth_dev_get_name_by_port(port, name) != 0)
		return;
	printf("port %u: %s  mac " RTE_ETHER_ADDR_PRT_FMT "  driver %s  numa %d  "
	       "max rxq %u txq %u\n",
	       port, name, RTE_ETHER_ADDR_BYTES(&mac), info.driver_name,
	       rte_eth_dev_socket_id(port), info.max_rx_queues, info.max_tx_queues);
}

/*
 * Configure and start one port with nb_q RX and nb_q TX queues.
 * - RSS is enabled when nb_q > 1, restricted to the hash types the PMD offers.
 * - MBUF_FAST_FREE is enabled when offered (all mbufs of a TX queue come
 *   from one pool and have refcnt 1, so the PMD may free them in bulk).
 * Returns 0 or a negative errno value.
 */
static inline int
port_init(uint16_t port, struct rte_mempool *pool, uint16_t nb_q)
{
	struct rte_eth_conf conf;
	struct rte_eth_dev_info info;
	struct rte_eth_txconf txconf;
	uint16_t nb_rxd = RX_RING_SIZE, nb_txd = TX_RING_SIZE;
	int ret;

	if (!rte_eth_dev_is_valid_port(port))
		return -EINVAL;
	memset(&conf, 0, sizeof(conf));

	ret = rte_eth_dev_info_get(port, &info);
	if (ret != 0)
		return ret;
	if (nb_q > info.max_rx_queues || nb_q > info.max_tx_queues)
		return -ENOTSUP;

	if (nb_q > 1) {
		conf.rxmode.mq_mode = RTE_ETH_MQ_RX_RSS;
		conf.rx_adv_conf.rss_conf.rss_key = NULL;  /* PMD default key */
		conf.rx_adv_conf.rss_conf.rss_hf =
			(RTE_ETH_RSS_IP | RTE_ETH_RSS_TCP | RTE_ETH_RSS_UDP) &
			info.flow_type_rss_offloads;
	}
	if (info.tx_offload_capa & RTE_ETH_TX_OFFLOAD_MBUF_FAST_FREE)
		conf.txmode.offloads |= RTE_ETH_TX_OFFLOAD_MBUF_FAST_FREE;

	ret = rte_eth_dev_configure(port, nb_q, nb_q, &conf);
	if (ret != 0)
		return ret;
	/* Clamp the ring sizes to the limits of the device. */
	ret = rte_eth_dev_adjust_nb_rx_tx_desc(port, &nb_rxd, &nb_txd);
	if (ret != 0)
		return ret;

	txconf = info.default_txconf;
	txconf.offloads = conf.txmode.offloads;
	for (uint16_t q = 0; q < nb_q; q++) {
		ret = rte_eth_rx_queue_setup(port, q, nb_rxd, port_socket(port),
					     NULL, pool);
		if (ret < 0)
			return ret;
		ret = rte_eth_tx_queue_setup(port, q, nb_txd, port_socket(port),
					     &txconf);
		if (ret < 0)
			return ret;
	}

	ret = rte_eth_dev_start(port);
	if (ret < 0)
		return ret;
	/* Not every PMD supports promiscuous mode (e.g. some VFs): not fatal. */
	if (rte_eth_promiscuous_enable(port) != 0)
		printf("port %u: promiscuous mode not supported\n", port);
	return 0;
}

static inline void
port_close_all(void)
{
	uint16_t port;

	RTE_ETH_FOREACH_DEV(port) {
		struct rte_eth_stats st;

		if (rte_eth_stats_get(port, &st) == 0)
			printf("port %u: rx %" PRIu64 " tx %" PRIu64 " missed %" PRIu64
			       " rx_nombuf %" PRIu64 "\n", port, st.ipackets,
			       st.opackets, st.imissed, st.rx_nombuf);
		rte_eth_dev_stop(port);
		rte_eth_dev_close(port);
	}
}

/* Send a burst, then free whatever the TX ring could not take. */
static inline uint16_t
tx_burst_or_free(uint16_t port, uint16_t q, struct rte_mbuf **pkts, uint16_t n)
{
	uint16_t sent = rte_eth_tx_burst(port, q, pkts, n);

	if (unlikely(sent < n))
		rte_pktmbuf_free_bulk(&pkts[sent], n - sent);
	return sent;
}

#endif /* DPDK_EXAMPLES_COMMON_H */
````

### 01-hello-eal.c

````{.c .listing}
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
````

### 02-skeleton-fwd.c

````{.c .listing}
/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 02-skeleton-fwd.c - the minimal RX -> TX program of the 2025 slides,
 * completed: ports are forwarded in pairs (0 <-> 1, 2 <-> 3, ...), one
 * queue per port, on the main lcore only (run-to-completion).
 *
 * Differences with the slide version:
 *   - every return code is checked;
 *   - packets are sent as a burst (one tx_burst per rx_burst, not per packet);
 *   - mbufs the TX ring could not take are freed (no mempool leak);
 *   - the mempool is created on the NUMA node of the ports;
 *   - Ctrl-C stops the loop and the ports are closed cleanly.
 *
 * Run:
 *   sudo ./02-skeleton-fwd -l 1 -a 0000:01:00.0 -a 0000:01:00.1
 *   sudo ./02-skeleton-fwd -l 1 --no-huge --no-pci --vdev=net_null0 --vdev=net_null1
 */
#include "common.h"

static void
forward_loop(void)
{
	uint16_t nb_ports = rte_eth_dev_count_avail();
	uint64_t total = 0, last_tsc = rte_rdtsc(), hz = rte_get_tsc_hz();

	printf("forwarding on lcore %u, Ctrl-C to stop\n", rte_lcore_id());
	while (!force_quit) {
		for (uint16_t port = 0; port < nb_ports; port++) {
			struct rte_mbuf *pkts[BURST_SIZE];
			uint16_t nb_rx = rte_eth_rx_burst(port, 0, pkts, BURST_SIZE);

			if (nb_rx == 0)
				continue;
			/* port ^ 1: 0 -> 1, 1 -> 0, 2 -> 3, ... */
			total += tx_burst_or_free(port ^ 1, 0, pkts, nb_rx);
		}
		uint64_t now = rte_rdtsc();
		if (now - last_tsc > hz) {           /* once per second */
			printf("forwarded %" PRIu64 " packets\n", total);
			last_tsc = now;
		}
	}
}

int
main(int argc, char **argv)
{
	uint16_t port, nb_ports;
	struct rte_mempool *pool;

	if (rte_eal_init(argc, argv) < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	install_signal_handlers();

	nb_ports = rte_eth_dev_count_avail();
	if (nb_ports < 2 || (nb_ports & 1))
		rte_exit(EXIT_FAILURE, "need an even number of ports (got %u)\n", nb_ports);

	/* One pool for all ports, on the node of port 0. */
	pool = rte_pktmbuf_pool_create("MBUF_POOL", NUM_MBUFS * nb_ports, MBUF_CACHE,
				       0, RTE_MBUF_DEFAULT_BUF_SIZE, port_socket(0));
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "cannot create mbuf pool: %s\n",
			 rte_strerror(rte_errno));

	RTE_ETH_FOREACH_DEV(port) {
		int ret = port_init(port, pool, 1);
		if (ret != 0)
			rte_exit(EXIT_FAILURE, "port %u init failed: %s\n", port,
				 rte_strerror(-ret));
		print_port(port);
		if (port_socket(port) != (int)rte_socket_id())
			printf("WARNING: port %u is on another NUMA node than lcore %u\n",
			       port, rte_lcore_id());
	}

	forward_loop();

	port_close_all();
	rte_eal_cleanup();
	return 0;
}
````

### 03-l2fwd-rss.c

Run with as many lcores as RX queues wanted, then query it from another
terminal:

```
$ sudo ./03-l2fwd-rss -l 1-4 --file-prefix=tt -a 0000:17:00.0 -a 0000:17:00.1
$ dpdk-telemetry.py -f tt                       # then: /l2fwd/stats
$ sudo ./03-l2fwd-rss -l 1-4 ... -- -x          # dump the xstats at exit
```

````{.c .listing}
/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 03-l2fwd-rss.c - multi-queue, multi-core run-to-completion forwarder.
 *
 *   NIC --RSS--> RX queue q  --> worker lcore q --> MAC swap --> TX queue q
 *
 * Each worker lcore owns queue number q on every port: no locks, no shared
 * state on the fast path ("one core <-> one queue <-> local memory").
 * The main lcore prints per-lcore rates every second and exposes them over
 * the telemetry socket as the command /l2fwd/stats.
 *
 * Application options (after "--"):
 *   -x    dump the extended statistics (xstats) of every port at exit
 *
 * Run (one queue per worker lcore, here 3 workers -> 3 queues):
 *   sudo ./03-l2fwd-rss -l 0-3 -a 0000:01:00.0 -- -x
 *   sudo ./03-l2fwd-rss -l 0-3 --no-huge --no-pci --vdev=net_null0,copy=1
 * Query while running:
 *   sudo dpdk-telemetry.py   then   --> /l2fwd/stats
 */
#include "common.h"

#include <getopt.h>
#include <rte_ether.h>
#include <rte_telemetry.h>

#define MAX_WORKERS 64

/* One counter block per lcore, each on its own cache line(s) so that two
 * workers never write to the same line (no false sharing). */
struct lcore_stats {
	uint64_t rx;
	uint64_t tx;
	uint64_t dropped;
} __rte_cache_aligned;

static struct lcore_stats stats[RTE_MAX_LCORE];
static unsigned int worker_lcores[MAX_WORKERS];
static uint16_t nb_workers;
static bool dump_xstats;

static inline void
mac_swap(struct rte_mbuf *m)
{
	struct rte_ether_hdr *eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr *);
	struct rte_ether_addr tmp;

	rte_ether_addr_copy(&eth->src_addr, &tmp);
	rte_ether_addr_copy(&eth->dst_addr, &eth->src_addr);
	rte_ether_addr_copy(&tmp, &eth->dst_addr);
}

/* Worker: queue index = rank of this lcore among the workers. */
static int
worker_main(void *arg)
{
	uint16_t q = (uint16_t)(uintptr_t)arg;
	unsigned int lcore = rte_lcore_id();
	struct lcore_stats *st = &stats[lcore];
	uint16_t port;

	printf("lcore %u polls queue %u of every port\n", lcore, q);
	while (!force_quit) {
		RTE_ETH_FOREACH_DEV(port) {
			struct rte_mbuf *pkts[BURST_SIZE];
			uint16_t nb_rx = rte_eth_rx_burst(port, q, pkts, BURST_SIZE);

			if (nb_rx == 0)
				continue;
			/* Prefetch the next headers while working on the current one. */
			for (uint16_t i = 0; i < nb_rx; i++) {
				if (i + 1 < nb_rx)
					rte_prefetch0(rte_pktmbuf_mtod(pkts[i + 1], void *));
				mac_swap(pkts[i]);
			}
			uint16_t nb_tx = tx_burst_or_free(port, q, pkts, nb_rx);
			st->rx += nb_rx;
			st->tx += nb_tx;
			st->dropped += nb_rx - nb_tx;
		}
	}
	return 0;
}

/* Telemetry callback: {"lcore_3": {"rx": .., "tx": .., "dropped": ..}, ...} */
static int
telemetry_stats(const char *cmd, const char *params, struct rte_tel_data *d)
{
	(void)cmd;
	(void)params;
	rte_tel_data_start_dict(d);
	for (uint16_t w = 0; w < nb_workers; w++) {
		struct rte_tel_data *c = rte_tel_data_alloc();
		char key[32];

		if (c == NULL)
			return -ENOMEM;
		rte_tel_data_start_dict(c);
		rte_tel_data_add_dict_uint(c, "rx", stats[worker_lcores[w]].rx);
		rte_tel_data_add_dict_uint(c, "tx", stats[worker_lcores[w]].tx);
		rte_tel_data_add_dict_uint(c, "dropped", stats[worker_lcores[w]].dropped);
		snprintf(key, sizeof(key), "lcore_%u", worker_lcores[w]);
		rte_tel_data_add_dict_container(d, key, c, 0);  /* d takes ownership */
	}
	return 0;
}

static void
print_xstats(uint16_t port)
{
	int n = rte_eth_xstats_get_names(port, NULL, 0);
	if (n <= 0)
		return;
	struct rte_eth_xstat_name *names = calloc(n, sizeof(*names));
	struct rte_eth_xstat *values = calloc(n, sizeof(*values));

	if (names && values &&
	    rte_eth_xstats_get_names(port, names, n) == n &&
	    rte_eth_xstats_get(port, values, n) == n) {
		printf("xstats of port %u (non-zero):\n", port);
		for (int i = 0; i < n; i++)
			if (values[i].value)
				printf("  %-40s %" PRIu64 "\n",
				       names[values[i].id].name, values[i].value);
	}
	free(names);
	free(values);
}

static void
parse_args(int argc, char **argv)
{
	int opt;

	while ((opt = getopt(argc, argv, "x")) != -1) {
		switch (opt) {
		case 'x': dump_xstats = true; break;
		default:
			rte_exit(EXIT_FAILURE, "usage: %s [EAL options] -- [-x]\n", argv[0]);
		}
	}
}

int
main(int argc, char **argv)
{
	unsigned int lcore;
	uint16_t port;
	struct rte_mempool *pool;

	int ret = rte_eal_init(argc, argv);
	if (ret < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	parse_args(argc - ret, argv + ret);   /* what follows "--" */
	install_signal_handlers();

	RTE_LCORE_FOREACH_WORKER(lcore) {
		if (nb_workers == MAX_WORKERS)
			break;
		worker_lcores[nb_workers++] = lcore;
	}
	if (nb_workers == 0)
		rte_exit(EXIT_FAILURE, "need at least one worker lcore (e.g. -l 0-1)\n");
	if (rte_eth_dev_count_avail() == 0)
		rte_exit(EXIT_FAILURE, "no ethdev port\n");

	/* Enough mbufs for every RX ring + TX ring + per-lcore caches + bursts. */
	unsigned int nb_mbufs = RTE_MAX(rte_eth_dev_count_avail() * nb_workers *
			(RX_RING_SIZE + TX_RING_SIZE + BURST_SIZE) +
			rte_lcore_count() * MBUF_CACHE, 8192u);
	pool = rte_pktmbuf_pool_create("MBUF_POOL", nb_mbufs, MBUF_CACHE, 0,
				       RTE_MBUF_DEFAULT_BUF_SIZE, rte_socket_id());
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "mbuf pool: %s\n", rte_strerror(rte_errno));

	RTE_ETH_FOREACH_DEV(port) {
		ret = port_init(port, pool, nb_workers);
		if (ret != 0)
			rte_exit(EXIT_FAILURE, "port %u: cannot set up %u queues: %s\n",
				 port, nb_workers, rte_strerror(-ret));
		print_port(port);
	}

	rte_telemetry_register_cmd("/l2fwd/stats", telemetry_stats,
				   "Per-lcore rx/tx/dropped counters of 03-l2fwd-rss");

	for (uint16_t w = 0; w < nb_workers; w++)
		rte_eal_remote_launch(worker_main, (void *)(uintptr_t)w, worker_lcores[w]);

	/* Main lcore: once-per-second report. */
	uint64_t prev[RTE_MAX_LCORE] = {0};
	while (!force_quit) {
		rte_delay_ms(1000);
		uint64_t sum = 0;
		for (uint16_t w = 0; w < nb_workers; w++) {
			unsigned int l = worker_lcores[w];
			uint64_t rx = stats[l].rx;   /* single 64-bit load, no lock */
			printf("lcore %2u: %10.3f Mpps  ", l, (rx - prev[l]) / 1e6);
			sum += rx - prev[l];
			prev[l] = rx;
		}
		printf("| total %.3f Mpps\n", sum / 1e6);
	}

	rte_eal_mp_wait_lcore();
	if (dump_xstats)
		RTE_ETH_FOREACH_DEV(port)
			print_xstats(port);
	port_close_all();
	rte_eal_cleanup();
	return 0;
}
````

### 04-pipeline-ring.c

````{.c .listing}
/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 04-pipeline-ring.c - the multi-core pipeline model of the slides:
 *
 *   [RX lcore] --ring rx_to_w (SP/MC)--> [worker lcores] --ring w_to_tx (MP/SC)--> [TX lcore]
 *
 * - The RX lcore is the only producer of rx_to_w  -> single-producer enqueue.
 * - Several workers dequeue from it                -> multi-consumer dequeue.
 * - Several workers enqueue into w_to_tx           -> multi-producer enqueue.
 * - The TX lcore is the only consumer of w_to_tx   -> single-consumer dequeue.
 * The ring flags encode exactly that, so each side uses the cheapest
 * synchronization that is still correct.
 *
 * The worker stage parses Ethernet/IPv4, drops non-IPv4 frames and
 * decrements the TTL (with incremental checksum update): a stand-in for
 * "firewall -> NAT -> ...".
 *
 * Needs >= 3 lcores: main = RX, last = TX, the others are workers.
 *   sudo ./04-pipeline-ring -l 0-3 -a 0000:01:00.0
 *   sudo ./04-pipeline-ring -l 0-3 --no-huge --no-pci --vdev=net_null0
 */
#include "common.h"

#include <rte_ip.h>
#include <rte_ring.h>

#define RING_SIZE 4096

static struct rte_ring *rx_to_w, *w_to_tx;
static uint64_t cnt_rx, cnt_tx, cnt_drop_ring, cnt_drop_parse, cnt_drop_tx;

/* RFC 1624 incremental update: TTL is the high byte of a 16-bit word. */
static inline void
ipv4_dec_ttl(struct rte_ipv4_hdr *ip)
{
	uint32_t sum = (uint16_t)~rte_be_to_cpu_16(ip->hdr_checksum) +
		       (uint16_t)~0x0100u;  /* ~m + m' = ~0x0100 */
	ip->time_to_live--;
	sum = (sum & 0xffff) + (sum >> 16);
	sum = (sum & 0xffff) + (sum >> 16);
	ip->hdr_checksum = rte_cpu_to_be_16((uint16_t)~sum);
}

/* Stage 1: NIC -> ring. Single producer of rx_to_w. */
static void
rx_stage(void)
{
	uint16_t port, nb_ports = rte_eth_dev_count_avail();

	while (!force_quit) {
		for (port = 0; port < nb_ports; port++) {
			struct rte_mbuf *pkts[BURST_SIZE];
			uint16_t n = rte_eth_rx_burst(port, 0, pkts, BURST_SIZE);

			if (n == 0)
				continue;
			for (uint16_t i = 0; i < n; i++)
				pkts[i]->port = port;   /* remember the ingress port */
			unsigned int q = rte_ring_sp_enqueue_burst(rx_to_w, (void **)pkts, n, NULL);
			cnt_rx += n;
			if (q < n) {                    /* ring full: back-pressure = drop */
				__atomic_fetch_add(&cnt_drop_ring, n - q, __ATOMIC_RELAXED);
				rte_pktmbuf_free_bulk(&pkts[q], n - q);
			}
		}
	}
}

/* Stage 2: ring -> process -> ring. Multi-consumer / multi-producer. */
static int
worker_stage(void *arg)
{
	(void)arg;
	struct rte_mbuf *in[BURST_SIZE], *out[BURST_SIZE];

	while (!force_quit) {
		unsigned int n = rte_ring_mc_dequeue_burst(rx_to_w, (void **)in,
							   BURST_SIZE, NULL);
		unsigned int k = 0;

		for (unsigned int i = 0; i < n; i++) {
			struct rte_mbuf *m = in[i];
			struct rte_ether_hdr *eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr *);

			if (m->data_len < sizeof(*eth) + sizeof(struct rte_ipv4_hdr) ||
			    eth->ether_type != rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4)) {
				__atomic_fetch_add(&cnt_drop_parse, 1, __ATOMIC_RELAXED);
				rte_pktmbuf_free(m);
				continue;
			}
			struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr *)(eth + 1);
			if (ip->time_to_live <= 1) {
				__atomic_fetch_add(&cnt_drop_parse, 1, __ATOMIC_RELAXED);
				rte_pktmbuf_free(m);
				continue;
			}
			ipv4_dec_ttl(ip);
			out[k++] = m;
		}
		if (k) {
			unsigned int q = rte_ring_mp_enqueue_burst(w_to_tx, (void **)out, k, NULL);
			if (q < k) {                    /* TX stage too slow */
				__atomic_fetch_add(&cnt_drop_ring, k - q, __ATOMIC_RELAXED);
				rte_pktmbuf_free_bulk(&out[q], k - q);
			}
		}
	}
	return 0;
}

/* Stage 3: ring -> NIC. Single consumer of w_to_tx. Sends back on the
 * ingress port (port ^ 1 would give a two-port forwarder). */
static int
tx_stage(void *arg)
{
	(void)arg;
	struct rte_mbuf *pkts[BURST_SIZE];

	while (!force_quit) {
		unsigned int n = rte_ring_sc_dequeue_burst(w_to_tx, (void **)pkts,
							   BURST_SIZE, NULL);
		/* Group consecutive packets with the same output port. */
		unsigned int start = 0;
		for (unsigned int i = 1; i <= n; i++) {
			if (i == n || pkts[i]->port != pkts[start]->port) {
				uint16_t sent = tx_burst_or_free(pkts[start]->port, 0,
								 &pkts[start], i - start);
				cnt_tx += sent;
				cnt_drop_tx += i - start - sent;   /* TX ring full */
				start = i;
			}
		}
	}
	return 0;
}

int
main(int argc, char **argv)
{
	uint16_t port;
	unsigned int lcore, tx_lcore = RTE_MAX_LCORE;

	if (rte_eal_init(argc, argv) < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	install_signal_handlers();
	if (rte_lcore_count() < 3)
		rte_exit(EXIT_FAILURE, "need >= 3 lcores: RX, worker(s), TX\n");
	if (rte_eth_dev_count_avail() == 0)
		rte_exit(EXIT_FAILURE, "no port\n");

	struct rte_mempool *pool = rte_pktmbuf_pool_create("MBUF_POOL",
			NUM_MBUFS * 2 + 2 * RING_SIZE, MBUF_CACHE, 0,
			RTE_MBUF_DEFAULT_BUF_SIZE, rte_socket_id());
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "mbuf pool: %s\n", rte_strerror(rte_errno));

	/* Ring sizes must be powers of 2 (usable size = count - 1) unless
	 * RING_F_EXACT_SZ is given. Flags give the default enqueue/dequeue mode;
	 * the explicit sp_/mc_/mp_/sc_ calls above make the intent visible. */
	rx_to_w = rte_ring_create("rx_to_w", RING_SIZE, rte_socket_id(), RING_F_SP_ENQ);
	w_to_tx = rte_ring_create("w_to_tx", RING_SIZE, rte_socket_id(), RING_F_SC_DEQ);
	if (rx_to_w == NULL || w_to_tx == NULL)
		rte_exit(EXIT_FAILURE, "ring create: %s\n", rte_strerror(rte_errno));

	RTE_ETH_FOREACH_DEV(port) {
		if (port_init(port, pool, 1) != 0)
			rte_exit(EXIT_FAILURE, "port %u init failed\n", port);
		print_port(port);
	}

	/* Last worker lcore = TX stage, the others = processing workers. */
	RTE_LCORE_FOREACH_WORKER(lcore)
		tx_lcore = lcore;
	RTE_LCORE_FOREACH_WORKER(lcore) {
		if (lcore == tx_lcore)
			rte_eal_remote_launch(tx_stage, NULL, lcore);
		else
			rte_eal_remote_launch(worker_stage, NULL, lcore);
		printf("lcore %u: %s\n", lcore, lcore == tx_lcore ? "TX" : "worker");
	}
	printf("lcore %u: RX (main)\n", rte_lcore_id());
	rx_stage();

	rte_eal_mp_wait_lcore();
	printf("rx %" PRIu64 "  tx %" PRIu64 "  drop(ring full) %" PRIu64
	       "  drop(parse/ttl) %" PRIu64 "  drop(tx full) %" PRIu64 "\n",
	       cnt_rx, cnt_tx, cnt_drop_ring, cnt_drop_parse, cnt_drop_tx);
	port_close_all();
	rte_ring_free(rx_to_w);
	rte_ring_free(w_to_tx);
	rte_eal_cleanup();
	return 0;
}
````

### 05-udp-gen.c

```
$ sudo ./05-udp-gen -l 1 -a 0000:17:00.0 -- -r 1000000 -s 60 -f 256 -d 02:00:00:00:00:02
```

`-r` is the rate in packets per second (0 = as fast as possible), `-s` the
frame size without FCS (60 = a 64-byte frame on the wire), `-f` the number
of UDP source ports to cycle through (so that RSS spreads the flows), `-d`
the destination MAC.

````{.c .listing}
/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 05-udp-gen.c - small UDP traffic generator ("Application 1" of the slides).
 *
 * Builds Ethernet/IPv4/UDP frames in mbufs, lets the NIC compute the IPv4
 * and UDP checksums when it can (TX offload), falls back to software
 * checksums otherwise, and paces the output with the TSC.
 *
 * Application options (after "--"):
 *   -r PPS      target rate in packets/s (0 = as fast as possible, default)
 *   -s SIZE     frame size without FCS, 60..1514 (default 60 -> 64 on the wire)
 *   -f FLOWS    number of UDP source ports to cycle through (default 1),
 *               so that RSS on the receiver spreads the flows over queues
 *   -d MAC      destination MAC (default ff:ff:ff:ff:ff:ff)
 *
 * Run:
 *   sudo ./05-udp-gen -l 1 -a 0000:01:00.0 -- -r 1000000 -f 64
 *   sudo ./05-udp-gen -l 1 --no-huge --no-pci --vdev=net_null0 -- -s 128
 */
#include "common.h"

#include <getopt.h>
#include <rte_ip.h>
#include <rte_udp.h>

static uint64_t rate_pps;
static uint16_t frame_size = 60;
static uint16_t nb_flows = 1;
static struct rte_ether_addr dst_mac = {{0xff, 0xff, 0xff, 0xff, 0xff, 0xff}};
static bool hw_cksum;

static void
parse_args(int argc, char **argv)
{
	int opt;

	while ((opt = getopt(argc, argv, "r:s:f:d:")) != -1) {
		switch (opt) {
		case 'r': rate_pps = strtoull(optarg, NULL, 0); break;
		case 's': frame_size = (uint16_t)atoi(optarg); break;
		case 'f': nb_flows = (uint16_t)RTE_MAX(atoi(optarg), 1); break;
		case 'd':
			if (rte_ether_unformat_addr(optarg, &dst_mac) != 0)
				rte_exit(EXIT_FAILURE, "bad MAC %s\n", optarg);
			break;
		default:
			rte_exit(EXIT_FAILURE, "usage: %s [EAL] -- [-r pps] [-s size] "
				 "[-f flows] [-d mac]\n", argv[0]);
		}
	}
	if (frame_size < 60 || frame_size > 1514)
		rte_exit(EXIT_FAILURE, "frame size must be 60..1514\n");
}

/* Fill one mbuf with Ethernet + IPv4 + UDP headers and a zeroed payload. */
static void
build_packet(struct rte_mbuf *m, const struct rte_ether_addr *src_mac, uint16_t sport)
{
	const uint16_t l2 = sizeof(struct rte_ether_hdr);
	const uint16_t l3 = sizeof(struct rte_ipv4_hdr);

	char *p = rte_pktmbuf_append(m, frame_size);  /* sets data_len/pkt_len */
	memset(p, 0, frame_size);

	struct rte_ether_hdr *eth = (struct rte_ether_hdr *)p;
	rte_ether_addr_copy(&dst_mac, &eth->dst_addr);
	rte_ether_addr_copy(src_mac, &eth->src_addr);
	eth->ether_type = rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4);

	struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr *)(p + l2);
	ip->version_ihl = RTE_IPV4_VHL_DEF;               /* version 4, IHL 5 */
	ip->time_to_live = 64;
	ip->next_proto_id = IPPROTO_UDP;
	ip->total_length = rte_cpu_to_be_16(frame_size - l2);
	ip->src_addr = rte_cpu_to_be_32(RTE_IPV4(198, 18, 0, 1));  /* RFC 2544 range */
	ip->dst_addr = rte_cpu_to_be_32(RTE_IPV4(198, 19, 0, 1));

	struct rte_udp_hdr *udp = (struct rte_udp_hdr *)(p + l2 + l3);
	udp->src_port = rte_cpu_to_be_16(sport);
	udp->dst_port = rte_cpu_to_be_16(9);               /* discard */
	udp->dgram_len = rte_cpu_to_be_16(frame_size - l2 - l3);

	m->l2_len = l2;
	m->l3_len = l3;
	if (hw_cksum) {
		/* NIC computes both checksums; the UDP field must hold the
		 * pseudo-header checksum (see rte_ipv4_phdr_cksum). */
		m->ol_flags |= RTE_MBUF_F_TX_IPV4 | RTE_MBUF_F_TX_IP_CKSUM |
			       RTE_MBUF_F_TX_UDP_CKSUM;
		udp->dgram_cksum = rte_ipv4_phdr_cksum(ip, m->ol_flags);
	} else {
		ip->hdr_checksum = rte_ipv4_cksum(ip);
		udp->dgram_cksum = rte_ipv4_udptcp_cksum(ip, udp);
	}
}

int
main(int argc, char **argv)
{
	const uint16_t port = 0;
	struct rte_eth_dev_info info;
	struct rte_ether_addr src_mac;

	int ret = rte_eal_init(argc, argv);
	if (ret < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	parse_args(argc - ret, argv + ret);
	install_signal_handlers();
	if (!rte_eth_dev_is_valid_port(port))
		rte_exit(EXIT_FAILURE, "no port 0\n");

	struct rte_mempool *pool = rte_pktmbuf_pool_create("MBUF_POOL", NUM_MBUFS,
			MBUF_CACHE, 0, RTE_MBUF_DEFAULT_BUF_SIZE, port_socket(port));
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "mbuf pool: %s\n", rte_strerror(rte_errno));

	/* port_init() does not request checksum offloads: do it here. */
	if (rte_eth_dev_info_get(port, &info) != 0)
		rte_exit(EXIT_FAILURE, "cannot get info of port %u\n", port);
	const uint64_t want = RTE_ETH_TX_OFFLOAD_IPV4_CKSUM | RTE_ETH_TX_OFFLOAD_UDP_CKSUM;
	hw_cksum = (info.tx_offload_capa & want) == want;
	{
		struct rte_eth_conf conf = {0};
		struct rte_eth_txconf txc = info.default_txconf;
		uint16_t nrx = RX_RING_SIZE, ntx = TX_RING_SIZE;

		if (hw_cksum)
			conf.txmode.offloads |= want;
		txc.offloads = conf.txmode.offloads;
		if (rte_eth_dev_configure(port, 1, 1, &conf) != 0 ||
		    rte_eth_dev_adjust_nb_rx_tx_desc(port, &nrx, &ntx) != 0 ||
		    rte_eth_rx_queue_setup(port, 0, nrx, port_socket(port), NULL, pool) != 0 ||
		    rte_eth_tx_queue_setup(port, 0, ntx, port_socket(port), &txc) != 0 ||
		    rte_eth_dev_start(port) != 0)
			rte_exit(EXIT_FAILURE, "port %u setup failed\n", port);
	}
	if (rte_eth_macaddr_get(port, &src_mac) != 0)
		rte_exit(EXIT_FAILURE, "cannot get MAC of port %u\n", port);
	print_port(port);
	printf("checksums: %s, size %u, flows %u, rate %s\n",
	       hw_cksum ? "NIC offload" : "software", frame_size, nb_flows,
	       rate_pps ? "paced" : "line rate");

	const uint64_t hz = rte_get_tsc_hz();
	/* TSC ticks between two bursts at the requested rate. */
	const uint64_t gap = rate_pps ? hz * BURST_SIZE / rate_pps : 0;
	uint64_t next = rte_rdtsc(), last_report = next, sent = 0, prev_sent = 0;
	uint16_t flow = 0;

	while (!force_quit) {
		struct rte_mbuf *pkts[BURST_SIZE];

		if (gap) {
			while (rte_rdtsc() < next)
				rte_pause();
			next += gap;
		}
		if (rte_pktmbuf_alloc_bulk(pool, pkts, BURST_SIZE) != 0)
			continue;                    /* pool empty: TX ring is full */
		for (int i = 0; i < BURST_SIZE; i++) {
			build_packet(pkts[i], &src_mac, 1024 + flow);
			flow = (uint16_t)((flow + 1) % nb_flows);
		}
		sent += tx_burst_or_free(port, 0, pkts, BURST_SIZE);

		uint64_t now = rte_rdtsc();
		if (now - last_report >= hz) {
			double mpps = (sent - prev_sent) * (double)hz / (now - last_report) / 1e6;
			/* +24 bytes per frame on the wire: FCS 4 + preamble/SFD 8 + IFG 12 */
			printf("%.3f Mpps  %.3f Gbit/s on the wire\n", mpps,
			       mpps * (frame_size + 24) * 8 / 1e3);
			prev_sent = sent;
			last_report = now;
		}
	}

	port_close_all();
	rte_eal_cleanup();
	return 0;
}
````

### 06-flow-rules.c

````{.c .listing}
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
````

### 07-session-table.c

With the test capture of `examples/python/make-test-pcap.py` (23 TCP/UDP
flows plus ARP), it reports `sessions: 23 active`:

```
$ python3 ../python/make-test-pcap.py /tmp/test.pcap
$ sudo ./07-session-table -l 1 --no-huge -m 512 --no-pci \
      --vdev=net_pcap0,rx_pcap=/tmp/test.pcap,infinite_rx=1
sessions: 23 active, 0 aged out
```

````{.c .listing}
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
````

### 08-lpm-router.c

````{.c .listing}
/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 08-lpm-router.c - IPv4 forwarding with a longest-prefix-match table
 * ("Application 2 - Router" of the slides, the data plane of l3fwd).
 *
 * - Routes live in an rte_lpm (DIR-24-8: one memory access for prefixes up
 *   to /24, two for longer ones).
 * - The next hop is an index into a small table that holds the output port
 *   and the destination MAC (what ARP/ND would have resolved).
 * - The burst is looked up with rte_lpm_lookup_bulk(), TTL is decremented,
 *   the checksum recomputed, the MAC addresses rewritten, and packets are
 *   grouped per output port before rte_eth_tx_burst().
 * - Unroutable packets (with DEFAULT_NH = -1), TTL <= 1 and non-IPv4 frames are dropped and
 *   counted (a real router would punt them to the kernel, see 10-exception-path).
 *
 * Routes are hard-coded below; a control plane (FRR, BIRD...) would feed
 * them from the kernel routing table through Netlink.
 *
 *   sudo ./08-lpm-router -l 1 -a 0000:01:00.0 -a 0000:01:00.1
 */
#include "common.h"

#include <rte_ip.h>
#include <rte_lpm.h>

#define MAX_PORTS 16

struct next_hop {
	uint16_t port;
	struct rte_ether_addr mac;     /* MAC of the neighbor */
};

static struct next_hop next_hops[] = {
	{0, {{0x02, 0, 0, 0, 0, 0x01}}},   /* 0: via port 0 */
	{1, {{0x02, 0, 0, 0, 0, 0x02}}},   /* 1: via port 1 */
	{1, {{0x02, 0, 0, 0, 0, 0x03}}},   /* 2: other gateway on port 1 */
};

static const struct {
	uint8_t a, b, c, d, depth;
	uint32_t nh;
} routes[] = {
	{198, 18, 0, 0, 15, 0},        /* 198.18.0.0/15 -> nh 0 */
	{10, 0, 0, 0, 8, 1},           /* 10.0.0.0/8    -> nh 1 */
	{10, 1, 2, 0, 24, 2},          /* 10.1.2.0/24   -> nh 2 (more specific) */
};
/* rte_lpm accepts depths 1..32 only: the default route (0.0.0.0/0) is
 * applied on a lookup miss. Set to -1 to drop unroutable packets. */
#define DEFAULT_NH 1

static struct rte_ether_addr port_mac[MAX_PORTS];
static uint64_t dropped;

static void
route_burst(struct rte_lpm *lpm, struct rte_mbuf **pkts, uint16_t n)
{
	uint32_t dst[BURST_SIZE], hop[BURST_SIZE];
	struct rte_mbuf *out[MAX_PORTS][BURST_SIZE];
	uint16_t nb_out[MAX_PORTS] = {0};

	/* 1. Collect the destination addresses (host order for rte_lpm). */
	for (uint16_t i = 0; i < n; i++) {
		struct rte_ether_hdr *eth = rte_pktmbuf_mtod(pkts[i], struct rte_ether_hdr *);
		struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr *)(eth + 1);

		dst[i] = (eth->ether_type == RTE_BE16(RTE_ETHER_TYPE_IPV4))
			 ? rte_be_to_cpu_32(ip->dst_addr) : 0;
	}
	/* 2. One bulk lookup; misses are flagged without the VALID bit. */
	rte_lpm_lookup_bulk(lpm, dst, hop, n);

	/* 3. Rewrite and sort per output port. */
	for (uint16_t i = 0; i < n; i++) {
		struct rte_mbuf *m = pkts[i];
		struct rte_ether_hdr *eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr *);
		struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr *)(eth + 1);

		int nh_idx = (hop[i] & RTE_LPM_LOOKUP_SUCCESS) ? (int)(hop[i] & 0x00ffffff)
							       : DEFAULT_NH;
		if (dst[i] == 0 || nh_idx < 0 || ip->time_to_live <= 1) {
			dropped++;
			rte_pktmbuf_free(m);
			continue;
		}
		const struct next_hop *nh = &next_hops[nh_idx];
		ip->time_to_live--;
		ip->hdr_checksum = 0;
		ip->hdr_checksum = rte_ipv4_cksum(ip);
		rte_ether_addr_copy(&nh->mac, &eth->dst_addr);
		rte_ether_addr_copy(&port_mac[nh->port], &eth->src_addr);
		out[nh->port][nb_out[nh->port]++] = m;
	}
	for (uint16_t p = 0; p < MAX_PORTS; p++)
		if (nb_out[p])
			tx_burst_or_free(p, 0, out[p], nb_out[p]);
}

int
main(int argc, char **argv)
{
	uint16_t port;

	if (rte_eal_init(argc, argv) < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	install_signal_handlers();
	uint16_t nb_ports = rte_eth_dev_count_avail();
	if (nb_ports < 2 || nb_ports > MAX_PORTS)
		rte_exit(EXIT_FAILURE, "need 2..%d ports\n", MAX_PORTS);

	struct rte_lpm_config cfg = {
		.max_rules = 1024,
		.number_tbl8s = 256,       /* one tbl8 group per prefix longer than /24 */
	};
	struct rte_lpm *lpm = rte_lpm_create("routes", (int)rte_socket_id(), &cfg);
	if (lpm == NULL)
		rte_exit(EXIT_FAILURE, "rte_lpm_create: %s\n", rte_strerror(rte_errno));
	for (unsigned int r = 0; r < RTE_DIM(routes); r++) {
		uint32_t ip = RTE_IPV4(routes[r].a, routes[r].b, routes[r].c, routes[r].d);
		if (rte_lpm_add(lpm, ip, routes[r].depth, routes[r].nh) < 0)
			rte_exit(EXIT_FAILURE, "cannot add route %u\n", r);
		printf("route %u.%u.%u.%u/%u -> port %u\n", routes[r].a, routes[r].b,
		       routes[r].c, routes[r].d, routes[r].depth,
		       next_hops[routes[r].nh].port);
	}
	if (DEFAULT_NH >= 0)
		printf("route 0.0.0.0/0 -> port %u (on lookup miss)\n",
		       next_hops[DEFAULT_NH].port);

	struct rte_mempool *pool = rte_pktmbuf_pool_create("MBUF_POOL", NUM_MBUFS * nb_ports,
			MBUF_CACHE, 0, RTE_MBUF_DEFAULT_BUF_SIZE, rte_socket_id());
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "mbuf pool\n");
	RTE_ETH_FOREACH_DEV(port) {
		if (port_init(port, pool, 1) != 0 ||
		    rte_eth_macaddr_get(port, &port_mac[port]) != 0)
			rte_exit(EXIT_FAILURE, "port %u init failed\n", port);
		print_port(port);
	}

	/* A quick self-test of the table before forwarding. */
	uint32_t nh;
	if (rte_lpm_lookup(lpm, RTE_IPV4(10, 1, 2, 3), &nh) == 0)
		printf("lookup 10.1.2.3 -> next hop %u (expected 2)\n", nh);

	while (!force_quit) {
		RTE_ETH_FOREACH_DEV(port) {
			struct rte_mbuf *pkts[BURST_SIZE];
			uint16_t n = rte_eth_rx_burst(port, 0, pkts, BURST_SIZE);
			if (n)
				route_burst(lpm, pkts, n);
		}
	}

	printf("dropped (no route / ttl / not ipv4): %" PRIu64 "\n", dropped);
	port_close_all();
	rte_lpm_free(lpm);
	rte_eal_cleanup();
	return 0;
}
````

### 09-ring-bench.c

````{.c .listing}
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
````

### 10-exception-path.c

````{.c .listing}
/* SPDX-License-Identifier: BSD-3-Clause
 *
 * 10-exception-path.c - what replaced KNI (removed in DPDK 23.11):
 * exchange packets with the Linux network stack through a virtual device.
 *
 *   NIC (port 0) --rx--> classify --+--> fast path: handled here (UDP 4789 counted, then dropped)
 *                                   +--> slow path: everything else to the kernel via port 1
 *   kernel --> port 1 --rx--> NIC (port 0) tx
 *
 * Port 1 is a virtual device, chosen on the command line:
 *   --vdev=net_tap0,iface=dpdk0                    TAP PMD (simple, ~1-2 Mpps)
 *   --vdev=virtio_user0,path=/dev/vhost-net,queues=1,queue_size=1024,iface=dpdk0
 *                                                  virtio-user + vhost-net (faster,
 *                                                  the documented KNI replacement)
 * The kernel then sees an interface "dpdk0": give it the address of the
 * NIC and ARP, ICMP, SSH, BGP... work through the kernel, while the bulk
 * traffic stays on the DPDK fast path.
 *
 *   sudo ./10-exception-path -l 1 -a 0000:01:00.0 --vdev=net_tap0,iface=dpdk0
 *   sudo ip addr add 192.0.2.10/24 dev dpdk0 && sudo ip link set dpdk0 up
 *   tcpdump -ni dpdk0      (the kernel only sees the slow-path packets)
 */
#include "common.h"

#include <rte_ip.h>
#include <rte_udp.h>

#define PHY_PORT 0
#define EXC_PORT 1
#define FAST_UDP_PORT 4789          /* e.g. VXLAN: handled by the data plane */

static uint64_t fast, slow, from_kernel;

/* Fast path = IPv4/UDP to FAST_UDP_PORT; everything else is "exception". */
static inline bool
is_fast_path(struct rte_mbuf *m)
{
	struct rte_ether_hdr *eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr *);
	if (eth->ether_type != RTE_BE16(RTE_ETHER_TYPE_IPV4))
		return false;              /* ARP, IPv6, LLDP... -> kernel */
	struct rte_ipv4_hdr *ip = (struct rte_ipv4_hdr *)(eth + 1);
	if (ip->next_proto_id != IPPROTO_UDP)
		return false;
	struct rte_udp_hdr *udp = (struct rte_udp_hdr *)((uint8_t *)ip + rte_ipv4_hdr_len(ip));
	return udp->dst_port == RTE_BE16(FAST_UDP_PORT);
}

int
main(int argc, char **argv)
{
	if (rte_eal_init(argc, argv) < 0)
		rte_exit(EXIT_FAILURE, "EAL init failed\n");
	install_signal_handlers();
	if (rte_eth_dev_count_avail() != 2)
		rte_exit(EXIT_FAILURE, "need exactly 2 ports: the NIC and a "
			 "--vdev=net_tap0 or virtio_user0\n");

	struct rte_mempool *pool = rte_pktmbuf_pool_create("MBUF_POOL", NUM_MBUFS * 2,
			MBUF_CACHE, 0, RTE_MBUF_DEFAULT_BUF_SIZE, port_socket(PHY_PORT));
	if (pool == NULL)
		rte_exit(EXIT_FAILURE, "mbuf pool\n");
	for (uint16_t p = 0; p < 2; p++) {
		if (port_init(p, pool, 1) != 0)
			rte_exit(EXIT_FAILURE, "port %u init failed\n", p);
		print_port(p);
	}

	uint64_t last = rte_rdtsc(), hz = rte_get_tsc_hz();
	while (!force_quit) {
		struct rte_mbuf *pkts[BURST_SIZE], *to_kernel[BURST_SIZE];
		uint16_t n, nk = 0;

		/* NIC -> classify */
		n = rte_eth_rx_burst(PHY_PORT, 0, pkts, BURST_SIZE);
		for (uint16_t i = 0; i < n; i++) {
			if (is_fast_path(pkts[i])) {
				fast++;
				rte_pktmbuf_free(pkts[i]);  /* real app: decap, forward... */
			} else {
				to_kernel[nk++] = pkts[i];
			}
		}
		if (nk)
			slow += tx_burst_or_free(EXC_PORT, 0, to_kernel, nk);

		/* kernel -> NIC (ARP replies, ICMP, TCP of local daemons...) */
		n = rte_eth_rx_burst(EXC_PORT, 0, pkts, BURST_SIZE);
		if (n)
			from_kernel += tx_burst_or_free(PHY_PORT, 0, pkts, n);

		if (rte_rdtsc() - last > hz) {
			last = rte_rdtsc();
			printf("fast path %" PRIu64 "  to kernel %" PRIu64
			       "  from kernel %" PRIu64 "\n", fast, slow, from_kernel);
		}
	}

	port_close_all();
	rte_eal_cleanup();
	return 0;
}
````

### Build files

````{.makefile .listing}
# Makefile - build the DPDK examples with pkg-config (the method the DPDK
# documentation recommends for applications outside the DPDK tree).
#
#   make                 dynamic link against the installed libdpdk
#   make STATIC=1        static link (libdpdk.a); the binary then runs on a
#                        host without DPDK installed
#   make PKGCONF="pkg-config --define-prefix" PKG_CONFIG_PATH=/opt/dpdk/lib/x86_64-linux-gnu/pkgconfig
#
# A meson.build is also provided: meson setup build && ninja -C build

PKGCONF ?= pkg-config
CC      ?= cc

ifeq ($(shell $(PKGCONF) --exists libdpdk && echo 0),)
$(error "libdpdk not found by $(PKGCONF): install DPDK or set PKG_CONFIG_PATH")
endif

CFLAGS  ?= -O3 -g
CFLAGS  += -Wall -Wextra -Wno-unused-parameter $(shell $(PKGCONF) --cflags libdpdk)
# rte_* inline functions need the CPU flags DPDK was built with; pkg-config
# --cflags already carries -march=... (native or the configured platform).

ifeq ($(STATIC),1)
LDLIBS  += $(shell $(PKGCONF) --static --libs libdpdk)
else
LDLIBS  += $(shell $(PKGCONF) --libs libdpdk)
endif

SRCS  := $(sort $(wildcard [0-9][0-9]-*.c))
PROGS := $(SRCS:.c=)

.PHONY: all clean
all: $(PROGS)

%: %.c common.h
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS) $(LDLIBS)

clean:
	rm -f $(PROGS)
````

````{.meson .listing}
# meson.build - build the C examples with Meson (alternative to the Makefile)
#   meson setup build && ninja -C build
project('dpdk-examples', 'c', default_options: ['c_std=gnu11', 'warning_level=2', 'buildtype=release'])

dpdk = dependency('libdpdk')        # pkg-config; add static: true for libdpdk.a
add_project_arguments('-Wno-unused-parameter', language: 'c')

foreach ex : ['01-hello-eal', '02-skeleton-fwd', '03-l2fwd-rss', '04-pipeline-ring',
              '05-udp-gen', '06-flow-rules', '07-session-table', '08-lpm-router',
              '09-ring-bench', '10-exception-path']
  executable(ex, ex + '.c', dependencies: dpdk)
endforeach
````

# Other Languages and Bindings

DPDK is a C library, and most of its fast path is made of `static inline`
functions in headers: `rte_eth_rx_burst()`, `rte_eth_tx_burst()`,
`rte_pktmbuf_mtod()`, `rte_pktmbuf_free()`, `rte_ring_enqueue_burst()`,
`rte_mempool_get()`... They are inline so that the compiler can optimize
them into the caller. As a consequence, **they have no symbol in the shared
libraries**, and a foreign function interface (cgo, Rust FFI, ctypes, Java
FFM, P/Invoke) cannot call them directly. There are two ways around it:

1. **Compile the headers**: C++ includes them as they are (they have
   `extern "C"` guards and are checked by the DPDK CI with a C++ compiler).
   Zig's `@cImport` and Rust's `bindgen` with `--wrap-static-fns` also
   generate callable wrappers for inline functions.
2. **A C shim**: a small C file that turns the inline functions you need
   into real functions, with an ABI that is simple to bind
   (`examples/shim/dpdk_shim.c`). The call costs a few nanoseconds, so the
   shim's API works **per burst**, not per packet: one call receives 32
   packets, and the hot per-packet loop stays in C when it must.

![How each language reaches DPDK](build/diagrams/ch22-bindings.svg)

The second constraint is **threads**. An lcore is an OS thread pinned to a
CPU, and DPDK keeps per-lcore state in thread-local variables
(`rte_lcore_id()`, mempool caches). The language runtime must not move the
work to another thread: Go needs `runtime.LockOSThread()`, and a garbage
collector must not stop the polling thread for long. Rust and C++ have no
such issue.

## Bindings available in 2026

Status as checked in December 2026. Many third-party bindings follow DPDK
releases poorly, so check the last commit and the DPDK version a binding
targets before depending on it.

| Language | Project | Approach | Status |
|---|---|---|---|
| **C** | DPDK itself | Native headers | Reference API |
| **C++** | Native headers | `extern "C"`, used directly; wrappers such as `examples/cpp/dpdk.hpp` | Fully usable (Seastar, PcapPlusPlus, F-Stack, VPP plugins, TRex are C/C++ on DPDK) |
| **C++** | PcapPlusPlus (`DpdkDevice`) | High-level C++ classes over DPDK | Maintained |
| **C++** | Seastar | Its own native stack over DPDK (shared-nothing framework of ScyllaDB) | Maintained; DPDK support optional |
| **Rust** | In-tree Rust bindings (RFC on `dev@dpdk.org`, 2025) | `bindgen` over the installed headers, safe wrappers on top | Proposed; check the mailing list for its state before relying on it |
| **Rust** | ANLAB-KAIST/rust-dpdk | bindgen + generated wrappers for inline functions | Research project, last tested with DPDK 22.11 |
| **Rust** | lemonrock/dpdk | Large hand-written binding | Old; AGPL license |
| **Rust** | capsule | Framework for network functions | Archived |
| **Rust** | `examples/rust` of this document | C shim + `cc` crate + safe RAII types | Tested with 25.11 |
| **Go** | usnistgov/ndn-dpdk (`ndn-dpdk/dpdk/...`) | cgo, with C code for the fast path | Maintained as part of NDN-DPDK; packages for EAL, mempool, mbuf, ring, ethdev, cryptodev |
| **Go** | NFF-Go (Intel) | Network function framework over DPDK | Archived |
| **Go** | `examples/go` of this document | cgo + C shim | Tested with 25.11 |
| **Python** | None for the fast path | Interpreter speed (≈ 1 µs per operation) cannot handle Mpps | Use Python for control, tests and telemetry: Scapy, the DPDK usertools, DTS (the DPDK test framework is in Python) |
| **Lua** | pktgen-dpdk, MoonGen/libmoon | LuaJIT FFI; scripts drive a C (or JIT-compiled) data path | pktgen maintained; MoonGen/libmoon dated |
| **Zig** | `@cImport` of `rte_*.h` | Zig translates C headers, including inline functions | Works in principle; macros such as `RTE_LCORE_FOREACH` must be rewritten |
| **C# / .NET** | P/Invoke over a shim | Function pointers or `DllImport` to a C shim | No well-known maintained binding |
| **Java** | FFM API (Java 22+), `jextract` | Generates Java bindings from headers; inline functions need a shim | No well-known maintained binding |
| **Others** | OCaml, Haskell, Nim, D... | Same shim technique | Experiments only |

Higher-level stacks are often a better choice than a raw binding:
**VPP** (vector packet processing, C, with a Python/Go/C++ control API), **OVS-DPDK**,
**F-Stack** (FreeBSD TCP/IP stack over DPDK, socket-like API), **Seastar**,
**TRex** and **grout** (a DPDK router with a CLI and a C API). By contrast,
Cilium and Envoy, often cited next to DPDK, do not use it: Cilium is built
on eBPF/XDP, and Envoy on kernel sockets.

## The C shim

````{.c .listing}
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
````

````{.c .listing}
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
````

## C++23

`examples/cpp/dpdk.hpp` is a header-only layer of about 300 lines. It keeps
the C fast path (the inline functions are called directly) and adds what
C++ does well:

- **RAII**: `Eal`, `PktPool`, `Port` and `Ring<T>` release their resources in
  reverse order of creation, also on early returns.
- **`std::expected<T, Error>`** instead of a negative errno plus `rte_errno`.
- **`Burst<N>`**: a fixed array of mbuf pointers that frees what it still
  holds when it goes out of scope, so a packet cannot leak through an early
  `continue`. `Port::tx(burst)` frees what the NIC did not take.
- **`std::span`** views over packet bytes, and `header<T>(m, offset)` that
  checks the length.
- **`Ring<T>`**: typed, with the sync mode as an enum.

```cpp
auto [eal, args] = dpdk::Eal::init(argc, argv).value();    // throws on error
auto pool = dpdk::PktPool::create("pool", 8191, rte_socket_id()).value();
auto port = dpdk::Port::open(0, pool).value();

dpdk::Burst<32> burst;
while (!quit) {
    if (port.rx(burst) == 0)
        continue;
    burst.filter([](rte_mbuf* m) {                 // drop what is not IPv4
        auto* eth = dpdk::header<rte_ether_hdr>(m);
        return eth && eth->ether_type == rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4);
    });
    port.tx(burst);                                // unsent packets are freed
}
```

`fwd.cpp` counts EtherTypes and IP protocols and prints them with
`std::print`. In the Docker image, on `net_null` virtual ports, it forwarded
about 50 Mpps on one core: the C++ layer adds no measurable cost.
`pipeline.cpp` is a two-stage pipeline with a typed ring and per-worker
`std::unordered_map` counters of UDP destination ports. Compile with
`g++ -std=c++23` (GCC 14+ or Clang 18+ with libstdc++ 14 for `<print>`).

````{.cpp .listing}
// SPDX-License-Identifier: BSD-3-Clause
//
// dpdk.hpp - a thin, header-only C++23 layer over the DPDK C API.
//
// DPDK headers are C++-compatible (extern "C" guards, checked by the DPDK
// CI), so C++ calls the static inline fast-path functions directly: no
// shim, no overhead. This header only adds what C++ is good at:
//   - RAII: the EAL, mempools, rings and ports are released in reverse order
//     of creation, also when an exception or an early return happens;
//   - std::expected<T, Error> instead of "negative errno + rte_errno";
//   - std::span views over bursts and packet bytes (bounds-checked in
//     debug builds, zero-cost in release builds);
//   - a typed Ring<T> on top of rte_ring (void * in C).
// Nothing here allocates on the fast path.
#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <rte_eal.h>
#include <rte_errno.h>
#include <rte_ethdev.h>
#include <rte_lcore.h>
#include <rte_mbuf.h>
#include <rte_ring.h>

namespace dpdk {

// ---------------------------------------------------------------- errors
struct Error {
    int code;              // positive errno value
    std::string what;
    std::string message() const { return std::format("{}: {}", what, rte_strerror(code)); }
};

template <typename T>
using Result = std::expected<T, Error>;

inline std::unexpected<Error> fail(int code, std::string what) {
    return std::unexpected(Error{code < 0 ? -code : code, std::move(what)});
}

// ---------------------------------------------------------------- EAL
// Owns the EAL: rte_eal_cleanup() runs in the destructor. Keep it the first
// object created and the last destroyed (declare it first in main()).
class Eal {
public:
    // Takes argv as given to main(); returns the arguments after "--".
    static Result<std::pair<Eal, std::vector<std::string_view>>> init(int argc, char** argv) {
        int n = rte_eal_init(argc, argv);
        if (n < 0)
            return fail(rte_errno, "rte_eal_init");
        std::vector<std::string_view> rest;
        for (int i = n + 1; i < argc; ++i)   // argv[n] is the program name again
            rest.emplace_back(argv[i]);
        return std::pair{Eal{}, std::move(rest)};
    }
    Eal(Eal&& o) noexcept : owner_{std::exchange(o.owner_, false)} {}
    Eal(const Eal&) = delete;
    Eal& operator=(const Eal&) = delete;
    ~Eal() { if (owner_) rte_eal_cleanup(); }

private:
    Eal() = default;
    bool owner_ = true;
};

// ---------------------------------------------------------------- mempool
class PktPool {
public:
    static Result<PktPool> create(const char* name, unsigned n, int socket,
                                  unsigned cache = 256,
                                  uint16_t room = RTE_MBUF_DEFAULT_BUF_SIZE) {
        rte_mempool* mp = rte_pktmbuf_pool_create(name, n, cache, 0, room, socket);
        if (mp == nullptr)
            return fail(rte_errno, std::format("mempool {}", name));
        return PktPool{mp};
    }
    PktPool(PktPool&& o) noexcept : mp_{std::exchange(o.mp_, nullptr)} {}
    PktPool(const PktPool&) = delete;
    ~PktPool() { rte_mempool_free(mp_); }   // NULL is accepted
    rte_mempool* get() const { return mp_; }
    unsigned in_use() const { return rte_mempool_in_use_count(mp_); }

private:
    explicit PktPool(rte_mempool* mp) : mp_{mp} {}
    rte_mempool* mp_;
};

// ---------------------------------------------------------------- packets
// Byte view of the first segment of an mbuf.
inline std::span<std::byte> bytes(rte_mbuf* m) {
    return {rte_pktmbuf_mtod(m, std::byte*), rte_pktmbuf_data_len(m)};
}

// Typed header access at an offset, if the segment is long enough.
template <typename Hdr>
Hdr* header(rte_mbuf* m, std::size_t offset = 0) {
    if (offset + sizeof(Hdr) > rte_pktmbuf_data_len(m))
        return nullptr;
    return rte_pktmbuf_mtod_offset(m, Hdr*, offset);
}

// A burst: fixed-size array of mbuf pointers + count. Frees what is left
// in it when destroyed, so a packet can never leak on an early return.
template <std::size_t N = 32>
class Burst {
public:
    Burst() = default;
    Burst(const Burst&) = delete;
    ~Burst() { clear(); }
    std::span<rte_mbuf*> packets() { return {pkts_.data(), n_}; }
    std::size_t size() const { return n_; }
    bool empty() const { return n_ == 0; }
    void clear() { if (n_) rte_pktmbuf_free_bulk(pkts_.data(), n_); n_ = 0; }
    // Give up ownership (e.g. the packets were handed to a ring): the
    // returned view stays valid until the next rx() into this burst.
    std::span<rte_mbuf*> release() { auto s = packets(); n_ = 0; return s; }

    // Remove packets for which keep(m) is false (they are freed).
    template <typename Pred>
    void filter(Pred keep) {
        std::size_t k = 0;
        for (std::size_t i = 0; i < n_; ++i) {
            if (keep(pkts_[i])) pkts_[k++] = pkts_[i];
            else rte_pktmbuf_free(pkts_[i]);
        }
        n_ = k;
    }

private:
    friend class Port;
    std::array<rte_mbuf*, N> pkts_{};
    std::size_t n_ = 0;
};

// ---------------------------------------------------------------- ports
struct PortStats { uint64_t rx, tx, missed, nombuf; };

// A started port; stops and closes it in the destructor.
class Port {
public:
    static Result<Port> open(uint16_t id, const PktPool& pool, uint16_t queues = 1,
                             uint16_t nb_desc = 1024) {
        if (!rte_eth_dev_is_valid_port(id))
            return fail(ENODEV, std::format("port {}", id));
        rte_eth_dev_info info{};
        if (int r = rte_eth_dev_info_get(id, &info); r != 0)
            return fail(r, "rte_eth_dev_info_get");
        rte_eth_conf conf{};
        if (queues > 1) {
            conf.rxmode.mq_mode = RTE_ETH_MQ_RX_RSS;
            conf.rx_adv_conf.rss_conf.rss_hf =
                (RTE_ETH_RSS_IP | RTE_ETH_RSS_TCP | RTE_ETH_RSS_UDP) & info.flow_type_rss_offloads;
        }
        if (info.tx_offload_capa & RTE_ETH_TX_OFFLOAD_MBUF_FAST_FREE)
            conf.txmode.offloads |= RTE_ETH_TX_OFFLOAD_MBUF_FAST_FREE;
        if (int r = rte_eth_dev_configure(id, queues, queues, &conf); r != 0)
            return fail(r, "rte_eth_dev_configure");
        uint16_t nrx = nb_desc, ntx = nb_desc;
        if (int r = rte_eth_dev_adjust_nb_rx_tx_desc(id, &nrx, &ntx); r != 0)
            return fail(r, "adjust_nb_rx_tx_desc");
        int socket = rte_eth_dev_socket_id(id);
        if (socket < 0) socket = static_cast<int>(rte_socket_id());
        rte_eth_txconf txc = info.default_txconf;
        txc.offloads = conf.txmode.offloads;
        for (uint16_t q = 0; q < queues; ++q) {
            if (int r = rte_eth_rx_queue_setup(id, q, nrx, socket, nullptr, pool.get()); r < 0)
                return fail(r, std::format("rx queue {}", q));
            if (int r = rte_eth_tx_queue_setup(id, q, ntx, socket, &txc); r < 0)
                return fail(r, std::format("tx queue {}", q));
        }
        if (int r = rte_eth_dev_start(id); r < 0)
            return fail(r, "rte_eth_dev_start");
        (void)rte_eth_promiscuous_enable(id);
        return Port{id, std::string(info.driver_name)};
    }

    Port(Port&& o) noexcept : id_{o.id_}, driver_{std::move(o.driver_)}, open_{std::exchange(o.open_, false)} {}
    Port(const Port&) = delete;
    ~Port() {
        if (open_) {
            (void)rte_eth_dev_stop(id_);
            (void)rte_eth_dev_close(id_);
        }
    }

    uint16_t id() const { return id_; }
    std::string_view driver() const { return driver_; }

    // Fill b (must be empty) from queue q; returns the number received.
    template <std::size_t N>
    std::size_t rx(Burst<N>& b, uint16_t q = 0) {
        b.n_ = rte_eth_rx_burst(id_, q, b.pkts_.data(), N);
        return b.n_;
    }
    // Send everything in b; unsent packets are freed; b is empty afterwards.
    template <std::size_t N>
    std::size_t tx(Burst<N>& b, uint16_t q = 0) {
        auto sent = rte_eth_tx_burst(id_, q, b.pkts_.data(), static_cast<uint16_t>(b.n_));
        if (sent < b.n_)
            rte_pktmbuf_free_bulk(&b.pkts_[sent], b.n_ - sent);
        b.n_ = 0;
        return sent;
    }

    Result<PortStats> stats() const {
        rte_eth_stats st{};
        if (int r = rte_eth_stats_get(id_, &st); r != 0)
            return fail(r, "rte_eth_stats_get");
        return PortStats{st.ipackets, st.opackets, st.imissed, st.rx_nombuf};
    }

    std::string mac() const {
        rte_ether_addr a{};
        (void)rte_eth_macaddr_get(id_, &a);
        auto& b = a.addr_bytes;
        return std::format("{:02x}:{:02x}:{:02x}:{:02x}:{:02x}:{:02x}", b[0], b[1], b[2], b[3], b[4], b[5]);
    }

private:
    Port(uint16_t id, std::string driver) : id_{id}, driver_{std::move(driver)} {}
    uint16_t id_;
    std::string driver_;
    bool open_ = true;
};

// ---------------------------------------------------------------- ring
// Typed lock-free ring of T* (rte_ring stores void *).
template <typename T>
class Ring {
public:
    enum class Sync { MultiMulti = 0, SingleSingle = RING_F_SP_ENQ | RING_F_SC_DEQ,
                      SingleProdMultiCons = RING_F_SP_ENQ, MultiProdSingleCons = RING_F_SC_DEQ };

    static Result<Ring> create(const char* name, unsigned count, Sync sync = Sync::SingleSingle) {
        rte_ring* r = rte_ring_create(name, count, static_cast<int>(rte_socket_id()),
                                      static_cast<unsigned>(sync));
        if (r == nullptr)
            return fail(rte_errno, std::format("ring {}", name));
        return Ring{r};
    }
    Ring(Ring&& o) noexcept : r_{std::exchange(o.r_, nullptr)} {}
    Ring(const Ring&) = delete;
    ~Ring() { rte_ring_free(r_); }

    // Burst operations use the sync mode chosen at creation.
    unsigned push(std::span<T*> objs) {
        return rte_ring_enqueue_burst(r_, reinterpret_cast<void* const*>(objs.data()),
                                      static_cast<unsigned>(objs.size()), nullptr);
    }
    unsigned pop(std::span<T*> out) {
        return rte_ring_dequeue_burst(r_, reinterpret_cast<void**>(out.data()),
                                      static_cast<unsigned>(out.size()), nullptr);
    }
    unsigned count() const { return rte_ring_count(r_); }

private:
    explicit Ring(rte_ring* r) : r_{r} {}
    rte_ring* r_;
};

// ---------------------------------------------------------------- lcores
// Launch f(arg...) on a worker lcore. f must outlive the run: pass a
// pointer to a callable that lives in main().
template <typename F>
int launch(unsigned lcore, F* f) {
    return rte_eal_remote_launch([](void* p) -> int { return (*static_cast<F*>(p))(); }, f, lcore);
}

inline std::vector<unsigned> worker_lcores() {
    std::vector<unsigned> v;
    unsigned l;
    RTE_LCORE_FOREACH_WORKER(l) v.push_back(l);
    return v;
}

}  // namespace dpdk
````

````{.cpp .listing}
// SPDX-License-Identifier: BSD-3-Clause
//
// fwd.cpp - C++23 version of the two-port forwarder, with per-EtherType and
// per-IP-protocol counters computed on the fly.
//
//   sudo ./fwd -l 1 -a 0000:01:00.0 -a 0000:01:00.1
//   sudo ./fwd -l 1 --no-huge --no-pci --vdev=net_null0
//              --vdev=net_pcap0,rx_pcap=t.pcap,infinite_rx=1     (one line)
//
// Shows: RAII (every object below is released in reverse order, also on
// error paths), std::expected error handling, std::span over packet bytes,
// std::print (C++23) for output.
#include "dpdk.hpp"

#include <atomic>
#include <csignal>
#include <map>
#include <print>

#include <rte_cycles.h>
#include <rte_ether.h>
#include <rte_ip.h>

namespace {

std::atomic<bool> quit{false};

struct Counters {
    std::map<uint16_t, uint64_t> ether_types;   // printed at exit only
    std::array<uint64_t, 256> ip_protos{};
    uint64_t forwarded = 0;
};

void classify(rte_mbuf* m, Counters& c) {
    auto* eth = dpdk::header<rte_ether_hdr>(m);
    if (eth == nullptr) return;
    uint16_t type = rte_be_to_cpu_16(eth->ether_type);
    ++c.ether_types[type];
    if (type == RTE_ETHER_TYPE_IPV4)
        if (auto* ip = dpdk::header<rte_ipv4_hdr>(m, sizeof(rte_ether_hdr)))
            ++c.ip_protos[ip->next_proto_id];
}

void mac_swap(rte_mbuf* m) {
    if (auto* eth = dpdk::header<rte_ether_hdr>(m))
        std::swap(eth->src_addr, eth->dst_addr);
}

int run(int argc, char** argv) {
    auto eal = dpdk::Eal::init(argc, argv);
    if (!eal) { std::println(stderr, "{}", eal.error().message()); return 1; }

    std::signal(SIGINT, [](int) { quit = true; });
    std::signal(SIGTERM, [](int) { quit = true; });

    uint16_t nb = rte_eth_dev_count_avail();
    if (nb != 2) { std::println(stderr, "need exactly 2 ports, got {}", nb); return 1; }

    auto pool = dpdk::PktPool::create("pool", 16383, static_cast<int>(rte_socket_id()));
    if (!pool) { std::println(stderr, "{}", pool.error().message()); return 1; }

    std::vector<dpdk::Port> ports;
    for (uint16_t id = 0; id < nb; ++id) {
        auto p = dpdk::Port::open(id, *pool);
        if (!p) { std::println(stderr, "{}", p.error().message()); return 1; }
        std::println("port {}: {} driver {}", id, p->mac(), p->driver());
        ports.push_back(std::move(*p));
    }

    Counters c;
    dpdk::Burst<32> burst;
    const uint64_t hz = rte_get_tsc_hz();
    uint64_t last = rte_rdtsc(), last_fwd = 0;

    while (!quit) {
        for (std::size_t i = 0; i < ports.size(); ++i) {
            if (ports[i].rx(burst) == 0) continue;
            for (rte_mbuf* m : burst.packets()) {
                classify(m, c);
                mac_swap(m);
            }
            c.forwarded += ports[i ^ 1].tx(burst);
        }
        if (uint64_t now = rte_rdtsc(); now - last >= hz) {
            std::println("{:.3f} Mpps forwarded, mbufs in use {}",
                         (c.forwarded - last_fwd) / 1e6, pool->in_use());
            last = now;
            last_fwd = c.forwarded;
        }
    }

    std::println("EtherTypes seen:");
    for (auto [type, n] : c.ether_types)
        std::println("  0x{:04x}  {}", type, n);
    for (int proto : {1, 6, 17})
        std::println("  IPv4 proto {:>3}  {}", proto, c.ip_protos[proto]);
    for (auto& p : ports)
        if (auto st = p.stats())
            std::println("port {}: rx {} tx {} missed {}", p.id(), st->rx, st->tx, st->missed);
    return 0;   // ports, pool, then EAL are released here, in that order
}

}  // namespace

int main(int argc, char** argv) { return run(argc, argv); }
````

````{.cpp .listing}
// SPDX-License-Identifier: BSD-3-Clause
//
// pipeline.cpp - C++23 pipeline: RX lcore -> typed ring -> worker lcore(s).
//
//   [main lcore: RX] --Ring<rte_mbuf> (SP/MC)--> [workers: count UDP ports] -> free
//
// Each worker keeps a private histogram (no sharing on the fast path); the
// histograms are merged once at exit. Lambdas run on lcores through
// dpdk::launch().
//
//   sudo ./pipeline -l 0-2 -a 0000:01:00.0
//   sudo ./pipeline -l 0-2 --no-huge --no-pci --vdev=net_pcap0,rx_pcap=t.pcap,infinite_rx=1
#include "dpdk.hpp"

#include <algorithm>
#include <atomic>
#include <csignal>
#include <functional>
#include <print>
#include <ranges>
#include <unordered_map>

#include <rte_ether.h>
#include <rte_ip.h>
#include <rte_udp.h>

namespace {
std::atomic<bool> quit{false};

struct alignas(RTE_CACHE_LINE_SIZE) WorkerState {
    std::unordered_map<uint16_t, uint64_t> udp_dst_ports;
    uint64_t packets = 0;
};

uint16_t udp_dst_port(rte_mbuf* m) {
    auto* eth = dpdk::header<rte_ether_hdr>(m);
    if (!eth || eth->ether_type != rte_cpu_to_be_16(RTE_ETHER_TYPE_IPV4)) return 0;
    auto* ip = dpdk::header<rte_ipv4_hdr>(m, sizeof(rte_ether_hdr));
    if (!ip || ip->next_proto_id != IPPROTO_UDP) return 0;
    auto* udp = dpdk::header<rte_udp_hdr>(m, sizeof(rte_ether_hdr) + rte_ipv4_hdr_len(ip));
    return udp ? rte_be_to_cpu_16(udp->dst_port) : 0;
}
}  // namespace

int main(int argc, char** argv) {
    auto eal = dpdk::Eal::init(argc, argv);
    if (!eal) { std::println(stderr, "{}", eal.error().message()); return 1; }
    std::signal(SIGINT, [](int) { quit = true; });

    auto workers = dpdk::worker_lcores();
    if (workers.empty()) { std::println(stderr, "need >= 2 lcores"); return 1; }

    auto pool = dpdk::PktPool::create("pool", 16383, static_cast<int>(rte_socket_id()));
    auto ring = dpdk::Ring<rte_mbuf>::create("rx_to_w", 4096,
                                             dpdk::Ring<rte_mbuf>::Sync::SingleProdMultiCons);
    if (!pool || !ring) { std::println(stderr, "pool/ring creation failed"); return 1; }
    auto port = dpdk::Port::open(0, *pool);
    if (!port) { std::println(stderr, "{}", port.error().message()); return 1; }

    std::vector<WorkerState> state(workers.size());
    std::vector<std::function<int()>> jobs;
    jobs.reserve(workers.size());          // no reallocation: launch() keeps pointers
    for (std::size_t w = 0; w < workers.size(); ++w) {
        jobs.emplace_back([&r = *ring, &st = state[w]] {
            std::array<rte_mbuf*, 32> pkts{};
            while (!quit) {
                unsigned n = r.pop(pkts);
                for (rte_mbuf* m : std::span(pkts).first(n)) {
                    ++st.udp_dst_ports[udp_dst_port(m)];   // 0 = not UDP
                    ++st.packets;
                }
                if (n) rte_pktmbuf_free_bulk(pkts.data(), n);
            }
            return 0;
        });
        dpdk::launch(workers[w], &jobs[w]);
    }

    // RX stage on the main lcore.
    dpdk::Burst<32> burst;
    uint64_t ring_full = 0;
    while (!quit) {
        if (port->rx(burst) == 0) continue;
        auto pkts = burst.release();           // the ring takes ownership
        unsigned q = ring->push(pkts);
        if (q < pkts.size()) {                 // ring full: free the rest
            ring_full += pkts.size() - q;
            rte_pktmbuf_free_bulk(&pkts[q], pkts.size() - q);
        }
    }
    rte_eal_mp_wait_lcore();

    std::unordered_map<uint16_t, uint64_t> total;
    for (auto& st : state)
        for (auto [p, n] : st.udp_dst_ports) total[p] += n;
    std::vector<std::pair<uint16_t, uint64_t>> top(total.begin(), total.end());
    std::ranges::sort(top, std::greater{}, &std::pair<uint16_t, uint64_t>::second);
    std::println("ring full drops: {}", ring_full);
    for (std::size_t w = 0; w < workers.size(); ++w)
        std::println("worker lcore {}: {} packets", workers[w], state[w].packets);
    std::println("top UDP destination ports (0 = not UDP):");
    for (auto [p, n] : top | std::views::take(5))
        std::println("  {:>5}  {}", p, n);
    return 0;
}
````

````{.makefile .listing}
# Makefile - C++23 DPDK examples (needs g++ >= 14 or clang >= 18 for
# std::expected, std::print, std::format).
#
#   make                 build with $(CXX) (default g++)
#   make CXX=clang++-19

PKGCONF ?= pkg-config
CXX     ?= g++

ifeq ($(shell $(PKGCONF) --exists libdpdk && echo 0),)
$(error "libdpdk not found by $(PKGCONF): install DPDK or set PKG_CONFIG_PATH")
endif

CXXFLAGS ?= -O3 -g
CXXFLAGS += -std=c++23 -Wall -Wextra $(shell $(PKGCONF) --cflags libdpdk)
LDLIBS   += $(shell $(PKGCONF) --libs libdpdk)

PROGS := fwd pipeline
.PHONY: all clean
all: $(PROGS)

%: %.cpp dpdk.hpp
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDFLAGS) $(LDLIBS)

clean:
	rm -f $(PROGS)
````

## Go

`examples/go/dpdk` is a cgo package over the shim. Rules to follow:

- **`runtime.LockOSThread()`** in `init()`: `rte_eal_init()` pins the calling
  thread to the main lcore, and Go must keep `main` on it.
- **One cgo call per burst.** A cgo call costs tens of nanoseconds, so it
  must never be per packet. `Burst.Data(i)` returns a Go `[]byte` that
  *aliases* the mbuf memory (`unsafe.Slice`): no copy, but it must not be
  kept after the burst is sent or freed.
- **Avoid the GC on the hot path**: no allocation per packet. The example's
  per-packet `map` update is its bottleneck (about 11 Mpps with `-c`, versus
  about 50 for C++). Arrays indexed by protocol would be faster.
- cgo rejects some compiler flags from `pkg-config` (`-mrtm` on x86):
  build with `CGO_CFLAGS_ALLOW='-mrtm'` (the Makefile and the tests do).

```
$ cd examples/go
$ CGO_CFLAGS_ALLOW=-mrtm go build -o bin/ ./...
$ sudo bin/dpdk-fwd -l 1 -a 0000:17:00.0 -a 0000:17:00.1 -- -c
$ bin/dpdk-telemetry -p rte /ethdev/stats,0          # pure Go, no cgo
```

````{.go .listing}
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
````

````{.go .listing}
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
````

The telemetry client needs no DPDK at all. It speaks the socket protocol
of chapter 17:

````{.go .listing}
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
````

## Rust

`examples/rust` builds the same shim with the `cc` crate (`build.rs` gets the
flags from `pkg-config`) and wraps it in safe types:

- `Eal::init` returns the `Eal` and the application arguments; `Eal` cleans up in `Drop`. `Pool<'eal>` borrows the `Eal`, so the borrow
  checker refuses to use a pool after `rte_eal_cleanup()`.
- `Burst` owns its mbufs and frees them in `Drop`. `tx(&mut self)` empties
  it, and `packet_mut(i)` gives a `&mut [u8]` whose lifetime is tied to the
  burst. Use-after-send and double-free do not compile.
- `retain(|pkt| ...)` filters a burst like `Vec::retain`, freeing the
  dropped packets.

```rust
let (eal, _args) = Eal::init(std::env::args())?;
dpdk::quit::install();                                  // SIGINT/SIGTERM -> flag
let pool = Pool::new(&eal, "pool", 16383, -1)?;         // -1 = any NUMA node
dpdk::port_init(0, &pool, 1)?;
dpdk::port_init(1, &pool, 1)?;
let mut burst = Burst::default();
while !dpdk::quit::requested() {
    if burst.rx(0, 0) == 0 { continue; }
    burst.retain(|pkt| pkt.len() >= 14 && pkt[12..14] == [0x08, 0x00]);  // IPv4 only
    burst.tx(1, 0);                                     // unsent packets are freed
}
```

`flowstat` parses IPv4/TCP/UDP with bounds checks (`get()` on slices, no
`unsafe`) and counts the 5-tuples in a `HashMap`: it reports 23 flows on
the test capture.

````{.toml .listing}
[package]
name = "dpdk-examples"
version = "0.1.0"
edition = "2021"
rust-version = "1.75"
description = "DPDK from Rust through a small C shim (examples of 'DPDK on Linux')"
license = "BSD-3-Clause"
publish = false

[build-dependencies]
cc = "1"

[[bin]]
name = "fwd"
path = "src/bin/fwd.rs"

[[bin]]
name = "flowstat"
path = "src/bin/flowstat.rs"

[profile.release]
debug = 1
lto = "thin"
````

````{.rust .listing}
// build.rs - compile the C shim against the installed DPDK and link libdpdk.
//
// pkg-config is called directly (no crate needed): its --cflags carry the
// include paths, "-include rte_config.h" and the -march flags DPDK was
// built with; its --libs give the -L/-l list.
use std::process::Command;

fn pkg_config(args: &[&str]) -> Vec<String> {
    let out = Command::new("pkg-config")
        .args(args)
        .arg("libdpdk")
        .output()
        .expect("pkg-config not found");
    assert!(
        out.status.success(),
        "pkg-config cannot find libdpdk (set PKG_CONFIG_PATH): {}",
        String::from_utf8_lossy(&out.stderr)
    );
    String::from_utf8(out.stdout)
        .unwrap()
        .split_whitespace()
        .map(str::to_owned)
        .collect()
}

fn main() {
    let mut build = cc::Build::new();
    build
        .file("../shim/dpdk_shim.c")
        .include("../shim")
        .include("../c")
        .opt_level(3)
        .flag("-Wno-unused-parameter")
        .flag("-Wno-unused-function");
    // "-include rte_config.h" is two tokens: keep them together.
    let cflags = pkg_config(&["--cflags"]);
    let mut it = cflags.iter();
    while let Some(f) = it.next() {
        if f == "-include" {
            build.flag(f).flag(it.next().unwrap());
        } else {
            build.flag(f);
        }
    }
    build.compile("dpdk_shim");

    for f in pkg_config(&["--libs"]) {
        if let Some(dir) = f.strip_prefix("-L") {
            println!("cargo:rustc-link-search=native={dir}");
        } else if let Some(lib) = f.strip_prefix("-l") {
            println!("cargo:rustc-link-lib={lib}");
        } else if f.starts_with("-Wl,") {
            println!("cargo:rustc-link-arg={f}");
        }
    }
    println!("cargo:rerun-if-changed=../shim/dpdk_shim.c");
    println!("cargo:rerun-if-changed=../shim/dpdk_shim.h");
    println!("cargo:rerun-if-changed=../c/common.h");
    println!("cargo:rerun-if-env-changed=PKG_CONFIG_PATH");
}
````

````{.rust .listing}
//! Safe(ish) Rust wrappers over DPDK, through the C shim of `examples/shim`.
//!
//! Ownership is mapped onto DPDK's rules:
//! - [`Eal`] owns the environment: dropping it calls `rte_eal_cleanup()`.
//!   Create it first, drop it last (declare it first in `main`).
//! - [`Burst`] owns the mbufs it holds: dropping it frees them, `tx()` hands
//!   them to the NIC. A packet can therefore not leak, nor be used after
//!   it was sent (the borrow checker forbids keeping a `&mut [u8]` from
//!   [`Burst::packet_mut`] across `tx()`).
//! - Ports are closed by [`close_all_ports`] (explicit: they belong to the
//!   process, not to a value).
//!
//! Fast path cost: one FFI call per burst of 32 packets; packet bytes are
//! accessed in place (zero copy).
#![allow(non_camel_case_types)]

use std::ffi::{c_char, c_int, c_uint, CStr, CString};
use std::fmt;
use std::marker::PhantomData;

pub const BURST_SIZE: usize = 32;

#[repr(C)]
pub struct rte_mempool {
    _private: [u8; 0],
}
#[repr(C)]
pub struct rte_mbuf {
    _private: [u8; 0],
}

extern "C" {
    fn shim_eal_init(argc: c_int, argv: *mut *mut c_char) -> c_int;
    fn shim_eal_cleanup();
    fn shim_strerror_last() -> *const c_char;
    fn shim_version() -> *const c_char;
    fn shim_pool_create(name: *const c_char, n: c_uint, socket: c_int) -> *mut rte_mempool;
    fn shim_port_count() -> u16;
    fn shim_port_init(port: u16, pool: *mut rte_mempool, nq: u16) -> c_int;
    fn shim_port_mac(port: u16, mac: *mut u8) -> c_int;
    fn shim_port_stats(port: u16, out: *mut u64) -> c_int;
    fn shim_port_close_all();
    fn shim_rx_burst(port: u16, q: u16, pkts: *mut *mut rte_mbuf, n: u16) -> u16;
    fn shim_tx_burst(port: u16, q: u16, pkts: *mut *mut rte_mbuf, n: u16) -> u16;
    fn shim_mbuf_data(m: *mut rte_mbuf, len: *mut u16) -> *mut u8;
    fn shim_mbuf_free_bulk(pkts: *mut *mut rte_mbuf, n: c_uint);
    fn shim_tsc() -> u64;
    fn shim_tsc_hz() -> u64;
}

/// Error with the DPDK message.
#[derive(Debug)]
pub struct Error(pub String);
impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.0)
    }
}
impl std::error::Error for Error {}

fn last_error(what: &str) -> Error {
    let msg = unsafe { CStr::from_ptr(shim_strerror_last()) };
    Error(format!("{what}: {}", msg.to_string_lossy()))
}

/// The initialized EAL. Not Send/Sync: EAL init pins the calling thread.
pub struct Eal {
    _not_send: PhantomData<*const ()>,
}

impl Eal {
    /// Initialize from `std::env::args()`; returns the EAL and the arguments
    /// after `--`.
    pub fn init(args: impl IntoIterator<Item = String>) -> Result<(Eal, Vec<String>), Error> {
        let args: Vec<String> = args.into_iter().collect();
        // The EAL may keep pointers into argv: leak the strings on purpose.
        let mut argv: Vec<*mut c_char> = args
            .iter()
            .map(|a| CString::new(a.as_str()).unwrap().into_raw())
            .collect();
        argv.push(std::ptr::null_mut());
        let argv = Box::leak(argv.into_boxed_slice());
        let n = unsafe { shim_eal_init(args.len() as c_int, argv.as_mut_ptr()) };
        if n < 0 {
            return Err(last_error("rte_eal_init"));
        }
        let rest = args.get(n as usize + 1..).map(|s| s.to_vec()).unwrap_or_default();
        Ok((Eal { _not_send: PhantomData }, rest))
    }

    pub fn version(&self) -> String {
        unsafe { CStr::from_ptr(shim_version()) }.to_string_lossy().into_owned()
    }
}

impl Drop for Eal {
    fn drop(&mut self) {
        unsafe { shim_eal_cleanup() }
    }
}

/// An mbuf pool. Lives as long as the EAL (freed by rte_eal_cleanup).
pub struct Pool<'eal> {
    ptr: *mut rte_mempool,
    _eal: PhantomData<&'eal Eal>,
}

impl<'eal> Pool<'eal> {
    pub fn new(_eal: &'eal Eal, name: &str, n: u32, socket: i32) -> Result<Self, Error> {
        let cname = CString::new(name).unwrap();
        let ptr = unsafe { shim_pool_create(cname.as_ptr(), n, socket) };
        if ptr.is_null() {
            return Err(last_error(&format!("mempool {name}")));
        }
        Ok(Pool { ptr, _eal: PhantomData })
    }
}

pub fn port_count() -> u16 {
    unsafe { shim_port_count() }
}

/// Configure and start a port with `nq` RX/TX queues.
pub fn port_init(port: u16, pool: &Pool<'_>, nq: u16) -> Result<(), Error> {
    let r = unsafe { shim_port_init(port, pool.ptr, nq) };
    if r != 0 {
        return Err(Error(format!("port {port}: init failed ({r})")));
    }
    Ok(())
}

pub fn port_mac(port: u16) -> [u8; 6] {
    let mut mac = [0u8; 6];
    unsafe { shim_port_mac(port, mac.as_mut_ptr()) };
    mac
}

#[derive(Debug, Default, Clone, Copy)]
pub struct Stats {
    pub rx: u64,
    pub tx: u64,
    pub missed: u64,
    pub no_mbuf: u64,
}

pub fn port_stats(port: u16) -> Stats {
    let mut o = [0u64; 4];
    unsafe { shim_port_stats(port, o.as_mut_ptr()) };
    Stats { rx: o[0], tx: o[1], missed: o[2], no_mbuf: o[3] }
}

pub fn close_all_ports() {
    unsafe { shim_port_close_all() }
}

/// Up to BURST_SIZE packets owned by Rust code.
pub struct Burst {
    pkts: [*mut rte_mbuf; BURST_SIZE],
    n: usize,
}

impl Default for Burst {
    fn default() -> Self {
        Burst { pkts: [std::ptr::null_mut(); BURST_SIZE], n: 0 }
    }
}

impl Burst {
    pub fn len(&self) -> usize {
        self.n
    }
    pub fn is_empty(&self) -> bool {
        self.n == 0
    }

    /// Receive into an empty burst (packets still held are freed first).
    pub fn rx(&mut self, port: u16, queue: u16) -> usize {
        self.free();
        self.n = unsafe { shim_rx_burst(port, queue, self.pkts.as_mut_ptr(), BURST_SIZE as u16) } as usize;
        self.n
    }

    /// Send every packet; unsent ones are freed. The burst is empty after.
    pub fn tx(&mut self, port: u16, queue: u16) -> usize {
        if self.n == 0 {
            return 0;
        }
        let sent = unsafe { shim_tx_burst(port, queue, self.pkts.as_mut_ptr(), self.n as u16) };
        self.n = 0;
        sent as usize
    }

    /// Mutable, zero-copy view of packet `i` (first segment).
    pub fn packet_mut(&mut self, i: usize) -> &mut [u8] {
        assert!(i < self.n);
        let mut len = 0u16;
        unsafe {
            let p = shim_mbuf_data(self.pkts[i], &mut len);
            std::slice::from_raw_parts_mut(p, len as usize)
        }
    }

    /// Keep only the packets for which `keep` returns true; free the others.
    pub fn retain(&mut self, mut keep: impl FnMut(&[u8]) -> bool) {
        let mut k = 0;
        for i in 0..self.n {
            let data = self.packet_mut(i);
            if keep(data) {
                self.pkts[k] = self.pkts[i];
                k += 1;
            } else {
                unsafe { shim_mbuf_free_bulk(&mut self.pkts[i], 1) };
            }
        }
        self.n = k;
    }

    fn free(&mut self) {
        if self.n > 0 {
            unsafe { shim_mbuf_free_bulk(self.pkts.as_mut_ptr(), self.n as c_uint) };
            self.n = 0;
        }
    }
}

impl Drop for Burst {
    fn drop(&mut self) {
        self.free();
    }
}

pub fn tsc() -> u64 {
    unsafe { shim_tsc() }
}
pub fn tsc_hz() -> u64 {
    unsafe { shim_tsc_hz() }
}

/// Install SIGINT/SIGTERM handlers that set a flag (std only, via libc's
/// signal() declared here to avoid a dependency).
pub mod quit {
    use std::sync::atomic::{AtomicBool, Ordering};
    static QUIT: AtomicBool = AtomicBool::new(false);
    extern "C" {
        fn signal(sig: i32, handler: extern "C" fn(i32)) -> usize;
    }
    extern "C" fn on_signal(_: i32) {
        QUIT.store(true, Ordering::Relaxed);
    }
    pub fn install() {
        unsafe {
            signal(2, on_signal); // SIGINT
            signal(15, on_signal); // SIGTERM
        }
    }
    pub fn requested() -> bool {
        QUIT.load(Ordering::Relaxed)
    }
}
````

````{.rust .listing}
//! fwd - two-port MAC-swap forwarder in Rust.
//!
//!   sudo ./target/release/fwd -l 1 -a 0000:01:00.0 -a 0000:01:00.1
//!   sudo ./target/release/fwd -l 1 --no-huge --no-pci --vdev=net_null0 --vdev=net_null1
use dpdk_examples::{self as dpdk, Burst, Eal, Pool};

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let (eal, _args) = Eal::init(std::env::args())?;
    dpdk::quit::install();
    println!("{}", eal.version());

    let nb = dpdk::port_count();
    if nb != 2 {
        return Err(format!("need exactly 2 ports, got {nb}").into());
    }
    let pool = Pool::new(&eal, "pool", 16383, -1)?;
    for p in 0..nb {
        dpdk::port_init(p, &pool, 1)?;
        let m = dpdk::port_mac(p);
        println!(
            "port {p}: {:02x}:{:02x}:{:02x}:{:02x}:{:02x}:{:02x}",
            m[0], m[1], m[2], m[3], m[4], m[5]
        );
    }

    let mut burst = Burst::default();
    let (hz, mut last) = (dpdk::tsc_hz(), dpdk::tsc());
    let (mut fwd, mut last_fwd) = (0u64, 0u64);

    while !dpdk::quit::requested() {
        for port in 0..2u16 {
            if burst.rx(port, 0) == 0 {
                continue;
            }
            for i in 0..burst.len() {
                let pkt = burst.packet_mut(i);
                if pkt.len() >= 12 {
                    // swap destination (0..6) and source (6..12)
                    let (dst, rest) = pkt.split_at_mut(6);
                    dst.swap_with_slice(&mut rest[..6]);
                }
            }
            fwd += burst.tx(port ^ 1, 0) as u64;
        }
        let now = dpdk::tsc();
        if now - last >= hz {
            println!("{:.3} Mpps", (fwd - last_fwd) as f64 / 1e6);
            (last, last_fwd) = (now, fwd);
        }
    }

    for p in 0..nb {
        println!("port {p}: {:?}", dpdk::port_stats(p));
    }
    dpdk::close_all_ports();
    drop(pool);
    Ok(()) // `eal` dropped last: rte_eal_cleanup()
}
````

````{.rust .listing}
//! flowstat - passive probe: count IPv4 flows (5-tuple) with a HashMap and
//! print the top talkers every second. Shows safe packet parsing in Rust:
//! every header access is bounds-checked through slice patterns, so a
//! truncated or malformed frame is skipped instead of read out of bounds.
//!
//!   sudo ./target/release/flowstat -l 1 -a 0000:01:00.0 -- 5
//!   sudo ./target/release/flowstat -l 1 --no-huge --no-pci \
//!        --vdev=net_pcap0,rx_pcap=t.pcap,infinite_rx=1
use std::collections::HashMap;
use std::net::Ipv4Addr;

use dpdk_examples::{self as dpdk, Burst, Eal, Pool};

#[derive(Hash, PartialEq, Eq, Clone, Copy)]
struct FlowKey {
    src: Ipv4Addr,
    dst: Ipv4Addr,
    sport: u16,
    dport: u16,
    proto: u8,
}

/// Parse Ethernet/IPv4/(TCP|UDP); None if the frame is anything else.
fn parse(frame: &[u8]) -> Option<(FlowKey, usize)> {
    let eth = frame.get(..14)?;
    if eth[12..14] != [0x08, 0x00] {
        return None; // not IPv4
    }
    let ip = frame.get(14..)?;
    let ihl = usize::from(ip.first()? & 0x0f) * 4;
    let proto = *ip.get(9)?;
    if ihl < 20 || (proto != 6 && proto != 17) {
        return None;
    }
    let src = Ipv4Addr::new(ip[12], ip[13], ip[14], ip[15]);
    let dst = Ipv4Addr::new(ip[16], ip[17], ip[18], ip[19]);
    let l4 = ip.get(ihl..ihl + 4)?;
    let sport = u16::from_be_bytes([l4[0], l4[1]]);
    let dport = u16::from_be_bytes([l4[2], l4[3]]);
    Some((FlowKey { src, dst, sport, dport, proto }, frame.len()))
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let (eal, args) = Eal::init(std::env::args())?;
    dpdk::quit::install();
    let top_n: usize = args.first().and_then(|s| s.parse().ok()).unwrap_or(5);

    let pool = Pool::new(&eal, "pool", 8191, -1)?;
    dpdk::port_init(0, &pool, 1)?;

    let mut flows: HashMap<FlowKey, (u64, u64)> = HashMap::with_capacity(1 << 16);
    let mut burst = Burst::default();
    let mut other = 0u64;
    let (hz, mut last) = (dpdk::tsc_hz(), dpdk::tsc());

    while !dpdk::quit::requested() {
        if burst.rx(0, 0) > 0 {
            for i in 0..burst.len() {
                match parse(burst.packet_mut(i)) {
                    Some((k, len)) => {
                        let e = flows.entry(k).or_default();
                        e.0 += 1;
                        e.1 += len as u64;
                    }
                    None => other += 1,
                }
            }
            burst.retain(|_| false); // a probe consumes everything
        }
        let now = dpdk::tsc();
        if now - last >= hz {
            last = now;
            let mut v: Vec<_> = flows.iter().collect();
            v.sort_unstable_by(|a, b| b.1 .0.cmp(&a.1 .0));
            println!("{} flows, {} non-TCP/UDP frames", flows.len(), other);
            for (k, (p, b)) in v.into_iter().take(top_n) {
                let proto = if k.proto == 6 { "tcp" } else { "udp" };
                println!("  {proto} {}:{} -> {}:{}  {p} pkts {b} bytes", k.src, k.sport, k.dst, k.dport);
            }
        }
    }
    dpdk::close_all_ports();
    Ok(())
}
````

## Python: control, tests and telemetry

Python cannot run a fast path, but it is the language of the DPDK tooling:
`dpdk-devbind.py`, `dpdk-hugepages.py`, `dpdk-telemetry.py`, `dpdk-pmdinfo.py`
and the DTS test framework. Three scripts come with this document:

- `make-test-pcap.py` writes the test capture used by the examples (stdlib
  only: 23 TCP/UDP 5-tuples and an ARP frame per round).
- `telemetry-exporter.py` publishes `/ethdev/stats` and `/ethdev/xstats` of
  every port in the Prometheus text format (`--once` prints them once).
- `scapy-traffic.py` sends functional test traffic matching the rules of
  `06-flow-rules.c`, the routes of `08-lpm-router.c` and the exception path
  of `10-exception-path.c` (it needs Scapy and root, and was not run in the
  container tests).

````{.python .listing}
#!/usr/bin/env python3
"""make-test-pcap.py - write a small, varied capture file for the examples.

No dependency (standard library only): builds Ethernet/IPv4/UDP/TCP and ARP
frames by hand and writes them in the classic pcap format, so the examples
can be run without a NIC through the pcap PMD:

    ./make-test-pcap.py test.pcap      (examples/python)
    sudo ./07-session-table -l 1 --no-huge --no-pci \\
         --vdev=net_pcap0,rx_pcap=test.pcap,infinite_rx=1

Traffic mix, 24 frames = 23 distinct TCP/UDP 5-tuples + 1 ARP, repeated
--count times (default 200 rounds = 4800 frames). With infinite_rx=1 the
pcap PMD keeps the whole file in mbufs: the file must fit in the mempool.
  - 16 UDP flows 198.18.0.x -> 10.1.2.x:9      (routed by 08-lpm-router)
  - 4 TCP flows to port 80                      (rule 3 of 06-flow-rules)
  - UDP to port 53                              (rule 1 of 06-flow-rules)
  - UDP from 192.0.2.0/24                       (rule 2 of 06-flow-rules: drop)
  - UDP to port 4789                            (fast path of 10-exception-path)
  - one ARP request                             (exception path -> kernel)
"""
import argparse
import struct


def csum(data: bytes) -> int:
    if len(data) % 2:
        data += b"\0"
    s = sum(struct.unpack(f"!{len(data) // 2}H", data))
    while s >> 16:
        s = (s & 0xFFFF) + (s >> 16)
    return ~s & 0xFFFF


def ip4(a: str) -> bytes:
    return bytes(int(x) for x in a.split("."))


def eth(dst: bytes, src: bytes, etype: int, payload: bytes) -> bytes:
    frame = dst + src + struct.pack("!H", etype) + payload
    return frame.ljust(60, b"\0")          # minimum size without FCS


def ipv4(src: str, dst: str, proto: int, l4: bytes, ttl: int = 64) -> bytes:
    hdr = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 20 + len(l4), 0, 0x4000, ttl,
                      proto, 0, ip4(src), ip4(dst))
    hdr = hdr[:10] + struct.pack("!H", csum(hdr)) + hdr[12:]
    return hdr + l4


def udp(src: str, dst: str, sport: int, dport: int, payload: bytes = b"x" * 18) -> bytes:
    length = 8 + len(payload)
    pseudo = ip4(src) + ip4(dst) + struct.pack("!BBH", 0, 17, length)
    seg = struct.pack("!HHHH", sport, dport, length, 0) + payload
    c = csum(pseudo + seg) or 0xFFFF
    return ipv4(src, dst, 17, seg[:6] + struct.pack("!H", c) + seg[8:])


def tcp(src: str, dst: str, sport: int, dport: int) -> bytes:
    seg = struct.pack("!HHIIBBHHH", sport, dport, 1, 0, 5 << 4, 0x02, 65535, 0, 0)
    pseudo = ip4(src) + ip4(dst) + struct.pack("!BBH", 0, 6, len(seg))
    c = csum(pseudo + seg)
    return ipv4(src, dst, 6, seg[:16] + struct.pack("!H", c) + seg[18:])


def arp_request(src_mac: bytes, src_ip: str, target_ip: str) -> bytes:
    return struct.pack("!HHBBH6s4s6s4s", 1, 0x0800, 6, 4, 1, src_mac, ip4(src_ip),
                       b"\0" * 6, ip4(target_ip))


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("output")
    ap.add_argument("--count", type=int, default=200, help="rounds of the traffic mix")
    args = ap.parse_args()

    a = bytes.fromhex("020000000001")
    b = bytes.fromhex("020000000002")
    bcast = b"\xff" * 6
    mix = []
    for i in range(16):
        mix.append(eth(b, a, 0x0800, udp(f"198.18.0.{i + 1}", f"10.1.2.{i + 1}", 1024 + i, 9)))
    for i in range(4):
        mix.append(eth(b, a, 0x0800, tcp("198.18.1.1", "10.0.0.80", 40000 + i, 80)))
    mix.append(eth(b, a, 0x0800, udp("198.18.1.2", "10.0.0.53", 5353, 53)))
    mix.append(eth(b, a, 0x0800, udp("192.0.2.66", "10.0.0.1", 6666, 6666)))
    mix.append(eth(b, a, 0x0800, udp("198.18.1.3", "10.0.0.2", 49152, 4789)))
    mix.append(eth(bcast, a, 0x0806, arp_request(a, "198.18.0.1", "198.18.0.254")))

    with open(args.output, "wb") as f:
        # pcap global header: magic, v2.4, tz 0, sigfigs 0, snaplen, LINKTYPE_ETHERNET
        f.write(struct.pack("<IHHiIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, 1))
        t = 0
        for _ in range(args.count):
            for frame in mix:
                f.write(struct.pack("<IIII", t // 1_000_000, t % 1_000_000, len(frame), len(frame)))
                f.write(frame)
                t += 1
    print(f"{args.output}: {args.count * len(mix)} frames ({len(mix)} per round)")


if __name__ == "__main__":
    main()
````

````{.python .listing}
#!/usr/bin/env python3
"""telemetry-exporter.py - expose DPDK port counters to Prometheus.

Standard library only. Connects to the telemetry socket of a running DPDK
process (SOCK_SEQPACKET, /var/run/dpdk/<prefix>/dpdk_telemetry.v2), and
serves the counters of every port in the Prometheus text format:

    sudo ./telemetry-exporter.py --prefix rte --listen :9101
    curl -s localhost:9101/metrics | grep dpdk_port_rx_packets

    # HELP dpdk_port_rx_packets_total ...
    dpdk_port_rx_packets_total{port="0"} 123456

Each scrape sends /ethdev/list then /ethdev/stats,<port> and
/ethdev/xstats,<port> (all extended counters, e.g. rx_q0_packets).
With --once, print one scrape on stdout and exit (useful in scripts).
"""
import argparse
import json
import os
import socket
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

BASIC = {  # /ethdev/stats field -> (metric, help)
    "ipackets": ("rx_packets_total", "Packets received"),
    "opackets": ("tx_packets_total", "Packets sent"),
    "ibytes": ("rx_bytes_total", "Bytes received"),
    "obytes": ("tx_bytes_total", "Bytes sent"),
    "imissed": ("rx_missed_total", "Packets dropped by the NIC (RX ring full)"),
    "ierrors": ("rx_errors_total", "Erroneous received packets"),
    "oerrors": ("tx_errors_total", "Failed transmitted packets"),
    "rx_nombuf": ("rx_nombuf_total", "RX mbuf allocation failures"),
}


def socket_path(prefix: str) -> str:
    base = "/var/run/dpdk"
    if os.geteuid() != 0:
        base = os.path.join(os.environ.get("XDG_RUNTIME_DIR", "/tmp"), "dpdk")
    return os.path.join(base, prefix, "dpdk_telemetry.v2")


class Telemetry:
    def __init__(self, path: str):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        self.sock.connect(path)
        hello = json.loads(self.sock.recv(4096))
        self.maxlen = hello.get("max_output_len", 16384)
        self.version = hello.get("version", "?")

    def cmd(self, command: str):
        self.sock.send(command.encode())
        reply = json.loads(self.sock.recv(self.maxlen))
        return reply.get(command.split(",")[0])

    def close(self):
        self.sock.close()


def scrape(path: str) -> str:
    t = Telemetry(path)
    try:
        lines = []
        ports = t.cmd("/ethdev/list") or []
        stats = {p: t.cmd(f"/ethdev/stats,{p}") or {} for p in ports}
        xstats = {p: t.cmd(f"/ethdev/xstats,{p}") or {} for p in ports}
        lines.append('# HELP dpdk_info DPDK version of the scraped process')
        lines.append('# TYPE dpdk_info gauge')
        lines.append(f'dpdk_info{{version="{t.version}"}} 1')
        for field, (metric, help_) in BASIC.items():
            lines.append(f"# HELP dpdk_port_{metric} {help_}")
            lines.append(f"# TYPE dpdk_port_{metric} counter")
            for p in ports:
                v = stats[p].get(field)
                if isinstance(v, int):
                    lines.append(f'dpdk_port_{metric}{{port="{p}"}} {v}')
        lines.append("# HELP dpdk_port_xstat Extended statistics of the PMD")
        lines.append("# TYPE dpdk_port_xstat untyped")
        for p in ports:
            for name, v in sorted(xstats[p].items()):
                if isinstance(v, int):
                    lines.append(f'dpdk_port_xstat{{port="{p}",name="{name}"}} {v}')
        return "\n".join(lines) + "\n"
    finally:
        t.close()


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--prefix", default="rte", help="EAL --file-prefix (default rte)")
    ap.add_argument("--listen", default=":9101", help="[addr]:port to serve /metrics")
    ap.add_argument("--once", action="store_true", help="print one scrape and exit")
    args = ap.parse_args()
    path = socket_path(args.prefix)

    if args.once:
        sys.stdout.write(scrape(path))
        return

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path != "/metrics":
                self.send_error(404)
                return
            try:
                body = scrape(path).encode()
                code = 200
            except OSError as e:          # DPDK process not running
                body, code = f"# telemetry unavailable: {e}\n".encode(), 503
            self.send_response(code)
            self.send_header("Content-Type", "text/plain; version=0.0.4")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *a):
            pass

    host, _, port = args.listen.rpartition(":")
    print(f"serving http://{host or '0.0.0.0'}:{port}/metrics from {path}")
    ThreadingHTTPServer((host, int(port)), Handler).serve_forever()


if __name__ == "__main__":
    main()
````

````{.python .listing}
#!/usr/bin/env python3
"""scapy-traffic.py - functional test traffic for the DPDK examples.

Scapy is slow (a few thousand packets/s) but builds any packet: use it to
check behavior (flow rules, routing, exception path), and a DPDK generator
(05-udp-gen, pktgen-dpdk, TRex) to measure performance.

Send from a host connected to the DPDK port, or locally to the TAP
interface created by 10-exception-path (--vdev=net_tap0,iface=dpdk0):

    sudo ./scapy-traffic.py --iface eth1 rules      # traffic for 06-flow-rules
    sudo ./scapy-traffic.py --iface eth1 router     # traffic for 08-lpm-router
    sudo ./scapy-traffic.py --iface eth1 --pcap mix.pcap all   # write, don't send

Needs: pip install scapy   (or apt install python3-scapy)
"""
import argparse

from scapy.all import ARP, IP, TCP, UDP, Ether, Raw, sendp, wrpcap  # type: ignore

DST_MAC = "02:00:00:00:00:02"


def rules_traffic():
    """One packet per rule of 06-flow-rules plus one that matches none."""
    e = Ether(dst=DST_MAC)
    return [
        e / IP(src="198.18.1.2", dst="10.0.0.53") / UDP(sport=5353, dport=53) / Raw(b"q" * 20),
        e / IP(src="192.0.2.66", dst="10.0.0.1") / UDP(sport=1, dport=1),           # dropped
        e / IP(src="198.18.1.1", dst="10.0.0.80") / TCP(sport=40000, dport=80, flags="S"),
        e / IP(src="198.18.1.1", dst="10.0.0.80") / TCP(sport=40001, dport=80, flags="S"),
        e / IP(src="198.18.1.9", dst="10.0.0.9") / UDP(sport=9, dport=9),            # default
    ]


def router_traffic():
    """One packet per route of 08-lpm-router, a TTL=1 packet, a miss."""
    e = Ether(dst=DST_MAC)
    return [
        e / IP(src="10.9.9.9", dst="198.18.5.5") / UDP(dport=9),    # -> port 0
        e / IP(src="198.18.0.1", dst="10.7.7.7") / UDP(dport=9),    # -> port 1 (/8)
        e / IP(src="198.18.0.1", dst="10.1.2.3") / UDP(dport=9),    # -> port 1 (/24, nh 2)
        e / IP(src="198.18.0.1", dst="10.1.2.3", ttl=1) / UDP(dport=9),  # dropped: TTL
        e / IP(src="198.18.0.1", dst="203.0.113.1") / UDP(dport=9), # default route
    ]


def exception_traffic():
    """Fast path (UDP 4789) and slow path (ARP, TCP) for 10-exception-path."""
    return [
        Ether(dst=DST_MAC) / IP(dst="198.18.0.1") / UDP(sport=49152, dport=4789) / Raw(b"v" * 50),
        Ether(dst="ff:ff:ff:ff:ff:ff") / ARP(pdst="198.18.0.1", psrc="198.18.0.2"),
        Ether(dst=DST_MAC) / IP(dst="198.18.0.1") / TCP(dport=22, flags="S"),
    ]


SETS = {"rules": rules_traffic, "router": router_traffic, "exception": exception_traffic}


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("set", choices=[*SETS, "all"])
    ap.add_argument("--iface", help="interface to send on")
    ap.add_argument("--count", type=int, default=1, help="repeat the set N times")
    ap.add_argument("--pcap", help="write the packets to a pcap file instead of sending")
    args = ap.parse_args()

    pkts = []
    for name in (SETS if args.set == "all" else [args.set]):
        pkts += SETS[name]()
    pkts *= args.count
    if args.pcap:
        wrpcap(args.pcap, pkts)
        print(f"{len(pkts)} packets written to {args.pcap}")
    elif args.iface:
        sendp(pkts, iface=args.iface, verbose=False)
        print(f"{len(pkts)} packets sent on {args.iface}")
    else:
        for p in pkts:
            print(p.summary())


if __name__ == "__main__":
    main()
````

## Lua: pktgen-dpdk scripts

pktgen-dpdk embeds Lua for test automation: the script configures ports
and streams, and the C data path generates traffic at line rate. The
script below sweeps frame sizes and reports the rate for each one. It was
not run for this document; the `pktgen.*` functions it calls should be
checked against the `pktgen` version you install (`help` in the pktgen
console lists them).

```
$ sudo pktgen -l 0-4 -n 4 -a 0000:17:00.0 -- -P -m "[1-2].0" -f pktgen-udp-sweep.lua
```

````{.lua .listing}
-- pktgen-udp-sweep.lua - RFC 2544-style frame size sweep with pktgen-dpdk.
--
-- pktgen-dpdk embeds a Lua interpreter: scripts drive the generator
-- through the "pktgen" table. This script sends UDP on port 0 at a fixed
-- rate for each frame size and prints what port 1 received back (DUT in
-- between, e.g. 02-skeleton-fwd or 08-lpm-router).
--
--   sudo pktgen -l 0-4 -a 0000:01:00.0 -a 0000:01:00.1 -- \
--        -P -m "[1:2].0, [3:4].1" -f pktgen-udp-sweep.lua
--
-- The pktgen Lua API changes between pktgen releases: check the functions
-- used below against the scripts shipped with your version (pktgen-dpdk
-- repository, test/ and scripts/ directories). Not run by "make test".

local tx, rx = "0", "1"
local sizes = { 64, 128, 256, 512, 1024, 1280, 1518 }
local rate_pct = 50          -- percent of line rate
local seconds = 5

pktgen.set_mac(tx, "dst", "02:00:00:00:00:02")
pktgen.set_ipaddr(tx, "src", "198.18.0.1/24")
pktgen.set_ipaddr(tx, "dst", "10.1.2.1")
pktgen.set_proto(tx, "udp")
pktgen.set(tx, "sport", 1024)
pktgen.set(tx, "dport", 9)
pktgen.set(tx, "rate", rate_pct)

printf("%6s %14s %14s %8s\n", "size", "tx pkts", "rx pkts", "loss %")
for _, size in ipairs(sizes) do
    pktgen.set(tx, "size", size)
    pktgen.clr()                                  -- reset counters
    pktgen.start(tx)
    pktgen.delay(seconds * 1000)
    pktgen.stop(tx)
    pktgen.delay(500)                             -- let in-flight packets land
    local s_tx = pktgen.portStats(tx, "port")[tonumber(tx)]
    local s_rx = pktgen.portStats(rx, "port")[tonumber(rx)]
    local sent, recv = s_tx.opackets, s_rx.ipackets
    local loss = sent > 0 and (sent - recv) * 100.0 / sent or 0
    printf("%6d %14d %14d %8.3f\n", size, sent, recv, loss)
end
````

## Which language?

| Need | Choice |
|---|---|
| Maximum speed, full API (flow, crypto, eventdev...) | C, or C++ with headers |
| Memory safety on the parsing code (untrusted packets) | Rust with a shim or bindgen, keeping the I/O in C |
| Go services that need a fast data plane | Go control plane + C (or C-in-cgo) data path, as NDN-DPDK does |
| Tests, monitoring, provisioning | Python (telemetry socket, Scapy, usertools) |
| Traffic generation scripts | Lua in pktgen, or TRex (Python API) |

# Under the Hood

> *Slide 122.* Details.

This chapter covers the second half of the talk: why the kernel path is too
slow for small packets, and the mechanisms DPDK uses instead.

## The time budget (slides 123-124)

> *Slide 123.* **How fast can software go?** 14.88 million 64-byte packets
> per second on a 10G interface. 1.8 GHz → 1 cycle = 0.55 ns. 1 packet →
> 67.2 ns = 120 clock cycles.

The arithmetic: a 64-byte frame occupies 84 bytes on the wire (7 bytes of
preamble, 1 byte of start delimiter, 64 bytes of frame, 12 bytes of
inter-frame gap), so 672 bits. At 10 Gbit/s that is 67.2 ns per frame, or
14.88 Mpps. The same figure for faster links:

| Link | 64-byte frames | Time per packet | Cycles at 3 GHz |
|---|---|---|---|
| 10 GbE | 14.88 Mpps | 67.2 ns | 201 |
| 25 GbE | 37.2 Mpps | 26.9 ns | 81 |
| 40 GbE | 59.5 Mpps | 16.8 ns | 50 |
| 100 GbE | 148.8 Mpps | 6.72 ns | 20 |
| 200 GbE | 297.6 Mpps | 3.36 ns | 10 |
| 400 GbE | 595.2 Mpps | 1.68 ns | 5 |

At 100 GbE and above, line rate with minimum-size frames needs several
cores even for DPDK. With 1500-byte frames, 100 GbE is "only" 8.2 Mpps.

![Time budget per packet at line rate](build/diagrams/ill-line-rate.svg)

> *Slide 124.* **Comparative speed values.** CPU-to-memory speed =
> 6–8 GB/s. PCI Express x16 speed = 5 GB/s. RAM access = 200 ns. L3 cache
> access = 4 ns. Context switch ≈ 1000 ns (3.2 GHz).

***[2026 note]*** These figures date from around 2010. Current orders of
magnitude, for a server CPU:

| Operation | 2026 order of magnitude |
|---|---|
| L1 hit | ~1 ns (4-5 cycles) |
| L2 hit | ~4 ns (14 cycles) |
| L3 hit | 10-20 ns (40-70 cycles; more across chiplets) |
| Local DRAM | 80-100 ns |
| Remote DRAM (other socket) | 130-200 ns |
| CXL-attached memory | 170-250 ns |
| PCIe register read (MMIO, round trip) | 0.5-1 µs |
| System call (simple, with mitigations) | 100-300 ns |
| Context switch | 1-3 µs, plus cache and TLB refill afterwards |
| Memory bandwidth per socket | 300-600 GB/s (8-12 channels of DDR5) |
| PCIe 5.0 x16 | ~64 GB/s per direction (PCIe 6.0: ~128 GB/s) |

![Latency ladder: from L1 to a context switch](build/diagrams/ill-latency-ladder.svg)

The point of the slide still holds: a single cache miss to DRAM eats the
whole budget of a 100G packet, and a single context switch the budget of
hundreds of packets. Everything in DPDK is designed to avoid those two
events on the fast path.

## Packet processing in Linux (slides 125-126)

> *Slide 125 (figure).* **Packet processing in Linux.** The NIC's RX/TX
> queues are serviced by the kernel driver, which moves packets through
> the kernel's ring buffers to the socket layer. The application, in user
> space, reaches them through the socket, crossing the user/kernel
> boundary for every operation.

> *Slide 126.* **Linux kernel overhead.** System calls. Context switches on
> blocking I/O. Copying data from the kernel to user space. Interrupt
> handling in the kernel. Cost of `sendto` (table):
>
> | Function | Activity | Time (ns) |
> |---|---|---|
> | `sendto` | system call | 96 |
> | `sosend_dgram` | lock sock_buff, allocate an mbuf, copy in | 137 |
> | `udp_output` | UDP header setup | 57 |
> | `ip_output` | route lookup, IP header setup | 198 |
> | `ether_output` | MAC lookup, MAC header setup | 162 |
> | `ixgbe_xmit` | device programming | 220 |
> | **Total** | | **950** |

***[2026 note]*** The function names (`sosend_dgram`, mbufs) show that this
table comes from FreeBSD measurements: it matches the breakdown published
with the netmap paper (L. Rizzo, "netmap: a novel framework for fast packet
I/O", USENIX ATC 2012). The rows shown add up to 870 ns; the total of 950
includes steps that the slide leaves out. Linux has the same shape: about
1 µs per `sendto()` of a small UDP datagram on one core, which caps a core at
about 1 Mpps. The kernel has narrowed the gap with batching
(`sendmmsg`/`recvmmsg`, UDP GSO/GRO, `io_uring`), and AF_XDP bypasses most
of the stack, but per-packet allocation of `sk_buff`s, protocol processing
and per-call overhead remain.

![Sequence: the kernel receive path](build/diagrams/seq-kernel-rx.svg)

## Packet processing with DPDK (slides 127-130)

> *Slide 127 (figure).* **Packet processing with DPDK.** The application
> calls DPDK in user space, and DPDK accesses the ring buffers and the NIC's
> RX/TX queues directly. The kernel's only role is the UIO (or VFIO) driver,
> which maps the device into the process.

> *Slide 128 (figure).* **Updating a register in Linux.** From user space,
> `ioctl()` → system call → VFS → `copy_from_user()` / `iowrite()` in the
> kernel → the hardware register.

> *Slide 129 (figure).* **Updating a register with DPDK.** In user space, a
> plain assignment to the mapped register writes the hardware register
> directly.

The register is in a PCI BAR, which VFIO maps into the process with
`mmap()`. Writing it is a store instruction to an uncached address, with a
write barrier before it so that the descriptor writes are visible first:

```c
/* What a PMD does to ring the doorbell (simplified). */
volatile uint32_t *tail = (volatile uint32_t *)((uint8_t *)bar0 + RX_TAIL_REG(q));
rte_io_wmb();                     /* descriptors written before the doorbell */
rte_write32_relaxed(new_tail, tail);
```

> *Slide 130.* **What is used inside DPDK.** Processor affinity (separate
> cores). Large memory pages (no swap, TLB). UIO (no copy from the kernel).
> Polling (no interrupt overhead). Lock-free synchronization (avoid
> waiting). Batch packet processing. Use of SSE, NUMA awareness.

Each technique and the chapter of this document that covers it:

| Technique | Avoids | Chapter |
|---|---|---|
| Dedicated, isolated cores | Scheduler, context switches, cache pollution | 6, 16 |
| Hugepages | TLB misses; swap | 6, 11 |
| VFIO (UIO in the slide) | System calls and copies | 9 |
| Polling | Interrupts, wake-ups | 12 |
| Lock-free rings, per-lcore data | Lock contention | 14, 16 |
| Bursts | Per-packet fixed costs | 14 |
| SIMD (SSE → AVX-512, NEON, SVE) | Scalar descriptor processing | 13 |
| NUMA awareness | Remote memory access | 11 |

## CPU isolation (slides 131-132)

> *Slide 131 (figure).* **Default Linux scheduling.** Tasks t1..t4 all run
> on core 0, interleaved by the scheduler, while cores 1-3 hold other work.

> *Slide 132.* **How to isolate a core for a process.** To diagnose, use
> `top`: in top, press "f", then "j" (to show the "last used CPU" column).
> Before boot, use `isolcpus`: "isolcpus=2,4,6". After boot, use cpuset:
> "cset shield -c 1-3", "cset shield -k on".

***[2026 note]*** `cset` (cpuset tool) worked on cgroup v1 and is
unmaintained. On cgroup v2 systems (every current distribution), use:

- **At boot**: `isolcpus=managed_irq,domain,2-7 nohz_full=2-7 rcu_nocbs=2-7`
  (chapter 6). `isolcpus` alone only removes the CPUs from the scheduler's
  load balancing.
- **At run time, with systemd**: confine everything else to the
  housekeeping CPUs, and give the DPDK service the others:

```
# systemctl set-property --runtime system.slice AllowedCPUs=0-1
# systemctl set-property --runtime user.slice AllowedCPUs=0-1
# systemctl set-property --runtime init.scope AllowedCPUs=0-1
# cat config/systemd/dpdk-app.service | grep CPUAffinity
CPUAffinity=2-7
```

- **cgroup v2 isolated partitions**: `cpuset.cpus.partition = isolated` (on
  recent kernels) removes CPUs from scheduling domains at run time, like
  `isolcpus=domain`.
- **Diagnose**: `ps -eLo psr,comm,pid` or `top` with the `P` (last CPU)
  field, and the `osnoise`/`timerlat` tracers (`rtla osnoise top -c 2-7`)
  to measure the interference that remains on the isolated cores.

## Execution models (slides 133-134)

> *Slide 133 (figure).* **"Run-to-completion" model.** Core 1 runs an
> RX/TX thread for port 1, core 2 runs an RX/TX thread for port 2. Each
> thread does all the processing of its packets.

> *Slide 134 (figure).* **Pipeline model.** On core 1 the RX thread reads
> port 1 and puts packets into a ring; on core 2 the TX thread takes them
> from the ring and sends them on port 2.

Both models are described in chapter 14, with examples 03 (run-to-completion)
and 04 (pipeline).

## Paging and the TLB (slides 135-137)

> *Slide 135 (figure).* **Linux paging model.** CR3 points to the Page
> Global Directory, then the Page Middle Directory, then the Page Table,
> then the page: one memory access per level for each translation that
> misses the TLB.

> *Slide 136.* **TLB.** TLB characteristics (`$ cpuid | grep -i tlb`): size:
> 12 to 4,096 entries; hit time: 0.5 to 1 clock cycle; miss penalty: 10 to
> 100 clock cycles; miss rate: 0.01 to 1 %. It is a very expensive resource!

> *Slide 137.* **Hugepages.** Benefit: optimized use of the TLB, no swap.
> Hugepage size = 2 MB. Use: `$ mount hugetlbfs /mnt/huge`, `mmap`.
> Library: libhugetlbfs.

***[2026 note]*** x86-64 now has four levels (PGD, PUD, PMD, PTE), or five
with LA57 (`P4D`, 57-bit addresses, used when both the CPU and the kernel
support it). A 2 MiB page stops the walk at the PMD level and a 1 GiB page at the
PUD level, which also makes each miss cheaper. `cpuid | grep -i tlb` still
works (package `cpuid`); `x86info -c` is gone. libhugetlbfs is unmaintained,
and DPDK does not use it. The correct mount command is
`mount -t hugetlbfs nodev /mnt/huge`.

![TLB reach by page size](build/diagrams/ill-tlb-reach.svg)

## Lock-free rings (slides 138-140)

> *Slides 138-140 (figures).* **Lock-free ring: single producer, single
> consumer, multiple producers.** The ring is drawn as slots with four
> indexes: `prod_head`, `prod_tail`, `cons_head`, `cons_tail`. Single
> producer: (1) the producer copies `prod_head` into a local `prod_next`;
> (2) it writes the objects into the slots and moves `prod_head`; (3) it
> moves `prod_tail`, which makes the objects visible to the consumer. The
> consumer side is symmetrical. Multiple producers: (1) both producers read
> `prod_head` and compute their own `prod_next`; (2) each one tries a
> compare-and-swap of `prod_head`; one succeeds, and the other retries
> with the new value; (3)-(4) both write their objects; (5) each one moves
> `prod_tail` only when `prod_tail` equals its own old head, so tails are
> updated in order.

![The rte_ring head/tail protocol](build/diagrams/ill-ring-states.svg)

The step that slide 140 shows last is the weak point of the classic
algorithm: a producer preempted between its CAS and its tail update blocks
all other producers (they wait for `prod_tail` to reach their head). This
is why the RTS and HTS modes exist (chapter 14), and why DPDK lcores must
not share a CPU with other threads. The "lock-free" ring is therefore not
"wait-free".

```c
/* Single-producer enqueue, as in rte_ring_elem_pvt.h (simplified). */
uint32_t head = r->prod.head;
uint32_t free = r->capacity + r->cons.tail - head;   /* wraps correctly in uint32 */
n = RTE_MIN(n, free);
r->prod.head = head + n;
copy_objs(&r->ring[head & r->mask], objs, n);
rte_atomic_store_explicit(&r->prod.tail, head + n, rte_memory_order_release);
```

## Drivers: kernel, UIO and VFIO (slides 141-143)

> *Slide 141 (figure).* **Kernel-space network driver.** The application
> (user space) uses the IP stack and the driver in the kernel. Data moves
> between user space and the kernel through copies, and the kernel driver
> handles the descriptors and configuration of the NIC, which signals it
> with interrupts.

> *Slide 142.* **UIO driver.** "The most critical devices, such as network
> interfaces and block storage devices, are not handled directly from user
> space but through kernel-space drivers."

> *Slide 143 (figure).* **Device access from user space.** The PCI
> configuration registers (vendor ID, device ID, command, status, revision
> ID) and the I/O and memory regions (BAR0-BAR5) of the device are exposed by
> UIO as files: `/sys/bus/pci/devices/...` for configuration,
> `/dev/uioX` → `mmap(offset)` for the memory BARs, and
> `/sys/class/uio/uioX/maps/mapX` and `/sys/class/uio/uioX/portio/portX` to
> describe the regions.

![User-space access to a PCI device](build/diagrams/ch20-kernel-path.svg)

***[2026 note]*** With VFIO, the same resources are reached through file
descriptors and ioctls, with the IOMMU in between:

```c
int container = open("/dev/vfio/vfio", O_RDWR);
int group = open("/dev/vfio/27", O_RDWR);              /* IOMMU group of the NIC */
ioctl(group, VFIO_GROUP_SET_CONTAINER, &container);
ioctl(container, VFIO_SET_IOMMU, VFIO_TYPE1v2_IOMMU);
int dev = ioctl(group, VFIO_GROUP_GET_DEVICE_FD, "0000:17:00.0");

struct vfio_region_info reg = { .argsz = sizeof(reg), .index = VFIO_PCI_BAR0_REGION_INDEX };
ioctl(dev, VFIO_DEVICE_GET_REGION_INFO, &reg);
void *bar0 = mmap(NULL, reg.size, PROT_READ | PROT_WRITE, MAP_SHARED, dev, reg.offset);

struct vfio_iommu_type1_dma_map map = {                  /* let the NIC DMA to a buffer */
    .argsz = sizeof(map), .flags = VFIO_DMA_MAP_FLAG_READ | VFIO_DMA_MAP_FLAG_WRITE,
    .vaddr = (uintptr_t)hugepage, .iova = (uintptr_t)hugepage, .size = 1 << 30 };
ioctl(container, VFIO_IOMMU_MAP_DMA, &map);              /* IOVA == VA: "IOVA as VA" mode */
```

The EAL does exactly this (`lib/eal/linux/eal_vfio.c`) for every device and
every memory segment. Interrupts (MSI-X) are delivered on eventfds set with
`VFIO_DEVICE_SET_IRQS`. Since kernel 6.6, the same can be done with
`/dev/iommu` (iommufd) and per-device character devices
(`/dev/vfio/devices/vfioN`); check the DPDK release notes for the state of
its support for this interface.

![The VFIO stack](build/diagrams/ch09-vfio-stack.svg)

## DMA and descriptor rings (slides 144-147)

> *Slide 144 (figure).* **DMA RX.** Host memory holds the packet buffers and
> the descriptor ring; NIC memory holds the RX queue and the RX FIFO. The
> driver updates RDT (the tail); the NIC fetches DMA descriptors, writes
> the DMA packet into host memory, then writes back the descriptors.

> *Slide 145 (figure).* **DMA TX.** The same in the other direction: the
> driver updates TDT, the NIC fetches the descriptors, reads the packet by
> DMA into its TX FIFO, and writes back the descriptors.

> *Slide 146 (figure).* **Software-side reception.** The descriptor ring with
> the registers RDH (head) = 1, RDT (tail) = 5, RDBA (base address) = 0,
> RDLEN (length) = 8. Descriptors marked DD (descriptor done) hold received
> packets; the driver replaces their buffers with fresh mbufs (mbuf1,
> mbuf2 addresses) and moves RDT forward.

> *Slide 147 (figure).* **Software-side transmission.** The same with TDH,
> TDT, TDBA and TDLEN: the driver writes mbuf addresses into the
> descriptors and moves TDT; the NIC sends them, moves TDH and sets DD on
> the completed descriptors, which the driver then frees.

![The RX descriptor ring and its registers](build/diagrams/ill-descriptor-ring.svg)

![Sequence: RX by DMA](build/diagrams/seq-rx-dma.svg)

![Sequence: TX by DMA](build/diagrams/seq-tx-dma.svg)

The register names (RDH/RDT/RDBA/RDLEN) are those of the Intel 82599
(ixgbe). Newer NICs work the same way with different details: E810 (ice)
uses 32-byte "flex" descriptors whose write-back format is chosen per queue;
ConnectX (mlx5) uses completion queues (CQ) separate from the work queues,
and can inline small packets in the descriptor itself; virtio uses the
split or packed virtqueue layout.

## NUMA and virtualization (slides 148-149)

> *Slide 148 (figure).* **NUMA.** Two sockets, each with a CPU (cores, an
> I/O controller with its PCIe links) and a memory controller with its own
> memory, connected by QPI.

See chapter 11 for the practice.

> *Slide 149 (figure).* **Virtualization — SR-IOV.** The NIC exposes one PF
> (physical function, driven by the PF driver in the VMM/host) and several
> VFs (virtual functions), each given to a VM (VM1, VM2) where a VF driver
> runs. A virtual bridge inside the NIC switches traffic between the PF and
> the VFs.

![SR-IOV: a PF in the host, VFs in VMs or containers, the NIC's embedded switch](build/diagrams/ch20-sriov.svg)

Creating VFs and giving them to DPDK:

```
# echo 4 > /sys/bus/pci/devices/0000:17:00.0/sriov_numvfs        # PF stays with the kernel (ice)
# ip link set ens1f0 vf 0 mac 02:00:00:00:00:10 trust on spoofchk off
# lspci -d 8086:1889                                              # the new VFs (iavf)
# dpdk-devbind.py -b vfio-pci 0000:17:01.0                        # VF 0 to DPDK on the host
$ dpdk-testpmd -l 2-3 -a 0000:17:01.0 -- -i
```

To give a VF to a VM, bind it to `vfio-pci` on the host and pass it with
QEMU `-device vfio-pci,host=0000:17:01.0` (or a libvirt `<hostdev>`). In the
guest, DPDK binds it again to `vfio-pci`. A VF owned by DPDK on the host can
be created with a token that the PF must share
(`vfio-pci enable_sriov=1` and EAL `--vfio-vf-token=<uuid>`) when the PF is
itself under DPDK. With mlx5, VF representors (`-a 0000:17:00.0,representor=vf[0-3]`)
let a DPDK switch application (OVS-DPDK) see and steer the traffic of each
VF. Scalable functions (SFs, on the auxiliary bus) are a lighter alternative
to VFs on recent NVIDIA and Intel NICs.

For VMs without hardware passthrough, **vhost-user** connects a virtio-net
device in the guest to a DPDK application in the host (OVS-DPDK, VPP) over a
Unix socket and shared memory, and the guest can also run DPDK with the
`virtio` PMD.

## Three applications (slides 150-152)

> *Slide 150 (figure).* **Application 1 — traffic generator.** In user space,
> on x86 hardware: a streams generator sends traffic to the device under test
> (DUT), and a traffic analyzer receives what comes back.

> *Slide 151 (figure).* **Application 2 — router.** Packets from DUT1 go
> through a routing-table cache in user space to DUT2; misses go up to the
> kernel's routing table, which feeds the cache.

> *Slide 152 (figure).* **Application 3 — middlebox (intermediate network
> function).** Traffic from DUT1 goes through a DPI (deep packet
> inspection) application in user space to DUT2.

![The three applications and the examples that implement them](build/diagrams/ch20-applications.svg)

| Application | Example | Real-world projects |
|---|---|---|
| Traffic generator | `05-udp-gen.c` (and `pktgen-udp-sweep.lua`) | pktgen-dpdk, TRex (Cisco), MoonGen; commercial testers (Spirent, Keysight/IXIA) |
| Router | `08-lpm-router.c` (+ `10-exception-path.c` for the kernel side) | DPDK `l3fwd`, VPP, grout, FRR + VPP/grout as the forwarding plane |
| Middlebox (DPI, firewall, NAT, load balancer) | `07-session-table.c`, `06-flow-rules.c` | nDPI over DPDK, Suricata (DPDK capture mode since 7.0), Katran-like L4 LBs, 5G UPFs |

In the router of slide 151, the "routing table cache" filled from the
kernel is how a modern DPDK router integrates with Linux: a routing
daemon (FRR, BIRD) installs routes in the kernel, the DPDK application
listens for them with Netlink (`RTM_NEWROUTE`, `RTM_NEWNEIGH`) and updates
its `rte_lpm` and next-hop tables, and the exception path (chapter 18)
carries the routing protocol packets between the wire and the daemon.

# Labs

> *Slide 153.* Labs (practical work).

> *Slide 154.* **Lab git repository.**
> `$ git clone https://framagit.org/linuxmaine/formations`,
> `$ cd dpdk/labs/`, `$ ls -al`.

***[2026 note]*** The labs of the talk are in the LinuxMaine repository
above. The examples of this document can be used as an extra set of labs,
in increasing order of difficulty. None of them needs a NIC: they all run
on virtual devices, in the container provided (`make docker-image`, then
`make docker-test`, or an interactive shell with
`docker run --rm -it --cap-add NET_ADMIN --device /dev/net/tun -v $PWD:/work lab/dpdk:25.11`).

| Lab | Goal | Start from | Check |
|---|---|---|---|
| 1. Environment | Reserve hugepages, check the kernel, list devices | `scripts/check-host.sh`, `scripts/check-kconfig.sh`, `dpdk-hugepages.py --show`, `dpdk-devbind.py --status` | Every "need" option reports `ok` |
| 2. EAL | Run with `--no-huge`, then with hugepages; change `-l`, `--main-lcore`, `--iova-mode` | `01-hello-eal.c` | The output shows the effect of each option |
| 3. Forwarding | Forward between two `net_ring` ports, then two `net_null` ports, measure Mpps | `02-skeleton-fwd.c`, `scripts/run-testpmd.sh vdev` | Compare with testpmd `io` mode |
| 4. Leak | Remove the free of unsent packets in `tx_burst_or_free()`, watch `rx_nombuf` grow | `common.h` | Then put it back |
| 5. RSS | Run with 1, 2 and 4 lcores on the test pcap; query `/l2fwd/stats` | `03-l2fwd-rss.c`, `dpdk-telemetry.py` | Packets spread across lcores |
| 6. Pipeline | Add a stage that drops TTL ≤ 1, count it | `04-pipeline-ring.c` | Drop counters |
| 7. Generator | Generate 1 Mpps of 64-byte UDP into a `net_pcap` TX file, open it in Wireshark | `05-udp-gen.c` with `--vdev=net_pcap0,tx_pcap=/tmp/out.pcap` | Checksums are correct |
| 8. State | Add a per-session byte limit that drops the excess | `07-session-table.c` | 23 sessions, drops counted |
| 9. Routing | Add routes from a text file; add IPv6 with `rte_lpm6` | `08-lpm-router.c` | `expected 2` self-test |
| 10. Rings | Compare SP/SC, MP/MC, RTS, HTS on your machine; pin the two lcores to sibling hyper-threads, then to two sockets | `09-ring-bench.c` | Ping-pong cycles per placement |
| 11. Kernel | Send ARP to the kernel through `net_tap`, answer ping | `10-exception-path.c` | `tcpdump -i dpdk0` |
| 12. Languages | Port lab 3 to C++, Go and Rust; compare Mpps | `examples/cpp`, `examples/go`, `examples/rust` | Same counters in each language |
| 13. Flow | On a real NIC (E810, ConnectX), install the rules and watch the MARKs | `06-flow-rules.c` | Rule counters move |

# Tools

> *Slide 155.* Tools.

![DPDK tools by role](build/diagrams/ch23-tools-map.svg)

## Tools shipped with DPDK (slides 156-158)

> *Slide 156.* **1. dpdk-devbind.py**: bind/unbind NICs with VFIO / UIO /
> kernel NIC drivers: shows compatible NICs, changes their driver, checks the
> PCI resources. Essential to run DPDK. **2. dpdk-hugepages.py**: hugepage
> management: allocation, ...

> *Slide 157.* **3. dpdk-pmdinfo.py**: shows internal information about a
> DPDK PMD driver: NIC capability, available offloads, PCI configurations.
> **4. dpdk-pmdtest**: basic test of PMD (Poll-Mode Drivers) drivers.

> *Slide 158.* **5. dpdk-test**: the official DPDK unit/memory test binary:
> mbuf, EAL, mempool, ring, timers... It is the "dpdk test suite".
> **6. dpdk-proc-info**: shows the internal state of a running DPDK
> application: mbufs, mempools, ports, queues, statistics...

***[2026 note]*** There is no `dpdk-pmdtest` binary in DPDK. Drivers are
tested with `dpdk-testpmd` and `dpdk-test` (for example
`dpdk-test --vdev=net_null0 -- link_bonding_autotest`, or `ethdev_api_autotest`).
`dpdk-pmdinfo.py` in current releases reads the PMD metadata embedded in a
binary or a `.so` (driver name, PCI ids, kernel modules it supports,
parameters); it does not show offloads, which come from
`rte_eth_dev_info_get()` at run time (testpmd `show port info`). The full
list of what 25.11 installs:

| Tool | Use |
|---|---|
| `dpdk-devbind.py` | `--status`, `--bind=vfio-pci BDF`, `--unbind BDF`, `--status-dev net` |
| `dpdk-hugepages.py` | `--show`, `--setup 2G`, `-p 1G --setup 8G`, `--clear`, `--node 1` |
| `dpdk-pmdinfo.py` | `dpdk-pmdinfo.py /usr/lib/x86_64-linux-gnu/dpdk/pmds-26.0/librte_net_ice.so` → JSON |
| `dpdk-telemetry.py` | Interactive telemetry client (`-f prefix`, `-i instance`) |
| `dpdk-telemetry-client.py` | Client for the legacy telemetry interface |
| `dpdk-telemetry-exporter.py` | Prometheus exporter |
| `dpdk-rss-flows.py` | Which 5-tuples land on which RSS queue, for a given key and RETA |
| `dpdk-cmdline-gen.py` | Generates cmdline-library code from a text spec |
| `cpu_layout.py` | Cores, sockets, hyper-thread siblings |
| `dpdk-mbuf-history-parser.py` | Parses mbuf history traces (new debugging helper) |
| `dpdk-testpmd` | Interactive/forwarding test application (Annex C) |
| `dpdk-test` | Unit tests (`dpdk-test` then `RTE>> ring_autotest`, or `meson test -C build --suite fast-tests`) |
| `dpdk-proc-info` | Secondary process: `--stats`, `--xstats`, `--show-port`, `--show-mempool`, `--show-ring`, `--metrics` |
| `dpdk-dumpcap` | Wireshark-style capture from a running primary: `dpdk-dumpcap -i 0 -w /tmp/c.pcapng`, BPF filters with `-f` |
| `dpdk-pdump` | Older capture tool (pcap output) |
| `dpdk-graph` | Configurable graph-based application (rte_graph) |
| `dpdk-test-flow-perf` | rte_flow insertion rate |
| `dpdk-test-crypto-perf`, `dpdk-test-compress-perf`, `dpdk-test-dma-perf`, `dpdk-test-eventdev`, `dpdk-test-bbdev`, `dpdk-test-mldev`, `dpdk-test-gpudev`, `dpdk-test-regex`, `dpdk-test-security-perf` | Benchmarks of each device class |
| `dpdk-test-acl`, `dpdk-test-fib`, `dpdk-test-sad`, `dpdk-test-pipeline`, `dpdk-test-cmdline` | Benchmarks of libraries |

Capturing from a running application (it must call `rte_pdump_init()`;
testpmd does):

```
$ sudo dpdk-testpmd -l 2-3 -a 0000:17:00.0 -- --forward-mode=macswap --auto-start &
$ sudo dpdk-dumpcap -i 0 -c 1000 -w /tmp/sample.pcapng
$ tshark -r /tmp/sample.pcapng | head
```

## Sample applications (slides 159-161)

> *Slide 159.* **Sample applications. 7. testpmd**: one of the most
> important tools. It lets you configure a DPDK NIC, test traffic,
> enable/disable RSS and offloads, do simple forwarding. Widely used to check
> the performance of a card. **8. l2fwd**: a simple L2 (layer-2) forwarder.

> *Slide 160.* **9. l3fwd / l3fwd-power**: works at L3 (IP routing); useful
> to measure IP forwarding performance, latency tests, multi-core
> throughput tests. **10. l2fwd-crypto**: L2 forwarder + cryptography
> (AES-NI / QAT / etc.). **11. ipsec-secgw**...

> *Slide 161.* **12. vhost / virtio example apps**: to test DPDK vhost-user,
> virtio-net, high-speed QEMU VM networking. **External tools for debugging
> & network testing. 13. pktgen-dpdk**: a 100 % DPDK-based traffic
> generator: very high-rate send/receive, NIC tests, custom traffic
> patterns, CLI + Lua. The #1 benchmark tool with DPDK.

***[2026 note]*** The sample applications are in `examples/` of the DPDK
source tree and are built with `-Dexamples=l2fwd,l3fwd,...` (or `all`). They
are not installed by distribution packages, except in some `-doc` or
`-examples` packages. A few useful ones: `l3fwd` (LPM/EM/FIB/ACL lookups,
the reference router benchmark), `l3fwd-power` (power management),
`l3fwd-graph`, `ipsec-secgw` (IPsec gateway with inline/lookaside crypto),
`vhost` (vhost-user switch), `vdpa`, `ip_reassembly`, `ip_fragmentation`,
`flow_filtering` (the minimal rte_flow example), `packet_ordering`,
`distributor`, `eventdev_pipeline`, `ptpclient` (IEEE 1588 PTP client),
`server_node_efd`, `multi_process/*` (primary/secondary), `bbdev_app`,
`dma` (DMA engine copies), `skeleton` and `helloworld`.

## Traffic generators and test tools (slide 162)

> *Slide 162.* **14. MoonGen**: a high-performance traffic generator based on
> DPDK and LuaJIT. **15. TRex (Cisco)**: stateful / stateless traffic
> generator, 40-100 Gbps, DPDK-compatible. **16. dpdk-vhost-switch**: tests
> vhost / virtio communication between a VM and DPDK. **17. dpdk-dumpcap
> (Wireshark)**: packet capture using DPDK instead of the kernel.

***[2026 note]*** TRex is the usual choice for stateful (TCP, application
profiles) and stateless traffic at 100G+, scripted in Python. MoonGen and
libmoon are no longer developed. "dpdk-vhost-switch" is the `vhost` sample
application (`dpdk-vhost`). dpdk-dumpcap captures *from a DPDK
application*: it does not replace the kernel's capture for kernel
interfaces.

## Monitoring and profiling (slides 163-164)

> *Slide 163.* **Monitoring / profiling / performance. 18. perf
> (perf-tools)**: CPU profiling to analyze cycles, instructions, cache
> misses, contention. **19. ftrace / trace-cmd / kernelshark**: kernel tracing
> + fine latency analysis.

> *Slide 164.* **20. flamegraph (Brendan Gregg)**: visual CPU profile: DPDK
> stack, hot paths, bottlenecks. **21. PTP / Chrony**: if your app uses NIC
> timestamping / PTP: high-precision synchronization. **22. ethtool (kernel
> side)**: still useful to check offloads...

Commands that work well on DPDK cores:

```
$ perf top -C 3 --sort sym                                     # hot functions on lcore 3's CPU
$ perf stat -e cycles,instructions,cache-misses,LLC-load-misses -C 3 -- sleep 5
$ perf record -F 999 -g -C 3 -- sleep 10 && perf script | stackcollapse-perf.pl | flamegraph.pl > fg.svg
# trace-cmd record -e irq -e sched -e timer -M 0x8 sleep 10    # what interrupts CPU 3
# rtla timerlat top -c 2-7 -d 30                               # interference on the isolated CPUs
# rtla osnoise top -c 2-7 -d 30
$ ethtool -i ens1f0 ; ethtool -k ens1f0 ; ethtool -S ens1f0    # only while the kernel owns the port
$ ethtool -T ens1f0                                            # PTP hardware clock and timestamping
```

For PTP with DPDK, the `ptpclient` sample uses the NIC timestamping API
(`rte_eth_timesync_enable()`, `rte_eth_timesync_read_rx_timestamp()`).
With mlx5 or ice, the kernel can keep running `ptp4l`/`phc2sys` on the
kernel side of a bifurcated port.

## Development and integration (slide 165)

> *Slide 165.* **Development & integration. 23. meson + ninja**: the official
> DPDK build system. **24. GDB with DPDK scripts**: DPDK provides gdb macros
> → reading mempool, mbuf, ring structures... **25. ABI dumper / ABI
> compliance checker**: to check API/ABI compatibility if you modify DPDK.

***[2026 note]*** DPDK does not ship gdb macros. In gdb, the
`rte_*_dump()` functions do the job, called on a live process:
`call rte_mempool_dump(stdout, mp)`, `call rte_pktmbuf_dump(stdout, m, 64)`,
`call rte_ring_dump(stdout, r)`, `call rte_memzone_dump(stdout)`,
`call rte_eth_dev_info_get(0, &info)`. The ABI check of DPDK itself is
`devtools/check-abi.sh` with `abidiff` (libabigail). Other development tools:
`devtools/checkpatches.sh` (coding style), `devtools/test-meson-builds.sh`,
ASan (`-Db_sanitize=address`, supported by the DPDK allocator), and
`--log-level=lib.eal:debug --log-level='pmd.net.ice.*:debug'` for verbose
logs (one option per log type).

## Virtualization and containers (slides 166-167)

> *Slide 166.* **Virtualization and container tools. 26. QEMU / virtio-net /
> vhost-user**: to test the fast path VM ↔ DPDK, SR-IOV, VFs, PCIe
> passthrough. **27. SPDK (Storage DPDK)**: for user-space NVMe storage
> following the DPDK model.

> *Slide 167.* **28. OVS-DPDK (Open vSwitch)**: a virtual switch accelerated by
> DPDK, used in data centers, needed for NFV / VNF. **Test and validation.
> 29. DPDK Unit Test Suite (DTS)**: the official automated test tool:
> performance, functional.

***[2026 note]*** DTS stands for "DPDK Test Suite". The rewritten DTS
now lives in the main repository (`dts/`), in Python, driving a system under
test and a traffic generator (Scapy or TRex) over SSH. SPDK reuses the DPDK
EAL, memory and PCI layers (it is not a DPDK component). Kubernetes
integration uses the SR-IOV network device plugin, Multus, and hugepage
resources (`hugepages-1Gi` in the pod spec), or `af_xdp` with the AF_XDP
device plugin, and the CPU manager `static` policy for exclusive cores.

## Functional testing (slide 168)

> *Slide 168.* **30. Scapy**: to generate custom packets during tests. Slower,
> but essential for functional tests.

`examples/python/scapy-traffic.py` (chapter 20) sends the traffic sets used
to check the examples of this document.

# Troubleshooting

The messages that come up most often, and what they mean:

| Symptom | Cause | Fix |
|---|---|---|
| `EAL: No free 2048 kB hugepages reported on node 0` | No hugepages reserved, or all used | `dpdk-hugepages.py --show`; reserve more; remove stale files in `/dev/hugepages` (`rm /dev/hugepages/rtemap_*` when no DPDK process runs) |
| `EAL: Cannot get hugepage information` / `Cannot init memory` | No hugetlbfs mount, no permission, or `-m` bigger than what is reserved | Mount it, or use `--in-memory`; check `-m`/`--numa-mem` |
| `EAL: Cannot allocate memzone list` / `Cannot reserve memory` with a non-root user | `RLIMIT_MEMLOCK` too low | `ulimit -l unlimited`, `LimitMEMLOCK=infinity` in the unit, or `CAP_IPC_LOCK` |
| `EAL: VFIO group is not viable!` | Another device of the IOMMU group is still bound to a kernel driver | Bind the whole group, or put the NIC in another slot (ACS) |
| `EAL: Cannot open /dev/vfio/N: Permission denied` | Non-root access to the VFIO group | udev rule / group ownership (chapter 9) |
| `EAL: Requested device 0000:xx:00.0 cannot be used` | Still bound to the kernel driver (non-bifurcated NIC) | `dpdk-devbind.py --status`, then bind to `vfio-pci` |
| `EAL: Selected IOVA mode 'PA'` and `Cannot use IOVA as 'PA' since physical addresses are not available` | No IOMMU and not root | Run as root, enable the IOMMU, or `--iova-mode=va` with VFIO no-IOMMU only when allowed |
| `ethdev port_id=0 requested Rx offloads 0x... doesn't match Rx offloads capabilities` | Asked for an offload the NIC lacks | Mask with `info.rx_offload_capa` |
| `Invalid value for nb_rx_desc` | Ring size outside the NIC limits | `rte_eth_dev_adjust_nb_rx_tx_desc()` |
| `rte_pktmbuf_pool_create: Cannot allocate memory` | Pool too large for the hugepages on that node | Fewer mbufs, more hugepages, or the right `socket_id` |
| No ports found (`rte_eth_dev_count_avail() == 0`) | Drivers not loaded (shared build) or device filtered | `-d <libdir>/dpdk/pmds-26.0` or link statically; check `-a`/`-b`; `--log-level=bus.pci:debug` |
| `imissed` grows | The application does not poll fast enough | More queues/cores, bigger RX rings, less work per packet, check isolation |
| `rx_nombuf` grows | Pool exhausted: too small or a leak | Size the pool (chapter 12); check `rte_mempool_in_use_count()` |
| Throughput lower on one port | Cores or memory on the wrong NUMA node | `rte_eth_dev_socket_id()`; warn when it differs from `rte_socket_id()` |
| Periodic latency spikes | Ticks, IRQs, kernel threads, SMIs, C-state exits on the DPDK cores | Chapter 6 parameters; `rtla osnoise`; BIOS performance profile |
| `dpdk-proc-info` cannot attach | Different `--file-prefix`, or the primary used `--in-memory` / `--no-shconf` | Same prefix; no `--in-memory` when secondaries are needed |
| Secondary process crashes on start | Different DPDK build or binary layout from the primary, or ASLR moved the mappings | Same DPDK build; `--base-virtaddr`; start the secondary after the primary is fully initialized |
| `Cannot create lock on '/var/run/dpdk/rte/config'` | Another primary with the same prefix runs | `--file-prefix=<unique>` per instance |

When asking for help on `users@dpdk.org`, include: the DPDK version
(`dpdk-testpmd --version` or `pkg-config --modversion libdpdk`), the kernel
(`uname -r`), the NIC and firmware (`ethtool -i` before binding, or
`rte_eth_dev_fw_version_get()`), the command line, and the log with
`--log-level=*:debug` for the component concerned.

# Security

DPDK gives a process direct control of a NIC, which is a high privilege.
Things to get right:

- **Use VFIO with the IOMMU.** It confines the device's DMA to the memory
  the process mapped. UIO and VFIO no-IOMMU mode let a bug (or a hostile
  packet that triggers one) make the NIC write anywhere in physical memory.
  Avoid them outside labs and VMs without a vIOMMU.
- **Do not run as root** when it is avoidable: a dedicated user with access
  to `/dev/vfio/<group>`, the hugepage mount and `CAP_IPC_LOCK`
  (`config/systemd/dpdk-app.service`). `CAP_SYS_ADMIN` is only needed for
  physical addresses (IOVA-as-PA).
- **Parse untrusted packets defensively.** Every header access must check
  `data_len` (and handle multi-segment mbufs): the slide code and many
  samples read `eth + 1` without checking. The C++ `header<T>()` and the
  Rust slices of chapter 20 do the bounds check. Fuzz the parsers (libFuzzer
  on the processing function with a fake mbuf).
- **Shared memory is shared.** Every process with the same file prefix can
  attach as a secondary and read or write all packet memory. Protect
  `/var/run/dpdk/<prefix>/` (permissions) and the telemetry socket, which
  also allows commands.
- **CPU mitigations** (`mitigations=`) should stay on: DPDK makes almost no
  system calls on its fast path, so they cost it little.
- **Firmware and DDP packages** (ice), and NIC firmware in general, should
  be kept up to date like any other software.
- **Supply chain.** Prefer the LTS release with its point releases, which
  carry security fixes (25.11.1, ...). Security issues are reported to
  `security@dpdk.org`, and the advisories are published on the DPDK
  website.

# Further Reading

> *Slide 176.* Additional help (links).

> *Slide 177.* **Main official documentation.** DPDK official website: home
> page, documentation, download link, etc. Getting Started Guide for Linux:
> the official guide to install and configure DPDK on Linux, compile, bind
> NICs, etc. Programmer's Guide: documentation for developers: DPDK
> architecture, EAL, libraries, examples, guidelines. Quick Start Guide: a
> minimal guide to get started with DPDK quickly (build + simple test).
> Guides by version / archives: if you use a specific DPDK version, the
> archived docs are available from the official site. Installation &
> configuration guide (e.g. the "Getting Started Guide for Linux" PDF of an
> older version): sometimes useful for history or for old systems.

> *Slide 178.* **Articles, introductory tutorials, blogs & presentations.**
> "Introduction to DPDK: Architecture and Principles": a clear article
> describing the principles, the internal architecture of DPDK, its
> libraries, etc. (Medium). Hands-on tutorials on GitHub: a free project with
> several small examples: reading packets, sending, processing, statistics,
> offloading, RSS, queues, ring buffer, etc. Very useful to get started.
> Video presentation "Introduction to DPDK": a quick overview to understand
> what DPDK is, why to use it and how it works
> (`https://www.youtube.com/watch?v=1DWxo2gF-RQ`).

> *Slide 179.* **Practical guides / use cases / example apps.** Examples in
> DPDK: the DPDK package contains sample applications that show how to do L2
> forwarding, routing, encapsulation, etc. The Programmer's Guide or the
> "Sample Applications User Guide" give the details. "Performance /
> hardware NIC" use case: the guide explains how to bind a NIC, use
> hugepages, configure VFIO/UIO, etc. Important to get good performance.
> Hardware interoperability / compatibility: the official documentation lists
> the DPDK-compatible NICs, which helps to check before buying or deploying.

> *Slide 180.* **Building skills on DPDK.** An example learning plan, with
> GNU/Linux and C/C++ prerequisites: read the Getting Started Guide for Linux
> → to install DPDK and understand the configuration (hugepages, UIO / VFIO,
> NIC binding, etc.). Read the Programmer's Guide → to understand the
> architecture, EAL, memory, core management, the "poll-mode driver"
> concept, etc. Play with the provided examples (forwarding, l2fwd, l3fwd,
> etc.) to see how it works "for real". Explore the dpdk-tutorials repository
> on GitHub: useful to learn "through code", step by step. Read external
> articles/presentations (such as "Introduction to DPDK: Architecture and
> Principles") for a global conceptual overview. If needed, check the
> "hardware / NIC compatibility" docs to make sure your card is supported.
> Follow community resources / forums / the mailing list if you run into
> problems or to see...

> *Slide 181.* **Training & community resources.** The official DPDK
> "Training" page lists learning resources, presentations, sometimes
> sessions/instructions offered. Community & forums / mailing list /
> GitHub: although not a "single link", contributing to or reading issues /
> pull requests lets you follow real problems, feedback, bugs, optimizations
> (links available from the official DPDK website).

> *Slide 182.* **Links.** Device Drivers in User Space: web version of the
> corresponding chapter of the book *Essential Linux Device Drivers*
> (paid preview at O'Reilly). The Userspace I/O HOWTO: official kernel
> documentation (`https://docs.kernel.org/driver-api/uio-howto.html`).
> Userspace I/O drivers in a realtime context: the PDF article "Userspace
> I/O Drivers in a Realtime Context" (Hans J. Koch). The anatomy of a
> PCI/PCI Express kernel driver: course/presentation PDF by Eli Billauer.
> Linux Device Drivers, Third Edition (LDD3): free PDF of the book. LMbench:
> tools for performance analysis (lmbench.sourceforge.net). From Intel Data
> Plane Development Kit to Wind River Network Acceleration Platform: a Wind
> River PDF presentation.

> *Slide 183.* **Links.**
> `https://en.wikipedia.org/wiki/Data_Plane_Development_Kit#Projects`,
> `https://www.intel.fr/content/www/fr/fr/content-details/777309/getting-started-with-dpdk-for-linux.html`,
> `https://learn.microsoft.com/fr-fr/azure/virtual-network/setup-dpdk?tabs=redhat`,
> `https://doc.dpdk.org/guides/linux_gsg/index.html`,
> `https://docs.redhat.com/en/documentation/red_hat_enterprise_linux/8/html/configuring_and_managing_networking/getting-started-with-dpdk_configuring-and-managing-networking`,
> `https://pcapplusplus.github.io/v1912/docs/tutorials/dpdk`,
> `https://embedx.medium.com/introduction-to-dpdk-architecture-and-principles-40db9a61a6f5`.

## Reference links, 2026

| Topic | Link |
|---|---|
| Project, releases, roadmap | `https://www.dpdk.org/`, `https://core.dpdk.org/roadmap/`, `https://fast.dpdk.org/rel/` |
| All guides (current) | `https://doc.dpdk.org/guides/` |
| Guides for 25.11 | `https://doc.dpdk.org/guides-25.11/` |
| Linux Getting Started Guide | `https://doc.dpdk.org/guides/linux_gsg/` |
| Programmer's Guide | `https://doc.dpdk.org/guides/prog_guide/` |
| API reference (Doxygen) | `https://doc.dpdk.org/api/` |
| NIC drivers and the feature matrix | `https://doc.dpdk.org/guides/nics/` (`overview.html`) |
| EAL parameters | `https://doc.dpdk.org/guides/linux_gsg/linux_eal_parameters.html` |
| testpmd user guide | `https://doc.dpdk.org/guides/testpmd_app_ug/` |
| Release notes 25.11 | `https://doc.dpdk.org/guides-25.11/rel_notes/release_25_11.html` |
| ABI and deprecation policy | `https://doc.dpdk.org/guides/contributing/abi_policy.html` |
| Performance reports | `https://core.dpdk.org/perf-reports/` |
| Source | `https://git.dpdk.org/dpdk/` (mirror `https://github.com/DPDK/dpdk`) |
| Patches | `https://patches.dpdk.org/` |
| Mailing lists | `https://mails.dpdk.org/listinfo` (`users`, `dev`, `announce`) |
| Kernel parameters | `https://docs.kernel.org/admin-guide/kernel-parameters.html` |
| Hugetlbfs | `https://docs.kernel.org/admin-guide/mm/hugetlbpage.html` |
| VFIO, iommufd | `https://docs.kernel.org/driver-api/vfio.html`, `https://docs.kernel.org/userspace-api/iommufd.html` |
| CPU isolation | `https://docs.kernel.org/admin-guide/cgroup-v2.html` (cpuset), `https://docs.kernel.org/timers/no_hz.html` |
| UIO | `https://docs.kernel.org/driver-api/uio-howto.html` |
| netmap paper (source of the `sendto` table) | L. Rizzo, USENIX ATC 2012 |
| pktgen-dpdk | `https://github.com/pktgen/Pktgen-DPDK` |
| TRex | `https://trex-tgn.cisco.com/` |
| Lab repository of the talk | `https://framagit.org/linuxmaine/formations` |

# Annex A: Glossary

> *Slides 169-175.* The glossary of the talk, translated, with 2026
> corrections in brackets and terms added at the end.

**RTE API.** The set of public functions provided by DPDK (prefix `rte_`),
used to manage buffers, queues, ports, memory, cores, etc.

**Affinity / CPU affinity.** Pinning a DPDK thread (lcore) to a specific CPU
to avoid task migrations and improve latency.

**Burst.** Sending/receiving packets in batches through
`rte_eth_rx_burst()` and `rte_eth_tx_burst()` to maximize performance.

**Buffer (mbuf).** The structure (`rte_mbuf`) that represents a packet. It
contains a pointer to the packet's memory area and metadata (size, port,
RSS, VLAN, etc.).

**Core / lcore.** A logical core used by DPDK, given with `-l` or
`--lcores`. An lcore typically runs a processing loop.

**CPU poll mode.** Mode where DPDK threads actively scan the network queues
instead of waiting for interrupts (avoids kernel overhead).

**DPDK EAL (Environment Abstraction Layer).** The abstraction layer that
initializes hugepages, memory mapping, PCI probing, core management
(lcores), timers.

**Flow API.** An API to create advanced processing rules (filters,
redirections, RSS, drop, mirroring) directly on the NIC.

**Hugepages.** Large memory pages (2 MB or 1 GB) used to reduce [TLB misses
and] fragmentation and improve DMA performance.

**LPM (Longest Prefix Match).** The lookup used for IP routing, based on the
longest matching prefix, implemented with optimized tables (`rte_lpm`).

**Lcore ID.** The logical identifier of a DPDK thread, different from the
physical CPU [equal by default; different with `--lcores` or `-R`].

**Mbuf.** See Buffer (mbuf). The central element of memory management in
DPDK.

**NIC Poll Mode Driver (PMD).** A DPDK driver for a network card (e.g.
ixgbe, i40e, mlx5). It works in polling mode, in user space.

**NUMA (Non-Uniform Memory Access).** A memory topology where each CPU has
its local memory. DPDK optimizes allocation according to the NUMA nodes.

**Packet steering / RSS (Receive-Side Scaling).** A hardware mechanism that
spreads packets over different RX queues through a hash (separate flows).

**PCIe probing.** The automatic discovery of PMD-compatible network cards
when DPDK starts.

**Port ID.** The identifier of a DPDK port, usually matching a PCI interface
(NIC) [or a virtual device].

**Ring.** A lockless FIFO structure for multi-producer/multi-consumer
exchanges between DPDK threads.

**RTE (Run-Time Environment).** The set of core DPDK modules (EAL, mempools,
rings, mbufs, timers, logs).

**Secondary process.** A mechanism that lets several DPDK processes share
the same hugepages and mempools.

**SP/SC – MP/MC.** Ring types: SP/SC: single producer / single consumer;
MP/MC: multi-producer / multi-consumer.

**TSC (Time Stamp Counter).** The CPU cycle counter read by `rte_rdtsc()`
[it counts at a constant rate, independent of the current frequency].

**Telemetry.** An interface to get internal statistics through a REST API
or a socket [through a Unix socket with JSON answers; REST through an
exporter].

**User-space networking.** The key principle of DPDK: the whole data path
runs in user space, without going through the kernel.

**vdev (virtual device).** A virtual device managed by DPDK (e.g. `net_tap`,
`net_pcap`, `crypto_aesni_mb` [now part of the `ipsec_mb` driver family]) for tests or
integrations.

**Virtio / vhost.** DPDK drivers used in virtualized environments (KVM,
QEMU) to optimize network I/O performance.

**Worker lcore.** The thread that does the packet processing in a DPDK
pipeline [any lcore other than the main lcore].

Terms added for this edition:

| Term | Meaning |
|---|---|
| AF_XDP | Linux socket family receiving packets from an XDP program, zero-copy with driver support; the `net_af_xdp` PMD uses it |
| Bifurcated driver | A PMD that works next to the kernel driver (mlx5): flows are split between the kernel and DPDK by the NIC |
| DDIO | Intel Data Direct I/O: the NIC writes into the L3 cache |
| DD bit | "Descriptor done": the NIC marks a descriptor as completed |
| Devargs | Per-device options on the command line: `-a BDF,key=value` |
| Doorbell | The tail register written by the driver to give descriptors to the NIC |
| IOVA | I/O virtual address: the address a device uses for DMA (PA or VA mode) |
| IOMMU | The unit that translates and checks device DMA addresses (VT-d, AMD-Vi, SMMU) |
| Main lcore | The lcore that runs `main()` (formerly "master") |
| Memzone | A named, contiguous, shareable memory block |
| Mempool cache | The per-lcore object cache of a mempool |
| PF / VF / SF | Physical / virtual (SR-IOV) / scalable (sub-) function of a NIC |
| Representor | A port in the switch application that stands for a VF or SF |
| RETA | The RSS redirection table: hash → queue |
| RTS / HTS | Ring sync modes: relaxed tail sync / head-tail sync |
| Run-to-completion | Each core does all the work for the packets it receives |
| VFIO | The kernel framework that gives a device to user space safely, with the IOMMU |
| vhost-user | Protocol connecting a virtio device (VM) to a user-space backend over a Unix socket |
| virtio-user | A DPDK vdev that talks virtio to a vhost backend (vhost-net, vhost-user) |

# Annex B: EAL Options (DPDK 25.11)

The list below was checked against `dpdk-testpmd --help` (or any application's `-h`
before `--`). Grouped by use:

| Option | Meaning |
|---|---|
| **Cores** | |
| `-l, --lcores LIST` | lcores to use: `2-5`, `2,4,6`, or `'0@2,(1-3)@(4-5)'` with CPU sets |
| `-R, --remap-lcore-ids[=N]` | Number lcores from N (default 0) instead of the CPU ids |
| `--main-lcore ID` | Which lcore runs `main()` |
| `-c MASK` | Hexadecimal coremask [deprecated in 25.11] |
| `-s MASK` | Service coremask [deprecated in 25.11; use `-S`] |
| `-S, --service-corelist LIST` | Service cores (run registered services) |
| **Devices** | |
| `-a, --allow BDF[,devargs]` | Use only these PCI devices (repeatable) |
| `-b, --block BDF` | Skip these PCI devices |
| `--vdev NAME[,args]` | Create a virtual device |
| `--no-pci` | Do not scan PCI |
| `-d, --driver-path PATH` | Load a driver .so or a directory of them |
| `--vfio-intr legacy\|msi\|msix` | Interrupt mode for VFIO |
| `--vfio-vf-token UUID` | Token shared by a PF and its VFs under VFIO |
| **Memory** | |
| `-m SIZE` | Memory to reserve at start-up (MB) |
| `--numa-mem LIST` / `--socket-mem LIST` | Memory per NUMA node, e.g. `2048,0` (`--socket-mem` is the old name, kept as an alias) |
| `--numa-limit LIST` / `--socket-limit` | Upper limit per node (dynamic memory) |
| `-n N` | Number of memory channels (a hint for object placement) |
| `-r N` | Number of memory ranks (normally detected) |
| `--mbuf-pool-ops-name NAME` | Default mempool handler for mbuf pools (e.g. `ring_mp_mc`, `stack`) |
| `--no-huge` | Use anonymous 4 KiB memory (tests only; implies no secondary processes) |
| `--in-memory` | No shared files: hugepages through memfd, no secondaries |
| `--huge-dir DIR` | Which hugetlbfs mount to use |
| `--huge-unlink[=existing\|always\|never]` | When to remove the hugepage files (`always`: no files left behind) |
| `--single-file-segments` | One file per memseg list instead of per page (fewer fds, vhost-user friendly) |
| `--legacy-mem` | Map all memory at start, no dynamic allocation (old behavior) |
| `--match-allocations` | Free hugepages exactly as allocated |
| `--iova-mode pa\|va` | Force the IOVA mode |
| `--base-virtaddr ADDR` | Base of the primary's mappings (for secondaries) |
| `--huge-worker-stack[=SIZE]` | Allocate worker thread stacks in hugepages |
| **Processes** | |
| `--proc-type primary\|secondary\|auto` | Process type |
| `--file-prefix NAME` | Name of the runtime directory and hugepage files: one per independent instance |
| `--no-shconf` | No shared configuration files |
| **Logging, tracing, telemetry** | |
| `--log-level [type:]level` | e.g. `*:warning`, `lib.eal:debug`, `pmd.net.ice.*:info` |
| `--syslog[=facility]`, `--log-timestamp`, `--log-color` | Log output |
| `--trace REGEX`, `--trace-dir`, `--trace-bufsz`, `--trace-mode` | Trace points (CTF) |
| `--no-telemetry` | Do not open the telemetry socket |
| `--telemetry` | Enable it (default) |
| **Other** | |
| `--force-max-simd-bitwidth 64\|128\|256\|512` | Limit the vector code paths (debugging, or enable AVX-512 paths) |
| `--create-uio-dev` | Create `/dev/uioN` nodes (igb_uio) |
| `--no-hpet` | Do not use HPET |
| `--vmware-tsc-map` | Use the VMware TSC mapping instead of `rdtsc` |
| `-v, --version` | Show the version |
| `-h, --help` | Help |

# Annex C: testpmd Cheat Sheet

Starting it:

```
# dpdk-testpmd -l 2-6 -a 0000:17:00.0 -a 0000:17:00.1 -- -i \
      --rxq=4 --txq=4 --nb-cores=4 --rxd=2048 --txd=2048 --rss-ip --burst=32
# dpdk-testpmd -l 2-3 --no-huge -m 512 --no-pci --vdev=net_null0 --vdev=net_null1 -- --auto-start --stats-period 1
```

`scripts/run-testpmd.sh` wraps the usual modes (`io`, `macswap`, `rxonly`,
`txonly`, `vdev`, `shell`).

| Command | Effect |
|---|---|
| `start` / `stop` | Start / stop forwarding (stop prints the counters) |
| `set fwd io\|mac\|macswap\|rxonly\|txonly\|csum\|flowgen\|5tswap\|icmpecho\|noisy\|shared-rxq` | Forwarding mode |
| `set eth-peer 0 02:00:00:00:00:01` (with `fwd mac`) | Destination MAC per port |
| `set txpkts 64` / `set txsplit` / `set burst 64` | txonly packet size, burst size |
| `show port info all` | Driver, link, MTU, queues, capabilities |
| `show port stats all` / `clear port stats all` | Basic counters |
| `show port xstats 0` | Extended counters |
| `show fwd stats all` | Per-forwarding-stream counters |
| `show port 0 rss-hash key` / `port config all rss ip\|tcp\|udp\|all` | RSS |
| `show port 0 rss reta 128 (0xffff,...)` / `port config 0 rss reta (0,1),(1,0)` | Redirection table |
| `port stop all` / `port config all rxq 8` / `port start all` | Change queues |
| `port config mtu 0 9000` | MTU |
| `csum set ip hw 0` / `csum set udp hw 0` / `csum set tcp hw 0` | TX checksum offloads (csum mode) |
| `tso set 1448 0` | TSO |
| `vlan set strip on 0` / `tx_vlan set 0 100` | VLAN offloads |
| `flow validate\|create\|query\|destroy\|flush\|list 0 ...` | rte_flow (chapter 15) |
| `flow isolate 0 true` | Isolated mode |
| `set promisc all on` / `set allmulti all on` | Receive modes |
| `show port 0 module_eeprom` / `show port 0 fw_version` | Transceiver, firmware |
| `set link-up port 0` / `set link-down port 0` | Link |
| `set verbose 1` | Print each received packet |
| `show config fwd` / `show config rxtx` | Which core polls which queue |
| `dump_physmem` / `dump_memzone` / `dump_struct_sizes` / `dump_ring` / `dump_mempool` | Memory |
| `quit` | Exit (stops and closes ports) |

# Annex D: Kernel Command Line Cheat Sheet

For a host with CPUs 0-1 for the system and 2-7 for DPDK, 1 GiB hugepages,
Intel CPU (on AMD, drop `intel_iommu=on`; on arm64, use
`iommu.passthrough=1` instead of `iommu=pt`):

```
default_hugepagesz=1G hugepagesz=1G hugepages=8
intel_iommu=on iommu=pt
isolcpus=managed_irq,domain,2-7 nohz_full=2-7 rcu_nocbs=2-7
irqaffinity=0-1 kthread_cpus=0-1
nosoftlockup nmi_watchdog=0 tsc=reliable
transparent_hugepage=never numa_balancing=disable
```

Optional, depending on the needs:

```
processor.max_cstate=1 intel_idle.max_cstate=1     # lower wake-up latency, more power
intel_pstate=passive                               # frequency control from user space
vfio-pci.ids=8086:1592                             # claim the NICs at boot
vfio.enable_unsafe_noiommu_mode=1                  # VM without vIOMMU, labs only
```

Where it goes:

| Boot path | File / command | Apply |
|---|---|---|
| GRUB (Debian/Ubuntu) | `/etc/default/grub`, `GRUB_CMDLINE_LINUX` | `update-grub` |
| GRUB (others) | same | `grub-mkconfig -o /boot/grub/grub.cfg` (or `grub2-mkconfig -o /boot/grub2/grub.cfg`) |
| GRUB + BLS (Fedora/RHEL/SUSE) | `/boot/loader/entries/*.conf` | `grubby --update-kernel=ALL --args="..."` |
| systemd-boot + kernel-install | `/etc/kernel/cmdline` | `kernel-install add $(uname -r) /lib/modules/$(uname -r)/vmlinuz` |
| systemd-boot, manual entries | `options` line in `/boot/loader/entries/*.conf` | (next boot) |
| UKI | `.cmdline` section | Rebuild with `ukify`/`dracut --uefi`/`kernel-install`, re-sign |
| Pop!_OS | | `kernelstub -a "..."` |
| U-Boot, extlinux | `append` in `/boot/extlinux/extlinux.conf` | (next boot) |
| U-Boot, environment | `bootargs` | `setenv` + `saveenv`, or `fw_setenv` from Linux |
| Raspberry Pi | `/boot/firmware/cmdline.txt` (one line) | (next boot) |
| RHEL tuned | `/etc/tuned/cpu-partitioning-variables.conf` | `tuned-adm profile cpu-partitioning` |
| Any, for one boot | GRUB `e` key, systemd-boot `e` key, U-Boot shell | (that boot only) |

Check after reboot: `cat /proc/cmdline`, `scripts/check-host.sh`.

# Annex E: API Quick Reference

| Area | Functions |
|---|---|
| EAL | `rte_eal_init`, `rte_eal_cleanup`, `rte_exit`, `rte_eal_process_type`, `rte_eal_iova_mode`, `rte_version` |
| lcores | `rte_lcore_id`, `rte_socket_id`, `rte_lcore_count`, `rte_get_main_lcore`, `RTE_LCORE_FOREACH(_WORKER)`, `rte_eal_remote_launch`, `rte_eal_mp_remote_launch`, `rte_eal_wait_lcore`, `rte_eal_mp_wait_lcore`, `rte_lcore_to_socket_id`, `rte_thread_register`, `rte_thread_create_control` |
| Errors, logs | `rte_errno`, `rte_strerror`, `RTE_LOG_LINE`, `rte_log_register_type_and_pick_level`, `RTE_LOG_REGISTER_DEFAULT` |
| Time | `rte_rdtsc`, `rte_rdtsc_precise`, `rte_get_tsc_hz`, `rte_delay_us_block`, `rte_timer_*` |
| Memory | `rte_malloc(_socket)`, `rte_zmalloc(_socket)`, `rte_free`, `rte_memzone_reserve(_aligned)`, `rte_memzone_lookup`, `rte_mem_virt2iova`, `rte_malloc_get_socket_stats`, `rte_malloc_heap_create` |
| Mempool | `rte_mempool_create`, `rte_mempool_get(_bulk)`, `rte_mempool_put(_bulk)`, `rte_mempool_avail_count`, `rte_mempool_in_use_count`, `rte_mempool_lookup`, `rte_mempool_free` |
| mbuf | `rte_pktmbuf_pool_create`, `rte_pktmbuf_alloc(_bulk)`, `rte_pktmbuf_free(_bulk)`, `rte_pktmbuf_mtod(_offset)`, `rte_pktmbuf_data_len`, `rte_pktmbuf_pkt_len`, `rte_pktmbuf_prepend/append/adj/trim`, `rte_pktmbuf_read`, `rte_pktmbuf_chain`, `rte_pktmbuf_clone`, `rte_pktmbuf_copy`, `rte_mbuf_dynfield_register`, `rte_mbuf_dynflag_register` |
| ethdev setup | `rte_eth_dev_count_avail`, `RTE_ETH_FOREACH_DEV`, `rte_eth_dev_get_port_by_name`, `rte_eth_dev_info_get`, `rte_eth_dev_configure`, `rte_eth_dev_adjust_nb_rx_tx_desc`, `rte_eth_rx_queue_setup`, `rte_eth_tx_queue_setup`, `rte_eth_dev_start`, `rte_eth_dev_stop`, `rte_eth_dev_close`, `rte_eth_dev_socket_id`, `rte_eth_promiscuous_enable`, `rte_eth_dev_set_mtu`, `rte_eth_macaddr_get` |
| ethdev fast path | `rte_eth_rx_burst`, `rte_eth_tx_burst`, `rte_eth_tx_prepare`, `rte_eth_tx_buffer(_flush)`, `rte_eth_tx_done_cleanup`, `rte_eth_rx_queue_count` |
| ethdev stats | `rte_eth_stats_get`, `rte_eth_stats_reset`, `rte_eth_xstats_get_names`, `rte_eth_xstats_get`, `rte_eth_xstats_get_id_by_name`, `rte_eth_xstats_get_by_id` |
| Link, RSS | `rte_eth_link_get_nowait`, `rte_eth_link_to_str`, `rte_eth_dev_rss_hash_update`, `rte_eth_dev_rss_reta_update`, `rte_eth_dev_rss_reta_query` |
| Flow | `rte_flow_validate`, `rte_flow_create`, `rte_flow_destroy`, `rte_flow_flush`, `rte_flow_query`, `rte_flow_isolate`, `rte_flow_configure`, `rte_flow_*_template_create`, `rte_flow_async_create`, `rte_flow_push`, `rte_flow_pull` |
| Ring | `rte_ring_create(_elem)`, `rte_ring_enqueue(_bulk\|_burst)`, `rte_ring_dequeue(_bulk\|_burst)`, `rte_ring_sp_/mp_/sc_/mc_` variants, `rte_ring_count`, `rte_ring_free_count`, `rte_ring_lookup`, `rte_ring_free` |
| Tables | `rte_hash_create`, `rte_hash_add_key(_data)`, `rte_hash_lookup(_bulk)`, `rte_hash_del_key`, `rte_hash_iterate`, `rte_lpm_create`, `rte_lpm_add`, `rte_lpm_lookup(_bulk)`, `rte_lpm6_*`, `rte_fib_*`, `rte_acl_*` |
| Headers | `rte_ether_hdr`, `rte_ipv4_hdr`, `rte_ipv6_hdr`, `rte_tcp_hdr`, `rte_udp_hdr`, `rte_vxlan_hdr`, `rte_ipv4_cksum`, `rte_ipv4_udptcp_cksum`, `rte_ipv4_phdr_cksum`, `rte_ether_addr_copy`, `rte_net_get_ptype` |
| Byte order | `rte_cpu_to_be_16/32`, `rte_be_to_cpu_16/32`, `RTE_BE16()`, `RTE_BE32()`, `RTE_IPV4()` |
| Telemetry | `rte_telemetry_register_cmd`, `rte_tel_data_start_dict`, `rte_tel_data_add_dict_uint`, `rte_tel_data_add_dict_container` |
| Power | `rte_power_ethdev_pmgmt_queue_enable`, `rte_power_monitor`, `rte_pause` |
| Multi-process | `rte_mp_action_register`, `rte_mp_request_sync`, `rte_mp_sendmsg` |

# Annex F: Old and New Names

Code written for DPDK before 21.11 (like many tutorials and the slides of
some talks) needs these renames:

| Old | New | Since |
|---|---|---|
| `make` / `RTE_SDK`, `RTE_TARGET` | Meson/Ninja, pkg-config `libdpdk` | 20.11 (make removed) |
| master lcore, `RTE_LCORE_FOREACH_SLAVE`, `rte_get_master_lcore()`, `--master-lcore` | main/worker, `RTE_LCORE_FOREACH_WORKER`, `rte_get_main_lcore()`, `--main-lcore` | 20.11 |
| `-w` (whitelist) / `--pci-whitelist`, `-b` blacklist | `-a` / `--allow`, `-b` / `--block` | 20.11 |
| `igb_uio`, `rte_kni.ko` in the tree, `-Denable_kmods` | `dpdk-kmods` repository; KNI removed | 20.11 / 23.11 / 25.11 |
| `ETH_RSS_IP`, `DEV_RX_OFFLOAD_CHECKSUM`, `ETH_MQ_RX_RSS`, `ETH_LINK_UP`... | `RTE_ETH_RSS_IP`, `RTE_ETH_RX_OFFLOAD_CHECKSUM`, `RTE_ETH_MQ_RX_RSS`, `RTE_ETH_LINK_UP` | 21.11 |
| `PKT_RX_IP_CKSUM_GOOD`, `PKT_TX_IPV4`... | `RTE_MBUF_F_RX_IP_CKSUM_GOOD`, `RTE_MBUF_F_TX_IPV4` | 21.11 |
| `ether_hdr.d_addr` / `s_addr` | `dst_addr` / `src_addr` | 21.11 |
| `struct ether_hdr`, `ETHER_TYPE_IPv4`, `ipv4_hdr` | `struct rte_ether_hdr`, `RTE_ETHER_TYPE_IPV4`, `struct rte_ipv4_hdr` | 19.08 |
| `rte_eth_conf.rxmode.max_rx_pkt_len`, `DEV_RX_OFFLOAD_JUMBO_FRAME` | `rxmode.mtu` | 21.11 |
| `mbuf->userdata`, `udata64`, `seqn`, `timestamp` | Dynamic fields (`rte_mbuf_dynfield_register`) | 20.11 |
| `rte_eth_dev_count()` | `rte_eth_dev_count_avail()` | 18.05 |
| `rte_atomic32_t`, `rte_atomic32_add()`, `rte_smp_mb()` | C11 atomics: `rte_atomic_fetch_add_explicit()`, `rte_atomic_thread_fence()` | 23.11 (C11 required) |
| `__rte_packed` on structs | Packing macros changed for MSVC portability; avoid packed structs or use `__rte_packed_begin`/`__rte_packed_end` | 25.03 |
| `rte_eth_stats.q_ipackets[]` etc. | xstats (`rx_q0_packets`...) | 25.11 |
| `-c` coremask | `-l` list | deprecated in 25.11 |
| `--socket-mem`, `--socket-limit` | `--numa-mem`, `--numa-limit` (old names kept as aliases) | 25.11 |
| `rte_kni_*` | virtio-user + vhost-net, TAP, AF_XDP | 23.11 |

# Annex G: Host Configuration Files

These files are in `config/`. Install them, then adapt CPU lists, NIC ids
and hugepage counts.

### config/kernel/dpdk.config

(Shown in chapter 5.)

### config/grub/grub.default.example

(Shown in chapter 6.)

### config/systemd-boot/dpdk.conf.example

````{.ini .listing}
# /boot/loader/entries/dpdk.conf (or /efi/loader/entries/) - systemd-boot
# Type #1 Boot Loader Specification entry with the DPDK parameters.
# With kernel-install, put the options in /etc/kernel/cmdline instead
# (see kernel-cmdline.example) and run: kernel-install add $(uname -r) /lib/modules/$(uname -r)/vmlinuz
# With a Unified Kernel Image (UKI) the command line is embedded in the
# image: ukify build --cmdline @/etc/kernel/cmdline ...
title   Linux (DPDK host)
linux   /vmlinuz-linux
initrd  /initramfs-linux.img
options root=UUID=xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx ro default_hugepagesz=1G hugepagesz=1G hugepages=8 intel_iommu=on iommu=pt isolcpus=managed_irq,domain,2-7 nohz_full=2-7 rcu_nocbs=2-7 irqaffinity=0-1
````

### config/systemd-boot/kernel-cmdline.example

````{.text .listing}
root=UUID=xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx ro quiet default_hugepagesz=1G hugepagesz=1G hugepages=8 intel_iommu=on iommu=pt isolcpus=managed_irq,domain,2-7 nohz_full=2-7 rcu_nocbs=2-7 irqaffinity=0-1
````

### config/uboot/extlinux.conf.example

````{.text .listing}
# /boot/extlinux/extlinux.conf - U-Boot "distro boot" on an arm64 board
# (NXP Layerscape/i.MX, Marvell OCTEON/CN10K, Ampere, Raspberry Pi 4/5 with
# U-Boot...). U-Boot reads this file and passes "append" as the kernel
# command line. Without extlinux, set it in the U-Boot shell:
#   => setenv bootargs "${bootargs} hugepagesz=1G hugepages=2 ..."
#   => saveenv
# or from Linux with fw_setenv (libubootenv / u-boot-tools).
#
# arm64 notes: IOMMU = SMMU (iommu.passthrough=1 for host devices);
# hugepage sizes are 64K/2M/32M/1G with 4K base pages (16M/512M with 64K pages).
default dpdk
timeout 3

label dpdk
    kernel /Image
    fdtdir /dtbs/
    initrd /initrd.img
    append root=/dev/mmcblk0p2 rw rootwait console=ttyAMA0,115200 default_hugepagesz=1G hugepagesz=1G hugepages=2 iommu.passthrough=1 isolcpus=managed_irq,domain,2-3 nohz_full=2-3 rcu_nocbs=2-3 irqaffinity=0-1
````

### config/tuned/cpu-partitioning-variables.conf

````{.ini .listing}
# /etc/tuned/cpu-partitioning-variables.conf (RHEL/Fedora "tuned")
#
# The cpu-partitioning profile writes isolcpus/nohz_full/rcu_nocbs on the
# kernel command line (through the bootloader plugin), moves IRQs and
# kernel threads to the housekeeping CPUs and pins systemd.
#   dnf install tuned-profiles-cpu-partitioning
#   tuned-adm profile cpu-partitioning      (then reboot)
#   tuned-adm verify
# Hugepages and IOMMU are not part of the profile: add them with grubby.

# CPUs for DPDK lcores (polling, isolated)
isolated_cores=2-7

# Optional: CPUs isolated but without nohz_full (e.g. for a vhost/OVS PMD)
# no_balance_cores=
````

### config/modprobe.d/dpdk-vfio.conf

````{.text .listing}
# /etc/modprobe.d/dpdk-vfio.conf
#
# Load vfio-pci at boot (pair with /etc/modules-load.d/vfio-pci.conf
# containing "vfio-pci"), and let vfio-pci claim chosen devices before
# their kernel driver does:
options vfio-pci ids=8086:1592,8086:159b

# Make sure vfio-pci wins the race against the kernel driver of the NIC
# (ice here; ixgbe, i40e, igb, igc... depending on the card):
softdep ice pre: vfio-pci

# Alternative: keep the kernel driver from ever loading (every port of
# that model is then unusable by the kernel):
# blacklist ixgbe

# Virtual machine without a virtual IOMMU (no DMA isolation, taints the
# kernel): allow VFIO anyway.
# options vfio enable_unsafe_noiommu_mode=1
````

### config/sysctl.d/80-dpdk.conf

(Shown in chapter 6.)

### config/systemd/dpdk-hugepages.service

````{.ini .listing}
# /etc/systemd/system/dpdk-hugepages.service
# Reserve hugepages per NUMA node early at boot, before the DPDK service.
# (The kernel command line spreads hugepages= evenly over the nodes; this
#  unit gives an exact per-node split at run time, 2 MiB pages here.)
# Recent kernels also accept a per-node boot syntax: hugepages=0:1024,1:512
# (check Documentation/admin-guide/kernel-parameters.txt of your kernel)
[Unit]
Description=Reserve hugepages for DPDK
DefaultDependencies=no
After=sysinit.target local-fs.target
Before=dpdk-app.service

[Service]
Type=oneshot
RemainAfterExit=yes
ExecStart=/bin/sh -c 'echo 1024 > /sys/devices/system/node/node0/hugepages/hugepages-2048kB/nr_hugepages'
ExecStart=/bin/sh -c 'echo 1024 > /sys/devices/system/node/node1/hugepages/hugepages-2048kB/nr_hugepages'

[Install]
WantedBy=sysinit.target
````

### config/systemd/dev-hugepages1G.mount

````{.ini .listing}
# /etc/systemd/system/dev-hugepages1G.mount
# hugetlbfs mount for 1 GiB pages (systemd already mounts /dev/hugepages
# for the default size). Enable: systemctl enable --now dev-hugepages1G.mount
[Unit]
Description=1 GiB huge pages file system
DefaultDependencies=no
Before=sysinit.target
ConditionPathExists=/sys/kernel/mm/hugepages/hugepages-1048576kB

[Mount]
What=hugetlbfs
Where=/dev/hugepages1G
Type=hugetlbfs
Options=pagesize=1G,mode=1770,gid=dpdk

[Install]
WantedBy=sysinit.target
````

### config/systemd/dpdk-app.service

````{.ini .listing}
# /etc/systemd/system/dpdk-app.service - run a DPDK application as a service.
#
# The process does not need full root: VFIO access is given through the
# device nodes and capabilities. Adjust the PCI address, the lcores and the
# binary. User "dpdk" must own /dev/vfio/<group> (udev rule, e.g.
# SUBSYSTEM=="vfio", GROUP="dpdk", MODE="0660") and the hugetlbfs mount.
[Unit]
Description=DPDK forwarder
After=network-pre.target dpdk-hugepages.service dev-hugepages1G.mount
Requires=dpdk-hugepages.service

[Service]
Type=simple
User=dpdk
Group=dpdk
# IPC_LOCK: lock hugepages; SYS_RAWIO: some PMDs / PA mode; NET_ADMIN: TAP, AF_XDP
AmbientCapabilities=CAP_IPC_LOCK CAP_SYS_RAWIO CAP_NET_ADMIN
LimitMEMLOCK=infinity
# Keep the service's own threads off the housekeeping CPUs it is not given:
CPUAffinity=2-7
ExecStartPre=/usr/local/sbin/bind-nic.sh bind 0000:01:00.0
ExecStart=/usr/local/bin/03-l2fwd-rss -l 2-7 -a 0000:01:00.0 --file-prefix=fwd --huge-dir=/dev/hugepages1G
Restart=on-failure
RuntimeDirectory=dpdk
RuntimeDirectoryPreserve=yes

[Install]
WantedBy=multi-user.target
````

# Annex H: Scripts

All scripts are POSIX `sh` or bash and pass `shellcheck`. The ones that change
the system refuse to run without root. `set-kernel-cmdline.sh` only prints
the commands unless it is given `--apply`.

| Script | Use |
|---|---|
| `check-host.sh` | Read-only report: CPU flags, NUMA, hugepages, IOMMU, VFIO, isolation, NICs and their drivers |
| `check-kconfig.sh` | Checks the running kernel's configuration (need / want / tune levels) |
| `setup-hugepages.sh` | Reserves hugepages at run time, per size and per node, and mounts hugetlbfs |
| `bind-nic.sh` | `status`, `bind BDF`, `unbind BDF` through `driver_override`, with safety checks and a record of the previous driver |
| `set-kernel-cmdline.sh` | Detects the bootloader and prints (or applies with `--apply`) the kernel command line of chapter 6 |
| `irq-affinity.sh` | Moves every movable IRQ to the housekeeping CPUs |
| `run-testpmd.sh` | Common testpmd invocations |

### scripts/check-host.sh

````{.bash .listing}
#!/bin/sh
# check-host.sh - read-only report of everything DPDK depends on.
#
#   ./check-host.sh            (root gives more detail: IOMMU groups, pagemap)
#
# Checks: kernel and boot command line, CPU flags, NUMA, hugepages, IOMMU,
# VFIO/UIO modules, isolated CPUs, network devices with their driver and
# NUMA node, and the kernel configuration options DPDK needs.
# Changes nothing.

# sysfs names are plain [0-9a-z:._-]: ls output is safe here.
# shellcheck disable=SC2012
set -u

ok()   { printf '  [ ok ] %s\n' "$*"; }
warn() { printf '  [warn] %s\n' "$*"; }
info() { printf '  [info] %s\n' "$*"; }
hdr()  { printf '\n== %s\n' "$*"; }

hdr "System"
info "kernel $(uname -r) on $(uname -m)"
if [ -r /etc/os-release ]; then
  # shellcheck disable=SC1091
  . /etc/os-release; info "distribution: ${PRETTY_NAME:-unknown}"
fi
cmdline=$(cat /proc/cmdline)
info "cmdline: $cmdline"

hdr "CPU"
flags=$(grep -m1 '^flags' /proc/cpuinfo 2>/dev/null || grep -m1 '^Features' /proc/cpuinfo)
for f in pse pdpe1gb sse4_2 avx2 avx512f constant_tsc nonstop_tsc rdtscp; do
  case " $flags " in
    *" $f "*) ok "cpu flag $f" ;;
    *) case $f in pdpe1gb|avx512f) info "cpu flag $f absent" ;; *) warn "cpu flag $f absent" ;; esac ;;
  esac
done
info "$(grep -c '^processor' /proc/cpuinfo) logical CPUs, $(ls -d /sys/devices/system/node/node[0-9]* 2>/dev/null | wc -l) NUMA node(s)"
for n in /sys/devices/system/node/node[0-9]*; do
  [ -d "$n" ] && info "$(basename "$n"): cpus $(cat "$n/cpulist")"
done

hdr "CPU isolation"
for f in isolated nohz_full; do
  v=$(cat /sys/devices/system/cpu/$f 2>/dev/null || true)
  case $v in *null*) v="" ;; esac
  if [ -n "$v" ]; then ok "$f: $v"; else info "$f: none"; fi
done
case $cmdline in *rcu_nocbs=*) ok "rcu_nocbs set" ;; *) info "rcu_nocbs not set" ;; esac
if systemctl is-active --quiet irqbalance 2>/dev/null; then
  info "irqbalance is running (set IRQBALANCE_BANNED_CPULIST or stop it on isolated CPUs)"
fi

hdr "Hugepages"
for d in /sys/kernel/mm/hugepages/hugepages-*; do
  [ -d "$d" ] || continue
  sz=${d##*-}
  printf '  [info] %-12s total %-6s free %-6s\n' "$sz" "$(cat "$d/nr_hugepages")" "$(cat "$d/free_hugepages")"
  for n in /sys/devices/system/node/node[0-9]*; do
    f=$n/hugepages/$(basename "$d")/nr_hugepages
    [ -r "$f" ] && printf '         %-12s %s: %s\n' "" "$(basename "$n")" "$(cat "$f")"
  done
done
total=$(cat /sys/kernel/mm/hugepages/hugepages-*/nr_hugepages 2>/dev/null | awk '{s+=$1} END {print s+0}')
if [ "$total" -gt 0 ]; then ok "hugepages reserved"; else warn "no hugepage reserved (DPDK needs --no-huge or --in-memory with a reservation)"; fi
if grep -qs hugetlbfs /proc/mounts; then
  grep hugetlbfs /proc/mounts | while read -r _ mnt _ opts _; do ok "hugetlbfs mounted on $mnt ($opts)"; done
else
  warn "no hugetlbfs mount (needed for multi-process; not for --in-memory)"
fi
thp=$(cat /sys/kernel/mm/transparent_hugepage/enabled 2>/dev/null || echo n/a)
info "transparent hugepages: $thp"

hdr "IOMMU / VFIO"
ngroups=$(ls /sys/kernel/iommu_groups 2>/dev/null | wc -l)
if [ "$ngroups" -gt 0 ]; then ok "IOMMU active ($ngroups groups)"; else warn "IOMMU not active: VFIO needs it (or noiommu mode, unsafe)"; fi
case $cmdline in *iommu=pt*|*iommu.passthrough=1*) ok "IOMMU passthrough for host devices" ;; *) info "iommu=pt not set (fine; pt lowers the cost for kernel drivers)" ;; esac
for m in vfio vfio_pci vfio_iommu_type1 uio uio_pci_generic igb_uio; do
  if [ -d /sys/module/$m ]; then ok "module $m loaded"; else info "module $m not loaded (or built in without parameters)"; fi
done
[ -c /dev/vfio/vfio ] && ok "/dev/vfio/vfio present"
v=$(cat /sys/module/vfio/parameters/enable_unsafe_noiommu_mode 2>/dev/null || true)
[ "$v" = "Y" ] && warn "VFIO no-IOMMU mode is ON (no DMA isolation)"
[ -c /dev/iommu ] && info "/dev/iommu present (iommufd)"

hdr "Network devices (PCI class 0x02)"
for d in /sys/bus/pci/devices/*; do
  class=$(cat "$d/class")
  case $class in 0x02*) ;; *) continue ;; esac
  bdf=$(basename "$d")
  drv=$(basename "$(readlink "$d/driver" 2>/dev/null)" 2>/dev/null)
  numa=$(cat "$d/numa_node" 2>/dev/null)
  ids="$(cut -c3- "$d/vendor"):$(cut -c3- "$d/device")"
  ifs=$(ls "$d/net" 2>/dev/null | tr '\n' ' ')
  grp=$(basename "$(readlink "$d/iommu_group" 2>/dev/null)" 2>/dev/null)
  width=$(cat "$d/current_link_width" 2>/dev/null); speed=$(cat "$d/current_link_speed" 2>/dev/null)
  printf '  [info] %s %s driver=%s numa=%s iommu_group=%s pcie=x%s %s if=%s\n' \
    "$bdf" "$ids" "${drv:-none}" "$numa" "${grp:--}" "${width:-?}" "${speed:-?}" "${ifs:--}"
done

hdr "Kernel configuration"
here=$(cd "$(dirname "$0")" && pwd)
if [ -x "$here/check-kconfig.sh" ]; then "$here/check-kconfig.sh" --quiet || true; fi
echo
````

### scripts/check-kconfig.sh

````{.bash .listing}
#!/bin/sh
# check-kconfig.sh - check the running kernel's configuration for DPDK.
#
#   ./check-kconfig.sh [--quiet] [CONFIG_FILE]
#
# CONFIG_FILE defaults to /proc/config.gz (CONFIG_IKCONFIG_PROC) or
# /boot/config-$(uname -r). Levels:
#   need  DPDK cannot work without it
#   want  required by a common feature (VFIO, AF_XDP, TAP, mlx5, SR-IOV...)
#   tune  latency/isolation features for dedicated cores
# Exit status: 1 if a "need" option is missing.

quiet=0
[ "${1:-}" = "--quiet" ] && { quiet=1; shift; }
cfg=${1:-}
if [ -z "$cfg" ]; then
  if [ -r /proc/config.gz ]; then cfg=/proc/config.gz
  elif [ -r "/boot/config-$(uname -r)" ]; then cfg=/boot/config-$(uname -r)
  else echo "  [warn] kernel config not found (no /proc/config.gz, no /boot/config-*)"; exit 0
  fi
fi
case $cfg in *.gz) conf=$(zcat "$cfg") ;; *) conf=$(cat "$cfg") ;; esac
echo "  [info] kernel config: $cfg"

missing_need=0
check() { # level option description
  v=$(printf '%s\n' "$conf" | sed -n "s/^CONFIG_$2=\(.*\)/\1/p")
  if [ -n "$v" ]; then
    [ $quiet -eq 1 ] || printf '  [ ok ] %-4s CONFIG_%s=%s  %s\n' "$1" "$2" "$v" "$3"
  else
    [ "$1" = need ] && missing_need=1
    lvl=warn; [ "$1" = tune ] && lvl=info
    printf '  [%s] %-4s CONFIG_%s is not set  (%s)\n' "$lvl" "$1" "$2" "$3"
  fi
}

check need HUGETLBFS            "hugetlbfs, the memory of DPDK"
check need HUGETLB_PAGE         "huge page support"
check need PROC_PAGE_MONITOR    "/proc/self/pagemap, physical addresses in IOVA-as-PA mode"
check need PCI                  "PCI bus"
check want NUMA                 "NUMA-aware allocation (multi-socket)"
check want VFIO                 "VFIO framework (recommended user-space driver)"
check want VFIO_PCI             "vfio-pci driver"
check want VFIO_IOMMU_TYPE1     "VFIO type 1 IOMMU backend"
check want VFIO_NOIOMMU         "VFIO without IOMMU (VMs without vIOMMU; unsafe)"
check want IOMMU_SUPPORT        "IOMMU drivers"
case $(uname -m) in
  x86_64)  check want INTEL_IOMMU "Intel VT-d"
           check want AMD_IOMMU   "AMD-Vi" ;;
  aarch64) check want ARM_SMMU_V3 "Arm SMMUv3" ;;
  ppc64le) check want SPAPR_TCE_IOMMU "POWER IOMMU (VFIO sPAPR)" ;;
esac
check want UIO                  "UIO framework (uio_pci_generic, igb_uio)"
check want UIO_PCI_GENERIC      "uio_pci_generic driver"
check want PCI_IOV              "SR-IOV virtual functions"
check want TUN                  "TAP PMD, virtio-user exception path"
check want VHOST_NET            "virtio-user + vhost-net (KNI replacement)"
check want XDP_SOCKETS          "AF_XDP PMD"
check want BPF_SYSCALL          "AF_XDP PMD (XDP program)"
check want PACKET               "AF_PACKET PMD"
check want INFINIBAND_USER_ACCESS "mlx5 PMD (bifurcated driver, rdma-core)"
check want MLX5_CORE            "NVIDIA ConnectX kernel driver (mlx5 PMD uses it)"
check want MLX5_INFINIBAND      "mlx5 verbs (mlx5 PMD)"
check tune CPU_ISOLATION        "isolcpus= housekeeping"
check tune NO_HZ_FULL           "nohz_full= tickless isolated cores"
check tune RCU_NOCB_CPU         "rcu_nocbs= offload RCU callbacks"
check tune CPUSETS              "cpuset cgroups (cset shield, systemd AllowedCPUs)"
check tune HPET_MMAP            "HPET timer from user space (optional, RTE_LIBEAL_USE_HPET)"
check tune PREEMPT_RT           "real-time kernel (optional, deterministic latency)"

[ $missing_need -eq 0 ] && echo "  [ ok ] every required option is set"
exit $missing_need
````

### scripts/setup-hugepages.sh

````{.bash .listing}
#!/bin/sh
# setup-hugepages.sh - reserve hugepages at run time and mount hugetlbfs.
#
#   sudo ./setup-hugepages.sh -s 2M -n 1024            1024 x 2 MiB, spread by the kernel
#   sudo ./setup-hugepages.sh -s 1G -n 4 -N 0           4 x 1 GiB on NUMA node 0
#   sudo ./setup-hugepages.sh -s 2M -n 512 -N all       512 x 2 MiB on every node
#   sudo ./setup-hugepages.sh -c                        clear: release every page
#
# Run-time reservation can fail when memory is fragmented (1 GiB pages
# especially): the script prints how many pages were actually obtained.
# For a guaranteed reservation use the kernel command line instead:
#   default_hugepagesz=1G hugepagesz=1G hugepages=8
# Equivalent DPDK tool: dpdk-hugepages.py --pagesize 2M --setup 2G

set -eu
size=2M count=0 node="" clear=0 mnt=""
usage() { sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }
while getopts "s:n:N:m:ch" o; do
  case $o in
    s) size=$OPTARG ;; n) count=$OPTARG ;; N) node=$OPTARG ;; m) mnt=$OPTARG ;;
    c) clear=1 ;; h) usage 0 ;; *) usage 1 ;;
  esac
done
[ "$(id -u)" -eq 0 ] || { echo "run as root" >&2; exit 1; }

case $size in
  2M|2m|2048k|2048kB) kb=2048 ;;
  1G|1g|1048576k|1048576kB) kb=1048576 ;;
  16M) kb=16384 ;; 512M) kb=524288 ;;
  *) echo "unsupported size $size" >&2; exit 1 ;;
esac
dir=hugepages-${kb}kB
[ -d /sys/kernel/mm/hugepages/$dir ] || { echo "page size $size not supported by this CPU/kernel" >&2; exit 1; }

set_pages() { # file count
  echo "$2" > "$1"
  got=$(cat "$1")
  printf '%s: requested %s, got %s\n' "$1" "$2" "$got"
  [ "$got" -ge "$2" ] || echo "  -> not enough contiguous memory: reserve at boot instead" >&2
}

if [ $clear -eq 1 ]; then
  for f in /sys/kernel/mm/hugepages/hugepages-*/nr_hugepages; do echo 0 > "$f"; done
  rm -f /dev/hugepages/rtemap_* 2>/dev/null || true
  echo "all hugepages released"; exit 0
fi
[ "$count" -gt 0 ] || usage 1

case $node in
  "")  set_pages /sys/kernel/mm/hugepages/$dir/nr_hugepages "$count" ;;
  all) for n in /sys/devices/system/node/node[0-9]*; do set_pages "$n/hugepages/$dir/nr_hugepages" "$count"; done ;;
  *)   set_pages /sys/devices/system/node/node"$node"/hugepages/$dir/nr_hugepages "$count" ;;
esac

# Mount point: /dev/hugepages (systemd) serves the default size; other
# sizes need their own mount with pagesize=.
[ -n "$mnt" ] || mnt=/dev/hugepages; [ $kb -eq 1048576 ] && [ "$mnt" = /dev/hugepages ] && mnt=/dev/hugepages1G
if ! grep -qs " $mnt hugetlbfs " /proc/mounts; then
  mkdir -p "$mnt"
  mount -t hugetlbfs -o pagesize="$size" nodev "$mnt"
  echo "mounted hugetlbfs pagesize=$size on $mnt"
  echo "persist with /etc/fstab:  nodev $mnt hugetlbfs pagesize=$size 0 0"
fi
grep -E 'HugePages_(Total|Free)|Hugepagesize' /proc/meminfo
````

### scripts/bind-nic.sh

````{.bash .listing}
#!/bin/sh
# bind-nic.sh - move a PCI NIC between its kernel driver and vfio-pci,
# with sysfs only (what dpdk-devbind.py does, step by step).
#
#   sudo ./bind-nic.sh status                    list Ethernet devices and drivers
#   sudo ./bind-nic.sh bind   0000:01:00.0       -> vfio-pci (default)
#   sudo ./bind-nic.sh bind   0000:01:00.0 uio_pci_generic
#   sudo ./bind-nic.sh unbind 0000:01:00.0       back to the kernel driver
#
# Safety: refuses to bind a device whose interface is UP or holds a route
# (you would cut your own SSH session); set FORCE=1 to override.
# The original driver is remembered in /run/bind-nic/<bdf>.
#
# Mechanism (kernel >= 3.16):
#   echo vfio-pci > /sys/bus/pci/devices/<bdf>/driver_override
#   echo <bdf>    > /sys/bus/pci/devices/<bdf>/driver/unbind
#   echo <bdf>    > /sys/bus/pci/drivers_probe
# driver_override makes the binding stick to this device only (new_id
# would grab every device with the same vendor:device ID).

# sysfs names are plain [0-9a-z:._-]: ls output is safe here.
# shellcheck disable=SC2012
set -eu
state=/run/bind-nic
sysdev=/sys/bus/pci/devices

die() { echo "bind-nic.sh: $*" >&2; exit 1; }
cur_driver() { basename "$(readlink "$sysdev/$1/driver" 2>/dev/null)" 2>/dev/null || true; }

status() {
  printf '%-14s %-11s %-16s %-6s %s\n' BDF ID DRIVER NUMA INTERFACE
  for d in "$sysdev"/*; do
    case $(cat "$d/class") in 0x02*) ;; *) continue ;; esac
    b=$(basename "$d")
    printf '%-14s %-11s %-16s %-6s %s\n' "$b" \
      "$(cut -c3- "$d/vendor"):$(cut -c3- "$d/device")" "$(cur_driver "$b")" \
      "$(cat "$d/numa_node")" "$(ls "$d/net" 2>/dev/null | tr '\n' ' ')"
  done
}

bind() { # bdf driver
  bdf=$1 drv=${2:-vfio-pci}
  [ -d "$sysdev/$bdf" ] || die "no PCI device $bdf"
  for n in "$sysdev/$bdf"/net/*; do
    [ -e "$n" ] || continue
    ifc=${n##*/}
    if [ "${FORCE:-0}" != 1 ]; then
      ip -o link show "$ifc" | grep -q 'state UP' && die "$ifc is UP: 'ip link set $ifc down' first (or FORCE=1)"
      [ -z "$(ip -o route show dev "$ifc" 2>/dev/null)" ] || die "$ifc has routes (or FORCE=1)"
    fi
  done
  case $drv in
    vfio-pci) modprobe vfio-pci
              [ -n "$(ls /sys/kernel/iommu_groups 2>/dev/null)" ] || \
                [ "$(cat /sys/module/vfio/parameters/enable_unsafe_noiommu_mode 2>/dev/null)" = Y ] || \
                die "no IOMMU: enable it (intel_iommu=on) or use vfio no-IOMMU mode" ;;
    *) modprobe "$drv" ;;
  esac
  old=$(cur_driver "$bdf")
  [ "$old" = "$drv" ] && { echo "$bdf already bound to $drv"; return; }
  mkdir -p "$state"; [ -n "$old" ] && echo "$old" > "$state/$bdf"
  echo "$drv" > "$sysdev/$bdf/driver_override"
  [ -n "$old" ] && echo "$bdf" > "$sysdev/$bdf/driver/unbind"
  echo "$bdf" > /sys/bus/pci/drivers_probe
  echo "$bdf: ${old:-none} -> $(cur_driver "$bdf")"
  if [ "$drv" = vfio-pci ]; then
    g=$(basename "$(readlink "$sysdev/$bdf/iommu_group")")
    echo "IOMMU group $g: $(ls "$sysdev/$bdf/iommu_group/devices" | tr '\n' ' ')"
    echo "(every device of the group must be bound to vfio-pci or unbound)"
  fi
}

unbind() { # bdf
  bdf=$1
  [ -d "$sysdev/$bdf" ] || die "no PCI device $bdf"
  orig=$(cat "$state/$bdf" 2>/dev/null || true)
  [ -n "$(cur_driver "$bdf")" ] && echo "$bdf" > "$sysdev/$bdf/driver/unbind"
  echo "" > "$sysdev/$bdf/driver_override"      # clear the override
  echo "$bdf" > /sys/bus/pci/drivers_probe        # kernel picks its driver
  rm -f "$state/$bdf"
  echo "$bdf: -> $(cur_driver "$bdf") ${orig:+(was $orig)}"
}

case ${1:-status} in
  status) status ;;
  bind)   [ $# -ge 2 ] || die "usage: bind BDF [driver]"; bind "$2" "${3:-vfio-pci}" ;;
  unbind) [ $# -ge 2 ] || die "usage: unbind BDF"; unbind "$2" ;;
  *) sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'; exit 1 ;;
esac
````

### scripts/set-kernel-cmdline.sh

````{.bash .listing}
#!/bin/sh
# set-kernel-cmdline.sh - add DPDK parameters to the kernel command line,
# for the bootloader this machine uses. Dry run unless --apply is given.
#
#   ./set-kernel-cmdline.sh                       show detected bootloader and commands
#   ./set-kernel-cmdline.sh --cpus 2-7 --hp1g 8   choose isolated CPUs and 1 GiB pages
#   ./set-kernel-cmdline.sh --housekeeping 0,8    CPUs left to the system (default 0-1)
#   sudo ./set-kernel-cmdline.sh --apply ...      really change the configuration
#
# Parameters produced (see the "Kernel command line" chapter):
#   default_hugepagesz=1G hugepagesz=1G hugepages=N   (or 2M pages with --hp2m)
#   intel_iommu=on iommu=pt                           (amd_iommu is on by default)
#   isolcpus=managed_irq,domain,<cpus> nohz_full=<cpus> rcu_nocbs=<cpus>
#   irqaffinity=<housekeeping cpus>
# Supported: grubby (Fedora/RHEL/SUSE BLS), /etc/default/grub (Debian/Ubuntu/
# Arch), systemd-boot + kernel-install (/etc/kernel/cmdline), kernelstub
# (Pop!_OS), Raspberry Pi (/boot/firmware/cmdline.txt), U-Boot extlinux.conf.
# A reboot is needed in every case.

set -eu
apply=0 cpus="" hk="0-1" hp1g=0 hp2m=0
while [ $# -gt 0 ]; do
  case $1 in
    --apply) apply=1 ;;
    --cpus) cpus=$2; shift ;;
    --housekeeping) hk=$2; shift ;;
    --hp1g) hp1g=$2; shift ;;
    --hp2m) hp2m=$2; shift ;;
    -h|--help) sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "unknown option $1" >&2; exit 1 ;;
  esac
  shift
done

ncpu=$(getconf _NPROCESSORS_ONLN)
[ -n "$cpus" ] || cpus="2-$((ncpu - 1))"          # keep 0-1 for the system
params=""
if [ "$hp1g" -gt 0 ]; then params="default_hugepagesz=1G hugepagesz=1G hugepages=$hp1g"
elif [ "$hp2m" -gt 0 ]; then params="hugepagesz=2M hugepages=$hp2m"
else params="default_hugepagesz=1G hugepagesz=1G hugepages=4"; fi
if grep -q GenuineIntel /proc/cpuinfo; then params="$params intel_iommu=on"; fi
case $(uname -m) in
  x86_64) params="$params iommu=pt" ;;
  aarch64) params="$params iommu.passthrough=1" ;;
esac
params="$params isolcpus=managed_irq,domain,$cpus nohz_full=$cpus rcu_nocbs=$cpus irqaffinity=$hk"

echo "parameters: $params"
run() { if [ $apply -eq 1 ]; then printf '+ %s\n' "$*"; sh -c "$*"; else printf 'would run: %s\n' "$*"; fi; }

if command -v grubby >/dev/null 2>&1; then
  echo "bootloader: GRUB with BootLoaderSpec entries (grubby)"
  run "grubby --update-kernel=ALL --args='$params'"
  echo "check: grubby --info=DEFAULT"
elif [ -f /etc/kernel/cmdline ] && command -v kernel-install >/dev/null 2>&1 && \
     command -v bootctl >/dev/null 2>&1 && bootctl is-installed >/dev/null 2>&1; then
  echo "bootloader: systemd-boot (kernel-install reads /etc/kernel/cmdline)"
  run "sed -i 's|\$| $params|' /etc/kernel/cmdline"
  run "kernel-install add \$(uname -r) /lib/modules/\$(uname -r)/vmlinuz"
  echo "UKI users: the command line is inside the UKI; rebuild it (ukify / dracut --uefi)"
elif command -v kernelstub >/dev/null 2>&1; then
  echo "bootloader: systemd-boot managed by kernelstub"
  for p in $params; do run "kernelstub -a '$p'"; done
elif [ -f /boot/firmware/cmdline.txt ]; then
  echo "bootloader: Raspberry Pi firmware (single line in cmdline.txt)"
  run "sed -i '1 s|\$| $params|' /boot/firmware/cmdline.txt"
elif [ -f /boot/extlinux/extlinux.conf ]; then
  echo "bootloader: U-Boot / extlinux (append line of each label)"
  run "sed -i 's|^\\([[:space:]]*append .*\\)|\\1 $params|' /boot/extlinux/extlinux.conf"
elif [ -f /etc/default/grub ]; then
  echo "bootloader: GRUB 2 (/etc/default/grub)"
  run "sed -i 's|^GRUB_CMDLINE_LINUX=\"\\(.*\\)\"|GRUB_CMDLINE_LINUX=\"\\1 $params\"|' /etc/default/grub"
  if command -v update-grub >/dev/null 2>&1; then run "update-grub"
  elif [ -d /sys/firmware/efi ] && [ -d /boot/efi/EFI ]; then run "grub2-mkconfig -o /boot/grub2/grub.cfg"
  else run "grub-mkconfig -o /boot/grub/grub.cfg"; fi
else
  echo "bootloader not recognized: add the parameters by hand"; exit 1
fi
[ $apply -eq 1 ] && echo "done: reboot, then check /proc/cmdline" || echo "(dry run: add --apply as root)"
````

### scripts/irq-affinity.sh

````{.bash .listing}
#!/bin/sh
# irq-affinity.sh - keep hardware interrupts off the DPDK cores.
#
#   sudo ./irq-affinity.sh 0-1        move every movable IRQ to CPUs 0-1
#   ./irq-affinity.sh                 show the current affinity of each IRQ
#
# Complements irqaffinity= on the command line (which only sets the
# default for IRQs requested later). Managed IRQs (NVMe, multi-queue NICs
# of the kernel) refuse the change: isolcpus=managed_irq handles them.
# If irqbalance runs, it would undo this: stop it, or set
# IRQBALANCE_BANNED_CPULIST=<dpdk cpus> in /etc/default/irqbalance
# (/etc/sysconfig/irqbalance on RHEL).

set -u
target=${1:-}
for d in /proc/irq/[0-9]*; do
  irq=${d##*/}
  name=$(grep -E "^ *$irq:" /proc/interrupts | awk '{print $NF}')
  cur=$(cat "$d/smp_affinity_list" 2>/dev/null) || continue
  if [ -n "$target" ]; then
    if echo "$target" > "$d/smp_affinity_list" 2>/dev/null; then
      printf 'irq %-4s %-24s %s -> %s\n' "$irq" "$name" "$cur" "$target"
    else
      printf 'irq %-4s %-24s %s (not movable)\n' "$irq" "$name" "$cur"
    fi
  else
    printf 'irq %-4s %-24s %s\n' "$irq" "$name" "$cur"
  fi
done
[ -n "$target" ] && echo "$target" > /proc/irq/default_smp_affinity 2>/dev/null || true
````

### scripts/run-testpmd.sh

````{.bash .listing}
#!/bin/sh
# run-testpmd.sh - common dpdk-testpmd invocations.
#
#   ./run-testpmd.sh io     BDF0 BDF1     forward port 0 <-> 1 unchanged (max rate)
#   ./run-testpmd.sh macswap BDF0         reflect packets back (swap MACs)
#   ./run-testpmd.sh rxonly BDF0          count and drop (receiver side of a test)
#   ./run-testpmd.sh txonly BDF0          generate 64-byte UDP frames
#   ./run-testpmd.sh vdev                 no NIC: two net_null ports, --no-huge
#   ./run-testpmd.sh shell  BDF0          interactive prompt (testpmd>)
#
# Environment: LCORES (default 2-3: 1 main + 1 forwarding core),
# RXQ/TXQ (queues per port, default 1), TESTPMD (binary, default dpdk-testpmd).
# Inside testpmd: "show port stats all", "show port xstats 0", "stop", "quit".

set -eu
TESTPMD=${TESTPMD:-dpdk-testpmd}
LCORES=${LCORES:-2-3}
RXQ=${RXQ:-1} TXQ=${TXQ:-1}
mode=${1:-help}; shift || true

allow=""
for b in "$@"; do allow="$allow -a $b"; done
common="-l $LCORES -n 4 $allow"
app="--rxq=$RXQ --txq=$TXQ --nb-cores=1 --rss-ip"

case $mode in
  io|macswap|rxonly|txonly|5tswap|icmpecho)
    # shellcheck disable=SC2086
    exec $TESTPMD $common -- $app --forward-mode="$mode" --auto-start --stats-period 1 ;;
  vdev)
    exec $TESTPMD -l "$LCORES" --no-huge -m 512 --no-pci --vdev=net_null0 --vdev=net_null1 \
         -- --forward-mode=io --auto-start --stats-period 1 ;;
  shell)
    # shellcheck disable=SC2086
    exec $TESTPMD $common -- $app -i ;;
  *) sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//' ;;
esac
````

### Container used for the tests

````{.dockerfile .listing}
# docker/Dockerfile - reproducible DPDK build and test environment.
#
#   docker build -t lab/dpdk:25.11 docker/
#   make docker-test            (builds the examples and runs them on virtual devices)
#
# DPDK is compiled from the release tarball with a reduced driver list so the
# image builds in a few minutes. Add drivers to ENABLE_DRIVERS as needed, or
# remove -Denable_drivers to build every driver whose dependencies are present.
FROM debian:trixie

RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends \
      build-essential meson ninja-build pkg-config python3 python3-pyelftools \
      libnuma-dev libpcap-dev libbsd-dev libelf-dev libjansson-dev libarchive-dev \
      libxdp-dev libbpf-dev ca-certificates curl xz-utils iproute2 procps kmod pciutils \
    && rm -rf /var/lib/apt/lists/*

ARG DPDK_VERSION=25.11
ARG ENABLE_DRIVERS=bus/pci,bus/vdev,mempool/ring,mempool/stack,net/null,net/ring,net/tap,net/af_packet,net/af_xdp,net/pcap,net/virtio,net/vhost,net/ixgbe,net/i40e,net/ice,net/iavf

WORKDIR /src
# Prefer the latest stable point release (x.y.1), fall back to the .0 tarball.
RUN (curl -fsSL "https://fast.dpdk.org/rel/dpdk-${DPDK_VERSION}.1.tar.xz" -o dpdk.tar.xz \
     || curl -fsSL "https://fast.dpdk.org/rel/dpdk-${DPDK_VERSION}.tar.xz" -o dpdk.tar.xz) \
    && tar xf dpdk.tar.xz && rm dpdk.tar.xz && mv dpdk* dpdk

RUN cd dpdk \
    && meson setup build -Dplatform=generic -Dbuildtype=release \
         -Denable_drivers="${ENABLE_DRIVERS}" -Dexamples=helloworld,skeleton,l2fwd \
    && ninja -C build \
    && ninja -C build install \
    && ldconfig \
    && echo "DPDK $(pkg-config --modversion libdpdk) installed"

# Toolchains for the C++23, Go and Rust examples (kept in a separate layer so
# that changing them does not rebuild DPDK). Debian 13: g++ 14, Go 1.24, Rust 1.85.
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends \
      g++ golang-go rustc cargo git \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
````

````{.bash .listing}
#!/bin/bash
# run-tests.sh - build every example and run it for a few seconds on
# virtual devices (net_null, net_pcap, net_tap): no NIC, no hugepages.
#
# Runs inside the lab/dpdk image (see Dockerfile); "make docker-test" does:
#   tar c . | docker run --rm -i --cap-add NET_ADMIN --device /dev/net/tun \
#       lab/dpdk:25.11 bash -c 'mkdir /w && tar x -C /w && /w/docker/run-tests.sh'
#
# A test passes when the program exits normally after SIGINT and its output
# contains the expected text. The summary lists PASS/FAIL per test.

set -u
cd "$(dirname "$0")/.." || exit 1
E="--no-huge -m 512 --no-pci --no-telemetry --log-level=*:warning"
PCAP=/tmp/test.pcap
P="--vdev=net_pcap0,rx_pcap=$PCAP,tx_pcap=/tmp/out0.pcap,infinite_rx=1"
P1="--vdev=net_pcap1,rx_pcap=$PCAP,tx_pcap=/tmp/out1.pcap"
pass=0 fail=0 results=""

# t NAME SECONDS EXPECTED-REGEX COMMAND...
t() {
  name=$1 secs=$2 expect=$3; shift 3
  out=$(timeout --foreground -s INT "$secs" "$@" 2>&1); rc=$?
  # 124 = killed by timeout; programs stop on SIGINT and return 0
  if { [ $rc -eq 0 ] || [ $rc -eq 124 ]; } && printf '%s' "$out" | grep -Eq "$expect"; then
    pass=$((pass + 1)); results="$results\n  PASS  $name"
  else
    fail=$((fail + 1)); results="$results\n  FAIL  $name (rc=$rc)"
    printf '%s\n' "----- $name output:" "$out" | tail -20
  fi
}

echo "== DPDK $(pkg-config --modversion libdpdk)"
# 200 rounds = 4800 frames: infinite_rx keeps the whole file in mbufs, so
# it must fit in the smallest pool of the examples (8191 mbufs).
python3 examples/python/make-test-pcap.py $PCAP --count 200 >/dev/null

echo "== build"
make -s -C examples/c 2>&1 | grep -E 'warning|error' && fail=$((fail + 1))
(cd examples/c && meson setup /tmp/mbuild >/dev/null && ninja -C /tmp/mbuild >/dev/null) \
  || { fail=$((fail + 1)); results="$results\n  FAIL  meson build"; }
make -s -C examples/cpp 2>&1 | grep -E 'warning|error' && fail=$((fail + 1))
(cd examples/go && CGO_CFLAGS_ALLOW=-mrtm go vet ./... && CGO_CFLAGS_ALLOW=-mrtm go build -o bin/ ./...) \
  || { fail=$((fail + 1)); results="$results\n  FAIL  go build"; }
(cd examples/rust && cargo build -q --release 2>&1 | grep -E '^(warning|error)') && fail=$((fail + 1))

C=examples/c
echo "== C"
t "c/01-hello-eal"      5 "hello from lcore +3"        $C/01-hello-eal -l 0-3 $E --vdev=net_null0
t "c/02-skeleton-fwd"   3 "port 1: rx [1-9]"           $C/02-skeleton-fwd -l 1 $E --vdev=net_null0 --vdev=net_null1
t "c/03-l2fwd-rss"      3 "total [0-9.]+ Mpps"         $C/03-l2fwd-rss -l 0-2 $E --vdev=net_null0 -- -x
t "c/04-pipeline-ring"  3 "tx [1-9][0-9]*"             $C/04-pipeline-ring -l 0-3 $E $P
t "c/05-udp-gen"        3 "Mpps"                       $C/05-udp-gen -l 1 $E --vdev=net_null0 -- -s 128 -r 1000000
t "c/06-flow-rules"     2 "installing flow rules"      $C/06-flow-rules -l 0 $E --vdev=net_null0
t "c/07-session-table"  3 "sessions: 23 active"        $C/07-session-table -l 1 $E $P
t "c/08-lpm-router"     3 "expected 2"                 $C/08-lpm-router -l 1 $E $P $P1
t "c/09-ring-bench"    60 "ping-pong"                  $C/09-ring-bench -l 1,2 $E
if [ -c /dev/net/tun ]; then
  t "c/10-exception-path" 3 "port 1: rx"               $C/10-exception-path -l 1 $E $P --vdev=net_tap0,iface=dpdk0
fi

echo "== C++23"
t "cpp/fwd"             3 "0x0806"                     examples/cpp/fwd -l 1 $E $P --vdev=net_null0
t "cpp/pipeline"        3 "top UDP destination ports"  examples/cpp/pipeline -l 0-2 $E $P

echo "== Go"
t "go/dpdk-fwd"         3 "Mpps"                       examples/go/bin/dpdk-fwd -l 1 $E --vdev=net_null0 --vdev=net_null1
t "go/dpdk-fwd -c"      3 "ipv4 tcp [1-9]"             examples/go/bin/dpdk-fwd -l 1 $E $P --vdev=net_null1 -- -c

echo "== Rust"
t "rust/fwd"            3 "Mpps"                       examples/rust/target/release/fwd -l 1 $E --vdev=net_null0 --vdev=net_null1
t "rust/flowstat"       3 "23 flows"                   examples/rust/target/release/flowstat -l 1 $E $P

echo "== telemetry clients (Go, Python) against a running forwarder"
T="--no-huge -m 512 --no-pci --log-level=*:warning --file-prefix=tt"
timeout -s INT 8 $C/03-l2fwd-rss -l 0-1 $T --vdev=net_null0 >/dev/null 2>&1 &
sleep 3
t "go/dpdk-telemetry"   3 '"/l2fwd/stats"'             examples/go/bin/dpdk-telemetry -p tt /l2fwd/stats
t "python/exporter"     3 'dpdk_port_rx_packets_total\{port="0"\} [1-9]' \
                          python3 examples/python/telemetry-exporter.py --prefix tt --once
wait

echo "== lint"
python3 -m py_compile examples/python/*.py docs/*.py && results="$results\n  PASS  python compile" \
  && pass=$((pass + 1))

printf '%b\n' "$results"
echo "== $pass passed, $fail failed"
[ $fail -eq 0 ]
````
