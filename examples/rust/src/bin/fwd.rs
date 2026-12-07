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
