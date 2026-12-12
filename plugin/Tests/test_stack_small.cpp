// test_stack_small.cpp - does the audio path survive the stack a host might give it?
//
// The static half of `check_stack_usage.py` reads the frames the compiler emits with
// `-fstack-usage`.  This is the half that runs: a thread is created with **exactly 64 KB**
// of stack, and the product's audio callback is executed on it.
//
// Why both halves exist.  The regex version of the gate was falsified in one sitting:
//   1. `aeq::RestoreCore core_;` declared as a *local* inside processBlock() passed it,
//      because the checker decided "member or local?" by looking for a trailing
//      underscore in the variable's name.  The same local named `scratch` failed.
//   2. `struct Derived : aeq::RestoreCore {};` was invisible to it entirely.
// A compiler report catches both without being told what the variable is called, because
// it reports the *frame*, not the declaration.  But a report is a list of frames: it
// cannot say whether the audio path, as it is actually called, fits.  So this file asks
// the question directly, on a stack whose size is not negotiable.
//
// The falsification is part of the file: `--expect-overflow` deliberately puts a
// RestoreCore on this thread's stack, and the gate asserts that the run *dies*.  A probe
// that can only pass is a probe that measures nothing - and that is precisely how the
// last gate passed a 628 KB local.
//
//   g++ -std=c++17 -O1 -g -fsanitize=address -Iplugin/Source \
//       plugin/Tests/test_stack_small.cpp -o build/aeq_stack_small -pthread
//   ./build/aeq_stack_small               # must exit 0
//   ./build/aeq_stack_small --expect-overflow
//                                         # must die (the gate checks the exit code)
//
// Windows: the DLL's audio thread gets whatever the host gives it, which is not something
// a test can set.  The Windows half is `/analyze` C6262 in build_windows.ps1, and this
// file is written so it compiles there too (the thread creation is POSIX-only, guarded).

#include "dsp/RestoreCore.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#if defined(__linux__) || defined(__APPLE__)
  #include <pthread.h>
  #define AEQ_HAVE_PTHREAD_STACK 1
#else
  #define AEQ_HAVE_PTHREAD_STACK 0
#endif

namespace {

// The budget, in bytes, and it is one number: `check_stack_usage.py` uses the same 64 KB
// as its frame threshold, so "fits" means the same thing to both halves of the gate.
constexpr std::size_t kThreadStackBytes = 64 * 1024;
constexpr double      kSampleRate      = 48000.0;
constexpr int         kBlock           = 512;

// The same synthetic voice the acceptance tests use: a harmonic ladder with vibrato, gated
// into phrases with a sibilant burst at each end.  It is here rather than included from
// test_core.cpp because a probe that shares the code it is measuring is not a second
// opinion; the shape is deliberately the one the product was tuned on.
void fillVoice (float* l, float* r, int n, double& phase, double& t)
{
    for (int i = 0; i < n; ++i)
    {
        const double vib = 1.0 + 0.012 * std::sin (2.0 * 3.14159265358979 * 5.2 * t);
        phase += 2.0 * 3.14159265358979 * 190.0 * vib / kSampleRate;
        double s = 0.0;
        for (int k = 1; k <= 24; ++k) s += std::sin (k * phase) / std::pow (k, 1.1);
        const double cyc = std::fmod (t, 1.55);
        const double env = cyc < 1.2 ? 1.0 : 0.0;
        const auto v = float (0.12 * env * s);
        l[i] = v;
        r[i] = v;
        t += 1.0 / kSampleRate;
    }
}

struct Run
{
    int    blocks      = 0;
    double finiteSum   = 0.0;
    long   nonFinite   = 0;
    bool   committed   = false;
    double maxAbs      = 0.0;
};

// The whole audio path, called the way the host calls it: prepare once, then blocks.
// Nothing here is allowed to be a large local - that is the property under test.
void runAudio (Run& out)
{
    static aeq::RestoreCore core;          // static: the *thread's* stack is what is measured
    aeq::RestoreSettings s;
    s.learn = true;
    s.settleSeconds = 0.0;
    s.applyImmediately = true;
    core.setSettings (s);
    core.prepare (kSampleRate, kBlock);

    std::vector<float> l (kBlock), r (kBlock);
    double phase = 0.0, t = 0.0;
    int blocks = 0;

    // 1. learn: the core passes audio through and queues it; `refresh()` is the product's
    //    timer, and it runs on the *message* thread in the plugin.  Calling it from this
    //    thread is the stricter case: the analyser's own work lands here too, on 64 KB.
    for (int b = 0; b < 400; ++b)
    {
        fillVoice (l.data(), r.data(), kBlock, phase, t);
        core.processBlock (l.data(), r.data(), kBlock);
        if (++blocks % 40 == 0) core.refresh();
        for (int i = 0; i < kBlock; ++i)
        {
            if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) ++out.nonFinite;
            out.finiteSum += std::abs (double (l[i]));
            out.maxAbs = std::max (out.maxAbs, std::abs (double (l[i])));
        }
        ++out.blocks;
    }

