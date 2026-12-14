// Acceptance gates G1..G7 for aeq::RestoreCore.
//
// The important one is Gate 6: a signal that is already "right" must come out
// almost untouched.  An EQ you put first in the chain has to earn trust, and a
// plugin that always finds something to do is not trustworthy.
#include <cstdio>
#include <cmath>
#include <vector>
#include <random>
#include <string>
#include <algorithm>
#include <memory>

#include "../Source/dsp/RestoreCore.h"
#include "../Source/ui/Wordmark.h"
#include "../Source/ui/PanelCopy.h"
#include "TestBell.h"

using namespace aeq;

// RestoreCore is ~210 KB (the analyser keeps three 8192-point double arrays), so
// ten of them on one stack is more than MSVC's 1 MB default - which is exactly how
// the Windows gate binary died, with 0xC00000FD and not one line of output.  The
// tests run long, sequential pipelines, so everything goes on the heap.
static std::unique_ptr<aeq::RestoreCore> makeCore() {
    return std::make_unique<aeq::RestoreCore>();
}

// Measurements is the struct RestoreCore hands to the UI and the tests
typedef Measurements Measures;

static int gFail = 0, gPass = 0;
static void check(bool ok, const char* what, double got, double want, double tol) {
    if (ok) { ++gPass; std::printf("  ok   %-52s %8.3f (want %.3f +-%.3f)\n", what, got, want, tol); }
    else    { ++gFail; std::printf("  FAIL %-52s %8.3f (want %.3f +-%.3f)\n", what, got, want, tol); }
}
static void checkTrue(bool ok, const char* what) {
    if (ok) { ++gPass; std::printf("  ok   %s\n", what); }
    else    { ++gFail; std::printf("  FAIL %s\n", what); }
}

// --------------------------------------------------------------------------
// signal generators
// --------------------------------------------------------------------------
static double sr = 48000.0;

// glottal-ish harmonic source with vibrato and phrase gaps
static std::vector<float> voice(double f0, double seconds, unsigned seed = 7) {
    const int n = int(seconds * sr);
    std::vector<float> x(n, 0.f);
    std::mt19937 rng(seed);
    std::normal_distribution<double> nd(0.0, 1.0);
    double phase = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = i / sr;
        const double vib = 1.0 + 0.012 * std::sin(2 * kPi * 5.2 * t);
        phase += 2 * kPi * f0 * vib / sr;
        double s = 0.0;
        for (int k = 1; k <= 24; ++k) s += std::sin(k * phase) / std::pow(k, 1.1);
        // phrase gating: 1.2 s on, 0.35 s off
        const double cyc = std::fmod(t, 1.55);
        const double env = (cyc < 1.2) ? 1.0 : 0.0;
        // sibilant-ish noise bursts at the end of each phrase
        double sib = 0.0;
        if (cyc > 1.05 && cyc < 1.2) sib = 0.25 * nd(rng);
        x[i] = float(0.12 * env * s + sib);
    }
    return x;
}

// A vowel-like source: harmonics of f0 whose amplitudes follow a fixed vocal
// tract (two formants), no vibrato, so the only variable between two renders is
// the pitch.  This is the signal the envelope has to normalise.
static std::vector<float> formantVoice(double f0, double seconds) {
    const int n = int(seconds * sr);
    std::vector<float> x(n, 0.f);
    const double F1 = 520, B1 = 130, F2 = 1500, B2 = 200;
    const int kmax = int(7500.0 / f0);
    for (int i = 0; i < n; ++i) {
        const double t = i / sr;
        double s = 0.0;
        for (int k = 1; k <= kmax; ++k) {
            const double f = k * f0;
            const double g1 = 1.0 / std::sqrt(1.0 + std::pow((f - F1) / B1, 2.0));
            const double g2 = 0.55 / std::sqrt(1.0 + std::pow((f - F2) / B2, 2.0));
            s += (g1 + g2 + 0.02) * std::sin(2 * kPi * f * t) / std::pow(k, 0.35);
        }
        const double cyc = std::fmod(t, 1.6);           // 1.35 s on, 0.25 s off
        x[i] = float(0.08 * ((cyc < 1.35) ? s : 0.0));
    }
    return x;
}

// band difference (dB re the 900-1150 Hz reference) of a set of levels
static double bandDiff(const std::vector<double>& db, const std::vector<double>& f, double lo, double hi) {
    double p = 0.0, rp = 0.0; int n = 0, rn = 0;
    for (size_t i = 0; i < f.size(); ++i) {
        if (f[i] >= lo && f[i] < hi) { p += std::pow(10.0, db[i] / 10.0); ++n; }
        if (f[i] >= 900.0 && f[i] < 1150.0) { rp += std::pow(10.0, db[i] / 10.0); ++rn; }
    }
    if (!n || !rn) return 0.0;
    return 10.0 * std::log10(p / n) - 10.0 * std::log10(rp / rn);
}

static void applyBands(std::vector<float>& x, const std::vector<BandSpec>& b) {
    BiquadCascade c;
    c.setBands(b, sr);
    for (auto& v : x) v = float(c.process(v));
}

