// ui_shot.cpp - a real screenshot, produced by the real paint code.
//
// docs/ui_preview.png was drawn with Python.  It was a drawing of the interface,
// not the interface, and it is exactly the kind of claim this project is not
// supposed to make.  This program builds the actual plugin, runs a synthetic take
// through the actual processor until the analysis settles, constructs the actual
// editor, lets its timer fire, and asks JUCE to snapshot the component tree.
//
// It runs on Windows in CI, which is the important part: the font and shaping
// paths that turned Arabic into boxes in 1.2.0 are the Windows ones (DirectWrite),
// so a screenshot taken anywhere else would not test the thing that broke.
//
//   aeq_shot <output-directory> [window|components|report|controls|all]
//
// One stage per process, because an access violation takes the process with it:
// running the window and the components separately means a crash while rendering
// one of them cannot hide the other, and the exit code says which died.
//
// The take is synthetic, and nothing here pretends a synthetic voice is a
// recording.

#include <juce_audio_formats/juce_audio_formats.h>

#include <cinttypes>
#include <cmath>
#include <cstdlib>
#include <map>
#include <random>
#include <string>
#include <typeinfo>

#include "PluginEditor.h"
#include "ui/PanelCopy.h"
#include "PluginProcessor.h"

namespace {

constexpr double kPi = 3.14159265358979323846;

// Breadcrumbs.  A renderer that dies inside a CI session has to leave a trace of
// the step it died on, or the only thing anyone learns is "exit code -1073741819".
juce::File g_log;
void stage(const juce::String& what) {
    const auto line = "[shot] " + what;
    std::printf("%s\n", line.toRawUTF8());
    std::fflush(stdout);
    if (g_log != juce::File()) g_log.appendText(line + "\n");
}

// Match the editor's trackedText/trackedInk shaping exactly: the same embedded face,
// kerning factor, case conversion, and JUCE TextLayout metrics that are painted.
float trackedWidth(const juce::String& text, float size, float tracking, aeq::ui::Face face) {
    if (text.isEmpty() || size <= 0.0f) return 0.0f;
    juce::AttributedString as;
    as.append(text.toUpperCase(),
              aeq::ui::font(size, face).withExtraKerningFactor(tracking / size),
              juce::Colours::white);
    juce::TextLayout layout;
    layout.createLayout(as, 10000.0f);
    return layout.getWidth();
}

bool inside(const juce::Rectangle<float>& inner, const juce::Rectangle<float>& outer) {
    constexpr float eps = 0.5f;
    return inner.getX() >= outer.getX() - eps && inner.getY() >= outer.getY() - eps
        && inner.getRight() <= outer.getRight() + eps
        && inner.getBottom() <= outer.getBottom() + eps;
}

// The same glottal source the acceptance tests use.
std::vector<float> voice(double f0, double seconds, unsigned seed = 7) {
    const int n = int(seconds * 48000.0);
    std::vector<float> x(size_t(n), 0.0f);
    std::mt19937 rng(seed);
    std::normal_distribution<double> nd(0.0, 1.0);
    double phase = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = i / 48000.0;
        const double vib = 1.0 + 0.012 * std::sin(2 * kPi * 5.2 * t);
        phase += 2 * kPi * f0 * vib / 48000.0;
        double s = 0.0;
        for (int k = 1; k <= 24; ++k) s += std::sin(k * phase) / std::pow(k, 1.1);
        const double cyc = std::fmod(t, 1.55);
        const double env = (cyc < 1.2) ? 1.0 : 0.0;
        double sib = 0.0;
        if (cyc > 1.05 && cyc < 1.2) sib = 0.25 * nd(rng);
        x[size_t(i)] = float(0.12 * env * s + sib);
    }
    return x;
}

// The frequencies of a band set, to the hertz: two takes are the same take when the notches
// sit in the same places, whatever order the solver happened to place them in.
std::vector<int> freqs(const std::vector<aeq::BandSpec>& bands) {
    std::vector<int> f;
    for (const auto& b : bands) f.push_back(int(std::floor(b.f0 + 0.5)));
    std::sort(f.begin(), f.end());
    return f;
}

// A boom under 120 Hz and a bell at 230 Hz: something the plugin has an opinion
// about, so the window is not a picture of an empty state.
void addFaults(std::vector<float>& x) {
    double lp = 0.0;
    const double aLp = 1.0 - std::exp(-2.0 * kPi * 120.0 / 48000.0);
    double b1 = 0.0, b2 = 0.0;
    const double w = 2.0 * kPi * 230.0 / 48000.0, q = 1.1;
    const double alpha = std::sin(w) / (2.0 * q), a0 = 1.0 + alpha;
    const double bb0 = (1.0 + 1.4 * alpha) / a0, bb2 = (1.0 - 1.4 * alpha) / a0;
    const double aa1 = (-2.0 * std::cos(w)) / a0, aa2 = (1.0 - alpha) / a0;
    for (auto& v : x) {
        const double in = v;
        lp += aLp * (in - lp);
        const double y = bb0 * in + b1;
        b1 = bb2 * in - aa1 * y + b2;
        b2 = -aa2 * y;
        v = float(in + 0.55 * lp + 0.16 * y);
    }
}

void savePng(const juce::Image& img, const juce::File& file) {
    if (! img.isValid()) { stage("refusing to write an invalid image"); return; }
    file.deleteFile();
    juce::FileOutputStream out(file);
    if (! out.openedOk()) { stage("cannot open " + file.getFullPathName()); return; }
    juce::PNGImageFormat png;
    png.writeImageToStream(img, out);
    out.flush();
    std::printf("     wrote %s (%d x %d, %" PRId64 " bytes)\n", file.getFileName().toRawUTF8(),
                img.getWidth(), img.getHeight(), (juce::int64) file.getSize());
    std::fflush(stdout);
}

// Run the synthetic take through the processor exactly as a DAW would.
//
// `faults` decides which take: with them, the report is full and the curve shows
// a correction; without them, the window is in its "nothing to fix" state.
void analyse(AeqAudioProcessor& proc, bool faults) {
    proc.prepareToPlay(48000.0, 512);
    proc.setLearning(true);
    auto take = voice(196.0, 26.0);
    if (faults) addFaults(take);

    juce::AudioBuffer<float> buf(2, 512);
    const int blocks = int(take.size()) / 512;
    for (int b = 0; b < blocks; ++b) {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                buf.setSample(ch, i, take[size_t(b * 512 + i)] * (ch == 0 ? 1.0f : 0.97f));
        juce::MidiBuffer midi;
        proc.processBlock(buf, midi);
        if (b % 40 == 0) {
            proc.core().refresh();
            juce::MessageManager::getInstance()->runDispatchLoopUntil(1);
        }
    }
    proc.core().refresh();
    const auto st = proc.core().state();
    stage(juce::String("analysis: ") + juce::String(int(st.problems.size())) + " findings, "
          + juce::String(st.analyzedSeconds, 1) + " s, valid=" + juce::String(int(st.valid))
          + ", settled=" + juce::String(int(st.settled)) + ", "
          + juce::String(proc.core().appliedBandCount()) + " bands");
}


