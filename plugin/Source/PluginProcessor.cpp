#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace {
// The shape of the saved project.  Bump this in the same commit that adds, removes or
// renames a key in getStateInformation/setStateInformation, and add the read-side default
// for the new key: the loader accepts anything at or below this number, and refuses
// anything above it rather than half-reading it.
constexpr int kStateVersion = 3;              // 3: + takeProfile, solvedAmount (1.2.81)
constexpr const char* kStateVersionKey = "version";

constexpr const char* kAmount = "amount";
constexpr const char* kHpf    = "hpf_hz";
constexpr const char* kDeEss  = "deess";
constexpr const char* kMode   = "mode";
constexpr const char* kBypass = "bypass";
constexpr const char* kAxis1  = "axis_warm_presence";
constexpr const char* kAxis2  = "axis_body_air";
constexpr const char* kAir    = "air_db";
constexpr const char* kSettle = "settle_s";
constexpr const char* kAutoStop = "auto_stop";
constexpr const char* kStable = "stable";

// RestoreSettings is a plain struct; comparing it is cheaper than rebuilding the
// whole biquad cascade, and rebuild means an allocation - which must not happen
// once per audio block.
bool sameSettings(const aeq::RestoreSettings& a, const aeq::RestoreSettings& b) {
    return a.mode == b.mode && a.maxBands == b.maxBands && a.maxGainDb == b.maxGainDb
        && a.correctionAmount == b.correctionAmount && a.hpfHz == b.hpfHz
        && a.deEssAmount == b.deEssAmount && a.airTrimDb == b.airTrimDb
        && a.bypass == b.bypass && a.axis1 == b.axis1 && a.axis2 == b.axis2
        && a.learn == b.learn && a.settleSeconds == b.settleSeconds
        && a.autoStopSeconds == b.autoStopSeconds && a.stabilizer == b.stabilizer;
}

// Settings that change the answer rather than how it is played back.  Bypass, learn and
// the two stop settings are deliberately not here: they change what you hear, not what
// was solved.
bool solveRelevant(const aeq::RestoreSettings& a, const aeq::RestoreSettings& b) {
    return a.mode != b.mode || a.correctionAmount != b.correctionAmount
        || a.hpfHz != b.hpfHz || a.deEssAmount != b.deEssAmount
        || a.airTrimDb != b.airTrimDb || a.axis1 != b.axis1 || a.axis2 != b.axis2;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout AeqAudioProcessor::createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<AudioParameterFloat>(kAmount, "Standard %",
              NormalisableRange<float>(0.f, 100.f, 0.1f), 100.f,
              AudioParameterFloatAttributes().withLabel("%")));
    // NOTE: 0 must be inside the range - it is the "AUTO" position.  A default
    // outside NormalisableRange is silently clamped by JUCE, which would pin the
    // low cut to 20 Hz and quietly disable the automatic decision.
    l.add(std::make_unique<AudioParameterFloat>(kHpf, "Low cut (Hz)",
              NormalisableRange<float>(0.f, 220.f, 1.f), 0.f,
              AudioParameterFloatAttributes().withLabel("Hz")
                .withStringFromValueFunction([](float v, int) {
                    return v < 1.f ? juce::String("AUTO") : juce::String((int)v);
                })));
    l.add(std::make_unique<AudioParameterFloat>(kDeEss, "De-esser",
              NormalisableRange<float>(0.f, 100.f, 1.f), 0.f,
              AudioParameterFloatAttributes().withLabel("%")));
    l.add(std::make_unique<AudioParameterChoice>(kMode, "Mode",
              juce::StringArray{"Restore (fix problems)", "Match (corpus tone)"}, 0));
    l.add(std::make_unique<AudioParameterFloat>(kAxis1, "Warm <-> Presence",
              NormalisableRange<float>(-1.f, 1.f, 0.01f), 0.f));
    l.add(std::make_unique<AudioParameterFloat>(kAxis2, "Body <-> Air",
              NormalisableRange<float>(-1.f, 1.f, 0.01f), 0.f));
    l.add(std::make_unique<AudioParameterFloat>(kAir, "Air trim",
              NormalisableRange<float>(-6.f, 6.f, 0.1f), 0.f,
              AudioParameterFloatAttributes().withLabel("dB")));
    // How long it listens before the correction is allowed into the signal path.
    // 30 s was the first guess and it was wrong for the way the tool is used: with a
    // verse in front of it, half a minute of "nothing happened" reads as "it does not
    // work".  Eight seconds is a phrase; the correction keeps refining afterwards.
    // The knob on the panel.  0 = the pass ends when the person ends it, which is the
    // promise on the header; anything else is the user asking the plugin to stop for
    // them, and then the seal says so.
    l.add(std::make_unique<AudioParameterFloat>(kAutoStop, "Auto-stop after",
              NormalisableRange<float>(0.f, 300.f, 1.f), 0.f,
              AudioParameterFloatAttributes().withLabel("s")
                .withStringFromValueFunction([](float v, int) {
                    return v < 1.f ? juce::String("OFF") : juce::String((int)v) + " s";
                })));
    //
    // 0 is the default and it means **wait for the end of the take**, not "off".  The take
    // this plugin is built for is a finished vocal stem dropped on its own track at the end
    // of the session - the user said so in as many words.  A pass that decides after 45 s of
    // a four-minute song has seen a verse and a chorus at most, and the number of bands it
    // solves is the number of problems it *found*: the wrong twelve seconds is the wrong
    // EQ.  So the plugin hears the whole thing first and decides once, at the end.
    //
    // Any non-zero value is the older, faster promise: decide after N seconds of ACTIVE-proxy frames accepted by Analyzer's adaptive activity gate
    // and keep refining.  It is still there for a short loop or a quick look, and the panel
    // prints which of the two rules is in force, because the two are not the same product.
    l.add(std::make_unique<AudioParameterFloat>(kSettle, "Decide after",
              NormalisableRange<float>(0.f, 300.f, 1.f), 0.f,
              AudioParameterFloatAttributes().withLabel("s")
                .withStringFromValueFunction([](float v, int) {
                    return v < 1.f ? juce::String("END OF TAKE") : juce::String((int)v) + " s";
                })));
    // The stabilizer: ten moving bands that hold the voice on the curve this take gave
    // it.  100 % is the product; 0 % takes them out of the path, which is the honest way
    // to hear what they are doing.
    l.add(std::make_unique<AudioParameterFloat>(kStable, "Stabilizer",
              NormalisableRange<float>(0.f, 100.f, 1.f), 100.f,
              AudioParameterFloatAttributes().withLabel("%")));
    l.add(std::make_unique<AudioParameterBool>(kBypass, "Bypass", false));
    return l;
}

