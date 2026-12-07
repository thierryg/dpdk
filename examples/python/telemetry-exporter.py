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
