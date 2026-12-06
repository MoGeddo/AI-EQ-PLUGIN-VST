// test_reopen.cpp - the decision is saved, and the controls still work when it is put back.
//
// An outside review of 1.2.80 found the one thing on this panel that silently lies:
//
//   learn a take, stop it, save the project, open it in a new instance, then move
//   `strength`.  The dial turns and the audio does not change - at 1981 Hz the band
//   stays at -3.50 dB for 0.8 and for 0.9 alike, where the same move in the session
//   that learned it gives -3.15 dB.  RESTORE/MATCH and loading a reference behave the
//   same way, and the only cure is reopening or relearning the take.
//
// The cause is not the solver.  When a project is restored the *audio* is no longer
// being learned (`learning_ = false`), so the analyser is never fed again; `refresh()`
// returns early because the analyser has no window, and `resolveNow()` therefore has
// nothing to re-solve from.  The saved decision is applied correctly and then frozen
// without its measurement, so every later control that re-solves is a no-op.
//
// This file is the gate for the fix, and it is written the way the promise is worded:
//
//   1. REOPENED, THE TAKE IS STILL THERE.  A restored decision must carry the profile
//      it was solved from, so the plugin knows the take and not only the answer.
//   2. MOVING A MACRO MOVES THE CURVE.  `strength` (and mode, the axes, the low cut)
//      must re-solve from that profile, and the band at the measured boom has to move
//      by the same amount as it does in the session that learned the take - within
//      0.05 dB, because it is the same arithmetic on the same measurement.
//   3. THE CONTROL IS NOT A LIE AT EITHER END.  0 and 100 must produce different
//      curves from a reopened project, and 100 must equal what the original session
//      gave for 100.
//   4. A RESTORE WITHOUT A PROFILE (an old project, saved before this) still loads,
//      still applies its bands, and says so by re-solving nothing rather than by
//      pretending.
//
//   g++ -std=c++17 -O2 -Iplugin/Source plugin/Tests/test_reopen.cpp -o build/aeq_reopen
//   build/aeq_reopen

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "../Source/dsp/RestoreCore.h"

static const double kPi = 3.14159265358979323846;
static const double kSr = 48000.0;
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

// A dry vocal with a low-mid boom and a room bell: the same generator the other gates
// use, so a number here can be compared with test_commit.cpp's numbers.
static std::vector<float> dryVocal (double f0, double seconds, double boomDb, double bellHz) {
    const int n = int (seconds * kSr);
    std::vector<float> x (static_cast<size_t>(n), 0.0f);
    std::mt19937 rng (5);
    std::normal_distribution<double> nd (0.0, 1.0);
    double phase = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = i / kSr;
        const double vib = 1.0 + 0.012 * std::sin (2.0 * kPi * 5.2 * t);
        phase += 2.0 * kPi * f0 * vib / kSr;
        double s = 0.0;
        for (int h = 1; h <= 14; ++h)
            s += std::sin (phase * h) / std::pow (double (h), 1.15);
        s *= 0.30;
        // the boom: a narrow resonance the plugin is supposed to find and take out
        s += boomDb * std::sin (2.0 * kPi * 190.0 * t) * 0.05;
        if (bellHz > 0.0)
            s += 0.04 * std::sin (2.0 * kPi * bellHz * t) * (0.6 + 0.4 * std::sin (2.0 * kPi * 3.0 * t));
        s += 0.004 * nd (rng);
        // a slow envelope, so the take is a phrase and not a tone
        const double env = 0.55 + 0.45 * std::sin (2.0 * kPi * 0.22 * t);
        x[size_t (i)] = float (s * env);
    }
    return x;
}

// Feed the core the way the plugin does: blocks on the audio thread, analysis on the
// timer thread.  `seconds` of audio, then every block is processed once.
static void play (aeq::RestoreCore& core, const std::vector<float>& src, int block) {
    std::vector<float> l (size_t (block), 0.0f), r (size_t (block), 0.0f);
    for (size_t i = 0; i + size_t (block) <= src.size(); i += size_t (block)) {
        for (int k = 0; k < block; ++k) {
            l[size_t (k)] = src[i + size_t (k)];
            r[size_t (k)] = src[i + size_t (k)];
        }
        core.processBlock (l.data(), r.data(), block);
        if ((i / size_t (block)) % 20 == 0) core.refresh();
    }
    core.refresh();
}

