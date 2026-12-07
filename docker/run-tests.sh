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
