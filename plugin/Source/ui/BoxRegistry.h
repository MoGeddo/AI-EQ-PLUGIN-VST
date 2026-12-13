// BoxRegistry.h - one list of every box the panel draws or hit-tests, and a test that no two
// of them are in the same place.
//
// WHY THIS EXISTS. Four releases in a row - 1.2.53, 1.3.3, 1.4.0, 1.4.1 - shipped a panel
// with two things printed on top of each other, and every one of them was found by a human
// looking at a screenshot. The gates that were supposed to catch it asked each box the wrong
// question: does it fit the window, does it fit its container, is it non-empty. A box can
// answer yes to all three and still sit on its neighbour, because none of those questions
// compares two boxes.
//
// The fix is not another check. It is that the boxes stop being scattered across twenty
// functions and become a LIST - one place that knows every rectangle the editor owns - and
// then the question "do any two of them intersect" is asked of the whole list, at every
// window size, in both languages.
//
// WHAT MAY TOUCH. Not every overlap is a bug. A hit target is deliberately larger than the
// ink it represents (a knob's grab area covers its label's row); a card's background contains
// its own text; the legend is drawn inside the caption row that holds it. So a box declares
//   - its ROW: boxes on the same row are compared with each other;
//   - whether it CONTAINS others (a container is allowed to overlap its children);
//   - whether it is INK or a HIT TARGET (only ink collides with ink: two hit targets may
//     overlap where two drawn words may not).
// Anything the registry cannot classify is treated as collide-with-everything, because a
// silent exemption is how the next overlap ships.

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <string>
#include <vector>

namespace aeq::ui {

enum class BoxLayer {
    ink,        // something the user reads: words, a lamp, a pill, a banner
    hit,        // a target the user presses; may be larger than its ink
    container   // a region that owns other boxes (hero, well, a card)
};

enum class BoxRow {
    header,
    hero,
    caption,
    ribbon,
    chips,
    footer,
    overlay     // painted above everything; compared only against other overlays
};

// How the box reacts to longer text.  This is a property of the CODE, not of the string, and
// it is the thing three versions of a margin probe got wrong by assuming every box grows:
//
//   autoMeasured - the width comes from the text (a pill sized around its word, a sentence
//                  sized around its ink).  A longer string WIDENS it, so the question is
//                  whether the row still has room.
//   fixed        - the width is a constant (a key, a banner spanning its column).  A longer
//                  string CLIPS inside the same box, so the question is "does the word fit",
//                  which `report` already asks - NOT a row-margin question.
enum class BoxSizing { autoMeasured, fixed };

// Which edge a box is pinned to.  A right-aligned box cannot grow to the right when its text
// gets longer - the text is laid out from the same right edge, so the box extends LEFT.  This
// is the fact four probes in a row (1.4.4, 1.4.5, 1.4.6, 1.4.7) failed to ask, and each time
// the answer was a pair of boxes that are legitimately adjacent, not an overlap.
enum class BoxAlign { left, right, centred };

// How much width a longer string may take from ITS OWN ROW, and it must be a number the layout
// can honour, not a hope.
//
// Five versions of a margin probe tried to answer "what if the text were 30% longer" by
// growing rectangles and re-testing them, and every version was wrong, each in a different way:
// growing right only (wrong for right-aligned runs), growing both ways (wrong for fixed-size
// controls, which clip instead of growing), asking "fits the row" (wrong near an empty edge),
// and finally holding the neighbours still while a box grew - which reported the three listen
// keys as colliding when the only thing that happens is that they re-position, keeping exactly
// their 6 px gap.  The simulation was measuring the simulation.
//
// So the answer is a RESERVED NUMBER per row instead: the layout declares how much of its width
// is held back for longer text, reserves it, and a gate checks that the ordinary (100%) content
// fits inside the remainder.  That is a fact about the layout and it cannot be faked by a
// rectangle arithmetic exercise.


struct Box {
    std::string name;      // what it is, in the words the panel would use
    juce::Rectangle<int> rect;
    BoxLayer layer = BoxLayer::ink;
    BoxRow row = BoxRow::hero;
    BoxSizing sizing = BoxSizing::fixed;
    BoxAlign align = BoxAlign::left;
};

class BoxRegistry {
public:
    // The bounds of each row, so "does this box fit the row it lives in" is a question the
    // registry can answer about itself.  Kept here rather than in the editor because a
    // container that lives in the editor is a container a test cannot see.
    void setRowBounds (BoxRow r, juce::Rectangle<int> bounds) { rows_[int (r)] = bounds; }
    [[nodiscard]] juce::Rectangle<int> rowBounds (BoxRow r) const { return rows_[int (r)]; }
    void setRowReserve (BoxRow r, int px) { reserves_[int (r)] = px; }
    [[nodiscard]] int rowReserve (BoxRow r) const { return reserves_[int (r)]; }
    void add (std::string name, juce::Rectangle<int> r, BoxLayer layer, BoxRow row,
              BoxSizing sizing = BoxSizing::fixed, BoxAlign align = BoxAlign::left) {
        boxes_.push_back ({ std::move (name), r, layer, row, sizing, align });
    }

    void clear() { boxes_.clear(); }
    [[nodiscard]] const std::vector<Box>& all() const { return boxes_; }
    [[nodiscard]] bool empty() const { return boxes_.empty(); }

    // Every pair that must not share a pixel.  Deliberately narrow, because a wide rule that
    // fires on legitimate layout gets disabled by the next person who needs to ship:
    //   - empty boxes are ignored (a banner that is not shown is not drawn);
    //   - two HIT boxes may overlap (a knob and its own label share a grab area);
    //   - a CONTAINER may overlap anything in its own row (it is the row);
    //   - boxes on different rows are not compared: the rows are placed by the layout and
    //     are already proven not to overlap by `blocks()`.
    [[nodiscard]] std::vector<std::pair<Box, Box>> collisions() const {
        std::vector<std::pair<Box, Box>> out;
        for (size_t i = 0; i < boxes_.size(); ++i) {
            const auto& a = boxes_[i];
            if (a.rect.isEmpty()) continue;
            for (size_t j = i + 1; j < boxes_.size(); ++j) {
                const auto& b = boxes_[j];
                if (b.rect.isEmpty()) continue;
                if (a.row != b.row) continue;
                if (a.layer == BoxLayer::hit && b.layer == BoxLayer::hit) continue;
                if (a.layer == BoxLayer::container) continue;
                if (b.layer == BoxLayer::container) continue;
                // A one-pixel touch is not an overlap: adjacent boxes share an edge on
                // purpose, and a rule that flags them is a rule that cannot be kept.
                if (a.rect.getIntersection (b.rect).getWidth() > 1
                    && a.rect.getIntersection (b.rect).getHeight() > 1)
                    out.push_back ({ a, b });
            }
        }
        return out;
    }

private:
    std::vector<Box> boxes_;
    juce::Rectangle<int> rows_[7];   // indexed by BoxRow
    int reserves_[7] {};             // width held back in each row for longer text
};

} // namespace aeq::ui
