"""Tests of the input for the language model that writes an adapter (host/adapters.py)."""

import json
import os

import pytest

from host import adapters, contracts

BENCH = json.load(open(os.path.join(contracts.REPO, "configs", "bench.json"), encoding="utf-8"))


def test_every_driver_has_a_form_with_its_hardware():
    assert list(BENCH["drivers"]) == list(contracts.DRIVERS)
    for driver, form in BENCH["drivers"].items():
        own = BENCH["places"].get(driver)
        assert adapters.hardware(driver) == BENCH["forms"][form]["hardware"] + (f"\n\n{own}" if own else "")
        assert os.path.isdir(os.path.join(adapters.TARGET, "stacks", adapters.framework(driver)))
    assert set(BENCH["places"]) <= set(BENCH["drivers"])


def test_the_files_of_the_bench_are_those_of_the_framework():
    names = [os.path.relpath(path, contracts.REPO) for path in adapters.files("zephyr-uart-tx")]
    assert "firmware/target/stacks/zephyr/CMakeLists.txt" in names and "firmware/target/stacks/zephyr/prj.conf" in names
    assert "boards/alientek/pandora_stm32l496/pandora_stm32l496.dts" in names
    assert all(name.startswith("firmware/target/stacks/hal/") for name in
               (os.path.relpath(path, contracts.REPO) for path in adapters.files("hal-dma")))


def test_a_fence_is_longer_than_the_backticks_of_its_text():
    assert adapters.block("# T", "a ``` b", "c") == "\n# T\n\n````c\na ``` b\n````\n"
    assert adapters.block("# T", "plain") == "\n# T\n\n```\nplain\n```\n"


@pytest.mark.parametrize("driver", list(contracts.DRIVERS))
def test_the_prompt_holds_all_its_parts(driver):
    if "WS" not in os.environ or not all(os.path.exists(path) for path in contracts.sources(driver)):
        pytest.skip("the sources of the driver are not there (README Section 3.1)")
    text = adapters.prompt(driver)
    task = contracts.read(os.path.join(adapters.TARGET, "adapters", "prompt.md"))
    places = [text.index(part) for part in (task, "\n# Contract\n", "\n# Hardware\n\n" + adapters.hardware(driver),
                                            "\n# Files of the bench for this framework\n",
                                            "\n# Interface of the bench: adapter.h\n", "\n# Documentation: ",
                                            "\n# Command that builds the adapter\n")]
    assert places == sorted(places)
    assert text.endswith(f"firmware/target/adapters/build.sh {driver}\n```\n")
    for call in contracts.answer_of(driver)["calls"]:
        assert json.dumps(call["call"]) in text
    for path in adapters.files(driver):
        assert f"\n## {os.path.relpath(path, contracts.REPO)}\n" in text