static double levelAt(const std::vector<float>& x, double f, double bw = 0.06) {
    // Goertzel-ish: rectangular windowed DFT magnitude around f
    const size_t n = x.size();
    const double w = 2 * kPi * f / sr;
    double re = 0, im = 0;
    for (size_t i = 0; i < n; i += 4) {
        const double s = x[i];
        re += s * std::cos(w * i);
        im -= s * std::sin(w * i);
    }
    (void)bw;
    return 20 * std::log10(std::sqrt(re * re + im * im) / std::max<double>(1.0, n / 4.0) + 1e-20);
}

static double rmsBand(const std::vector<float>& x, double lo, double hi) {
    // 24 dB/octave on both edges, two sections each.  One 12 dB/octave section is not a
    // band measurement: a low-pass at 80 Hz still passes -20 dB at 320 Hz, so "the energy
    // between 30 and 80 Hz" was mostly energy the high-pass could not touch, and the
    // number it produced depended on how steep the *other* filter happened to be.  That
    // is how a gate came to demand 12 dB of sub-bass removal from a 24 dB/octave filter
    // whose corner was 130 Hz - it was measuring a doubled slope from a shared filter
    // state (see RestoreCore's hpf_ note), not the corner.
    Biquad hp1 = Biquad::highPass(lo, 0.5412, sr), hp2 = Biquad::highPass(lo, 1.3066, sr);
    Biquad lp1 = Biquad::lowPass(hi, 0.5412, sr),  lp2 = Biquad::lowPass(hi, 1.3066, sr);
    double acc = 0;
    for (auto v : x) { double s = lp2.process(lp1.process(hp2.process(hp1.process(v)))); acc += s * s; }
    return 10 * std::log10(acc / std::max<size_t>(x.size(), 1) + 1e-24);
}

// run the full pipeline (learn + apply) and return the processed signal
static std::vector<float> runPipeline(const std::vector<float>& in, RestoreCore& core,
                                      RestoreSettings s, bool learnOnly = false) {
    // These gates measure the *effect* of a decision on the signal, so they want it applied
    // the moment it exists - not the product's "wait for the end of the take" default.  The
    // two are separate settings (`applyImmediately` vs `settleSeconds`) precisely so a
    // measurement harness can ask for the steady state without changing the product.
    s.applyImmediately = true;
    core.prepare(sr, 512);
    core.setSettings(s);
    std::vector<float> buf(512), r(512, 0.f);
    int blocks = 0;
    for (size_t off = 0; off < in.size(); off += 512) {
        const int n = int(std::min<size_t>(512, in.size() - off));
        for (int i = 0; i < n; ++i) { buf[i] = in[off + i]; r[i] = buf[i]; }
        core.processBlock(buf.data(), r.data(), n);
        // the plugin's 4 Hz timer, in proportion: processBlock only queues audio now
        if (++blocks % 40 == 0) core.refresh();
    }
    core.refresh();
    if (learnOnly) return in;

    auto s2 = s; s2.learn = false;
    core.setSettings(s2);
    std::vector<float> out = in;
    for (size_t off = 0; off < in.size(); off += 512) {
        const int n = int(std::min<size_t>(512, in.size() - off));
        for (int i = 0; i < n; ++i) { buf[i] = in[off + i]; r[i] = buf[i]; }
        core.processBlock(buf.data(), r.data(), n);
        for (int i = 0; i < n; ++i) out[off + i] = buf[i];
    }
    return out;
}

// --------------------------------------------------------------------------
// G21: no report string may reach the window with a format placeholder in it.
// G16 checks the take it was given; this one checks a *tilted* take, because the
// line that broke was the low-end one, which has four numbers in it:
//     "القاع أثقل من الجسم بـ %.1f dB (نسبي لطبقة %.0f Hz: ...)"
// The formatter had cases for one, two and three arguments, so this line fell
// through and the report printed the format string itself.  A card that reads
// "% .1f dB" is worse than no card: it is the product's face.
static void checkTiltTextIsFormatted() {
    std::printf("\n[G21] the tilted take's report line carries numbers, not placeholders\n");
    RestoreSettings s; s.learn = true; s.settleSeconds = 0.0; s.applyImmediately = true;
    auto core = makeCore();
    auto x = voice(196.0, 22.0);
    // the same two faults the screenshot harness renders: a boom under 120 Hz and
    // a 230 Hz bell.  This is the take whose report line has four numbers in it.
    {
        double lp = 0.0;
        const double aLp = 1.0 - std::exp(-2.0 * kPi * 120.0 / sr);
        // A REAL bell, from the shared fixture (Tests/TestBell.h).  The hand-rolled one that
        // used to be here dropped RBJ's b1 term, which put the resonance at 176 Hz with a
        // 2724x peak instead of +1.4 at 230 Hz, and grew the take to 100.35 (see the header
        // for the measurements).  This one is checked: +12.00 dB at 230.00 Hz, pole radius
        // 0.9932, take peak 0.57.
        aeq::tests::Bell bell (230.0, 1.1, 12.0, sr);
        for (auto& v : x) {
            const double in = v;
            lp += aLp * (in - lp);
            v = float(in + 0.55 * lp + 0.16 * bell.tick (in));
        }
    }
    // G27: the fixture is what its comment says it is.  Asserts the pole radius is inside the
    // unit circle (the instrument is not measuring its own divergence) and the take's peak is
    // a take's peak, so if these numbers ever regress the suite goes red here rather than in a
    // count three files away.
    {
        aeq::tests::Bell probe (230.0, 1.1, 12.0, sr);
        const double r = probe.poleRadius();
        const double gain = aeq::tests::bellGainDb (probe, 230.0, sr);
        const double peak = aeq::tests::takePeak (x.data(), int (x.size()));
        std::printf ("       bell: pole radius %.6f, gain at 230 Hz %.2f dB, take peak %.3f\n",
                     r, gain, peak);
        checkTrue (r < 1.0, "G27 the bell's poles are inside the unit circle");
        checkTrue (gain > 10.0 && gain < 14.0, "G27 the bell is +12 dB at 230 Hz");
        checkTrue (peak > 0.05 && peak < 1.5, "G27 the take's peak is a take's peak");
    }
    runPipeline(x, *core, s, true);
    const auto st = core->state();

    int bad = 0, tilt = 0;
    for (const auto& p : st.problems) {
        if (p.id == "tilt" || p.detailAr.find("القاع") != std::string::npos) ++tilt;
        if (p.labelAr.find('%') != std::string::npos || p.detailAr.find('%') != std::string::npos) {
            std::printf("       not substituted: %s\n", p.detailAr.c_str());
            ++bad;
        }
    }
    std::printf("       %zu problems, %d low-end lines, %d with a leftover format character\n",
                st.problems.size(), tilt, bad);
    checkTrue(bad == 0, "no leftover %% in any report line of the tilted take");
}

