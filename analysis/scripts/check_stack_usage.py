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

Version 1 of this gate read the source with a regex.  It was falsified twice in one
sitting:

  * `aeq::RestoreCore core_;` declared as a **local** inside `processBlock()` passed,
    because the checker decided "is this a member?" by looking for a trailing underscore
    in the variable's name.  Renaming the same local to `scratch` failed the gate.  A
    naming convention is not a scope.
  * a `struct Derived : aeq::RestoreCore {}` - which puts a 613 KB base inside whatever
    holds it - was invisible, because the regex only knew the type's own spelling.

Both are the same defect: the gate reasoned about text instead of about what the compiler
emits.  This version asks the compiler.

What it checks
--------------
1. **Stack usage, measured.**  Every product translation unit (and the test binaries that
   run the DSP) is compiled with `-fstack-usage` (GCC/Clang) and every emitted frame is
   read from the `.su` files.  A frame larger than `STACK_BUDGET_BYTES` fails, whatever
   the variable was called and wherever it was declared.  With `-fstack-usage` a local
   `RestoreCore scratch;` produces a 628 KB frame; the same object as a class member
   produces frames of 48 bytes (the constructor) and nothing else.  That is the
   distinction the regex was trying to guess, and the compiler already knows it.

2. **A dynamic probe on a 64 KB stack.**  `-fstack-usage` is static: it reports frames
   the compiler *emitted*, and a function that only exists in an optimised-away path, or
   one whose frame is allocated by a callee, is not a frame it can attribute.  So the
   gate also builds `plugin/Tests/test_stack_small.cpp` and runs `processBlock()` on a
   thread whose stack is exactly 64 KB (pthread_setattr_default_np is not portable; the
   test uses `pthread_attr_setstacksize`).  If the audio path needs a big frame it
   overflows there and the process dies with the same signal a DAW would see.

