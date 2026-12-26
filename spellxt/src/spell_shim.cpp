/*
 * spell_shim.cpp - the flat C ABI that src/spellxt.lcb binds, over
 * Hunspell's C++ API. Part of spellxt for OpenXTalk (OXT).
 *
 * Hunspell (MPL 1.1 / GPL 2.0+ / LGPL 2.1+, the choice left open) is
 * built from source at a pinned commit (CMakeLists.txt) and linked
 * STATICALLY into this one library: spellxt.{so,dll,dylib}, exporting spx_*
 * and nothing else (src/spellxt.map, the derived ld64 list, MSVC's
 * dllexport). No dictionary is inside it: a stack downloads the ones it
 * needs and names their two files (docs/getting-started.md).
 *
 * The shape every export keeps (the binding and the gates rely on it):
 *
 *   - A speller is a positive int: a KIND in the top bits, a generation
 *     above a slot index. A handle of the wrong kind, a closed one or 0 is
 *     refused: getters answer 0 or empty, actions do nothing and say so in
 *     spx_last_error (suite rule 4).
 *   - A text result is a const char * into ONE buffer the shim owns (the
 *     next text call overwrites it), measured by spx_text_length. The
 *     binding copies it at once; it is never a string the caller frees.
 *   - Every export is wrapped in guard(): Hunspell is C++ and so is the
 *     shim, and nothing may throw across extern "C" (suite rule 2).
 *   - Nothing here calls out of the library and there is no thread (suite
 *     rule 1): every call runs to its end inside the call.
 *   - Every text in is UTF-8 and is CHECKED to be before a byte of it is
 *     used; every text out is UTF-8, whatever the dictionary is written in.
 *
 * Checking a whole text (spx_check_text) answers with the ranges of the
 * misspelled words IN A FIELD'S OWN UNITS, ready for `the flaggedRanges`.
 * A field counts chars, and which code units make one char is the engine's
 * to say (its rules differ between LiveCode 9, HyperXTalk and OXT-Beyond,
 * and between versions of each), so the shim never guesses: where every
 * unit of a line is certain to be one char it does the sum itself, and for
 * every other line it leaves a JOB the binding does with the engine's own
 * chunks and hands back (spx_check_job_count, spx_check_job_step). The
 * arithmetic is all here, where a native test can play the engine's part.
 */

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(_WIN32)
    #include <windows.h>
#endif

#include <hunspell.hxx>

#if defined(_WIN32)
    #define SPX_API __declspec(dllexport)
#else
    #define SPX_API __attribute__((visibility("default")))
#endif

/* The binding and this library must come from the same release. The number
 * is compared by checkABI() in src/spellxt.lcb; bump both together. */
#define SPX_ABI_VERSION 1

/* ---------------------------------------------------------------------
 * The limits, by name. Each is a refusal with a reason, never a crash.
 * ------------------------------------------------------------------- */
#define SPX_MAX_SPELLERS 64               /* open at once */
#define SPX_MAX_SLOTS 0xFFFFu             /* ever: a slot whose generations are used up is not used again */
#define SPX_MAX_PATH_BYTES 4096           /* one file path */
#define SPX_MAX_AFF_BYTES (256u << 20)    /* an .aff file */
#define SPX_MAX_DIC_BYTES (1024u << 20)   /* a .dic file */
#define SPX_MAX_WORD_BYTES 256            /* a word handed to Hunspell (its own limit is 300) */
#define SPX_MAX_TEXT_BYTES (64u << 20)    /* one text to check */
#define SPX_MAX_WORDS_BYTES (16u << 20)   /* one list for spx_add_words */
#define SPX_MAX_RANGES 1000000u           /* misspelled words kept from one text */
#define SPX_MAX_RUN_TOKENS 16             /* words joined by single dots, tried as one */
#define SPX_CACHE_WORDS 200000u           /* answers remembered for one speller */

#if defined(SPX_WRAP_MEMCHR)
/* Android only (CMakeLists.txt, --wrap=memchr). C makes the int memchr is
 * given an unsigned char before it looks for it; the memchr of Android 5.0
 * and 5.1 on x86_64 does not (bionic's libc/bionic/memchr.c; Android 6.0 has
 * another), and compares each byte, 0 to 255, with the whole int. A char is
 * signed there, so one past ASCII arrives below 0 and is never found:
 * std::string::find of a typographic apostrophe said there was none, in this
 * file and in Hunspell alike, and "don't" typed with one was marked (CI's
 * Android 5.0 emulator, 2026-12-26). Every call this library makes comes
 * here, and the device's own function is handed the byte. (32-bit ARM had
 * the same function, but a char is unsigned there.) */
extern "C" {
void *__real_memchr(const void *s, int c, size_t n);
void *__wrap_memchr(const void *s, int c, size_t n);
void *__wrap_memchr(const void *s, int c, size_t n)
{
    return __real_memchr(s, (unsigned char)c, n);
}
}
#endif

namespace {

/* ---------------------------------------------------------------------
 * Text out, errors
 * ------------------------------------------------------------------- */
std::string g_text;
std::string g_error;

const char *set_text(const std::string &s)
{
    g_text = s;
    return g_text.c_str();
}

const char *empty_text()
{
    g_text.clear();
    return g_text.c_str();
}

void set_error(const std::string &s)
{
    g_error = s;
}

void clear_error()
{
    g_error.clear();
}

/* Every export runs inside this: a throw becomes the export's failure
 * value and an error text, never an unwinding across the C boundary. */
template <typename R, typename F>
R guard(R fail, F body)
{
    try {
        return body();
    } catch (const std::bad_alloc &) {
        try { set_error("out of memory"); } catch (...) {}
        return fail;
    } catch (const std::exception &e) {
        try { set_error(std::string("internal error: ") + e.what()); } catch (...) {}
        return fail;
    } catch (...) {
        try { set_error("internal error"); } catch (...) {}
        return fail;
    }
}

/* ---------------------------------------------------------------------
 * Characters: which are letters, and which are certain to be one char
 * ------------------------------------------------------------------- */
#include "spell_unicode.inc"

enum { C_OTHER = 0, C_UPPER = 1, C_LOWER = 2, C_LETTER = 3, C_MARK = 4, C_DIGIT = 5, C_UNSPACED = 6 };

/* The code units that are ONE char each in a field of every engine this
 * library meets, whatever its grapheme rules: assigned, in the BMP, and
 * never part of a longer cluster (no mark, no joiner, no jamo, no CR, no
 * control but the tab). Deliberately narrow: a line with anything else is
 * counted by the engine itself, which is always right; this list only
 * saves that work for the text most fields hold. */
const struct { uint16_t lo, hi; } k_simple[] = {
    { 0x0009, 0x0009 }, { 0x0020, 0x007E },
    { 0x00A0, 0x00AC }, { 0x00AE, 0x02FF },     /* Latin-1 without the soft hyphen, Latin Extended, IPA */
    { 0x0370, 0x03FF },                         /* Greek */
    { 0x0400, 0x0482 }, { 0x048A, 0x052F },     /* Cyrillic without its combining marks */
    { 0x0531, 0x058F },                         /* Armenian */
    { 0x05D0, 0x05EA }, { 0x05EF, 0x05F4 },     /* Hebrew letters (points are marks: not here) */
    { 0x060C, 0x060C }, { 0x061B, 0x061B }, { 0x061E, 0x064A },
    { 0x0660, 0x066F }, { 0x0671, 0x06D5 }, { 0x06EE, 0x06FF },   /* Arabic letters (harakat are marks) */
    { 0x10A0, 0x10FF },                         /* Georgian */
    { 0x1E00, 0x1FFF },                         /* Latin Extended Additional, Greek Extended */
    { 0x2010, 0x2027 }, { 0x2030, 0x205E },     /* dashes, quotes, bullets (not the joiners or the format marks) */
    { 0x20A0, 0x20C0 },                         /* currency */
    { 0x2100, 0x218B },                         /* letterlike, number forms */
    { 0x2190, 0x22FF },                         /* arrows, mathematical operators */
    { 0x3001, 0x3029 }, { 0x3030, 0x303F },     /* CJK punctuation without its tone marks */
    { 0x3041, 0x3096 }, { 0x309B, 0x30FF },     /* kana without the combining voiced marks */
    { 0x3105, 0x312F },                         /* Bopomofo */
    { 0x3400, 0x4DBF }, { 0x4E00, 0x9FFF },     /* Han */
    { 0xAC00, 0xD7A3 },                         /* Hangul syllables (not the conjoining jamo) */
    { 0xFF01, 0xFF9D },                         /* fullwidth forms without the halfwidth voiced marks */
};

/* What puts the parts of a character together again (k_canonical, `made`). */
enum { MADE_NEVER = 0, MADE_BY_NFC = 1, MADE_ELSEWHERE = 2 };

/* The BMP, one byte a code point: its class in the low three bits, whether it
 * is simple, and what a dictionary that has it says of its own way to write
 * (Ways): B_MADE, NFC makes it of two; B_JOINED, NFC never leaves it, and yet
 * a dictionary may have it; B_COPIED, NFC's own, of which there is a second
 * copy that is B_JOINED. */
enum { B_CLASS = 0x07, B_COPIED = 0x10, B_JOINED = 0x20, B_MADE = 0x40, B_SIMPLE = 0x80 };
uint8_t g_bmp[0x10000];

/* The rows of k_canonical in the order of the parts, for the way back. */
const size_t k_canonical_rows = sizeof k_canonical / sizeof k_canonical[0];
uint16_t g_by_parts[k_canonical_rows];

struct TablesInit {
    TablesInit()
    {
        for (const spx_class_range &r : k_class_ranges) {
            if (r.lo > 0xFFFF)
                break;
            uint32_t hi = r.hi > 0xFFFF ? 0xFFFF : r.hi;
            for (uint32_t cp = r.lo; cp <= hi; cp++)
                g_bmp[cp] = r.cls;
        }
        for (const auto &r : k_simple)
            for (uint32_t cp = r.lo; cp <= r.hi; cp++)
                g_bmp[cp] |= B_SIMPLE;
        for (size_t k = 0; k < k_canonical_rows; k++) {
            const spx_canonical &r = k_canonical[k];
            g_by_parts[k] = (uint16_t)k;
            if (r.cp > 0xFFFF)
                continue;
            if (r.made == MADE_BY_NFC)
                g_bmp[r.cp] |= B_MADE;
            if (r.made == MADE_ELSEWHERE) {
                g_bmp[r.cp] |= B_JOINED;
                if (!r.second)
                    g_bmp[r.first] |= B_COPIED;
            }
        }
        std::sort(g_by_parts, g_by_parts + k_canonical_rows, [](uint16_t a, uint16_t b) {
            const spx_canonical &x = k_canonical[a], &y = k_canonical[b];
            return x.first != y.first ? x.first < y.first : x.second < y.second;
        });
    }
} g_tables_init;

int class_of(uint32_t cp)
{
    if (cp < 0x10000)
        return g_bmp[cp] & B_CLASS;
    size_t lo = 0, hi = sizeof k_class_ranges / sizeof k_class_ranges[0];
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (cp > k_class_ranges[mid].hi)
            lo = mid + 1;
        else if (cp < k_class_ranges[mid].lo)
            hi = mid;
        else
            return k_class_ranges[mid].cls;
    }
    return C_OTHER;
}

inline bool is_simple(uint32_t cp)
{
    return cp < 0x10000 && (g_bmp[cp] & B_SIMPLE) != 0;
}

/* A character a word is made of: a letter, a mark on one, a digit. */
inline bool is_word_class(int cls)
{
    return cls >= C_UPPER && cls <= C_DIGIT;
}

/* A character a word can begin with. Not a mark: a mark belongs to the
 * character before it, so one that follows a bracket or a space is that
 * character's, and the word begins after it. */
inline bool is_word_start(int cls)
{
    return is_word_class(cls) && cls != C_MARK;
}

