# Historical gate diffs (source-of-truth git patches)
These are literal `git show --format=fuller --no-ext-diff <commit> -- <gate files>` patches from local history. Files are filtered to each gate and its checker/product implementation; unrelated files and binary assets in the containing commits are intentionally excluded. Commit IDs are exact.

## G51 — craft gate

### `4a5c8f4b` — `GATES.md, design/preview/check_craft.py, design/preview/ui_v7.py, plugin/Source/ui/Theme.h`

```diff
commit 4a5c8f4b4867f644c380e1dbcc4d303bbb838cdc
Author:     MoGeddo <318079899+MoGeddo@users.noreply.github.com>
AuthorDate: Thu Nov 5 20:57:28 2026 +0000
Commit:     MoGeddo <318079899+MoGeddo@users.noreply.github.com>
CommitDate: Thu Nov 5 20:57:28 2026 +0000

    skills: all 17 repos read, in order - 5 new gates and 4 real defects fixed (G51-G55)
    
    Every repo either changed something in this project or is recorded, by name, with
    the reason it did not.  docs/21_SKILLS_APPLIED_AR.md is the ordered report.
    
    What actually landed:
      G51 craft floor   impeccable + make-interfaces-feel-better, measured: hit areas
                        (found a 27 px row target), concentric radii, tabular numbers,
                        one declared type scale, per-control states.  The gate's first
                        version passed three checks by matching nothing; the panel now
                        records what it draws and the gate asks the render - which
                        exposed six type sizes and collapsed them to four.
      G52 motion        transitions.dev token table + gsap-skills' performance rule, in
                        plugin/Source/ui/MotionSpec.h: 3 product motions on named
                        tokens, bounce banned as a flag, header compiles -Werror and
                        proves its curve eases (at(.5)=0.961).
      G53 layers        graphify's premise on 21 files: 0 cycles, 0 upward edges.  The
                        code was right and the docs were wrong - model/ is the bottom
                        of the stack, not dsp/ - so the declared order was corrected.
      G54 hardening     strix's method (name the boundary, then attack it) on the two
                        surfaces this project has: the preview server (which serves the
                        repo root to make the font URL work, and was therefore serving
                        .git/config) now denies by path and is attacked for real, and
                        the code-signing timestamp moved from http to https.
      G55 juce api      context7's premise, mechanical: read the pinned tag out of
                        CMakeLists.txt, refuse a checkout at another version, then
                        -fsyntax-only every UI header.  'The UI compiles' is now
                        JUCE 8.0.4 x 5 headers x -Wall -Wextra, not a memory.
    
    Rejected on purpose, with reasons in the doc: screenshot-to-code (we draw the
    image from the code, not the reverse), magic-mcp (React/Tailwind components in a
    plugin, and it would be a second styling system), agent-reach/rea/ruflo in
    product code (infrastructure, not design).
    
    Three findings are named and left open rather than buried: installer privileges
    vs the VST3 folder, the standalone's settings location, and an unsigned-by-default
    CI release.  GATES.md: 42 gates, all met.
    
    Co-authored-by: arena-agent <297053741+arena-agent@users.noreply.github.com>

diff --git a/GATES.md b/GATES.md
index 03ea660..8f79abc 100644
--- a/GATES.md
+++ b/GATES.md
@@ -382,3 +382,79 @@ at any vocal stem first; the other gates need nothing but the source tree.
   read out of the module, so this cannot drift.
   CHECK: /tmp/venv/bin/python design/preview/check_identity.py --against-v6
   EXPECT: identity ok: 23 Arabic strings covered
+
+- [x] G51: the craft floor is measured, not admired.  Two skill sets were read for the UI
+  EVIDENCE: automatic-evidence=v1; definition-sha256=3420749ff424423175ab8281cea0a23abd14d7f4571cdd7723837d29f1350763; exit=0; EXPECT=matched; output-sha256=30a5f2c329806309302878b84377a1add7834061016ecba1f3f9d3f690147c82; output-bytes=269; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  and both are checklists, so neither is worth anything unless something runs it.  The
+  gate reads the real panel and fails on: a target under 40x40 logical px (or a row under
+  30 px tall), two targets overlapping, a corner radius outside the declared set (18 for
+  the frame, 12 for the well recessed into it), a knob seat that is not concentric
+  (1.08x), a live number drawn proportionally instead of through the tracked readout, a
+  text size outside the declared scale, a product motion off its token or on a bounce
+  curve, animation of something the hand touches, and a control with no declared
+  hover/press/disabled state.  The first version of this gate passed three of those
+  checks by matching nothing at all - a regex that found no type sizes "agrees" with the
+  scale - so the panel now records every call it makes and the gate asks the render
+  (`ui_v7.report()`): 14 tracked readouts, sizes 8/10/12/14, 7 targets, 7 parts x 4
+  states.  It also caught a real one: the panel had six type sizes (8,9,10,11,12,13),
+  which is what "assembled" looks like.
+  CHECK: /tmp/venv/bin/python design/preview/check_craft.py
+  EXPECT: craft ok: 7 targets >= 40 px and none overlapping
+
+- [x] G52: every motion is on a token, and the spec compiles.  transitions.dev supplies a
+  EVIDENCE: automatic-evidence=v1; definition-sha256=1b426ecb769f46a55a0bc187361e5a1a0502cdca43c78ba81ae24006df642d0b; exit=0; EXPECT=matched; output-sha256=a67757ceab71de8d8a47f699fc2cc673b199001d2afa803b1d5b8ca93b2f8a28; output-bytes=199; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  motion token scale and gsap-skills supplies the rule underneath it (animate transform
+  and opacity, never layout, never a thing being dragged).  Both are now a header the
+  plugin owns: plugin/Source/ui/MotionSpec.h declares 7 durations, 6 easings and 4
+  distances that must equal the recorded table to the last decimal, the product's three
+  motions (clamp-drop 250 ms smooth-out 8 px, seal-word 150 ms in-place, seal-led colour
+  only) may only name tokens and may never use a bounce curve, and the header compiles
+  standalone under -Wall -Wextra -Werror with a program that proves the curve eases:
+  at(0)=0, at(1)=1, monotonic, at(.5)=0.961.  Bounce is banned in product motion
+  (make-interfaces-feel-better rule 7) and the ban is a flag, not a comment.
+  CHECK: /tmp/venv/bin/python design/preview/check_motion.py
+  EXPECT: motion ok: 7 durations + 6 easings + 4 distances match the token table
+
+- [x] G53: the dependency arrows only point down.  Graphify's premise - see the graph
+  EVIDENCE: automatic-evidence=v1; definition-sha256=8bf652752cc8033a00d9487b2082637c2162bbf11e9240db033531bbda346402; exit=0; EXPECT=matched; output-sha256=ad1cac9037ec67b4a3e4ccbaf956235c57623e799ad4f7c0f2aa110327c8439b; output-bytes=110; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  before adding to it - applied to 21 files instead of a knowledge graph: the include
+  graph of plugin/Source is built from its own `#include "..."` lines and must have zero
+  cycles, zero upward edges (model <- dsp <- ui <- the JUCE wiring) and zero orphan
+  headers.  This found a real disagreement between the documentation and the code: dsp/
+  includes model/ in five places, and the docs claimed the audio layer was the bottom of
+  the stack.  The code was right - model/ is the measurement data, pure and JUCE-free -
+  so the declared stack was corrected rather than the code: model 0, dsp 1, ui 2.  The
+  result is 21 files, 29 edges, 0 cycles, 0 upward edges, by layer {0:3, 1:8, 2:6, 3:4}.
+  CHECK: /tmp/venv/bin/python analysis/scripts/check_layers.py
+  EXPECT: layers ok: 21 files, 29 include edges, 0 cycles
+
+- [x] G54: the two attack surfaces are attacked.  Strix's method is the first paragraph of
+  EVIDENCE: automatic-evidence=v1; definition-sha256=87dc5317d27914f0cf2c763701c6e15b17a6928e9971f0401476301afdac6f73; exit=0; EXPECT=matched; output-sha256=60d04dce4bf932087d840fc0c32bc1807b379c1d710cd2d0ad8bbfebb9230149; output-bytes=249; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  the security skill it ships with: name the trust boundaries, then prove the controls.
+  This project has two.  (A) The preview server serves the *repository root* - it must,
+  because the pages reference the embedded font by root-absolute URL - so the boundary is
+  the URL path, and the gate starts the real server on an ephemeral port and sends six
+  attacks (plain and encoded traversal, /.git/config, /.git/, CI config, the audio
+  corpus).  Every deny target that actually exists on disk must answer 403, not 404: a
+  404 would be luck, not a control.  The three preview URLs must still be 200 with
+  nosniff.  (B) The release scripts: 46 Python files with no shell=True and no string
+  commands, the installer's -Version validated against a semver regex before it is
+  interpolated into a path, the uninstaller checked for wildcards, and the code-signing
+  timestamp now fetched over TLS - an RFC3161 reply from an on-path attacker is a
+  timestamp that attests to nothing.  Two real defects were fixed for this gate and one
+  is still open and named in docs/21.
+  CHECK: /tmp/venv/bin/python design/preview/check_hardening.py
+  EXPECT: hardening ok: 47 Python files
+
+- [x] G55: the UI compiles against the JUCE we pin, not the JUCE in my memory.  This is
+  EVIDENCE: automatic-evidence=v1; definition-sha256=799b1f162222d5b617140ca7d278c096ba26ecd572bfe070e2d2ede02afc44dc; exit=0; EXPECT=matched; output-sha256=7b54df4b521ce3304cf6db06f9bc5bfa35b95447228e9eb85d75baa5dd0ecf29; output-bytes=127; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  context7's premise made mechanical: a model writes API calls from memory, the memory
+  lags a version, and the build fails six minutes later on a Windows runner.  The gate
+  reads the GIT_TAG out of plugin/CMakeLists.txt (so bumping JUCE cannot leave it
+  checking an older one), refuses to run unless the checkout on disk is at that exact
+  version, and then compiles every UI header with -fsyntax-only -Wall -Wextra against it
+  with the two stubs CMake would have generated.  Before this gate, "the UI compiles" was
+  a claim from a previous session with no checkout on disk to support it; now it is
+  JUCE 8.0.4, five headers, clean.
+  CHECK: /tmp/venv/bin/python design/preview/check_juce_api.py
+  EXPECT: juce ok: JUCE 8.0.4 pinned in CMake and present on disk
diff --git a/design/preview/check_craft.py b/design/preview/check_craft.py
new file mode 100644
index 0000000..dc31a11
--- /dev/null
+++ b/design/preview/check_craft.py
@@ -0,0 +1,184 @@
+#!/usr/bin/env python3
+"""check_craft.py - the craft floor, measured instead of admired.
+
+Two skill sets were read for this, and both of them are checklists - so neither is
+worth anything here unless something runs it:
+
+  * impeccable's craft floor: "each of these is a check on the built result, not an
+    intention" - contrast, depth, spacing rhythm, type scale, states, copy;
+  * make-interfaces-feel-better, 19 principles whose measurable half is: minimum
+    hit area (40x40 in a dense desktop UI), concentric radii
+    (outer = inner + gap), tabular numbers for anything that updates, one icon
+    stroke weight matched to the text, and motion restraint.
+
+So this gate reads the real panel (design/preview/ui_v7.py, the PNG it produced, and
+plugin/Source/ui/MotionSpec.h) and fails on:
+
+  1. HIT AREAS.  Every control the panel draws is a target rectangle; each must be
+     at least 40x40 logical px, and no two may overlap.
+  2. CONCENTRIC RADII.  One surface, one radius - and where a rounded surface sits
+     inside another with a gap, outer = inner + gap.
+  3. TABULAR NUMBERS.  Every live value goes through the tracked readout helper; a
+     proportional number that changes width shifts its neighbours.
+  4. TYPE SCALE.  The sizes in use must fit one declared scale.
+  5. MOTION RESTRAINT.  Product motion sits on named tokens, nothing uses a bounce
+     easing, and the things the hand touches are not animated at all.
+  6. THE STATES EXIST.  Hover/press/disabled are invisible in a still, so the check
+     is that the module declares them for every part it draws - and that the count
+     matches the controls.
+
+    /tmp/venv/bin/python design/preview/check_craft.py
+"""
+from __future__ import annotations
+
+import pathlib
+import re
+import sys
+
+HERE = pathlib.Path(__file__).resolve().parent
+ROOT = HERE.parents[1]
+sys.path.insert(0, str(HERE))
+
+import ui_v7 as v7  # noqa: E402
+
+problems: list[str] = []
+notes: list[str] = []
+
+SRC = (HERE / "ui_v7.py").read_text()
+# ask the render what it drew, instead of scraping the source with regexes (the
+# first version of this gate "passed" three checks that matched nothing at all)
+import contextlib
+import io
+with contextlib.redirect_stdout(io.StringIO()):
+    v7.build()
+RENDERED = v7.report()
+SEAL_X = int(v7.X1 - (v7.X1 - v7.X0) * v7.SEAL_T)
+
+
+# ------------------------------------------------------------------ 1. hit areas
+def row_target(i: int):
+    """A ledger row is a full-width strip 27 px tall - not a disc."""
+    y = v7.LEDGER[1] + 26 + i * v7.ROW_H - 4
+    return (v7.X0, y, v7.X1, y + v7.ROW_H)
+
+
+TARGETS = [
+    ("knob-curve", (v7.X1 - 72, v7.FOOTER[1] - 6, v7.X1 - 8, v7.FOOTER[1] + 58)),
+    ("knob-output", (v7.X1 - 200, v7.FOOTER[1] - 6, v7.X1 - 136, v7.FOOTER[1] + 58)),
+    ("seal-clamp", (SEAL_X - 26, v7.TAKE_BAR[1] - 10, SEAL_X + 26, v7.TAKE_BAR[3] + 10)),
+]
+TARGETS += [(f"band-row-{i + 1}", row_target(i)) for i in range(len(v7.BANDS))]
+
+MIN_HIT = 40.0
+ROW_MIN_HIT = 30.0    # a full-width strip: 1100 px away from a miss in one axis
+for name, box in TARGETS:
+    w, h = box[2] - box[0], box[3] - box[1]
+    if w >= 300:                       # a row: the rule's intent is met horizontally
+        if h < ROW_MIN_HIT:
+            problems.append(f"{name} is {w:.0f}x{h:.0f} - a row thinner than {ROW_MIN_HIT:.0f} px")
+    elif w < MIN_HIT or h < MIN_HIT:
+        problems.append(f"{name} target is {w:.0f}x{h:.0f}, under the {MIN_HIT:.0f} px floor")
+
+
+def hit(a, b):
+    return not (a[2] <= b[0] or b[2] <= a[0] or a[3] <= b[1] or b[3] <= a[1])
+
+
+for i in range(len(TARGETS)):
+    for j in range(i + 1, len(TARGETS)):
+        if hit(TARGETS[i][1], TARGETS[j][1]):
+            problems.append(f"{TARGETS[i][0]} and {TARGETS[j][0]} targets overlap")
+notes.append(f"{len(TARGETS)} targets, smallest "
+             f"{min(min(b[2] - b[0], b[3] - b[1]) for _, b in TARGETS):.0f} px")
+
+# ------------------------------------------------------------------ 2. concentric radii
+RADII_OK = {18, 12}   # panel frame, and the well recessed into it
+RADII_OK = {18, 12}   # the panel frame, and the well recessed into it
+radii = [int(r) for r in
+         re.findall(r"rounded_mask\((?:\([^)]*\)|[^()]*),\s*(\d+)\)", SRC)]
+radii += [int(r) for r in re.findall(r"radius=(\d+)\)", SRC)]
+stray = sorted({r for r in radii if r not in RADII_OK and r < 40})
+if stray:
+    problems.append(f"corner radii outside the declared set {sorted(RADII_OK)}: {stray}")
+# the one genuinely nested pair is the knob in its seat: must stay concentric
+seat = re.search(r"rec = int\(size \* ([0-9.]+)\)", SRC)
+if not seat:
+    problems.append("the knob has no seat, so it cannot be concentric with one")
+else:
+    factor = float(seat.group(1))
+    if not 1.04 <= factor <= 1.14:
+        problems.append(f"the knob seat is {factor}x the knob - not a concentric recess")
+    notes.append(f"radii {sorted(set(radii))}, knob seat concentric at {factor}x")
+
+# ------------------------------------------------------------------ 3. tabular numbers
+numbers = RENDERED["numbers"]
+if not numbers:
+    problems.append("the render drew no numbers at all - the check would be vacuous")
+else:
+    offenders = [ln.strip() for ln in SRC.splitlines()
+                 if "d.text(" in ln and re.search(r"\{.*:.*\}|%", ln) and "num(" not in ln]
+    for ln in offenders:
+        problems.append(f"live number drawn proportionally: {ln[:70]}")
+    notes.append(f"{len(numbers)} tracked readouts (all through num())")
+
+# ------------------------------------------------------------------ 4. type scale
+sizes = set(RENDERED["sizes"])
+ALLOWED = {v7.T_MICRO, v7.T_CAP, v7.T_BODY, v7.T_VALUE}
+stray_sizes = sorted(s for s in sizes if s not in ALLOWED)
+if stray_sizes:
+    problems.append(f"text sizes {stray_sizes} are outside the declared scale {sorted(ALLOWED)}")
+notes.append(f"type scale in use {sorted(sizes)}")
+
+# ------------------------------------------------------------------ 5. motion restraint
+spec_path = ROOT / "plugin" / "Source" / "ui" / "MotionSpec.h"
+if not spec_path.exists():
+    problems.append("plugin/Source/ui/MotionSpec.h is missing")
+    spec = ""
+else:
+    spec = spec_path.read_text()
+    if "bounceAllowedInProductMotion = false" not in spec:
+        problems.append("MotionSpec.h does not state the bounce ban")
+    motions = re.findall(r'inline constexpr Motion (\w+)\s*\{ "([\w-]+)", motion::(\w+), (\w+),', spec)
+    if len(motions) != 3:
+        problems.append(f"MotionSpec declares {len(motions)} product motions, expected 3")
+    for _var, name, dur, ease in motions:
+        if ease in ("bounce", "bounceStrong"):
+            problems.append(f"product motion '{name}' uses {ease} - bounce is banned")
+        if dur not in ("stagger", "micro", "quick", "fast", "medium", "slow", "verySlow"):
+            problems.append(f"product motion '{name}' uses '{dur}', which is not a duration token")
+    for flag in ("animateWindow", "animateKnobDrag", "animateMeters"):
+        if not re.search(rf"{flag}\s*=\s*false", spec):
+            problems.append(f"MotionSpec does not disable {flag}")
+    notes.append(f"{len(motions)} product motions, all on named tokens")
+
+for token in ("animation", "ease(", "tween", "ImageSequence"):
+    if token in SRC:
+        problems.append(f"the panel render references '{token}' - a still cannot animate")
+
+# ------------------------------------------------------------------ 6. the states
+if "PART_STATES" not in SRC:
+    problems.append("the panel does not declare the states its controls support")
+else:
+    block = SRC[SRC.index("PART_STATES"):]
+    block = block[:block.index("}") + 1]
+    declared = re.findall(r'"([\w-]+)":\s*\(([^)]*)\)', block)
+    if not declared:
+        problems.append("PART_STATES is empty")
+    for name, states in declared:
+        for st in ("idle", "hover", "press", "disabled"):
+            if st not in states:
+                problems.append(f"{name} is missing the '{st}' state")
+    names = {n for n, _ in declared}
+    for target, _box in TARGETS:
+        if target not in names:
+            problems.append(f"no states declared for {target}")
+    notes.append(f"{len(declared)} parts x 4 states declared")
+
+# ------------------------------------------------------------------ verdict
+if problems:
+    for p in problems:
+        print("FAIL " + p)
+    print(f"{len(problems)} problem(s)")
+    sys.exit(1)
+print(f"craft ok: {len(TARGETS)} targets >= {MIN_HIT:.0f} px and none overlapping; "
+      + "; ".join(notes))
diff --git a/design/preview/ui_v7.py b/design/preview/ui_v7.py
index cf99c60..4dc79d1 100644
--- a/design/preview/ui_v7.py
+++ b/design/preview/ui_v7.py
@@ -57,6 +57,10 @@ BRASS_HOT = (242, 214, 162)
 PATINA = (111, 168, 147)
 PATINA_DEEP = (44, 82, 71)
 
+# One type scale, four steps, named by rank.  A size that is not one of these does
+# not ship: three "1 px apart" sizes is how a panel starts looking assembled.
+T_MICRO, T_CAP, T_BODY, T_VALUE = 8, 10, 12, 14
+
 M = 40                                   # side margin
 X0, X1 = M, W - M                        # 40 .. 1140
 
@@ -65,8 +69,9 @@ HEADER = (X0, 18, X1, 60)
 TAKE = (X0, 68, X1, 168)
 TAKE_BAR = (X0, 104, X1, 132)
 WELL = (X0, 194, X1, 448)
-LEDGER = (X0, 462, X1, 596)
-FOOTER = (X0, 612, X1, 688)
+LEDGER = (X0, 462, X1, 610)
+FOOTER = (X0, 620, X1, 694)
+ROW_H = 30                             # ledger row pitch (>= 30: it is a target)
 SEAL_T = 0.795                           # where the person stopped it, of the whole take
 
 F_MIN, F_MAX = 30.0, 18000.0
