# The minimal program of the async UART API as an application of Zephyr.
cmake_minimum_required(VERSION 3.20.5)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(minimal)
target_sources(app PRIVATE main.c)
target_include_directories(app PRIVATE ..)
