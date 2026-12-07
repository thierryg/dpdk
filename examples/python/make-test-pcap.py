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
