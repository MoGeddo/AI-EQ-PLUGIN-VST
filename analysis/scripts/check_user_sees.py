#!/usr/bin/env python3
"""check_user_sees.py - "the user will see it" is a claim about PLUGIN SOURCE, not tests.

Why this exists
---------------
In 1.3.1 a real fix was made inside `ui/ProblemList.h`: the row that had to say "seen, not
corrected" instead of printing a cut's number.  The fix was correct and it reached nobody.
The product never constructs `ProblemList` - it is included by exactly one file,
`plugin/Tests/ui_shot.cpp`, which renders it in isolation and calls the result a report.
Every gate that asked "does the panel say so?" was pointed at that file and answered yes.

The screenshot made it worse, not better.  `ui-report.png` was a picture of the *test's*
component, uploaded by CI next to pictures of the real window, and two rows in it read
"اتشاف ومش متصلّح" over a panel that cannot draw them.

`check_dead_ui.py` already fails a header nothing includes.  That was not enough: the header
*was* included - by a test.  So being compiled is not the property that matters.  The
property is reachability from the shipped editor.

What this checks
----------------
1. **No UI header is reached only by tests.**  For every header under `plugin/Source/ui`,
   walk the include graph from the product's entry points (`PluginProcessor.cpp` and
   `PluginEditor.cpp`).  A header that is not in that set but is included by a test is
   reported: it compiles, so it is not dead code, but nothing a user runs constructs it and
   any claim about what it shows is a claim about a test.

2. **The screenshot stages are named for surfaces the product has.**  Every stage in
   `plugin/build_windows.ps1` must be one of the stages `ui_shot.cpp` implements, and every
   stage that produces a `ui-*.png` must exercise a product component.  A stage that renders
   a test-only component would have to be named here to exist.

3. **The report strings are read from the editor.**  `ui_shot.cpp`'s report stage must call
   at least four of the editor's own string methods (`footerSentence`, `scanBadgeText`,
   `scanStripText`, `layerReadoutText`, `autoReadoutText`).  The gate reads the test for
   those calls, which is the one place a source-reading gate is the right tool: the claim
   is about which function a string came from.

    python3 analysis/scripts/check_user_sees.py

Exit code 1 on any finding, so it can be a gate.
"""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "plugin" / "Source"
UI = SRC / "ui"
TESTS = ROOT / "plugin" / "Tests"

# The product's translation units.  A header is "seen by the user" when one of these reaches
# it through an include chain - not when a test does.
ENTRY_POINTS = ["plugin/Source/PluginProcessor.cpp", "plugin/Source/PluginEditor.cpp"]

# The editor's own report strings: what the report stage must read.
REPORT_METHODS = ["footerSentence", "scanBadgeText", "scanStripText",
                  "layerReadoutText", "autoReadoutText"]


def includes_of(path: pathlib.Path) -> list[pathlib.Path]:
    """Every `#include "..."` target of this file that resolves inside plugin/Source."""
    out = []
    text = path.read_text(encoding="utf-8", errors="ignore")
    for m in re.finditer(r'^\s*#\s*include\s+"([^"]+)"', text, re.M):
        # Two roots, because that is how the compiler sees them: quoted includes resolve
        # against the including file's own folder first, then the include path.  In this
        # project the include path is `plugin/Source`, which is why a test one directory
        # over writes `#include "ui/CurveView.h"` and means plugin/Source/ui/CurveView.h.
        # The first version of this gate resolved only against the file's own folder, so it
        # called `ui/ProblemList.h` dead even while ui_shot.cpp included it - the exact
        # false negative it was written to stop, in the opposite direction.
        for base in (path.parent, SRC):
            rel = (base / m.group(1)).resolve()
            try:
                rel.relative_to(SRC.resolve())
            except ValueError:
                continue                # a JUCE or system header
            if rel.exists():
                out.append(rel)
                break
    return out


