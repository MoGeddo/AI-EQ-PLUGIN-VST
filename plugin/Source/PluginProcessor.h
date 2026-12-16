#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Source/dsp/RestoreCore.h"

// Geddo AEQ - VST3 wrapper.
//
// The wrapper is deliberately thin: every risky decision lives in aeq::RestoreCore,
// which is compiled and gated by Tests/test_core.cpp without JUCE in the way.
class AeqAudioProcessor : public juce::AudioProcessor,
                          private juce::Timer {
public:
    AeqAudioProcessor();
    ~AeqAudioProcessor() override = default;

    // --- AudioProcessor -----------------------------------------------------
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Geddo AEQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // --- used by the editor -------------------------------------------------
    aeq::RestoreCore& core() { return core_; }
    juce::AudioProcessorValueTreeState& apvts() { return apvts_; }
    void requestReset();
    // The workflow: listen to the take, the user stops it, it is frozen - and the
    // decision survives a project reload (a track that learned stays learned).
    void stopLearning();
    // Open a sealed pass again: the take stays, the correction stays in the path, and
    // the analysis resumes.  This is the clamp's second press.
    void reopenPass();
    // Forget the take and listen again: the reset icon.  It has to put `learning_` back
    // too - it did not in 1.2.16, so after one stop a reset left the plugin with nothing
    // analysing and no way back short of reopening the project.
    void relearn();

    // Point Match at a profile file.  Returns false if it is not a profile.
    bool loadReferenceProfile (const juce::File& file);
    // Hand the target back to the mode's default (the studio reference in Match, the family
    // average in Restore).  A reference you cannot remove is a reference you are stuck
    // with, which is the same as not having been asked.
    void clearReferenceProfile();
    // What the panel should call the current reference: the file's name, or empty.
    juce::String referenceLabel() const;
    bool isFrozen() const { return core_.frozen(); }
    bool isCommitted() const { return core_.committed(); }
    bool isLearning() const { return learning_; }
    // A reopened project whose take did not travel with it (saved by a build before the
    // take was stored): the curve applies, but a rule-changing control has nothing to
    // re-solve from, and the panel says so instead of letting a dial turn for nothing.
    bool takeAvailable() const { return core_.takeAvailable(); }
    // The project file was written by a newer build and was refused rather than
    // half-read.  The panel can say why its state is not what was saved.
    bool stateWasRefused() const { return stateRefused_; }

    // The whole product in one struct: is it still listening, how much has it heard,
    // what does it need, and what is it doing right now.
    struct AutoState {
        enum Stage { Listening = 0, Applied = 1 };
        int    stage = Listening;
        double activeSeconds = 0.0;     // adaptive activity-gated Analyzer frames; not singing classification
        double needSeconds  = 45.0;     // the safety cap, not the plan
        int    bands        = 0;        // bands in the signal path once applied
        double hpfHz        = 0.0;      // the low cut it decided on
        double f0Hz         = 0.0;      // the voice's measured pitch, 0 = no pitch measured
        double f0Confidence = 0.0;      // 0..1: how much of the take agreed with it
    };
    AutoState autoState() const;
    void setLearning(bool on) { learning_ = on; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void timerCallback() override;
    void settingsFromParams();

    aeq::RestoreCore core_;
    aeq::RestoreSettings settings_, lastPushed_;
    juce::AudioProcessorValueTreeState apvts_;
    std::atomic<bool> learning_{true}, resetRequested_{false};
    // Set when an offline render forced listen mode off (see processBlock).  The editor's
    // timer reads it to say so in words: "the panel said DELTA and the export was the take"
    // must be told, not silently corrected, or the next export is trusted for the wrong
    // reason.  Never cleared by the audio thread - the panel clears it when it has spoken.
    std::atomic<bool> listenForcedOffByRender_{false};
    // The transport's previous state, so a STOP is an edge rather than a level: a project
    // that opens paused must not clear the mode before the user has pressed play.
    bool wasPlaying_ = false;
    // Guards the one listen write that can happen off the message thread.  try_lock only;
    // a miss leaves the mode on for this block and the next block retries.
    juce::CriticalSection listenRenderLock_;
    bool stateRefused_ = false;      // set on the message thread by setStateInformation
    // The reference profile as text, so it can be written into the project state and read
    // back; the curve itself lives in the core.
    mutable std::mutex refMx_;
    juce::String referenceText_, referenceFile_;
    // A control that changes the rule was moved while the pass is sealed: re-solve it on
    // the message thread (see timerCallback), never on the audio thread.
    std::atomic<bool> needsResolve_{false};
    int resolveTick_ = 0;
    int slowTick_ = 0;             // see timerCallback(): slow adaptation once settled
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AeqAudioProcessor)
};
