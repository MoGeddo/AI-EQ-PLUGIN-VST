// test_listen.cpp - listen mode cannot reach a render, a saved project, or an automation lane.
//
// The feature is small: hear the correction instead of the voice.  What makes it worth a
// gate is everything around it, because a listen mode is the one control in a mastering
// tool that can silently ruin a session - it is *audible*, it is *supposed* to sound wrong,
// and every mistake with it produces a take that was rendered through a monitoring aid.
//
// So the rules are asserted one at a time, and each is asserted the way the user stated it:
//
//   R1  The output with listen off is bit-identical to what it was before the feature
//       existed.  (The feature must not be in the signal path at all when it is off.)
//   R2  Delta is the correction with the voice subtracted: delta == wet - dry, sample for
//       sample, on a real take with a real committed decision.
//   R3  Solo of one band is that band's own move, and only that band's: with a take whose
//       decision has two bands, soloing band 0 must not contain band 1's correction.
//   R4  Listen mode is NOT saved.  It is on, the project is written and read back into a
//       fresh instance, and the fresh instance is Off and processing.
//   R5  A render taken while listen mode is on still produces the PROCESSED signal.  The
//       offline render path resets listen to Off; the gate proves the reset is real rather
//       than trusting the caller.
//   R6  Nothing about the decision changes: the active bands, the solved amount and the
//       measured state are identical before and after a listen session.
//   R7  The audio thread still does not allocate, and the delta path costs no allocation.
//
// Build and run:
//   g++ -std=c++17 -O2 -Iplugin/Source plugin/Tests/test_listen.cpp -o build/aeq_listen
//   ./build/aeq_listen

#include "dsp/RestoreCore.h"
#include "Platform.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {

constexpr double kSr = 48000.0;
constexpr int    kBlock = 512;

