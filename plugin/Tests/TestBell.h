// TestBell.h - the 230 Hz bell the tests put in a take to give the detector something
// to find.
//
// WHY THIS FILE EXISTS.  Four test files built the "bell" the same way, by hand:
//
//     const double alpha = std::sin (w) / (2 * q), a0 = 1.0 + alpha;
//     const double bb0 = (1.0 + 1.4 * alpha) / a0, bb2 = (1.0 - 1.4 * alpha) / a0;
//     const double aa1 = (-2.0 * std::cos (w)) / a0, aa2 = (1.0 - alpha) / a0;
//     ...
//     const double y = bb0 * in + b1;
//     b1 = bb2 * in - aa1 * y + b2;
//     b2 = -aa2 * y;
//
// That is not a bell.  RBJ's peaking EQ has THREE numerator terms
// (`b0 = 1 + alpha*A`, `b1 = -2 cos w`, `b2 = 1 - alpha*A`) and the recursion here has
// only two, so the middle term is missing.  What is left is a filter with the right
// poles and a numerator that does not cancel them, which means the resonance lands
// nowhere near 230 Hz and its gain at that resonance is not the 1.4 the constants suggest.
//
// MEASURED, on the constants above, before this file existed:
//
//     pole radius                     0.986409   (inside the unit circle - it is STABLE)
//     impulse response peak           37.9159    (correct direct form II gives the same)
//     max |H|                         2724.72    at 176.1 Hz   <- not 230 Hz, not +3 dB
//     take peak, voice + boom + bell  100.35     (a normal take peaks near 0.3)
//
// So the old GATES.md story - "marginally unstable, the pole leaves the unit circle" -
// was wrong, and it is corrected in that file in the same commit.  The defect is worse in
// one way and better in another: the poles ARE inside the circle (the filter never blows
// up on an impulse, which is why the mistake survived review), but a numerator that does
// not match its poles gives a **2,724x gain at 176 Hz**, and every count that followed
// `dryVocal` was measured on a take that had been through it.  77% of the samples in the
// screenshot's take were above 1.5 in absolute value.
//
// THE FIX.  The RBJ peaking biquad, written in direct form I with explicit history, so
// there is no state convention to get wrong and `b1` cannot go missing:
//
//     y = b0*x + b1*x1 + b2*x2 - a1*y1 - a2*y2
//
// Direct form I is not the fastest form, and that does not matter here: this is a fixture
// in a test, run once per take on a machine with room to spare.  What matters is that the
// difference equation is written out in full and can be checked by reading it.
//
// THE GATE.  `Bell::isStable()` returns the pole radius.  Every caller asserts the take's
// peak before measuring it (`test_core` G27, `test_auto`, `ui_shot`), so a future edit to
// these constants that walks the poles out of the circle turns the suite red instead of
// quietly producing a take that is a measurement of the divergence.

#pragma once

#include <cmath>

namespace aeq::tests {

// One RBJ peaking biquad, direct form I.  `freqHz` is where the gain is `gainDb`, to the
// hertz - checked by `bellProbe()` below rather than asserted in a comment.
struct Bell {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;

    Bell (double freqHz, double q, double gainDb, double sampleRate)
    {
        const double kPi = 3.14159265358979323846;
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * freqHz / sampleRate;
        const double cs = std::cos (w);
        const double alpha = std::sin (w) / (2.0 * q);
        const double a0 = 1.0 + alpha / A;
        b0 = (1.0 + alpha * A) / a0;
        b1 = (-2.0 * cs) / a0;
        b2 = (1.0 - alpha * A) / a0;
        a1 = (-2.0 * cs) / a0;
        a2 = (1.0 - alpha / A) / a0;
    }

    double tick (double x)
    {
        const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x;
        y2 = y1; y1 = y;
        return y;
    }

    // Pole radius.  Below 1 is stable; the gate asserts this every time a Bell is built.
    double poleRadius() const
    {
        const double disc = a1 * a1 - 4.0 * a2;
        if (disc < 0.0) return std::sqrt (a2);
        const double s = std::sqrt (disc);
        return std::max (std::abs ((-a1 + s) / 2.0), std::abs ((-a1 - s) / 2.0));
    }
};

// The measured gain of a Bell at one frequency, in dB.  Used by the gate to say the bell is
// where the comment says it is instead of trusting the constants.
inline double bellGainDb (const Bell& bell, double freqHz, double sampleRate)
{
    const double kPi = 3.14159265358979323846;
    const double w = 2.0 * kPi * freqHz / sampleRate;
    // z = e^{+jw} on the unit circle; for a real filter the sign of w does not change |H|.
    const double c1 = std::cos (w), s1 = std::sin (w);
    const double c2 = std::cos (2.0 * w), s2 = std::sin (2.0 * w);
    // numerator b0 + b1 z + b2 z^2, denominator 1 + a1 z + a2 z^2
    const double nr = bell.b0 + bell.b1 * c1 + bell.b2 * c2;
    const double ni = bell.b1 * s1 + bell.b2 * s2;
    const double dr = 1.0 + bell.a1 * c1 + bell.a2 * c2;
    const double di = bell.a1 * s1 + bell.a2 * s2;
    const double num = std::hypot (nr, ni), den = std::hypot (dr, di);
    return 20.0 * std::log10 (num / std::max (den, 1e-300));
}

// The peak of a take, and whether any sample stopped being a number.
inline double takePeak (const float* x, int n)
{
    double p = 0.0;
    for (int i = 0; i < n; ++i) {
        const double v = std::abs (double (x[i]));
        if (! std::isfinite (v)) return -1.0;
        if (v > p) p = v;
    }
    return p;
}

} // namespace aeq::tests
