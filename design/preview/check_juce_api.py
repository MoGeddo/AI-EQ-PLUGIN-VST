#!/usr/bin/env python3
"""check_juce_api.py - the UI headers compile against the JUCE we actually pin.

This is context7's idea taken literally.  Its whole premise is that a model writes
API calls from memory, the memory is a version behind, and the build breaks six
minutes later on a Windows runner.  The fix is not "be careful", it is *pin the
version and compile the thing*.  So:

  1. the version is read out of plugin/CMakeLists.txt (the GIT_TAG that FetchContent
     uses) - not hard-coded here, so bumping JUCE cannot leave this gate checking an
     older one;
  2. the JUCE checkout on disk must be at that exact tag, otherwise the result means
     nothing ("it compiled against something else" is the bug this gate exists for);
  3. every UI header is compiled with -fsyntax-only against it.  Syntax-only is the
     right depth: it catches a signature that moved between versions (which is the
     failure mode), without spending six minutes linking modules the test does not
     use.

The two stubs it writes (JuceHeader.h and BinaryData.h) are what CMake generates at
configure time; compiling a header without them would fail for reasons that have
nothing to do with the API.

    JUCE_PATH=/tmp/JUCE-8.0.4 /tmp/venv/bin/python design/preview/check_juce_api.py
"""
from __future__ import annotations

import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
ARGS = argparse.ArgumentParser()
ARGS.add_argument("--msvc", action="store_true",
                  help="syntax-check with the Visual Studio x64 compiler (Windows CI)")
OPTIONS = ARGS.parse_args()
CMAKE = ROOT / "plugin" / "CMakeLists.txt"
SRC = ROOT / "plugin" / "Source"

problems: list[str] = []
notes: list[str] = []

# ------------------------------------------------------------------ 1. the pin
cmake = CMAKE.read_text(encoding="utf-8")
m = re.search(r"FetchContent_Declare\(JUCE.*?GIT_TAG\s+([\w.\-]+)", cmake, re.S)
if not m:
    print("FAIL plugin/CMakeLists.txt does not pin a JUCE tag")
    sys.exit(1)
PINNED = m.group(1)

# ------------------------------------------------------------------ 2. the checkout
def find_juce() -> pathlib.Path:
    """The checkout, wherever it was put: JUCE_PATH wins, then the three places this
    repository's own script and this machine's history use.  A /tmp download does not
    survive a restart, a ~ copy does, and a gate that only looks in /tmp reports four
    green checks as failures the morning after - which is exactly what happened."""
    if os.environ.get("JUCE_PATH"):
        return pathlib.Path(os.environ["JUCE_PATH"])
    for cand in ("/tmp/JUCE-8.0.4", pathlib.Path.home() / "JUCE-8.0.4",
                 "/opt/JUCE-8.0.4"):
        if (pathlib.Path(cand) / "modules" / "juce_gui_basics").exists():
            return pathlib.Path(cand)
    return pathlib.Path("/tmp/JUCE-8.0.4")


JUCE = find_juce()
if not (JUCE / "modules" / "juce_gui_basics").exists():
    print(f"FAIL no JUCE checkout at {JUCE} - fetch it with\n"
          f"  git clone --depth 1 --branch {PINNED} "
          f"https://github.com/juce-framework/JUCE.git {JUCE}\n"
          "(-fsyntax-only needs the module headers, not a build)")
    sys.exit(1)

head = (JUCE / "modules" / "juce_core" / "juce_core.h").read_text(errors="ignore")[:4000]
vm = re.search(r"version:\s*([\d.]+)", head)
on_disk = vm.group(1) if vm else "unknown"
if on_disk != PINNED:
    problems.append(f"the checkout at {JUCE} is JUCE {on_disk}, CMake pins {PINNED} - "
                    "a compile against the wrong version proves nothing")
else:
    notes.append(f"JUCE {PINNED} pinned in CMake and present on disk")