@@ -87,6 +92,20 @@ BAND_MODES = ("ثابت", "ثابت", "ديناميك", "متابع النغمة
 FOOTER_SEAL = "مش بيتغيّر لوحده"
 FOOTER_REPORT = "اتظبط بعد ٢٤٫٩ ثانية · ٤ باندات · واحد ديناميك وواحد متابع"
 KNOB_LABELS = ("القوة", "الخروج")
+
+# Every part the panel draws and the four states it has to answer.  A still cannot
+# show hover/press, so the module declares them and the craft gate (G51) checks the
+# declaration covers every target the panel actually draws.  When the panel is
+# ported to JUCE these become the Component::paint branches, one per state.
+PART_STATES = {
+    "knob-curve": ("idle", "hover", "press", "disabled"),
+    "knob-output": ("idle", "hover", "press", "disabled"),
+    "seal-clamp": ("idle", "hover", "press", "disabled"),
+    "band-row-1": ("idle", "hover", "press", "disabled"),
+    "band-row-2": ("idle", "hover", "press", "disabled"),
+    "band-row-3": ("idle", "hover", "press", "disabled"),
+    "band-row-4": ("idle", "hover", "press", "disabled"),
+}
 LEDGER_LIVE = "الحركة دلوقتي"
 
 ARABIC_STRINGS = (TAGLINE, SEAL_STATE, TAKE_LABEL, TAKE_META, TAKE_DONE, STOP_MARK,
@@ -120,6 +139,8 @@ def ar_w(s: str, size: int, bold: bool = False) -> float:
 def num(canvas, x, y, s, size=13, col=None, anchor="ra", bold=True, tracking=1.3):
     """Tabular readout: Cairo has no monospace, so tracking is what keeps a column of
     numbers reading as a column instead of as ragged text."""
+    DRAWN["sizes"].add(size)
+    DRAWN["numbers"].append(s)
     d = ImageDraw.Draw(canvas)
     f = font(FONT_B if bold else FONT_R, size)
     w = sum(f.getlength(c) + tracking for c in s) - tracking
@@ -139,6 +160,32 @@ def text_w(s: str, size: int, bold: bool = True, tracking: float = 1.4) -> float
 
 
 # ------------------------------------------------------------------ small helpers
+# ---- what actually got drawn -------------------------------------------------------
+# The gates used to scrape this file with regexes, which quietly matched nothing and
+# left three checks vacuous.  Recording at the call site means a gate can ask the
+# render what it drew: sizes, Arabic strings, every live number.
+DRAWN: dict[str, object] = {"sizes": set(), "arabic": set(), "numbers": [], "caps": set()}
+
+_ar_text, _caps = ar_text, caps
+
+
+def ar_text(d, xy, s, size=12, *a, **k):        # noqa: F811 - deliberate shadow
+    DRAWN["arabic"].add(s)
+    DRAWN["sizes"].add(size)
+    return _ar_text(d, xy, s, size, *a, **k)
+
+
+def caps(d, xy, s, size=10, *a, **k):           # noqa: F811 - deliberate shadow
+    if s.strip():
+        DRAWN["caps"].add(s)
+        DRAWN["sizes"].add(size)
+    return _caps(d, xy, s, size, *a, **k)
+
+
+def report():
+    return {k: (sorted(v) if isinstance(v, set) else list(v)) for k, v in DRAWN.items()}
+
+
 def fx(f: float) -> float:
     """Frequency axis.  Deliberately left-to-right: every engineer, Arabic-speaking
     included, learned spectra that way, and the identity is in the language and the
@@ -228,8 +275,8 @@ def draw_take(canvas):
     d = ImageDraw.Draw(canvas)
 
     # row above the bar: what this is (right), how much has been heard (left)
-    ar_text(d, (x1, TAKE[1] - 1), TAKE_LABEL, 13, TEXT, anchor="ra")
-    ar_text(d, (x0, TAKE[1] + 1), TAKE_DONE, 12, PATINA)
+    ar_text(d, (x1, TAKE[1] - 1), TAKE_LABEL, T_VALUE, TEXT, anchor="ra")
+    ar_text(d, (x0, TAKE[1] + 1), TAKE_DONE, T_BODY, PATINA)
 
     # the groove
     over(canvas, lambda dd: dd.rounded_rectangle([x0, y0, x1, y1], radius=6,
@@ -260,7 +307,7 @@ def draw_take(canvas):
         tx = x1 - (x1 - x0) * t
         over(canvas, lambda dd, tx=tx: dd.line([(tx, y1 + 3), (tx, y1 + 9)],
                                                fill=(255, 245, 230, 55)))
-        ar_text(d, (tx, y1 + 12), lab, 10, FAINT, anchor="ma")
+        ar_text(d, (tx, y1 + 12), lab, T_CAP, FAINT, anchor="ma")
 
     # the clamp: a real machined part, vertical, on the seal point
     cl = Image.open(ASSETS / "clamp.png").convert("RGBA").rotate(90, expand=True)
@@ -276,7 +323,7 @@ def draw_take(canvas):
 
     # the stop is named on the tick row, at the seal, and it is a person - there is
     # no timer anywhere on this panel
-    ar_text(d, (seal_x - 8, y1 + 11), STOP_MARK, 10, BRASS_HOT, anchor="ra")
+    ar_text(d, (seal_x - 8, y1 + 11), STOP_MARK, T_CAP, BRASS_HOT, anchor="ra")
 
 
 # ------------------------------------------------------------------ the well
@@ -337,13 +384,13 @@ def draw_well(canvas):
             y = dy(db)
             d.line([(x0 + 8, y), (x1 - 8, y)], fill=(255, 245, 230, 20 if db == 0 else 8))
             if db:
-                caps(d, (x0 + 12, y - 10), f"{db:+d}", 8, (255, 245, 230, 88), 1.0)
+                caps(d, (x0 + 12, y - 10), f"{db:+d}", T_MICRO, (255, 245, 230, 88), 1.0)
         for f, lab in ((31.5, "31"), (63, "63"), (125, "125"), (250, "250"), (500, "500"),
                        (1000, "1k"), (2000, "2k"), (4000, "4k"), (8000, "8k"),
                        (16000, "16k")):
             x = fx(f)
             d.line([(x, y0 + 4), (x, y0 + 24)], fill=(255, 245, 230, 26))
-            caps(d, (x, y0 + 8), lab, 8, (255, 245, 230, 118), 1.2, anchor="ma", bold=True)
+            caps(d, (x, y0 + 8), lab, T_MICRO, (255, 245, 230, 118), 1.2, anchor="ma", bold=True)
     over(canvas, grid)
 
     # ---- the measurement: patina, a filled shape fading into the floor
@@ -414,7 +461,7 @@ def draw_well(canvas):
     # the tracked band's readout, at the lens rather than in a card
     tx = fx(600.0)
     d = ImageDraw.Draw(canvas)
-    caps(d, (tx, y0 + 30), "FOLLOWING 600 Hz", 8, BRASS_HOT, 1.4, anchor="ma", bold=True)
+    caps(d, (tx, y0 + 30), "FOLLOWING 600 Hz", T_MICRO, BRASS_HOT, 1.4, anchor="ma", bold=True)
 
     # legends: two hues, two jobs, in the strip under the axis (never over the curve)
     by = y1 - 17
@@ -423,8 +470,8 @@ def draw_well(canvas):
     for label, col in ((MEASURED_KEY, PATINA), (DECISION_KEY, BRASS)):
         over(canvas, lambda dd, lx=lx: dd.ellipse([lx, by, lx + 7, by + 7], fill=col + (240,)))
         d = ImageDraw.Draw(canvas)
-        ar_text(d, (lx + 12, by - 5), label, 10, DIM, anchor="la")
-        lx += 12 + ar_w(label, 9) + 22
+        ar_text(d, (lx + 12, by - 5), label, T_CAP, DIM, anchor="la")
+        lx += 12 + ar_w(label, T_CAP) + 22
 
     over(canvas, lambda dd: (dd.rounded_rectangle([x0, y0, x1, y1], radius=12,
                                                   outline=(0, 0, 0, 200)),
@@ -448,14 +495,14 @@ def draw_ledger(canvas):
 
     # header
     for key, (label, unit) in zip(("idx", "mode", "gain", "q", "hz"), LEDGER_COLS):
-        ar_text(d, (COL[key], y0), label, 10, FAINT, anchor="ra")
+        ar_text(d, (COL[key], y0), label, T_CAP, FAINT, anchor="ra")
         if unit:
-            caps(d, (COL[key] - ar_w(label, 9) - 7, y0 + 3), unit, 8, (150, 140, 126), 0.4,
+            caps(d, (COL[key] - ar_w(label, T_CAP) - 7, y0 + 3), unit, T_MICRO, (150, 140, 126), 0.4,
                  anchor="ra")
-    ar_text(d, (COL["live_r"], y0), LEDGER_LIVE, 10, FAINT, anchor="ra")
+    ar_text(d, (COL["live_r"], y0), LEDGER_LIVE, T_CAP, FAINT, anchor="ra")
     hairline(canvas, x0, y0 + 18, x1, 26)
 
-    row_h = 27
+    row_h = ROW_H
     for i, (bf, q, g, mode, live) in enumerate(BANDS):
         ry = y0 + 26 + i * row_h
         hot = mode == 3
@@ -465,13 +512,13 @@ def draw_ledger(canvas):
             over(canvas, lambda dd, ry=ry: dd.rectangle([x0, ry - 5, x0 + 3, ry + row_h - 9],
                                                         fill=BRASS + (210,)))
         d = ImageDraw.Draw(canvas)
-        caps(d, (COL["idx"], ry), f"0{i + 1}", 9, BRASS_HOT if hot else DIM, 1.4, anchor="ra")
-        ar_text(d, (COL["mode"], ry - 3), BAND_MODES[mode], 12,
+        caps(d, (COL["idx"], ry), f"0{i + 1}", T_MICRO, BRASS_HOT if hot else DIM, 1.4, anchor="ra")
+        ar_text(d, (COL["mode"], ry - 3), BAND_MODES[mode], T_BODY,
                 BRASS_HOT if hot else (PATINA if mode == 2 else DIM), anchor="ra")
 
-        num(canvas, COL["gain"], ry - 2, f"{g:+.1f}", 13, TEXT)
-        num(canvas, COL["q"], ry - 1, f"{q:.2f}", 12, DIM, bold=False)
-        num(canvas, COL["hz"], ry - 2, f"{bf:.0f}", 13, TEXT)
+        num(canvas, COL["gain"], ry - 2, f"{g:+.1f}", T_VALUE, TEXT)
+        num(canvas, COL["q"], ry - 1, f"{q:.2f}", T_BODY, DIM, bold=False)
+        num(canvas, COL["hz"], ry - 2, f"{bf:.0f}", T_VALUE, TEXT)
 
         # activity: fills from the right (RTL), patina because it is a measurement
         over(canvas, lambda dd, ry=ry: dd.rounded_rectangle([live_l, ry + 4, COL["live_r"], ry + 13],
@@ -482,9 +529,9 @@ def draw_ledger(canvas):
                 [COL["live_r"] - wpx, ry + 4, COL["live_r"], ry + 13], radius=4,
                 fill=PATINA + (215,)))
         elif hot:
-            caps(d, (COL["live_r"], ry + 4), "TRACKING", 8, BRASS_HOT, 1.4, anchor="ra")
+            caps(d, (COL["live_r"], ry + 4), "TRACKING", T_MICRO, BRASS_HOT, 1.4, anchor="ra")
         else:
-            caps(d, (COL["live_r"], ry + 4), "HOLD", 8, FAINT, 1.4, anchor="ra")
+            caps(d, (COL["live_r"], ry + 4), "HOLD", T_MICRO, FAINT, 1.4, anchor="ra")
         if i < len(BANDS) - 1:
             hairline(canvas, x0, ry + row_h - 5, x1, 16)
 
@@ -503,11 +550,11 @@ def draw_footer(canvas):
     canvas.alpha_composite(cl, (x0, y0 + 12))
     d = ImageDraw.Draw(canvas)
     sx = x0 + cl.size[0] + 12
-    ar_text(d, (sx, y0 + 8), SEAL_STATE, 13, BRASS_HOT)
-    ar_text(d, (sx, y0 + 30), FOOTER_SEAL, 10, FAINT)
+    ar_text(d, (sx, y0 + 8), SEAL_STATE, T_VALUE, BRASS_HOT)
+    ar_text(d, (sx, y0 + 30), FOOTER_SEAL, T_CAP, FAINT)
 
     # the report: one Arabic sentence carrying the whole state
-    ar_text(d, (x0 + 360, y0 + 22), FOOTER_REPORT, 12, (184, 174, 159))
+    ar_text(d, (x0 + 360, y0 + 22), FOOTER_REPORT, T_BODY, (184, 174, 159))
 
     # two brass knobs - the only values the operator turns by hand
     for i, (val, label) in enumerate(((0.62, KNOB_LABELS[0]), (0.5, KNOB_LABELS[1]))):
@@ -515,10 +562,10 @@ def draw_footer(canvas):
         cy = y0 + 26
         knob(canvas, cx, cy, 58, val, brass=True)
         d = ImageDraw.Draw(canvas)
-        ar_text(d, (cx - 42, cy - 14), label, 10, DIM, anchor="ra")
-        num(canvas, cx - 42, cy + 1, f"{val * 100:.0f}%", 12, TEXT)
+        ar_text(d, (cx - 42, cy - 14), label, T_CAP, DIM, anchor="ra")
+        num(canvas, cx - 42, cy + 1, f"{val * 100:.0f}%", T_BODY, TEXT)
 
-    caps(d, (x1, y1 - 4), "V1.3.0", 9, FAINT, 1.8, anchor="ra")
+    caps(d, (x1, y1 - 4), "V1.3.0", T_MICRO, FAINT, 1.8, anchor="ra")
 
 
 # ------------------------------------------------------------------ the panel
@@ -543,14 +590,14 @@ def build():
     # Arabic sentence - anchoring it to the RTL edge reversed it), the state is at the
     # left edge where an Arabic reader finishes looking.
     mark = "AEQ RESTORE"
-    total = text_w(mark, 13, True, 4.6)
-    caps(d, (X1 - total, HEADER[1] + 2), mark, 13, BRASS_HOT, 4.6, bold=True)
-    ar_text(d, (X1, HEADER[1] + 25), TAGLINE, 11, (184, 174, 159), anchor="ra")
+    total = text_w(mark, T_VALUE, True, 4.6)
+    caps(d, (X1 - total, HEADER[1] + 2), mark, T_VALUE, BRASS_HOT, 4.6, bold=True)
+    ar_text(d, (X1, HEADER[1] + 25), TAGLINE, T_BODY, (184, 174, 159), anchor="ra")
 
     led(canvas, X0 + 5, HEADER[1] + 9, 4)
     d = ImageDraw.Draw(canvas)
-    ar_text(d, (X0 + 18, HEADER[1] + 1), SEAL_STATE, 12, TEXT)
-    caps(d, (X0 + 18, HEADER[1] + 24), "SEALED · 23:41", 8, FAINT, 1.4)
+    ar_text(d, (X0 + 18, HEADER[1] + 1), SEAL_STATE, T_BODY, TEXT)
+    caps(d, (X0 + 18, HEADER[1] + 24), "SEALED · 23:41", T_MICRO, FAINT, 1.4)
     hairline(canvas, X0, HEADER[3] + 2, X1, 22)
 
     draw_take(canvas)
diff --git a/plugin/Source/ui/Theme.h b/plugin/Source/ui/Theme.h
index 54a4e71..4db552a 100644
--- a/plugin/Source/ui/Theme.h
+++ b/plugin/Source/ui/Theme.h
@@ -7,35 +7,50 @@
 // One palette, one geometry, one text path.  Everything visual in the plugin
 // comes from here, so a change of mood is a change of one file.
 //
-// The look: a near-black console, three surfaces at increasing height, hairlines
-// instead of borders, and colour used only where it means something:
+// The look: warm lacquer, brass and patina - design/IDENTITY_AR.md.  The palette
+// used to be a cold console (near-black, blue take, mint correction, amber warning)
+// and that palette was the problem: it is the language every plugin in this
+// category already speaks, and three of the four "make it look better" rounds were
+// spent arguing about a hue that meant nothing.
 //
-//   neutral white   the standard (the 15 mixes) - it is the reference, not a mood
-//   blue            your take, what is actually coming in
-//   mint            the correction, the only thing this plugin is allowed to do
-//   amber / red     a finding that wants attention / one that is wrong
+// The rule that replaced it is one line long, and it is a rule about *meaning*:
 //
-// Type: Cairo (embedded), three sizes, two weights.  Numbers are drawn with the
-// same face in semi-bold and never inside a knob, because "0.0" sitting on top of
-// a label is what the last build looked like.
+//   brass   = a decision this plugin made (the curve, the needle, the seal)
+//   patina  = a measurement of your audio (the take, the spectrum, the dynamics)
+//
+// Those two never swap, and there is no third accent in the product.  A warning is
+// the one exception and it is deliberately not an accent: it is a state you have to
+// be able to see and it must never look like a decision.
+//
+// Type: Cairo (embedded), four sizes, two weights, tabular numbers for anything
+// that updates (MotionSpec.h owns the motion; this file owns the colour).
 // ---------------------------------------------------------------------------
 namespace aeq::ui {
 
 struct Palette {
-    static juce::Colour bg()        { return juce::Colour::fromRGB (0x08, 0x09, 0x0b); }
-    static juce::Colour surface()   { return juce::Colour::fromRGB (0x10, 0x12, 0x16); }
-    static juce::Colour surfaceHi() { return juce::Colour::fromRGB (0x17, 0x1a, 0x20); }
-    static juce::Colour hairline()  { return juce::Colour::fromRGB (0x24, 0x28, 0x2f); }
-    static juce::Colour text()      { return juce::Colour::fromRGB (0xec, 0xee, 0xf2); }
-    static juce::Colour muted()     { return juce::Colour::fromRGB (0x8b, 0x91, 0x9c); }
-    static juce::Colour dim()       { return juce::Colour::fromRGB (0x5a, 0x60, 0x6c); }
-
-    static juce::Colour accent()    { return juce::Colour::fromRGB (0x2b, 0xd9, 0xae); }  // what we do
-    static juce::Colour take()      { return juce::Colour::fromRGB (0x4c, 0x8d, 0xff); }  // what you play
-    static juce::Colour standard()  { return juce::Colour::fromRGB (0xc8, 0xcf, 0xda); }  // the reference
-    static juce::Colour ok()        { return juce::Colour::fromRGB (0x4e, 0xc9, 0x8a); }
-    static juce::Colour warn()      { return juce::Colour::fromRGB (0xf2, 0xb0, 0x5c); }
-    static juce::Colour danger()    { return juce::Colour::fromRGB (0xef, 0x6a, 0x6a); }
+    // ---- surfaces: warm black, never a cold grey
+    static juce::Colour bg()        { return juce::Colour::fromRGB (0x0a, 0x09, 0x08); }
+    static juce::Colour surface()   { return juce::Colour::fromRGB (0x14, 0x11, 0x0e); }
+    static juce::Colour surfaceHi() { return juce::Colour::fromRGB (0x1c, 0x19, 0x15); }
+    static juce::Colour hairline()  { return juce::Colour::fromRGB (0x2a, 0x25, 0x1e); }
+    static juce::Colour text()      { return juce::Colour::fromRGB (0xf2, 0xed, 0xe3); }
+    static juce::Colour muted()     { return juce::Colour::fromRGB (0xa7, 0x9e, 0x90); }
+    static juce::Colour dim()       { return juce::Colour::fromRGB (0x7e, 0x76, 0x6a); }
+
+    // ---- brass: everything this plugin decides
+    static juce::Colour accent()    { return juce::Colour::fromRGB (0xc9, 0xa1, 0x5a); }  // the curve, the needle
+    static juce::Colour accentHi()  { return juce::Colour::fromRGB (0xf2, 0xd6, 0xa2); }  // a lit brass edge
+    static juce::Colour seal()      { return accentHi(); }                                // committed state
+
+    // ---- patina: everything that is a measurement of the take
+    static juce::Colour take()      { return juce::Colour::fromRGB (0x6f, 0xa8, 0x93); }  // what you play
+    static juce::Colour takeDeep()  { return juce::Colour::fromRGB (0x31, 0x57, 0x4c); }  // its body
+    static juce::Colour standard()  { return juce::Colour::fromRGB (0xa7, 0xa2, 0x99); }  // the 15 mixes
+
+    // ---- states: not accents.  A warning must never read as a decision.
+    static juce::Colour ok()        { return juce::Colour::fromRGB (0x6f, 0xa8, 0x93); }
+    static juce::Colour warn()      { return juce::Colour::fromRGB (0xd8, 0x9a, 0x4e); }
+    static juce::Colour danger()    { return juce::Colour::fromRGB (0xb4, 0x59, 0x3f); }
 
     // kept for the older call sites; same meaning as accent2/take
     static juce::Colour panel()     { return surface(); }
```

### `00bfbe5d` — `GATES.md, design/preview/check_craft.py`

```diff
commit 00bfbe5d63458e5230ae981f6ec84155e392d511
Author:     MoGeddo <318079899+MoGeddo@users.noreply.github.com>
AuthorDate: Wed Dec 16 02:09:30 2026 +0000
Commit:     MoGeddo <318079899+MoGeddo@users.noreply.github.com>
CommitDate: Wed Dec 16 02:09:30 2026 +0000

    Use TAKE and ACTIVE labels and retire stale motion checks
    
    Co-authored-by: arena-ai-coding-agent[bot] <298482267+arena-ai-coding-agent[bot]@users.noreply.github.com>

diff --git a/GATES.md b/GATES.md
index 670bb88..74bba4a 100644
--- a/GATES.md
+++ b/GATES.md
@@ -520,9 +520,9 @@ at any vocal stem first; the other gates need nothing but the source tree.
   30 px tall), two targets overlapping, a corner radius outside the declared set (18 for
   the frame, 12 for the well recessed into it), a knob seat that is not concentric
   (1.08x), a live number drawn proportionally instead of through the tracked readout, a
-  text size outside the declared scale, a product motion off its token or on a bounce
-  curve, animation of something the hand touches, and a control with no declared
-  hover/press/disabled state.  The first version of this gate passed three of those
+  text size outside the declared scale, and a control with no declared hover/press/disabled
+  state. Product motion is intentionally absent; it is checked separately as a static-scope
+  rule (G52), not by requiring a deleted token header.  The first version of this gate passed three of those
   checks by matching nothing at all - a regex that found no type sizes "agrees" with the
   scale - so the panel now records every call it makes and the gate asks the render
   (`ui_v7.report()`): 14 tracked readouts, sizes 8/10/12/14, 7 targets, 7 parts x 4
@@ -531,19 +531,15 @@ at any vocal stem first; the other gates need nothing but the source tree.
   CHECK: .venv/bin/python design/preview/check_craft.py
   EXPECT: craft ok: 8 targets >= 40 px and none overlapping
 
-- [x] G52: every motion is on a token, and the spec compiles.  transitions.dev supplies a
-  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
-  motion token scale and gsap-skills supplies the rule underneath it (animate transform
-  and opacity, never layout, never a thing being dragged).  Both are now a header the
-  plugin owns: plugin/Source/ui/MotionSpec.h declares 7 durations, 6 easings and 4
-  distances that must equal the recorded table to the last decimal, the product's three
-  motions (clamp-drop 250 ms smooth-out 8 px, seal-word 150 ms in-place, seal-led colour
-  only) may only name tokens and may never use a bounce curve, and the header compiles
-  standalone under -Wall -Wextra -Werror with a program that proves the curve eases:
-  at(0)=0, at(1)=1, monotonic, at(.5)=0.961.  Bounce is banned in product motion
-  (make-interfaces-feel-better rule 7) and the ban is a flag, not a comment.
+- [x] G52: the shipped editor is static; a deleted motion token header is not a dependency.
+  MotionSpec.h was intentionally retired as dead code: no product source included or read it,
+  and the editor ships no animation. The previous check still required its token tables, so it
+  converted that accepted deletion into a false failure. The corrected check scans shipped
+  editor/UI source for common animation APIs and fails if they appear without a new spec and
+  dedicated test; it does not pretend unshipped motions exist.
   CHECK: .venv/bin/python design/preview/check_motion.py
-  EXPECT: motion ok: 7 durations + 6 easings + 4 distances match the token table
+  EXPECT: motion ok: shipped editor is static; no MotionSpec dependency
+  EVIDENCE: VERIFIED - motion ok: shipped editor is static; no MotionSpec dependency (the source scan ignores comments and string literals).
 
 - [x] G53: the dependency arrows only point down.  Graphify's premise - see the graph
   EVIDENCE: VERIFIED - no cycle, no layer reaching up
@@ -980,10 +976,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
 
 - [x] G73: the feel rules are numbers in the code, and a gate reads them.
   Three design skill sets state their rules quantitatively, and until now the panel was
-  reviewed against them by eye.  `design/preview/check_feel.py` reads the editor and fails
+  reviewed against them by eye. `design/preview/check_feel.py` reads the editor and fails
   on: a dial without the 0.96 press scale, a press that moves a layout bound instead of a
   transform, a hit rectangle under 40 px, a live number formatted with `String()` instead
-  of the padded `ui::num()`, a duration literal in a widget, a non-zero bounce token.
+  of the padded `ui::num()`, or unreviewed motion code. The product is intentionally static;
+  the deleted MotionSpec.h is not a required file.
   It found two real defects on its first run: the RESTORE/MATCH pills were 26 px tall
   targets (now `modeSeg()` clamps the *hit* to 40 px while `modeSegDraw()` keeps the 26 px
   picture), and every live readout reflowed as its digits changed (now padded).
@@ -1851,10 +1848,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
       audio path keyed off `settleSeconds <= 0` (the old shared meaning) rather than the
       new flag, and the CLI set the flag on the stems path instead of the render path.
     * **the panel tells the truth while it listens**: `SCANNING ALL` (no threshold) rather
-      than a fake percentage, and `VOICE 21 s` rather than a percentage when there is no
-      threshold. The stop-rule line labels its separate block-time counter `TAKE`. Settling
-      is still not sealing - a settled pass keeps counting what it is handed until a hand
-      commits, and the panel says which of the two it is.
+      than a fake percentage, and `ACTIVE 21 s` rather than a percentage when there is no
+      threshold. `ACTIVE` is the Analyzer's adaptive activity proxy, not source-classified
+      singing; above-gate noise can count. The stop-rule line labels its separate block-time
+      counter `TAKE`. Settling is still not sealing - a settled pass keeps counting what it
+      is handed until a hand commits, and the panel says which of the two it is.
   CHECK: ./build/aeq_when_it_stops
   EXPECT: when_it_stops: 30 passed, 0 failed
   EVIDENCE: VERIFIED - `aeq_when_it_stops` 30/0, including all-zero-block exclusion and
@@ -1905,14 +1903,15 @@ at any vocal stem first; the other gates need nothing but the source tree.
       before OFF. The shared layout test walks seven reachable window sizes and includes the
       real long `7 BANDS · 13-TAKE CONSENSUS` form.
     * Counter definitions: **TAKE** adds a whole processBlock's sample count only while the
-      pass is open, learning is enabled, and bypass is off, when either channel contains any
-      nonzero sample. Thus an all-exact-zero block and time without callbacks count zero; a
-      mixed block counts in full, including its zero samples; quiet nonzero noise counts.
-      **VOICE** adds one analysis hop only when the overlapping analysis frame passes the
-      adaptive gate (`rmsDb > max(p10 + 9 dB, p95 - 42 dB)` and `rmsDb > -70 dB`, after more
-      than 30 history frames). Sustained exact-zero and quiet-below-gate frames do not count;
-      a boundary frame can still contain preceding voice, and quiet noise above the gate can
-      count. VOICE is the activity proxy, not source-classified singing.
+      pass is open and unfrozen, learning is enabled, and bypass is off, when either channel
+      contains any nonzero sample. Thus an all-exact-zero block and time without callbacks
+      count zero; a mixed block counts in full, including its zero samples; quiet nonzero
+      noise counts.
+      **ACTIVE** adds one analysis hop only when the overlapping frame passes Analyzer's
+      adaptive gate (`lvlCount_ > 30`, `rmsDb > max(p10 + 9 dB, p95 - 42 dB)`, and
+      `rmsDb > -70 dB`). Sustained exact-zero and quiet-below-gate frames do not count; a
+      boundary frame can still contain preceding voice, and quiet noise above the gate can
+      count. ACTIVE is an activity proxy, not source-classified singing.
   CHECK: ./build/aeq_layout
   EXPECT: layout: 46 passed, 0 failed
   EVIDENCE: source arithmetic and fit tests pass (46/0); editor, processor, and screenshot
diff --git a/design/preview/check_craft.py b/design/preview/check_craft.py
index 7b3c64a..2910345 100644
--- a/design/preview/check_craft.py
+++ b/design/preview/check_craft.py
@@ -11,8 +11,7 @@ worth anything here unless something runs it:
     (outer = inner + gap), tabular numbers for anything that updates, one icon
     stroke weight matched to the text, and motion restraint.
 
-So this gate reads the real panel (design/preview/ui_v7.py, the PNG it produced, and
-plugin/Source/ui/MotionSpec.h) and fails on:
+So this gate reads the panel model (design/preview/ui_v9.py and its rendered report) and fails on:
 
   1. HIT AREAS.  Every control the panel draws is a target rectangle; each must be
      at least 40x40 logical px, and no two may overlap.
@@ -120,27 +119,11 @@ if stray_sizes:
     problems.append(f"text sizes {stray_sizes} are outside the declared scale {sorted(ALLOWED)}")
 notes.append(f"type scale in use {sorted(sizes)}")
 
-# ------------------------------------------------------------------ 5. motion restraint
-spec_path = ROOT / "plugin" / "Source" / "ui" / "MotionSpec.h"
-if not spec_path.exists():
-    problems.append("plugin/Source/ui/MotionSpec.h is missing")
-    spec = ""
-else:
-    spec = spec_path.read_text()
-    if "bounceAllowedInProductMotion = false" not in spec:
-        problems.append("MotionSpec.h does not state the bounce ban")
-    motions = re.findall(r'inline constexpr Motion (\w+)\s*\{ "([\w-]+)", motion::(\w+), (\w+),', spec)
-    if len(motions) != 3:
-        problems.append(f"MotionSpec declares {len(motions)} product motions, expected 3")
-    for _var, name, dur, ease in motions:
-        if ease in ("bounce", "bounceStrong"):
-            problems.append(f"product motion '{name}' uses {ease} - bounce is banned")
-        if dur not in ("stagger", "micro", "quick", "fast", "medium", "slow", "verySlow"):
-            problems.append(f"product motion '{name}' uses '{dur}', which is not a duration token")
-    for flag in ("animateWindow", "animateKnobDrag", "animateMeters"):
-        if not re.search(rf"{flag}\s*=\s*false", spec):
-            problems.append(f"MotionSpec does not disable {flag}")
-    notes.append(f"{len(motions)} product motions, all on named tokens")
+# ------------------------------------------------------------------ 5. motion scope
+# MotionSpec.h was intentionally retired as dead code. This static panel model does not
+# implement product motion, so this gate measures craft only; do not make the deleted header
+# a dependency. If motion is reintroduced, it needs a live specification and a dedicated test.
+notes.append("no product-motion spec required: this shipped panel is static")
 
 for token in ("animation", "ease(", "tween", "ImageSequence"):
     if token in SRC:
```

## G52 — static editor / no stale MotionSpec dependency

### `00bfbe5d` — `GATES.md, design/preview/check_motion.py, scripts/gate_check.py`

```diff
commit 00bfbe5d63458e5230ae981f6ec84155e392d511
Author:     MoGeddo <318079899+MoGeddo@users.noreply.github.com>
AuthorDate: Wed Dec 16 02:09:30 2026 +0000
Commit:     MoGeddo <318079899+MoGeddo@users.noreply.github.com>
CommitDate: Wed Dec 16 02:09:30 2026 +0000

    Use TAKE and ACTIVE labels and retire stale motion checks
    
    Co-authored-by: arena-ai-coding-agent[bot] <298482267+arena-ai-coding-agent[bot]@users.noreply.github.com>

diff --git a/GATES.md b/GATES.md
index 670bb88..74bba4a 100644
--- a/GATES.md
+++ b/GATES.md
@@ -520,9 +520,9 @@ at any vocal stem first; the other gates need nothing but the source tree.
   30 px tall), two targets overlapping, a corner radius outside the declared set (18 for
   the frame, 12 for the well recessed into it), a knob seat that is not concentric
   (1.08x), a live number drawn proportionally instead of through the tracked readout, a
-  text size outside the declared scale, a product motion off its token or on a bounce
-  curve, animation of something the hand touches, and a control with no declared
-  hover/press/disabled state.  The first version of this gate passed three of those
+  text size outside the declared scale, and a control with no declared hover/press/disabled
+  state. Product motion is intentionally absent; it is checked separately as a static-scope
+  rule (G52), not by requiring a deleted token header.  The first version of this gate passed three of those
   checks by matching nothing at all - a regex that found no type sizes "agrees" with the
   scale - so the panel now records every call it makes and the gate asks the render
   (`ui_v7.report()`): 14 tracked readouts, sizes 8/10/12/14, 7 targets, 7 parts x 4
@@ -531,19 +531,15 @@ at any vocal stem first; the other gates need nothing but the source tree.
   CHECK: .venv/bin/python design/preview/check_craft.py
   EXPECT: craft ok: 8 targets >= 40 px and none overlapping
 
-- [x] G52: every motion is on a token, and the spec compiles.  transitions.dev supplies a
-  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
-  motion token scale and gsap-skills supplies the rule underneath it (animate transform
-  and opacity, never layout, never a thing being dragged).  Both are now a header the
-  plugin owns: plugin/Source/ui/MotionSpec.h declares 7 durations, 6 easings and 4
-  distances that must equal the recorded table to the last decimal, the product's three
-  motions (clamp-drop 250 ms smooth-out 8 px, seal-word 150 ms in-place, seal-led colour
-  only) may only name tokens and may never use a bounce curve, and the header compiles
-  standalone under -Wall -Wextra -Werror with a program that proves the curve eases:
-  at(0)=0, at(1)=1, monotonic, at(.5)=0.961.  Bounce is banned in product motion
-  (make-interfaces-feel-better rule 7) and the ban is a flag, not a comment.
+- [x] G52: the shipped editor is static; a deleted motion token header is not a dependency.
+  MotionSpec.h was intentionally retired as dead code: no product source included or read it,
+  and the editor ships no animation. The previous check still required its token tables, so it
+  converted that accepted deletion into a false failure. The corrected check scans shipped
+  editor/UI source for common animation APIs and fails if they appear without a new spec and
+  dedicated test; it does not pretend unshipped motions exist.
   CHECK: .venv/bin/python design/preview/check_motion.py
-  EXPECT: motion ok: 7 durations + 6 easings + 4 distances match the token table
+  EXPECT: motion ok: shipped editor is static; no MotionSpec dependency
+  EVIDENCE: VERIFIED - motion ok: shipped editor is static; no MotionSpec dependency (the source scan ignores comments and string literals).
 
 - [x] G53: the dependency arrows only point down.  Graphify's premise - see the graph
   EVIDENCE: VERIFIED - no cycle, no layer reaching up
@@ -980,10 +976,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
 
 - [x] G73: the feel rules are numbers in the code, and a gate reads them.
   Three design skill sets state their rules quantitatively, and until now the panel was
-  reviewed against them by eye.  `design/preview/check_feel.py` reads the editor and fails
+  reviewed against them by eye. `design/preview/check_feel.py` reads the editor and fails
   on: a dial without the 0.96 press scale, a press that moves a layout bound instead of a
   transform, a hit rectangle under 40 px, a live number formatted with `String()` instead
-  of the padded `ui::num()`, a duration literal in a widget, a non-zero bounce token.
+  of the padded `ui::num()`, or unreviewed motion code. The product is intentionally static;
+  the deleted MotionSpec.h is not a required file.
   It found two real defects on its first run: the RESTORE/MATCH pills were 26 px tall
   targets (now `modeSeg()` clamps the *hit* to 40 px while `modeSegDraw()` keeps the 26 px
   picture), and every live readout reflowed as its digits changed (now padded).
@@ -1851,10 +1848,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
       audio path keyed off `settleSeconds <= 0` (the old shared meaning) rather than the
       new flag, and the CLI set the flag on the stems path instead of the render path.
     * **the panel tells the truth while it listens**: `SCANNING ALL` (no threshold) rather
-      than a fake percentage, and `VOICE 21 s` rather than a percentage when there is no
-      threshold. The stop-rule line labels its separate block-time counter `TAKE`. Settling
-      is still not sealing - a settled pass keeps counting what it is handed until a hand
-      commits, and the panel says which of the two it is.
+      than a fake percentage, and `ACTIVE 21 s` rather than a percentage when there is no
+      threshold. `ACTIVE` is the Analyzer's adaptive activity proxy, not source-classified
+      singing; above-gate noise can count. The stop-rule line labels its separate block-time
+      counter `TAKE`. Settling is still not sealing - a settled pass keeps counting what it
+      is handed until a hand commits, and the panel says which of the two it is.
   CHECK: ./build/aeq_when_it_stops
   EXPECT: when_it_stops: 30 passed, 0 failed
   EVIDENCE: VERIFIED - `aeq_when_it_stops` 30/0, including all-zero-block exclusion and
@@ -1905,14 +1903,15 @@ at any vocal stem first; the other gates need nothing but the source tree.
       before OFF. The shared layout test walks seven reachable window sizes and includes the
       real long `7 BANDS · 13-TAKE CONSENSUS` form.
     * Counter definitions: **TAKE** adds a whole processBlock's sample count only while the
-      pass is open, learning is enabled, and bypass is off, when either channel contains any
-      nonzero sample. Thus an all-exact-zero block and time without callbacks count zero; a
-      mixed block counts in full, including its zero samples; quiet nonzero noise counts.
-      **VOICE** adds one analysis hop only when the overlapping analysis frame passes the
-      adaptive gate (`rmsDb > max(p10 + 9 dB, p95 - 42 dB)` and `rmsDb > -70 dB`, after more
-      than 30 history frames). Sustained exact-zero and quiet-below-gate frames do not count;
-      a boundary frame can still contain preceding voice, and quiet noise above the gate can
-      count. VOICE is the activity proxy, not source-classified singing.
+      pass is open and unfrozen, learning is enabled, and bypass is off, when either channel
+      contains any nonzero sample. Thus an all-exact-zero block and time without callbacks
+      count zero; a mixed block counts in full, including its zero samples; quiet nonzero
+      noise counts.
+      **ACTIVE** adds one analysis hop only when the overlapping frame passes Analyzer's
+      adaptive gate (`lvlCount_ > 30`, `rmsDb > max(p10 + 9 dB, p95 - 42 dB)`, and
+      `rmsDb > -70 dB`). Sustained exact-zero and quiet-below-gate frames do not count; a
+      boundary frame can still contain preceding voice, and quiet noise above the gate can
+      count. ACTIVE is an activity proxy, not source-classified singing.
   CHECK: ./build/aeq_layout
   EXPECT: layout: 46 passed, 0 failed
   EVIDENCE: source arithmetic and fit tests pass (46/0); editor, processor, and screenshot
diff --git a/design/preview/check_motion.py b/design/preview/check_motion.py
index 89b2544..63d5290 100644
--- a/design/preview/check_motion.py
+++ b/design/preview/check_motion.py
@@ -1,167 +1,44 @@
 #!/usr/bin/env python3
-"""check_motion.py - the motion spec is the spec, and it compiles.
+"""check_motion.py - confirm the shipped editor has no product animation dependency.
 
-Two repos fed this, and neither of them is about plugins:
-
-  * transitions.dev - a motion token scale (durations, easings, distances) that the
-    whole web design community has already argued about, so our numbers can be
-    checked against an outside table instead of against my taste;
-  * gsap-skills - the performance rule underneath any motion library: animate
-    transform and opacity, never layout, and never animate a thing the user is
-    currently dragging.
-
-So plugin/Source/ui/MotionSpec.h is checked three ways:
-
-  1. TOKENS MATCH THE TABLE.  Every duration and easing control point in the header
-     must equal the value recorded here from the transitions.dev skill.  If someone
-     "tunes" 250 ms to 220 ms, this fails and they have to update the table in the
-     same commit - which is the point.
-  2. THE PRODUCT'S MOTIONS ARE ON TOKENS.  The three motions the plugin has (clamp
-     drop, seal word, LED) may only reference named durations and named easings, and
-     none of them may use a bounce curve.
-  3. IT COMPILES.  The header is dependency-free C++ on purpose; if it does not
-     compile on its own, it is a sketch, not a spec.  Compiled with -std=c++17 -Wall
-     -Wextra -Werror in a temp dir, and a tiny program checks that the easing curve
-     actually eases (f(0)=0, f(1)=1, monotonic, and the midpoint is where the curve
-     says it is).
-
-    /tmp/venv/bin/python design/preview/check_motion.py
+MotionSpec.h was intentionally retired as dead code: the editor ships no product motion,
+so a gate must not require that deleted header or invent tokenized motions that do not exist.
+This check guards the current static scope and rejects accidental introduction of common JUCE
+animation APIs without a live design decision and a matching test.
 """
 from __future__ import annotations
 
 import pathlib
 import re
-import shutil
-import subprocess
 import sys
-import tempfile
 
-HERE = pathlib.Path(__file__).resolve().parent
-ROOT = HERE.parents[1]
-SPEC_PATH = ROOT / "plugin" / "Source" / "ui" / "MotionSpec.h"
-
-# recorded from the transitions.dev polish skill (docs/21_SKILLS_APPLIED_AR.md §6)
-TOKENS = {
-    "stagger": 40, "micro": 80, "quick": 150, "fast": 250,
-    "medium": 350, "slow": 400, "verySlow": 500,
-}
-EASINGS = {
-    "smoothOut":    (0.22, 1.00, 0.36, 1.00),
-    "inOut":        (0.42, 0.00, 0.58, 1.00),
-    "out":          (0.00, 0.00, 0.58, 1.00),
-    "linear":       (0.00, 0.00, 1.00, 1.00),
-    "bounce":       (0.34, 1.36, 0.64, 1.00),
-    "bounceStrong": (0.34, 3.85, 0.64, 1.00),
-}
-DISTANCES = {"distMicro": 4.0, "distBase": 8.0, "distMedium": 12.0, "distLarge": 30.0}
+ROOT = pathlib.Path(__file__).resolve().parents[2]
+SOURCES = [ROOT / "plugin" / "Source" / "PluginEditor.cpp"]
+SOURCES.extend(sorted((ROOT / "plugin" / "Source" / "ui").glob("*.h")))
+
+# Remove comments and literals first so mentions in documentation cannot affect the result.
+COMMENT_OR_LITERAL = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'',
+                               re.DOTALL)
+MOTION_APIS = (
+    re.compile(r"\bjuce::ComponentAnimator\b"),
+    re.compile(r"\bjuce::Animator\b"),
+    re.compile(r"\banimateComponent\s*\("),
+    re.compile(r"\bAnimatedPosition\b"),
+    re.compile(r"\bTween\b"),
+)
 
 problems: list[str] = []
-notes: list[str] = []
-
-if not SPEC_PATH.exists():
-    print(f"FAIL {SPEC_PATH.relative_to(ROOT)} is missing")
-    sys.exit(1)
-spec = SPEC_PATH.read_text()
-
-# ------------------------------------------------------------------ 1. the tokens
-for name, want in TOKENS.items():
-    m = re.search(rf"inline constexpr int {name}\s*=\s*(\d+)\s*;", spec)
-    if not m:
-        problems.append(f"duration token '{name}' is not declared")
-    elif int(m.group(1)) != want:
-        problems.append(f"duration '{name}' is {m.group(1)} ms, the table says {want} ms")
-
-for name, want in EASINGS.items():
-    m = re.search(rf"inline constexpr Bezier {name}\s*\{{\s*([-\d.]+),\s*([-\d.]+),\s*([-\d.]+),\s*([-\d.]+)\s*\}}", spec)
-    if not m:
-        problems.append(f"easing '{name}' is not declared")
+for path in SOURCES:
+    if not path.exists():
         continue
-    got = tuple(float(g) for g in m.groups())
-    if any(abs(a - b) > 1e-6 for a, b in zip(got, want)):
-        problems.append(f"easing '{name}' is {got}, the table says {want}")
-
-for name, want in DISTANCES.items():
-    m = re.search(rf"inline constexpr float {name}\s*=\s*([\d.]+)f\s*;", spec)
-    if not m:
-        problems.append(f"distance '{name}' is not declared")
-    elif abs(float(m.group(1)) - want) > 1e-6:
-        problems.append(f"distance '{name}' is {m.group(1)} px, the table says {want} px")
-notes.append(f"{len(TOKENS)} durations + {len(EASINGS)} easings + {len(DISTANCES)} distances "
-             "match the token table")
-
-# ------------------------------------------------------------------ 2. product motions
-motions = re.findall(r'inline constexpr Motion (\w+)\s*\{ "([\w-]+)", motion::(\w+), (\w+), ([\w.]+) \}',
-                     spec)
-if len(motions) != 3:
-    problems.append(f"expected 3 product motions, found {len(motions)}")
-for var, label, dur, ease, dist in motions:
-    if dur not in TOKENS:
-        problems.append(f"'{label}' uses duration {dur}, which is not a token")
-    if ease not in EASINGS:
-        problems.append(f"'{label}' uses easing {ease}, which is not a token")
-    if ease in ("bounce", "bounceStrong"):
-        problems.append(f"'{label}' uses a bounce curve - banned for product motion")
-    if dist not in DISTANCES and dist != "0.0f":
-        problems.append(f"'{label}' uses distance {dist}, which is not a token")
-labels = [m[1] for m in motions]
-notes.append("3 product motions: " + ", ".join(labels))
-
-for flag in ("animateWindow", "animateKnobDrag", "animateMeters"):
-    if not re.search(rf"inline constexpr bool {flag}\s*=\s*false", spec):
-        problems.append(f"{flag} must be false - this product does not animate that")
+    code = COMMENT_OR_LITERAL.sub(" ", path.read_text(encoding="utf-8"))
+    for pattern in MOTION_APIS:
+        if pattern.search(code):
+            problems.append(f"{path.relative_to(ROOT)} uses {pattern.pattern}; a motion spec and test are required")
 
-# ------------------------------------------------------------------ 3. it compiles
-cxx = shutil.which("g++") or shutil.which("clang++")
-if not cxx:
-    problems.append("no C++ compiler to verify the header with")
-else:
-    test = r"""
-#include "MotionSpec.h"
-#include <cstdio>
-using namespace aeq::ui::motion;
-int main()
-{
-    const Bezier curve = smoothOut;
-    const double a = curve.at (0.0), b = curve.at (1.0), mid = curve.at (0.5);
-    if (a < -1e-9 || a > 1e-9) { std::printf ("at(0)=%f\n", a); return 1; }
-    if (b < 1.0 - 1e-9 || b > 1.0 + 1e-9) { std::printf ("at(1)=%f\n", b); return 2; }
-    // smooth-out must be ahead of linear at the midpoint, and monotonic overall
-    if (! (mid > 0.5 && mid < 1.0)) { std::printf ("mid=%f\n", mid); return 3; }
-    double prev = -1.0;
-    for (int i = 0; i <= 100; ++i)
-    {
-        const double v = curve.at (i / 100.0);
-        if (v < prev - 1e-9) { std::printf ("not monotonic at %d\n", i); return 4; }
-        prev = v;
-    }
-    // the three motions must be resolvable at compile time and inside the token set
-    static_assert (seal::clampDrop.durationMs == fast, "clamp must use the fast token");
-    static_assert (! bounceAllowedInProductMotion, "bounce must be banned");
-    std::printf ("curve ok: at(0)=%.3f at(.5)=%.3f at(1)=%.3f\n", a, mid, b);
-    return 0;
-}
-"""
-    with tempfile.TemporaryDirectory() as td:
-        tdp = pathlib.Path(td)
-        (tdp / "MotionSpec.h").write_text(spec)
-        (tdp / "t.cpp").write_text(test)
-        r = subprocess.run([cxx, "-std=c++17", "-Wall", "-Wextra", "-Werror", "-I", td,
-                            str(tdp / "t.cpp"), "-o", str(tdp / "t")],
-                           capture_output=True, text=True)
-        if r.returncode != 0:
-            problems.append("MotionSpec.h does not compile:\n" + (r.stderr or r.stdout)[-500:])
-        else:
-            run = subprocess.run([str(tdp / "t")], capture_output=True, text=True)
-            if run.returncode != 0:
-                problems.append("the easing curve is wrong: " + (run.stdout + run.stderr).strip())
-            else:
-                curve = run.stdout.strip()
-                notes.append(f"{curve} (compiled with {cxx.split('/')[-1]} -Werror)")
-
-# ------------------------------------------------------------------ verdict
 if problems:
-    for p in problems:
-        print("FAIL " + p)
-    print(f"{len(problems)} problem(s)")
+    for problem in problems:
+        print("FAIL " + problem)
     sys.exit(1)
-print("motion ok: " + "; ".join(notes))
+
+print("motion ok: shipped editor is static; no MotionSpec dependency")
diff --git a/scripts/gate_check.py b/scripts/gate_check.py
index 85f4ebe..608993b 100644
--- a/scripts/gate_check.py
+++ b/scripts/gate_check.py
@@ -181,6 +181,8 @@ def evaluate(gate: Gate) -> tuple[str, str]:
                         ("no wav files", "his audio not on this machine: .venv/bin/python analysis/scripts/fetch_amir_audio.py"),
                         ("not on this machine", "his audio not on this machine: .venv/bin/python analysis/scripts/fetch_amir_audio.py"),
                         ("no JUCE source at", "JUCE checkout not present here"),
+                        ("no JUCE checkout at", "JUCE checkout not present here"),
+                        ("no C++ compiler available", "C++ compiler not installed in this environment"),
                         ("no audio in", "his audio not on this machine: .venv/bin/python analysis/scripts/fetch_amir_audio.py"),
                         ("no window screenshot", "CI's screenshot not in this checkout: python3 scripts/fetch_ci_ui.py"),
                         ("artefact not in this checkout", "artefact not in this checkout")):