inline bool is_space(uint32_t cp)
{
    return cp == 0x20 || (cp >= 0x09 && cp <= 0x0D) || cp == 0x85 || cp == 0xA0 || cp == 0x1680 ||
           (cp >= 0x2000 && cp <= 0x200A) || cp == 0x2028 || cp == 0x2029 || cp == 0x202F ||
           cp == 0x205F || cp == 0x3000;
}

/* What people type as an apostrophe: the plain one, the typographic one, the
 * letter-like one of Breton and Ukrainian texts (U+02BC), and Hebrew's own
 * two marks. */
inline bool is_apostrophe(uint32_t cp)
{
    return cp == '\'' || cp == 0x2019 || cp == 0x02BC || cp == 0x05F3 || cp == 0x05F4;
}

inline bool is_hyphen(uint32_t cp)
{
    return cp == '-' || cp == 0x2010 || cp == 0x2011;
}

/* UTF-16 code units a code point takes: what an engine string counts. */
inline uint32_t units(uint32_t cp)
{
    return cp >= 0x10000 ? 2 : 1;
}

/* ---------------------------------------------------------------------
 * UTF-8
 * ------------------------------------------------------------------- */

/* One code point of s[i..n): its length in bytes, or 0 where the bytes are
 * not UTF-8. Overlong forms and values past U+10FFFF are refused. Half of
 * a surrogate pair written as three bytes is refused too unless `lenient`:
 * that is how an engine string holding a lone half arrives, where it must
 * still count as the one unit it is. */
inline int decode(const unsigned char *s, size_t n, size_t i, uint32_t &cp, bool lenient)
{
    unsigned char c = s[i];
    if (c < 0x80) {
        cp = c;
        return 1;
    }
    if (c < 0xC2)
        return 0;
    if (c < 0xE0) {
        if (i + 1 >= n || (s[i + 1] & 0xC0) != 0x80)
            return 0;
        cp = ((uint32_t)(c & 0x1F) << 6) | (s[i + 1] & 0x3F);
        return 2;
    }
    if (c < 0xF0) {
        if (i + 2 >= n || (s[i + 1] & 0xC0) != 0x80 || (s[i + 2] & 0xC0) != 0x80)
            return 0;
        cp = ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
        if (cp < 0x800)
            return 0;
        if (cp >= 0xD800 && cp <= 0xDFFF && !lenient)
            return 0;
        return 3;
    }
    if (c < 0xF5) {
        if (i + 3 >= n || (s[i + 1] & 0xC0) != 0x80 || (s[i + 2] & 0xC0) != 0x80 || (s[i + 3] & 0xC0) != 0x80)
            return 0;
        cp = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(s[i + 1] & 0x3F) << 12) |
             ((uint32_t)(s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
        if (cp < 0x10000 || cp > 0x10FFFF)
            return 0;
        return 4;
    }
    return 0;
}

void encode(std::string &out, uint32_t cp)
{
    if (cp < 0x80) {
        out.push_back((char)cp);
    } else if (cp < 0x800) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
        out.push_back((char)(0xF0 | (cp >> 18)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

/* Strict UTF-8, and no NUL inside. */
bool valid_utf8(const std::string &s)
{
    const unsigned char *p = (const unsigned char *)s.data();
    size_t n = s.size(), i = 0;
    while (i < n) {
        uint32_t cp;
        int len = decode(p, n, i, cp, false);
        if (!len || cp == 0)
            return false;
        i += (size_t)len;
    }
    return true;
}

/* Every byte that is not UTF-8 becomes U+FFFD: for text Hunspell hands
 * back from a dictionary that says UTF-8 and is not quite. */
std::string scrub_utf8(const std::string &s)
{
    const unsigned char *p = (const unsigned char *)s.data();
    size_t n = s.size(), i = 0;
    std::string out;
    out.reserve(n);
    while (i < n) {
        uint32_t cp;
        int len = decode(p, n, i, cp, false);
        if (!len || cp == 0) {
            out += "\xEF\xBF\xBD";
            i++;
        } else {
            out.append(s, i, (size_t)len);
            i += (size_t)len;
        }
    }
    return out;
}

/* ---------------------------------------------------------------------
 * One word, several ways to write it
 * ------------------------------------------------------------------- */

/* The letter in "é" is one character or two, an e and its accent. To a reader
 * and to Unicode that is the same text; to Hunspell, which compares bytes, it
 * is not. Which one a text has is the keyboard's doing, or the PDF's it was
 * copied from (Windows' Vietnamese keyboard gives a letter with one accent
 * and the other after it), and which one a dictionary has is its authors'.
 *
 *   WAY_COMPOSED  one character wherever Unicode's NFC has one: the way of
 *                 nearly every dictionary, and of most texts
 *   WAY_APART     every accent a character of its own (NFD)
 *   WAY_JOINED    NFC, and then one character also where NFC keeps to two, or
 *                 to another copy of it (MADE_ELSEWHERE): Bengali, Assamese
 *                 and Punjabi dictionaries, and the accents of ancient Greek */
enum { WAY_COMPOSED = 0, WAY_APART = 1, WAY_JOINED = 2 };

/* What a character is made of, or null where it is one piece. */
const spx_canonical *parts_of(uint32_t cp)
{
    size_t lo = 0, hi = k_canonical_rows;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const spx_canonical &r = k_canonical[mid];
        if (r.cp == cp)
            return &r;
        if (r.cp < cp)
            lo = mid + 1;
        else
            hi = mid;
    }
    return nullptr;
}

/* The character these two make, or that is a copy of `first` where `second`
 * is 0: its row, or null. */
const spx_canonical *made_of(uint32_t first, uint32_t second)
{
    size_t lo = 0, hi = k_canonical_rows;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const spx_canonical &r = k_canonical[g_by_parts[mid]];
        if (r.first == first && r.second == second)
            return &r;
        if (r.first < first || (r.first == first && r.second < second))
            lo = mid + 1;
        else
            hi = mid;
    }
    return nullptr;
}

/* A mark's place among the marks of one letter; 0 for what is not one. */
int mark_order(uint32_t cp)
{
    if (cp < k_mark_orders[0].lo)
        return 0;
    size_t lo = 0, hi = sizeof k_mark_orders / sizeof k_mark_orders[0];
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (cp > k_mark_orders[mid].hi)
            lo = mid + 1;
        else if (cp < k_mark_orders[mid].lo)
            hi = mid;
        else
            return k_mark_orders[mid].order;
    }
    return 0;
}

void take_apart(std::vector<uint32_t> &out, uint32_t cp)
{
    const spx_canonical *row = parts_of(cp);
    if (!row) {
        out.push_back(cp);
        return;
    }
    take_apart(out, row->first);   /* a few steps at most: the table's gate */
    if (row->second)
        out.push_back(row->second);
}

/* A text written in one of the ways above. Unicode's own procedure (UAX #15):
 * everything apart, the marks of each letter in their order, and then each
 * mark put on its letter unless one that stays between them is in its way. */
std::string rewritten(const std::string &s, int way)
{
    bool ascii = true;
    for (unsigned char ch : s)
        ascii = ascii && ch < 0x80;
    if (ascii)
        return s;   /* has no other way */
    const unsigned char *p = (const unsigned char *)s.data();
    size_t n = s.size(), i = 0;
    std::vector<uint32_t> cps;
    while (i < n) {
        uint32_t cp;
        int len = decode(p, n, i, cp, false);
        if (!len)
            return s;
        i += (size_t)len;
        take_apart(cps, cp);
    }
    for (size_t k = 0; k < cps.size(); k++) {
        size_t end = k;
        while (end < cps.size() && mark_order(cps[end]))
            end++;
        if (end > k + 1)
            std::stable_sort(cps.begin() + (std::ptrdiff_t)k, cps.begin() + (std::ptrdiff_t)end,
                             [](uint32_t a, uint32_t b) { return mark_order(a) < mark_order(b); });
        k = end;   /* the character there has no order, or the text ends */
    }
    if (way != WAY_APART) {
        size_t kept = 0, letter = cps.size();   /* the letter marks go on; none yet */
        int last = -1;                          /* the order of the last mark kept after it; -1 for none */
        for (uint32_t cp : cps) {
            int order = mark_order(cp);
            const spx_canonical *row = letter < kept && last < order ? made_of(cps[letter], cp) : nullptr;
            if (row && (row->made == MADE_BY_NFC || (row->made == MADE_ELSEWHERE && way == WAY_JOINED))) {
                cps[letter] = row->cp;
                continue;
            }
            if (order) {
                last = order;
            } else {
                letter = kept;
                last = -1;
            }
            cps[kept++] = cp;
        }
        cps.resize(kept);
    }
    std::string out;
    for (uint32_t cp : cps) {
        const spx_canonical *copy = way == WAY_JOINED ? made_of(cp, 0) : nullptr;
        encode(out, copy && copy->made == MADE_ELSEWHERE ? copy->cp : cp);
    }
    return out;
}

/* How a dictionary writes its own words, counted in characters. */
struct Ways {
    uint64_t made = 0;     /* one, that NFC makes of two */
    uint64_t apart = 0;    /* two, that NFC would make one */
    uint64_t joined = 0;   /* one, that NFC does not leave */
    uint64_t left = 0;     /* what NFC leaves there */

    void look(const std::string &word)
    {
        const unsigned char *p = (const unsigned char *)word.data();
        size_t n = word.size(), i = 0;
        uint32_t cp, before = 0;
        while (i < n) {
            int len = decode(p, n, i, cp, false);
            if (!len)
                return;
            i += (size_t)len;
            if (cp >= 0x80) {
                int bits = cp < 0x10000 ? g_bmp[cp] : class_of(cp);
                made += (bits & B_MADE) != 0;
                joined += (bits & B_JOINED) != 0;
                left += (bits & B_COPIED) != 0;
                if ((bits & B_CLASS) == C_MARK && before) {
                    const spx_canonical *row = made_of(before, cp);
                    apart += row && row->made == MADE_BY_NFC;
                    left += row && row->made == MADE_ELSEWHERE;
                }
            }
            before = cp;
        }
    }

    /* The way of most of its words, for what is asked in one way only. */
    int most() const
    {
        return joined > left ? WAY_JOINED : apart > made ? WAY_APART : WAY_COMPOSED;
    }

    /* Whether a word of its may be found in another way than NFC's. */
    bool others() const
    {
        return apart || joined;
    }
};

/* ---------------------------------------------------------------------
 * The 8-bit encodings a dictionary may be written in
 * ------------------------------------------------------------------- */
#include "spell_encodings.inc"

/* Hunspell's own way to read an encoding's name (csutil.cxx): lower case,
 * letters and digits only. */
std::string normal_encoding(const std::string &name)
{
    std::string out;
    for (unsigned char c : name) {
        if (c >= 'A' && c <= 'Z')
            out.push_back((char)(c - 'A' + 'a'));
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            out.push_back((char)c);
    }
    return out;
}

/* ---------------------------------------------------------------------
 * SHA-256 (FIPS 180-4), for spx_dictionary_verify. Not a secret's
 * comparison: it tells a whole download from a damaged or a changed one.
 * ------------------------------------------------------------------- */
const uint32_t k_sha256[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

inline uint32_t rotr(uint32_t x, int n)
{
    return (x >> n) | (x << (32 - n));
}

void sha256_block(uint32_t h[8], const unsigned char *p)
{
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[4 * i] << 24) | ((uint32_t)p[4 * i + 1] << 16) |
               ((uint32_t)p[4 * i + 2] << 8) | (uint32_t)p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = hh + s1 + ch + k_sha256[i] + w[i];
        uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = s0 + maj;
        hh = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

std::string sha256_hex(const unsigned char *data, size_t n)
{
    uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    size_t i = 0;
    for (; i + 64 <= n; i += 64)
        sha256_block(h, data + i);
    unsigned char tail[128];
    size_t rest = n - i;
    if (rest)
        std::memcpy(tail, data + i, rest);
    tail[rest++] = 0x80;
    size_t padded = rest <= 56 ? 64 : 128;
    std::memset(tail + rest, 0, padded - rest);
    uint64_t bits = (uint64_t)n * 8;
    for (int k = 0; k < 8; k++)
        tail[padded - 1 - k] = (unsigned char)(bits >> (8 * k));
    sha256_block(h, tail);
    if (padded == 128)
        sha256_block(h, tail + 64);
    static const char hex[] = "0123456789abcdef";
    std::string out;
    for (int k = 0; k < 8; k++)
        for (int b = 28; b >= 0; b -= 4)
            out.push_back(hex[(h[k] >> b) & 15]);
    return out;
}

/* ---------------------------------------------------------------------
 * The dictionaries a stack can download
 * ------------------------------------------------------------------- */
#include "spell_catalog.inc"

/* A tag as a script may write it: any case, _ for -. */
const spx_dictionary *find_dictionary(const char *tag)
{
    if (!tag || !*tag)
        return nullptr;
    size_t n = std::strlen(tag);
    for (const spx_dictionary &d : k_dictionaries) {
        if (std::strlen(d.tag) != n)
            continue;
        bool same = true;
        for (size_t i = 0; i < n && same; i++) {
            unsigned char a = (unsigned char)tag[i], b = (unsigned char)d.tag[i];
            if (a == '_')
                a = '-';
            if (a >= 'A' && a <= 'Z')
                a = (unsigned char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z')
                b = (unsigned char)(b - 'A' + 'a');
            same = a == b;
        }
        if (same)
            return &d;
    }
    return nullptr;
}

enum { PART_NONE = 0, PART_AFF = 1, PART_DIC = 2, PART_LICENSE = 3 };

int part_of(const char *part)
{
    if (!part)
        return PART_NONE;
    if (!std::strcmp(part, "aff"))
        return PART_AFF;
    if (!std::strcmp(part, "dic"))
        return PART_DIC;
    if (!std::strcmp(part, "license"))
        return PART_LICENSE;
    return PART_NONE;
}

/* The dictionary and the part a call names, or null with the reason. */
const spx_dictionary *need_part(const char *tag, const char *part, int &which)
{
    const spx_dictionary *d = find_dictionary(tag);
    if (!d) {
        set_error(std::string("no dictionary tagged \"") + (tag ? tag : "") +
                  "\" in the catalog (spx_dictionary_list has them)");
        return nullptr;
    }
    which = part_of(part);
    if (which == PART_NONE) {
        set_error("a part is \"aff\", \"dic\" or \"license\"");
        return nullptr;
    }
    return d;
}

/* ---------------------------------------------------------------------
 * Files
 * ------------------------------------------------------------------- */
#if defined(_WIN32)
std::wstring widen(const std::string &utf8)
{
    if (utf8.empty())
        return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), (int)utf8.size(), nullptr, 0);
    if (n <= 0)
        return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), (int)utf8.size(), &w[0], n);
    return w;
}