AeqAudioProcessor::AeqAudioProcessor()
    : AudioProcessor(BusesProperties()
                        .withInput("Input", juce::AudioChannelSet::stereo(), true)
                        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "AEQ_RESTORE", createLayout()) {
    // 30 Hz is for the *display*: the analyser's moving spectrum is published here
    // and nowhere else, so the curve moves with the music.  Solving is the expensive
    // part and stays at ~4 Hz (see timerCallback) - the two used to be the same
    // tick, which is why the analyser only moved four times a second.
    startTimerHz(30);
}

void AeqAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    // Listen mode never survives anything.
    //
    // Two events call prepareToPlay, and both must leave it off: a project being opened, and
    // an offline render being set up.  A render taken with a monitoring aid switched on is
    // the worst thing this plug-in could produce - the file would be the correction with the
    // voice subtracted and it would sound, to someone checking quickly, like a strange quiet
    // take.  So the reset lives here rather than in the editor: the host calls this, the user
    // does not have to remember anything, and there is no path into a render that skips it.
    core_.setListen(aeq::RestoreCore::Listen::Off);

    core_.prepare(sampleRate, samplesPerBlock);
    settingsFromParams();               // so the first block already has them
    core_.setSettings(settings_);
    lastPushed_ = settings_;
}

void AeqAudioProcessor::releaseResources() {}

