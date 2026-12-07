#!/usr/bin/env python3
"""mkillust.py - draw the data-driven illustrations of the DPDK document.

Every figure is computed from the numbers it shows (line rate, latencies,
TLB sizes, structure sizes), so the drawing and the text cannot disagree.
Standard library only; writes SVG files.

Usage: mkillust.py OUTPUT_DIR
"""
import math
import os
import sys
from html import escape

FONT = "DejaVu Sans, Liberation Sans, Arial, sans-serif"
BLUE, DBLUE, ORANGE, RED, GREEN, GREY, PURPLE = (
    "#4a6fa5", "#2c4a75", "#d9822b", "#c0392b", "#4a8a4a", "#8a8f98", "#7a5aa5")


class Svg:
    def __init__(self, w, h, title):
        self.w, self.h, self.items = w, h, []
        self.title = title

    def rect(self, x, y, w, h, fill, stroke="none", rx=0, sw=1, extra=""):
        self.items.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" '
                          f'rx="{rx}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" {extra}/>')

    def line(self, x1, y1, x2, y2, stroke=GREY, sw=1, dash=None, arrow=False):
        d = f' stroke-dasharray="{dash}"' if dash else ""
        m = ' marker-end="url(#a)"' if arrow else ""
        self.items.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" '
                          f'stroke="{stroke}" stroke-width="{sw}"{d}{m}/>')

    def text(self, x, y, s, size=11, anchor="start", fill="#1d1d1f", weight="normal", style="normal"):
        self.items.append(f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" text-anchor="{anchor}" '
                          f'fill="{fill}" font-weight="{weight}" font-style="{style}">{escape(s)}</text>')

    def raw(self, s):
        self.items.append(s)

    def save(self, path):
        with open(path, "w", encoding="utf-8") as f:
            f.write(f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" '
                    f'viewBox="0 0 {self.w} {self.h}" font-family="{FONT}">\n')
            f.write(f"<title>{escape(self.title)}</title>\n")
            f.write('<defs><marker id="a" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" '
                    'markerHeight="7" orient="auto"><path d="M0,0 L10,5 L0,10 z" fill="#555"/></marker></defs>\n')
            f.write(f'<rect width="{self.w}" height="{self.h}" fill="white"/>\n')
            f.write("\n".join(self.items))
            f.write("\n</svg>\n")


# --------------------------------------------------------------------------
def line_rate(out):
    """Packet budget at line rate for 64-byte frames, log scale."""
    speeds = [1, 10, 25, 40, 100, 200, 400, 800]          # Gbit/s
    wire_bits = (64 + 20) * 8                              # +preamble/SFD 8 +IFG 12
    rows = [(g, wire_bits / g, g * 1e9 / wire_bits / 1e6) for g in speeds]   # ns, Mpps
    refs = [(1.0, "L1 hit ~1 ns", GREEN), (15, "L3 hit ~15 ns", GREEN),
            (90, "local DRAM ~90 ns", ORANGE), (200, "syscall + copy ~200 ns", RED),
            (1500, "context switch ~1.5 us", RED)]
    W, H, left, top, bh, gap = 1000, 470, 120, 50, 34, 12
    s = Svg(W, H, "Time budget per 64-byte packet at line rate")
    lo, hi = 0.5, 3000.0
    plot_w = W - left - 40

    def x(ns):
        return left + plot_w * (math.log10(ns) - math.log10(lo)) / (math.log10(hi) - math.log10(lo))

    s.text(left, 26, "Time available per 64-byte frame (84 bytes on the wire) - log scale",
           13, weight="bold", fill=DBLUE)
    for dec in [1, 10, 100, 1000]:
        s.line(x(dec), top - 6, x(dec), top + len(rows) * (bh + gap), "#dde3ea")
        s.text(x(dec), top + len(rows) * (bh + gap) + 14, f"{dec} ns", 10, "middle", GREY)
    ybase = top + len(rows) * (bh + gap) + 30
    for k, (ns, label, col) in enumerate(refs):
        s.line(x(ns), top - 10, x(ns), ybase - 8, col, 1.4, "5,3")
        s.text(x(ns) + 4, ybase + (k % 2) * 14, label, 10, "start", col)
    for i, (g, ns, mpps) in enumerate(rows):
        y = top + i * (bh + gap)
        s.text(left - 10, y + bh / 2 + 4, f"{g} GbE", 12, "end", weight="bold")
        s.rect(left, y, x(ns) - left, bh, BLUE, rx=3)
        label = f"{ns:.2f} ns   {mpps:.2f} Mpps"
        if x(ns) - left > 190:
            s.text(x(ns) - 8, y + bh / 2 + 4, label, 11, "end", "white", "bold")
        else:
            s.text(x(ns) + 8, y + bh / 2 + 4, label, 11, "start", DBLUE, "bold")
    s.save(os.path.join(out, "ill-line-rate.svg"))


