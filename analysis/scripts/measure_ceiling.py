#!/usr/bin/env python3
"""measure_ceiling.py - how hard does the committed curve actually cut, on a folder of takes?

Why this exists
---------------
The cut ceiling the user asked for (-6 dB at any frequency, -4 dB in 150-500 Hz) is a
*product* limit, and a product limit has to be chosen from what the product does on real
singing - not from what one take did, and not from a guess.

The first attempt at this measured the ceiling on 15 reference mixes, which was the wrong
instrument for the question: those are finished records, not raw vocal takes, and the
plugin is a vocal restorer.  This script measures what was actually asked for: run Restore
on raw vocal takes, and record the largest composed cut, the largest composed boost, and
how many takes cross each proposed line.

What it measures
----------------
For every file: `aeq_cli process` (which is the product's own core, not a model of it),
then the *composed* curve - every band summed per frequency - sampled on a fine grid:

  max cut     the most negative dB anywhere in the curve
  max cut     the same, restricted to 150-500 Hz (the body region the user called out)
  max boost   the most positive dB anywhere in the curve

and then it counts, over the folder:

  takes crossing -6 dB anywhere
  takes crossing -4 dB inside 150-500 Hz
  takes crossing +3 dB anywhere

It reports the *distribution* as well as the counts, because "3 of 10 takes cross" and
"3 of 10 takes cross, and the third one crosses by 14 dB" are different facts about the
product and the second one is the one that decides the number.

    .venv/bin/python analysis/scripts/measure_ceiling.py --audio /path/to/takes
    .venv/bin/python analysis/scripts/measure_ceiling.py --audio takes --cut 6 --body 4 --boost 3

Windows
-------
    python analysis\\scripts\\measure_ceiling.py --audio C:\\takes

Honest limits, stated here rather than discovered later
-------------------------------------------------------
  * The curve is what the *plugin decided*, measured from the bands it committed.  It is
    not a re-measurement of the rendered audio, so a band that the audio path would clip
    or a stabilizer move is not in this number.  That is deliberate: the ceiling is a
    limit on the curve, and the curve is what the ceiling clamps.
  * It needs `build/aeq_cli`, i.e. a built tree.  A fresh checkout has to build first
    (`sh scripts/build_linux_tests.sh`, or the CMake build on Windows).
  * One take per file.  A folder of stems gives one row per stem, which is what we want
    for "how many takes" - a stem is a take.
"""
from __future__ import annotations

import argparse
import json
import math
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
CLI = ROOT / "build" / "aeq_cli"
AUDIO_SUFFIXES = {".wav", ".aiff", ".aif", ".flac"}

# The grid.  1/48 octave from 30 Hz to 18 kHz: fine enough that a Q1.5 notch's tip is
# sampled (its half-width is about 1/1.5 octave, i.e. 32 grid points), coarse enough that a
# whole folder is seconds of CPU.
HZ_LO, HZ_HI, PER_OCT = 30.0, 18000.0, 48
BODY_LO, BODY_HI = 150.0, 500.0


