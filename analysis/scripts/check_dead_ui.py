#!/usr/bin/env python3
"""check_dead_ui.py - a file nobody includes is a claim nobody sees.

Why this exists
---------------
The panel's problem rows were written in `ui/ProblemList.h`, and nothing ever included it.
That was invisible until 1.3.1, when a fix was made *inside it* - the row that was supposed
to say "seen, not corrected" instead of printing a cut's number - and a review of the
accessibility work found that the file had zero includers.  The fix was real, in a file
that could not run.  The real surface was the graph's marker (`Source/ui/CurveView.h`), and
the fix had to be made twice.

A dead UI file is worse than dead code: its comments read as product behaviour, and the
next person (or the next agent) will believe them.

    python3 analysis/scripts/check_dead_ui.py
"""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "plugin" / "Source"

# Headers that are entry points or are included by CMake/build rather than by a source.
ENTRY_POINTS = {"JuceHeader.h", "PluginProcessor.h"}


def main() -> int:
    headers = sorted(p for p in SRC.rglob("*.h") if p.name not in ENTRY_POINTS)
    sources = sorted(list(SRC.rglob("*.cpp")) + list(SRC.rglob("*.h")))
    blobs = {p: p.read_text(encoding="utf-8", errors="ignore") for p in sources}

    dead = []
    for h in headers:
        name = h.name
        # an include of this header, from any file other than itself
        used = any(re.search(rf'#include\s*["<][^">]*{re.escape(name)}[">]', text)
                   for p, text in blobs.items() if p != h)
        # Tests count as users - and the first version of this check said so and then did
        # not do it: it looked for Tests/ under ROOT/plugin/Tests, which was right, but the
        # glob excluded nothing and a CI failure proved the point the hard way.  A header
        # included only by `plugin/Tests/ui_shot.cpp` is NOT dead: it is the header that
        # renders the report cards in isolation, and deleting it breaks the Windows build.
        # That is exactly what happened to ui/ProblemList.h in 1.3.2 before this fix.
        if not used:
            for t in sorted((ROOT / "plugin" / "Tests").rglob("*.cpp")):
                if re.search(rf'#include\s*["<][^">]*{re.escape(name)}[">]',
                             t.read_text(encoding="utf-8", errors="ignore")):
                    used = True
                    break
        if not used:
            dead.append(h)

    if dead:
        for h in dead:
            print(f"  {h.relative_to(ROOT)}: nothing includes it")
        print(f"\nFAIL: {len(dead)} header(s) that no file includes - "
              f"their comments describe behaviour that cannot happen")
        return 1
    print(f"  {len(headers)} header(s) under plugin/Source, every one of them included")
    print("OK: no dead UI file")
    return 0


if __name__ == "__main__":
    sys.exit(main())
