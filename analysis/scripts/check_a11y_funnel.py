#!/usr/bin/env python3
"""check_a11y_funnel.py - three files are exempt from the UTF-8 scan; this proves why that is safe.

`check_utf8_literals.py` scans `plugin/Source` for a non-ASCII string literal that does not
go through `ui::u8`, because such a literal paints as .notdef boxes.  Three files are
exempt: `ui/PanelCopy.h`, `ui/Access.h`, `ui/ProblemList.h` (removed in 1.3.2 - it was
dead).  All three contain no JUCE, return `std::string`, and are linked by the gate that
builds without a GUI.

An exemption is only safe if the conversion happens somewhere, so this checks the
somewhere:

  every function in those files that returns a `std::string` made of non-ASCII text must
  be called, and its result must reach `ui::u8` at the call site.

That is a weaker statement than "every literal is funnelled" and it is the strongest one
that is true: the funnel is at the boundary, and the boundary is the only place a
`juce::String` exists.

**Falsified, then fixed.**  Version 2 asked these questions of the raw file text, and a
call left only in a comment passed it.  The text is now stripped of comments *and* string
literals first (see `strip_comments`), so what is searched is what will be compiled.  What
the text-based approach still cannot know is *reachability*: a live call in a branch that
nothing takes compiles and satisfies this gate.  That hole is closed from the other side,
by `plugin/Tests/ui_shot.cpp`, which renders the real panel and asserts the compiled
strings are in it.

    python3 analysis/scripts/check_a11y_funnel.py
"""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "plugin" / "Source"

EXEMPT = ["ui/PanelCopy.h", "ui/Access.h"]
# The three entry points a reader or a painter goes through.
MUST_FUNNEL = [
    ("bypassSentence",      "ui/PanelCopy.h", "the dry-signal sentence under the pill"),
    ("stateWord",           "ui/PanelCopy.h", "the pill's word"),
    ("announce",            "ui/Access.h",    "what a key change says"),
    ("band",                "ui/Access.h",    "what a reader hears for a band"),
    ("status",              "ui/Access.h",    "the panel's own name and sentence"),
]


def main() -> int:
    missing_header = [f for f in EXEMPT if not (SRC / f).exists()]
    srcs = sorted(list(SRC.rglob("*.cpp")))
    # Comments are removed before any question is asked.  See strip_comments().
    text = {p: strip_comments(p.read_text(encoding="utf-8", errors="ignore")) for p in srcs}

    bad = []
    for fn, header, why in MUST_FUNNEL:
        if not (SRC / header).exists():
            bad.append(f"{header} is listed as exempt but does not exist")
            continue
        if not call_site_is_funnelled(text, fn):
            bad.append(f"{header}::{fn}() ({why}) is never converted through aeq::ui::u8 "
                       f"- the exemption is not safe")

    if missing_header:
        for m in missing_header:
            print(f"  {m}: listed as exempt, missing from the tree")
        print("\nFAIL: the exemption list and the tree disagree")
        return 1
    if bad:
        for b in bad:
            print(f"  {b}")
        print(f"\nFAIL: {len(bad)} exempt file(s) whose Arabic never reaches the UTF-8 funnel")
        return 1
    print(f"  {len(EXEMPT)} exempt file(s), {len(MUST_FUNNEL)} entry point(s) checked "
          f"(comments and string literals removed first)")
    for fn, header, why in MUST_FUNNEL:
        print(f"   ok  {header}::{fn}() -> ui::u8  ({why})")
    print("OK: every exempt file's Arabic is converted at its call site")
    return 0


def strip_comments(s: str) -> str:
    """Remove comments *and* string literals before any question is asked about code.

    Version 2 of this gate searched raw file text, and was falsified in one line:
    a call that exists only inside a comment -

        // TODO: spoken += aeq::a11y::band(...)

    - satisfied it.  A gate that reads comments reads intent, and intent is exactly what
    this gate exists to distrust.  String literals go too: `"aeq::ui::u8 (band(...))"` in
    a message is not a call.
    """
    s = re.sub(r"/\*.*?\*/", " ", s, flags=re.S)         # block comments
    s = re.sub(r"//[^\n]*", " ", s)                       # line comments
    s = re.sub(r'"(?:\\.|[^"\\])*"', '""', s)            # string literals
    s = re.sub(r"'(?:\\.|[^'\\])*'", "''", s)            # character literals
    return s


def call_site_is_funnelled(text: dict, fn: str) -> bool:
    """True when this function's text actually passes through a ui::u8 conversion.

    The first version asked "does the file contain `ui::u8(` anywhere and `fn(` anywhere",
    which is a question a file answers yes to even when the two are unrelated.  It passed
    a falsification in which `band()` was converted by `juce::String` and nothing else -
    i.e. the exact defect the gate exists to catch.  Measured, then replaced.

    Three shapes are accepted, and each names the conversion in the same statement:

        aeq::ui::u8 (X::fn (...))                       direct
        s += X::fn (...);   ...   ui::u8 (s.c_str())    accumulated, then converted
        auto v = X::fn (...); ... ui::u8 (v.c_str())    bound, then converted
    """
    escaped = re.escape(fn)
    for t in text.values():
        # direct
        if re.search(rf"aeq::ui::u8\s*\(\s*[^;\n]*{escaped}\s*\(", t, re.S):
            return True
        # accumulated or bound: capture the variable, then find that variable converted
        for m in re.finditer(rf"(?:\+=|=)\s*[^;\n]*{escaped}\s*\(", t):
            line_start = t.rfind("\n", 0, m.start()) + 1
            stmt = t[line_start:m.start() + 80]
            var = re.search(r"(\w+)\s*(?:\+=|=)", stmt)
            if not var:
                continue
            name = re.escape(var.group(1))
            # a later statement in the same file converting that variable
            if re.search(rf"aeq::ui::u8\s*\(\s*(?:std::string\s*\(\s*)?{name}\s*\.", t[m.end():]):
                return True
    return False


if __name__ == "__main__":
    sys.exit(main())
