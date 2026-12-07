#!/bin/sh
# check-kconfig.sh - check the running kernel's configuration for DPDK.
#
#   ./check-kconfig.sh [--quiet] [CONFIG_FILE]
#
# CONFIG_FILE defaults to /proc/config.gz (CONFIG_IKCONFIG_PROC) or
# /boot/config-$(uname -r). Levels:
#   need  DPDK cannot work without it
#   want  required by a common feature (VFIO, AF_XDP, TAP, mlx5, SR-IOV...)
#   tune  latency/isolation features for dedicated cores
# Exit status: 1 if a "need" option is missing.

quiet=0
[ "${1:-}" = "--quiet" ] && { quiet=1; shift; }
cfg=${1:-}
if [ -z "$cfg" ]; then
  if [ -r /proc/config.gz ]; then cfg=/proc/config.gz
  elif [ -r "/boot/config-$(uname -r)" ]; then cfg=/boot/config-$(uname -r)
  else echo "  [warn] kernel config not found (no /proc/config.gz, no /boot/config-*)"; exit 0
  fi
fi
case $cfg in *.gz) conf=$(zcat "$cfg") ;; *) conf=$(cat "$cfg") ;; esac
echo "  [info] kernel config: $cfg"

missing_need=0
check() { # level option description
  v=$(printf '%s\n' "$conf" | sed -n "s/^CONFIG_$2=\(.*\)/\1/p")
  if [ -n "$v" ]; then
    [ $quiet -eq 1 ] || printf '  [ ok ] %-4s CONFIG_%s=%s  %s\n' "$1" "$2" "$v" "$3"
  else
    [ "$1" = need ] && missing_need=1
    lvl=warn; [ "$1" = tune ] && lvl=info
    printf '  [%s] %-4s CONFIG_%s is not set  (%s)\n' "$lvl" "$1" "$2" "$3"
  fi
}

check need HUGETLBFS            "hugetlbfs, the memory of DPDK"
check need HUGETLB_PAGE         "huge page support"
check need PROC_PAGE_MONITOR    "/proc/self/pagemap, physical addresses in IOVA-as-PA mode"
check need PCI                  "PCI bus"
check want NUMA                 "NUMA-aware allocation (multi-socket)"
check want VFIO                 "VFIO framework (recommended user-space driver)"
check want VFIO_PCI             "vfio-pci driver"
check want VFIO_IOMMU_TYPE1     "VFIO type 1 IOMMU backend"
check want VFIO_NOIOMMU         "VFIO without IOMMU (VMs without vIOMMU; unsafe)"
check want IOMMU_SUPPORT        "IOMMU drivers"
case $(uname -m) in
  x86_64)  check want INTEL_IOMMU "Intel VT-d"
           check want AMD_IOMMU   "AMD-Vi" ;;
  aarch64) check want ARM_SMMU_V3 "Arm SMMUv3" ;;
  ppc64le) check want SPAPR_TCE_IOMMU "POWER IOMMU (VFIO sPAPR)" ;;
esac
check want UIO                  "UIO framework (uio_pci_generic, igb_uio)"
check want UIO_PCI_GENERIC      "uio_pci_generic driver"
check want PCI_IOV              "SR-IOV virtual functions"
check want TUN                  "TAP PMD, virtio-user exception path"
check want VHOST_NET            "virtio-user + vhost-net (KNI replacement)"
check want XDP_SOCKETS          "AF_XDP PMD"
check want BPF_SYSCALL          "AF_XDP PMD (XDP program)"
check want PACKET               "AF_PACKET PMD"
check want INFINIBAND_USER_ACCESS "mlx5 PMD (bifurcated driver, rdma-core)"
check want MLX5_CORE            "NVIDIA ConnectX kernel driver (mlx5 PMD uses it)"
check want MLX5_INFINIBAND      "mlx5 verbs (mlx5 PMD)"
check tune CPU_ISOLATION        "isolcpus= housekeeping"
check tune NO_HZ_FULL           "nohz_full= tickless isolated cores"
check tune RCU_NOCB_CPU         "rcu_nocbs= offload RCU callbacks"
check tune CPUSETS              "cpuset cgroups (cset shield, systemd AllowedCPUs)"
check tune HPET_MMAP            "HPET timer from user space (optional, RTE_LIBEAL_USE_HPET)"
check tune PREEMPT_RT           "real-time kernel (optional, deterministic latency)"

[ $missing_need -eq 0 ] && echo "  [ ok ] every required option is set"
exit $missing_need
