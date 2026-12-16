#!/usr/bin/env python3
"""check_motion.py - confirm the shipped editor has no product animation dependency.

MotionSpec.h was intentionally retired as dead code: the editor ships no product motion,
so a gate must not require that deleted header or invent tokenized motions that do not exist.
This check guards the current static scope and rejects accidental introduction of common JUCE
animation APIs without a live design decision and a matching test.
"""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SOURCES = [ROOT / "plugin" / "Source" / "PluginEditor.cpp"]
SOURCES.extend(sorted((ROOT / "plugin" / "Source" / "ui").glob("*.h")))

# Remove comments and literals first so mentions in documentation cannot affect the result.
COMMENT_OR_LITERAL = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'',
                               re.DOTALL)
MOTION_APIS = (
    re.compile(r"\bjuce::ComponentAnimator\b"),
    re.compile(r"\bjuce::Animator\b"),
    re.compile(r"\banimateComponent\s*\("),
    re.compile(r"\bAnimatedPosition\b"),
    re.compile(r"\bTween\b"),
)

problems: list[str] = []
for path in SOURCES:
    if not path.exists():
        continue
    code = COMMENT_OR_LITERAL.sub(" ", path.read_text(encoding="utf-8"))
    for pattern in MOTION_APIS:
        if pattern.search(code):
            problems.append(f"{path.relative_to(ROOT)} uses {pattern.pattern}; a motion spec and test are required")

if problems:
    for problem in problems:
        print("FAIL " + problem)
    sys.exit(1)

print("motion ok: shipped editor is static; no MotionSpec dependency")
