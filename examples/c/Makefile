# Makefile - build the DPDK examples with pkg-config (the method the DPDK
# documentation recommends for applications outside the DPDK tree).
#
#   make                 dynamic link against the installed libdpdk
#   make STATIC=1        static link (libdpdk.a); the binary then runs on a
#                        host without DPDK installed
#   make PKGCONF="pkg-config --define-prefix" PKG_CONFIG_PATH=/opt/dpdk/lib/x86_64-linux-gnu/pkgconfig
#
# A meson.build is also provided: meson setup build && ninja -C build

PKGCONF ?= pkg-config
CC      ?= cc

ifeq ($(shell $(PKGCONF) --exists libdpdk && echo 0),)
$(error "libdpdk not found by $(PKGCONF): install DPDK or set PKG_CONFIG_PATH")
endif

CFLAGS  ?= -O3 -g
CFLAGS  += -Wall -Wextra -Wno-unused-parameter $(shell $(PKGCONF) --cflags libdpdk)
# rte_* inline functions need the CPU flags DPDK was built with; pkg-config
# --cflags already carries -march=... (native or the configured platform).

ifeq ($(STATIC),1)
LDLIBS  += $(shell $(PKGCONF) --static --libs libdpdk)
else
LDLIBS  += $(shell $(PKGCONF) --libs libdpdk)
endif

SRCS  := $(sort $(wildcard [0-9][0-9]-*.c))
PROGS := $(SRCS:.c=)

.PHONY: all clean
all: $(PROGS)

%: %.c common.h
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS) $(LDLIBS)

clean:
	rm -f $(PROGS)
