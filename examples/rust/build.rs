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