# ------------------------------------------------------------------ 3. compile
msvc_vcvars: pathlib.Path | None = None
if OPTIONS.msvc:
    if os.name != "nt":
        print("FAIL --msvc is only available on Windows")
        sys.exit(1)
    vswhere = pathlib.Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) \
              / "Microsoft Visual Studio" / "Installer" / "vswhere.exe"
    if not vswhere.is_file():
        print("FAIL vswhere.exe not found; Visual Studio C++ tools are required")
        sys.exit(1)
    found = subprocess.run(
        [str(vswhere), "-latest", "-products", "*", "-requires",
         "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"],
        capture_output=True, text=True)
    install = found.stdout.strip()
    msvc_vcvars = pathlib.Path(install) / "VC" / "Auxiliary" / "Build" / "vcvars64.bat"
    if found.returncode != 0 or not msvc_vcvars.is_file():
        print(f"FAIL Visual Studio x64 environment not found under {install or '(empty path)'}")
        sys.exit(1)
    cxx = "cl.exe"
else:
    cxx = shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        print("FAIL no C++ compiler available")
        sys.exit(1)

# Compile shipped UI headers only. MotionSpec.h was intentionally retired as dead code;
# ProblemList.h was intentionally removed with the obsolete report-card UI. Neither is a
# product dependency, so listing either here would turn an accepted deletion into a false fail.
HEADERS = ["ui/Theme.h", "ui/ArabicText.h", "ui/CurveView.h",
           "ui/PanelCopy.h", "ui/BandRow.h"]

# ...and the editor itself.  The UI headers compiled for four versions while the
# window they were supposed to describe still drew the old layout; a gate that stops
# at the headers cannot see that.  PluginEditor.cpp is the translation unit that
# actually paints the panel, so it is compiled here too.
EDITOR = "PluginEditor.cpp"

# and the screenshot test, which is the second translation unit that paints.  It broke
# the Windows build on 1.2.9 by using ProblemList through someone else's include.
SHOT = "Tests/ui_shot.cpp"
TESTS = ROOT / "plugin" / "Tests"
missing = [h for h in HEADERS if not (SRC / h).exists()]
if missing:
    problems.append("headers named in this gate no longer exist: " + ", ".join(missing))

STUB = {
    "JuceHeader.h": "#pragma once\n#include <juce_gui_basics/juce_gui_basics.h>\n",
    "BinaryData.h": (
        "#pragma once\n#include <juce_core/juce_core.h>\n"
        "// stub for the syntax check: juce_add_binary_data() generates the real one\n"
        "namespace BinaryData {\n"
        '    static const char* CairoRegular_ttf = "";\n'
        "    static const int CairoRegular_ttfSize = 0;\n"
        '    static const char* CairoSemiBold_ttf = "";\n'
        "    static const int CairoSemiBold_ttfSize = 0;\n"
        '    static const char* geddomark_png = "";\n'
        "    static const int geddomark_pngSize = 0;\n"
        "}\n"),
}

def compile_syntax(source: pathlib.Path, tdp: pathlib.Path) -> subprocess.CompletedProcess:
    includes = [JUCE / "modules", tdp, SRC]
    defines = ["JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1", "JUCE_WEB_BROWSER=0",
               "JUCE_USE_CURL=0"]
    if OPTIONS.msvc:
        args = ["cl.exe", "/nologo", "/Zs", "/std:c++17", "/EHsc", "/permissive-", "/W4"]
        args += ["/D" + define for define in defines]
        for include in includes:
            args += ["/I", str(include)]
        args.append(str(source))
        batch = tdp / (source.stem + "_syntax.cmd")
        batch.write_text("@echo off\r\n"
                         f'call "{msvc_vcvars}" >nul\r\n'
                         "if errorlevel 1 exit /b %errorlevel%\r\n"
                         + subprocess.list2cmdline(args) + "\r\n"
                         "exit /b %errorlevel%\r\n", encoding="utf-8")
        return subprocess.run(["cmd.exe", "/d", "/c", str(batch)], cwd=ROOT,
                              capture_output=True, text=True)
    args = [cxx, "--std=c++17", "-fsyntax-only", "-Wall", "-Wextra"]
    args += ["-D" + define for define in defines]
    args += [f"-I{include}" for include in includes]
    args.append(str(source))
    return subprocess.run(args, cwd=ROOT, capture_output=True, text=True)


