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
