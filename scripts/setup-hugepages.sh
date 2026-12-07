#!/bin/sh
# setup-hugepages.sh - reserve hugepages at run time and mount hugetlbfs.
#
#   sudo ./setup-hugepages.sh -s 2M -n 1024            1024 x 2 MiB, spread by the kernel
#   sudo ./setup-hugepages.sh -s 1G -n 4 -N 0           4 x 1 GiB on NUMA node 0
#   sudo ./setup-hugepages.sh -s 2M -n 512 -N all       512 x 2 MiB on every node
#   sudo ./setup-hugepages.sh -c                        clear: release every page
#
# Run-time reservation can fail when memory is fragmented (1 GiB pages
# especially): the script prints how many pages were actually obtained.
# For a guaranteed reservation use the kernel command line instead:
#   default_hugepagesz=1G hugepagesz=1G hugepages=8
# Equivalent DPDK tool: dpdk-hugepages.py --pagesize 2M --setup 2G

set -eu
size=2M count=0 node="" clear=0 mnt=""
usage() { sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }
while getopts "s:n:N:m:ch" o; do
  case $o in
    s) size=$OPTARG ;; n) count=$OPTARG ;; N) node=$OPTARG ;; m) mnt=$OPTARG ;;
    c) clear=1 ;; h) usage 0 ;; *) usage 1 ;;
  esac
done
[ "$(id -u)" -eq 0 ] || { echo "run as root" >&2; exit 1; }

case $size in
  2M|2m|2048k|2048kB) kb=2048 ;;
  1G|1g|1048576k|1048576kB) kb=1048576 ;;
  16M) kb=16384 ;; 512M) kb=524288 ;;
  *) echo "unsupported size $size" >&2; exit 1 ;;
esac
dir=hugepages-${kb}kB
[ -d /sys/kernel/mm/hugepages/$dir ] || { echo "page size $size not supported by this CPU/kernel" >&2; exit 1; }

set_pages() { # file count
  echo "$2" > "$1"
  got=$(cat "$1")
  printf '%s: requested %s, got %s\n' "$1" "$2" "$got"
  [ "$got" -ge "$2" ] || echo "  -> not enough contiguous memory: reserve at boot instead" >&2
}

if [ $clear -eq 1 ]; then
  for f in /sys/kernel/mm/hugepages/hugepages-*/nr_hugepages; do echo 0 > "$f"; done
  rm -f /dev/hugepages/rtemap_* 2>/dev/null || true
  echo "all hugepages released"; exit 0
fi
[ "$count" -gt 0 ] || usage 1

case $node in
  "")  set_pages /sys/kernel/mm/hugepages/$dir/nr_hugepages "$count" ;;
  all) for n in /sys/devices/system/node/node[0-9]*; do set_pages "$n/hugepages/$dir/nr_hugepages" "$count"; done ;;
  *)   set_pages /sys/devices/system/node/node"$node"/hugepages/$dir/nr_hugepages "$count" ;;
esac

# Mount point: /dev/hugepages (systemd) serves the default size; other
# sizes need their own mount with pagesize=.
[ -n "$mnt" ] || mnt=/dev/hugepages; [ $kb -eq 1048576 ] && [ "$mnt" = /dev/hugepages ] && mnt=/dev/hugepages1G
if ! grep -qs " $mnt hugetlbfs " /proc/mounts; then
  mkdir -p "$mnt"
  mount -t hugetlbfs -o pagesize="$size" nodev "$mnt"
  echo "mounted hugetlbfs pagesize=$size on $mnt"
  echo "persist with /etc/fstab:  nodev $mnt hugetlbfs pagesize=$size 0 0"
fi
grep -E 'HugePages_(Total|Free)|Hugepagesize' /proc/meminfo