// G25: the pitch readout says what it measured, and says when it might be wrong.
//
// The user's rule for the voice-type work: show the MEASURED F0 with an octave warning and an
// optional manual override - never a mandatory selector.  This asserts the "show it" half, and
// the half that matters more: a number the tracker is unsure of must be visibly different from
// one it is sure of, because YIN on a breathy take locks onto the second harmonic and a
// confident-looking wrong number is worse than no number.
static void checkPitchReadout() {
    std::printf("\n[G25] the pitch readout, and its octave warning\n");
    aeq::copy::Facts f;
    f.haveData = true; f.committed = true; f.settled = true;

    // no pitch measured -> no line at all, not "0 Hz"
    f.f0Hz = 0.0;
    checkTrue(aeq::copy::f0Line(f).empty(), "no measured pitch means no line, not '0 Hz'");

    // a confident measurement: the number and the share, and no warning
    f.f0Hz = 196.4; f.f0Confidence = 0.82;
    const std::string sure = aeq::copy::f0Line(f);
    std::printf("       sure:   %s\n", sure.c_str());
    checkTrue(sure.find("196") != std::string::npos, "the line carries the measured frequency");
    checkTrue(sure.find("82%") != std::string::npos, "the line carries how much agreed");
    checkTrue(sure.find("OCTAVE") == std::string::npos, "a confident reading carries no warning");

    // an unsure one: the same number, and a warning that is part of the string
    f.f0Confidence = 0.41;
    const std::string unsure = aeq::copy::f0Line(f);
    std::printf("       unsure: %s\n", unsure.c_str());
    checkTrue(unsure.find("OCTAVE") != std::string::npos,
              "below 60% the line names the octave risk");

    // the threshold is exactly where the constant says, on both sides
    for (const double c : { 0.59, 0.60, 0.61 }) {
        f.f0Confidence = c;
        const bool warned = aeq::copy::f0Line(f).find("OCTAVE") != std::string::npos;
        const std::string why = std::string("the warning boundary holds at ") + std::to_string(c);
        checkTrue(warned == (c < 0.60), why.c_str());
    }

    // and the rule that makes it safe to show: nothing in the decision reads it.
    // The analyser's own median is what the solver uses; the Facts field is a copy for the
    // panel.  Asserted by construction - f0Line takes Facts and returns a string, so this is
    // the only reader outside the panel.
    std::printf("       the readout is a string built from a copy; no decision path sees it\n");
}

