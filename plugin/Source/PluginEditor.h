#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "ui/CurveView.h"
#include "ui/Access.h"
#include "ui/PanelCopy.h"
#include "ui/Theme.h"
#include "ui/BoxRegistry.h"

// ---------------------------------------------------------------------------
// Geddo AEQ - the window, v9.
//
// The panel is four blocks and nothing else, because five stacked bands of equal
// weight is a form and this is an instrument:
//
//   header  (40)   the mark, the tagline, the seal, the master bypass
//   hero   (486)   the graph, and inside it the take: it fills while it learns and
//                  a machined clamp sits where the person stopped it
//   chips   (64)   the four bands in the signal path - a row, not a table
//   footer  (36)   the mode, one sentence, and the two things a hand turns
//
// Every number here is the same number as design/preview/ui_v9.py (margins 22,
// radii 16/14/12/11/4, type 8/10/12/15), so the render that was signed off and the
// window that ships are the same panel, not two opinions.
//
// Interaction is the story: the clamp IS the stop button (click it when you have
// sung the take), the chips ARE the band trims (drag one), and a double click on
// either one puts it back.
// ---------------------------------------------------------------------------
class AeqAudioProcessorEditor : public juce::AudioProcessorEditor,
                                private juce::Timer,
                                public juce::TooltipClient {
public:
    explicit AeqAudioProcessorEditor (AeqAudioProcessor&);
    ~AeqAudioProcessorEditor() override;

    // ---- screen readers -------------------------------------------------------
    //
    // The three knobs are JUCE sliders and JUCE describes them for free.  Everything else
    // on this panel is a painted Component - the clamp, the bypass key, the reference pill,
    // the band chips, the curve, the problem list - and without a handler a reader says
    // nothing about any of them: the window is a picture, not a control surface.  The class
    // is defined in the .cpp; what it announces is built in ui/Access.h so the words can be
    // asserted without turning VoiceOver on.
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    // Space stops and opens a pass; the arrows nudge the knob that has focus.  A control
    // a person can only reach with a mouse is a control half the people cannot reach.
    bool keyPressed (const juce::KeyPress&) override;
    juce::String getTooltip() override { return tooltip_; }

    // ---- the control test (Tests/ui_shot.cpp) -----------------------------------
    // "Are the keys working" cannot be answered by a screenshot, so the gate presses
    // them: it asks the editor what is at a point, clicks it, and checks that the
    // plugin changed.  That needs the hit rectangles to be answerable from outside
    // paint(), which is all this is.
    enum class Control { None, Clamp, Bypass, Reset, ModeRestore, ModeMatch, Reference,
                         SealAnyway, Chip, StrengthKnob, AutoStopKnob, StabilizerKnob,
                         ListenDelta, ListenBand, ListenOff };
    Control controlAt (juce::Point<int>) const;
    // The one place that answers "where is this control" - for the hit test above, and for
    // the tests that click the real panel instead of trusting a number they were told.
    juce::Rectangle<int> controlBounds (Control c) const;
    // "Seal anyway": the way through a refused seal.  A box of its own, above the ribbon
    // and clear of the clamp's thumb - a person overriding a refusal has to aim at
    // something, and aiming at the thing that just said no is how a refusal becomes a
    // warning.  Empty whenever nothing is being refused, so it cannot be pressed by
    // accident in the ordinary case.
    juce::Rectangle<int> sealAnywayHit() const;

    // ---- listen mode: hear the correction, then hear the take -------------------
    //
    // Three keys on the caption row, and a banner that is drawn whenever the audio leaving
    // this plug-in is not the corrected voice.  The banner is not decoration and it is not
    // a tooltip: a listen mode with no permanent, unmistakable sign is a mode someone
    // leaves on and then renders through.
    //
    // The rules the core enforces, restated here because the panel is where a user meets
    // them: the mode is not saved with the project, it is not automatable, and it is reset
    // by the processor on project open and on every prepare (which includes an offline
    // render).  What the panel adds is that the mode cannot be on without saying so.
    aeq::RestoreCore::Listen listenModeShown() const { return proc_.core().listenMode(); }
    juce::Rectangle<int> listenKey (int i) const;          // 0 = DELTA, 1 = BAND, 2 = OFF
    // Header hit bounds are exposed so the copy-fit gate can prove text clears the buttons.
    juce::Rectangle<int> bypassHit() const;
    juce::Rectangle<int> resetHit() const;
    juce::Rectangle<int> listenBanner() const;             // empty when the mode is Off
    juce::String listenBannerText() const;                 // "" when the mode is Off
    // The key is drawn lit and its word is asserted here, because a key whose label and
    // state disagree is the defect this panel has had before (the mode pill, 1.2.26).
    juce::String listenKeyWord (int i) const;
    bool listenKeyLit (int i) const;
    // What the banner says the WET signal is, in one sentence the gate can read.
    juce::String listenWhatYouHear() const;
    // The refusal rule reads the engine, and the engine cannot be made to drop two thirds
    // of a take on demand inside a screenshot run - the ring's overflow is a timing
    // artefact of a host, not something a test can provoke honestly.  So the harness sets
    // the two numbers the rule reads; `sealRefused()`, the sentence and the hit box are
    // still the shipped ones.
    // returns whether the panel is now refusing - the caller asserts on it
    bool requestRefusalForTest (double coverage, long dropped);
    void clearRefusalForTest();

    // The footer's sentence and the box it has to live in: asserted by the screenshot test,
    // because "the claim does not fit the panel" is a defect no screenshot reviewer sees and
    // every user does.
    // The two mode keys, measured: the word is centred in its key and has to clear the
    // key's own border.  Asserted, because a word that overlaps a 1 px border still draws.
    float modeWordInk (int i) const;
    bool  modeWordFits() const;
    // The hero block and the inset its right-aligned rows stop at - the readout and the
    // legend have to end inside the plate, not on its border.
    juce::Rectangle<int> heroBlock() const;
    // The three footer dials, and whether each one clears the label beside its neighbour at
    // the live window size - the 1.2.62 shot had one dial sitting on the word it belongs to.
    bool dialRowFits() const;
    int wellInsetPx() const;
    juce::Rectangle<float> footerCopyBox() const;
    // The dial group's own scale: min(window/design in x, window/design in y).  One function,
    // because the paint code, the hit boxes and the arithmetic gate must agree.
    float dialScale() const;
    bool footerCopyFits() const;                       // the sentence the panel is saying
    bool footerCopyFits (const juce::String&) const;   // ... and any sentence it could say

    float strengthShown() const { return float (amountKnob_.getValue()); }
    float autoStopShown() const { return float (settleKnob_.getValue()); }
    float stabilizerShown() const { return float (stableKnob_.getValue()); }
    int   chipCount() const { return int (chips_.size()); }
    int   chipSource (int i) const {
        return (i >= 0 && i < int (chips_.size())) ? chips_[size_t (i)].src : -1;
    }

    // ---- the scan, and what runs by itself --------------------------------------
    // The user asked for a scan he can read like Ozone's Match EQ or smart:EQ: a word
    // that says a pass exists and how far it has got, the seconds it covered, the split
    // between the frozen curve and the moving layers with the dB they are taking right
    // now, and one line that says what happens without a hand.  Four questions, four
    // answers, each with its own rectangle - a screenshot cannot prove a sentence is on
    // screen, and a gate that cannot see the words cannot catch them being pushed under
    // the clamp.
    juce::String scanBadgeText() const;      // SCANNED / SCANNING 42% / READY TO SCAN
    juce::Rectangle<int> scanBadge() const;  // the header pill that carries that word
    float scanBadgeInk() const;              // ... and the word's width, tracking included
    juce::String scanStripText() const;      // SCAN 42% · 9 s / ACTIVE 9 s
    juce::Rectangle<float> scanStripArea() const; // exact viewport passed to trackedText()
    juce::String layerReadoutText() const;   // STATIC 3 · DYNAMIC 2 · 0.8 dB
    juce::Rectangle<int> layerReadout() const;
    juce::String autoReadoutText() const;    // curve frozen · AUTO: GAIN + DYNAMIC + ...
    // The row carrying the dry-signal sentence, as a box.  Public because the sentence
    // collided with the readout beside it in the 1.3.3 CI render and a gate has to be able
    // to measure the two against each other: "it looked fine" is how that shipped.
    juce::Rectangle<int> drySentenceRow() const;
    // The measured pitch of the take, as a box.  Display only - it sits beside the dry
    // sentence and reads like a fact about the take, which is what it is.
    juce::Rectangle<int> f0Readout() const;
    // The curve view's dB-label column, as a box, so readouts placed in the hero are held clear
    // of a rectangle that is drawn in another file.
    juce::Rectangle<int> curveAxisGutter() const;
    // The curve's plot area in PANEL coordinates.  `CurveView::plotArea()` is local to that
    // component; this is the single conversion, so no caller has to know the difference.
    juce::Rectangle<int> plotAreaPanel() const;
    // The always-on indicator: a corner badge painted after every other stage, with a colour
    // and a word, at a size that does not shrink below legibility.  Two accessors so the gate
    // can read the geometry and the text separately, and so they cannot disagree.
    juce::Rectangle<int> listenBadge() const;
    // Every rectangle this editor draws or hit-tests, in one list.  Built on demand so a
    // gate can ask "do any two of these share a pixel" at any window size - the question no
    // per-box check can answer, and the one that four releases shipped past.
    aeq::ui::BoxRegistry boxRegistry() const;
    juce::String listenBadgeWord() const;
    void drawListenBadge (juce::Graphics&);
    // what the footer draws: the long verdict, or the written-short one when the row is tight
    juce::String footerSentence() const;
    // every caption in the band row fits the row it is drawn in (7 bands is the stress case)
    bool chipCaptionsFit() const;
    // Why `chipCaptionsFit()` said no, in one line, for the screenshot harness to print.  A
    // gate that reports "no" without saying which card, which row and by how much costs a
    // Windows build plus a parked log to investigate - which is what this cost twice.
    juce::String chipCaptionsWhy() const;
    // Move the clamp without waiting for a pass to run to that point.  The screenshot
    // harness needs it to ask "does the control stay clear of its row's sentence at every
    // position it can take", which is the question that found it parked on the word STILL.
    void setClampFractionForTest (double f) { sealedAt_ = f; resized(); }
    // the strip's legend (decision / measured / reference), as the box it occupies
    juce::Rectangle<float> legendInk() const;
    // the summary lane is bounded by the scan readout, listen keys, and legend; its ink is
    // measured and registered so no sentence can run under OFF/BAND/DELTA.
    juce::Rectangle<float> stripSummaryLane() const;
    juce::Rectangle<int> stripSummary() const;
    juce::String stripSummaryText() const;
    bool stripReadoutFits() const;
    juce::Rectangle<int> autoReadout() const;
    // The ink of the two things the badge has to clear: the name, and the tagline under
    // it.  A sentence that "looks fine" at one window size is not a measurement, and the
    // two rows that hold these have collided once before (1.2.26).
    juce::Rectangle<float> wordmarkInk() const;
    juce::Rectangle<float> taglineInk() const;
    // The stop setting the panel is telling the truth about: 0 when the user ended this
    // pass by hand, because "STOP AT 45 s" beside "STOPPED BY YOU" is two stories.
    double stopSettingShown() const {
        return (proc_.isFrozen() && stoppedByUser_) ? 0.0 : double (settleKnob_.getValue());
    }

private:
    // ---- the four blocks, as fractions of the window so a resize is proportional
    struct Blocks {
        juce::Rectangle<int> header, hero, chips, footer;
    };
    Blocks blocks() const;
    juce::Rectangle<int> heroRow (float y0, float y1) const;   // design y -> window rect
    juce::Rectangle<int> well() const;       // the plot area inside the ribbon
    juce::Rectangle<int> ribbon() const;
    juce::Rectangle<int> clampHit() const;
    // The refusal: does this pass have enough of the take to be sealed on?  Returns true
    // when it refused (and has put the sentence on screen), false when the seal may go
    // ahead.  In the header so the handler that decides is not a lambda inside mouseDown -
    // G55 reads the handler body, and a rule hidden in a 900-character window is a rule the
    // gate cannot see.
    bool showSealRefusal();
    // "Seal anyway": the way through a refused seal.  A box of its own, above the ribbon
    // and to the right of the clamp, so it is never under the clamp's thumb - a person
    // overriding a refusal has to aim at something, and aiming at the thing that just
    // said no is how a refusal becomes a warning.
    // the clamp's centre on the ribbon; one function for the drawing and the hit box
    int clampCentreX() const;
    // Move the clamp without waiting for a pass to run to that point.  The screenshot
    // harness needs it to ask "does the control stay clear of its row's sentence at every
    // position it can take", which is the question that found it parked on the word STILL.

    // A chip is one thing in the chain, and which thing it is comes from the core:
    // band >= 0 is a static band of the committed cascade, tracked >= 0 is a dynamic
    // layer that sits on a harmonic of the pitch.  The row is built from what exists,
    // so it cannot claim a layer the plugin is not running.
    //
    // `src` is the index into the core's band list - which is what setBandTrim wants -
    // while the chip's position in the row is not that index, because bands at 0 dB are
    // not shown.  They were the same number in 1.2.16, and a drag on the third visible
    // band moved whichever band happened to be third in the array.
    struct Chip { int band = -1; int tracked = -1; int src = -1; };
    bool chipDraggable (size_t index) const;
    // What the thing under the mouse is called and what it does.  Every control on this
    // panel is a shape; a shape with no words is a puzzle.
    juce::String tooltipAt (juce::Point<int>) const;
    std::vector<juce::Rectangle<int>> chipRects() const;
    juce::Rectangle<int> modeSeg (int i) const;      // hit: >= 40 px tall
    juce::Rectangle<int> modeSegDraw (int i) const;   // what is painted
    // The reference: the record Match is aiming at.  Left of the seal, because it is a
    // caption on the decision ("aim here"), not a transport control.
    juce::Rectangle<int> referenceHit() const;
    // The seal pill: its words come from the copy module and its box is answerable from
    // outside paint(), so the scan badge and the sub-line can be placed against it.
    juce::Rectangle<int> sealPill() const;
    int chipAt (juce::Point<int>) const;

    void timerCallback() override;
    void buildControls();
    // Ask for a profile file.  Asynchronous: a modal loop inside a plugin window is a
    // plugin window that hangs the host, and JUCE_MODAL_LOOPS_PERMITTED is off here.
    void pickReference();
    std::unique_ptr<juce::FileChooser> refChooser_;
    juce::String refNote_;          // what the last attempt said, for the tooltip
    static int defaultWidth();
    static int defaultHeight();

    void drawHeader (juce::Graphics&, juce::Rectangle<int>);
    void drawWell (juce::Graphics&, juce::Rectangle<int>);
    void drawTake (juce::Graphics&, juce::Rectangle<int>);
    void drawChips (juce::Graphics&, juce::Rectangle<int>);
    void drawFooter (juce::Graphics&, juce::Rectangle<int>);
    void drawTooltip (juce::Graphics&);

    // what the panel knows about the pass; the sentences themselves are in ui/PanelCopy.h
    aeq::copy::Facts panelFacts() const;

public:
    // The accessibility handler reports the same facts the panel paints from, so it needs
    // the same accessor.  Public and const: a reader is not a mutation.
    aeq::copy::Facts factsForAccessibility() const { return panelFacts(); }

private:
    juce::String verdictLine() const;
    juce::String chipMode (size_t index) const;
    bool  hasTrackedLayer() const;

    AeqAudioProcessor& proc_;

    aeq::ui::CurveView curve_;

    juce::Slider amountKnob_, settleKnob_, stableKnob_;
    // the stabilizer's own readout: the bands that are cutting right now, as one number
    float stabTotalShown_ = 0.0f;
    juce::Label  amountName_, settleName_, stabName_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> aAmount_, aSettle_, aStable_;
    std::unique_ptr<juce::LookAndFeel> look_;

    // the seal: how much of the take was heard when it was stopped
    double sealedAt_ = 0.0;        // 0..1 of the ribbon
    bool   committedSeen_ = false;
    bool   stoppedByUser_ = true;  // who ended the pass - the label has to know
    // The refused seal.  `refusalShown_` drives the sentence and the "Seal anyway" box;
    // `sealedAnyway_` records that a person overrode it, so the sealed panel can say so
    // instead of calling a 30 % take an ordinary stop.
    bool   refusalShown_ = false;
    bool   sealedAnyway_ = false;
    // the harness's stand-in for a host that dropped the ring; -1 = read the engine
    double forcedCoverage_ = -1.0;
    long   forcedDropped_ = 0;
    int    hoverChip_ = -1;
    int    listenHover_ = -1;      // which of the three listen keys the pointer is over
    bool   hoverClamp_ = false;
    int    draggedChip_ = -1;
    double dragStartTrim_ = 0.0;
    juce::Point<int> dragOrigin_;

    aeq::RestoreState state_;
    aeq::Measurements meas_;
    std::vector<aeq::BandSpec> bands_;
    std::vector<Chip> chips_;
    std::vector<double> trims_;
    // Which band the keyboard is editing, -1 = none.  Arrow keys move it, Up/Down change
    // that band's trim, Delete puts it back to zero.  The rules are in ui/Access.h so they
    // can be asserted without a window; this is only the index.
    int bandSel_ = -1;
    // what is under the mouse, for the tooltip: the panel names its own controls
    juce::String tooltip_;
    bool haveData_ = false;

    long lastVersion_ = -1;
    int  lastTick_ = -1;
    unsigned long long lastLiveVersion_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AeqAudioProcessorEditor)
};