bool AeqAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();

    // **A disabled bus is the layout a host asks about while it is *loading* the plug-in.**
    //
    // FL Studio creates the instance with its buses disabled, asks whether that is
    // acceptable, and only then negotiates the real layout.  This function used to answer
    // "no" - it required mono or stereo and therefore rejected the zero-channel set - and
    // the instance never came up: the plug-in appeared in the scan and never loaded.  That
    // is the whole of the reported symptom ("بتظهر في الـ Scan لكن تحميلها مش بيكتمل"), and
    // it is not specific to FL - any host that probes with a disabled bus sees the same
    // refusal, which is why the accepted layouts of a non-synth effect conventionally
    // include the empty one.
    //
    // Accepting it costs nothing downstream: `processBlock` is never called with a
    // disabled main bus (JUCE does not call it) and the DSP reads `getTotalNumInputChannels`
    // per block anyway.
    if (in.isDisabled() && out.isDisabled()) return true;

    if (in != out) return false;
    if (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo()) return true;

    // A host may present n > 2 channels on a track the plug-in is inserted into (a
    // surround bus, a stem with side channels).  Refusing those made the plug-in vanish
    // from that track's insert list; accepting the count and mixing the first two
    // channels is what an EQ on a vocal is expected to do, and `processBlock` already
    // reads channel 0/1 and ignores the rest.
    return in.size() >= 1 && in.size() <= 8;
}

void AeqAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    if (resetRequested_.exchange(false)) core_.reset();

    // ---- listen mode is a monitoring aid and cannot reach a render -------------------
    //
    // The user asked for this specifically, and was right to: `prepareToPlay` alone is not a
    // guarantee, it is a habit.  A host is free to call `processBlock` in offline/export mode
    // WITHOUT calling `prepareToPlay` again - bouncing a selection, "apply to file",
    // Freeze/Bounce-In-Place, an export dialog that reuses the live instance.  The plugin is
    // told it is rendering through `isNonRealtime()`, and that is the only signal that
    // arrives at the moment the render happens.
    //
    // So there are two layers, and they are deliberately redundant:
    //   1. prepareToPlay resets listen to Off (the project-open path and the normal render).
    //   2. every block asks the host whether it is rendering, and if it is, listen is forced
    //      Off before the core sees a single sample - and it is forced Off in the CORE, not
    //      merely ignored here, so a solo path cannot keep a stale filter state either.
    // Off is bit-identical to the feature not existing (R1 in aeq_listen), so a render is
    // the corrected take whatever the panel was showing.
    if (isNonRealtime() && core_.listenMode() != aeq::RestoreCore::Listen::Off) {
        // Message thread only when it can be taken; the audio thread must never block on it.
        // A miss leaves the mode on for this block, which the next block retries - and it is
        // logged nothing, because an export must not print.
        const juce::ScopedTryLock tryListen (listenRenderLock_);
        if (tryListen.isLocked()) {
            core_.setListen (aeq::RestoreCore::Listen::Off);
            // The panel has to be told, or the export finishes and the keys still say DELTA
            // while the audio is the take.  One store; the editor's timer reads it.
            listenForcedOffByRender_.store (true, std::memory_order_release);
        }
    }

    // parameters -> settings (cheap, no allocation)
    settingsFromParams();
    // only touch the core when something actually moved: setSettings rebuilds
    // the cascade, and doing that on every block is an allocation on the audio
    // thread for no reason
    if (!sameSettings(settings_, lastPushed_)) {
        // A control that changes the *rule* - the mode, the strength macro, a taste axis,
        // the low cut - has to re-solve the take it already heard, or it does nothing at
        // all once the pass is sealed.  Which is what they all did in 1.2.12: the seal
        // froze the decision and the panel went on showing a mode that was not in it.
        // Flagged here (audio thread, one store) and solved on the message thread.
        if (solveRelevant(settings_, lastPushed_)) needsResolve_.store (true, std::memory_order_release);
        core_.setSettings(settings_);
        lastPushed_ = settings_;
    }

    // Tell the core whether the transport is rolling.  This is the only signal a plugin gets
    // that a song has been played through, and the whole "scan the take before deciding"
    // promise rests on it: with no play head the core cannot know the take has ended, so it
    // waits rather than deciding from a fragment.
    {
        bool playing = false, hasHead = false;
        if (auto* head = getPlayHead()) {
            if (const auto pos = head->getPosition()) {
                hasHead = true;
                playing = pos->getIsPlaying();
            }
        }
        core_.setTransport (playing, hasHead);

        // ---- a stop puts the monitoring back to the take --------------------------
        //
        // Transport stop is the moment a user stops listening deliberately, and it is also
        // the moment they are most likely to hit record or export next.  Leaving DELTA armed
        // across a stop means the next thing they hear - or render - is a correction with no
        // voice under it.  So a stop edge clears the mode, and it is the falling edge that
        // clears it: a project that opens paused must not have its mode cleared before the
        // user ever presses play, and a loop that stops and starts must not re-arm anything.
        //
        // Deliberate: pressing play again does NOT restore the mode.  A monitoring aid that
        // comes back by itself is a monitoring aid that renders by itself.
        const bool stopped = hasHead && ! playing && wasPlaying_;
        wasPlaying_ = playing;
        if (stopped && core_.listenMode() != aeq::RestoreCore::Listen::Off) {
            const juce::ScopedTryLock tryListen (listenRenderLock_);
            if (tryListen.isLocked()) {
                core_.setListen (aeq::RestoreCore::Listen::Off);
                listenForcedOffByRender_.store (true, std::memory_order_release);
            }
        }
    }

    const int n = buffer.getNumSamples();
    // A disabled bus, or a block with no channels, reaches here as an empty buffer.
    // `getWritePointer(0)` on an empty buffer asserts in a debug build and is undefined in
    // a release one, and this runs on the audio thread inside the host - the worst place in
    // the product to find out.  Accepting the disabled layout above (which is what makes
    // FL Studio load the plug-in at all) means this path is now reachable, so it is
    // handled rather than assumed away.
    if (n <= 0 || buffer.getNumChannels() < 1) return;
    float* l = buffer.getWritePointer(0);
    float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    core_.processBlock(l, r, n);
}

