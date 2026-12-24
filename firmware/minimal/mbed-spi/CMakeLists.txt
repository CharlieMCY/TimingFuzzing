# The minimal program of the SPI class as a program of Mbed OS, for the board of this
# repository (firmware/target/stacks/mbed). The build passes MBED, the sources of Mbed OS.
cmake_minimum_required(VERSION 3.19)
cmake_policy(VERSION 3.19...3.22)

set(BOARD ${CMAKE_CURRENT_SOURCE_DIR}/../../target/stacks/mbed)
set(MBED_TARGET PANDORA_L496VE)
set(MBED_APP_JSON_PATH mbed_app.json5)
set(CUSTOM_TARGETS_JSON_PATH ${BOARD}/custom_targets.json5)
include(${MBED}/tools/cmake/mbed_toolchain_setup.cmake)
project(minimal LANGUAGES C CXX ASM)
include(mbed_project_setup)

add_subdirectory(${BOARD}/board board)
add_subdirectory(${MBED} mbed EXCLUDE_FROM_ALL)

add_executable(image main.cpp)
target_include_directories(image PRIVATE ..)
target_link_libraries(image mbed-baremetal)
mbed_set_post_build(image)
