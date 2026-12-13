// Geddo AEQ core - no JUCE, no allocation in the audio path once prepared.
//
// Signal chain (this is deliberately the FIRST insert in the chain):
//    input trim -> DC/rumble -> adaptive 24 dB/oct HPF -> corrective EQ cascade
//    -> dynamic de-esser -> output trim
//
// The analysis runs on a background thread over whatever the DAW plays, so the
// user can let the take run from beginning to end and the plugin keeps learning.
#pragma once
#include <atomic>
#include <mutex>
#include <array>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>

#include "Analyzer.h"
#include "Biquad.h"
#include "DeEsser.h"
#include "TrackedBand.h"
#include "Stabilizer.h"
#include "Profile.h"
#include "../model/StudioReference.h"
#include "DynamicProfile.h"
#include "EqSolver.h"
#include "ProblemDetector.h"
#include "../model/TargetCurve.h"
#include "../model/WarnThresholds.h"

namespace aeq {

struct RestoreSettings {
    // analysis
    bool   learn = true;             // keep accumulating while playing
    bool   autoApply = true;         // apply the solved correction automatically
    int    maxBands = 5;
    int    mode = 0;                 // 0 = Restore (fix problems), 1 = Match corpus
    double maxGainDb = 3.5;          // restore stays gentle: this is not a re-voice
    double correctionAmount = 1.0;   // 0..1 - the "standard %" macro

    // manual overrides / user intent
    double hpfHz = 0.0;              // 0 = decide from the measurement
    double deEssAmount = 0.0;        // 0..1, 0 = decide automatically
    double airTrimDb = 0.0;          // user lift above 8 kHz
    bool   bypass = false;

    // taste axes from the corpus study: warmth <-> presence, body <-> air
    double axis1 = 0.0;              // -1 .. +1
    double axis2 = 0.0;              // -1 .. +1

    // The stabilizer's strength, 0..1.  0 takes the bank out of the path entirely.
    // The user asked for a plug-in that keeps the take *on* the curve while it plays,
    // not only one that draws a curve once; this is that layer's amount.
    double stabilizer = 1.0;

    // How much sung audio to collect before the decision is *trusted* - it sets
    // `state().settled`, and the solver keeps refining until it is true.  0 means "trust
    // at once", which is what the CLI and the offline gates want.
    // 0 = wait for the end of the take (the product default).  > 0 = decide after that many
    // seconds of sung audio.
    double settleSeconds = 0.0;
    // Apply the moment a decision exists, with no fade - what a measurement harness wants
    // and what a person never does.  Separate from `settleSeconds` because the two used to
    // be the same field and the new default could not be expressed.
    bool applyImmediately = false;

    // Stop the pass by ourselves after this many seconds.  0 - the plugin's default -
    // means the pass ends when the *person* ends it, which is the whole product.  The
    // CLI and the gates set it, because they have nobody to press the clamp.
    //
    // This used to be `settleSeconds`, and the two ideas were one knob: the plugin
    // stopped itself 45 s into a take, froze the decision, and then the panel said
    // "STOPPED BY YOU" and "nothing moves on its own" over a decision the user had not
    // made.  Readiness and stopping are different questions and now they are different
    // numbers.
    double autoStopSeconds = 0.0;

    // The width at which two spectra are compared in Match, in octaves (FWHM of the
    // smoothing kernel).  Two voices are compared as *shapes*; at 1/12 octave a 1/12-octave
    // band is narrower than the spacing between a singer's harmonics, so a band-by-band
    // difference measures where each singer's harmonics happen to fall rather than how the
    // voice is balanced.  Measured on the 15 reference stems (analysis/scripts/loo_match.py):
    // at 1/12 octave a stem sits 12 dB from his own consensus, and the number falls to a
    // couple of dB by 1/6.  0 disables smoothing (only meaningful when target and take were
    // measured the same way and are already comparable).
    double compareWidthOct = 1.0 / 6.0;

    // The most a *hand-set* automatic stop is allowed to mean.  It is no longer a ceiling
    // on the default pass: "scan the whole take" means the take's own length is the only
    // limit, and a take can be longer than five minutes.  A caller that sets
    // `autoStopSeconds` gets it clamped to this, and a caller that sets nothing waits for
    // the transport.
    static constexpr double kHardCapSeconds = 300.0;
};

// The display spectrum: a 120 ms moving average plus its peak hold, published as
// often as the plugin's pump timer runs.  Separate from RestoreState because it
// changes ~25 times a second and the state changes four times.
struct LiveSpectrum {
    std::vector<double> freqs, liveDb, peakDb;
    unsigned long long version = 0;
    bool valid = false;
};

// One dynamic layer: a band that sits on a harmonic of the singer's pitch, follows
// it, and holds that harmonic at the level the take had.  The numbers are decided at
// commit (they come from the take) and are saved with the project, because a restored
// project must sound the same without listening to the vocal again.
struct TrackedSpec {
    int    harmonic  = 1;
    double q         = 4.0;
    double detectQ   = 12.0;    // matches the analyser's 1/12-octave bands
    double targetDb  = -30.0;   // level to hold, dBFS
    double rangeDown = 6.0;
    double rangeUp   = 0.0;
    double glideMs   = 25.0;
    double deadBandDb = 3.0;
    // from the corpus table (DynamicProfile.h): how many dB this harmonic should move per
    // dB the voice gets louder, and the loudness of the take it was learned on
    double slopeDb   = 0.0;     // 0 = hold the level, 1 = let it follow loudness
    double loudRefDb = -30.0;
    double attackMs   = 20.0;
    double releaseMs  = 250.0;
};
constexpr int kTrackedMax = 4;      // storage; at most two layers are ever chosen

struct RestoreState {
    std::vector<BandSpec> corrective;   // what the solver produced
    std::vector<BandSpec> resonance;    // narrow static-resonance cuts
    double hpfHz = 0.0;
    double deEssThresholdDb = -30.0;
    double deEssMaxGrDb = 0.0;
    std::vector<Problem> problems;
    double distBeforeDb = 0.0, distAfterDb = 0.0;
    double fixBeforeDb = 0.0, fixAfterDb = 0.0;   // over the regions we acted on
    // Distance from the take's shape to the *reference profile* the user loaded, before
    // the curve and after it, in dB RMS over 120 Hz - 13 kHz.  This is the number that
    // answers "is it like the record I chose yet", and it is the only honest one: a
    // curve that looks close on a graph and leaves the gap at 4 dB is not close.
    double gapBeforeDb = 0.0;
    double gapAfterDb  = 0.0;
    bool   gapValid    = false;

    double measuredF0 = 0.0;
    int    trackedLayers = 0;       // bands in the path that follow the pitch
    double analyzedSeconds = 0.0;   // sung audio analysed so far
    // The take's own pitch.  Published because the card's numbers are claims about a
    // specific voice: "never notch a harmonic of the note being sung" is a rule that needs
    // the note, and a test that cannot see it cannot check the rule.
    double medianF0 = 0.0;          // Hz, 0 = not measured (a restored take has no pitch)
    double f0Confidence = 0.0;      // 0..1: share of voiced frames agreeing with the median.
                                    // The panel prints medianF0, and a printed pitch with no
                                    // confidence is a claim the tracker cannot support.
    bool   settled = false;         // enough audio to trust the numbers
    bool   valid = false;
};

class RestoreCore {
public:
    // The one Q the stabilizer runs at - it lives in Stabilizer.h, where the filter is, so
    // the learn bank and the running bank cannot disagree about it.
    static constexpr double kStabQ = Stabilizer::kQ;

private:
public:
    // The workflow the product is built around: listen to the whole take, the user
    // stops it, then it is frozen.
    //
    //   Learning   the audio passes through *bit-exactly* (verified by
    //              Tests/test_commit.cpp): a tool that is still listening must not
    //              be mixing.  Everything the analyser sees is accumulated here.
    //   Committed  one decision, solved from the whole take, applied with a 200 ms
    //              fade and then frozen.  Only the dynamic layers move afterwards.
    enum class Phase { Learning, Committed };

    Phase phase() const { return Phase(phase_.load(std::memory_order_acquire)); }
    bool  committed() const { return phase() == Phase::Committed; }
    // Frozen = the user stopped the pass, so the decision may not be re-solved.
    // Distinct from `committed()`, because "settle 0" (the CLI and the offline gates)
    // means "apply as soon as a decision exists and keep refining" - that one is
    // committed but not frozen.
    bool  frozen() const { return frozen_.load(std::memory_order_acquire); }

    // Stop the learn pass and freeze the decision.  Called from the message thread
    // (the editor's Stop button) or the analysis thread; never from audio.
    void commit() {
        {
            std::lock_guard<std::mutex> lk(analyzeMx_);
            drainFromAudioThread();
            refreshLocked();
        }
        phase_.store(int(Phase::Committed), std::memory_order_release);
        frozen_.store(true, std::memory_order_release);
        // commit() is what the clamp calls: this pass ended because a hand ended it.
        autoStopped_.store(false, std::memory_order_release);
        // Make the audio thread read the pending slot even if it had already adopted the
        // previous one.  Without this, a Stop pressed between two timer ticks found
        // `pendingSeen_ == true` and the decision - the whole point of the product - was
        // simply not applied until the next solve, which (once frozen) never comes.
        pendingSeen_.store(false, std::memory_order_release);
        version_.fetch_add(1, std::memory_order_release);
    }

    // Put a saved decision back, already committed and frozen - what a DAW does when
    // it reopens a project: the user's answer is restored, not recomputed.
    void restoreDecision(const RestoreState& st) {
        {
            std::lock_guard<std::mutex> lk(stateMx_);
            state_ = st;
            state_.valid = true;
            state_.settled = true;
        }
        phase_.store(int(Phase::Committed), std::memory_order_release);
        frozen_.store(true, std::memory_order_release);
        // no fade: this is the state the user saved - and the audio thread is the one
        // that sets it, one block later, so the write cannot land inside a block
        restoreGain_.store (true, std::memory_order_release);
        bandsDirty_.store (true, std::memory_order_release);
        version_.fetch_add(1, std::memory_order_release);
    }

    // Put back the *take* a restored decision was solved from.
    //
    // A saved project restores the answer (`restoreDecision`) but not the measurement
    // it came from, and the audio of a reopened project is not being learned: the
    // analyser is never fed again, `refreshLocked()` returns early because it has no
    // window, and therefore `resolveNow()` - which is how every control that changes
    // the *rule* re-solves (strength, mode, the taste axes, the low cut) - has nothing
    // to re-solve from.  The dial turned and the audio did not change; an outside
    // review found it on the band at 1981 Hz (test_reopen.cpp is that finding, as a
    // gate).
    //
    // So the profile travels with the project, the same way a reference profile does,
    // and it is exactly the profile the decision was solved from: `captureProfile()`
    // at commit time returns the analyser's own band levels.  Restored, it is used as
    // the measurement whenever the analyser has no window, which is precisely the
    // reopened-project case - a live window always wins, because a live take is newer
    // than the one on disk.
    void restoreMeasurement (const Profile& p, double analyzedSeconds = 0.0,
                             double amountAtSave = 1.0) {
        if (! p.valid()) return;
        std::lock_guard<std::mutex> lk (analyzeMx_);   // message thread: waiting is fine
        // Every vector `Measurements` can hand to the detector is filled to the grid's
        // own length here.  A partially-filled measurement is not "one field short": the
        // detector indexes `excessMean[i - 3]` and `[i + 3]` without a bounds check, and
        // the first version of this function left it empty - an ASan build caught the
        // read before it shipped (test_reopen.cpp under -fsanitize=address).
        //
        // What is *not* in a profile is left at a value that means "not measured", so a
        // restored take cannot invent statistics: the resonances need `excessMean >= 4.5`
        // and the harmonic-envelope checks skip a band at -120 dB.  The sibilance, the
        // clip rate, the noise floor and the dynamic range are all "nothing here", which
        // is honest - those were measured with code this profile does not carry, and
        // guessing them would put a warning on the panel that no audio produced.
        const size_t n = p.freqs.size();
        restored_ = Measurements{};
        restored_.freqs = p.freqs;
        restored_.bandDb = p.db;
        restored_.bandSdDb.assign (n, 0.0);
        restored_.excessMean.assign (n, 0.0);
        restored_.excessSd.assign (n, 0.0);
        restored_.envDb.assign (n, -120.0);
        restored_.envSdDb.assign (n, 0.0);
        restored_.envFrames.assign (n, 0);
        restored_.sibMed = restored_.sibP90 = restored_.sibP99 = -120.0;
        restored_.nActive = int (p.frames);
        restored_.activeFraction = 1.0;
        restored_.medianF0 = 0.0;          // not part of a profile; the saved decision
        restored_.f0Confidence = 0.0;      // measured, not restored
        restoredSeconds_ = analyzedSeconds; // carries the f0 and the low cut it produced
        // The saved curve's bands were already scaled by the strength the project was
        // saved with.  To move them to a new strength the same way the live path does,
        // the old strength has to travel too - it is a parameter, so the editor has it.
        restoredAmount_ = amountAtSave;
        // and the notches the decision already contains: a restored take has no
        // `excessMean` for the detector to re-derive them from, so these are the ones
        // every later re-solve scales.  `restoreDecision` has already put them in the
        // state, which is why they are read here and not from the profile.
        {
            std::lock_guard<std::mutex> lk (stateMx_);
            restoredReso_ = state_.resonance;
            std::sort (restoredReso_.begin(), restoredReso_.end(),
                       [] (const BandSpec& a, const BandSpec& b) { return a.f0 < b.f0; });
        }
        hasRestored_ = true;
    }
    bool hasRestoredMeasurement() const { return hasRestored_; }
    // A reopened project whose take did not travel with it (saved before the take was
    // stored): the curve still applies, but a re-solve has nothing to work from, and the
    // panel must be able to say so instead of letting a dial turn for nothing.
    void markTakeUnavailable() { takeMissing_ = true; }
    bool takeAvailable() const { return hasRestored_ || analyzer_.ready(); }

    // Solve the take again, now, with the settings as they are - for a control that
    // changes the *rule* rather than the audio (mode, the strength macro, the taste
    // axes).  Without this those controls did nothing at all while the pass was sealed:
    // the solve only ran at commit, and commit had already happened.  A frozen decision
    // may not move on its own, but it must move when the user moves it.
    void resolveNow() {
        const bool wasFrozen = frozen();
        frozen_.store (false, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lk (analyzeMx_);
            drainFromAudioThread();
            refreshLocked();
        }
        if (wasFrozen) frozen_.store (true, std::memory_order_release);
        version_.fetch_add (1, std::memory_order_release);
    }

    // Open the take again without throwing a second of it away.  A stop made one
    // phrase early should cost one click, not the whole pass: this keeps every sample
    // already measured, keeps the correction that is currently in the path, and lets the
    // analysis continue, so the next stop solves from the longer take.
    void reopen() {
        frozen_.store (false, std::memory_order_release);
        // Committed stays Committed on purpose: the correction that is already in the
        // signal path must keep playing while the pass listens on.  "Committed and not
        // frozen" is its own state and the panel says so ("OPEN"); the fade is only for
        // the moment a decision first lands.
        version_.fetch_add (1, std::memory_order_release);
    }