def latency_ladder(out):
    """Orders of magnitude of the costs a packet path can pay."""
    items = [
        ("register / L1 cache hit", 1, GREEN),
        ("L2 cache hit", 4, GREEN),
        ("L3 cache hit (same socket)", 15, GREEN),
        ("TLB miss + page walk (4 KiB pages)", 30, ORANGE),
        ("DRAM, local NUMA node", 90, ORANGE),
        ("DRAM, remote NUMA node (+30..100 %)", 140, ORANGE),
        ("system call (entry + exit)", 100, RED),
        ("sendto() of one UDP packet (slide 126)", 950, RED),
        ("MMIO read of a NIC register over PCIe", 800, RED),
        ("context switch", 1500, RED),
        ("hardware interrupt + softirq + wakeup", 4000, RED),
    ]
    W, H, left, top, bh = 1000, 520, 330, 50, 30
    s = Svg(W, H, "Latency ladder")
    lo, hi = 0.5, 10000.0
    pw = W - left - 30

    def x(ns):
        return left + pw * (math.log10(ns) - math.log10(lo)) / (math.log10(hi) - math.log10(lo))

    s.text(20, 26, "Order of magnitude of each cost (typical 2020s x86 server, ns, log scale)",
           13, weight="bold", fill=DBLUE)
    yend = top + len(items) * (bh + 9)
    for dec in [1, 10, 100, 1000, 10000]:
        s.line(x(dec), top - 6, x(dec), yend, "#dde3ea")
        s.text(x(dec), yend + 15, f"{dec} ns" if dec < 1000 else f"{dec // 1000} us", 10, "middle", GREY)
    budget = 6.72
    s.line(x(budget), top - 12, x(budget), yend, BLUE, 2, "6,3")
    s.text(x(budget) + 5, top - 16, "budget per packet at 100 GbE (6.7 ns)", 10, "start", BLUE, "bold")
    for i, (label, ns, col) in enumerate(items):
        y = top + i * (bh + 9)
        s.text(left - 10, y + bh / 2 + 4, label, 11, "end")
        s.rect(left, y, x(ns) - left, bh, col, rx=3, extra='fill-opacity="0.85"')
        s.text(x(ns) + 6, y + bh / 2 + 4, f"~{ns} ns", 10, "start", "#333")
    s.text(20, H - 12, "Values are orders of magnitude; measure on your platform "
           "(09-ring-bench, perf stat, lmbench lat_mem_rd).", 10, style="italic", fill=GREY)
    s.save(os.path.join(out, "ill-latency-ladder.svg"))