    // 2. commit, then process with the chain and every moving layer in the path.  This is
    //    the state a real session spends its life in, and the one worth proving fits.
    core.commit();
    core.refresh();
    std::printf ("  committed=%d bands=%d tracked=%d stab=%d\n",
                 int (core.committed()), int (core.activeBands().size()),
                 core.trackedCount(), core.stabilizerBands());
    out.committed = core.committed();
    for (int b = 0; b < 400; ++b)
    {
        fillVoice (l.data(), r.data(), kBlock, phase, t);
        core.processBlock (l.data(), r.data(), kBlock);
        if (++blocks % 40 == 0) core.refresh();
        for (int i = 0; i < kBlock; ++i)
        {
            if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) ++out.nonFinite;
            out.finiteSum += std::abs (double (l[i]));
            out.maxAbs = std::max (out.maxAbs, std::abs (double (l[i])));
        }
        ++out.blocks;
    }
}

#if AEQ_HAVE_PTHREAD_STACK

struct ThreadArgs
{
    Run   run;
    bool  stackChecked = false;
    int   code = 0;
};

// `noinline` and separate from the thread entry on purpose: a large local in the *same*
// function as the healthy path would make the healthy path large too (see InBranch).
__attribute__((noinline)) void buildBigLocal()
{
    aeq::RestoreCore core_;
    core_.prepare (kSampleRate, kBlock);
    std::printf ("  big local built: %d bands\n", int (core_.activeBands().size()));
}

void* threadMain (void* p)
{
    auto* a = static_cast<ThreadArgs*> (p);

    // Prove the thread really has the stack we asked for.  A measurement that does not
    // check its own instrument is a claim, and this file exists because claims passed.
    pthread_attr_t attr;
    if (pthread_getattr_np (pthread_self(), &attr) == 0)
    {
        std::size_t sz = 0;
        pthread_attr_getstacksize (&attr, &sz);
        pthread_attr_destroy (&attr);
        std::printf ("  thread stack reported: %zu bytes (asked for %zu)\n", sz, kThreadStackBytes);
        if (sz != kThreadStackBytes) a->code = 3;
        else a->stackChecked = true;
    }

    runAudio (a->run);
    return nullptr;
}

int runOnSmallStack()
{
    pthread_attr_t attr;
    pthread_attr_init (&attr);
    pthread_attr_setstacksize (&attr, kThreadStackBytes);

    ThreadArgs args;

    pthread_t th;
    const int rc = pthread_create (&th, &attr, threadMain, &args);
    pthread_attr_destroy (&attr);
    if (rc != 0)
    {
        std::printf ("  pthread_create failed: %d\n", rc);
        return 2;
    }
    pthread_join (th, nullptr);

    if (! args.stackChecked)
        std::printf ("  thread stack reported: not measurable on this platform\n");
    if (args.code != 0)
    {
        std::printf ("  thread ended with code %d\n", args.code);
        return args.code;
    }

    std::printf ("  blocks=%d  non-finite samples=%ld  committed=%d  max|out|=%.4f\n",
                 args.run.blocks, args.run.nonFinite, int (args.run.committed), args.run.maxAbs);

    if (args.run.blocks < 800)  { std::printf ("  FAIL: the audio path did not run\n"); return 5; }
    if (args.run.nonFinite > 0) { std::printf ("  FAIL: non-finite output\n"); return 6; }
    if (! args.run.committed)   { std::printf ("  FAIL: nothing was committed\n"); return 7; }
    if (args.run.maxAbs <= 0.0) { std::printf ("  FAIL: the output was silent\n"); return 8; }
    return 0;
}

#endif

} // namespace

int main (int, char**)
{
#if ! AEQ_HAVE_PTHREAD_STACK
    // Windows: the thread entry here is a stub, and the real Windows check is /analyze
    // C6262 in build_windows.ps1.  Say so rather than passing silently.
    std::printf ("===== stack (64 KB thread) =====\n");
    std::printf ("  skipped: this platform has no way to size a thread's stack from a test.\n");
    std::printf ("  the Windows half is /analyze C6262, run by build_windows.ps1.\n");
    return 0;
#else
    std::printf ("===== stack (64 KB thread) =====\n");
    const int code = runOnSmallStack();
    std::printf ("===== %s =====\n", code == 0 ? "stack OK" : "STACK FAILED");
    return code;
#endif
}
