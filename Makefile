# Makefile - DPDK on Linux: document and examples.
#
#   make                 docs/dpdk.pdf (pandoc + graphviz + Chrome/WeasyPrint)
#   make examples        build the C, C++23, Go and Rust examples (needs libdpdk
#                        installed: pkg-config libdpdk); skips missing toolchains
#   make docker-image    build lab/dpdk:25.11 (DPDK from source + toolchains)
#   make docker-test     build and run every example in that image, on virtual
#                        devices (no NIC, no hugepages, no root on the host)
#   make lint            shellcheck, python byte-compile, gofmt
#   make clean

DOC_MD   := docs/dpdk.md
DOC_PDF  := docs/dpdk.pdf
IMAGE    ?= lab/dpdk:25.11
DOC_DEPS := docs/style.css docs/build-pdf.sh docs/mkseq.py docs/mkillust.py \
            $(wildcard docs/diagrams/*.dot docs/diagrams/*.seq) \
            $(shell find examples scripts config docker -type f -not -path '*/target/*' -not -path '*/bin/*')

.PHONY: all pdf examples docker-image docker-test lint clean
all: pdf
pdf: $(DOC_PDF)

$(DOC_PDF): $(DOC_MD) $(DOC_DEPS)
	docs/build-pdf.sh $(DOC_MD) $@

examples:
	$(MAKE) -C examples/c
	$(MAKE) -C examples/cpp
	@if command -v go >/dev/null; then cd examples/go && CGO_CFLAGS_ALLOW=-mrtm go build -o bin/ ./...; \
	 else echo "skip Go (go not found)"; fi
	@if command -v cargo >/dev/null; then cd examples/rust && cargo build --release; \
	 else echo "skip Rust (cargo not found)"; fi

docker-image:
	docker build -t $(IMAGE) docker/

docker-test:
	tar c --exclude=./docs/build --exclude=./examples/rust/target --exclude=./.git . | \
	  docker run --rm -i --cap-add NET_ADMIN --device /dev/net/tun $(IMAGE) \
	  bash -c 'mkdir -p /w && tar x -C /w && /w/docker/run-tests.sh'

lint:
	shellcheck scripts/*.sh docs/build-pdf.sh
	shellcheck -S warning docker/run-tests.sh
	python3 -m py_compile examples/python/*.py docs/mkseq.py docs/mkillust.py
	@if command -v gofmt >/dev/null; then test -z "$$(gofmt -l examples/go)"; fi

clean:
	rm -rf docs/build examples/go/bin examples/rust/target
	find . -name __pycache__ -type d -prune -exec rm -rf {} +
	-$(MAKE) -C examples/c clean 2>/dev/null
	-$(MAKE) -C examples/cpp clean 2>/dev/null