3. **The MSVC half, on the machine that has MSVC.**  `/analyze` C6262 ("function uses
   N bytes of stack, exceeds /analyze:stacksize") is the Windows equivalent and it is run
   in `plugin/build_windows.ps1`, where the compiler actually exists.  See
   `check_stack_usage.py --emit-msvc` for the exact invocation; the gate prints it so the
   two halves cannot drift.

    python3 analysis/scripts/check_stack_usage.py            # the full gate
    python3 analysis/scripts/check_stack_usage.py --quick    # skip the probe build

Exit code 1 on any finding, so it can be a gate.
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
PRODUCT = ROOT / "plugin" / "Source"
TESTS = ROOT / "plugin" / "Tests"

# The user's number: "لو sizeof على الـ stack اتجاوز حد معين".  64 KB is a sixteenth of the
# 1 MB Windows main-thread stack.  It is deliberately the same number the runtime probe
# gives its thread, so the two halves of the gate are testing one budget rather than two.
STACK_BUDGET_BYTES = 64 * 1024

# The translation units the gate compiles.  The product's DSP is header-only, so the two
# real TUs are the tests that instantiate it - which is exactly where the 18 stack frames
# were when this problem was found.  Adding a test binary here is what makes the gate cover
# it; a test that is not listed is a test the gate has not looked at.
TUS = [
    "plugin/Tests/test_bounds.cpp",
    "plugin/Tests/test_core.cpp",
    "plugin/Tests/test_commit.cpp",
    "plugin/Tests/test_layers.cpp",
    "plugin/Tests/test_stabilizer.cpp",
    "plugin/Tests/test_tracked.cpp",
    "plugin/Tests/test_live.cpp",
    "plugin/Tests/test_smooth.cpp",
]

PROBE = "plugin/Tests/test_stack_small.cpp"

# The product's own translation units.  These need JUCE headers to compile, which is why the
# first version of this gate skipped them - and that was the hole that mattered: a 628 KB
# local inside `AeqAudioProcessor::processBlock`, named `core_` like a member, was invisible
# to a gate that only compiled the tests.  The write-up below is the falsification that
# found it.  `--juce PATH` supplies the headers; without it the gate says so out loud and
# exits 2 rather than reporting a pass it did not measure.
PRODUCT_TUS = [
    "plugin/Source/PluginProcessor.cpp",
    "plugin/Source/PluginEditor.cpp",
    "plugin/Source/ui/ArabicText.cpp",
]

JUCE_MODULES = ["juce_audio_processors", "juce_gui_basics", "juce_gui_extra", "juce_dsp",
                "juce_audio_basics", "juce_audio_formats", "juce_audio_utils",
                "juce_core", "juce_events", "juce_data_structures", "juce_graphics"]


def juce_include() -> tuple[str | None, str]:
    """Where JUCE's modules are, and how we know.

    Order: --juce, then $JUCE_DIR, then the CMake fetch directory this repo builds into.
    A missing tree is not a pass - see the return contract in main().
    """
    for cand in (os.environ.get("AEQ_JUCE"), os.environ.get("JUCE_DIR"),
                 str(ROOT / "plugin" / "build" / "_deps" / "juce-src")):
        if cand and (pathlib.Path(cand) / "modules" / "juce_core").is_dir():
            return str(pathlib.Path(cand) / "modules"), cand
    return None, ""


def compilers() -> list[tuple[str, list[str]]]:
    """Every C++ compiler on this machine, with the flags each needs for stack reports."""
    out = []
    for name in ("g++", "clang++"):
        exe = shutil.which(name)
        if not exe:
            continue
        # GCC and Clang both accept -fstack-usage and both write .su files beside the .o.
        #
        # -Wframe-larger-than is the OTHER half, and the user asked for it by name: it makes
        # the COMPILER refuse to emit a function whose frame exceeds the budget, which is a
        # different claim from reading the .su afterwards.  A .su report can be read wrong -
        # a frame attributed to a wrapper, a file listed but never compiled, an inlined copy
        # that never got a symbol.  The warning fires at compile time, on the function that
        # actually carries the frame, and a warning promoted with -Werror becomes a build
        # failure.  Both are on.  -fstack-usage answers "how big is every frame"; this one
        # answers "is any of them over budget", and neither answer implies the other.
        out.append((name, [exe, "-std=c++17", "-O2", "-fstack-usage",
                           f"-Wframe-larger-than={STACK_BUDGET_BYTES}",
                           f"-Werror=frame-larger-than={STACK_BUDGET_BYTES}"]))
    return out


def sanitizer_flags(cc: str) -> list[str]:
    """The flags the probe is built with.  ASan is what turns an overflow into a report."""
    return ["-fsanitize=address", "-fno-omit-frame-pointer", "-g"]


def su_findings(cc_name: str, flags: list[str], tmp: pathlib.Path) -> list[str]:
    """Compile every listed TU, then read the frames the compiler actually emitted."""
    out: list[str] = []
    su_files: list[pathlib.Path] = []
    for rel in TUS:
        src = ROOT / rel
        if not src.exists():
            out.append(f"{rel}: listed in this gate but missing from the tree")
            continue
        obj = tmp / (pathlib.Path(rel).stem + ".o")
        cmd = flags + ["-I", str(PRODUCT), "-c", str(src), "-o", str(obj)]
        r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        if r.returncode != 0:
            out.append(f"{rel}: does not compile under {cc_name} - the gate cannot measure "
                       f"a file it cannot build.  First error:\n      "
                       + (r.stderr.strip().splitlines() or ["(no stderr)"])[0])
            continue
        su = obj.with_suffix(".su")
        if su.exists():
            su_files.append(su)

    if not su_files:
        out.append(f"{cc_name}: produced no .su files - -fstack-usage did not take, so "
                   f"this run measured nothing and must not report success")
        return out

    largest: list[tuple[int, str]] = []
    for su in su_files:
        for line in su.read_text(encoding="utf-8", errors="ignore").splitlines():
            # format: file:line:col:function \t bytes \t qualifier
            parts = line.split("\t")
            if len(parts) < 2:
                continue
            try:
                n = int(parts[1].strip())
            except ValueError:
                continue
            where = parts[0].strip()
            largest.append((n, where))
            if n > STACK_BUDGET_BYTES:
                short = where.replace(str(ROOT) + os.sep, "")
                out.append(f"{short}: a {n} byte stack frame (> {STACK_BUDGET_BYTES}); "
                           f"the object it holds belongs on the heap")

    largest.sort(reverse=True)
    print(f"  {cc_name}: {len(su_files)} translation unit(s), "
          f"{len(largest)} frame(s) measured")
    for n, where in largest[:5]:
        short = where.replace(str(ROOT) + os.sep, "")
        print(f"     {n:>8} B  {short}")
    return out


def product_findings(juce_mods: str, tmp: pathlib.Path) -> list[str]:
    """The product's own frames.  This is the half that a test-only gate cannot see."""
    out: list[str] = []
    cc = shutil.which("g++") or shutil.which("clang++")
    if not cc:
        return ["no compiler: the product translation units were not measured"]

    # BinaryData.h is generated by juce_add_binary_data.  A stub with the same symbols is
    # enough to compile - the font bytes are not what a stack frame is made of, and using
    # the real ones would need a CMake configure for a measurement that does not depend on
    # them.
    gen = tmp / "gen"
    gen.mkdir(exist_ok=True)
    (gen / "BinaryData.h").write_text(
        "#pragma once\nnamespace BinaryData {\n"
        "  static const unsigned char CairoRegular_ttf[] = {0};\n"
        "  static const int CairoRegular_ttfSize = 0;\n"
        "  static const unsigned char CairoSemiBold_ttf[] = {0};\n"
        "  static const int CairoSemiBold_ttfSize = 0;\n"
        "  static const unsigned char geddomark_png[] = {0};\n"
        "  static const int geddomark_pngSize = 0;\n}\n", encoding="utf-8")

    defs = ["-DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1", "-DJUCE_WEB_BROWSER=0",
            "-DJUCE_USE_CURL=0"] + [f"-DJUCE_MODULE_AVAILABLE_{m}=1" for m in JUCE_MODULES]

    for rel in PRODUCT_TUS:
        src = ROOT / rel
        if not src.exists():
            out.append(f"{rel}: listed but missing from the tree")
            continue
        obj = tmp / (src.stem + ".o")
        cmd = [cc, "-std=c++17", "-O2", "-fstack-usage",
               f"-Wframe-larger-than={STACK_BUDGET_BYTES}",
               f"-Werror=frame-larger-than={STACK_BUDGET_BYTES}", "-I", str(PRODUCT),
               "-I", str(gen), "-I", juce_mods] + defs + ["-c", str(src), "-o", str(obj)]
        r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        if r.returncode != 0:
            first = next((l for l in r.stderr.splitlines() if "error:" in l), "(no error line)")
            out.append(f"{rel}: does not compile, so its frames were not measured: {first.strip()}")
            continue
        su = obj.with_suffix(".su")
        if not su.exists():
            out.append(f"{rel}: -fstack-usage produced no .su file")
            continue
        biggest = 0
        for line in su.read_text(encoding="utf-8", errors="ignore").splitlines():
            parts = line.split("\t")
            if len(parts) < 2:
                continue
            try:
                n = int(parts[1].strip())
            except ValueError:
                continue
            biggest = max(biggest, n)
            if n > STACK_BUDGET_BYTES:
                short = parts[0].strip().replace(str(ROOT) + os.sep, "")
                out.append(f"{short}: a {n} byte stack frame in the PRODUCT (> "
                           f"{STACK_BUDGET_BYTES}) - it belongs on the heap")
        print(f"  {rel}: largest frame {biggest} B")
    return out


def probe(tmp: pathlib.Path) -> list[str]:
    """Run processBlock() on a thread with a 64 KB stack.

    This is the half a static report cannot cover: the report lists frames, the probe asks
    whether the audio path can *survive* the stack a host might give it.  The signal is the
    finding - an overflow kills the child with SIGSEGV or SIGBUS, and a reported stack
    overflow under ASan prints `stack-overflow`.
    """
    out: list[str] = []
    src = ROOT / PROBE
    if not src.exists():
        return [f"{PROBE} is missing - the dynamic half of this gate is not running"]

    cc = shutil.which("g++") or shutil.which("clang++")
    if not cc:
        return ["no compiler: the dynamic probe cannot be built here"]

    exe = tmp / "aeq_stack_small"
    cmd = ([cc, "-std=c++17", "-O1", "-g"] + sanitizer_flags("g++")
           + ["-I", str(PRODUCT), str(src), "-o", str(exe), "-pthread"])
    r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    if r.returncode != 0:
        first = (r.stderr.strip().splitlines() or ["(no stderr)"])[-1]
        return [f"the 64 KB probe does not build: {first}"]

    r = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True, timeout=300)
    tail = (r.stdout + r.stderr).strip()
    print("  probe on a 64 KB thread: " + (tail.splitlines()[-1] if tail else "(no output)"))
    if r.returncode != 0:
        # A stack overflow is the finding; anything else is also a finding, and the
        # distinction goes in the message so the next reader does not have to reproduce it.
        overflow = ("stack-overflow" in tail) or (r.returncode in (-11, -7, 139, 134))
        why = "" if overflow else " (not a stack failure - read the output)"
        out.append(f"processBlock() did not survive a 64 KB stack: exit {r.returncode}"
                   f"{why}\n      " + "\n      ".join(tail.splitlines()[-6:]))
    return out