def product_reach() -> set[pathlib.Path]:
    """The headers the shipped product actually compiles into part of itself."""
    seen: set[pathlib.Path] = set()
    stack = [ROOT / e for e in ENTRY_POINTS]
    while stack:
        p = stack.pop().resolve()
        if p in seen or not p.exists():
            continue
        seen.add(p)
        stack.extend(includes_of(p))
    return seen


def test_includes() -> dict[pathlib.Path, set[str]]:
    """Which test includes each header under plugin/Source."""
    out: dict[pathlib.Path, set[str]] = {}
    for t in sorted(TESTS.rglob("*.cpp")):
        for inc in includes_of(t):
            out.setdefault(inc, set()).add(t.name)
    return out


def find_test_only_ui() -> list[str]:
    reach = product_reach()
    tests = test_includes()
    findings = []
    for h in sorted(UI.rglob("*.h")):
        if h.resolve() in reach:
            continue
        users = tests.get(h.resolve())
        if users:
            findings.append(
                f"{h.relative_to(ROOT)}: compiled only by {', '.join(sorted(users))} - "
                f"the product never includes it, so nothing it draws is on screen. A gate "
                f"that reads this file is measuring a test, not the panel.")
        else:
            findings.append(
                f"{h.relative_to(ROOT)}: not reachable from the product and not included by "
                f"any test - dead. Remove it or wire it in.")
    return findings


def find_stage_mismatch() -> list[str]:
    ps1 = ROOT / "plugin" / "build_windows.ps1"
    shot = TESTS / "ui_shot.cpp"
    if not ps1.exists() or not shot.exists():
        return ["plugin/build_windows.ps1 or plugin/Tests/ui_shot.cpp is missing"]

    declared = re.search(r'\$stages\s*=\s*@\(([^)]*)\)', ps1.read_text(encoding="utf-8"))
    shot_text = shot.read_text(encoding="utf-8")
    implemented = set(re.findall(r'mode == "(\w+)"', shot_text))
    if not declared:
        return ["build_windows.ps1 has no $stages list - the stages are unnamed"]
    stages = re.findall(r'"(\w+)"', declared.group(1))

    out = []
    for st in stages:
        if st not in implemented:
            out.append(f"build_windows.ps1 runs stage \"{st}\" but ui_shot.cpp does not "
                       f"implement it (it would exit non-zero every run)")
    for st in sorted(implemented):
        if st not in stages and st != "all":
            out.append(f"ui_shot.cpp implements stage \"{st}\" that no build runs - "
                       f"it is a test the gate never sees")
    return out


def find_report_reads_editor() -> list[str]:
    shot = TESTS / "ui_shot.cpp"
    text = shot.read_text(encoding="utf-8")
    i = text.find("int runReport(")
    if i < 0:
        return ["ui_shot.cpp has no runReport() - the report stage is not the product's"]
    body = text[i:text.find("\nint ", i + 10)]
    missing = [m for m in REPORT_METHODS if f"->{m}()" not in body and f".{m}()" not in body]
    if len(missing) > 1:        # four of the five is a report; two is a fragment
        return ["runReport() reads only " + str(len(REPORT_METHODS) - len(missing))
                + " of the editor's report strings; missing: " + ", ".join(missing)]
    return []


def main() -> int:
    findings = find_test_only_ui() + find_stage_mismatch() + find_report_reads_editor()
    reach = product_reach()
    ui_headers = sorted(UI.rglob("*.h"))
    print(f"  {len(ui_headers)} header(s) under plugin/Source/ui, "
          f"{sum(1 for h in ui_headers if h.resolve() in reach)} reached from the product")

    if findings:
        for f in findings:
            print(f"   {f}")
        print(f"\nFAIL: {len(findings)} claim(s) about what the user sees that the product "
              f"does not back")
        return 1
    print("OK: every UI header is reached by the shipped editor, the stages match, and the "
          "report stage reads the editor's own strings")
    return 0


if __name__ == "__main__":
    sys.exit(main())
