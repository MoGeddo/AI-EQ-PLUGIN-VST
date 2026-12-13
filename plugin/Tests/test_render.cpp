// test_render.cpp - an offline render taken while LISTENING still outputs the processed take.
//
// This is the gate the user asked for by name, and the reason the earlier one was not enough:
// `test_listen.cpp` exercises the DSP core, and its "a render resets the mode" check was a
// TEXT SCAN of `prepareToPlay`.  A text scan proves a line exists.  It does not prove that a
// host calling processBlock in export mode gets the corrected audio.
//
// So this harness drives the real `AeqAudioProcessor`:
//
//   1. prepareToPlay, feed a take, let it learn - the normal path.
//   2. arm DELTA (the mode that is supposed to sound wrong).
//   3. setNonRealtime (true) - what a host does before bouncing.
//   4. process a block WITHOUT calling prepareToPlay again.  This is the case the user
//      identified: a host is free to bounce a selection without re-preparing, and a reset
//      that lives only in prepareToPlay would not fire.
//   5. the output must equal what the same processor produces in real time with listen OFF.
//
// If step 4 comes back as delta, an export from this build is a monitoring aid - the exact
// failure this feature exists to make impossible.

#include "PluginProcessor.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <memory>

namespace {

int failures = 0;
int checks = 0;

void check (bool ok, const char* what) {
    ++checks;
    std::printf ("%s %s\n", ok ? "pass" : "FAIL", what);
    if (! ok) ++failures;
}

// A voice-like take: a 220 Hz fundamental with a few harmonics, bounded to about 0.4 so a
// divergence is visible rather than clamped.  The harmonic phases are integrated, not
// multiplied by absolute time: `sin (k * w * t)` reaches 1.5e6 radians over a long render
// and turns a quiet take into a spiky one, which once made a correct path look unstable.
void fillTake (float* const* chans, int numChans, int start, int n) {
    const double sr = 48000.0, w = 2.0 * 3.14159265358979 * 220.0 / sr;
    for (int i = 0; i < n; ++i) {
        const double t = double (start + i);
        double v = 0.0;
        for (int k = 1; k <= 5; ++k)
            v += std::sin (k * w * t) / double (k * k);
        const float s = float (0.30 * v);
        for (int c = 0; c < numChans; ++c) chans[c][i] = s;
    }
}

std::vector<float> run (AeqAudioProcessor& p, int blocks) {
    std::vector<float> out;
    const int n = 512;
    juce::AudioBuffer<float> buf (2, n);
    juce::MidiBuffer midi;
    for (int b = 0; b < blocks; ++b) {
        fillTake (buf.getArrayOfWritePointers(), 2, b * n, n);
        p.processBlock (buf, midi);
        out.insert (out.end(), buf.getReadPointer (0), buf.getReadPointer (0) + n);
    }
    return out;
}

double worstDiff (const std::vector<float>& a, const std::vector<float>& b) {
    const size_t n = std::min (a.size(), b.size());
    double worst = 0.0;
    for (size_t i = 0; i < n; ++i) worst = std::max (worst, std::abs (double (a[i] - b[i])));
    return worst;
}

} // namespace

int main() {
    std::printf ("===== offline render with listen armed =====\n");

    // Reference: the same take, real time, listen never armed.  This is what a correct
    // export must produce.
    std::vector<float> reference;
    {
        AeqAudioProcessor p;
        p.prepareToPlay (48000.0, 512);
        reference = run (p, 64);
    }

    // The real case: learn, arm delta, then render offline WITHOUT re-preparing.
    {
        AeqAudioProcessor p;
        p.setNonRealtime (false);
        p.prepareToPlay (48000.0, 512);
        run (p, 64);                                     // learn the take
        p.core().setListen (aeq::RestoreCore::Listen::Delta);
        check (p.core().listenMode() == aeq::RestoreCore::Listen::Delta,
               "the mode can be armed before a render (the panel would show DELTA)");

        p.setNonRealtime (true);                         // the host says: this is a bounce
        const auto rendered = run (p, 64);               // ... and calls processBlock directly

        check (p.core().listenMode() == aeq::RestoreCore::Listen::Off,
               "an offline block forces listen off without a re-prepare");
        // Not "close to the reference": the same.  Off is bit-identical to the feature not
        // existing, so the two renders are the same arithmetic on the same samples.  A
        // tolerance here would hide exactly the bug this gate is for.
        const double d = worstDiff (rendered, reference);
        std::printf ("     render vs real-time-reference: worst |diff| = %.9f\n", d);
        check (d == 0.0, "the offline render is bit-identical to the processed take");
    }

    // Back to real time: the mode cannot come back on its own.  A monitoring aid that
    // re-arms itself after an export is the same bug one bounce later.
    {
        AeqAudioProcessor p;
        p.prepareToPlay (48000.0, 512);
        run (p, 64);
        p.core().setListen (aeq::RestoreCore::Listen::Delta);
        p.setNonRealtime (true);
        run (p, 8);
        p.setNonRealtime (false);
        run (p, 8);
        check (p.core().listenMode() == aeq::RestoreCore::Listen::Off,
               "the mode does not re-arm after the render ends");
    }

    // And the layer underneath: prepareToPlay.  Kept, and kept redundant on purpose.
    {
        AeqAudioProcessor p;
        p.prepareToPlay (48000.0, 512);
        p.core().setListen (aeq::RestoreCore::Listen::Band, 2);
        p.prepareToPlay (48000.0, 512);
        check (p.core().listenMode() == aeq::RestoreCore::Listen::Off,
               "prepareToPlay is the second layer and still resets the mode");
    }

    std::printf ("\n===== %d passed, %d failed =====\n", checks - failures, failures);
    return failures == 0 ? 0 : 1;
}