    // How many of the bands in activeBands() are corrective - i.e. how many of them a
    // trim can address.  Trims are keyed by the index into state_.corrective, and the
    // window shows a filtered list, so without this number a drag on the third visible
    // band would write the trim of whichever band happened to be third in the array.
    int correctiveCount() const {
        std::lock_guard<std::mutex> lk (stateMx_);
        return static_cast<int> (state_.corrective.size());
    }

    // Forget everything and listen again (the editor's "learn again").
    void relearn() {
        frozen_.store(false, std::memory_order_release);
        phase_.store(int(Phase::Learning), std::memory_order_release);
        reset();
        version_.fetch_add(1, std::memory_order_release);
    }

    // How many bands of `activeBands()` are the moving layers (they come last, so this is
    // also the index where they start).
    int movingBandCount() const {
        std::lock_guard<std::mutex> lk (stateMx_);
        const int nb = stabPubCount_.load(std::memory_order_relaxed);
        int n = 0;
        for (int i = 0; i < nb; ++i)
            if (std::abs(stabPubGain_[size_t(i)].load(std::memory_order_relaxed)) >= 0.02) ++n;
        return n;
    }

    // The dynamic layers currently in the signal path (0 when nothing was committed).
    int trackedCount() const { return trackedActive_; }
    TrackedSpec trackedSpec(int i) const {
        return (i >= 0 && i < trackedActive_) ? trackSpec_[size_t(i)] : TrackedSpec{};
    }
    // What a layer is doing right now - for the editor's readout ("٦٠٠ هرتز · −٥.٤ dB")
    // and for the tests.  Published as atomics: the band itself is written by the audio
    // thread only, and a torn double would show a random frequency on screen.
    double trackedLevelDb(int i) const {
        return (i >= 0 && i < kTrackedMax) ? trackedPubLevel_[size_t(i)].load(std::memory_order_relaxed) : -120.0;
    }
    // What the STATIC band nearest to `hz` is taking off at this instant, via the stabilizer
    // band that covers it.  This is the number the card's live bar draws, and it is the honest
    // one: a static band's own gain is fixed and known, so a bar that showed it would be a
    // decoration.  What MOVES is the stabilizer holding the level under that band, and that is
    // what a person watching a vocal wants to see - the difference between "this band is 2.5 dB
    // down" and "this band is 2.5 dB down and 0.8 dB of it is happening right now".
    //
    // Returns 0.0 when nothing is moving, which is the truthful answer for a settled take and
    // the reason the bar disappears instead of sitting at a permanent half-mast.
    double liveCutDbNear(double hz) const {
        if (hz <= 0.0) return 0.0;
        const int n = stabPubCount_.load (std::memory_order_relaxed);
        double best = 0.0, bestDist = 1e30;
        for (int i = 0; i < n; ++i) {
            const double f = stabPubHz_[size_t (i)].load (std::memory_order_relaxed);
            if (f <= 0.0) continue;
            // log distance: an octave is an octave at 100 Hz and at 10 kHz
            const double d = std::abs (std::log2 (f / hz));
            if (d < bestDist) { bestDist = d; best = stabPubGain_[size_t (i)].load (std::memory_order_relaxed); }
        }
        // beyond ~a semitone and a half the nearest band is not "this band" any more
        return bestDist < 0.16 ? best : 0.0;
    }

    double trackedGainDb(int i) const {
        return (i >= 0 && i < kTrackedMax) ? trackedPubGain_[size_t(i)].load(std::memory_order_relaxed) : 0.0;
    }
    double trackedSlope(int i) const {
        return (i >= 0 && i < kTrackedMax) ? trackSpec_[size_t(i)].slopeDb : 1.0;
    }
    // ---- the stabilizer (public, because the editor draws it) ------------------
    int stabilizerBands() const { return stabPubCount_.load(std::memory_order_relaxed); }
    double stabilizerHz(int i) const {
        return (i >= 0 && i < Stabilizer::kMaxBands) ? stabPubHz_[size_t(i)].load(std::memory_order_relaxed) : 0.0;
    }
    double stabilizerGainDb(int i) const {
        return (i >= 0 && i < Stabilizer::kMaxBands) ? stabPubGain_[size_t(i)].load(std::memory_order_relaxed) : 0.0;
    }
    double stabilizerLevelDb(int i) const {
        return (i >= 0 && i < Stabilizer::kMaxBands) ? stabPubLevel_[size_t(i)].load(std::memory_order_relaxed) : -120.0;
    }
    double stabilizerTargetDb(int i) const {
        return (i >= 0 && i < Stabilizer::kMaxBands) ? stabPubTarget_[size_t(i)].load(std::memory_order_relaxed) : -120.0;
    }
    // The sum of the bands that are cutting right now - what the panel shows as one
    // number, because ten numbers moving is not a readout, it is decoration.
    double stabilizerTotalDb() const { return stabPubTotal_.load(std::memory_order_relaxed); }

    // ---- the whole moving layer, as two numbers -------------------------------
    // "Is it static or dynamic?" is not a mood, it is these two readings: how many layers
    // are moving the signal right now, and by how much in total.  The frozen curve is
    // deliberately not in either number - it is the part that cannot move.
    double movingDbNow() const { return movingPubDb_.load(std::memory_order_relaxed); }
    int    movingLayersNow() const { return movingPubCount_.load(std::memory_order_relaxed); }
    double deEssGainReductionDb() const { return deEssPubGr_.load(std::memory_order_relaxed); }

    // The de-esser's static setting: the most it may take off (0 = not engaged at all).
    double deEssMaxGr() const { return state_.deEssMaxGrDb; }

    // ---- listen mode: what the correction is doing, on its own -------------------
    //
    // A person mixing this needs to hear the *correction* on its own, for the same reason
    // every engineer solos a band: "is it doing the right thing" is not a question a full
    // mix answers.  Three modes, meant to be used in this order - delta to hear the shape
    // of the move, a band to hear one decision, off to hear the result.
    //
    // The contract, because a listen mode that leaks into a render ruins a session:
    //   * it is **never** saved in the state and is reset to Off whenever a project opens;
    //   * it is **not** automatable - there is no APVTS parameter, only a plain atomic
    //     written from the message thread;
    //   * it changes only the *output samples*.  It never touches the decision, the
    //     analysis, the level match or the peak ceiling, so switching it off returns the
    //     exact processing that was there before;
    //   * while it is on the panel says so permanently - `listeningInsteadOfProcessing()`
    //     is the predicate both the banner and the render gate read.
    //
    // The delta is (wet - dry): the correction with the voice subtracted.  It is the
    // safest listen mode there is, because it cannot be mistaken for a vocal.
    enum class Listen : int { Off = 0, Delta = 1, Band = 2 };

    Listen listenMode() const { return Listen (listen_.load (std::memory_order_acquire)); }

    // Which band is soloed, -1 for none.  Indexes `activeBands()`, so it covers the
    // corrective bands, the resonances and (last) the tracked layers - the numbering the
    // cards already show, which is the only numbering the user has ever seen.
    int listenBand() const { return listenBand_.load (std::memory_order_acquire); }

    // Message thread only.  Selecting a band implies Band mode; Band mode with no band is
    // treated as Off, because a solo with nothing in it is silence pretending to be a
    // feature.
    void setListen (Listen m, int band = -1) {
        if (m == Listen::Band && band < 0) m = Listen::Off;
        listenBand_.store (m == Listen::Band ? band : -1, std::memory_order_release);
        listen_.store (int (m), std::memory_order_release);
    }

    bool listeningInsteadOfProcessing() const { return listenMode() != Listen::Off; }

    double trackedCentreHz(int i) const {
        return (i >= 0 && i < kTrackedMax) ? trackedPubHz_[size_t(i)].load(std::memory_order_relaxed) : 0.0;
    }

    // Put saved layers back with the project file.  Goes through the same pending slot
    // as a solved decision, so the audio thread picks it up in pollAndApply().
    void setTrackedLayers(const std::vector<TrackedSpec>& v) {
        std::lock_guard<std::mutex> lk(pendingMx_);
        const int n = std::min<int>(int(v.size()), kTrackedMax);
        for (int i = 0; i < n; ++i) pendingTrack_[size_t(i)] = v[size_t(i)];
        pendingTrackCount_ = n;
        pendingSeen_.store(false, std::memory_order_release);   // make the audio thread look
    }

    void prepare(double sampleRate, int maxBlockSize) {
        fs_ = sampleRate;
        maxBlock_ = std::max(1, maxBlockSize);
        analyzer_.prepare(fs_);
        learnStab_.prepare(fs_);
        beginLearnBank();
        // One filter per channel.  There used to be one of each, shared by both channels,
        // and the note below explains what that did to the audio.
        for (auto& h : hpf_) { h.prepare(fs_); h.set(80.0, fs_); }
        for (auto& d : deEsser_) d.prepare(fs_);
        stab_.prepare(fs_);
        stab_.setAmount(settings_.stabilizer);
        eqLeft_.reset();
        eqRight_.reset();
        for (auto& h : hpf_) h.reset();
        for (auto& d : deEsser_) d.reset();
        for (auto& t : tracked_) t.reset();
        inAvg_ = outAvg_ = 0.0;
        outGain_ = 1.0;
        peakSm_ = dryPeakSm_ = 0.0;
        scratch_.assign(maxBlock_, 0.0f);   // kept for the report; processBlock never trusts it
        // The solo path's own filter memory.  Reserved here, on the message thread, before
        // a single block is processed: processBlock may only ever *write* into these.
        soloL_.prepare(fs_);
        soloR_.prepare(fs_);
        soloSpec_ = BandSpec{};
        state_.valid = false;
        updateBands();      // prepare() runs before a block can be processed: no audio thread yet
    }

    // Ask for a reset.  The two halves are performed on the two threads that own the
    // objects - the DSP state on the audio thread, the analyzer on the analysis thread -
    // because doing it here, where the caller is the editor, is a data race with
    // processBlock().  ThreadSanitizer found that exact race in 1.2.18 (a write inside
    // reset() against a read in processBlock), and it is the same shape as the crash that
    // took the plugin out of FL Studio at 1.2.2.
    void reset() {
        resetDsp_.store (true, std::memory_order_release);
        resetAnalysis_.store (true, std::memory_order_release);
        version_.fetch_add(1, std::memory_order_release);
    }

private:
    // audio thread only
    void resetDspNow() {
        applyGain_ = 0.0;
        eqLeft_.reset(); eqRight_.reset();
        for (auto& h : hpf_) h.reset();
        for (auto& d : deEsser_) d.reset();
        for (auto& t : tracked_) { t.prepare(fs_); t.reset(); }
        trackedActive_ = 0;
        stab_.prepare(fs_);
        stab_.setBands(nullptr, 0);
        stabPubCount_.store(0, std::memory_order_relaxed);
        stabPubTotal_.store(0.0, std::memory_order_relaxed);
        // both locks are attempted, never waited on: a mutex that blocks the audio
        // thread is a dropout, and the caller of a reset can be a user clicking twice
        if (auto lk = std::unique_lock<std::mutex> (stateMx_, std::try_to_lock); lk.owns_lock())
            state_ = RestoreState{};
        if (auto lk = std::unique_lock<std::mutex> (pendingMx_, std::try_to_lock); lk.owns_lock())
            pendingTrackCount_ = 0;
        updateBands();          // we are the audio thread: this is the only thread that may
    }

    // ---- the non-finite guard -------------------------------------------------
    //
    // A host delivers a NaN or an Inf when something earlier in its own chain
    // produced one: a synth that blew up, a denormal that overflowed, an automation
    // ramp stepped off the end of its range.  It is one sample, and it is not this
    // plugin's fault - but an IIR filter *remembers*, so one bad sample poisoned
    // every section's delay line and the channel stayed silent for ever.  Measured
    // before this guard existed: 412 of 512 samples came back non-finite, then
    // 512 of 512 on every block after it, with no message and no way back except
    // `reset()` - which throws the take away.
    //
    // The rule here is the narrow one: notice it, clear the memory it poisoned, and
    // carry on with the same decision.  It is deliberately NOT a reset:
    //   * the committed curve, the take, the analyser and the meter are untouched -
    //     `8d` in test_bounds is the check that they survive;
    //   * only the delay lines, the envelopes and the smoothed gains are zeroed,
    //     because those are the state an IIR filter "remembers";
    //   * and it costs one pass over the output block only, on the blocks that
    //     actually contain a bad sample - a clean block pays a single comparison
    //     per sample, not a branch per filter.
    //
    // The level match is zeroed too, on purpose: its two averages are the only
    // state that would carry the poison's energy forward in time, and rebuilding
    // them over 1.5 s is inaudible.  `outGain_` goes to unity rather than to its
    // previous value, because the previous value was computed from a NaN block.
    void sanitizeAfterNonFinite() {
        eqLeft_.reset(); eqRight_.reset();
        for (auto& h : hpf_) h.reset();
        for (auto& d : deEsser_) d.reset();
        for (auto& t : tracked_) t.reset();
        learnStab_.reset();
        stab_.reset();
        for (int i = 0; i < stabActive_; ++i) {
            stabPubGain_[size_t(i)].store(0.0, std::memory_order_relaxed);
            stabPubLevel_[size_t(i)].store(-120.0, std::memory_order_relaxed);
        }
        stabPubTotal_.store(0.0, std::memory_order_relaxed);
        inAvg_ = outAvg_ = 0.0;
        outGain_ = 1.0;
        peakSm_ = dryPeakSm_ = 0.0;
        // Read at this instant, not after the block: the stage that has just been cleared
        // starts carrying the recovery audio in the same callback, so a probe taken at the
        // end of the block cannot distinguish "cleared then refilled" from "never cleared".
        // This is the only place the zero is observable, and it is the claim the gate makes.
        {
            const auto e = sanitizerProbeNow();
            lastSanitizeEnergy_.store(e.eq + e.hpf + e.deEss + e.tracked + e.stab + e.levelMatch,
                                      std::memory_order_relaxed);
        }
        sanitizeCount_.fetch_add(1, std::memory_order_relaxed);
        nonFiniteBlocks_.fetch_add(1, std::memory_order_relaxed);
    }

    // analysis thread only
    // Point the learn bank at the grid, with cutting switched off.
    void beginLearnBank() {
        double hz[Stabilizer::kMaxBands] = {};
        const int n = Stabilizer::grid(hz, Stabilizer::kMaxBands);
        learnStab_.beginLearn(hz, n, kStabQ);
        learning_ = true;
        learnLoudDb_ = -30.0;
        learnLoudN_ = 0;
    }

    void resetAnalysisNow() {
        fifoRead_.store(fifoWrite_.load(std::memory_order_acquire), std::memory_order_release);
        fifoDropped_.store(0);
        // The delivery counter belongs to the *pair* of numbers `takeCoverage()` divides,
        // and the analyser's counter is reset one line down.  Clearing one and not the
        // other made coverage read 58.9 % on a take that reached the analyser in full, as
        // soon as a relearn happened mid-take - a false refusal, which is the failure mode
        // that matters here: a plugin that says "I only heard 59 % of your take" when it
        // heard all of it teaches people to press SEAL ANYWAY without reading it.
        samplesIn_.store(0, std::memory_order_relaxed);
        analyzer_.reset();
        // The pass clock belongs to the take, not to the decision: relearn means the whole
        // measurement starts over, so the automatic stop must start over with it.
        passSamples_.store (0, std::memory_order_relaxed);
        // ... and so does the transport.  A relearn while the transport is parked would
        // otherwise inherit "the take has ended" from the pass before it and decide from a
        // single window of it.  Clearing `rolled_` is what makes `takeEnded()` false again.
        rolled_.store (false, std::memory_order_release);
        ended_.store (false, std::memory_order_release);
        learnStab_.prepare(fs_);
        beginLearnBank();
        learnProgress_ = 0.0;
        // The published counter has to go too.  The DSP half clears state_, but
        // analyzedSeconds is republished by the next refresh - and a refresh right after a
        // reset returns early (the analyser is not "ready" until it has a window again),
        // so the window kept showing "HEARD 21.4 S" over a take it had just forgotten.
        // The control test in aeq_shot caught it: "and the take it had heard is gone".
        {
            std::lock_guard<std::mutex> lk (stateMx_);   // message thread: waiting is fine
            state_.analyzedSeconds = 0.0;
            state_.settled = false;
        }
    }

public:

    // ---------------------------------------------------------------- audio
    // Called once per block from the processor, before processBlock().  `playing` is what the
    // host's play head says; `false` also covers "the host gave us no play head at all", which
    // is why `takeEnded()` needs `rolled_` as well: without it every session that never
    // un-parked the transport would read as a finished take.
    void setTransport (bool playing, bool hasPlayHead) noexcept {
        const bool wasRolling = rolled_.load (std::memory_order_relaxed);
        if (playing && hasPlayHead) {
            rolled_.store (true, std::memory_order_release);
            ended_.store (false, std::memory_order_release);   // rolling again: a new pass
        } else if (wasRolling) {
            ended_.store (true, std::memory_order_release);
        }
    }

    // Resolve the soloed band against the bands actually in the path.  Audio thread, no
    // allocation: `activeBandsIntoLocked` writes into a caller buffer and `soloSpec_` is a
    // single fixed BandSpec.
    //
    // Only the *static* bands can be soloed by this path.  The tracked layers and the
    // stabilizer are block filters that hold state across samples and depend on the pitch
    // and loudness published for the block; running one of them on dry audio inside this
    // loop would measure a different signal than the one it was decided from, and a solo
    // that lies about the thing it is soloing is worse than no solo.  A band index past the
    // static ones resolves to "nothing" and the panel says so.
    void resolveSoloBand() {
        soloHasBand_ = false;
        if (listenMode() != Listen::Band) return;
        const int want = listenBand();
        if (want < 0) return;
        // Try the lock; never wait on it.  A miss leaves the previous selection playing for
        // one block, which is inaudible, while waiting would be a dropout.
        std::unique_lock<std::mutex> lk (stateMx_, std::try_to_lock);
        if (! lk.owns_lock()) return;
        const int n = activeBandsIntoLocked (soloScratch_.data(), int (soloScratch_.size()));
        if (want >= n) return;
        if (soloSpec_.f0 == soloScratch_[size_t (want)].f0
            && soloSpec_.q == soloScratch_[size_t (want)].q
            && soloSpec_.gainDb == soloScratch_[size_t (want)].gainDb
            && soloSpec_.type == soloScratch_[size_t (want)].type)
        {
            soloHasBand_ = true;          // unchanged: do not rebuild the cascade
            return;
        }
        soloSpec_ = soloScratch_[size_t (want)];
        const BandSpec one = soloSpec_;
        soloL_.setBands (&one, 1, fs_);
        soloR_.setBands (&one, 1, fs_);
        soloHasBand_ = std::abs (soloSpec_.gainDb) > 1e-6;
    }

    void processBlock(float* left, float* right, int n) {
        if (n <= 0) return;

        // The pass clock (passSeconds) is audio time: the samples the pass has been handed
        // while it is open.  Audio time and not wall time, because in a DAW the two only
        // agree while the transport rolls - and the promise ("it stops itself after five
        // minutes of take") is about the take.  Counting blocks of *digital silence* is
        // the one thing it refuses: a session left open with the transport stopped feeds
        // nothing but zeros, and a cap that counted them would seal an empty pass overnight.
        // A recorded take never sends exact zeros - its pauses are noise floor - so this
        // tells "the singer is between phrases" from "nothing is plugged in".
        if (settings_.learn && !settings_.bypass)
            samplesIn_.fetch_add(n, std::memory_order_relaxed);
        if (!frozen() && settings_.learn && !settings_.bypass) {
            bool anyAudio = false;
            for (int j = 0; j < n && ! anyAudio; ++j)
                anyAudio = left[j] != 0.0f || (right && right[j] != 0.0f);
            if (anyAudio) passSamples_.fetch_add (n, std::memory_order_relaxed);
        }

        // 0a. listen mode's band, resolved before the first sample of the block so every
        //     sample in it is heard through the same filter.
        if (listenMode() == Listen::Band) resolveSoloBand();

        // 0. apply anything another thread *asked* for.  Every object below is written
        //    only here, so "the editor changed something" never means "the editor wrote
        //    to a filter".
        if (resetDsp_.exchange (false, std::memory_order_acq_rel)) resetDspNow();
        if (bandsDirty_.exchange (false, std::memory_order_acq_rel)) {
            if (restoreGain_.exchange (false, std::memory_order_acq_rel)) applyGain_ = 1.0;
            updateBands();
        }

        // 0b. pick up any correction solved in the background.  Coefficients are
        //    only ever *applied* here, on the audio thread, so the processing
        //    objects are never written from another thread.
        pollAndApply();

        // 1. hand the analyser a mono view (a vocal is essentially mono) through a
        //    ring buffer, and nothing else.
        //
        //    The FFT-8192, the cepstrum and the pitch tracker used to run *inside*
        //    this callback: ~1000x the work of a biquad, once every 2048 samples,
        //    with a lock around it.  In FL Studio with a 512-sample buffer that is a
        //    multi-millisecond spike in a 10 ms budget - audible as the plugin
        //    stuttering and cutting out - and it allocated on the first frame, too.
        //    Analysis now happens on the timer thread (refresh() drains this FIFO);
        //    the audio thread only copies samples, which cannot fail, cannot block
        //    and cannot allocate.
        if (settings_.learn && !settings_.bypass) {
            unsigned long long w = fifoWrite_.load(std::memory_order_relaxed);
            const unsigned long long r = fifoRead_.load(std::memory_order_acquire);
            for (int j = 0; j < n; ++j) {
                if (w - r >= (unsigned long long) kFifoSize) {   // consumer is behind: drop
                    fifoDropped_.fetch_add(n - j, std::memory_order_relaxed);
                    break;
                }
                fifo_[size_t(w++ & kFifoMask)] = 0.5f * (left[j] + (right ? right[j] : left[j]));
            }
            fifoWrite_.store(w, std::memory_order_release);
        }
        if (settings_.bypass) return;

        // 1b. still learning: pass the audio through untouched, sample for sample.
        //     The chain is not run at all - not "at unity gain", not "bypassed by a
        //     flag inside the filters": not executed.  That is the only version of
        //     "learning changes nothing" that can be proved.
        if (!committed()) {
            applyGain_ = 0.0;
            return;
        }

        // 2. chain.
        //
        // The level match is measured, not estimated.  Removing a boom or a body
        // resonance takes energy out, and the vocal then sits quieter in the mix -
        // which is heard as "the plugin ruined the voice" even when every individual
        // move was right.  So the block's input and output energy are accumulated and
        // the gain is nudged toward "out = in" with a 1.5 s time constant: too slow to
        // ride the performance, fast enough that a correction does not change the
        // level of the track.  Limited to +-4 dB, so it can never become a level trick.
        // The reference is the signal *after* the low cut: removing rumble is the
        // job, and it must not be "compensated" back in as gain.  What is measured
        // against is only what the EQ and the de-esser then do to the voice.
        //
        // The wet signal is built into a scratch block rather than straight into the
        // buffer because of 3: the dynamic layers are block filters and they have to
        // sit *after* the static curve, not before it.  A hold placed before the curve
        // cuts twice - the restore it makes, then the curve's own dB on top of it - and
        // the core's own convergence gate (G5) caught exactly that as a pass that made
        // the take worse.
        double inSq = 0.0, outSq = 0.0;
        double wetPeak = 0.0;          // peak of the corrected signal, before the level match
        double dryPeak = 0.0;          // ... and of the same signal before the EQ touched it
        // outSq is taken on the *static* chain's output, not on the final signal: the
        // level match exists to give back what the curve took out of the voice, and a
        // dynamic layer is supposed to change the level of one harmonic - that is its
        // whole job.  Measuring after the layers let the match cancel up to 6 dB of a
        // 7.7 dB hold, i.e. it silently undid the feature (test_layers caught it).

        // 1d/3. the pitch feed for the dynamic layers: one report per block, from the
        // analyser, whose estimate arrives ~4 Hz.  The bands never step to it - they
        // glide in log-frequency, and need three agreeing reports before they believe an
        // octave-sized jump, because a tracker's octave slip is a chirp if it is taken.
        if (trackedActive_ > 0) {
            const double f0 = analyzer_.currentF0();
            const bool voiced = analyzer_.voicedNow();
            const double loud = loudPub_.load(std::memory_order_relaxed);
            for (int i = 0; i < trackedActive_; ++i) {
                tracked_[size_t(i)].setPitch(f0, voiced);
                tracked_[size_t(i)].setLoudness(loud);
            }
        }

        for (int base = 0; base < n; base += kMaxChunk) {
            const int m = std::min(kMaxChunk, n - base);

            for (int i = 0; i < m; ++i) {
                const int j = base + i;
                const double dryL = left[j];
                double l = hpf_[0].process(dryL);
                inSq += l * l;
                dryPeak = std::max(dryPeak, std::abs(l));
                l = eqLeft_.process(l);
                l = deEsser_[0].process(l);
                wetPeak = std::max(wetPeak, std::abs(l));
                l *= outGain_;
                dryChL_[size_t(i)] = static_cast<float>(dryL);
                outSq += l * l;
                wetChL_[size_t(i)] = static_cast<float>(l);
                if (right) {
                    const double dryR = right[j];
                    double r = hpf_[1].process(dryR);
                    inSq += r * r;
                    dryPeak = std::max(dryPeak, std::abs(r));
                    r = eqRight_.process(r);
                    r = deEsser_[1].process(r);
                    wetPeak = std::max(wetPeak, std::abs(r));
                    r *= outGain_;
                    dryChR_[size_t(i)] = static_cast<float>(dryR);
                    outSq += r * r;
                    wetChR_[size_t(i)] = static_cast<float>(r);
                }
            }

            // 3. dynamic layers: bands that sit on a harmonic of the pitch, follow it,
            //    and hold that harmonic at the level the take had after the curve.  That
            //    is the "move with the note and hold it at a set level" behaviour; it is
            //    silent while learning because the branch above already returned.
            for (int i = 0; i < trackedActive_; ++i) {
                auto& b = tracked_[size_t(i)];
                b.process(wetChL_.data(), right ? wetChR_.data() : nullptr, m);
                trackedPubLevel_[size_t(i)].store(b.levelDb(), std::memory_order_relaxed);
                trackedPubGain_[size_t(i)].store(b.gainDb(), std::memory_order_relaxed);
                trackedPubHz_[size_t(i)].store(b.centreHz(), std::memory_order_relaxed);
            }

            // 3b. the stabilizer.  Ten bands that hold each part of the voice at the
            //     level this take had while the plug-in was listening, cutting only when
            //     something pushes above it.  This is the layer that moves *all the time*
            //     - Ozone's stabilizer, Equator's resonance suppression and AQ's adaptive
            //     curve, in one bank - and it sits last so it sees what the static curve
            //     and the pitch bands left over.
            if (stabActive_ > 0) {
                stab_.setLoudness(loudPub_.load(std::memory_order_relaxed));
                stab_.process(wetChL_.data(), right ? wetChR_.data() : nullptr, m);
                for (int i = 0; i < stabActive_; ++i) {
                    stabPubHz_[size_t(i)].store(stab_.bandHz(i), std::memory_order_relaxed);
                    stabPubGain_[size_t(i)].store(stab_.gainDb(i), std::memory_order_relaxed);
                    stabPubLevel_[size_t(i)].store(stab_.levelDb(i), std::memory_order_relaxed);
                    stabPubTarget_[size_t(i)].store(stab_.effectiveTargetDb(i), std::memory_order_relaxed);
                }
                stabPubCount_.store(stabActive_, std::memory_order_relaxed);
                stabPubTotal_.store(stab_.totalGainDb(), std::memory_order_relaxed);
            }

            // What the *moving* layers did in this block, published as two numbers for
            // the panel: the total dB they are taking off right now, and how many of them
            // are actually doing something.  The frozen curve is not in here - it cannot
            // move - and that distinction is the answer to "is it static or dynamic".
            {
                double move = std::abs (stabPubTotal_.load (std::memory_order_relaxed))
                              + std::abs (deEsser_[0].currentGainReductionDb());
                int doing = 0;
                const int nb = stabPubCount_.load (std::memory_order_relaxed);
                for (int i = 0; i < nb; ++i)
                    if (std::abs (stabPubGain_[size_t(i)].load (std::memory_order_relaxed)) >= 0.3) ++doing;
                if (std::abs (deEsser_[0].currentGainReductionDb()) >= 0.3) ++doing;
                for (int i = 0; i < trackedActive_; ++i)
                {
                    const double g = std::abs (trackedPubGain_[size_t(i)].load (std::memory_order_relaxed));
                    move += g;
                    if (g >= 0.3) ++doing;
                }
                deEssPubGr_.store (deEsser_[0].currentGainReductionDb(), std::memory_order_relaxed);
                movingPubDb_.store (move, std::memory_order_relaxed);
                movingPubCount_.store (doing, std::memory_order_relaxed);
            }

            // 4. crossfade, not a gain ramp: `dry + a*(wet - dry)` is dry at a = 0,
            //    which is what makes the commit silent.  Scaling the wet path from zero
            //    turns the first block of a committed decision into a step to silence.
            // 4b. listen mode, decided once per block per channel-path.  Off is the first
            //     branch and costs one atomic load: a session that never presses listen
            //     pays a compare per block, not per sample.
            const Listen lm = listenMode();

            if (lm == Listen::Band && soloHasBand_)
            {
                // One decision, on its own.  The solo cascade holds that band only, and
                // what is written is (dry + solo(dry)) - the voice plus this band's move -
                // so the result is the band's correction *heard against the voice it is
                // correcting*, which is the only way a single dB figure means anything.
                for (int i = 0; i < m; ++i)
                {
                    const int j = base + i;
                    const double dryL = dryChL_[size_t(i)];
                    left[j] = static_cast<float>(dryL + soloL_.process (dryL));
                    if (right)
                    {
                        const double dryR = dryChR_[size_t(i)];
                        right[j] = static_cast<float>(dryR + soloR_.process (dryR));
                    }
                }
            }
            else if (lm == Listen::Delta)
            {
                // The correction with the voice subtracted: (wet - dry).  Solo-safe by
                // construction - nobody mistakes this for a take, so nobody renders a
                // session believing it was the vocal.
                for (int i = 0; i < m; ++i)
                {
                    const int j = base + i;
                    const double dryL = dryChL_[size_t(i)];
                    left[j] = static_cast<float>(double (wetChL_[size_t(i)]) - dryL);
                    if (right)
                    {
                        const double dryR = dryChR_[size_t(i)];
                        right[j] = static_cast<float>(double (wetChR_[size_t(i)]) - dryR);
                    }
                }
            }
            else
            {
                for (int i = 0; i < m; ++i) {
                    const int j = base + i;
                    const double dryL = dryChL_[size_t(i)];
                    const double l = dryL + applyGain_ * (double(wetChL_[size_t(i)]) - dryL);
                    left[j] = static_cast<float>(l);
                    if (right) {
                        const double dryR = dryChR_[size_t(i)];
                        const double r = dryR + applyGain_ * (double(wetChR_[size_t(i)]) - dryR);
                        right[j] = static_cast<float>(r);
                    }
                }
            }
        }

        // The 200 ms fade that puts a committed decision into the path.  Long enough
        // to be inaudible, short enough that "I pressed stop and it happened" is
        // still true (the gate measures the first change at <= 250 ms).
        if (applyGain_ < 1.0) {
            const double step = double(n) / (fs_ * 0.2);
            applyGain_ = std::min(1.0, applyGain_ + step);
        }

        // Level match, once per block: how much did the chain take out, and give it
        // back.  The comparison has to be made between two *smoothed* energies, not
        // between this block's in and out: a block that lands in a breath gap is
        // almost digital silence, and silence divided by silence is a random number
        // that used to be clamped to +-6 dB and thrown at the gain every 10 ms.
        // Both averages leak with the same 1.5 s time constant, so normal playing
        // (a louder line, a phrase) moves them together and cancels out; only the
        // chain's own loss remains.
        if (applyGain_ >= 1.0 && inSq / double(n) > 3.0e-6) {   // fade done, and not a gap
            const double a = 1.0 - std::exp(-double(n) / (fs_ * 1.5));
            inAvg_ += a * (inSq / double(n) - inAvg_);
            outAvg_ += a * (outSq / double(n) - outAvg_);
            if (inAvg_ > 1e-9 && outAvg_ > 1e-9) {
                const double lossDb = 10.0 * std::log10(inAvg_ / outAvg_);
                outGain_ = std::pow(10.0, std::clamp(lossDb, -6.0, 6.0) / 20.0);
            }
        }
        // ... and the give-back may not put the take over full scale.
        //
        // The level match exists to undo what the curve took out, and on a take that is
        // already at -0.8 dBFS it will happily add 6 dB back and hand the host a signal
        // above 1.0.  That is not a level trick, it is a clipper in someone else's master
        // chain: the independent render of his own stems came back with a peak of 1.018,
        // which is exactly one sample of something nobody asked for.
        //
        // The ceiling is RELATIVE, and the first version was not: an absolute 0.98 pulled
        // a synthetic take that already peaked at 1.47 down by 3.5 dB, i.e. the plugin
        // changed the level of material it had not been asked to change (aeq_damage caught
        // it, which is what that gate is for).  The rule is: the output may go as loud as
        // the input already was, and no further than full scale.
        {
            const double rel = 1.0 - std::exp(-double(n) / (fs_ * 0.3));
            peakSm_ = std::max(wetPeak, peakSm_ + rel * (wetPeak - peakSm_));
            dryPeakSm_ = std::max(dryPeak, dryPeakSm_ + rel * (dryPeak - dryPeakSm_));
            const double ceiling = std::max(dryPeakSm_, 0.98);
            if (peakSm_ > 1e-9) outGain_ = std::min(outGain_, ceiling / peakSm_);
        }

        // ---- the non-finite guard, last thing in the block -------------------
        //
        // It runs on the *output*, after every stage, because that is the only place
        // where "the buffer the host is about to play" can be examined once per block
        // instead of once per filter.  See sanitizeAfterNonFinite() for why clearing
        // the state is the fix and not a workaround.
        {
            bool poisoned = false;
            for (int i = 0; i < n; ++i) {
                if (! std::isfinite (left[i])) { poisoned = true; left[i] = 0.0f; }
                if (right && ! std::isfinite (right[i])) { poisoned = true; right[i] = 0.0f; }
            }
            if (poisoned) sanitizeAfterNonFinite();
        }

        // Loudness, smoothed over ~150 ms, published for the dynamic layers: they hold a
        // harmonic *relative to how loud the voice is*, by the corpus slope.  Smoothed
        // because a per-block number jumps with the waveform and would make every layer
        // ride single notes.
        {
            const double ms = inSq / double(n * (right ? 2 : 1));
            const double loud = 10.0 * std::log10(std::max(ms, 1e-14));
            const double a = 1.0 - std::exp(-double(n) / (fs_ * 0.15));
            loudSm_ += a * (loud - loudSm_);
            loudPub_.store(loudSm_, std::memory_order_relaxed);
        }
    }