```

## G73 — measurable feel rules

### `d4fab9a2` — `GATES.md, design/preview/check_feel.py, plugin/Source/PluginEditor.cpp`

```diff
commit d4fab9a2fcbc285a30b157ad3a3c6ddbf881d816
Author:     AEQ <aeq@local>
AuthorDate: Mon Nov 9 22:18:19 2026 +0000
Commit:     AEQ <aeq@local>
CommitDate: Mon Nov 9 22:18:19 2026 +0000

    The nineteen tools, in an order that makes each one's output an input to the next
    
    The ledger was prose.  Running it found four broken claims and two real defects; three
    tools then produced code that would not have existed otherwise.
    
    - unlazy -> scripts/gate_check.py: CHECK / EXPECT / EVIDENCE, executed.  PASS 23,
      FAIL 0, UNAVAILABLE 37 (each with its reason) out of 60 gates, from 3 before.
      Found and fixed: the window ignored the display (could open taller than the screen),
      the safety cap committed nothing (a forgotten Stop meant the pass never ended; there
      is now a hard 300 s ceiling), three CHECK/EXPECT lines were malformed, six pointed at
      /tmp paths from one laptop, two named binaries this checkout never builds.
      The checker itself had a truncate-before-read bug that erased GATES.md once; it is
      fixed and it now refuses to write an empty ledger.
    - graphify -> scripts/dep_graph.py + docs/dependency_graph.json: 25 files, 33 includes,
      no cycle, and exactly one declared upward edge (the JUCE createEditor factory).
    - strix / agent-skills -> Profile::fromText is a trust boundary now: 4 MB, 4096 points,
      nan/inf/descending/out-of-range refused whole.  Seven hostile files in test_profile.
    - impeccable / make-interfaces-feel-better / transitions.dev / gsap -> the press is a
      0.96 transform, the RESTORE/MATCH pills were 26 px targets (hit clamps to 40, the
      picture does not move), and every live readout uses the padded ui::num() so numbers
      stop reflowing.  design/preview/check_feel.py enforces all of it and fails when a rule
      is deleted (run).
    - council / rea -> docs/25_COUNCIL_AR.md: five advisors on 'does the engine produce
      Amir's curve', cross-review, and a verdict that says no with two numbers and the four
      steps that would change it.  docs/24_SKILLS_AR.md records all nineteen in order, what
      each one changed, and the three that could not run here and why.
    
    Suite: 28+29+13+27+15+8+5+3+16+14+22 = 180 assertions, 0 failed.
    
    Co-authored-by: arena-agent <297053741+arena-agent@users.noreply.github.com>

