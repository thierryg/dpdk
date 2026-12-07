# meson.build - build the C examples with Meson (alternative to the Makefile)
#   meson setup build && ninja -C build
project('dpdk-examples', 'c', default_options: ['c_std=gnu11', 'warning_level=2', 'buildtype=release'])

dpdk = dependency('libdpdk')        # pkg-config; add static: true for libdpdk.a
add_project_arguments('-Wno-unused-parameter', language: 'c')

foreach ex : ['01-hello-eal', '02-skeleton-fwd', '03-l2fwd-rss', '04-pipeline-ring',
              '05-udp-gen', '06-flow-rules', '07-session-table', '08-lpm-router',
              '09-ring-bench', '10-exception-path']
  executable(ex, ex + '.c', dependencies: dpdk)
endforeach