    // ------------------------------------------------------------- analysis
    // Call from a timer (message/timer thread) - never from the audio thread.
    // Move whatever the audio thread wrote into the analyser without solving.
    // The plugin calls this between solves: the measurements stay current, and the
    // expensive part (solver + detector + problem text) runs at its own pace.
    void drainPending() {
        std::lock_guard<std::mutex> lk(analyzeMx_);
        drainFromAudioThread();
    }

    // Called ~25-30 times a second from the plugin's timer: read whatever the audio
    // thread wrote, then publish the *display* spectrum.  No solver, no detector, no
    // strings - this is what makes the analyser move with the music instead of
    // updating only when a solve happens (four times a second, which the user heard
    // as the analyser being slow).
    void pump() {
        std::lock_guard<std::mutex> lk(analyzeMx_);
        drainFromAudioThread();
        if (! analyzer_.hasSpectrum()) return;
        publishLiveLocked();
    }



    LiveSpectrum live() const {
        std::lock_guard<std::mutex> lk(liveMx_);
        return live_;
    }

    // The same reading the panel prints while a pass is open: how much of the take has gone
    // through the pass clock, and the second the automatic stop will fire *if it fires* -
    // the auto-stop dial when one is set, the five-minute cap when it is OFF.  Exposed as
    // one pair so the header cannot print a clock and a rule that disagree.
    struct PassClock { double heardSeconds = 0.0; double stopAtSeconds = 0.0; bool dialled = false; };
    PassClock passClock() const {
        return { passSeconds(), stopAtSeconds(), autoStopDialled() };
    }

    void refresh() {
        std::lock_guard<std::mutex> lk(analyzeMx_);
        if (resetAnalysis_.exchange (false, std::memory_order_acq_rel)) resetAnalysisNow();
        drainFromAudioThread();
        refreshLocked();
    }

    // Everything the audio thread wrote into the ring, handed to the analyser.  This
    // is the only place Analyzer::processBlock is called from now, and it runs on
    // whichever thread called refresh() - in the plugin, the 4 Hz timer.
    void drainFromAudioThread() {
        for (;;) {
            const unsigned long long r = fifoRead_.load(std::memory_order_relaxed);
            const unsigned long long w = fifoWrite_.load(std::memory_order_acquire);
            if (r >= w) break;
            const size_t n = size_t(std::min<unsigned long long>(w - r, (unsigned long long) kMaxChunk));
            std::array<float, kMaxChunk> chunk{};
            for (size_t i = 0; i < n; ++i) chunk[i] = fifo_[size_t((r + i) & kFifoMask)];
            fifoRead_.store(r + n, std::memory_order_release);
            analyzer_.processBlock(chunk.data(), int(n));
            // The stabilizer's targets are measured by the bank's own detector on this
            // very audio, so the number it defends is the number it saw.  Learn-mode
            // bands never cut (maxGrDb 0), so this cannot touch the signal.
            if (learning_ && settings_.learn && !settings_.bypass) {
                learnStab_.process(chunk.data(), nullptr, int(n));
                double sq = 0.0;
                for (int j = 0; j < int(n); ++j) sq += double(chunk[size_t(j)]) * chunk[size_t(j)];
                const double ms = sq / double(n);
                const double lvl = 10.0 * std::log10(std::max(ms, 1e-14));
                if (lvl > -70.0) {          // voice, not the room between phrases
                    const double a = 1.0 - std::exp(-double(n) / (fs_ * 0.15));
                    learnLoudDb_ += a * (lvl - learnLoudDb_);
                    ++learnLoudN_;
                }
            }
            learnProgress_ = analyzer_.activeFraction();
        }
    }

    // Which blocks may call refresh(): the background thread (plugin) or the
    // main thread (CLI).  Never the audio thread - that is what pollAndApply is.
    void publishLiveLocked() {
        std::lock_guard<std::mutex> lk(liveMx_);
        live_.freqs = analyzer_.grid().f;
        live_.liveDb = analyzer_.liveLevelsDb();
        live_.peakDb = analyzer_.peakHoldDb();
        live_.valid = true;
        ++live_.version;
    }

    // The pass clock: every second of *input* the pass has been handed, gaps between
    // phrases included.  This is not the meter (that is sung audio, `analyzedSeconds`);
    // it is the clock the automatic stop runs on, and it has to be the wall clock
    // because that is the promise: "if nobody stops this, it stops itself in N seconds".
    // Measuring the promise in sung seconds broke it silently - a take with breath and
    // silence in it (which is every vocal) reached 248 s of "heard" after 300 s of
    // input and the five-minute cap never fired at all, so the plugin listened forever
    // and the panel said "listening" over a take it had already left behind.  The test
    // that found it is test_when_it_stops.cpp, section 0.
    double passSeconds() const {
        const auto n = passSamples_.load (std::memory_order_relaxed);
        return double (n) / (fs_ > 0.0 ? fs_ : 48000.0);
    }

    // Has the take been played through?  True only after the transport has rolled *and* then
    // stopped: a plugin that has never seen the play head move has not heard the song, and
    // answering "yes" there would decide from whatever fragment the transport happened to be
    // parked on.
    bool takeEnded() const {
        return rolled_.load (std::memory_order_acquire)
            && ended_.load (std::memory_order_acquire);
    }