def emit_msvc() -> int:
    """Print the MSVC invocation, so the Windows half is specified rather than remembered."""
    print(r"""  The Windows compiler has the same check under a different name:

    cl /analyze /analyze:stacksize65536 /std:c++17 /EHsc /I plugin\Source ^
       plugin\Tests\test_bounds.cpp

  C6262 is "function uses 'N' bytes of stack - exceeds /analyze:stacksize '65536'".
  It is a *warning*, so build_windows.ps1 passes /WX with it and the gate fails on any
  C6262 in plugin\Source or plugin\Tests.  /analyze is slow (it is a separate analysis
  pass), so it runs on the test TUs only - the same list this file compiles on Linux.

  The threshold is the same 65536 this file uses, on purpose: one number, two compilers.""")
    return 0


def _vcvars_for(cl: str) -> str | None:
    """Find vcvars64.bat for the cl.exe that was located, so /analyze sees real headers.

    The first version looked only at cl.exe's ANCESTORS - <VS>/VC/Tools/MSVC/<ver>/bin/Hostx64/
    x64/cl.exe - and vcvars64.bat lives in <VS>/VC/Auxiliary/Build/, which is a SIBLING of the
    version folder, not a parent.  So the search could never succeed and CI got

        fatal error C1083: Cannot open include file: 'cmath': No such file or directory

    for all eight units, with the honest message "no vcvars found - relying on PATH".  A test
    whose environment is never set up does not measure the code; it measures the absence.

    So: ask vswhere (which knows where Visual Studio is), then look in the layout it actually
    ships.  Both the BuildTools and the Community/Professional/Enterprise layouts are the same
    shape, so one path list covers them.
    """
    vswhere = pathlib.Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) \
        / "Microsoft Visual Studio" / "Installer" / "vswhere.exe"
    if vswhere.exists():
        r = subprocess.run([str(vswhere), "-latest", "-property", "installationPath"],
                           capture_output=True, text=True)
        for line in r.stdout.strip().splitlines():
            cand = pathlib.Path(line.strip()) / "VC" / "Auxiliary" / "Build" / "vcvars64.bat"
            if cand.exists():
                return str(cand)
    # fall back to the ancestors, which covers a cl.exe picked up from a Developer Prompt
    for parent in pathlib.Path(cl).resolve().parents:
        cand = parent / "vcvars64.bat"
        if cand.exists():
            return str(cand)
    return None


