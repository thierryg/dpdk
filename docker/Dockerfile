# docker/Dockerfile - reproducible DPDK build and test environment.
#
#   docker build -t lab/dpdk:25.11 docker/
#   make docker-test            (builds the examples and runs them on virtual devices)
#
# DPDK is compiled from the release tarball with a reduced driver list so the
# image builds in a few minutes. Add drivers to ENABLE_DRIVERS as needed, or
# remove -Denable_drivers to build every driver whose dependencies are present.
FROM debian:trixie

RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends \
      build-essential meson ninja-build pkg-config python3 python3-pyelftools \
      libnuma-dev libpcap-dev libbsd-dev libelf-dev libjansson-dev libarchive-dev \
      libxdp-dev libbpf-dev ca-certificates curl xz-utils iproute2 procps kmod pciutils \
    && rm -rf /var/lib/apt/lists/*

ARG DPDK_VERSION=25.11
ARG ENABLE_DRIVERS=bus/pci,bus/vdev,mempool/ring,mempool/stack,net/null,net/ring,net/tap,net/af_packet,net/af_xdp,net/pcap,net/virtio,net/vhost,net/ixgbe,net/i40e,net/ice,net/iavf

WORKDIR /src
# Prefer the latest stable point release (x.y.1), fall back to the .0 tarball.
RUN (curl -fsSL "https://fast.dpdk.org/rel/dpdk-${DPDK_VERSION}.1.tar.xz" -o dpdk.tar.xz \
     || curl -fsSL "https://fast.dpdk.org/rel/dpdk-${DPDK_VERSION}.tar.xz" -o dpdk.tar.xz) \
    && tar xf dpdk.tar.xz && rm dpdk.tar.xz && mv dpdk* dpdk

RUN cd dpdk \
    && meson setup build -Dplatform=generic -Dbuildtype=release \
         -Denable_drivers="${ENABLE_DRIVERS}" -Dexamples=helloworld,skeleton,l2fwd \
    && ninja -C build \
    && ninja -C build install \
    && ldconfig \
    && echo "DPDK $(pkg-config --modversion libdpdk) installed"

# Toolchains for the C++23, Go and Rust examples (kept in a separate layer so
# that changing them does not rebuild DPDK). Debian 13: g++ 14, Go 1.24, Rust 1.85.
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends \
      g++ golang-go rustc cargo git \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