    void refreshLocked() {
        // A live window wins over anything restored: if the take is being learned (or
        // reopened) the analyser is the truth.  With no window, a project that was just
        // reopened still has the measurement the saved decision came from, and that is
        // what a re-solve has to use - otherwise every rule-changing control is dead
        // until the take is learned again.
        const bool live = analyzer_.ready();
        if (! live && takeMissing_) return;   // nothing to re-solve from, and the panel says so
        if (! live && ! hasRestored_) return;
        if (live) publishLiveLocked();
        // Frozen means frozen: once committed, the measurement keeps running (the
        // editor's meter and the dynamic layers read it) but the decision is not
        // re-solved.  Re-solving after the user stopped the pass is exactly the
        // behaviour they asked to remove.
        //
        // The counter stops too.  It used to keep following the analyser, which meant a
        // sealed pass printed a bigger number every second - "SCANNED 88 s" over the
        // take that was sealed at 61 s, and no way for the panel to say when the scan
        // actually ended.  A meter that keeps moving after the decision is frozen reads
        // as "it is still scanning", which is the exact question this had to answer.
        if (frozen()) return;
        Measurements m;
        if (live) {
            m.freqs = analyzer_.grid().f;
            m.bandDb = analyzer_.bandLevelsDb();
            m.bandSdDb = analyzer_.bandSdDb();
            analyzer_.excessStats(m.excessMean, m.excessSd, tmpCount_);
            m.envDb = analyzer_.envelopeLevelsDb();
            m.envSdDb = analyzer_.envelopeSdDb();
            m.envFrames.resize(m.freqs.size());
            for (size_t i = 0; i < m.freqs.size(); ++i)
                m.envFrames[i] = analyzer_.envelopeFrames(static_cast<int>(i));
            analyzer_.sibilance(m.sibMed, m.sibP90, m.sibP99);
            m.medianF0 = analyzer_.medianF0();
            m.f0Confidence = analyzer_.f0Confidence();
            m.dynamicRange = analyzer_.dynamicRangeDb();
            m.peakDbfs = analyzer_.peakDbfs();
            m.dcOffset = analyzer_.dcOffset();
            m.clipRate = analyzer_.clipRate();
            m.clipSamples = static_cast<double>(analyzer_.clipSamples());
            m.activeFraction = analyzer_.activeFraction();
            m.noiseFloorDb = analyzer_.minActiveRmsDb();
            m.maxRmsDb = analyzer_.maxRmsDb();
            m.nActive = static_cast<int>(analyzer_.activeFrames());
            lastLiveSeconds_ = analyzer_.activeSeconds();
        } else {
            // the take as the project saved it.  The median f0 is not in a profile, so
            // it comes from the decision that was saved: the low cut and the pitch
            // layers were solved from it, and re-solving with a different f0 would move
            // the body budget and the resonance filter for no reason at all.
            m = restored_;
            m.medianF0 = restoredStateF0();
        }

        // trustworthy range: above 16 kHz we have no target, below 100 Hz the
        // 1/12-oct bands are narrower than the harmonics
        SolveInput in;
        in.freqs = m.freqs;
        in.levelDb = m.bandDb;
        in.valid.assign(m.freqs.size(), 0.0);
        for (size_t i = 0; i < m.freqs.size(); ++i)
            in.valid[i] = (m.freqs[i] >= 100.0 && TargetCurve::inMeasuredRange(m.freqs[i])) ? 1.0 : 0.0;
        // In Match mode a band only counts if the take actually occupies it.  Otherwise the
        // solver spends a band - and the user's headroom - on a region where the voice has
        // nothing to move: an independent measurement of the rendered file (verify_match_
        // render.py) put a whole 6.5 dB of the residual on one band at 12.9 kHz that the
        // take never filled, while the low-mid sat 5 dB off the target untouched.  The mask
        // is relative to the take's own 1 kHz, so it is register-independent.
        if (settings_.mode == 1) {
            const double ref1k = EqSolver::interpAt(m.freqs, m.bandDb, 1000.0);
            for (size_t i = 0; i < m.freqs.size(); ++i)
                if (in.valid[i] > 0.5 && m.bandDb[i] - ref1k < -40.0) in.valid[i] = 0.0;
        }

        // What the curve is aiming at, in order of specificity:
        //
        //   1. a reference profile the user loaded - the thing they actually chose;
        //   2. in Match mode with nothing loaded, **the built-in studio reference curve**.
        //      The user's requirement from the first message was that the result sounds
        //      like him; the family average is not him, and the validation against him was
        //      never significant (p = 0.0876).  Match is the mode that says "move me onto
        //      this", so it moves onto his curve rather than onto 11 engineers' mean.
        //   3. Restore mode: the smoothed corpus target (a restore pass must not chase one
        //      engineer's taste) - unchanged.
        {
            std::lock_guard<std::mutex> lk(refMx_);
            in.targetDb.clear();
            // Restore already compares against a *smoothed* target
            // (`targetSmoothAt(restoreSmoothingOct)`), so smoothing the measurement too
            // would widen the comparison twice and loosen the control - measured as a
            // restore pass taking 2.98 dB off the air above 6 kHz, which is exactly the
            // "eaten" sound this mode exists to avoid.  Width matching belongs to the
            // Match path.
            //
            // In Match the width is `settings_.compareWidthOct`, and it is applied to *both*
            // sides: the take and the target.  Smoothing only the take (what this did when
            // the target was a 1/3-octave table) is a comparison between a smoothed curve
            // and an unsmoothed one, which biases the difference towards whatever detail the
            // target still has.  One width, both sides, is the only version that answers
            // "how differently are these two voices balanced".
            in.targetWidthOct = (settings_.mode == 1) ? std::max(0.0, settings_.compareWidthOct)
                                                      : 0.0;
            if (reference_.valid()) {
                in.targetDb.resize(m.freqs.size(), 0.0);
                const double r1k = reference_.at(1000.0);
                for (size_t i = 0; i < m.freqs.size(); ++i)
                    in.targetDb[i] = reference_.at(m.freqs[i]) - r1k;
                targetName_ = referenceName_;
            } else if (settings_.mode == 1) {
                in.targetDb.resize(m.freqs.size(), 0.0);
                for (size_t i = 0; i < m.freqs.size(); ++i)
                    in.targetDb[i] = StudioReference::shapeAt(m.freqs[i]);
                targetName_ = StudioReference::name;
                // A 1/3-octave table is already that wide: widening it further would make
                // the target easier to match than it is.  The comparison width can only
                // narrow it, never widen it.
                if (!StudioReference::sameInstrument)
                    in.targetWidthOct = std::max(in.targetWidthOct, 1.0 / 3.0);
            } else {
                targetName_ = "13-TAKE CONSENSUS";
            }
            // Equal widths on both sides, on the grid the solver will use - and the same
            // *domain*: energy, not decibels (see smoothLogPower).  The re-normalisation
            // after smoothing is not cosmetic: smoothing moves a curve's value at 1 kHz,
            // and every consumer normalises the *measurement* at 1 kHz after smoothing, so
            // leaving the target normalised before it puts a constant bias into every
            // distance (measured on the synthetic fixture: 2.97 dB became 13.20 dB).
            if (in.targetWidthOct > 0.0 && !in.targetDb.empty()) {
                smoothLogPower(in.targetDb, in.targetWidthOct, 12.0);
                const double t1k = EqSolver::interpAt(in.freqs, in.targetDb, 1000.0);
                for (auto& v : in.targetDb) v -= t1k;
            }
        }
        // the take as a profile too: this is what `referenceGapDb` compares against, and
        // what the panel shows as "you are 2.4 dB from the record you chose"
        measuredProfile_.freqs = m.freqs;
        measuredProfile_.db = m.bandDb;
        measuredProfile_.frames = live ? long(analyzer_.activeFrames()) : long(m.nActive);
        measuredProfileValid_ = true;

        // What the decision contained before this re-solve: a restored take keeps its
        // notches (see below); a live take replaces them from the new measurement.
        std::vector<BandSpec> carriedReso_;
        if (! live) {
            // The saved notches, as the project stored them - not `state_.resonance`,
            // which a previous re-solve has already re-scaled.  Scaling from that would
            // apply the strength twice (caught here: 0.8 then 0.5 gave -0.8 dB where the
            // live session gives -1.0).
            carriedReso_ = restoredReso_;
        }

        SolverConfig sc;
        sc.mode = (settings_.mode == 1 || in.hasTarget()) ? MatchMode::Match : MatchMode::Restore;
        sc.maxBands = settings_.maxBands;
        sc.maxGainDb = settings_.maxGainDb;
        if (sc.mode == MatchMode::Restore) {
            sc.maxQ = 1.2;
            sc.deadZoneDb = 2.5;
        } else {
            // Match: the user named a target, so the engine is allowed to reach it.  Still
            // bounded - 10 bands, 9 dB per band, 18 dB in total, Q <= 2.2 - but bounded to
            // the job instead of to "do no harm".  Two shelves are added because most of
            // the difference between two voices' curves is a tilt, and six peaks chase a
            // tilt badly (measured: 0.2 dB of movement on a 24 dB/octave difference).
            sc.maxBands    = std::max(10, settings_.maxBands);
            sc.maxGainDb   = std::max(9.0, settings_.maxGainDb);
            sc.maxQ        = 2.2;
            sc.deadZoneDb  = 1.0;
            sc.smoothOct   = 1.0 / 6.0;
            sc.minMoveDb   = 1.0;
            sc.maxTotalDb  = 18.0;
            sc.useShelves  = true;
            sc.shelfLowHz  = 220.0;
            sc.shelfHighHz = 4000.0;
        }
        auto corr = solver_.solve(in, sc, fs_);
        const auto probs = detector_.detect(m);
        // the Standard % macro scales the *solved* correction (never the manual
        // taste moves, which the user sets on purpose)
        const double amt = std::clamp(settings_.correctionAmount, 0.0, 1.0);
        for (auto& b : corr) b.gainDb *= amt;
        // Restore may not close the top.  A wide cut above 6 kHz is a different
        // record, not a fix: the user's own words were that the take came back
        // "eaten", and the air is the first thing missed.  1 dB is the most the
        // automatic path is allowed to take off the top of a voice.
        if (sc.mode == MatchMode::Restore)
            for (auto& b : corr)
                if (b.gainDb < 0.0 && b.f0 > 6000.0) b.gainDb = std::max(b.gainDb, -1.0);

        // ---- narrow cuts for static resonances (surgical, and bounded) -----
        //
        // These were unbounded in practice: 7 dB each, up to 8 dB in total, Q 8, and
        // nothing stopped two of them landing inside the singer's fundamental region
        // or on top of a broad corrective cut.  On a real vocal that is heard as the
        // voice being hollowed out - "بوّظ الصوت وأكل حاجات" - because the body of a
        // note lives in exactly the 150-500 Hz those notches were hitting.
        //
        // A narrow cut now: is at most 2 dB and never sharper than Q 1.5, is never
        // below 1.15x the fundamental, is never on a harmonic of the sung pitch, never
        // inside 1/3 octave of a band that already cuts, and the set is capped at 4 dB
        // in total - two bands, not five.
        std::vector<BandSpec> reso;
        double resoTotal = 0.0;
        // A restored take carries no `excessMean`, so the detector cannot re-derive the
        // narrow notches here - and returning without them would quietly hand back a
        // project with two bands fewer the first time the user touches a knob.  The
        // saved notches are part of the same decision, so they are carried, re-scaled by
        // how far the strength has moved since (they were saved already multiplied by
        // the old value), and they are still subject to the same total cap.
        if (! live) {
            const double k = restoredAmount_ > 1e-6 ? settings_.correctionAmount / restoredAmount_
                                                    : settings_.correctionAmount;
            for (const auto& b : carriedReso_) {
                BandSpec c = b;
                c.gainDb = std::clamp (b.gainDb * k, -2.0, 0.0);
                if (std::abs (c.gainDb) < 0.05) continue;
                reso.push_back (c);
                resoTotal += std::abs (c.gainDb);
            }
        }
        const double bodyFloor = (m.medianF0 > 0.0 ? 1.15 * m.medianF0 : 150.0);
        for (const auto& p : probs) {
            if (! live) break;                    // see above: a restored take has no statistics
            if (p.action != Action::CutNarrow) continue;
            if (resoTotal >= 4.0 || reso.size() >= 2) break;
            if (p.freq < bodyFloor) continue;                       // never the fundamental
            // Never cut a harmonic of the note being sung.  570 Hz and 761 Hz on a
            // 190 Hz voice are not room resonances, they are the third and fourth
            // partials - the singer.  A Q8 notch there is heard as the voice going
            // thin, however surgical the graph looks.
            if (m.medianF0 > 0.0) {
                const double k = std::round(p.freq / m.medianF0);
                if (k >= 2.0 && std::abs(p.freq / m.medianF0 - k) / k < 0.03) continue;
            }
            bool clashes = false;
            for (const auto& c : corr)
                if (std::abs(std::log2(c.f0 / p.freq)) < 1.0 / 3.0 && c.gainDb < 0) clashes = true;
            for (const auto& r : reso)
                if (std::abs(std::log2(r.f0 / p.freq)) < 1.0 / 3.0) clashes = true;
            if (clashes) continue;

            // Tame, do not remove.  A Q8 / -7 dB notch is a *manual* tool: on a
            // voice it deletes one partial of the note, which is heard as a hole
            // that moves with the melody.  Automatic resonance control here stays
            // broad (Q <= 1.5) and shallow (-2 dB), so it lowers a ring without
            // deleting a harmonic.
            BandSpec b{BandType::Peak, p.freq, std::clamp(p.q, 0.7, 1.5), std::max(p.gainDb, -2.0)};
            b.gainDb *= amt;
            if (std::abs(b.gainDb) < 0.5) continue;
            reso.push_back(b);
            resoTotal += std::abs(b.gainDb);
        }

        // ---- body budget -------------------------------------------------
        // 150-500 Hz holds the fundamental and the first two formants: the body of
        // the note.  Every band down there was individually gentle and inside its
        // own limit, and they still added up to ~9 dB of cut on the test take - the
        // exact thing the user described as the plugin eating the vocal.  So the low
        // end gets a single budget, shared proportionally by the bands that ask.
        {
            // 2.5 dB below 600 Hz is the Restore budget: it is what stops the plugin
            // "fixing" the body of a voice out of existence.  Match is a different
            // promise - the user named the curve - so the budget is wider there, but it is
            // still a budget: 6 dB of shared cut under 600 Hz cannot hollow a note out.
            const double kBodyBudgetDb = (sc.mode == MatchMode::Match) ? 6.0 : 2.5;
            constexpr double kBodyTopHz = 600.0;
            double asked = 0.0;
            for (const auto& b : corr) if (b.f0 < kBodyTopHz && b.gainDb < 0.0) asked += -b.gainDb;
            for (const auto& b : reso) if (b.f0 < kBodyTopHz && b.gainDb < 0.0) asked += -b.gainDb;
            if (asked > kBodyBudgetDb) {
                const double k = kBodyBudgetDb / asked;
                for (auto& b : corr) if (b.f0 < kBodyTopHz && b.gainDb < 0.0) b.gainDb *= k;
                for (auto& b : reso) if (b.f0 < kBodyTopHz && b.gainDb < 0.0) b.gainDb *= k;
            }
        }

        const double before = EqSolver::distanceToTarget(in, {}, fs_);
        const double after  = EqSolver::distanceToTarget(in, corr, fs_);
        // honest secondary metric: did we actually fix the regions we chose to
        // touch?  (the overall distance can rise slightly when the dead-zone
        // refuses to chase the family's natural variation - that is by design)
        const double fixBefore = EqSolver::distanceOnActive(in, {}, fs_, 2.5);
        const double fixAfter  = EqSolver::distanceOnActive(in, corr, fs_, 2.5);

        // ---- HPF decision ------------------------------------------------
        // Policy: find where this take's own low end starts to fall away, then
        // lift the corner to at most the corpus standard (172 Hz frame) and only
        // when there is actually something below it worth removing. We never
        // push a corner higher than the corpus sits, because that would eat the
        // fundamental of a low voice.
        double corner = settings_.hpfHz;
        if (corner <= 0.0) {
            const double measured = measuredLowCorner(m);
            bool hasRumble = false;
            for (const auto& p : probs) if (p.action == Action::RaiseHpf) hasRumble = true;
            const double standard = 172.0;
            corner = 60.0;
            // A take that has been reported as boomy gets a corner that actually
            // addresses the boom: at least 95 Hz, and never more than the pitch cap
            // below.  Previously the corner followed the *measured* low end, and a
            // take with a +6 dB boom under 110 Hz measures as "no roll-off", so the
            // corner stayed at 80 Hz and nothing was removed.
            if (hasRumble || measured < 100.0) corner = std::min(standard, std::max(measured, 95.0));
            else corner = std::min(measured, standard);
            // The fundamental is the one thing this must never eat, so the cap is
            // applied *always*.  It used to depend on the pitch having been detected,
            // and when it had not - a breathy verse, a whisper, a take the gate did not
            // believe - the corner fell back to the corpus frame of 172 Hz.  On a 196 Hz
            // voice that removes the body of every note; the user heard it as the plugin
            // eating the vocal, and was right.
            const double f0Cap = m.medianF0 > 0.0 ? std::max(85.0, 0.62 * m.medianF0) : 120.0;
            corner = std::min(corner, f0Cap);
        }
        corner = std::clamp(corner, 30.0, 220.0);

        // de-esser decision
        //
        // Two different questions, two different numbers.  "Is this take faulty?" is the
        // Problems list, and sibilance is not allowed to answer it (his own mixes span
        // 26 dB of sibilant excess - see WarnThresholds.h).  "Would a gentle de-esser
        // help here?" is answered by the take itself: the sibilant peaks standing 15 dB
        // or more above its own body is beyond three quarters of his material, and the
        // gain reduction is capped at 1.5 dB because the plugin's job on a good take is
        // to be inaudible.
        double deThr = -30.0, deGr = 0.0;
        if (m.sibP90 - m.sibMed > WarnThresholds::deEssAuto) {
            deGr = std::min(1.5, 0.35 * (m.sibP90 - m.sibMed - WarnThresholds::deEssAuto));
            deThr = -34.0;
        }
        for (const auto& p : probs) {
            if (p.action == Action::DeEss) { deGr = std::min(1.5, std::abs(p.gainDb) * 0.6); deThr = -34.0; }
        }
        if (settings_.deEssAmount > 0.0) deGr = 8.0 * settings_.deEssAmount;

        // ---- a notch that does not notch is not a notch ---------------------------
        //
        // The resonance pass builds each band in isolation: "at 1208 Hz the excess is
        // 2.5 dB, so place -2 dB".  Then the correction bands are summed on top, and two
        // wide boosts whose tails cross 1208 Hz can add more than 2 dB there.  The result
        // is a Q1.5 notch that is inside a net lift of +0.16 dB - it costs two filter
        // sections and takes a harmonic out of the voice without cutting anything.
        //
        // The question "does this band still cut?" can only be asked after every band is
        // placed, so it is asked here.  A band that lands inside the engine's own 0.5 dB
        // floor is dropped, because that is already the engine's own definition of "too
        // small to apply" (`if (abs(gainDb) < 0.5) continue` in the resonance builder).
        //
        // The measured band is NOT deleted silently from the story: the problem that
        // produced it keeps its frequency and gets the SeenNotCorrected action below, so
        // the panel still says "seen at 1208 Hz, not corrected" instead of going quiet.
        {
            // NOTE on how "without this band" is computed.  The first version of this
            // block passed the band to skip by value in a vector and compared addresses
            // (`&s == &b`), so it never matched anything: `own` came out 0.000 for every
            // band and the filter did nothing at all while reading as if it worked.  The
            // FALSIFY caught it - removing the filter changed nothing - which is the
            // whole reason a falsification step exists.
            //
            // It is arithmetic instead of identity now: the curve at the band's own
            // frequency is the other bands plus this one, and `bandMagDb(b, b.f0)` is what
            // this band contributes there.
            std::vector<BandSpec> kept;
            for (const auto& b : reso) {
                const double others = [&] {
                    double db = 0.0;
                    for (const auto& c : corr) db += bandMagDb (c, b.f0, fs_);
                    for (const auto& r : reso) {
                        if (&r == &b) continue;               // same vector: identity holds here
                        db += bandMagDb (r, b.f0, fs_);
                    }
                    return db;
                }();
                const double own = bandMagDb (b, b.f0, fs_);   // this band, at its own corner
                const double net = others + own;
                // The band must actually cut in the finished curve, and the net must not
                // be a lift: a notch inside a lift is the 1208 Hz case exactly.
                if (own > -0.5 || net > -0.5) continue;
                kept.push_back (b);
            }
            reso.swap (kept);
        }

        // ---- make every number the card prints the number the curve plays --------
        //
        // A card that says "-2.0 dB at 1208 Hz" is a claim about the output, and the
        // output is the *sum* of every band at that frequency, not the band itself.  On
        // the project's own take the resonance band was -2.00 dB and the two correction
        // bands' tails added +2.16 dB there, so the committed curve played **+0.16 dB**
        // where the card promised a cut - off by 2.16 dB, sign reversed.  Same story at
        // 9 kHz: the card promised +4.00, the shelf's real response is +3.24, and the
        // neighbouring boost took the net to +1.58 (error 2.42 dB).
        //
        // Two separate errors, and both are fixed here:
        //   1. the claim ignored the neighbours  -> it is the sum now, computed with the
        //      same `bandMagDb` the audio path uses, not an approximation;
        //   2. a claim the engine would not act on was still printed  -> an action whose
        //      own band is removed by the engine's rules reports 0 dB, which the card
        //      already draws as "evidence, no action".
        // The band specs themselves are untouched: this changes what is *said*, and the
        // gate 11s exists to keep the two in step.
        {
            std::lock_guard<std::mutex> lk(stateMx_);
            state_.problems = probs;
        }
        {
            auto committedDbAt = [&] (double hz) {
                double db = 0.0;
                for (const auto& b : corr) db += bandMagDb (b, hz, fs_);
                for (const auto& b : reso) db += bandMagDb (b, hz, fs_);
                return db;
            };
            for (auto& p : state_.problems) {
                if (std::abs (p.gainDb) < 0.5 || p.freq <= 0.0) continue;
                // The claim is the curve at that frequency, full stop.  Not "the band I
                // meant to place there": a shelf at 4 kHz whose Q makes it +3.24 dB at
                // 9 kHz is a +3.24 dB claim at 9 kHz, and the neighbouring boost that
                // takes the net to +1.58 is part of the answer.  The user is being told
                // what they will hear, so the number has to be what they will hear.
                const double applied = committedDbAt (p.freq);
                p.gainDb = applied;

                // And if the action was a cut and the curve does not actually cut there,
                // say so.  This is the 1208 Hz case: a -2.00 dB notch whose neighbours'
                // tails total +2.16, so the net is +0.16.  Printing "+0.2 dB" beside a
                // notch reads as "it worked"; the truth is that the plugin saw a problem
                // and the committed curve does not fix it.  A band that nets out inside
                // the 0.5 dB floor is treated the same way: below the floor is below what
                // the engine itself is willing to apply (`if (abs(gainDb) < 0.5) continue`),
                // so it is not a correction by the engine's own standard.
                const bool wantedCut = (p.action == Action::CutNarrow || p.action == Action::CutBroad);
                if (wantedCut && applied > -0.5) p.action = Action::SeenNotCorrected;
            }
        }

        {
            std::lock_guard<std::mutex> lk(stateMx_);
            state_.corrective = corr;
            state_.resonance = reso;
            std::sort (state_.resonance.begin(), state_.resonance.end(),
                       [] (const BandSpec& a, const BandSpec& b) { return a.f0 < b.f0; });
            state_.hpfHz = corner;
            state_.deEssThresholdDb = deThr;
            state_.deEssMaxGrDb = deGr;
            state_.distBeforeDb = before;
            state_.distAfterDb = after;
            state_.fixBeforeDb = fixBefore;
            state_.fixAfterDb = fixAfter;
            state_.measuredF0 = m.medianF0;
            state_.medianF0 = m.medianF0;
            state_.f0Confidence = m.f0Confidence;
            // how far the take is from the reference, and how far the curve gets it.  The
            // "after" number is the same solver input with the solved bands applied, so it
            // is the distance the user will actually hear - not an estimate from a drawing.
            state_.gapValid = in.hasTarget();
            if (state_.gapValid) {
                state_.gapBeforeDb = EqSolver::distanceToTarget(in, {}, fs_, 200.0, 13000.0);
                state_.gapAfterDb  = EqSolver::distanceToTarget(in, corr, fs_, 200.0, 13000.0);
            }
            state_.analyzedSeconds = live ? analyzer_.activeSeconds() : restoredSeconds_;
            state_.medianF0 = live ? analyzer_.medianF0() : 0.0;   // a restored take has no pitch
            // When has the plugin heard enough to decide?
            //
            // `settleSeconds == 0` means **the end of the take**.  There is no end-of-take
            // message in VST3 - a host hands over blocks and stops - so the signal is the
            // transport: once it has rolled and then stopped (or the take was stopped by
            // hand), the take is over and the decision can be made on all of it.  Until then
            // `settled` stays false and the panel says how much it has heard, which is the
            // honest answer to "does it scan everything?" - yes, and it is still scanning.
            //
            // A non-zero `settleSeconds` is the older promise and it is unchanged: decide
            // after N seconds of sung audio, and keep refining while the take goes on.
            if (settings_.settleSeconds > 0.0)
                state_.settled = state_.analyzedSeconds >= settings_.settleSeconds;
            else
                // A restored take is over by definition - it was stopped and saved.  The
                // live path keeps the transport rule: no play head, no "the take ended".
                state_.settled = live ? (analyzer_.hasSpectrum() && takeEnded()) : true;
            state_.valid = true;
            measurements_ = m;
            version_.fetch_add(1, std::memory_order_release);
        }

        // Dynamic layers from the *take*, not from a guess: any learned cut that sits
        // on a harmonic of the measured f0 becomes a band that follows that harmonic
        // and holds it at the level it had after the cut.  That is the moving band the
        // user asked for, and it is why "hold it at a fixed level" needs no threshold -
        // the target is the level this singer's take actually had.
        std::vector<TrackedSpec> layers;
        {
            std::vector<BandSpec> all = corr;
            all.insert(all.end(), reso.begin(), reso.end());
            layers = chooseTrackedLayers(all, m.medianF0, m.freqs, m.bandDb);
            std::lock_guard<std::mutex> lk(stateMx_);
            state_.trackedLayers = int(layers.size());
            version_.fetch_add(1, std::memory_order_release);
        }

        // hand the solution to the audio thread; it applies it at the top of the
        // next block, so no processing object is ever written from here
        {
            std::lock_guard<std::mutex> lk(pendingMx_);
            pendingCount_ = activeBandsIntoLocked(pendingBands_.data(), kBands);
            pendingHpf_ = corner;
            pendingDeEssOn_ = deGr > 0.05;
            pendingDeThr_ = deThr;
            pendingDeGr_ = deGr;
            pendingSettled_ = state_.settled;
            const int nLayers = std::min<int>(int(layers.size()), kTrackedMax);
            for (int i = 0; i < nLayers; ++i) pendingTrack_[size_t(i)] = layers[size_t(i)];
            pendingTrackCount_ = nLayers;

            // The stabilizer's targets, from the same measurement the curve was solved
            // from: the level this take had in each band, after the static curve and the
            // pitch layers have had their say.  A band that was never learned keeps a
            // target of -120 dB, so it stays silent forever instead of cutting audio the
            // take never contained.
            {
                double hz[Stabilizer::kMaxBands] = {};
                const int nStab = Stabilizer::grid(hz, Stabilizer::kMaxBands);
                // The pitch layers are deliberately *not* in the sum: they are the
                // moving part, and a target that contains their current gain would move
                // the goalposts while the band is trying to hold them.  The static curve
                // is in the sum because it is frozen from here on.
                std::array<BandSpec, kBands> st{};
                const int nSt = activeBandsIntoLocked(st.data(), kBands);
                // The learn bank measured the *dry* take (during the pass-through every
                // sample was untouched), but the bank itself sits after the low cut and
                // the static curve.  Those two are deterministic transfer functions, so
                // the target is carried through them exactly rather than left 6 dB low -
                // which made every band think the voice was permanently quieter than the
                // take and never cut at all (the first version of this file).
                HighPass24 hp;
                hp.set(corner > 0.0 ? corner : 70.0, fs_);
                for (int i = 0; i < nStab; ++i) {
                    Stabilizer::Band b;
                    b.hz = hz[i];
                    b.targetDb = learnStab_.learnedLevelDb(i);
                    b.targetDb += hp.magDb(hz[i]);
                    for (int k = 0; k < nSt; ++k) b.targetDb += bandMagDb(st[size_t(k)], hz[i], fs_);
                    b.maxGrDb = 3.0;
                    b.q = kStabQ;
                    b.slopeDb = std::clamp(corpusSlope(hz[i]), 0.0, 1.0);
                    b.loudRefDb = learnLoudDb_;
                    pendingStab_[size_t(i)] = b;
                }
                pendingStabCount_ = nStab;   // solved always; the amount decides if it runs
            }

            ++pendingVersion_;
        }
        pendingSeen_.store(false);

        // Automatic stop: only when the caller asked for one.  The plugin's default is
        // zero - the pass ends when the person ends it - because a tool that freezes its
        // own decision 45 s into a take is a tool that says "stopped by you" about
        // something you did not stop.
        //
        // There used to be a five-minute ceiling here, on the reasoning that a pass nobody
        // ever stops leaves the plugin listening forever.  That reasoning is wrong in the
        // one case the product is built for: the rule is "scan the whole take, then
        // decide", and an eight-minute vocal is a normal vocal.  A ceiling that truncates
        // the take is a ceiling that decides on two thirds of the evidence and then calls
        // itself the answer.  So the cap is *not* a default any more - it is what the
        // person asked for with `autoStopSeconds`, and their own transport stop is what
        // ends the default pass.  `kHardCapSeconds` survives only as the most a hand-set
        // autoStop is allowed to mean, and a caller with no autoStop has no ceiling at all.
        const bool capped = settings_.autoStopSeconds > 0.0;
        const double cap = capped
                             ? std::min(settings_.autoStopSeconds, RestoreSettings::kHardCapSeconds)
                             : 0.0;
        if (capped && passSeconds() >= cap) {
            phase_.store(int(Phase::Committed), std::memory_order_release);
            frozen_.store(true, std::memory_order_release);
            // ... and it says so: a pass that ended itself must not read like one the person
            // ended ("SEALED BY YOU" about something you did not stop is a lie).
            autoStopped_.store(true, std::memory_order_release);
        }
    }

