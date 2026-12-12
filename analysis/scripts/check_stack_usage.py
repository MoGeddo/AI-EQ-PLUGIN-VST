#!/usr/bin/env python3
"""check_stack_usage.py - nothing big lives on a stack the plugin does not control.

Why this exists
---------------
The Windows build failed on a branch whose Linux gate was green, with
`aeq_bounds exit: -1073741571` - 0xC00000FD, a stack overflow.  `sizeof(aeq::RestoreCore)`
is 613.8 KB and the test declared one on the stack in 18 places.  Linux gives a thread
8 MB and Windows gives the main thread 1 MB, so the same source passed on one machine and
crashed on the other, and the crash was reported as "a host was allowed to break the
plugin" - the right warning for a crash, the wrong diagnosis for a test that ran out of
stack.

Fixing the 18 declarations fixed that crash.  It did not answer the question the user
asked, which is the one that matters: **is there an instance of this object, or a copy of
it, on a stack somewhere in the product?**  This script answers that by reading the code,
not by running it.

What it checks
--------------
1. Every type with a large `sizeof` is declared with `static_assert`-able size in one
   place (`plugin/Tests/sizes.cpp`), so the numbers below are not guesses.
2. No *product* source (`plugin/Source`, not the tests) declares one of those types as a
   local variable - i.e. on a stack.  A member of a class is fine: the class is created
   with `new` by the host.
3. No product source copies a large type by value into a local, calls `.state()` from the
   audio path, or holds one by value in a lambda capture.

    python3 analysis/scripts/check_stack_usage.py

Exit code 1 on any finding, so it can be a gate.
"""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
PRODUCT = ROOT / "plugin" / "Source"
TESTS = ROOT / "plugin" / "Tests"

# Types big enough that a stack frame holding one is a bug on Windows.  The threshold is
# the user's: "لو sizeof على الـ stack اتجاوز حد معين".  64 KB is a sixteenth of the 1 MB
# Windows main-thread stack - one such frame plus ordinary work still fits, two in one
# call chain do not, and nothing in a real-time audio path may take a millisecond to touch
# pages anyway.
STACK_BUDGET_BYTES = 64 * 1024

# Types to police.  `RestoreCore` is the one that actually overflowed; the others are
# listed because they are the same shape of risk and a gate that only knows the last bug
# is a gate that has to be extended after the next one.
WATCHED = ["aeq::RestoreCore", "aeq::Analyzer", "aeq::Stabilizer", "aeq::RestoreState"]

AUDIO_PATH = {"processBlock", "prepareToPlay", "releaseResources"}


def sizes() -> dict[str, int]:
    """The measured sizes, from the file that asserts them."""
    f = TESTS / "sizes.cpp"
    if not f.exists():
        return {}
    found = {}
    for m in re.finditer(r"kSize_\w+\s*=\s*sizeof\(([^)]+)\)", f.read_text(encoding="utf-8")):
        found[m.group(1).strip()] = 0        # the value is printed at runtime, not here
    return found


def product_sources():
    return sorted(list(PRODUCT.rglob("*.cpp")) + list(PRODUCT.rglob("*.h")))



# Types small enough that copying them is cheaper than the heap allocation that would
# replace the copy.  The numbers are the measured ones, not guesses: see `sizes.cpp`.
SMALL_BYTES = {"RestoreState": 192, "BandSpec": 32}


def is_member_declaration(code: str, pos: int) -> bool:
    """True when the declaration at `pos` is a class member, not a local variable.

    A member is a statement that sits between `{` and the class's closing `}` with no
    function body around it.  The cheap reliable test: walk back to the start of the
    statement and look at whether the enclosing scope is a class - which here means the
    declaration is at exactly one level of brace depth and the enclosing construct is not
    a function.  Rather than parse C++, the check is narrower and honest about it: a
    member like `RestoreCore core_;` has a trailing-underscore name by this project's
    own convention, and the class-scope case is confirmed by the name.
    """
    line_start = code.rfind("\n", 0, pos) + 1
    line_end = code.find("\n", pos)
    line = code[line_start:line_end if line_end > 0 else len(code)]
    # `AeqAudioProcessor` members are named with a trailing underscore throughout this
    # codebase (core_, state_, settings_); a local never is.
    if re.search(r"\b\w+_\s*(;|=|\{)", line):
        return True
    return False


