#!/bin/sh
# run-testpmd.sh - common dpdk-testpmd invocations.
#
#   ./run-testpmd.sh io     BDF0 BDF1     forward port 0 <-> 1 unchanged (max rate)
#   ./run-testpmd.sh macswap BDF0         reflect packets back (swap MACs)
#   ./run-testpmd.sh rxonly BDF0          count and drop (receiver side of a test)
#   ./run-testpmd.sh txonly BDF0          generate 64-byte UDP frames
#   ./run-testpmd.sh vdev                 no NIC: two net_null ports, --no-huge
#   ./run-testpmd.sh shell  BDF0          interactive prompt (testpmd>)
#
# Environment: LCORES (default 2-3: 1 main + 1 forwarding core),
# RXQ/TXQ (queues per port, default 1), TESTPMD (binary, default dpdk-testpmd).
# Inside testpmd: "show port stats all", "show port xstats 0", "stop", "quit".

set -eu
TESTPMD=${TESTPMD:-dpdk-testpmd}
LCORES=${LCORES:-2-3}
RXQ=${RXQ:-1} TXQ=${TXQ:-1}
mode=${1:-help}; shift || true

allow=""
for b in "$@"; do allow="$allow -a $b"; done
common="-l $LCORES -n 4 $allow"
app="--rxq=$RXQ --txq=$TXQ --nb-cores=1 --rss-ip"

case $mode in
  io|macswap|rxonly|txonly|5tswap|icmpecho)
    # shellcheck disable=SC2086
    exec $TESTPMD $common -- $app --forward-mode="$mode" --auto-start --stats-period 1 ;;
  vdev)
    exec $TESTPMD -l "$LCORES" --no-huge -m 512 --no-pci --vdev=net_null0 --vdev=net_null1 \
         -- --forward-mode=io --auto-start --stats-period 1 ;;
  shell)
    # shellcheck disable=SC2086
    exec $TESTPMD $common -- $app -i ;;
  *) sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//' ;;
esac