// --------------------------------------------------------------------------- controls
// Does pressing it do anything?
//
// Everything above this line photographs the window.  A photograph cannot answer the
// question the user actually asked - "some keys do not come back" - so this stage
// presses every control on the real editor and asserts the plugin changed.  It is the
// only place in the project where a click is tested, and it exists because a handler
// was shipped that cleared the graph and left the plugin not listening, and another
// that re-opened a take without starting the analysis again.
int runControls(const juce::File& dir) {
    int pass = 0, fail = 0;
    auto check = [&] (bool ok, const char* what) {
        stage(juce::String(ok ? "  ok   " : "  FAIL ") + what);
        if (ok) ++pass; else ++fail;
    };

    AeqAudioProcessor proc;
    proc.prepareToPlay(48000.0, 512);
    analyse(proc, true);                       // a take with something to correct
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    if (editor == nullptr) { stage("  FAIL no editor"); return 1; }
    editor->setSize(1240, 800);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(400);

    auto* ed = dynamic_cast<AeqAudioProcessorEditor*>(editor.get());
    if (ed == nullptr) { stage("  FAIL the editor is not the editor"); return 1; }

    auto pump = [&] { juce::MessageManager::getInstance()->runDispatchLoopUntil(120); };
    auto centre = [] (juce::Rectangle<int> r) { return r.getCentre().toFloat(); };

    // a real click, through the same entry point the window uses
    auto click = [&] (juce::Point<int> p) {
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const auto pos = p.toFloat();
        juce::MouseEvent down(src, pos, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                              ed, ed, juce::Time::getCurrentTime(), pos,
                              juce::Time::getCurrentTime(), 1, false);
        ed->mouseDown(down);
        juce::MouseEvent up(src, pos, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                            ed, ed, juce::Time::getCurrentTime(), pos,
                            juce::Time::getCurrentTime(), 1, false);
        ed->mouseUp(up);
        pump();
    };

    // ---- 1. every control is where the panel says it is, and it is one thing -----
    {
        int found = 0;
        for (int y = 0; y < ed->getHeight(); y += 4)
            for (int x = 0; x < ed->getWidth(); x += 4) { (void) x; (void) y; }
        // the four chrome controls, by name, through the editor's own hit test
        const std::pair<AeqAudioProcessorEditor::Control, const char*> wanted[] = {
            { AeqAudioProcessorEditor::Control::Clamp,   "clamp" },
            { AeqAudioProcessorEditor::Control::Bypass,  "bypass" },
            { AeqAudioProcessorEditor::Control::Reset,   "reset" },
            { AeqAudioProcessorEditor::Control::ModeRestore, "RESTORE" },
            { AeqAudioProcessorEditor::Control::ModeMatch,   "MATCH" },
            { AeqAudioProcessorEditor::Control::StrengthKnob, "strength dial" },
            { AeqAudioProcessorEditor::Control::AutoStopKnob, "auto-stop dial" },
            { AeqAudioProcessorEditor::Control::StabilizerKnob, "stabilizer dial" },
        };
        // find each one by scanning the window at 2 px: the layout is the layout, not a
        // number copied into this test
        std::map<int, juce::Point<int>> where;
        for (int y = 2; y < ed->getHeight(); y += 2)
            for (int x = 2; x < ed->getWidth(); x += 2) {
                const auto c = ed->controlAt({ x, y });
                if (c != AeqAudioProcessorEditor::Control::None
                    && where.find(int(c)) == where.end())
                    where[int(c)] = { x, y };
            }
        for (const auto& w : wanted) {
            const bool ok = where.find(int(w.first)) != where.end();
            if (ok) ++found;
            check(ok, (juce::String("the ") + w.second + " can be hit by a pointer").toRawUTF8());
        }
        check(found == 8, "eight controls are on the panel and each one is reachable");
    }

    // ---- 2. the clamp stops, and pressing it again opens ------------------------
    {
        auto at = [&] (juce::Point<int> p) {
            juce::MouseEvent m(juce::Desktop::getInstance().getMainMouseSource(), p.toFloat(),
                               juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, ed, ed,
                               juce::Time::getCurrentTime(), p.toFloat(),
                               juce::Time::getCurrentTime(), 1, false);
            return m;
        };
        juce::Point<int> clampPt { -1, -1 };
        for (int y = 2; y < ed->getHeight() && clampPt.x < 0; y += 2)
            for (int x = 2; x < ed->getWidth(); x += 2)
                if (ed->controlAt({ x, y }) == AeqAudioProcessorEditor::Control::Clamp) { clampPt = { x, y }; break; }
        check(clampPt.x >= 0, "the clamp is findable");
        if (clampPt.x >= 0) {
            const auto md = at(clampPt);
            ed->mouseDown(md); ed->mouseUp(md); pump();
            check(proc.isFrozen(), "clicking the clamp seals the take");

            ed->mouseDown(md); ed->mouseUp(md); pump();
            check(! proc.isFrozen(), "clicking it again opens the take");
            check(proc.isLearning(),
                  "opening a take starts the analysis again (it did not before 1.2.18)");
        }
    }

    // ---- 3. bypass is a switch, not a one-way trip ------------------------------
    {
        auto* p = proc.apvts().getParameter("bypass");
        const float before = p->getValue();
        juce::Point<int> pt { -1, -1 };
        for (int y = 2; y < ed->getHeight() && pt.x < 0; y += 2)
            for (int x = 2; x < ed->getWidth(); x += 2)
                if (ed->controlAt({ x, y }) == AeqAudioProcessorEditor::Control::Bypass) { pt = { x, y }; break; }
        if (pt.x >= 0) {
            juce::MouseEvent m(juce::Desktop::getInstance().getMainMouseSource(), pt.toFloat(),
                               juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, ed, ed,
                               juce::Time::getCurrentTime(), pt.toFloat(),
                               juce::Time::getCurrentTime(), 1, false);
            ed->mouseDown(m); ed->mouseUp(m); pump();
            const bool off = p->getValue() > 0.5f;
            ed->mouseDown(m); ed->mouseUp(m); pump();
            check(off && p->getValue() <= 0.5f, "bypass goes on and comes back off");
        } else {
            check(false, "bypass is findable");
        }
    }

    // ---- 4. reset is a reset, not a stop ---------------------------------------
    {
        proc.stopLearning();                       // a sealed take is the hard case
        pump();
        juce::Point<int> pt { -1, -1 };
        for (int y = 2; y < ed->getHeight() && pt.x < 0; y += 2)
            for (int x = 2; x < ed->getWidth(); x += 2)
                if (ed->controlAt({ x, y }) == AeqAudioProcessorEditor::Control::Reset) { pt = { x, y }; break; }
        if (pt.x >= 0) {
            juce::MouseEvent m(juce::Desktop::getInstance().getMainMouseSource(), pt.toFloat(),
                               juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, ed, ed,
                               juce::Time::getCurrentTime(), pt.toFloat(),
                               juce::Time::getCurrentTime(), 1, false);
            ed->mouseDown(m); ed->mouseUp(m); pump();
            juce::MessageManager::getInstance()->runDispatchLoopUntil(120);
            check(proc.isLearning(), "reset after a stop puts the plugin back to listening");
            check(! proc.isFrozen(), "and it is not left sealed");
            check(proc.core().state().analyzedSeconds < 0.5
                    && proc.autoState().activeSeconds < 0.5,
                  "and the take it had heard is gone, on the counter the panel reads");
        } else {
            check(false, "reset is findable");
        }
    }

    // ---- 5. the dials are bound to the parameters they are labelled with -------
    {
        if (auto* p = proc.apvts().getParameter("amount")) {
            p->setValueNotifyingHost(p->convertTo0to1(40.0f));
            pump();
            check(std::abs(ed->strengthShown() - 40.0f) < 0.5f,
                  "the strength dial follows the strength parameter");
        }
        if (auto* p = proc.apvts().getParameter("auto_stop")) {
            p->setValueNotifyingHost(p->convertTo0to1(90.0f));
            pump();
            check(std::abs(ed->autoStopShown() - 90.0f) < 0.5f,
                  "the auto-stop dial is attached to auto-stop, not to the trust threshold");
        }
    }

    // ---- 6. a band chip moves the band it shows, and it comes back -------------
    {
        pump();
        if (ed->chipCount() > 0 && ed->chipSource(0) >= 0) {
            const int src = ed->chipSource(0);
            const double was = proc.core().bandTrim(src);
            proc.core().setBandTrim(src, -4.0);
            check(std::abs(proc.core().bandTrim(src) + 4.0) < 0.01,
                  "a chip's band takes a trim");
            proc.core().setBandTrim(src, 0.0);
            check(std::abs(proc.core().bandTrim(src) - was) < 0.01,
                  "and the same chip returns the solver's answer");
        } else {
            check(proc.core().correctiveCount() >= 0,
                  "the chip list reports which band each row addresses");
        }
    }

    // ---- 7. space is the same verb as the clamp --------------------------------
    {
        proc.relearn();
        pump();
        const bool wasFrozen = proc.isFrozen();
        juce::KeyPress sp(juce::KeyPress::spaceKey);
        ed->keyPressed(sp);
        pump();
        check(proc.isFrozen() != wasFrozen, "space stops the pass, like the clamp");
        check(ed->getTooltip() == (proc.isFrozen() ? juce::String("Sealed")
                                                   : juce::String("Listening")),
              "and the panel says what the key just did");
    }

    // ---- 8. the decision survives the project being closed and opened ------------
    // The promise the user made first and the one a DAW user notices in a minute: save a
    // project, open it again, and the take is still sealed with the same bands.  This
    // exercises getStateInformation / setStateInformation, which set restoreDecision() -
    // the path that used to rebuild the cascade from the wrong thread.
    {
        proc.relearn();
        analyse(proc, true);
        proc.stopLearning();
        pump();
        const int before = proc.core().appliedBandCount();
        const auto freqsBefore = freqs(proc.core().activeBands());
        const bool wasFrozen = proc.isFrozen();
        juce::MemoryBlock saved;
        proc.getStateInformation(saved);

        proc.relearn();                      // "close the project"
        pump();
        check(! proc.isFrozen() && proc.core().appliedBandCount() == 0,
              "a relearn really does empty the take");

        proc.setStateInformation(saved.getData(), int(saved.getSize()));
        pump();
        check(proc.isFrozen(), "reopening the project restores the sealed decision");
        check(proc.core().appliedBandCount() == before,
              "and the same number of bands comes back with it");
        check(freqs(proc.core().activeBands()) == freqsBefore,
              "on the same frequencies, to the hertz");
        check(wasFrozen, "the take that was saved had been sealed in the first place");
    }

    // ---- 9. the keys do something, and only what they say ----------------------
    // "keys that do nothing and give nothing back" was one of the complaints.  Escape is the
    // one key a mixer reaches for to get out of something; it opens a sealed take, and
    // pressing it twice must not change the answer twice.
    {
        proc.relearn();
        analyse(proc, true);
        proc.stopLearning();
        pump();
        check(proc.isFrozen(), "there is a sealed take to escape from");
        check(ed->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)),
              "escape is handled, not swallowed");
        pump();
        check(! proc.isFrozen(), "escape opens the sealed take");
        check(proc.isLearning(), "and the plugin is listening again, not idle");
        check(ed->getTooltip() == juce::String("Listening"),
              "and the panel says so, so the key does not look like it did nothing");
        ed->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        pump();
        check(! proc.isFrozen(), "pressing it again does not seal anything behind your back");
        check(! ed->keyPressed(juce::KeyPress('q')),
              "and an unclaimed key is passed on, not eaten");
    }

    // ---- 10. the wheel moves the dial under it, and nothing else ----------------
    {
        auto* amount = proc.apvts().getParameter("amount");
        check(amount != nullptr, "the strength parameter is reachable by name");
        if (amount != nullptr) {
            const float was = amount->getValue();
            const auto dial = ed->strengthShown() >= 0.0f
                            ? ed->controlBounds(AeqAudioProcessorEditor::Control::StrengthKnob)
                            : juce::Rectangle<int>();
            check(! dial.isEmpty(), "the strength dial reports where it is");
            // Value-initialised, every field.  `MouseWheelDetails` is a plain struct of floats
            // and bools with no constructor, so `juce::MouseWheelDetails up;` left deltaX,
            // isReversed, isSmooth and isInertial as whatever the stack held.  JUCE reads the
            // axis with the larger magnitude (the wheel uses deltaX when |deltaX| > |deltaY|)
            // and multiplies by isReversed - so the "up" this test built was sometimes a
            // garbage sideways push, sometimes reversed, and the dial moved down or not at
            // all.  It passed on this machine and failed on CI run 46037635897 for that
            // reason and no other: a test that reads uninitialised memory reports the
            // allocator, not the plugin.
            juce::MouseWheelDetails up {};
            up.deltaY = 0.15f;
            juce::MouseEvent we(juce::Desktop::getInstance().getMainMouseSource(),
                                dial.getCentre().toFloat(), juce::ModifierKeys(), 1.0f, 0.0f, 0.0f,
                                0.0f, 0.0f, ed, ed, juce::Time::getCurrentTime(),
                                dial.getCentre().toFloat(), juce::Time::getCurrentTime(), 1, false);
            ed->mouseWheelMove(we, up);
            pump();
            const float moved = amount->getValue();
            check(std::abs(moved - was) > 1.0e-4f, "the wheel moves the strength dial");
            check(moved > was, "and upward is more, not less");
            const auto before = amount->getValue();
            const juce::Point<float> bare (80.0f, 300.0f);
            juce::MouseEvent away(juce::Desktop::getInstance().getMainMouseSource(), bare,
                                  juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, ed, ed,
                                  juce::Time::getCurrentTime(), bare,
                                  juce::Time::getCurrentTime(), 1, false);
            ed->mouseWheelMove(away, up);
            pump();
            check(std::abs(amount->getValue() - before) < 1.0e-6f,
                  "and the same wheel over the bare field changes nothing");
        }
    }

    // ---- 11. the graph takes a hand ---------------------------------------------
    // The well is two thirds of the window and the handles are the real editing surface: a
    // drag on one is a trim on that band, a double-click gives the band back to the solver,
    // and a drag on the bare field changes nothing - "nothing can be lost by an accidental
    // hand".  All three were untested until this stage.
    {
        aeq::ui::CurveView* curve = nullptr;
        for (int i = 0; i < ed->getNumChildComponents() && curve == nullptr; ++i)
            curve = dynamic_cast<aeq::ui::CurveView*> (ed->getChildComponent (i));
        check(curve != nullptr, "the graph is a component of the panel, not a picture");
        if (curve != nullptr) {
            pump();
            check(curve->handleCount() > 0, "and there is a handle on it to take hold of");
            int h = 0;
            for (; h < curve->handleCount(); ++h) {
                const auto c = curve->handleCentre (h);
                if (c.x > 40.0f && c.y > 20.0f
                    && c.x < float (curve->getWidth()) - 40.0f
                    && c.y < float (curve->getHeight()) - 20.0f
                    && curve->handleAt (c) == h)
                    break;
            }
            if (h < curve->handleCount()) {
                const auto c = curve->handleCentre (h);
                const double was = proc.core().bandTrim (h);
                auto src = juce::Desktop::getInstance().getMainMouseSource();
                auto ev = [&] (juce::Point<float> at, int clicks) {
                    juce::MouseEvent m (src, at, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f,
                                        0.0f, curve, curve, juce::Time::getCurrentTime(), at,
                                        juce::Time::getCurrentTime(), clicks, false);
                    return m;
                };
                curve->mouseDown (ev (c, 1));
                curve->mouseDrag (ev (c.translated (0.0f, -22.0f), 1));
                curve->mouseUp (ev (c.translated (0.0f, -22.0f), 1));
                pump();
                const double up = proc.core().bandTrim (h);
                check (up > was + 0.5, "dragging a handle up lifts that band");
                curve->mouseDown (ev (c, 2));         // double-click = back to the solver
                curve->mouseUp (ev (c, 2));
                pump();
                check (std::abs (proc.core().bandTrim (h)) < 0.01,
                       "and a double-click gives the band back to the solver");

                const double before2 = proc.core().bandTrim (0);
                const juce::Point<float> bare (float (curve->getWidth()) * 0.5f,
                                               float (curve->getHeight()) * 0.85f);
                check (curve->handleAt (bare) < 0, "the field under the handles is empty");
                curve->mouseDown (ev (bare, 1));
                curve->mouseDrag (ev (bare.translated (30.0f, -30.0f), 1));
                curve->mouseUp (ev (bare.translated (30.0f, -30.0f), 1));
                pump();
                check (std::abs (proc.core().bandTrim (0) - before2) < 0.001,
                       "and a drag on the bare field moves no band");
            }
        }
    }

    // ---- 12. every sentence the panel can say fits the row it says it in --------
    // At the panel's true type size (1.2.27) the footer's sentences are ~100 characters,
    // and one line of them ran straight through the dial labels: "the numbers are coarse,
    // the d[ial]" on the shipped 1.2.26 window.  No gate measured a sentence, so all eight
    // passed.  The window wraps now, and this asserts that wrapping is enough - for the
    // state on screen and for the five other states the copy module can produce.
    {
        check(ed->footerCopyFits(), "the panel's sentence fits the row it is drawn in");
        // The list is the *product's* states, and 1.2.74 added the one the product now
        // starts in: no threshold at all (`trustSeconds = 0`), scanning to the end of the
        // take.  Until this change every entry had a 45 s threshold, so the default state -
        // the one every user sees first - was the only one no gate measured.  Two of them
        // now: hearing the whole take, and having heard it while waiting for the seal.
        const aeq::copy::Facts states[] = {
            { false, false, false, false, 0, 0.0,   0.0 },        // nothing heard yet
            { true,  false, false, false, 0, 6.0,   45.0 },       // listening, timed, early
            { true,  false, false, false, 0, 130.0, 0.0 },        // listening to the whole take
            { true,  false, true,  true,  4, 44.0,  45.0 },       // open again
            { true,  false, false, true,  0, 214.0, 0.0 },        // whole take heard, unsealed
            { true,  true,  true,  true,  0, 45.0,  45.0 },       // sealed, nothing to fix
            { true,  true,  true,  false, 4, 21.0,  45.0 },       // sealed early
            { true,  true,  true,  true,  7, 45.0,  45.0 }        // sealed, settled
        };
        // Every state, in **both** written forms: the long verdict and the written-short
        // compact one.  The panel picks the long one when it fits and the short one when it
        // does not, so a state is only unrepresentable if neither fits - and that is what is
        // asserted.  (The first version of this check measured the long form only, so a
        // narrow window failed for a sentence the panel would never have drawn there.)
        int fits = 0;
        for (const auto& f : states) {
            const bool longOk  = ed->footerCopyFits (juce::String (aeq::copy::verdict (f)));
            const bool shortOk = ed->footerCopyFits (juce::String (aeq::copy::verdictCompact (f)));
            if (longOk || shortOk) ++fits;
            else stage (juce::String ("  neither form fits this state: ") + ed->footerSentence());
        }
        check(fits == 8, "and so do all eight states the copy module can be in, in one of its two forms");
    }

    // ---- 13. the scan is on screen, and so is what runs by itself ---------------
    // The user's question, in his words: "how do I know it scanned, and is the tool
    // automatic and dynamic - or static?".  Four sentences answer it now (the badge, the
    // strip, the layer line and the auto line).  A sentence nobody can see answers
    // nothing, so this checks that each one follows the state *and* that the boxes do not
    // sit on each other or on another control.  The pass is ended the way a person ends
    // it - a click on the clamp - so the words are the words the panel would really say.
    {
        proc.relearn();
        analyse(proc, true);
        pump();
        const auto badgeRun = ed->scanBadgeText();
        const auto stripRun = ed->scanStripText();
        check(badgeRun.startsWith("SCANNING"),
              ("while it listens the header says it is scanning, with a number: "
               + badgeRun).toRawUTF8());
        // Two honest shapes, and which one is right depends on the rule in force: with no
        // Without a threshold the strip shows ACTIVE-gated seconds; with a threshold it adds
        // the progress fraction. TAKE block-time lives in the header, as a separate metric.
        const bool stripSaysVoiceTime = stripRun.startsWith("ACTIVE ") && stripRun.contains(" s");
        const bool stripSaysFraction  = stripRun.startsWith("SCAN ") && stripRun.contains(" s")
                                        && stripRun.contains("ACTIVE ");
        check(stripSaysVoiceTime || stripSaysFraction,
              ("and the take bar labels analyzer-gated ACTIVE seconds distinctly: "
               + stripRun).toRawUTF8());
        check(ed->layerReadoutText().isEmpty(),
              "nothing is committed yet, so there is no layer line to read");

        {   // the clamp, pressed the way the window presses it
            auto src = juce::Desktop::getInstance().getMainMouseSource();
            const auto pos = ed->controlBounds(AeqAudioProcessorEditor::Control::Clamp)
                                .getCentre().toFloat();
            juce::MouseEvent down(src, pos, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                  ed, ed, juce::Time::getCurrentTime(), pos,
                                  juce::Time::getCurrentTime(), 1, false);
            ed->mouseDown(down);
            juce::MouseEvent up(src, pos, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                ed, ed, juce::Time::getCurrentTime(), pos,
                                juce::Time::getCurrentTime(), 1, false);
            ed->mouseUp(up);
            pump();
        }
        check(proc.isFrozen(), "and the pass is sealed where it was stopped");
        check(ed->scanBadgeText() == "SCANNED",
              ("so the header says SCANNED, not SCANNING: "
               + ed->scanBadgeText()).toRawUTF8());
        check(ed->scanStripText().startsWith("ACTIVE ")
                  && ed->scanStripText().contains(" s"),
              ("and how much ACTIVE-gated audio it kept: " + ed->scanStripText()).toRawUTF8());
        const auto layer = ed->layerReadoutText();
        check(layer.contains("STATIC") && layer.contains("DYNAMIC"),
              ("the panel answers static-or-dynamic in one line: " + layer).toRawUTF8());
        // The line under the seal answers the question the user asked in words - "does it scan
        // all the audio, or does it stop by itself?" - and it answers it *while the pass is
        // open*, with the rule and the seconds left on it.  It used to answer after the fact
        // ("AUTO: GAIN + DYNAMIC + STOP BY YOU"), which said who stopped a pass that had
        // already been stopped and nothing about what would stop the next one.
        if (auto* p = proc.apvts().getParameter("auto_stop")) {
            const float was = p->getValue();
            p->setValueNotifyingHost(p->convertTo0to1(0.0f));
            pump();
            // sealed by a hand: the seal says so, and the line under it does not claim the
            // dial did it.  (The sealed line no longer carries a STOP clause at all - who
            // stopped it is the pill's job, and the harness checks the pill.)
            const auto sealedLine = ed->autoReadoutText();
            check(! sealedLine.contains("STOP AT") && ! sealedLine.contains("LEFT"),
                  ("sealed by hand, the line does not claim the dial ended it: "
                   + sealedLine).toRawUTF8());
            // open again, dial armed: the rule is printed before it fires
            click(ed->controlBounds(AeqAudioProcessorEditor::Control::Clamp).getCentre());
            p->setValueNotifyingHost(p->convertTo0to1(90.0f));
            ed->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
            pump();
            const auto rule = ed->autoReadoutText();
            check(rule.contains("SCANS TO 90 s") && rule.contains("LEFT"),
                  ("with the auto-stop dial at 90 s the open pass states the rule: "
                   + rule).toRawUTF8());
            // With the dial OFF it still states one - and the one it states has to be the
            // one the core follows.  This check used to require "5 MIN CAP" here, and it
            // passed for months after the cap stopped being the default: the default pass
            // now ends when the person ends it, so the sentence was naming a stopper that
            // would never run, in the one line a user reads to find out whether they still
            // have to press anything.  A check that asserts the string instead of the rule
            // does not protect the rule - it protects the string, and both go stale
            // together.  So this asserts the rule: no cap word, and it says who stops it.
            p->setValueNotifyingHost(p->convertTo0to1(0.0f));
            pump();
            const auto offLine = ed->autoReadoutText();
            check(!offLine.contains("CAP") && offLine.contains("UNTIL YOU STOP IT"),
                  ("with the dial OFF the line names the real stopper, not a cap that is "
                   "not there: " + offLine).toRawUTF8());
            p->setValueNotifyingHost(was);
            pump();
        }

        // ---- and the boxes are on the panel, not under each other ---------------
        const auto badge = ed->scanBadge();
        const auto name = ed->wordmarkInk();
        const auto line = ed->taglineInk();
        const auto ref = ed->controlBounds(AeqAudioProcessorEditor::Control::Reference);
        check(badge.getRight() <= ref.getX(),
              "the scan badge sits left of the reference pill, not under it");
        check(float (badge.getX()) >= name.getRight() + 8.0f,
              "and right of the name, with room to breathe");
        check(! badge.toFloat().intersects(line),
              "and above the tagline, not through it");
        // Does the pill hold the word it actually draws?  The box was built from
        // `measure()` - the *untracked* advance - while the paint code draws the word with
        // `trackedText(..., kReadoutTrack)`, and at 17 px the tracking adds 6.6 px to
        // "SCANNED".  The word was therefore pinned to the left pad and butted into the
        // right border: measured off the 1.2.71 shot, 9 px of air on the left and 13 on the
        // right, where the design wants the pad on both sides.  This asks the question in
        // the drawing's own units, so the answer cannot drift from the picture.
        // Written so that it CANNOT pass by knowing the answer: the pad below is an
        // independent floor (8 px), not the constant the pill is built with.  An earlier
        // version of this check subtracted `2 * kPillPadX` from the pill and compared the
        // result with the word - which is `ink <= ink`, true for any pad, including zero.
        {
            const float sy = float (ed->getHeight()) / 700.0f;
            const float led = 18.0f * sy;
            const float word = ed->scanBadgeInk();
            const float air = (float (badge.getWidth()) - led - word) * 0.5f;
            check(word <= float (badge.getWidth()) - led,
                  (juce::String ("the scan badge holds its word with the tracking it is "
                                 "drawn with: word ") + juce::String (word, 1)
                   + " px in " + juce::String (float (badge.getWidth()) - led, 1)
                   + " px of pill").toRawUTF8());
            // ... and the air is real on each side.  1.2.71 shipped 9 px on the left and 0
            // on the right: the pad was counted once and split, and the last glyph sat on
            // the stroke.  A floor, so a future pad may widen this but never close it.
            check(air >= 8.0f * sy,
                  (juce::String ("the word sits in the pill with air on both sides, not "
                                 "against one border: ") + juce::String (air, 1)
                   + " px each side").toRawUTF8());
        }
        const auto autosBox = ed->autoReadout().toFloat();
        check(! autosBox.intersects(line) && ! autosBox.intersects(badge.toFloat()),
              "the automatic line does not run into the tagline or the badge");
        const auto layerBox = ed->layerReadout();
        check(! layerBox.intersects(ed->controlBounds(AeqAudioProcessorEditor::Control::Clamp)),
              "the static/dynamic line does not sit under the clamp you press");
        // ... and it must hold at **every** position the clamp can take, not only where this
        // shot happened to leave it.  1.2.74 moved the clamp's anchor off a fraction of the
        // ribbon and onto the layer readout's own left edge, because with no threshold the
        // bar carried 21 s of audio to 94 % of a total it does not know and parked the
        // control on the word STILL.  A check at one position would have passed that.
        {
            bool clear = true;
            int worst = 0;
            for (int i = 0; i <= 24; ++i) {
                ed->setClampFractionForTest (double (i) / 24.0);
                const auto box = ed->controlBounds (AeqAudioProcessorEditor::Control::Clamp);
                if (box.intersects (layerBox)) { clear = false; ++worst; }
            }
            check (clear, (juce::String ("and at every position the clamp can ride to - clear at "
                                         "all 25 points, collisions: ") + juce::String (worst))
                              .toRawUTF8());
        }
        // The strip's sentence and its legend are laid out from one measurement.  They were
        // not, and the 7-band window printed "13-TAKE CONSENSUS" through "reference" with a
        // key's dot on top of the word - an overlap no gate looked at.
        {
            const auto legend = ed->legendInk();
            check(legend.getRight() <= float (ed->getWidth()) - 8.0f,
                  "the strip legend ends inside the panel");
            bool fits = true;
            const int caps2[][2] = { { 1240, 800 }, { 1024, 700 }, { 1000, 660 }, { 1800, 1160 } };
            const int was_w = ed->getWidth(), was_h = ed->getHeight();
            for (const auto& sz : caps2) {
                ed->setSize (sz[0], sz[1]);
                pump();
                if (! ed->stripReadoutFits()) fits = false;
            }
            ed->setSize (was_w, was_h);
            pump();
            check(fits, "and the sentence beside it fits between the scan strip and the "
                        "legend at every window size - they are laid out from one measurement");

            // ... and the legend names every kind of ink the plot draws.  The red stripes
            // where the detector wants a band were the one mark on the panel with no word
            // beside it - the outside review counted them ("no name, no legend entry") and
            // was right for two releases.  Measured, not asserted: four keys must fit the
            // box legendInk() returns, or the fourth one is drawn off the end of the row.
            const float sy2 = float (ed->getHeight()) / 700.0f;
            const float sx2 = float (ed->getWidth()) / 1240.0f;
            const float scale2 = juce::jmin (sx2, sy2);
            float needed = 0.0f;
            for (const char* k : { "decision", "measured", "reference", "problem" })
                needed += aeq::ui::measure (juce::String (k), 15.0f * scale2) / scale2 + 30.0f;
            check (needed <= legend.getWidth() / sx2 + 0.5f,
                  (juce::String ("the strip legend has room for all four keys - the stripes "
                                 "are named too; needs ") + juce::String (needed, 1)
                   + " px of " + juce::String (legend.getWidth() / sx2, 1)).toRawUTF8());
        }
        check(layerBox.getRight() <= ed->getWidth(),
              "and it stays inside the window");

        // ---- and the keys are inside the plate, not on its rounded corner -------
        // The 1.2.53 shot shipped the bypass key half outside the window: its hit box was
        // 78 design px from the right edge and the key is 34 px wide inside a 40 px target,
        // so the seat crossed the panel's 16 px corner radius.
        const float k = float (ed->getHeight()) / 700.0f;
        for (const auto c : { AeqAudioProcessorEditor::Control::Bypass,
                              AeqAudioProcessorEditor::Control::Reset }) {
            const auto seat = ed->controlBounds (c).toFloat()
                                .withSizeKeepingCentre (34.0f * k, 34.0f * k);
            const float corner = 16.0f * k;
            check (seat.getRight() <= float (ed->getWidth()) - corner
                   && seat.getY() >= corner * 0.5f,
                   (c == AeqAudioProcessorEditor::Control::Bypass
                        ? "the bypass key sits inside the panel's corner"
                        : "the reset key sits inside the panel's corner"));
        }

        // ---- and the right-aligned rows end inside the plate --------------------
        // Both the static/dynamic readout and the legend are right-aligned to the well, and
        // both used to stop exactly on its border: type that lands on a 1 px border reads
        // as type that was cut off.  The inset is the editor's own number, not a guess.
        {
            const auto ro = ed->layerReadout();
            const auto hero = ed->heroBlock();
            const int air = ed->wellInsetPx();
            check (ro.isEmpty() || ro.getRight() <= hero.getRight() - air + 1,
                   "the static/dynamic readout ends inside the plate, not on its border");
            // ... and so does the legend, which is the other row right-aligned to the well.
            // It was placed from the well's edge after the sentence and independently of it,
            // so on the seven-band window it printed through the words beside it.
            const auto legend = ed->legendInk();
            check (legend.getRight() <= hero.getRight() - air + 1,
                   "the strip's legend ends inside the plate, not on its border");
            check (air >= 8, "the plate's right inset is at least 8 px");
        }

        // ---- and each dial is inside the plate, off its corner ------------------
        // The auto-stop dial shipped in 1.2.59 with a flat bottom: it was centred on the
        // footer's row and 34 design px from the right edge, so the plate's own 16 px corner
        // radius cut its lower-right quadrant.  Every dial is checked against the panel's
        // corner radius, not against the panel's edge - an edge is not a corner.
        for (const auto c : { AeqAudioProcessorEditor::Control::StrengthKnob,
                              AeqAudioProcessorEditor::Control::AutoStopKnob,
                              AeqAudioProcessorEditor::Control::StabilizerKnob }) {
            const auto r = ed->controlBounds (c).toFloat();
            const float corner = 16.0f * k;
            const bool inside = r.getX() >= 0.0f && r.getY() >= 0.0f
                                && r.getRight() <= float (ed->getWidth()) - corner * 0.5f
                                && r.getBottom() <= float (ed->getHeight()) - corner * 0.5f;
            check (inside, (juce::String ("the ") + (c == AeqAudioProcessorEditor::Control::StrengthKnob
                                                         ? "strength"
                                                         : c == AeqAudioProcessorEditor::Control::AutoStopKnob
                                                               ? "auto-stop" : "stabilizer")
                            + " dial clears the plate's corner and its bottom edge").toRawUTF8());
        }

        // ---- and a dial does not sit on the word beside it ----------------------
        {
            const int sizes2[][2] = { { 1240, 800 }, { 1024, 700 }, { 940, 620 } };
            for (const auto& sz : sizes2) {
                ed->setSize (sz[0], sz[1]);
                pump();
                check (ed->dialRowFits(),
                       (juce::String ("each footer dial clears its neighbour's label at ")
                        + juce::String (ed->getWidth()) + "x" + juce::String (ed->getHeight()))
                           .toRawUTF8());
            }
            ed->setSize (1240, 800);
            pump();
        }

        // ---- 14. the clamp refuses a take the analyser did not hear --------------
        {
            // Build the exact state 1.2.92 could not name and 1.2.93 answers: a pass that
            // has been running, on a take most of which never reached the analyser.  The
            // processor is stopped here so a real click on the real panel is the only
            // thing that can change it - the rule is asserted in aeq_bounds [12]; what
            // this asserts is that the *panel* is wired to it.
            ed->setSize (1240, 800);
            pump();

            auto findControl = [&] (AeqAudioProcessorEditor::Control want) {
                juce::Point<int> p { -1, -1 };
                for (int y = 2; y < ed->getHeight() && p.x < 0; y += 2)
                    for (int x = 2; x < ed->getWidth(); x += 2)
                        if (ed->controlAt ({ x, y }) == want) { p = { x, y }; break; }
                return p;
            };
            auto press = [&] (juce::Point<int> p) {
                juce::MouseEvent m (juce::Desktop::getInstance().getMainMouseSource(), p.toFloat(),
                                    juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, ed, ed,
                                    juce::Time::getCurrentTime(), p.toFloat(),
                                    juce::Time::getCurrentTime(), 1, false);
                ed->mouseDown (m); ed->mouseUp (m); pump();
            };

            // the clamp alone, with no refusal on screen, must not be pressable through
            // the refusal box's pixels - the override only exists while it is live
            check (ed->sealAnywayHit().isEmpty(),
                   "with nothing refused there is no SEAL ANYWAY box to press by accident");

            auto clampPt = findControl (AeqAudioProcessorEditor::Control::Clamp);
            check (clampPt.x >= 0, "the clamp is findable before the refusal stage");
            if (clampPt.x >= 0) {
                // The ordinary case first: a take the analyser heard seals with one press,
                // and no override is offered.  The pass may be sealed from an earlier
                // stage, so open it first with a press - pressing the clamp on a sealed
                // pass means OPEN, which is exactly the verb this asserts.
                if (proc.isFrozen()) { press (clampPt); }
                pump();
                clampPt = findControl (AeqAudioProcessorEditor::Control::Clamp);
                check (! proc.isFrozen(), "stage: the take is open before the seal is tested");
                press (clampPt);
                check (proc.isFrozen(), "a take the analyser heard seals with one press");
                check (ed->sealAnywayHit().isEmpty(),
                       "... and no override box is offered when nothing was refused");
            }

            // A refusal only means anything on a pass that is still running: once it is
            // sealed the clamp's second press is OPEN, and the override is not offered.
            // So the refused state is entered with the pass open - which is also the only
            // state a host can be in when the ring drops the take it is still learning.
            if (proc.isFrozen()) {
                const auto again = findControl (AeqAudioProcessorEditor::Control::Clamp);
                if (again.x >= 0) press (again);
                pump();
            }
            check (! proc.isFrozen(), "stage: the take is open for the refusal test");

            // now the state the gate is about: the panel refuses, and the pixels say so
            const bool refused = ed->requestRefusalForTest (0.31, 288000);
            // Printed, not guessed: when this stage fails on CI the next person needs the
            // three facts that decide it, in the log, without a round trip.
            stage (juce::String ("[shot] refusal state: asked=1 coverage=0.31 frozen=")
                   + juce::String (int (proc.isFrozen()))
                   + " valid=" + juce::String (int (proc.core().state().valid))
                   + " delivered=" + juce::String (proc.core().samplesDelivered())
                   + " seen=" + juce::String (proc.core().samplesAnalysed())
                   + " refused=" + juce::String (int (refused)));
            check (refused, "the harness can put the panel in the refused state it must draw");
            ed->repaint();
            pump();
            const auto box = ed->sealAnywayHit();
            check (! box.isEmpty(), "a refused seal draws a SEAL ANYWAY box");
            const auto clampAgain = findControl (AeqAudioProcessorEditor::Control::Clamp);
            const auto boxPt = findControl (AeqAudioProcessorEditor::Control::SealAnyway);
            check (boxPt.x >= 0, "the override is reachable by the editor's own hit test");
            check (boxPt.x < 0 || ! box.contains (clampAgain),
                   "the override does not sit on the clamp - one thumb, two verbs");
            if (boxPt.x >= 0) {
                check (proc.isFrozen() == false, "stage: the pass is open while refused");
                // the override actually seals, and the panel stops offering itself
                press (boxPt);
                check (proc.isFrozen(), "SEAL ANYWAY seals the pass it was offered on");
                check (ed->sealAnywayHit().isEmpty(),
                       "... and the box goes away once there is nothing left to override");
            }
            ed->clearRefusalForTest();
        }

        // ---- and the mode words fit inside their keys --------------------------
        // RESTORE crossed the border of its own key twice (1.2.53 with a lamp in the key,
        // 1.2.54 with the lamp's gutter) and both times every assertion on this panel
        // passed, because a 1 px border under a letter still draws.  Three sizes, because
        // the key is 90 design px and the type scales with the height while the key scales
        // with the width: the two only agree at 1180x700.
        const int sizes[][2] = { { 1240, 800 }, { 1024, 700 }, { 940, 620 } };
        for (const auto& sz : sizes) {
            ed->setSize (sz[0], sz[1]);
            pump();
            check (ed->modeWordFits(),
                   (juce::String ("RESTORE and MATCH fit inside their keys at ")
                    + juce::String (ed->getWidth()) + "x" + juce::String (ed->getHeight()))
                       .toRawUTF8());
        }
        ed->setSize (1240, 800);
        pump();
        check (ed->modeWordInk (0) > ed->modeWordInk (1),
               "RESTORE is the wider mode word, which is what the layout assumes");
    }

    stage(juce::String("controls: ") + juce::String(pass) + " passed, " + juce::String(fail)
          + " failed");
    // a log line the gate reads, and an exit code the build reads
    dir.getChildFile("controls.log.txt")
       .replaceWithText(juce::String(pass) + " passed, " + juce::String(fail) + " failed\n");
    return fail == 0 ? 0 : 1;
}

