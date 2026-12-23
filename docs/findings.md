# Findings

Target STM32L496VET6, with the sources and drivers of README Sections 2.1 and 2.2.

## Comparison of the methods

The run of README Section 4.4: the five methods on the 27 drivers, 600 cases each, seed 1. Its logs and the whole report are in [results/comparison/600-cases-seed-1](../results/comparison/600-cases-seed-1). Each method counts by its own evidence; the numbers are sums over the 27 drivers, with the columns of README Section 5.2:

| Method | Rounds | No evidence | Rounds with an alarm | Drivers with an alarm | States | Problems found |
|---|---|---|---|---|---|---|
| random | 16245 | 276 | 1214 | 10 | 671 | after the audit |
| theoretical | 16287 | 307 | 1426 | 15 | 1046 | after the audit |
| observation | 16314 | 280 | 2029 | 20 | 986 | after the audit |
| state | 16341 | 275 | 3865 | 18 | 965 | after the audit |
| full | 16338 | 273 | 3888 | 18 | 1167 | after the audit |

All rounds without evidence are rounds of `nuttx-timer`. Whether an alarm is a problem of the driver or a false alarm is decided by the audit (README Section 5.3).

## Known problems of the drivers

One problem is one patch in `patches/`: the smallest change of the driver that removes it. The list follows from the audit; what it records for each problem is not fixed yet.
