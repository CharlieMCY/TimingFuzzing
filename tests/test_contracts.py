"""Tests of the contracts: the model's input, its answers and their check."""

import copy
import os

import pytest

from host import contracts
from host.contracts import BENCH, CONTRACTS, DRIVERS, answer_of, contract_of, documentation, faults, lines_of, places

SOURCE = """\
#define BLOCK(x) do { x; } while (0)
#ifdef __cplusplus
extern "C" {
#endif
/** @brief What the caller reads. */
typedef struct { int State; } Handle;
/**
  * @brief  Sends a
  *         block; "{" is no brace.
  * @retval 0 Accepted.
  */
#if defined(WIDE)
int Tape_Write(Handle *h, long n)
#else
int Tape_Write(Handle *h, int n)
#endif
{
  /* the secret { of the code */
  if (n == '}') { return 1; }
  return 0;
}
/** @brief The inside of the driver. */
static void Tape_Irq(Handle *h)
{
  h->State = 0;
}
__weak void Tape_Done(Handle *h)
{
  (void)h;
}
#ifdef __cplusplus
}
#endif
"""

ANSWER = {
    "calls": [{"name": "Tape_Write", "type": "start", "ok": 0, "full": None, "quotes": {"ok": "@retval 0 Accepted."}}],
    "whole": ["Tape_Done"], "cut": None, "capacity": None, "quotes": {"whole": "Sends a block"},
}


@pytest.fixture
def tape(tmp_path, monkeypatch):
    """An invented driver with one call and its documentation."""
    (tmp_path / "tape.c").write_text(SOURCE)
    monkeypatch.setenv("WS", str(tmp_path))
    monkeypatch.setitem(DRIVERS, "tape", {"calls": ["Tape_Write"], "documentation": ["tape.c"]})
    monkeypatch.setitem(BENCH, "tape", {"speeds": [1000], "most": 4, "clocks": [1, 2]})
    return str(tmp_path / "tape.c")


def test_the_documentation_holds_no_code(tape):
    text = documentation(tape)
    assert "int Tape_Write(Handle *h, int n)\n#endif\n;" in text and "__weak void Tape_Done(Handle *h)\n;" in text
    assert "typedef struct { int State; } Handle;" in text and "do { x; } while (0)" in text
    for hidden in ("secret", "return", "Tape_Irq", "inside of the driver", "(void)h"):
        assert hidden not in text


def test_the_prompt_holds_the_task_the_calls_and_the_documentation(tape):
    text = contracts.prompt("tape")
    assert text.startswith("# Task") and "\n# Calls\n\n1. `Tape_Write`\n\n# Documentation: tape.c\n" in text
    assert "@retval 0 Accepted." in text and "HAL_NOTE" not in text and "adapter" not in text


def test_a_quotation_is_found_whatever_the_white_space(tape):
    assert lines_of("Sends a block;", SOURCE) == [8]
    assert lines_of("block; \"{\" is", SOURCE) == [9]
    assert lines_of("@brief", SOURCE) == [5, 8, 22]
    assert lines_of("Sends two blocks", SOURCE) == []
    assert places("tape", "Sends a block ... @retval 0 Accepted. ... secret") == ["tape.c:8", "tape.c:10", None]


def test_a_repeated_passage_is_taken_from_the_function(tape):
    assert places("tape", "@brief") == ["tape.c:5"]
    assert places("tape", "@brief", "Tape_Write") == ["tape.c:8"]


def test_an_answer_becomes_a_contract(tape):
    contract = contract_of(ANSWER, BENCH["tape"])
    assert (contract.calls[0].ok, contract.calls[0].full, contract.calls[0].most) == (0, None, 4)
    assert (contract.whole, contract.capacity, contract.duration(3), contract.speeds) == (("Tape_Done",), None, 7, (1000,))


@pytest.mark.parametrize("change, text", [
    (lambda a: None, None),
    (lambda a: a["calls"].append(a["calls"][0]), "the driver has ['Tape_Write']"),
    (lambda a: a["calls"][0].update(name="Tape_Read"), "calls ['Tape_Read']"),
    (lambda a: a.update(cut="Tape_Done", quotes={**a["quotes"], "cut": "Sends a"}), "no list of names"),
    (lambda a: a.update(cut=["Tape_Lost"], quotes={**a["quotes"], "cut": "Sends a"}), "Tape_Lost is not in the documentation"),
    (lambda a: a.update(cut=["Tape_Done < 0", "Tape done"], quotes={**a["quotes"], "cut": "Sends a"}), "Tape done: no name"),
    (lambda a: a.update(cut=["Tape_Done"], quotes={**a["quotes"], "cut": "Sends a"}), "given twice"),
    (lambda a: a["calls"][0].update(full=2), "full is 2, its quotation is None"),
    (lambda a: a.update(capacity=None, quotes={**a["quotes"], "capacity": "Sends a"}), "capacity is None"),
    (lambda a: a["quotes"].update(whole="Sends the block"), "not in the documentation: Sends the block"),
    (lambda a: a["quotes"].update(whole="the secret"), "not in the documentation: the secret"),
    (lambda a: a["calls"][0].update(ok=None, quotes={}), "ok is needed"),
])
def test_the_check_finds_what_is_wrong(tape, change, text):
    answer = copy.deepcopy(ANSWER)
    change(answer)
    bad = faults("tape", answer)
    assert len(bad) == (text is not None) and (text is None or text in bad[0])


def test_every_driver_has_an_adapter_and_a_contract():
    adapters = os.path.join(contracts.REPO, "firmware", "target", "adapters")
    assert {name for name in os.listdir(adapters) if os.path.isdir(os.path.join(adapters, name))} == set(DRIVERS) == set(CONTRACTS)


@pytest.mark.parametrize("driver", DRIVERS)
def test_every_quotation_is_in_the_documentation(driver):
    if not all(os.path.exists(path) for path in contracts.sources(driver)):
        pytest.skip("the sources of the driver are not there (README Section 2.1)")
    assert faults(driver, answer_of(driver)) == []


def test_a_file_that_is_no_c_file_is_documentation_as_a_whole(tmp_path):
    page = tmp_path / "uart.md"
    page.write_text("# Send\n\n```c\nint send(void) { return 0; }\n```\n\n\n\nIt returns } at once.\n")
    assert contracts.documentation(str(page)) == "# Send\n\n```c\nint send(void) { return 0; }\n```\n\nIt returns } at once.\n"
    assert contracts.block("Documentation: uart.md", "text").count("````") == 2
    assert contracts.block("Documentation: uart.h", "text") == "\n# Documentation: uart.h\n\n```c\ntext\n```\n"
