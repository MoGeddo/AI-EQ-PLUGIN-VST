#include "PluginEditor.h"
#include "ui/BandRow.h"
#include "ui/KnobSpec.h"
#include "ui/Controls.h"
#include "ui/Layout.h"
#include "ui/Logo.h"
#include "ui/Wordmark.h"
#include "ui/PanelCopy.h"

using namespace juce;
using aeq::ui::Palette;
using aeq::ui::Icon;
using aeq::ui::Face;

namespace {

// The design grid, straight out of design/preview/ui_v9.py.  Everything in this file
// is expressed in these numbers, so "the render" and "the window" cannot drift apart
// without someone editing a constant that both of them name.
constexpr float kDesignW = 1180.0f, kDesignH = 700.0f;
constexpr float kMargin = 22.0f;
constexpr float kPanelR = 16.0f, kWellR = 14.0f, kChipR = 12.0f, kPillR = 11.0f;
// The air between a pill's border and the word inside it, per side.  A pill whose text
// touches its own border reads as text that was cut off, which is what the 1.2.71 shot
// showed on SCANNED - 9 px of air on the left and 0 on the right.
constexpr float kPillPadX = 9.0f;
// 1.2.10: the type was too small to read at arm's length and the copy was Arabic.
// Both changed at the user's instruction: the window is English now and everything is
// one size up, twice in the case of the numbers people actually read.
// 1.2.18: the user read the panel and said the labels on the controls were too small to
// make out.  Every size went up one step (11/13/16/21 -> 13/15/18/24) and the four
// steps are still four: a fifth size is how a panel turns into a ransom note.
constexpr float kMicro = 15.0f, kCap = 17.0f, kBody = 20.0f, kValue = 26.0f;
// px of extra space between glyphs on the three Latin readouts (the scan strip, the layer
// line and the auto line).  One number, so the width a box reserves and the width that is
// drawn cannot disagree.
constexpr float kReadoutTrack = 1.1f;
// and the slack in a readout's box: trackedText wraps by word, so a box that is a pixel
// short of the layout's advance prints a second line - the 1.2.47 empty window did.
constexpr float kReadoutSlack = 40.0f;
// How far inside a plate's own edge its right-aligned rows stop.  Every right-aligned line
// on this panel used to end exactly on the well's border, which reads as truncated type.
constexpr float kWellInset = 10.0f;
// The footer dials are lifted off the row's centre line so the plate's bottom edge and its
// 16 px corner do not cut them: at 54 px, centred, the dial's lower arc was outside the plate.
constexpr float kKnobRowUp = 8.0f;

// the hero in design coordinates: y 70..556.  The plot takes everything down to 486,
// the take strip is 494..520, and the caption row is 528..542.  These are y values,
// not fractions: the earlier version of this file multiplied a design y by the height
// scale and the strip collapsed to a line on every window taller than the design.
// 1.2.18: the type went up a step, so the hero gives 16 px of height back to the two rows
// under it (the graph is still 67 % of the window) and every row inside the hero moved up
// with it.  These are the same numbers as design/preview/ui_v9.py.
// The four blocks' vertical grid.  The band row grew by 16 px in 1.2.68: three rows of type
// (header 16, value 26 -> 32.5 pitch, micro 15 -> 18.75 pitch) plus 7 px of air top and
// bottom need 86.4 px, and the row was 80 - which is why at seven bands the micro line and
// the gain printed through each other at every window size.  The 16 px come out of the graph
// (536 -> 528), which is still 65 % of the window's height, above the 60 % floor the
// identity gate holds; and the band cards get *bigger text room*, not smaller, which is what
// the user asked for.  Every number below is reachable from Layout.h::chipRows().
constexpr float kHeroTop = 70.0f, kHeroBottom = 528.0f;
// one number: the band row's height lives in Layout.h with the card arithmetic that needs
// it, so the block and the three rows inside it cannot disagree about how tall a card is
constexpr float kChipsTop = 536.0f;
constexpr float kChipsBottom = kChipsTop + aeq::ui::layout::kChipsDesignH;
constexpr float kPlotBottom = 446.0f;      // the plot stops here; the strip has its own band
constexpr float kStopTop = 452.0f, kStopBottom = 468.0f;   // the label above the clamp
constexpr float kRibbonTop = 474.0f, kRibbonBottom = 500.0f;
constexpr float kCaptionTop = 506.0f, kCaptionBottom = 524.0f;

// The listen keys live on the caption row, right-aligned, and they are small on purpose:
// this is a monitoring control, not a feature of the instrument.  The banner is a band of
// its own above the caption row, drawn only while a mode is on - a permanent sign, in the
// place the eye already returns to (the row that ends the graph).
constexpr float kListenKeyH = 22.0f;
constexpr float kListenKeyW = 74.0f;   // the floor, not the width: see listenKey()
constexpr float kListenGap  = 6.0f;

// The copy, in English.  Short enough to stay one line at the larger type, and it still
// says what the instrument does rather than what it would like to be.
const char* kTagline   = "listens to the whole take; you stop it";
const char* kSealed    = "SEALED";
const char* kListening = "LISTENING";
const char* kSubSeal   = "nothing moves on its own";
const char* kStopMark  = "STOPPED BY YOU";     // the pass ended where the user ended it
const char* kStopAuto  = "STOPPED AT THE CAP"; // ... or where they told it to stop for them
const char* kStop      = "STOP";               // the clamp at rest: this is where the pass ends
const char* kStopHere  = "STOP HERE";          // ... and on hover, while listening
const char* kRestart   = "learn again";
const char* kMeasuredKey = "measured";
// ... and the third line the graph draws, which had no name on the panel at all: the white
// line that starts at 100 Hz is the reference curve, not the take
const char* kReferenceKey = "reference";
// ... and the fourth: the red vertical stripes where the detector wants a band.  The outside
// review of 1.2.80 counted them: "four red vertical lines, no name, no legend entry".  The
// plot's own legend (ui/CurveView.h) has had a "problem" key since, but the shipped strip is
// drawn here, by the editor, with three keys - so the stripes were still the one kind of ink
// on the panel with no word beside it.
const char* kProblemKey = "problem";
const char* kDecisionKey = "decision";
const char* kStatic    = "STATIC";
const char* kTracked   = "TRACKED";
const char* kEmptyChip = "EMPTY";
const char* kOff       = "OFF";        // a band the user has handed back
const char* kModeRestore = "RESTORE";
const char* kModeMatch   = "MATCH";
// "· " as UTF-8 bytes spelled out, not a character in the source file: the shipped
// 1.2.26 window reads "CONSENSUS Â· AUTO GAIN" because a literal was at the mercy of the
// build's source encoding.  One copy, used by every line that separates two facts.
const char* kMidDot    = "  \xc2\xb7  ";
// The three dials' names, in the one case the rest of the panel speaks.
//
// They were lowercase ("strength", "auto-stop", "stabilizer") while every other word on
// the panel is an uppercase caption - STATIC, SCANNED, STOPPED BY YOU, AUTO GAIN.  The
// outside review of 1.2.80 listed it as one of the things that makes the panel feel
// unfinished, and it is right: two cases on one surface reads as two authors.
//
// Uppercase costs width, and width here is a *measured* budget: the label box is 78 px
// (kDialColW 186 - 84 dial - 16 corner - 8 air) and "AUTO-STOP" in Cairo 17 is 84.4 px,
// which does not fit - test_layout.cpp walks every window width and would fail.  So the
// three names are the SHORT ones that do fit every case they are drawn in (STABILIZER
// 84.4 px is the longest, and it is drawn at kCap 17 * sy, where sy shrinks with the
// window).  If a future name does not fit, the gate says so; it does not become lowercase
// again.
const char* kStrength  = "STRENGTH";
const char* kAutoStop  = "AUTO-STOP";
const char* kStabilizer = "STABILIZER";

// A tracked-out Latin caption.  Arabic must never be tracked (it breaks the joins),
// so this path exists only for the Latin micro-lines.
void trackedText (Graphics& g, const String& s, Rectangle<float> area, Colour c,
                  float size, float tracking = 1.3f, Justification j = Justification::centredLeft,
                  Face face = Face::Regular) {
    AttributedString as;
    as.setJustification (j);
    as.append (s.toUpperCase(), aeq::ui::font (size, face).withExtraKerningFactor (tracking / size), c);
    TextLayout lay;
    lay.createLayout (as, area.getWidth());
    lay.draw (g, area);
}

// The advance a tracked line actually takes.  `aeq::ui::measure` returns the *untracked*
// width, and JUCE 8 deprecates Font::getStringWidthFloat - a TextLayout with no wrap is the
// same shaping the draw call makes, so it is the number the next word should be placed past.
float trackedInk (const String& s, float size, float tracking, Face face) {
    AttributedString as;
    as.append (s.toUpperCase(),
               aeq::ui::font (size, face).withExtraKerningFactor (tracking / size),
               Colours::white);
    TextLayout lay;
    lay.createLayout (as, 10000.0f);
    return lay.getWidth();
}

void arabic (Graphics& g, const char* s, Rectangle<float> area, Colour c, float size,
             Justification j = Justification::centredLeft, Face face = Face::Regular) {
    aeq::ui::draw (g, aeq::ui::u8 (s), area, j, size, c, face);
}

// The knob: a machined part drawn as paths, because the binary carries no sprites -
// anodised to the accent so a metal never introduces a third hue into the panel.
// `box` is the width of the whole control, ring and seat included; the body is 78 % of
// it.  The caller passes a box, not a body, because the value ring is drawn 1.19 x the
// body radius and a child is clipped to its own bounds: at 42 px the ring was being cut
// off at the top of every knob.
void drawKnob (Graphics& g, Point<float> centre, float box, float proportion, bool hover) {
    // The whole radial budget comes from ui/KnobSpec.h - cap, knurled skirt, seat, ring,
    // scale - so that every part of it is inside the square the slider owns and the ring is
    // never crossed by the ticks.  test_dials.cpp holds those relations for every box size.
    //
    // The anatomy is the reference's (dribbble.com/AudioUi, VST kit 01): a dark machined
    // cap, a **knurled skirt** you can see the ridges of, a **thick** coloured arc ring
    // hugging the cap, and a scale only on the dials large enough to carry one.
    const auto k = aeq::ui::knobMetrics (box);
    const float r = k.body;
    const float value = jlimit (0.0f, 1.0f, proportion);
    const auto accent = Palette::accent();
    const auto hot = Palette::accentHi();

    // ---- seat: the recess the whole part sits in, shadowed at the top so the part reads
    // as *in* the plate rather than on it
    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillEllipse (centre.x - k.seat, centre.y - k.seat + 1.0f, k.seat * 2, k.seat * 2);
    g.setColour (Palette::hairline().withAlpha (0.45f));
    g.drawEllipse (centre.x - k.seat, centre.y - k.seat, k.seat * 2, k.seat * 2, 1.0f);

    // ---- knurled skirt: 40 ridges, lit from the top.  This is the one detail that says
    // "turned by a hand" at 54 px, and it is why the reference's small knobs read as
    // hardware while ours read as a circle.
    if (aeq::ui::knobHasKnurl (box)) {
        // Valleys first, then ridges: white at 2-7 % of a near-black plate is not a detail,
        // it is nothing - the 1.2.61 shot still shows a smooth circle.  The grooves are cut
        // in black at 45 %, the ridges are lit white up to 30 % on the top half, and the
        // band is either side of the cap's own edge so the part reads as turned metal.
        for (int i = 0; i < k.knurlCount; ++i) {
            const float a = MathConstants<float>::twoPi * float (i) / float (k.knurlCount);
            const float dx = std::sin (a), dy = -std::cos (a);
            const Line<float> grooveLine (centre.translated (dx * k.knurlIn, dy * k.knurlIn),
                                          centre.translated (dx * k.knurlOut, dy * k.knurlOut));
            g.setColour (Colours::black.withAlpha (0.45f));
            g.drawLine (grooveLine, k.knurlStroke * 1.15f);
            // light comes from above: a ridge faces the light when its normal points up
            const float lit = 0.5f + 0.5f * (-dy);
            g.setColour (Colours::white.withAlpha (0.06f + 0.24f * lit * lit));
            g.drawLine (Line<float> (grooveLine.getStart().translated (k.knurlStroke * 0.5f * dx,
                                                                       k.knurlStroke * 0.5f * dy),
                                     grooveLine.getEnd().translated (k.knurlStroke * 0.5f * dx,
                                                                     k.knurlStroke * 0.5f * dy)),
                        k.knurlStroke * 0.55f);
        }
    }

    // ---- cap: radial, darker at the rim, with a specular arc on the lit side
    ColourGradient body (Palette::surfaceHi().brighter (0.12f), centre.x, centre.y - r * 0.40f,
                         Palette::bg().darker (0.30f), centre.x, centre.y + r, false);
    g.setGradientFill (body);
    g.fillEllipse (centre.x - r, centre.y - r, r * 2, r * 2);
    g.setColour (Colours::white.withAlpha (hover ? 0.26f : 0.16f));
    g.drawEllipse (centre.x - r + 0.5f, centre.y - r + 0.5f, r * 2 - 1.0f, r * 2 - 1.0f, 1.0f);
    g.setColour (hot.withAlpha (0.14f));
    Path cap;
    // the specular highlight belongs on the lit side of the part, which is the top
    cap.addCentredArc (centre.x, centre.y, r * 0.82f, r * 0.82f, 0.0f,
                       -MathConstants<float>::pi * 0.34f,
                       MathConstants<float>::pi * 0.34f, true);
    g.strokePath (cap, PathStrokeType (box * 0.026f));

    // ---- the value ring: the travel in the plate's ink, the value in the accent.  It hugs
    // the cap, thicker than the old hairline groove, because on the reference the ring is
    // the number - there is no other place the eye can read a setting from.
    const float ringR = k.groove;
    Path groove;
    groove.addCentredArc (centre.x, centre.y, ringR, ringR, 0.0f,
                          degreesToRadians (-135.0f), degreesToRadians (135.0f), true);
    // The travel is a real groove, not a hairline: at #39404d over #1f242d a 1 px line is
    // invisible at 54 px, and an invisible ring means the dial has no read-out at all.  The
    // reference's dials keep an unlit track that is clearly darker than the cap.
    g.setColour (Colours::black.withAlpha (0.60f));
    g.strokePath (groove, PathStrokeType (k.grooveStroke + 1.0f, PathStrokeType::curved,
                                          PathStrokeType::rounded));
    g.setColour (Palette::muted().withAlpha (0.28f));
    g.strokePath (groove, PathStrokeType (k.grooveStroke * 0.45f, PathStrokeType::curved,
                                          PathStrokeType::rounded));

    // The arc runs from the *start of the travel* to the value, not from the value to 12
    // o'clock: JUCE measures angles from the top, clockwise, so the travel is -135..+135
    // and the lit part is -135..a.
    const float a = degreesToRadians (-135.0f + 270.0f * value);
    Path arc;
    arc.addCentredArc (centre.x, centre.y, ringR, ringR, 0.0f,
                       degreesToRadians (-135.0f), a, true);
    // At zero the lit arc is a zero-length stroke, i.e. one round dot on the ring's start -
    // on the 1.2.54 shot that read as a stray pink speck beside the knob.  A dial at zero
    // has nothing lit, so the start marker is drawn in the ring's own ink instead.
    // A 3 px arc cannot carry the fill orange: #EC4F02 over a near-black plate reads brown
    // (which is what the 1.2.59 shot shows on the auto-stop dial).  The reference's small
    // knobs draw their ring in the *bright* end of their orange - #FF5100 on kit 01 - so the
    // lit arc is the accent lifted toward its own highlight, at full alpha.
    g.setColour (value < 0.02f ? Palette::hairline() : accent.interpolatedWith (hot, 0.55f));
    g.strokePath (arc, PathStrokeType (k.grooveStroke, PathStrokeType::curved,
                                       PathStrokeType::rounded));

    // ---- the scale, only where it can be read: outside the ring, clear of it
    if (aeq::ui::knobHasTicks (box)) {
        for (int i = 0; i <= 10; ++i) {
            const float ta = degreesToRadians (-135.0f + 27.0f * float (i));
            const bool major = (i % 5 == 0);
            const float inner = major ? k.majorIn : k.tickIn;
            const float dx = std::sin (ta), dy = -std::cos (ta);
            g.setColour ((major ? Palette::text() : Palette::muted()).withAlpha (major ? 0.90f
                                                                                       : 0.45f));
            g.drawLine (Line<float> (centre.translated (dx * inner, dy * inner),
                                     centre.translated (dx * k.tickOut, dy * k.tickOut)),
                        major ? k.majorStroke : k.minorStroke);
        }
    }

    // ---- the screw at the bottom of the seat: a detail from the reference's panels, and
    // it also anchors the part - a dial whose seat has no fastener reads as a sticker
    g.setColour (Colours::black.withAlpha (0.65f));
    g.fillEllipse (centre.x - box * 0.020f, centre.y + k.seat - box * 0.032f,
                   box * 0.040f, box * 0.040f);
    g.setColour (Colours::white.withAlpha (0.10f));
    g.drawLine (centre.x - box * 0.012f, centre.y + k.seat - box * 0.012f,
                centre.x + box * 0.012f, centre.y + k.seat - box * 0.012f, 1.0f);

    // ---- needle, from the centre out: never a dot in the middle
    // A pointer that starts *off* the centre, like the reference's: a line from the middle
    // out, with a small round head - not a lollipop.  At 54 px the old 6 px head plus a
    // 3.2 px shaft was half the cap's width and read as a stick with a bead on it.
    const Point<float> tail (centre.x + std::sin (a) * r * 0.18f,
                             centre.y - std::cos (a) * r * 0.18f);
    const Point<float> tip (centre.x + std::sin (a) * r * 0.70f,
                            centre.y - std::cos (a) * r * 0.70f);
    g.setColour (Colours::black.withAlpha (0.55f));
    g.drawLine (Line<float> (tail.translated (0.0f, 1.2f), tip.translated (0.0f, 1.2f)),
                box * 0.055f);
    g.setColour (hot);
    g.drawLine (Line<float> (tail, tip), box * 0.044f);
    g.fillEllipse (tip.x - box * 0.040f, tip.y - box * 0.040f, box * 0.080f, box * 0.080f);
}

} // namespace

// ---------------------------------------------------------------------------
class AeqSliderLook : public LookAndFeel_V4 {
public:
    void drawRotarySlider (Graphics& g, int x, int y, int width, int height,
                           float, float, float, Slider& s) override {
        // The slider's value is in *parameter* units (0..100 %, 0..300 s); the dial is in
        // proportions.  Passing getValue() straight into the angle arithmetic is how the
        // knobs came to spin: 100 % was 26 865 degrees.  valueToProportionOfLength also
        // respects a skewed range, so the needle points where the number says.
        const float p = float (s.valueToProportionOfLength (s.getValue()));
        // Press = 0.96 scale, the craft-floor number, and it is a *transform*: nothing is
        // re-laid-out, nothing below moves, and it costs one draw.  Hover is the ring.
        const bool down = s.isMouseButtonDown();
        const float scale = down ? 0.96f : 1.0f;
        const float box = float (jmin (width, height)) * scale;
        drawKnob (g, { x + width * 0.5f, y + height * 0.5f }, box,
                  p, s.isMouseOverOrDragging());
    }
    void drawLabel (Graphics&, Label&) override {}   // every label here is drawn by the editor
};

// ---------------------------------------------------------------------------
AeqAudioProcessorEditor::AeqAudioProcessorEditor (AeqAudioProcessor& p)
    : AudioProcessorEditor (&p), proc_ (p) {
    look_ = std::make_unique<AeqSliderLook>();
    setLookAndFeel (look_.get());

    setResizable (true, true);
    setWantsKeyboardFocus (true);
    setResizeLimits (1000, 660, 1800, 1200);

    curve_.setEmbedded (true);
    addAndMakeVisible (curve_);
    curve_.onTrim = [this] (int index, double trimDb) { proc_.core().setBandTrim (index, trimDb); };
    curve_.onTrimReset = [this] (int index) { proc_.core().setBandTrim (index, 0.0); };

    buildControls();
    setSize (defaultWidth(), defaultHeight());
    resized();
    startTimerHz (30);
}

// v9 has two knobs, because everything else on this panel is a decision the plugin
// makes by itself.  The five parameters that used to be knobs (low cut, de-ess, the
// two axes, air) are still real parameters: they stay in the APVTS, they are
// automatable, and what the plugin decided about them is in the report line.  What
// they are not any more is five more things to look at.
void AeqAudioProcessorEditor::buildControls() {
    struct K {
        Slider* slider; Label* name;
        const char* id; const char* label; int decimals;
    };
    const K specs[] = {
        { &amountKnob_, &amountName_, "amount",   kStrength,  0 },
        { &settleKnob_, &settleName_, "auto_stop", kAutoStop, 0 },
        { &stableKnob_, &stabName_,   "stable",    kStabilizer, 0 },
    };

    for (const auto& k : specs) {
        k.slider->setSliderStyle (Slider::RotaryVerticalDrag);
        // 320 px of travel for the whole range: a hand can find 1 % on a 42 px knob.
        k.slider->setMouseDragSensitivity (320);
        k.slider->setVelocityBasedMode (false);
        k.slider->setRepaintsOnMouseActivity (true);
        k.slider->setTooltip (k.label);
        k.slider->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        k.slider->setRotaryParameters (MathConstants<float>::pi * 1.25f,
                                       MathConstants<float>::pi * 2.75f, true);
        k.slider->setNumDecimalPlacesToDisplay (k.decimals);
        if (auto* param = proc_.apvts().getParameter (k.id))
            k.slider->setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        addAndMakeVisible (k.slider);

        k.name->setText (aeq::ui::u8 (k.label), dontSendNotification);
        k.name->setJustificationType (Justification::centred);
        k.name->setInterceptsMouseClicks (false, false);
        k.name->setVisible (false);       // the editor draws every label in v9's type
        addChildComponent (k.name);
    }

    // both attachments live for the editor's lifetime; the parameters are the model
    aAmount_ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (
        proc_.apvts(), "amount", amountKnob_);
    // The second dial is "auto-stop", and it has to be attached to the parameter it is
    // labelled with.  In 1.2.15 it was still bound to "settle_s" (the trust threshold),
    // so the knob that says OFF at 0 was showing 45 s and was driving something else.
    aSettle_ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (
        proc_.apvts(), "auto_stop", settleKnob_);
    aStable_ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (
        proc_.apvts(), "stable", stableKnob_);
}