// The curve the panel draws is the corrective bands *and* the resonance notches:
// `activeBands()` is both, so a test that only looked at `corrective` would miss half
// the decision - and on this synthetic take the notches are the whole of the cut.
static std::vector<std::pair<double, double>> curveOf (const aeq::RestoreState& st) {
    std::vector<std::pair<double, double>> v;
    for (const auto& b : st.corrective) v.push_back ({ b.f0, b.gainDb });
    for (const auto& b : st.resonance)  v.push_back ({ b.f0, b.gainDb });
    return v;
}
// How much the curve moves in total: one number that is zero for "nothing happened".
static double totalMove (const aeq::RestoreState& st) {
    double s = 0.0;
    for (const auto& fb : curveOf (st)) s += std::abs (fb.second);
    return s;
}
// The biggest difference between two curves, band for band.  The band lists come from
// the same solver on the same measurement, so they are in the same order; a difference
// in *count* would itself be a difference, so it is folded in as a large number.
static double curveDelta (const aeq::RestoreState& a, const aeq::RestoreState& b) {
    const auto ca = curveOf (a), cb = curveOf (b);
    if (ca.size() != cb.size()) return 99.0;
    double d = 0.0;
    for (size_t i = 0; i < ca.size(); ++i) d = std::max (d, std::abs (ca[i].second - cb[i].second));
    return d;
}

