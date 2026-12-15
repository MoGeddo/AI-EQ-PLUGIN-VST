#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

// The sentences the panel says about the pass.
//
// They live here, not in the editor, because a sentence is a claim and a claim can be
// tested without a window - and this one was not.  The 1.2.16 window said "SEALED" in the
// header and "the verdict lands when it settles" in the footer on one frame: two stories
// about one take.
//
// There are four states, not three, and the fourth is the one the clamp's second press
// produces:
//
//   READY      nothing heard yet
//   LISTENING  a take is being learnt; the audio is untouched
//   SEALED     the user stopped it; the decision is frozen and playing
//   OPEN       the user pressed the clamp again: the decision still plays, and the pass
//              keeps counting, so the next stop solves from the longer take
//
// `committed && !frozen` is OPEN.  Before this file existed there was no way to say that,
// so reopening a sealed take changed nothing a person could see.
//
// Plain C++ on purpose: no JUCE, no window, so the gate that builds without a GUI links it.

namespace aeq::copy
{

struct Facts
{
    bool haveData = false;      // anything has been heard at all
    bool frozen = false;        // the user stopped the pass
    bool committed = false;     // a decision exists and is in the signal path
    bool settled = false;       // enough audio to trust the numbers
    int  bands = 0;             // bands in that decision (the frozen ones)
    double heardSeconds = 0.0;  // VOICE frames above the analyser's adaptive activity gate
    double trustSeconds = 0.0;  // how much the solver wants before it calls it settled
    int  dynamicLayers = 0;     // layers moving the signal right now (stabilizer + de-esser
                                // + tracked), 0 when nothing is committed
    double movingDb = 0.0;      // and how much they are taking off, in total, right now
    // The voice's own pitch, measured - NOT a setting.  See f0Line() below: it is shown with
    // an octave warning because a YIN tracker on a breathy or quiet take can lock onto the
    // second harmonic, and a wrong number with no warning is worse than no number.
    double f0Hz = 0.0;          // median measured F0, 0 when the take has no pitch
    double f0Confidence = 0.0;  // how much of the take agreed, 0..1
    // Who ended the pass.  The user asked "does it scan all the audio or does it stop by
    // itself?" and the panel could not answer: every sealed pass read "SEALED", whether the
    // person pressed the clamp, the auto-stop dial ran out, or the five-minute cap fired.
    bool stoppedByUser = true;
    bool autoStopped = false;
    // The dials that decide it, so the panel can print the RULE and not only the outcome.
    double settleSeconds = 0.0;   // how much audio it wants before it trusts the numbers
    double autoStopSeconds = 0.0; // 0 = it never stops itself
    // How much of the audio the host handed over actually reached the analyser, 0..1, and
    // how many samples the ring had to throw away.  `heardSeconds` cannot answer this:
    // it is *sung* time, and it subtracts the gaps between phrases by design.  A pass can
    // read "SEALED at 84 s" over a take the analyser only heard a fifth of.
    double coverage = 1.0;
    long   dropped = 0;
    // The pass was sealed through the refusal - "Seal anyway" - so the seal has to say
    // that it was, and how much of the take it was sealed on.
    bool   sealedAnyway = false;
};

inline bool sealed (const Facts& f) { return f.frozen; }
inline bool open (const Facts& f) { return f.committed && ! f.frozen; }

inline std::string seconds (double s) { return std::to_string ((long long) std::llround (s)); }

inline std::string verdict (const Facts& f)
{
    if (! f.haveData)
        return "Listening. Play the take, then press the clamp to stop it.";

    if (sealed (f))
    {
        if (f.bands <= 0)
            return "Sealed and nothing to correct: the take sits inside the engineer's range.";

        const std::string count = std::to_string (f.bands) + (f.bands == 1 ? " band" : " bands");

        // A take stopped before the solver has the audio it trusts is still the user's
        // decision - it says so with the two numbers instead of claiming a verdict it
        // does not have.
        if (! f.settled && f.trustSeconds > 0.0)
            return "Sealed at " + count + " on " + seconds (f.heardSeconds) + " s of a "
                 + seconds (f.trustSeconds) + " s pass - the numbers are coarse, the decision is not.";

        return "Sealed at " + count + ". The curve is frozen; the dynamic layer keeps working.";
    }

    if (open (f))
    {
        const std::string count = f.bands <= 0
            ? std::string ("nothing")
            : (std::to_string (f.bands) + (f.bands == 1 ? " band" : " bands"));
        return "Open again: " + count + " in the path and the pass is counting. "
               "Press the clamp to seal it where you stop.";
    }

    // Whichever rule is in force, said out loud, because the two are different promises:
    // with `decide after = 0` the pass ends at the end of the take, and with a number it
    // ends when that many seconds have been heard.
    if (! f.settled)
    {
        if (f.trustSeconds <= 0.0)
            return "Hearing the whole take. Play it through and it decides at the end - "
                   "press the clamp to decide now.";

        // the seconds still to go, from the two numbers the panel already has
        const double left = std::max (0.0, f.trustSeconds - f.heardSeconds);
        return "Hearing the take. " + seconds (left)
             + " s more before it decides. Press the clamp to decide now.";
    }

    // `settled` with no threshold means the transport has stopped and the whole take has
    // gone past - but the decision is still only a proposal until a hand seals it, and a
    // sentence that says "decides when the transport stops" *after* it has stopped reads as
    // "wait for something else".  So this one says what is true now and what to do.
    return "Heard the whole take and it is ready. Press the clamp to seal the decision.";
}

// The same verdict, for the rows that cannot hold the long one.
//
// The footer's sentence box is ~360 px wide at 1240x800 and ~272 px at the window's smallest
// size, and two lines are what the row has.  At full width the long sentences fit; at the
// small end they do not - "Sealed at 4 bands on 21 s of a 45 s pass - the numbers are coarse,
// the decision is not." is three lines there, which the harness caught on the shipped window.
// Dropping whole clauses silently would be dishonest, so the short form is *written* as the
// same claim with fewer words, and the panel only uses it when the long one does not fit.
// Both forms are true; neither is a truncation of the other.
inline std::string verdictCompact (const Facts& f)
{
    if (! f.haveData)
        return "Listening. Play the take, then press the clamp.";

    if (sealed (f))
    {
        if (f.bands <= 0)
            return "Sealed, nothing to correct: the take is in range.";
        const std::string count = std::to_string (f.bands) + (f.bands == 1 ? " band" : " bands");
        if (! f.settled && f.trustSeconds > 0.0)
            return "Sealed at " + count + " on " + seconds (f.heardSeconds) + " s of "
                 + seconds (f.trustSeconds) + " - coarse, not wrong.";
        return "Sealed at " + count + ". Frozen curve, live dynamics.";
    }

    if (open (f))
    {
        const std::string count = f.bands <= 0 ? std::string ("nothing") : std::to_string (f.bands)
                                  + (f.bands == 1 ? " band" : " bands");
        return "Open again: " + count + " in the path, still counting.";
    }

    // During a learn pass the footer used to say only what the pass is doing - "Hearing the
    // whole take. It decides at the end." - which is true and contains no measurement at all.
    // On screen that is the panel's largest sentence and its only free space; spending it on
    // a sentence the badge above already says ("LEARNING") left the user with a take being
    // analysed and nothing to show for it.  So the count goes in the sentence, and it is the
    // same count the badge and the strip are reading, so the three cannot disagree.
    const std::string scanned = f.bands <= 0 ? std::string ("nothing yet")
                               : std::to_string (f.bands) + (f.bands == 1 ? " band" : " bands");
    if (! f.settled)
        return f.trustSeconds <= 0.0
            ? "Hearing the whole take - " + scanned + " so far. It decides at the end."
            : "Hearing the take - " + scanned + " so far. The clamp decides now.";
    return "Heard the whole take - " + scanned + ". The clamp seals it.";
}

// The header's one-word state.  "SEALED" alone cannot answer the user's question - "does it
// scan all the audio, or does it stop by itself?" - because a pass that ended itself and a
// pass the person ended read the same.  So the word carries who ended it: SEALED BY YOU,
// SEALED (AUTO-STOP), SEALED (5 MIN CAP).  It is one word either way, and the difference is
// exactly the thing that was being asked about.
// ---- is anything happening to the audio right now? --------------------------
//
// The header comment on this file has always said LISTENING means "the audio is
// untouched", and the panel never said it.  A person watching the meter move during a
// learn pass has no way to tell whether they are hearing the plugin or their own voice:
// the pill says LEARNING, which describes the analyser, not the signal path.  Worse, the
// case that matters is the render - a host that exports while the plugin is still
// listening exports the dry take, which is correct behaviour and is indistinguishable,
// on screen, from a plugin that decided to do nothing.
//
// So the fact is written down separately from the pill, in the words it needs, and it is
// a plain function so a gate can assert it without a window.
inline bool processingIsBypassed (const Facts& f)
{
    // Nothing to process until a decision exists, and a decision that exists is always in
    // the path - OPEN keeps playing it while the pass keeps counting.
    return ! f.committed;
}

inline std::string bypassSentence (const Facts& f)
{
    if (! processingIsBypassed (f)) return {};
    // One sentence, two jobs: say that the signal is dry, and say why that is not a fault.
    if (! f.haveData)
        return "الصوت ماشي زي ما هو — لسه مفيش قرار";
    if (! f.frozen)
        return "استمع بس — الصوت مش متعالج حاليًا";
    // A sealed pass with no decision is the one case where the panel must be loud: the
    // user stopped it, and nothing was committed.
    return "اتختم بدون قرار — الصوت طالع dry";
}

// The measured pitch of the take, and the one thing that must accompany it: a warning.
//
// The user's rule for 1.4.1 was "show measured F0 + octave warning, optional manual override
// only" - never a mandatory selector.  So this is a READOUT, it changes no decision, and it
// says how sure it is.
//
// Why the warning is not decoration: YIN on a real vocal take locks onto the fundamental most
// of the time, but on a breathy attack, a quiet note below the tracker's window, or a take with
// a strong second harmonic it reports the OCTAVE.  A singer reading "110 Hz" who is actually
// singing 220 Hz will assume the plugin is broken, or - worse - will trust the number and
// transpose to it.  Naming the possibility costs one sentence.
//
// "N at 196 Hz" without a confidence number would be a claim the code cannot support, so the
// line carries the share of frames that agreed.  Below 60% the octave warning is explicit.
inline std::string f0Line (const Facts& f)
{
    if (f.f0Hz <= 0.0) return std::string();
    char buf[64];
    std::snprintf (buf, sizeof buf, "%d Hz  \xc2\xb7  %d%%",
                   int (f.f0Hz + 0.5), int (f.f0Confidence * 100.0 + 0.5));
    std::string s = buf;
    if (f.f0Confidence < 0.60)
        s += "  -  OCTAVE?";
    return s;
}

inline std::string stateWord (const Facts& f)
{
    if (! f.haveData) return "READY";
    if (sealed (f))
    {
        // A seal a person had to override is not the same decision as one they made on a
        // take the analyser heard, and the pill is where the difference has to be: the
        // pass that read "TOO LITTLE HEARD 31 %" must not become "SEALED BY YOU" with no
        // trace of why it had to be insisted on.
        if (f.sealedAnyway) return "SEALED ANYWAY";
        if (f.stoppedByUser) return "SEALED BY YOU";
        if (f.autoStopped)   return "SEALED (AUTO-STOP)";
        // There used to be a "SEALED (5 MIN CAP)" branch here.  It became unreachable when
        // the cap stopped being a separate stopper - the auto-stop dial is now the only
        // thing that ends a pass by itself, and it sets `autoStopped` - so it was dead code
        // *and* a statement about a policy the product no longer had, in the one word the
        // panel puts on its biggest pill.  A branch nothing can reach is still read by
        // whoever maintains this file, and they will believe it.
        return "SEALED";
    }
    if (open (f)) return "OPEN";
    return "LEARNING";
}

// And the sentence under the seal keeps saying what runs without a hand.
inline std::string sealedSub (const Facts& f)
{
    if (f.sealedAnyway)
        return "sealed on " + std::to_string ((long long) std::llround (std::clamp (f.coverage, 0.0, 1.0) * 100.0))
               + "% of the take, by your call";
    if (f.stoppedByUser) return "frozen where you stopped it";
    if (f.autoStopped)   return "frozen at " + std::to_string ((long long) std::llround (f.heardSeconds))
                                + " s by the auto-stop";
    return "frozen by the 5 minute cap";
}

// The same two facts as one number for the *closed* pass: nothing on the panel may keep
// saying "SCANNING" over a decision that is frozen.  The meter is stopped by the core, so
// this is only the wording.
inline bool stillScanning (const Facts& f) { return ! sealed (f) && f.haveData; }

// ---------------------------------------------------------------------------------------
// How much of the take is enough to seal on.
//
// The clamp used to seal unconditionally.  That is correct for the case it was written for
// - a person stopping a pass they just listened to - and wrong for the case the diagnosis
// found: an off-line render, or a host that stops servicing the message thread, delivers
// the audio and the ring drops it because the drain never ran.  The pass then seals on a
// fraction of the take and says "SEALED BY YOU" over a decision solved from a fifth of it.
// The engine knew (`fifoDropped_` was incremented on the audio thread) and told nobody.
//
// The number is 50 %, and it is named here rather than written into a condition, so the
// sentence the panel prints and the test that asserts the behaviour are the same number.
// It is deliberately a refusal and not a warning: a warning next to a button that still
// works is a dialog box, and the decision it produces is the one that gets shipped.
//
// "Seal anyway" is the way through, and it is a separate, named control - not a second
// press of the clamp, because a second press of the clamp is how a person opens a pass
// again, and one control must not mean two things.
inline constexpr double kSealCoverageMin = 0.50;

// The fraction that has to reach the analyser.  A take with no host audio yet (coverage
// reports 1.0 for "nothing handed over") is not refused: there is nothing to be short of.
inline bool sealRefused (const Facts& f)
{
    return f.haveData && ! sealed (f) && f.coverage < kSealCoverageMin;
}

// The refusal, in the words the person needs: what is missing, how much, and the one
// control that overrides it.  Both numbers are printed - a refund of "too little audio"
// with no number is the kind of message users learn to click through.
inline std::string sealRefusalLine (const Facts& f)
{
    const long pct = (long) std::llround (std::clamp (f.coverage, 0.0, 1.0) * 100.0);
    const long need = (long) std::llround (kSealCoverageMin * 100.0);
    std::string s = "Only " + std::to_string (pct) + "% of the take reached the analysis";
    if (f.dropped > 0)
        s += " (" + std::to_string (f.dropped) + " samples dropped)";
    s += ". Sealing needs " + std::to_string (need) + "%: the correction would be solved "
         "from a fraction of what you played.";
    return s;
}

// SHORT ENOUGH FOR THE PILL ROW.  The long sentence above is the tooltip; this is what
// fits beside the clamp at 1024 px, and it is the same number.
inline std::string sealRefusedWord (const Facts& f)
{
    const long pct = (long) std::llround (std::clamp (f.coverage, 0.0, 1.0) * 100.0);
    return "TOO LITTLE HEARD " + std::to_string (pct) + "%";
}


// The invitation before there is a take, and the state sentence while one is open.  These
// were in this file before the seal learned to name who ended it; they are kept because the
// header still draws them for the two states that have no "who" to name.
inline std::string stateSub (const Facts& f)
{
    if (! f.haveData) return "press the clamp to stop";
    if (sealed (f))   return sealedSub (f);
    return "correction live";
}

// The word on the clamp itself.  This is the answer to "where does it start and where do
// I stop it": the control carries its own verb, in the same place, in both states.
inline std::string clampVerb (const Facts& f)
{
    if (sealed (f)) return "OPEN";
    return "STOP";
}

inline std::string clampSub (const Facts& f)
{
    if (sealed (f)) return "TAP TO LISTEN ON";
    return "TAP WHEN THE TAKE ENDS";
}

// ---------------------------------------------------------------------------
// The scan: what Ozone's Match EQ and smart:EQ both make visible, and this panel did not.
//
// A learn pass has an end that is not the user's finger: the solver has a trust threshold,
// and until it is reached the numbers are coarse.  The panel knew the threshold (it is the
// auto-stop dial) and it knew the seconds; it printed the seconds only, so "have I scanned
// enough, and is it scanning at all" had to be inferred from a number going up.
//
// `scanPercent` is against the threshold, not against the safety cap: 100% means "the
// solver has what it asked for", and the cap is a different thing that must not look like
// progress.
//
// **-1 now means "there is no finish line to be a percentage of".**  With `decide after = 0`
// the plugin waits for the end of the take, so "how far to the threshold" does not exist
// and a percentage would be an invention - worse, "100%" would be a lie that reads as
// "finished" over a take it is still hearing.  The wording carries the truth instead:
// `SCANNING ALL`, and the bar says how much has been heard so far.
inline int scanPercent (const Facts& f)
{
    if (f.trustSeconds <= 0.0) return -1;
    const double p = 100.0 * f.heardSeconds / f.trustSeconds;
    return int (std::llround (std::min (100.0, std::max (0.0, p))));
}

// One word for the header's second line, so a glance answers "is it scanning".
inline std::string scanWord (const Facts& f)
{
    if (sealed (f)) return "SCANNED";
    if (! f.haveData) return "READY TO SCAN";
    const int p = scanPercent (f);
    // "SCANNING ALL", not "SCANNING": the question this pill exists to answer is whether the
    // pass covers the whole take, and a bare "SCANNING" leaves the reader to guess.  It is
    // also narrower than the "SCANNING 100%" it replaces (143.9 px against 155.6), so the
    // pill that carries it is one of the shorter ones rather than the longest.
    return p < 0 ? std::string ("SCANNING ALL")
                 : ("SCANNING " + std::to_string (p) + "%");
}

// The strip inside the take bar. VOICE seconds are Analyzer frames accepted by its adaptive
// activity gate (rmsDb > max(p10 + 9 dB, p95 - 42 dB) and > -70 dB, after 30 history frames),
// not source-classified singing. Frames below that gate (including settled exact-zero frames)
// do not count; quiet noise above the gate can, and an overlapping window at a voice-to-silence
// boundary may still pass. TAKE instead counts each whole, open/unfrozen learning block unless
// bypassed, when either channel has any nonzero sample: it includes quiet nonzero noise and the
// zero samples inside a mixed block, but excludes all-zero blocks and time with no callback.
// A short pass says COARSE if it did not reach trust.
inline std::string scanLine (const Facts& f)
{
    const std::string secs = std::to_string ((long long) std::llround (f.heardSeconds)) + " s";
    if (sealed (f))
    {
        if (f.trustSeconds > 0.0 && f.heardSeconds + 0.5 < f.trustSeconds)
            return "VOICE " + secs + " OF " + std::to_string ((long long) std::llround (f.trustSeconds))
                 + " s  \xc2\xb7  COARSE";
        return "VOICE " + secs;
    }
    const int p = scanPercent (f);
    // The header already says whether the pass ends by the user or by a dial. This strip
    // labels the other metric: VOICE-proxy seconds accepted by Analyzer's activity gate.
    if (p < 0) return "VOICE " + secs;
    return "SCAN " + std::to_string (p) + "%  \xc2\xb7  VOICE " + secs;
}

// How much of the decision is frozen and how much moves - the answer to "static or
// dynamic", as one line, with the live number at the end.
//
// `movingLayers` is counted against `bands`, but a moving layer is not one of the bands:
// the stabilizer has its own ten-band grid and the tracked layers sit on the note.  So the
// line never adds them into one total that would be a lie; it prints the frozen count and
// the moving count side by side, and the dB the moving ones are taking off right now.
inline std::string layerLine (const Facts& f)
{
    if (! f.committed)
        return std::string();

    std::string s = "STATIC " + std::to_string (f.bands);
    if (f.dynamicLayers > 0)
    {
        s += "  \xc2\xb7  DYNAMIC " + std::to_string (f.dynamicLayers);
        // the live number, one decimal, and it only appears when the layer is doing
        // something: a permanent "LIVE 0.0 dB" is a number nobody reads
        char buf[32];
        std::snprintf (buf, sizeof buf, " %.1f dB", f.movingDb);
        s += "  \xc2\xb7"; s += buf;
    }
    else
        s += "  \xc2\xb7  DYNAMIC 0  \xc2\xb7  STILL";
    return s;
}

// What runs by itself, and **when it stops**.  This line has now been been wrong twice, in
// opposite directions, and the second time is the instructive one.
//
// It began as "AUTO: GAIN + DYNAMIC + STOP BY YOU", which was half true.  A five-minute cap
// was then made the default ("a pass nobody stops would listen forever"), and the line was
// rewritten to name it - "SCANS TO THE 5 MIN CAP" - which was honest *at the time*.  Then
// the cap stopped being the default, on the product rule that the number of EQ points has
// to come out of the whole take, and an eight-minute vocal is a normal vocal.  The rule
// changed; this string did not.  So the panel went on telling every user that an unattended
// pass would end itself at five minutes, when in fact nothing would ever end it and the
// count beside it would never stop climbing.  A sentence about stopping that names the wrong
// stopper is worse than no sentence: it is the one the user waits for.
//
// The three states are now the three states the core actually has:
//
//   dial set     SCANS TO 21 s, THEN STOPS ITSELF  ·  6 s LEFT
//   no dial      SCANS UNTIL YOU STOP IT  ·  84 s TAKE
//   already past it  (dial set, clock over) SCANS TO 21 s, THEN STOPS ITSELF  ·  0 s LEFT
//
// TAKE seconds are whole processBlock durations for learning blocks with at least one
// nonzero sample across either channel. All-zero blocks and host time without callbacks do
// not advance it; a mixed block counts in full, including its zero samples. Quiet nonzero
// noise and gaps represented by nonzero samples count. This is not VOICE: VOICE is analyzer
// frames passing the adaptive activity gate described above.
inline std::string stopRuleLine (double stopAtSeconds, bool dialled, double takeSeconds)
{
    const std::string take = std::to_string ((long long) std::llround (takeSeconds));
    if (! dialled)
        return "SCANS UNTIL YOU STOP IT  \xc2\xb7  " + take + " s TAKE";
    const double left = std::max (0.0, stopAtSeconds - takeSeconds);
    const std::string at   = std::to_string ((long long) std::llround (stopAtSeconds));
    const std::string rest = std::to_string ((long long) std::llround (left));
    return "SCANS TO " + at + " s, THEN STOPS ITSELF  \xc2\xb7  " + rest + " s LEFT";
}

// The footer's summary of what needs no hand.  The gain match is measured on every pass and
// needs no hand; the dynamic layers run when there is a decision to carry, which is what
// `committed` says.  It used to claim "+ DYNAMIC" unconditionally once committed, including
// on the passes where the stabilizer's amount was at zero and no layer was in the path -
// so the panel advertised a feature that was switched off underneath it.
inline std::string autoLine (const Facts& f)
{
    std::string s = "AUTO: GAIN";
    if (f.committed && f.dynamicLayers > 0) s += " + DYNAMIC";
    return s;
}

} // namespace aeq::copy
