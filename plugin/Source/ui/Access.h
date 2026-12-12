#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// Keyboard and screen-reader access to the two things that were mouse-only.
//
// What this file is for
// ---------------------
// A DAW plugin is a window a blind engineer has to work in, and this one had two holes:
//
//   1. the band trims.  A band is moved by dragging a chip; `setBandTrim` is the only way
//      a value changes, and nothing but a mouse drag ever called it.  A person using a
//      screen reader could hear the bands being described and could not change one.
//   2. the custom controls.  The three knobs are JUCE sliders and JUCE gives them a
//      handler for free; the clamp, the bypass key, the reference pill, the chips and the
//      curve are painted `Component`s, and without a handler VoiceOver says nothing at
//      all about them.
//
// Why the logic lives here, outside the window
// --------------------------------------------
// An accessibility claim that can only be checked by turning VoiceOver on is a claim that
// is checked once, by the person who wrote it, on the machine they wrote it on.  The parts
// that can be plain C++ are plain C++: which key does what, how much a press moves a trim,
// what a control is called, and what a reader is told about it.  The editor then applies
// the answer.  `test_bounds` asserts the answers.
//
// Plain C++ on purpose: no JUCE, no window, so the gate that builds without a GUI links it.

namespace aeq::a11y
{

// ---- what a control is called and what it says -------------------------------
//
// A reader announces a role, a name and a value.  The names are the same words the panel
// prints, because a sighted user and a screen-reader user must be able to read the same
// sentence to each other - two vocabularies for one product is how a tutorial stops
// matching the thing it is a tutorial for.
enum class Role { Knob, Button, Toggle, Band, Graph, List, Group };

struct Described
{
    Role        role = Role::Group;
    std::string name;       // short: "الشد" (strength), "الختم" (clamp)
    std::string value;      // current, in the product's own units: "70 %", "-2.0 dB"
    std::string help;       // the one sentence a reader reads on request
    bool        actionable = false;   // can be pressed / turned / dragged by keyboard
};

// A band chip: the thing a person drags.  Its name is its place in the curve, its value is
// the trim, and its help states the keyboard rule so nobody has to guess it.
inline Described band (int index, double hz, double gainDb, double trimDb)
{
    Described d;
    d.role = Role::Band;
    d.name = "باند " + std::to_string (index + 1);
    char buf[96];
    std::snprintf (buf, sizeof buf, "%.0f Hz · %+.1f dB · تعديل %+.1f dB", hz, gainDb, trimDb);
    d.value = buf;
    d.help = "بالأسهم: يمين وشمال يختاروا الباند، فوق وتحت يزوّدوا أو يقلّلوا التعديل، "
             "صفر يرجّعه، ومفتاح Delete يشيل التعديل";
    d.actionable = true;
    return d;
}

// The panel-level description, for the thing that has no widgets at all.
inline Described status (const std::string& stateWord, const std::string& drySentence)
{
    Described d;
    d.role = Role::Group;
    d.name = "حالة البلجن";
    d.value = stateWord;
    d.help = drySentence.empty() ? "المعالجة شغالة" : drySentence;
    return d;
}

// ---- what a key does ---------------------------------------------------------
//
// The rule the user asked for by name: the trims must be reachable without a mouse.  The
// choice of keys is not arbitrary - arrows are what a screen reader's own "adjust" gesture
// maps to on every platform, and every other key here already means the same thing
// somewhere in the product (space is the clamp, which was already true).
enum class Command
{
    None,
    NextBand, PreviousBand,
    TrimUp, TrimDown,        // a fine step
    TrimUpCoarse, TrimDownCoarse,
    TrimZero,                // "put it back"
    ToggleClamp, ToggleBypass,
    AnnounceStatus
};

struct KeyEvent
{
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
    int  code = 0;           // the key's code, in this file's own numbering (see kKey*)
};

// The codes are the window's own, passed straight through; these aliases exist so the
// tests can be written without including JUCE, and so this file states in one place which
// keys it is talking about.
enum : int
{
    kKeyLeft = 1, kKeyRight, kKeyUp, kKeyDown,
    kKeyTab, kKeySpace, kKeyDelete, kKeyBackspace, kKeyReturn,
    kKeyZero, kKeyB, kKeySlash
};

// 1 dB a press, 5 dB with Shift held.  A trim is a nudge, not a mix move: the range is
// +/-12 dB and stepping it 1 dB at a time is 24 presses to cross, which is long but never
// dangerous.  Coarse exists so a blind user can get across the range without counting.
inline double stepFor (bool shift) { return shift ? 5.0 : 1.0; }

inline Command commandFor (const KeyEvent& k)
{
    switch (k.code)
    {
        case kKeyRight:  return Command::NextBand;
        case kKeyLeft:   return Command::PreviousBand;
        case kKeyUp:     return k.shift ? Command::TrimUpCoarse : Command::TrimUp;
        case kKeyDown:   return k.shift ? Command::TrimDownCoarse : Command::TrimDown;
        case kKeySpace:  return Command::ToggleClamp;
        case kKeyB:      return Command::ToggleBypass;
        case kKeyDelete:
        case kKeyBackspace: return Command::TrimZero;
        case kKeyZero:   return k.ctrl ? Command::TrimZero : Command::None;
        case kKeySlash:  return Command::AnnounceStatus;
        default:         return Command::None;
    }
}

// How the trim changes.  The clamp is the product's own limit and the same one the mouse
// drag uses (`jlimit(-12.0, 12.0, ...)`), so a key and a drag can never disagree about how
// far a band may go - which is the classic way a keyboard path becomes a second, looser
// implementation of a rule.
inline double applyToTrim (double current, Command c, bool shift)
{
    const double step = stepFor (shift);
    switch (c)
    {
        case Command::TrimUp:         return std::min (12.0, current + step);
        case Command::TrimUpCoarse:   return std::min (12.0, current + step);
        case Command::TrimDown:       return std::max (-12.0, current - step);
        case Command::TrimDownCoarse: return std::max (-12.0, current - step);
        case Command::TrimZero:       return 0.0;
        default:                      return current;
    }
}

// Which band is selected next.  Wrapping is deliberate: a reader user pressing Right at
// the end should hear the first band, not silence - "nothing happened" is the report that
// made the keys look broken in the first place.
inline int nextIndex (int current, int count, bool forward)
{
    if (count <= 0) return -1;
    if (current < 0 || current >= count) return forward ? 0 : count - 1;
    return forward ? (current + 1) % count : (current + count - 1) % count;
}

// ---- what changed, in words --------------------------------------------------
//
// Every key that changes something has to say what it changed.  The panel's tooltip is
// already the product's channel for that ("keys that give nothing back" was a complaint
// about exactly this), so the sentence is built here and shown there.
inline std::string announce (Command c, int bandIndex, double newTrim, int bandCount)
{
    char buf[160];
    switch (c)
    {
        case Command::NextBand:
        case Command::PreviousBand:
            std::snprintf (buf, sizeof buf, "باند %d من %d", bandIndex + 1, bandCount);
            return buf;
        case Command::TrimUp:
        case Command::TrimDown:
        case Command::TrimUpCoarse:
        case Command::TrimDownCoarse:
            std::snprintf (buf, sizeof buf, "باند %d: تعديل %+.1f dB", bandIndex + 1, newTrim);
            return buf;
        case Command::TrimZero:
            std::snprintf (buf, sizeof buf, "باند %d: التعديل اترجّع لصفر", bandIndex + 1);
            return buf;
        case Command::ToggleClamp:  return "الختم اتغيّر";
        case Command::ToggleBypass: return "التخطّي اتغيّر";
        case Command::AnnounceStatus: return "حالة البلجن";
        default: return {};
    }
}

// ---- a focus order -----------------------------------------------------------
//
// Tab must reach every actionable control in an order that makes sense read aloud, and it
// must not land on something a reader cannot describe.  This is the order, and the gate
// asserts it covers exactly the controls the panel says are actionable.
inline std::vector<std::string> focusOrder()
{
    return { "clamp", "bypass", "amount", "auto_stop", "stable", "reference",
             "bands", "curve", "problems" };
}

} // namespace aeq::a11y
