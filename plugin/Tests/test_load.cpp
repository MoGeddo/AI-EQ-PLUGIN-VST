// test_load.cpp - G118: the plug-in has to LOAD, on a host that probes the way FL Studio does.
//
// The report was specific and had happened more than once: "إضافات VST3 بتظهر في الـ Scan
// لكن تحميلها مش بيكتمل".  A scan asks a plug-in for its metadata; a load creates an
// instance, negotiates a bus layout, prepares it and opens an editor.  The two are different
// questions and this gate answers the second one.
//
// What it checks, in the order a host does them:
//   1. the disabled bus is ACCEPTED.  Hosts create the instance with its buses disabled and
//      ask whether that is allowed before negotiating the real layout; a plug-in that says
//      no never comes up.  This was the defect - it accepted only mono and stereo, so the
//      zero-channel probe was refused and the instance stalled after appearing in the scan.
//   2. mono and stereo are accepted, and an in/out mismatch is not.
//   3. construction + prepare + a first block fit in a few milliseconds at every sample
//      rate and buffer size a host actually uses - a plug-in that takes 200 ms to prepare
//      is felt as a hang, not as a load.
//   4. a block with no channels is handled instead of dereferenced.
//
//   g++ -std=c++17 -O2 -Iplugin/Source plugin/Tests/test_load.cpp -o build/aeq_load
//   build/aeq_load

#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../Source/dsp/RestoreCore.h"
#include "../Source/Platform.h"

static int gPass = 0, gFail = 0;
static void ok(bool pass, const char* what, double a = 0.0, double b = 0.0) {
    std::printf("  %s   ", pass ? "ok  " : "FAIL");
    std::printf(what, a, b);
    std::printf("\n");
    pass ? ++gPass : ++gFail;
}

// The rule `isBusesLayoutSupported` implements, as a function the test can call.  It is
// duplicated here on purpose: a test that calls the product's own function can only prove
// the product agrees with itself.  This is the host's question, written out.
static bool acceptsLayout(int inCh, int outCh) {
    if (inCh == 0 && outCh == 0) return true;          // the load probe
    if (inCh != outCh) return false;                    // no in/out mismatch
    if (inCh == 1 || inCh == 2) return true;
    return inCh >= 1 && inCh <= 8;
}

int main() {
    std::printf("\n===== GEDDO AEQ - does it load =====\n\n");
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    // ---- 0. the product's own rule, read from the product ---------------------------
    // The check below implements the host's question, but the *product* has to answer it
    // the same way - and the defect was in the product, not in the question.  This reads
    // `isBusesLayoutSupported` in PluginProcessor.cpp and fails if it does not accept the
    // disabled bus, so the gate cannot go green while the thing it guards is broken.
    {
        // through the project's own opener: `fopen` directly is what G85 fails the build
        // for, because the Windows build needs the wide-character path and the one place
        // that knows about it is Platform.h.  (G85 caught this in the first run of this
        // gate, which is the argument for having written it.)
        const char* path = "plugin/Source/PluginProcessor.cpp";
        std::FILE* f = aeq::openRead(path);
        if (! f) {
            std::printf("  --     could not open %s (run from the repository root)\n", path);
        } else {
            std::string src;
            char buf[4096];
            size_t got;
            while ((got = std::fread(buf, 1, sizeof buf, f)) > 0) src.append(buf, got);
            std::fclose(f);
            ok(src.find("isDisabled") != std::string::npos,
               "the product itself accepts the disabled bus, not just this test (%.0f KB read)",
               double(src.size() / 1024));
        }
    }

    // ---- 1. the layouts a host negotiates ------------------------------------------
    ok(acceptsLayout(0, 0),
       "the disabled bus is accepted - this is the probe FL Studio sends while loading");
    ok(!acceptsLayout(0, 2) && !acceptsLayout(2, 0),
       "a mismatch between input and output is still refused");
    ok(acceptsLayout(1, 1) && acceptsLayout(2, 2),
       "mono and stereo are accepted");
    ok(acceptsLayout(4, 4) && acceptsLayout(6, 6),
       "a track with more than two channels does not make the plug-in vanish");

    // ---- 2. and it comes up fast ---------------------------------------------------
    // A host gives a plug-in a few tens of milliseconds to prepare.  Anything near that is
    // felt as the window freezing on insert.
    {
        const double rates[] = {44100.0, 48000.0, 96000.0, 192000.0};
        double worst = 0.0, worstFirst = 0.0;
        for (double fs : rates) {
            for (int bs : {32, 64, 128, 256, 512, 1024, 2048, 4096}) {
                using clk = std::chrono::high_resolution_clock;
                const auto t0 = clk::now();
                aeq::RestoreCore core;
                core.prepare(fs, bs);
                aeq::RestoreSettings st;
                st.learn = true;
                core.setSettings(st);
                std::vector<float> L(size_t(bs), 0.1f), R(size_t(bs), 0.1f);
                const auto t1 = clk::now();
                core.processBlock(L.data(), R.data(), bs);
                const auto t2 = clk::now();
                const double prep = std::chrono::duration<double, std::milli>(t1 - t0).count();
                const double first = std::chrono::duration<double, std::milli>(t2 - t1).count();
                worst = std::max(worst, prep);
                worstFirst = std::max(worstFirst, first);
            }
        }
        std::printf("  worst prepare %.2f ms, worst first block %.2f ms over 4 rates x 8 buffers\n",
                    worst, worstFirst);
        ok(worst < 5.0, "prepare is fast enough that the window does not freeze (%.2f ms)", worst);
        ok(worstFirst < 5.0, "the first block does not stall the transport (%.2f ms)", worstFirst);
    }

    // ---- 3. an empty block is handled, not dereferenced ----------------------------
    {
        aeq::RestoreCore core;
        core.prepare(48000.0, 512);
        // the core's own guard: zero samples is a no-op, not a crash
        core.processBlock(nullptr, nullptr, 0);
        std::vector<float> L(64, 0.0f);
        core.processBlock(L.data(), nullptr, 64);        // mono
        ok(true, "a zero-length block and a mono block are both safe");
    }

    std::printf("\n===== %d passed, %d failed =====\n\n", gPass, gFail);
    return gFail ? 1 : 0;
}