def tlb_reach(out):
    """Memory covered by the TLB for each page size (example core)."""
    # Example: a Skylake-SP / Ice Lake class core (see cpuid -1 | grep -i tlb).
    l1 = [("4 KiB", 64, 4 << 10), ("2 MiB", 32, 2 << 20), ("1 GiB", 4, 1 << 30)]
    l2 = [("4 KiB", 1536, 4 << 10), ("2 MiB", 1536, 2 << 20), ("1 GiB", 16, 1 << 30)]
    W, H, left, top = 1000, 380, 150, 70
    s = Svg(W, H, "TLB reach per page size")
    lo, hi = 2 ** 18, 2 ** 36
    pw = W - left - 40

    def x(b):
        return left + pw * (math.log2(b) - math.log2(lo)) / (math.log2(hi) - math.log2(lo))

    def human(b):
        for unit, n in (("GiB", 1 << 30), ("MiB", 1 << 20), ("KiB", 1 << 10)):
            if b >= n:
                return f"{b / n:g} {unit}"
        return f"{b} B"

    s.text(20, 26, "TLB reach = entries x page size (example core: L1 dTLB and shared L2 STLB)",
           13, weight="bold", fill=DBLUE)
    s.text(20, 44, "The packet buffers of one 100 GbE port (e.g. 64 Ki mbufs x 2.2 KiB = 140 MiB) "
           "only fit in the reach of 2 MiB or 1 GiB pages.", 11, fill="#333")
    y = top
    for name, table in (("L1 dTLB", l1), ("L2 STLB", l2)):
        for size, entries, page in table:
            reach = entries * page
            s.text(left - 10, y + 17, f"{name} {size}", 11, "end")
            s.rect(left, y, x(reach) - left, 24, BLUE if page == 4096 else (GREEN if page == 2 << 20 else PURPLE), rx=3)
            s.text(x(reach) + 6, y + 17, f"{entries} entries -> {human(reach)}", 11, "start", "#222")
            y += 32
        y += 12
    mb = 140 << 20
    s.line(x(mb), top - 8, x(mb), y - 6, RED, 2, "6,3")
    s.text(x(mb) + 5, y + 6, "140 MiB working set", 10, "start", RED, "bold")
    for p in (20, 24, 30, 34):
        s.text(x(2 ** p), H - 14, human(2 ** p), 10, "middle", GREY)
    s.save(os.path.join(out, "ill-tlb-reach.svg"))


def ring_states(out):
    """rte_ring single-producer enqueue in three steps (slides 138-140)."""
    W, H = 1000, 430
    s = Svg(W, H, "rte_ring single-producer enqueue")
    slots, cw, ch, x0 = 10, 60, 34, 160
    steps = [
        ("1. reserve: prod_next = prod_head + 2 (local copy, nothing visible yet)",
         {"cons_tail": 1, "prod_head": 5, "prod_next": 7, "prod_tail": 5}, set()),
        ("2. prod_head = prod_next, then copy the 2 object pointers into slots 5-6",
         {"cons_tail": 1, "prod_head": 7, "prod_tail": 5}, {5, 6}),
        ("3. publish: prod_tail = prod_head (store-release) -> consumers see 2 more objects",
         {"cons_tail": 1, "prod_head": 7, "prod_tail": 7}, set()),
    ]
    s.text(20, 24, "rte_ring enqueue (single producer): reserve -> copy -> publish", 13,
           weight="bold", fill=DBLUE)
    for k, (title, ptr, writing) in enumerate(steps):
        y = 60 + k * 125
        s.text(20, y, title, 11, weight="bold")
        for i in range(slots):
            used = ptr["cons_tail"] <= i < ptr["prod_tail"]
            col = "#e74c3c" if used else ("#f1c40f" if i in writing or
                                          (ptr["prod_tail"] <= i < ptr["prod_head"]) else "#7bc67b")
            s.rect(x0 + i * cw, y + 20, cw - 4, ch, col, "#555", 2)
            s.text(x0 + i * cw + cw / 2 - 2, y + 20 + ch / 2 + 4, f"{i}", 10, "middle", "#222")
        above = {"prod_next": 0, "prod_head": 1}
        for name, idx in ptr.items():
            px = x0 + idx * cw - 2
            if name in above:
                yy = y + 14 - above[name] * 0
                s.line(px, yy - 2, px, y + 18, DBLUE, 1.4, arrow=True)
                s.text(px + (4 if name == "prod_next" else -4), yy - 4, name, 10,
                       "start" if name == "prod_next" else "end", DBLUE)
            else:
                yy = y + 20 + ch + 26 + (10 if name == "prod_tail" else 0)
                s.line(px, yy - 10, px, y + 20 + ch + 2, DBLUE, 1.4, arrow=True)
                s.text(px, yy + 2, name, 10, "middle", DBLUE)
    lx = x0 + slots * cw + 20
    for i, (col, lab) in enumerate((("#e74c3c", "object (visible)"), ("#f1c40f", "reserved, being written"),
                                    ("#7bc67b", "free slot"))):
        s.rect(lx, 80 + i * 26, 18, 18, col, "#555")
        s.text(lx + 26, 94 + i * 26, lab, 11)
    s.text(lx, 180, "Multi-producer: step 1 is a", 10, fill="#333")
    s.text(lx, 194, "compare-and-swap on prod_head;", 10, fill="#333")
    s.text(lx, 208, "step 3 waits until prod_tail", 10, fill="#333")
    s.text(lx, 222, "reaches its own old head", 10, fill="#333")
    s.text(lx, 236, "(publication in order).", 10, fill="#333")
    s.save(os.path.join(out, "ill-ring-states.svg"))