AeqAudioProcessorEditor::~AeqAudioProcessorEditor() {
    setLookAndFeel (nullptr);
}

int AeqAudioProcessorEditor::defaultWidth()  { return int (kDesignW); }
// The design height is 700 px.  On a 768 px laptop that is the whole screen: the host's
// own title bar, the taskbar and the plugin's frame do not fit, and the bottom row - the
// floor where the verdict and the two dials live - is off the display.  The previous
// version hard-coded the design size and a layout gate caught it: "the default window
// size does not consult the display".  Now the height is the design height, capped to
// what is actually available, and never below the point where the layout stops working.
int AeqAudioProcessorEditor::defaultHeight()
{
    constexpr int kFloor = 560;          // below this the chip row clips its own type
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto usable = d->userArea.getHeight() - 90;   // host chrome + taskbar
        return juce::jlimit (kFloor, int (kDesignH), usable);
    }
    return int (kDesignH);               // no display (tests, headless render): the design
}

// --------------------------------------------------------------------------- geometry
AeqAudioProcessorEditor::Blocks AeqAudioProcessorEditor::blocks() const {
    const float sx = float (getWidth()) / kDesignW;
    const float sy = float (getHeight()) / kDesignH;
    auto R = [sx, sy] (float x0, float y0, float x1, float y1) {
        return Rectangle<int> (roundToInt (x0 * sx), roundToInt (y0 * sy),
                               roundToInt ((x1 - x0) * sx), roundToInt ((y1 - y0) * sy));
    };
    Blocks b;
    b.header = R (kMargin, 10, kDesignW - kMargin, 68);
    b.hero   = R (kMargin, kHeroTop, kDesignW - kMargin, kHeroBottom);
    b.chips  = R (kMargin, kChipsTop, kDesignW - kMargin, kChipsBottom);
    b.footer = R (kMargin, 640, kDesignW - kMargin, 686);
    return b;
}

Rectangle<int> AeqAudioProcessorEditor::heroRow (float y0, float y1) const {
    const auto hero = blocks().hero;
    const float sy = float (getHeight()) / kDesignH;
    return { hero.getX(), hero.getY() + roundToInt ((y0 - kHeroTop) * sy), hero.getWidth(),
             jmax (2, roundToInt ((y1 - y0) * sy)) };
}

Rectangle<int> AeqAudioProcessorEditor::ribbon() const {
    return heroRow (kRibbonTop, kRibbonBottom);
}

Rectangle<int> AeqAudioProcessorEditor::well() const {
    // everything the curve owns: the hero without the take strip and its caption
    return heroRow (kHeroTop, kPlotBottom);
}

// The strip's legend, as one box: three keys, each a word and a dot, placed right to left
// from the well's own right edge.  A function and not a loop inside the paint code, because
// the sentence beside it has to know where the legend starts.
// Does the strip's sentence fit between the scan strip and the legend?  The paint code
// chooses between three lengths of it (with the match distance, with the automatic gain, and
// the two facts that always show); this asks the same question with the same measurement, so
// a gate can hold it at every window size instead of trusting the screenshot.
bool AeqAudioProcessorEditor::stripReadoutFits() const {
    const float sy = float (getHeight()) / kDesignH;
    const float sx = float (getWidth()) / kDesignW;
    const auto caption = heroRow (kCaptionTop, kCaptionBottom).toFloat();
    const float rowScale = jmin (sx, sy);
    const float stripW = trackedInk (scanStripText(), kMicro * rowScale, kReadoutTrack,
                                     Face::SemiBold) + 2.0f * rowScale;
    const float left  = caption.getX() + stripW + 20.0f * sx;
    const float right = legendInk().getX() - 12.0f * sx;
    String target = String (proc_.core().targetName());
    if (proc_.core().hasReference()) {
        const String n = String (proc_.core().referenceName());
        target = n.isNotEmpty() ? ("REFERENCE " + n.toUpperCase()) : String ("REFERENCE");
    }
    const String base = String (int (bands_.size())) + " BANDS"
                        + String::fromUTF8 (kMidDot) + target;
    return trackedInk (base, kMicro * rowScale, 1.1f, Face::Regular) <= right - left;
}

Rectangle<float> AeqAudioProcessorEditor::legendInk() const {
    const float sy = float (getHeight()) / kDesignH;
    const float sx = float (getWidth()) / kDesignW;
    const float rowScale = jmin (sx, sy);      // the caption row's type scale (drawTake)
    const auto caption = heroRow (kCaptionTop, kCaptionBottom).toFloat();
    float rx = caption.getRight() - kWellInset * sx;
    const float right = rx;
    const char* keys[] = { kDecisionKey, kMeasuredKey, kReferenceKey, kProblemKey };
    for (const char* k : keys) {
        const float w = aeq::ui::measure (aeq::ui::u8 (k), kCap * rowScale);
        rx -= w + 30.0f * rowScale;
    }
    return { rx, caption.getY(), right - rx, caption.getHeight() };
}

std::vector<Rectangle<int>> AeqAudioProcessorEditor::chipRects() const {
    const auto c = blocks().chips;
    const int gap = roundToInt (10.0f * float (getWidth()) / kDesignW);
    const int n = jmax (1, int (chips_.size()));
    const int w = (c.getWidth() - gap * (n - 1)) / n;
    std::vector<Rectangle<int>> out;
    for (int i = 0; i < n; ++i)
        out.push_back ({ c.getX() + i * (w + gap), c.getY(), w, c.getHeight() });
    return out;
}

// The mode pills are drawn 26 px tall, and a 26 px target is a target a hand misses.
// The *hit* rectangle is therefore padded out to the 40 px floor while the *drawn*
// rectangle stays where the design put it - the pointer gets the slack, the picture does
// not move.  (make-interfaces-feel-better: hit areas 44/40; impeccable: the thing you
// press must be the thing you see plus slack, never a different shape.)
Rectangle<int> AeqAudioProcessorEditor::modeSegDraw (int i) const {
    const auto f = blocks().footer;
    const int h = roundToInt (26.0f * float (getHeight()) / kDesignH);
    const int w = roundToInt (90.0f * float (getWidth()) / kDesignW);
    return { f.getX() + i * w, f.getCentreY() - h / 2, w, h };
}

Rectangle<int> AeqAudioProcessorEditor::modeSeg (int i) const {
    auto r = modeSegDraw (i);
    const int minH = roundToInt (40.0f * float (getHeight()) / kDesignH);
    const int slop = roundToInt (3.0f * float (getWidth()) / kDesignW);
    if (r.getHeight() < minH)
        r = r.withSizeKeepingCentre (r.getWidth(), minH);
    return r.expanded (slop, 0);
}

Rectangle<int> AeqAudioProcessorEditor::bypassHit() const {
    const auto hd = blocks().header;
    const int s = roundToInt (40.0f * float (getHeight()) / kDesignH);
    // 106 design px from the right edge, not 78: the key is 34 px in a 40 px target and the
    // panel's corner radius is 16, so at 78 the key sat *on* the rounded corner and hung
    // outside the plate (the 1.2.53 shot shows it half off the window).
    return { hd.getRight() - roundToInt (106.0f * float (getWidth()) / kDesignW),
             hd.getCentreY() - s / 2, s, s };
}

Rectangle<int> AeqAudioProcessorEditor::resetHit() const {
    auto b = bypassHit();
    b.translate (-roundToInt (44.0f * float (getWidth()) / kDesignW), 0);
    return b;
}

// The reference pill: what Match is aiming at, and the way to change it.  It sits in the
// header's empty middle, left of the seal cluster, and it is drawn 30 design px tall - so
// its *hit* box is padded to the 40 px floor exactly like the mode pills, and the pointer
// gets the slack while the picture stays where the grid put it.
Rectangle<int> AeqAudioProcessorEditor::referenceHit() const {
    const auto hd = blocks().header;
    const float sx = float (getWidth()) / kDesignW;
    const float sy = float (getHeight()) / kDesignH;
    const int w = roundToInt (160.0f * sx);
    const int h = roundToInt (30.0f * sy);
    Rectangle<int> r (hd.getX() + roundToInt (620.0f * sx),
                      hd.getCentreY() - h / 2 - roundToInt (6.0f * sy), w, h);
    const int minH = roundToInt (40.0f * sy);
    if (r.getHeight() < minH) r = r.withSizeKeepingCentre (r.getWidth(), minH);
    return r;
}

// The seal pill, answerable from outside paint(): the scan badge is placed against it,
// and the sub-line is placed against its bottom edge.
Rectangle<int> AeqAudioProcessorEditor::sealPill() const {
    const float sy = float (getHeight()) / kDesignH;
    const auto hd = blocks().header;
    const String sealText = String (aeq::copy::stateWord (panelFacts()));
    // The pill's width comes from its word, and the word got longer when the seal started
    // saying *who* ended the pass ("SEALED (AUTO-STOP)").  It is measured, and the pill is
    // clamped so it can never run into the bypass key: a pill that overlaps a control is a
    // control nobody can press.
    float textW = aeq::ui::measure (sealText, kCap * sy);
    const float by = float (bypassHit().getX());
    const float maxRight = by - 12.0f * sy;
    const float pillW = jmin (textW + 44.0f * sy, maxRight - float (hd.getX()));
    (void) textW;
    const auto rs = resetHit();
    return { roundToInt (float (rs.getX()) - pillW - 10.0f * sy),
             hd.getY() + roundToInt (4.0f * sy), roundToInt (pillW), roundToInt (30.0f * sy) };
}

// The tagline's ink (not the 625 px box it is laid out in): a line placed to the right of
// this can be proven not to run into the one sentence that names the product.
Rectangle<float> AeqAudioProcessorEditor::taglineInk() const {
    const float sy = float (getHeight()) / kDesignH;
    const auto h = blocks().header.toFloat();
    const float hsel = h.getHeight() / 52.0f;
    const float markW = 46.0f * hsel * aeq::ui::Logo::aspect();
    const float markRight = h.getX() + markW;
    const float ws = kBody * sy;
    // 8 px under the name, not 2: the scan badge sits on the name/pill row, and the tagline
    // starts below the badge's bottom edge (34*sy) at every window size.  Two rows that can
    // collide at one aspect ratio are two rows that will collide at one aspect ratio.
    const float tagY = h.getY() + 4.0f * sy + ws * 1.15f + 8.0f * sy;
    return { markRight + 10.0f * sy, tagY,
             aeq::ui::measure (kTagline, kCap * sy) + 2.0f * sy, kCap * sy * 1.35f };
}

// The ink of "GEDDO AEQ": the two words of the name, from the mark's right edge to the
// end of the second word's advance.  The scan badge has to sit right of this and left of
// the reference pill, and "it looked fine on my screen" is not a measurement.
Rectangle<float> AeqAudioProcessorEditor::wordmarkInk() const {
    const float sy = float (getHeight()) / kDesignH;
    const auto h = blocks().header.toFloat();
    const float hsel = h.getHeight() / 52.0f;
    const float markW = 46.0f * hsel * aeq::ui::Logo::aspect();
    const float ws = kBody * sy;
    constexpr float kTrack = 3.4f;
    const float wordX = h.getX() + markW + 12.0f * hsel;
    const float w1 = aeq::ui::measure ("GEDDO", ws, Face::SemiBold);
    const float x2 = wordX + aeq::ui::secondWordX (w1, 5, kTrack * sy, 22.0f * sy);
    const float w2 = aeq::ui::measure ("AEQ", ws, Face::Regular) + 5.0f * kTrack * sy;
    return { wordX, h.getY() + 4.0f * sy, x2 + w2 - wordX, ws * 1.15f };
}

// ---- the scan, and what runs by itself --------------------------------------
// Four readouts, in the order a person asks: has it scanned (header badge), how much
// (the strip in the caption), what is frozen and what moves (the row above the take),
// and what happens without a hand (the line under the seal).
String AeqAudioProcessorEditor::scanBadgeText() const {
    return String (aeq::copy::scanWord (panelFacts()));
}

Rectangle<int> AeqAudioProcessorEditor::scanBadge() const {
    const float sy = float (getHeight()) / kDesignH;
    const float sx = float (getWidth()) / kDesignW;
    const auto hd = blocks().header;
    // The LED, the word, and the padding either side of them.  The word is measured with
    // `trackedInk()` - the width of the string **with the tracking it is drawn with** - not
    // with `measure()`, which is the untracked advance.  At 17 px the tracking adds 6.6 px
    // over "SCANNED" and the pill was 6.6 px too narrow for its own text: the word was
    // pinned to the left pad and ran into the right border (9 px of air on the left, 13 on
    // the right - and the last glyph's sidebearing is not air).  The same defect, at the
    // same numbers, is in `autoReadout()` below.
    // ... and a real pad on *each* side of the word.  The old `+ 12 * sy` was the whole pad,
    // split between both edges, so a correct ink width would have left 0 px of air and the
    // word would still touch the border - just evenly.  `kPillPadX` is the pad.
    const float w = 18.0f * sy + trackedInk (scanBadgeText(), kCap * sy, kReadoutTrack,
                                             Face::SemiBold) + 2.0f * kPillPadX * sy;
    return { referenceHit().getX() - roundToInt (w) - roundToInt (14.0f * sx),
             hd.getY() + roundToInt (4.0f * sy), roundToInt (w), roundToInt (30.0f * sy) };
}

// The width the badge's word actually occupies, tracking included - the number
// `scanBadge()` has to build the pill around, exposed so a gate can ask whether the pill is
// wide enough for the word rather than trusting that the two agree.
float AeqAudioProcessorEditor::scanBadgeInk() const {
    return trackedInk (scanBadgeText(), kCap * float (getHeight()) / kDesignH, kReadoutTrack,
                       Face::SemiBold);
}

String AeqAudioProcessorEditor::scanStripText() const {
    return String (aeq::copy::scanLine (panelFacts()));
}

String AeqAudioProcessorEditor::layerReadoutText() const {
    return String (aeq::copy::layerLine (panelFacts()));
}

Rectangle<int> AeqAudioProcessorEditor::layerReadout() const {
    const String s = layerReadoutText();
    if (s.isEmpty()) return {};
    const float sy = float (getHeight()) / kDesignH;
    const auto row = heroRow (kStopTop, kStopBottom);
    // the tracked width, not the untracked one: a box narrower than the line it holds is
    // how a right-aligned label ends up hanging off its own left edge
    const int w = roundToInt (trackedInk (s, kMicro * sy, kReadoutTrack, Face::SemiBold)
                              + kReadoutSlack * sy);
    // 10 px inside the plate's own edge, not on it: the line is right-aligned, and a
    // right-aligned line whose last glyph lands on the well's border reads as a line that
    // was cut off (the 1.2.56 shot shows "STILL" touching it).  The legend below uses the
    // same inset, so both rows end on one vertical line.
    return { row.getRight() - roundToInt (kWellInset * float (getWidth()) / kDesignW) - w,
             row.getY(), w, row.getHeight() };
}

String AeqAudioProcessorEditor::autoReadoutText() const {
    const auto f = panelFacts();
    // Before there is a take, there is nothing that runs: the line is the invitation.
    // After one exists it is the answer to "automatic?" in one sentence, and only that:
    // "curve frozen  ·  AUTO: ..." put two clauses on one line whose right edge is the
    // seal pill, and at the window's taller-than-design aspect ratios the pair ran into
    // the tagline by a handful of pixels.  The frozen half still has a home - the
    // footer's verdict says it, in the sentence the user already reads there.
    if (! f.haveData) return String (aeq::copy::stateSub (f));
    // Open: the rule it will follow, and how long is left on it.  This is the sentence the
    // question asked for - "does it scan all the audio, or does it stop by itself?" - and
    // it is drawn before the stop, when knowing it can still change what you do.
    if (! f.frozen) {
        // The seconds come from the dial the panel prints, and "is a dial set" from the same
        // dial - not from the core.  The core's copy of the setting is only refreshed when
        // audio runs through it, so asking the core here made the line claim a dial that had
        // just been turned off (caught by the harness, which changes parameters without
        // playing audio), and it could disagree with the value drawn 40 px away.
        const double dial = double (settleKnob_.getValue());
        const bool dialled = dial >= 1.0;
        const double stopAt = dialled ? jmin (dial, double (aeq::RestoreSettings::kHardCapSeconds))
                                      : double (aeq::RestoreSettings::kHardCapSeconds);
        return String (aeq::copy::stopRuleLine (stopAt, dialled,
                                                proc_.core().passClock().heardSeconds));
    }
    return String (aeq::copy::autoLine (f));
}

// The row that carries the dry-signal sentence, as a box - so the gate can ask whether it
// fits and whether it collides with the line beside it.  It used to be computed inline in
// the paint code and clamped with `jmin (ink, pill width)`, which drew a 100 px Arabic
// sentence into a 60 px box and let it run under the readout to its left; the CI render of
// 1.3.3 (`ui-product.png`) shows the two printed through each other under the pill.
Rectangle<int> AeqAudioProcessorEditor::drySentenceRow() const {
    const auto facts = panelFacts();
    const String t = aeq::ui::u8 (aeq::copy::bypassSentence (facts).c_str());
    if (t.isEmpty()) return {};
    const float sy = float (getHeight()) / kDesignH;
    const auto pill = sealPill();
    const auto ink = aeq::ui::measure (t, kCap * 0.82f * sy);
    // Starts at the hero block's left edge rather than the pill's.  The pill rides right as
    // the state word grows, so anchoring to it dragged this sentence into the header's right
    // end - where it printed through "SCANS UNTIL YOU STOP IT" in the 1.4.0 render.
    const auto hero = heroBlock().toFloat();
    // ... and it starts on the row BELOW the header, not on the pill's bottom edge: the pill
    // can end above `hero.getY()` (it is 30 px inside a 68 px header), so `pill.getBottom()`
    // put this row up beside the wordmark and the tagline.  The 1.4.1 render shows the Arabic
    // sentence printed through "listens to the whole take; you stop it".
    const float y = jmax (pill.getBottom() + 3.0f * sy, hero.getY() + 3.0f * sy);
    // The dry sentence starts at the PLOT's left edge (in panel space), not the hero's: it sits
    // on the same line as the dB labels, so starting at the hero edge put it through "+30" -
    // visible in the 1.5.11 render.  `plotAreaPanel()` is the only place that converts.
    const float x = float (plotAreaPanel().getX()) + 4.0f;
    return { roundToInt (x), roundToInt (y),
             roundToInt (ink + 2.0f), roundToInt (kCap * sy) };
}

// The measured pitch line, to the LEFT of the dry sentence on the same row.  It is the one
// place on the header with room (the scan badge and the pill take the centre, the readout and
// the corner badge the right), and it reads naturally there: it is a fact about the take, like
// the sentence beside it.
// The dB scale's label column, as a box.  CurveView draws "+30 / +24 / ..." at its plot's
// left edge minus 42 px; this is that column, surfaced so the registry can hold readouts clear
// of it.  A rectangle owned by another file is still a rectangle on this panel.
// The curve's plot area in PANEL coordinates - the one conversion between the two spaces.
//
// `CurveView::plotArea()` is in the curve view's LOCAL coordinates (`plot_ = area.reduced(...)`
// inside its paint), and the view is bounded by `well()`. So panel = well.topLeft + plot. Three
// releases in a row (1.5.9, 1.5.10, 1.5.11) used the local numbers as if they were panel numbers,
// which put the readouts at x = -9, x = 4 and x = 35 in a panel where the labels live at 11..47.
// Each was caught by the register stage or by eye in a render. This function exists so there is
// exactly one place that knows the difference.
Rectangle<int> AeqAudioProcessorEditor::plotAreaPanel() const {
    const auto local = curve_.plotArea();
    const auto origin = well().getTopLeft();
    return { origin.x + roundToInt (local.getX()), origin.y + roundToInt (local.getY()),
             roundToInt (local.getWidth()), roundToInt (local.getHeight()) };
}