void AeqAudioProcessor::settingsFromParams() {
    settings_.correctionAmount = apvts_.getRawParameterValue(kAmount)->load() / 100.f;
    settings_.hpfHz            = apvts_.getRawParameterValue(kHpf)->load();
    settings_.deEssAmount      = apvts_.getRawParameterValue(kDeEss)->load() / 100.f;
    settings_.mode             = (int) apvts_.getRawParameterValue(kMode)->load();
    settings_.axis1            = apvts_.getRawParameterValue(kAxis1)->load();
    settings_.axis2            = apvts_.getRawParameterValue(kAxis2)->load();
    settings_.airTrimDb        = apvts_.getRawParameterValue(kAir)->load();
    settings_.settleSeconds    = apvts_.getRawParameterValue(kSettle)->load();
    settings_.autoStopSeconds  = apvts_.getRawParameterValue(kAutoStop)->load();
    settings_.stabilizer       = apvts_.getRawParameterValue(kStable)->load() / 100.0;
    settings_.bypass           = apvts_.getRawParameterValue(kBypass)->load() > 0.5f;
    settings_.learn            = learning_.load();
}

void AeqAudioProcessor::timerCallback() {
    // Analysis and solving happen here, never in processBlock, and never only
    // because the editor is open: the timer lives in the processor, so the plugin
    // works with its window closed - which is what "automatic" has to mean.
    // Every tick: drain the audio thread's ring and publish the display spectrum.
    //
    // Left as one chunk per tick on purpose.  A render 60x faster than real time was
    // measured with this drain and with a drain-until-empty one, and both covered 100 %
    // of the take with nothing dropped - so "the drain is too slow" was not the defect,
    // and changing it would have been a change with no measurement behind it.
    core_.pump();

    // A sealed pass still has to answer when the user moves a control that changes the
    // rule.  Throttled: the solve is the expensive half, and a dragged knob must not turn
    // a 4 Hz job into a 30 Hz one.
    if (needsResolve_.load (std::memory_order_acquire) && core_.committed()
        && (++resolveTick_ % 4 == 0)) {
        needsResolve_.store (false, std::memory_order_release);
        core_.resolveNow();
    }
    else if (!core_.committed()) needsResolve_.store (false, std::memory_order_release);

    if (! learning_.load()) return;

    // Solving is the costly half (FFT statistics, solver, detector, report text) and
    // runs at 30/8 = ~3.75 Hz while learning, then once every 2.5 s.  It must never
    // be in the same tick as the display, or the display inherits its cost.
    const auto st = core_.state();
    const bool settled = st.valid && st.settled;
    if (! settled || (++slowTick_ % 8 == 0)) core_.refresh();
}

