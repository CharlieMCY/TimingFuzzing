# Findings

Target STM32L496, Zephyr commit `ccf07d45`, STM32Cube HAL for the STM32L4 1.13.5.

## Comparison of the methods

Not run on the boards yet. `python -m host.report` prints the tables of README Section 5.2 from the logs of a comparison.

## Known problems of the drivers

One problem is one patch in [patches](../patches): the smallest change of the driver that removes it. The last column says whether the return values and callbacks alone show the problem, or only the line does.

| Problem | Function | What goes wrong | Public report | Seen without the line |
|---|---|---|---|---|
