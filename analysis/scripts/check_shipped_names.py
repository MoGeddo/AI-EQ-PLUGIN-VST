#!/usr/bin/env python3
"""check_shipped_names.py - no real person's name ships inside the plugin.

The panel used to print the name of the engineer whose session the reference curve was
measured from ("AMIR 15"), and the header that carries the numbers was called after him.
That is a provenance fact, and provenance belongs in the project documentation - not on a
product's window, and not in a header that anybody's build compiles.

This checks the *shipped* tree only (`plugin/`, `installer/`, `presets/`, and the assets the
plugin bundles).  The research documents under `docs/` and `design/` are allowed to name
their sources: that is a study, and a study that hides where its numbers came from is worth
less than one that says so.

    python3 analysis/scripts/check_shipped_names.py
"""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SHIPPED = ["plugin", "installer", "presets"]
# README.md is the front door: it is what a stranger reads first, and it shipped on the
# repository's own landing page.  A study may name its sources; a front door that introduces
# a product should not confuse "the research file is called that" with "this is who the
# plugin is for".  One exception, and it is narrow: a README line that is *listing* a file
# under docs/ (a table row that starts with a backticked path) names the file, not a credit.
SHIPPED_FILES = ["README.md"]
README_DOC_INDEX = re.compile(r"^\s*\|\s*`docs/[^`]+`\s*\|")

# The names, and the shapes they take in Arabic and Latin.  A path like
# `analysis/out/amir15/` is not a name on a window - it is a folder - so data paths are
# excluded explicitly rather than by hoping.
NAMES = ["أمير محروس", "Amir Mahrous", "سميرة سعيد", "Samira Said", "AMIR 15"]
DATA_PATH = re.compile(r"analysis/out/[a-z0-9]+/|emit_amir_target\.py|measure_amir_stems\.py|"
                       r"amir15|amir_measured|amir_stems", re.I)
SKIP_DIRS = {".git", "build", "__pycache__", "node_modules"}
TEXT = {".h", ".hpp", ".cpp", ".c", ".md", ".txt", ".py", ".iss", ".json", ".yml", ".yaml",
        ".sh", ".ps1", ".cmake"}


def _scan_file(p: pathlib.Path, hits: list[str]) -> None:
    try:
        text = p.read_text(encoding="utf-8", errors="ignore")
    except OSError:
        return
    for line_no, line in enumerate(text.splitlines(), 1):
        if p.name == "README.md" and README_DOC_INDEX.match(line):
            continue                       # a table row listing a docs/ file, not a credit
        stripped = DATA_PATH.sub("<data>", line)
        for name in NAMES:
            if name in stripped:
                hits.append(f"{p.relative_to(ROOT)}:{line_no}: {line.strip()[:100]}")


def main() -> int:
    hits: list[str] = []
    scanned = 0
    for rel in SHIPPED_FILES:
        p = ROOT / rel
        if p.is_file():
            scanned += 1
            _scan_file(p, hits)
    for rel in SHIPPED:
        for p in (ROOT / rel).rglob("*"):
            if not p.is_file() or any(d in SKIP_DIRS for d in p.parts):
                continue
            if p.suffix.lower() not in TEXT:
                continue
            scanned += 1
            try:
                text = p.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                continue
            for line_no, line in enumerate(text.splitlines(), 1):
                stripped = DATA_PATH.sub("<data>", line)
                for name in NAMES:
                    if name in stripped:
                        hits.append(f"{p.relative_to(ROOT)}:{line_no}: {line.strip()[:100]}")

    if hits:
        print(f"  {len(hits)} place(s) name a real person inside the shipped tree:")
        for h in hits:
            print("   " + h)
        print("\nSHIPPED NAMES: FAIL - the panel is a product, not a credit line")
        return 1
    print(f"  {scanned} shipped files scanned, none name a real person")
    print("SHIPPED NAMES OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