Rectangle<int> AeqAudioProcessorEditor::curveAxisGutter() const {
    const auto hero = heroBlock();
    const float sy = float (getHeight()) / kDesignH;
    const float sx = float (getWidth()) / kDesignW;
    // ASKED, NOT RECOMPUTED.  This function has now been wrong twice, and both times the
    // mistake was the same: rebuilding another file's geometry from a constant.
    //
    //   attempt 1  `hero.getX() + kWellInset - 42`  -> x = -9, outside the window.  The register
    //              stage said so, which is what it is for.
    //   attempt 2  (this)  the plot's own box, from `curve_.plotArea()`.
    //
    // The 42 came from reading the label offset inside CurveView.  The actual plot is
    // `r.reduced (34, 14)` - 34 px, not 42 - so the column I was protecting did not exist where
    // I drew it.  `plotArea()` is public precisely so nobody has to do that arithmetic in a
    // second place, and this is the second place.
    //
    // The labels sit in the 34 px strip immediately LEFT of the plot, drawn right-aligned.  The
    // gutter is that strip, in panel coordinates, clipped to the panel's visible area.
    // The labels are drawn at `plot_.getX() - 42` in the view's LOCAL space, right-aligned in a
    // 36 px box - so the column they occupy runs from 42 px left of the plot to 6 px left of it.
    // In panel space that is `origin + plot.getX() - 42`.
    const auto plot = curve_.plotArea();
    // x clamped into the row: the labels are drawn slightly LEFT of the hero's edge (the plot's
    // own inset minus the 42 px column lands at 18 px in a row that starts at 19), and they are
    // clipped by the window there.  A box outside its row is a box the register stage cannot
    // reason about, so it registers the part that is inside the row - which is the part a
    // neighbour could ever touch.
    const int rawX = well().getX() + roundToInt (plot.getX()) - roundToInt (42.0f * sx);
    const int x = jmax (hero.getX(), rawX);
    Rectangle<int> strip (x, roundToInt (hero.getY()),
                          roundToInt (42.0f * sx) - (x - rawX), roundToInt (plot.getHeight()));

    // CLIPPED TO THE PLOT'S HEIGHT, then to the panel.  The labels are drawn with
    // `plot_.getY()..plot_.getBottom()`, not with the hero's height, and the register stage
    // reported the difference the moment the box existed: 303 px tall in a row where the plot
    // is shorter, and touching the listen banner that sits BELOW the plot inside the hero.
    //
    // The banner is an overlay drawn in its own band under the curve, so an overlap there is
    // two things in two different places as far as the user is concerned - but the register
    // stage is right that they are the same pixels, and a box that claims 303 px when its
    // glyphs occupy 259 is a box that will collide with the next thing placed under the plot.
    // Its true extent is the text's, so that is what it registers.
    const int plotTop = well().getY() + roundToInt (plot.getY());
    // Stop at the PLOT's bottom, not the view's.  The listen banner is drawn in the band
    // between the stop row and the ribbon, which is BELOW the plot - so a label box that runs
    // to the hero's bottom claims pixels the banner will paint over.  The labels themselves are
    // drawn `plot_.getY()..plot_.getBottom()`, so this is also where they actually stop.
    strip = strip.withY (plotTop).withHeight (roundToInt (plot.getHeight()));
    strip = strip.getIntersection (getLocalBounds());
    juce::ignoreUnused (sy);
    return strip;
}

Rectangle<int> AeqAudioProcessorEditor::f0Readout() const {
    const String t = aeq::ui::u8 (aeq::copy::f0Line (panelFacts()).c_str());
    if (t.isEmpty()) return {};
    const float sy = float (getHeight()) / kDesignH;
    const float sx = float (getWidth()) / kDesignW;
    const auto hero = heroBlock();
    const auto row = drySentenceRow();
    const float w = aeq::ui::measure (t, kCap * 0.82f * sy) + 2.0f;
    // BELOW the dry sentence, not on it.  The first version put this at the sentence's own y,
    // which is a collision the moment both exist - caught by the register stage in the same
    // commit, which is the behaviour that gate exists for.  One line down, and if that would
    // run past the hero the row is dropped rather than drawn over the graph: a pitch readout
    // is a fact, not something worth covering a curve for.
    // CLEAR OF THE dB SCALE.  CurveView draws its "+30 / +24 / ..." labels in a 42 px gutter
    // to the LEFT of its plot, inside the hero block - a rectangle that lives in another file
    // and was therefore invisible to the box registry.  The 1.5.8 render shows the pitch line
    // printed through "+30": the registry passed because the axis labels are not its boxes.
    //
    // The gutter is a constant of the curve view, so it is restated here with the reason, and
    // the readout starts to the right of it.  Both lines do: the dry sentence above it had the
    // same problem and only escaped because its ink happened to stop short.
    // Starts at the PLOT's left edge, which is where the dB labels stop.  Asked from the curve
    // view rather than recomputed - see curveAxisGutter().
    const int x = plotAreaPanel().getX() + 4;
    const int y = row.getBottom() + roundToInt (2.0f * sy);
    if (y + row.getHeight() > hero.getBottom()) return {};
    return { x, y, roundToInt (w), row.getHeight() };
}

Rectangle<int> AeqAudioProcessorEditor::autoReadout() const {
    const float sy = float (getHeight()) / kDesignH;
    const auto f = panelFacts();
    const String s = autoReadoutText();
    // trackedInk, for the reason spelled out in scanBadge(): `measure()` is the untracked
    // advance, and every one of these lines is drawn tracked.  The hand-written
    // `+ kReadoutTrack * (len-1)` term below is the same mistake with a different sign -
    // it double-counts the tracking when it is added to a width that already has it.
    const float w = trackedInk (s, kMicro * sy, kReadoutTrack, Face::Regular) + kReadoutSlack * sy;
    const auto pill = sealPill();
    // The row is shared with the dry-signal sentence, which starts at the pill's LEFT edge
    // and is as wide as its own Arabic.  So the readout is placed from the sentence's right
    // edge, not from the pill's: two lines on one row, measured against each other instead
    // of drawn on top of each other.
    const auto dry = drySentenceRow();
    float right = float (pill.getRight());
    if (! dry.isEmpty())
        right = jmax (float (pill.getRight()), float (dry.getRight()) + 14.0f * sy);
    return { roundToInt (right - w),
             pill.getBottom() + roundToInt (4.0f * sy), roundToInt (w),
             roundToInt (kMicro * sy * 1.35f) };
}

// The clamp is the stop button.  It sits on the seal, and the hit area is the part
// plus a thumb's worth of slack, so it is a 40 px target and not a hairline.
// Where the clamp's *centre* sits on the ribbon, in window px - one function, because the
// drawer and the hit box used to compute it separately and a control you cannot press where
// you see it is the worst kind of bug.  It is also where the ceiling lives: the clamp may not
// reach the layer readout, so the row's right-hand sentence is never covered by the control.
int AeqAudioProcessorEditor::clampCentreX() const {
    const auto r = ribbon();
    const float sx = float (getWidth()) / kDesignW;
    // The *box* is what must clear the readout, not the centre: `clampHit` is two clamp
    // widths wide and ten pixels of grab height beyond the ribbon, so a centre placed at
    // `readout.getX() - 12` still had half a box in the sentence.  The first version of this
    // did exactly that and the harness's 25-position walk found 8 collisions.
    const auto readout = layerReadout();
    const int halfBox = roundToInt (26.0f * sx);
    const int limit = readout.isEmpty() ? r.getRight() - roundToInt (10.0f)
                                        : readout.getX() - roundToInt (12.0f * sx) - halfBox;
    const int want = roundToInt (float (r.getWidth()) * float (sealedAt_));
    return r.getX() + jlimit (10, jmax (10, limit - r.getX()), want);
}

Rectangle<int> AeqAudioProcessorEditor::clampHit() const {
    const auto r = ribbon();
    const float sx = float (getWidth()) / kDesignW;
    const int x = clampCentreX();
    const int w = roundToInt (26.0f * sx);
    return { x - w, r.getY() - roundToInt (10.0f), w * 2, r.getHeight() + roundToInt (20.0f) };
}

// "Seal anyway" sits over the clamp, in the strip the plot leaves above the ribbon - the
// one row that belongs to the stop decision.  It is drawn and hit-tested by the same
// function, and it is empty (zero width) whenever nothing is being refused, so it cannot be
// pressed by accident in the ordinary case.
Rectangle<int> AeqAudioProcessorEditor::sealAnywayHit() const {
    if (! refusalShown_) return {};
    const auto r = ribbon();
    const float sx = float (getWidth()) / kDesignW;
    const float sy = float (getHeight()) / kDesignH;
    const int w = roundToInt (aeq::ui::measure ("SEAL ANYWAY", kMicro * jmin (sx, sy))
                              + 24.0f * sx);
    const int h = roundToInt (22.0f * sy);
    // right-aligned inside the plot's width, and never over the clamp's own box: the two
    // are both answers to "stop this pass" and a thumb must be able to tell them apart.
    const int x = jmax (clampHit().getRight() + roundToInt (8.0f * sx), r.getRight() - w);
    return { x, r.getY() - h - roundToInt (6.0f * sy), w, h };
}

// See the header: the two numbers the refusal rule reads, set by the screenshot harness.
bool AeqAudioProcessorEditor::requestRefusalForTest (double coverage, long dropped) {
    forcedCoverage_ = coverage;
    forcedDropped_ = dropped;
    refusalShown_ = aeq::copy::sealRefused (panelFacts());
    sealedAnyway_ = false;
    repaint();
    return refusalShown_;
}

void AeqAudioProcessorEditor::clearRefusalForTest() {
    forcedCoverage_ = -1.0;
    forcedDropped_ = 0;
    refusalShown_ = false;
    sealedAnyway_ = false;
    repaint();
}

int AeqAudioProcessorEditor::chipAt (Point<int> p) const {
    const auto rects = chipRects();
    for (int i = 0; i < int (rects.size()); ++i)
        if (rects[size_t (i)].contains (p)) return i;
    return -1;
}

Rectangle<int> AeqAudioProcessorEditor::controlBounds (Control c) const {
    switch (c) {
        case Control::Clamp:       return clampHit();
        case Control::Bypass:      return bypassHit();
        case Control::Reset:       return resetHit();
        case Control::Reference:   return referenceHit();
        case Control::SealAnyway:  return sealAnywayHit();
        case Control::ModeRestore: return modeSeg (0);
        case Control::ModeMatch:   return modeSeg (1);
        case Control::Chip: {
            const auto rects = chipRects();
            if (rects.empty()) return {};
            Rectangle<int> all = rects[0];
            for (const auto& r : rects) all = all.getUnion (r);
            return all;
        }
        case Control::ListenDelta: return listenKey (0);
        case Control::ListenBand:  return listenKey (1);
        case Control::ListenOff:   return listenKey (2);
        case Control::StrengthKnob: return amountKnob_.getBounds();
        case Control::AutoStopKnob: return settleKnob_.getBounds();
        case Control::StabilizerKnob: return stableKnob_.getBounds();
        case Control::None:         break;
    }
    return {};
}

AeqAudioProcessorEditor::Control AeqAudioProcessorEditor::controlAt (Point<int> p) const {
    // before the clamp on purpose: when a refusal is on screen the two boxes are adjacent,
    // and the override must win its own pixels or it can never be pressed
    if (sealAnywayHit().contains (p))    return Control::SealAnyway;
    if (clampHit().contains (p))         return Control::Clamp;
    if (bypassHit().contains (p))        return Control::Bypass;
    if (resetHit().contains (p))         return Control::Reset;
    if (referenceHit().contains (p))     return Control::Reference;
    if (modeSeg (0).contains (p))        return Control::ModeRestore;
    if (modeSeg (1).contains (p))        return Control::ModeMatch;
    if (amountKnob_.getBounds().contains (p))  return Control::StrengthKnob;
    if (settleKnob_.getBounds().contains (p))  return Control::AutoStopKnob;
    if (stableKnob_.getBounds().contains (p))  return Control::StabilizerKnob;
    for (int k = 0; k < 3; ++k)
        if (listenKey (k).contains (p))
            return k == 0 ? Control::ListenDelta
                 : (k == 1 ? Control::ListenBand : Control::ListenOff);
    if (chipAt (p) >= 0)                 return Control::Chip;
    return Control::None;
}

bool AeqAudioProcessorEditor::chipDraggable (size_t index) const {
    return index < chips_.size() && chips_[index].src >= 0;
}

// ------------------------------------------------------------------- listen mode
//
// Where the keys are.  Laid out from the caption row's right edge, in the order the eye
// reads them: DELTA, BAND, OFF.  One function so the paint code, the hit test and the gate
// cannot disagree about where a control is.
Rectangle<int> AeqAudioProcessorEditor::listenKey (int i) const {
    if (i < 0 || i > 2) return {};
    const float sx = float (getWidth()) / kDesignW;
    const float sy = float (getHeight()) / kDesignH;
    const float sc = jmin (sx, sy);
    const auto caption = heroRow (kCaptionTop, kCaptionBottom).toFloat();
    // The width is the WIDER of the designed key and the word it has to hold, plus padding.
    // It used to be a fixed 54 px box: DELTA and BAND fit, OFF left 30 px of slack, and a
    // 30% longer word would have run out of its own box - which the margin probe found after
    // the panel had already shipped (1.4.4).  A key that cannot hold its label is a control
    // whose text is decoration.  The tracked ink is used, not the plain measure, because the
    // word is drawn tracked and tracking is most of the difference.
    const float pad = 14.0f * sc;
    float w = 0.0f;
    for (int k = 0; k < 3; ++k)
        w = jmax (w, jmax (kListenKeyW * sc,
                 trackedInk (listenKeyWord (k), kMicro * sc * 0.92f, 0.6f, Face::SemiBold) + pad));
    const float h = kListenKeyH * sc;
    const float gap = kListenGap * sx;
    // Anchored to the LEGEND, not to the row's right edge.  The legend ends at the same
    // right edge and used to be drawn under these keys - the 1.4.0 CI render shows
    // "problem / refe / OFF / BAND / DELTA", i.e. the legend's last two entries covered by
    // the last two keys.  One anchor for both, computed by the function that owns the key.
    const float right = legendInk().getX() - 14.0f * sx;
    const float x = right - w - float (i) * (w + gap);
    const float y = caption.getCentreY() - h * 0.5f;
    return { roundToInt (x), roundToInt (y), roundToInt (w), roundToInt (h) };
}

String AeqAudioProcessorEditor::listenKeyWord (int i) const {
    switch (i) { case 0: return "DELTA"; case 1: return "BAND"; case 2: return "OFF"; }
    return {};
}

bool AeqAudioProcessorEditor::listenKeyLit (int i) const {
    const auto m = proc_.core().listenMode();
    switch (i) {
        case 0: return m == aeq::RestoreCore::Listen::Delta;
        case 1: return m == aeq::RestoreCore::Listen::Band;
        case 2: return m == aeq::RestoreCore::Listen::Off;
    }
    return false;
}

// The banner's box: one line, the width of the caption row, ABOVE it and inside the well.
// Above, not over the graph: a permanent warning that covers the curve is a warning the user
// learns to look past, and a band of its own cannot be mistaken for part of the plot.
// Every box the panel owns, in one list.  This is the answer to four releases of overlaps:
// nothing here is new drawing, it is the same rectangles the functions above already return,
// gathered in one place so they can be compared with each other instead of only with their
// containers.  A box added to the panel without a line here is a box no gate can see, so the
// list is checked against the drawn stages by `aeq_shot register` (see G148).
aeq::ui::BoxRegistry AeqAudioProcessorEditor::boxRegistry() const {
    aeq::ui::BoxRegistry reg;
    using L = aeq::ui::BoxLayer;
    using R = aeq::ui::BoxRow;
    const auto b = blocks();
    const auto facts = panelFacts();

    // containers: the rows themselves
    reg.add ("header", b.header, L::container, R::header);
    reg.add ("hero", b.hero, L::container, R::hero);
    reg.add ("chips", b.chips, L::container, R::chips);
    reg.add ("footer", b.footer, L::container, R::footer);

    // header: the words are all on one row here
    reg.add ("scanBadge", scanBadge(), L::ink, R::header, aeq::ui::BoxSizing::autoMeasured);
    reg.add ("sealPill", sealPill(), L::ink, R::header, aeq::ui::BoxSizing::autoMeasured);
    reg.add ("autoReadout", autoReadout(), L::ink, R::header, aeq::ui::BoxSizing::autoMeasured,
             aeq::ui::BoxAlign::right);

    // the caption row: keys, legend, the row's own readout
    reg.add ("legend", legendInk().toNearestInt(), L::ink, R::caption, aeq::ui::BoxSizing::autoMeasured,
             aeq::ui::BoxAlign::right);
    reg.add ("layerReadout", layerReadout(), L::ink, R::caption, aeq::ui::BoxSizing::autoMeasured,
             aeq::ui::BoxAlign::right);
    for (int k = 0; k < 3; ++k)
        reg.add ("listenKey" + std::to_string (k), listenKey (k), L::ink, R::caption,
                 aeq::ui::BoxSizing::autoMeasured, aeq::ui::BoxAlign::right);

    // hero: the banner, the sentence, and the two reference lines
    reg.add ("listenBanner", listenBanner(), L::ink, R::hero);
    reg.add ("drySentence", drySentenceRow(), L::ink, R::hero, aeq::ui::BoxSizing::autoMeasured);
    reg.add ("f0Readout", f0Readout(), L::ink, R::hero, aeq::ui::BoxSizing::autoMeasured);

    // The curve view's dB-label gutter.  It is drawn in ANOTHER FILE (ui/CurveView.h) inside
    // the hero block, so it was invisible to this registry - and the 1.5.8 render shows the
    // pitch line printed through "+30".  Registering it as a box is what makes the next
    // readout placed in the hero collide-check against it instead of relying on a constant
    // restated in two places.  The numbers are CurveView's own: a 42 px column immediately
    // left of its plot, full height.
    reg.add ("curveAxisLabels", curveAxisGutter(), L::ink, R::hero);

    // the ribbon and its clamp
    reg.add ("ribbon", ribbon(), L::container, R::ribbon);
    reg.add ("clamp", clampHit(), L::hit, R::ribbon);

    // overlay: painted after everything, so it may sit over any row
    reg.add ("listenBadge", listenBadge(), L::ink, R::overlay, aeq::ui::BoxSizing::autoMeasured,
             aeq::ui::BoxAlign::right);

    // NOTE: there is deliberately no "reserve for longer text" here any more.  A reserve is a
    // number the layout would have to honour, and six attempts to pick one (60 px, then 30%,
    // then a fraction of the row) each produced a failure on the panel that exists rather than
    // on the requirement.  The gate now asserts what is unambiguous - every box inside its row
    // and inside the window - and PRINTS the slack per row so the decision can be made by a
    // person with the number in front of them.

    // the rows themselves, so a gate can ask whether a box still fits the row that owns it
    // when its text gets longer - the question a per-box check cannot answer.
    reg.setRowBounds (R::header, b.header);
    reg.setRowBounds (R::hero,   b.hero);
    // The caption row is the TEXT band UNION the plates drawn on it: a listen key is 22 px
    // tall and the text band is 17, so the keys hang 1 px over the band on each side by
    // design.  Registering only the band made a legitimate affordance look like a defect -
    // the register gate caught it, which is the gate doing its job on the ROW's definition
    // rather than on the panel.
    reg.setRowBounds (R::caption, heroRow (kCaptionTop, kCaptionBottom)
                                    .getUnion (listenKey (0)).getUnion (listenKey (2)));
    reg.setRowBounds (R::ribbon, ribbon());
    reg.setRowBounds (R::chips,  b.chips);
    reg.setRowBounds (R::footer, b.footer);
    return reg;
}

// The always-on indicator: a corner badge that is drawn LAST, over every other stage, so a
// narrow window that clips the hero cannot hide it.  The user's rule is "colour AND word,
// visible even when the window is small" - a banner inside the hero is neither, because the
// hero is the first thing a small window loses.
Rectangle<int> AeqAudioProcessorEditor::listenBadge() const {
    if (listenBannerText().isEmpty()) return {};
    const float sy = float (getHeight()) / kDesignH;
    const float sx = float (getWidth()) / kDesignW;
    const float sc = jmin (sx, sy);
    // Deliberately NOT scaled down with the window: a badge that shrinks to nothing is a
    // badge that fails exactly when it is needed.  It is pinned to the top-right corner at
    // its own minimum size, and it is the last thing painted.
    const float h = jmax (20.0f, 20.0f * sc);
    const String word = listenBadgeWord();
    const float w = aeq::ui::measure (word, 10.5f) + 26.0f;   // room for the lamp
    return { getWidth() - roundToInt (w) - roundToInt (8.0f * sx),
             roundToInt (8.0f * sy), roundToInt (w), roundToInt (h) };
}

// The word on the badge.  Short because it shares the corner with the panel's own chrome,
// and explicit because "why does it sound like that" must be answerable in one glance.
String AeqAudioProcessorEditor::listenBadgeWord() const {
    const auto m = proc_.core().listenMode();
    if (m == aeq::RestoreCore::Listen::Off) return {};
    if (m == aeq::RestoreCore::Listen::Delta) return "DELTA";
    const int b = proc_.core().listenBand() + 1;
    return b > 0 ? "BAND " + String (b).paddedLeft ('0', 2) : String ("BAND");
}

