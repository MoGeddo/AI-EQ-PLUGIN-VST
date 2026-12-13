#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

#include "Theme.h"
#include "DecisionCurve.h"
#include "Layout.h"        // curveFit/edgeOf: the graph's window, as arithmetic
#include "../../Source/dsp/RestoreCore.h"

namespace aeq::ui {

// ---------------------------------------------------------------------------
// The graph.  Four things, in the order they matter:
//
//   the engineer's tolerance  a shaded corridor of +-1 sigma around the standard,
//                             the measured spread of the 15 reference mixes.  A curve
//                             inside it is inside his working range - this is what
//                             "no problem" looks like, drawn instead of asserted.
//   the standard              the target curve, in the envelope domain
//   your take                 the raw measurement, and the harmonic envelope dashed
//   the correction            what the plugin is applying, with a handle per band
//
// The handles are draggable: the analysis proposes, the engineer overrules, and the
// trim is applied on top of the proposal without changing the measurement.
// ---------------------------------------------------------------------------
class CurveView : public juce::Component {
public:
    struct Data {
        aeq::Measurements meas;
        std::vector<aeq::BandSpec> bands;
        std::vector<aeq::Problem> problems;
        std::vector<double> trims;
        double sampleRate = 48000.0;   // the correction curve is drawn at the host's rate
        bool valid = false;
        bool settled = false;
        double analysedSeconds = 0.0;
        std::vector<double> liveDb, peakDb;   // the moving analyser, see setLive()
        // the low cut in the path (0 = none yet: while it is learning nothing is applied).
        // The decision line is the bands *plus* this section, because this is the one that
        // acts below the lowest band - without it the drawing showed the plugin doing
        // nothing from 40 Hz to 100 Hz while a 4th-order high pass was working there.
        double hpfHz = 0.0;
    };

    // The reference curve's own domain: EnvTargetCurve is defined from 100 Hz up (a
    // monophonic voice has no energy below its fundamental, so the corpus cannot measure
    // a target down there).  The plot starts at 40 Hz, and that gap is drawn and named
    // rather than left as a line that begins in mid-air.
    static constexpr double kRefFmin = 100.0;

    CurveView() { setWantsKeyboardFocus (false); }

    // Which handle is under a point, or -1.  Public because the panel's own test has to know
    // where the handles are: a graph that covers two thirds of the window is the thing a
    // mixer will touch first, and "does dragging it change the sound" must be answered by a
    // test rather than by looking at a screenshot.
    int handleAt (juce::Point<float> p) const { return hitHandle (p); }
    // The plot's own axes, so a test can ask about a pixel the way the drawing does instead
    // of re-deriving the log scale and getting it subtly wrong.
    //
    // `plotArea` is a PURE FUNCTION of the component's bounds, not a record of what paint() did.
    // It used to return the rectangle paint() had last assigned, which is empty until the first
    // paint - so anything calling it from layout code got a zero rect and silently computed
    // garbage.  That is not a hypothetical: it is why three releases in a row placed the pitch
    // readout on top of the "+30" label, each by a different wrong-looking number.
    //
    // `plotLayout(area)` is now the single definition; paint() uses it, and so does this.  If
    // the two ever disagree it is because they cannot.
    juce::Rectangle<float> plotArea() const { return plotLayout (getLocalBounds().toFloat()); }

    static juce::Rectangle<float> plotLayout (juce::Rectangle<float> area, bool embedded = true) {
        auto r = area.reduced (1.0f);
        r.removeFromTop (embedded ? 0.0f : 30.0f);          // legend
        return embedded ? r.reduced (34.0f, 14.0f).withTrimmedTop (12.0f).withTrimmedBottom (10.0f)
                        : r.reduced (44.0f, 8.0f).withTrimmedBottom (14.0f);
    }
    float freqToX (double f) const { return xOf (f); }
    float dbToY (double db) const { return yOf (db); }
    int handleCount() const { return int (data_.bands.size()); }
    juce::Point<float> handleCentre (int i) const {
        if (i < 0 || i >= int (data_.bands.size())) return { -1.0f, -1.0f };
        return { xOf (data_.bands[size_t (i)].f0), yOf (bandGainWithTrim (i)) };
    }

    // Embedded in v9's hero: the editor draws the well (plate, blooms, hairline) and
    // the legend, so the view stops drawing chrome of its own.  One surface, one owner.
    void setEmbedded (bool shouldBeEmbedded) { embedded_ = shouldBeEmbedded; repaint(); }

    void setData (Data d) {
        data_ = std::move (d);
        repaint();
    }

    // Called ~25 times a second while audio is playing.  Touches two arrays and
    // repaints this component only - never the report, never the header, never the
    // whole editor.  This is the difference between an analyser that moves with the
    // voice and one that redraws the window four times a second.
    void setLive (std::vector<double> live, std::vector<double> peak) {
        data_.liveDb = std::move (live);
        data_.peakDb = std::move (peak);
        repaint();
    }

    // (band index, the trim the user dragged to) and "double-clicked" to reset
    std::function<void (int, double)> onTrim;
    std::function<void (int)> onTrimReset;