def band_db(b, hz, fs=48000.0):
    """The band's response, computed the way plugin/Source/dsp/Biquad.h computes it.

    This used to be an RBJ formula written from memory, and it was wrong in a way that
    flattered nobody: a -2.5 dB band came back as -0.02 dB, the same value at every
    frequency, so the whole measurement was noise pretending to be a curve.  Measured
    against the C++ implementation before trusting it (see the `--selftest` below): the
    coefficients here are copied from `Biquad::peaking` / `lowShelf` / `highShelf`, not
    re-derived, and the magnitude is |H(e^jw)| evaluated directly.

    Type codes match aeq::BandType: 0 = Peak, 1 = LowShelf, 2 = HighShelf.
    """
    f0, q, g = b["f0"], max(b.get("q", 1.0), 0.05), b["gainDb"]
    if f0 <= 0 or abs(g) < 1e-12:
        return 0.0
    f0 = min(max(f0, 10.0), fs * 0.49)
    A = 10.0 ** (g / 40.0)
    w0 = 2.0 * math.pi * f0 / fs
    cw0, sw0 = math.cos(w0), math.sin(w0)
    kind = int(b.get("type", 0))

    if kind == 0:                                    # Biquad::peaking
        alpha = sw0 / (2.0 * q)
        a0 = 1.0 + alpha / A
        b0 = (1.0 + alpha * A) / a0
        b1 = (-2.0 * cw0) / a0
        b2 = (1.0 - alpha * A) / a0
        a1 = (-2.0 * cw0) / a0
        a2 = (1.0 - alpha / A) / a0
    elif kind == 1:                                  # Biquad::lowShelf
        alpha = sw0 / 2.0 * math.sqrt((A + 1.0 / A) * (1.0 / q - 1.0) + 2.0)
        sq = 2.0 * math.sqrt(A) * alpha
        a0 = (A + 1.0) + (A - 1.0) * cw0 + sq
        b0 = A * ((A + 1.0) - (A - 1.0) * cw0 + sq) / a0
        b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cw0) / a0
        b2 = A * ((A + 1.0) - (A - 1.0) * cw0 - sq) / a0
        a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cw0) / a0
        a2 = ((A + 1.0) + (A - 1.0) * cw0 - sq) / a0
    else:                                            # Biquad::highShelf
        alpha = sw0 / 2.0 * math.sqrt((A + 1.0 / A) * (1.0 / q - 1.0) + 2.0)
        sq = 2.0 * math.sqrt(A) * alpha
        a0 = (A + 1.0) - (A - 1.0) * cw0 + sq
        b0 = A * ((A + 1.0) + (A - 1.0) * cw0 + sq) / a0
        b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cw0) / a0
        b2 = A * ((A + 1.0) + (A - 1.0) * cw0 - sq) / a0
        a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cw0) / a0
        a2 = ((A + 1.0) - (A - 1.0) * cw0 - sq) / a0

    w = 2.0 * math.pi * min(hz, fs * 0.4999) / fs
    cw, sw = math.cos(w), math.sin(w)
    c2w, s2w = math.cos(2 * w), math.sin(2 * w)
    num_re = b0 + b1 * cw + b2 * c2w
    num_im = -(b1 * sw + b2 * s2w)
    den_re = 1.0 + a1 * cw + a2 * c2w
    den_im = -(a1 * sw + a2 * s2w)
    num = math.hypot(num_re, num_im)
    den = math.hypot(den_re, den_im)
    if den <= 0:
        return 0.0
    return 20.0 * math.log10(max(num / den, 1e-12))


def curve_extremes(bands):
    """max cut, max cut in the body region, max boost - over the composed curve."""
    out = {"cut": 0.0, "cutHz": 0.0, "body": 0.0, "bodyHz": 0.0, "boost": 0.0, "boostHz": 0.0}
    n = int(round(math.log2(HZ_HI / HZ_LO) * PER_OCT))
    for i in range(n + 1):
        hz = HZ_LO * (2.0 ** (i / PER_OCT))
        total = sum(band_db(b, hz) for b in bands)
        if total < out["cut"]:
            out["cut"], out["cutHz"] = total, hz
        if total > out["boost"]:
            out["boost"], out["boostHz"] = total, hz
        if BODY_LO <= hz <= BODY_HI and total < out["body"]:
            out["body"], out["bodyHz"] = total, hz
    return out


def bands_of(cli_output: str):
    """The bands the CLI printed, as JSON.

    `aeq_cli process` prints what it committed; this reads that, so the measurement is of
    the product's decision and not of a re-solve written in Python.
    """
    for line in cli_output.splitlines():
        line = line.strip()
        if line.startswith("{"):
            try:
                doc = json.loads(line)
            except json.JSONDecodeError:
                continue
            if "bands" in doc:
                return doc["bands"]
    return None


