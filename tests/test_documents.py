"""The documents agree with the repository: prompt, sources, drivers, images, links and sections."""

import glob
import os
import re

import pytest

from host.contracts import DRIVERS, REPO, read


def files(*patterns):
    """Paths of the matching files, relative to the repository root."""
    return sorted(os.path.relpath(path, REPO) for pattern in patterns
                  for path in glob.glob(os.path.join(REPO, pattern), recursive=True) if os.path.isfile(path))


def text(path):
    return read(os.path.join(REPO, path))


README = text("README.md")
DOCUMENTS = files("README.md", "docs/*.md", "firmware/images/README.md")


def anchor(heading):
    """The link target that GitHub makes of a heading."""
    return re.sub(r"[^\w\- ]", "", heading.strip().lower()).replace(" ", "-")


def test_the_readme_shows_the_prompt_and_a_contract():
    assert text("contracts/prompt.md").strip() in README
    assert text("contracts/zephyr-uart-tx.json").strip() in README


def test_the_readme_names_every_source_and_every_driver():
    commits = re.findall(r"\b[0-9a-f]{40}\b", text("firmware/sources.sh"))
    assert commits and [commit for commit in commits if commit not in README] == []
    assert [driver for driver in DRIVERS if f"| `{driver}` |" not in README] == []


def test_the_readme_names_every_minimal_program():
    programs = sorted({path.split(os.sep)[2] for path in files("firmware/minimal/*/main.c", "firmware/minimal/*/main.cpp")})
    section = README[README.index("### 5.4 "):README.index("### 5.5 ")]
    assert programs and [program for program in programs if f"`{program}`" not in section] == []


def test_every_recorded_image_is_of_a_driver_and_has_its_checksum():
    images = files("firmware/images/*.hex")
    names = [os.path.basename(image).rsplit("-", 1)[0] for image in images]
    assert set(names) <= set(DRIVERS)
    sums = text("configs/target.sha256") if os.path.exists(os.path.join(REPO, "configs/target.sha256")) else ""
    assert sorted(re.findall(r"^[0-9a-f]{64}  (\S+)$", sums, re.M)) == images


@pytest.mark.parametrize("document", DOCUMENTS)
def test_every_link_leads_somewhere(document):
    for link in re.findall(r"\]\(([^)\s]+)\)", text(document)):
        if link.startswith("http"):
            continue
        path, _, section = link.partition("#")
        target = os.path.normpath(os.path.join(os.path.dirname(document), path)) if path else document
        assert os.path.exists(os.path.join(REPO, target)), link
        if section:
            assert section in [anchor(h) for h in re.findall(r"^#+ (.*)$", text(target), re.M)], link


def test_every_section_that_is_referred_to_exists():
    headings = re.findall(r"^#{2,3} (\d+(?:\.\d+)?)\.? ", README, re.M)
    assert headings == sorted(set(headings), key=lambda n: [int(part) for part in n.split(".")])
    for path in files("env.sh", "configs/*", "contracts/*", "docs/*.md", "firmware/**/*.*", "host/*.py", "tests/*.py"):
        if not path.endswith((".hex", "local.env")):
            for number in re.findall(r"README Section (\d+(?:\.\d+)?)", text(path)):
                assert number in headings, f"{path}: Section {number}"
    for number in re.findall(r"Sections? (\d+(?:\.\d+)?)", README):
        assert number in headings, number