    void paint (juce::Graphics& g) override {
        auto area = getLocalBounds().toFloat();
        if (! embedded_) {
            card (g, area, Palette::panel(), Palette::line(), 14.0f);
            glow (g, area.reduced (1.0f), Palette::accent2(), 14.0f);
        }

        auto r = area.reduced (1.0f);
        auto legend = r.removeFromTop (embedded_ ? 0.0f : 30.0f);
        plot_ = plotLayout (area, embedded_);   // ONE definition, shared with plotArea()

        drawGrid (g);
        if (! data_.valid || data_.meas.freqs.empty()) {
            drawEmpty (g, area);
            if (! embedded_) drawLegend (g, legend);
            return;
        }
        drawCorridor (g);
        drawTarget (g);
        drawMeasured (g);
        drawEnvelope (g);
        drawCorrection (g);
        drawDomainMarks (g);
        drawMarkers (g);
        drawHandles (g);
        if (! embedded_) drawLegend (g, legend);
        drawHover (g);
    }

    void mouseMove (const juce::MouseEvent& e) override {
        hoverPos_ = e.position;
        hoverHandle_ = hitHandle (e.position);
        setMouseCursor (hoverHandle_ >= 0 ? juce::MouseCursor::UpDownResizeCursor
                                         : juce::MouseCursor::NormalCursor);
        repaint();
    }

