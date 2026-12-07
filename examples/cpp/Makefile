# Makefile - C++23 DPDK examples (needs g++ >= 14 or clang >= 18 for
# std::expected, std::print, std::format).
#
#   make                 build with $(CXX) (default g++)
#   make CXX=clang++-19

PKGCONF ?= pkg-config
CXX     ?= g++

ifeq ($(shell $(PKGCONF) --exists libdpdk && echo 0),)
$(error "libdpdk not found by $(PKGCONF): install DPDK or set PKG_CONFIG_PATH")
endif

CXXFLAGS ?= -O3 -g
CXXFLAGS += -std=c++23 -Wall -Wextra $(shell $(PKGCONF) --cflags libdpdk)
LDLIBS   += $(shell $(PKGCONF) --libs libdpdk)

PROGS := fwd pipeline
.PHONY: all clean
all: $(PROGS)

%: %.cpp dpdk.hpp
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDFLAGS) $(LDLIBS)

clean:
	rm -f $(PROGS)