    // Did the last sealed pass end by itself (the auto-stop dial or the 5-minute cap) rather
    // than because the user pressed the clamp?  The panel's seal pill says which.
    bool stoppedAutomatically() const { return autoStopped_.load(std::memory_order_acquire); }
    void clearAutoStopped() { autoStopped_.store(false, std::memory_order_release); }

    // apply a pending correction (audio thread, called from processBlock)
    void pollAndApply() {
        const bool trimsMoved = trimsDirty_.exchange(false, std::memory_order_acq_rel);
        if (pendingSeen_.load(std::memory_order_acquire) && !trimsMoved) return;
        std::unique_lock<std::mutex> lk(pendingMx_, std::try_to_lock);
        if (!lk.owns_lock()) {                       // solver is writing; retry next block
            if (trimsMoved) trimsDirty_.store(true, std::memory_order_release);
            return;
        }
        // Analyse-then-apply: until enough of the performance has been heard,
        // only the manual taste moves reach the signal path.  The corrective
        // curve would otherwise be a different filter every few seconds during
        // the first pass, which is both audible and dishonest.
        // The signal path follows the *phase*, not a flag in the pending struct: a
        // committed decision applies even if the solve that produced it ran a moment
        // before the user pressed stop.
        // Which bands reach the audio path: the committed decision, or - for a caller that
        // asked to apply at once - the proposal as it stands.  This used to key off
        // `settleSeconds <= 0`, which was the same field as the old "apply immediately"
        // promise; now that `settleSeconds == 0` means "wait for the end of the take", keying
        // off it would apply a proposal mid-take, which is the one thing the product must not
        // do.  The steady-state caller says what it wants with `applyImmediately`.
        const bool settled = committed() || settings_.applyImmediately;
        std::array<BandSpec, kBands> bands{};
        int count = 0;
        if (settled) {
            count = std::min(pendingCount_, kBands);
            for (int i = 0; i < count; ++i) bands[size_t(i)] = pendingBands_[size_t(i)];
        } else {
            count = manualBandsInto(bands.data(), kBands);
        }
        for (int i = 0; i < count && i < int(trimDb_.size()); ++i) {
            const double t = trimDb_[size_t(i)].load(std::memory_order_relaxed);
            if (std::abs(t) > 0.001) bands[size_t(i)].gainDb = static_cast<float>(std::clamp<double>(bands[size_t(i)].gainDb + t, -18.0, 18.0));
        }
        eqLeft_.setBands(bands.data(), count, fs_);
        eqRight_.setBands(bands.data(), count, fs_);
        // the dynamic layers travel in the same pending slot as the curve: decided
        // together at commit, adopted together here, never written from another thread
        trackedActive_ = std::min(pendingTrackCount_, kTrackedMax);
        for (int i = 0; i < trackedActive_; ++i) {
            const TrackedSpec& sp = pendingTrack_[size_t(i)];
            TrackedBand::Tuning t;
            t.mode = TrackedBand::Mode::Pitch;
            t.harmonic = sp.harmonic;
            t.q = sp.q;
            t.detectQ = sp.detectQ;
            t.targetDb = sp.targetDb;
            t.rangeDown = sp.rangeDown;
            t.rangeUp = sp.rangeUp;
            t.glideMs = sp.glideMs;
            t.holdOffSec = 0.25;
            t.deadBandDb = sp.deadBandDb;
            t.slopeDb = sp.slopeDb;
            t.loudRefDb = sp.loudRefDb;
            t.attackMs = sp.attackMs;
            t.releaseMs = sp.releaseMs;
            auto& b = tracked_[size_t(i)];
            b.setTuning(t);
            b.reset();
            trackSpec_[size_t(i)] = sp;
        }
        // the stabilizer travels in the same slot; its targets were measured at commit
        stab_.setAmount(settings_.stabilizer);
        stabActive_ = (settled && settings_.stabilizer > 0.001)
                        ? std::min(pendingStabCount_, Stabilizer::kMaxBands) : 0;
        stab_.setBands(pendingStab_.data(), stabActive_);
        if (stabActive_ == 0) {
            stabPubCount_.store(0, std::memory_order_relaxed);
            stabPubTotal_.store(0.0, std::memory_order_relaxed);
        }
        for (auto& h : hpf_) h.set(settled && pendingHpf_ > 0 ? pendingHpf_ : 70.0, fs_);
        for (auto& d : deEsser_) {
            d.setEnabled(settled && pendingDeEssOn_);
            if (settled) d.setParameters(pendingDeThr_, pendingDeGr_);
        }
        pendingSeen_.store(true, std::memory_order_release);
    }

    // ------------------------------------------------------------- settings
    void setSettings(const RestoreSettings& s) {
        // The stabilizer's amount is the one setting that decides whether a layer that is
        // already solved is in the path, so moving it has to make the audio thread look at
        // the pending slot again - otherwise turning it back up after a commit does
        // nothing until the next solve, and there is no next solve: the pass is frozen.
        if (s.stabilizer != settings_.stabilizer) pendingSeen_.store(false, std::memory_order_release);
        settings_ = s;
        // `settleSeconds <= 0` used to mean two things at once - "wait for no threshold"
        // and "start already committed, with no fade, so a measurement harness sees the
        // steady state".  Those two are not the same promise, and the product needed them
        // apart: it now means **wait for the end of the take**, so it must NOT start
        // committed.  A harness that wants the old steady state asks for it explicitly with
        // `applyImmediately`, which is what the CLI and the offline gates set.
        if (settings_.applyImmediately) {
            phase_.store(int(Phase::Committed), std::memory_order_release);
            restoreGain_.store (true, std::memory_order_release);
        }
        bandsDirty_.store (true, std::memory_order_release);
        version_.fetch_add(1, std::memory_order_release);
    }
    const RestoreSettings& settings() const { return settings_; }
    double dbgOutGain() const { return outGain_; }
    double dbgApplyGain() const { return applyGain_; }
    double dbgLearned(int i) const { return learnStab_.learnedLevelDb(i); }