Rectangle<int> AeqAudioProcessorEditor::listenBanner() const {
    if (proc_.core().listenMode() == aeq::RestoreCore::Listen::Off) return {};
    const float sx = float (getWidth()) / kDesignW;
    const float sy = float (getHeight()) / kDesignH;
    const float sc = jmin (sx, sy);
    // A band of its own between the stop label and the ribbon, inside the hero block.
    // The first version put it above the caption row - which is inside the header, where it
    // was drawn over "SCANS UNTIL YOU STOP IT" and the dry sentence.  Found in the 1.4.0 CI
    // render, not by a gate: the banner had a box, the box had a size, and the size was on
    // top of another row.  "Fits its box" is not "is in the right place".
    const auto hero = heroBlock().toFloat();
    const float h = 22.0f * sc;
    const float y = hero.getCentreY() + 2.0f * sy;   // between the stop row and the ribbon

    // STARTS AT THE PLOT'S LEFT EDGE, not at the hero's inset.  It used to start 2*kWellInset
    // from the hero, which is x = 42 - and the dB scale's column runs to 54, so the banner's
    // plate and border painted over "+30 / +24 / ..." whenever listen mode was on.  The
    // register stage found it as a 14x23 px intersection the moment the axis column became a
    // box; before that, nothing knew the column existed and the banner covered it silently.
    //
    // A sentence about what you are hearing should not be printed on top of the scale that says
    // how loud it is.  The banner now spans the plot and stops where the labels stop.
    const int left = plotAreaPanel().getX();
    const int right = roundToInt (hero.getRight() - 2.0f * kWellInset * sx);
    return { left, roundToInt (y), jmax (40, right - left), roundToInt (h) };
}

String AeqAudioProcessorEditor::listenBannerText() const {
    const auto m = proc_.core().listenMode();
    if (m == aeq::RestoreCore::Listen::Off) return {};
    if (m == aeq::RestoreCore::Listen::Delta)
        return "LISTENING TO THE CORRECTION - NOT THE TAKE";
    const int b = proc_.core().listenBand() + 1;
    return b > 0 ? "LISTENING TO BAND " + String (b).paddedLeft ('0', 2)
                       + " ONLY - NOT THE TAKE"
                 : String ("LISTENING TO ONE BAND - NOT THE TAKE");
}

String AeqAudioProcessorEditor::listenWhatYouHear() const {
    switch (proc_.core().listenMode()) {
        case aeq::RestoreCore::Listen::Delta:
            return "the correction on its own: what the curve adds, with the voice removed";
        case aeq::RestoreCore::Listen::Band:
            return proc_.core().listenBand() < 0
                     ? String ("no band selected - the panel is still processing")
                     : "one band's move, heard against the voice it corrects";
        case aeq::RestoreCore::Listen::Off:
            break;
    }
    return "the processed take";
}

String AeqAudioProcessorEditor::tooltipAt (Point<int> p) const {
    if (sealAnywayHit().contains (p))
        return String ("Seal this pass on what was heard. The panel will say so on the seal.");
    if (clampHit().contains (p))
        return proc_.isFrozen() ? String ("Open the take again - every sample stays")
                                : (aeq::copy::sealRefused (panelFacts())
                                       ? String (aeq::copy::sealRefusalLine (panelFacts()))
                                       : String ("Stop the pass here and seal this decision"));
    if (bypassHit().contains (p))
        return String ("Bypass: the same take, untouched");
    if (resetHit().contains (p))
        return String ("Forget this take and listen again");
    if (referenceHit().contains (p)) {
        const auto name = proc_.referenceLabel();
        if (refNote_.isNotEmpty()) return refNote_ + " (right click to hand it back)";
        return name.isNotEmpty()
                 ? "Reference: " + name + " - Match aims here. Click to change, right click to clear"
                 : String ("Load a reference profile (.aeqprof) for Match to aim at");
    }
    for (int i = 0; i < 2; ++i)
        if (modeSeg (i).contains (p))
            return i == 0 ? String ("Restore: fix what is wrong, keep the singer")
                          : String ("Match: pull the take onto the reference curve");
    const int chip = chipAt (p);
    if (chip >= 0 && chip < int (chips_.size())) {
        const auto& c = chips_[size_t (chip)];
        if (c.tracked >= 0)
            return String ("Dynamic layer on harmonic ") + String (proc_.core().trackedSpec (c.tracked).harmonic)
                 + " - it follows the note, so there is no frequency to drag";
        if (c.src >= 0)
            return String ("Drag up or down to trim this band; right click hands it back; "
                           "double click returns the solver's answer");
    }
    if (stableKnob_.getBounds().contains (p))
        return String ("Stabilizer: ten bands that hold every part of the voice at the level this take gave it");
    for (int k = 0; k < 3; ++k)
        if (listenKey (k).contains (p)) {
            if (k == 2) return String ("Hear the processed take again");
            if (k == 0) return String ("Hear the correction on its own - what the curve adds, "
                                       "with the voice removed. Not saved, not a render mode.");
            return String ("Hear one band's move, chosen from the cards. Not saved, "
                           "not a render mode.");
        }
    if (ribbon().contains (p)) return String ("The take: it fills while the plugin listens");
    if (well().contains (p))   return String ("Measured (blue) against the decision (pink)");
    return {};
}

bool AeqAudioProcessorEditor::keyPressed (const KeyPress& key) {
    if (key == KeyPress::spaceKey) {
        if (proc_.isFrozen()) { proc_.reopenPass(); stoppedByUser_ = false; }
        else                  { proc_.stopLearning(); stoppedByUser_ = true; }
        lastVersion_ = -1;
        tooltip_ = proc_.isFrozen() ? "Sealed" : "Listening";
        repaint();
        return true;
    }
    // ---- keyboard access to the band trims ------------------------------------
    //
    // The trims were mouse-only: `setBandTrim` is the only way a value changes, and the
    // only thing that called it was `mouseDrag`.  A screen-reader user could hear the
    // bands described and could not move one.  The rules live in ui/Access.h (plain C++,
    // asserted by test_bounds); this is the wiring, and it uses the same `setBandTrim`
    // call and the same +/-12 dB clamp the drag does, so the two paths cannot drift.
    {
        aeq::a11y::KeyEvent ke;
        ke.shift = key.getModifiers().isShiftDown();
        ke.ctrl  = key.getModifiers().isCtrlDown();
        const int code = key.getKeyCode();
        if      (key == KeyPress::leftKey)  ke.code = aeq::a11y::kKeyLeft;
        else if (key == KeyPress::rightKey) ke.code = aeq::a11y::kKeyRight;
        else if (key == KeyPress::upKey)    ke.code = aeq::a11y::kKeyUp;
        else if (key == KeyPress::downKey)  ke.code = aeq::a11y::kKeyDown;
        else if (key == KeyPress::deleteKey || key == KeyPress::backspaceKey) ke.code = aeq::a11y::kKeyDelete;
        else                                 ke.code = code == '0' ? aeq::a11y::kKeyZero : 0;

        const auto cmd = aeq::a11y::commandFor (ke);
        const int bandCount = int (trims_.size());
        if (cmd == aeq::a11y::Command::NextBand || cmd == aeq::a11y::Command::PreviousBand) {
            if (bandCount > 0) {
                bandSel_ = aeq::a11y::nextIndex (bandSel_, bandCount, cmd == aeq::a11y::Command::NextBand);
                tooltip_ = aeq::ui::u8 (aeq::a11y::announce (cmd, bandSel_, 0.0, bandCount).c_str());
                repaint();
            }
            return true;                       // consumed even with no bands: a key that
        }                                      // falls through to the host is a bug report
        if (bandSel_ >= 0 && bandSel_ < bandCount
            && (cmd == aeq::a11y::Command::TrimUp || cmd == aeq::a11y::Command::TrimDown
                || cmd == aeq::a11y::Command::TrimUpCoarse || cmd == aeq::a11y::Command::TrimDownCoarse
                || cmd == aeq::a11y::Command::TrimZero)) {
            const double now = trims_[size_t (bandSel_)];
            const double want = aeq::a11y::applyToTrim (now, cmd, ke.shift);
            proc_.core().setBandTrim (bandSel_, want);
            trims_[size_t (bandSel_)] = want;   // the readout is redrawn from this
            tooltip_ = aeq::ui::u8 (aeq::a11y::announce (cmd, bandSel_, want, bandCount).c_str());
            repaint();
            return true;
        }
    }

    if (key == KeyPress::escapeKey) {
        proc_.reopenPass();
        stoppedByUser_ = false;
        lastVersion_ = -1;
        tooltip_ = "Listening";       // a key that changes the state must say so, or it looks
                                     // like it did nothing - which is what the panel was
                                     // reported for: "keys that give nothing back"
        repaint();
        return true;
    }
    return false;
}

void AeqAudioProcessorEditor::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) {
    // The knob under the pointer takes the wheel; everywhere else the wheel does nothing
    // rather than something surprising.
    for (auto* s : { &stableKnob_, &amountKnob_, &settleKnob_ })
        if (s->getBounds().contains (e.getPosition())) {
            s->mouseWheelMove (e.getEventRelativeTo (s), w);
            return;
        }
}

// --------------------------------------------------------------------------- paint
void AeqAudioProcessorEditor::paint (Graphics& g) {
    const auto b = blocks();
    const float sy = float (getHeight()) / kDesignH;
    const float sx = float (getWidth()) / kDesignW;
    const auto bounds = getLocalBounds().toFloat();

    // the ground: warm-violet ink, top-lit, with two enormous blooms and nothing else.
    // Depth comes from light here, never from a texture - the fabric plate was the
    // thing that made this panel look older than it is.
    {
        ColourGradient ink (Palette::inkTop(), 0.0f, 0.0f, Palette::bg(), 0.0f, bounds.getBottom(), false);
        ink.addColour (0.62, Palette::bg().interpolatedWith (Palette::inkTop(), 0.18f));
        g.setGradientFill (ink);
        g.fillRoundedRectangle (bounds, kPanelR * jmin (sx, sy));
    }
    {
        // two blooms, both off the panel so only their light lands on it
        const auto accent = Palette::accent();
        const auto second = Palette::takeInk();
        auto bloom = [&g, &bounds, sx, sy] (Colour c, float alpha, Point<float> centre, float radius) {
            ColourGradient gr (c.withAlpha (alpha), centre.x, centre.y,
                               c.withAlpha (0.0f), centre.x + radius, centre.y, true);
            g.setGradientFill (gr);
            g.fillEllipse (bounds.expanded (2.0f));
            juce::ignoreUnused (sx, sy);
        };
        bloom (accent, 0.10f, { bounds.getWidth() * 0.10f, -bounds.getHeight() * 0.26f },
               bounds.getWidth() * 0.72f);
        bloom (second, 0.09f, { bounds.getWidth() * 0.96f, bounds.getHeight() * 1.18f },
               bounds.getWidth() * 0.66f);
    }
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (bounds.reduced (0.5f), kPanelR * jmin (sx, sy), 1.0f);

    drawHeader (g, b.header);
    drawWell (g, b.hero);
    drawTake (g, b.hero);
    drawChips (g, b.chips);
    drawFooter (g, b.footer);

    drawTooltip (g);

    // LAST, on purpose.  Every stage above can be clipped by a small window; this cannot,
    // because it is painted after all of them and it is pinned to the window's corner.  A
    // monitoring aid that is only visible when the window is big enough is a monitoring aid
    // that goes quiet in the one situation where the user has lost track of what they hear.
    drawListenBadge (g);
    juce::ignoreUnused (sy);
}

void AeqAudioProcessorEditor::drawListenBadge (Graphics& g) {
    const auto r = listenBadge();
    if (r.isEmpty()) return;
    const float sc = jmin (float (getWidth()) / kDesignW, float (getHeight()) / kDesignH);
    const auto box = r.toFloat();

    // Colour AND word: a saturated plate so it reads as a state, not a label, and the word
    // itself so it reads without colour (colour-blind users, a screenshot, a photograph of a
    // screen).  Both are drawn from the same predicate the gate reads.
    g.setColour (Palette::warn().withAlpha (0.92f));
    g.fillRoundedRectangle (box, 3.0f * jmax (0.7f, sc));
    g.setColour (Palette::text().withAlpha (0.9f));
    g.drawRoundedRectangle (box.reduced (0.5f), 3.0f * jmax (0.7f, sc), 1.0f);
    // the lamp: a filled dot on the left of the word, so it is a status light and not a tab
    const float d = 6.0f;
    g.setColour (Palette::text());
    g.fillEllipse (box.getX() + 7.0f, box.getCentreY() - d * 0.5f, d, d);
    const Rectangle<float> words (box.getX() + 17.0f, box.getY(),
                                  box.getWidth() - 20.0f, box.getHeight());
    aeq::ui::draw (g, listenBadgeWord(), words, Justification::centredLeft, 10.5f,
                   Palette::text(), Face::SemiBold);
}

void AeqAudioProcessorEditor::drawTooltip (Graphics& g) {
    if (tooltip_.isEmpty() || ! isMouseOver (true)) return;
    const float sy = float (getHeight()) / kDesignH;
    const auto m = getMouseXYRelative().toFloat();
    const float w = aeq::ui::measure (tooltip_, kMicro * sy) + 24.0f * sy;
    const float h = kMicro * sy * 2.0f;
    auto box = Rectangle<float> (m.x + 14.0f, m.y + 18.0f, w, h);
    if (box.getRight() > getWidth() - 6.0f) box.setX (getWidth() - 6.0f - w);
    if (box.getBottom() > getHeight() - 6.0f) box.setY (m.y - h - 10.0f);
    g.setColour (Colours::black.withAlpha (0.90f));
    g.fillRoundedRectangle (box, 6.0f * sy);
    g.setColour (Palette::hairline().withAlpha (0.35f));
    g.drawRoundedRectangle (box, 6.0f * sy, 1.0f);
    aeq::ui::draw (g, tooltip_, box.reduced (12.0f * sy, 0.0f), Justification::centredLeft,
                   kMicro * sy, Palette::text());
}

void AeqAudioProcessorEditor::pickReference() {
    // Two starting points: the project folder if the host gave one, else the last folder a
    // profile came from.  A file dialog that opens at "/" is a dialog that makes the user
    // find their own project again.
    juce::File start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    refChooser_ = std::make_unique<juce::FileChooser> ("Reference profile", start, "*.aeqprof");
    refChooser_->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) {
        const auto f = fc.getResult();
        if (f == juce::File{}) return;                 // cancelled is not a failure
        const bool ok = proc_.loadReferenceProfile (f);
        if (ok) {
            // A reference is a Match instruction: aim at this.  Leaving the panel in
            // Restore while a record is loaded would look like the file did nothing.
            if (auto* param = proc_.apvts().getParameter ("mode"))
                param->setValueNotifyingHost (1.0f);
            refNote_ = "Reference loaded: " + f.getFileNameWithoutExtension();
        } else {
            refNote_ = f.getFileName() + " is not an .aeqprof file";
        }
        lastVersion_ = -1;
        repaint();
    });
}