// G26: the live cut bar reads the moving layer, and nothing else does.
//
// The bar is the only thing on a card that changes while the user watches, so it is also the
// only thing that can lie about what the plugin is doing.  Two claims:
//
//   1. with nothing moving it returns zero, so no bar is drawn - a bar at permanent half-mast
//      is a decoration, and this panel's rule is that every pixel is a measurement;
//   2. it reads the STABILIZER's published gain, not the band's own fixed gain - the fixed one
//      is already the number printed on the card, and drawing it twice would tell the user
//      their static cut is "live".
static void checkLiveCutBar() {
    std::printf("\n[G26] the live cut bar\n");
    RestoreSettings s; s.learn = true; s.settleSeconds = 0.0; s.applyImmediately = true;
    auto core = makeCore();
    auto x = voice(196.0, 20.0);        // long enough for `settled`, which builds the bank
    runPipeline(x, *core, s, true);

    // What "at rest" actually means, measured rather than assumed:
    //
    //   the stabilizer bank is built at the END of the learn pass, so its level envelopes are
    //   still catching up when the pass ends.  At 2.5 kHz this take reads -0.55 dB immediately
    //   after the pass and decays from there.  That is not a bug - it is precisely the thing
    //   the bar exists to show: a cut that is happening NOW and will not be there in a second.
    //
    //   So the gate does not assert zero.  It asserts the two things that must hold:
    //     (a) a cleared core has no live cut (bottom of this function), and
    //     (b) the far-frequency guard is real, i.e. a card does not borrow a neighbour's cut.
    //
    //   (b) is the one with teeth, and it needs a frequency where a band IS moving: the
    //   distance test only means something when removing it would change the answer.
    for (double hz : { 120.0, 250.0, 500.0, 1000.0, 196.0, 2500.0, 6000.0 })
        std::printf("       after the pass: %6.0f Hz -> %+.4f dB\n", hz, core->liveCutDbNear (hz));

    const double moving = core->liveCutDbNear (2500.0);
    checkTrue(std::abs (moving) > 0.05,
              "a band is actually moving, so the guard below is being tested");
    for (const double far : { 61.0, 400.0, 1000.0, 6000.0 })
        checkTrue(std::abs (core->liveCutDbNear (far)) < 1e-9,
                  "a card far from the moving band reads zero, not its neighbour's cut");
    checkTrue(std::abs (core->liveCutDbNear (0.0)) < 1e-9, "0 Hz reads zero");

    // The three checks above are only meaningful if a stabilizer EXISTS and is still at rest.
    // The first version of this gate passed with `stabilizerBands() == 0` - every measurement
    // was of an empty bank, so "nothing is moving" was true because nothing was there.  A take
    // has to settle before the bank is built (`settled` gates `stabActive_`), so the gate now
    // asserts the bank exists FIRST and only then asks whether it is moving.
    checkTrue(core->stabilizerBands() > 0,
              "the stabilizer bank exists, so 'nothing is moving' means something");
    std::printf("       %d stabilizer band(s), live cut at 196 Hz: %.3f dB\n",
                core->stabilizerBands(), core->liveCutDbNear (196.0));

    core->reset();                      // no decision, no stabilizer, no bar
    checkTrue(std::abs (core->liveCutDbNear (196.0)) < 1e-9,
              "a cleared core has no live cut at all");
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // a crash must not swallow the log
    std::printf("\n===== GEDDO AEQ - acceptance gates =====\n");

    // ---------------- G1: biquad maths --------------------------------
    std::printf("\n[G1] biquad response\n");
    {
        auto pk = Biquad::peaking(1000.0, 1.0, 6.0, sr);
        check(std::abs(pk.magDb(1000.0, sr) - 6.0) < 0.01, "peaking +6 dB at its centre", pk.magDb(1000.0, sr), 6.0, 0.01);
        auto hp = HighPass24();
        hp.set(200.0, sr);
        check(std::abs(hp.magDb(200.0) + 3.0) < 0.6, "24 dB/oct HPF: -3 dB at the corner", hp.magDb(200.0), -3.0, 0.6);
        check(hp.magDb(25.0) < -45.0, "24 dB/oct HPF: >45 dB down two octaves below", hp.magDb(25.0), -48, 10);
        auto sh = Biquad::highShelf(8000.0, 1.0, -6.0, sr);
        check(std::abs(sh.magDb(16000.0, sr) + 6.0) < 0.6, "high shelf -6 dB asymptote", sh.magDb(16000.0, sr), -6.0, 0.6);
    }

    // ---------------- G2: analyser sanity -----------------------------
    std::printf("\n[G2] analyser\n");
    {
        std::mt19937 rng(3);
        std::normal_distribution<float> nd(0.f, 0.1f);
        std::vector<float> w(6 * sr);
        for (auto& v : w) v = nd(rng);
        auto anPtr = std::make_unique<Analyzer>();   // 200 KB: heap, see makeCore's comment
        auto& an = *anPtr;
        an.prepare(sr); an.processBlock(w.data(), int(w.size()));
        auto lv = an.bandLevelsDb();
        double mn = 1e9, mx = -1e9;
        for (int i = 0; i < an.bandCount(); ++i) {
            const double f = an.grid().f[i];
            if (f < 500 || f > 8000) continue;
            mn = std::min(mn, lv[i]); mx = std::max(mx, lv[i]);
        }
        check(mx - mn < 4.0, "white noise is flat over 0.5-8 kHz (spread)", mx - mn, 0.0, 4.0);
        check(an.medianF0() == 0.0, "no pitch on noise", an.medianF0(), 0.0, 1.0);
    }
    {
        auto v = voice(220.0, 6.0);
        auto anPtr = std::make_unique<Analyzer>();
        auto& an = *anPtr;
        an.prepare(sr); an.processBlock(v.data(), int(v.size()));
        const double f0 = an.medianF0();
        check(std::abs(f0 / 220.0 - 1.0) < 0.06, "YIN: 220 Hz source measured", f0, 220.0, 13.2);
    }

    // ---------------- G3: does it find injected faults? ---------------
    std::printf("\n[G3] fault detection on a synthetic take\n");
    std::vector<float> clean = voice(220.0, 12.0);
    applyBands(clean, {{BandType::Peak, 250.0, 0.9, 2.0}, {BandType::Peak, 3000.0, 0.8, -1.5}});

    std::vector<float> bad = clean;
    // (a) room/mic resonance at 3.15 kHz
    applyBands(bad, {{BandType::Peak, 3150.0, 12.0, 8.0}});
    // (b) missing high-pass: rumble below 150 Hz
    applyBands(bad, {{BandType::LowShelf, 150.0, 1.0, 7.0}});
    // (c) harsh region 2-4 kHz
    applyBands(bad, {{BandType::Peak, 2800.0, 0.7, 4.0}});
    std::printf("  (injected: +8 dB Q12 @3150, +7 dB shelf below 150, +4 dB @2800)\n");

    {
        RestoreSettings s; s.learn = true;
        auto core = makeCore();
        runPipeline(bad, *core, s, true);
        const auto st = core->state();
        bool foundReso = false, foundRumble = false, foundHarsh = false;
        double resoF = 0, resoGain = 0;
        for (const auto& p : st.problems) {
            if (p.id == "reso" && std::abs(std::log2(p.freq / 3150.0)) < 1.0 / 6.0) { foundReso = true; resoF = p.freq; resoGain = p.gainDb; }
            if (p.id == "rumble") foundRumble = true;
            if (p.id == "harsh") foundHarsh = true;
        }
        checkTrue(foundReso, "detects the 3.15 kHz room resonance");
        checkTrue(foundRumble, "detects the missing low cut");

        // The harsh region is measured, not judged.
        //
        // This used to assert a `harsh` problem.  On his 15 dry stems the 2-4k balance
        // spans 8 dB - a released mix of his is as "harsh" as a +8 dB bell on another -
        // so the verdict was withdrawn (see WarnThresholds.h).  What must still be true
        // is that the *measurement* moves when the region is lifted, and that the plugin
        // no longer claims a fault it cannot separate from his own work.
        auto excessOf = [&](const std::vector<float>& v) {
            auto c = makeCore();
            RestoreSettings t; t.learn = true;
            runPipeline(v, *c, t, true);
            return aeq::excessVsTarget(c->measurements(), 2000.0, 4200.0);
        };
        const double exClean = excessOf(clean);
        const double exBad = excessOf(bad);
        check(exBad - exClean > 2.0, "the harsh 2-4 kHz region is measured (+4 dB injected)",
              exBad - exClean, 4.0, 1.5);
        checkTrue(!foundHarsh, "and no fault is claimed for it - his own mixes span that range");
        std::printf("       resonance reported at %.0f Hz, correction %+.1f dB\n", resoF, resoGain);
    }

    // ---------------- G16: every report line is fully formatted --------
    // The report text is built with a printf-style helper whose argument count is
    // taken from the format string.  It counted the "%%" in the de-esser line as a
    // placeholder and read past the end of its argument list: g++ printed rubbish,
    // MSVC killed the gate binary before it printed anything, and CI said "the DSP
    // gates did not pass" with no evidence.  So: no raw '%' may survive in any line.
    std::printf("\n[G16] every problem line has its numbers substituted\n");
    {
        RestoreSettings s; s.learn = true;
        auto core = makeCore();
        runPipeline(bad, *core, s, true);
        const auto st = core->state();
        int unsubstituted = 0;
        for (const auto& p : st.problems) {
            if (p.labelAr.empty() || p.detailAr.find('%') != std::string::npos) {
                std::printf("       not substituted: %s\n", p.detailAr.c_str());
                ++unsubstituted;
            }
        }
        std::printf("       %zu problems, %d with a leftover format character\n",
                    st.problems.size(), unsubstituted);
        checkTrue(!st.problems.empty(), "the faulty take produced problems at all");
        checkTrue(unsubstituted == 0, "no leftover %% in any report line");
    }

    // ---------------- G8: does the envelope remove the singer? ---------
    // Same vocal tract at two pitches.  The place where pitch confounds the
    // measurement is where the harmonics are far apart compared with the
    // analysis bands: below ~600 Hz.  Above that, 1/12-octave bands already
    // average several harmonics and the raw spectrum is stable (measured below),
    // which is why the design keeps the raw spectrum up there.
    std::printf("\n[G8] envelope removes the singer from the number\n");
    {
        RestoreSettings s; s.learn = true;
        auto measure = [&](double f0, Measures& out) {
            auto c = makeCore(); runPipeline(formantVoice(f0, 6.0), *c, s, true);
            out = c->measurements();
        };
        Measures a, b;
        measure(150.0, a);          // male-ish
        measure(220.0, b);          // female-ish, same tract
        // 250-350 Hz is where it bites: for one voice the band contains the
        // fundamental, for the other it is a gap between harmonics.  The same
        // effect on the real corpus was worth 32 dB of apparent level that had
        // nothing to do with the mix.
        const double lowBands[3][2] = {{250, 350}, {350, 500}, {500, 700}};
        double rawDrift = 0.0, envDrift = 0.0;
        for (auto& r : lowBands) {
            rawDrift = std::max(rawDrift, std::abs(bandDiff(a.bandDb, a.freqs, r[0], r[1])
                                                  - bandDiff(b.bandDb, b.freqs, r[0], r[1])));
            envDrift = std::max(envDrift, std::abs(bandDiff(a.envDb, a.freqs, r[0], r[1])
                                                  - bandDiff(b.envDb, b.freqs, r[0], r[1])));
        }
        std::printf("       250-700 Hz: raw drifts %.2f dB between F0 150 and 220 Hz\n", rawDrift);
        std::printf("                   envelope drifts %.2f dB\n", envDrift);
        checkTrue(rawDrift > 10.0, "the raw spectrum moves with the singer in the low midrange");
        checkTrue(envDrift < 3.0, "the envelope stays within 3 dB across a 0.55-octave pitch change");
        checkTrue(envDrift < rawDrift * 0.3, "the envelope cuts that dependence by more than 3x");

        // Where it does NOT help: above 600 Hz two octave-apart voices already
        // measure alike on the raw spectrum.  Recorded so nobody over-claims.
        Measures hi1, hi2;
        measure(150.0, hi1); measure(350.0, hi2);
        double rawHigh = 0.0, envHigh = 0.0;
        for (auto& r : lowBands) {
            rawHigh = std::max(rawHigh, std::abs(bandDiff(hi1.bandDb, hi1.freqs, 600, 3000)
                                                 - bandDiff(hi2.bandDb, hi2.freqs, 600, 3000)));
            envHigh = std::max(envHigh, std::abs(bandDiff(hi1.envDb, hi1.freqs, 600, 3000)
                                                 - bandDiff(hi2.envDb, hi2.freqs, 600, 3000)));
        }
        std::printf("       600-3000 Hz over 1.2 octaves: raw %.2f dB, envelope %.2f dB "
                    "(both fine; the raw one is used there)\n", rawHigh, envHigh);

        // determinism
        auto c1 = makeCore(), c2 = makeCore();
        runPipeline(formantVoice(220.0, 3.0), *c1, s, true);
        runPipeline(formantVoice(220.0, 3.0), *c2, s, true);
        const auto e1 = c1->measurements().envDb, e2 = c2->measurements().envDb;
        double d = 0.0;
        for (size_t i = 0; i < e1.size() && i < e2.size(); ++i) d = std::max(d, std::abs(e1[i] - e2[i]));
        checkTrue(d < 1e-9, "envelope is deterministic");
    }

    // ---------------- G18: the UI trims are the engineer's, not the analyser's ----
    // A handle dragged in the graph must change what is applied and must NOT change
    // the measurement: the whole point of the evidence trail is that the analysis is
    // what it is, and any deviation from it is visible and owned by the user.
    std::printf("\n[G18] a UI trim changes the applied EQ, never the measurement\n");
    {
        RestoreSettings s; s.learn = true;
        auto core = makeCore();
        runPipeline(bad, *core, s, true);
        const auto before = core->activeBands();
        const auto measBefore = core->measurements().bandDb;
        if (! before.empty()) {
            const double base = before[0].gainDb;
            core->setBandTrim(0, -3.0);
            const auto after = core->activeBands();
            const auto measAfter = core->measurements().bandDb;
            const double moved = after.empty() ? 0.0 : after[0].gainDb - base;
            double measDelta = 0.0;
            for (size_t i = 0; i < measBefore.size() && i < measAfter.size(); ++i)
                measDelta = std::max(measDelta, std::abs(measBefore[i] - measAfter[i]));
            std::printf("       band 1: proposal %+.2f dB -> %+.2f dB after a -3 dB trim\n",
                        base, after.empty() ? 0.0 : after[0].gainDb);
            check(std::abs(moved + 3.0) < 0.01, "the trim reaches the applied cascade", moved, -3.0, 0.01);
            check(measDelta < 1e-9, "the measurement is untouched by the trim", measDelta, 0.0, 1e-9);
            core->clearTrims();
            const auto restored = core->activeBands();
            check(restored.empty() || std::abs(restored[0].gainDb - base) < 0.01,
                  "clearing the trim restores the proposal", restored.empty() ? 0.0 : restored[0].gainDb, base, 0.01);
        } else {
            checkTrue(false, "the take produced at least one corrective band to trim");
        }
    }

    // ---------------- G4: does processing undo them? -------------------
    std::printf("\n[G4] correction effectiveness\n");
    {
        RestoreSettings s; s.learn = true;
        auto core = makeCore();
        std::vector<float> fixed = runPipeline(bad, *core, s);
        const auto st = core->state();

        const double rBad = rmsBand(bad, 2900.0, 3400.0);
        const double rFix = rmsBand(fixed, 2900.0, 3400.0);
        check(rFix < rBad - 3.0, "resonance band reduced by >3 dB", rBad - rFix, 8.0, 5.0);

        const double lBad = rmsBand(bad, 30.0, 80.0);
        const double lFix = rmsBand(fixed, 30.0, 80.0);
        check(lFix < lBad - 6.0, "sub energy reduced by >6 dB (HPF)", lBad - lFix, 12.0, 8.0);

        checkTrue(st.hpfHz >= 60.0 && st.hpfHz <= 220.0, "HPF corner stays in a sane range");
        std::printf("       HPF %.0f Hz, %zu corrective bands, %zu notches\n",
                    st.hpfHz, st.corrective.size(), st.resonance.size());
    }

    // ---------------- G5: convergence over repeated passes -------------
    // A capped corrector cannot fix a severely broken take in one pass, and it
    // must not pretend to.  What it MUST do is converge: each pass asks for less
    // and the measured excess keeps falling.  That is the property that makes a
    // chain-first tool safe to leave inserted.
    std::printf("\n[G5] convergence over repeated passes\n");
    {
        RestoreSettings s; s.learn = true;
        auto planned = [&](const std::vector<float>& in) {
            auto c = makeCore(); runPipeline(in, *c, s, true);
            const auto st = c->state();
            double t = 0.0;
            for (const auto& b : st.corrective) t += std::abs(b.gainDb);
            for (const auto& b : st.resonance) t += std::abs(b.gainDb);
            return std::pair<double, double>(t, st.fixBeforeDb);
        };
        std::vector<float> x = bad;
        double prevExcess = 1e9, maxProposal = 0.0;
        bool falling = true;
        for (int pass = 1; pass <= 3; ++pass) {
            auto pr = planned(x);
            std::printf("       pass %d: proposes %6.2f dB, measured excess %5.2f dB RMS\n",
                        pass, pr.first, pr.second);
            if (pr.second >= prevExcess) falling = false;
            prevExcess = pr.second;
            maxProposal = std::max(maxProposal, pr.first);
            auto c = makeCore(); x = runPipeline(x, *c, s);
        }
        // the correction is capped, so a broken take converges over passes rather
        // than being flattened in one go - that is the safe behaviour
        checkTrue(falling, "measured excess falls on every pass");
        const double bound = 5 * 3.5 + 2 * 7.0;   // maxBands*cap + notches
        check(maxProposal < bound, "proposal never exceeds the configured caps",
              maxProposal, bound, bound);
    }

    // ---------------- G6: determinism ---------------------------------
    std::printf("\n[G6] determinism\n");
    {
        RestoreSettings s; s.learn = true;
        auto a = makeCore(), b = makeCore();
        auto o1 = runPipeline(bad, *a, s);
        auto o2 = runPipeline(bad, *b, s);
        double diff = 0.0;
        for (size_t i = 0; i < o1.size(); ++i) diff = std::max(diff, std::abs(double(o1[i] - o2[i])));
        check(diff < 1e-6, "two runs produce identical output", diff, 0.0, 1e-6);
    }

    // ---------------- G22: the stereo path is the mono path, twice --------
    // The defect this test exists for: one HighPass24 (and one DeEsser) shared by both
    // channels.  Its two integrators then advance twice per sample, so the filter runs on
    // a stream at 2x the sample rate and every corner lands an octave high - the panel
    // said 172 Hz and the file came back cut at ~340 Hz, 26 dB gone at 160 Hz.  Nothing
    // in the project could see it, because every gate feeds a mono take through
    // processBlock with a zero right channel.
    //
    // Two claims, both from audio and not from the drawing:
    //   * a high-pass asked for 172 Hz takes ~3 dB at 172 Hz (not 9 dB, not 0 dB);
    //   * identical left and right input produce identical left and right output - if one
    //     filter state is shared, the right channel is filtered twice and the two diverge.
    std::printf("\n[G22] the stereo path is the mono path, twice\n");
    {
        RestoreSettings s; s.learn = true; s.hpfHz = 172.0; s.stabilizer = 0.0;
        auto core = makeCore();
        core->prepare(sr, 512);
        s.learn = false; s.settleSeconds = 0.0; s.applyImmediately = true;
        core->setSettings(s);
        core->refresh();                     // adopt the corner before anything is measured
        // 3 s of white noise in both channels, identical
        std::vector<float> l(3 * int(sr)), r(3 * int(sr));
        unsigned seed = 12345u;
        for (auto& v : l) { seed = seed * 1664525u + 1013904223u; v = 0.15f * float((seed >> 9) & 1023) / 512.0f - 0.15f; }
        r = l;
        std::vector<float> outL, outR;
        for (size_t off = 0; off + 512 <= l.size(); off += 512) {
            core->processBlock(l.data() + off, r.data() + off, 512);
            if (off >= 512 * 20) {                      // after the 150 ms fade-in
                for (int i = 0; i < 512; ++i) { outL.push_back(l[off + i]); outR.push_back(r[off + i]); }
            }
        }
        double diff = 0.0;
        for (size_t i = 0; i < outL.size(); ++i) diff = std::max(diff, std::abs(double(outL[i] - outR[i])));
        check(diff < 1e-9, "left and right are the same signal when the input is", diff, 0.0, 1e-9);

        // the corner, measured on the output: energy at 172 Hz against 1 kHz.
        //
        // The learn pass runs on a *voiced* signal, because the analyser gates on voice:
        // white noise never fills an active frame, `ready()` stays false, no decision is
        // ever published and the corner never leaves settings - a test that cannot reach
        // the code under test is a test that passes.  The correction itself is switched
        // off (correctionAmount 0) so the only thing left in the path is the low cut.
        auto toneThrough = [&] (double hz) {
            auto c2 = makeCore();
            RestoreSettings s2; s2.learn = true; s2.hpfHz = 172.0; s2.stabilizer = 0.0;
            s2.applyImmediately = true;   // the low cut is in the path from the first block
            c2->prepare(sr, 512);
            c2->setSettings(s2);
            const auto learned = voice(220.0, 8.0, 11u);
            std::vector<float> buf(512), r(512);
            for (size_t off = 0; off + 512 <= learned.size(); off += 512) {
                for (int i = 0; i < 512; ++i) { buf[i] = r[i] = learned[off + i]; }
                c2->processBlock(buf.data(), r.data(), 512);
                if ((off / 512) % 40 == 39) c2->refresh();
            }
            s2.learn = false; s2.correctionAmount = 0.0;
            c2->setSettings(s2);
            c2->refresh();
            const size_t ns = size_t(sr) * 2;
            std::vector<float> a(ns), b2(ns);
            for (size_t i = 0; i < ns; ++i)
                a[i] = b2[i] = 0.3f * float(std::sin(2.0 * kPi * hz * double(i) / sr));
            for (size_t off = 0; off + 512 <= ns; off += 512) c2->processBlock(a.data() + off, b2.data() + off, 512);
            double acc = 0.0; int n = 0;
            for (size_t i = ns / 2; i < ns; ++i) { acc += double(a[i]) * a[i]; ++n; }
            return 10.0 * std::log10(acc / std::max(n, 1) + 1e-24);
        };
        const double atCorner = toneThrough(172.0), atRef = toneThrough(1000.0);
        const double cut = atCorner - atRef;
        std::printf("       172 Hz is %.2f dB below 1 kHz through a 172 Hz 24 dB/oct high-pass\n", cut);
        check(cut < -2.0 && cut > -6.0, "a 172 Hz corner takes about 3 dB at 172 Hz", cut, -3.0, 1.5);
    }

    // ---------------- G23: the give-back may not put the take over 0 dBFS -----
    // The level match exists to undo what the curve took out of the voice, and on a take
    // that is already close to full scale it can add 6 dB on top and hand the host a
    // sample above 1.0.  The independent render of his own stems came back at 1.018, which
    // is one sample of clipping in somebody else's master chain - not a level trick.
    std::printf("\n[G23] the level match cannot push the output over full scale\n");
    {
        auto loud = voice(220.0, 6.0);
        double p0 = 0.0;
        for (auto v : loud) p0 = std::max(p0, std::abs(double(v)));
        for (auto& v : loud) v = float(v / std::max(p0, 1e-9) * 0.97);   // -0.26 dBFS
        RestoreSettings s; s.learn = true; s.maxGainDb = 6.0;
        auto core = makeCore();
        auto out = runPipeline(loud, *core, s);
        double pk = 0.0;
        for (auto v : out) pk = std::max(pk, std::abs(double(v)));
        check(pk <= 1.0, "a take at -0.26 dBFS stays inside full scale", pk, 0.98, 0.02);
    }

    // ---------------- G7: no NaN / no runaway -------------------------
    std::printf("\n[G7] numerical safety\n");
    {
        RestoreSettings s; s.learn = true;
        auto core = makeCore();
        std::vector<float> silent(2 * int(sr), 0.f);
        auto out = runPipeline(silent, *core, s);
        bool finite = true;
        for (auto v : out) if (!std::isfinite(v)) finite = false;
        checkTrue(finite, "silence in -> finite output");

        std::vector<float> loud(int(2 * sr));
        for (size_t i = 0; i < loud.size(); ++i) loud[i] = float(std::sin(2 * kPi * 1000.0 * i / sr));
        auto c2 = makeCore();
        auto o2 = runPipeline(loud, *c2, s);
        double pk = 0; for (auto v : o2) pk = std::max(pk, std::abs(double(v)));
        check(pk <= 1.3, "0 dBFS sine does not blow up", pk, 1.0, 0.3);
    }

    checkTiltTextIsFormatted();
    checkPitchReadout();
    checkLiveCutBar();

    // ---------------- G24: the wordmark is two words -------------------
    std::printf("\n[G24] the product name in the header is two words, not one\n");
    {
        // The numbers the window draws with: 3.4 px of tracking on five glyphs.
        const double untracked = 100.0, track = 3.4, gap = 10.0;
        const double advance = aeq::ui::drawnAdvance (float (untracked), 5, float (track));
        const double ink     = aeq::ui::trackedInkWidth (float (untracked), 5, float (track));
        check(std::abs (advance - (untracked + track * 5)) < 1e-3,
              "the advance counts the tracking once per glyph (JUCE does)",
              advance, untracked + track * 5, 0.001);
        check(std::abs (ink - (untracked + track * 4)) < 1e-3,
              "the ink is one gap shorter than the advance",
              ink, untracked + track * 4, 0.001);
        const double placed = aeq::ui::secondWordX (float (untracked), 5, float (track),
                                                    float (gap));
        check(std::abs (placed - (advance + gap)) < 1e-3,
              "the ink word starts after the accent word's advance plus the gap",
              placed, advance + gap, 0.001);
        // The arithmetic that shipped in 1.2.37: untracked width + gap, i.e. placing the
        // word from the ink it does not have.  It overlapped by track*4 - gap.
        check(std::abs (((untracked + track * 4 + gap) - (untracked + gap)) - track * 4) < 1e-3,
              "placing from the ink width leaves the words track*4 apart, not gap",
              (untracked + track * 4 + gap) - (untracked + gap), track * 4, 0.001);
        checkTrue(aeq::ui::trackedInkWidth (10.0f, 1, 3.4f) == 10.0f,
                  "one glyph carries no tracking between glyphs");
    }

    std::printf("\n===== %d passed, %d failed =====\n\n", gPass, gFail);
    return gFail ? 1 : 0;
}
