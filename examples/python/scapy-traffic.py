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