void AeqAudioProcessorEditor::drawHeader (Graphics& g, Rectangle<int> hd) {
    const float sy = float (getHeight()) / kDesignH;
    const auto h = hd.toFloat();

    // Two rows a side, placed from the header's own top edge rather than from its centre:
    // the type grew a step (1.2.26) and lines hung off the centre started overlapping the
    // moment one of them got taller - the tagline moved up into the wordmark.
    //
    // The mark is his: the calligraphic wordmark from mostafageddo.com, embedded as the
    // picture his site serves and drawn tinted (Source/ui/Logo.h).  The name is the words
    // beside it, so a browser, a DAW list and the installer all read "Geddo AEQ" - the
    // picture cannot be searched for, and a plugin that only shows a mark is a plugin
    // nobody can find.
    const float hsel = h.getHeight() / 52.0f;    // the header row is 52 design px tall
    const float markH = 46.0f * hsel;
    const float markW = markH * aeq::ui::Logo::aspect();
    const auto markBox = juce::Rectangle<float> (h.getX(), h.getY() + 3.0f * hsel, markW, markH);
    aeq::ui::Logo::draw (g, markBox, Palette::text());

    const float ws = kBody * sy;
    const float wordX = markBox.getRight() + 12.0f * hsel;
    const auto markRow = h.withTop (h.getY() + 4.0f * sy).withHeight (ws * 1.15f);
    constexpr float kTrack = 3.4f;      // px of extra space between glyphs, at design size
    // measured untracked, then placed after the advance the draw call actually makes -
    // the ink width and the advance are not the same number, and using one for the other
    // ran the words together (see Wordmark.h)
    const float w1 = aeq::ui::measure ("GEDDO", ws, Face::SemiBold);
    g.setFont (aeq::ui::font (ws, Face::SemiBold).withExtraKerningFactor (kTrack / ws));
    g.setColour (Palette::accentHi());
    g.drawText ("GEDDO", markRow.translated (wordX, 0.0f), Justification::centredLeft, false);
    g.setFont (aeq::ui::font (ws, Face::Regular).withExtraKerningFactor (kTrack / ws));
    g.setColour (Palette::text().withAlpha (0.72f));
    // 22 px of gap, not 10: the advance `drawText` makes for the first word carries the
    // right sidebearing of its last glyph, so a gap that reads as a space on the glass has
    // to be about twice the space the arithmetic asks for.  Measured, not assumed - 8 px of
    // gap measured 1 px between the words in 1.2.38 and 12 px measured 2 px in 1.2.39.
    g.drawText ("AEQ", markRow.translated (wordX + aeq::ui::secondWordX (w1, 5, kTrack * sy, 22.0f * sy), 0.0f),
                Justification::centredLeft, false);

    // tagline, one line, under the mark - drawn in its own ink box, which is the same
    // rectangle the scan badge and the sub-line are proven not to run into
    arabic (g, kTagline, taglineInk(), Palette::muted(), kCap * sy);

    // right cluster: master bypass, reset, the seal pill with its LED, and the promise.
    // The pill's words come from panelFacts() now, so this function no longer decides
    // what "sealed" means on its own.
    const bool bypassed = proc_.apvts().getRawParameterValue ("bypass")->load() > 0.5f;
    // ---- two real switches, not two glyphs in boxes -------------------------
    // The reference's panels are full of *switches*: kit 01 has a red lamp beside a slanted
    // rocker paddle, kit 03 has round push buttons with a ring.  This panel had a rounded
    // square with a power glyph in it - the thing the user called "أماكن الأزرار" and then
    // "في مفاتيح كتير وكنوبس انت مخدتش منها أي حاجة".  Bypass is now a **rocker**: a machined
    // plate, a paddle that leans along its travel, and a lamp that says what the switch is
    // doing.  Reset is a **round push button**: a ring in a well, an arrow inset, and no lamp,
    // because a reset is a gesture and not a state.  Both keep the 40 px hit target they had.
    {
        const float k = float (getHeight()) / kDesignH;
        auto plate = [&] (Rectangle<float> box) {
            g.setColour (Palette::surface().darker (0.30f));
            g.fillRoundedRectangle (box, 9.0f * k);
            g.setColour (Colours::black.withAlpha (0.45f));
            g.drawRoundedRectangle (box.reduced (0.5f), 9.0f * k, 1.0f);
            g.setColour (Colours::white.withAlpha (0.06f));
            g.drawLine (box.getX() + 8.0f * k, box.getBottom() - 1.0f,
                        box.getRight() - 8.0f * k, box.getBottom() - 1.0f, 1.0f);
        };

        // ---- bypass: the rocker
        // A plate 86 % of the target, a paddle 40 % of it with three grip ridges, a 1.6 px
        // travel, and the lamp in the strip under it.  Every distance comes from
        // `rockerMetrics()`: the first build derived the paddle from "plate minus lamp" and
        // shipped a switch that was a 7.5 px dash in a 34 px box.
        const auto rk = bypassHit().toFloat().withSizeKeepingCentre (34.0f * k, 34.0f * k);
        {
            const auto m = aeq::ui::rockerMetrics (34.0f * k);
            const auto cx = rk.getCentreX();
            const auto cy = rk.getCentreY();
            plate (juce::Rectangle<float> (m.plate, m.plate).withCentre ({ cx, cy }));
            const float stackH = m.paddleH + m.lampGap + m.lampD;
            const float top = cy - stackH * 0.5f;
            const float travel = aeq::ui::rockerTiltFor (34.0f * k, ! bypassed);
            const Rectangle<float> paddle (cx - m.paddleH * 0.92f, top + travel,
                                           m.paddleH * 1.84f, m.paddleH);
            g.setColour (bypassed ? Palette::surfaceHi().brighter (0.03f)
                                  : Palette::surfaceHi().brighter (0.22f));
            g.fillRoundedRectangle (paddle, 2.6f * k);
            g.setColour (Colours::black.withAlpha (0.65f));
            g.drawRoundedRectangle (paddle.reduced (0.5f), 2.6f * k, 1.0f);
            for (int i = 1; i <= 3; ++i) {
                const float y = paddle.getY() + paddle.getHeight() * float (i) / 4.0f;
                g.setColour (Colours::black.withAlpha (0.40f));
                g.drawLine (paddle.getX() + 3.0f * k, y, paddle.getRight() - 3.0f * k, y, 1.0f);
                g.setColour (Colours::white.withAlpha (0.10f));
                g.drawLine (paddle.getX() + 3.0f * k, y + 1.0f, paddle.getRight() - 3.0f * k,
                            y + 1.0f, 1.0f);
            }
            // the raised end carries the light; that edge is the switch's state
            const float litY = bypassed ? paddle.getBottom() - 1.0f : paddle.getY() + 1.0f;
            g.setColour (bypassed ? Colours::black.withAlpha (0.45f)
                                  : Colours::white.withAlpha (0.26f));
            g.drawLine (paddle.getX() + 3.0f * k, litY, paddle.getRight() - 3.0f * k, litY, 1.0f);
            // the lamp: the reference's LED, in the strip under the paddle
            const float d = m.lampD;
            const float ly = top + m.paddleH + m.lampGap + d * 0.5f;
            g.setColour (bypassed ? Palette::warn() : Palette::hairline().withAlpha (0.9f));
            g.fillEllipse (cx - d * 0.5f, ly - d * 0.5f, d, d);
            if (bypassed) {
                g.setColour (Palette::warn().withAlpha (0.22f));
                g.fillEllipse (cx - d, ly - d, d * 2.0f, d * 2.0f);
            }
        }

        // ---- reset: the round push button
        const auto rb = resetHit().toFloat().withSizeKeepingCentre (34.0f * k, 34.0f * k);
        plate (rb);
        {
            const auto c2 = rb.getCentre();
            const float ring = 34.0f * k * 0.30f;
            g.setColour (Colours::black.withAlpha (0.60f));
            g.fillEllipse (c2.x - ring, c2.y - ring, ring * 2, ring * 2);
            g.setColour (Colours::white.withAlpha (0.14f));
            g.drawEllipse (c2.x - ring, c2.y - ring, ring * 2, ring * 2, 1.2f * k);
            // the button face: a lit top-left rim and a shadow bottom-right, so it reads convex
            g.setColour (Palette::surfaceHi().brighter (0.16f));
            g.fillEllipse (c2.x - ring * 0.80f, c2.y - ring * 0.80f,
                           ring * 1.60f, ring * 1.60f);
            aeq::ui::icon (g, Icon::Reset, juce::Rectangle<float> (ring * 1.15f, ring * 1.15f)
                                                .withCentre (c2),
                           Palette::muted(), 1.6f * k);
        }
    }

    const String sealText = String (aeq::copy::stateWord (panelFacts()));
    const Rectangle<float> pill = sealPill().toFloat();
    g.setColour (Palette::accent().withAlpha (0.10f));
    g.fillRoundedRectangle (pill, kPillR * sy);
    g.setColour (Palette::accent().withAlpha (0.45f));
    g.drawRoundedRectangle (pill.reduced (0.5f), kPillR * sy, 1.0f);
    g.setColour (Palette::accentHi());
    g.fillEllipse (pill.getX() + 12.0f * sy, pill.getCentreY() - 3.0f * sy, 6.0f * sy, 6.0f * sy);
    aeq::ui::draw (g, sealText, pill.translated (10.0f * sy, 0.0f).withTrimmedRight (12.0f * sy),
                   Justification::centred, kCap * sy, Palette::accentHi());

    // Under the pill, and only while it is true: "the signal is dry right now".  The pill
    // says what the analyser is doing (LEARNING); this says what is happening to the audio,
    // and those are different questions.  A render taken during a learn pass comes out dry,
    // which is correct - and a person is entitled to know that before they export, not
    // after they hear it back.
    {
        const auto facts = panelFacts();
        const String dryText = aeq::ui::u8 (aeq::copy::bypassSentence (facts).c_str());
        if (dryText.isNotEmpty()) {
            // The box is the sentence's own measured ink, not the pill's width.  The pill
            // is sized by the STATE WORD ("SEALED BY YOU"), and on a learning pass that
            // word is "LEARNING" - so the pill is at its narrowest exactly when the dry
            // sentence is on screen and at its longest.  Clamping the sentence to the pill
            // cut it in half; letting it overflow printed it under the readout beside it.
            // Neither is an option, so the row is measured and `autoReadout()` moves the
            // line that would collide.
            const auto row = drySentenceRow().toFloat();
            aeq::ui::draw (g, dryText, row, Justification::centredLeft,
                           kCap * 0.82f * sy, Palette::muted().withAlpha (0.85f));
        }

        // the measured pitch of the take, when there is one
        {
            const String f0Text = aeq::ui::u8 (aeq::copy::f0Line (facts).c_str());
            if (f0Text.isNotEmpty()) {
                const auto box = f0Readout().toFloat();
                // The warning is coloured, not just worded: a number the tracker is unsure of
                // must not look like a number it is sure of.  Same predicate as the text
                // (f0Confidence < 0.60), so the colour and the word cannot disagree.
                const bool unsure = facts.f0Confidence < 0.60 && facts.f0Hz > 0.0;
                aeq::ui::draw (g, f0Text, box, Justification::centredLeft,
                               kCap * 0.82f * sy,
                               unsure ? Palette::warn().withAlpha (0.9f)
                                      : Palette::muted().withAlpha (0.85f));
            }
        }
    }

    // The reference pill: the record Match aims at, named, and the way to change it.  A
    // Match EQ whose target cannot be seen or chosen is a black box with a slope.
    {
        const auto rr = referenceHit().toFloat();
        const auto pillR = Rectangle<float> (rr.getX(), rr.withSizeKeepingCentre (rr.getWidth(),
                                                     roundToInt (30.0f * sy)).getY(),
                                             rr.getWidth(), 30.0f * sy);
        const auto name = proc_.referenceLabel();
        const bool have = name.isNotEmpty();
        g.setColour ((have ? Palette::accent() : Palette::text()).withAlpha (have ? 0.14f : 0.05f));
        g.fillRoundedRectangle (pillR, kPillR * sy);
        g.setColour ((have ? Palette::accent() : Palette::muted()).withAlpha (have ? 0.60f : 0.25f));
        g.drawRoundedRectangle (pillR.reduced (0.5f), kPillR * sy, 1.0f);
        g.setColour (have ? Palette::accentHi() : Palette::muted());
        g.fillEllipse (pillR.getX() + 11.0f * sy, pillR.getCentreY() - 2.5f * sy,
                       5.0f * sy, 5.0f * sy);
        // The name, or the invitation.  Truncated with the file's own tail, never a
        // shortened word - "STUDIO REFERENCE STA..." says which file, "STUDIO..." does not.
        String label = have ? name.toUpperCase() : String ("REFERENCE");
        const float fit = pillR.getWidth() - 30.0f * sy;
        while (label.length() > 4 && aeq::ui::measure (label, kMicro * sy) > fit)
            label = label.dropLastCharacters (1);
        aeq::ui::draw (g, label, pillR.translated (22.0f * sy, 0.0f)
                                     .withTrimmedRight (8.0f * sy),
                       Justification::centredLeft, kMicro * sy,
                       have ? Palette::accentHi() : Palette::muted());
    }

    // The scan badge: does a pass exist, and how far has it got - in the header, where a
    // glance lands.  Match EQ makes its captured curve impossible to miss and smart:EQ
    // keeps a progress meter on screen for the same reason: "did it scan?" was a question
    // this panel only answered with a number that quietly went up.  Cyan, because the
    // scan is a measurement and the pink is the decision it produces.
    {
        const auto f = panelFacts();
        const bool scanning = f.haveData && ! aeq::copy::sealed (f);
        const bool done = aeq::copy::sealed (f);
        const float lit = scanning ? 1.0f : (done ? 0.72f : 0.0f);
        const auto br = scanBadge().toFloat();
        g.setColour (Palette::take().withAlpha (0.05f + 0.10f * lit));
        g.fillRoundedRectangle (br, kPillR * sy);
        g.setColour (Palette::take().withAlpha (0.20f + 0.40f * lit));
        g.drawRoundedRectangle (br.reduced (0.5f), kPillR * sy, 1.0f);
        g.setColour (scanning ? Palette::takeInk().brighter (0.15f)
                              : Palette::takeInk().withAlpha (0.55f));
        g.fillEllipse (br.getX() + 9.0f * sy, br.getCentreY() - 2.5f * sy,
                       5.0f * sy, 5.0f * sy);
        // trackedText, like the other three readouts: see drawTake for why the RTL path
        // (aeq::ui::draw) is the wrong funnel for a Latin status word
        trackedText (g, scanBadgeText(),
                     br.translated (18.0f * sy, 0.0f).withTrimmedRight (2.0f * kPillPadX * sy
                                                                      - 6.0f * sy),
                     scanning ? Palette::takeInk().brighter (0.30f)
                              : Palette::takeInk().withAlpha (done ? 0.95f : 0.62f),
                     kCap * sy, kReadoutTrack, Justification::centredLeft, Face::SemiBold);
    }

    // The sub-line under the seal: what runs without a hand, and - when the pass is sealed -
    // who ended it.  Two questions the user asked in two words: "هل بيسكان الصوت كله ولا
    // بيقف لوحده".  The line answers the second one every time the state changes.
    {
        // While the pass is open this line is the RULE, not a noun: the user's question was
        // asked before the stop, and a panel that only explains who ended a pass after the
        // fact answers it too late.  Sealed, it says who did (sealedSub).
        const auto f = panelFacts();
        // Always the readout function's own string, never a second one chosen here: the
        // sealed sub-line is what `autoReadoutText()` returns when the pass is sealed, so
        // this row and the panel's one source of truth cannot drift (and the readout gate's
        // "is drawn through trackedText" question has one answer, not two call sites).
        trackedText (g, autoReadoutText(), autoReadout().toFloat(),
                     f.haveData ? Palette::accentHi().withAlpha (0.88f) : Palette::dim(),
                     kMicro * sy, kReadoutTrack, Justification::centredRight);
    }
}

void AeqAudioProcessorEditor::drawWell (Graphics& g, Rectangle<int> hero) {
    const float sy = float (getHeight()) / kDesignH;
    const auto wellR = hero.toFloat();
    const float r = kWellR * sy;

    // the plate: a touch darker than the ground, so the graph sits *in* the panel
    g.setColour (Colours::black.withAlpha (0.42f));
    g.fillRoundedRectangle (wellR, r);
    g.setColour (Colours::white.withAlpha (0.10f));
    g.drawRoundedRectangle (wellR.reduced (0.5f), r, 1.0f);
    g.setColour (Colours::white.withAlpha (0.14f));
    g.drawLine (wellR.getX() + r, wellR.getY() + 1.0f, wellR.getRight() - r, wellR.getY() + 1.0f, 1.0f);

    // the light inside the well: two very soft pools of the two accents
    {
        ColourGradient a (Palette::take().withAlpha (0.10f), wellR.getX() + wellR.getWidth() * 0.24f,
                          wellR.getY() + wellR.getHeight() * 0.66f,
                          Palette::take().withAlpha (0.0f), wellR.getX() + wellR.getWidth() * 0.24f
                              + wellR.getWidth() * 0.55f,
                          wellR.getY() + wellR.getHeight() * 0.66f, true);
        g.setGradientFill (a);
        g.fillRoundedRectangle (wellR, r);
        ColourGradient d (Palette::accent().withAlpha (0.09f), wellR.getX() + wellR.getWidth() * 0.78f,
                          wellR.getY() + wellR.getHeight() * 0.30f,
                          Palette::accent().withAlpha (0.0f), wellR.getX() + wellR.getWidth() * 0.78f
                              + wellR.getWidth() * 0.50f,
                          wellR.getY() + wellR.getHeight() * 0.30f, true);
        g.setGradientFill (d);
        g.fillRoundedRectangle (wellR, r);
    }
}

void AeqAudioProcessorEditor::drawTake (Graphics& g, Rectangle<int>) {
    const float sy = float (getHeight()) / kDesignH;
    const float sx = float (getWidth()) / kDesignW;
    auto rib = ribbon().toFloat();
    const float r = 4.0f * sy;

    // the empty track
    g.setColour (Colours::white.withAlpha (0.05f));
    g.fillRoundedRectangle (rib, r);

    // the learnt part, from the left, turning into the accent as it reaches the clamp:
    // the one place the two hues touch is the moment it was stopped
    const float cut = rib.getWidth() * float (sealedAt_);
    g.setColour (Palette::take().withAlpha (0.04f));
    g.fillRoundedRectangle ({ rib.getX() + cut, rib.getY(), rib.getWidth() - cut, rib.getHeight() }, r);
    if (cut > 1.0f) {
        const Rectangle<float> fill (rib.getX(), rib.getY(), cut, rib.getHeight());
        ColourGradient gr (Palette::take().darker (0.55f), rib.getX(), rib.getY(),
                           Palette::take().brighter (0.10f), rib.getX() + cut, rib.getY(), false);
        gr.addColour (0.86, Palette::take().brighter (0.02f));
        gr.addColour (1.0, Palette::accent());
        g.setGradientFill (gr);
        g.fillRoundedRectangle (fill, r);
    }

    // the clamp: a machined part, anodised to the accent, with a shadow under it
    const int cx = clampCentreX();
    const int cw = roundToInt (11.0f * sx), chh = roundToInt (float (rib.getHeight()) + 10.0f * sy);
    const Rectangle<float> clamp (float (cx) - cw * 0.5f,
                                  rib.getCentreY() - chh * 0.5f, float (cw), float (chh));
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (clamp.translated (2.0f * sx, 3.0f * sy), 3.0f * sy);
    ColourGradient metal (Palette::accent().brighter (0.55f), clamp.getX(), clamp.getY(),
                          Palette::accent().darker (0.45f), clamp.getX() + clamp.getWidth(),
                          clamp.getY() + clamp.getHeight(), false);
    g.setGradientFill (metal);
    g.fillRoundedRectangle (clamp, 3.0f * sy);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.drawRoundedRectangle (clamp.reduced (0.5f), 3.0f * sy, 1.0f);
    g.setColour (Colours::black.withAlpha (0.40f));
    for (int i = 0; i < 2; ++i)
        g.fillEllipse (clamp.getCentreX() - 1.5f * sx,
                       clamp.getY() + clamp.getHeight() * (0.22f + 0.56f * float (i)) - 1.5f * sy,
                       3.0f * sx, 3.0f * sy);

    // the seal, labelled in the row the plot leaves for it - and only once something has
    // actually been stopped.  An empty window that says "STOPPED BY YOU" next to a pill
    // that says LISTENING is the panel contradicting itself, and a decision the plugin
    // made for itself is not one the user made either: the label follows the truth.
    // The clamp is the only control that starts and stops the pass, and its label used to
    // appear only on hover or after the fact - so "where do I stop it" had no answer on
    // screen.  It says its own verb in every state: STOP while the pass is running,
    // OPEN once it is sealed.
    const auto facts = panelFacts();
    String stopLabel;
    if (aeq::copy::sealed (facts))
        stopLabel = stoppedByUser_ ? kStopMark : kStopAuto;
    else
        stopLabel = hoverClamp_ ? kStopHere : kStop;
    {
        const auto stopRow = heroRow (kStopTop, kStopBottom).toFloat();
        const float stopW = aeq::ui::measure (stopLabel, kMicro * sy, Face::SemiBold) + 22.0f * sx;
        // clamped inside the ribbon: the clamp rides towards the right edge as the take
        // grows, and a label that hangs off the end is unreadable at exactly the moment
        // it matters
        // ... and it stops short of the layer readout on the right, which is the answer
        // to "static or dynamic" and must never be the thing a label covers up
        const auto readout = layerReadout();
        const float limit = readout.isEmpty() ? rib.getRight()
                                              : float (readout.getX()) - 12.0f * sx;
        const float lx = jlimit (rib.getX(), jmax (rib.getX(), limit - stopW),
                                 clamp.getCentreX() - stopW / 2.0f);
        g.setColour (Colours::black.withAlpha (0.82f));
        g.fillRoundedRectangle ({ lx, stopRow.getY(), stopW, stopRow.getHeight() }, 4.0f * sy);
        g.setColour (Palette::accent().withAlpha (0.50f));
        g.drawRoundedRectangle ({ lx, stopRow.getY(), stopW, stopRow.getHeight() }, 4.0f * sy, 1.0f);
        aeq::ui::draw (g, stopLabel, { lx, stopRow.getY(), stopW, stopRow.getHeight() },
                       Justification::centred, kMicro * sy, Palette::accentHi(), Face::SemiBold);

        // The refused seal.  The clamp was pressed and nothing was sealed: say so on the
        // row the clamp owns, with the percentage that refused it, and put the way through
        // beside it.  A refusal that only changes a tooltip is a refusal nobody reads, and
        // the number is the point - "too little audio" over a 30 % take is a sentence the
        // user cannot act on.
        if (refusalShown_ && ! aeq::copy::sealed (facts)) {
            const auto bx = sealAnywayHit();
            if (! bx.isEmpty()) {
                const Rectangle<float> box = bx.toFloat();
                g.setColour (Palette::warn().withAlpha (0.16f));
                g.fillRoundedRectangle (box, 4.0f * sy);
                g.setColour (Palette::warn().withAlpha (0.70f));
                g.drawRoundedRectangle (box.reduced (0.5f), 4.0f * sy, 1.0f);
                aeq::ui::draw (g, "SEAL ANYWAY", box, Justification::centred,
                               kMicro * sy, Palette::warn(), Face::SemiBold);
            }
            const String why = String (aeq::copy::sealRefusedWord (facts));
            const float whyW = aeq::ui::measure (why, kMicro * sy, Face::SemiBold) + 18.0f * sx;
            const float wx = jlimit (rib.getX(), jmax (rib.getX(), rib.getRight() - whyW),
                                     clamp.getCentreX() - whyW / 2.0f);
            g.setColour (Colours::black.withAlpha (0.82f));
            g.fillRoundedRectangle ({ wx, stopRow.getY(), whyW, stopRow.getHeight() }, 4.0f * sy);
            g.setColour (Palette::warn().withAlpha (0.85f));
            g.drawRoundedRectangle ({ wx, stopRow.getY(), whyW, stopRow.getHeight() }, 4.0f * sy, 1.0f);
            aeq::ui::draw (g, why, { wx, stopRow.getY(), whyW, stopRow.getHeight() },
                           Justification::centred, kMicro * sy, Palette::warn(), Face::SemiBold);
        }

        // What is frozen and what moves, with the dB the moving layers are taking right
        // now.  One line, on the same row as the stop mark, because the two facts belong
        // together: here is where the pass ended, and here is what has run since.
        if (! readout.isEmpty())
            trackedText (g, layerReadoutText(), readout.toFloat(),
                         Palette::accentHi().withAlpha (0.92f), kMicro * sy, kReadoutTrack,
                         Justification::centredRight, Face::SemiBold);
    }

    // the caption row, inside the well: what was learnt (left) and the keys (right)
    const auto caption = heroRow (kCaptionTop, kCaptionBottom).toFloat();
    const auto st = proc_.core().state();
    // The separators are UTF-8 bytes spelled out (kMidDot), not a character in the
    // source file: a literal "·" is at the mercy of the build's source encoding, and the
    // shipped 1.2.26 window read the target name followed by "13-TAKE CONSENSUS" because of it.
    const String dot = String::fromUTF8 (kMidDot);
    // What the curve is aiming at, named by the thing that decided it - not formatted
    // here from three guesses.  Match aims at the built-in studio reference unless one is
    // loaded; Restore keeps the family average.  A panel that claims "13-take consensus"
    // while the engine chases a record is lying about its target, and this line is the
    // one place the user can catch it doing that.
    String target = String (proc_.core().targetName());
    if (proc_.core().hasReference()) {
        const String n = String (proc_.core().referenceName());
        target = n.isNotEmpty() ? ("REFERENCE " + n.toUpperCase()) : String ("REFERENCE");
    }
    // The strip leads the caption: "did it scan, and how much" in cyan, then what the
    // scan produced.  The old line opened with "HEARD 21.4 S", which was true and told
    // nobody whether the pass had finished or was still going.
    // Drawn through trackedText, not aeq::ui::draw: `draw` puts a RIGHT-TO-LEFT MARK in
    // front of every string that starts with a letter or a digit (Source/ui/ArabicText.cpp),
    // and in an RTL paragraph "SCAN 0%  ·  0 s" is two LTR runs whose order is the
    // paragraph's, not the string's - the shipped 1.2.46 shot of the empty window reads
    // "s SCAN 0%  ·  0" because of it.  Every readout on this row is tracked Latin, so it
    // takes the path that never sets an RTL base.
    // The caption row's type follows the *smaller* of the window's scales, like the dial
    // group and the footer's sentence: the row's width scales with sx, and a 15 px line at
    // sy in an sx-wide row is what put the legend into the sentence on a tall window
    // (1000x1160 leaves 16 px between them; see test_layout's stripLine()).
    const float rowScale = jmin (sx, sy);
    const float stripSize = kMicro * rowScale;
    // The advance the line *will* take, kerning included: `measure()` returns the untracked
    // width, and the caption's next word was laid out against it - the 1.2.48 shot reads
    // "COARSE3 BANDS" because the render is ~30 px wider than the number that placed it.
    const float stripW = trackedInk (scanStripText(), stripSize, kReadoutTrack,
                                     Face::SemiBold) + 2.0f * sy;
    // The box is the left 45 % of the row, not the measured width: trackedText lays out
    // with AttributedString's default by-word wrap, so a box one pixel short of the
    // advance turns "SCAN 0%  ·  0 s" into two lines (the shipped 1.2.47 shot of the empty
    // window does exactly that).  The offset for the rest of the line still uses stripW.
    trackedText (g, scanStripText(),
                 { caption.getX(), caption.getY(), caption.getWidth() * 0.45f,
                   caption.getHeight() },
                 Palette::takeInk(), stripSize, kReadoutTrack,
                 Justification::centredLeft, Face::SemiBold);

    // The three legend keys are placed FIRST, right to left, and their left edge is what the
    // sentence may not cross.  They used to be placed after it and independently of it, so on
    // the 7-band window the sentence ran under them: "13-TAKE CONSENSUS" printed through
    // "reference", with a key's dot on top of the word.  Same rule as every other row here -
    // measure the thing on the right, then give the text what is left.
    const auto legend = legendInk();
    const float textRight = legend.getX() - 12.0f * sx;
    const float textLeft = caption.getX() + stripW + 20.0f * sx;

    // The sentence degrades in whole *facts*, never mid-word: what was learnt and what it is
    // aiming at always show (they are the answer to "did it scan"); the automatic gain and
    // the match distance only exist once a decision does, and they are what goes when the row
    // is full.  No ellipsis: a cut number reads as a smaller number.
    String learned = String (int (bands_.size())) + " BANDS" + dot + target;
    const String gainPart = (proc_.isFrozen() || proc_.isCommitted())
        ? dot + "AUTO GAIN " + aeq::ui::num (proc_.core().levelMatchDb(), 1, 4) + " DB"
        : String();
    String matchPart;
    {
        const auto s2 = proc_.core().state();
        if (s2.gapValid)
            matchPart = dot + "MATCH " + aeq::ui::num (s2.gapBeforeDb, 1, 4) + ">"
                        + aeq::ui::num (s2.gapAfterDb, 1, 4) + " DB";
    }
    auto inkFit = [&] (const String& s) {
        return trackedInk (s, kMicro * rowScale, 1.1f, Face::Regular) <= textRight - textLeft;
    };
    if (inkFit (learned + gainPart + matchPart))      learned += gainPart + matchPart;
    else if (inkFit (learned + gainPart))             learned += gainPart;
    trackedText (g, learned,
                 { textLeft, caption.getY(), jmax (0.0f, textRight - textLeft),
                   caption.getHeight() },
                 Palette::muted(), kMicro * rowScale, 1.1f);

    // ... and the legend, from the same box the sentence was measured against
    {
        float rx = legend.getRight();
        // Right to left, which is the order legendInk() measured them in.
        const auto keys = std::array<std::pair<const char*, Colour>, 4> {
            std::make_pair (kDecisionKey, Palette::accent()),
            std::make_pair (kMeasuredKey, Palette::takeInk()),
            std::make_pair (kReferenceKey, Palette::standard()),
            std::make_pair (kProblemKey, Palette::danger())   // the stripes' own red
        };
        for (const auto& k : keys) {
            const String s = aeq::ui::u8 (k.first);
            const float w = aeq::ui::measure (s, kCap * rowScale);
            aeq::ui::draw (g, s, { rx - w, caption.getY(), w, caption.getHeight() },
                           Justification::centredLeft, kCap * rowScale, Palette::muted());
            g.setColour (k.second);
            g.fillEllipse (rx - w - 16.0f * rowScale, caption.getCentreY() - 4.0f * rowScale,
                           8.0f * rowScale, 8.0f * rowScale);
            rx -= w + 30.0f * rowScale;
        }
    }
    // ---- the listen keys, and the banner that cannot be missed -------------------
    //
    // Drawn last so they sit over the caption row's own ink rather than under it, and the
    // banner is drawn from the same predicate the gate reads (`listenBannerText()` returns
    // empty exactly when the mode is Off), so a lit key with no banner is not expressible.
    {
        const float sc = jmin (float (getWidth()) / kDesignW, float (getHeight()) / kDesignH);
        for (int k = 0; k < 3; ++k) {
            const auto r = listenKey (k).toFloat();
            if (r.isEmpty()) continue;
            const bool lit = listenKeyLit (k);
            const bool hot = listenHover_ == k;
            g.setColour (Palette::surface().darker (0.30f));
            g.fillRoundedRectangle (r, 4.0f * sc);
            g.setColour (lit ? Palette::accent().withAlpha (0.85f)
                             : Colours::white.withAlpha (hot ? 0.22f : 0.10f));
            g.drawRoundedRectangle (r.reduced (0.5f), 4.0f * sc, 1.0f);
            if (lit) {
                g.setColour (Palette::accent().withAlpha (0.18f));
                g.fillRoundedRectangle (r.reduced (1.5f), 3.0f * sc);
            }
            // A lit key gets accent text and a darker plate; an unlit one is muted.  The
            // words come from listenKeyWord(), which the gate reads, so the lit key and the
            // gate cannot be describing different words.
            aeq::ui::draw (g, listenKeyWord (k), r, Justification::centred, kMicro * sc * 0.92f,
                           lit ? Palette::accentHi() : Palette::muted(), Face::SemiBold);
        }

        const auto banner = listenBanner().toFloat();
        if (! banner.isEmpty()) {
            g.setColour (Palette::warn().withAlpha (0.14f));
            g.fillRoundedRectangle (banner, 4.0f * sc);
            g.setColour (Palette::warn().withAlpha (0.85f));
            g.drawRoundedRectangle (banner.reduced (0.5f), 4.0f * sc, 1.2f);
            // The band's number is part of the sentence (listenBannerText), so the banner
            // and the readout cannot disagree about which band is soloed.
            aeq::ui::draw (g, listenBannerText(), banner, Justification::centred,
                           kMicro * sc * 0.95f, Palette::warn(), Face::SemiBold);
        }
    }
}

