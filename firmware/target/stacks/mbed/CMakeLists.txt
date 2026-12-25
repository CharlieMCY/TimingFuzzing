# Target firmware with a driver of Mbed OS: the core and one adapter as a
# program of Mbed OS, built with its CMake files in its default profile. Mbed OS
# starts itself before it calls main(), which is that of the core. build.sh
# calls this with MBED, LAB_TARGET (firmware/target), LAB_ADAPTER (the folder of
# the adapter) and LAB_BUILD (the name of the build). An adapter is C++,
# adapter.cpp; the adapter without a driver is C.
cmake_minimum_required(VERSION 3.19)
cmake_policy(VERSION 3.19...3.22)

set(MBED_TARGET PANDORA_L496VE)
set(MBED_APP_JSON_PATH mbed_app.json5)
set(CUSTOM_TARGETS_JSON_PATH custom_targets.json5)
include(${MBED}/tools/cmake/mbed_toolchain_setup.cmake)
project(bench LANGUAGES C CXX ASM)
include(mbed_project_setup)

# The assertions of Mbed OS hold file names: the image does not depend on where
# the sources lie.
add_compile_options(-fmacro-prefix-map=${MBED}=mbed)
add_subdirectory(board)
add_subdirectory(${MBED} mbed EXCLUDE_FROM_ALL)

set(ADAPTER ${LAB_ADAPTER}/adapter.cpp)
if(NOT EXISTS ${ADAPTER})
  set(ADAPTER ${LAB_ADAPTER}/adapter.c)
endif()
add_executable(image ${LAB_TARGET}/core/core.c ${LAB_TARGET}/core/main.c ${LAB_TARGET}/core/control.c
                     ${LAB_TARGET}/../common/proto.c ${ADAPTER})
target_include_directories(image PRIVATE ${LAB_TARGET}/core ${LAB_TARGET}/../common)
target_compile_definitions(image PRIVATE LAB_BUILD="${LAB_BUILD}")
target_link_libraries(image mbed-baremetal)
mbed_set_post_build(image)