    void mouseExit (const juce::MouseEvent&) override {
        hoverHandle_ = -1;
        hoverPos_ = { -1.0f, -1.0f };
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override {
        drag_ = hitHandle (e.position);
        dragStartTrim_ = 0.0;
        if (drag_ < 0) return;
        if (e.getNumberOfClicks() >= 2) {
            if (onTrimReset) onTrimReset (drag_);
            drag_ = -1;
            return;
        }
        // trims are addressed by band index; start from what the engine already has
        dragStartTrim_ = static_cast<double> (bandBaseGain (drag_));   // proposal only
        trimAtStart_ = (drag_ < int (data_.trims.size())) ? data_.trims[size_t (drag_)] : 0.0;
        dragStartTrim_ = trimAtStart_;
        dragOriginDb_ = yToDb (e.position.y);
        lastPushMs_ = 0;
    }

    void mouseDrag (const juce::MouseEvent& e) override {
        if (drag_ < 0) return;
        const double wanted = dragOriginDb_ - yToDb (e.position.y);   // + = drag up
        const double trim = juce::jlimit (-12.0, 12.0, dragStartTrim_ + wanted);
        if (drag_ < int (data_.trims.size())) data_.trims[size_t (drag_)] = trim;
        repaint();

        const auto now = juce::Time::getMillisecondCounter();
        if (now - lastPushMs_ > 60 && onTrim) {          // throttle: rebuilding the
            lastPushMs_ = now;                            // cascade 60x/s is waste
            onTrim (drag_, trim);
        }
    }

    void mouseUp (const juce::MouseEvent&) override {
        if (drag_ >= 0 && onTrim && drag_ < int (data_.trims.size()))
            onTrim (drag_, data_.trims[size_t (drag_)]);
        drag_ = -1;
    }

private:
    // ---- geometry ---------------------------------------------------------
    static constexpr double kFmin = 40.0, kFmax = 16000.0;
    // +-30 dB, symmetric: the take's low end can sit 25 dB over its own 1 kHz, and a
    // +18 ceiling drew the whole bass half of a boomy vocal as a line pinned to the
    // top border, which reads as a broken meter rather than as a loud low end.
    static constexpr double kDbMax = 30.0, kDbMin = -30.0;

    float xOf (double f) const {
        const double t = std::log (juce::jlimit (kFmin, kFmax, f) / kFmin) / std::log (kFmax / kFmin);
        return plot_.getX() + float (t) * plot_.getWidth();
    }
    float yOf (double db) const {
        const double t = (db - kDbMin) / (kDbMax - kDbMin);
        return plot_.getBottom() - float (t) * plot_.getHeight();
    }
    double dbAt (float y) const {
        const double t = (plot_.getBottom() - y) / plot_.getHeight();
        return kDbMin + t * (kDbMax - kDbMin);
    }
    double yToDb (float y) const { return dbAt (y); }

    double bandBaseGain (int i) const {
        return (i >= 0 && i < int (data_.bands.size())) ? data_.bands[size_t (i)].gainDb : 0.0;
    }
    double bandGainWithTrim (int i) const {
        const double t = (i < int (data_.trims.size())) ? data_.trims[size_t (i)] : 0.0;
        return juce::jlimit (-18.0, 18.0, bandBaseGain (i) + t);
    }

    int hitHandle (juce::Point<float> p) const {
        for (int i = 0; i < int (data_.bands.size()); ++i) {
            const auto c = juce::Point<float> (xOf (data_.bands[size_t (i)].f0), yOf (bandGainWithTrim (i)));
            if (c.getDistanceFrom (p) < 14.0f) return i;
        }
        return -1;
    }

    // ---- layers -----------------------------------------------------------
    void drawGrid (juce::Graphics& g) {
        // the render's grid is nearly invisible: it is there to be found, not to be
        // read.  At 0.55 the eight decade lines were the loudest thing in the well.
        // Set before *every* line, not once above the loop: a label between two lines
        // leaves the Graphics colour at what the label asked for.
        const double ticks[] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
        for (double f : ticks) {
            const float x = xOf (f);
            g.setColour (Palette::line().withAlpha (0.10f));
            g.drawVerticalLine (int (x), plot_.getY(), plot_.getBottom());
            label (g, f >= 1000 ? juce::String (f / 1000.0, 0) + "k" : juce::String (int (f)),
                   { int (x) - 20, int (plot_.getBottom()) + 2, 40, 18 },
                   Palette::muted(), 17.0f, juce::Justification::centred);
        }
        for (int db = int (kDbMin); db <= int (kDbMax); db += 6) {
            const float y = yOf (double (db));
            g.setColour (Palette::line().withAlpha (db == 0 ? 0.18f : 0.09f));
            g.drawHorizontalLine (int (y), plot_.getX(), plot_.getRight());
            label (g, (db > 0 ? "+" : "") + juce::String (db),
                   { int (plot_.getX()) - 42, int (y) - 9, 36, 18 },
                   Palette::muted(), 15.0f, juce::Justification::centredRight);
        }
    }

    void drawEmpty (juce::Graphics& g, juce::Rectangle<float> area) {
        // Two lines, centred as a block.  They used to be drawn at the same y with
        // a 24 px trim that the label's own justification ignored, so the Arabic
        // and the English sat on top of each other in the middle of an empty plot.
        const float blockTop = area.getCentreY() - 22.0f;
        label (g, "NO MEASUREMENT YET - PLAY THE TAKE FROM THE TOP",
               juce::Rectangle<int> (int (area.getX()), int (blockTop),
                                     int (area.getWidth()), 24),
               Palette::muted(), 17.0f, juce::Justification::centred);
        label (g, "the meter fills as it plays; nothing is applied before it settles",
               juce::Rectangle<int> (int (area.getX()), int (blockTop) + 26,
                                     int (area.getWidth()), 20),
               Palette::muted().withAlpha (0.85f), 15.0f, juce::Justification::centred);
    }

    void drawCorridor (juce::Graphics& g) {
        // +-1 sigma of the engineer's own 15 mixes, in the envelope domain: the band
        // the standard itself lives in.  Only where the corpus defines the curve.
        juce::Path upper, lower;
        bool started = false;
        for (int i = 0; i <= 300; ++i) {
            const double f = kFmin * std::pow (kFmax / kFmin, i / 300.0);
            if (f < 100.0 || ! aeq::EnvTargetCurve::definedAt (f)) continue;
            const double mid = aeq::EnvTargetCurve::at (f);
            const double sd = juce::jlimit (0.2, 8.0, aeq::EnvTargetCurve::sdAt (f));
            const float x = xOf (f);
            if (! started) {
                upper.startNewSubPath (x, yOf (mid + sd));
                lower.startNewSubPath (x, yOf (mid - sd));
                started = true;
            } else {
                upper.lineTo (x, yOf (mid + sd));
                lower.lineTo (x, yOf (mid - sd));
            }
        }
        if (! started) return;
        // close the shape: forward along the upper edge, back along the lower one
        juce::Path band = upper;
        for (int i = 300; i >= 0; --i) {
            const double f = kFmin * std::pow (kFmax / kFmin, i / 300.0);
            if (f < 100.0 || ! aeq::EnvTargetCurve::definedAt (f)) continue;
            const double mid = aeq::EnvTargetCurve::at (f);
            const double sd = juce::jlimit (0.2, 8.0, aeq::EnvTargetCurve::sdAt (f));
            band.lineTo (xOf (f), yOf (mid - sd));
        }
        band.closeSubPath();
        g.setColour (Palette::standard().withAlpha (0.09f));
        g.fillPath (band);
        g.setColour (Palette::standard().withAlpha (0.22f));
        g.strokePath (band, juce::PathStrokeType (1.0f));
    }

    void drawTarget (juce::Graphics& g) {
        juce::Path p;
        bool started = false;
        for (int i = 0; i <= 300; ++i) {
            const double f = kFmin * std::pow (kFmax / kFmin, i / 300.0);
            if (f < 100.0 || ! aeq::EnvTargetCurve::definedAt (f)) continue;
            const float x = xOf (f), y = yOf (aeq::EnvTargetCurve::at (f));
            if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
        }
        g.setColour (Palette::standard().withAlpha (0.9f));
        g.strokePath (p, juce::PathStrokeType (1.8f));
    }

    // The spectrum the user is watching: the 120 ms moving average (thick, accent)
    // with the mean of the whole take behind it (thin) and the peak hold on top.
    // Display smoothing, and only display.
    //
    // The measured mean arrives per band edge, so two neighbouring points can differ by
    // 10 dB when a band boundary lands on a formant.  Drawn raw that is a staircase with
    // vertical walls - the picture the user called primitive - while the numbers on the
    // chips and in the report are correct and stay untouched.  A +-2 point mean over a
    // log-spaced series is about a sixth of an octave, which is the width every analyser
    // in this market shows.  Silent bins (-119) are carried through, not averaged in.
    std::vector<double> displaySmooth (const std::vector<double>& v, int halfWidth = 2) const {
        if (v.size() < 3 || halfWidth <= 0) return v;
        std::vector<double> out (v.size(), -119.0);
        for (size_t i = 0; i < v.size(); ++i) {
            if (v[i] <= -119.0) continue;
            double sum = 0.0;
            int n = 0;
            const int lo = int (i) - halfWidth, hi = int (i) + halfWidth;
            for (int j = lo; j <= hi; ++j) {
                if (j < 0 || j >= int (v.size())) continue;
                if (v[size_t (j)] <= -119.0) continue;
                sum += v[size_t (j)];
                ++n;
            }
            if (n > 0) out[i] = sum / double (n);
        }
        return out;
    }

    void drawMeasured (juce::Graphics& g) {
        const auto& m = data_.meas;
        const auto& rawLive = data_.liveDb.size() == m.freqs.size() ? data_.liveDb : m.bandDb;
        if (rawLive.empty() || m.freqs.empty()) return;
        const std::vector<double> live = displaySmooth (rawLive);
        const std::vector<double> peak = displaySmooth (data_.peakDb);
        const std::vector<double> bandMean = displaySmooth (m.bandDb);

        auto reference = [&] (const std::vector<double>& v) {
            double ref = 0.0; int n = 0;
            for (size_t i = 0; i < m.freqs.size() && i < v.size(); ++i)
                if (m.freqs[i] >= 900 && m.freqs[i] < 1150) { ref += v[i]; ++n; }
            return n ? ref / n : 0.0;
        };
        // The curve, drawn honestly at its own scale.
        //
        // It used to be clamped into the plot: every point outside the window was pushed
        // to the edge, so a take whose level fell 30 dB below its own 1 kHz was drawn as a
        // *flat line along the bottom of the graph* - the outside review of 1.2.80 read
        // that, correctly, as "the curve is clipped and the user will think the
        // measurement is -30 dB there".  The flat line was the clamp, not the data.
        //
        // Now a point inside the window is a solid line, and a point outside it lets the
        // line leave the plot (dashed, under the plot's clip region): the one convention
        // that cannot be mistaken for a measurement, because it visibly continues
        // somewhere else.  When anything is off the window the plot also says so in its
        // own corner with the real number, so the reading exists where the curve does not.
        struct Curves { juce::Path inWindow, offScale; };
        auto pathOf = [&] (const std::vector<double>& v, double ref, bool skipSilent) {
            Curves c;
            bool startedSolid = false, startedOff = false;
            // Where the previous point was drawn (x in pixels, rel in the window's own dB)
            // and which side of the edge it sat on, so the segment that *crosses* the edge
            // can be split at the edge itself: the solid curve ends exactly where the dashed
            // one starts, instead of the two runs being joined by a step one pixel apart.
            float  prevX   = 0.0f;
            double prevRel = 0.0;
            auto   prevEdge = aeq::ui::layout::Edge::In;
            bool   hasPrev = false;
            for (size_t i = 0; i < m.freqs.size() && i < v.size(); ++i) {
                const double f = m.freqs[i];
                if (f < kFmin || f > kFmax) continue;
                if (skipSilent && v[i] <= -119.0) {
                    startedSolid = startedOff = false;
                    hasPrev = false;                 // silence ends the line, not joins it
                    continue;
                }
                const double rel = v[i] - ref;
                const auto edge = aeq::ui::layout::edgeOf (rel, kDbMin, kDbMax);
                // a point off the window sits just outside it, so the line leaves the plot
                // instead of lying along its edge
                const double shown = edge == aeq::ui::layout::Edge::Above ? kDbMax + 1.0
                                   : edge == aeq::ui::layout::Edge::Below ? kDbMin - 1.0 : rel;
                const float x = xOf (f), y = yOf (shown);

                // ---- the segment from the previous point to this one ----------------
                // Where it crosses an edge is `crossOf`'s decision, in ui/Layout.h, so the
                // gate asserts the arithmetic the panel draws with rather than a copy of it.
                // A segment that spans the whole window (below -> above in one step, which
                // a notch does between adjacent bins) gets a solid span across the plot,
                // not a gap, and not a line ruled through the ruler.
                if (hasPrev && prevEdge != edge) {
                    const auto cx = aeq::ui::layout::crossOf (prevRel, rel, kDbMin, kDbMax);
                    const auto px = [&] (double t) { return prevX + float (t) * (x - prevX); };
                    const auto py = [&] (double t) { return yOf (prevRel + t * (rel - prevRel)); };
                    if (cx.spansBoth) {
                        c.offScale.lineTo (px (cx.tTop), py (cx.tTop));
                        c.inWindow.startNewSubPath (px (cx.tTop), py (cx.tTop));
                        c.inWindow.lineTo (px (cx.tBot), py (cx.tBot));
                        c.offScale.startNewSubPath (px (cx.tBot), py (cx.tBot));
                        startedSolid = startedOff = true;
                    } else if (cx.leaves) {
                        c.inWindow.lineTo (px (cx.tLeave), py (cx.tLeave));
                        c.offScale.startNewSubPath (px (cx.tLeave), py (cx.tLeave));
                        startedSolid = false; startedOff = true;
                    } else if (cx.enters) {
                        c.offScale.lineTo (px (cx.tEnter), py (cx.tEnter));
                        c.inWindow.startNewSubPath (px (cx.tEnter), py (cx.tEnter));
                        startedSolid = true; startedOff = false;
                    }
                }

                if (edge == aeq::ui::layout::Edge::In) {
                    if (! startedSolid) { c.inWindow.startNewSubPath (x, y); startedSolid = true; }
                    else                  c.inWindow.lineTo (x, y);
                    startedOff = false;
                } else {
                    if (! startedOff) { c.offScale.startNewSubPath (x, y); startedOff = true; }
                    else                c.offScale.lineTo (x, y);
                    startedSolid = false;
                }
                prevX = x; prevRel = rel; prevEdge = edge; hasPrev = true;
            }
            return c;
        };

        // one place that draws a curve, so the solid part and the off-scale part can never
        // disagree about colour, width or clip
        const auto stroke = [&] (const Curves& c, juce::Colour col, float width) {
            g.setColour (col);
            g.strokePath (c.inWindow, juce::PathStrokeType (width));
            if (! c.offScale.isEmpty()) {
                // createDashedStroke writes into its first argument and reads its second,
                // so it cannot be handed the same path twice - MSVC says C2664, and the
                // local binaries never compile this file (it needs JUCE).
                const float dashes[] = { 3.0f, 4.0f };
                juce::Path dashed;
                juce::PathStrokeType (width - 0.3f).createDashedStroke (
                    dashed, c.offScale, dashes, 2);
                g.strokePath (dashed, juce::PathStrokeType (width - 0.3f));
            }
        };

        if (! m.bandDb.empty()) {                       // the settled mean of the take
            stroke (pathOf (bandMean, reference (bandMean), true),
                    Palette::text().withAlpha (0.22f), 1.0f);
        }
        if (data_.peakDb.size() == m.freqs.size()) {    // peak hold, falling 18 dB/s
            stroke (pathOf (peak, reference (live), true),
                    Palette::accent2().withAlpha (0.28f), 1.0f);
        }
        // the body under the curve: the render shows the take as an area, and a bare
        // (this fill *does* clamp to the window, deliberately and unlike the curve: it is an
        // area, not a measurement, and an area that left the plot would paint over the
        // ruler.  The line above it is where the honesty lives.)
        // line on a dark well reads as a wire rather than as the voice
        {
            juce::Path body;
            bool started = false;
            const double ref = reference (live);
            for (size_t i = 0; i < m.freqs.size() && i < live.size(); ++i) {
                const double f = m.freqs[i];
                if (f < kFmin || f > kFmax || live[i] <= -119.0) { continue; }
                const float x = xOf (f), y = yOf (juce::jlimit (kDbMin, kDbMax, live[i] - ref));
                if (! started) { body.startNewSubPath (x, plot_.getBottom()); started = true; }
                body.lineTo (x, y);
            }
            if (started) {
                body.lineTo (plot_.getRight(), plot_.getBottom());
                body.closeSubPath();
                juce::ColourGradient fill (Palette::accent2().withAlpha (0.26f), 0.0f, plot_.getY(),
                                           Palette::accent2().withAlpha (0.02f), 0.0f,
                                           plot_.getBottom(), false);
                g.setGradientFill (fill);
                g.fillPath (body);
            }
        }

        stroke (pathOf (live, reference (live), true), Palette::accent2(), 1.8f);
        // and the honest note in the corner when part of the take is off the window:
        // the curve visibly leaves the plot, and this says by how much, so the flat line
        // that used to imply "the measurement is -30 dB here" cannot come back.
        {
            const double ref = reference (live);
            std::vector<double> rel (live.size(), 0.0);
            for (size_t i = 0; i < live.size() && i < rel.size(); ++i) rel[i] = live[i] - ref;
            const auto fit = aeq::ui::layout::curveFit (rel, kDbMin, kDbMax);
            // The frequencies are measured because the note has to be *true*: the 1.2.84
            // render says "below -30 dB: 13 bands" with 13 bands of 1/12-octave above 20 Hz
            // - that is 1.5 kHz to 20 kHz, every band the take has up there, and a line that
            // describes 13 near-identical readings as 13 separate faults reads like a bug.
            // "1.6 k and up" is the same fact in the form the user needs.
            if (fit.clipped() && plot_.getWidth() > 300.0f) {
                const bool belowMostly = fit.below >= fit.above;
                const double from = aeq::ui::layout::firstOffScaleHz (m.freqs, rel, kDbMin, kDbMax,
                                                                     belowMostly);
                const auto hz = [] (double f) {
                    return f >= 1000.0 ? juce::String (f / 1000.0, 1) + "k" : juce::String (int (std::lround (f)));
                };
                const auto text = belowMostly
                    ? juce::String ("below -30 dB from ") + hz (from)
                    : juce::String ("above +30 dB from ") + hz (from);
                // Above the tick row, on its own plate: at plot_.getBottom() - 18 it sat in
                // the same 14 px band as the "5k" and "10k" tick labels (they are drawn just
                // inside the floor), so the sentence ran through the ruler it describes.
                // The plate is the same one the low cut's chip uses, for the same reason:
                // this line crosses the curve it is talking about.
                const juce::Rectangle<float> box (plot_.getRight() - 196.0f,
                                                   plot_.getBottom() - (aeq::ui::layout::kOffScaleNoteBand.top()), 188.0f,
                                                   aeq::ui::layout::kOffScaleNoteBand.height);
                g.setColour (Palette::panel().withAlpha (0.72f));
                g.fillRoundedRectangle (box, 4.0f);
                label (g, text, box.toNearestInt(), Palette::muted().withAlpha (0.9f),
                       12.0f, juce::Justification::centredRight, false);   // Rectangle<int>
            }
        }
    }

    void drawEnvelope (juce::Graphics& g) {
        const auto& m = data_.meas;
        if (m.envDb.empty()) return;
        const std::vector<double> env = displaySmooth (m.envDb, 3);
        double ref = 0.0;
        int n = 0;
        for (size_t i = 0; i < m.freqs.size() && i < env.size(); ++i)
            if (m.freqs[i] >= 900 && m.freqs[i] < 1150 && env[i] > -119) { ref += env[i]; ++n; }
        if (! n) return;
        ref /= n;

        juce::Path p;
        bool started = false;
        for (size_t i = 0; i < m.freqs.size() && i < env.size(); ++i) {
            if (env[i] <= -119) { started = false; continue; }
            const double f = m.freqs[i];
            if (f < kFmin || f > kFmax) continue;
            const float x = xOf (f), y = yOf (juce::jlimit (kDbMin, kDbMax, env[i] - ref));
            if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
        }
        const float dashes[] = { 7.0f, 5.0f };
        juce::Path dashed;
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, p, dashes, 2);
        g.setColour (Palette::accent().withAlpha (0.6f));
        g.strokePath (dashed, juce::PathStrokeType (1.2f));
    }

