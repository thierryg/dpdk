#!/bin/sh
# bind-nic.sh - move a PCI NIC between its kernel driver and vfio-pci,
# with sysfs only (what dpdk-devbind.py does, step by step).
#
#   sudo ./bind-nic.sh status                    list Ethernet devices and drivers
#   sudo ./bind-nic.sh bind   0000:01:00.0       -> vfio-pci (default)
#   sudo ./bind-nic.sh bind   0000:01:00.0 uio_pci_generic
#   sudo ./bind-nic.sh unbind 0000:01:00.0       back to the kernel driver
#
# Safety: refuses to bind a device whose interface is UP or holds a route
# (you would cut your own SSH session); set FORCE=1 to override.
# The original driver is remembered in /run/bind-nic/<bdf>.
#
# Mechanism (kernel >= 3.16):
#   echo vfio-pci > /sys/bus/pci/devices/<bdf>/driver_override
#   echo <bdf>    > /sys/bus/pci/devices/<bdf>/driver/unbind
#   echo <bdf>    > /sys/bus/pci/drivers_probe
# driver_override makes the binding stick to this device only (new_id
# would grab every device with the same vendor:device ID).

# sysfs names are plain [0-9a-z:._-]: ls output is safe here.
# shellcheck disable=SC2012
set -eu
state=/run/bind-nic
sysdev=/sys/bus/pci/devices

die() { echo "bind-nic.sh: $*" >&2; exit 1; }
cur_driver() { basename "$(readlink "$sysdev/$1/driver" 2>/dev/null)" 2>/dev/null || true; }

status() {
  printf '%-14s %-11s %-16s %-6s %s\n' BDF ID DRIVER NUMA INTERFACE
  for d in "$sysdev"/*; do
    case $(cat "$d/class") in 0x02*) ;; *) continue ;; esac
    b=$(basename "$d")
    printf '%-14s %-11s %-16s %-6s %s\n' "$b" \
      "$(cut -c3- "$d/vendor"):$(cut -c3- "$d/device")" "$(cur_driver "$b")" \
      "$(cat "$d/numa_node")" "$(ls "$d/net" 2>/dev/null | tr '\n' ' ')"
  done
}

bind() { # bdf driver
  bdf=$1 drv=${2:-vfio-pci}
  [ -d "$sysdev/$bdf" ] || die "no PCI device $bdf"
  for n in "$sysdev/$bdf"/net/*; do
    [ -e "$n" ] || continue
    ifc=${n##*/}
    if [ "${FORCE:-0}" != 1 ]; then
      ip -o link show "$ifc" | grep -q 'state UP' && die "$ifc is UP: 'ip link set $ifc down' first (or FORCE=1)"
      [ -z "$(ip -o route show dev "$ifc" 2>/dev/null)" ] || die "$ifc has routes (or FORCE=1)"
    fi
  done
  case $drv in
    vfio-pci) modprobe vfio-pci
              [ -n "$(ls /sys/kernel/iommu_groups 2>/dev/null)" ] || \
                [ "$(cat /sys/module/vfio/parameters/enable_unsafe_noiommu_mode 2>/dev/null)" = Y ] || \
                die "no IOMMU: enable it (intel_iommu=on) or use vfio no-IOMMU mode" ;;
    *) modprobe "$drv" ;;
  esac
  old=$(cur_driver "$bdf")
  [ "$old" = "$drv" ] && { echo "$bdf already bound to $drv"; return; }
  mkdir -p "$state"; [ -n "$old" ] && echo "$old" > "$state/$bdf"
  echo "$drv" > "$sysdev/$bdf/driver_override"
  [ -n "$old" ] && echo "$bdf" > "$sysdev/$bdf/driver/unbind"
  echo "$bdf" > /sys/bus/pci/drivers_probe
  echo "$bdf: ${old:-none} -> $(cur_driver "$bdf")"
  if [ "$drv" = vfio-pci ]; then
    g=$(basename "$(readlink "$sysdev/$bdf/iommu_group")")
    echo "IOMMU group $g: $(ls "$sysdev/$bdf/iommu_group/devices" | tr '\n' ' ')"
    echo "(every device of the group must be bound to vfio-pci or unbound)"
  fi
}

unbind() { # bdf
  bdf=$1
  [ -d "$sysdev/$bdf" ] || die "no PCI device $bdf"
  orig=$(cat "$state/$bdf" 2>/dev/null || true)
  [ -n "$(cur_driver "$bdf")" ] && echo "$bdf" > "$sysdev/$bdf/driver/unbind"
  echo "" > "$sysdev/$bdf/driver_override"      # clear the override
  echo "$bdf" > /sys/bus/pci/drivers_probe        # kernel picks its driver
  rm -f "$state/$bdf"
  echo "$bdf: -> $(cur_driver "$bdf") ${orig:+(was $orig)}"
}

case ${1:-status} in
  status) status ;;
  bind)   [ $# -ge 2 ] || die "usage: bind BDF [driver]"; bind "$2" "${3:-vfio-pci}" ;;
  unbind) [ $# -ge 2 ] || die "usage: unbind BDF"; unbind "$2" ;;
  *) sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'; exit 1 ;;
esac