void AeqAudioProcessorEditor::drawChips (Graphics& g, Rectangle<int>) {
    const float sy = float (getHeight()) / kDesignH;

    // The number a card shows: a tracked layer is numbered after the static bands, because
    // it comes after them in the signal path.  The old code computed this inline twice and
    // the header rule then needed it a third time.
    auto activeIndex = [this] (int i) {
        if (i < 0 || i >= int (chips_.size())) return 1;
        const auto& c = chips_[size_t (i)];
        return c.tracked >= 0 ? int (bands_.size()) + c.tracked + 1 : c.band + 1;
    };

    // Nothing measured yet: the row keeps its four seats.  Dropping the row entirely left
    // a 100 px hole between the well and the footer and made the window look unfinished;
    // a seat with no number in it says "this is where the bands will be" and claims
    // nothing.
    if (chips_.empty()) {
        const auto c = blocks().chips;
        const int gap = roundToInt (10.0f * float (getWidth()) / kDesignW);
        const int w = (c.getWidth() - gap * 3) / 4;
        for (int i = 0; i < 4; ++i) {
            const Rectangle<float> r (float (c.getX() + i * (w + gap)), float (c.getY()),
                                      float (w), float (c.getHeight()));
            g.setColour (Palette::surfaceHi().withAlpha (0.55f));
            g.fillRoundedRectangle (r, kChipR * sy);
            g.setColour (Colours::white.withAlpha (0.07f));
            g.drawRoundedRectangle (r.reduced (0.5f), kChipR * sy, 1.0f);
            trackedText (g, String (i + 1).paddedLeft ('0', 2),
                         { r.getX() + 12.0f * sy, r.getY() + 7.0f * sy, 46.0f * sy, 15.0f * sy },
                         Palette::dim().withAlpha (0.55f), kMicro * sy, 1.3f);
            trackedText (g, "-", { r.getX() + 12.0f * sy, r.getY() + 22.0f * sy,
                                   60.0f * sy, 26.0f * sy },
                         Palette::dim().withAlpha (0.45f), kValue * sy, 0.0f,
                         Justification::centredLeft, Face::SemiBold);
        }
        return;
    }

    // How much bigger the card's type is than the design's.  The cards are 96 design px tall
    // and the type in them is kValue = 26 at the design window, so the row's own height
    // decides it - the same rule the three-row card arithmetic needs to place the micro line
    // inside the card at every window size (it was 11 px off at 1024x700, which is why the
    // number and the Hz line printed through each other).
    const float cardH = float (blocks().chips.getHeight());
    const float typeScale = cardH / (float (aeq::ui::layout::kChipsDesignH));

    const auto rects = chipRects();

    for (int i = 0; i < int (rects.size()) && i < int (chips_.size()); ++i) {
        const auto r = rects[size_t (i)].toFloat();
        const auto chip = chips_[size_t (i)];
        const bool hover = hoverChip_ == i;
        const bool hot = chip.tracked >= 0;

        // A recessed plate, not a floating card: the row is machined into the panel the way
        // the reference kits recess their knob groups - a dark fill, a shadow along the top
        // inner edge and a hairline along the bottom one, so the light falls into it.
        g.setColour (Palette::surface().darker (0.25f));
        g.fillRoundedRectangle (r, kChipR * sy);
        // The shadow and the highlight go *inside* the plate, inset by 8 px.  Drawn on the
        // plate's top edge they ran through the cap height of the index, the mode word and
        // the number - the 1.2.53 shot reads "S̶T̶A̶T̶I̶C̶" - and at the bottom they cut the
        // baseline of the Hz line.
        {
            const auto in = r.reduced (8.0f * sy, 2.0f * sy);
            g.setColour (Colours::black.withAlpha (0.35f));
            g.drawLine (in.getX() + 6.0f * sy, in.getY() + 0.5f,
                        in.getRight() - 6.0f * sy, in.getY() + 0.5f, 1.0f);
            g.setColour (Colours::white.withAlpha (0.05f));
            g.drawLine (in.getX() + 6.0f * sy, in.getBottom() - 0.5f,
                        in.getRight() - 6.0f * sy, in.getBottom() - 0.5f, 1.0f);
        }
        g.setColour (hot ? Palette::accent().withAlpha (0.55f)
                         : Colours::white.withAlpha (hover ? 0.20f : 0.10f));
        g.drawRoundedRectangle (r.reduced (0.5f), kChipR * sy, 1.0f);

        // The header rule: kit 03's cards put their title on a strip with a hairline under it
        // ("Grains", "Transients", "Time").  That one line is what turns four numbers into
        // four *cards*, and the row reads as a table of things rather than a row of fill.
        // It is placed from the card's own geometry and stops short of its edges, so it can
        // never run through the index, the mode word or the number - the 1.2.53 defect.
        {
            const auto cm = aeq::ui::cardMetrics (r.getWidth());
            const float y = r.getY() + cm.headerH;
            g.setColour (Colours::white.withAlpha (0.07f));
            g.drawLine (r.getX() + cm.ruleInset, y, r.getRight() - cm.ruleInset, y, 1.0f);
            g.setColour (Colours::black.withAlpha (0.35f));
            g.drawLine (r.getX() + cm.ruleInset, y + 1.0f, r.getRight() - cm.ruleInset, y + 1.0f,
                        1.0f);
        }

        // ---- three rows, laid out from the card's own box --------------------
        // This is the fix the user's 7-band screenshot asked for.  Everything below used to
        // be placed from fixed offsets inside a cell whose width depends on how many bands
        // there are, so at 7 bands the number, the "dB" and the right-aligned Hz·Q box
        // printed on top of each other.  The rows now come from ui/Layout.h, which
        // test_layout.cpp walks for 1..8 bands at five window widths.
        const bool vetoed = ! hot && chip.band >= 0 && chip.band < int (bands_.size())
                            && std::abs (bands_[size_t (chip.band)].gainDb) > 0.5
                            && chip.band < int (trims_.size())
                            && std::abs (bands_[size_t (chip.band)].gainDb
                                         + trims_[size_t (chip.band)]) < 0.05;
        const String indexText = String (activeIndex (i)).paddedLeft ('0', 2);
        const String modeWord = hot ? aeq::ui::u8 (kTracked)
                                    : aeq::ui::u8 (vetoed ? kOff : kStatic);
        const float indexW = aeq::ui::measure (indexText, kMicro * sy);
        const float modeW = aeq::ui::measure (modeWord, kCap * sy);
        const auto rows = aeq::ui::layout::chipRows (
            r.getWidth(), r.getHeight(), indexW, modeW,
            aeq::ui::measure ("2.64 kHz \xc2\xb7 Q 0.40", kMicro * sy),
            aeq::ui::measure ("2.64 kHz", kMicro * sy), typeScale);
        // The index and the micro line are drawn with drawText, not through the tracked
        // path.  `trackedText` builds a TextLayout, which (a) *wraps*, so "105 Hz · Q 1.10"
        // broke into two lines with the second one landing on the card's bottom edge, and
        // (b) adds tracking the layout arithmetic does not know about, so a string that
        // measured 117 px in a 117 px box drew 4 px wider and lost a digit ("01" printed as
        // "0" at seven bands).  A micro line is a caption: one line, measured, drawn.
        g.setFont (aeq::ui::font (kMicro * sy)); 
        g.setColour (hot ? Palette::accentHi() : Palette::dim());
        g.drawText (indexText,
                    juce::Rectangle<float> (r.getX() + rows.padX, r.getY() + rows.headerY,
                                            jmax (10.0f, indexW + 6.0f), rows.headerH),
                    Justification::centredLeft, false);
        // ... and the mode word only when it has somewhere to go: on a narrow card the index
        // is the whole header, which is better than two words on top of each other
        if (rows.modeFits)
            aeq::ui::draw (g, modeWord,
                           { r.getRight() - rows.padX - modeW, r.getY() + rows.headerY,
                             modeW, rows.headerH },
                           Justification::centredRight, kCap * sy,
                           hot ? Palette::accentHi()
                               : (vetoed ? Palette::dim().withAlpha (0.75f) : Palette::muted()));

        // the number: the band's cut, or how far the layer is moving the harmonic now
        // A tracked layer has no fixed frequency - it sits on a harmonic of the note
        // being sung, which is the whole point of it - so the chip names the harmonic
        // and the gain it is applying right now, and never invents a Hz it does not have.
        double gain = 0.0, f0 = 0.0, q = 0.0;
        String micro;
        if (hot) {
            const auto spec = proc_.core().trackedSpec (chip.tracked);
            gain = proc_.core().trackedGainDb (chip.tracked);
            q = spec.q;
            micro = "H" + String (spec.harmonic) + String::fromUTF8 (" \xc2\xb7 Q ") + String (q, 2);
        } else if (chip.band < int (bands_.size())) {
            const auto& spec = bands_[size_t (chip.band)];
            gain = spec.gainDb + (chip.band < int (trims_.size()) ? trims_[size_t (chip.band)] : 0.0);
            f0 = spec.f0;
            q = spec.q;
        }

        const String num = (gain >= 0.0 ? "+" : "") + String (gain, 1);
        g.setFont (aeq::ui::font (kValue * sy, Face::SemiBold));
        g.setColour (hot ? Palette::accentHi() : Palette::text());
        g.drawText (num, juce::Rectangle<float> (r.getX() + rows.padX, r.getY() + rows.valueY,
                                                 r.getWidth() - 2.0f * rows.padX, rows.valueH),
                    Justification::centredLeft, false);
        const float nw = aeq::ui::measure (num, kValue * sy, Face::SemiBold);
        const String unit = hot ? String ("H" + String (chip.tracked + 1)) : String ("dB");
        g.setFont (aeq::ui::font (kMicro * sy));
        g.setColour (Palette::dim());
        g.drawText (unit,
                    juce::Rectangle<float> (r.getX() + rows.padX + 3.0f + nw,
                                            r.getY() + rows.valueY + rows.valueH - rows.microH,
                                            jmax (14.0f, r.getWidth() - 2.0f * rows.padX
                                                          - nw - 3.0f),
                                            rows.microH),
                    Justification::centredLeft, false);

        // ---- the live cut bar -------------------------------------------------------
        //
        // The third piece of 1.4.0: a static band's gain is a number ("-2.5 dB"), but what the
        // user cannot see is that some of that cut is happening RIGHT NOW - the stabilizer
        // holding the level under the band - and some of it is simply the curve.  So a thin bar
        // next to the value shows the moving part, and it is drawn ONLY when there is one:
        // a bar at permanent half-mast would be a decoration, and this panel's rule is that
        // every pixel on it is a measurement.
        //
        // What it is NOT: a new decision.  `liveCutDbNear` reads the stabilizer's published
        // gain for the band nearest this card's frequency; nothing in the audio path reads it
        // back.  The bar cannot change the sound, which is the line the user drew for this
        // release - display only, no audio change.
        if (! hot && f0 > 0.0) {
            const double live = proc_.core().liveCutDbNear (f0);
            if (std::abs (live) >= 0.05) {
                // the same 6 dB the bar's full width means; a cut past 6 dB is drawn full and
                // the number beside it carries the rest
                const float frac = float (juce::jlimit (0.0, 1.0, std::abs (live) / 6.0));
                const float barW = r.getWidth() - 2.0f * rows.padX;
                const float barH = 2.0f * sy;
                const juce::Rectangle<float> track (r.getX() + rows.padX,
                                                    r.getY() + rows.microY + rows.microH + 2.0f * sy,
                                                    barW, barH);
                g.setColour (Colours::white.withAlpha (0.07f));
                g.fillRoundedRectangle (track, barH * 0.5f);
                g.setColour (Palette::warn().withAlpha (0.85f));
                g.fillRoundedRectangle (track.withWidth (jmax (barH, track.getWidth() * frac)),
                                        barH * 0.5f);
            }
        }

        if (! hot) {
            // One space either side of the separator, not two.  "1.25 kHz  ·  Q 1.40" is
            // 114.09 px of ink on Cairo at 15 px and the seven-band card leaves 115.0 px
            // inside its 9 px pads: **0.91 px of slack**, which is less than the difference
            // between two shapers' rounding of the same string and less than FreeType's
            // hinting noise.  That is why the card drew correctly in the 1.2.71 shot and still
            // failed `chipCaptionsFit()` on the Windows runner in 1.2.72 - a caption that fits
            // by 0.9 px is a caption that fits by luck.  The single-space form is 107.49 px:
            // 7.51 px of slack on the same card, and it reads the same.  The type size and the
            // words are unchanged; only the runaway air around the dot is.
            const String full = f0 >= 1000.0
                ? String (f0 / 1000.0, 2) + " kHz" + String::fromUTF8 (" \xc2\xb7 Q ") + String (q, 2)
                : String (int (f0)) + " Hz" + String::fromUTF8 (" \xc2\xb7 Q ") + String (q, 2);
            const String freqOnly = f0 >= 1000.0 ? String (f0 / 1000.0, 2) + " kHz"
                                                 : String (int (f0)) + " Hz";
            micro = rows.microForm == 0 ? full : (rows.microForm == 1 ? freqOnly : String());
        } else {
            micro = rows.microForm == 2 ? String() : micro;
        }
        if (micro.isNotEmpty() && rows.microForm <= 2)
        {
            // measured before it is drawn: a caption that does not fit its own row is not
            // drawn at all, and the form the layout chose is the form that gets used
            g.setFont (aeq::ui::font (kMicro * sy));
            g.setColour (Palette::dim());
            g.drawText (micro,
                        juce::Rectangle<float> (r.getX() + rows.padX, r.getY() + rows.microY,
                                                r.getWidth() - 2.0f * rows.padX, rows.microH),
                        Justification::centredLeft, false);
        }

        // a tracked layer is a level, so it gets a meter; a static band has no state
        if (hot) {
            const double lvl = jlimit (0.0, 1.0,
                                       (proc_.core().trackedLevelDb (chip.tracked) + 60.0) / 60.0);
            g.setColour (Palette::take().withAlpha (0.20f));
            g.fillRoundedRectangle (r.getX() + 12.0f * sy, r.getBottom() - 5.0f * sy,
                                    r.getWidth() - 24.0f * sy, 3.0f * sy, 1.5f * sy);
            g.setColour (Palette::take().withAlpha (0.85f));
            g.fillRoundedRectangle (r.getX() + 12.0f * sy, r.getBottom() - 5.0f * sy,
                                    float ((r.getWidth() - 24.0f * sy) * lvl), 3.0f * sy,
                                    1.5f * sy);
        }
    }
}