    // ---- reference profiles ------------------------------------------------
    //
    // A profile is a spectrum measured by *this* analyser: captured here, saved by the
    // caller, and put back as the thing Match mode aims at.  The corpus table stays the
    // default; a reference is what the user asked for, and it has to travel through the
    // same instrument as the take or the delta is a comparison of two rulers.
    Profile captureProfile(const std::string& name = "take") {
        Profile p;
        std::lock_guard<std::mutex> lk(analyzeMx_);
        if (! analyzer_.ready()) return p;
        p.freqs = analyzer_.grid().f;
        p.db = analyzer_.bandLevelsDb();
        p.frames = analyzer_.activeFrames();
        p.name = name;
        {
            std::lock_guard<std::mutex> lk2(stateMx_);
            p.loudDb = loudPub_.load(std::memory_order_relaxed);   // the take's own level
        }
        return p;
    }

    // Up to three references with weights (smart:EQ's group profile).  Merged into one
    // curve here, once, so the solver never sees a list it would have to average on the
    // message thread every four seconds.
    void setReferences(const std::vector<Profile>& refs, const std::vector<double>& weights,
                       const std::string& name = "") {
        std::vector<const Profile*> ptr;
        for (const auto& r : refs) ptr.push_back(&r);
        Profile blended = blend(ptr, weights, name.empty() ? "references" : name.c_str());
        std::lock_guard<std::mutex> lk(refMx_);
        reference_ = blended;
        referenceName_ = blended.valid() ? blended.name : std::string();
        ++referenceVersion_;
    }
    void clearReference() {
        std::lock_guard<std::mutex> lk(refMx_);
        reference_ = Profile{};
        referenceName_.clear();
        ++referenceVersion_;
    }
    bool        hasReference()    const { std::lock_guard<std::mutex> lk(refMx_); return reference_.valid(); }
    // What the solver is aiming at right now: a loaded reference's name, the studio
    // Match mode, or the family average in Restore.  One string, produced where the
    // decision is made, so the panel cannot tell a different story than the engine.
    std::string targetName()      const { std::lock_guard<std::mutex> lk(refMx_); return targetName_; }
    std::string referenceName()   const { std::lock_guard<std::mutex> lk(refMx_); return referenceName_; }
    Profile     reference()       const { std::lock_guard<std::mutex> lk(refMx_); return reference_; }
    // How much the solved curve has to do to make the take's shape equal the reference's:
    // the number the panel can show instead of "trust me".
    double referenceGapDb() const {
        std::lock_guard<std::mutex> lk(refMx_);
        if (! reference_.valid() || ! measuredProfileValid_) return 0.0;
        return measuredProfile_.distanceTo(reference_);
    }
    std::vector<BandSpec> dbgBands() const { std::lock_guard<std::mutex> lk(stateMx_); return activeBandsLocked(); }

    RestoreState state() const {
        std::lock_guard<std::mutex> lk(stateMx_);
        return state_;
    }
    Measurements measurements() const {
        std::lock_guard<std::mutex> lk(stateMx_);
        return measurements_;
    }
    // Bumped whenever the published state changes.  The editor polls this integer
    // instead of copying the state, the measurements, the band list and the problem
    // texts twelve times a second - at 4 Hz of real change that was three quarters of
    // the UI thread's work thrown away, and it showed up as a window that stuttered
    // while the audio played.
    long version() const { return version_.load(std::memory_order_acquire); }
    double learnProgress() const { return learnProgress_.load(); }
    long   samplesAnalysed() const { return analyzer_.samplesSeen(); }
    // How much of the take the analyser actually heard, and how much the ring had to throw
    // away because nobody was reading it fast enough.  The second number is the one that
    // matters off-line: a render hands over a minute of audio in three seconds of wall
    // time, and the drain runs on a 30 Hz timer, so the ring overflows - and until this
    // accessor existed the plugin knew (the counter was incremented on the audio thread)
    // and told nobody.
    double sungSeconds() const { return analyzer_.activeSeconds(); }
    long   fifoDroppedSamples() const { return fifoDropped_.load(std::memory_order_relaxed); }
    // How much of the audio handed to the plugin actually reached the analyser, 0..1.
    //
    // This is the number the panel needs and did not have: `analyzedSeconds` is *sung*
    // time (it subtracts the gaps between phrases, by design), so it can never answer
    // "did the whole take get heard".  Two counters can: samples delivered on the audio
    // thread, samples taken off the ring by the drain.  The difference is either still
    // in flight or dropped, and the drop counter says which.
    double takeCoverage() const {
        const long in = samplesIn_.load(std::memory_order_relaxed);
        if (in <= 0) return 1.0;                       // nothing handed over yet: no claim
        const long seen = analyzer_.samplesSeen();
        return std::clamp(double(seen) / double(in), 0.0, 1.0);
    }
    long   samplesDelivered() const { return samplesIn_.load(std::memory_order_relaxed); }
    long   nonFiniteBlockCount() const { return nonFiniteBlocks_.load(std::memory_order_relaxed); }
    // Where the poison would be if the guard had missed a filter: the energy sitting in
    // every delay line and envelope, summed per stage.  A filter that "remembers" a NaN
    // holds it in exactly one of these numbers, so "every filter is cleared" stops being a
    // claim read out of the source and becomes a set of six numbers a test can print.
    // Sum of |state|, not of squares: one poisoned z1 is ~1e9 or NaN, and NaN must show.
    double sanitizeEnergyAtLastGuard() const { return lastSanitizeEnergy_.load(std::memory_order_relaxed); }
    long   sanitizeCount() const { return sanitizeCount_.load(std::memory_order_relaxed); }
    struct StateEnergy {
        double eq = 0.0, hpf = 0.0, deEss = 0.0, tracked = 0.0, stab = 0.0, levelMatch = 0.0;
    };
    StateEnergy sanitizerProbeNow() const {
        StateEnergy e;
        auto addEq = [&] (const BiquadCascade& c) {
            for (const auto* arr : { &c.cur(), &c.prev() })
                for (const auto& s : *arr) e.eq += std::abs(s.z1) + std::abs(s.z2);
        };
        addEq(eqLeft_); addEq(eqRight_);
        for (const auto& h : hpf_)  e.hpf += h.stateEnergy();
        for (const auto& d : deEsser_) e.deEss += d.stateEnergy();
        for (const auto& t : tracked_) e.tracked += t.stateEnergy();
        e.stab = stab_.stateEnergy();
        e.levelMatch = std::abs(inAvg_) + std::abs(outAvg_) + std::abs(outGain_ - 1.0)
                     + std::abs(peakSm_) + std::abs(dryPeakSm_);
        return e;
    }
    Analyzer& analyzer() { return analyzer_; }

    // the full correction that is actually running (for the UI curve / delta)
    // The UI draws the correction as movable handles.  A trim is a gain offset the
    // engineer adds on top of what the analysis proposed: it never changes the
    // measurement, only what is applied, and it survives a re-analysis because it
    // is keyed by band index rather than by frequency.
    // Called from the editor thread.  It must NOT rebuild the cascade here: the
    // audio thread is reading it, and replacing coefficients (and reallocating the
    // band list) under it is a race that ends in a crash inside the DAW.  The flag
    // is picked up by pollAndApply() on the audio thread, which is the only place
    // that is allowed to touch the processing objects.
    void setBandTrim(int index, double db) {
        if (index < 0 || index >= static_cast<int>(trimDb_.size())) return;
        trimDb_[index].store(std::clamp(db, -12.0, 12.0));
        trimsDirty_.store(true, std::memory_order_release);
        version_.fetch_add(1, std::memory_order_release);
    }
    double bandTrim(int index) const {
        if (index < 0 || index >= static_cast<int>(trimDb_.size())) return 0.0;
        return trimDb_[index].load();
    }
    void clearTrims() {
        for (auto& t : trimDb_) t.store(0.0);
        trimsDirty_.store(true, std::memory_order_release);
        version_.fetch_add(1, std::memory_order_release);
    }

    std::vector<BandSpec> activeBands() const {
        std::lock_guard<std::mutex> lk(stateMx_);
        return activeBandsLocked();
    }

    // Bands that are actually in the cascade.  activeBands() includes the six taste
    // bands the corpus study puts in the chain; at rest they are all 0 dB and the
    // cascade skips them, so counting the list said "10 bands" when seven were doing
    // nothing.  The number the window shows is this one.
public:
    // The pass clock, and the stop rule that reads it.  The panel prints both so the
    // answer to "does it scan the whole take or does it stop by itself" is on screen:
    // `stopAtSeconds()` is the second the pass will end on its own (the auto-stop dial,
    // or the five-minute cap when the dial is OFF - never "never"), and the header
    // says so while it listens.
    double heardPassSeconds() const { return passSeconds(); }
    double stopAtSeconds() const {
        return (settings_.autoStopSeconds > 0.0)
                 ? std::min (settings_.autoStopSeconds, RestoreSettings::kHardCapSeconds)
                 : RestoreSettings::kHardCapSeconds;
    }
    bool   autoStopDialled() const { return settings_.autoStopSeconds > 0.0; }

    // How much gain the level match is holding, in dB.  Shown in the editor so the
    // "auto gain" is a number the user can see, not a hidden fudge.
    double levelMatchDb() const { return 20.0 * std::log10(std::max(outGain_, 1e-6)); }

    // Bands in the signal path.  During the learn pass the solver already has a
    // curve, but nothing of it is in the audio - so the honest answer is zero.
    int appliedBandCount() const {
        if (!committed()) return 0;
        return appliedBandCountInternal();
    }

private:
    int appliedBandCountInternal() const {
        auto active = activeBands();
        int n = 0;
        for (const auto& b : active) if (std::abs(b.gainDb) > 0.05) ++n;
        return n;
    }

    // The bands the *user* asked for, independent of any analysis.  Written into a
    // caller-provided array: this runs on the audio thread, and returning a vector
    // from it meant a heap allocation inside every block that had no solution yet.
    int manualBandsInto(BandSpec* out, int cap) const {
        int n = 0;
        auto push = [&](BandType t, double f, double q, double g) {
            // **A band at 0.0 dB is not a band.**  These six are the taste axes: five of them
            // are `axisN x k`, and the axes are 0.0 until the user moves them, so five of
            // them were pushed at exactly 0.00 dB - dead filters, in the signal path as
            // identities, and drawn on the panel as five cards reading "+0.0 dB".  On the
            // user's screenshot that was four of eleven: the row was a third full of numbers
            // that could not move, sitting next to a headline saying nothing was dynamic.
            // "وفي ارقام تحت صفر مش فاهم ايه لزمتها مش بيتحركو اصلا" is the correct reading of
            // that picture, and the fix is not to explain the cards - it is to not draw them.
            if (std::abs(g) < 1e-9) return;
            if (n < cap) out[n++] = BandSpec{t, f, q, g};
        };
        if (std::abs(settings_.airTrimDb) > 0.01) push(BandType::HighShelf, 9000.0, 0.7, settings_.airTrimDb);
        push(BandType::Peak, 250.0, 0.9, 2.5 * settings_.axis1);   // PC1 warm
        push(BandType::Peak, 330.0, 0.9, 1.5 * settings_.axis1);
        push(BandType::Peak, 3500.0, 0.8, 1.2 * settings_.axis1);  // PC1 presence
        push(BandType::Peak, 200.0, 1.0, 2.0 * settings_.axis2);   // PC2 body
        push(BandType::Peak, 2200.0, 1.2, 1.5 * settings_.axis2);
        return n;
    }

    // message-thread convenience
    std::vector<BandSpec> manualBands() const {
        std::array<BandSpec, kBands> b{};
        const int n = manualBandsInto(b.data(), kBands);
        return std::vector<BandSpec>(b.begin(), b.begin() + n);
    }

    // Writes the running correction into a fixed array (audio thread, no heap).
    // state_ is read by the caller under its own lock when it needs one.
    int activeBandsIntoLocked(BandSpec* out, int cap) const {
        int n = 0;
        auto push = [&](const BandSpec& b) { if (n < cap) out[n++] = b; };
        for (size_t i = 0; i < state_.corrective.size() && n < cap; ++i) {
            BandSpec b = state_.corrective[i];
            if (i < trimDb_.size()) {
                const double t = trimDb_[i].load();
                if (std::abs(t) > 0.001) b.gainDb = float(std::clamp<double>(b.gainDb + t, -18.0, 18.0));
            }
            push(b);
        }
        for (const auto& r : state_.resonance) push(r);
        // The moving layers, at where they are standing this instant.
        //
        // This is the list the window draws, and until 1.2.78 it was the static decision
        // only.  So the panel sold ten moving bands - "STATIC 11 . DYNAMIC 0" sat under a
        // graph in which every drawn circle was frozen, and the ten bands that really do
        // move were nowhere on screen.  The user read that correctly and called it what it
        // looked like: "نقط ثابتة مش بتتحرك" - points that do not move.  A moving layer that
        // is not drawn is indistinguishable from a layer that does not exist, however well
        // it measures, and that is a product failure and not a display detail.
        //
        // They are pushed *after* the static ones so a caller that wants to tell them apart
        // can, and they are pushed only while they are cutting: a moving band resting at
        // 0.00 dB is not a section in the path, and drawing one would be the mirror-image
        // lie - a permanent constellation of dots that never does anything.
        {
            const int nb = stabPubCount_.load(std::memory_order_relaxed);
            for (int i = 0; i < nb && n < cap; ++i) {
                const double g = stabPubGain_[size_t(i)].load(std::memory_order_relaxed);
                if (std::abs(g) < 0.02) continue;          // resting: not a section right now
                const double f = stabPubHz_[size_t(i)].load(std::memory_order_relaxed);
                if (f <= 0.0) continue;
                push(BandSpec{BandType::Peak, f, kStabQ, std::clamp(g, -6.0, 0.0)});
            }
        }
        return n + manualBandsInto(out + n, cap - n);
    }

    std::vector<BandSpec> activeBandsLocked() const {
        std::array<BandSpec, kBands> b{};
        const int n = activeBandsIntoLocked(b.data(), kBands);
        return std::vector<BandSpec>(b.begin(), b.begin() + n);
    }

    double hpfFreq() const { std::lock_guard<std::mutex> lk(stateMx_); return state_.hpfHz; }

