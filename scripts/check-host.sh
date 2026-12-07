#!/bin/sh
# check-host.sh - read-only report of everything DPDK depends on.
#
#   ./check-host.sh            (root gives more detail: IOMMU groups, pagemap)
#
# Checks: kernel and boot command line, CPU flags, NUMA, hugepages, IOMMU,
# VFIO/UIO modules, isolated CPUs, network devices with their driver and
# NUMA node, and the kernel configuration options DPDK needs.
# Changes nothing.

# sysfs names are plain [0-9a-z:._-]: ls output is safe here.
# shellcheck disable=SC2012
set -u

ok()   { printf '  [ ok ] %s\n' "$*"; }
warn() { printf '  [warn] %s\n' "$*"; }
info() { printf '  [info] %s\n' "$*"; }
hdr()  { printf '\n== %s\n' "$*"; }

hdr "System"
info "kernel $(uname -r) on $(uname -m)"
if [ -r /etc/os-release ]; then
  # shellcheck disable=SC1091
  . /etc/os-release; info "distribution: ${PRETTY_NAME:-unknown}"
fi
cmdline=$(cat /proc/cmdline)
info "cmdline: $cmdline"

hdr "CPU"
flags=$(grep -m1 '^flags' /proc/cpuinfo 2>/dev/null || grep -m1 '^Features' /proc/cpuinfo)
for f in pse pdpe1gb sse4_2 avx2 avx512f constant_tsc nonstop_tsc rdtscp; do
  case " $flags " in
    *" $f "*) ok "cpu flag $f" ;;
    *) case $f in pdpe1gb|avx512f) info "cpu flag $f absent" ;; *) warn "cpu flag $f absent" ;; esac ;;
  esac
done
info "$(grep -c '^processor' /proc/cpuinfo) logical CPUs, $(ls -d /sys/devices/system/node/node[0-9]* 2>/dev/null | wc -l) NUMA node(s)"
for n in /sys/devices/system/node/node[0-9]*; do
  [ -d "$n" ] && info "$(basename "$n"): cpus $(cat "$n/cpulist")"
done

hdr "CPU isolation"
for f in isolated nohz_full; do
  v=$(cat /sys/devices/system/cpu/$f 2>/dev/null || true)
  case $v in *null*) v="" ;; esac
  if [ -n "$v" ]; then ok "$f: $v"; else info "$f: none"; fi
done
case $cmdline in *rcu_nocbs=*) ok "rcu_nocbs set" ;; *) info "rcu_nocbs not set" ;; esac
if systemctl is-active --quiet irqbalance 2>/dev/null; then
  info "irqbalance is running (set IRQBALANCE_BANNED_CPULIST or stop it on isolated CPUs)"
fi

hdr "Hugepages"
for d in /sys/kernel/mm/hugepages/hugepages-*; do
  [ -d "$d" ] || continue
  sz=${d##*-}
  printf '  [info] %-12s total %-6s free %-6s\n' "$sz" "$(cat "$d/nr_hugepages")" "$(cat "$d/free_hugepages")"
  for n in /sys/devices/system/node/node[0-9]*; do
    f=$n/hugepages/$(basename "$d")/nr_hugepages
    [ -r "$f" ] && printf '         %-12s %s: %s\n' "" "$(basename "$n")" "$(cat "$f")"
  done
done
total=$(cat /sys/kernel/mm/hugepages/hugepages-*/nr_hugepages 2>/dev/null | awk '{s+=$1} END {print s+0}')
if [ "$total" -gt 0 ]; then ok "hugepages reserved"; else warn "no hugepage reserved (DPDK needs --no-huge or --in-memory with a reservation)"; fi
if grep -qs hugetlbfs /proc/mounts; then
  grep hugetlbfs /proc/mounts | while read -r _ mnt _ opts _; do ok "hugetlbfs mounted on $mnt ($opts)"; done
else
  warn "no hugetlbfs mount (needed for multi-process; not for --in-memory)"
fi
thp=$(cat /sys/kernel/mm/transparent_hugepage/enabled 2>/dev/null || echo n/a)
info "transparent hugepages: $thp"

hdr "IOMMU / VFIO"
ngroups=$(ls /sys/kernel/iommu_groups 2>/dev/null | wc -l)
if [ "$ngroups" -gt 0 ]; then ok "IOMMU active ($ngroups groups)"; else warn "IOMMU not active: VFIO needs it (or noiommu mode, unsafe)"; fi
case $cmdline in *iommu=pt*|*iommu.passthrough=1*) ok "IOMMU passthrough for host devices" ;; *) info "iommu=pt not set (fine; pt lowers the cost for kernel drivers)" ;; esac
for m in vfio vfio_pci vfio_iommu_type1 uio uio_pci_generic igb_uio; do
  if [ -d /sys/module/$m ]; then ok "module $m loaded"; else info "module $m not loaded (or built in without parameters)"; fi
done
[ -c /dev/vfio/vfio ] && ok "/dev/vfio/vfio present"
v=$(cat /sys/module/vfio/parameters/enable_unsafe_noiommu_mode 2>/dev/null || true)
[ "$v" = "Y" ] && warn "VFIO no-IOMMU mode is ON (no DMA isolation)"
[ -c /dev/iommu ] && info "/dev/iommu present (iommufd)"

hdr "Network devices (PCI class 0x02)"
for d in /sys/bus/pci/devices/*; do
  class=$(cat "$d/class")
  case $class in 0x02*) ;; *) continue ;; esac
  bdf=$(basename "$d")
  drv=$(basename "$(readlink "$d/driver" 2>/dev/null)" 2>/dev/null)
  numa=$(cat "$d/numa_node" 2>/dev/null)
  ids="$(cut -c3- "$d/vendor"):$(cut -c3- "$d/device")"
  ifs=$(ls "$d/net" 2>/dev/null | tr '\n' ' ')
  grp=$(basename "$(readlink "$d/iommu_group" 2>/dev/null)" 2>/dev/null)
  width=$(cat "$d/current_link_width" 2>/dev/null); speed=$(cat "$d/current_link_speed" 2>/dev/null)
  printf '  [info] %s %s driver=%s numa=%s iommu_group=%s pcie=x%s %s if=%s\n' \
    "$bdf" "$ids" "${drv:-none}" "$numa" "${grp:--}" "${width:-?}" "${speed:-?}" "${ifs:--}"
done

hdr "Kernel configuration"
here=$(cd "$(dirname "$0")" && pwd)
if [ -x "$here/check-kconfig.sh" ]; then "$here/check-kconfig.sh" --quiet || true; fi
echo