#if defined(_MSC_VER)   /* only hunspell_path needs it, and only there */
std::string narrow(const std::wstring &w)
{
    if (w.empty())
        return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0)
        return std::string();
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
#endif

/* The absolute form of a path, with \ between its parts. An engine writes
 * a path with /. Empty if Windows cannot make sense of it. */
std::wstring absolute_wide(const std::string &path)
{
    std::wstring w = widen(path);
    if (w.empty())
        return w;
    for (wchar_t &c : w)
        if (c == L'/')
            c = L'\\';
    if (w.compare(0, 4, L"\\\\?\\") == 0)
        return w;
    DWORD need = GetFullPathNameW(w.c_str(), 0, nullptr, nullptr);
    if (!need)
        return std::wstring();
    std::wstring full((size_t)need, L'\0');
    DWORD got = GetFullPathNameW(w.c_str(), need, &full[0], nullptr);
    if (!got || got >= need)
        return std::wstring();
    full.resize((size_t)got);
    return full;
}
#endif

/* The path Hunspell is given. Built with MSVC it opens a path that begins
 * \\?\ as UTF-8 (csutil.cxx, myopen) and any other in the system code
 * page, where a folder named in another alphabet is not found: so on
 * Windows every path is made absolute and given that prefix. Elsewhere a
 * path is bytes, and goes as it came. */
std::string hunspell_path(const std::string &path)
{
#if defined(_WIN32) && defined(_MSC_VER)
    std::wstring full = absolute_wide(path);
    if (full.empty())
        return path;
    if (full.compare(0, 4, L"\\\\?\\") == 0)
        return narrow(full);
    if (full.compare(0, 2, L"\\\\") == 0)
        return "\\\\?\\UNC\\" + narrow(full.substr(2));
    return "\\\\?\\" + narrow(full);
#else
    return path;
#endif
}

FILE *open_read(const std::string &path)
{
#if defined(_WIN32)
    std::wstring full = absolute_wide(path);
    if (full.empty())
        return nullptr;
    return _wfopen(full.c_str(), L"rb");
#else
    return std::fopen(path.c_str(), "rb");
#endif
}

/* A dictionary file, looked at before Hunspell reads it: Hunspell's
 * constructor cannot fail, it only ends up knowing no words, so what can
 * be told here is. `head` gets the first bytes. False with the reason. */
bool look_at_file(const std::string &path, const char *what, uint64_t max_bytes, std::string &head)
{
    if (path.empty()) {
        set_error(std::string("no ") + what + " file named");
        return false;
    }
    if (path.size() > SPX_MAX_PATH_BYTES || !valid_utf8(path)) {
        set_error(std::string("the path of the ") + what + " file is too long or not text");
        return false;
    }
    FILE *f = open_read(path);
    if (!f) {
        set_error(std::string("could not open the ") + what + " file: " + path);
        return false;
    }
    char buf[4096];
    size_t got = std::fread(buf, 1, sizeof buf, f);
    bool ok = !std::ferror(f);
    /* The size as 64 bits: `long` is 32 on Windows, where ftell cannot
     * answer for a file of 2 GB, which is exactly the file the limit is
     * for. A size that cannot be read at all (a pipe, or a file too big
     * for a 32-bit ftell elsewhere) is refused too: what cannot be
     * measured cannot be held to the limit. */
    int64_t size = -1;
#if defined(_WIN32)
    if (ok && _fseeki64(f, 0, SEEK_END) == 0)
        size = (int64_t)_ftelli64(f);
#else
    if (ok && std::fseek(f, 0, SEEK_END) == 0)
        size = (int64_t)std::ftell(f);
#endif
    std::fclose(f);
    if (!ok || got == 0) {
        set_error(std::string("the ") + what + " file is empty or could not be read: " + path);
        return false;
    }
    if (size < 0) {
        set_error(std::string("the size of the ") + what + " file could not be read: " + path);
        return false;
    }
    if ((uint64_t)size > max_bytes) {
        set_error(std::string("the ") + what + " file is too large: " + path);
        return false;
    }
    if (std::memchr(buf, 0, got)) {
        set_error(std::string("the ") + what + " file is not a text file (a compressed dictionary must be "
                  "unpacked first): " + path);
        return false;
    }
    /* Lines that end with a CR alone, the old Mac way: `url "file:"` still
     * writes them on a Mac. Hunspell ends a line at a line feed, so it would
     * read the file as one line, know no words and not say so. (A CR that is
     * the last byte looked at may have its line feed after it.) */
    const char *cr = (const char *)std::memchr(buf, '\r', got);
    if (cr && cr + 1 < buf + got && !std::memchr(buf, '\n', got)) {
        set_error(std::string("the lines of the ") + what + " file end with a CR alone, which Hunspell cannot "
                  "read (url \"file:\" writes them so on a Mac: write the file with url \"binfile:\"): " + path);
        return false;
    }
    head.assign(buf, got);
    return true;
}

/* A .dic file begins with the number of words it holds; Hunspell loads
 * nothing from one that does not, and says so only on stderr. */
bool dic_has_count(const std::string &head)
{
    size_t i = 0;
    if (head.compare(0, 3, "\xEF\xBB\xBF") == 0)
        i = 3;
    while (i < head.size() && (head[i] == ' ' || head[i] == '\t'))
        i++;
    return i < head.size() && head[i] >= '1' && head[i] <= '9';
}

#define U_SOFT_HYPHEN "\xC2\xAD"
#define U_HYPHEN "\xE2\x80\x90"
#define U_NB_HYPHEN "\xE2\x80\x91"
#define U_APOSTROPHE "\xE2\x80\x99"
#define U_LETTER_APOSTROPHE "\xCA\xBC"
#define U_GERESH "\xD7\xB3"
#define U_GERSHAYIM "\xD7\xB4"
#define U_ZWNJ "\xE2\x80\x8C"
#define U_ZWJ "\xE2\x80\x8D"

/* The apostrophes a dictionary may write its words with. */
const char *const k_apostrophes[] = { "'", U_APOSTROPHE, U_LETTER_APOSTROPHE };
const int k_apostrophe_kinds = (int)(sizeof k_apostrophes / sizeof k_apostrophes[0]);

/* Hands every line of a file to `line_of`, without its line end, until it
 * answers false. The buffer is on the heap: a web page's stack is 64 KB. */
template <typename F>
void each_line(const std::string &path, F line_of)
{
    std::unique_ptr<FILE, int (*)(FILE *)> f(open_read(path), std::fclose);
    if (!f)
        return;
    std::vector<char> buf(1 << 16);
    std::string line;
    size_t got;
    while ((got = std::fread(buf.data(), 1, buf.size(), f.get())) > 0) {
        size_t at = 0;
        while (at < got) {
            const char *lf = (const char *)std::memchr(buf.data() + at, '\n', got - at);
            size_t end = lf ? (size_t)(lf - buf.data()) : got;
            line.append(buf.data() + at, end - at);
            at = end + 1;
            if (!lf)
                break;
            if (!line_of(line))
                return;
            line.clear();
        }
    }
    if (!line.empty())
        line_of(line);
}

/* The words of a .dic file, without their flags and descriptions. */
template <typename F>
void each_word(const std::string &dic, F look)
{
    each_line(dic, [&](const std::string &line) {
        size_t end = 0;
        while (end < line.size() && line[end] != '\t' && !(line[end] == '/' && end > 0 && line[end - 1] != '\\'))
            end++;
        return look(line.substr(0, end));
    });
}

/* The endings and beginnings an .aff file puts on words: the fourth field of
 * "SFX flag strip ending/flags condition". */
template <typename F>
void each_ending(const std::string &aff, F look)
{
    each_line(aff, [&](const std::string &line) {
        if (line.compare(0, 3, "SFX") != 0 && line.compare(0, 3, "PFX") != 0)
            return true;
        size_t at = 0;
        for (int field = 0; field < 3 && at < line.size(); field++) {
            while (at < line.size() && line[at] != ' ' && line[at] != '\t')
                at++;
            while (at < line.size() && (line[at] == ' ' || line[at] == '\t'))
                at++;
        }
        size_t end = at;
        while (end < line.size() && line[end] != ' ' && line[end] != '\t' && line[end] != '/')
            end++;
        return look(line.substr(at, end - at));
    });
}

/* ---------------------------------------------------------------------
 * A speller
 * ------------------------------------------------------------------- */
struct Speller {
    std::unique_ptr<Hunspell> hs;
    bool utf8 = true;                  /* the dictionary is written in UTF-8 */
    const uint16_t *upper = nullptr;   /* or in this 8-bit encoding */
    std::string encoding;              /* as a script reads it */
    std::unordered_map<uint32_t, unsigned char> to_byte;   /* 8-bit: a code point's byte */
    std::vector<uint32_t> joiners;     /* the dictionary's WORDCHARS that are not letters: they join a word */
    const char *apostrophe = nullptr;  /* the one its own words are written with; null where none has any */
    Ways ways;                         /* how its own words write a letter with an accent */
    bool ignore_numbers = true;        /* a word with a digit in it is not checked */
    bool ignore_uppercase = false;     /* a word all in capitals is not checked */
    bool ignore_addresses = true;      /* a web or mail address is not checked */
    std::unordered_map<std::string, unsigned char> cache;   /* word: what Hunspell said of it (A_*) */
};