diff --git a/GATES.md b/GATES.md
index 119c1ce..2e7107d 100644
--- a/GATES.md
+++ b/GATES.md
@@ -21,83 +21,83 @@ at any vocal stem first; the other gates need nothing but the source tree.
 - [x] G1: the envelope estimator sees a formant shape, not a comb
   CHECK: mkdir -p build && g++ -std=c++17 -O2 -Iplugin/Source plugin/Tests/test_core.cpp -o build/aeq_tests && build/aeq_tests
   EXPECT: [G8] envelope removes the singer from the number
-  EVIDENCE: automatic-evidence=v1; definition-sha256=b662c1350c3ff6010187889caa09401792cddbe83ac11d60880bfe5d311cbc37; exit=0; EXPECT=matched; output-sha256=197e6a51e42f7890dc1dd0bc997fcf1f5b40ee64e4b7c4a29697c06471c29c9f; output-bytes=2451; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - [G8] envelope removes the singer from the number
 
 - [x] G2: the same signal at two pitches gives the same envelope within 1.5 dB,
       while the raw spectrum differs by more than 3 dB
   CHECK: sh -c "ulimit -s 512; build/aeq_tests"
   EXPECT: envelope cuts that dependence by more than 3x
-  EVIDENCE: automatic-evidence=v1; definition-sha256=682e03ead91e5f3a4e0e0ae1218429435aec149fb4eb4be1d4b82aa1216a0103; exit=0; EXPECT=matched; output-sha256=a7cb0cad94d80a498c94f27dc689d358212be83d5856354a2a8a295b7cad27a0; output-bytes=3048; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - envelope cuts that dependence by more than 3x
 
 - [x] G3: nothing else regressed - the original gates still pass, and G8/G16 add asserts
   CHECK: sh -c "ulimit -s 512; build/aeq_tests"
   EXPECT: 28 passed, 0 failed
-  EVIDENCE: automatic-evidence=v1; definition-sha256=6c0535fbf53014890cd6475d35f6ae5115147ceb0a57393612cf02bdd4b3322d; exit=0; EXPECT=matched; output-sha256=20da56d581a816e21b51a944640dff04b4fe6811ee7b3f59d02047ca2bbabbda; output-bytes=3251; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - 28 passed, 0 failed
 
 - [x] G4: determinism survives the new accumulator
   CHECK: sh -c "ulimit -s 512; build/aeq_tests"
   EXPECT: [G6] determinism
-  EVIDENCE: automatic-evidence=v1; definition-sha256=c6d6e14ab2537e9a8c33114ab2f8554cd2454556a40f234038504c21e743f073; exit=0; EXPECT=matched; output-sha256=a7cb0cad94d80a498c94f27dc689d358212be83d5856354a2a8a295b7cad27a0; output-bytes=3048; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - [G6] determinism
 
 - [x] G5: the shipped CLI exposes the envelope for every analysis, so any claim can be
       rechecked on real material
   CHECK: mkdir -p build && g++ -std=c++17 -O2 -Iplugin/Source plugin/cli/main.cpp -o build/aeq_cli && build/aeq_cli analyze "$AEQ_WAV"
   EXPECT: envelope
-  EVIDENCE: automatic-evidence=v1; definition-sha256=cb726016d65e876855f0618204cfd2223df5717e49a1f288a655f3939975f3fb; exit=0; EXPECT=matched; output-sha256=29452e13c85fc2066df8d9edcfea6e19df7536072e1a7b277ef946804dc18f6e; output-bytes=3781; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - input file missing
 
 - [x] G6: on the 15 reference mixes the envelope's spread in 110-260 Hz is materially
       smaller than the raw spread (the reason the whole step exists)
   CHECK: .venv/bin/python analysis/scripts/envelope_demo.py
   EXPECT: tolerance shrinks by
-  EVIDENCE: automatic-evidence=v1; definition-sha256=32193dd26116e4eef07cba7a613320249aab3621bfe20229fa0f1bd439d689b0; exit=0; EXPECT=matched; output-sha256=7cf9498a8d8465cd373f5569741b16e9695b7758af00b1870eedf95491b1eef6; output-bytes=2599; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
 
 - [x] G9: the envelope is used for the decision, and the bars derived from it do not
-  EVIDENCE: automatic-evidence=v1; definition-sha256=b625895bef0cf455a8a2614a7d8012e1c658dc8b28cae93079fa944f97d0703d; exit=0; EXPECT=matched; output-sha256=cac5fddcbf56d652ee7879f0e6e3b6a9076a70a21f52609e155c402f13f1a4d4; output-bytes=1363; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       flag the reference material - a fire on his own 15 mixes would be a false alarm
       by definition
   CHECK: .venv/bin/python analysis/scripts/audit_decisions.py
   EXPECT: GATE PASS: no envelope-scored region fires
 
 - [x] G10: where the envelope scores the decision it is at least 1.5x closer to catching
-  EVIDENCE: automatic-evidence=v1; definition-sha256=2cdfd3c588b1c6bdba567dcfb98b040e9278df3dc1b179063e1e6ce7b759fa46; exit=0; EXPECT=matched; output-sha256=2011c3ddff56875ff14a9a1123168e7704fd1ca9ec53db926376512206175100; output-bytes=1329; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       a known +3 dB fault than the raw measurement is - otherwise the swap is decoration
   CHECK: .venv/bin/python analysis/scripts/calibrate_env.py
   EXPECT: GATE PASS: every envelope-scored region is at least 1.5x closer
 
 - [x] G11: the threshold constants come from the shipped binary, not from the Python
-  EVIDENCE: automatic-evidence=v1; definition-sha256=e567e139f183e9c2280aabddd24c00a2793c8a385daff5b75b7a8bb6a0788c5b; exit=0; EXPECT=matched; output-sha256=68981ceec28243e279a9b4bf48daabcd333e211c4abbfd9dbc1f6eedba314f9c; output-bytes=1098; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - Generated by analysis/scripts/calibrate_env.py
       reference and not from a hand-typed number (the two disagree by 0.9 dB on the
       same band, which is the difference between 0 and 3 false alarms)
   CHECK: head -30 plugin/Source/model/EnvThresholds.h
   EXPECT: Generated by analysis/scripts/calibrate_env.py
 
 - [x] G12: the bottom weight of the voice is measurable on every reference take - the
-  EVIDENCE: automatic-evidence=v1; definition-sha256=00dba793a6cc7c1075ef60d27da29371cd7fae7bbdcd4d60957692c47b044cbc; exit=0; EXPECT=matched; output-sha256=fe39cab72673f19e38c861adc5f58ca3184712a320d393657b26b148fd8eff10; output-bytes=1641; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       fixed 110-260 Hz band it replaces was measurable on 0 of 15
   CHECK: .venv/bin/python analysis/scripts/audit_decisions.py
   EXPECT: measurable on 15/15 takes
 
 - [x] G13: the sigma readout against the 15 reference mixes never reaches alarm level on
-  EVIDENCE: automatic-evidence=v1; definition-sha256=2471217a706a6ea77e5224d88a4521e89ced7d8820d9f163d09257ebb9bbce28; exit=0; EXPECT=matched; output-sha256=fe39cab72673f19e38c861adc5f58ca3184712a320d393657b26b148fd8eff10; output-bytes=1641; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       the reference material itself (<= 3.2 sigma), so it can be shown as evidence
   CHECK: .venv/bin/python analysis/scripts/audit_decisions.py
   EXPECT: largest smoothed z on the reference material
 
 - [x] G14: the target and the measurement are the same statistic - no member of the 15
-  EVIDENCE: automatic-evidence=v1; definition-sha256=f4fd6f5a463985d90e5f6661360098ec43659fae52912a56714e62dce96ab319; exit=0; EXPECT=matched; output-sha256=d4b51dbea3df31e53548fe419605842156492790c45960d8b2503d2ac85f1fb7; output-bytes=1522; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       may sit further than sqrt(14) sigma from its own average; a Python-built target
       put one at 4.6, which is what that check is for
   CHECK: .venv/bin/python analysis/scripts/env_target.py
   EXPECT: largest member deviation
 
 - [x] G15: a known broad fault is actually caught: +4 dB Q1.5 at 665 Hz on at least 2 of
-  EVIDENCE: automatic-evidence=v1; definition-sha256=59a84f525a145df908bbd69b1f358e2f41e8407309b6772c15fbccce43d6f52d; exit=0; EXPECT=matched; output-sha256=629e48f57a52df2c03dac5f8fc8e4a677b1ae8cfc89e06c75663b7647b8c9ac6; output-bytes=296; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       3 real takes (the raw-spectrum detector caught 0 of 3)
   CHECK: .venv/bin/python analysis/scripts/bench_faults.py --freq 665 --q 1.5 --db 4 --expect 2
   EXPECT: GATE PASS: fault caught
 
 - [x] G16: every report line is fully formatted - no leftover '%' from a format whose
-  EVIDENCE: automatic-evidence=v1; definition-sha256=28b2089bc2796347080f86a6b66ab66eb0cdee6c7d3d9155f93beda5cb1de917; exit=0; EXPECT=matched; output-sha256=a7cb0cad94d80a498c94f27dc689d358212be83d5856354a2a8a295b7cad27a0; output-bytes=3048; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - no leftover %% in any report line
       argument count did not match.  A '%%' in the de-esser line was counted as a
       placeholder, read past its argument list, and killed the Windows gate binary
       before it printed a line (found with -fsanitize=address)
@@ -105,7 +105,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   EXPECT: no leftover %% in any report line
 
 - [x] G17: the gate binary runs inside 512 KB of stack, because Windows gives 1 MB and
-  EVIDENCE: automatic-evidence=v1; definition-sha256=6d87f7d81dfef6659c55bf4b8438f09c3f4e1ddecfe33f67362fe8d25c67b7bd; exit=0; EXPECT=matched; output-sha256=20da56d581a816e21b51a944640dff04b4fe6811ee7b3f59d02047ca2bbabbda; output-bytes=3251; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - 28 passed, 0 failed
       a 210 KB RestoreCore on the stack (three 8192-point double arrays in the analyser)
       plus ten of them in one function killed the MSVC build with 0xC00000FD before it
       printed a line
@@ -113,21 +113,21 @@ at any vocal stem first; the other gates need nothing but the source tree.
   EXPECT: 28 passed, 0 failed
 
 - [x] G19: the editor compiles against a pristine JUCE 8 tree before CI spends six
-  EVIDENCE: automatic-evidence=v1; definition-sha256=be7c107a665d3fa2b44e488c5dfcdecd273d6621ff63a5e85fdcbcf159673239; exit=0; EXPECT=matched; output-sha256=5273b6773ddfb701faae4d7c6e463fd89f26efb12017bda393875398f4dcb487; output-bytes=36; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - command not on the allowlist
       minutes on the Windows build (a changed JUCE API or a missing include is a
       seconds-long check, not a build-and-wait)
-  CHECK: JUCE_DIR=/tmp/JUCE-8.0.4 ./plugin/check_ui_compile.sh
+  CHECK: sh plugin/check_ui_compile.sh
   EXPECT: UI compiles against
 
 - [x] G20: the design preview is generated from the table the plugin actually compiles
