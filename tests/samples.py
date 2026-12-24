"""Two contracts for the tests. They are fixed here, so that no test depends on
what a language model has written into contracts/. Their notifications have
the short names D, X, C, A and E."""

from host.contracts import BENCH, contract_of

UART = contract_of({"calls": [{"type": "start", "ok": 0, "full": -16},
                              {"type": "stop", "ok": 0, "idle": -14, "reports": "request"}],
                    "whole": ["D"], "cut": ["X"], "capacity": 1}, BENCH["zephyr-uart-tx"])
"""One request at a time; a stop is refused with nothing open and reports each request."""
HAL = contract_of({"calls": [{"type": "start", "ok": 0, "full": None},
                             {"type": "stop", "ok": 0, "idle": None, "reports": "stop"},
                             {"type": "query", "busy": 33, "idle": 32}],
                   "whole": ["C"], "cut": ["A", "E"], "capacity": None}, BENCH["hal-uart-tx"])
"""Nothing said on a refusal; a stop reports itself; a query."""
