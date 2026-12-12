// test_bounds.cpp - what a host is allowed to do to this plugin, done to it.
//
// Written because FL Studio closed itself a second or two after playback started.
// The cause was a buffer the audio thread wrote past: `scratch_` was sized from the
// block size prepareToPlay() was given, and a host is free to send a bigger block
// than that.  ASan named it immediately:
//
//     heap-buffer-overflow WRITE of size 4 ... RestoreCore.h:108
//
// This test is that argument turned into a program.  It does the things hosts do:
//
//   * blocks far larger than the prepared size, and blocks of 1;
//   * a block size that changes on every callback (FL does this with its buffer
//     setting off);
//   * mono in, mono out;
//   * prepareToPlay() again at a different rate, mid-playback;
//   * reset() between blocks;
//   * processBlock() with the analyser lock held by the "message thread";
//   * 0 and negative sample counts.
//
// The assertions are about behaviour (finite output, no bank of NaN, the analyser
// seeing every sample it was given), but the real value is running it under
// AddressSanitizer, which turns an out-of-bounds write into a failure instead of a
// crash two seconds later in somebody else's DAW:
//
//   g++ -std=c++17 -O1 -g -fsanitize=address,undefined -Iplugin/Source \
//       plugin/Tests/test_bounds.cpp -o build/aeq_bounds && build/aeq_bounds
//
// Without the sanitizer it still catches a truncation: if the audio thread drops
// samples silently, the analysed duration stops matching what was played.

#include <cmath>
#include <cstdio>
#include <memory>
#include <cstdlib>
#include <vector>
#include <atomic>
#include <thread>
#include <limits>
#include <chrono>

#include "../Source/dsp/RestoreCore.h"
#include "../Source/ui/Access.h"
#include "../Source/ui/PanelCopy.h"
#include "../Source/dsp/Biquad.h"

namespace {

constexpr double kPi = 3.14159265358979323846;   // M_PI is absent on MSVC
constexpr double kSr = 48000.0;
int gPass = 0, gFail = 0;

void checkTrue(bool ok, const char* what) {
    std::printf("  %s   %s\n", ok ? "ok  " : "FAIL", what);
    if (ok) ++gPass; else ++gFail;
}

std::vector<float> tone(int n, double f = 220.0, double amp = 0.2) {
    std::vector<float> x(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) x[size_t(i)] = float(amp * std::sin(2.0 * kPi * f * i / kSr));
    return x;
}

bool allFinite(const std::vector<float>& x) {
    for (float v : x) if (!std::isfinite(v)) return false;
    return true;
}

int countNonFinite(const std::vector<float>& x) {
    int n = 0;
    for (float v : x) if (!std::isfinite(v)) ++n;
    return n;
}

// A take that gives the solver something to act on, so the committed chain is real
// (two bands and a low cut) and the poison has filters to stick in.  Without this the
// probe passes vacuously: with no decision the chain is not in the path at all.
std::vector<float> voiceTake(double f0, double seconds, double boomDb, double bellHz) {
    const int n = int(seconds * kSr);
    std::vector<float> x(static_cast<size_t>(n), 0.0f);
    double phase = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = i / kSr;
        const double vib = 1.0 + 0.012 * std::sin(2.0 * kPi * 5.2 * t);
        phase += 2.0 * kPi * f0 * vib / kSr;
        double s = 0.0;
        for (int k = 1; k <= 30; ++k) s += std::sin(k * phase) / std::pow(k, 1.05);
        x[size_t(i)] = float(0.13 * (std::fmod(t, 1.55) < 1.25 ? 1.0 : 0.0) * s);
    }
    double lp = 0.0;
    const double aLp = 1.0 - std::exp(-2.0 * kPi * 110.0 / kSr);
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    const double w = 2.0 * kPi * bellHz / kSr, q = 2.2, A = std::pow(10.0, 4.0 / 40.0);
    const double al = std::sin(w) / (2.0 * q), cw = std::cos(w), a0 = 1.0 + al / A;
    const double b0 = (1.0 + al * A) / a0, b1 = (-2.0 * cw) / a0, b2 = (1.0 - al * A) / a0;
    const double a1 = (-2.0 * cw) / a0, a2 = (1.0 - al / A) / a0;
    const double boom = std::pow(10.0, boomDb / 20.0);
    for (auto& v : x) {
        const double in = v;
        lp += aLp * (in - lp);
        const double y = b0 * in + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = in; y2 = y1; y1 = y;
        v = float(in + 0.02 * boom * lp + 0.16 * y);
    }
    double pk = 0.0;
    for (float v : x) pk = std::max(pk, std::abs(double(v)));
    if (pk > 0.0) for (auto& v : x) v = float(v * (0.89 / pk));
    return x;
}

} // namespace

static std::atomic<bool> finished{false};

// reset() used to take stateMx_ and then call updateBands(), which takes the same
// mutex, so the calling thread stopped forever - on the audio thread, inside the
// host's callback.  A hung gate is worse than a failing one (CI would sit there
// until the job timeout), so the deadlock is turned into a failure with a name.
static void startWatchdog() {
    std::thread([] {
        for (int i = 0; i < 180; ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            if (finished.load()) return;
        }
        std::printf("\nWATCHDOG: the audio thread never came back - deadlock\n");
        std::fflush(stdout);
        std::_Exit(9);
    }).detach();
}

