// test_reference.cpp - the studio reference is checkable without its audio, on the grid it lives on.
//
// An outside review of 1.2.80 reported G74 as unverifiable from a checkout: the gate is
// `analysis/scripts/emit_amir_target.py --check`, which regenerates `StudioReference.h` from
// `analysis/out/amir15/amir_measured.json` - and that folder is not in the repository
// because it is derived from copy-protected stems.  So the one number the whole product
// aims at ("it aims at *him*") landed in the category "trust me".
//
// That is a real gap, and it is fixable without shipping anybody's audio.  The curve is
// 27... no: 104 points on the analyser's own 1/12-octave grid, and any *self-consistent*
// property of it can be checked from the header alone:
//
//   1. THE GRID IS THE ANALYSER'S GRID.  Same 104 centres, 40 Hz to 15.34 kHz, ratio
//      2^(1/12) between neighbours.  If those diverge, `sameInstrument` is a lie and the
//      solver compares two rulers (the exact mistake G72 fixed at the profile boundary).
//   2. THE SHAPE IS A VOCAL.  Normalised at 1 kHz, the curve has a low end at least
//      20 dB down, it rises into the 200-400 Hz body, falls through the presence region
//      and is monotone-ish above 6 kHz.  Not a guess: it is the shape of the 15 mixes,
//      and it is what `Test: the target is not the corpus average` needs in order to be
//      about a person rather than about a table.
//   3. THE SPREAD IS A DEAD ZONE, NOT A CURVE.  `sd()` is positive everywhere, and its
//      median is between 0.2 and 8 dB - a spread that is 0 (no dead zone) or 40 dB
//      (everything is noise) would mean the dead zone is meaningless.
//   4. THE INTERPOLATION IS THE ONE THE HEADER DOCUMENTS.  `at()` is linear in log2(f)
//      and flat outside the measured range, and `shapeAt()` is `at()` in the 1 kHz frame.
//   5. THE ONE THING THAT CANNOT BE CHECKED HERE IS CHECKED SOMEWHERE.  The provenance
//      line (`Generated from analysis/out/amir15/...`) must name the file the emitter
//      reads, so a header generated from a *different* source cannot pass unnoticed.
//
// None of this proves the numbers match the stems - only re-running the emitter on the
// stems does that, and this file says so instead of pretending.  What it proves is that
// the table in the shipped binary is internally the table the engine assumes.
//
//   g++ -std=c++17 -O2 -Iplugin/Source plugin/Tests/test_reference.cpp -o build/aeq_reference
//   build/aeq_reference

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../Source/dsp/Analyzer.h"      // BandGrid: the grid the plugin actually uses
#include "../Source/model/StudioReference.h"
#include "../Source/Platform.h"

static int gPass = 0, gFail = 0;
static void checkTrue (bool ok, const char* what) {
    std::printf ("  %s   %s\n", ok ? "ok  " : "FAIL", what);
    if (ok) ++gPass; else ++gFail;
}
static void checkTrueF (bool ok, const char* fmt, double v) {
    std::printf ("  %s   ", ok ? "ok  " : "FAIL");
    std::printf (fmt, v);
    std::printf ("\n");
    if (ok) ++gPass; else ++gFail;
}
static void checkF (bool ok, const char* fmt, double v) {
    std::printf ("  %s   ", ok ? "ok  " : "FAIL");
    std::printf (fmt, v);
    std::printf ("\n");
    if (ok) ++gPass; else ++gFail;
}