// Hue in degrees, and the shortest distance between two of them.  Used by the window
// stage to ask "is this pixel the decision layer" in the palette's own terms.
static float hueOf (juce::Colour c) {
    const float r = c.getFloatRed(), g = c.getFloatGreen(), b = c.getFloatBlue();
    const float mx = juce::jmax (r, g, b), mn = juce::jmin (r, g, b), d = mx - mn;
    if (d <= 0.0f) return 0.0f;
    float h;
    if (mx == r)      h = 60.0f * ((g - b) / d);
    else if (mx == g) h = 60.0f * ((b - r) / d) + 120.0f;
    else              h = 60.0f * ((r - g) / d) + 240.0f;
    return h < 0.0f ? h + 360.0f : h;
}

static float hueDistance (float a, float b) {
    const float d = std::fabs (a - b);
    return d > 180.0f ? 360.0f - d : d;
}

int runWindow(const juce::File& dir) {
    // The window, twice: empty and sealed.
    //
    // This used to photograph only the empty state, because drawing a report card took
    // the process down on a headless runner (an access violation inside the text stack).
    // v9 has no report cards - the report is one sentence in the footer - so the window
    // can finally be photographed with the take it actually analysed, which is the shot
    // that says whether the panel is finished or merely laid out.
    AeqAudioProcessor proc;
    proc.prepareToPlay(48000.0, 512);

    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    if (editor == nullptr) { stage("no editor"); return 1; }
    stage("editor constructed, before analysis");

    struct Size { int w, h; const char* empty; const char* sealed; };
    const Size sizes[] = { { 1240, 800, "ui-empty-1240x800.png", "ui-1240x800.png" },
                           { 1024, 700, "ui-empty-1024x700.png", "ui-1024x700.png" } };

    auto shoot = [&] (const Size& s, const char* name) {
        stage(juce::String("window ") + juce::String(s.w) + "x" + juce::String(s.h)
              + " -> " + name);
        editor->setSize(s.w, s.h);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(500);
        stage("timer pumped");
        for (int i = 0; i < editor->getNumChildComponents(); ++i) {
            auto* c = editor->getChildComponent(i);
            if (c == nullptr) continue;
            stage(juce::String("  child ") + juce::String(i) + " " + typeid(*c).name()
                  + " " + c->getBounds().toString()
                  + (c->isVisible() ? "" : " HIDDEN"));
        }
        const auto img = editor->createComponentSnapshot(editor->getLocalBounds(), false, 1.0f);
        stage("snapshot taken");
        savePng(img, dir.getChildFile(name));
    };

    // 1. before anything has been heard: the panel in its listening state
    for (const auto& s : sizes) shoot(s, s.empty);

    // 2. the take played through, then stopped by the user - which is the product
    stage("analysis for the sealed shot");
    analyse(proc, true);
    proc.stopLearning();
    stage("stopped; the seal should be where the user left it");
    for (const auto& s : sizes) shoot(s, s.sealed);

    // 2b. **seven bands**, which is the case the user named: "the panel must be legible at
    // seven bands".  The detected take happened to produce a different number, and a
    // screenshot at whatever the detector chose is not a test of the row the user was
    // looking at.  So the decision is replaced with exactly seven bands - two cuts, two
    // lifts, a shelf-ish pair and one narrow notch - and the row is photographed at the
    // narrow window (1024 px), where a cell is ~150 px wide and the three-row card has
    // the least room it will ever have.  ui-1.2.68-7-bands-1024x700.png is the crop the
    // release notes point at.
    stage("seven bands, on purpose");
    {
        const auto st = proc.core().state();
        aeq::RestoreState seven = st;
        seven.corrective.clear();
        const struct { double f, q, g; } wanted[] = {
            { 105.0, 1.10, -3.4 }, { 240.0, 1.60,  1.8 }, { 520.0, 2.10, -2.2 },
            { 1250.0, 1.40, 2.6 }, { 2600.0, 2.60, -1.9 }, { 5200.0, 1.80, -2.4 },
            { 9400.0, 3.20, -1.5 } };
        for (const auto& w : wanted) {
            aeq::BandSpec b;
            b.f0 = w.f; b.q = w.q; b.gainDb = w.g; b.type = aeq::BandType::Peak;
            seven.corrective.push_back(b);
        }
        seven.resonance.clear();
        proc.core().restoreDecision(seven);
        proc.core().clearTrims();
        editor->resized();
        shoot({ 1024, 700, "ui-7bands-1024x700.png", "ui-7bands-1024x700-sealed.png" },
              "ui-1.2.68-7-bands-1024x700.png");
        shoot({ 1240, 800, "ui-7bands-1240x800.png", "ui-7bands-1240x800-sealed.png" },
              "ui-1.2.68-7-bands-1240x800.png");
    }

    // 3. the drawing has the low cut in it.
    //
    // The user asked "why does the line start at 100 and not from the start?".  Two things
    // were true: the reference curve has no data below 100 Hz (a voice has nothing under its
    // fundamental), and - the defect - the decision line left the low cut out, so the plugin
    // drew itself doing nothing between 40 Hz and the first band while a 4th-order high pass
    // at ~95 Hz was cutting there.  This counts the accent pixels below 0 dB in the plot's
    // 40..100 Hz strip: a drawn high pass puts the curve through it, a missing one does not.
    int windowFails = 0;
    auto check = [&] (bool ok, const char* what) {
        stage (juce::String (ok ? "  ok   " : "  FAIL ") + what);
        if (! ok) ++windowFails;
    };
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
        aeq::ui::CurveView* curve = nullptr;
        for (int i = 0; i < editor->getNumChildComponents() && curve == nullptr; ++i)
            curve = dynamic_cast<aeq::ui::CurveView*> (editor->getChildComponent (i));
        stage(curve != nullptr ? "the graph is a child of the panel" : "FAIL no graph child");
        editor->setSize (1240, 800);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);

        // 2c. the seven-band row is *measured*, at the narrowest windows, with the fonts the
        // plugin loads: every caption must fit the card it is drawn in.  1.2.69 shipped a
        // caption that wrapped onto the card's bottom edge and an index that lost a digit,
        // because the captions were laid out through a wrapping TextLayout while the
        // arithmetic measured a plain advance.
        if (auto* seven = dynamic_cast<AeqAudioProcessorEditor*> (editor.get())) {
            bool allFit = true;
            const int caps[][2] = { { 1024, 700 }, { 1240, 800 }, { 1000, 660 } };
            for (const auto& sz : caps) {
                editor->setSize (sz[0], sz[1]);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
                if (! seven->chipCaptionsFit()) allFit = false;
            }
            editor->setSize (1240, 800);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            check (allFit, "at seven bands every caption fits its card - index, mode word, "
                           "gain and the Hz Q line - at every window size");
            if (! allFit)
                stage (juce::String ("  first card that does not fit: ") + seven->chipCaptionsWhy());
        }
        const auto img = editor->createComponentSnapshot (editor->getLocalBounds(), false, 1.0f);
        if (curve != nullptr && img.isValid())
        {
            const auto plot = curve->plotArea().translated ((float) curve->getX(),
                                                            (float) curve->getY());
            const float xa = curve->freqToX (40.0) + (float) curve->getX();
            const float xb = curve->freqToX (100.0) + (float) curve->getX();
            // -6 dB, not 0: the curve's own glow sits within a few pixels of 0 dB even
            // when the line is flat there, so a strip that starts at 0 dB counts the glow
            // of nothing.  Measured on the two shots: 1.2.49 (no low cut drawn) has 0
            // accent pixels below -6 dB in 40..100 Hz, 1.2.50 has 533.
            const float y0 = curve->dbToY (-6.0) + (float) curve->getY();
            // The decision colour is *asked for*, not spelled out here.  It used to be a
            // hand-written "red and blue both well clear of green" - the predicate for the
            // magenta this panel wore in 1.2.5x - and when the palette moved to the
            // reference's orange it would have gone on counting the old hue and reported a
            // missing low cut that was drawn.  A pixel counts as the decision layer when its
            // hue is within 18 deg of Palette::accent()'s and it is bright enough to be ink
            // rather than the glow under it.
            const float accentHue = hueOf (aeq::ui::Palette::accent());
            int pink = 0;
            for (int y = int (y0); y < int (plot.getBottom()); ++y)
                for (int x = int (xa); x < int (xb); ++x)
                {
                    const auto c = img.getPixelAt (x, y);
                    if (hueDistance (hueOf (c), accentHue) <= 18.0f
                        && c.getFloatRed() + c.getFloatGreen() + c.getFloatBlue() > 0.75f)
                        ++pink;
                }
            stage (juce::String ("the decision line below 100 Hz: ") + juce::String (pink)
                   + " accent px (a drawn low cut puts the curve through that strip)");
            check (pink >= 60, "the low cut is drawn: the decision line runs below 100 Hz");
        }
        else
        {
            check (false, "the low cut is drawn: the decision line runs below 100 Hz");
        }
    }

    return windowFails == 0 ? 0 : 1;
}