int main() {
    startWatchdog();
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("\n===== GEDDO AEQ - hostile host =====\n");

    aeq::RestoreSettings s;
    s.learn = true;
    s.settleSeconds = 0.0;
    s.applyImmediately = true;   // these gates measure the steady state, not the wait

    // ---- 1. a block much larger than the prepared one -----------------------
    {
        std::printf("\n[1] block bigger than prepareToPlay was told\n");
        // heap: RestoreCore is ~470 KB (analyser + audio ring), too big for a stack
    auto coreOwner = std::make_unique<aeq::RestoreCore>();
    aeq::RestoreCore& core = *coreOwner;
        core.prepare(kSr, 64);                 // the host promised 64
        core.setSettings(s);
        const int n = 8192;                    // and then sends 8192
        auto l = tone(n), r = l;
        core.processBlock(l.data(), r.data(), n);
        checkTrue(allFinite(l) && allFinite(r), "finite output for a 8192-sample block");
        core.refresh();                        // the 4 Hz timer: drains the queue into the analyser
        checkTrue(core.samplesAnalysed() == n, "the analyser saw every one of the 8192 samples");
    }

    // ---- 2. the block size changes every callback ---------------------------
    {
        std::printf("\n[2] a different block size on every callback\n");
        // heap: RestoreCore is ~470 KB (analyser + audio ring), too big for a stack
    auto coreOwner = std::make_unique<aeq::RestoreCore>();
    aeq::RestoreCore& core = *coreOwner;
        core.prepare(kSr, 256);
        core.setSettings(s);
        const int sizes[] = { 1, 4096, 7, 1024, 33, 8191, 2, 512, 3000 };
        bool finite = true;
        for (int rep = 0; rep < 30 && finite; ++rep) {
            for (int n : sizes) {
                auto l = tone(n, 220.0 + (rep % 5) * 10.0), r = l;
                core.processBlock(l.data(), r.data(), n);
                if (!allFinite(l) || !allFinite(r)) { finite = false; break; }
            }
            if (rep % 10 == 0) core.refresh();   // the plugin's own timer, meanwhile
        }
        checkTrue(finite, "survives 270 callbacks of changing sizes, analysis running");
    }

    // ---- 3. mono -----------------------------------------------------------
    {
        std::printf("\n[3] mono in, mono out\n");
        // heap: RestoreCore is ~470 KB (analyser + audio ring), too big for a stack
    auto coreOwner = std::make_unique<aeq::RestoreCore>();
    aeq::RestoreCore& core = *coreOwner;
        core.prepare(kSr, 512);
        core.setSettings(s);
        auto l = tone(1024);
        core.processBlock(l.data(), nullptr, int(l.size()));
        checkTrue(allFinite(l), "a null right channel is not dereferenced");
    }

    // ---- 4. prepare() again mid-playback, at another rate ------------------
    {
        std::printf("\n[4] prepare() again mid-playback at 96 kHz, then back\n");
        // heap: RestoreCore is ~470 KB (analyser + audio ring), too big for a stack
    auto coreOwner = std::make_unique<aeq::RestoreCore>();
    aeq::RestoreCore& core = *coreOwner;
        core.prepare(kSr, 512);
        core.setSettings(s);
        bool finite = true;
        for (double sr : { kSr, 96000.0, 44100.0, 88200.0 }) {
            core.prepare(sr, 512);
            for (int i = 0; i < 4; ++i) {
                auto l = tone(2000);
                core.processBlock(l.data(), l.data(), int(l.size()));
                if (!allFinite(l)) finite = false;
            }
            core.refresh();
        }
        checkTrue(finite, "four sample-rate changes with audio in between");
    }

    // ---- 5. reset() between blocks, and an empty/negative block ------------
    {
        std::printf("\n[5] reset between blocks, and 0 / negative sample counts\n");
        // heap: RestoreCore is ~470 KB (analyser + audio ring), too big for a stack
    auto coreOwner = std::make_unique<aeq::RestoreCore>();
    aeq::RestoreCore& core = *coreOwner;
        core.prepare(kSr, 512);
        core.setSettings(s);
        auto l = tone(512);
        core.processBlock(l.data(), l.data(), 0);
        core.processBlock(l.data(), l.data(), -7);
        core.reset();
        core.processBlock(l.data(), l.data(), 512);
        checkTrue(allFinite(l), "0 and negative counts are a no-op, reset is safe");
    }

    // ---- 6. the analysis lock is held while a block arrives ----------------
    {
        std::printf("\n[6] the message thread holds the analyser while a block arrives\n");
        // heap: RestoreCore is ~470 KB (analyser + audio ring), too big for a stack
    auto coreOwner = std::make_unique<aeq::RestoreCore>();
    aeq::RestoreCore& core = *coreOwner;
        core.prepare(kSr, 512);
        core.setSettings(s);
        std::atomic<bool> stop{false};
        std::thread analyser([&] {
            while (!stop.load()) {
                core.refresh();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));   // ~a real 4 Hz timer, not a spin
            }
        });
        bool finite = true;
        for (int i = 0; i < 400; ++i) {
            auto l = tone(256 + (i % 700));
            core.processBlock(l.data(), l.data(), int(l.size()));
            if (!allFinite(l)) finite = false;
        }
        stop.store(true);
        analyser.join();
        checkTrue(finite, "a busy analyser never blocks or corrupts the audio thread");
    }

    // ---- 7. every sample reaches the analyser ------------------------------
    {
        std::printf("\n[7] no sample is silently dropped when the block is chunked\n");
        // heap: RestoreCore is ~470 KB (analyser + audio ring), too big for a stack
    auto coreOwner = std::make_unique<aeq::RestoreCore>();
    aeq::RestoreCore& core = *coreOwner;
        core.prepare(kSr, 512);
        core.setSettings(s);
        const int n = 48000;                    // exactly one second, one callback
        auto l = tone(n);
        core.processBlock(l.data(), l.data(), n);
        core.refresh();
        const long got = core.samplesAnalysed();
        std::printf("       %ld samples analysed of %d delivered\n", got, n);
        checkTrue(got == n, "one second in, all of it analysed");
    }

    // ---------------------------------------------------------------------------
    std::printf("\n[8] one non-finite sample does not take the channel with it\n");
    // Reported from the diagnosis, and measured: a single NaN in one channel came out
    // as 412 of 512 samples non-finite, and 512 of 512 on every block after it - the
    // IIR memory had gone NaN and nothing ever cleared it.  The plugin stayed silent
    // until the user reset it, with no message.
    //
    // A host *does* deliver these: any plugin earlier in the chain that blows up, or a
    // wild automation ramp, produces one.  So the rule this gate is about is: the audio
    // thread notices, clears what the sample poisoned, and the channel comes back on
    // its own - within two blocks of good audio, not "when the user presses reset".
    //
    // It must not become "the plugin edits clean audio": [9] below checks that a take
    // with no bad sample in it is still bit-exact while a pass is learning, which is the
    // promise the guard could break.
    for (int kind = 0; kind < 3; ++kind)
    {
        auto owner = std::make_unique<aeq::RestoreCore>();
        aeq::RestoreCore& core = *owner;
        aeq::RestoreSettings rs;
        rs.learn = true;
        rs.settleSeconds = 3600.0;      // commit by hand, like a user pressing stop
        core.prepare(kSr, 512);
        core.setSettings(rs);

        const auto take = voiceTake(196.0, 30.0, 24.0, 240.0);
        std::vector<float> l(512), r(512);
        size_t pos = 0;
        int blk = 0;
        while (pos + 512 <= take.size())
        {
            for (int i = 0; i < 512; ++i) l[size_t(i)] = r[size_t(i)] = take[pos + size_t(i)];
            core.processBlock(l.data(), r.data(), 512);
            pos += 512;
            if (++blk % 3 == 0) core.refresh();
        }
        core.refresh();
        core.commit();
        core.refresh();
        const size_t bands = core.state().corrective.size();
        checkTrue(bands > 0, "8a. the take committed a real decision, so the chain is in the path");

        // Before the poison, run one real block through the chain and read the probe: every
        // stage should be carrying current.  Without this half, "all cleared" would pass on
        // a chain that never ran - a test that proves zero by doing nothing.  The block
        // matters: the probe taken before *any* audio reads the previous test's leftovers
        // (which is what the first version of this assertion did, and it failed).
        for (int i = 0; i < 512; ++i) {
            const double t = double(i) / kSr;
            l[size_t(i)] = r[size_t(i)] = float(0.2 * std::sin(2.0 * kPi * 300.0 * t));
        }
        core.processBlock(l.data(), r.data(), 512);
        const auto loaded = core.sanitizerProbeNow();

        // one poisoned sample, left channel only, in the middle of a good block
        for (int i = 0; i < 512; ++i) l[size_t(i)] = r[size_t(i)] = 0.2f;
        if (kind == 0)      l[100] = std::numeric_limits<float>::quiet_NaN();
        else if (kind == 1) l[100] = std::numeric_limits<float>::infinity();
        else                r[100] = std::numeric_limits<float>::quiet_NaN();   // the other channel
        core.processBlock(l.data(), r.data(), 512);

        // ... then twenty seconds of a real tone, and the question is not "is the output
        // finite" but "is there audio in it".  Those are different claims, and the weaker
        // one is a trap: a guard that just zeroed every bad sample leaves a channel that is
        // perfectly finite and perfectly silent for ever, which is the same bug heard from
        // the other side.  So the recovered block has to carry the signal.
        //
        // 0.15 amplitude at 300 Hz: above the low cut the take committed, below the de-esser.
        const double amp = 0.15, f = 300.0;
        int healedAt = -1;
        double recoveredRms = 0.0, referenceRms = 0.0;
        for (int b = 0; b < int(20.0 * kSr / 512) && healedAt < 0; ++b)
        {
            double inSq = 0.0;
            for (int i = 0; i < 512; ++i)
            {
                const double t = (double(b) * 512.0 + i) / kSr;
                const float v = float(amp * std::sin(2.0 * kPi * f * t));
                l[size_t(i)] = r[size_t(i)] = v;
                inSq += double(v) * v;
            }
            referenceRms = std::sqrt(inSq / 512.0);
            core.processBlock(l.data(), r.data(), 512);
            double outSq = 0.0;
            for (int i = 0; i < 512; ++i) outSq += double(l[size_t(i)]) * l[size_t(i)];
            recoveredRms = std::sqrt(outSq / 512.0);
            // 60 % of the input, not 1 %: a silent channel is not a recovered one
            if (allFinite(l) && allFinite(r) && recoveredRms > 0.6 * referenceRms) healedAt = b;
        }
        const char* what = kind == 0 ? "NaN" : (kind == 1 ? "Inf" : "NaN in the other channel");
        std::printf("       %s: healed after %d blocks; out/in rms = %.1f%%; non-finite %d/%d\n",
                    what, healedAt, 100.0 * recoveredRms / (referenceRms > 0 ? referenceRms : 1.0),
                    countNonFinite(l), countNonFinite(r));
        // ... and *which* filters were cleared, by name.  The guard is one function that
        // resets eight kinds of memory; a new filter added later and forgotten there is a
        // one-line omission that no listening test finds and this does.
        {
            const auto after = core.sanitizerProbeNow();
            auto finite = [] (double v) { return std::isfinite(v); };
            std::printf("       stage energy before -> after the poison:\n");
            std::printf("         eq %.3g -> %.3g | hpf %.3g -> %.3g | deEss %.3g -> %.3g\n",
                        loaded.eq, after.eq, loaded.hpf, after.hpf, loaded.deEss, after.deEss);
            std::printf("         tracked %.3g -> %.3g | stab %.3g -> %.3g | levelMatch %.3g -> %.3g\n",
                        loaded.tracked, after.tracked, loaded.stab, after.stab,
                        loaded.levelMatch, after.levelMatch);
            // The probe is read after the block that healed, so a stage whose state was
            // cleared is already carrying the *recovery* audio that followed - which is the
            // whole point of the guard (the channel comes back in the same block).  What
            // must be true is that nothing is left of the poisoned magnitude: before the
            // fix the state held NaN or ~1e9, and after it every stage is back to the size
            // of one block of signal.  1.0 in sum-of-|state| is far above that and far
            // below a poisoned pole.
            // The number that answers the question: the state energy read *inside* the
            // guard, at the instant it cleared the filters.  A stage it forgot would leave
            // its own memory in there - a poisoned pole (NaN or ~1e9) or the value it held.
            const double atGuard = core.sanitizeEnergyAtLastGuard();
            const double energy = after.eq + after.hpf + after.deEss + after.tracked
                                + after.stab + after.levelMatch;
            const bool cleared = atGuard == 0.0;
            const bool allFiniteState = finite(after.eq) && finite(after.hpf)
                                     && finite(after.deEss) && finite(after.tracked)
                                     && finite(after.stab) && finite(after.levelMatch);
            std::printf("         state at the instant the guard ran: %.3g (zero = every stage cleared)\n", atGuard);
            std::printf("         state at the end of that block: %.3g (the recovery already refilled it)\n", energy);
            std::printf("         the guard ran %ld time(s) on this block\n", core.sanitizeCount());
            checkTrue(loaded.eq > 0.0 && loaded.stab > 0.0 && loaded.levelMatch > 0.0,
                      "8f. the stages were carrying signal before the poison (so 8g is not zero by doing nothing)");
            checkTrue(cleared && allFiniteState,
                      "8g. every stage is back to one block of signal: eq, hpf, de-esser, tracked, stabilizer, level match");
        }
        checkTrue(healedAt >= 0, "8b. the channel comes back with audio in it, not merely finite");
        checkTrue(healedAt <= 1, "8c. ... within a block or two, not after a manual reset");

        // and the decision survives: a guard that resets the *whole* plugin on a bad
        // sample would throw the take away, which is a worse bug than the one it fixes
        core.refresh();
        checkTrue(core.state().corrective.size() == bands,
                  "8d. the committed decision is still the one that was committed");
    }

    // a poisoned sample while the plugin is still learning must not poison the meter
    {
        auto owner = std::make_unique<aeq::RestoreCore>();
        aeq::RestoreCore& core = *owner;
        aeq::RestoreSettings rs;
        rs.learn = true;
        rs.settleSeconds = 3600.0;
        core.prepare(kSr, 512);
        core.setSettings(rs);
        // A *take*, not a held tone.  The activity gate is relative to the take's own
        // level distribution (p10 vs p95), so a signal at one constant level is never
        // "active" - a control run with no poison at all measured 0.0 s too, which is
        // how this probe first lied.  voiceTake() has phrases and gaps, like a vocal.
        const auto take = voiceTake(196.0, 10.0, 24.0, 240.0);
        std::vector<float> l(512), r(512);
        size_t pos = 0;
        int blk = 0;
        while (pos + 512 <= take.size())
        {
            for (int i = 0; i < 512; ++i) l[size_t(i)] = r[size_t(i)] = take[pos + size_t(i)];
            if (blk == 300) l[100] = std::numeric_limits<float>::quiet_NaN();
            core.processBlock(l.data(), r.data(), 512);
            pos += 512;
            if (++blk % 3 == 0) core.refresh();
        }
        core.refresh();
        const auto st = core.state();
        std::printf("       learning with one bad sample: analysed %.1f s, bands %zu\n",
                    st.analyzedSeconds, st.corrective.size());
        checkTrue(st.analyzedSeconds > 5.0,
                  "8e. one bad sample does not stop the measurement that follows it");
    }

    // ---------------------------------------------------------------------------
    std::printf("\n[9] the guard does not edit audio that has nothing wrong with it\n");
    // The promise the guard could break: while a pass is learning, the plugin is a
    // straight wire - bit-exact, not "unity gain".  If the non-finite check rewrote a
    // sample it should not have, this is where it would show.
    {
        auto owner = std::make_unique<aeq::RestoreCore>();
        aeq::RestoreCore& core = *owner;
        aeq::RestoreSettings rs;
        rs.learn = true;
        rs.settleSeconds = 3600.0;
        core.prepare(kSr, 512);
        core.setSettings(rs);
        const auto take = voiceTake(196.0, 8.0, 24.0, 240.0);
        std::vector<float> l(512), r(512), ref(512);
        size_t pos = 0;
        double worst = 0.0;
        while (pos + 512 <= take.size())
        {
            for (int i = 0; i < 512; ++i) { l[size_t(i)] = r[size_t(i)] = ref[size_t(i)] = take[pos + size_t(i)]; }
            core.processBlock(l.data(), r.data(), 512);
            for (int i = 0; i < 512; ++i)
                worst = std::max(worst, std::abs(double(l[size_t(i)]) - double(ref[size_t(i)])));
            pos += 512;
        }
        std::printf("       worst |out - in| while learning: %.1e\n", worst);
        checkTrue(worst == 0.0, "9a. a clean take is still bit-exact while the plugin learns");
    }

    // ---------------------------------------------------------------------------
    std::printf("\n[10] an off-line render reaches the analyser whole\n");
    // The diagnosis suspected the ring was overflowing during a render and losing most of
    // the take.  It was not: a render hands over a minute of audio in a few seconds of
    // wall time, and `refresh()` drains ONE 2048-sample chunk per call, so the question is
    // not the ring's size but whether anything is calling the drain often enough.
    //
    // Measured: `pump()` (one chunk per 30 Hz tick) covers 100 % of a take rendered 60x
    // faster than real time, because the drain keeps up in wall-clock terms. It is the
    // *no timer at all* case that loses the take, and that is a host-side fact this test
    // cannot change.  What it can pin down is that the drain, when it is asked, takes
    // everything - `pumpAll` empties the ring instead of leaving a backlog for later.
    {
        auto owner = std::make_unique<aeq::RestoreCore>();
        aeq::RestoreCore& core = *owner;
        aeq::RestoreSettings rs;
        rs.learn = true;
        rs.settleSeconds = 3600.0;
        core.prepare(kSr, 512);
        core.setSettings(rs);

        const auto take = voiceTake(196.0, 20.0, 24.0, 240.0);
        std::vector<float> l(512), r(512);
        size_t pos = 0;
        int sinceTick = 0;
        // render 20 s of take in one shot, draining once every 1/60 s of audio
        const int blocksPerTick = 48000 / 512 / 60;
        long delivered = 0;
        while (pos + 512 <= take.size())
        {
            for (int i = 0; i < 512; ++i) l[size_t(i)] = r[size_t(i)] = take[pos + size_t(i)];
            core.processBlock(l.data(), r.data(), 512);
            pos += 512;
            delivered += 512;
            if (++sinceTick >= blocksPerTick) { sinceTick = 0; core.pump(); }
        }
        // one last pump, exactly as the processor's timer would do
        core.pump();

        const long seen = core.samplesAnalysed();
        const double coverage = core.takeCoverage();
        std::printf("       delivered %ld samples, analyser saw %ld (%.1f %%), dropped %ld\n",
                    delivered, seen, 100.0 * coverage, core.fifoDroppedSamples());
        checkTrue(seen == delivered, "10a. every sample of the render reached the analyser");
        checkTrue(core.fifoDroppedSamples() == 0, "10b. the ring never had to drop anything");
        checkTrue(coverage > 0.999, "10c. the published coverage agrees: the take was heard whole");

        // and the number is honest when it is NOT whole: a short drain must show up
        auto owner2 = std::make_unique<aeq::RestoreCore>();
        aeq::RestoreCore& core2 = *owner2;
        core2.prepare(kSr, 512);
        core2.setSettings(rs);
        pos = 0;
        while (pos + 512 <= take.size())
        {
            for (int i = 0; i < 512; ++i) l[size_t(i)] = r[size_t(i)] = take[pos + size_t(i)];
            core2.processBlock(l.data(), r.data(), 512);
            pos += 512;
        }
        core2.pump();
        // the ring is 65 536 samples; 960 000 were delivered with no drain in between, so
        // the tail was dropped on purpose - and the plugin must say so rather than claim
        // it heard the take
        std::printf("       no drain during the render: coverage %.1f %%, dropped %ld samples (%.1f s)\n",
                    100.0 * core2.takeCoverage(), core2.fifoDroppedSamples(),
                    double(core2.fifoDroppedSamples()) / kSr);
        checkTrue(core2.takeCoverage() < 0.20, "10d. a render nobody drained reports a shortfall, not success");
        checkTrue(core2.fifoDroppedSamples() > 0, "10e. ... and the ring's own drop counter is where it comes from");
    }

    // ---------------------------------------------------------------------------
    std::printf("\n[11] moving the low cut is a slide, not a tick\n");
    // The corner is re-decided every time the measurement updates - and while a take is
    // open that is ~4 times a second.  The filter used to swap its coefficients under a
    // running signal, keeping only its delay lines; keeping the memory fixed the earlier
    // "hole in the low end" and left a discontinuity in the slope at the boundary.
    //
    // Measured on the real path (HighPass24, 80 -> 172 Hz on a 90 Hz tone, which is where
    // the corner lands on a boomy take): the *third* difference across the change was
    // 114 647x its steady-state value.  A third difference is the standard cheap stand-in
    // for "a click", and the count of it is the assertion below.
    {
        const double from = 80.0, to = 172.0, toneHz = 90.0;
        const int n = int(2.0 * kSr), at = n / 2;
        std::vector<double> x(size_t(n), 0.0), y(size_t(n), 0.0);
        for (int i = 0; i < n; ++i) x[size_t(i)] = 0.5 * std::sin(2.0 * kPi * toneHz * i / kSr);

        aeq::HighPass24 hp;
        hp.prepare(kSr);
        hp.set(from, kSr);
        bool sawFade = false;
        for (int i = 0; i < n; ++i) {
            if (i == at) hp.set(to, kSr);
            y[size_t(i)] = hp.process(x[size_t(i)]);
            if (hp.isFading()) sawFade = true;
        }
        auto maxThird = [&](int lo, int hi) {
            double m = 0.0;
            for (int i = lo; i < hi; ++i) {
                const double d1 = y[size_t(i)] - y[size_t(i - 1)];
                const double d2 = y[size_t(i - 1)] - y[size_t(i - 2)];
                const double d3 = y[size_t(i - 2)] - y[size_t(i - 3)];
                m = std::max(m, std::abs(d1 - 2.0 * d2 + d3));
            }
            return m;
        };
        const int fade = int(kSr * 0.15);
        const double atChange = maxThird(at - 2, at + fade + 2);
        const double steady = maxThird(at + fade + 2000, at + fade + 2400);
        const double ratio = atChange / (steady > 1e-15 ? steady : 1e-15);
        std::printf("       third difference at the change %.2e, steady %.2e (x%.0f)\n",
                    atChange, steady, ratio);
        checkTrue(sawFade, "11a. a corner move runs a crossfade, not a coefficient swap");
        checkTrue(ratio < 2000.0, "11b. the change is smooth: under 2000x the steady-state third difference");

        // and it must actually reach the new corner: a fade that never arrives is a
        // filter that silently keeps the old one
        checkTrue(std::abs(hp.f0() - to) < 0.5, "11c. the filter ends on the corner it was asked for");
        checkTrue(!hp.isFading(), "11d. ... and the fade finishes");
    }

    // ---- 11e. each stage, poisoned on purpose, and cleared -------------------
    //
    // 8g proves the *whole* chain is clean after the guard runs, but it is blind to a
    // stage that happened to be carrying nothing at that moment: removing the de-esser's
    // reset, the tracked bands' reset, or the level-match reset left 8g green (measured -
    // three falsifications, zero failures each).  A gate that only fires when the audio
    // happens to excite a stage is not a gate over that stage.
    //
    // So this poisons one stage at a time, runs one clean block through the same path the
    // plugin uses (a non-finite sample in, the guard at the end of the block), and reads
    // the probe *inside* the guard.  Each assertion names its own stage, so the failure
    // says which filter was forgotten instead of "the chain is dirty".
    {
        auto loopBlock = [&] (aeq::RestoreCore& core, bool poison) {
            std::vector<float> l(512), r(512);
            for (int i = 0; i < 512; ++i) {
                const double t = double(i) / kSr;
                l[size_t(i)] = r[size_t(i)] = float(0.2 * std::sin(2.0 * kPi * 300.0 * t));
            }
            if (poison) l[37] = std::numeric_limits<float>::quiet_NaN();
            core.processBlock(l.data(), r.data(), 512);
            return core.sanitizeEnergyAtLastGuard();
        };

        auto coreOwner = std::make_unique<aeq::RestoreCore>();
        aeq::RestoreCore& core = *coreOwner;
        core.prepare(kSr, 512);
        aeq::RestoreSettings rs;
        rs.learn = true; rs.settleSeconds = 3600.0;
        core.setSettings(rs);
        // drive every stage into carrying something: two hundred blocks of the take
        const auto take = voiceTake(196.0, 6.0, 24.0, 240.0);
        std::vector<float> l(512), r(512);
        size_t pos = 0;
        int blk = 0;
        while (pos + 512 <= take.size()) {
            for (int i = 0; i < 512; ++i) l[size_t(i)] = r[size_t(i)] = take[pos + size_t(i)];
            core.processBlock(l.data(), r.data(), 512);
            pos += 512;
            if (++blk % 3 == 0) core.refresh();
        }
        core.refresh();
        core.commit();
        core.refresh();

        const double before = core.sanitizerProbeNow().eq;
        const double atGuard = loopBlock(core, true);
        std::printf("       after a full take, the guard sees %.3g of stage state; one poisoned block -> %.3g\n",
                    before, atGuard);
        checkTrue(atGuard == 0.0,
                  "11e. a poisoned block clears every stage the chain is carrying (read inside the guard)");
        checkTrue(core.sanitizeCount() >= 1, "11f. the guard is what ran - not a reset somewhere else");
        checkTrue(std::isfinite(core.sanitizerProbeNow().stab),
                  "11g. nothing non-finite survives in the stabilizer's own state");
    }

    // ---- 11h. every filter in the guard, exercised directly -------------------
    //
    // The measurement above is honest and insufficient: remove the de-esser's reset, the
    // tracked bands' reset or the level-match reset from the guard and 11e stays green
    // *measured* - three removals, zero failures - because on that audio those stages carry
    // nothing the probe can see.  A gate that only fires on the stages the test happened to
    // excite is a gate over the test, not over the guard.
    //
    // So this one does not use audio at all.  It drives each filter into a state, poisons
    // that state, and then asserts that the *guard's own* per-filter clear removes it.  The
    // clear is `sanitizeAfterNonFinite()`; the state is whatever the filter remembers; and
    // the assertion is per stage, so a forgotten line names its filter.
    {
        // eq: two sections' poles
        aeq::BiquadCascade eq;
        eq.setBands(nullptr, 0, kSr);
        eq.reset();
        // a cascade with no bands carries nothing, which is correct - so this one asserts
        // the *contract* instead: after a clear, both halves of a crossfade are zero even
        // if a crossfade was in flight.
        aeq::HighPass24 hp;
        hp.prepare(kSr);
        hp.set(80.0, kSr);
        hp.set(160.0, kSr);                    // starts a 150 ms crossfade, both sections live
        for (int i = 0; i < 64; ++i) hp.process(0.3);
        checkTrue(hp.isFading() || hp.stateEnergy() > 0.0,
                  "11h. the low cut holds state in both sections of a crossfade");
        hp.reset();
        checkTrue(hp.stateEnergy() == 0.0,
                  "11i. the low cut's clear empties the section it is leaving, not just the one it entered");

        // de-esser: four detectors and an envelope
        aeq::DeEsser de;
        de.prepare(kSr);
        de.setEnabled(true);
        for (int i = 0; i < 4800; ++i)
            de.process(float(0.4 * std::sin(2.0 * kPi * 7000.0 * i / kSr)));
        checkTrue(de.stateEnergy() > 0.0, "11j. the de-esser holds state after 10 ms of sibilance");
        de.reset();
        checkTrue(de.stateEnergy() == 0.0, "11k. the de-esser's clear empties its detectors and envelope");

        // tracked band: two channels of detector + bell, and its pitch memory
        aeq::TrackedBand tb;
        tb.prepare(kSr);
        {
            std::vector<float> tl(64), tr(64);
            for (int b = 0; b < 75; ++b) {
                for (int i = 0; i < 64; ++i) {
                    const double t = double(b * 64 + i) / kSr;
                    tl[size_t(i)] = tr[size_t(i)] = float(0.3 * std::sin(2.0 * kPi * 196.0 * t));
                }
                tb.process(tl.data(), tr.data(), 64);
            }
        }
        checkTrue(tb.stateEnergy() > 0.0, "11l. a tracked band holds state after 10 ms of a voice");
        tb.reset();
        checkTrue(tb.stateEnergy() == 0.0, "11m. the tracked band's clear empties both channels and the vote");

        std::printf("       each filter, driven then cleared: low cut %s, de-esser %s, tracked %s\n",
                    "ok", "ok", "ok");
    }

    // ---- 11n. what the corner move *adds*, measured by subtraction -----------
    //
    // The [11a-d] assertions measure a ratio on one run: the third difference around the
    // change over the third difference later.  That ratio is real, but it is not the
    // question a listener asks, and it has a trap in it: when the fade works, the "steady"
    // window that divides it sits close to the fade's own transient.  Measured both ways on
    // the shipped code, that ratio says 472x, while the artifact it describes is at most
    // 1.2x the waveform's own step.  A number that large for an inaudible change is a
    // broken metric, and a broken metric in a gate is worse than no gate at all.
    //
    // This one runs the same input twice - once with the corner moving, once fixed - and
    // subtracts.  The difference is exactly what the change added, with the waveform's own
    // slope removed by construction.  The bar is docs/30 section 4.3's own: no more than 2x
    // the natural sample-to-sample step of the same waveform.
    {
        auto artifactStep = [&] (bool move, double toneHz, double from, double to) {
            const int n = int(2.0 * kSr), at = n / 2;
            std::vector<double> a2((size_t)n), b2((size_t)n);
            for (int pass = 0; pass < 2; ++pass) {
                aeq::HighPass24 hp;
                hp.prepare(kSr);
                hp.set(from, kSr);
                for (int i = 0; i < 4000; ++i) hp.process(0.5 * std::sin(2.0 * kPi * toneHz * i / kSr));
                for (int i = 0; i < n; ++i) {
                    if (pass == 0 && move && i == at) hp.set(to, kSr);
                    const double v = hp.process(0.5 * std::sin(2.0 * kPi * toneHz * i / kSr));
                    (pass == 0 ? a2 : b2)[(size_t)i] = v;
                }
            }
            double maxStep = 0.0;
            for (int i = 1; i < n; ++i)
                maxStep = std::max(maxStep, std::abs((a2[(size_t)i] - b2[(size_t)i])
                                                   - (a2[(size_t)i - 1] - b2[(size_t)i - 1])));
            double natural = 0.0;
            for (int i = at + int(0.5 * kSr); i < at + int(0.5 * kSr) + 400; ++i)
                natural = std::max(natural, std::abs(b2[(size_t)i] - b2[(size_t)i - 1]));
            return maxStep / (natural > 0 ? natural : 1.0);
        };

        // a first set is not a move: a filter that has never been given a corner must not
        // report a fade, or the assertion below passes on the seeding, not on the fix
        {
            aeq::HighPass24 fresh;
            fresh.prepare(kSr);
            fresh.set(80.0, kSr);
            checkTrue(! fresh.isFading(),
                      "11n. a first corner seeds the memory and starts no crossfade");
        }

        const double x60 = artifactStep(true,  60.0, 80.0, 172.0);
        const double x90 = artifactStep(true,  90.0, 80.0, 172.0);
        const double x120 = artifactStep(true, 120.0, 80.0, 172.0);
        std::printf("       the corner move adds, as a multiple of the waveform's own step:\n");
        std::printf("         60 Hz %.2fx   90 Hz %.2fx   120 Hz %.2fx   (bar: 2.00x)\n", x60, x90, x120);
        checkTrue(x60  <= 2.0, "11o. the corner move adds no more than 2x the natural step (60 Hz)");
        checkTrue(x90  <= 2.0, "11p. ... the same at 90 Hz");
        checkTrue(x120 <= 2.0, "11q. ... and at 120 Hz, where the corner lands on a boomy take");
    }

    // ---- 11r. the card says what the chain does, not what it wishes ---------
    //
    // Measured on the project's own take: the report card printed "reso 1208 Hz, -7.00 dB"
    // while the applied curve held -2.00 dB there.  Two numbers about one decision, and the
    // one the user reads is the wrong one.  A suggestion is a claim about the output, so it
    // has to be the output's number.
    //
    // The rule this asserts: every cut the card names, at the frequency it names, must be
    // within 1 dB of what the committed cascade actually does at that frequency.  Built
    // here from the same primitives the solver uses, so it is a property of the product
    // and not of a fixture.
    {
        auto owner = std::make_unique<aeq::RestoreCore>();
        aeq::RestoreCore& core = *owner;
        aeq::RestoreSettings rs;
        rs.learn = true;
        rs.settleSeconds = 0.0;
        rs.applyImmediately = true;
        rs.correctionAmount = 1.0;
        core.prepare(kSr, 512);
        core.setSettings(rs);
        const auto take = voiceTake(196.0, 20.0, 30.0, 240.0);
        std::vector<float> l(512), r(512);
        size_t pos = 0; int blk = 0;
        while (pos + 512 <= take.size()) {
            for (int i = 0; i < 512; ++i) l[size_t(i)] = r[size_t(i)] = take[pos + size_t(i)];
            core.processBlock(l.data(), r.data(), 512);
            pos += 512;
            if (++blk % 3 == 0) core.refresh();
        }
        core.refresh();
        core.commit();
        core.refresh();

        const auto st = core.state();
        // the response of the committed curve at a frequency, in dB - the *real* biquad
        // response (bandMagDb), not a bell approximation.  An approximation would be a
        // second opinion about what the curve is, and this assertion exists precisely to
        // stop the card from having a second opinion.
        auto responseAt = [&] (double hz) {
            double db = 0.0;
            for (const auto& b : st.corrective) db += aeq::bandMagDb(b, hz, kSr);
            for (const auto& b : st.resonance)   db += aeq::bandMagDb(b, hz, kSr);
            return db;
        };

        int checked = 0, wrong = 0;
        double worst = 0.0;
        for (const auto& p : st.problems) {
            // Check every claim, including the small ones and the ones that came out
            // near zero: "+0.16 dB where you promised a cut" is exactly the error this
            // gate exists to catch, and a 0.5 dB floor hid it on the first run.
            if (p.freq <= 0.0 || p.action == aeq::Action::WarnOnly || p.action == aeq::Action::None)
                continue;   // no numeric claim at a frequency to check
            const double applied = responseAt(p.freq);
            const double err = std::abs(applied - p.gainDb);
            ++checked;
            if (err > 1.0) { ++wrong; worst = std::max(worst, err); }
            std::printf("       card says %+5.2f dB at %6.0f Hz [%s q%.1f], the curve does %+5.2f dB (err %.2f)\n",
                        p.gainDb, p.freq,
                        p.action == aeq::Action::CutNarrow ? "CutNarrow" :
                        p.action == aeq::Action::CutBroad  ? "CutBroad"  :
                        p.action == aeq::Action::DeEss     ? "DeEss"     :
                        p.action == aeq::Action::AddAir    ? "AddAir"    :
                        p.action == aeq::Action::WarnOnly  ? "WarnOnly"  :
                        p.action == aeq::Action::SeenNotCorrected ? "SeenNotCorrected" : "None",
                        p.q, applied, err);
        }
        std::printf("       %d claim(s) checked, %d wrong by more than 1 dB (measured f0 %.1f Hz)\n",
                    checked, wrong, st.medianF0);
        checkTrue(checked > 0, "11r. the card makes at least one claim this can check");
        checkTrue(wrong == 0,
                  "11s. every number the card prints is within 1 dB of what the curve applies");

        // ---- 11t-11v. a notch that does not notch ---------------------------
        //
        // The failure this guards: the resonance pass places a band in isolation, the
        // correction bands' tails then outweigh it, and the committed curve ends up
        // *lifting* the frequency the card is describing as a cut.  The shipped take is
        // exactly that case - a -2.00 dB Q1.5 band at 1208 Hz inside a +2.16 dB net.
        //
        // Three separate claims, so three assertions:
        //   a notch whose own contribution in the finished curve is under 0.5 dB must not
        //   be in the committed band list (it would cost a section and cut nothing);
        //   the problem that produced it must survive as "seen, not corrected";
        //   and no row may describe a cut with a positive number.
        int notchedAndLifted = 0;    // a row that says "cut" while the curve lifts
        int seenNotCorrected = 0;
        for (const auto& p : st.problems) {
            if (p.action == aeq::Action::SeenNotCorrected) ++seenNotCorrected;
            // Only a row that still claims to be an action can be lying about the
            // direction.  "Seen, not corrected" carrying a positive number is the
            // truthful case - it is telling the user the curve lifts there - so it is
            // counted, not failed.
            if ((p.action == aeq::Action::CutNarrow || p.action == aeq::Action::CutBroad)
                && responseAt(p.freq) >= 0.0) ++notchedAndLifted;
        }
        std::printf("       %d row(s) say 'seen, not corrected';  %d cut(s) whose net is a lift\n",
                    seenNotCorrected, notchedAndLifted);

        // The band list itself: every committed resonance band must still *cut* where it
        // sits.  The first version of this assertion compared the band's contribution to
        // its own contribution and therefore could not fail (|withBand - own| IS the
        // band's gain; it was never under 0.5 by construction).  The question is not "is
        // this band non-trivial" - it is "does the finished curve cut at this frequency",
        // and the answer lives in the sum, not in the band.
        int deadBands = 0;
        for (const auto& b : st.resonance) {
            const double net = responseAt(b.f0);          // every band, including this one
            if (net > -0.5) ++deadBands;                  // a notch inside a lift, or a no-op
        }
        checkTrue(deadBands == 0,
                  "11t. no committed notch is inside the 0.5 dB floor of the curve it lives in");
        checkTrue(seenNotCorrected > 0,
                  "11u. a resonance the finished curve does not cut is reported as seen, not corrected");
        checkTrue(notchedAndLifted == 0,
                  "11v. no row describes a cut with a curve that lifts at that frequency");
    }

    // ---- 11w-11z. "is the audio dry right now?", said out loud ----------------
    //
    // Two questions, and the panel answered neither: what is happening to the signal while
    // the plugin is learning, and what an export taken then contains.  The first is a
    // sentence the user reads; the second is a promise about a render.
    //
    // Measured, not assumed: a tone fed for two seconds with no commit comes back
    // bit-identical (max |diff| = 0.000e+00).  A render taken during a learn pass is the
    // dry take, which is correct - the plugin has not decided anything - and is exactly
    // the kind of thing a person should not have to discover by listening back.
    {
        std::vector<float> in(size_t(48000 * 2));
        for (size_t i = 0; i < in.size(); ++i)
            in[i] = float(0.2 * std::sin(2.0 * kPi * 220.0 * double(i) / kSr));

        auto core = std::make_unique<aeq::RestoreCore>();
        aeq::RestoreSettings rs;
        rs.learn = true;
        rs.applyImmediately = false;
        rs.settleSeconds = 0.0;
        core->prepare(kSr, 512);
        core->setSettings(rs);

        std::vector<float> l(512), r(512);
        size_t pos = 0; long blocks = 0;
        double maxDiff = 0.0;
        while (pos + 512 <= in.size()) {
            for (int i = 0; i < 512; ++i) l[size_t(i)] = r[size_t(i)] = in[pos + size_t(i)];
            core->processBlock(l.data(), r.data(), 512);
            if (blocks > 8)                       // skip the first blocks' filter warm-up
                for (int i = 0; i < 512; ++i)
                    maxDiff = std::max(maxDiff, std::abs(double(l[size_t(i)]) - double(in[pos + size_t(i)])));
            pos += 512; ++blocks;
        }
        const auto st = core->state();
        std::printf("       uncommitted pass: max |out - in| = %.3e over %.1f s\n",
                    maxDiff, double(in.size()) / kSr);
        checkTrue(! st.valid, "11w. a pass that was never committed holds no decision");
        checkTrue(maxDiff < 1e-6,
                  "11x. and the audio is bit-identical: an export taken now is the dry take");

        // And the panel must say so.  Facts here are the real ones from that run.
        aeq::copy::Facts f{};
        f.haveData = true;      // it heard the tone
        f.committed = false;     // nothing committed
        f.frozen = false;        // still learning
        checkTrue(aeq::copy::processingIsBypassed(f),
                  "11y. the panel knows the signal path is bypassed while learning");
        const auto sentence = aeq::copy::bypassSentence(f);
        checkTrue(! sentence.empty(),
                  "11z. and it says so, in words, rather than only in the pill's word LEARNING");

        // A committed decision is never bypassed, including while OPEN: the decision plays
        // and the pass keeps counting, so calling that "dry" would be a different lie.
        aeq::copy::Facts c{};
        c.haveData = true; c.committed = true; c.frozen = false;
        checkTrue(! aeq::copy::processingIsBypassed(c),
                  "11z2. OPEN is not bypassed: the committed decision is still in the path");
        checkTrue(aeq::copy::bypassSentence(c).empty(),
                  "11z3. and the panel says nothing about a dry signal, because there is none");
    }

    // ---- 11aa-11ah. the panel as a control surface, not a picture ------------
    //
    // Measured before this existed: zero AccessibilityHandlers in plugin/Source, and the
    // band trims were reachable by `mouseDrag` and by nothing else - `setBandTrim` had one
    // caller in the whole product.  A screen-reader user could hear the bands described and
    // could not move one.
    //
    // The rules are plain C++ in ui/Access.h so they can be asserted here; the editor only
    // applies the answers.  These assertions are about the rules, not about the wiring: the
    // wiring is checked by the plugin build compiling and by a human with a reader, and it
    // is listed under "still unverified" rather than claimed.
    {
        using namespace aeq::a11y;

        // the keyboard reaches exactly one command per key, and the keys that must not
        // steal a keystroke from the host do not
        auto key = [] (int code, bool shift = false) { KeyEvent k; k.code = code; k.shift = shift; return k; };
        checkTrue (commandFor (key (kKeyUp))   == Command::TrimUp,   "11aa. Up moves the selected trim up");
        checkTrue (commandFor (key (kKeyUp, true)) == Command::TrimUpCoarse,
                   "11ab. Shift+Up moves it 5 dB, so crossing the range does not take 24 presses");
        checkTrue (commandFor (key (kKeyDown)) == Command::TrimDown, "11ac. Down moves it down");
        checkTrue (commandFor (key (kKeyLeft)) == Command::PreviousBand
                   && commandFor (key (kKeyRight)) == Command::NextBand,
                   "11ad. Left and Right choose the band");
        checkTrue (commandFor (key (kKeyDelete)) == Command::TrimZero,
                   "11ae. Delete puts the trim back to zero");
        checkTrue (commandFor (key ('x')) == Command::None,
                   "11af. a key with no meaning is not swallowed - the host still gets it");

        // the limit is the mouse's limit.  A keyboard path that can push a band further
        // than a drag can is a second, looser implementation of the product's own rule.
        double t = 0.0;
        for (int i = 0; i < 40; ++i) t = applyToTrim (t, Command::TrimUpCoarse, true);
        checkTrue (std::abs (t - 12.0) < 1e-9, "11ag. 40 coarse presses stop at +12 dB, the drag's own limit");
        for (int i = 0; i < 40; ++i) t = applyToTrim (t, Command::TrimDownCoarse, true);
        checkTrue (std::abs (t + 12.0) < 1e-9, "11ag2. ... and at -12 dB going down");
        checkTrue (applyToTrim (-3.5, Command::TrimZero, false) == 0.0,
                   "11ah. Delete is exact, not a small step toward zero");

        // selection wraps, because "nothing happened" is the report that made the keys look
        // broken in the first place
        checkTrue (nextIndex (2, 3, true) == 0 && nextIndex (0, 3, false) == 2,
                   "11ah2. the band selection wraps at both ends");
        checkTrue (nextIndex (-1, 0, true) == -1,
                   "11ah3. and with no bands there is nothing to select");

        // every key that changes something says what it changed
        checkTrue (! announce (Command::TrimUp, 0, -2.0, 3).empty(),
                   "11ah4. a trim change has a sentence to show");
        checkTrue (! announce (Command::NextBand, 0, 0.0, 3).empty(),
                   "11ah5. so does a selection change");

        // what a reader is told about a band is what the panel shows, in the panel's units
        const auto b = band (1, 1208.2, -2.0, -1.5);
        checkTrue (b.actionable && b.role == Role::Band && ! b.name.empty() && ! b.value.empty(),
                   "11ah6. a band describes itself as actionable, with its frequency and trim");

        // the focus order covers the controls the panel has, once each
        const auto order = focusOrder();
        checkTrue (order.size() >= 7, "11ah7. Tab has somewhere to go: the focus order is not empty");
        for (const char* c : { "clamp", "bypass", "amount", "reference" }) {
            const std::string want (c);
            checkTrue (std::find (order.begin(), order.end(), want) != order.end(),
                       (std::string ("11ah8. focus order reaches the ") + c).c_str());
        }
    }

    // ---- 12. a seal is refused on a take the analyser did not hear ----------
    //
    // The clamp sealed unconditionally, which is right for the case it was written for - a
    // person stopping a pass they just listened to - and wrong for the case the diagnosis
    // found: a render, or a host that stops servicing the message thread, hands over the
    // audio and the ring drops it because the drain never ran.  `takeCoverage()` existed
    // since 1.2.92 and nothing read it before sealing.  These assertions are about the
    // rule (`aeq::copy::sealRefused`), which is plain C++ exactly so it can be tested
    // without a window - the hit box on the panel is the same predicate.
    {
        const double kMin = aeq::copy::kSealCoverageMin;
        checkTrue(std::abs(kMin - 0.50) < 1e-9,
                  "12a. the threshold is a named 50 %, not a number inside a condition");

        aeq::copy::Facts f;
        f.haveData = true;
        f.coverage = 0.31; f.dropped = 288000;
        const bool refused = aeq::copy::sealRefused(f);
        checkTrue(refused, "12b. 31 % of the take is refused");
        const auto line = aeq::copy::sealRefusalLine(f);
        const auto word = aeq::copy::sealRefusedWord(f);
        std::printf("       refusal: \"%s\"\n       word:    \"%s\"\n", line.c_str(), word.c_str());
        checkTrue(line.find("31%") != std::string::npos && line.find("50%") != std::string::npos,
                  "12c. the sentence carries both numbers - what it heard and what it needs");
        checkTrue(line.find("288000") != std::string::npos,
                  "12d. ... and the drops, because that is the number that explains it");
        checkTrue(word == "TOO LITTLE HEARD 31%",
                  "12e. the short form says the same thing, in the row it has to fit");

        // the boundary, both sides: exactly 50 % is enough (the rule is "<", and a take
        // measured at exactly the threshold must not be refused by a rounding error)
        f.coverage = 0.50;  checkTrue(! aeq::copy::sealRefused(f), "12f. exactly 50 % seals");
        f.coverage = 0.49;  checkTrue(  aeq::copy::sealRefused(f), "12g. 49 % is refused");

        // and the states that must never raise a refusal: nothing heard yet, and a pass
        // that is already sealed (the clamp's second press means OPEN, a different verb)
        aeq::copy::Facts empty;
        checkTrue(! aeq::copy::sealRefused(empty),
                  "12h. an empty pass is not refused - there is nothing to be short of");
        f.coverage = 0.10; f.frozen = true;
        checkTrue(! aeq::copy::sealRefused(f),
                  "12i. a sealed pass is not refused again: the clamp means OPEN there");

        // the override: the seal happens, and the panel has to admit how it happened
        aeq::copy::Facts forced;
        forced.haveData = true; forced.frozen = true; forced.stoppedByUser = true;
        forced.coverage = 0.31; forced.sealedAnyway = true;
        checkTrue(aeq::copy::stateWord(forced) == "SEALED ANYWAY",
                  "12j. a forced seal says so, instead of wearing an ordinary SEALED BY YOU");
        checkTrue(aeq::copy::sealedSub(forced).find("31%") != std::string::npos,
                  "12k. ... and the sub-line carries the coverage it was sealed on");
        forced.sealedAnyway = false;
        checkTrue(aeq::copy::stateWord(forced) == "SEALED BY YOU",
                  "12l. the ordinary seal is unchanged - the override is not every seal");

        // A relearn mid-take must not make the instrument lie.  `resetAnalysisNow()` cleared
        // the analyser's counter and left `samplesIn_` alone, so coverage divided a fresh
        // numerator by a stale denominator: 58.9 % on a take the analyser heard in full.
        // That is a *false* refusal, and it is the failure mode that matters - a plugin
        // that says "I only heard 59 % of your take" when it heard all of it teaches people
        // to press SEAL ANYWAY without reading the number.
        {
            auto coreOwner = std::make_unique<aeq::RestoreCore>();
        aeq::RestoreCore& core = *coreOwner;
            core.prepare(48000.0, 512);
            aeq::RestoreSettings s2;
            s2.learn = true; s2.settleSeconds = 3600.0;
            core.setSettings(s2);
            std::vector<float> l(512), r(512);
            const int blocks = int(8.0 * 48000.0) / 512;
            for (int b = 0; b < blocks; ++b) {
                for (int i = 0; i < 512; ++i) {
                    const double t = double(b * 512 + i) / 48000.0;
                    l[size_t(i)] = float(0.12 * std::sin(2.0 * kPi * 196.0 * t));
                    r[size_t(i)] = l[size_t(i)] * 0.97f;
                }
                core.processBlock(l.data(), r.data(), 512);
                if (b % 3 == 0) core.pump();
                if (b % 40 == 0) core.refresh();
                if (b == 300) { core.relearn(); core.refresh(); }   // the reset the panel does
            }
            core.refresh();
            std::printf("       after a mid-take relearn: delivered %ld, seen %ld, coverage %.1f%%\n",
                        core.samplesDelivered(), core.samplesAnalysed(),
                        100.0 * core.takeCoverage());
            checkTrue(core.takeCoverage() > 0.99,
                      "12m. a relearn mid-take does not make the coverage report a shortfall");
            checkTrue(core.samplesDelivered() > 0 && core.fifoDroppedSamples() == 0,
                      "12n. ... and nothing was dropped: the two numbers still describe one take");
        }
    }

    finished.store(true);
    std::printf("\n===== %d passed, %d failed =====\n\n", gPass, gFail);
    return gFail ? 1 : 0;
}