def descriptor_ring(out):
    """RX descriptor ring with head/tail ownership (slides 144-147)."""
    W, H = 1000, 420
    s = Svg(W, H, "RX descriptor ring ownership")
    cx, cy, r1, r2, n = 300, 215, 150, 95, 16
    head, tail = 3, 12          # NIC writes from head; software refills up to tail
    s.text(20, 26, "RX descriptor ring: who owns which descriptor", 13, weight="bold", fill=DBLUE)
    for i in range(n):
        a0 = 2 * math.pi * i / n - math.pi / 2
        a1 = 2 * math.pi * (i + 1) / n - math.pi / 2
        hw = head <= i < tail
        col = "#f0a35e" if hw else "#7fb3e0"
        p = [(cx + r1 * math.cos(a0), cy + r1 * math.sin(a0)), (cx + r1 * math.cos(a1), cy + r1 * math.sin(a1)),
             (cx + r2 * math.cos(a1), cy + r2 * math.sin(a1)), (cx + r2 * math.cos(a0), cy + r2 * math.sin(a0))]
        d = (f"M{p[0][0]:.1f},{p[0][1]:.1f} A{r1},{r1} 0 0 1 {p[1][0]:.1f},{p[1][1]:.1f} "
             f"L{p[2][0]:.1f},{p[2][1]:.1f} A{r2},{r2} 0 0 0 {p[3][0]:.1f},{p[3][1]:.1f} z")
        s.raw(f'<path d="{d}" fill="{col}" stroke="white" stroke-width="2"/>')
        am = (a0 + a1) / 2
        s.text(cx + (r1 + r2) / 2 * math.cos(am), cy + (r1 + r2) / 2 * math.sin(am) + 4, str(i), 10, "middle")
    for idx, name in ((head, "RDH (head): next descriptor the NIC fills"),
                      (tail, "RDT (tail): written by the PMD after refilling")):
        a = 2 * math.pi * idx / n - math.pi / 2
        x1, y1 = cx + (r1 + 6) * math.cos(a), cy + (r1 + 6) * math.sin(a)
        x2, y2 = cx + (r1 + 40) * math.cos(a), cy + (r1 + 40) * math.sin(a)
        s.line(x2, y2, x1, y1, RED, 2, arrow=True)
        s.text(x2 + (6 if math.cos(a) >= 0 else -6), y2 + 4, name.split(":")[0], 11,
               "start" if math.cos(a) >= 0 else "end", RED, "bold")
    s.text(cx, cy - 4, "ring of", 11, "middle", GREY)
    s.text(cx, cy + 12, f"{n} descriptors", 11, "middle", GREY)
    lx = 590
    rows = [
        ("#f0a35e", "owned by the NIC: empty buffer addresses, waiting for packets"),
        ("#7fb3e0", "owned by software: done (DD bit set) or not yet refilled"),
    ]
    for i, (col, lab) in enumerate(rows):
        s.rect(lx, 70 + i * 28, 18, 18, col)
        s.text(lx + 28, 84 + i * 28, lab, 11)
    steps = [
        "rte_eth_rx_burst() on this ring:",
        "1. read descriptors from the last position; stop at the first",
        "   one without the DD (descriptor done) bit",
        "2. for each done descriptor: the mbuf already holds the packet",
        "   (DMA); copy length, RSS hash, VLAN, checksum flags into it",
        "3. put a fresh mbuf from the mempool in the descriptor",
        "4. every rx_free_thresh descriptors: one MMIO write of RDT",
        "   (gives the refilled descriptors back to the NIC)",
        "No interrupt, no system call: steps 1-3 touch only host memory.",
    ]
    for i, t in enumerate(steps):
        s.text(lx, 150 + i * 20, t, 11, weight="bold" if i in (0, 8) else "normal",
               fill=DBLUE if i in (0, 8) else "#222")
    s.text(lx, 150 + len(steps) * 20 + 10,
           "Register names: Intel 82599 (ixgbe): RDH/RDT, TDH/TDT; other NICs differ.",
           10, style="italic", fill=GREY)
    s.save(os.path.join(out, "ill-descriptor-ring.svg"))


