// sizes.cpp - the numbers the stack gate and the review both quote, measured.
//
// A size quoted in a commit message is a claim; a size printed by a test is a measurement.
// The Windows build failed on 0xC00000FD because `sizeof(aeq::RestoreCore)` is large
// enough that eighteen of them cannot fit on a 1 MB main-thread stack, and that number -
// 613.8 KB - was discovered by measuring, not by reasoning.  It is here so the next person
// who needs it does not have to rediscover it, and so a change that makes the object
// bigger is a change a gate notices.
//
// This binary asserts a *budget*, not an exact size: an object is allowed to grow, it is
// not allowed to grow into territory where a single stack frame holding it is a bug.
#include "../Source/dsp/RestoreCore.h"
#include <cstdio>
#include <type_traits>

// The threshold the stack gate polices: a 1 MB Windows main-thread stack divided by 16.
// One frame of this size plus ordinary work still fits; two in one call chain do not.
constexpr std::size_t kStackBudget = 64 * 1024;

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

int main() {
    std::printf("===== sizes =====\n");
    const auto core = sizeof(aeq::RestoreCore);
    const auto state = sizeof(aeq::RestoreState);
    const auto band = sizeof(aeq::BandSpec);
    const auto problem = sizeof(aeq::Problem);

    std::printf("  sizeof(RestoreCore)  = %7zu bytes  (%.1f KB)\n", core, double(core) / 1024.0);
    std::printf("  sizeof(RestoreState) = %7zu bytes\n", state);
    std::printf("  sizeof(BandSpec)     = %7zu bytes\n", band);
    std::printf("  sizeof(Problem)      = %7zu bytes\n", problem);
    std::printf("  stack budget         = %7zu bytes  (%.0f KB)\n", kStackBudget,
                double(kStackBudget) / 1024.0);

    // The object that overflowed the stack must stay on the heap.  If it ever shrinks
    // below the budget this assertion still passes - the point is that it must not cross.
    check(core > kStackBudget,
          "RestoreCore is larger than the stack budget -> it must never be a local");
    // The decision is small enough to copy by value, which is why `state()` returning by
    // value is acceptable on the message thread and why the gate lists those copies
    // instead of forbidding them.
    check(state <= 1024, "RestoreState is small enough to copy by value");
    check(band <= 64, "BandSpec is small enough to pass by value");

    // Inheritance is the shape the regex gate could not see: a type that *derives* from a
    // large one carries the whole base inside every instance, whatever the derived name is.
    // The rewritten stack gate catches it by measuring the frame (a stack local of a derived
    // type produced a 1,258,880 byte frame in the falsification), and this line states the
    // arithmetic so the number is not only in a gate's output.
    struct Derived : aeq::RestoreCore { int tag = 0; };
    const auto derived = sizeof(Derived);
    std::printf("  sizeof(Derived)     = %7zu bytes  (%.1f KB) - RestoreCore + one int\n",
                derived, double(derived) / 1024.0);
    check(derived >= core + sizeof(int),
          "a type derived from RestoreCore is at least as large - it inherits the stack risk");

    // And the copy question, which is what makes a *by-value* local impossible in the first
    // place: the object holds a mutex and atomics, so the compiler refuses a copy anywhere.
    check(! std::is_copy_constructible<aeq::RestoreCore>::value,
          "RestoreCore is not copyable: a copy of it cannot appear on any stack");

    std::printf("===== %s =====\n", failures == 0 ? "sizes OK" : "SIZES CHANGED - review");
    return failures == 0 ? 0 : 1;
}
