# Target firmware with a driver of Zephyr: the core and one adapter as an
# application of Zephyr. build.sh calls it with LAB_ADAPTER, the folder of the
# adapter, and LAB_BUILD, the name of the build. An adapter can add options
# (prj.conf) and devicetree (app.overlay) to those of this folder.
cmake_minimum_required(VERSION 3.20.5)

set(HERE ${CMAKE_CURRENT_SOURCE_DIR})
set(TARGET ${HERE}/../..)
set(CONF_FILE ${HERE}/prj.conf)
set(DTC_OVERLAY_FILE ${HERE}/app.overlay)
if(EXISTS ${LAB_ADAPTER}/prj.conf)
  list(APPEND CONF_FILE ${LAB_ADAPTER}/prj.conf)
endif()
if(EXISTS ${LAB_ADAPTER}/app.overlay)
  list(APPEND DTC_OVERLAY_FILE ${LAB_ADAPTER}/app.overlay)
endif()
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(target)

target_sources(app PRIVATE ${TARGET}/core/core.c ${TARGET}/core/main.c ${TARGET}/core/control.c
                           ${TARGET}/../common/proto.c ${LAB_ADAPTER}/adapter.c)
target_include_directories(app PRIVATE ${TARGET}/core ${TARGET}/../common)
target_compile_definitions(app PRIVATE LAB_BUILD="${LAB_BUILD}")