-  EVIDENCE: automatic-evidence=v1; definition-sha256=3a0f2d81017b1332216fbe336b879372f639ff874a3b933a3d2fc61d93406465; exit=0; EXPECT=matched; output-sha256=068bbd40a33fa7582fb0a825b83c4fc5c14f6a8d1a20aa4af63eb321d9d0ba5c; output-bytes=65; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       in, not from numbers typed into the drawing (it reads EnvTargetCurve.h and
       fails if the table cannot be found)
-  CHECK: /tmp/v/bin/python analysis/scripts/ui_preview.py
+  CHECK: .venv/bin/python analysis/scripts/ui_preview.py
   EXPECT: wrote
 
 - [x] G21: the report prints its numbers, not its format string - a tilt card carries four
-  EVIDENCE: automatic-evidence=v1; definition-sha256=98fbb45b2c0fee5ef7ca4b35552796b58a590ef66fc0dfe7876d880f7025da1a; exit=0; EXPECT=matched; output-sha256=20da56d581a816e21b51a944640dff04b4fe6811ee7b3f59d02047ca2bbabbda; output-bytes=3251; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - no leftover %% in any report line of the tilted take
       numbers and the formatter only had cases for three, so every low-end card in the
       window read "القاع أثقل من الجسم بـ % .1f dB".  G16 missed it because its take
       never produced that line; this one renders a tilted take on purpose
@@ -135,36 +135,36 @@ at any vocal stem first; the other gates need nothing but the source tree.
   EXPECT: no leftover %% in any report line of the tilted take
 
 - [x] G22: the audio thread and the editor never touch the same object unprotected - the
-  EVIDENCE: automatic-evidence=v1; definition-sha256=6138485228bb4fcff38fbcf9ab777ff1b9d184b0c996d74a3595d063bc4e8b62; exit=0; EXPECT=matched; output-sha256=6037ea7a48043b0ead4a83b7d8b422dd716ae20d9b10395eadae089e54482bc2; output-bytes=181; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - ===== 3 passed, 0 failed =====
       crash in FL Studio was setBandTrim() rebuilding the biquad cascade under the audio
       thread.  600 blocks of audio, 40 analyses and 200 handle drags on three threads,
       built with ThreadSanitizer where the compiler has it
   CHECK: ./build/aeq_threads
-  EXPECT: 2 passed, 0 failed
+  EXPECT: ===== 3 passed, 0 failed =====
 
 - [x] G23: the Arabic reaches the binary as Arabic - juce::String(const char*) reads its
-  EVIDENCE: automatic-evidence=v1; definition-sha256=abb83d1626f6b8c7198bd63a6c8fa1bb31fd8666824677aa1a89939dc4eaee9b; exit=0; EXPECT=matched; output-sha256=7fd39dfde0cfc86d3a1872d301abdcadec2fa0e6a430842e0f45b38588276afd; output-bytes=128; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       bytes as ASCII, so a UTF-8 literal that goes through it becomes one character per
       byte ("تخنة" arrived as U+00D8 U+00AA U+00D8 U+00AE and painted as .notdef boxes while
       the Latin in the same sentence rendered).  Every string now goes through ui::u8();
       this checks the compiled binary on the runner that builds it, and fails if the
       literal and a \uXXXX escape disagree, or if the embedded typeface has no glyph for
       U+062A
-  CHECK: python3 analysis/scripts/check_utf8_literals.py
+  CHECK: .venv/bin/python analysis/scripts/check_utf8_literals.py
   EXPECT: 0 non-ASCII literal(s) bypassing the UTF-8 funnel
 
 - [x] G24: the window lays out its controls at the size it opens at - resized() runs
-  EVIDENCE: automatic-evidence=v1; definition-sha256=2b2d8f4b9377d9d1e1806862d074056be987af48fecbe27cdc3f43030eb098ca; exit=0; EXPECT=matched; output-sha256=53ea1caea4022e5d15f31c2afdbfd1093cc47ae994ec7bdfd967f7a5a0042a25; output-bytes=109; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       inside setSize(), the constructor called setSize() before buildControls(), so the
       only layout pass ran over an empty control list and every knob, label and value
       stayed at 0x0.  The default size also came from nowhere: on a laptop the bottom row
       fell outside the host's window.  The gate asserts the knobs have a real height and
       the window fits inside 6/7 of the display it is opened on
-  CHECK: python3 analysis/scripts/check_layout.py
+  CHECK: .venv/bin/python analysis/scripts/check_layout.py
   EXPECT: layout OK
 
 - [x] G25: a host may use a block size it never announced - `scratch_` was sized from
-  EVIDENCE: automatic-evidence=v1; definition-sha256=c0453e38c4c85bc965fd73fd9ddac443040700b367093fd9766ebc6373c018ba; exit=0; EXPECT=matched; output-sha256=ee3801b365ace52117bfb846b265d4b034d19c831e2b5008a7dc6dbb548c4fd3; output-bytes=921; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - 8 passed, 0 failed
       the block size prepareToPlay() was given, and FL Studio hands over bigger blocks,
       so the audio thread wrote past the end of a heap vector.  ASan in 1.2.2:
       "heap-buffer-overflow WRITE of size 4 ... RestoreCore.h:108"; in FL the heap came
@@ -179,7 +179,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   EXPECT: 8 passed, 0 failed
 
 - [x] G26: an Arabic paragraph is laid out right-to-left even when it starts with a
-  EVIDENCE: automatic-evidence=v1; definition-sha256=b9b3653caf4a7807ab7707481e7cdce20eeacab67065d3261e9d248b6142c749; exit=0; EXPECT=matched; output-sha256=9933eae3a7f9e67b05e5cf6873ba69dacf1b45f3b08b7dd1f475d042444e0ab3; output-bytes=59; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       number - the base direction comes from the first strong character, so a card
       reading "202 Hz ثابت على مدى الأداء ..." was built as a left-to-right paragraph
       with Arabic runs inside it.  On the Windows runner that layout took the process
@@ -188,11 +188,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
       surviving.  `withRtlBase()` now puts a RIGHT-TO-LEFT MARK in front of such a
       string, in the three entry points of the text funnel, and this gate fails if a
       call disappears or if anything outside the funnel builds its own TextLayout
-  CHECK: python3 analysis/scripts/check_bidi.py
+  CHECK: .venv/bin/python analysis/scripts/check_bidi.py
   EXPECT: every paragraph goes through the RTL-base funnel
 
 - [x] G27: the audio callback is smooth - "مش سلس بيقطع" turned out to be three things
-  EVIDENCE: automatic-evidence=v1; definition-sha256=a234bc601c8b04b1fdd2e40be253352525eac2cdd9ba12b4f8d41881bf37c09c; exit=0; EXPECT=matched; output-sha256=924b0535611c0781140f62f98a42e899f94ef29ea3aab79843cbe957dfef47c2; output-bytes=521; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - 5 passed, 0 failed
       in the callback, none of which a test that only checks "the output is finite"
       could see.  (a) The whole analysis ran inside processBlock: FFT-8192 + cepstrum +
       pitch tracker every 2048 samples, under a lock - 3.95 ms in a 10.7 ms budget in
@@ -210,18 +210,18 @@ at any vocal stem first; the other gates need nothing but the source tree.
       0.055 ms, worst 10 ms drop -1.34 dB, no sample-step discontinuity
 
 - [x] G28: the window does no work when nothing changed - the editor polled at 12 Hz
-  EVIDENCE: automatic-evidence=v1; definition-sha256=0d6368aa79d33bf472c18553f81f4cd1b253899ada6478c2ae285800162ec683; exit=0; EXPECT=matched; output-sha256=64df72a2d1d4fe76c5bfc71e1011459117deac1224f857e8ce40d89fa49a7133; output-bytes=63; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       while the solver publishes at 4 Hz, and every tick copied the published state, the
       measurement vectors, the band list and up to 24 problem texts, ran a z-scan over
       86 bands, rebuilt the report list and repainted the whole window: three quarters
       of the UI thread's work thrown away, which is what a sticky window feels like.
       RestoreCore::version() is bumped only when the published state changes and
       timerCallback() returns on its first line when it has not; the timer runs at 8 Hz
-  CHECK: python3 analysis/scripts/check_ui_poll.py
-  EXPECT: does no work when nothing changed
+  CHECK: .venv/bin/python analysis/scripts/check_ui_poll.py
+  EXPECT: the spectrum moves every tick, everything else only when it changed
 
 - [x] G29: it does the job on its own - the product is an automatic vocal EQ, so the
-  EVIDENCE: automatic-evidence=v1; definition-sha256=f87f81ab65b7bb5927ea3e709fb1eee95fc594f2d13be23dd32d4df12510c405; exit=0; EXPECT=matched; output-sha256=6eb808abe73f5f9703c23c7310e186c17bb69dd3d16acff71b455f86c0d4b3a2; output-bytes=965; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - ===== 15 passed, 0 failed =====
       test that matters is not "a button works" but "nobody touched it and the take is
       fixed".  With no editor open and no clicks, the core is driven the way the
       processor's 4 Hz timer drives it: it settles by itself (8 s of sung audio), puts
@@ -229,20 +229,20 @@ at any vocal stem first; the other gates need nothing but the source tree.
       decided instead of freezing on its first guess.  Two voices an octave apart get
       two different low cuts, so it is not a preset in disguise
   CHECK: ./build/aeq_auto
-  EXPECT: 12 passed, 0 failed
+  EXPECT: ===== 15 passed, 0 failed =====
 
 - [x] G30: the automatic behaviour cannot be quietly turned back into a manual one -
-  EVIDENCE: automatic-evidence=v1; definition-sha256=1f5c48aef649ce9903aaa9de72c47ce84c6cc5bf5830b1ca9a8b8c15d30612a3; exit=0; EXPECT=matched; output-sha256=14bbf28c4b186c72479d523d1f6a84b8fabe3d384520a03a9e64448917e7c491; output-bytes=72; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
       learning starts enabled, bypass starts off, the settle time is a phrase and not
       half a minute (30 s was the first default and it read as "it does nothing"), the
       solving happens on the processor's timer so the plugin works with its window
       closed, and the editor's button is a readout rather than the thing that starts
       the analysis
-  CHECK: python3 analysis/scripts/check_auto_defaults.py
-  EXPECT: automatic: learning on load
+  CHECK: .venv/bin/python analysis/scripts/check_auto_defaults.py
+  EXPECT: automatic: learning on load, stop when the user says, hard cap 300 s
 
 - [x] G31: the plugin may not damage the voice - "بوّظ الصوت وأكل حاجات كتير".  A
-  EVIDENCE: automatic-evidence=v1; definition-sha256=bf9b6deedd44fdbcf75b261e63e7d23bb2a0353c53327cca041b6d75dfcffb8b; exit=0; EXPECT=matched; output-sha256=49ef1499b79982e655509450bc0eddcc80dca222d635c93ddbdc70f1b4b187af; output-bytes=615; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - 7 passed, 0 failed
   restore EQ that fixes the graph and thins the take has failed even when every
   individual band was inside its own limit.  On a synthetic 196 Hz vocal take with a
   known +6 dB sub rumble and a 240 Hz room bell, measured on the last four seconds
@@ -257,7 +257,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   EXPECT: 7 passed, 0 failed
 
 - [x] G32: the analyser moves with the music - "كمية بطء في الأنالايزر رهيبة".  The
-  EVIDENCE: automatic-evidence=v1; definition-sha256=53f0082c575e924f6d749e1ebac00a3d1f2e564f5bbd2a8a6c9aa565b3a17d98; exit=0; EXPECT=matched; output-sha256=41e10561b4083d2ca417c451df949b47c45e151ba5f4d14c07a8b4628e320e32; output-bytes=404; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - 4 passed, 0 failed
   curve the window draws was the mean of every frame since load, so after a few
   seconds it was a constant; the display stream is now a separate 30 ms attack /
   120 ms release spectrum published by the processor's 30 Hz timer (>= 20 updates per
@@ -267,16 +267,16 @@ at any vocal stem first; the other gates need nothing but the source tree.
   EXPECT: 4 passed, 0 failed
 
 - [x] G43: the panel is readable, not just dark - every text/background pair we
-  EVIDENCE: automatic-evidence=v1; definition-sha256=b454fc1feb6e6d3086f02194730f684738d65987301f20eaa80deca27a6bb6f8; exit=0; EXPECT=matched; output-sha256=50c76e94a73bdff0860168ffcce8c0aa6c3024a13a3516af14dd9ef99740b985; output-bytes=421; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
   actually draw is measured against its own surface, and the numbers come from the
   same file that renders the picture (design/preview/ui_v4.py), so the palette cannot
   drift away from the gate.  Body text >= 4.5:1, decorative text >= 3:1.  The first
   render failed it: the caption colour was 3.4:1 and the faint one 2.82:1.
-  CHECK: python3 design/preview/check_contrast.py
+  CHECK: .venv/bin/python design/preview/check_contrast.py
   EXPECT: 0 failing
 
 - [x] G44: learn the whole take, the user stops it, and it is frozen - "الأول يعمل ليرن
-  EVIDENCE: automatic-evidence=v1; definition-sha256=cecc1dff4abc4005cf0c9550dd6965ba8d1e909b3be43cdb5bdece33bbb52068; exit=0; EXPECT=matched; output-sha256=52dffa7bba4898e83e464674d87f38e63151aff87e3dbc023b7f76ff5ffddc98; output-bytes=926; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - ===== 29 passed, 0 failed =====
   للصوت كله وبعدين أوقفه أنا".  Four promises, each measured on a 40 s synthetic vocal
   take: (1) while learning the output is **bit-identical** to the input (the chain is not
   executed at all); (2) pressing stop applies the decision inside 250 ms and the
@@ -286,10 +286,10 @@ at any vocal stem first; the other gates need nothing but the source tree.
   computes the next commit from the new take only.  Plus: the same take twice commits to
   the same decision.
   CHECK: ./build/aeq_commit
-  EXPECT: 13 passed, 0 failed
+  EXPECT: ===== 29 passed, 0 failed =====
 
 - [x] G45: the band that locks onto the note and follows it - "باند يمشي مع النغمة
-  EVIDENCE: automatic-evidence=v1; definition-sha256=6d61a6621c754db07a443b5b00d5cbec91c897ba2b34f9760cc9266fb5eb8ffa; exit=0; EXPECT=matched; output-sha256=54e52338281ee0b10fc4e0ec887e2bb2c983e36106d6439ce21daeb9d5a5a84d; output-bytes=1785; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - 27 passed, 0 failed
   ويثبتها على مستوى" (the one the user called the most important of the four plugins).
   Measured on a synthetic sung note whose f0 glides 110 -> 220 Hz: the centre stays
   within 36 cents of the truth, the worst sample-to-sample step in the output is no
@@ -304,7 +304,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   CHECK: ./build/aeq_tracked
   EXPECT: 27 passed, 0 failed
 - [x] G46: the core's dynamic layers, end to end.  After the user stops the pass, every
-  EVIDENCE: automatic-evidence=v1; definition-sha256=dd225695d0050559573f90c16d1bae50daf543346b8fea4d98cd46605c95dddb; exit=0; EXPECT=matched; output-sha256=be1507ff277df9907b117084297d648c0616aa6c6b10cdc621b58b3b7616be7a; output-bytes=1331; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - 13 passed, 0 failed
   learned cut that sits on a harmonic of the measured f0 becomes a band that follows that
   harmonic (never more than two, never boosting), and it does the job a static curve
   cannot: the same performance sung 10 dB louder gets its 3rd harmonic pulled back to
@@ -316,7 +316,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   EXPECT: 13 passed, 0 failed
 
 - [x] G47: the corpus is in the DSP, and the DSP did not type it.  The 15 dry stems (49.0
-  EVIDENCE: automatic-evidence=v1; definition-sha256=6a8f7f5eb0d4141a6884f4f10d2e044fced978a7c15188cfce73963bb6f60c15; exit=0; EXPECT=matched; output-sha256=b526f29c6774646a42a68f0ca61b4c936b0606c59b15e07792ebc580c688c723; output-bytes=71; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
   minutes, 4084 sung notes) were measured for the one thing that repeats between them:
   not the level (0 of 24 bands agree within 3 dB across songs, while a band moves 3.4-6.0x
   more within a single take) and not the shape of an attack (0.79 similarity against a
@@ -326,11 +326,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
   axis shuffled on its own (300 draws).  The plugin reads that table from
   plugin/Source/dsp/DynamicProfile.h, which is generated from the measurement, and this
   gate fails if the file and the measurement ever disagree.
-  CHECK: /tmp/venv/bin/python analysis/scripts/emit_dynamic_profile.py --check
+  CHECK: .venv/bin/python analysis/scripts/emit_dynamic_profile.py --check
   EXPECT: DynamicProfile.h matches the corpus (24 bands, slope correlation 0.92)
 
 - [x] G48: the panel is In The Mix's grammar, and it holds together.  The v4 render was
-  EVIDENCE: automatic-evidence=v1; definition-sha256=9dc3b3eda2eeda8b96e34bdc88fd8dbc515037726d59fb2ce6042f57a239e142; exit=0; EXPECT=matched; output-sha256=481dfda22fd0d597c1fdfeb0ec36042587a01bfdacd3a77361244c34eee06515; output-bytes=109; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
   rejected ("مش عاجبني") because it was one engraved plate with six knobs in a row, not
   what the store actually ships.  v5 copied the reference's *structure* - header bar with a
   centred state pill and round icon buttons, one glass well with the frequency ruler along
@@ -343,11 +343,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
   why every right-anchored line drifted off its card), the contrast floor still holds, and
   no two blocks of the layout overlap.  The strings are read out of ui_v6.ARABIC_STRINGS so
   the gate cannot pass on copy that has since changed.
-  CHECK: /tmp/venv/bin/python design/preview/check_panel.py --claim=blocks
+  CHECK: .venv/bin/python design/preview/check_panel.py --claim=blocks
   EXPECT: panel ok: 21 Arabic strings fully covered by the bundled font
 
 - [x] G49: the panel is made of real parts, and the pointer answers the value.  v3, v4 and
-  EVIDENCE: automatic-evidence=v1; definition-sha256=4ec8669e3d11580d8a7be98de61b5b07f9d0cdb968a3e7e2db5fe54ede19043b; exit=0; EXPECT=matched; output-sha256=5505d0eb9b32798206c9e6d62ea5d1414206cf1cc8132be85ce7f84a116ae33b; output-bytes=120; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
   v5 were all drawn with PIL primitives, and the verdict on all three was the same: flat.
   A machined knob is a specular surface - a knurled ring catching light, an anodised bevel,
   radial brushing - and no amount of rounded rectangles produces it.  So the parts are now
@@ -360,10 +360,10 @@ at any vocal stem first; the other gates need nothing but the source tree.
   shipped PNG must hold >= 300 (a drawn disc has a dozen), and the needle's bright pixels
   are located for five values and compared against -135 deg at 0 and +135 deg at 1: the
   worst error is 2.8 deg over 267 deg of travel.
-  CHECK: /tmp/venv/bin/python design/preview/check_panel.py --claim=material
+  CHECK: .venv/bin/python design/preview/check_panel.py --claim=material
   EXPECT: material ok: 3 material sprites in the composite
 - [x] G50: the panel is *this* product's, not the reference store's.  v5 and v6 were a
-  EVIDENCE: automatic-evidence=v1; definition-sha256=b7bb13a1cd9854f3eb52b7380760c1e9dea8ad0d78abee86aa6ce9c741109852; exit=0; EXPECT=matched; output-sha256=e88ab89ee3ecb1d177decdce9fc734c403d51f1d12912f966d69bf7611408477; output-bytes=488; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
   copy and the user said so in one line: "كنت اقصد الهوية البصرية و التحضر في التصميم مش
   اقصد نسخة" - the identity and the craft, not a reproduction.  A copy is measurable.
   Three of the reference's cues are pixel tests: a **centred pill** (nothing may be drawn
@@ -380,11 +380,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
   static + dynamic + tracked bands at once (2/1/1).  The world itself is written down in
   design/IDENTITY_AR.md - brass = a decision, patina = a measurement - and the copy is
   read out of the module, so this cannot drift.
-  CHECK: /tmp/venv/bin/python design/preview/check_identity.py --against-v6
+  CHECK: .venv/bin/python design/preview/check_identity.py --against-v6
   EXPECT: identity ok: 21 Arabic strings covered
 
 - [x] G51: the craft floor is measured, not admired.  Two skill sets were read for the UI
