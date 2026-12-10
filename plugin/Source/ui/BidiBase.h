#pragma once

// BidiBase.h - which base direction the shaper gives a string, as arithmetic.
//
// Every string in this panel is laid out on JUCE's TextLayout path, and that path takes a
// paragraph's base direction from the FIRST STRONG CHARACTER (UAX #9 rules P2/P3).  When
// that character is Latin or a figure, ArabicText.cpp prefixes the paragraph with a
// RIGHT-TO-LEFT MARK so an Arabic sentence that begins with a number is not laid out as if
// it were English - that is the fix for a Windows crash and for a report that read
// backwards (see the comment over withRtlBase in ArabicText.cpp).
//
// The same rule, applied to a Latin caption, reverses it: "285 Hz  Boom" is a strong LTR
// start, so the funnel marked it RTL and the 1.2.86 render drew "Boom Hz 285".  The rule is
// three lines of character arithmetic and it had never been walked, because the only thing
// that used it needed JUCE to compile.  So it lives here, free of JUCE, and test_arabic.cpp
// walks it on a machine with no DAW and no Windows.

namespace aeq::ui {

// True when the shaper will give this string a left-to-right base paragraph (i.e. when
// withRtlBase is about to prefix it with RLM).
inline bool givenRtlBase (const char* utf8)
{
    if (utf8 == nullptr || *utf8 == '\0') return false;
    const unsigned char c = (unsigned char) *utf8;
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

// True when the string contains an Arabic letter, tested on the UTF-8 bytes: U+0600..U+06FF
// is encoded as D8/D9 followed by a continuation byte.
inline bool hasArabic (const char* utf8)
{
    if (utf8 == nullptr) return false;
    for (const char* p = utf8; *p != '\0'; ) {
        const unsigned char c = (unsigned char) *p;
        if (c < 0x80) { ++p; continue; }
        if ((c == 0xD8 || c == 0xD9) && ((unsigned char) p[1] & 0xC0) == 0x80) return true;
        if ((c & 0xE0) == 0xC0) { p += 2; continue; }
        if ((c & 0xF0) == 0xE0) { p += 3; continue; }
        if ((c & 0xF8) == 0xF0) { p += 4; continue; }
        ++p;
    }
    return false;
}

// The decision the funnel actually makes: prefix a RIGHT-TO-LEFT MARK or not.
//
// The mark exists for an ARABIC sentence that happens to begin with a figure - "202 Hz ثابت
// على مدى الأداء" - because without it bidi gives that paragraph a left-to-right base and
// both the reading order and the Windows text stack break.  It must never be applied to a
// string with no Arabic in it: "285 Hz  Boom" is a Latin caption whose first strong
// character is already LTR, and an RLM in front of it turns the whole line around - which is
// exactly what the panel drew ("Boom Hz 285") until this rule existed.
//
// So: the mark is for mixed strings, and only those.
inline bool wantsRtlMark (const char* utf8)
{
    return hasArabic (utf8) && givenRtlBase (utf8);
}

} // namespace aeq::ui
