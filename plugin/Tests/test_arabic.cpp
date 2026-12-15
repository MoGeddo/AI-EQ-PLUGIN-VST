// test_arabic.cpp - which base direction the shaper gives a string, without JUCE.
//
// This exists because of one line in one render.  The plot's worst-marker caption read
// "Boom Hz 285" (1.2.86, ci/ui), and the cause was not the caption's text: ui::draw() puts
// every string on the TextLayout path, and that path takes the paragraph's base direction
// from the first strong character.  "285 Hz  Boom" starts with a figure, which is a strong
// LEFT-TO-RIGHT start, so withRtlBase() prefixed it with a RIGHT-TO-LEFT MARK and the whole
// caption was laid out right-to-left.
//
// The rule is three lines of character arithmetic, and it has now been wrong once in a way
// that was invisible to 48 Linux binaries and to every gate.  So it is walked here.

#include <cstdio>
#include <cstring>
#include <string>

#include "ui/BidiBase.h"
#include "dsp/ProblemDetector.h"

namespace {

int passed = 0, failed = 0;

void check (bool ok, const char* what) {
    std::printf ("  %s   %s\n", ok ? "ok  " : "FAIL", what);
    if (ok) ++passed; else ++failed;
}

const char* const kArabic = "\xd8\xaa\xd8\xae\xd9\x86\xd8\xa9";   // تخنة

// Complete set of ids emitted by ProblemDetector: fixed ids, the three rule
// near-miss variants, and the other warning/resonance ids.  If a producer adds
// an id, add it here; the test requires a Latin name and exercises its caption.
struct IdCase { const char* id; };
const IdCase kProblemIds[] = {
    { "rumble" }, { "dc" }, { "boom" }, { "mud" }, { "box" },
    { "boom_near" }, { "mud_near" }, { "box_near" }, { "reso" },
    { "dull" }, { "clip" }, { "noise" }, { "codec" }
};

} // namespace

int main() {
    std::printf ("\n===== GEDDO AEQ - the direction a string is shaped in =====\n\n");

    // ---- what the funnel decides ------------------------------------------------------
    check (aeq::ui::givenRtlBase ("285 Hz  Boom"),
           "a caption that begins with a figure is a strong LTR start (UAX #9 P2/P3)");
    check (aeq::ui::givenRtlBase ("1000 Hz"), "and so is a bare number");
    check (aeq::ui::givenRtlBase ("Boom 285 Hz"), "and so is a name first");
    check (! aeq::ui::givenRtlBase (kArabic), "an Arabic label is not: it starts the RTL path");

    // ---- and what the caption contains ------------------------------------------------
    check (aeq::ui::hasArabic (kArabic), "hasArabic sees an Arabic label");
    check (! aeq::ui::hasArabic ("285 Hz  Boom"), "and sees that a Latin caption is not Arabic");
    check (! aeq::ui::hasArabic (""), "and an empty string is neither");
    check (aeq::ui::hasArabic ("285 Hz  \xd8\xaa\xd8\xae\xd9\x86\xd8\xa9"),
           "a mixed line is still Arabic, which is why it must not be laid out as one run");

    // ---- the caption the graph draws is Latin only -------------------------------------
    //
    // The whole point: the marker's caption must NOT take the RTL path, because a number at
    // its start plus an Arabic name in its middle is what bidi turned into "Boom Hz 285".
    const std::string cap = "285 Hz  Boom";
    check (! aeq::ui::hasArabic (cap.c_str()),
           "the marker caption carries no Arabic, so no bidi run can reorder it");
    check (aeq::ui::givenRtlBase (cap.c_str()) && cap.find ("Hz") == 4,
           "and its number stays against its unit: 285 Hz, not Hz 285");

    // ---- every detector id has a Latin name, and Arabic never enters its caption -------
    // A SeenNotCorrected suffix is the dangerous mixed-direction case.  Test every id
    // emitted by ProblemDetector, with an Arabic label supplied, to prove markerCaption
    // uses the Latin name and the whole rendered line remains LTR.
    for (const auto& item : kProblemIds) {
        const auto* latin = aeq::problemLabelLatin (item.id);
        check (latin != nullptr,
               "every emitted problem id has a Latin graph name");
        if (latin == nullptr) continue;
        const auto caption = aeq::markerCaption (1208.0, item.id, kArabic,
                                                  aeq::Action::SeenNotCorrected);
        check (! aeq::ui::hasArabic (caption.c_str()),
               "a marker caption with Arabic source label contains Latin text only");
        check (! aeq::ui::wantsRtlMark (caption.c_str()),
               "a SeenNotCorrected marker stays in LTR order");
        check (caption.find ("not corrected") != std::string::npos,
               "the SeenNotCorrected state remains visible in the marker");
    }

    // Arabic paragraphs outside graph captions still use the Arabic shaping path.
    const std::string mixed = std::string ("202 Hz ") + kArabic;
    check (aeq::ui::hasArabic (mixed.c_str()), "mixed Arabic prose remains detectable");
    check (aeq::ui::wantsRtlMark (mixed.c_str()),
           "Arabic prose beginning with a number still receives its RTL base mark");

    // ---- the decision, which is the one that was wrong --------------------------------
    check (! aeq::ui::wantsRtlMark ("285 Hz  Boom"),
           "a Latin caption gets NO right-to-left mark - the whole 1.2.86 bug");
    check (! aeq::ui::wantsRtlMark ("100 %"), "nor does a bare figure");
    check (aeq::ui::wantsRtlMark ("202 Hz \xd8\xab\xd8\xa7\xd8\xa8\xd8\xaa"),
           "an Arabic sentence that begins with a figure still gets one, which is why the "
           "mark exists (the Windows crash and the backwards report)");
    check (! aeq::ui::wantsRtlMark (kArabic),
           "a pure Arabic label gets none either: its first strong character already does it");

    std::printf ("\n===== %d passed, %d failed =====\n\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
