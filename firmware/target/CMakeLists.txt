# Target firmware: the bench core, the shared protocol code and one adapter.
# firmware/target/build.sh calls it with ADAPTER, a folder in adapters, and
# LAB_VERSION, the version label of the driver under test. Zephyr supplies the
# startup code and the build; an adapter of another framework uses nothing else of it.
cmake_minimum_required(VERSION 3.20.5)

set(HERE ${CMAKE_CURRENT_SOURCE_DIR})
set(FIRMWARE ${HERE}/..)
if(NOT EXISTS ${HERE}/adapters/${ADAPTER}/adapter.c)
  message(FATAL_ERROR "Set ADAPTER to a folder in ${HERE}/adapters")
endif()
if(NOT LAB_VERSION MATCHES "^[a-z0-9.]+$")
  message(FATAL_ERROR "Set LAB_VERSION to a label of a-z, 0-9 and dots, for example 1.13.5")
endif()

# A HAL adapter is one file; a Zephyr adapter also has its options and devicetree.
set(CONF_FILE ${HERE}/core/prj.conf)
set(DTC_OVERLAY_FILE ${HERE}/core/app.overlay)
if(ADAPTER MATCHES "^hal-")
  set(KCONFIG_ROOT ${HERE}/adapters/hal.Kconfig)
else()
  list(APPEND CONF_FILE ${HERE}/adapters/${ADAPTER}/prj.conf)
  list(APPEND DTC_OVERLAY_FILE ${HERE}/adapters/${ADAPTER}/app.overlay)
endif()
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(bench_target)

target_sources(app PRIVATE
  core/bench.c
  core/control.c
  ${FIRMWARE}/common/proto.c
  adapters/${ADAPTER}/adapter.c
)
target_include_directories(app PRIVATE core ${FIRMWARE}/common)
target_compile_definitions(app PRIVATE LAB_BUILD="${ADAPTER}-${LAB_VERSION}")