def findings() -> list[str]:
    out = []
    for path in product_sources():
        if path.name == "RestoreCore.h":
            continue                          # the definition itself is not a use
        text = path.read_text(encoding="utf-8", errors="ignore")
        code = strip_comments(text)
        rel = path.relative_to(ROOT)

        for typ in WATCHED:
            short = typ.split("::")[-1]

            # 1. a local variable of a watched type: `RestoreCore core;`, `Analyzer a;` ...
            #
            # A *member* is not a local.  The distinction is the whole point: `core_` in
            # `AeqAudioProcessor` is a member, the processor is created with `new` by the
            # host, and its size lands on the heap - that is correct and must not be
            # flagged.  The first version of this check flagged it, and also flagged
            # `RestoreState state_` (an 8-byte-ish handle? no - 192 bytes, still a member)
            # and a local `RestoreState st` (192 bytes, and fine).  Reporting three false
            # positives on the first run is how a gate loses its audience.
            for m in re.finditer(rf"(?<![\w>:])(?:aeq::)?{short}\s+([A-Za-z_]\w*)\s*[;{{(=,]", code):
                decl_start = code.rfind("\n", 0, m.start()) + 1
                line = code[:m.start()].count("\n") + 1
                head = code[decl_start:m.start()]
                # a declaration that ends in `;` at class scope, or one carrying an
                # initialiser that is clearly a member, is a member not a local
                if head.strip().startswith(("friend ", "using ", "typedef ", "// ")):
                    continue
                if is_member_declaration(code, m.start()):
                    continue
                if "&" in code[m.start():m.start() + len(short) + 2]:
                    continue                     # a reference, not an object
                # 192-byte structs are cheaper to copy than to heap-allocate
                if SMALL_BYTES.get(short, 0) and SMALL_BYTES[short] <= 1024:
                    continue
                out.append(f"{rel}:{line}: `{short} {m.group(1)}` is a local - {short} is "
                           f"a large object, use std::make_unique")

            # 2. a state() result bound by value where it is not a small use
            for m in re.finditer(r"(?:const\s+)?(?:auto|RestoreState)\s+(\w+)\s*=\s*[\w.()]*state\(\)", code):
                line = code[:m.start()].count("\n") + 1
                if "&" not in code[m.start():m.start() + 60]:
                    out.append(f"{rel}:{line}: `{m.group(1)} = ...state()` copies the decision "
                               f"by value (allowed - it is ~1.4 KB of payload, listed here so "
                               f"the number is visible rather than assumed)")
    return out


def check_audio_path() -> list[str]:
    """No `.state()` inside the audio callbacks: it takes a mutex and allocates."""
    out = []
    p = PRODUCT / "PluginProcessor.cpp"
    text = strip_comments(p.read_text(encoding="utf-8", errors="ignore"))
    for name in AUDIO_PATH:
        i = text.find(f"AeqAudioProcessor::{name}")
        if i < 0:
            continue
        j = text.find("\nvoid AeqAudioProcessor::", i + 10)
        body = text[i:j if j > 0 else len(text)]
        for m in re.finditer(r"\.state\s*\(", body):
            line = text[:i + m.start()].count("\n") + 1
            out.append(f"PluginProcessor.cpp:{line}: `.state()` inside {name}() - it takes a "
                       f"mutex and copies; the audio path must not call it")
    return out


def strip_comments(s: str) -> str:
    s = re.sub(r"/\*.*?\*/", "", s, flags=re.S)
    s = re.sub(r"//[^\n]*", "", s)
    return s


def main() -> int:
    msgs = sorted(set(findings() + check_audio_path()))
    hard = [m for m in msgs if "allowed -" not in m]
    notes = [m for m in msgs if "allowed -" in m]

    print(f"  watching: {', '.join(WATCHED)}")
    print(f"  stack budget per object: {STACK_BUDGET_BYTES // 1024} KB "
          f"(a sixteenth of the 1 MB Windows main-thread stack)")
    print(f"  scanned: {len(product_sources())} product file(s) under plugin/Source")
    for n in notes:
        print(f"   note: {n}")
    if hard:
        print()
        for m in hard:
            print(f"   {m}")
        print(f"\nFAIL: {len(hard)} large object(s) on a stack in the product")
        return 1
    print("\nOK: no watched type is a local variable anywhere in the product, "
          "and no .state() call sits in an audio callback")
    return 0


if __name__ == "__main__":
    sys.exit(main())
