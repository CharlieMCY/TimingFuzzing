# The board in the form in which Mbed OS wants a custom target. It takes the pin
# tables of ST's NUCLEO-L496ZG: that board has the same chip in a larger package.
add_library(mbed-pandora-l496ve INTERFACE)
target_sources(mbed-pandora-l496ve INTERFACE system_clock.c)
target_link_libraries(mbed-pandora-l496ve INTERFACE mbed-nucleo-l496zg)