def measure_one(path: pathlib.Path, tmp: pathlib.Path):
    out = tmp / (path.stem + ".out.wav")
    proc = subprocess.run([str(CLI), "process", str(path), str(out), "--mode", "restore"],
                          capture_output=True, text=True)
    if proc.returncode != 0:
        return None, (proc.stderr or proc.stdout or "no output").strip().splitlines()[-1:]
    bands = bands_of(proc.stdout)
    if bands is None:
        return None, ["no band list in the CLI output"]
    return curve_extremes(bands), []



# The C++ implementation, compiled once, is the only judge of the Python one.  This is not
# ceremony: the first version of `band_db` was an RBJ formula written from memory, and it
# returned -0.02 dB for a -2.5 dB band *at every frequency*, so a whole folder measured
# "0.00 dB of cut" while looking like a measurement.  A ruler that agrees with the ruler
# the product uses is the minimum, and it is cheap to check.
SELFTEST_SRC = r"""
#include "dsp/Biquad.h"
#include <cstdio>
int main() {
    aeq::BandSpec cases[] = {
        {aeq::BandType::Peak,      229.0, 1.2, -2.5},
        {aeq::BandType::Peak,     1208.0, 1.5, -6.0},
        {aeq::BandType::Peak,     3537.0, 0.62, 3.0},
        {aeq::BandType::LowShelf,  300.0, 0.7, -4.0},
        {aeq::BandType::HighShelf, 9000.0, 0.7, 3.0},
    };
    const double grid[] = {40.0, 120.0, 229.0, 500.0, 1208.0, 3537.0, 9000.0, 15000.0};
    for (const auto& b : cases)
        for (double hz : grid)
            std::printf("%d %.4f %.4f %.4f %.4f %.9f\n", int(b.type), b.f0, b.q, b.gainDb, hz,
                        aeq::bandMagDb(b, hz, 48000.0));
    return 0;
}
"""