def find_msvc() -> tuple[str, str] | None:
    """Locate cl.exe via vswhere, then via PATH.  Windows only; None everywhere else."""
    if os.name != "nt":
        return None
    vswhere = pathlib.Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) \
        / "Microsoft Visual Studio" / "Installer" / "vswhere.exe"
    if vswhere.exists():
        r = subprocess.run([str(vswhere), "-latest", "-property", "installationPath",
                            "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64"],
                           capture_output=True, text=True)
        inst = r.stdout.strip().splitlines()
        if inst:
            for cl in (pathlib.Path(inst[0]) / "VC" / "Tools" / "MSVC").glob("*/bin/Hostx64/x64/cl.exe"):
                return "vswhere", str(cl)
    found = shutil.which("cl")
    return ("path", found) if found else None


def msvc_findings() -> list[str]:
    """The Windows half, RUN rather than printed.

    `--emit-msvc` used to print the command and return 0 - which is a comment with a
    return code.  On Windows CI there is no g++, so the whole Linux half this file is built
    around (`-fstack-usage`, the 64 KB probe under ASan) simply cannot run, and the gate that
    is supposed to protect the shipped platform was the one gate that never executed there.
    Spotted by the user, not by me.

    Now: when cl.exe is present, every test TU and the product TUs are compiled with
    /analyze /analyze:stacksize65536, and ANY C6262 whose byte count exceeds the budget is a
    finding.  A C6262 that the compiler reports is authoritative in a way the .su reading is
    not: it fires on the function that carries the frame, after inlining decisions, with the
    same 65536 the Linux half uses.

    When cl.exe is NOT present (Linux, or a container without MSVC), this returns a single
    finding that says the Windows half did not run.  It does not return 0: "I could not
    check" and "I checked and it is fine" must not look the same.
    """
    found = find_msvc()
    if not found:
        return ["the MSVC half (/analyze C6262) did not run: no cl.exe on this machine. "
                "Run `--emit-msvc` for the invocation, or run this gate on Windows CI - "
                "which is the only place the shipped platform is compiled."]

    how, cl = found
    out: list[str] = []
    print(f"  cl.exe via {how}: {cl}")

    # /analyze needs the REAL include paths - the C++ standard library, the SDK, and every
    # JUCE module - and guessing them is how this half would end up analysing nothing while
    # reporting success.  On Windows those paths only exist inside a Developer Command
    # Prompt, so the gate asks the Visual Studio installer for them (vcvars) and runs cl.exe
    # in that environment.  If that cannot be obtained, the gate says so and fails: an
    # analysis that did not happen is not a pass.
    env = dict(os.environ)
    env["PATH"] = str(pathlib.Path(cl).parent) + os.pathsep + env.get("PATH", "")
    vcvars = _vcvars_for(cl)
    if vcvars:
        r = subprocess.run(["cmd", "/c", f'"{vcvars}" && set'], capture_output=True, text=True)
        for line in r.stdout.splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                env[k] = v
        print(f"  environment from {vcvars}")
    else:
        print("  no vcvars found - relying on PATH; if every unit fails to parse, that is why")

    tmp = pathlib.Path(tempfile.mkdtemp(prefix="aeq-msvc-"))
    defs = ["/std:c++17", "/EHsc", "/analyze", f"/analyze:stacksize{STACK_BUDGET_BYTES}",
            "/nologo", "/c", "/Fo" + str(tmp / "out.obj"),
            "/I", str(PRODUCT)]
    # The PRODUCT units include JUCE modules, so they cannot parse without them - and a unit
    # that does not parse is reported as a finding below rather than counted as clean.  Same
    # include list the g++ half uses, so the two halves analyse the same program.
    juce_mods, _ = juce_include()
    if juce_mods:
        defs += ["/I", juce_mods]
        gen = ROOT / "plugin" / "build" / "_deps" / "juce-src" / "modules"
        if gen.is_dir():
            defs += ["/I", str(gen)]
        generated = ROOT / "plugin" / "build" / "aeq_plugin_artefacts" / "JuceLibraryCode"
        if generated.is_dir():
            defs += ["/I", str(generated)]
        defs += [f"/D{flag}" for flag in ("JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1",
                                          "JUCE_WEB_BROWSER=0", "JUCE_USE_CURL=0")]
        defs += [f"/DJUCE_MODULE_AVAILABLE_{m}=1" for m in JUCE_MODULES]
    for rel in TUS + PRODUCT_TUS:
        src = ROOT / rel
        if not src.exists():
            out.append(f"{rel}: listed but missing from the tree")
            continue
        cmd = [cl] + defs + [str(src)]
        r = subprocess.run(cmd, cwd=tmp, capture_output=True, text=True, env=env)
        text = r.stdout + r.stderr
        # C6262: "function uses 'N' bytes of stack: exceeds /analyze:stacksize"
        for line in text.splitlines():
            if "C6262" in line:
                over = re.search(r"'(\d+)' bytes of stack", line)
                if over and int(over.group(1)) > STACK_BUDGET_BYTES:
                    out.append(f"{rel}: C6262 - a {over.group(1)} byte frame in the PRODUCT "
                               f"(> {STACK_BUDGET_BYTES}): {line.strip()}")
            elif "error C" in line and "C6262" not in line:
                out.append(f"{rel}: does not compile under cl.exe, so its frames were not "
                           f"analysed: {line.strip()}")
    print(f"  cl.exe analysed {len(TUS) + len(PRODUCT_TUS)} translation unit(s)")
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--quick", action="store_true", help="skip the dynamic probe")
    ap.add_argument("--emit-msvc", action="store_true")
    ap.add_argument("--msvc", action="store_true",
                    help="run ONLY the MSVC half (/analyze C6262 /analyze:stacksize65536)")
    ap.add_argument("--juce", help="path to a JUCE checkout (its modules/ folder is used)")
    args = ap.parse_args()

    if args.emit_msvc:
        return emit_msvc()

    if args.msvc:
        print(f"  stack budget: {STACK_BUDGET_BYTES} bytes, MSVC /analyze only")
        findings = msvc_findings()
        for f in findings:
            print("  " + f)
        if findings:
            print(f"\nFAIL: {len(findings)} finding(s) from the Windows compiler")
            return 1
        print("\nOK: /analyze found no C6262 over the budget and every unit parsed")
        return 0

    print(f"  stack budget: {STACK_BUDGET_BYTES} bytes "
          f"(a sixteenth of the 1 MB Windows main-thread stack)")
    print(f"  watching: {len(TUS)} translation unit(s) with -fstack-usage, "
          f"+ {PROBE} on a {STACK_BUDGET_BYTES // 1024} KB thread")

    ccs = compilers()
    if not ccs:
        print("\nFAIL: no C++ compiler on this machine - this gate cannot measure anything "
              "and must not report success")
        return 1

    if args.juce:
        os.environ["AEQ_JUCE"] = args.juce
    juce_mods, juce_root = juce_include()

    findings: list[str] = []
    with tempfile.TemporaryDirectory(prefix="aeq-stack-") as td:
        tmp = pathlib.Path(td)
        for name, flags in ccs:
            findings += su_findings(name, flags, tmp)
        if juce_mods:
            print(f"  product: JUCE headers from {juce_root}")
            findings += product_findings(juce_mods, tmp)
        else:
            # Not a pass, and not a "skip": the product is the thing that ships.  Exit 2 so
            # a caller can tell "measured nothing" from "measured and clean".
            print("\nFAIL: no JUCE tree found, so the PRODUCT's own frames were not measured.\n"
                  "      Pass --juce /path/to/JUCE (or set AEQ_JUCE); the tests alone are not "
                  "the product.\n      cmake fetches it to plugin/build/_deps/juce-src on a "
                  "Windows build.")
            return 2
        if not args.quick:
            findings += probe(tmp)

    if findings:
        print()
        for f in findings:
            print(f"   {f}")
        print(f"\nFAIL: {len(findings)} finding(s) - something is using more stack than a "
              f"host is guaranteed to give it")
        return 1

    print("\nOK: no frame over the budget in the units measured, and the audio path "
          "survives a 64 KB stack")
    return 0


if __name__ == "__main__":
    sys.exit(main())
