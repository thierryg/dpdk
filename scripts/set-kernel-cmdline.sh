#!/bin/sh
# set-kernel-cmdline.sh - add DPDK parameters to the kernel command line,
# for the bootloader this machine uses. Dry run unless --apply is given.
#
#   ./set-kernel-cmdline.sh                       show detected bootloader and commands
#   ./set-kernel-cmdline.sh --cpus 2-7 --hp1g 8   choose isolated CPUs and 1 GiB pages
#   ./set-kernel-cmdline.sh --housekeeping 0,8    CPUs left to the system (default 0-1)
#   sudo ./set-kernel-cmdline.sh --apply ...      really change the configuration
#
# Parameters produced (see the "Kernel command line" chapter):
#   default_hugepagesz=1G hugepagesz=1G hugepages=N   (or 2M pages with --hp2m)
#   intel_iommu=on iommu=pt                           (amd_iommu is on by default)
#   isolcpus=managed_irq,domain,<cpus> nohz_full=<cpus> rcu_nocbs=<cpus>
#   irqaffinity=<housekeeping cpus>
# Supported: grubby (Fedora/RHEL/SUSE BLS), /etc/default/grub (Debian/Ubuntu/
# Arch), systemd-boot + kernel-install (/etc/kernel/cmdline), kernelstub
# (Pop!_OS), Raspberry Pi (/boot/firmware/cmdline.txt), U-Boot extlinux.conf.
# A reboot is needed in every case.

set -eu
apply=0 cpus="" hk="0-1" hp1g=0 hp2m=0
while [ $# -gt 0 ]; do
  case $1 in
    --apply) apply=1 ;;
    --cpus) cpus=$2; shift ;;
    --housekeeping) hk=$2; shift ;;
    --hp1g) hp1g=$2; shift ;;
    --hp2m) hp2m=$2; shift ;;
    -h|--help) sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "unknown option $1" >&2; exit 1 ;;
  esac
  shift
done

ncpu=$(getconf _NPROCESSORS_ONLN)
[ -n "$cpus" ] || cpus="2-$((ncpu - 1))"          # keep 0-1 for the system
params=""
if [ "$hp1g" -gt 0 ]; then params="default_hugepagesz=1G hugepagesz=1G hugepages=$hp1g"
elif [ "$hp2m" -gt 0 ]; then params="hugepagesz=2M hugepages=$hp2m"
else params="default_hugepagesz=1G hugepagesz=1G hugepages=4"; fi
if grep -q GenuineIntel /proc/cpuinfo; then params="$params intel_iommu=on"; fi
case $(uname -m) in
  x86_64) params="$params iommu=pt" ;;
  aarch64) params="$params iommu.passthrough=1" ;;
esac
params="$params isolcpus=managed_irq,domain,$cpus nohz_full=$cpus rcu_nocbs=$cpus irqaffinity=$hk"

echo "parameters: $params"
run() { if [ $apply -eq 1 ]; then printf '+ %s\n' "$*"; sh -c "$*"; else printf 'would run: %s\n' "$*"; fi; }

if command -v grubby >/dev/null 2>&1; then
  echo "bootloader: GRUB with BootLoaderSpec entries (grubby)"
  run "grubby --update-kernel=ALL --args='$params'"
  echo "check: grubby --info=DEFAULT"
elif [ -f /etc/kernel/cmdline ] && command -v kernel-install >/dev/null 2>&1 && \
     command -v bootctl >/dev/null 2>&1 && bootctl is-installed >/dev/null 2>&1; then
  echo "bootloader: systemd-boot (kernel-install reads /etc/kernel/cmdline)"
  run "sed -i 's|\$| $params|' /etc/kernel/cmdline"
  run "kernel-install add \$(uname -r) /lib/modules/\$(uname -r)/vmlinuz"
  echo "UKI users: the command line is inside the UKI; rebuild it (ukify / dracut --uefi)"
elif command -v kernelstub >/dev/null 2>&1; then
  echo "bootloader: systemd-boot managed by kernelstub"
  for p in $params; do run "kernelstub -a '$p'"; done
elif [ -f /boot/firmware/cmdline.txt ]; then
  echo "bootloader: Raspberry Pi firmware (single line in cmdline.txt)"
  run "sed -i '1 s|\$| $params|' /boot/firmware/cmdline.txt"
elif [ -f /boot/extlinux/extlinux.conf ]; then
  echo "bootloader: U-Boot / extlinux (append line of each label)"
  run "sed -i 's|^\\([[:space:]]*append .*\\)|\\1 $params|' /boot/extlinux/extlinux.conf"
elif [ -f /etc/default/grub ]; then
  echo "bootloader: GRUB 2 (/etc/default/grub)"
  run "sed -i 's|^GRUB_CMDLINE_LINUX=\"\\(.*\\)\"|GRUB_CMDLINE_LINUX=\"\\1 $params\"|' /etc/default/grub"
  if command -v update-grub >/dev/null 2>&1; then run "update-grub"
  elif [ -d /sys/firmware/efi ] && [ -d /boot/efi/EFI ]; then run "grub2-mkconfig -o /boot/grub2/grub.cfg"
  else run "grub-mkconfig -o /boot/grub/grub.cfg"; fi
else
  echo "bootloader not recognized: add the parameters by hand"; exit 1
fi
[ $apply -eq 1 ] && echo "done: reboot, then check /proc/cmdline" || echo "(dry run: add --apply as root)"