with tempfile.TemporaryDirectory() as td:
    tdp = pathlib.Path(td)
    for name, body in STUB.items():
        (tdp / name).write_text(body, encoding="utf-8")
    tu = tdp / "tu.cpp"
    tu.write_text("".join(f'#include "{h}"\n' for h in HEADERS if (SRC / h).exists()),
                  encoding="utf-8")
    r = compile_syntax(tu, tdp)
    compiler_desc = "MSVC /Zs" if OPTIONS.msvc else "-fsyntax-only with -Wall -Wextra"
    if r.returncode != 0:
        problems.append("the UI headers do not compile against JUCE "
                        f"{on_disk}:\n{(r.stderr or r.stdout).strip()[:1000]}")
    else:
        warnings = [ln for ln in (r.stderr or r.stdout or "").splitlines()
                    if "warning" in ln.lower()]
        notes.append(f"{len(HEADERS)} UI headers syntax-check clean against JUCE {on_disk} "
                     f"with {compiler_desc}"
                     + (f" ({len(warnings)} warnings)" if warnings else ""))

    editor = SRC / EDITOR
    if not editor.exists():
        problems.append(f"{EDITOR} is missing - there is nothing to draw the window")
    else:
        r2 = compile_syntax(editor, tdp)
        if r2.returncode != 0:
            problems.append(f"{EDITOR} does not compile against JUCE {on_disk}:\n"
                            f"{(r2.stderr or r2.stdout).strip()[:1000]}")
        else:
            w2 = [ln for ln in (r2.stderr or r2.stdout or "").splitlines()
                  if "warning" in ln.lower()]
            notes.append(f"the editor ({EDITOR}) syntax-check clean"
                         + (f" with {len(w2)} warnings" if w2 else ""))

    # The dial rule, as a gate rather than as a good intention.  A knob's angle is a
    # *proportion*; a parameter value is not.  In 1.2.12 drawRotarySlider was handed
    # s.getValue() directly, so 100 % of "strength" became 26 865 degrees and both knobs
    # span like a slot machine on the way to their value.  Two checks, both cheap:
    # (1) the value must go through valueToProportionOfLength;
    # (2) the box the child is given must be big enough for a ring drawn at 1.19 x the
    #     body - at 42 px the outer arc was clipped by the child's own bounds.
    if editor.exists():
        src = editor.read_text(encoding="utf-8")
        call = re.search(r"void drawRotarySlider.*?override\s*\{(.*?)\n    \}", src, re.S)
        # comments out: this gate reads code, and a comment that names the fix is not the fix
        body = "\n".join(ln.split("//")[0] for ln in (call.group(1) if call else "").splitlines())
        if not body.strip():
            problems.append("there is no drawRotarySlider to check - the dial rule cannot "
                            "be verified without it")
        elif (re.search(r"\.getValue\s*\(\s*\)", body)
              and not re.search(r"valueToProportionOfLength\s*\(", body)):
            problems.append("drawRotarySlider hands the dial a parameter value instead of "
                            "a proportion (valueToProportionOfLength): the needle spins")
        box = re.search(r"const int box = roundToInt \(([0-9.]+)f \* sy\)", src)
        if box and float(box.group(1)) < 50.0:
            problems.append(f"the knob box is {box.group(1)} px - the value ring is drawn "
                            "at 1.19 x the body and gets clipped by the child's bounds")
        notes.append("the dials take proportions, not values, and their boxes hold the ring")

    # ---- 4. every control a person can press does something ---------------------
    # The user's report was "some keys do not come back and I cannot tell where the scan
    # stops or starts".  Both were true, and neither was a drawing problem:
    #   * reset called requestReset(), which cleared the core but left the processor not
    #     learning - one reset after one stop and the plugin never analysed again;
    #   * the clamp called core().reopen() while the processor stayed stopped, so "OPEN"
    #     was a word with nothing behind it.
    # A handler that names a control has to reach a function that changes the state, and
    # this reads the handlers to check it does.
    if editor.exists():
        src = editor.read_text(encoding="utf-8")
        handlers = {
            # The clamp now has a third verb - refuse - and a refusal that only *looks*
            # like a refusal is the worst of the three: the press does nothing visible and
            # the take still seals.  So the clamp has to reach `showSealRefusal()`, and
            # that function has to be the one that decides - which is asserted below by
            # name, because a `return false` in its first line passes a "calls it" check.
            "the clamp": ("if (clampHit().contains (p))", "proc_.reopenPass()",
                          "proc_.stopLearning()", "showSealRefusal()"),
            "reset":     ("if (resetHit().contains (p))", "proc_.relearn()", None),
            "bypass":    ("if (bypassHit().contains (p))", "setValueNotifyingHost", None),
            "the mode":  ("if (modeSeg (i).contains (p))", "setValueNotifyingHost", None),
            "space":     ("keyPressed", "proc_.stopLearning()", "proc_.reopenPass()"),
        }
        # Inside mouseDown only.  The first version of this check searched the whole file
        # and found the *tooltip* text for reset first, then reported that reset changes
        # nothing - a gate reading the wrong function is the same bug it was written to
        # catch, one level up.
        down_at = src.find("void AeqAudioProcessorEditor::mouseDown")
        down_end = src.find("\nvoid ", down_at + 10) if down_at >= 0 else -1
        if down_at < 0 or down_end < 0:
            problems.append("there is no mouseDown to check - the controls cannot be verified")
            down_at, down_end = 0, len(src)
        mouse = src[down_at:down_end]
        for name, (anchor_txt, *needs) in handlers.items():
            scope = src if anchor_txt == "keyPressed" else mouse
            at = scope.find(anchor_txt)
            if at < 0:
                problems.append(f"{name} has no handler in "
                                + ("keyPressed" if anchor_txt == "keyPressed" else "mouseDown")
                                + " - the control is decorative")
                continue
            body = scope[at:at + 900]
            for need in [n for n in needs if n]:
                if need not in body:
                    problems.append(f"{name}'s handler never reaches {need} - the "
                                    "control changes nothing a person can see")
        # A refusal must actually be able to refuse.  `showSealRefusal()` returning a
        # constant would leave the clamp's third branch unreachable while every string in
        # the file still claimed a refusal - which is exactly the shape of bug this gate
        # exists for (a sentence with nothing behind it).  Read the function's own body:
        # it must ask the rule, and the answer must not be a literal.
        refused_fn = src.find("bool AeqAudioProcessorEditor::showSealRefusal")
        if refused_fn < 0:
            problems.append("there is no showSealRefusal() - the clamp has no refusal to "
                            "reach, so a short take seals in silence")
        else:
            body = src[refused_fn:refused_fn + 1200]
            if "aeq::copy::sealRefused" not in body:
                problems.append("showSealRefusal() never asks the rule (sealRefused()): it "
                                "cannot be refusing anything")
            # A `return` that comes *before* the rule is asked is the decoration case; one
            # after it is the rule's own answer (`if (! sealRefused) return false;`), which
            # is correct.  So: a bare constant returned before the call.
            before = body[:body.find("aeq::copy::sealRefused")] if "aeq::copy::sealRefused" in body else body
            first_ret_check = re.search(r"^\s*return\s+(true|false)\s*;", before, re.M)
            if first_ret_check:
                problems.append("showSealRefusal() returns " + first_ret_check.group(1)
                                + " before it looks at the coverage: the refusal is decoration")
            notes.append("the clamp's refusal asks the rule and can say no")

        if "proc_.relearn()" not in src:
            problems.append("nothing calls relearn(): a reset cannot put the plugin back to "
                            "listening")
        if "proc_.reopenPass()" not in src:
            problems.append("nothing calls reopenPass(): a sealed take cannot be opened again")
        notes.append(f"{len(handlers)} controls answer to a handler that changes state")

    # ---- 5. the panel's type is big enough to read ------------------------------
    # 1.2.18: "الخطوط مش واضحة اللي على الأزرار صغيرة و مش باينة".  The smallest string on
    # the panel is the one that matters, and it was 11 px.  It was still 13 px when the
    # complaint was repeated ("لسة في مشاكل"), so the floor moved to 14: at the window's
    # 800 px height the 15 px micro step is 17 px on screen, and the floor is a number so
    # it cannot quietly drift back down.
    sizes = re.search(r"kMicro = ([0-9.]+)f, kCap = ([0-9.]+)f, kBody = ([0-9.]+)f, "
                      r"kValue = ([0-9.]+)f", editor.read_text(encoding="utf-8") if editor.exists() else "")
    if not sizes:
        problems.append("the editor does not declare its four type steps")
    else:
        micro, cap, body, value = [float(x) for x in sizes.groups()]
        if micro < 14.0:
            problems.append(f"the smallest label is {micro} px - under the 14 px floor")
        if not (micro < cap < body < value):
            problems.append(f"the type scale is not a scale: {micro}/{cap}/{body}/{value}")
        notes.append(f"type {micro:.0f}/{cap:.0f}/{body:.0f}/{value:.0f} px, smallest at "
                     f"the floor")

        # ... and the floor applies to the *whole* UI, not to one constant.  The graph's
        # axis numbers were 12 px and its empty-state line 12.5 px while kMicro said 13,
        # so the gate that watched kMicro passed a panel whose smallest text was 12.  Every
        # literal size passed to a drawing helper is read out of the sources now.
        too_small = []
        for f in sorted((p for p in (SRC / "ui").glob("*.h") if p.name != "ProblemList.h"),
                        ) + [editor]:
            if not f.exists():
                continue
            for m in re.finditer(r"(?:label|draw|drawParagraph|caption|trackedText|numeral)\s*"
                                 r"\([^;]{0,400}?Palette::\w+(?:\(\))?[^;]{0,80}?(\d{1,2}\.\d)f",
                                 f.read_text(encoding="utf-8")):
                v = float(m.group(1))
                if 5.0 <= v < 14.0:
                    too_small.append(f"{f.name}: {v:g} px")
        if too_small:
            problems.append("text under the 14 px floor: " + ", ".join(sorted(set(too_small))[:6]))
        else:
            notes.append("no literal size under 14 px in the UI sources")

    shot = SRC.parent / "Tests" / "ui_shot.cpp"
    if shot.exists():
        # JUCE_MODAL_LOOPS_PERMITTED: the shot runs the message loop while it analyses,
        # which is how it renders a settled panel instead of an empty one.
        # This translation unit opts into JUCE's permitted modal-loop test API. Temporarily
        # add that define for its MSVC/GCC syntax pass without changing compiler selection.
        shot_stubs = tdp / "shot_stubs"
        shot_stubs.mkdir(exist_ok=True)
        for name, body in STUB.items():
            (shot_stubs / name).write_text(body, encoding="utf-8")
        if OPTIONS.msvc:
            args = ["cl.exe", "/nologo", "/Zs", "/std:c++17", "/EHsc", "/permissive-", "/W4",
                    "/DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1", "/DJUCE_MODAL_LOOPS_PERMITTED=1",
                    "/DJUCE_WEB_BROWSER=0", "/DJUCE_USE_CURL=0"]
            for include in (JUCE / "modules", shot_stubs, SRC):
                args += ["/I", str(include)]
            args.append(str(shot))
            batch = tdp / "ui_shot_syntax.cmd"
            batch.write_text("@echo off\r\n"
                             f'call "{msvc_vcvars}" >nul\r\n'
                             "if errorlevel 1 exit /b %errorlevel%\r\n"
                             + subprocess.list2cmdline(args) + "\r\n"
                             "exit /b %errorlevel%\r\n", encoding="utf-8")
            r3 = subprocess.run(["cmd.exe", "/d", "/c", str(batch)], cwd=ROOT,
                                capture_output=True, text=True)
        else:
            cmd3 = [cxx, "--std=c++17", "-fsyntax-only", "-DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1",
                    "-DJUCE_MODAL_LOOPS_PERMITTED=1", "-DJUCE_WEB_BROWSER=0",
                    "-DJUCE_USE_CURL=0", f"-I{JUCE / 'modules'}",
                    f"-I{shot_stubs}", f"-I{SRC}", str(shot)]
            r3 = subprocess.run(cmd3, cwd=ROOT, capture_output=True, text=True)
        if r3.returncode != 0:
            problems.append(f"{SHOT} does not compile against JUCE {on_disk}:\n"
                            f"{(r3.stderr or r3.stdout).strip()[:900]}")
        else:
            notes.append(f"the screenshot test ({SHOT}) syntax-check clean")
    else:
        problems.append(f"{SHOT} is missing")

# ------------------------------------------------------------------ verdict
if problems:
    for p in problems:
        print("FAIL " + p)
    print(f"{len(problems)} problem(s)")
    sys.exit(1)
print("juce ok: " + "; ".join(notes))
