# Target firmware, Zephyr build: the bench core (../core), the shared protocol
# code (../../common) and the Zephyr glue (src). LAB_VARIANT is the version
# label of the Zephyr tree, for example fixed or before; the build name is
# zephyr-uart-<LAB_VARIANT>.
cmake_minimum_required(VERSION 3.20.5)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(bench_target)

if(NOT LAB_VARIANT MATCHES "^[a-z0-9]+$")
  message(FATAL_ERROR "Set LAB_VARIANT to a lowercase label, for example -DLAB_VARIANT=fixed")
endif()

set(FIRMWARE ${CMAKE_CURRENT_SOURCE_DIR}/../..)
target_sources(app PRIVATE
  src/main.c
  ${FIRMWARE}/target/core/bench.c
  ${FIRMWARE}/target/core/control.c
  ${FIRMWARE}/common/proto.c
)
target_include_directories(app PRIVATE ${FIRMWARE}/target/core ${FIRMWARE}/common)
target_compile_definitions(app PRIVATE LAB_BUILD="zephyr-uart-${LAB_VARIANT}")