AeqAudioProcessor::AutoState AeqAudioProcessor::autoState() const {
    AutoState a;
    const auto st = core_.state();
    a.stage        = core_.committed() ? AutoState::Applied : AutoState::Listening;
    a.activeSeconds = st.analyzedSeconds;
    a.needSeconds  = settings_.settleSeconds > 0.0 ? settings_.settleSeconds : 0.0;
    a.hpfHz        = st.hpfHz;
    a.bands        = core_.appliedBandCount();
    // The voice's pitch, passed through for DISPLAY ONLY.  Nothing in the decision path reads
    // these two numbers - the low cut, the bands and the report come from the analyser's own
    // histogram - so showing them cannot change how the take sounds.  That is the user's rule
    // for 1.4.1: measured F0 with an octave warning, optionally overridden, never a selector
    // that gates the processing.
    a.f0Hz         = st.medianF0;
    a.f0Confidence = st.f0Confidence;
    return a;
}

void AeqAudioProcessor::requestReset() {
    resetRequested_.store (true);
    learning_.store (true);      // a reset that leaves the plugin not listening is a reset
                                 // that needs a second, invisible button
    core_.refresh();             // ... and the analysis half is done here, not "soon"
}

// Stop the learn pass: the decision is solved from everything heard so far, applied
// with a 200 ms fade, and then frozen (Tests/test_commit.cpp proves all three).
void AeqAudioProcessor::stopLearning() {
    core_.commit();
    learning_ = false;
}

// Load a reference profile from a file: the half of Match EQ that lets you point the
// plugin at a record, a stem, or a curve somebody measured for you.  A file that is not a
// profile is refused where it is read (Profile::fromText is a trust boundary), and the
// call returns false so the panel can say so instead of silently aiming at nothing.
bool AeqAudioProcessor::loadReferenceProfile(const juce::File& file) {
    if (! file.existsAsFile()) return false;
    const auto text = file.loadFileAsString();
    const auto prof = aeq::fromText(text.toStdString());
    if (! prof.valid()) return false;
    core_.setReferences({prof}, {1.0});
    std::lock_guard<std::mutex> lk(refMx_);
    referenceText_ = text;
    referenceFile_ = file.getFullPathName();
    // the take has already been measured; a new target is a rule change, so re-solve
    needsResolve_.store(true, std::memory_order_release);
    return true;
}

void AeqAudioProcessor::clearReferenceProfile() {
    core_.setReferences({}, {});
    std::lock_guard<std::mutex> lk(refMx_);
    referenceText_.clear();
    referenceFile_.clear();
    needsResolve_.store(true, std::memory_order_release);
}

juce::String AeqAudioProcessor::referenceLabel() const {
    std::lock_guard<std::mutex> lk(refMx_);
    if (referenceText_.isEmpty()) return {};
    return referenceFile_.isNotEmpty() ? juce::File(referenceFile_).getFileNameWithoutExtension()
                                       : juce::String("REFERENCE");
}

void AeqAudioProcessor::relearn() {
    core_.relearn();
    learning_ = true;
    // Perform the analysis half of the reset now, on this thread - the same thread the
    // 30 Hz timer runs on, so there is nothing to race with.  Without it the counter the
    // panel reads stayed at "HEARD 21.4 S" until the next refresh, and a refresh straight
    // after a reset publishes nothing (the analyser has no window yet) - so the number
    // could sit there for a whole second, or, in a host that is not processing audio,
    // forever.  The control gate caught it: "and the take it had heard is gone".
    core_.refresh();
}

void AeqAudioProcessor::reopenPass() {
    core_.reopen();
    learning_ = true;          // the analysis has to start counting again, or "open" is
                               // a word on a panel and nothing behind it
}

void AeqAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    state.setProperty (kStateVersionKey, kStateVersion, nullptr);
    // The decision is part of the project.  A track that has learned must not have to
    // learn again because the session was reopened - the user's stop is an answer, and
    // answers are saved.
    const auto st = core_.state();
    state.setProperty("committed", core_.committed(), nullptr);
    state.setProperty("hpfHz", st.hpfHz, nullptr);
    state.setProperty("deEssThr", st.deEssThresholdDb, nullptr);
    state.setProperty("deEssGr", st.deEssMaxGrDb, nullptr);
    state.setProperty("heardSeconds", st.analyzedSeconds, nullptr);
    state.setProperty("f0", st.measuredF0, nullptr);
    juce::ValueTree bands("bands");
    for (const auto& b : st.corrective) {
        juce::ValueTree v("band");
        v.setProperty("f0", b.f0, nullptr);
        v.setProperty("q", b.q, nullptr);
        v.setProperty("gain", b.gainDb, nullptr);
        v.setProperty("type", int(b.type), nullptr);
        bands.appendChild(v, nullptr);
    }
    state.appendChild(bands, nullptr);
    // The resonances are part of the applied curve too - they are the narrow notches the
    // detector placed on the take's own ringing, and `activeBands()` includes them.  They
    // were not being saved, so a reopened project came back with fewer bands than the one
    // that was closed: the control gate caught it ("and the same number of bands comes
    // back with it"), which is the one promise a mixer must be able to trust.
    juce::ValueTree resonances("resonance");
    for (const auto& r : st.resonance) {
        juce::ValueTree v("band");
        v.setProperty("f0", r.f0, nullptr);
        v.setProperty("q", r.q, nullptr);
        v.setProperty("gain", r.gainDb, nullptr);
        v.setProperty("type", int(r.type), nullptr);
        resonances.appendChild(v, nullptr);
    }
    state.appendChild(resonances, nullptr);
    // ... and so are the dynamic layers: the bands that follow the note are part of the
    // decision, not a live guess.  Without them a reopened session would sound different
    // from the one that was saved, which is the one thing a mixer must be able to trust.
    juce::ValueTree layers("layers");
    for (int i = 0; i < core_.trackedCount(); ++i) {
        const auto sp = core_.trackedSpec(i);
        juce::ValueTree v("layer");
        v.setProperty("harmonic", sp.harmonic, nullptr);
        v.setProperty("q", sp.q, nullptr);
        v.setProperty("detectQ", sp.detectQ, nullptr);
        v.setProperty("targetDb", sp.targetDb, nullptr);
        v.setProperty("rangeDown", sp.rangeDown, nullptr);
        v.setProperty("rangeUp", sp.rangeUp, nullptr);
        v.setProperty("glideMs", sp.glideMs, nullptr);
        v.setProperty("deadBandDb", sp.deadBandDb, nullptr);
        layers.appendChild(v, nullptr);
    }
    state.appendChild(layers, nullptr);
    // The reference profile travels with the project.  A session that was saved pointing
    // at a record must reopen pointing at the same record - not silently fall back to the
    // default target and sound different, which is the one thing a mixer must be able to
    // trust (the same rule the curves and the layers already follow).
    {
        std::lock_guard<std::mutex> lk(refMx_);
        if (referenceText_.isNotEmpty())
            state.setProperty("referenceProfile", referenceText_, nullptr);
    }
    // ... and so does the *take* the decision was solved from.
    //
    // The decision alone is not enough: every control that changes the rule (strength,
    // mode, the taste axes, the low cut) re-solves from the measurement, and a reopened
    // project has no measurement - the audio is not being learned any more.  So those
    // controls were dead until the user reopened or relearned the take.  The profile is
    // the same object a reference is made of, measured by the same analyser, which is
    // what makes a re-solve after a reopen give the same answer as before it.
    if (core_.committed()) {
        const auto prof = core_.captureProfile ("take");
        if (prof.valid())
            state.setProperty ("takeProfile", juce::String (aeq::toText (prof)), nullptr);
        // the strength the saved bands were scaled by, so a later move can be scaled
        // from the value the project actually stored rather than from 100 %
        state.setProperty ("solvedAmount",
                           double (apvts_.getRawParameterValue (kAmount)->load()) / 100.0,
                           nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void AeqAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    // A saved project carries no listen state (getStateInformation never writes one), and
    // loading one must not inherit the state of the project that was open before it: the
    // mode is a monitor for the take in front of you, not a property of the file.
    core_.setListen(aeq::RestoreCore::Listen::Off);

    if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
        auto tree = juce::ValueTree::fromXml(*xml);
        if (! tree.isValid()) return;

        // The project file is a contract, so it carries the version of the contract in it
        // and this function reads it.  It used to write `version = 2` and never look at it,
        // which meant the first change to the shape of the state would break every project
        // saved before it - silently, because a ValueTree answers a missing property with
        // a default rather than with an error.
        //
        // The three cases, and there is no fourth:
        //   * newer than this build - we do not know what the extra keys mean, and
        //     guessing would apply half a decision.  Refuse the whole state (the plugin
        //     keeps its defaults, which is a visible, honest outcome) and say so once.
        //   * equal - read it exactly.
        //   * older (including a file with no version at all, i.e. 1.2.x before this
        //     line existed) - every key that was added later is optional on the read
        //     path, so an old project loads into the defaults of the new keys.  That is
        //     the migration, and it is why the version is checked *before* the state is
        //     replaced.
        const int version = int (tree.getProperty (kStateVersionKey, 1));
        if (version > kStateVersion) {
            DBG ("AEQ: the project was saved by a newer build (state v" + juce::String (version)
                 + ", this build reads v" + juce::String (kStateVersion) + ") - not loading it");
            stateRefused_ = true;
            return;
        }
        apvts_.replaceState(tree);

        const auto refText = tree.getProperty("referenceProfile").toString();
        if (refText.isNotEmpty()) {
            const auto prof = aeq::fromText(refText.toStdString());
            if (prof.valid()) {
                core_.setReferences({prof}, {1.0});
                std::lock_guard<std::mutex> lk(refMx_);
                referenceText_ = refText;
            }
        }

        if (tree.getProperty("committed")) {
            aeq::RestoreState st;
            st.hpfHz = double(tree.getProperty("hpfHz", 0.0));
            st.deEssThresholdDb = double(tree.getProperty("deEssThr", -30.0));
            st.deEssMaxGrDb = double(tree.getProperty("deEssGr", 0.0));
            st.analyzedSeconds = double(tree.getProperty("heardSeconds", 0.0));
            st.measuredF0 = double(tree.getProperty("f0", 0.0));
            if (auto bands = tree.getChildWithName("bands"); bands.isValid()) {
                for (int i = 0; i < bands.getNumChildren(); ++i) {
                    const auto v = bands.getChild(i);
                    aeq::BandSpec b;
                    b.f0 = double(v.getProperty("f0", 1000.0));
                    b.q = double(v.getProperty("q", 1.0));
                    b.gainDb = double(v.getProperty("gain", 0.0));
                    b.type = aeq::BandType(int(v.getProperty("type", 0)));
                    st.corrective.push_back(b);
                }
            }
            if (auto res = tree.getChildWithName("resonance"); res.isValid()) {
                for (int i = 0; i < res.getNumChildren(); ++i) {
                    const auto v = res.getChild(i);
                    aeq::BandSpec b;
                    b.f0 = double(v.getProperty("f0", 1000.0));
                    b.q = double(v.getProperty("q", 1.0));
                    b.gainDb = double(v.getProperty("gain", 0.0));
                    b.type = aeq::BandType(int(v.getProperty("type", 0)));
                    st.resonance.push_back(b);
                }
            }
            std::vector<aeq::TrackedSpec> layers_;
            if (auto layers = tree.getChildWithName("layers"); layers.isValid()) {
                for (int i = 0; i < layers.getNumChildren(); ++i) {
                    const auto v = layers.getChild(i);
                    aeq::TrackedSpec sp;
                    sp.harmonic = int(v.getProperty("harmonic", 1));
                    sp.q = double(v.getProperty("q", 4.0));
                    sp.detectQ = double(v.getProperty("detectQ", 12.0));
                    sp.targetDb = double(v.getProperty("targetDb", -30.0));
                    sp.rangeDown = double(v.getProperty("rangeDown", 4.0));
                    sp.rangeUp = double(v.getProperty("rangeUp", 0.0));
                    sp.glideMs = double(v.getProperty("glideMs", 25.0));
                    sp.deadBandDb = double(v.getProperty("deadBandDb", 3.0));
                    layers_.push_back(sp);
                }
            }
            core_.restoreDecision(st);
            core_.setTrackedLayers(layers_);     // same order: the decision first, then what it moves
            // ... and the take the decision came from, so the controls that re-solve
            // still have something to re-solve from (see getStateInformation).
            const auto takeText = tree.getProperty ("takeProfile").toString();
            const auto takeProf = takeText.isNotEmpty() ? aeq::fromText (takeText.toStdString())
                                                        : aeq::Profile {};
            if (takeProf.valid())
                core_.restoreMeasurement (takeProf, st.analyzedSeconds,
                                          double (tree.getProperty ("solvedAmount", 1.0)));
            else
                // A project saved before the take travelled with it.  The curve is
                // still restored and still applies; what it cannot do is re-solve, and
                // the panel is told so rather than the dial turning for nothing.
                core_.markTakeUnavailable();
            learning_ = false;      // restored already answered
        } else {
            core_.relearn();
            learning_ = true;
        }
    }
}

juce::AudioProcessorEditor* AeqAudioProcessor::createEditor() {
    return new AeqAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new AeqAudioProcessor();
}
