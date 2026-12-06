// test_state.cpp - the project file is a contract, and it has a version number in it.
//
// Two findings from an outside review of 1.2.80, both in the same function:
//
//   1. `getStateInformation` writes `version = 2` and `setStateInformation` never reads
//      it.  The first change to the shape of the saved state therefore breaks every
//      project saved before it - and it breaks it silently, because a ValueTree
//      answers `getProperty("missing")` with a default instead of failing.
//   2. (the reopen defect itself is measured in test_reopen.cpp, against the core; this
//      file checks that the *processor* actually writes the take and reads it back, so
//      a fix in the core that nothing saves cannot pass).
//
// This file cannot build the processor (it needs JUCE), so it does what G118 does for
// the bus layout: it reads the source of the two functions and asserts the wiring, at
// the level of the functions rather than of a string in a comment.  That is a weaker
// kind of proof than running the code, and it is the strongest one available for a
// translation unit that needs a host.
//
//   g++ -std=c++17 -O2 -Iplugin/Source plugin/Tests/test_state.cpp -o build/aeq_state
//   build/aeq_state

#include <cstdio>
#include <string>

#include "../Source/Platform.h"

// Read a file through the one door the project allows (Platform.h::openRead, which is
// what makes a non-ASCII path work on Windows - and what gate G85 checks).
namespace {
std::string readAll (const char* path) {
    std::FILE* f = aeq::openRead (path);
    if (f == nullptr) return {};
    std::string out;
    char buf[8192];
    size_t n = 0;
    while ((n = std::fread (buf, 1, sizeof buf, f)) > 0) out.append (buf, n);
    std::fclose (f);
    return out;
}
}

static int gPass = 0, gFail = 0;
static void checkTrue (bool ok, const char* what) {
    std::printf ("  %s   %s\n", ok ? "ok  " : "FAIL", what);
    if (ok) ++gPass; else ++gFail;
}

// The body of one function in a source file, from its signature to the closing brace at
// column 0 - enough for this file's purpose and immune to braces inside strings.
static std::string bodyOf (const std::string& src, const char* signature) {
    const size_t at = src.find (signature);
    if (at == std::string::npos) return {};
    size_t end = src.find ("\n}", at);
    if (end == std::string::npos) end = src.size();
    return src.substr (at, end - at);
}
static bool has (const std::string& s, const char* needle) {
    return s.find (needle) != std::string::npos;
}

