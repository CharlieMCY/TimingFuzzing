/* SPI::abort_all_transfers() during an asynchronous transfer that runs by interrupts,
 * on an STM32.
 *
 * Each run starts a transfer of buffer a, aborts after a delay, and starts a transfer
 * of buffer b. Right is: the abort returns at once, and b gets its callback with
 * SPI_EVENT_COMPLETE.
 */
#include <cstdio>

#include "mbed.h"

static void put(const char *text)
{
    printf("%s", text);
    fflush(stdout);
}

#include "sweep.h"

static uint8_t a[8], b[8];

static void on_a(int event)
{
    note(event == SPI_EVENT_COMPLETE ? "a: SPI_EVENT_COMPLETE" : "a: another event");
}

static void on_b(int event)
{
    note(event == SPI_EVENT_COMPLETE ? "b: SPI_EVENT_COMPLETE" : "b: another event");
}

int main()
{
    sweep_init();
    put("transfer(a, 8 bytes, 625 kHz), abort_all_transfers() after a delay in CPU cycles (80 MHz), "
        "then transfer(b)\n");
    for (uint32_t delay = 0; delay <= 10000; delay += 40) {
        SPI spi(PB_15, PB_14, PB_10); /* MOSI, MISO, SCLK of SPI2; a new object for each run */
        uint32_t before;

        spi.format(8, 0);
        spi.frequency(625000);
        run_begin();
        if (spi.transfer(a, sizeof(a), nullptr, 0, callback(on_a), SPI_EVENT_ALL) != 0) {
            note("transfer(a) fails");
        }
        wait_cycles(cycles(), delay);
        before = cycles();
        spi.abort_all_transfers();
        if (cycles() - before > 800000) {
            note("abort_all_transfers() takes more than 10 ms");
        }
        if (spi.transfer(b, sizeof(b), nullptr, 0, callback(on_b), SPI_EVENT_ALL) != 0) {
            note("transfer(b) fails");
        }
        wait_cycles(cycles(), 240000); /* 3 ms: b has ended long ago */
        run_end(delay);
        spi.abort_all_transfers();
    }
    sweep_done();
    return 0;
}