int main() {
    std::printf ("\n===== the studio reference, on the grid it is compared on =====\n\n");
    using aeq::StudioReference;
    const auto& hz = StudioReference::hz();
    const auto& db = StudioReference::db();
    const auto sd = StudioReference::sd();   // a copy: std::array is read-only above
    const int n = int (hz.size());

    // ------------------------------------------------------------ 1. the grid
    const auto grid = aeq::BandGrid::make (40.0, 16000.0, 12).f;
    checkTrue (n == int (grid.size()),
               "the table has one point per band on the analyser's 1/12-octave grid");
    bool same = (n == int (grid.size()));
    double worstF = 0.0;
    for (int i = 0; i < n && same; ++i) worstF = std::max (worstF, std::abs (hz[size_t (i)] - grid[size_t (i)]));
    checkF (same && worstF < 0.02, "and every centre is the analyser's own (worst %.3f Hz)", worstF);
    double worstRatio = 0.0;
    for (int i = 1; i < n; ++i)
        worstRatio = std::max (worstRatio,
                               std::abs (std::log2 (hz[size_t (i)] / hz[size_t (i - 1)]) - 1.0 / 12.0));
    checkF (worstRatio < 1e-3,
            "the spacing is 1/12 octave to within %.2e octave (four significant figures, which "
            "is how the header stores them)", worstRatio);

    // ----------------------------------------------------------- 2. the shape
    const double ref = StudioReference::at (1000.0);
    std::vector<double> rel (size_t (n), 0.0);
    for (int i = 0; i < n; ++i) rel[size_t (i)] = db[size_t (i)] - ref;
    const auto at = [&] (double f) { return StudioReference::shapeAt (f); };
    checkF (at (40.0) < -20.0, "the low end is a roll-off, not a shelf (40 Hz %.1f dB re 1 kHz)", at (40.0));
    checkTrue (at (250.0) > at (40.0) + 8.0, "and it rises into the body of a voice");
    checkTrue (at (3000.0) < at (250.0), "the presence region sits under the body");
    checkF (at (15000.0) < -15.0, "the top falls away (15 kHz %.1f dB re 1 kHz)", at (15000.0));
    // the two numbers a reader of the README can check on his own material
    std::printf ("       40 Hz %.1f, 250 Hz %+.1f, 1 kHz %+.1f, 3 kHz %+.1f, 15 kHz %.1f dB\n",
                 at (40.0), at (250.0), at (1000.0), at (3000.0), at (15000.0));
    checkF (std::abs (at (1000.0)) < 1e-9, "shapeAt() is expressed in the 1 kHz frame (%.2e)", at (1000.0));

    // ---------------------------------------------------------- 3. the spread
    double minSd = 1e9, maxSd = -1e9;
    std::vector<double> s2 (sd.begin(), sd.end());
    for (double v : s2) { minSd = std::min (minSd, v); maxSd = std::max (maxSd, v); }
    std::sort (s2.begin(), s2.end());
    const double medianSd = s2[s2.size() / 2];
    checkTrue (minSd > 0.0, "the spread is positive everywhere, so the dead zone is never zero");
    checkTrueF (medianSd > 0.2 && medianSd < 8.0,
                "and its median is a usable dead zone (%.2f dB)", medianSd);
    checkTrue (maxSd < 30.0, "and it is a spread, not a second curve");

    // ----------------------------------------------------- 4. the interpolation
    {
        const double f0 = hz[10], f1 = hz[11];
        const double mid = std::sqrt (f0 * f1);
        const double expect = 0.5 * (db[10] + db[11]);
        checkF (std::abs (StudioReference::at (mid) - expect) < 1e-4,
                "between two points the curve is linear in log2(f) (%.4f dB off)", StudioReference::at (mid) - expect);
        checkF (std::abs (StudioReference::at (20.0) - db.front()) < 1e-9,
                "below the grid it is flat, not extrapolated (%.4f dB)", StudioReference::at (20.0) - db.front());
        checkF (std::abs (StudioReference::at (20000.0) - db.back()) < 1e-9,
                "and above it too (%.4f dB)", StudioReference::at (20000.0) - db.back());
    }

    // ------------------------------------------------------- 5. one instrument
    checkTrue (StudioReference::sameInstrument,
               "the table claims the same instrument as the analyser, so the solver does not "
               "widen the take to meet it");

    // ------------------------------------------------------------ provenance
    {
        std::FILE* f = aeq::openRead ("plugin/Source/model/StudioReference.h");
        std::string head;
        if (f != nullptr) {
            char buf[512];
            const size_t got = std::fread (buf, 1, sizeof buf - 1, f);
            head.assign (buf, got);
            std::fclose (f);
        }
        checkTrue (head.find ("Generated from analysis/out/amir15/amir_measured.json") != std::string::npos,
                   "the header names the file it was generated from, so a table from another "
                   "source cannot pass as this one");
        checkTrue (head.find ("aeq_cli profile") != std::string::npos,
                   "and says it was measured by this plugin's own analyser");
    }

    std::printf ("\n===== %d passed, %d failed =====\n\n", gPass, gFail);
    std::printf ("NOT CHECKED HERE: that these 104 numbers equal the 15 stems.  That needs\n"
                 "`analysis/out/amir15/`, which is not in the repository because it is derived\n"
                 "from copy-protected audio.  Run\n"
                 "    .venv/bin/python analysis/scripts/emit_amir_target.py --check\n"
                 "on a machine that has it - G74 is that claim, and this gate is the one that\n"
                 "can run anywhere.\n\n");
    return gFail ? 1 : 0;
}
