#!/bin/sh
# irq-affinity.sh - keep hardware interrupts off the DPDK cores.
#
#   sudo ./irq-affinity.sh 0-1        move every movable IRQ to CPUs 0-1
#   ./irq-affinity.sh                 show the current affinity of each IRQ
#
# Complements irqaffinity= on the command line (which only sets the
# default for IRQs requested later). Managed IRQs (NVMe, multi-queue NICs
# of the kernel) refuse the change: isolcpus=managed_irq handles them.
# If irqbalance runs, it would undo this: stop it, or set
# IRQBALANCE_BANNED_CPULIST=<dpdk cpus> in /etc/default/irqbalance
# (/etc/sysconfig/irqbalance on RHEL).

set -u
target=${1:-}
for d in /proc/irq/[0-9]*; do
  irq=${d##*/}
  name=$(grep -E "^ *$irq:" /proc/interrupts | awk '{print $NF}')
  cur=$(cat "$d/smp_affinity_list" 2>/dev/null) || continue
  if [ -n "$target" ]; then
    if echo "$target" > "$d/smp_affinity_list" 2>/dev/null; then
      printf 'irq %-4s %-24s %s -> %s\n' "$irq" "$name" "$cur" "$target"
    else
      printf 'irq %-4s %-24s %s (not movable)\n' "$irq" "$name" "$cur"
    fi
  else
    printf 'irq %-4s %-24s %s\n' "$irq" "$name" "$cur"
  fi
done
[ -n "$target" ] && echo "$target" > /proc/irq/default_smp_affinity 2>/dev/null || true