enum { K_SPELLER = 1 };

struct Slot {
    int gen = 0;
    Speller *obj = nullptr;
};

std::vector<Slot> g_slots;

int make_handle(int slot, int gen)
{
    return (int)(((unsigned)K_SPELLER << 28) | ((unsigned)(gen & 0xFFF) << 16) | (unsigned)(slot + 1));
}

int add_handle(Speller *obj)
{
    for (size_t i = 0; i < g_slots.size(); i++) {
        if (g_slots[i].obj == nullptr && g_slots[i].gen < 0xFFF) {
            g_slots[i].gen++;
            g_slots[i].obj = obj;
            return make_handle((int)i, g_slots[i].gen);
        }
    }
    if (g_slots.size() >= SPX_MAX_SLOTS) {
        set_error("too many spellers opened since the start");
        return 0;
    }
    Slot s;
    s.gen = 1;
    s.obj = obj;
    g_slots.push_back(s);
    return make_handle((int)g_slots.size() - 1, 1);
}

Speller *find_speller(int h)
{
    if (h <= 0 || ((unsigned)h >> 28) != (unsigned)K_SPELLER)
        return nullptr;
    int slot = (h & 0xFFFF) - 1;
    int gen = (h >> 16) & 0xFFF;
    if (slot < 0 || (size_t)slot >= g_slots.size() || g_slots[(size_t)slot].gen != gen)
        return nullptr;
    return g_slots[(size_t)slot].obj;
}

/* The speller behind a handle, or null with the reason. */
Speller *need(int h)
{
    Speller *sp = find_speller(h);
    if (!sp)
        set_error("not an open speller handle");
    return sp;
}

int open_count()
{
    int n = 0;
    for (const Slot &s : g_slots)
        if (s.obj)
            n++;
    return n;
}

/* A word in the dictionary's own bytes. False where the dictionary's
 * encoding has no byte for one of its characters: such a word cannot be
 * in the dictionary. */
bool to_dictionary(const Speller &sp, const std::string &word, std::string &out)
{
    if (sp.utf8) {
        out = word;
        return true;
    }
    out.clear();
    const unsigned char *p = (const unsigned char *)word.data();
    size_t n = word.size(), i = 0;
    while (i < n) {
        uint32_t cp;
        int len = decode(p, n, i, cp, false);
        if (!len)
            return false;
        if (cp < 0x80) {
            out.push_back((char)cp);
        } else {
            auto it = sp.to_byte.find(cp);
            if (it == sp.to_byte.end())
                return false;
            out.push_back((char)it->second);
        }
        i += (size_t)len;
    }
    return true;
}

/* Text of the dictionary's, as UTF-8. */
std::string from_dictionary(const Speller &sp, const std::string &bytes)
{
    if (sp.utf8)
        return scrub_utf8(bytes);
    std::string out;
    for (unsigned char b : bytes) {
        if (b < 0x80) {
            out.push_back(b ? (char)b : ' ');
        } else {
            uint32_t cp = sp.upper[b - 0x80];
            encode(out, cp == 0xFFFF ? 0xFFFD : cp);
        }
    }
    return out;
}

/* The characters the dictionary says are part of a word (WORDCHARS in its
 * .aff) and that no letter table would say: Catalan's middle dot in
 * "col·legi". They join a word when they stand between two letters. The
 * hyphen, the dot and the apostrophes are not taken from here: they have
 * rules of their own below, the same for every dictionary. */
void read_joiners(Speller &sp)
{
    std::string chars = from_dictionary(sp, sp.hs->get_wordchars_cpp());
    const unsigned char *p = (const unsigned char *)chars.data();
    size_t n = chars.size(), i = 0;
    while (i < n) {
        uint32_t cp;
        int len = decode(p, n, i, cp, false);
        if (!len)
            break;
        i += (size_t)len;
        if (cp < 0x21 || cp == 0x7F || cp == '.' || is_hyphen(cp) || is_apostrophe(cp) || cp == 0xFFFD)
            continue;
        if (is_space(cp) || class_of(cp) != C_OTHER)
            continue;
        sp.joiners.push_back(cp);
    }
    std::sort(sp.joiners.begin(), sp.joiners.end());
    sp.joiners.erase(std::unique(sp.joiners.begin(), sp.joiners.end()), sp.joiners.end());
}

/* How the dictionary writes its own words: which apostrophe they have, if any
 * has one (English 's, French l'), and which way their accents are written.
 * Hunspell does not say, so the two files are read for it; a flag, a
 * description and a comment are not words and are not looked at. A dictionary
 * with more than one kind of apostrophe is asked with the first of
 * k_apostrophes it has. An 8-bit encoding has one way only for its accents. */
void read_spelling(Speller &sp, const std::string &aff, const std::string &dic)
{
    std::string bytes[k_apostrophe_kinds];   /* each in the dictionary's encoding; empty where that has none */
    for (int k = 0; k < k_apostrophe_kinds; k++)
        if (!to_dictionary(sp, k_apostrophes[k], bytes[k]))
            bytes[k].clear();
    int have = k_apostrophe_kinds;
    auto look = [&](const std::string &word) {
        for (int k = 0; k < have; k++) {
            if (!bytes[k].empty() && word.find(bytes[k]) != std::string::npos) {
                have = k;
                sp.apostrophe = k_apostrophes[k];
            }
        }
        if (sp.utf8)
            sp.ways.look(word);
        return sp.utf8 || have > 0;   /* false: nothing more to learn */
    };
    each_word(dic, look);
    each_ending(aff, look);
}

enum { A_UNKNOWN = 0, A_RIGHT = 1, A_FORBIDDEN = 2 };

/* What Hunspell says of exactly this word: that it is right, that it does
 * not know it, or that it is forbidden (a stack removed it, or the
 * dictionary lists it as wrong). Remembered: a field is checked again at
 * every pause in the typing, and all but one of its words are the words of
 * the last time. */
int ask(Speller &sp, const std::string &word)
{
    auto it = sp.cache.find(word);
    if (it != sp.cache.end())
        return it->second;
    int answer = A_UNKNOWN;
    std::string d;
    if (!word.empty() && word.size() <= SPX_MAX_WORD_BYTES && to_dictionary(sp, word, d)) {
        int info = 0;
        if (sp.hs->spell(d, &info))
            answer = A_RIGHT;
        else if (info & SPELL_FORBIDDEN)
            answer = A_FORBIDDEN;
    }
    if (sp.cache.size() >= SPX_CACHE_WORDS)
        sp.cache.clear();
    sp.cache.emplace(word, (unsigned char)answer);
    return answer;
}

void replace_all(std::string &s, const std::string &from, const std::string &to)
{
    size_t at = 0;
    while ((at = s.find(from, at)) != std::string::npos) {
        s.replace(at, from.size(), to);
        at += to.size();
    }
}

/* A word as typed, made the word a dictionary lists: the soft hyphen is
 * not part of any word, and the two typographic hyphens are the hyphen. */
std::string plain_word(const std::string &raw)
{
    std::string w = raw;
    replace_all(w, U_SOFT_HYPHEN, "");
    replace_all(w, U_HYPHEN, "-");
    replace_all(w, U_NB_HYPHEN, "-");
    return w;
}

/* Every apostrophe of a text made this one. */
void set_apostrophes(std::string &text, const char *to)
{
    for (const char *from : k_apostrophes)
        if (std::strcmp(from, to) != 0)
            replace_all(text, from, to);
}

/* Hebrew's own two marks made the ' and the " its dictionaries write. */
void plain_hebrew_marks(std::string &text)
{
    replace_all(text, U_GERESH, "'");
    replace_all(text, U_GERSHAYIM, "\"");
}

/* The forms a dictionary may list the word a person typed in, the typed one
 * first: with each kind of apostrophe, without its zero-width joiners, and
 * with its accents written the composed way, and the others where this
 * dictionary has any word written so (a mark it has under IGNORE could
 * otherwise come apart from its letter and make a wrong word right). Each
 * change is made to every form there is so far, because one word can need two
 * of them: Italian "c'e`" typed with a typographic apostrophe AND an accent of
 * its own. */
std::vector<std::string> forms_of(const Speller &sp, const std::string &raw)
{
    std::vector<std::string> forms;
    auto add = [&](const std::string &form) {
        if (!form.empty() && std::find(forms.begin(), forms.end(), form) == forms.end())
            forms.push_back(form);
    };
    add(plain_word(raw));
    bool one_form = true;   /* ASCII with no apostrophe in it */
    for (unsigned char ch : raw)
        one_form = one_form && ch < 0x80 && ch != '\'';
    if (one_form)
        return forms;
    std::string word = forms.empty() ? std::string() : forms[0];
    plain_hebrew_marks(word);
    for (const char *apostrophe : k_apostrophes) {
        set_apostrophes(word, apostrophe);
        add(word);
    }
    for (size_t k = 0, n = forms.size(); k < n; k++) {
        std::string v = forms[k];
        replace_all(v, U_ZWNJ, "");
        replace_all(v, U_ZWJ, "");
        add(v);
    }
    for (size_t k = 0, n = forms.size(); k < n; k++) {
        add(rewritten(forms[k], WAY_COMPOSED));
        if (sp.ways.others()) {
            add(rewritten(forms[k], WAY_JOINED));
            add(rewritten(forms[k], WAY_APART));
        }
    }
    return forms;
}

/* Is this word spelled correctly? `dot_after`: a full stop follows it in
 * the text, and Hunspell is given the stop too: it tries the word without
 * it first and then with it, which is how "etc." is found in a dictionary
 * that lists it that way. */
bool word_ok(Speller &sp, const std::string &raw, bool dot_after)
{
    std::string w = plain_word(raw);
    if (w.empty())
        return true;   /* nothing but soft hyphens */
    if (ask(sp, dot_after ? w + "." : w) == A_RIGHT)
        return true;   /* most words of most texts: no other form is made */
    for (const std::string &form : forms_of(sp, raw))
        if (ask(sp, dot_after ? form + "." : form) == A_RIGHT)
            return true;
    return false;
}

/* Is the word forbidden, rather than not known? */
bool word_forbidden(Speller &sp, const std::string &raw, bool dot_after)
{
    for (const std::string &form : forms_of(sp, raw))
        if (ask(sp, dot_after ? form + "." : form) == A_FORBIDDEN)
            return true;
    return false;
}

/* The word as the dictionary would write it, for what Hunspell must be
 * asked about ONE spelling (its suggestions: those for "dell'acqa" are good
 * only where the apostrophe is the dictionary's own). A dictionary in an
 * 8-bit encoding cannot write every word as it was typed: there a joiner,
 * which none of those encodings has, is left out, and where no word of the
 * dictionary has an apostrophe the word gets the one they all have. */
std::string dictionary_form(const Speller &sp, const std::string &raw)
{
    std::string w = rewritten(plain_word(raw), sp.ways.most());
    plain_hebrew_marks(w);
    if (!sp.utf8) {
        replace_all(w, U_ZWNJ, "");
        replace_all(w, U_ZWJ, "");
    }
    if (sp.apostrophe)
        set_apostrophes(w, sp.apostrophe);
    else if (!sp.utf8)
        set_apostrophes(w, "'");
    return w;
}

/* Text of the dictionary's (suggestions) with its apostrophes as the person
 * types them: like the ones in the word it is for, and the dictionary's own
 * where that word has none. */
std::string with_apostrophes_of(const std::string &typed, std::string text)
{
    if (typed.find(U_GERESH) != std::string::npos || typed.find(U_GERSHAYIM) != std::string::npos) {
        replace_all(text, "'", U_GERESH);
        replace_all(text, "\"", U_GERSHAYIM);
        return text;
    }
    for (const char *apostrophe : { U_APOSTROPHE, U_LETTER_APOSTROPHE, "'" }) {
        if (typed.find(apostrophe) != std::string::npos) {
            set_apostrophes(text, apostrophe);
            break;
        }
    }
    return text;
}

/* A word a script hands in: UTF-8, no NUL, not too long. Null with the
 * reason. */