def mbuf_layout(out):
    """Memory layout of one packet mbuf from rte_pktmbuf_pool_create()."""
    W, H = 1000, 330
    s = Svg(W, H, "rte_mbuf layout")
    # (name, bytes, drawn width, color, note) - drawn widths are not to scale
    parts = [("struct rte_mbuf", 128, 170, "#c5d3e8", "metadata, 2 cache lines"),
             ("priv area", 0, 70, "#e8d7f1", "priv_size (0 here)"),
             ("headroom", 128, 130, "#fde3c4", "RTE_PKTMBUF_HEADROOM"),
             ("packet data", 1518, 370, "#cfe8cf", "data_len bytes (e.g. 1518)"),
             ("tailroom", 2048 - 1518, 180, "#eeeeee", "rest of the data room")]
    x0, y0, h = 40, 90, 60
    s.text(20, 26, "One mbuf of a pool created with RTE_MBUF_DEFAULT_BUF_SIZE "
           "(2048 + 128 = 2176 bytes of buffer) - not to scale", 13, weight="bold", fill=DBLUE)
    x = x0
    pos = {}
    for k, (name, size, ww, col, note) in enumerate(parts):
        s.rect(x, y0, ww, h, col, "#666")
        s.text(x + ww / 2, y0 + h / 2 + 4, name, 12, "middle", weight="bold")
        s.text(x + ww / 2, y0 + h + 16, f"{size} B", 10, "middle", GREY)
        s.text(x + ww / 2, y0 - 8 - (k % 2) * 14, note, 10, "middle", "#333")
        pos[name] = x
        x += ww
    end = x
    bx = pos["headroom"]
    dx = pos["packet data"]
    tx = pos["tailroom"]
    for (xx, label, row) in ((bx, "buf_addr (buf_iova for the NIC)", 0),
                             (dx, "buf_addr + data_off = rte_pktmbuf_mtod(m)", 1),
                             (tx, "rte_pktmbuf_append() grows data here", 2)):
        yy = y0 + h + 40 + row * 30
        s.line(xx, yy - 6, xx, y0 + h + 2, RED, 1.3, arrow=True)
        s.text(xx + 6, yy + 2, label, 11, "start", RED)
    s.line(bx, y0 + h + 140, end, y0 + h + 140, DBLUE, 1.3)
    s.text((bx + end) / 2, y0 + h + 156, "buf_len = 2176 = headroom + data room; data_off = 128 at allocation; "
           "rte_pktmbuf_prepend() takes from the headroom", 11, "middle", DBLUE)
    s.save(os.path.join(out, "ill-mbuf-layout.svg"))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for f in (line_rate, latency_ladder, tlb_reach, ring_states, descriptor_ring, mbuf_layout):
        f(out)


if __name__ == "__main__":
    main()