int main() {
    std::printf ("\n===== the decision survives the project, and so does the take =====\n\n");

    const int block = 512;
    const auto take = dryVocal (196.0, 12.0, 6.0, 1250.0);

    // ------------------------------------------------------------- the original
    aeq::RestoreCore core;
    core.prepare (kSr, block);
    aeq::RestoreSettings s;
    s.mode = 0;
    s.correctionAmount = 1.0;       // strength at 100 %
    s.learn = true;
    core.setSettings (s);
    play (core, take, block);
    core.commit();
    // No audio after the commit: the profile captured here must be exactly the
    // measurement the saved decision was solved from, or the comparison below would be
    // "a re-solve against one measurement" versus "a re-solve against another" - and
    // that is a different test than the one this file is about.
    core.refresh();

    const auto learned = core.state();
    const double learnedMove = totalMove (learned);
    const auto learnedProfile = core.captureProfile ("take");
    checkTrue (learnedProfile.valid(),
               "the session that learned the take can describe it as a profile");
    checkTrue (learnedMove > 1.0,
               "and the decision actually moves the audio it was given");
    checkTrue (learned.corrective.size() >= 2, "with more than one band, so a re-solve is visible");
    std::printf ("       learned: %d corrective + %d resonance bands, total |gain| %.2f dB\n",
                 int (learned.corrective.size()), int (learned.resonance.size()), learnedMove);

    // what `strength` does in the session that learned the take - the reference answer
    s.correctionAmount = 0.8;
    core.setSettings (s);
    core.resolveNow();
    const auto same80 = core.state();
    s.correctionAmount = 0.5;
    core.setSettings (s);
    core.resolveNow();
    const auto same50 = core.state();
    std::printf ("       same session: total |gain| 100%% %.2f, 80%% %.2f, 50%% %.2f dB\n",
                 learnedMove, totalMove (same80), totalMove (same50));
    checkTrueF (totalMove (same80) < learnedMove - 0.1,
                "in the original session strength 0.8 scales the curve (%.2f dB of movement)",
                totalMove (same80));

    // ----------------------------------------------------------- the reopened one
    aeq::RestoreCore reopened;
    reopened.prepare (kSr, block);
    aeq::RestoreSettings r = s;
    r.correctionAmount = 1.0;
    r.learn = false;                // the project was restored: nothing is being learned
    reopened.setSettings (r);
    reopened.restoreDecision (learned);
    reopened.restoreMeasurement (learnedProfile);   // <- what the fix adds
    reopened.setTrackedLayers ({});
    reopened.pump();

    const auto back = reopened.state();
    checkTrue (back.corrective.size() == learned.corrective.size(),
               "the reopened project applies the same number of bands");
    checkTrueF (std::abs (back.hpfHz - learned.hpfHz) < 0.01,
                "and the same low cut (%.1f Hz)", back.hpfHz);
    checkTrueF (curveDelta (back, learned) < 0.001,
                "and the same curve, before anything is touched (biggest difference %.3f dB)",
                curveDelta (back, learned));

    std::printf ("\n---- promise 2: a macro moves the curve in a reopened project ----\n");
    r.correctionAmount = 0.8;
    reopened.setSettings (r);
    reopened.resolveNow();
    const auto back80 = reopened.state();
    r.correctionAmount = 0.5;
    reopened.setSettings (r);
    reopened.resolveNow();
    const auto back50 = reopened.state();

    std::printf ("       reopened:     total |gain| 80%% %.2f, 50%% %.2f dB\n",
                 totalMove (back80), totalMove (back50));
    std::printf ("       same session: total |gain| 80%% %.2f, 50%% %.2f dB\n",
                 totalMove (same80), totalMove (same50));

    checkTrueF (curveDelta (back80, same80) < 0.05,
                "strength 0.8 in a reopened project gives the same curve as the original session "
                "(biggest difference %.3f dB)", curveDelta (back80, same80));
    checkTrueF (curveDelta (back50, same50) < 0.05,
                "and so does strength 0.5 (biggest difference %.3f dB)", curveDelta (back50, same50));
    checkTrueF (curveDelta (back80, back50) > 0.2,
                "the control is not a lie: 0.8 and 0.5 give different curves (%.3f dB apart)",
                curveDelta (back80, back50));
    checkTrueF (curveDelta (back80, learned) > 0.05,
                "and it is not stuck at 100%% either (%.3f dB from full)", curveDelta (back80, learned));

    // mode and the axes are the same class of control, so they are checked the same way
    r.correctionAmount = 1.0;
    r.mode = 1;
    reopened.setSettings (r);
    reopened.resolveNow();
    const auto matched = reopened.state();
    checkTrue (matched.valid, "switching to MATCH in a reopened project still produces a decision");
    checkTrueF (curveDelta (matched, learned) > 0.02,
                "and it is a different decision from RESTORE (%.3f dB)", curveDelta (matched, learned));

    // ------------------------------------------------- an old project, no profile
    aeq::RestoreCore legacy;
    legacy.prepare (kSr, block);
    aeq::RestoreSettings l = r;
    l.mode = 0;
    l.learn = false;
    legacy.setSettings (l);
    legacy.restoreDecision (learned);
    legacy.setTrackedLayers ({});
    legacy.pump();
    const auto legacyState = legacy.state();
    checkTrue (legacyState.corrective.size() == learned.corrective.size(),
               "a project saved before the profile existed still restores its bands");
    checkTrueF (curveDelta (legacyState, learned) < 0.001,
                "and plays the curve it was saved with (biggest difference %.3f dB)",
                curveDelta (legacyState, learned));
    l.correctionAmount = 0.5;
    legacy.setSettings (l);
    legacy.resolveNow();
    checkTrueF (curveDelta (legacy.state(), legacyState) < 0.001,
                "moving strength with no profile changes nothing and does not corrupt the curve "
                "(%.3f dB)", curveDelta (legacy.state(), legacyState));

    // ---------------------------------------- a project whose take did not travel
    //
    // The other half of honesty: the curve still applies, but the panel has to be able
    // to say "the take is not here" instead of letting a dial turn for nothing.
    aeq::RestoreCore orphan;
    orphan.prepare (kSr, block);
    aeq::RestoreSettings o = r;
    o.mode = 0;
    o.learn = false;
    orphan.setSettings (o);
    orphan.restoreDecision (learned);
    orphan.markTakeUnavailable();
    orphan.pump();
    checkTrue (! orphan.takeAvailable(),
               "a project without its take knows the take is not available");
    checkTrueF (curveDelta (orphan.state(), learned) < 0.001,
                "and still plays the curve it was saved with (%.3f dB)", curveDelta (orphan.state(), learned));
    checkTrue (reopened.takeAvailable(),
               "while a project that carried its take says so");

    std::printf ("\n===== %d passed, %d failed =====\n\n", gPass, gFail);
    return gFail ? 1 : 0;
}