bool take_word(const char *word, std::string &out)
{
    if (!word || !*word) {
        set_error("no word given");
        return false;
    }
    out.assign(word);
    if (out.size() > SPX_MAX_WORD_BYTES) {
        set_error("the word is too long to be one");
        return false;
    }
    if (!valid_utf8(out)) {
        set_error("the word is not valid UTF-8");
        return false;
    }
    return true;
}

std::string join_lines(const Speller &sp, const std::vector<std::string> &items)
{
    std::string out;
    for (const std::string &item : items) {
        std::string line = from_dictionary(sp, item);
        std::replace(line.begin(), line.end(), '\n', ' ');
        std::replace(line.begin(), line.end(), '\r', ' ');
        if (line.empty())
            continue;
        if (!out.empty())
            out.push_back('\n');
        out += line;
    }
    return out;
}

/* What Hunspell answers about a word in the first of its forms it has an
 * answer for, the dictionary's own form before the others. */
template <typename F>
std::string first_answer(Speller &sp, const std::string &word, F answer_for)
{
    std::vector<std::string> forms = forms_of(sp, word);
    std::string own = dictionary_form(sp, word);
    if (own.empty())
        return own;   /* nothing but soft hyphens */
    forms.erase(std::remove(forms.begin(), forms.end(), own), forms.end());
    forms.insert(forms.begin(), own);
    for (const std::string &form : forms) {
        std::string d;
        if (!to_dictionary(sp, form, d))
            continue;
        std::string answer = join_lines(sp, answer_for(d));
        if (!answer.empty())
            return answer;
    }
    return std::string();
}

/* ---------------------------------------------------------------------
 * A text: its words, and where the wrong ones are
 * ------------------------------------------------------------------- */

/* A stretch of the text: bytes [b0, b1) of it, which are UTF-16 code units
 * [u0, u1) counted from the start of its LINE. */
struct Span {
    uint32_t b0, b1, u0, u1;
};

struct Token {
    Span all;
    std::vector<Span> parts;   /* its parts between hyphens; empty when it has none */
    bool dot_after;            /* a full stop follows it */
};

/* One misspelled word. On a simple line its chars are known at once; on
 * any other they are the two chars the walk of its line finds. */
struct Range {
    uint64_t base;         /* chars of the field before its line that the shim summed itself */
    uint32_t jobs_before;  /* the jobs whose answers also come before its line */
    int32_t walk;          /* its line's walk job, or -1 on a simple line */
    uint32_t u0, u1;       /* its code units, from the start of its line */
    uint32_t c0, c1;       /* (walk) the 1-based chars holding u0 and u1 - 1; 0 until found */
};

enum { JOB_COUNT = 1, JOB_WALK = 2 };

/* Work for the engine: one line it must count (JOB_COUNT: how many chars
 * is it?) or walk (JOB_WALK: the code units of each of its chars in turn). */
struct Job {
    int kind;
    uint32_t cu0, cu1;     /* the line: code units [cu0, cu1) of the whole text */
    uint32_t first, last;  /* (walk) its ranges: [first, last) */
    uint32_t next;         /* (walk) the next range to place */
    uint32_t pos;          /* (walk) code units of the line walked so far */
    uint32_t chars;        /* chars: walked so far, or the count given */
    int state;             /* 0 open, 1 done, -1 failed */
};

struct Check {
    std::vector<Range> ranges;
    std::vector<Job> jobs;
    std::vector<std::string> words;            /* the distinct misspelled words, in order */
    std::unordered_set<std::string> seen;
    bool valid = false;                        /* a text has been checked */
    bool full = false;                         /* SPX_MAX_RANGES was reached */
};

Check g_check;

struct Flags {
    bool letter = false, digit = false, lower = false, upper = false, other = false;
};

Flags flags_of(const unsigned char *s, const Span &sp)
{
    Flags f;
    size_t i = sp.b0;
    while (i < sp.b1) {
        uint32_t cp;
        int len = decode(s, sp.b1, i, cp, true);
        if (!len)
            break;
        switch (class_of(cp)) {
        case C_UPPER: f.letter = f.upper = true; break;
        case C_LOWER: f.letter = f.lower = true; break;
        case C_LETTER: f.letter = f.other = true; break;
        case C_DIGIT: f.digit = true; break;
        default: break;
        }
        i += (size_t)len;
    }
    return f;
}

/* Not a word to check at all: no letter in it, or one of the kinds the
 * speller is set to pass over, or longer than any word. */
bool passed_over(const Speller &sp, const Flags &f, const Span &span)
{
    if (!f.letter)
        return true;
    if (f.digit && sp.ignore_numbers)
        return true;
    if (sp.ignore_uppercase && f.upper && !f.lower && !f.other)
        return true;
    return span.b1 - span.b0 > SPX_MAX_WORD_BYTES;
}

void flag(Check &c, const unsigned char *s, const Span &span)
{
    if (c.ranges.size() >= SPX_MAX_RANGES) {
        c.full = true;
        return;
    }
    Range r;
    r.base = 0;
    r.jobs_before = 0;
    r.walk = -1;
    r.u0 = span.u0;
    r.u1 = span.u1;
    r.c0 = r.c1 = 0;
    c.ranges.push_back(r);
    std::string word((const char *)s + span.b0, span.b1 - span.b0);
    if (c.seen.insert(word).second)
        c.words.push_back(word);
}

std::string text_of(const unsigned char *s, const Span &span)
{
    return std::string((const char *)s + span.b0, span.b1 - span.b0);
}

/* A stretch of the text with no space in it, bytes [c0, c1): what the
 * characters on either side of a word are looked for in. */
struct Stretch {
    const unsigned char *s;
    size_t c0, c1;
};

/* The apostrophe or the hyphen that touches a word on its left or on its
 * right, or nothing. */
std::string touching(const Stretch &in, const Span &w, bool right)
{
    size_t i = w.b1, end = in.c1;
    if (!right) {
        if (w.b0 <= in.c0)
            return std::string();
        end = w.b0;
        i = end - 1;
        while (i > in.c0 && (in.s[i] & 0xC0) == 0x80)
            i--;
    }
    uint32_t cp;
    int len = i < end ? decode(in.s, end, i, cp, true) : 0;
    if (!len || !(is_apostrophe(cp) || is_hyphen(cp)))
        return std::string();
    return std::string((const char *)in.s + i, (size_t)len);
}

inline bool stop_after(const Stretch &in, const Span &w)
{
    return w.b1 < in.c1 && in.s[w.b1] == '.';
}

enum { T_WRONG = 0, T_RIGHT = 1, T_RIGHT_TOUCHED = 2 };

/* Does the dictionary have this word of the text? It is asked alone (with
 * the full stop that follows it, if one does), and then together with the
 * apostrophe or the hyphen that touches it, because a dictionary can list a
 * word that way and no other: German "Schul-" in "Schul- und Kindergarten"
 * and "-ausgang", Italian "co'", the Hebrew abbreviations that end in a
 * geresh. */
int in_text(Speller &sp, const Stretch &in, const Span &w)
{
    std::string word = text_of(in.s, w);
    bool stop = stop_after(in, w);
    if (word_ok(sp, word, stop))
        return T_RIGHT;
    std::string left = touching(in, w, false), right = touching(in, w, true);
    if ((!right.empty() && word_ok(sp, word + right, false)) ||
        (!left.empty() && word_ok(sp, left + word, stop)) ||
        (!left.empty() && !right.empty() && word_ok(sp, left + word + right, false)))
        return T_RIGHT_TOUCHED;
    return T_WRONG;
}

/* A number as the Romans wrote it, in capitals: XIV, MMXXVI. */
bool roman_number(const std::string &w)
{
    static const char *const places[] = { "M", "CDM", "XLC", "IVX" };   /* one, five and ten of each place */
    const char *p = w.c_str();
    for (const char *place : places) {
        char one = place[0], five = place[1], ten = five ? place[2] : 0;
        if (five && p[0] == one && (p[1] == five || p[1] == ten)) {
            p += 2;
            continue;
        }
        if (five && *p == five)
            p++;
        for (int k = 0; k < 3 && *p == one; k++)
            p++;
    }
    return !w.empty() && !*p;
}

/* What says nothing when a dictionary does not know it: one letter ("plan
 * B", "J. S. Bach", the S of "S&P", the s of "geht's"), and a Roman number.
 * Few dictionaries list them all, and none leaves one out because it is
 * misspelled. A letter is one character once its accents are on it: a
 * consonant with a vowel sign, a whole word in Hindi or Nepali, is two. */
bool says_nothing(const std::string &word)
{
    std::string w = rewritten(plain_word(word), WAY_JOINED);
    uint32_t cp;
    int len = w.empty() ? 0 : decode((const unsigned char *)w.data(), w.size(), 0, cp, true);
    if (len && (size_t)len == w.size())
        return class_of(cp) >= C_UPPER && class_of(cp) <= C_LETTER;
    return roman_number(w);
}

/* The parts of a word between its apostrophes; one part when it has none. */
std::vector<Span> between_apostrophes(const unsigned char *s, const Span &w)
{
    std::vector<Span> parts;
    Span part = w;
    size_t i = w.b0;
    uint32_t u = w.u0, cp;
    while (i < w.b1) {
        int len = decode(s, w.b1, i, cp, true);
        if (!len)
            break;
        if (is_apostrophe(cp)) {
            part.b1 = (uint32_t)i;
            part.u1 = u;
            parts.push_back(part);
            part.b0 = (uint32_t)(i + (size_t)len);
            part.u0 = u + units(cp);
        }
        i += (size_t)len;
        u += units(cp);
    }
    part.b1 = w.b1;
    part.u1 = w.u1;
    parts.push_back(part);
    return parts;
}

enum { J_PASSED = 0, J_RIGHT = 1, J_WRONG = 2 };

/* One word with no hyphen in it: marked if it is wrong (J_WRONG). J_RIGHT
 * is a word that is right standing alone, J_PASSED one left unmarked for
 * any other reason. A word that was removed is wrong whatever it looks
 * like. Otherwise a letter or a Roman number is passed over, and where the
 * dictionary has no word with an apostrophe at all (German's, Spanish's,
 * Russian's), it cannot know "geht's" or "O'Higgins", and what stands
 * between the apostrophes is judged instead. */
int judge_word(Check &c, Speller &sp, const Stretch &in, const Span &w)
{
    if (passed_over(sp, flags_of(in.s, w), w))
        return J_PASSED;
    int found = in_text(sp, in, w);
    if (found != T_WRONG)
        return found == T_RIGHT ? J_RIGHT : J_PASSED;
    std::string word = text_of(in.s, w);
    if (!word_forbidden(sp, word, stop_after(in, w))) {
        if (says_nothing(word))
            return J_PASSED;
        if (!sp.apostrophe) {
            std::vector<Span> parts = between_apostrophes(in.s, w);
            if (parts.size() > 1) {
                int answer = J_PASSED;
                for (const Span &part : parts)
                    if (judge_word(c, sp, in, part) == J_WRONG)
                        answer = J_WRONG;
                return answer;
            }
        }
    }
    flag(c, in.s, w);
    return J_WRONG;
}

/* One word of the text. A word with hyphens is asked whole first (a
 * dictionary may list "Wi-Fi" and neither half, or "utf-8", whatever is
 * passed over); if that is wrong its parts are asked one by one and only
 * the wrong ones are marked, so "well-knwon" underlines "knwon". Where the
 * whole is wrong and every part is right by itself, the dictionary does not
 * let those words be joined: the whole is marked. A part it lists WITH the
 * hyphen says the opposite, and the whole is left alone. */