def selftest() -> int:
    """Compile the product's own `bandMagDb` and compare, point by point."""
    import shutil
    import tempfile
    cxx = shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        print("  no C++ compiler on PATH - cannot verify the ruler, so not measuring")
        return 1
    with tempfile.TemporaryDirectory() as td:
        src = pathlib.Path(td) / "st.cpp"
        exe = pathlib.Path(td) / "st"
        src.write_text(SELFTEST_SRC, encoding="utf-8")
        build = subprocess.run([cxx, "-std=c++17", "-O2", f"-I{ROOT / 'plugin' / 'Source'}",
                                str(src), "-o", str(exe)], capture_output=True, text=True)
        if build.returncode != 0:
            print("  could not build the reference:", build.stderr.strip().splitlines()[-1:])
            return 1
        out = subprocess.run([str(exe)], capture_output=True, text=True).stdout

    worst, n = 0.0, 0
    for line in out.splitlines():
        kind, f0, q, g, hz, want = line.split()
        got = band_db({"type": int(kind), "f0": float(f0), "q": float(q), "gainDb": float(g)},
                      float(hz))
        worst = max(worst, abs(got - float(want)))
        n += 1
    print(f"  {n} point(s) compared against plugin/Source/dsp/Biquad.h; worst error {worst:.2e} dB")
    if worst > 1e-6:
        print("  RULER MISMATCH - the measurement would not be of the product's curve")
        return 1
    print("  RULER OK")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description="largest composed cut/boost on a folder of takes")
    ap.add_argument("--audio", required=True, help="folder of raw vocal takes")
    ap.add_argument("--cut", type=float, default=6.0, help="proposed cut ceiling, dB (default 6)")
    ap.add_argument("--body", type=float, default=4.0, help="proposed body ceiling, dB (default 4)")
    ap.add_argument("--boost", type=float, default=3.0, help="proposed boost ceiling, dB (default 3)")
    ap.add_argument("--json", default="", help="also write the per-take table here")
    ap.add_argument("--selftest", action="store_true",
                    help="check the band arithmetic against the C++ before measuring anything")
    args = ap.parse_args()

    if args.selftest:
        return selftest()

    if not CLI.exists():
        print(f"  no {CLI.relative_to(ROOT)} - build first:")
        print("    sh scripts/build_linux_tests.sh        # Linux / CI")
        print("    cmake --build build --target aeq_cli   # Windows, after configuring")
        return 1

    folder = pathlib.Path(args.audio).expanduser()
    if not folder.is_dir():
        print(f"  not a folder: {folder}")
        return 1
    takes = sorted(p for p in folder.rglob("*") if p.suffix.lower() in AUDIO_SUFFIXES)
    if not takes:
        print(f"  no audio ({', '.join(sorted(AUDIO_SUFFIXES))}) under {folder}")
        return 1

    rows, failed = [], []
    with tempfile.TemporaryDirectory() as td:
        tmp = pathlib.Path(td)
        for p in takes:
            m, err = measure_one(p, tmp)
            if m is None:
                failed.append((p.name, err))
                continue
            rows.append({"take": p.name, **m})
            print(f"  {p.name[:44]:44s} cut {m['cut']:6.2f} dB @ {m['cutHz']:6.0f} Hz"
                  f"   body {m['body']:6.2f} dB   boost {m['boost']:+6.2f} dB")

    if not rows:
        print("  every take failed - the table would be empty and the numbers meaningless")
        for name, err in failed[:5]:
            print(f"    {name}: {err}")
        return 1

    def over(key, limit, sign):
        return [r for r in rows if (r[key] < -limit if sign < 0 else r[key] > limit)]

    cut_over, body_over, boost_over = over("cut", args.cut, -1), over("body", args.body, -1), over("boost", args.boost, +1)
    worst_cut = min(rows, key=lambda r: r["cut"])
    worst_body = min(rows, key=lambda r: r["body"])
    worst_boost = max(rows, key=lambda r: r["boost"])

    n = len(rows)
    print()
    print(f"  {n} take(s) measured" + (f", {len(failed)} could not be read" if failed else ""))
    print(f"  worst cut anywhere          {worst_cut['cut']:6.2f} dB @ {worst_cut['cutHz']:.0f} Hz"
          f"   ({worst_cut['take']})")
    print(f"  worst cut in 150-500 Hz     {worst_body['body']:6.2f} dB @ {worst_body['bodyHz']:.0f} Hz"
          f"   ({worst_body['take']})")
    print(f"  worst boost anywhere        {worst_boost['boost']:+6.2f} dB @ {worst_boost['boostHz']:.0f} Hz"
          f"   ({worst_boost['take']})")
    print()
    for label, got, limit, sign in (
        (f"crossing -{args.cut:g} dB anywhere   ", cut_over, args.cut, -1),
        (f"crossing -{args.body:g} dB in 150-500", body_over, args.body, -1),
        (f"crossing +{args.boost:g} dB anywhere ", boost_over, args.boost, +1),
    ):
        if not got:
            print(f"  {label}: 0 of {n}  - the proposed line does nothing on this folder")
            continue
        print(f"  {label}: {len(got)} of {n}")
        for r in sorted(got, key=lambda r: r["cut"] if sign < 0 else -r["boost"])[:5]:
            key = "body" if "150-500" in label else ("boost" if sign > 0 else "cut")
            print(f"      {r['take'][:40]:40s} {r[key]:+6.2f} dB")

    if args.json:
        pathlib.Path(args.json).write_text(json.dumps(
            {"takes": rows, "failed": [f[0] for f in failed],
             "proposed": {"cut": args.cut, "body": args.body, "boost": args.boost}},
            ensure_ascii=False, indent=1), encoding="utf-8")
        print(f"\n  per-take table: {args.json}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
