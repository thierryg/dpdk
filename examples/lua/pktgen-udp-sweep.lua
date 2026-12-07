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