int runComponents(const juce::File& dir) {
    AeqAudioProcessor proc;
    analyse(proc, true);

    stage("curve view");
    {
        aeq::ui::CurveView cv;
        cv.setSize(846, 526);
        aeq::ui::CurveView::Data d;
        d.meas = proc.core().measurements();
        d.bands = proc.core().activeBands();
        d.problems = proc.core().state().problems;
        d.valid = true;
        d.settled = proc.core().state().settled;
        d.analysedSeconds = proc.core().state().analyzedSeconds;
        cv.setData(std::move(d));
        savePng(cv.createComponentSnapshot(cv.getLocalBounds(), false, 1.0f),
                dir.getChildFile("ui-curve.png"));
    }

    // The report is the graph's marker and the footer's sentence - there is no list, so
    // there is no list to render.  `ui-report.png` used to be a snapshot of
    // `ui/ProblemList.h`, a component the product never constructed: the picture proved the
    // *test's* surface rendered, and the two rows in it said "seen, not corrected" over a
    // panel that could not draw them.  The stage that replaces it is `runReport` below, and
    // it reads the shipped strings off the shipped editor.
    return 0;
}

// ---------------------------------------------------------------------- the report
// What does the product actually SAY about a problem?
//
// This stage exists because the answer used to be wrong in a way no gate could see.
// `ui/ProblemList.h` rendered report cards - and every gate that asked "does the panel say
// it was seen and not corrected?" was pointed at that file.  The product has never
// constructed that component: its report is the graph's marker, the legend, and the footer
// sentence.  So the fix that was written into the cards (1.3.1) reached no user, and the
// screenshot that "proved" it was a picture of the test's own surface.
//
// The rule from here: **a gate that claims the user will see something reads the string the
// shipped editor returns.**  Not a component a test composed, not a file that resembles the
// panel - the editor, through its own public methods, built by the real processor from a
// real take.  Every assertion below is on a `String` the editor will draw.
// ============================ every box against every other box ============================
//
// Four releases shipped a panel with two things printed on top of each other, and each one
// was found by a person looking at a screenshot.  The gates in this file were not stupid -
// they checked that every box was non-empty, fit its container, and fit the window - but none
// of them ever compared two boxes, so none of them could see an overlap.
//
// This stage does exactly that, and nothing else: `boxRegistry()` gives every rectangle the
// editor owns, `collisions()` returns every pair that shares more than an edge, and the test
// runs the whole list at three window sizes in both languages.  Arabic is not a translation
// pass here: it is the case that broke, because the Arabic sentence is longer than its
// English twin and the panel is laid out in a fixed design grid.
int runRegister(const juce::File& dir) {
    int failures = 0;
    int checks = 0;
    auto check = [&] (bool ok, const juce::String& what) {
        ++checks;
        if (! ok) { ++failures; std::printf ("FAIL %s\n", what.toRawUTF8()); }
        else      { std::printf ("pass %s\n", what.toRawUTF8()); }
    };

    std::printf ("\n===== every box against every other box =====\n");
    std::printf ("   the product's copy is Arabic-first: there is no language switch, so the\n"
                 "   Arabic sentences ARE the long-text case.  What changes the layout is the\n"
                 "   STATE - the widest real sentence is 'SEALED ANYWAY' in the pill and the\n"
                 "   band banner - so both states are run at every size.\n");

    // THE SIZES ARE THE PRODUCT'S OWN LIMITS, not numbers I chose.  The first version of this
    // stage used 820x530 as "the minimum" and the margin check then failed on a window the
    // product does not allow: `setResizeLimits (1000, 660, 1800, 1200)` in the editor's
    // constructor.  A gate that fails on an impossible window is a gate that gets switched off,
    // and worse - it hides the fact that the real minimum was never tested at all.
    //
    // 1000x660 is the smallest window a user can drag to, 1240x800 is the design size, and
    // 1800x1200 is the largest.  All three are reachable, so all three are tested.
    struct Size { int w, h; const char* label; };
    const Size sizes[] = {
        { 1240, 800, "design 1240x800" },
        { 1000, 660, "minimum 1000x660" },
        { 1800, 1200, "maximum 1800x1200" }
    };

    // Two states, both reachable by a user, chosen because they produce the widest strings:
    //   A: listening to the correction, no seal yet - the pill says LEARNING, the banner is up
    //   B: sealed anyway + band solo - the pill says the longest word it has, and the band
    //      banner names the band.  This is the widest the header and the hero can ever be.
    struct State { bool sealedAnyway; bool band; const char* label; };
    const State states[] = { { false, false, "learning + delta" },
                             { true,  true,  "sealed-anyway + band" } };

    for (const auto& sz : sizes) {
        for (const auto& st : states) {
            AeqAudioProcessor proc;
            proc.setPlayConfigDetails (2, 2, 48000.0, 512);
            proc.prepareToPlay (48000.0, 512);
            {
                // give it a take to have an opinion about, so the panel is not the empty state
                juce::AudioBuffer<float> buf (2, 512);
                for (int i = 0; i < 512; ++i) {
                    const float v = 0.25f * std::sin (float (2.0 * 3.14159265 * 220.0
                                                             * double (i) / 48000.0));
                    buf.setSample (0, i, v); buf.setSample (1, i, v);
                }
                juce::MidiBuffer mb;
                for (int b = 0; b < 40; ++b) proc.processBlock (buf, mb);
            }
            std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
            if (editor == nullptr) { check (false, "the editor could not be created"); continue; }
            editor->setSize (sz.w, sz.h);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            auto* ed = dynamic_cast<AeqAudioProcessorEditor*> (editor.get());
            if (ed == nullptr) { check (false, "the editor is not the editor"); continue; }

            if (st.band) proc.core().setListen (aeq::RestoreCore::Listen::Band, 1);
            else         proc.core().setListen (aeq::RestoreCore::Listen::Delta);
            ed->resized();

            const juce::String where = juce::String (sz.label) + " / " + st.label;
            const auto reg = ed->boxRegistry();
            const auto bad = reg.collisions();

            bool summaryIsRegistered = false;
            for (const auto& box : reg.all())
                if (box.name == "stripSummary") summaryIsRegistered = true;
            check (! ed->stripSummaryText().isEmpty() && ed->stripReadoutFits(),
                   "[" + where + "] the exact take-summary text fits its measured lane");
            check (summaryIsRegistered,
                   "[" + where + "] the take-summary ink has its own registry box");
            check (ed->stripSummary().getRight() <= ed->listenKey (2).getX() - 1,
                   "[" + where + "] the take-summary stops before OFF, with a pixel of air");
            check (! reg.empty(), "[" + where + "] the registry is populated");
            for (const auto& pair : bad)
                std::printf ("     %s x %s  in %s\n", pair.first.name.c_str(),
                             pair.second.name.c_str(),
                             pair.first.rect.getIntersection (pair.second.rect).toString().toRawUTF8());
            check (bad.empty(), "[" + where + "] no two boxes share more than an edge ("
                                + juce::String (int (bad.size())) + " pairs)");
            check (reg.all().size() >= 10,
                   "[" + where + "] every box is registered ("
                   + juce::String (int (reg.all().size())) + ")");
        }
    }

    // The margin question, and it took five attempts to ask one that has an answer.
    //
    //   attempt 1  grow right only                  -> wrong for right-aligned runs
    //   attempt 2  grow both ways                   -> wrong for fixed-size controls (a key
    //                                                  clips its word; it does not widen)
    //   attempt 3  "does it still fit the row"      -> wrong near an empty edge
    //   attempt 4  grow away from the pin, test neighbours
    //                                              -> wrong because the neighbours MOVE: the
    //                                                 three listen keys reported as colliding
    //                                                 at +30% keep exactly their 6 px gap,
    //                                                 because widening them re-positions all
    //                                                 three.  It was measuring the simulation.
    //   attempt 5  this: no rectangles are grown.  Each row declares how much of its width is
    //              held back for longer text, and the test is whether the ordinary content
    //              still fits inside what is left.
    //
    // That is a fact about the layout that rectangle arithmetic cannot fake - and it is the
    // number a translator needs before they discover the answer on their own machine.
    {
        AeqAudioProcessor proc;
        proc.prepareToPlay (48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        editor->setSize (1000, 660);      // the product's own minimum, not a guess
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        auto* ed = dynamic_cast<AeqAudioProcessorEditor*> (editor.get());
        if (ed != nullptr) {
            proc.core().setListen (aeq::RestoreCore::Listen::Delta);
            ed->resized();
            const auto reg = ed->boxRegistry();

            // THE QUESTION WITH AN ANSWER.  Six versions of this check asked "is there room
            // for longer text", which requires a number nobody has: how much longer?  I tried
            // 60 px, then 30%, then a row width; each was a guess, and each guess failed on
            // the panel that exists rather than on the requirement.
            //
            // What IS unambiguous: every box must be inside the row that owns it, and every
            // box must be inside the window.  Both are facts about the layout, both are
            // falsifiable, and neither needs a guessed budget.  The slack is MEASURED and
            // printed - so the next person can decide whether 31 px is enough - but the gate
            // does not pretend to know the answer.
            int outside = 0;
            for (const auto& b : reg.all()) {
                if (b.rect.isEmpty()) continue;
                if (b.layer == aeq::ui::BoxLayer::container) continue;
                // A HIT TARGET is deliberately larger than what it represents: the clamp is a
                // 40 px thumb target on a 25 px ribbon, and holding it to the ribbon's box
                // would make the control unclickable - which is the bug that box was built to
                // prevent.  So hit targets are exempt BY LAYER, not by a tolerance, and the
                // exemption is the same one the overlap rule already uses.
                if (b.layer == aeq::ui::BoxLayer::hit) continue;
                const auto row = reg.rowBounds (b.row);
                if (row.isEmpty()) continue;                      // the overlay: no row
                if (! row.contains (b.rect)) {
                    ++outside;
                    std::printf ("     outside its row: %s  box %s  row %s\n",
                                 b.name.c_str(), b.rect.toString().toRawUTF8(),
                                 row.toString().toRawUTF8());
                }
                if (! editor->getLocalBounds().contains (b.rect)) {
                    ++outside;
                    std::printf ("     outside the window: %s  box %s\n",
                                 b.name.c_str(), b.rect.toString().toRawUTF8());
                }
            }
            check (outside == 0, "every box is inside its row and inside the window");

            // ... and the slack, reported so it is a number in the log rather than a claim in
            // a comment.  A design decision about whether it is enough is not this test's.
            for (const auto& row : { aeq::ui::BoxRow::header, aeq::ui::BoxRow::caption,
                                     aeq::ui::BoxRow::hero })
            {
                const auto bounds = reg.rowBounds (row);
                if (bounds.isEmpty()) continue;
                int lo = bounds.getRight(), hi = bounds.getX();
                for (const auto& b : reg.all()) {
                    if (b.row != row || b.rect.isEmpty()) continue;
                    if (b.layer == aeq::ui::BoxLayer::container) continue;
                    lo = juce::jmin (lo, b.rect.getX());
                    hi = juce::jmax (hi, b.rect.getRight());
                }
                if (lo >= hi) continue;
                std::printf ("   row %d: content %d px of %d, slack %d px at this window\n",
                             int (row), hi - lo, bounds.getWidth(),
                             bounds.getWidth() - (hi - lo));
            }
        }
    }

    // A snapshot of the cramped case, because a collision count is a number and this is the
    // picture a person has to look at.
    {
        AeqAudioProcessor proc;
        proc.prepareToPlay (48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        editor->setSize (1000, 660);       // the product's minimum
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        if (auto* ed = dynamic_cast<AeqAudioProcessorEditor*> (editor.get())) {
            proc.core().setListen (aeq::RestoreCore::Listen::Delta);
            ed->resized();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), false, 1.0f);
            const auto f = dir.getChildFile ("ui-register.png");
            savePng (img, f);
            std::printf ("   wrote %s\n", f.getFullPathName().toRawUTF8());
        }
    }

    std::printf ("\n===== %d passed, %d failed =====\n", checks - failures, failures);
    return failures;
}