int main() {
    std::printf ("\n===== the saved state is versioned, and carries the take =====\n\n");

    const std::string src = readAll ("plugin/Source/PluginProcessor.cpp");
    checkTrue (! src.empty(), "the processor source could be read");
    if (src.empty()) { std::printf ("\n===== 1 passed, 1 failed =====\n\n"); return 1; }

    const auto save = bodyOf (src, "void AeqAudioProcessor::getStateInformation");
    const auto load = bodyOf (src, "void AeqAudioProcessor::setStateInformation");
    checkTrue (! save.empty(), "getStateInformation was found");
    checkTrue (! load.empty(), "setStateInformation was found");

    // ---------------------------------------------------------------- 1. the version
    checkTrue (has (save, "kStateVersionKey, kStateVersion"),
               "the saved state carries a version number");
    checkTrue (has (load, "version"),
               "and setStateInformation reads it, so an old project can be migrated");
    checkTrue (has (src, "kStateVersion"),
               "the number has one name, not a literal in each function");
    // The needle is the whole guard, `if (version > kStateVersion)`, and not the
    // comparison inside it: `if (false && version > kStateVersion)` is a comparison that
    // matches the loose needle and refuses nothing.  Found by running the falsification
    // exactly that way (delete the guard -> these gates must go red).
    checkTrue (has (load, "if (version > kStateVersion)"),
               "and a project written by a newer build is refused, not half-read");
    checkTrue (has (load, "getProperty (kStateVersionKey, 1)"),
               "a file with no version at all is read as the oldest one, not as the newest");

    // ------------------------------------------------------- 2. the take travels
    checkTrue (has (save, "takeProfile"),
               "the take the decision was solved from is saved with the project");
    checkTrue (has (save, "captureProfile"),
               "and it is the analyser's own profile, not a second measurement invented here");
    checkTrue (has (save, "solvedAmount"),
               "the strength the curve was solved at is saved too, so a later move scales "
               "from the saved value");
    checkTrue (has (load, "takeProfile"),
               "and it is read back");
    checkTrue (has (load, "restoreMeasurement"),
               "into the core, so a re-solve after a reopen has something to solve from");
    checkTrue (has (load, "markTakeUnavailable"),
               "an old project without a take is marked, not silently broken");
    checkTrue (has (save, "committed") && has (load, "restoreDecision"),
               "the decision itself still comes back before the take it came from");

    // --------------------------------------- 3. the core actually offers the hooks
    const std::string core = readAll ("plugin/Source/dsp/RestoreCore.h");
    checkTrue (has (core, "void restoreMeasurement"),
               "the core has restoreMeasurement");
    checkTrue (has (core, "hasRestored_") && has (core, "takeMissing_"),
               "and it distinguishes a restored take from a missing one");
    checkTrue (has (core, "carriedReso_"),
               "a restored take keeps the notches the detector cannot re-derive from a profile");

    // ------------------------------------------- 4. a header includes what it uses
    //
    // The build failed twice in this release on the same class of mistake: a translation
    // unit used a symbol whose header it never included, and every one of the 48 Linux
    // binaries still compiled because none of them compiles that TU (CSS/UI code needs
    // JUCE).  `CurveView.h` used `aeq::ui::layout::edgeOf` and did not include Layout.h;
    // MSVC said C2039 three seconds into the build, GCC was never asked.
    //
    // So: for every source file, if it names `aeq::ui::layout::` or `layout::`, it must
    // include "Layout.h" (or be Layout.h).  Layout.h has no other includer that would
    // make this transitive, which is what makes the check exact rather than approximate.
    {
        const char* kFiles[] = {
            "plugin/Source/PluginEditor.cpp", "plugin/Source/PluginEditor.h",
            "plugin/Source/PluginProcessor.cpp", "plugin/Source/PluginProcessor.h",
            "plugin/Source/ui/CurveView.h", "plugin/Source/ui/BandRow.h",
            "plugin/Source/ui/Controls.h", "plugin/Source/ui/PanelCopy.h",
            "plugin/Source/ui/Theme.h", "plugin/Source/ui/DecisionCurve.h",
            "plugin/Source/ui/ProblemList.h", "plugin/Source/ui/Wordmark.h",
            "plugin/Source/ui/Logo.h",
        };
        int uses = 0, missing = 0;
        std::string firstBad;
        for (const char* f : kFiles) {
            const auto text = readAll (f);
            if (text.empty()) continue;
            if (text.find ("layout::") == std::string::npos) continue;
            ++uses;
            // The include directive, not the word "Layout.h": the falsification of this
            // check passed on its first version because a *comment* in CurveView.h says
            // "Layout.h (see ui/Layout.h)" - so a file could name the header, not include
            // it, and the gate went green.  Look for the line that starts with `#include`.
            bool included = false;
            for (size_t at = text.find ("#include"); at != std::string::npos;
                 at = text.find ("#include", at + 1))
                if (text.find ("Layout.h", at) != std::string::npos
                    && text.find ("Layout.h", at) - at < 40) { included = true; break; }
            if (! included) {
                ++missing;
                if (firstBad.empty()) firstBad = f;
            }
        }
        checkTrue (uses > 0, "some file uses the layout arithmetic, so this check has teeth");
        checkTrue (missing == 0,
                   missing == 0
                     ? "every file that uses aeq::ui::layout includes Layout.h"
                     : (std::string ("a file uses layout:: without including Layout.h: ")
                        + firstBad).c_str());
    }

    std::printf ("\n===== %d passed, %d failed =====\n\n", gPass, gFail);
    return gFail ? 1 : 0;
}