void AeqAudioProcessorEditor::drawFooter (Graphics& g, Rectangle<int> area) {
    const float sy = float (getHeight()) / kDesignH;
    const float sx = float (getWidth()) / kDesignW;
    const float ds = dialScale();       // the dial group's scale: min(sx, sy)
    const auto cy = float (area.getCentreY());

    // the mode: two segments, because this product has two modes and no third
    const auto t = proc_.apvts().getRawParameterValue ("mode")->load();
    const int active = t > 0.5f ? 1 : 0;
    const auto s0 = modeSegDraw (0).toFloat(), s1 = modeSegDraw (1).toFloat();
    const Rectangle<float> pill (s0.getX() - 4.0f * sx, s0.getY(),
                                 s1.getRight() - s0.getX() + 8.0f * sx, s0.getHeight());
    // a recessed plate with two keys in it, so the pair reads as one switch rather than
    // as two labels that happen to be adjacent
    g.setColour (Palette::surface().darker (0.35f));
    g.fillRoundedRectangle (pill, kPillR * sy);
    g.setColour (Colours::black.withAlpha (0.40f));
    g.drawLine (pill.getX() + kPillR * sy, pill.getY() + 1.0f,
                pill.getRight() - kPillR * sy, pill.getY() + 1.0f, 1.0f);
    g.setColour (Colours::white.withAlpha (0.05f));
    g.drawLine (pill.getX() + kPillR * sy, pill.getBottom() - 1.0f,
                pill.getRight() - kPillR * sy, pill.getBottom() - 1.0f, 1.0f);
    const auto& seg = active == 0 ? s0 : s1;
    // The chosen side is marked by an orange pill *inside* the key, the way kit 03 marks its
    // "Last" toggle: the pill is the state, the key is the target.  It is inset from the
    // key's border (`pillMetrics`), so the two never merge into one outline - which is what
    // the 1.2.53 shot showed when the fill ran to the key's own edge.
    const auto pm = aeq::ui::pillMetrics (seg.getWidth(), seg.getHeight());
    const auto segIn = seg.reduced (pm.insetX, pm.insetY);
    g.setColour (Palette::accent().withAlpha (0.16f));
    g.fillRoundedRectangle (segIn, pm.radius);
    g.setColour (Palette::accent().withAlpha (0.75f));
    g.drawRoundedRectangle (segIn.reduced (0.5f), pm.radius, 1.0f);
    const char* labels[] = { kModeRestore, kModeMatch };
    for (int i = 0; i < 2; ++i) {
        const auto r = i == 0 ? s0 : s1;
        // The word is centred in its own key and nothing else is drawn inside it.  For this
        // pair the lit fill and its border *are* the lamp - a dot on top of a lit key is
        // decoration, and here it also cost 5 px of a 90 px key.  Two goes at a lamp inside
        // this box failed visibly: at a 14 px gutter the dot printed through the R (the
        // 1.2.53 shot reads "R̶ESTORE"), and at 40 px the word was pushed past its own
        // border (1.2.54).  RESTORE is the widest word on the panel: at kMicro its advance
        // is ~66 design px inside an 80 px inner key, 7 px clear of the border on each side,
        // and `modeWordFits()` is asserted against these exact numbers in the gate.
        aeq::ui::draw (g, aeq::ui::u8 (labels[i]), r, Justification::centred, kMicro * sy,
                       i == active ? Palette::accentHi() : Palette::muted());
    }

    // One sentence, then nothing else - the report card is gone.  It wraps: at the panel's
    // true type size (1.2.27 made a "15 px" label a 15 px em) these sentences are ~100
    // characters, and a single line of them ran straight through the dial labels.  The box
    // is measured, and the screenshot test asserts the sentence fits it - the failure was
    // invisible to every gate for three versions because no gate measured a sentence.
    // The sentence's type follows the dial row's scale (min of the window's two scales), not
    // the height alone: the box it sits in is a slice of a row whose *width* is the thing that
    // constrains it.  With sy-scaled type in an sx-scaled box, a tall narrow window (1000x1160,
    // inside the resize limits) needed 106 px of a 76 px row - the same "width-scaled box,
    // height-scaled type" mistake this project has already paid for once.
    const auto copyBox = footerCopyBox();
    const float copySize = kCap * ds;
    const auto lines = aeq::ui::wrapWords (footerSentence(), copySize, copyBox.getWidth());
    const float pitch = aeq::ui::linePitch (copySize);
    const float top = copyBox.getCentreY() - float (lines.size()) * pitch * 0.5f;
    for (size_t i = 0; i < lines.size(); ++i) {
        const Rectangle<float> row (copyBox.getX(), top + float (i) * pitch,
                                    copyBox.getWidth(), pitch);
        aeq::ui::draw (g, lines[i], row, Justification::centredLeft, copySize,
                       Palette::muted());
    }

    // ---- the three dials, as three columns ------------------------------------
    // Each column owns a label, a value and (for the stabilizer) a live dB.  They used to be
    // placed from constants - a 60 px value box at `cy - 3`, a 14 px step for a 26 px
    // number - so "100.0 dB" printed through the dial beside it (the user's screenshot).
    // `ui/Layout.h::dialColumn` gives all of that one home, and test_layout.cpp walks it.
    // `sy` (height / design) scales the whole group, so the dial row shrinks with the window
    // instead of keeping design pixels at every width - which is what put the group's left
    // edge inside the sentence at 940 px (the 1.2.67 CI failure).
    constexpr float kDialMaxDiameter = aeq::ui::layout::kDialMaxDiameter;
    const auto r0 = aeq::ui::layout::dialColumn (0, float (area.getRight()), float (area.getY()),
                                                 float (area.getHeight()), ds);
    const auto r1 = aeq::ui::layout::dialColumn (1, float (area.getRight()), float (area.getY()),
                                                 float (area.getHeight()), ds);
    const auto r2 = aeq::ui::layout::dialColumn (2, float (area.getRight()), float (area.getY()),
                                                 float (area.getHeight()), ds);

    struct Col { aeq::ui::layout::DialColumn c; const char* label; String value; bool sub; };
    const String v0 = aeq::ui::num (roundToInt (stableKnob_.getValue()), 0, 3) + "%";
    const String v1 = aeq::ui::num (roundToInt (amountKnob_.getValue()), 0, 3) + "%";
    // OFF is the honest word and the old one was a lie by omission: with the dial at 0 the
    // pass still ends itself, at the five-minute cap, and the hint under the value says so
    // instead of leaving "OFF" to imply "never".
    const bool dialled = roundToInt (settleKnob_.getValue()) >= 1;
    const String v2 = dialled
                        ? aeq::ui::num (roundToInt (settleKnob_.getValue()), 0, 3) + " s"
                        : String ("OFF");
    // "cap 5 min still stops it" was here, and it had been untrue since the cap stopped
    // being the default: nothing stops an undialled pass but the person.  The same lie as
    // the footer's, in a second place - which is what happens when the rule changes and the
    // sentence is only fixed where the user complained about it.
    const String hint2 = dialled ? String ("then it stops itself")
                                 : String ("you stop it");
    const bool stabLive = proc_.core().stabilizerBands() > 0
                          && std::abs (proc_.core().stabilizerTotalDb()) >= 0.05;
    const Col cols[] = { { r0, kStabilizer, v0, true },
                         { r1, kStrength, v1, false },
                         { r2, kAutoStop, v2, false } };
    for (int i = 0; i < 3; ++i) {
        const auto& c = cols[i].c;
        const String label = aeq::ui::u8 (cols[i].label);
        // The label is drawn in its OWN box - left of the dial, inside its own column - and
        // the value under it, right-aligned to the same edge.  Both are the layout's
        // numbers; neither is `centreX - 31` written out again (that constant was the
        // dial's radius at design size, i.e. a fixed offset in a row that scales).
        const juce::Rectangle<float> labelBox (c.centreX - kDialMaxDiameter * ds * 0.5f
                                                 - c.labelBoxW,
                                               c.labelY, c.labelBoxW, kCap * sy * 1.3f);
        aeq::ui::draw (g, label, labelBox, Justification::centredRight, kCap * sy,
                       Palette::muted());
        g.setFont (aeq::ui::font (kValue * sy, Face::SemiBold));
        g.setColour (Palette::text());
        g.drawText (cols[i].value,
                    juce::Rectangle<float> (c.centreX - kDialMaxDiameter * ds * 0.5f - c.valueBoxW,
                                            c.valueY, c.valueBoxW, kValue * sy * 1.25f),
                    Justification::centredRight, false);
    }
    // the stabilizer's live number, under its own value and inside its own column - and only
    // when it is doing something (a permanent "0.0 dB" is a number nobody reads)
    if (stabLive)
        aeq::ui::draw (g, aeq::ui::num (proc_.core().stabilizerTotalDb(), 1, 4) + " dB",
                       { r0.centreX - kDialMaxDiameter * ds * 0.5f - r0.valueBoxW, r0.subY,
                         r0.valueBoxW, r0.microLikeHeight },
                       Justification::centredRight, kMicro * sy,
                       proc_.core().stabilizerTotalDb() < -0.5 ? Palette::accent()
                                                               : Palette::dim());
    // Under the auto-stop value: what the value actually means.  "OFF" alone implied
    // "never stops" and the user's whole question was whether it stops by itself; the
    // cap is the answer, and it is printed where the dial is.  Measured against its own
    // column before it is drawn - the third column is the narrowest thing on this row and
    // a hint that overflows it is the overlap this release is about.
    {
        const float track = kReadoutTrack * 0.5f;
        const float hw = aeq::ui::measure (hint2, kMicro * sy)
                         + track * float (jmax (0, hint2.length() - 1));
        if (hw <= r2.valueBoxW)
            trackedText (g, hint2,
                         { r2.centreX - kDialMaxDiameter * ds * 0.5f - r2.valueBoxW, r2.subY,
                           r2.valueBoxW, r2.microLikeHeight },
                         Palette::dim(), kMicro * sy, track, Justification::centredRight);
    }
    // the de-esser says its own dB while it is working, and nothing when it is not
    const double gr = std::abs (proc_.core().deEssGainReductionDb());
    if (gr >= 0.05)
        aeq::ui::draw (g, "DE-ESS " + aeq::ui::num (gr, 1, 4) + " dB",
                       { r0.left, r0.subY,
                         r0.centreX - kDialMaxDiameter * ds * 0.5f - r0.left - 6.0f * sy,
                         r0.microLikeHeight },
                       Justification::centredRight, kMicro * sy,
                       Palette::accent().withAlpha (0.9f));
}

// --------------------------------------------------------------------------- copy
bool AeqAudioProcessorEditor::hasTrackedLayer() const {
    return proc_.core().trackedCount() > 0;
}

// The state of the pass, as the sentences need it.  One place builds it, so the pill, its
// sub-line and the footer cannot answer the same question differently.
aeq::copy::Facts AeqAudioProcessorEditor::panelFacts() const {
    const auto st = proc_.autoState();
    aeq::copy::Facts f;
    // DISPLAY ONLY.  The pitch readout is filled here and read by f0Line(); no decision in the
    // product reads Facts::f0Hz, which is what makes it safe to show a number the tracker might
    // be an octave out on - it is accompanied by a warning and it changes nothing.
    f.f0Hz = st.f0Hz;
    f.f0Confidence = st.f0Confidence;
    // `haveData_` is refreshed by the editor's own timer, and the clamp can be pressed
    // between two ticks - or, in the control test, before the timer has ever run.  The
    // refusal has to be decided from the engine, not from a cached flag: a seal that
    // depends on when the look last happened is the bug this whole gate is about.
    f.haveData   = haveData_ || proc_.core().state().valid;
    f.frozen     = proc_.isFrozen();
    f.committed  = proc_.isCommitted();
    f.settled    = state_.settled;
    f.bands      = int (bands_.size());
    f.heardSeconds = st.heardSeconds;
    f.trustSeconds = st.needSeconds;
    // the moving layer, from the core: the stabilizer's own ten bands, the de-esser's
    // gain reduction and the pitch-tracked layers, counted as "doing something" at
    // 0.3 dB.  The frozen curve is deliberately not in this number - it cannot move.
    f.dynamicLayers = proc_.core().movingLayersNow();
    f.movingDb = proc_.core().movingDbNow();
    // Who ended this pass.  The core knows whether it stopped itself (the auto-stop dial or
    // the 5-minute cap); if it did not and the pass is frozen, the person did.
    f.autoStopped = proc_.core().stoppedAutomatically();
    f.stoppedByUser = ! f.autoStopped;
    f.sealedAnyway = sealedAnyway_;
    f.settleSeconds = st.needSeconds;
    f.autoStopSeconds = double (settleKnob_.getValue());
    // How much of the take the analyser actually got.  The clamp decides whether to seal
    // on this number, so it is read here and not in the paint routine: a control that
    // draws a refusal has to be refusing.
    f.coverage = forcedCoverage_ >= 0.0 ? forcedCoverage_ : proc_.core().takeCoverage();
    f.dropped  = forcedCoverage_ >= 0.0 ? forcedDropped_  : proc_.core().fifoDroppedSamples();
    return f;
}

String AeqAudioProcessorEditor::verdictLine() const {
    return String (aeq::copy::verdict (panelFacts()));
}

// The mode words, measured out of the same box the paint fills.  RESTORE is the widest
// word on the panel and it has crossed its own key's border twice (a lamp gutter in 1.2.53
// and again in 1.2.54), both times with every pixel assertion passing: a border is a 1 px
// line and a word that touches it still "renders".  The gate asks this instead.
float AeqAudioProcessorEditor::modeWordInk (int i) const {
    const float sy = float (getHeight()) / kDesignH;
    return aeq::ui::measure (aeq::ui::u8 (i == 0 ? kModeRestore : kModeMatch), kMicro * sy);
}

bool AeqAudioProcessorEditor::modeWordFits() const {
    const float sy = float (getHeight()) / kDesignH;
    const float sx = float (getWidth()) / kDesignW;
    // the inner key: the accent fill is inset 5 px a side, and a word needs 6 px of air
    // inside that or the border reads as struck through the last letter
    const float air = 6.0f * jmin (sx, sy);
    for (int i = 0; i < 2; ++i) {
        const float inner = float (modeSegDraw (i).getWidth()) - 10.0f * sx;
        if (modeWordInk (i) + air > inner) return false;
    }
    return true;
}

// Do the three footer dials fit beside the words that name them?  Each label is drawn to
// the left of its own dial (see drawFooter), so the thing that can collide is one dial's
// ring with the *previous* label's last letter.  At the design size there is 60 px of air
// there; at 1024x700 there was none, and the shipped 1.2.62 shot put the strength dial on
// The dial group's own scale: min of the window's two scales.  One function, because the
// paint code, the hit boxes and the gate all have to agree about it (see ui/Layout.h).
float AeqAudioProcessorEditor::dialScale() const {
    return jmin (float (getWidth()) / kDesignW, float (getHeight()) / kDesignH);
}

// top of the word "strength".  Same discipline as the mode keys: measure, then assert.
// Every caption in the band row, measured against the row it is drawn in.
//
// The 7-band shot that produced 1.2.69's fix showed the caption "105 Hz · Q 1.10" wrapping
// into two lines with the second one on the card's bottom edge, and the index "01" drawn as
// "0" - both because the captions were laid out through a TextLayout (which wraps and adds
// tracking) while the arithmetic measured a plain advance.  They are plain drawText lines
// now, and this is the check that says so with the fonts the plugin actually loads: for each
// visible card, the index, the mode word, the gain + unit and the caption all measure no
// wider than the boxes they are drawn in.
bool AeqAudioProcessorEditor::chipCaptionsFit() const {
    const float sy = float (getHeight()) / kDesignH;
    const auto rects = chipRects();
    if (rects.empty()) return true;
    const float cardH = float (blocks().chips.getHeight());
    const float typeScale = cardH / float (aeq::ui::layout::kChipsDesignH);
    for (size_t i = 0; i < rects.size() && i < chips_.size(); ++i) {
        const auto r = rects[i].toFloat();
        const auto chip = chips_[i];
        // the same pad `chipRows()` hands the drawer, scaled the same way - one source, so a
        // gate cannot complain about a box the drawer does not use
        const float inner = r.getWidth()
                          - 2.0f * aeq::ui::layout::chipRows (r.getWidth(), r.getHeight(),
                                0.0f, 0.0f, 0.0f, 0.0f, typeScale).padX;
        const int band = chip.band;
        const bool hot = chip.tracked >= 0;
        double f0 = 0.0, q = 0.0;
        if (! hot && band >= 0 && band < int (bands_.size())) {
            f0 = bands_[size_t (band)].f0;
            q = bands_[size_t (band)].q;
        }
        // ... spelled exactly as `drawChips()` spells it.  A gate that measures a string the
        // drawer does not draw is measuring a caption nobody sees.
        const String full = f0 >= 1000.0
            ? String (f0 / 1000.0, 2) + " kHz" + String::fromUTF8 (" \xc2\xb7 Q ") + String (q, 2)
            : String (int (f0)) + " Hz" + String::fromUTF8 (" \xc2\xb7 Q ") + String (q, 2);
        const String freqOnly = f0 >= 1000.0 ? String (f0 / 1000.0, 2) + " kHz"
                                             : String (int (f0)) + " Hz";
        const float modeW = aeq::ui::measure (hot ? aeq::ui::u8 (kTracked)
                                                  : aeq::ui::u8 (kStatic), kCap * sy);
        const auto rows = aeq::ui::layout::chipRows (r.getWidth(), r.getHeight(),
                                                     aeq::ui::measure ("01", kMicro * sy), modeW,
                                                     aeq::ui::measure (full, kMicro * sy),
                                                     aeq::ui::measure (freqOnly, kMicro * sy),
                                                     typeScale);
        const String micro = rows.microForm == 0 ? full
                           : rows.microForm == 1 ? freqOnly
                           : String();
        if (micro.isNotEmpty() && aeq::ui::measure (micro, kMicro * sy) > inner + 0.5f)
            return false;
        // the header is drawable when the index fits; the mode word is drawn only when it
        // fits beside the index, and `chipRows` has already decided that.  Requiring both
        // here made `chipCaptionsFit()` return false for a card that draws correctly.
        if (! rows.headerFits) return false;
        if (rows.modeFits && aeq::ui::measure ("01", kMicro * sy)
                                 + 8.0f + modeW > inner + 0.5f)
            return false;
        // The header row is tall enough for the type in it.  This compared the row with
        // `font(kMicro * sy).getHeight()`, which is JUCE's ascent + descent for the *request*
        // - not the drawn line.  `aeq::ui::font` converts its argument from ems to a JUCE
        // height (this face is 1.874 em per unit of height), so `getHeight()` there comes
        // back ~1.9x the em it was asked for, and the row could never satisfy it: the check
        // was `28 px header < 53 px "height"` at every window size of every release.  The
        // row's budget is its own type's em, which is the number `chipRows()` was given and
        // the number `kChipLineEm` names.
        const float lineEm = aeq::ui::layout::kChipMicroType * aeq::ui::layout::kChipLineEm * sy;
        if (rows.headerH + 0.5f < lineEm)
            return false;
    }
    return true;
}

String AeqAudioProcessorEditor::chipCaptionsWhy() const {
    const float sy = float (getHeight()) / kDesignH;
    const auto rects = chipRects();
    if (rects.empty()) return "no cards";
    const float cardH = float (blocks().chips.getHeight());
    const float typeScale = cardH / float (aeq::ui::layout::kChipsDesignH);
    const float lineEm = aeq::ui::layout::kChipMicroType * aeq::ui::layout::kChipLineEm * sy;
    for (size_t i = 0; i < rects.size() && i < chips_.size(); ++i) {
        const auto r = rects[i].toFloat();
        const auto chip = chips_[i];
        const float inner = r.getWidth()
                          - 2.0f * aeq::ui::layout::chipRows (r.getWidth(), r.getHeight(),
                                0.0f, 0.0f, 0.0f, 0.0f, typeScale).padX;
        const int band = chip.band;
        const bool hot = chip.tracked >= 0;
        double f0 = 0.0, q = 0.0;
        if (! hot && band >= 0 && band < int (bands_.size())) {
            f0 = bands_[size_t (band)].f0;
            q = bands_[size_t (band)].q;
        }
        const String full = f0 >= 1000.0
            ? String (f0 / 1000.0, 2) + " kHz" + String::fromUTF8 (" \xc2\xb7 Q ") + String (q, 2)
            : String (int (f0)) + " Hz" + String::fromUTF8 (" \xc2\xb7 Q ") + String (q, 2);
        const String freqOnly = f0 >= 1000.0 ? String (f0 / 1000.0, 2) + " kHz"
                                             : String (int (f0)) + " Hz";
        const float modeW = aeq::ui::measure (hot ? aeq::ui::u8 (kTracked)
                                                  : aeq::ui::u8 (kStatic), kCap * sy);
        const auto rows = aeq::ui::layout::chipRows (r.getWidth(), r.getHeight(),
                                                     aeq::ui::measure ("01", kMicro * sy), modeW,
                                                     aeq::ui::measure (full, kMicro * sy),
                                                     aeq::ui::measure (freqOnly, kMicro * sy),
                                                     typeScale);
        const String micro = rows.microForm == 0 ? full
                           : rows.microForm == 1 ? freqOnly : String();
        auto say = [&] (const char* what, float need, float have) {
            return String ("card ") + String (int (i)) + " [" + full + "] " + what + ": need "
                 + String (need, 1) + " have " + String (have, 1);
        };
        if (micro.isNotEmpty() && aeq::ui::measure (micro, kMicro * sy) > inner + 0.5f)
            return say ("micro", aeq::ui::measure (micro, kMicro * sy), inner);
        if (! rows.headerFits) return say ("index", aeq::ui::measure ("01", kMicro * sy) + 4.0f, inner);
        if (rows.modeFits && aeq::ui::measure ("01", kMicro * sy) + 8.0f + modeW > inner + 0.5f)
            return say ("mode", aeq::ui::measure ("01", kMicro * sy) + 8.0f + modeW, inner);
        if (rows.headerH + 0.5f < lineEm) return say ("headerH", lineEm, rows.headerH);
    }
    return "all fit";
}

bool AeqAudioProcessorEditor::dialRowFits() const {
    const float sy = float (getHeight()) / kDesignH;
    const float ds = dialScale();
    const auto b = blocks();
    const auto copy = footerCopyBox();
    const char* names[] = { "stabilizer", "strength", "auto-stop" };
    float previousLeft = float (b.footer.getRight());
    for (int i = 2; i >= 0; --i) {
        const auto c = aeq::ui::layout::dialColumn (i, float (b.footer.getRight()),
                                                    float (b.footer.getY()),
                                                    float (b.footer.getHeight()), ds);
        // Everything below is measured from the layout's own boxes and the font that actually
        // draws them.  The old version derived the label's left edge from `centreX - 31` -
        // a fixed number that happened to equal the dial's radius at design scale - and
        // compared it with a sentence box, so it passed at 1240 while the label it never
        // measured crossed the neighbouring dial at 1024.  This one cannot: the label's box
        // is the box it is drawn in, and the label's *width* has to fit that box.
        const float labelW = aeq::ui::measure (aeq::ui::u8 (names[i]), kMicro * sy);
        if (labelW > c.labelBoxW + 0.5f) return false;              // label wider than the column
        if (c.labelBoxW <= 0.0f) return false;
        const float labelLeft = c.centreX - aeq::ui::layout::kDialMaxDiameter * ds * 0.5f
                                - c.labelBoxW;
        if (labelLeft < copy.getRight() + 8.0f * sy) return false;  // into the sentence
        if (c.right > previousLeft + 0.5f) return false;            // columns overlapping
        previousLeft = c.left;
    }
    return true;
}