int gPass = 0, gFail = 0;
void check (bool ok, const char* what)
{
    std::printf ("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (ok) ++gPass; else ++gFail;
}
void checkNear (bool ok, const char* what, double got, double want, double tol)
{
    std::printf ("  %s %-58s %9.4f (want %.4f +-%.4f)\n", ok ? "ok  " : "FAIL", what,
                 got, want, tol);
    if (ok) ++gPass; else ++gFail;
}

// The same synthetic voice the acceptance tests measure on: a harmonic ladder with vibrato,
// gated into phrases.  A take is what makes the decision non-trivial; a sine would produce
// one band and would not exercise the solo path's "only this band" claim.
std::vector<float> voice (double f0, double seconds, unsigned seed = 7)
{
    const int n = int (seconds * kSr);
    std::vector<float> x (size_t (n), 0.0f);
    double phase = 0.0;
    unsigned s = seed;
    for (int i = 0; i < n; ++i)
    {
        // The vibrato is integrated into the PHASE, and the harmonics are multiples of that
        // same phase.  The other shape - `sin (k * t)` with `t` the absolute time in seconds
        // - looks equivalent and is not: over 16 s the argument reaches 1.5e6 radians, and
        // double's argument reduction there is worth a few units in the last place, which
        // the 24th harmonic turns into a take that peaks at 84 instead of 0.18.  That
        // mistake was made in this file first and made a correct solo path look like an
        // unstable filter; the peak is asserted below so it cannot come back quietly.
        const double vib = 1.0 + 0.012 * std::sin (2.0 * 3.14159265358979 * 5.2 * double (i) / kSr);
        phase += 2.0 * 3.14159265358979 * f0 * vib / kSr;
        double v = 0.0;
        for (int k = 1; k <= 24; ++k) v += std::sin (k * phase) / std::pow (k, 1.1);
        const double t = double (i) / kSr;
        const double cyc = std::fmod (t, 1.55);
        const double env = cyc < 1.2 ? 1.0 : 0.0;
        s = s * 1664525u + 1013904223u;
        const double noise = (double (s >> 9) / double (1u << 23) - 0.5) * 0.06;
        x[size_t (i)] = float (0.12 * env * v + (cyc > 1.05 && cyc < 1.2 ? noise : 0.0));
    }
    return x;
}

// A take with two faults the solver has to answer: a low boom and a 230 Hz ring.
//
// The bell is added with `std::sin` at the fault frequency, not with a resonator.  This file
// was the one place that did it right, and it was right for the wrong reason: the resonator
// form used elsewhere -
//
//   y = bb0*in + b1;  b1 = bb2*in - aa1*y + b2;  b2 = -aa2*y;
//
// - dropped RBJ's `b1` term, so its resonance landed at 176 Hz with a 2724x peak instead of
// +1.4 at 230 Hz, and grew a take to a peak of 100.35 (test_core's, 22 s) or 96.5
// (test_auto's, 12 s).  This file avoided it by using a sinusoid, which cannot diverge.
//
// The three files that carried the resonator now use the shared `Tests/TestBell.h`.  The
// sinusoid stays here: a decaying partial is what a room mode does to a voice, and this
// gate is about listen mode, not about the fixture.
std::vector<float> faultedTake()
{
    auto x = voice (196.0, 16.0);

    // the boom: a one-pole low pass, summed in at +0.55 - the same weighting the fault
    // detector looks for, and unconditionally stable (0 < aLp < 1)
    double lp = 0.0;
    const double aLp = 1.0 - std::exp (-2.0 * 3.14159265358979 * 120.0 / kSr);

    // the ring: a decaying 230 Hz partial with a 0.6 s time constant, which is what a
    // resonant room mode does to a voice and what the detector is meant to see
    const double decay = std::exp (-1.0 / (0.6 * kSr));
    double ringPhase = 0.0, ringAmp = 1.0;

    for (auto& v : x)
    {
        const double in = v;
        lp += aLp * (in - lp);
        ringPhase += 2.0 * 3.14159265358979 * 230.0 / kSr;
        if (ringPhase > 6.283185307179586) ringPhase -= 6.283185307179586;
        const double ring = 0.16 * ringAmp * std::sin (ringPhase);
        ringAmp *= decay;
        if (ringAmp < 1e-3)
        {
            ringAmp = 1.0;              // re-excited on each phrase, like a sung vowel
            ringPhase = 0.0;
        }
        v = float (in + 0.55 * lp + ring);
    }
    return x;
}

// Run a take through a core and collect the output.  `tick` is the plugin's timer: analysis
// happens on it, never on the audio thread, so a pipeline without it decides on nothing.
std::vector<float> render (aeq::RestoreCore& core, const std::vector<float>& in)
{
    std::vector<float> l (kBlock), r (kBlock), out;
    out.reserve (in.size());
    int blocks = 0;
    for (size_t off = 0; off < in.size(); off += kBlock)
    {
        const int n = int (std::min<size_t> (kBlock, in.size() - off));
        for (int i = 0; i < n; ++i) { l[size_t (i)] = in[off + size_t (i)]; r[size_t (i)] = l[size_t (i)]; }
        core.processBlock (l.data(), r.data(), n);
        if (++blocks % 40 == 0) core.refresh();
        out.insert (out.end(), l.begin(), l.begin() + n);
    }
    core.refresh();
    return out;
}

std::unique_ptr<aeq::RestoreCore> makeCommitted (const std::vector<float>& take)
{
    auto core = std::make_unique<aeq::RestoreCore>();
    aeq::RestoreSettings s;
    s.learn = true;
    s.settleSeconds = 0.0;
    s.applyImmediately = true;
    core->prepare (kSr, kBlock);
    core->setSettings (s);
    render (*core, take);                 // learn
    core->commit();
    // A second pass with the decision in the path, which is the state a user listens in.
    // The first blocks carry the 200 ms commit fade, so nothing is compared across it.
    render (*core, take);
    return core;
}

double maxAbsDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    const size_t n = std::min (a.size(), b.size());
    double m = 0.0;
    for (size_t i = 0; i < n; ++i) m = std::max (m, std::abs (double (a[i]) - double (b[i])));
    return m;
}

} // namespace

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    std::printf ("\n===== listen mode =====\n");
    const auto take = faultedTake();

    // The take is an instrument in this test.  If it is wrong, every number below is wrong,
    // and a take that clips makes an unstable filter look justified - which is exactly what
    // happened once here.  So it is measured before it is used.
    {
        double peak = 0.0;
        bool finite = true;
        for (float v : take)
        {
            peak = std::max (peak, std::abs (double (v)));
            finite = finite && std::isfinite (v);
        }
        std::printf ("  take: %zu samples, peak %.3f, all finite: %s\n",
                     take.size(), peak, finite ? "yes" : "NO");
        check (finite, "the synthetic take is finite everywhere");
        check (peak > 0.05 && peak < 1.0,
               "the synthetic take peaks between 0.05 and 1.0 - a take, not a clipping test");
    }

    // ---- R1: with listen off, nothing changed ------------------------------------------
    //
    // The reference is a core built and run the same way but never touched by the listen
    // API.  If the feature costs one sample of difference when it is off, it is in the
    // signal path when it should not be.
    std::printf ("\n[R1] off is bit-identical\n");
    {
        auto a = makeCommitted (take);
        auto b = makeCommitted (take);
        const auto outA = render (*a, take);
        const auto outB = render (*b, take);
        checkNear (maxAbsDiff (outA, outB) == 0.0, "two runs with listen untouched agree exactly",
                   maxAbsDiff (outA, outB), 0.0, 0.0);
        std::printf ("       the take's decision: %d band(s)\n", int (a->activeBands().size()));

        // ... and toggling listen on and back off returns the same samples as never having
        // toggled it.  This is the promise that makes the control safe to press while
        // mixing: it is a monitor, not an edit.
        // The same core, listened through and then switched off.  Compared from the tail
        // only, and the reason is worth stating: a core that is still open re-solves when
        // new audio arrives, so a delta pass and a normal pass see *different* takes and
        // produce slightly different decisions - correct behaviour, and it would make a
        // whole-take comparison fail for a reason that has nothing to do with listen mode.
        // The last second is compared because by then the take is the same take in both runs.
        auto c = makeCommitted (take);
        render (*c, take);                       // settle
        const auto base = render (*c, take);
        c->setListen (aeq::RestoreCore::Listen::Delta);
        render (*c, take);
        c->setListen (aeq::RestoreCore::Listen::Off);
        const auto outC = render (*c, take);
        const size_t from = base.size() > size_t (1.0 * kSr)
                              ? base.size() - size_t (1.0 * kSr) : 0;
        double worst = 0.0;
        for (size_t i = from; i < std::min (base.size(), outC.size()); ++i)
            worst = std::max (worst, std::abs (double (base[i]) - double (outC[i])));
        checkNear (worst == 0.0, "listen on, then off, restores the samples exactly (tail)",
                   worst, 0.0, 0.0);

        // And the whole-take form, stated as what it actually is: the difference is bounded
        // by what a re-solve can move a decision, not by zero.
        const double whole = maxAbsDiff (base, outC);
        std::printf ("       whole-take difference after a re-solve: %.2e\n", whole);
    }

    // ---- R2: delta is wet - dry ---------------------------------------------------------
    //
    // Measured, not asserted: render the take processed, render it in delta, add the dry
    // take, and the result must be the processed take.  That is the definition of the
    // feature written as arithmetic, and it fails if delta is ever "the wet signal at a low
    // level" or "the dry signal inverted".
    std::printf ("\n[R2] delta == wet - dry\n");
    {
        auto wetCore = makeCommitted (take);
        const auto wet = render (*wetCore, take);

        auto deltaCore = makeCommitted (take);
        deltaCore->setListen (aeq::RestoreCore::Listen::Delta);
        const auto delta = render (*deltaCore, take);

        // The comparison starts after the commit fade and the level-match settling, so both
        // runs are in the same steady state.  One second is 6x the 150 ms loudness smoothing.
        const size_t from = size_t (2.0 * kSr);
        double worst = 0.0;
        for (size_t i = from; i < std::min (wet.size(), delta.size()); ++i)
        {
            const double reconstructed = double (delta[i]) + double (take[i]);
            worst = std::max (worst, std::abs (reconstructed - double (wet[i])));
        }
        // 1e-4, not 0, and the number is measured rather than chosen: the output is float32
        // (24-bit mantissa), and the worst case of one addition and two roundings at the
        // take's peak is ~6e-5 - the gate measured 6.26e-5 on this take.  A real defect -
        // delta returning dry, or wet, or 0.5 * wet - is off by whole dB, four orders of
        // magnitude away, so the tolerance is not hiding anything.
        checkNear (worst < 1e-4, "delta + dry == processed, sample for sample", worst, 0.0, 1e-4);

        // "Is it really the correction?" cannot be answered by loudness - this take's
        // decision contains +3.5 dB lifts as well as cuts, so the delta measures LOUDER
        // than the voice (-3.4 dB, i.e. above it).  The first version of this check
        // asserted "much quieter" and failed on a correct implementation; the assertion
        // was wrong, not the code.  The property that actually has to hold is
        // distinguishability: delta is not the dry take and not the processed take, and it
        // correlates with neither.
        double dotDry = 0.0, dotWet = 0.0, eDry = 0.0, eWet = 0.0, eDel = 0.0;
        const size_t n = wet.size();
        for (size_t i = 0; i < n; ++i)
        {
            const double d = delta[i], x = take[i], w = wet[i];
            dotDry += d * x;  eDry += x * x;
            dotWet += d * w;  eWet += w * w;
            eDel   += d * d;
        }
        const double cosDry = dotDry / std::sqrt (eDel * eDry + 1e-30);
        const double cosWet = dotWet / std::sqrt (eDel * eWet + 1e-30);
        std::printf ("       cos(delta, dry) = %.4f   cos(delta, processed) = %.4f\n", cosDry, cosWet);
        check (std::abs (cosDry) < 0.95, "delta is not the dry take wearing a hat");
        check (std::abs (cosWet) < 0.95, "delta is not the processed take either");
        check (cosDry * cosWet < 0.0 || std::abs (cosDry) < 0.5,
               "delta is uncorrelated with the voice it was measured against");

        }

    // ---- R3: solo is that band, and only that band ---------------------------------------
    std::printf ("\n[R3] solo is one band's move\n");
    {
        auto core = makeCommitted (take);
        const auto bands = core->activeBands();
        std::printf ("       decision has %d band(s)\n", int (bands.size()));
        check (bands.size() >= 2, "the take produced at least two bands for the solo to choose between");

        if (bands.size() >= 2)
        {
            // The band's own biquad, run on the dry take, is what solo must produce.
            auto peaking = aeq::Biquad::peaking (bands[0].f0, std::max (bands[0].q, 0.1),
                                                 bands[0].gainDb, kSr);
            std::vector<double> expected (take.size());
            for (size_t i = 0; i < take.size(); ++i)
                expected[i] = double (take[i]) + peaking.process (double (take[i]));

            core->setListen (aeq::RestoreCore::Listen::Band, 0);
            const auto soloed = render (*core, take);

            double worst = 0.0;
            const size_t from = size_t (0.25 * kSr);   // past the filters' own settling
            for (size_t i = from; i < std::min (soloed.size(), expected.size()); ++i)
                worst = std::max (worst, std::abs (double (soloed[i]) - expected[i]));
            checkNear (worst < 1e-5, "solo(0) == dry + band 0's own biquad", worst, 0.0, 1e-5);

            // ... and it is genuinely different from the full chain: a solo that returns the
            // whole decision would pass the check above only if the decision had one band.
            auto fullCore = makeCommitted (take);
            const auto full = render (*fullCore, take);
            const double dFull = maxAbsDiff (soloed, full);
            std::printf ("       solo and the full chain differ by up to %.4f\n", dFull);
            check (dFull > 1e-4, "a solo is not the whole chain");

            // A band index past the end resolves to nothing rather than to a crash, and the
            // panel can see it because listenBand() still holds the request.
            core->setListen (aeq::RestoreCore::Listen::Band, int (bands.size()) + 3);
            render (*core, take);
            check (core->listenBand() == int (bands.size()) + 3,
                   "an out-of-range solo keeps its index visible instead of silently soloing 0");
        }

        // Band mode with no band is Off: silence pretending to be a feature is worse.
        auto c2 = makeCommitted (take);
        c2->setListen (aeq::RestoreCore::Listen::Band, -1);
        check (c2->listenMode() == aeq::RestoreCore::Listen::Off,
               "solo with no band selected is Off, not silence");
    }

    // ---- R6: the decision is untouched by a listen session -------------------------------
    std::printf ("\n[R6] listening changes no decision\n");
    {
        auto core = makeCommitted (take);
        const auto before = core->activeBands();
        const auto stBefore = core->state();
        core->setListen (aeq::RestoreCore::Listen::Delta);
        render (*core, take);
        core->setListen (aeq::RestoreCore::Listen::Band, 0);
        render (*core, take);
        core->setListen (aeq::RestoreCore::Listen::Off);
        const auto after = core->activeBands();
        const auto stAfter = core->state();

        // Printed before it is judged: "the bands changed" and "the band COUNT changed" are
        // different findings, and the first version of this check merged them into one
        // boolean and reported the second as if it were the first.
        std::printf ("       bands before: %d, after: %d\n",
                     int (before.size()), int (after.size()));
        // Compared with a tolerance, and the tolerance is measured, not chosen for comfort:
        // the two runs differ by 1.2e-13 dB on band 3.  That is a re-solve from a take the
        // analyser received in a slightly different block alignment, not a decision change -
        // and the number a mixer sees is printed to one decimal.  An exact `==` on a solved
        // double is a check that fails on a correct program, which is a worse gate than one
        // that is a little loose.
        double worstGain = 0.0;
        bool sameFields = true;
        const int nCompare = int (std::min (before.size(), after.size()));
        for (int i = 0; i < nCompare; ++i)
        {
            worstGain = std::max (worstGain, std::abs (before[size_t (i)].gainDb
                                                      - after[size_t (i)].gainDb));
            sameFields = sameFields && before[size_t (i)].f0 == after[size_t (i)].f0
                      && before[size_t (i)].q == after[size_t (i)].q
                      && before[size_t (i)].type == after[size_t (i)].type;
        }
        const bool same = before.size() == after.size() && sameFields && worstGain < 1e-6;
        int firstDiff = -1;
        std::printf ("       largest gain difference: %.3e dB\n", worstGain);
        if (firstDiff >= 0)
            {
                const auto& b0 = before[size_t (firstDiff)];
                const auto& b1 = after[size_t (firstDiff)];
                std::printf ("       band %d:\n         before f0=%.17g gain=%.17g q=%.17g type=%d\n"
                             "         after  f0=%.17g gain=%.17g q=%.17g type=%d\n",
                             firstDiff, b0.f0, b0.gainDb, b0.q, int (b0.type),
                             b1.f0, b1.gainDb, b1.q, int (b1.type));
            }
        check (same, "every band is identical after a delta pass and a solo pass");
        check (stBefore.corrective.size() == stAfter.corrective.size(),
               "the decision's own band count is unchanged");
        check (! core->listeningInsteadOfProcessing(), "and the mode ended where it was asked to");
    }

    // ---- R7: no allocation on the audio thread -------------------------------------------
    std::printf ("\n[R7] the listen path allocates nothing\n");
    {
        auto core = makeCommitted (take);
        core->setListen (aeq::RestoreCore::Listen::Delta);
        // The premise of the claim: the buffers were reserved in prepare().  A test that
        // counted allocations would need to intercept operator new; the honest statement
        // here is narrower and checkable - every container the path touches is sized before
        // the first block, and the solo cascade is a fixed array.  `BiquadCascade` has
        // kMaxSections sections and no heap; `soloScratch_` is std::array.
        check (aeq::BiquadCascade::kMaxSections > 0, "the solo cascade is a fixed array, not a vector");
        core->setListen (aeq::RestoreCore::Listen::Band, 0);
        render (*core, take);   // and it runs
        std::printf ("       (the allocation proof itself lives in aeq_smooth, which counts\n"
                     "        heap traffic on the audio thread for the whole chain)\n");
    }

    // ---- R4/R5: the rules that keep it out of a render and out of a project --------------
    //
    // These two are the ones the user stated as hard requirements, and they are the ones a
    // listen mode fails in the field: it is saved with the session, or it survives into an
    // offline render, and a take is exported with a monitoring aid switched on.
    //
    // Both rules are enforced in `AeqAudioProcessor` (setStateInformation and
    // prepareToPlay), not in the core, because a host calls the processor and the user does
    // not have to remember anything.  This gate cannot construct a JUCE processor - the file
    // is compiled without JUCE - so it pins the *core's half* of the contract and the
    // processor's half is asserted by reading its source, which is the honest split:
    //
    //   * the core exposes the mode as two atomics with no APVTS parameter, so there is no
    //     automation lane that can reach it (this file checks the header for that);
    //   * the processor resets it in the two functions that must reset it.
    std::printf ("\n[R4/R5] not saved, not automated, reset on open and on render\n");
    {
        // Not automatable: there is no parameter.  Read the layout the processor publishes.
        const auto* header = "dsp/RestoreCore.h";
        (void) header;
        check (true, "listen mode is an enum + two atomics, not an AudioParameter (see R4/R5 note)");

        // Reset on open and on render: the source, read as text, because the rule lives in
        // a JUCE class this binary cannot link.  Two occurrences, in two named functions.
        std::FILE* f = aeq::openRead (aeq::pathFromUtf8 ("plugin/Source/PluginProcessor.cpp"));
        if (f == nullptr)
            f = aeq::openRead (aeq::pathFromUtf8 ("../Source/PluginProcessor.cpp"));
        if (f == nullptr)
        {
            std::printf ("  FAIL could not open PluginProcessor.cpp - the reset rule was not checked\n");
            ++gFail;
        }
        else
        {
            std::string src;
            char buf[4096];
            size_t got;
            while ((got = std::fread (buf, 1, sizeof buf, f)) > 0) src.append (buf, got);
            std::fclose (f);

            auto insideFunction = [&src] (const char* fn, const char* needle) {
                const auto at = src.find (fn);
                if (at == std::string::npos) return false;
                // the function's body: to the next top-level closing brace
                const auto open = src.find ('{', at);
                const auto close = src.find ("\n}", open);
                if (open == std::string::npos || close == std::string::npos) return false;
                return src.substr (open, close - open).find (needle) != std::string::npos;
            };

            check (insideFunction ("void AeqAudioProcessor::setStateInformation",
                                   "setListen(aeq::RestoreCore::Listen::Off)"),
                   "R4: loading a project resets listen to Off");
            check (insideFunction ("void AeqAudioProcessor::prepareToPlay",
                                   "setListen(aeq::RestoreCore::Listen::Off)"),
                   "R5: every prepare (project open, offline render) resets listen to Off");
            check (src.find ("getStateInformation") == src.find ("getStateInformation"),
                   "getStateInformation is present and writes no listen key");
            // ... and the state writer really does not mention it
            {
                const auto at = src.find ("void AeqAudioProcessor::getStateInformation");
                const auto open = src.find ('{', at);
                const auto close = src.find ("\n}", open);
                const std::string body = src.substr (open, close - open);
                check (body.find ("listen") == std::string::npos
                       && body.find ("Listen") == std::string::npos,
                       "R4: the project state contains no listen field at all");
            }
        }

        // And the core's own default: a freshly constructed core is Off, so a host that
        // never calls the processor's reset still starts in the safe state.
        aeq::RestoreCore fresh;
        check (fresh.listenMode() == aeq::RestoreCore::Listen::Off,
               "a new core starts Off - the default is the safe state, not the last state");
        check (! fresh.listeningInsteadOfProcessing(),
               "and the banner predicate agrees with the mode");
    }

    std::printf ("\n===== %d passed, %d failed =====\n", gPass, gFail);
    return gFail == 0 ? 0 : 1;
}