void judge(Check &c, Speller &sp, const Stretch &in, const Token &t)
{
    if (t.parts.empty()) {
        judge_word(c, sp, in, t.all);
        return;
    }
    Flags whole = flags_of(in.s, t.all);
    if (whole.letter && t.all.b1 - t.all.b0 <= SPX_MAX_WORD_BYTES && in_text(sp, in, t.all) != T_WRONG)
        return;
    bool any_wrong = false, all_right = true;
    for (const Span &part : t.parts) {
        int answer = judge_word(c, sp, in, part);
        any_wrong = any_wrong || answer == J_WRONG;
        all_right = all_right && answer == J_RIGHT;
    }
    if (any_wrong || passed_over(sp, whole, t.all))
        return;
    if (all_right || word_forbidden(sp, text_of(in.s, t.all), t.dot_after))
        flag(c, in.s, t.all);
}

/* Words with single dots between them and no space: "e.g.", "z.B.",
 * "U.S.A." are one entry in a dictionary that has them, so the run is
 * asked as one before its words are asked alone, and marked as one where
 * it was removed. */
void judge_run(Check &c, Speller &sp, const Stretch &in, const std::vector<Token> &run)
{
    if (run.size() >= 2) {
        Span all;
        all.b0 = run.front().all.b0;
        all.b1 = run.back().all.b1;
        all.u0 = run.front().all.u0;
        all.u1 = run.back().all.u1;
        bool askable = all.b1 - all.b0 <= SPX_MAX_WORD_BYTES;
        for (const Token &t : run)
            if (passed_over(sp, flags_of(in.s, t.all), t.all))
                askable = false;
        if (askable) {
            std::string word = text_of(in.s, all);
            if (word_ok(sp, word, run.back().dot_after))
                return;
            if (word_forbidden(sp, word, run.back().dot_after)) {
                flag(c, in.s, all);
                return;
            }
        }
    }
    for (const Token &t : run)
        judge(c, sp, in, t);
}

inline bool ascii_alnum(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

/* A stretch between two spaces that is a web or a mail address: something,
 * :// and something more; a leading www. or mailto:; or name@host.tld. */
bool looks_like_address(const unsigned char *p, size_t n)
{
    while (n && (*p == '(' || *p == '<' || *p == '[' || *p == '"' || *p == '\'')) {
        p++;
        n--;
    }
    auto begins = [&](const char *word) {
        size_t k = std::strlen(word);
        if (n <= k)
            return false;
        for (size_t i = 0; i < k; i++) {
            unsigned char ch = p[i];
            if (ch >= 'A' && ch <= 'Z')
                ch = (unsigned char)(ch - 'A' + 'a');
            if (ch != (unsigned char)word[i])
                return false;
        }
        return true;
    };
    if (begins("www.") || begins("mailto:"))
        return true;
    for (size_t i = 1; i + 3 < n; i++)
        if (p[i] == ':' && p[i + 1] == '/' && p[i + 2] == '/')
            return true;
    const unsigned char *at = (const unsigned char *)std::memchr(p, '@', n);
    if (at && at > p && at + 1 < p + n) {
        bool before = ascii_alnum(at[-1]) || at[-1] >= 0x80;
        bool after = ascii_alnum(at[1]) || at[1] >= 0x80;
        size_t rest = (size_t)(p + n - (at + 1));
        if (before && after && std::memchr(at + 1, '.', rest))
            return true;
    }
    return false;
}

enum { IN_NONE = 0, IN_KEEP = 1, IN_HYPHEN = 2, IN_INVISIBLE = 3 };

/* What a character that is not a letter does INSIDE a word: an apostrophe
 * (Hebrew's own two with it) or one of the dictionary's own joiners stays in
 * it; a hyphen divides it into parts; a zero-width joiner or a soft hyphen
 * is not seen at all. */
int inner_kind(const Speller &sp, uint32_t cp)
{
    if (is_apostrophe(cp))
        return IN_KEEP;
    if (is_hyphen(cp))
        return IN_HYPHEN;
    if (cp == 0x00AD || cp == 0x200C || cp == 0x200D)
        return IN_INVISIBLE;
    if (!sp.joiners.empty() && std::binary_search(sp.joiners.begin(), sp.joiners.end(), cp))
        return IN_KEEP;
    return IN_NONE;
}

/* The words of bytes [c0, c1) of the text, which hold no space and start
 * at code unit u of their line. */
void check_chunk(Check &c, Speller &sp, const unsigned char *s, size_t c0, size_t c1, uint32_t u)
{
    const Stretch in = { s, c0, c1 };
    std::vector<Token> run;
    size_t i = c0;
    uint32_t cp;
    while (i < c1) {
        int len = decode(s, c1, i, cp, true);
        if (!len)
            return;
        if (!is_word_start(class_of(cp))) {
            i += (size_t)len;
            u += units(cp);
            continue;
        }
        /* a word starts here */
        Token t;
        t.all.b0 = (uint32_t)i;
        t.all.u0 = u;
        uint32_t part_b0 = (uint32_t)i, part_u0 = u;
        for (;;) {
            while (i < c1) {
                len = decode(s, c1, i, cp, true);
                if (!len || !is_word_class(class_of(cp)))
                    break;
                i += (size_t)len;
                u += units(cp);
            }
            if (i >= c1 || !len)
                break;
            int kind = inner_kind(sp, cp);
            if (kind == IN_NONE)
                break;
            size_t k = i + (size_t)len;
            uint32_t uk = u + units(cp);
            uint32_t next;
            int nlen = 0;
            while (k < c1) {
                nlen = decode(s, c1, k, next, true);
                if (!nlen || kind != IN_INVISIBLE || inner_kind(sp, next) != IN_INVISIBLE)
                    break;
                k += (size_t)nlen;
                uk += units(next);
            }
            if (k >= c1 || !nlen || !is_word_start(class_of(next)))
                break;
            if (kind == IN_HYPHEN) {
                Span part = { part_b0, (uint32_t)i, part_u0, u };
                t.parts.push_back(part);
                part_b0 = (uint32_t)k;
                part_u0 = uk;
            }
            i = k;
            u = uk;
        }
        t.all.b1 = (uint32_t)i;
        t.all.u1 = u;
        if (!t.parts.empty()) {
            Span part = { part_b0, (uint32_t)i, part_u0, u };
            t.parts.push_back(part);
        }
        t.dot_after = i < c1 && s[i] == '.';
        run.push_back(std::move(t));
        /* a single dot and then another word: the run goes on */
        bool goes_on = false;
        if (run.back().dot_after && i + 1 < c1 && run.size() < SPX_MAX_RUN_TOKENS) {
            uint32_t next;
            int nlen = decode(s, c1, i + 1, next, true);
            goes_on = nlen && is_word_start(class_of(next));
        }
        if (goes_on) {
            i += 1;
            u += 1;
        } else {
            judge_run(c, sp, in, run);
            run.clear();
        }
    }
}

/* One line of the text: bytes [b0, b1), no line feed in them. Measures
 * it, finds its wrong words, and leaves what the engine must do for it.
 * `sum` is the chars of the field before this line that the shim has
 * summed itself; `cu0` the line's first code unit in the whole text. */
bool check_line(Check &c, Speller &sp, const unsigned char *s, size_t b0, size_t b1, uint64_t &sum,
                uint32_t cu0, uint32_t &line_units)
{
    /* measure: is it UTF-8, how long is it for the engine, is it simple */
    bool simple = true;
    uint32_t n_units = 0;
    size_t i = b0;
    uint32_t cp;
    while (i < b1) {
        int len = decode(s, b1, i, cp, true);
        if (!len)
            return false;
        if (!is_simple(cp))
            simple = false;
        n_units += units(cp);
        i += (size_t)len;
    }
    line_units = n_units;

    /* its words, a space-free stretch at a time */
    size_t first = c.ranges.size();
    i = b0;
    uint32_t u = 0;
    while (i < b1) {
        int len = decode(s, b1, i, cp, true);
        if (is_space(cp)) {
            i += (size_t)len;
            u += units(cp);
            continue;
        }
        size_t j = i;
        uint32_t uj = u;
        while (j < b1) {
            len = decode(s, b1, j, cp, true);
            if (is_space(cp))
                break;
            j += (size_t)len;
            uj += units(cp);
        }
        if (!(sp.ignore_addresses && looks_like_address(s + i, j - i)))
            check_chunk(c, sp, s, i, j, u);
        i = j;
        u = uj;
    }

    /* what the engine owes for this line */
    size_t last = c.ranges.size();
    if (simple) {
        for (size_t k = first; k < last; k++) {
            c.ranges[k].base = sum;
            c.ranges[k].jobs_before = (uint32_t)c.jobs.size();
        }
        sum += n_units;
        return true;
    }
    Job job;
    job.kind = last > first ? JOB_WALK : JOB_COUNT;
    job.cu0 = cu0;
    job.cu1 = cu0 + n_units;
    job.first = (uint32_t)first;
    job.last = (uint32_t)last;
    job.next = (uint32_t)first;
    job.pos = 0;
    job.chars = 0;
    job.state = 0;
    for (size_t k = first; k < last; k++) {
        c.ranges[k].base = sum;
        c.ranges[k].jobs_before = (uint32_t)c.jobs.size();
        c.ranges[k].walk = (int32_t)c.jobs.size();
    }
    c.jobs.push_back(job);
    return true;
}

Job *need_job(int job, int kind)
{
    if (!g_check.valid) {
        set_error("no text has been checked (spx_check_text first)");
        return nullptr;
    }
    if (job < 0 || (size_t)job >= g_check.jobs.size()) {
        set_error("no such job");
        return nullptr;
    }
    Job *j = &g_check.jobs[(size_t)job];
    if (kind && j->kind != kind) {
        set_error(kind == JOB_COUNT ? "that job is a line to walk, not to count"
                                    : "that job is a line to count, not to walk");
        return nullptr;
    }
    return j;
}

} /* namespace */