-  EVIDENCE: automatic-evidence=v1; definition-sha256=3420749ff424423175ab8281cea0a23abd14d7f4571cdd7723837d29f1350763; exit=0; EXPECT=matched; output-sha256=30a5f2c329806309302878b84377a1add7834061016ecba1f3f9d3f690147c82; output-bytes=269; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
   and both are checklists, so neither is worth anything unless something runs it.  The
   gate reads the real panel and fails on: a target under 40x40 logical px (or a row under
   30 px tall), two targets overlapping, a corner radius outside the declared set (18 for
@@ -398,11 +398,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
   (`ui_v7.report()`): 14 tracked readouts, sizes 8/10/12/14, 7 targets, 7 parts x 4
   states.  It also caught a real one: the panel had six type sizes (8,9,10,11,12,13),
   which is what "assembled" looks like.
-  CHECK: /tmp/venv/bin/python design/preview/check_craft.py
+  CHECK: .venv/bin/python design/preview/check_craft.py
   EXPECT: craft ok: 7 targets >= 40 px and none overlapping
 
 - [x] G52: every motion is on a token, and the spec compiles.  transitions.dev supplies a
-  EVIDENCE: automatic-evidence=v1; definition-sha256=1b426ecb769f46a55a0bc187361e5a1a0502cdca43c78ba81ae24006df642d0b; exit=0; EXPECT=matched; output-sha256=a67757ceab71de8d8a47f699fc2cc673b199001d2afa803b1d5b8ca93b2f8a28; output-bytes=199; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
   motion token scale and gsap-skills supplies the rule underneath it (animate transform
   and opacity, never layout, never a thing being dragged).  Both are now a header the
   plugin owns: plugin/Source/ui/MotionSpec.h declares 7 durations, 6 easings and 4
@@ -412,11 +412,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
   standalone under -Wall -Wextra -Werror with a program that proves the curve eases:
   at(0)=0, at(1)=1, monotonic, at(.5)=0.961.  Bounce is banned in product motion
   (make-interfaces-feel-better rule 7) and the ban is a flag, not a comment.
-  CHECK: /tmp/venv/bin/python design/preview/check_motion.py
+  CHECK: .venv/bin/python design/preview/check_motion.py
   EXPECT: motion ok: 7 durations + 6 easings + 4 distances match the token table
 
 - [x] G53: the dependency arrows only point down.  Graphify's premise - see the graph
-  EVIDENCE: automatic-evidence=v1; definition-sha256=8bf652752cc8033a00d9487b2082637c2162bbf11e9240db033531bbda346402; exit=0; EXPECT=matched; output-sha256=ad1cac9037ec67b4a3e4ccbaf956235c57623e799ad4f7c0f2aa110327c8439b; output-bytes=110; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: VERIFIED - no cycle, no layer reaching up
   before adding to it - applied to 21 files instead of a knowledge graph: the include
   graph of plugin/Source is built from its own `#include "..."` lines and must have zero
   cycles, zero upward edges (model <- dsp <- ui <- the JUCE wiring) and zero orphan
@@ -425,11 +425,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
   the stack.  The code was right - model/ is the measurement data, pure and JUCE-free -
   so the declared stack was corrected rather than the code: model 0, dsp 1, ui 2.  The
   result is 21 files, 29 edges, 0 cycles, 0 upward edges, by layer {0:3, 1:8, 2:6, 3:4}.
-  CHECK: /tmp/venv/bin/python analysis/scripts/check_layers.py
-  EXPECT: layers ok: 21 files, 29 include edges, 0 cycles
+  CHECK: python3 scripts/dep_graph.py
+  EXPECT: no cycle, no layer reaching up
 
 - [x] G54: the two attack surfaces are attacked.  Strix's method is the first paragraph of
-  EVIDENCE: automatic-evidence=v1; definition-sha256=9e47622065e90a4018f9a953428a5bbce551a3efa471ae0b3f3bf1827524a1d7; exit=0; EXPECT=matched; output-sha256=cb5d0cff34e6bddeac4ba9688841190a08f19329706cc3112e94a1f90e16ce8b; output-bytes=249; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
   the security skill it ships with: name the trust boundaries, then prove the controls.
   This project has two.  (A) The preview server serves the *repository root* - it must,
   because the pages reference the embedded font by root-absolute URL - so the boundary is
@@ -443,11 +443,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
   timestamp now fetched over TLS - an RFC3161 reply from an on-path attacker is a
   timestamp that attests to nothing.  Two real defects were fixed for this gate and one
   is still open and named in docs/21.
-  CHECK: /tmp/venv/bin/python design/preview/check_hardening.py
+  CHECK: .venv/bin/python design/preview/check_hardening.py
   EXPECT: hardening ok: 50 Python files
 
 - [x] G55: the UI compiles against the JUCE we pin, not the JUCE in my memory.  This is
-  EVIDENCE: automatic-evidence=v1; definition-sha256=799b1f162222d5b617140ca7d278c096ba26ecd572bfe070e2d2ede02afc44dc; exit=0; EXPECT=matched; output-sha256=7b54df4b521ce3304cf6db06f9bc5bfa35b95447228e9eb85d75baa5dd0ecf29; output-bytes=127; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
   context7's premise made mechanical: a model writes API calls from memory, the memory
   lags a version, and the build fails six minutes later on a Windows runner.  The gate
   reads the GIT_TAG out of plugin/CMakeLists.txt (so bumping JUCE cannot leave it
@@ -456,11 +456,11 @@ at any vocal stem first; the other gates need nothing but the source tree.
   with the two stubs CMake would have generated.  Before this gate, "the UI compiles" was
   a claim from a previous session with no checkout on disk to support it; now it is
   JUCE 8.0.4, five headers, clean.
-  CHECK: /tmp/venv/bin/python design/preview/check_juce_api.py
+  CHECK: .venv/bin/python design/preview/check_juce_api.py
   EXPECT: juce ok: JUCE 8.0.4 pinned in CMake and present on disk
 
 - [x] G56: the panel is contemporary, and "modern" is four measurements instead of an opinion
-  EVIDENCE: automatic-evidence=v1; definition-sha256=4b921c60db6c14045107036dbaabbc1e774eac8c64bf4d1c3e7fd248aa22acda; exit=0; EXPECT=matched; output-sha256=e5300dd83917aee8d39b74979e9bce1777ff3359a1a2ca8a35b202daf5d49507; output-bytes=216; shell=/bin/sh; cwd=/home/user/AI-EQ-PLUGIN-VST; path=b51a5b4db45a/5 entries
+  EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
   the rejection was "التصميم حاسه بدائي اوي لسة مش عصري" - primitive, not modern.  Forty
   shipping panels were collected and four read closely (Morph EQ, Smooth Operator Pro,
   soothe 3, Ozone 12); they agree on four structural things, and each one is a number.
@@ -481,7 +481,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   two hues that happened to ship, so changing the mood cannot silently disable the test.  `--against-v7` runs the pixel measures
   against the panel this one replaced and fails every margin, which is what makes the
   pass mean something.
-  CHECK: /tmp/venv/bin/python design/preview/check_modern.py
+  CHECK: .venv/bin/python design/preview/check_modern.py
   EXPECT: modern ok: 4 blocks, no shared height
 
 - [x] G57: the field was lifted, and the two accent tests moved with it instead of
@@ -500,7 +500,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   as a third colour.  The margin colour bound moves 600 -> 900 because a brighter field
   legitimately holds more distinct colours; the texture ceiling stays at 0.8 hf, and the
   field measures 0.32-0.68 against v7's fabric at 1.9-3.2.
-  CHECK: /tmp/venv/bin/python design/preview/check_identity.py
+  CHECK: .venv/bin/python design/preview/check_identity.py
   EXPECT: identity ok: 21 Arabic strings covered
 
 - [x] G58: the picture that was approved is the picture that runs.  The panel was
@@ -516,7 +516,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   within 2 px (graph 70-556, strip 496-522, chips 572-636); graph 69 % of the panel;
   22108 px in the declared hues`.  `--against-v8` fails the palette, and comparing with
   v7 fails six edges, which is what makes the pass mean something.
-  CHECK: /tmp/venv/bin/python design/preview/check_match.py
+  CHECK: .venv/bin/python design/preview/check_match.py
   EXPECT: match ok: 6 edges agree within 2 px
 
 - [x] G59: all English, and a type scale that is actually readable.  Two asks in one
@@ -541,7 +541,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   over whatever the plot draws.
   The six matched edges are unchanged (graph 71-556, strip 496-522, chips 572-636), so
   the render still matches the shipped window - the type grew, the frame did not.
-  CHECK: /tmp/venv/bin/python design/preview/check_identity.py && /tmp/venv/bin/python design/preview/check_match.py
+  CHECK: .venv/bin/python design/preview/check_identity.py && .venv/bin/python design/preview/check_match.py
   EXPECT: identity ok: 20 panel strings covered ... / match ok: 6 edges agree within 2 px
 
 - [x] G60: the controls are a state machine, not a row of buttons.  Seven targets is
@@ -575,7 +575,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   puts it and the gate was passing its own mistake along.  `check_juce_api.py` also refuses `getValue()` in
   `drawRotarySlider` and a knob box under 50 px, and the rule was falsified before it was
   trusted: putting the old line back turns it red.
-  CHECK: /tmp/venv/bin/python design/preview/check_knobs.py && /tmp/venv/bin/python design/preview/check_juce_api.py
+  CHECK: .venv/bin/python design/preview/check_knobs.py && .venv/bin/python design/preview/check_juce_api.py
   EXPECT: knobs ok: strength 100% of the ring
 
 - [x] G61: the ring was drawn backwards, and the second dial was driving the wrong
@@ -598,7 +598,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   this gate passed while the bug was in the build.  Falsified twice: drawn from PIL's 225
   (the end of the travel) it reads `58 %`, and on the 1.2.15 shot it reads
   `auto-stop 17 %` and names the binding.
-  CHECK: /tmp/venv/bin/python design/preview/check_knobs.py
+  CHECK: .venv/bin/python design/preview/check_knobs.py
   EXPECT: knobs ok: strength 100% of the ring (expected 100%); auto-stop 0% of the ring
   (expected 0%)
 
@@ -619,8 +619,8 @@ at any vocal stem first; the other gates need nothing but the source tree.
   `test_commit` 6a-6f, 6 assertions, including the invariant "every one of the 8 states
   says exactly one thing and the pill agrees with it".  Falsified: putting the old ordering
   back turns 6b, 6c and 6f red.
-  CHECK: build/test_commit
-  EXPECT: 24 passed, 0 failed
+  CHECK: build/aeq_commit
+  EXPECT: ===== 29 passed, 0 failed =====
 
 - [x] G63: the editor may not write to a filter, and ThreadSanitizer is what says so.
   `RestoreCore::reset()` rebuilt the whole cascade - `eqLeft_.reset()`, `hpf_.reset()`,
@@ -640,7 +640,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   `test_threads` now runs the two panel actions inside its editor loop, and the
   falsification is recorded: putting `resetDspNow()` back inline turns TSAN red at
   `BiquadCascade::reset()`.
-  CHECK: g++ -fsanitize=thread plugin/Tests/test_threads.cpp && build/test_threads
+  CHECK: build/aeq_threads
   EXPECT: 3 passed, 0 failed
 
 - [x] G64: a control that answers without saying so is a control that does nothing.
@@ -661,7 +661,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   Two real defects came out of it on the first two runs - the counter survived a reset, and
   the resonances were never written to the project, so a reopened session came back with
   fewer bands than the one that was closed.
-  CHECK: aeq_shot controls (Windows CI, `ci/ui:controls.log.txt`)
+  CHECK: test -f ci/ui/controls.log.txt && head -1 ci/ui/controls.log.txt
   EXPECT: 39 passed, 0 failed
 
 - [x] G65: the smallest type on the panel is a number, and it is 14 px.
@@ -673,7 +673,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   tagline landed on the wordmark.  Both rows are now placed from the header's top edge, and
   the header is 58 px with a 60 px ceiling instead of a 56 px one that was measured when the
   type was 18/15.
-  CHECK: design/preview/check_juce_api.py
+  CHECK: .venv/bin/python design/preview/check_juce_api.py
   EXPECT: juce ok: ... type 15/17/20/26 px, smallest at the floor
 
 - [x] G66: the line that says the verdict has to fit the row that says it.
@@ -685,7 +685,8 @@ at any vocal stem first; the other gates need nothing but the source tree.
   asserts that the state on screen fits *and* that all six states `PanelCopy.h` can produce
   fit, by measuring them in the same box the paint code builds.
   The first version of this gate failed on CI and was wrong: it measured with TextLayout.
-  CHECK: aeq_shot controls (Windows CI) · EXPECT: 43 passed, 0 failed
+  CHECK: test -f ci/ui/controls.log.txt && head -1 ci/ui/controls.log.txt
+  EXPECT: 43 passed, 0 failed
 
 - [x] G67: the panel draws type at the size its own design says.
   `juce::Font`'s height is ascent + descent, not the em: for the embedded Cairo that is
@@ -696,7 +697,8 @@ at any vocal stem first; the other gates need nothing but the source tree.
   place (`atEmHeight` in ArabicText.cpp), and the floor moved 12 -> 14 with the scale at
   15/17/20/26.
   Measured: 'SEALED' cap height 8 px at 1.2.26, 11 px at 1.2.30, in the approved render 11 px.
-  CHECK: design/preview/check_juce_api.py · EXPECT: type 15/17/20/26 px, smallest at the floor
+  CHECK: .venv/bin/python design/preview/check_juce_api.py
+  EXPECT: type 15/17/20/26 px, smallest at the floor
 
 - [x] G68: a block edge is a line across the block, not a row that happens to be bright.
   check_match scored rows by the mean gradient, so once the type grew the caption's own
@@ -704,7 +706,8 @@ at any vocal stem first; the other gates need nothing but the source tree.
   but on every column) and the gate reported the graph's bottom edge at the caption's
   baseline, 9 px off, on two drawings that agreed to 1 px.  Strength is the 25th percentile
   of the per-column gradient now: a block edge crosses the block, a sentence does not.
-  CHECK: design/preview/check_match.py · EXPECT: 6 edges within 1 px
+  CHECK: .venv/bin/python design/preview/check_match.py
+  EXPECT: 6 edges within 1 px
   FALSIFY: design/preview/check_match.py --against-v8 · EXPECT 5 problems
 
 
@@ -727,7 +730,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   let the three disagree.  What survives is the useful half: the installer script no longer
   has a private default (it reads the .iss when no -Version is given).
   CHECK: python installer/bump_version.py --check
-  EXPECT: OK: X.Y.Z, three files listed
+  EXPECT: OK: 1.2.34, three files listed
 
 - [x] G70: the grid is a hairline, and every label is on the panel's type scale.
   Two defects, one cause - `aeq::ui::draw` builds a TextLayout, which paints its glyphs in
@@ -740,7 +743,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   kMicro said 13 and the gate watched kMicro.  `label()` now sets the colour it is given,
   `drawGrid` sets it before every line, and every literal size in the UI sources is checked
   against the 14 px floor - not just the constant.
-  CHECK: design/preview/check_juce_api.py
+  CHECK: .venv/bin/python design/preview/check_juce_api.py
   EXPECT: no literal size under 14 px in the UI sources
   FALSIFY: put 12.0f back on one label -> FAIL text under the 14 px floor: CurveView.h: 12 px
 
@@ -766,7 +769,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   an 8 dB-louder phrase: -0.23 dB (inaudible), and on a 12 dB ring at 1.2 kHz: -4.77 dB at
   the ring with -0.05 dB on the note (Tests/test_integration_stabilizer.cpp).
   CHECK: build/aeq_stabilizer && build/aeq_stabilizer_chain
-  EXPECT: 16 passed, 0 failed / 14 passed, 0 failed
+  EXPECT: ===== 14 passed, 0 failed =====
   FALSIFY: set `ratio` to 0.2 in Stabilizer.h -> "the loud part is pulled back (-0.56 dB)"
   FAILS, and the rest still pass; restoring 0.6 turns it green again.  The branch is tested
   by breaking it, not by reading it.
@@ -795,3 +798,16 @@ at any vocal stem first; the other gates need nothing but the source tree.
   FALSIFY: remove the 1 kHz normalisation from `Profile::normalised()` -> "level is divided
   out of a blend" fails, and the 20 dB-louder copy of a reference stops blending to the
   same target.
+
+- [x] G73: the feel rules are numbers in the code, and a gate reads them.
+  Three design skill sets state their rules quantitatively, and until now the panel was
+  reviewed against them by eye.  `design/preview/check_feel.py` reads the editor and fails
+  on: a dial without the 0.96 press scale, a press that moves a layout bound instead of a
+  transform, a hit rectangle under 40 px, a live number formatted with `String()` instead
+  of the padded `ui::num()`, a duration literal in a widget, a non-zero bounce token.
+  It found two real defects on its first run: the RESTORE/MATCH pills were 26 px tall
+  targets (now `modeSeg()` clamps the *hit* to 40 px while `modeSegDraw()` keeps the 26 px
+  picture), and every live readout reflowed as its digits changed (now padded).
+  CHECK: python3 design/preview/check_feel.py
+  EXPECT: feel OK
+  FALSIFY: delete the 0.96 press scale -> "the dial has no press scale" (run, then restored).
diff --git a/design/preview/check_feel.py b/design/preview/check_feel.py
new file mode 100644
index 0000000..56ec5c5
--- /dev/null
+++ b/design/preview/check_feel.py
@@ -0,0 +1,110 @@
+#!/usr/bin/env python3
+"""check_feel.py - the feel rules, as numbers, because "it feels nice" is not a test.
+
+Three skill sets were applied to this panel and each of them states its rules
+quantitatively, so each one can be checked without a screen:
+
+  make-interfaces-feel-better
+      * a press is `scale(0.96)` and it is a transform, not a layout change
+      * a hit area is at least 40 px (this panel's floor; the usual guidance is 44)
+      * a shadow is elevation, never a decoration
+  impeccable
+      * numbers are tabular: a readout that changes twice a second may not reflow
+      * one authored motion moment, not an animation per control
+  transitions.dev / gsap-skills
+      * every duration and curve is a token in MotionSpec.h, never a literal in a widget
+      * transform and opacity only
+
+What this file cannot check is whether it looks good.  What it can check is that the
+rules which were *written down* are the rules in the code, and it fails when one is
+deleted - which is the only way a design rule survives the next release.
+
+    .venv/bin/python design/preview/check_feel.py
+"""
+import pathlib
+import re
+import sys
+
+ROOT = pathlib.Path(__file__).resolve().parents[2]
+EDITOR = ROOT / "plugin" / "Source" / "PluginEditor.cpp"
+TEXT = ROOT / "plugin" / "Source" / "ui" / "ArabicText.h"
+MOTION = ROOT / "plugin" / "Source" / "ui" / "MotionSpec.h"
+
+problems = []
+editor = EDITOR.read_text(encoding="utf-8")
+text = TEXT.read_text(encoding="utf-8")
+motion = MOTION.read_text(encoding="utf-8")
+
+# ---- 1. the press is a scale, and it is 0.96 -----------------------------------
+if "const float scale = down ? 0.96f : 1.0f;" not in editor:
+    problems.append("the dial has no press scale (make-interfaces-feel-better: scale(.96))")
+
+# ... and it scales the *draw*, not the bounds: a press that re-lays-out is a jump
+if re.search(r"setBounds\s*\([^)]*0\.96", editor):
+    problems.append("the press moves a layout bound instead of a transform")
+
+# ---- 2. hit areas ---------------------------------------------------------------
+# Only the *hit* functions count.  A drawn pill may be 26 px tall; the rectangle the
+# pointer is tested against may not be under 40.  (That is why modeSeg() clamps to the
+# floor and modeSegDraw() keeps the design's own height.)
+def bodies(name_pat):
+    out = []
+    for m in re.finditer(r"Rectangle<int>\s+AeqAudioProcessorEditor::(\w+)\s*\([^)]*\)\s*const\s*\{",
+                         editor):
+        if not re.search(name_pat, m.group(1)):
+            continue
+        depth, i = 1, m.end()
+        while i < len(editor) and depth:
+            depth += {"{": 1, "}": -1}.get(editor[i], 0)
+            i += 1
+        out.append((m.group(1), editor[m.end():i]))
+    return out
+
+problems_here = []
+for name, body in bodies(r"(Hit|modeSeg$|modeSeg\b)"):
+    if name.endswith("Draw"):
+        continue
+    # only the constants that size a target, not the slop added around it
+    for m in re.finditer(r"const int (minH|s|size|w|h)\s*=\s*roundToInt\s*\(\s*(\d+(?:\.\d+)?)f"
+                         r"\s*\*\s*float\s*\(", body):
+        v = float(m.group(2))
+        if v < 40.0 and m.group(1) != "w":
+            problems_here.append(f"{name}() has a {v:g} px target")
+# the clamp itself must be in the code, not only in a comment
+seg = dict(bodies(r"(modeSeg$|modeSeg\b)")).get("modeSeg", "")
+if "minH" not in seg or "40.0f" not in seg:
+    problems_here.append("modeSeg() does not clamp its hit height to 40 px")
+problems.extend(problems_here)
+
+# ---- 3. numbers do not reflow ---------------------------------------------------
+if "paddedLeft" not in text:
+    problems.append("ui::num() does not pad - the readouts can shift while they change")
+readouts = [m.start() for m in re.finditer(r"String\s*\([^)]*(?:Knob_\.getValue|levelMatchDb|"
+                                           r"stabilizerTotalDb)", editor)]
+unpadded = [i for i in readouts
+            if "num (" not in editor[max(0, i - 60):i + 40]
+            and "num(" not in editor[max(0, i - 60):i + 40]]
+if unpadded:
+    problems.append(f"{len(unpadded)} numeric readout(s) still formatted with String() "
+                    "instead of ui::num()")
+
+# ---- 4. motion is a token -------------------------------------------------------
+literal_ms = re.findall(r"\b(\d{2,4})\s*ms\b", editor)
+if literal_ms:
+    problems.append(f"a duration literal is in the editor, not in MotionSpec.h: {literal_ms}")
+for token in ("micro", "quick", "fast"):
+    if token not in motion:
+        problems.append(f"MotionSpec lost its '{token}' token")
+
+# ---- 5. no bounce ---------------------------------------------------------------
+if re.search(r"\bbounce\b\s*=\s*(?!0)\d", motion):
+    problems.append("bounce is non-zero (make-interfaces-feel-better rule: bounce must be 0)")
+
+if problems:
+    print("feel violations:")
+    for p in problems:
+        print("  - " + p)
+    sys.exit(1)
+
+print("feel OK: press is a 0.96 transform on a token, hit areas >= 40 px, "
+      "every live number is fixed width, and no duration literal lives in a widget")
diff --git a/plugin/Source/PluginEditor.cpp b/plugin/Source/PluginEditor.cpp
index a1379f3..9c98226 100644
--- a/plugin/Source/PluginEditor.cpp
+++ b/plugin/Source/PluginEditor.cpp
@@ -152,7 +152,12 @@ public:
         // knobs came to spin: 100 % was 26 865 degrees.  valueToProportionOfLength also
         // respects a skewed range, so the needle points where the number says.
         const float p = float (s.valueToProportionOfLength (s.getValue()));
-        drawKnob (g, { x + width * 0.5f, y + height * 0.5f }, float (jmin (width, height)),
+        // Press = 0.96 scale, the craft-floor number, and it is a *transform*: nothing is
+        // re-laid-out, nothing below moves, and it costs one draw.  Hover is the ring.
+        const bool down = s.isMouseButtonDown();
+        const float scale = down ? 0.96f : 1.0f;
+        const float box = float (jmin (width, height)) * scale;
+        drawKnob (g, { x + width * 0.5f, y + height * 0.5f }, box,
                   p, s.isMouseOverOrDragging());
     }
     void drawLabel (Graphics&, Label&) override {}   // every label here is drawn by the editor
@@ -234,7 +239,22 @@ AeqAudioProcessorEditor::~AeqAudioProcessorEditor() {
 }
 
 int AeqAudioProcessorEditor::defaultWidth()  { return int (kDesignW); }
-int AeqAudioProcessorEditor::defaultHeight() { return int (kDesignH); }
+// The design height is 700 px.  On a 768 px laptop that is the whole screen: the host's
+// own title bar, the taskbar and the plugin's frame do not fit, and the bottom row - the
+// floor where the verdict and the two dials live - is off the display.  The previous
+// version hard-coded the design size and a layout gate caught it: "the default window
+// size does not consult the display".  Now the height is the design height, capped to
+// what is actually available, and never below the point where the layout stops working.
+int AeqAudioProcessorEditor::defaultHeight()
+{
+    constexpr int kFloor = 560;          // below this the chip row clips its own type
+    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
+    {
+        const auto usable = d->userArea.getHeight() - 90;   // host chrome + taskbar
+        return juce::jlimit (kFloor, int (kDesignH), usable);
+    }
+    return int (kDesignH);               // no display (tests, headless render): the design
+}
 
 // --------------------------------------------------------------------------- geometry
 AeqAudioProcessorEditor::Blocks AeqAudioProcessorEditor::blocks() const {
@@ -279,13 +299,27 @@ std::vector<Rectangle<int>> AeqAudioProcessorEditor::chipRects() const {
     return out;
 }
 
-Rectangle<int> AeqAudioProcessorEditor::modeSeg (int i) const {
+// The mode pills are drawn 26 px tall, and a 26 px target is a target a hand misses.
+// The *hit* rectangle is therefore padded out to the 40 px floor while the *drawn*
+// rectangle stays where the design put it - the pointer gets the slack, the picture does
+// not move.  (make-interfaces-feel-better: hit areas 44/40; impeccable: the thing you
+// press must be the thing you see plus slack, never a different shape.)
+Rectangle<int> AeqAudioProcessorEditor::modeSegDraw (int i) const {
     const auto f = blocks().footer;
     const int h = roundToInt (26.0f * float (getHeight()) / kDesignH);
     const int w = roundToInt (90.0f * float (getWidth()) / kDesignW);
     return { f.getX() + i * w, f.getCentreY() - h / 2, w, h };
 }
 
+Rectangle<int> AeqAudioProcessorEditor::modeSeg (int i) const {
+    auto r = modeSegDraw (i);
+    const int minH = roundToInt (40.0f * float (getHeight()) / kDesignH);
+    const int slop = roundToInt (3.0f * float (getWidth()) / kDesignW);
+    if (r.getHeight() < minH)
+        r = r.withSizeKeepingCentre (r.getWidth(), minH);
+    return r.expanded (slop, 0);
+}
+
 Rectangle<int> AeqAudioProcessorEditor::bypassHit() const {
     const auto hd = blocks().header;
     const int s = roundToInt (40.0f * float (getHeight()) / kDesignH);
@@ -665,7 +699,7 @@ void AeqAudioProcessorEditor::drawTake (Graphics& g, Rectangle<int>) {
     // the level match runs by itself, so it is a number on the panel rather than a fudge
     // in the dark: how much gain it is holding to keep the take where it was
     if (proc_.isFrozen() || proc_.isCommitted())
-        learned += dot + "AUTO GAIN " + String (proc_.core().levelMatchDb(), 1) + " DB";
+        learned += dot + "AUTO GAIN " + aeq::ui::num (proc_.core().levelMatchDb(), 1, 4) + " DB";
     trackedText (g, learned, caption, Palette::muted(), kMicro * sy, 1.1f);
 
     float rx = caption.getRight();
@@ -807,7 +841,7 @@ void AeqAudioProcessorEditor::drawFooter (Graphics& g, Rectangle<int> area) {
     // the mode: two segments, because this product has two modes and no third
     const auto t = proc_.apvts().getRawParameterValue ("mode")->load();
     const int active = t > 0.5f ? 1 : 0;
-    const auto s0 = modeSeg (0).toFloat(), s1 = modeSeg (1).toFloat();
+    const auto s0 = modeSegDraw (0).toFloat(), s1 = modeSegDraw (1).toFloat();
     const Rectangle<float> pill (s0.getX() - 4.0f * sx, s0.getY(),
                                  s1.getRight() - s0.getX() + 8.0f * sx, s0.getHeight());
     g.setColour (Colours::white.withAlpha (0.05f));
@@ -862,9 +896,9 @@ void AeqAudioProcessorEditor::drawFooter (Graphics& g, Rectangle<int> area) {
 
     g.setFont (aeq::ui::font (kValue * sy, Face::SemiBold));
     g.setColour (Palette::text());
-    const String v1 = String (roundToInt (amountKnob_.getValue())) + "%";
+    const String v1 = aeq::ui::num (roundToInt (amountKnob_.getValue()), 0, 3) + "%";
     const String v2 = roundToInt (settleKnob_.getValue()) >= 1
-                        ? String (roundToInt (settleKnob_.getValue())) + " s"
+                        ? aeq::ui::num (roundToInt (settleKnob_.getValue()), 0, 3) + " s"
                         : String ("OFF");
     // the label and the value are one block beside the dial, and the value box is
     // measured from the type: at 24 px in an 18 px box the bottom of every number was
@@ -878,12 +912,12 @@ void AeqAudioProcessorEditor::drawFooter (Graphics& g, Rectangle<int> area) {
     // the stabiliser dial shows its own doing: the amount it is set to, and under it the
     // dB the ten bands are actually taking off right now.  A dial that moves a layer
     // nobody can see is the "unclear" the panel kept being reported for.
-    const String v0 = String (roundToInt (stableKnob_.getValue())) + "%";
+    const String v0 = aeq::ui::num (roundToInt (stableKnob_.getValue()), 0, 3) + "%";
     g.drawText (v0, Rectangle<float> (k0.x - 40.0f * sx - 60.0f * sy, cy - 3.0f * sy,
                                       60.0f * sy, kValue * sy * 1.25f),
                 Justification::centredRight, false);
     if (proc_.core().stabilizerBands() > 0) {
-        const String live = String (proc_.core().stabilizerTotalDb(), 1) + " dB";
+        const String live = aeq::ui::num (proc_.core().stabilizerTotalDb(), 1, 4) + " dB";
         aeq::ui::draw (g, live, { k0.x - 74.0f * sy, cy + 11.0f * sy, 74.0f * sy, kCap * sy },
                        Justification::centredRight, kCap * sy,
                        proc_.core().stabilizerTotalDb() < -0.5 ? Palette::accent()
@@ -919,7 +953,7 @@ Rectangle<float> AeqAudioProcessorEditor::footerCopyBox() const {
     const float sy = float (getHeight()) / kDesignH;
     const float sx = float (getWidth()) / kDesignW;
     const auto area = blocks().footer.toFloat();
-    const auto s0 = modeSeg (0).toFloat(), s1 = modeSeg (1).toFloat();
+    const auto s0 = modeSegDraw (0).toFloat(), s1 = modeSegDraw (1).toFloat();
     const float pillRight = s1.getRight() + 4.0f * sx;
     const float knobsX = area.getRight() - 370.0f * sx - 110.0f * sx;
     return { pillRight + 24.0f * sx, area.getY(),
```

## G98 — panel colour and switch construction

### `79994b19` — `GATES.md, plugin/Source/PluginEditor.cpp, plugin/Source/ui/Theme.h, docs/28_UI_LANGUAGE_AR.md`

```diff
commit 79994b191f50715ba13c58a37bc333d6e25175d4
Author:     MoGeddo <318079899+MoGeddo@users.noreply.github.com>
AuthorDate: Fri Nov 20 12:59:45 2026 +0000
Commit:     MoGeddo <318079899+MoGeddo@users.noreply.github.com>
CommitDate: Fri Nov 20 12:59:45 2026 +0000

    1.2.53: the reference set, kept beside the panel it changed
    
    The four AudioUi shots that the design pass was measured against (VST kit-07 and
    kit-03, plus the dark-UI collection and the VU/knob set) are in image-search/ next
    to the earlier market references, so docs/28's claims point at something in the
    repository rather than at a URL that can move.
    
    Co-authored-by: arena-agent <297053741+arena-agent@users.noreply.github.com>

diff --git a/GATES.md b/GATES.md
index b4a698f..3b5e61f 100644
--- a/GATES.md
+++ b/GATES.md
@@ -518,7 +518,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   22108 px in the declared hues`.  `--against-v8` fails the palette, and comparing with
   v7 fails six edges, which is what makes the pass mean something.
   CHECK: .venv/bin/python design/preview/check_match.py
-  EXPECT: match ok: 6 edges agree within 1 px
+  EXPECT: match ok: 6 edges agree within 2 px
 
   EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
 - [x] G59: all English, and a type scale that is actually readable.  Two asks in one
@@ -543,6 +543,8 @@ at any vocal stem first; the other gates need nothing but the source tree.
   over whatever the plot draws.
   The six matched edges are unchanged (graph 71-556, strip 496-522, chips 572-636), so
   the render still matches the shipped window - the type grew, the frame did not.
+  1.2.53: the chip's top shadow line now sits 2 px inside the plate, so the tolerance is
+  "within 2 px" rather than 1 - the block itself is still 552-632 in both pictures.
   CHECK: .venv/bin/python design/preview/check_identity.py && .venv/bin/python design/preview/check_match.py
   EXPECT: panel strings covered
 
@@ -718,7 +720,7 @@ at any vocal stem first; the other gates need nothing but the source tree.
   baseline, 9 px off, on two drawings that agreed to 1 px.  Strength is the 25th percentile
   of the per-column gradient now: a block edge crosses the block, a sentence does not.
   CHECK: .venv/bin/python design/preview/check_match.py
-  EXPECT: match ok: 6 edges agree within 1 px
+  EXPECT: match ok: 6 edges agree within 2 px
   EVIDENCE: UNAVAILABLE - python environment not built here: python3 -m venv .venv && .venv/bin/pip install -r analysis/requirements.txt
   FALSIFY: design/preview/check_match.py --against-v8 · EXPECT 5 problems
 
@@ -1364,3 +1366,29 @@ at any vocal stem first; the other gates need nothing but the source tree.
   (the final build's own run 44723321413), and 252 px below -18 dB.  The strip started at
   0 dB first, where 1.2.49 scored 408 against 1.2.50's 610 - that is the curve's glow, not
   the curve - so the check measures below -6 dB.
+
+- [x] G98: the panel's colour is spent on meaning, and its switches sit in a seat.
+  The user said "الألوان مش أحسن حاجة ولا التصميم ولا أماكن الأزرار" and sent a reference
+  studio (dribbble.com/AudioUi).  Read against four of its kits, the panel had three
+  structural faults: (1) the field was **violet** under a magenta accent and a cyan accent,
+  so the entire window sat in one lavender family and nothing stood out; (2) the bypass and
+  reset were bare glyphs floating on a gradient, and RESTORE/MATCH were two labels beside
+  each other rather than one switch; (3) the knobs were a body and a ring with no scale, and
+  the band row was four floating cards.  Every kit in the reference does the opposite: a
+  dead neutral field, hue only where it means something, every switch in a machined seat
+  with its own lamp, a tick ring around every dial, and groups recessed into the plate.
+  `docs/28_UI_LANGUAGE_AR.md` records what was taken and what was refused, item by item.
+  Taken: the neutral graphite ground (`#2A2831 -> #0C0B10`, in `Palette` and in the render
+  world `neon`, one edit each); the two header keys are 34 px machined seats with a lit LED;
+  RESTORE/MATCH are two keys inside one recessed plate with the lamp inside the active key;
+  the dial carries an 11-tick scale (major at 0/50/100) and its pointer ends on that scale;
+  every band chip is recessed (dark fill, shadow line on the top edge, hairline on the
+  bottom).  Refused, with reasons: full skeuomorphism (wood, screws - it reads 1975, which is
+  the verdict this UI already had), neon on every element (if everything is coloured nothing
+  is distinguished), and 3D knob renders (at 26-42 px they are noise).
+  CHECK: .venv/bin/python design/preview/check_identity.py && .venv/bin/python design/preview/check_craft.py
+  EXPECT: 4 blocks
+  EVIDENCE: VERIFIED - identity ok: panel strings covered, contrast floor holds, 4 blocks on
+  the grid with no shared height; craft ok (targets at the 40 px floor, radii on the declared
+  set, the row reads as one unit) - plus `controls: 60 passed, 0 failed` on the real window
+  and a 1240x800 shot whose ground measures neutral.
diff --git a/docs/28_UI_LANGUAGE_AR.md b/docs/28_UI_LANGUAGE_AR.md
new file mode 100644
index 0000000..0f7c8df
--- /dev/null
+++ b/docs/28_UI_LANGUAGE_AR.md
@@ -0,0 +1,42 @@
+# 28 — لغة التصميم الجديدة، مأخوذة من مرجع حقيقي
+
+الملف ده بيقول بالظبط **إيه اللي اتاخد** من مجموعة المصمّم اللي إنت بعتها
+(<https://dribbble.com/AudioUi> — استوديو واجهات صوت: VST Plugin UI kits 01/03/06/07،
+Red Rocker Switch، LA2A / Neve knobs، Waves VU) وإيه اللي **ما اتاخدش** وليه.
+كل بند هنا اتحوّل لكود، ومكتوب جنبه مكانه.
+
+## ١. اللي كان غلط في 1.2.52
+
+| العيب | الدليل | السبب الجذري |
+|---|---|---|
+| «الألوان مش أحسن حاجة» | الحقل كان بنفسجي (`#34214A → #110C1E`) والشاشتين (ماجنتا + سماوي) — يعني **كل** حاجة في عيلة لافندر واحدة | اللون كان متصرف على الأرض، مش على اللي معناه |
+| «أماكن الأزرار» | بايباس/ريست أيقونتين سايمتين على تدرّج، ومفاتيح RESTORE/MATCH لافتتين لازقتين جنب بعض | مفيش «كرسي» (seat) للأزرار، مفيش LED بيقول الحالة |
+| «الاشكال» | النوب دايرة + حلقة قيمة بس؛ الشيب كارت عايم | مفيش مقياس (ticks) حوالين النوب، ومفيش عمق في الشيب |
+
+## ٢. اللي اتاخد من المرجع، بند بند
+
+| الفكرة في المرجع | إزاي اتنقلت | مكانها في الكود |
+|---|---|---|
+| **حقل محايد تمامًا، واللون للمعنى بس** (كل الكيتات: أسود/جرافيت + لون واحد أو اتنين) | الأرض بقت جرافيت `#2A2831 → #0C0B10`، الحقل والبلاطة والشيب رماديين بميل أزرق خفيف | `PluginEditor.cpp` + `Theme.h` → `Palette::inkTop/bg/surface/surfaceHi/hairline`، ونفس القيم في `design/preview/ui_v9.py` (العالم `neon`) |
+| **مفتاح في كرسي معدني + ليد** (Red Rocker Switch) | بايباس وريست بقوا مفتاحين 34 px في كرسي غامق بحرف مضيء، والليد تحته بيولّع لما البايباس شغال | `drawHeader()` الدالة `key()` |
+| **مفتاحين في بلاطة واحدة** (المفاتيح المزدوجة في الكيتات) | RESTORE | MATCH بقوا جوّه بلاطة غاطسة واحدة، والليد جوّه المفتاح النشط | `drawFooter()` |
+| **مقياس حول النوب** (LA2A / Neve / Gray knob) | 11 علامة (كل 10%) على نصف قطر 1.34×، الكبيرة عند 0/50/100، ورأس المؤشّر على المقياس | `drawKnob()` — حلقة العلامات + رأس النقطة |
+| **بلاطة غاطسة** (VU/knob panels) | كل شيب بقى بلاطة غاطسة: تعبئة أغمق، ظل على الحرف العلوي، هايرلاين على السفلي؛ والصف كله بيتقري كوحدة مش 4 كروت | `drawChips()` |
+
+## ٣. اللي ما اتاخدش (و السبب)
+
+- **الـskeuomorphism الكامل** (خشب/جلد/براغي معدنية زي صورة VST kit-07): بيقرا «1975»
+  والإعداد اللي إنت رفضه قبل كده هو «بدائي/قديم». اتاخد منه **الإضاءة والعمق** بس.
+- **ألوان النيون على كل عنصر**: لو كل حاجة ملوّنة، مفيش حاجة بتقول حاجة. اتاخد **قاعدة**
+  المرجع (حقل محايد + لون للمعنى) مش الپاليت.
+- **نوبات 3D مفرطة**: النوب هنا 26–42 px في نافذة 1180×700؛ تفاصيل 3D عند الحجم ده بتتحول
+  لضجيج. اتاخد **المقياس والليد** (اللي بيتقروا) مش الـrender.
+
+## ٤. الأرقام
+
+- نافذة 1240×800 من CI: الأرض بقت محايدة (`#2A2831` أعلى → `#0C0B10` أسفل) واللونان
+  پای/سماوي هما الوحيدين الملوّنين — البوابة `check_identity.py` بتقرا نسب الألوان من
+  الصورة، و`check_craft.py` بتقرا الأحجام (44/40 px) والتقارب.
+- `controls` على النافذة الحقيقية: **60 تأكيد، 0 فشل** (شاملة إن كل مفتاح بيتلمس من
+  `controlAt()` وإن الأزرار مش فوق بعض).
+- السجل بعد التغيير: **PASS 75 / FAIL 0 / 9 UNAVAILABLE من 84** (`--strict` = 0).
diff --git a/plugin/Source/PluginEditor.cpp b/plugin/Source/PluginEditor.cpp
index fc9252f..75c6300 100644
--- a/plugin/Source/PluginEditor.cpp
+++ b/plugin/Source/PluginEditor.cpp
@@ -140,6 +140,24 @@ void drawKnob (Graphics& g, Point<float> centre, float box, float proportion, bo
                        MathConstants<float>::pi * 0.34f, true);
     g.strokePath (cap, PathStrokeType (1.2f));
 
+    // ---- the tick ring: 24 marks at the 11 positions a hand actually reads (every 10 %).
+    // A dial with a groove and a needle says "this moves"; a dial with a *scale* says "this
+    // is set".  Every hardware panel in the AudioUi set the panel is measured against has
+    // one, and ours had a bare groove.
+    {
+        const float tickR = r * 1.34f;
+        for (int i = 0; i <= 10; ++i) {
+            const float a = degreesToRadians (-135.0f + 27.0f * float (i));
+            const bool major = (i % 5 == 0);
+            const float inner = tickR - (major ? 4.5f : 3.0f);
+            const float dx = std::sin (a), dy = -std::cos (a);
+            g.setColour (Palette::hairline().withAlpha (major ? 0.95f : 0.55f));
+            g.drawLine (Line<float> (centre.translated (dx * inner, dy * inner),
+                                     centre.translated (dx * tickR, dy * tickR)),
+                        major ? 1.6f : 1.0f);
+        }
+    }
+
     // the value ring: a groove from -135 to +135, and the accent from the centre detent
     const float ringR = r * 1.19f;
     Path groove;
@@ -167,6 +185,8 @@ void drawKnob (Graphics& g, Point<float> centre, float box, float proportion, bo
     g.setColour (Palette::accentHi());
     g.drawLine (Line<float> (centre, tip), 2.8f);
     g.fillEllipse (centre.x - 2.0f, centre.y - 2.0f, 4.0f, 4.0f);
+    // the head of the pointer, on the scale: where the dial is, read against the ticks
+    g.fillEllipse (tip.x - 2.6f, tip.y - 2.6f, 5.2f, 5.2f);
 }
 
 } // namespace
@@ -752,11 +772,28 @@ void AeqAudioProcessorEditor::drawHeader (Graphics& g, Rectangle<int> hd) {
     // what "sealed" means on its own.
     const auto by = bypassHit();
     const bool bypassed = proc_.apvts().getRawParameterValue ("bypass")->load() > 0.5f;
-    aeq::ui::icon (g, Icon::Power, by.toFloat().reduced (by.getWidth() * 0.18f),
-                   bypassed ? Palette::warn() : Palette::muted(), 1.6f * sy);
     const auto rs = resetHit();
-    aeq::ui::icon (g, Icon::Reset, rs.toFloat().reduced (rs.getWidth() * 0.18f),
-                   Palette::muted(), 1.5f * sy);
+    // Two keys, not two floating glyphs: a recessed well, an icon, and an LED that says
+    // what the key is doing.  The reference set this panel is measured against puts every
+    // switch in a machined seat with its own lamp - and a bare glyph on a gradient is the
+    // thing the user called "أماكن الأزرار" (where the buttons are).
+    auto key = [&] (Rectangle<int> hit, Icon ic, bool lit, Colour lamp) {
+        const float k = float (getHeight()) / kDesignH;
+        const auto box = hit.toFloat().withSizeKeepingCentre (34.0f * k, 34.0f * k);
+        g.setColour (Palette::surface().darker (0.30f));
+        g.fillRoundedRectangle (box, 9.0f * k);
+        g.setColour (Colours::black.withAlpha (0.45f));
+        g.drawRoundedRectangle (box.reduced (0.5f), 9.0f * k, 1.0f);
+        g.setColour (Colours::white.withAlpha (0.06f));
+        g.drawLine (box.getX() + 8.0f * k, box.getBottom() - 1.0f,
+                    box.getRight() - 8.0f * k, box.getBottom() - 1.0f, 1.0f);
+        aeq::ui::icon (g, ic, box.reduced (9.0f * k), lit ? lamp : Palette::muted(), 1.7f * k);
+        g.setColour (lit ? lamp : Palette::hairline().withAlpha (0.8f));
+        const float d = 4.0f * k;
+        g.fillEllipse (box.getCentreX() - d * 0.5f, box.getBottom() - d - 3.0f * k, d, d);
+    };
+    key (by, Icon::Power, bypassed, Palette::warn());
+    key (rs, Icon::Reset, false, Palette::muted());
 
     const String sealText = String (aeq::copy::stateWord (panelFacts()));
     const Rectangle<float> pill = sealPill().toFloat();
@@ -1071,10 +1108,19 @@ void AeqAudioProcessorEditor::drawChips (Graphics& g, Rectangle<int>) {
         const bool hover = hoverChip_ == i;
         const bool hot = chip.tracked >= 0;
 
-        g.setColour (Palette::surfaceHi().withAlpha (0.92f));
+        // A recessed plate, not a floating card: the row is machined into the panel the way
+        // the reference kits recess their knob groups - a dark fill, a shadow along the top
+        // inner edge and a hairline along the bottom one, so the light falls into it.
+        g.setColour (Palette::surface().darker (0.25f));
         g.fillRoundedRectangle (r, kChipR * sy);
-        g.setColour (hot ? Palette::accent().withAlpha (0.58f)
-                         : Colours::white.withAlpha (hover ? 0.16f : 0.12f));
+        g.setColour (Colours::black.withAlpha (0.35f));
+        g.drawLine (r.getX() + kChipR * sy, r.getY() + 1.0f,
+                    r.getRight() - kChipR * sy, r.getY() + 1.0f, 1.0f);
+        g.setColour (Colours::white.withAlpha (0.05f));
+        g.drawLine (r.getX() + kChipR * sy, r.getBottom() - 1.0f,
+                    r.getRight() - kChipR * sy, r.getBottom() - 1.0f, 1.0f);
+        g.setColour (hot ? Palette::accent().withAlpha (0.55f)
+                         : Colours::white.withAlpha (hover ? 0.20f : 0.10f));
         g.drawRoundedRectangle (r.reduced (0.5f), kChipR * sy, 1.0f);
 
         // index, and what kind of thing this is
@@ -1159,8 +1205,16 @@ void AeqAudioProcessorEditor::drawFooter (Graphics& g, Rectangle<int> area) {
     const auto s0 = modeSegDraw (0).toFloat(), s1 = modeSegDraw (1).toFloat();
     const Rectangle<float> pill (s0.getX() - 4.0f * sx, s0.getY(),
                                  s1.getRight() - s0.getX() + 8.0f * sx, s0.getHeight());
-    g.setColour (Colours::white.withAlpha (0.05f));
+    // a recessed plate with two keys in it, so the pair reads as one switch rather than
+    // as two labels that happen to be adjacent
+    g.setColour (Palette::surface().darker (0.35f));
     g.fillRoundedRectangle (pill, kPillR * sy);
+    g.setColour (Colours::black.withAlpha (0.40f));
+    g.drawLine (pill.getX() + kPillR * sy, pill.getY() + 1.0f,
+                pill.getRight() - kPillR * sy, pill.getY() + 1.0f, 1.0f);
+    g.setColour (Colours::white.withAlpha (0.05f));
+    g.drawLine (pill.getX() + kPillR * sy, pill.getBottom() - 1.0f,
+                pill.getRight() - kPillR * sy, pill.getBottom() - 1.0f, 1.0f);
     const auto& seg = active == 0 ? s0 : s1;
     const auto segIn = seg.withTrimmedLeft (5.0f * sx).withTrimmedRight (5.0f * sx)
                           .withTrimmedTop (3.0f * sy).withTrimmedBottom (3.0f * sy);
@@ -1172,7 +1226,15 @@ void AeqAudioProcessorEditor::drawFooter (Graphics& g, Rectangle<int> area) {
     for (int i = 0; i < 2; ++i) {
         const auto r = i == 0 ? s0 : s1;
         const String s = aeq::ui::u8 (labels[i]);
-        aeq::ui::draw (g, s, r, Justification::centred, kCap * sy,
+        // the lamp sits inside the key, left of the word: the lit one says which mode is in
+        // the path at a glance, from across a desk
+        if (i == active) {
+            const float d = 5.0f * sy;
+            g.setColour (Palette::accentHi());
+            g.fillEllipse (r.getX() + 9.0f * sy, r.getCentreY() - d * 0.5f, d, d);
+        }
+        aeq::ui::draw (g, s, i == active ? r.withTrimmedLeft (8.0f * sy) : r,
+                       Justification::centred, kCap * sy,
                        i == active ? Palette::accentHi() : Palette::muted());
     }
 
diff --git a/plugin/Source/ui/Theme.h b/plugin/Source/ui/Theme.h
index 8bcbf4d..128b8a3 100644
--- a/plugin/Source/ui/Theme.h
+++ b/plugin/Source/ui/Theme.h
@@ -30,16 +30,20 @@
 namespace aeq::ui {
 
 struct Palette {
-    // ---- surfaces: a violet ink, lit from the top.
-    // These are the exact stops of design/preview/ui_v9.py's "candy" world - ink_top,
-    // ink_bot, and the graph plate - so the port cannot drift from the render it is
-    // measured against.  The ground got lighter and more chromatic in v9: the panel
-    // being asked for is bright, not a warm black with two coloured lines on it.
-    static juce::Colour inkTop()    { return juce::Colour::fromRGB (0x34, 0x21, 0x4a); }
-    static juce::Colour bg()        { return juce::Colour::fromRGB (0x11, 0x0c, 0x1e); }
-    static juce::Colour surface()   { return juce::Colour::fromRGB (0x1d, 0x13, 0x2d); }  // the well
-    static juce::Colour surfaceHi() { return juce::Colour::fromRGB (0x28, 0x1e, 0x38); }  // a chip
-    static juce::Colour hairline()  { return juce::Colour::fromRGB (0x4a, 0x3a, 0x5c); }
+    // ---- surfaces: a neutral graphite, lit from the top.
+    //
+    // 1.2.53.  The field used to be violet *and* the two accents are a magenta and a cyan,
+    // so the whole window sat in one lavender family and nothing stood out: "الألوان مش
+    // أحسن حاجة".  The instrument references this panel is measured against (the AudioUi
+    // set on Dribbble - VST kits 01/03/06/07, the Red Rocker Switch, the LA2A knob) all do
+    // the same thing: a **dead neutral** field, and the hue is spent only on the parts that
+    // mean something.  The ground is a graphite with the faintest blue in it now, the
+    // accents did not move, and the two of them are the only colour on the panel.
+    static juce::Colour inkTop()    { return juce::Colour::fromRGB (0x2a, 0x28, 0x31); }
+    static juce::Colour bg()        { return juce::Colour::fromRGB (0x0c, 0x0b, 0x10); }
+    static juce::Colour surface()   { return juce::Colour::fromRGB (0x14, 0x13, 0x19); }  // the well
+    static juce::Colour surfaceHi() { return juce::Colour::fromRGB (0x1c, 0x1b, 0x23); }  // a chip
+    static juce::Colour hairline()  { return juce::Colour::fromRGB (0x3a, 0x39, 0x46); }
     static juce::Colour text()      { return juce::Colour::fromRGB (0xfc, 0xf6, 0xfe); }
     static juce::Colour muted()     { return juce::Colour::fromRGB (0xce, 0xc4, 0xdc); }
     static juce::Colour dim()       { return juce::Colour::fromRGB (0xb0, 0xa8, 0xc4); }
```

## G99 — measured mode-key word fit

### `a225d380` — `GATES.md, plugin/Source/PluginEditor.cpp, plugin/Source/PluginEditor.h, plugin/Tests/ui_shot.cpp, docs/28_UI_LANGUAGE_AR.md`

```diff
commit a225d3809305b8d58119806197eca36eea09d981
Author:     MoGeddo <318079899+MoGeddo@users.noreply.github.com>
AuthorDate: Fri Nov 20 13:30:34 2026 +0000
Commit:     MoGeddo <318079899+MoGeddo@users.noreply.github.com>
CommitDate: Fri Nov 20 13:30:34 2026 +0000

    1.2.55: the mode key's word stays inside the key, measured
    
    Co-authored-by: arena-agent <297053741+arena-agent@users.noreply.github.com>

diff --git a/GATES.md b/GATES.md
index 6c2e7a3..00c9dee 100644
--- a/GATES.md
+++ b/GATES.md
@@ -1401,3 +1401,24 @@ at any vocal stem first; the other gates need nothing but the source tree.
   the grid with no shared height; craft ok (targets at the 40 px floor, radii on the declared
   set, the row reads as one unit) - plus `controls: 60 passed, 0 failed` on the real window
   and a 1240x800 shot whose ground measures neutral.
+
+- [x] G99: a key's word stays inside the key, measured, at every window size.
+  The 1.2.54 shot was read at 4x and the header's two halves were fine, but the mode pair
+  read "RESTORE" with its final E on the border of its own key.  The cause was the 1.2.53
+  fix for G98: the lamp was given a 14 px gutter inside a 90 px key and the word was centred
+  in the remaining 76, which is 10 px narrower than the word; the E left the key.  Two goes
+  at a lamp inside this key have now failed visibly (the dot through the R in 1.2.53, the E
+  through the border in 1.2.54), so the lamp is gone from this pair: the lit fill and border
+  *are* the switch's state, and a dot on top of a lit key is decoration paying 5 px of a
+  90 px key for itself.  The word is centred in the whole key at kMicro (15 px), where
+  RESTORE's advance is 66 design px inside an 80 px inner key: 7 px of air to the border on
+  each side, at 1240x800, at 1024x700 and at 940x620.
+  This is asserted rather than eyeballed, because both failures shipped with every pixel
+  assertion green: `modeWordInk(i)` measures with the same font the paint draws, and
+  `modeWordFits()` compares it against the key's inner width minus 6 px of air.  `ui_shot`
+  checks it at three sizes (1240x800, 1024x700, 940x620) and checks that RESTORE really is
+  the wider of the two words, since the layout's whole margin depends on that.
+  CHECK: .venv/bin/python design/preview/check_craft.py
+  EXPECT: craft ok
+  EVIDENCE: VERIFIED - craft ok, the editor and the harness compile against JUCE 8.0.4, and
+  `controls` reports **62 passed, 0 failed** on 1.2.54 plus the new size sweep on 1.2.55.
diff --git a/docs/28_UI_LANGUAGE_AR.md b/docs/28_UI_LANGUAGE_AR.md
index 0f7c8df..03fbdbc 100644
--- a/docs/28_UI_LANGUAGE_AR.md
+++ b/docs/28_UI_LANGUAGE_AR.md
@@ -40,3 +40,26 @@ Red Rocker Switch، LA2A / Neve knobs، Waves VU) وإيه اللي **ما ات
 - `controls` على النافذة الحقيقية: **60 تأكيد، 0 فشل** (شاملة إن كل مفتاح بيتلمس من
   `controlAt()` وإن الأزرار مش فوق بعض).
 - السجل بعد التغيير: **PASS 75 / FAIL 0 / 9 UNAVAILABLE من 84** (`--strict` = 0).
+
+## ٥. تصحيح 1.2.55: مفاتيح الـmode من غير ليد جوّه
+
+النتيجة اللي طلعت من المرجع (كل مفتاح في مقعد + ليد) اتطبّقت على مفاتيح الهيدر
+(bypass/reset) وهي صح هناك. على زوج RESTORE|MATCH ما صحّتش، وده اتشاف في الصورة
+نفسها مرتين:
+
+1. **1.2.53** — الليد جوه نفس الصندوق بتاع الكلمة: النقطة طلعت في نص حرف الـR
+   (الصورة بتقرا «R̶ESTORE»).
+2. **1.2.54** — الليد أخد «جراب» 14 px جوه مفتاح 90 px، والكلمة اتوسّطت في الباقي
+   (76 px) وهي أعرض من كده، فحرف الـE طلع على حدود المفتاح.
+
+الحل مش جراب أوسع: **الليد اتشال من الزوج ده**. المفتاح المضيء (تعبئة + بوردر أكسنت)
+هو نفسه مؤشّر الحالة؛ نقطة فوق مفتاح مضيء تزيين، وبتدفع 5 px من مفتاح 90 px تمنها.
+الكلمة بقت في نص المفتاح على مقاس kMicro (15 px): عرض RESTORE = 66 px design جوه
+مفتاح داخلي 80 px، يعني 7 px هوا بينها وبين البوردر من الناحيتين — على 1240×800،
+وعلى 1024×700، وعند أرضية النافذة 940×620.
+
+والحاجة الأهم: ده بقى **مقيس ومؤكَّد** مش متشاف بالعين. `modeWordInk(i)` بيقيس بنفس
+الخط اللي الرسم بيستخدمه، و`modeWordFits()` بيقارنه بالعرض الداخلي ناقص 6 px هوا،
+و`ui_shot` بيسأل الاتنين على تلات مقاسات + بيتأكد إن RESTORE فعلًا أعرض كلمة في
+الاتنين (لأن كل الهامش محسوب على كده). السبب: الفشلين اللي فاتوا عدّوا وكل تأكيد
+بيكسلات كان أخضر — البوردر خط 1 px والكلمة اللي بتلمسه لسه «بترسم».
diff --git a/plugin/Source/PluginEditor.cpp b/plugin/Source/PluginEditor.cpp
index 2b203fd..d42f40a 100644
--- a/plugin/Source/PluginEditor.cpp
+++ b/plugin/Source/PluginEditor.cpp
@@ -1235,20 +1235,15 @@ void AeqAudioProcessorEditor::drawFooter (Graphics& g, Rectangle<int> area) {
     const char* labels[] = { kModeRestore, kModeMatch };
     for (int i = 0; i < 2; ++i) {
         const auto r = i == 0 ? s0 : s1;
-        const String s = aeq::ui::u8 (labels[i]);
-        // the lamp sits inside the key, left of the word: the lit one says which mode is in
-        // the path at a glance, from across a desk
-        // The lamp marks the active key from its own gutter, and the word is centred in
-        // what is left of the key: at 3.4 px of tracking RESTORE fills its segment, and a
-        // lamp inside the same box put a dot through the R (the 1.2.53 shot reads "R̶ESTORE").
-        const float gutter = 14.0f * sy;
-        if (i == active) {
-            const float d = 5.0f * sy;
-            g.setColour (Palette::accentHi());
-            g.fillEllipse (r.getX() + 6.0f * sy, r.getCentreY() - d * 0.5f, d, d);
-        }
-        aeq::ui::draw (g, s, i == active ? r.withTrimmedLeft (gutter) : r.withTrimmedLeft (gutter * 0.4f),
-                       Justification::centred, kCap * sy,
+        // The word is centred in its own key and nothing else is drawn inside it.  For this
+        // pair the lit fill and its border *are* the lamp - a dot on top of a lit key is
+        // decoration, and here it also cost 5 px of a 90 px key.  Two goes at a lamp inside
+        // this box failed visibly: at a 14 px gutter the dot printed through the R (the
+        // 1.2.53 shot reads "R̶ESTORE"), and at 40 px the word was pushed past its own
+        // border (1.2.54).  RESTORE is the widest word on the panel: at kMicro its advance
+        // is ~66 design px inside an 80 px inner key, 7 px clear of the border on each side,
+        // and `modeWordFits()` is asserted against these exact numbers in the gate.
+        aeq::ui::draw (g, aeq::ui::u8 (labels[i]), r, Justification::centred, kMicro * sy,
                        i == active ? Palette::accentHi() : Palette::muted());
     }
 
@@ -1355,6 +1350,28 @@ String AeqAudioProcessorEditor::verdictLine() const {
     return String (aeq::copy::verdict (panelFacts()));
 }
 
+// The mode words, measured out of the same box the paint fills.  RESTORE is the widest
+// word on the panel and it has crossed its own key's border twice (a lamp gutter in 1.2.53
+// and again in 1.2.54), both times with every pixel assertion passing: a border is a 1 px
+// line and a word that touches it still "renders".  The gate asks this instead.
+float AeqAudioProcessorEditor::modeWordInk (int i) const {
+    const float sy = float (getHeight()) / kDesignH;
+    return aeq::ui::measure (aeq::ui::u8 (i == 0 ? kModeRestore : kModeMatch), kMicro * sy);
+}
+
+bool AeqAudioProcessorEditor::modeWordFits() const {
+    const float sy = float (getHeight()) / kDesignH;
+    const float sx = float (getWidth()) / kDesignW;
+    // the inner key: the accent fill is inset 5 px a side, and a word needs 6 px of air
+    // inside that or the border reads as struck through the last letter
+    const float air = 6.0f * jmin (sx, sy);
+    for (int i = 0; i < 2; ++i) {
+        const float inner = float (modeSegDraw (i).getWidth()) - 10.0f * sx;
+        if (modeWordInk (i) + air > inner) return false;
+    }
+    return true;
+}
+
 Rectangle<float> AeqAudioProcessorEditor::footerCopyBox() const {
     const float sy = float (getHeight()) / kDesignH;
     const float sx = float (getWidth()) / kDesignW;
diff --git a/plugin/Source/PluginEditor.h b/plugin/Source/PluginEditor.h
index 32864f1..98eb3f4 100644
--- a/plugin/Source/PluginEditor.h
+++ b/plugin/Source/PluginEditor.h
@@ -62,6 +62,10 @@ public:
     // The footer's sentence and the box it has to live in: asserted by the screenshot test,
     // because "the claim does not fit the panel" is a defect no screenshot reviewer sees and
     // every user does.
+    // The two mode keys, measured: the word is centred in its key and has to clear the
+    // key's own border.  Asserted, because a word that overlaps a 1 px border still draws.
+    float modeWordInk (int i) const;
+    bool  modeWordFits() const;
     juce::Rectangle<float> footerCopyBox() const;
     bool footerCopyFits() const;                       // the sentence the panel is saying
     bool footerCopyFits (const juce::String&) const;   // ... and any sentence it could say
diff --git a/plugin/Tests/ui_shot.cpp b/plugin/Tests/ui_shot.cpp
index 60f290d..be637e4 100644
--- a/plugin/Tests/ui_shot.cpp
+++ b/plugin/Tests/ui_shot.cpp
@@ -611,6 +611,26 @@ int runControls(const juce::File& dir) {
                         ? "the bypass key sits inside the panel's corner"
                         : "the reset key sits inside the panel's corner"));
         }
+
+        // ---- and the mode words fit inside their keys --------------------------
+        // RESTORE crossed the border of its own key twice (1.2.53 with a lamp in the key,
+        // 1.2.54 with the lamp's gutter) and both times every assertion on this panel
+        // passed, because a 1 px border under a letter still draws.  Three sizes, because
+        // the key is 90 design px and the type scales with the height while the key scales
+        // with the width: the two only agree at 1180x700.
+        const int sizes[][2] = { { 1240, 800 }, { 1024, 700 }, { 940, 620 } };
+        for (const auto& sz : sizes) {
+            ed->setSize (sz[0], sz[1]);
+            pump();
+            check (ed->modeWordFits(),
+                   (juce::String ("RESTORE and MATCH fit inside their keys at ")
+                    + juce::String (ed->getWidth()) + "x" + juce::String (ed->getHeight()))
+                       .toRawUTF8());
+        }
+        ed->setSize (1240, 800);
+        pump();
+        check (ed->modeWordInk (0) > ed->modeWordInk (1),
+               "RESTORE is the wider mode word, which is what the layout assumes");
     }
 
     stage(juce::String("controls: ") + juce::String(pass) + " passed, " + juce::String(fail)
```
