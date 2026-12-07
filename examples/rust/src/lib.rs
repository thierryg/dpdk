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