    // magnitude of the 24 dB/oct Butterworth pair, for anything that needs to know
    // what the low cut is doing without touching the running object
    static double hpfDbAt(double f, double corner) {
        if (corner <= 0.0 || f <= 0.0) return 0.0;
        const double r = f / corner;
        return -10.0 * std::log10(1.0 + std::pow(r, -4.0)) * 2.0;
    }
    double deEssGainReduction() const {
        return std::max(deEsser_[0].currentGainReductionDb(), deEsser_[1].currentGainReductionDb());
    }
    double sampleRate() const { return fs_; }

public:
    // Lowest frequency whose level is within 3 dB of the 200-400 Hz plateau.
    static double measuredLowCorner(const Measurements& m) {
        double plateau = 0.0; int n = 0;
        for (size_t i = 0; i < m.freqs.size(); ++i)
            if (m.freqs[i] >= 200 && m.freqs[i] <= 400) { plateau += m.bandDb[i]; ++n; }
        if (!n) return 60.0;
        plateau /= n;
        for (size_t i = 0; i < m.freqs.size(); ++i) {
            if (m.freqs[i] < 40 || m.freqs[i] > 400) continue;
            if (m.bandDb[i] > plateau - 3.0) return m.freqs[i];
        }
        return 60.0;
    }

private:
    // Which learned bands deserve to become a moving band?  Only the ones that sit on
    // a harmonic of the note (within 3 %, i.e. closer than half a semitone), that
    // actually do something (>= 1 dB), and that are inside the range where a harmonic
    // of a voice can live.  The strongest few win.
    std::vector<TrackedSpec> chooseTrackedLayers(const std::vector<BandSpec>& bands,
                                                 double medianF0,
                                                 const std::vector<double>& freqs,
                                                 const std::vector<double>& levelDb) const {
        std::vector<TrackedSpec> out;
        if (medianF0 <= 0.0 || freqs.empty() || levelDb.empty()) return out;
        // The median f0 is reported at the lower edge of a 10 Hz histogram bin, so add
        // half a bin before calling it a harmonic reference: on a 196 Hz voice that is
        // 2.5 %, and at the third harmonic it is the difference between the band landing
        // on the note and landing between two of them.
        medianF0 += 5.0;
        std::vector<int> usedHarmonic;
        struct Cand { double strength; TrackedSpec spec; };
        std::vector<Cand> cands;
        for (const auto& b : bands) {
            if (b.f0 < 80.0 || b.f0 > 8000.0) continue;
            // only cuts: a boost is a static decision about the whole take, and a
            // dynamic boost on a harmonic is a noise amplifier between notes
            if (b.gainDb > -3.0) continue;
            const int k = int(std::lround(b.f0 / medianF0));
            if (k < 1 || k > 8) continue;
            // 5 %: the median f0 comes from a 10 Hz histogram, so at the third harmonic
            // it is already worth ~2.5 %.  The spacing between harmonics is 1/k (33 % at
            // k = 3), so 5 % cannot capture a neighbour.
            if (std::abs(b.f0 / (k * medianF0) - 1.0) > 0.05) continue;
            if (std::find(usedHarmonic.begin(), usedHarmonic.end(), k) != usedHarmonic.end()) continue;
            usedHarmonic.push_back(k);
            TrackedSpec sp;
            sp.harmonic = k;
            // Narrower than the spacing between harmonics, or the band would pull its
            // neighbours with it: at harmonic k the spacing is f0, so Q has to exceed
            // ~1.25 k for the band's skirt to stay inside one harmonic.
            sp.q = std::clamp(1.6 * double(k), 4.0, 16.0);
            // The layer sits after the curve, so its target is the level the take had
            // *after* the cut: a louder note is pulled back to where the corrected take
            // sat, not to where the raw take sat.
            sp.targetDb = levelAt(freqs, levelDb, b.f0) + b.gainDb;   // where the curve puts it
            // How much this harmonic is allowed to travel with loudness, from the corpus
            // table.  Capped at 1.0: a slope above 1 describes his mids, which move *more*
            // than the voice does, and matching that would mean boosting when the singer
            // pushes - on a dry vocal that lifts the noise floor with the harmonic, so the
            // automatic path never expands.  The corpus can therefore make a hold tighter
            // (0.19 at 100 Hz, 0.65 at 10 kHz) and never looser.
            sp.slopeDb = std::min(1.0, corpusSlope(b.f0));
            sp.loudRefDb = loudPub_.load(std::memory_order_relaxed);
            sp.rangeDown = std::clamp(2.0 - b.gainDb, 2.0, 6.0);
            sp.rangeUp = 0.0;
            cands.push_back({std::abs(b.gainDb), sp});
        }
        std::sort(cands.begin(), cands.end(),
                  [](const Cand& a, const Cand& b) { return a.strength > b.strength; });
        // Two, not four.  The user's verdict on an earlier, busier version was that it
        // ate the voice ("بوّظ الصوت وأكل حاجات كتير"); a dynamic layer is the most
        // intrusive thing in the chain, so it gets the two strongest moves and no more.
        for (size_t i = 0; i < cands.size() && int(out.size()) < 2; ++i)
            out.push_back(cands[i].spec);
        return out;
    }

    // level of the measurement grid at an arbitrary frequency (log-x interpolation)
    static double levelAt(const std::vector<double>& freqs, const std::vector<double>& db, double f) {
        if (freqs.empty()) return -30.0;
        if (f <= freqs.front()) return db.front();
        if (f >= freqs.back()) return db.back();
        for (size_t i = 1; i < freqs.size(); ++i) {
            if (f <= freqs[i]) {
                const double t = std::log(f / freqs[i - 1]) / std::log(freqs[i] / freqs[i - 1]);
                return db[i - 1] + t * (db[i] - db[i - 1]);
            }
        }
        return db.back();
    }

    void updateBands() {
        std::array<BandSpec, kBands> bands{};
        int count = 0;
        // The audio thread calls this now (it is the only thread allowed to write the
        // filters), so the lock is *tried*: a mutex that blocks the audio thread is a
        // dropout.  If the message thread happens to hold it, the request is left set and
        // retried on the next block rather than waited on.
        std::unique_lock<std::mutex> lk (stateMx_, std::try_to_lock);
        if (! lk.owns_lock()) {
            bandsDirty_.store (true, std::memory_order_release);
            return;
        }
        count = activeBandsIntoLocked(bands.data(), kBands);
        const double hf = state_.hpfHz;
        const double deThr = state_.deEssThresholdDb, deMax = state_.deEssMaxGrDb;
        lk.unlock();
        eqLeft_.setBands(bands.data(), count, fs_);
        eqRight_.setBands(bands.data(), count, fs_);
        for (auto& h : hpf_) h.set(hf > 0 ? hf : 70.0, fs_);
        for (auto& d : deEsser_) {
            d.setEnabled(deMax > 0.05);
            d.setParameters(deThr, deMax);
        }
    }

    double fs_ = 48000.0;
    int maxBlock_ = 512;
    RestoreSettings settings_;
    mutable std::mutex liveMx_;
    // Reference profiles: written by the message thread (load / clear), read by the
    // analysis thread inside refreshLocked.  Mutable because the getters are const.
    mutable std::mutex refMx_;
    Profile reference_;
    std::string referenceName_;
    std::string targetName_ = "13-TAKE CONSENSUS";
    unsigned long long referenceVersion_ = 0;
    Profile measuredProfile_;                 // analysis thread only
    // The take as a reopened project saved it (see restoreMeasurement).  `analyzeMx_`
    // guards it: it is written on the message thread and read inside refreshLocked().
    Measurements restored_{};
    double restoredSeconds_ = 0.0;
    double restoredAmount_ = 1.0;
    std::vector<BandSpec> restoredReso_;      // guarded by stateMx_ while being written
    std::atomic<bool> hasRestored_{false};
    std::atomic<bool> takeMissing_{false};
    double lastLiveSeconds_ = 0.0;

    // The pitch the saved decision was solved from.  One place, because two readers
    // must not disagree about it.
    double restoredStateF0() const {
        std::lock_guard<std::mutex> lk (stateMx_);
        return state_.measuredF0;
    }
    bool measuredProfileValid_ = false;
    LiveSpectrum live_;
    Analyzer analyzer_;
    // One state per channel.  A single shared instance is not a simplification: the two
    // channels are then filtered by *one* set of integrators that is advanced twice per
    // sample, so the filter operates on a stream at two samples per step and its corner
    // lands at twice the frequency it was set to.  Measured on his own take: the panel
    // said "HPF 172 Hz" and the file came back with the corner at ~340 Hz - 10.3 dB gone
    // at 254 Hz, 26 dB at 160 Hz, in the range his own curve has +12 dB.  The corner
    // number was right and the audio was an octave out, which is the shape of complaint
    // that has no bug in it until someone measures the file.
    std::array<HighPass24, 2> hpf_{};
    BiquadCascade eqLeft_, eqRight_;
    std::array<DeEsser, 2> deEsser_{};
    std::array<TrackedBand, kTrackedMax> tracked_{};   // audio thread only
    TrackedSpec trackSpec_[kTrackedMax]{};
    int trackedActive_ = 0;
    double peakSm_ = 0.0;
    double dryPeakSm_ = 0.0;
    double loudSm_ = -30.0;
    std::atomic<double> loudPub_{-30.0};
    std::atomic<double> trackedPubLevel_[kTrackedMax];
    std::atomic<double> trackedPubGain_[kTrackedMax];
    std::atomic<double> trackedPubHz_[kTrackedMax];
    // decided on the analysis thread, adopted by the audio thread in pollAndApply()
    TrackedSpec pendingTrack_[kTrackedMax]{};
    Stabilizer stab_;                                  // audio thread only
    Stabilizer learnStab_;                             // analysis thread only: measures the take
    bool learning_ = true;
    double learnLoudDb_ = -30.0;                       // the take's own loudness
    int learnLoudN_ = 0;
    int stabActive_ = 0;
    std::array<Stabilizer::Band, Stabilizer::kMaxBands> pendingStab_{};
    int pendingStabCount_ = 0;
    std::atomic<int> stabPubCount_{0};
    std::atomic<double> stabPubTotal_{0.0};
    std::atomic<double> deEssPubGr_{0.0};
    // listen mode: two atomics, written by the message thread, read by the audio thread.
    // No lock, no allocation, and nothing here is saved with the project or automated.
    std::atomic<int> listen_{int (Listen::Off)};
    std::atomic<int> listenBand_{-1};
    // the solo path: one band's cascade per channel, and the buffer the active bands are
    // read into.  All fixed-size, all allocated before the first block.
    BiquadCascade soloL_, soloR_;
    BandSpec soloSpec_{};
    bool soloHasBand_ = false;
    std::array<BandSpec, 32> soloScratch_{};
    std::atomic<bool> autoStopped_{false};
    // Seconds the pass has been *open* (see passSeconds()).  Counted on the audio thread,
    // read by whoever refreshes; reset with the take, never with the decision.
    std::atomic<long long> passSamples_{0};
    // ---- the end of the take ------------------------------------------------------------
    // A VST3 plugin is never told "the song is over".  It is handed blocks, and then it is
    // handed silence or nothing.  The honest signal is the transport: once the play head has
    // reported *playing* and then reports *not playing*, the take has been played through
    // and everything the song contains has gone past the analyser.
    //
    // Two atomics, both written from the audio thread only:
    //   `rolled_`  - the transport has actually run since this pass opened.  Without this a
    //                session that was never played would satisfy "stopped" from the start.
    //   `ended_`   - the transport that had been running is now stopped.
    std::atomic<bool> rolled_{false};
    std::atomic<bool> ended_{false};
    std::atomic<double> movingPubDb_{0.0};
    std::atomic<int>    movingPubCount_{0};
    std::atomic<double> stabPubHz_[Stabilizer::kMaxBands];
    std::atomic<double> stabPubGain_[Stabilizer::kMaxBands];
    std::atomic<double> stabPubLevel_[Stabilizer::kMaxBands];
    std::atomic<double> stabPubTarget_[Stabilizer::kMaxBands];
    int pendingTrackCount_ = 0;
    EqSolver solver_;
    ProblemDetector detector_;
    static constexpr int kMaxChunk = 2048;         // 8 KB of stack-adjacent member
    std::array<float, kMaxChunk> scratchChunk_{};  // drain scratch (analysis thread)
    // audio-thread scratch for the wet path: the dynamic layers need a whole block and
    // sit after the static curve, so the curve's output is built here first
    std::array<float, kMaxChunk> wetChL_{}, wetChR_{}, dryChL_{}, dryChR_{};

    // Audio thread -> analysis thread.  1.36 s at 48 kHz, drained four times a
    // second: a slow solve can never make the audio thread wait, and if the ring ever
    // does fill up the samples are counted as dropped instead of overwriting the
    // reader's position.
    //
    // NOTE: with the analyser and this ring inside it, RestoreCore is ~470 KB.  It is
    // a *member* of the processor, which is correct; it must not be a local.  The
    // Windows gate found that the hard way - 0xC00000FD, stack overflow, in the test
    // that created three of them on the stack.
    static constexpr int kFifoBits = 16;          // 65 536 samples = 1.36 s at 48 kHz
    static constexpr int kFifoSize = 1 << kFifoBits;
    static constexpr int kFifoMask = kFifoSize - 1;
    std::array<float, kFifoSize> fifo_{};
    std::atomic<unsigned long long> fifoWrite_{0}, fifoRead_{0};
    std::atomic<long> fifoDropped_{0};
    std::atomic<long> nonFiniteBlocks_{0};
    std::atomic<long> sanitizeCount_{0};              // how many times the guard actually ran
    std::atomic<double> lastSanitizeEnergy_{0.0};     // total stage state the instant it ran   // blocks that carried a NaN/Inf, cleared, and resumed
    std::atomic<long> samplesIn_{0};         // samples the host handed over while learning
    std::vector<float> scratch_;                    // legacy: sized by prepareToPlay
    std::vector<int> tmpCount_;
    std::array<std::atomic<double>, 8> trimDb_{};   // UI gain offsets, per corrective band
    std::atomic<bool> trimsDirty_{false};           // the editor moved a handle
    std::atomic<bool> bandsDirty_{false};           // the cascade needs rebuilding - on the audio thread
    std::atomic<bool> resetDsp_{false};             // a reset was asked for from another thread
    std::atomic<bool> resetAnalysis_{false};        // ... and its analysis half
    std::atomic<bool> restoreGain_{false};          // adopted with bandsDirty_
    std::atomic<double> learnProgress_{0.0};
    std::atomic<long> version_{0};
    std::atomic<int> phase_{int(Phase::Learning)};
    std::atomic<bool> frozen_{false};
    double applyGain_ = 0.0;           // 0 -> 1 over 200 ms when a decision commits
    double outGain_ = 1.0;             // level match, see the loop in processBlock
    double inAvg_ = 0.0, outAvg_ = 0.0;  // smoothed mean square, in and out of the chain

    mutable std::mutex stateMx_;
    std::mutex analyzeMx_;                    // guards Analyzer (audio <-> solver)
    std::mutex pendingMx_;                    // guards the hand-off below
    static constexpr int kBands = 24;                   // fixed band capacity, no heap
    std::array<BandSpec, kBands> pendingBands_{};
    int pendingCount_ = 0;
    double pendingHpf_ = 70.0, pendingDeThr_ = -30.0, pendingDeGr_ = 0.0;
    bool pendingDeEssOn_ = false;
    bool pendingSettled_ = true;
    std::atomic<bool> pendingSeen_{true};
    std::atomic<long> pendingVersion_{0};
    RestoreState state_;
    Measurements measurements_;
};

// It is big by design (analyser ring, FFT buffers, the audio FIFO), and it is a
// member of the processor for a reason.  If this ever fires, the object has become
// too large to be sane anywhere near a stack - heap it, or shrink what grew.
static_assert(sizeof(RestoreCore) < 768 * 1024, "RestoreCore is heap-only; see kFifoBits");

} // namespace aeq