    void drawCorrection (juce::Graphics& g) {
        if (data_.bands.empty()) return;
        // The band edges of a shelf move with the sample rate, so a curve drawn at 48 kHz
        // in a 44.1 kHz session is a different curve - by a couple of dB at the top, which
        // is exactly where the panel is claiming something.  It comes from the host now.
        const double fs = data_.sampleRate > 8000.0 ? data_.sampleRate : 48000.0;
        // One vector of trims, then the tested sum: bands + the low cut, in that order and
        // in one place (DecisionCurve.h).  The drawing and the test now run the same code.
        std::vector<double> trims (data_.bands.size(), 0.0);
        for (size_t b = 0; b < data_.bands.size(); ++b)
            trims[b] = (b < data_.trims.size()) ? data_.trims[b] : 0.0;
        juce::Path p, fillDown;
        bool started = false;
        for (int i = 0; i <= 300; ++i) {
            const double f = kFmin * std::pow (kFmax / kFmin, i / 300.0);
            const double db = aeq::ui::decisionDb (data_.bands, trims, data_.hpfHz, f, fs);
            const float x = xOf (f), y = yOf (juce::jlimit (kDbMin, kDbMax, db));
            if (! started) { p.startNewSubPath (x, y); fillDown.startNewSubPath (x, yOf (0.0)); fillDown.lineTo (x, y); started = true; }
            else { p.lineTo (x, y); fillDown.lineTo (x, y); }
        }
        fillDown.lineTo (xOf (kFmax), yOf (0.0));
        fillDown.closeSubPath();
        g.setColour (Palette::accent().withAlpha (0.13f));
        g.fillPath (fillDown);
        // the glow is the same path stroked twice: JUCE has no cheap blur, and at this
        // size two passes are indistinguishable from one at 40 % alpha
        g.setColour (Palette::accent().withAlpha (0.16f));
        g.strokePath (p, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
        g.setColour (Palette::accent().withAlpha (0.30f));
        g.strokePath (p, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
        g.setColour (Palette::accent());
        g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
    }

    // Two verticals the picture owes the reader, because without them a line that starts
    // in the middle of the plot looks like a mistake rather than like a measurement:
    //
    //   the reference's lower bound   EnvTargetCurve is defined from 100 Hz up.  The white
    //                                 line therefore begins there, and the 40-100 Hz gap is
    //                                 labelled instead of left blank.
    //   the low cut                   the section that acts *in* that gap, at its own Hz.
    void drawDomainMarks (juce::Graphics& g) {
        // ---- the reference's lower bound -------------------------------------------
        if (aeq::EnvTargetCurve::definedAt (kRefFmin + 1.0)) {
            const float x = xOf (kRefFmin);
            for (float y = plot_.getY(); y < plot_.getBottom(); y += 9.0f)
                g.setColour (Palette::standard().withAlpha (0.16f)),
                g.drawVerticalLine (int (x), y, std::min (y + 5.0f, plot_.getBottom()));
            // the label lives in the gap it explains, not under the curve it belongs to
            // 20 px of air above the floor for the markers' note (see drawMarkers), or this
            // sentence and that one are drawn through each other - which the 1.2.84 render
            // shows: "REFERENCE / FROM 100 Hz" and "Boom Hz 285" in the same two lines.
            const auto gap = juce::Rectangle<float> (plot_.getX() + 6.0f, plot_.getBottom() - (aeq::ui::layout::kRefNoteBand.top()),
                                                     x - plot_.getX() - 12.0f,
                                                     aeq::ui::layout::kRefNoteBand.height);
            if (gap.getWidth() > 60.0f) {
                // backed with the panel's own colour: this label sits over the fill of the
                // decision curve once the low cut is drawn, and grey on pink is not a
                // sentence anyone can read
                const auto box = gap.withHeight (32.0f);
                g.setColour (Palette::panel().withAlpha (0.72f));
                g.fillRoundedRectangle (box, 4.0f);
                label (g, "REFERENCE", gap.withHeight (16.0f).toNearestInt(),
                       Palette::standard(), 14.0f);
                label (g, "FROM 100 Hz", gap.withTop (gap.getY() + 15.0f).withHeight (16.0f).toNearestInt(),
                       Palette::muted().withAlpha (0.9f), 14.0f);
            }
        }

        // ---- the low cut -------------------------------------------------------------
        if (data_.hpfHz > 0.0 && data_.hpfHz > kFmin) {
            const float x = xOf (data_.hpfHz);
            g.setColour (Palette::accent().withAlpha (0.35f));
            g.drawVerticalLine (int (x), plot_.getY(), plot_.getBottom());
            const auto text = "LOW CUT " + juce::String (int (std::lround (data_.hpfHz))) + " Hz";
            const float w = aeq::ui::measure (text, 14.0f) + 14.0f;
            const auto box = juce::Rectangle<float> (std::min (x + 6.0f, plot_.getRight() - w),
                                                     plot_.getY() + 4.0f, w, 18.0f);
            g.setColour (Palette::panel().withAlpha (0.85f));
            g.fillRoundedRectangle (box, 4.0f);
            label (g, text, box.toNearestInt(), Palette::accentHi(), 14.0f, juce::Justification::centred);
        }
    }

    // The markers are the panel's *decisions* at their own frequencies, and a line with no
    // name is not a decision the user can read - it is a red stripe they have to guess at.
    // (The outside review of 1.2.80 counted "four red vertical lines above the graph with
    // no name and no legend entry": that was this loop, drawn to the full height of the
    // plot and labelled nothing.)
    //
    // So: only actions that place a band are marked, they stop above the handles so the
    // graph's own curve stays readable, the top marker row carries one legend entry
    // ("problem"), and the worst marker names its frequency and its action in the plot's
    // own margin - the same words the band card uses.
    void drawMarkers (juce::Graphics& g) {
        const auto* worst = (const aeq::Problem*) nullptr;
        for (const auto& pr : data_.problems) {
            if (pr.action == aeq::Action::None) continue;      // near-misses: no marker
            const bool warn = pr.action == aeq::Action::WarnOnly;
            if (warn || pr.freq < 20.0) continue;
            // "seen, not corrected" gets its own marker: it is a frequency the plugin
            // heard and the committed curve does not fix, and drawing it as an ordinary
            // problem would say the opposite of what is true.
            const float x = xOf (pr.freq);
            const auto c = severityColour (pr.severity);
            g.setColour (c.withAlpha (0.16f));
            g.drawVerticalLine (int (x), plot_.getY() + 6.0f, plot_.getBottom() - 26.0f);
            g.setColour (c);
            g.fillEllipse (x - 2.5f, plot_.getY() + 6.0f, 5.0f, 5.0f);
            // A problem that was seen and NOT corrected outranks one that was: it is the
            // only marker on this plot that means "look at this yourself".
            const bool prUnfixed = pr.action == aeq::Action::SeenNotCorrected;
            const bool worstUnfixed = worst != nullptr && worst->action == aeq::Action::SeenNotCorrected;
            if (worst == nullptr || (prUnfixed && ! worstUnfixed)
                || (prUnfixed == worstUnfixed && pr.severity > worst->severity))
                worst = &pr;
        }
        if (worst != nullptr && plot_.getWidth() > 360.0f) {
            // One string from one place: ProblemDetector.h::markerCaption.  The first
            // version built it here as `num (freq, 0, 3) + " Hz  " + name`, and `num`
            // left-pads its number with spaces to keep a column width - so the render read
            // "Hz Boom 285", with the number's own padding between it and its unit.
            //
            // And a Latin name when there is one: the note is one number and one name, and
            // an Arabic name beside a Hz figure gets bidi-ordered around it.  The Arabic
            // belongs in the report card, where the whole line is Arabic.
            const auto text = aeq::ui::u8 (
                aeq::markerCaption (worst->freq, worst->id, worst->labelAr, worst->action).c_str());
            // The floor of the plot, below every label the graph draws for itself.  The
            // three notes share the well by height, not by luck: the low cut's chip is at the
            // top, the reference's note starts 56 px up, the off-scale note sits 34 px up on
            // its own plate, and this line owns the bottom 20 px.
            const float w = juce::jmin (220.0f, plot_.getWidth() * 0.4f);
            const juce::Rectangle<float> box (plot_.getX() + 8.0f,
                                               plot_.getBottom() - (aeq::ui::layout::kMarkerNoteBand.top()), w,
                                               aeq::ui::layout::kMarkerNoteBand.height);
            label (g, text, box.toNearestInt(), severityColour (worst->severity).withAlpha (0.9f),
                   13.0f, juce::Justification::centredLeft, false);
        }
    }

    void drawHandles (juce::Graphics& g) {
        for (int i = 0; i < int (data_.bands.size()); ++i) {
            const auto& b = data_.bands[size_t (i)];
            const float x = xOf (b.f0), y = yOf (bandGainWithTrim (i));
            const bool active = (i == hoverHandle_ || i == drag_);
            const float rad = active ? 8.5f : 6.5f;
            g.setColour (Palette::panel().withAlpha (0.95f));
            g.fillEllipse (x - rad, y - rad, rad * 2, rad * 2);
            g.setColour (Palette::accent());
            g.drawEllipse (x - rad, y - rad, rad * 2, rad * 2, active ? 2.4f : 1.6f);
            if (active) {
                const auto text = juce::String (int (b.f0)) + " Hz   Q " + juce::String (b.q, 1)
                                + "   " + (bandGainWithTrim (i) >= 0 ? "+" : "")
                                + juce::String (bandGainWithTrim (i), 1) + " dB";
                const juce::Rectangle<float> box (x + 12.0f, y - 30.0f, 250.0f, 26.0f);
                g.setColour (Palette::panelHi());
                g.fillRoundedRectangle (box, 6.0f);
                g.setColour (Palette::line());
                g.drawRoundedRectangle (box, 6.0f, 1.0f);
                label (g, text, box.toNearestInt(), Palette::text(), 15.0f,
                       juce::Justification::centred, false);
            }
        }
    }

    // The plot's own scale, exposed so a test can ask the question the review asked:
    // does anything the graph draws leave the box it is drawn in?  It is one function
    // and not a constant in the paint code, so the answer cannot drift from the drawing.
    static constexpr double dbMin() { return kDbMin; }
    static constexpr double dbMax() { return kDbMax; }
    // ... and the question itself, in ui/Layout.h where the other geometry lives:
    // how much of this curve is inside the window, and how much is off it in each
    // direction.  A curve that is half off the bottom is not an error - it is a fact
    // about the take that the drawing has to *say* rather than clamp to a flat line.
    static aeq::ui::layout::CurveFit curveFit (const std::vector<double>& relativeDb) {
        return aeq::ui::layout::curveFit (relativeDb, kDbMin, kDbMax);
    }

    void drawLegend (juce::Graphics& g, juce::Rectangle<float> r) {
        struct Item { juce::Colour c; juce::String ar; const char* en; };
        const Item items[] = {
            { Palette::standard(), "standard",  "standard" },
            { Palette::accent2(),  "your take", "your take" },
            { Palette::accent(),   "correction", "correction" },
            // The vertical marker lines are drawn in the panel and used to appear in no
            // legend at all, which is how four red stripes above the graph became a
            // mystery instead of a reading.  A marker is not a fourth curve: it is where
            // the detector wants a band, so it is named for what it is.
            { severityColour (0.8), "problem", "problem" },
        };
        float x = r.getX() + 16.0f;
        for (const auto& it : items) {
            g.setColour (it.c);
            g.fillRoundedRectangle (x, r.getCentreY() - 1.5f, 14.0f, 3.0f, 1.5f);
            x += 20.0f;
            // through the shaping path: this text is Arabic, and g.drawText with a
            // system font is what turned it into boxes
            const auto txt = it.ar + "  ";
            aeq::ui::draw (g, txt, juce::Rectangle<float> (x, r.getY(), 80.0f, r.getHeight()),
                           juce::Justification::centredLeft, 15.0f, Palette::muted());
            x += aeq::ui::measure (txt, 15.0f) + 8.0f;
        }
        // the corridor earns its own entry: it is the answer to "why no action?".
        // It is placed from the legend's own cursor now, not from a fixed 250 px off the
        // right edge - with the fourth entry the old constants met in the middle.
        const float sx = std::max (x + 8.0f, r.getRight() - 250.0f);
        g.setColour (Palette::standard().withAlpha (0.22f));
        g.fillRoundedRectangle (sx, r.getCentreY() - 6.0f, 18.0f, 12.0f, 3.0f);
        label (g, "engineer's range (1 sd)", { int (sx) + 26, int (r.getY()), 230, int (r.getHeight()) },
               Palette::muted(), 15.0f);
    }

    void drawHover (juce::Graphics& g) {
        if (hoverPos_.x < plot_.getX() || hoverPos_.x > plot_.getRight()
            || hoverPos_.y < plot_.getY() || hoverPos_.y > plot_.getBottom())
            return;
        const double t = (hoverPos_.x - plot_.getX()) / plot_.getWidth();
        const double f = kFmin * std::pow (kFmax / kFmin, t);
        g.setColour (Palette::muted().withAlpha (0.25f));
        g.drawVerticalLine (int (hoverPos_.x), plot_.getY(), plot_.getBottom());
        const auto text = f >= 1000.0 ? juce::String (f / 1000.0, 2) + " kHz"
                                      : juce::String (int (f)) + " Hz";
        const juce::Rectangle<float> box (hoverPos_.x + 8.0f,
                                          plot_.getY() + 4.0f, 74.0f, 18.0f);
        g.setColour (Palette::panelHi());
        g.fillRoundedRectangle (box, 4.0f);
        label (g, text, box.toNearestInt(), Palette::text(), 15.0f, juce::Justification::centred);
    }

    bool embedded_ = false;
    Data data_;
    juce::Rectangle<float> plot_;
    int hoverHandle_ = -1, drag_ = -1;
    double dragStartTrim_ = 0.0, trimAtStart_ = 0.0, dragOriginDb_ = 0.0;
    juce::Point<float> hoverPos_ { -1.0f, -1.0f };
    juce::uint32 lastPushMs_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveView)
};

} // namespace aeq::ui