Rectangle<int> AeqAudioProcessorEditor::heroBlock() const { return blocks().hero; }

int AeqAudioProcessorEditor::wellInsetPx() const {
    return roundToInt (kWellInset * float (getWidth()) / kDesignW);
}

Rectangle<float> AeqAudioProcessorEditor::footerCopyBox() const {
    const float sy = float (getHeight()) / kDesignH;
    const float sx = float (getWidth()) / kDesignW;
    const auto area = blocks().footer.toFloat();
    const auto s1 = modeSegDraw (1).toFloat();
    const float modeRight = s1.getRight() + 4.0f * sx;
    // one function decides this, and test_layout.cpp walks it at every window size the panel
    // allows - including the tall-narrow corner, where a group scaled by sy alone would eat
    // the sentence it is supposed to leave alone.
    const auto copy = aeq::ui::layout::footerCopy (area.getX(), area.getRight(), modeRight,
                                                   dialScale());
    return { copy.left, area.getY(), jmax (60.0f, copy.right - copy.left), area.getHeight() };
}

// The sentence the footer actually draws: the long verdict when the row can hold it, the
// written-short one when it cannot.  A single function so the paint code, the harness's
// `footerCopyFits()` and any future gate cannot disagree about which sentence is on screen.
String AeqAudioProcessorEditor::footerSentence() const {
    const auto f = panelFacts();
    const String longForm (aeq::copy::verdict (f));
    if (footerCopyFits (longForm)) return longForm;
    const String shortForm (aeq::copy::verdictCompact (f));
    if (footerCopyFits (shortForm)) return shortForm;
    return shortForm;   // the harness reports it; nothing longer would fit either
}

bool AeqAudioProcessorEditor::footerCopyFits (const String& line) const {
    // The same wrap, the same pitch and the same box the paint code uses.  Not the font's
    // own line box: at 1.874 em per line, two lines of 19 px type measure 72 px in a 52 px
    // row and the sentence would "not fit" while drawing perfectly - the pitch is the
    // number that decides whether lines collide.
    const auto box = footerCopyBox();
    if (box.getWidth() < 40.0f || box.getHeight() < 8.0f) return false;
    if (line.isEmpty()) return true;
    const float copySize = kCap * dialScale();      // the size it is *drawn* at (see drawFooter)
    const auto lines = aeq::ui::wrapWords (line, copySize, box.getWidth());
    const float needed = float (lines.size()) * aeq::ui::linePitch (copySize);
    return needed <= box.getHeight() + 0.5f;
}

bool AeqAudioProcessorEditor::footerCopyFits() const { return footerCopyFits (footerSentence()); }

// --------------------------------------------------------------------------- layout
void AeqAudioProcessorEditor::resized() {
    const auto b = blocks();
    const float sy = float (getHeight()) / kDesignH;

    curve_.setBounds (well());

    // The three dials come from ui/Layout.h, the same function the paint code and the test
    // use: three 150 px columns ending 16 px inside the footer's right edge, each dial
    // centred in its column, sized to the column and to the row's height, whichever is
    // smaller.  Before this, the layout was three constants (370 / 202 / 52 px from the right
    // edge) and the labels were placed from a *different* set of constants in the paint code -
    // which is how "100.0 dB" ended up printed through the strength dial.
    const float ds = dialScale();
    const auto c0c = aeq::ui::layout::dialColumn (0, float (b.footer.getRight()),
                                                  float (b.footer.getY()),
                                                  float (b.footer.getHeight()), ds);
    const auto c1c = aeq::ui::layout::dialColumn (1, float (b.footer.getRight()),
                                                  float (b.footer.getY()),
                                                  float (b.footer.getHeight()), ds);
    const auto c2c = aeq::ui::layout::dialColumn (2, float (b.footer.getRight()),
                                                  float (b.footer.getY()),
                                                  float (b.footer.getHeight()), ds);
    const int box = roundToInt (jmin (aeq::ui::layout::kDialMaxDiameter * ds,
                                      (aeq::ui::layout::kDialColW
                                        - 2.0f * aeq::ui::layout::kDialEdgeAir) * ds));
    const int cy = roundToInt (c0c.valueY);
    const int c0 = roundToInt (c0c.centreX);
    const int c1 = roundToInt (c1c.centreX);
    const int c2 = roundToInt (c2c.centreX);
    stableKnob_.setBounds (c0 - box / 2, cy - box / 2, box, box);
    amountKnob_.setBounds (c1 - box / 2, cy - box / 2, box, box);
    settleKnob_.setBounds (c2 - box / 2, cy - box / 2, box, box);
}

// --------------------------------------------------------------------------- input
void AeqAudioProcessorEditor::mouseMove (const MouseEvent& e) {
    const int chip = chipAt (e.getPosition());
    const bool clamp = clampHit().contains (e.getPosition());
    const bool drag = chip >= 0 && chipDraggable (size_t (chip));
    {
        int lh = -1;
        for (int k = 0; k < 3; ++k)
            if (listenKey (k).contains (e.getPosition())) lh = k;
        if (lh != listenHover_) { listenHover_ = lh; repaint(); }
    }
    if (chip != hoverChip_ || clamp != hoverClamp_) {
        hoverChip_ = chip;
        hoverClamp_ = clamp;
        // An up-down cursor over something that does not move when you drag it is the
        // shape of "the buttons do not work": a tracked layer has no frequency to drag,
        // so it does not advertise a drag.
        setMouseCursor (clamp ? MouseCursor::PointingHandCursor
                              : (drag ? MouseCursor::UpDownResizeCursor
                                      : (chip >= 0 ? MouseCursor::PointingHandCursor
                                                   : MouseCursor::NormalCursor)));
        tooltip_ = tooltipAt (e.getPosition());
        repaint();
    }
}

void AeqAudioProcessorEditor::mouseExit (const MouseEvent&) {
    hoverChip_ = -1;
    if (listenHover_ != -1) { listenHover_ = -1; repaint(); }
    hoverClamp_ = false;
    repaint();
}

// The refusal, as one named question so the clamp's handler stays a handler: does this
// pass have enough of the take to be sealed on, and if not, say so.
//
// The clamp used to seal unconditionally, which is right for the case it was written for -
// a person stopping a pass they just listened to - and wrong for the case the diagnosis
// found: an off-line render, or a host that stops servicing the message thread, hands the
// audio over faster than the 30 Hz drain can take it, the ring drops the rest, and the pass
// seals on a fraction of the take while the pill reads "SEALED BY YOU".  The engine knew
// (`fifoDropped_` was incremented on the audio thread) and told nobody.
//
// Returns true when it refused, in which case the caller must not seal.  The sentence and
// the threshold are `aeq::copy`'s (a claim about the take, asserted without a window); this
// only puts it on screen.  A refusal drawn over a button that still works is a dialog box,
// so the "do nothing" happens here, in the handler - not in paint().
bool AeqAudioProcessorEditor::showSealRefusal() {
    const auto f = panelFacts();
    if (! aeq::copy::sealRefused (f)) return false;
    refusalShown_ = true;
    refNote_ = String (aeq::copy::sealRefusalLine (f));
    lastVersion_ = -1;
    repaint();
    return true;
}

void AeqAudioProcessorEditor::mouseDown (const MouseEvent& e) {
    const auto p = e.getPosition();
    grabKeyboardFocus();          // space and escape only work once the window has focus

    // ---- listen mode ------------------------------------------------------------
    //
    // DELTA is a plain toggle: press it, hear the correction; press it again, hear the take.
    // That is the gesture every engineer already knows from a solo button, and a toggle is
    // safer here than a mode switch with an Off key elsewhere on the row.
    {
        bool handled = false;
        if (listenKey (0).contains (p)) {
            const auto cur = proc_.core().listenMode();
            proc_.core().setListen (cur == aeq::RestoreCore::Listen::Delta
                                      ? aeq::RestoreCore::Listen::Off
                                      : aeq::RestoreCore::Listen::Delta);
            handled = true;
        } else if (listenKey (2).contains (p)) {
            proc_.core().setListen (aeq::RestoreCore::Listen::Off);
            handled = true;
        } else if (listenKey (1).contains (p)) {
            // BAND needs a band, and the band is the card the user is looking at: the hover
            // chip when there is one, and otherwise the first band in the path.  A solo that
            // silently picks something the user cannot see is the "which band am I hearing"
            // bug, and the banner names the number so the answer is on screen.
            const int n = int (proc_.core().activeBands().size());
            if (n > 0) {
                int pick = hoverChip_ >= 0 && hoverChip_ < int (chips_.size())
                             ? chips_[size_t (hoverChip_)].band : -1;
                if (pick < 0) pick = bandSel_ >= 0 ? bandSel_ : 0;
                if (pick < n) {
                    const bool same = proc_.core().listenMode() == aeq::RestoreCore::Listen::Band
                                      && proc_.core().listenBand() == pick;
                    proc_.core().setListen (same ? aeq::RestoreCore::Listen::Off
                                                 : aeq::RestoreCore::Listen::Band, pick);
                }
            }
            handled = true;
        }
        if (handled) {
            // Listen mode changes no decision, so nothing needs re-solving and nothing is
            // marked dirty: the panel only has to redraw, and the audio thread reads the new
            // value on its next block.
            repaint();
            return;
        }
    }

    // The clamp: stop when it is listening, open the take again when it is sealed.  It
    // used to call relearn() when sealed, i.e. one accidental click after a good take
    // threw the whole pass away.  Reopening keeps every sample and every band; the reset
    // icon is the one that forgets.
    if (clampHit().contains (p)) {
        if (proc_.isFrozen()) {
            // open the take again: same samples, same correction, and the analysis
            // resumes (core_.reopen() alone left the processor not listening, so the
            // panel said "open" over a pass that had stopped counting)
            proc_.reopenPass();
            stoppedByUser_ = false;
        } else if (showSealRefusal()) {
            return;                       // refused: the clamp does nothing, the row says why
        } else {
            proc_.stopLearning();
            stoppedByUser_ = true;
            refusalShown_ = false;
        }
        lastVersion_ = -1;
        repaint();
        return;
    }
    if (sealAnywayHit().contains (p)) {
        // The way through, and it has to be aimed at.  It seals the same pass the clamp
        // just refused, and it is only live while a refusal is on screen - a control that
        // is always there is the warning dialog this design is avoiding.
        if (aeq::copy::sealRefused (panelFacts())) {
            proc_.stopLearning();
            stoppedByUser_ = true;
            sealedAnyway_ = true;
        }
        refusalShown_ = false;
        lastVersion_ = -1;
        repaint();
        return;
    }
    if (bypassHit().contains (p)) {
        if (auto* param = proc_.apvts().getParameter ("bypass")) {
            param->setValueNotifyingHost (param->getValue() > 0.5f ? 0.0f : 1.0f);
            repaint();
        }
        return;
    }
    if (referenceHit().contains (p)) {
        if (e.mods.isPopupMenu()) {
            proc_.clearReferenceProfile();
            refNote_ = "Reference cleared";
        } else {
            pickReference();
        }
        lastVersion_ = -1;
        repaint();
        return;
    }
    if (resetHit().contains (p)) {
        // Forget the take and listen again.  This used to call requestReset(), which
        // cleared the core but left the processor not learning: one reset after one stop
        // and the plugin never analysed anything again for the rest of the session.
        proc_.relearn();
        proc_.core().clearTrims();
        haveData_ = false;
        stoppedByUser_ = false;
        sealedAt_ = 0.0;
        lastVersion_ = -1;
        repaint();
        return;
    }
    for (int i = 0; i < 2; ++i) {
        if (modeSeg (i).contains (p)) {
            if (auto* param = proc_.apvts().getParameter ("mode"))
                param->setValueNotifyingHost (i == 0 ? 0.0f : 1.0f);
            repaint();
            return;
        }
    }

    // a chip is a band: dragging it is a trim, the same edit the curve handle makes
    const int chip = chipAt (p);
    if (e.mods.isPopupMenu()) {
        // right click: hand this band back, or take it away again.  The trim is the
        // user's own offset, so "off" is an offset of -gain - no second mechanism, and
        // double click still returns it to the solver's answer.
        if (chip >= 0 && chip < int (chips_.size()) && chips_[size_t (chip)].band >= 0) {
            const int band = chips_[size_t (chip)].src;
            if (band < 0) return;
            if (band < int (bands_.size())) {
                const double spec = bands_[size_t (band)].gainDb;
                const double trim = band < int (trims_.size()) ? trims_[size_t (band)] : 0.0;
                const bool off = std::abs (spec + trim) < 0.05 && std::abs (spec) > 0.5;
                proc_.core().setBandTrim (band, off ? 0.0 : -spec);
                repaint();
            }
        }
        return;
    }
    if (chip >= 0 && chip < int (chips_.size()) && chips_[size_t (chip)].band >= 0) {
        // the row position is not the band index: bands at 0 dB are not drawn, so a drag
        // has to be addressed by the index the core knows (`src`)
        const auto& c = chips_[size_t (chip)];
        if (c.src < 0) return;                       // a resonance/manual band has no trim
        draggedChip_ = c.src;
        dragStartTrim_ = chip < int (trims_.size()) ? trims_[size_t (chip)] : 0.0;
        dragOrigin_ = p;
        repaint();
    }
}

void AeqAudioProcessorEditor::mouseDrag (const MouseEvent& e) {
    if (draggedChip_ < 0) return;
    // 1 dB per 8 design px of vertical travel; up is louder, as every EQ does it
    const float sy = float (getHeight()) / kDesignH;
    const double dB = -double (e.getPosition().y - dragOrigin_.y) / (8.0 * double (sy));
    proc_.core().setBandTrim (draggedChip_, jlimit (-12.0, 12.0, dragStartTrim_ + dB));
    repaint();
}

void AeqAudioProcessorEditor::mouseUp (const MouseEvent&) {
    draggedChip_ = -1;
}

void AeqAudioProcessorEditor::mouseDoubleClick (const MouseEvent& e) {
    const int chip = chipAt (e.getPosition());
    if (chip >= 0 && chip < int (chips_.size()) && chips_[size_t (chip)].src >= 0) {
        proc_.core().setBandTrim (chips_[size_t (chip)].src, 0.0);
        repaint();
    }
}

// --------------------------------------------------------------------------- timer
void AeqAudioProcessorEditor::timerCallback() {
    // A poll, not a copy of the world: the analyser publishes at 30 Hz and the solver
    // at about 4 Hz, so the cheap path is taken almost every tick and the expensive
    // path only when something a person can see actually changed.
    const auto live = proc_.core().live();
    if (live.valid && live.version != lastLiveVersion_) {
        lastLiveVersion_ = live.version;
        curve_.setLive (live.liveDb, live.peakDb);
    }

    const auto st = proc_.autoState();
    const int tick = int (st.heardSeconds);
    const bool frozen = proc_.isFrozen() || proc_.isCommitted();
    if (proc_.core().version() == lastVersion_ && tick == lastTick_ && frozen == committedSeen_)
        return;
    lastVersion_ = proc_.core().version();
    lastTick_ = tick;
    committedSeen_ = frozen;

    state_ = proc_.core().state();
    meas_ = proc_.core().measurements();

    // activeBands() also carries the corpus' taste bands; at rest they are all 0 dB and
    // the cascade skips them.  Show the bands that are doing something, so the count on
    // the caption, the chips and the handles all agree with appliedBandCount().
    // Bands at 0 dB are not drawn (they would be a row of handles lying on the 0 line),
    // so the drawn index and the core's index diverge.  Keep both: `src` is the one
    // setBandTrim() and bandTrim() take.
    bands_.clear();
    chips_.clear();
    trims_.clear();
    {
        const auto all = proc_.core().activeBands();
        std::vector<double> gains;
        gains.reserve (all.size());
        for (const auto& b : all) gains.push_back (b.gainDb);
        // The decision, not a snapshot of it: every band the solver put in the chain is
        // drawn and counted, whatever its correction is at this instant.  `visible()` drops
        // anything under 0.05 dB, and the solver re-chooses four times a second, so a band
        // crossing that line twice a second made the count read 5, 4, 6, 7 on a decision
        // that had not changed - the user's own report, and the reason this is `decision()`.
        for (const auto& row : aeq::bands::decision (gains.data(), int (gains.size()),
                                                    proc_.core().correctiveCount())) {
            bands_.push_back (all[size_t (row.index)]);
            chips_.push_back ({ int (bands_.size()) - 1, -1, row.src });
            trims_.push_back (row.src >= 0 ? proc_.core().bandTrim (row.src) : 0.0);
        }
    }
    haveData_ = state_.valid;

    // ... then the dynamic layers that are actually running
    for (int i = 0; i < proc_.core().trackedCount(); ++i) chips_.push_back ({ -1, i, -1 });


    // the seal: where the clamp is.  While learning it rides the head of the take;
    // once stopped it stays exactly where the user left it, which is the promise.
    // Where the clamp sits on the ribbon.
    //
    // With a threshold this is a fraction of a known total, and it means what it says:
    // 19 s of a 45 s pass is 0.42.  With **no** threshold - the product default since
    // 1.2.74, "scan the whole take" - there *is* no total: the take's length is not
    // something a plug-in is told.  Dividing by the old `max(1.0, ...)` floor made 21 s
    // of audio read as 94 % of a pass whose length nobody knows, and parked the clamp
    // against the right edge where the layer readout lives.  Two lies for one bug.
    //
    // A bar whose denominator is unknown must not be drawn as a fraction of it.  It
    // saturates instead: the fill grows as the take is heard and approaches, but never
    // reaches, the end - which is exactly what the pass is doing.
    const double need = st.needSeconds;
    auto placeByTime = [&] (double heard) {
        if (need > 0.0) return jlimit (0.02, 0.94, heard / need);
        return jlimit (0.02, 0.94, heard / (heard + 45.0));   // half-fill at 45 s, never full
    };
    if (frozen && sealedAt_ <= 0.001)
        sealedAt_ = jlimit (0.06, 0.94, placeByTime (st.heardSeconds));
    else if (! frozen)
        sealedAt_ = placeByTime (st.heardSeconds);

    aeq::ui::CurveView::Data d;
    d.meas = meas_;
    d.bands = bands_;
    d.problems = state_.problems;
    d.trims = trims_;
    d.valid = haveData_;
    d.settled = state_.settled;
    d.sampleRate = proc_.getSampleRate() > 8000.0 ? proc_.getSampleRate() : 48000.0;
    d.analysedSeconds = state_.analyzedSeconds;
    // the low cut is a section of the decision and the only one that acts below the lowest
    // band; the graph draws it with the bands now (Source/ui/DecisionCurve.h)
    d.hpfHz = state_.hpfHz;
    curve_.setData (std::move (d));

    // only the parts of the window that show live state are repainted by this timer
    repaint();
}

// ---- the handler the window never had ----------------------------------------
//
// Returning a handler is what makes a Component participate: without one, VoiceOver and
// Narrator treat the panel as an image and read nothing.  A JUCE handler takes the title
// and the description from the *Component* (`getTitle()` / `getDescription()`), not from
// virtuals on the handler - so the panel's own two accessors are what a reader hears, and
// they are built from aeq::a11y so the words are the same words the panel prints.
namespace
{
class PanelAccessibility final : public juce::AccessibilityHandler
{
public:
    explicit PanelAccessibility (AeqAudioProcessorEditor& ed)
        : juce::AccessibilityHandler (ed, juce::AccessibilityRole::group) {}

};
} // namespace

std::unique_ptr<juce::AccessibilityHandler> AeqAudioProcessorEditor::createAccessibilityHandler()
{
    // The words a reader will hear, set once, where a person can read them too.
    const auto f = factsForAccessibility();
    const auto dry = aeq::copy::bypassSentence (f);
    setTitle (aeq::ui::u8 (aeq::a11y::status ("GEDDO AEQ", "").name.c_str()));

    // The bands a reader is told about: each chip's name and value, funnelled through the
    // same conversion as everything else.  Built from the committed band list so the words
    // and the picture cannot disagree about which band is which.
    {
        std::string spoken;
        const auto bands = proc_.core().state().corrective;
        for (size_t i = 0; i < bands.size() && i < 12; ++i) {
            if (! spoken.empty()) spoken += " · ";
            spoken += aeq::a11y::band (int (i), bands[i].f0, bands[i].gainDb,
                                       i < trims_.size() ? trims_[i] : 0.0).value;
        }
        if (! spoken.empty()) setHelpText (aeq::ui::u8 (spoken.c_str()));
    }
    setDescription (aeq::ui::u8 (aeq::copy::stateWord (f).c_str())
                    + (dry.empty() ? juce::String()
                                   : juce::String (" \xe2\x80\x94 ") + aeq::ui::u8 (dry.c_str())));
    return std::make_unique<PanelAccessibility> (*this);
}