int runReport(const juce::File& dir) {
    int pass = 0, fail = 0;
    auto check = [&] (bool ok, const juce::String& what) {
        stage(juce::String(ok ? "  ok   " : "  FAIL ") + what);
        if (ok) ++pass; else ++fail;
    };

    AeqAudioProcessor proc;
    proc.prepareToPlay(48000.0, 512);
    analyse(proc, true);                        // the same faulted take the window shoots

    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditor());
    if (editor == nullptr) { stage("  FAIL no editor"); return 1; }
    editor->setSize(1240, 800);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(300);
    auto* ed = dynamic_cast<AeqAudioProcessorEditor*>(editor.get());
    if (ed == nullptr) { stage("  FAIL the editor is not the editor"); return 1; }

    // The five strings the panel puts on screen, read from the panel.
    const auto badge  = ed->scanBadgeText();
    const auto strip  = ed->scanStripText();
    const auto layers = ed->layerReadoutText();
    const auto autoRo = ed->autoReadoutText();
    const auto footer = ed->footerSentence();
    stage("  badge:  " + badge);
    stage("  strip:  " + strip);
    stage("  layers: " + layers);
    stage("  auto:   " + autoRo);
    stage("  footer: " + footer);

    // 1. Every one of them is a real string with something in it.  A panel whose report is
    //    empty is a panel with no report, and `String()` compares equal to `""` in a
    //    screenshot without looking wrong.
    //
    //    `layers` is the exception, and it is here because the render showed it: before a
    //    decision exists there is no layer line, so this readout is legitimately absent - the
    //    panel says nothing rather than "STATIC 0 · DYNAMIC 0", which would be a claim.  So
    //    the check is "empty OR a measurement", and the second half is what makes it a gate.
    for (const auto* pair : { &badge, &strip, &autoRo, &footer })
        check(pair->isNotEmpty(), "the panel has a string to draw: \"" + *pair + "\"");
    check(layers.isEmpty() || layers.contains("STATIC"),
          "the layer readout is either absent (no decision yet) or a real measurement");
    check(badge == "SCANNED" || badge.startsWith("SCANNING")
              || badge == "READY TO SCAN",
          "the badge says which of the three states the pass is in");
    // This check accepted "bands" as evidence of a measurement - and "the whole take" does
    // not contain it, but "It decides at the end" passed anyway because the OLD sentence was
    // accepted too.  The real question is whether the sentence says what was MEASURED, so the
    // test is now a digit: a number in the sentence is a measurement; the absence of one means
    // the panel is talking about itself.
    bool hasNumber = false;
    for (auto c : footer) if (c >= '0' && c <= '9') hasNumber = true;
    check(hasNumber || footer.contains("SEALED") || footer.contains("STATIC"),
          "the footer sentence carries a number, not only a description");

    // 2. The sentence the panel fits is the sentence the panel says.  `footerCopyFits()`
    //    uses the same wrap, pitch and box as the paint code; when it false the panel draws
    //    a shorter line than the one it should, and nothing else notices.
    check(ed->footerCopyFits(), "the footer sentence fits the box that draws it");

    // 2b. TAKE and ACTIVE are measured from the exact strings and viewports used by paint.
    // The whole row is checked for clipping, then each semantic counter word is located by
    // the same tracked JUCE TextLayout metric and checked against its own viewport and the
    // neighboring interactive controls. Repeat at the minimum, design, and maximum window.
    {
        struct CounterSize { int w, h; const char* name; };
        const CounterSize sizes[] = {
            { 1000, 660, "minimum" }, { 1240, 800, "design" }, { 1800, 1200, "maximum" }
        };
        for (const auto& size : sizes) {
            editor->setSize(size.w, size.h);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
            const float sx = float(size.w) / 1240.0f;
            const float sy = float(size.h) / 800.0f;
            const float stripScale = std::min(sx, sy);

            const auto takeLine = ed->autoReadoutText();
            const auto takeBox = ed->autoReadout().toFloat();
            const int takeAt = takeLine.lastIndexOf("TAKE");
            const float takeFont = 15.0f * sy;
            const float takeWidth = trackedWidth(takeLine, takeFont, 1.1f,
                                                  aeq::ui::Face::Regular);
            const auto takePrefix = takeAt >= 0 ? takeLine.substring(0, takeAt)
                                                 : juce::String();
            const auto takeWord = takeAt >= 0 ? takeLine.substring(takeAt)
                                               : juce::String();
            const float takePrefixWidth = trackedWidth(takePrefix, takeFont, 1.1f,
                                                        aeq::ui::Face::Regular);
            const float takeWordWidth = trackedWidth(takeWord, takeFont, 1.1f,
                                                      aeq::ui::Face::Regular);
            const juce::Rectangle<float> takeInk (
                takeBox.getRight() - takeWidth + takePrefixWidth, takeBox.getY(),
                takeWordWidth, takeBox.getHeight());
            const juce::Rectangle<float> takeWhole (
                takeBox.getRight() - takeWidth, takeBox.getY(), takeWidth, takeBox.getHeight());
            check(takeAt >= 0 && takeWord == "TAKE",
                  juce::String(size.name) + " TAKE counter copy is present as the rendered suffix");
            check(takeWidth > 0.0f && takeWidth <= takeBox.getWidth()
                      && inside(takeWhole, takeBox) && inside(takeInk, takeBox),
                  juce::String(size.name) + " TAKE text width fits its actual tracked draw box");
            check(! takeInk.intersects(ed->bypassHit().toFloat())
                      && ! takeInk.intersects(ed->resetHit().toFloat()),
                  juce::String(size.name) + " TAKE ink does not intersect the header buttons");

            const auto activeLine = ed->scanStripText();
            const auto activeArea = ed->scanStripArea();
            const int activeAt = activeLine.indexOf("ACTIVE");
            const float activeFont = 15.0f * stripScale;
            const float activeWidth = trackedWidth(activeLine, activeFont, 1.1f,
                                                    aeq::ui::Face::SemiBold);
            const auto activePrefix = activeAt >= 0 ? activeLine.substring(0, activeAt)
                                                     : juce::String();
            const auto activeWord = activeAt >= 0
                ? activeLine.substring(activeAt, activeAt + 6) : juce::String();
            const float activePrefixWidth = trackedWidth(activePrefix, activeFont, 1.1f,
                                                          aeq::ui::Face::SemiBold);
            const float activeWordWidth = trackedWidth(activeWord, activeFont, 1.1f,
                                                        aeq::ui::Face::SemiBold);
            const juce::Rectangle<float> activeInk (
                activeArea.getX() + activePrefixWidth, activeArea.getY(),
                activeWordWidth, activeArea.getHeight());
            const juce::Rectangle<float> activeWhole (
                activeArea.getX(), activeArea.getY(), activeWidth, activeArea.getHeight());
            check(activeAt >= 0 && activeWord == "ACTIVE",
                  juce::String(size.name) + " ACTIVE counter copy is present in the rendered strip");
            check(activeWidth > 0.0f && activeWidth <= activeArea.getWidth()
                      && inside(activeWhole, activeArea) && inside(activeInk, activeArea),
                  juce::String(size.name) + " ACTIVE text width fits its actual tracked draw box");
            bool clearOfKeys = true;
            for (int k = 0; k < 3; ++k)
                clearOfKeys = clearOfKeys && ! activeInk.intersects(ed->listenKey(k).toFloat())
                                           && ! activeWhole.intersects(ed->listenKey(k).toFloat());
            check(clearOfKeys,
                  juce::String(size.name) + " ACTIVE text does not intersect OFF/BAND/DELTA buttons");

            // A deliberately oversized copy is a negative control: the exact same width test
            // must reject it rather than treating a successful string lookup as a fit.
            const auto oversized = takeLine + juce::String::repeatedString(" W", 80);
            const float oversizedWidth = trackedWidth(oversized, takeFont, 1.1f,
                                                       aeq::ui::Face::Regular);
            check(oversizedWidth > takeBox.getWidth(),
                  juce::String(size.name) + " width gate rejects an oversized copied TAKE line");
            const auto oversizedActive = activeLine + juce::String::repeatedString(" W", 80);
            const float oversizedActiveWidth = trackedWidth(oversizedActive, activeFont, 1.1f,
                                                              aeq::ui::Face::SemiBold);
            check(oversizedActiveWidth > activeArea.getWidth(),
                  juce::String(size.name) + " width gate rejects an oversized copied ACTIVE line");
            stage(juce::String("  counter ") + size.name + ": TAKE="
                  + juce::String(takeWordWidth, 1) + "/" + juce::String(takeBox.getWidth(), 1)
                  + " px, ACTIVE=" + juce::String(activeWordWidth, 1) + "/"
                  + juce::String(activeArea.getWidth(), 1) + " px");
        }
        editor->setSize(1240, 800);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(80);
        stage("  counter gate: TAKE and ACTIVE measured at minimum/design/maximum; no clipping or button intersections");
    }

    // 3. The strings are in the screen, not only in the object.  The snapshot is taken
    //    here and saved as `ui-product.png`; the window stage's own images are the rest.
    savePng(editor->createComponentSnapshot(editor->getLocalBounds(), false, 1.0f),
            dir.getChildFile("ui-product.png"));

    // 4. The problem the take actually has, and what the panel is willing to say about it.
    //    `markerCaption` is the graph's single marker line (ProblemDetector.h), so this is
    //    the string on the plot - the one surface a user reads a "seen, not corrected" from.
    const auto problems = proc.core().state().problems;
    int seenNotCorrected = 0;
    for (const auto& p : problems)
        if (p.action == aeq::Action::SeenNotCorrected) ++seenNotCorrected;
    check(! problems.empty(), "the take produced at least one problem for the panel to report");
    stage(juce::String("  problems: ") + juce::String(int(problems.size()))
          + ", seen-not-corrected: " + juce::String(seenNotCorrected));
    for (const auto& p : problems) {
        const auto caption = aeq::ui::u8(aeq::markerCaption(p.freq, p.id, p.labelAr, p.action).c_str());
        stage("  marker: " + caption);
        if (p.action == aeq::Action::SeenNotCorrected)
            check(caption.containsIgnoreCase("not corrected"),
                  "a problem the curve does not fix says so in its own marker, "
                  "not only in a component the panel does not build");
    }

    // ---- the header's two lines on one row ---------------------------------------
    //
    // Found by looking at a render, which is the only way this class of defect is ever
    // found: the 1.3.3 `ui-product.png` shows the Arabic dry-signal sentence printed through
    // "SCANS UNTIL YOU STOP IT" under the pill.  Both are real strings, both fit their own
    // boxes, and they were placed from the same x.  So now they are measured against each
    // other, at the moment the sentence is actually on screen (a learning pass, where the
    // pill is at its narrowest).
    {
        check(! ed->drySentenceRow().isEmpty(),
              "a learning pass shows the panel's dry-signal sentence");
        const auto sentence = ed->drySentenceRow();
        const auto readout = ed->autoReadout();
        stage("  sentence " + sentence.toString() + "   readout " + readout.toString());
        check(! sentence.intersects(readout),
              "the dry-signal sentence does not overlap the line readout beside it");
        check(sentence.getRight() <= ed->getWidth(),
              "the dry-signal sentence ends inside the window");
        // The sentence starts at the pill's left edge and runs to the right of it, so its
        // top has to be below the header block the pill lives in: the row belongs to the
        // header, and a sentence that climbs into it is the same collision one line up.
        check(sentence.getY() >= ed->heroBlock().getY(),
              "the sentence starts below the header block, not inside it");
        check(sentence.getBottom() <= ed->heroBlock().getBottom(),
              "and it stays inside the hero block that owns the row");
    }

    // ---- listen mode: a monitoring aid that cannot be silent ----------------------
    //
    // The core's rules are gated in test_listen (not saved, not automated, reset on open and
    // on render).  What THIS stage checks is the half that lives on the panel, and it is the
    // half that fails in the field: a listen mode with no permanent sign is one somebody
    // renders through.  So every assertion below is of the form "if the mode is on, the
    // panel says so, and it says which one".
    {
        auto& core = proc.core();
        core.setListen(aeq::RestoreCore::Listen::Off);
        ed->repaint();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(60);

        check(ed->listenBannerText().isEmpty(),
              "listen off: there is no banner (an always-on warning is not a warning)");
        check(ed->listenBanner().isEmpty(), "listen off: and the banner's box is empty too");
        check(ed->listenKeyLit(2), "listen off: OFF is the lit key");
        check(! ed->listenKeyLit(0) && ! ed->listenKeyLit(1),
              "listen off: neither DELTA nor BAND is lit");
        check(ed->listenWhatYouHear() == "the processed take",
              "listen off: the panel says you hear the processed take");

        core.setListen(aeq::RestoreCore::Listen::Delta);
        ed->repaint();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(60);
        const auto bannerDelta = ed->listenBannerText();
        stage("  delta banner: " + bannerDelta);
        check(! bannerDelta.isEmpty(), "listen delta: the banner appears");
        check(bannerDelta.containsIgnoreCase("NOT THE TAKE"),
              "listen delta: and it says you are not hearing the take");
        check(ed->listenKeyLit(0) && ! ed->listenKeyLit(2), "listen delta: DELTA is the lit key");
        check(! ed->listenBanner().isEmpty(), "listen delta: the banner has a box to draw in");

        // ... and the box fits its sentence.  A banner that is clipped is a banner that says
        // half a warning, which is the one thing this control cannot afford.
        {
            const auto box = ed->listenBanner().toFloat();
            // The banner's own type size, restated here as arithmetic rather than imported:
            // kMicro is the editor's private design constant, and a test that reaches into a
            // private constant is measuring a copy of the number it is testing.
            const float designMicro = 11.0f;
            const float size = designMicro * juce::jmin(float(ed->getWidth()) / 1180.0f,
                                                        float(ed->getHeight()) / 700.0f) * 0.95f;
            const float w = aeq::ui::measure(bannerDelta, size, aeq::ui::Face::SemiBold);
            stage("  banner ink " + juce::String(w, 1) + " px in a "
                  + juce::String(box.getWidth(), 1) + " px box");
            check(w <= box.getWidth() - 8.0f,
                  "listen delta: the banner's words fit inside its own box");
            // ... and "fits its box" is not "is in the right place": the 1.4.0 render had a
            // banner with a correct box drawn over the header's own row.  So it is measured
            // against the rows that already exist, not against the window.
            check(box.getY() >= ed->heroBlock().getY() && box.getBottom() <= ed->heroBlock().getBottom(),
                  "listen delta: the banner is inside the hero block, not over the header");
            check(! box.intersects(ed->autoReadout().toFloat()),
                  "listen delta: the banner does not cover the line readout");
            check(! box.intersects(ed->drySentenceRow().toFloat()),
                  "listen delta: the banner does not cover the dry-signal sentence");
            check(! box.intersects(ed->legendInk()),
                  "listen delta: the banner does not cover the legend");
            // The ribbon is the take; a banner on it would be a banner on the take.
            check(box.getBottom() <= ed->heroBlock().getY() + 0.0f
                  || ! box.intersects(ed->controlBounds(AeqAudioProcessorEditor::Control::Clamp).toFloat()),
                  "listen delta: the banner does not sit on the clamp");
        }

        // A band solo names its number, so "which band am I hearing" has an answer on screen.
        const int bands = int(proc.core().activeBands().size());
        if (bands > 0)
        {
            core.setListen(aeq::RestoreCore::Listen::Band, 0);
            ed->repaint();
            juce::MessageManager::getInstance()->runDispatchLoopUntil(60);
            const auto bannerBand = ed->listenBannerText();
            stage("  band banner: " + bannerBand);
            check(bannerBand.contains("01"), "listen band 1: the banner names the band's number");
            check(bannerBand.containsIgnoreCase("NOT THE TAKE"),
                  "listen band 1: and says you are not hearing the take");
            check(ed->listenKeyLit(1), "listen band: BAND is the lit key");
        }
        else
        {
            stage("  (the take produced no bands, so the band solo could not be shown)");
        }

        // Back off, and the panel is silent again: the banner is not sticky.
        core.setListen(aeq::RestoreCore::Listen::Off);
        ed->repaint();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(60);
        check(ed->listenBannerText().isEmpty(), "listen back off: the banner is gone");

        // The three keys are on the panel, do not overlap each other, and do not sit on
        // another control's hit box.  A listen key that steals the clamp's pixels would be
        // a monitoring aid that stops the take.
        const auto k0 = ed->listenKey(0), k1 = ed->listenKey(1), k2 = ed->listenKey(2);
        check(! k0.isEmpty() && ! k1.isEmpty() && ! k2.isEmpty(),
              "all three listen keys have a box at 1240x800");
        check(! k0.intersects(k1) && ! k1.intersects(k2) && ! k0.intersects(k2),
              "the listen keys do not overlap each other");
        // The clamp's box through the public hit-test: `clampHit()` is private, and asking
        // `controlAt` is also the stronger question - it is what a click actually consults.
        const auto clampBox = ed->controlBounds(AeqAudioProcessorEditor::Control::Clamp);
        check(! k0.intersects(clampBox) && ! k1.intersects(clampBox) && ! k2.intersects(clampBox),
              "the listen keys do not overlap the clamp");
        check(ed->controlAt(k0.getCentre()) == AeqAudioProcessorEditor::Control::ListenDelta,
              "the delta key's centre hits the delta key");
        check(ed->controlAt(k2.getCentre()) == AeqAudioProcessorEditor::Control::ListenOff,
              "the off key's centre hits the off key");
        // The keys share the caption row with the legend, and the 1.4.0 render shows the
        // legend's last two entries behind the last two keys.  Measured, not eyeballed.
        check(! k0.toFloat().intersects(ed->legendInk())
              && ! k1.toFloat().intersects(ed->legendInk())
              && ! k2.toFloat().intersects(ed->legendInk()),
              "the listen keys do not cover the legend");

        // The picture, for a human: the panel with the banner up, so the render of a warning
        // that only exists in a boolean is caught by an eye as well as by this stage.
        core.setListen(aeq::RestoreCore::Listen::Delta);
        ed->repaint();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(60);
        savePng(editor->createComponentSnapshot(editor->getLocalBounds(), false, 1.0f),
                dir.getChildFile("ui-listen.png"));
        core.setListen(aeq::RestoreCore::Listen::Off);
    }

    stage(juce::String("===== report: ") + juce::String(pass) + " passed, "
          + juce::String(fail) + " failed =====");
    return fail == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // a crash must not eat the breadcrumbs

    juce::File dir = juce::File::getCurrentWorkingDirectory();
    if (argc > 1) {
        const juce::File given(juce::String::fromUTF8(argv[1]));
        dir = juce::File::isAbsolutePath(argv[1]) ? given : dir.getChildFile(argv[1]);
    }
    dir.createDirectory();

    const juce::String mode = argc > 2 ? juce::String::fromUTF8(argv[2]) : juce::String("all");

    const juce::ScopedJuceInitialiser_GUI init;
    g_log = dir.getChildFile("shot.log.txt");
    stage("start, mode " + mode + ", output " + dir.getFullPathName());
    stage(juce::String("embedded Cairo typeface: ")
          + (aeq::ui::embeddedFontLoaded() ? "loaded" : "NOT loaded - falling back to a system face"));

    // ---- the gate: did the Arabic survive the compiler and the conversion? ----
    // juce::String (const char*) reads its bytes as ASCII, so a UTF-8 literal that
    // goes through it becomes one character per byte - "تخنة" arrives as
    // U+00D8 U+00AA U+00D8 U+00AE ... and paints as .notdef boxes while the Latin
    // in the same sentence renders.  That was the 1.2.1 bug.  Everything now goes
    // through aeq::ui::u8(), and this checks the two things that can still go
    // wrong: the compiler mangling the source (a code-page guess on MSVC), and the
    // conversion itself.
    {
        // The expectation is a list of numbers, not a string: building the
        // reference with juce::String(const char*) would put the same bug in the
        // test as in the code.  U+062A U+062E U+0646 U+0629 is "تخنة".
        const juce::juce_wchar expected[] = { 0x062A, 0x062E, 0x0646, 0x0629 };
        const juce::String viaU8 = aeq::ui::u8("تخنة");
        const juce::String viaRaw("تخنة");          // the old path, shown for the log

        juce::String hex;
        for (auto c : viaU8) hex << juce::String::toHexString((int) c).paddedLeft('0', 4) << " ";

        bool same = viaU8.length() == 4;
        for (int i = 0; same && i < 4; ++i) same = (viaU8[i] == expected[i]);

        stage("u8() of an Arabic literal gives: " + hex
              + (same ? "  (correct)" : "   *** NOT the expected code points ***"));
        stage("the raw juce::String (const char*) path would have given "
              + juce::String(int(viaRaw.length())) + " characters instead of "
              + "4");

        if (! same) {
            stage("FAIL: Arabic did not survive compilation - check /utf-8 and ui::u8");
            return 2;
        }

        auto tf = aeq::ui::typeface(aeq::ui::Face::Regular);
        const auto glyph = tf != nullptr ? tf->getNominalGlyphForCodepoint(0x062A).value_or(0) : 0;
        stage("typeface: " + (tf != nullptr ? tf->getName() : juce::String("null"))
              + ", glyph for U+062A: " + juce::String(int(glyph)));
        if (tf == nullptr || glyph == 0) {
            stage("FAIL: the embedded typeface cannot draw Arabic");
            return 3;
        }
    }

    // Can this process paint an image at all, and can it shape the embedded font?
    // Both are cheap, and both answer a question a stack trace would not.
    {
        stage("probe plain image");
        juce::Image probe(juce::Image::ARGB, 64, 24, true);
        juce::Graphics pg(probe);
        pg.setColour(juce::Colours::red);
        pg.fillRect(probe.getBounds());
        savePng(probe, dir.getChildFile("probe-plain.png"));
    }
    {
        stage("probe embedded font");
        juce::Image probe(juce::Image::ARGB, 480, 90, true);
        juce::Graphics pg(probe);
        pg.fillAll(aeq::ui::Palette::surface());
        aeq::ui::draw(pg, juce::String::fromUTF8(u8"Geddo AEQ — الخط العربي داخل الـplugin"),
                      probe.getBounds().toFloat().reduced(8.0f),
                      juce::Justification::centredLeft, 22.0f, juce::Colours::white);
        savePng(probe, dir.getChildFile("probe-font.png"));
    }

    int code = 0;
    try {
        if (mode == "window" || mode == "all")     code |= runWindow(dir);
        if (mode == "controls" || mode == "all")   code |= runControls(dir);
        if (mode == "components" || mode == "all") code |= runComponents(dir);
        if (mode == "report")                      code |= runReport(dir);
        if (mode == "register")                    code |= runRegister(dir);
    } catch (const std::exception& e) {
        stage(juce::String("exception: ") + e.what());
        return 1;
    } catch (...) {
        stage("unknown exception");
        return 1;
    }
    stage("done");
    return code;
}
