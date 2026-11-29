// test_speed.cpp - G117: the plug-in has to be light enough to sit in a project.
//
// The report was "البلجن تقيل بيتقل البروجيكت".  Measured, the DSP was never the problem:
// the audio thread costs 1.2 % of one core.  The cost was `refresh()`, which the host's
// own 30 Hz timer calls while a take is being learned, and inside it `EqSolver::solve()`
// at 9.55 ms - because every candidate in the refinement loop rebuilt a biquad's
// coefficients per grid point (cos, sin, pow) and then evaluated it with four more
// transcendental calls, 5.6 million times per solve.
//
// This gate holds the work to a budget, in the only unit that matters to a person mixing:
// how much of one core does a second of stereo audio cost, with the host's own tick
// pattern.  It is deliberately a *budget* and not a benchmark - it must fail if the cost
// creeps back, and it must not fail on a slow machine, so the numbers below are loose
// multiples of the measured ones, not the measured ones.
//
//   g++ -std=c++17 -O2 -Iplugin/Source plugin/Tests/test_speed.cpp -o build/aeq_speed
//   build/aeq_speed

#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "../Source/dsp/RestoreCore.h"

static int gPass = 0, gFail = 0;
using clk = std::chrono::high_resolution_clock;
static double msSince(clk::time_point a) {
    return std::chrono::duration<double, std::milli>(clk::now() - a).count();
}
static void ok(bool pass, const char* what, double a = 0.0, double b = 0.0) {
    std::printf("  %s   ", pass ? "ok  " : "FAIL");
    std::printf(what, a, b);
    std::printf("\n");
    pass ? ++gPass : ++gFail;
}

// A take with phrases, syllables and accents - the audio the product is for.  A sine
// would pass this test while telling us nothing: it does not make the solver work.
static void fillBlock(float* L, float* R, long& n, double sr, int BLK) {
    for (int j = 0; j < BLK; ++j) {
        const double t = double(n++) / sr;
        const bool phrase = std::fmod(t, 4.0) < 3.0;
        const double sy = std::fmod(t, 0.24) / 0.24;
        const double env = phrase ? std::pow(sy, 0.35) * std::pow(1.0 - sy, 1.3) : 0.0;
        double v = 0.0;
        for (int h = 1; h < 26; ++h) {
            const double f = 220.0 * h;
            if (f > 15000.0) break;
            v += std::pow(double(h), -1.1) * std::sin(2.0 * 3.14159265358979323846 * f * t);
        }
        L[j] = R[j] = float(0.2 * env * v);
    }
}

int main() {
    std::printf("\n===== GEDDO AEQ - how heavy is it =====\n\n");
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const double sr = 48000.0;
    const int BLK = 512;

    aeq::RestoreCore core;
    core.prepare(sr, BLK);
    aeq::RestoreSettings st;
    st.learn = true;
    st.applyImmediately = true;
    core.setSettings(st);

    std::vector<float> L(BLK), R(BLK);
    long n = 0;

    // ---- 1. the audio thread, on its own -------------------------------------------
    // Ten seconds, timed.  This is the number a host cares about: it decides whether the
    // transport can roll without dropouts at a 512-sample buffer (10.7 ms).
    {
        for (int b = 0; b < int(6 * sr / BLK); ++b) {      // warm up, no timing
            fillBlock(L.data(), R.data(), n, sr, BLK);
            core.processBlock(L.data(), R.data(), BLK);
        }
        auto t0 = clk::now();
        const int blocks = int(10 * sr / BLK);
        for (int b = 0; b < blocks; ++b) {
            fillBlock(L.data(), R.data(), n, sr, BLK);
            core.processBlock(L.data(), R.data(), BLK);
        }
        const double wall = msSince(t0);
        const double pct = 100.0 * wall / (1000.0 * 10.0);
        std::printf("  audio thread: %.0f ms for 10 s of stereo = %.2f %% of one core\n", wall, pct);
        std::printf("  (a 512-sample block is 10.7 ms of audio; %.0f ms of it is this work)\n",
                    wall / double(blocks));
        ok(pct < 8.0, "the audio thread is light enough to sit in a project (%.2f %% of a core)", pct);
    }

    // ---- 2. the timer, with the host's own tick pattern ------------------------------
    // The processor runs a 30 Hz timer; it calls pump() every tick and refresh() every
    // 8th, so a 30 s take costs 900 ticks of which ~112 solve.
    {
        const int totalBlocks = int(20 * sr / BLK);
        const double blocksPerTick = (sr / BLK) / 30.0;
        double acc = 0.0, tickMs = 0.0;
        int ticks = 0;
        for (int b = 0; b < totalBlocks; ++b) {
            fillBlock(L.data(), R.data(), n, sr, BLK);
            core.processBlock(L.data(), R.data(), BLK);
            acc += 1.0;
            if (acc < blocksPerTick) continue;
            acc -= blocksPerTick;
            auto t0 = clk::now();
            core.pump();
            if (++ticks % 8 == 0) core.refresh();
            tickMs += msSince(t0);
        }
        const double pct = 100.0 * tickMs / (1000.0 * 20.0);
        std::printf("  timer thread: %.0f ms over %d ticks for 20 s of audio = %.2f %% of one core\n",
                    tickMs, ticks, pct);
        ok(pct < 12.0, "the analysis keeps up while a take is learned (%.2f %% of a core)", pct);
    }

    // ---- 3. the solver's own budget -------------------------------------------------
    // One solve must fit comfortably inside the 33 ms of a 30 Hz tick, because refresh()
    // is one of eight ticks and a spike is felt as a stall in the window, not as CPU.
    {
        // let it have a full take so the solver has real work to do
        for (int b = 0; b < int(10 * sr / BLK); ++b) {
            fillBlock(L.data(), R.data(), n, sr, BLK);
            core.processBlock(L.data(), R.data(), BLK);
        }
        core.refresh();
        double worst = 0.0, total = 0.0;
        for (int i = 0; i < 6; ++i) {
            for (int b = 0; b < 4; ++b) {
                fillBlock(L.data(), R.data(), n, sr, BLK);
                core.processBlock(L.data(), R.data(), BLK);
            }
            auto t0 = clk::now();
            core.refresh();
            const double ms = msSince(t0);
            worst = std::max(worst, ms);
            total += ms;
        }
        std::printf("  refresh():   mean %.2f ms, worst %.2f ms\n", total / 6.0, worst);
        // 4.5 ms, not 8: measured 2.71 ms now, 7.51 ms with the per-point rebuild put
        // back - the budget has to be between those two or it guards nothing.  A machine
        // 60 % slower than this one still passes; the defect it guards is 2.8x.
        ok(worst < 4.5, "one refresh fits inside a 30 Hz tick with room to spare (%.2f ms)", worst);
    }

    std::printf("\n===== %d passed, %d failed =====\n\n", gPass, gFail);
    return gFail ? 1 : 0;
}