extern "C" {

/* ---------------------------------------------------------------------
 * The library
 * ------------------------------------------------------------------- */
SPX_API int spx_abi_version(void)
{
    return SPX_ABI_VERSION;
}

SPX_API const char *spx_library_version(void)
{
    return guard<const char *>("", [] {
        return set_text(std::string("spellxt ABI ") + std::to_string(SPX_ABI_VERSION) +
                        "; Hunspell " HUNSPELL_VERSION_STRING "; Unicode " SPX_UNICODE_VERSION);
    });
}

SPX_API const char *spx_last_error(void)
{
    return guard<const char *>("", [] { return set_text(g_error); });
}

/* The length in bytes of a text one of these exports just returned. */
SPX_API int spx_text_length(const char *text)
{
    return guard(0, [&] {
        if (!text)
            return 0;
        if (text == g_text.c_str())
            return (int)g_text.size();
        return (int)std::strlen(text);
    });
}

/* ---------------------------------------------------------------------
 * Spellers
 * ------------------------------------------------------------------- */

/* Opens a dictionary: its .aff (the rules) and its .dic (the words). A
 * speller handle, or 0 with the reason. */
SPX_API int spx_open(const char *aff_path, const char *dic_path)
{
    return guard(0, [&] {
        clear_error();
        std::string aff = aff_path ? aff_path : "", dic = dic_path ? dic_path : "", head;
        if (!look_at_file(aff, ".aff", SPX_MAX_AFF_BYTES, head))
            return 0;
        if (!look_at_file(dic, ".dic", SPX_MAX_DIC_BYTES, head))
            return 0;
        if (!dic_has_count(head)) {
            set_error("the .dic file does not begin with its number of words: " + dic);
            return 0;
        }
        if (open_count() >= SPX_MAX_SPELLERS) {
            set_error("too many open spellers");
            return 0;
        }
        std::unique_ptr<Speller> sp(new Speller());
        sp->hs.reset(new Hunspell(hunspell_path(aff).c_str(), hunspell_path(dic).c_str()));
        std::string named = sp->hs->get_dict_encoding();
        std::string enc = normal_encoding(named);
        if (enc == "utf8") {
            sp->utf8 = true;
            sp->encoding = "UTF-8";
        } else {
            sp->utf8 = false;
            for (const spx_encoding_row &e : k_encodings) {
                if (enc == e.name) {
                    sp->upper = e.upper;
                    sp->encoding = e.shown;
                    break;
                }
            }
            if (!sp->upper) {
                set_error("the dictionary is written in " + (named.empty() ? std::string("an encoding") : named) +
                          ", which spellxt cannot read: convert its two files to UTF-8 (and its SET line)");
                return 0;
            }
            for (int b = 0; b < 128; b++)
                if (sp->upper[b] != 0xFFFF)
                    sp->to_byte.emplace((uint32_t)sp->upper[b], (unsigned char)(b + 0x80));
        }
        read_joiners(*sp);
        read_spelling(*sp, aff, dic);
        int h = add_handle(sp.get());
        if (h)
            sp.release();
        return h;
    });
}

SPX_API int spx_close(int speller)
{
    return guard(0, [&] {
        clear_error();
        Speller *sp = need(speller);
        if (!sp)
            return 0;
        g_slots[(size_t)((speller & 0xFFFF) - 1)].obj = nullptr;
        delete sp;
        return 1;
    });
}

/* Closes every speller. How many were open. */
SPX_API int spx_close_all(void)
{
    return guard(0, [] {
        clear_error();
        int n = 0;
        for (Slot &s : g_slots) {
            if (s.obj) {
                Speller *sp = s.obj;
                s.obj = nullptr;
                delete sp;
                n++;
            }
        }
        return n;
    });
}

SPX_API int spx_open_count(void)
{
    return guard(0, [] { return open_count(); });
}

SPX_API int spx_is_open(int speller)
{
    return guard(0, [&] { return find_speller(speller) ? 1 : 0; });
}

/* Adds the words of one more .dic file, read with the speller's own
 * rules: a list of names, a trade's terms. 1, or 0 with the reason. */
SPX_API int spx_add_dictionary(int speller, const char *dic_path)
{
    return guard(0, [&] {
        clear_error();
        Speller *sp = need(speller);
        if (!sp)
            return 0;
        std::string dic = dic_path ? dic_path : "", head;
        if (!look_at_file(dic, ".dic", SPX_MAX_DIC_BYTES, head))
            return 0;
        if (!dic_has_count(head)) {
            set_error("the .dic file does not begin with its number of words: " + dic);
            return 0;
        }
        sp->hs->add_dic(hunspell_path(dic).c_str());
        if (sp->utf8)
            each_word(dic, [&](const std::string &word) {
                sp->ways.look(word);
                return true;
            });
        sp->cache.clear();
        return 1;
    });
}

/* What the dictionary is written in: "UTF-8", or the 8-bit encoding the
 * shim converts to and from. Words go in and come out as UTF-8 always. */
SPX_API const char *spx_encoding(int speller)
{
    return guard<const char *>("", [&] {
        clear_error();
        Speller *sp = need(speller);
        if (!sp)
            return empty_text();
        return set_text(sp->encoding);
    });
}

/* ---------------------------------------------------------------------
 * One word
 * ------------------------------------------------------------------- */

/* 1 the word is spelled correctly, 0 it is not, -1 the call was refused. */
SPX_API int spx_check(int speller, const char *word)
{
    return guard(-1, [&] {
        clear_error();
        Speller *sp = need(speller);
        std::string w;
        if (!sp || !take_word(word, w))
            return -1;
        return word_ok(*sp, w, false) ? 1 : 0;
    });
}

/* Hunspell's suggestions for a word, best first, one a line. The word is
 * asked with the dictionary's own apostrophe and answered with the typed
 * one. */
SPX_API const char *spx_suggest(int speller, const char *word)
{
    return guard<const char *>("", [&] {
        clear_error();
        Speller *sp = need(speller);
        std::string w, d;
        if (!sp || !take_word(word, w))
            return empty_text();
        if (!to_dictionary(*sp, dictionary_form(*sp, w), d) || d.empty())
            return empty_text();
        return set_text(with_apostrophes_of(w, join_lines(*sp, sp->hs->suggest(d))));
    });
}

/* The stems of a word ("running" gives "run"), one a line. */
SPX_API const char *spx_stem(int speller, const char *word)
{
    return guard<const char *>("", [&] {
        clear_error();
        Speller *sp = need(speller);
        std::string w;
        if (!sp || !take_word(word, w))
            return empty_text();
        return set_text(first_answer(*sp, w, [&](const std::string &d) { return sp->hs->stem(d); }));
    });
}

/* Hunspell's morphological analysis of a word, one reading a line. */
SPX_API const char *spx_analyze(int speller, const char *word)
{
    return guard<const char *>("", [&] {
        clear_error();
        Speller *sp = need(speller);
        std::string w;
        if (!sp || !take_word(word, w))
            return empty_text();
        return set_text(first_answer(*sp, w, [&](const std::string &d) { return sp->hs->analyze(d); }));
    });
}

/* ---------------------------------------------------------------------
 * A person's own words. They last until the speller is closed: a stack
 * keeps them (in a file, a property) and adds them again when it opens.
 * A word is kept as the dictionary would write it, its accents composed onto
 * their letters and its apostrophes the dictionary's own, and is found typed
 * any way (forms_of). A word that is removed is removed in all its forms,
 * or the text's other apostrophe would bring it back.
 * ------------------------------------------------------------------- */

namespace {

bool add_personal(Speller &sp, const std::string &word)
{
    std::string w = dictionary_form(sp, word), d;
    if (w.empty()) {
        set_error("no word given");   /* nothing but soft hyphens */
        return false;
    }
    if (!to_dictionary(sp, w, d)) {
        set_error("the dictionary's encoding (" + sp.encoding + ") cannot write that word");
        return false;
    }
    if (sp.hs->add(d) != 0) {
        set_error("Hunspell could not add the word");
        return false;
    }
    return true;
}

bool add_personal_like(Speller &sp, const std::string &word, const std::string &model)
{
    std::string w = dictionary_form(sp, word), like = dictionary_form(sp, model), d, m;
    if (w.empty() || like.empty()) {
        set_error("no word given");
        return false;
    }
    if (!to_dictionary(sp, w, d) || !to_dictionary(sp, like, m)) {
        set_error("the dictionary's encoding (" + sp.encoding + ") cannot write that word");
        return false;
    }
    if (sp.hs->add_with_affix(d, m) != 0) {
        set_error("the model word is not in the dictionary, or has no endings to lend");
        return false;
    }
    return true;
}

bool remove_personal(Speller &sp, const std::string &word)
{
    std::vector<std::string> forms = forms_of(sp, word);
    if (forms.empty()) {
        set_error("no word given");
        return false;
    }
    bool any = false;
    std::string d;
    for (const std::string &form : forms) {
        if (!to_dictionary(sp, form, d))
            continue;   /* it cannot be in the dictionary */
        if (sp.hs->remove(d) != 0) {
            set_error("Hunspell could not remove the word");
            return false;
        }
        any = true;
    }
    if (!any)
        set_error("the dictionary's encoding (" + sp.encoding + ") cannot write that word");
    return any;
}

} /* namespace */

SPX_API int spx_add_word(int speller, const char *word)
{
    return guard(0, [&] {
        clear_error();
        Speller *sp = need(speller);
        std::string w;
        if (!sp || !take_word(word, w))
            return 0;
        sp->cache.clear();
        return add_personal(*sp, w) ? 1 : 0;
    });
}

/* Adds a word that takes the endings of a word the dictionary has:
 * ("blog", "log") also accepts "blogs" and "blogging" where the
 * dictionary's "log" does. */
SPX_API int spx_add_word_like(int speller, const char *word, const char *model)
{
    return guard(0, [&] {
        clear_error();
        Speller *sp = need(speller);
        std::string w, m;
        if (!sp || !take_word(word, w) || !take_word(model, m))
            return 0;
        sp->cache.clear();
        return add_personal_like(*sp, w, m) ? 1 : 0;
    });
}

/* Makes a word wrong from now on, whatever the dictionary says. */
SPX_API int spx_remove_word(int speller, const char *word)
{
    return guard(0, [&] {
        clear_error();
        Speller *sp = need(speller);
        std::string w;
        if (!sp || !take_word(word, w))
            return 0;
        sp->cache.clear();
        return remove_personal(*sp, w) ? 1 : 0;
    });
}

/* A list of words, one a line, in the form of a Hunspell personal
 * dictionary: `word` adds it, `word/model` adds it with the endings of
 * `model`, `*word` makes it wrong. Lines may end LF, CR LF or CR, and a byte
 * order mark before the first is passed over. The number of lines taken, or
 * -1 when the list itself is refused; a line that is refused is skipped, and
 * the first such line is the last error. */
SPX_API int spx_add_words(int speller, const char *words)
{
    return guard(-1, [&] {
        clear_error();
        Speller *sp = need(speller);
        if (!sp)
            return -1;
        if (!words)
            return 0;
        size_t n = std::strlen(words);
        if (n > SPX_MAX_WORDS_BYTES) {
            set_error("the list of words is too large");
            return -1;
        }
        std::string text(words, n);
        if (!valid_utf8(text)) {
            set_error("the list of words is not valid UTF-8");
            return -1;
        }
        sp->cache.clear();
        int taken = 0;
        std::string first_refusal;
        size_t at = 0;
        /* A list saved by an editor that marks UTF-8 with a byte order mark
         * (Notepad's "UTF-8 with BOM"): the mark is not part of the first
         * word. */
        if (text.compare(0, 3, "\xEF\xBB\xBF") == 0)
            at = 3;
        while (at <= text.size()) {
            size_t end = text.find_first_of("\r\n", at);   /* CR LF: an empty line between them */
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr(at, end - at);
            at = end + 1;
            while (!line.empty() && (line.back() == ' ' || line.back() == '\t'))
                line.pop_back();
            size_t lead = 0;
            while (lead < line.size() && (line[lead] == ' ' || line[lead] == '\t'))
                lead++;
            line.erase(0, lead);
            if (line.empty())
                continue;
            bool removes = line[0] == '*';
            size_t slash = removes ? std::string::npos : line.find('/');
            std::string w = removes ? line.substr(1) : line.substr(0, slash), m;
            bool ok = !w.empty() && w.size() <= SPX_MAX_WORD_BYTES;
            if (slash != std::string::npos) {
                m = line.substr(slash + 1);
                ok = ok && !m.empty() && m.size() <= SPX_MAX_WORD_BYTES;
            }
            if (ok && removes)
                ok = remove_personal(*sp, w);
            else if (ok)
                ok = slash == std::string::npos ? add_personal(*sp, w) : add_personal_like(*sp, w, m);
            if (ok)
                taken++;
            else if (first_refusal.empty())
                first_refusal = line.size() > 80 ? line.substr(0, 80) : line;
        }
        clear_error();
        if (!first_refusal.empty())
            set_error("a line of the list was not taken: " + scrub_utf8(first_refusal));
        return taken;
    });
}

/* ---------------------------------------------------------------------
 * What a text's check passes over
 * ------------------------------------------------------------------- */

namespace {

bool *option_of(Speller &sp, const char *name)
{
    std::string n = normal_encoding(name ? name : "");   /* lower case, letters and digits */
    if (n == "ignorenumbers")
        return &sp.ignore_numbers;
    if (n == "ignoreuppercase")
        return &sp.ignore_uppercase;
    if (n == "ignoreaddresses")
        return &sp.ignore_addresses;
    set_error("an option is ignoreNumbers, ignoreUppercase or ignoreAddresses");
    return nullptr;
}

} /* namespace */

SPX_API int spx_set_option(int speller, const char *name, int value)
{
    return guard(0, [&] {
        clear_error();
        Speller *sp = need(speller);
        bool *option = sp ? option_of(*sp, name) : nullptr;
        if (!option)
            return 0;
        *option = value != 0;
        return 1;
    });
}

/* 1 or 0, or -1 for a handle that is not open or a name that is not an
 * option. */
SPX_API int spx_option(int speller, const char *name)
{
    return guard(-1, [&] {
        clear_error();
        Speller *sp = need(speller);
        bool *option = sp ? option_of(*sp, name) : nullptr;
        if (!option)
            return -1;
        return *option ? 1 : 0;
    });
}

/* ---------------------------------------------------------------------
 * A whole text
 * ------------------------------------------------------------------- */

/* Checks a text: `length` bytes of UTF-8, which the caller's string holds
 * as `code_units` UTF-16 code units (-1: not known, not compared). The
 * number of misspelled words found, or -1 with the reason. At most
 * SPX_MAX_RANGES are kept; past that the count stays there and the last
 * error says so. Then spx_check_words has the words, and spx_check_ranges
 * their places once every job (spx_check_jobs) is done. */
SPX_API int spx_check_text(int speller, const char *text, int length, int code_units)
{
    return guard(-1, [&] {
        clear_error();
        g_check = Check();
        Speller *sp = need(speller);
        if (!sp)
            return -1;
        if (length < 0 || (length > 0 && !text)) {
            set_error("no text given");
            return -1;
        }
        if ((unsigned)length > SPX_MAX_TEXT_BYTES) {
            set_error("the text is too large to check in one call");
            return -1;
        }
        const unsigned char *s = (const unsigned char *)text;
        size_t n = (size_t)length, b0 = 0;
        uint64_t sum = 0;
        uint64_t cu = 0;
        Check c;
        for (;;) {
            const unsigned char *lf = b0 < n ? (const unsigned char *)std::memchr(s + b0, '\n', n - b0) : nullptr;
            size_t b1 = lf ? (size_t)(lf - s) : n;
            uint32_t line_units = 0;
            if (!check_line(c, *sp, s, b0, b1, sum, (uint32_t)cu, line_units)) {
                set_error("the text is not valid UTF-8");
                return -1;
            }
            cu += line_units;
            if (!lf)
                break;
            sum += 1;   /* the line break is one char of a field */
            cu += 1;
            b0 = b1 + 1;
        }
        if (code_units >= 0 && (uint64_t)code_units != cu) {
            set_error("the text is " + std::to_string(code_units) + " code units for the engine and " +
                      std::to_string(cu) + " here: its places cannot be told");
            return -1;
        }
        /* a line after the last wrong word owes nothing */
        size_t needed = 0;
        for (const Range &r : c.ranges)
            needed = std::max(needed, r.walk >= 0 ? (size_t)r.walk + 1 : (size_t)r.jobs_before);
        c.jobs.resize(needed);
        c.valid = true;
        g_check = std::move(c);
        /* a note, not a refusal: the words that were kept are right */
        if (g_check.full)
            set_error("only the first " + std::to_string(SPX_MAX_RANGES) + " misspelled words are kept");
        return (int)g_check.ranges.size();
    });
}

/* How many jobs the last check left for the engine. 0: spx_check_ranges
 * is ready. */
SPX_API int spx_check_jobs(void)
{
    return guard(0, [] { return g_check.valid ? (int)g_check.jobs.size() : 0; });
}

/* 1: count the chars of the line (spx_check_job_count). 2: walk its chars
 * (spx_check_job_step for each, in order). 0: no such job. */
SPX_API int spx_check_job_kind(int job)
{
    return guard(0, [&] {
        clear_error();
        Job *j = need_job(job, 0);
        return j ? j->kind : 0;
    });
}

/* The job's line is code units [start, end) of the text, from 0. */
SPX_API int spx_check_job_start(int job)
{
    return guard(0, [&] {
        clear_error();
        Job *j = need_job(job, 0);
        return j ? (int)j->cu0 : 0;
    });
}

SPX_API int spx_check_job_end(int job)
{
    return guard(0, [&] {
        clear_error();
        Job *j = need_job(job, 0);
        return j ? (int)j->cu1 : 0;
    });
}

/* The engine's answer to a count job: the line is `chars` chars. */
SPX_API int spx_check_job_count(int job, int chars)
{
    return guard(0, [&] {
        clear_error();
        Job *j = need_job(job, JOB_COUNT);
        if (!j)
            return 0;
        if (chars < 1 || (uint32_t)chars > j->cu1 - j->cu0) {
            j->state = -1;
            set_error("a line cannot be that many chars");
            return 0;
        }
        j->chars = (uint32_t)chars;
        j->state = 1;
        return 1;
    });
}

/* The engine's next char of a walk job's line: it is `code_units` long.
 * 1 taken (the job is done when the whole line has been walked), 0 with
 * the reason. */
SPX_API int spx_check_job_step(int job, int code_units)
{
    return guard(0, [&] {
        clear_error();
        Job *j = need_job(job, JOB_WALK);
        if (!j)
            return 0;
        if (j->state != 0) {
            set_error(j->state == 1 ? "the line has been walked to its end already"
                                    : "the walk of that line went wrong before");
            return 0;
        }
        uint32_t line = j->cu1 - j->cu0;
        if (code_units < 1 || (uint32_t)code_units > line - j->pos) {
            j->state = -1;
            set_error(code_units < 1 ? "a char is at least one code unit" : "a char runs past the end of its line");
            return 0;
        }
        j->chars++;
        j->pos += (uint32_t)code_units;
        while (j->next < j->last) {
            Range &r = g_check.ranges[j->next];
            if (!r.c0 && r.u0 < j->pos)
                r.c0 = j->chars;
            if (r.c0 && r.u1 <= j->pos) {
                r.c1 = j->chars;
                j->next++;
                continue;
            }
            break;
        }
        if (j->pos == line)
            j->state = 1;
        return 1;
    });
}

/* The misspelled words' places, a line each: `start,end`, the first and
 * the last char of the word as a field counts them, ready for
 * `set the flaggedRanges of field ... to`. Empty with the reason while a
 * job is not done. */
SPX_API const char *spx_check_ranges(void)
{
    return guard<const char *>("", [] {
        clear_error();
        if (!g_check.valid) {
            set_error("no text has been checked (spx_check_text first)");
            return empty_text();
        }
        std::vector<uint64_t> before(g_check.jobs.size() + 1, 0);
        for (size_t k = 0; k < g_check.jobs.size(); k++) {
            if (g_check.jobs[k].state != 1) {
                set_error("the engine has not finished job " + std::to_string(k) + " of the text's lines");
                return empty_text();
            }
            before[k + 1] = before[k] + g_check.jobs[k].chars;
        }
        std::string out;
        out.reserve(g_check.ranges.size() * 12);
        for (const Range &r : g_check.ranges) {
            uint64_t base = r.base + before[r.jobs_before];
            uint64_t start, end;
            if (r.walk < 0) {
                start = base + r.u0 + 1;
                end = base + r.u1;
            } else {
                start = base + r.c0;
                end = base + r.c1;
            }
            if (!out.empty())
                out.push_back('\n');
            out += std::to_string(start);
            out.push_back(',');
            out += std::to_string(end);
        }
        return set_text(out);
    });
}

/* The distinct misspelled words of the last check, one a line, in the
 * order they first appear. */
SPX_API const char *spx_check_words(void)
{
    return guard<const char *>("", [] {
        clear_error();
        if (!g_check.valid) {
            set_error("no text has been checked (spx_check_text first)");
            return empty_text();
        }
        std::string out;
        for (const std::string &w : g_check.words) {
            if (!out.empty())
                out.push_back('\n');
            out += w;
        }
        return set_text(out);
    });
}

/* ---------------------------------------------------------------------
 * The dictionaries a stack can download
 * ------------------------------------------------------------------- */

/* Every tag of the catalog, one a line. */
SPX_API const char *spx_dictionary_list(void)
{
    return guard<const char *>("", [] {
        clear_error();
        std::string out;
        for (const spx_dictionary &d : k_dictionaries) {
            if (!out.empty())
                out.push_back('\n');
            out += d.tag;
        }
        return set_text(out);
    });
}

/* The language a tag names, in English: "German (Austria)". */
SPX_API const char *spx_dictionary_name(const char *tag)
{
    return guard<const char *>("", [&] {
        clear_error();
        int which = PART_AFF;
        const spx_dictionary *d = need_part(tag, "aff", which);
        return d ? set_text(d->name) : empty_text();
    });
}

/* The license the dictionary's authors gave it, as an SPDX expression. */
SPX_API const char *spx_dictionary_license(const char *tag)
{
    return guard<const char *>("", [&] {
        clear_error();
        int which = PART_AFF;
        const spx_dictionary *d = need_part(tag, "aff", which);
        return d ? set_text(d->license) : empty_text();
    });
}

/* Where one file of a dictionary is: part "aff", "dic" or "license". The
 * address names a fixed commit, so the file never changes under it. */
SPX_API const char *spx_dictionary_url(const char *tag, const char *part)
{
    return guard<const char *>("", [&] {
        clear_error();
        int which = PART_NONE;
        const spx_dictionary *d = need_part(tag, part, which);
        if (!d)
            return empty_text();
        if (which == PART_LICENSE && !d->license_bytes) {
            set_error(std::string("the dictionary \"") + d->tag + "\" has no license file where it comes from; "
                      "spx_dictionary_license names its license");
            return empty_text();
        }
        const char *file = which == PART_AFF ? "index.aff" : which == PART_DIC ? "index.dic" : "license";
        return set_text(std::string("https://raw.githubusercontent.com/" SPX_DICTIONARY_REPOSITORY "/") +
                        d->commit + "/dictionaries/" + d->tag + "/" + file);
    });
}

/* The size of that file in bytes; 0 for a license file that does not
 * exist, -1 for a tag or a part that does not. */
SPX_API int spx_dictionary_bytes(const char *tag, const char *part)
{
    return guard(-1, [&] {
        clear_error();
        int which = PART_NONE;
        const spx_dictionary *d = need_part(tag, part, which);
        if (!d)
            return -1;
        return (int)(which == PART_AFF ? d->aff_bytes : which == PART_DIC ? d->dic_bytes : d->license_bytes);
    });
}

/* Does this data have this SHA-256 (64 hex digits, either case)? 1 it
 * does, 0 it does not, -1 the digest is not one. For a dictionary from
 * anywhere else whose publisher gives its digest: the comparison is made
 * here, on the bytes, never by a script on two texts. */
SPX_API int spx_data_matches(const void *data, int length, const char *sha256)
{
    return guard(-1, [&] {
        clear_error();
        std::string want = sha256 ? sha256 : "";
        bool hex = want.size() == 64;
        for (char &ch : want) {
            if (ch >= 'A' && ch <= 'F')
                ch = (char)(ch - 'A' + 'a');
            if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f')))
                hex = false;
        }
        if (!hex) {
            set_error("a SHA-256 is 64 hex digits");
            return -1;
        }
        if (length < 0 || (length > 0 && !data)) {
            set_error("no data given");
            return -1;
        }
        return sha256_hex((const unsigned char *)data, (size_t)length) == want ? 1 : 0;
    });
}

/* Is this what was downloaded the file the catalog names? 1 its size and
 * its SHA-256 are the catalog's; 0 they are not (the reason says which);
 * -1 the tag or the part is not in the catalog. */
SPX_API int spx_dictionary_verify(const char *tag, const char *part, const void *data, int length)
{
    return guard(-1, [&] {
        clear_error();
        int which = PART_NONE;
        const spx_dictionary *d = need_part(tag, part, which);
        if (!d)
            return -1;
        uint32_t bytes = which == PART_AFF ? d->aff_bytes : which == PART_DIC ? d->dic_bytes : d->license_bytes;
        const char *sha = which == PART_AFF ? d->aff_sha256 : which == PART_DIC ? d->dic_sha256 : d->license_sha256;
        if (which == PART_LICENSE && !bytes) {
            set_error(std::string("the dictionary \"") + d->tag + "\" has no license file where it comes from");
            return -1;
        }
        if (length < 0 || (length > 0 && !data)) {
            set_error("no data given");
            return 0;
        }
        if ((uint32_t)length != bytes) {
            set_error("the file is " + std::to_string(length) + " bytes and the catalog's is " +
                      std::to_string(bytes) + ": the download is not whole, or not that file");
            return 0;
        }
        if (sha256_hex((const unsigned char *)data, (size_t)length) != sha) {
            set_error("the file's SHA-256 is not the catalog's: it is damaged, or not that file");
            return 0;
        }
        return 1;
    });
}

} /* extern "C" */
