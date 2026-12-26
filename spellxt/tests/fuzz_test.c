/*
 * fuzz_test.c - random words, random texts, random calls and damaged
 * dictionaries against the spellxt shim.
 *
 * Not a search for bugs in Hunspell (its own project fuzzes it): a search
 * for bugs in what this member adds around it. Each round makes a random
 * call on a few spellers, in any order: words and texts glued from
 * fragments (right, wrong, accented, in other alphabets, with hyphens,
 * stops, apostrophes, joiners, emoji and addresses), random bytes as words
 * and as text, wrong lengths, dead handles, and a text's jobs answered
 * rightly, wrongly, half or not at all.
 *
 * Two things are held to more than "it ended". A text made only of valid
 * fragments must be taken, and then:
 *   - with every code unit answered as one char, each range must begin and
 *     end on a character, hold no space, and spell exactly one of the words
 *     the shim lists as misspelled, and every listed word must be wrong
 *     when asked alone;
 *   - with a random cut into chars, the ranges must be as many, in order,
 *     and inside the text.
 * Under ASan/UBSan (CI) the run must end with no bad read, no overflow and
 * no leak; anywhere, it must end.
 *
 * Then dictionary FILES: copies of small ones, each with a few wounds (a
 * bit, a byte, bytes lost or doubled, a line gone, a number that became
 * another, a rule where none was), opened and asked things. Every one must
 * be refused or answer, and end. That is what a download cut short, a
 * changed file or its author's mistake can be. It is not a promise about a
 * file someone crafted to break a program: Hunspell's own security policy
 * (its SECURITY.md) covers words checked "against a dictionary installed
 * the normal way", not that.
 *
 *   spellxt_fuzz                three fixed seeds (what ctest runs)
 *   spellxt_fuzz SEED           one seed, for a longer run or to repeat a failure
 *   spellxt_fuzz SEED AFF DIC   200 damaged copies of that dictionary instead
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
    #include <windows.h>
#else
    #include <unistd.h>
#endif

extern int spx_abi_version(void);
extern const char *spx_library_version(void);
extern const char *spx_last_error(void);
extern int spx_text_length(const char *text);
extern int spx_open(const char *aff_path, const char *dic_path);
extern int spx_close(int speller);
extern int spx_close_all(void);
extern int spx_open_count(void);
extern int spx_is_open(int speller);
extern int spx_add_dictionary(int speller, const char *dic_path);
extern const char *spx_encoding(int speller);
extern int spx_check(int speller, const char *word);
extern const char *spx_suggest(int speller, const char *word);
extern const char *spx_stem(int speller, const char *word);
extern const char *spx_analyze(int speller, const char *word);
extern int spx_add_word(int speller, const char *word);
extern int spx_add_word_like(int speller, const char *word, const char *model);
extern int spx_remove_word(int speller, const char *word);
extern int spx_add_words(int speller, const char *words);
extern int spx_set_option(int speller, const char *name, int value);
extern int spx_option(int speller, const char *name);
extern int spx_check_text(int speller, const char *text, int length, int code_units);
extern int spx_check_jobs(void);
extern int spx_check_job_kind(int job);
extern int spx_check_job_start(int job);
extern int spx_check_job_end(int job);
extern int spx_check_job_count(int job, int chars);
extern int spx_check_job_step(int job, int code_units);
extern const char *spx_check_ranges(void);
extern const char *spx_check_words(void);
extern const char *spx_dictionary_list(void);
extern const char *spx_dictionary_name(const char *tag);
extern const char *spx_dictionary_license(const char *tag);
extern const char *spx_dictionary_url(const char *tag, const char *part);
extern int spx_dictionary_bytes(const char *tag, const char *part);
extern int spx_data_matches(const void *data, int length, const char *sha256);
extern int spx_dictionary_verify(const char *tag, const char *part, const void *data, int length);

static uint32_t s_rng = 1;
static uint32_t s_seed = 0;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static int pick(int n)
{
    return (int)(rnd() % (uint32_t)n);
}

static void fail(const char *what, const char *detail)
{
    printf("FAIL seed %u: %s [%s] [last error: %s]\n", (unsigned)s_seed, what, detail ? detail : "", spx_last_error());
    exit(1);
}

/* ---------------------------------------------------------------------
 * The two dictionaries, as in smoke_test.c but smaller
 * ------------------------------------------------------------------- */
static const char k_plain_aff[] =
    "SET UTF-8\n"
    "TRY esianrtolcdugmphbyfvkwz'\n"
    "WORDCHARS 0123456789'\xE2\x80\x99\xC2\xB7\n"
    "REP 1\n"
    "REP ie ei\n"
    "PFX U Y 1\n"
    "PFX U 0 un .\n"
    "SFX S Y 1\n"
    "SFX S 0 s .\n"
    "SFX G Y 2\n"
    "SFX G 0 ing [^e]\n"
    "SFX G e ing e\n";
static const char k_plain_dic[] =
    "29\n"
    "h\xE1\xBB\x99i\n" "re\xCC\x81sume\xCC\x81\n" "\xE0\xA6\xAC\xE0\xA7\x9C\n" "\xCE\xBB\xE1\xBD\xB1\n"   /* accents written in all three ways */
    "pre-\n" "co'\n" "utf-8\n" "c'\xC3\xA8\n" "ab\"c\n"
    "hello\n" "world/S\n" "the\n" "dog/S\n" "jump/SG\n" "known/U\n" "don't\n" "etc.\n" "e.g.\n" "Wi-Fi\n"
    "caf\xC3\xA9\n" "na\xC3\xAFve\n" "col\xC2\xB7legi\n" "Paris\n" "NASA\n" "receive/G\n" "I\n" "a\n" "well\n" "and\n";
static const char k_latin1_aff[] =
    "SET ISO8859-1\n"
    "TRY esianrtolcdugmphbyfvkwz\xE4\xF6\xFC\xDF\n"
    "SFX N Y 1\n"
    "SFX N 0 n [^n]\n";
static const char k_latin1_dic[] =
    "5\n"
    "Stra\xDF" "e/N\n" "M\xE4" "dchen\n" "\xFC" "ber\n" "gr\xFC" "n\n" "und\n";

/* The four above, then the two files a damaged copy is written to. */
static char s_paths[6][1200];

static FILE *open_utf8(const char *path, const char *mode)
{
#if defined(_WIN32)
    wchar_t wpath[1200], wmode[8];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, 1200)) return NULL;
    if (!MultiByteToWideChar(CP_UTF8, 0, mode, -1, wmode, 8)) return NULL;
    return _wfopen(wpath, wmode);
#else
    return fopen(path, mode);
#endif
}

/* This process's number, for the names of the files the test writes. Two
 * runs that share a temp folder must not write over, or remove, each
 * other's dictionaries: on 2026-12-26 two build folders were tested at
 * once, and the run that ended first removed the files the other was still
 * opening, which failed every seed of fifteen pairs. */
static unsigned long process_number(void)
{
#if defined(_WIN32)
    return (unsigned long)GetCurrentProcessId();
#else
    return (unsigned long)getpid();
#endif
}

static int write_file(const char *path, const char *body, size_t n)
{
    FILE *f = open_utf8(path, "wb");
    size_t done;
    if (!f) return 0;
    done = fwrite(body, 1, n, f);
    return fclose(f) == 0 && done == n;
}

static int write_dictionaries(void)
{
    static const char *const names[6] = { "plain.aff", "plain.dic", "latin1.aff", "latin1.dic", "damaged.aff", "damaged.dic" };
    static const char *const bodies[4] = { k_plain_aff, k_plain_dic, k_latin1_aff, k_latin1_dic };
    const char *tmp = getenv("TMPDIR");
    int i;
    if (!tmp || !tmp[0]) tmp = getenv("TEMP");
    if (!tmp || !tmp[0]) tmp = ".";
    for (i = 0; i < 6; i++) {
        snprintf(s_paths[i], sizeof s_paths[i], "%s/spellxt-fuzz-%lu-%s", tmp, process_number(), names[i]);
        if (i < 4 && !write_file(s_paths[i], bodies[i], strlen(bodies[i]))) return 0;
    }
    return 1;
}

static void remove_dictionaries(void)
{
    int i;
    for (i = 0; i < 6; i++) {
#if defined(_WIN32)
        wchar_t wpath[1200];
        if (MultiByteToWideChar(CP_UTF8, 0, s_paths[i], -1, wpath, 1200)) _wremove(wpath);
#else
        remove(s_paths[i]);
#endif
    }
}

/* ---------------------------------------------------------------------
 * Fragments
 * ------------------------------------------------------------------- */

/* Words, right and wrong, plain and not. Every one is valid UTF-8. */
static const char *const k_words[] = {
    "hello", "world", "worlds", "the", "dog", "dogs", "jump", "jumping", "unknown", "known", "well", "and",
    "helo", "wrold", "teh", "jumpping", "recieve", "receive", "receiving", "x", "I", "a", "i",
    "don't", "don\xE2\x80\x99t", "dont", "etc", "e", "g", "Wi", "Fi", "NASA", "Paris", "paris", "HELLO", "Hello", "hEllo",
    "caf\xC3\xA9", "cafe\xCC\x81", "cafe", "na\xC3\xAFve", "nai\xCC\x88ve", "col\xC2\xB7legi", "col", "legi",
    "3rd", "mp3", "42", "2024", "0", "utf-8", "utf", "CO\xE2\x82\x82", "n\xC2\xBA",
    "pre", "co", "co'", "c\xE2\x80\x99\xC3\xA8", "c'e\xCC\x80", "ab\xD7\xB4" "c", "b", "B", "XIV", "MMXXVI", "IIII",
    "Stra\xC3\x9F" "e", "Stra\xC3\x9F" "en", "M\xC3\xA4" "dchen", "\xC3\xBC" "ber", "gr\xC3\xBC" "n", "und", "Strasse",
    "\xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82", "\xD0\xBC\xD0\xB8\xD1\x80",                /* Russian */
    "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", "\xE3\x81\xAE",                                      /* Han, kana */
    "\xE0\xB8\x97\xE0\xB8\xB5\xE0\xB9\x88",                                                      /* Thai, with marks */
    "\xCE\xB1\xCE\xB2\xCE\xB3", "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85",   /* Greek, Hebrew, Arabic */
    "\xF0\x9D\x93\x97\xF0\x9D\x93\xB2",                                                          /* letters outside the BMP */
    "h\xE1\xBB\x99i", "h\xC3\xB4\xCC\xA3i", "ho\xCC\x82\xCC\xA3i", "ho\xCC\xA3\xCC\x82i",                         /* one word, its accents in four ways */
    "r\xC3\xA9sum\xC3\xA9", "\xE0\xA6\xAC\xE0\xA7\x9C", "\xE0\xA6\xAC\xE0\xA6\xA1\xE0\xA6\xBC", "\xCE\xBB\xCE\xAC", "\xCE\xBB\xE1\xBD\xB1",
};
#define N_WORDS ((int)(sizeof k_words / sizeof k_words[0]))

/* What stands between words, and inside them. Every one is valid UTF-8
 * for a text (the lone half of a pair is, there, as an engine sends it). */
static const char *const k_glue[] = {
    " ", " ", " ", " ", " ", "\n", "\n", "\r\n", "\t", ", ", ". ", ".", ".", "-", "-", "'", "\xE2\x80\x99",
    "--", "...", "/", "@", "://", "www.", "mailto:", "(", ")", "\"", "<", ">", ":", ";", "!", "?",
    "\xC2\xAD", "\xE2\x80\x8D", "\xE2\x80\x8C", "\xCC\x81", "\xCC\x88", "\xCC\xA3", "\xCC\x82", "\xE0\xA6\xBC", "\xCD\x84",
    "\xE2\x80\x90", "\xE2\x80\x91", "\xE2\x80\x94",
    "\xC2\xB7", "\xC2\xA0", "\xE2\x80\xA8", "\xE3\x80\x80", "\x0B", "\x7F", "\x01",
    "- ", " -", "' ", " '", "\xCA\xBC", "\xD7\xB3", "\xD7\xB4", "\xC2\xB2",
    "\xF0\x9F\x98\x80", "\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9", "\xEF\xB8\x8F", "\xED\xA0\x80", "\xEF\xBF\xBD",
};
#define N_GLUE ((int)(sizeof k_glue / sizeof k_glue[0]))

static const char *const k_tags[] = { "en", "EN", "en-GB", "en_gb", "de", "fr", "et", "eu", "xx", "", "e", "en-", "zz-ZZ-zz" };
static const char *const k_parts[] = { "aff", "dic", "license", "AFF", "", "zip", "aff " };
static const char *const k_options[] = { "ignoreNumbers", "ignoreUppercase", "ignoreAddresses", "IGNORE numbers", "ignore", "", "x" };

#define TEXT_MAX 12000
static char s_text[TEXT_MAX + 64];
static int s_text_n;
static int s_text_valid;

static void append(const char *piece, int n)
{
    if (s_text_n + n <= TEXT_MAX) {
        memcpy(s_text + s_text_n, piece, (size_t)n);
        s_text_n += n;
    }
}

/* A text glued from fragments. Sometimes random bytes are put in, and the
 * text is then no longer known to be UTF-8. */
static void make_text(void)
{
    int pieces = pick(4) == 0 ? pick(400) : pick(40), i;
    s_text_n = 0;
    s_text_valid = 1;
    for (i = 0; i < pieces; i++) {
        int kind = pick(40);
        if (kind < 22) {
            const char *w = k_words[pick(N_WORDS)];
            append(w, (int)strlen(w));
        } else if (kind < 38) {
            const char *g = k_glue[pick(N_GLUE)];
            append(g, (int)strlen(g));
        } else if (kind == 38) {
            append("\0", 1);   /* a NUL is a character of a text like another */
        } else if (pick(4) == 0) {
            char junk[8];
            int n = 1 + pick(6), k;
            for (k = 0; k < n; k++) junk[k] = (char)(rnd() & 0xFF);
            append(junk, n);
            s_text_valid = 0;
        }
    }
    s_text[s_text_n] = 0;
}

/* A word: one of the list, two glued, one damaged, random bytes, or long. */
static const char *make_word(void)
{
    static char buf[700];
    int kind = pick(12), n = 0, i;
    if (kind < 5) return k_words[pick(N_WORDS)];
    if (kind < 8) {
        int pieces = 1 + pick(4);
        for (i = 0; i < pieces; i++) {
            const char *p = pick(3) ? k_words[pick(N_WORDS)] : k_glue[pick(N_GLUE)];
            int len = (int)strlen(p);
            if (n + len < 600) {
                memcpy(buf + n, p, (size_t)len);
                n += len;
            }
        }
    } else if (kind < 10) {
        const char *w = k_words[pick(N_WORDS)];
        n = (int)strlen(w);
        memcpy(buf, w, (size_t)n);
        if (n > 0) buf[pick(n)] = (char)(rnd() & 0xFF);   /* often no longer UTF-8 */
    } else if (kind == 10) {
        n = pick(40);
        for (i = 0; i < n; i++) buf[i] = (char)(1 + (rnd() % 255));
    } else {
        n = 200 + pick(400);
        memset(buf, 'a' + pick(26), (size_t)n);
    }
    buf[n] = 0;
    return buf;
}

/* ---------------------------------------------------------------------
 * A valid text, held to its answer
 * ------------------------------------------------------------------- */
#define UNITS_MAX (TEXT_MAX + 64)
static unsigned char s_lead[UNITS_MAX];    /* 1 on the first unit of a code point */
static unsigned char s_break[UNITS_MAX];   /* 1 on a line feed */
static unsigned char s_blank[UNITS_MAX];   /* 1 on a space, a tab or a line end */
static int s_byte_of_unit[UNITS_MAX + 1];
static int s_units;

static void to_units(void)
{
    const unsigned char *s = (const unsigned char *)s_text;
    int i = 0;
    s_units = 0;
    while (i < s_text_n) {
        unsigned char c = s[i];
        int len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        s_byte_of_unit[s_units] = i;
        s_lead[s_units] = 1;
        s_break[s_units] = c == '\n';
        s_blank[s_units] = c == ' ' || (c >= 0x09 && c <= 0x0D);
        s_units++;
        if (len == 4) {
            s_byte_of_unit[s_units] = i;
            s_lead[s_units] = 0;
            s_break[s_units] = 0;
            s_blank[s_units] = 0;
            s_units++;
        }
        i += len;
    }
    s_byte_of_unit[s_units] = s_text_n;
}

static int has_line(const char *text, const char *line, size_t n)
{
    const char *p = text;
    while (*p) {
        const char *end = strchr(p, '\n');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        if (len == n && memcmp(p, line, n) == 0) return 1;
        if (!end) break;
        p = end + 1;
    }
    return 0;
}

/* Answers every job of the last check. `random_cut`: chars of one to four
 * code units, as no engine would cut them; otherwise a unit a char. The
 * chars of the whole text as that engine counts them. */
static int answer_jobs(int random_cut)
{
    int jobs = spx_check_jobs(), j, chars = s_units;
    for (j = 0; j < jobs; j++) {
        int a = spx_check_job_start(j), b = spx_check_job_end(j), kind = spx_check_job_kind(j), at = a, n = 0;
        if (a < 0 || b <= a || b > s_units || (a > 0 && !s_break[a - 1]) || (b < s_units && !s_break[b]))
            fail("a job is not one line of the text", "");
        while (at < b) {
            int len = random_cut ? 1 + pick(4) : 1;
            if (len > b - at) len = b - at;
            if (kind == 2 && spx_check_job_step(j, len) != 1) fail("a step of a walk was refused", "");
            at += len;
            n++;
        }
        if (kind == 1 && spx_check_job_count(j, n) != 1) fail("a count was refused", "");
        if (kind != 1 && kind != 2) fail("a job of no kind", "");
        chars -= (b - a) - n;
    }
    return chars;
}

static unsigned hold_valid_text(int h)
{
    static char words[TEXT_MAX * 2 + 64];
    const char *r;
    int count, again, chars, lines = 0, last_a = 0, last_b = 0;
    to_units();
    count = spx_check_text(h, s_text, s_text_n, s_units);
    if (count < 0) fail("a text of valid fragments was refused", s_text);
    if (spx_check_text(h, s_text, s_text_n, s_units + 1 + pick(3)) != -1) fail("a wrong count of code units was taken", "");

    /* a unit a char: each range is the units of a listed word */
    if (spx_check_text(h, s_text, s_text_n, s_units) != count) fail("the same text gave another count", "");
    answer_jobs(0);
    snprintf(words, sizeof words, "%s", spx_check_words());
    r = spx_check_ranges();
    if (count > 0 && !r[0]) fail("no ranges though every job was answered", "");
    while (*r) {
        int a = 0, b = 0, u;
        if (sscanf(r, "%d,%d", &a, &b) != 2) fail("a range that is not two numbers", r);
        if (a < 1 || b < a || b > s_units) fail("a range outside the text", r);
        if (a < last_a || a <= last_b) fail("ranges out of order or overlapping", r);
        if (!s_lead[a - 1] || (b < s_units && !s_lead[b])) fail("a range that cuts a character in two", r);
        for (u = a - 1; u < b; u++)
            if (s_blank[u]) fail("a range with a space in it", r);
        if (!has_line(words, s_text + s_byte_of_unit[a - 1], (size_t)(s_byte_of_unit[b] - s_byte_of_unit[a - 1])))
            fail("a range that spells no listed word", r);
        last_a = a;
        last_b = b;
        lines++;
        r = strchr(r, '\n');
        if (!r) break;
        r++;
    }
    if (lines != count) fail("as many ranges as words were counted", "");
    {
        /* every listed word is wrong when asked alone */
        char *w = words;
        while (*w) {
            char *end = strchr(w, '\n');
            if (end) *end = 0;
            if (spx_check(h, w) != 0) fail("a listed word is not wrong on its own", w);
            if (!end) break;
            w = end + 1;
        }
    }

    /* a random cut: as many ranges, in order, inside the text */
    again = spx_check_text(h, s_text, s_text_n, -1);
    if (again != count) fail("the same text gave another count", "");
    chars = answer_jobs(1);
    r = spx_check_ranges();
    lines = 0;
    last_a = last_b = 0;
    while (*r) {
        int a = 0, b = 0;
        if (sscanf(r, "%d,%d", &a, &b) != 2 || a < 1 || b < a || b > chars || a < last_a || b < last_b)
            fail("a range of a random cut is out of place", r);
        last_a = a;
        last_b = b;
        lines++;
        r = strchr(r, '\n');
        if (!r) break;
        r++;
    }
    if (lines != count) fail("a random cut lost or made ranges", "");
    return (unsigned)count;
}

/* The jobs answered wrongly, half, or not at all: nothing may break, and
 * the answer may then only be whole or empty. */
static unsigned abuse_jobs(void)
{
    int jobs = spx_check_jobs(), rounds = pick(12), i;
    unsigned sum = 0;
    for (i = 0; i < rounds; i++) {
        int j = pick(jobs + 3) - 1;
        switch (pick(5)) {
        case 0: sum += (unsigned)spx_check_job_count(j, pick(40) - 3); break;
        case 1: sum += (unsigned)spx_check_job_step(j, pick(9) - 2); break;
        case 2: sum += (unsigned)(spx_check_job_kind(j) + spx_check_job_start(j) + spx_check_job_end(j)); break;
        case 3: sum += (unsigned)spx_text_length(spx_check_ranges()); break;
        default: sum += (unsigned)spx_text_length(spx_check_words()); break;
        }
    }
    return sum;
}

/* ---------------------------------------------------------------------
 * Damaged dictionaries
 * ------------------------------------------------------------------- */

/* A dictionary that uses most kinds of rule, so that a wound meets them:
 * words made of words, tables that replace letters on the way in and out,
 * words by their sound, flags of two letters. */
static const char k_rules_aff[] =
    "SET UTF-8\nLANG hu_HU\nFLAG long\nTRY abcdefghijklmnopqrstuvwxyz\nKEY qwert|asdf\nWORDCHARS -\n"
    "ICONV 2\nICONV \xE2\x80\x99 '\nICONV ij \xC4\xB3\nOCONV 1\nOCONV \xC4\xB3 ij\n"
    "REP 2\nREP f ph\nREP ^alot$ a_lot\nMAP 2\nMAP a\xC3\xA1(aa)\nMAP o\xC3\xB3\nBREAK 2\nBREAK -\nBREAK ^-\n"
    "PHONE 4\nPHONE AH(AEIOUY)- *H\nPHONE CH *\nPHONE O< O\nPHONE E^ A\n"
    "NOSUGGEST Nn\nFORBIDDENWORD Ff\nKEEPCASE Kk\nNEEDAFFIX Hh\nCIRCUMFIX Xx\nIGNORE \xCC\x81\n"
    "COMPOUNDMIN 2\nCOMPOUNDFLAG Cc\nCOMPOUNDBEGIN Bb\nCOMPOUNDMIDDLE Mm\nCOMPOUNDEND Dd\nCOMPOUNDPERMITFLAG Pp\n"
    "ONLYINCOMPOUND Oo\nCOMPOUNDROOT Rr\nCOMPOUNDWORDMAX 4\nCOMPOUNDSYLLABLE 6 aeiou\nSYLLABLENUM Ll\n"
    "CHECKCOMPOUNDDUP\nCHECKCOMPOUNDCASE\nCHECKCOMPOUNDTRIPLE\nCHECKCOMPOUNDREP\n"
    "CHECKCOMPOUNDPATTERN 2\nCHECKCOMPOUNDPATTERN oo b\nCHECKCOMPOUNDPATTERN e/Cc f/Dd x\n"
    "COMPOUNDRULE 2\nCOMPOUNDRULE (Tt)*(Cc)\nCOMPOUNDRULE (Bb)(Mm)?(Dd)\n"
    "PFX Un Y 2\nPFX Un 0 un .\nPFX Un 0 re [^r]\n"
    "SFX Ss Y 3\nSFX Ss 0 s/Un .\nSFX Ss e ing [^aeiou]e\nSFX Ss y ies [^aeiou]y is:plural\n";
static const char k_rules_dic[] =
    "9\nfoo/UnSs\tst:foo\nbar/SsCc\nword/CcDd\nbake/Ss\nparty/SsCc\nphone/Kk\nf\xC3\xA1k/Ff\nfoo bar\nz\xC4\xB3n/Bb\tph:zijn\n";

/* What a wound can put in: whole rules, and the pieces a reader of rules
 * trips on. */
static const char *const k_shards[] = {
    "SFX A Y 1\nSFX A 0 s .\n", "PFX B Y 1\nPFX B 0 re .\n", "FLAG long\n", "FLAG num\n", "FLAG UTF-8\n", "SET UTF-8\n",
    "SET ISO8859-1\n", "COMPOUNDFLAG A\n", "COMPOUNDMIN 1\n", "COMPOUNDRULE 1\nCOMPOUNDRULE A*B?C\n", "COMPOUNDBEGIN A\n",
    "COMPOUNDEND A\n", "COMPOUNDPERMITFLAG A\n", "CHECKCOMPOUNDPATTERN 1\nCHECKCOMPOUNDPATTERN a b c\n", "CIRCUMFIX A\n",
    "FORBIDDENWORD A\n", "NEEDAFFIX A\n", "MAP 1\nMAP a(ss)b\n", "REP 1\nREP a bb\n", "PHONE 1\nPHONE AH(AEIOUY)- *H\n",
    "ICONV 1\nICONV a b\n", "OCONV 1\nOCONV a b\n", "BREAK 1\nBREAK -\n", "AF 1\nAF AB\n", "AM 1\nAM st:x\n",
    "COMPLEXPREFIXES\n", "FULLSTRIP\n", "IGNORE aeiou\n", "MAXNGRAMSUGS 9\n", "MAXDIFF 10\n", "LANG tr\n", "CHECKSHARPS\n",
    "0", "-1", "65535", "65536", "2147483647", "99999999999", "/", "\\/", "/999", "\t", " ", "\n", "[", "]", "[^", ".", "\r",
    "\xFF", "\xC3", "\xE2\x82", "\xF0\x9F\x98\x80",
};
#define N_SHARDS ((int)(sizeof k_shards / sizeof k_shards[0]))
#define WOUND_ROOM 4096   /* more than eight wounds can add */

/* One wound to `b`, whose length it may change. */
static size_t wound(char *b, size_t n)
{
    size_t at = n ? rnd() % n : 0, k = 1 + (size_t)pick(40), line = at;
    if (k > n - at) k = n - at;
    while (line > 0 && b[line - 1] != '\n') line--;
    switch (pick(8)) {
    case 0:
        if (n) b[at] = (char)(b[at] ^ (1 << pick(8)));
        break;
    case 1:
        if (n) b[at] = (char)(rnd() & 0xFF);
        break;
    case 2:   /* bytes lost */
        memmove(b + at, b + at + k, n - at - k);
        n -= k;
        break;
    case 3:   /* bytes twice */
        memmove(b + at + k, b + at, n - at);
        n += k;
        break;
    case 4:   /* a line lost */
        for (k = line; k < n && b[k] != '\n'; k++) { }
        if (k < n) k++;
        memmove(b + line, b + k, n - k);
        n -= k - line;
        break;
    case 5:   /* another number */
        while (at < n && !(b[at] >= '0' && b[at] <= '9')) at++;
        if (at < n) b[at] = (char)('0' + pick(10));
        break;
    default: {
        const char *shard = k_shards[pick(N_SHARDS)];
        k = strlen(shard);
        if (pick(2)) at = line;
        memmove(b + at + k, b + at, n - at);
        memcpy(b + at, shard, k);
        n += k;
        break;
    }
    }
    return n;
}

/* A word as the damaged list has it, sometimes doubled or with a letter
 * changed. Its bytes may be of no encoding at all. */
static const char *listed_word(const char *dic, size_t n)
{
    static char buf[200];
    size_t at = n ? rnd() % n : 0, m = 0;
    while (at > 0 && dic[at - 1] != '\n') at--;
    while (at + m < n && m < 90 && dic[at + m] != '\n' && dic[at + m] != '/' && dic[at + m] != '\t' && dic[at + m] != 0) m++;
    memcpy(buf, dic + at, m);
    if (pick(3) == 0) {
        memcpy(buf + m, buf, m);
        m += m;
    }
    if (m && pick(3) == 0) buf[rnd() % m] = (char)('a' + pick(26));
    buf[m] = 0;
    return buf;
}

/* The rules above are read to their end while nothing is damaged: a
 * mistake of this test's own near the top would hide every rule after it
 * from the wounds, and the run would still end. */
static void hold_rules(void)
{
    static const char *const right[] = { "foo", "unfoos", "baking", "parties", "barword", "foo-bar", "zijn" };
    static const char *const wrong[] = { "foobar", "f\xC3\xA1k", "PHONE", "bakes-xx", "fone" };
    int h, i;
    if (!write_file(s_paths[4], k_rules_aff, sizeof k_rules_aff - 1) || !write_file(s_paths[5], k_rules_dic, sizeof k_rules_dic - 1))
        fail("the dictionary of rules could not be written", s_paths[4]);
    h = spx_open(s_paths[4], s_paths[5]);
    if (h <= 0) fail("the dictionary of rules did not open", "");
    for (i = 0; i < (int)(sizeof right / sizeof right[0]); i++)
        if (spx_check(h, right[i]) != 1) fail("a word the rules make was not known", right[i]);
    for (i = 0; i < (int)(sizeof wrong / sizeof wrong[0]); i++)
        if (spx_check(h, wrong[i]) != 0) fail("a word the rules do not make was known", wrong[i]);
    if (!has_line(spx_suggest(h, "fone"), "phone", 5)) fail("a rule of replacement gave no suggestion", spx_suggest(h, "fone"));
    spx_close(h);
}

static unsigned damaged_copies(const char *aff, size_t aff_n, const char *dic, size_t dic_n, int copies)
{
    char *a = (char *)malloc(aff_n + WOUND_ROOM), *d = (char *)malloc(dic_n + WOUND_ROOM);
    unsigned sum = 0;
    int i, k;
    if (!a || !d) fail("no memory for a copy", "");
    for (i = 0; i < copies; i++) {
        size_t an = aff_n, dn = dic_n;
        int which = pick(4), h;   /* 0: the rules, 1: the words, else both */
        memcpy(a, aff, an);
        memcpy(d, dic, dn);
        if (which != 1) for (k = 1 + pick(8); k > 0; k--) an = wound(a, an);
        if (which != 0) for (k = 1 + pick(6); k > 0; k--) dn = wound(d, dn);
        if (!write_file(s_paths[4], a, an) || !write_file(s_paths[5], d, dn)) fail("a damaged copy could not be written", s_paths[4]);
        h = spx_open(s_paths[4], s_paths[5]);
        if (h < 0) fail("open answered something else", "");
        if (h == 0) {
            if (!spx_last_error()[0]) fail("a dictionary was refused with no reason", "");
            continue;
        }
        sum++;
        for (k = 0; k < 8; k++) {
            const char *w = listed_word(d, dn);
            int r = spx_check(h, w);
            if (r < -1 || r > 1) fail("check answered something else", w);
            if (k < 3) sum += (unsigned)strlen(spx_suggest(h, w));
            sum += (unsigned)strlen(spx_stem(h, w)) + (unsigned)strlen(spx_analyze(h, w));
        }
        sum += (unsigned)spx_add_word_like(h, "newword", listed_word(d, dn));
        sum += (unsigned)strlen(spx_suggest(h, "newwrod"));
        do make_text(); while (!s_text_valid);
        to_units();
        k = spx_check_text(h, s_text, s_text_n, s_units);
        if (k < 0) fail("a text of valid fragments was refused", s_text);
        answer_jobs(0);
        if (k > 0 && !spx_check_ranges()[0]) fail("no ranges though every job was answered", "");
        if (spx_close(h) != 1) fail("a damaged dictionary's speller did not close", "");
    }
    free(a);
    free(d);
    return sum;
}

/* A whole file, for the dictionary a person names. */
static char *read_file(const char *path, size_t *n)
{
    FILE *f = open_utf8(path, "rb");
    char *b = NULL;
    long size;
    if (f && fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0) {
        b = (char *)malloc((size_t)size + 1);
        if (b) *n = fread(b, 1, (size_t)size, f);
    }
    if (f) fclose(f);
    if (!b) {
        printf("spellxt fuzz: cannot read %s\n", path);
        exit(1);
    }
    return b;
}

static unsigned run_seed(uint32_t seed)
{
    static const char k_digest[] = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    int handles[5] = { 0, 0, 0, 0, 0 }, round, i;
    unsigned sum = 0;
    s_seed = seed;
    s_rng = seed ? seed : 1;
    for (round = 0; round < 2500; round++) {
        int slot = pick(5), h = handles[slot];
        const char *w, *t;
        switch (pick(24)) {
        case 0:
        case 1:
            if (h) spx_close(h);
            handles[slot] = pick(4) ? spx_open(s_paths[0], s_paths[1]) : spx_open(s_paths[2], s_paths[3]);
            if (!handles[slot]) fail("a dictionary of the test's own did not open", "");
            break;
        case 2:
            sum += (unsigned)spx_close(h);   /* the handle stays in the table, dead: later calls meet it */
            break;
        case 3:
        case 4:
        case 5:
            w = make_word();
            i = spx_check(h, w);
            if (i < -1 || i > 1) fail("check answered something else", w);
            sum += (unsigned)(i + 1);
            break;
        case 6:
            t = spx_suggest(h, make_word());
            sum += (unsigned)spx_text_length(t) + (unsigned)strlen(t);
            break;
        case 7:
            t = spx_stem(h, make_word());
            sum += (unsigned)strlen(t);
            t = spx_analyze(h, make_word());
            sum += (unsigned)strlen(t);
            break;
        case 8:
            w = make_word();
            sum += (unsigned)spx_add_word(h, w);
            break;
        case 9:
            sum += (unsigned)spx_add_word_like(h, k_words[pick(N_WORDS)], pick(3) ? "jump" : make_word());
            break;
        case 10:
            sum += (unsigned)spx_remove_word(h, pick(3) ? k_words[pick(N_WORDS)] : make_word());
            break;
        case 11:
            make_text();
            if (!memchr(s_text, 0, (size_t)s_text_n)) sum += (unsigned)(spx_add_words(h, s_text) + 1);
            break;
        case 12:
            sum += (unsigned)spx_set_option(h, k_options[pick(7)], pick(3) - 1) + (unsigned)(spx_option(h, k_options[pick(7)]) + 1);
            break;
        case 13:
        case 14:
        case 15:
        case 16:
            make_text();
            if (h && spx_is_open(h) && s_text_valid) {
                sum += hold_valid_text(h);
            } else {
                i = spx_check_text(h, s_text, s_text_n, pick(3) ? -1 : pick(s_text_n + 2));
                if (i >= 0) {
                    to_units();   /* the shim took it, so it is UTF-8 after all */
                    answer_jobs(pick(2));
                }
                sum += (unsigned)(i + 1) + (unsigned)spx_text_length(spx_check_ranges());
            }
            break;
        case 17:
            make_text();
            i = spx_check_text(h, s_text, s_text_n, -1);
            sum += (unsigned)(i + 1) + abuse_jobs();
            break;
        case 18:
            sum += (unsigned)spx_text_length(spx_dictionary_name(k_tags[pick(13)])) +
                   (unsigned)spx_text_length(spx_dictionary_license(k_tags[pick(13)])) +
                   (unsigned)spx_text_length(spx_dictionary_url(k_tags[pick(13)], k_parts[pick(7)])) +
                   (unsigned)(spx_dictionary_bytes(k_tags[pick(13)], k_parts[pick(7)]) + 1);
            break;
        case 19:
            make_text();
            sum += (unsigned)(spx_dictionary_verify(k_tags[pick(13)], k_parts[pick(7)], s_text, s_text_n) + 1);
            sum += (unsigned)(spx_data_matches(s_text, s_text_n, pick(4) ? k_digest : make_word()) + 1);
            break;
        case 20:
            /* Wrong lengths and no data: nothing may be read through them. */
            sum += (unsigned)(spx_check_text(h, NULL, pick(3), -1) + 1) + (unsigned)(spx_check_text(h, "x", -1 - pick(5), -1) + 1);
            sum += (unsigned)(spx_dictionary_verify("en", "aff", NULL, pick(3)) + 1) + (unsigned)(spx_dictionary_verify("en", "dic", "x", -pick(3)) + 1);
            sum += (unsigned)(spx_data_matches(NULL, pick(3), k_digest) + 1) + (unsigned)(spx_data_matches("abc", -1 - pick(3), k_digest) + 1);
            sum += (unsigned)spx_check(h, NULL) + (unsigned)spx_add_words(h, NULL) + (unsigned)spx_add_dictionary(h, NULL);
            break;
        case 21: {
            /* Handles that never were. */
            int dead = (int)rnd();
            sum += (unsigned)spx_is_open(dead) + (unsigned)spx_close(dead) + (unsigned)(spx_check(dead, "hello") + 1);
            sum += (unsigned)spx_text_length(spx_encoding(dead)) + (unsigned)spx_text_length(spx_suggest(dead, "helo"));
            sum += (unsigned)spx_add_word(dead, "x") + (unsigned)(spx_check_text(dead, "helo", 4, 4) + 1);
            break;
        }
        case 22:
            sum += (unsigned)spx_add_dictionary(h, pick(2) ? s_paths[1] : s_paths[0]);
            i = spx_open(make_word(), s_paths[1]);   /* a path that is a random word: all but never a file */
            if (i) spx_close(i);
            break;
        default:
            sum += (unsigned)spx_is_open(h) + (unsigned)spx_open_count() + (unsigned)spx_abi_version();
            sum += (unsigned)spx_text_length(spx_library_version()) + (unsigned)spx_text_length(spx_last_error());
            sum += (unsigned)(spx_text_length(spx_dictionary_list()) > 100);
            break;
        }
    }
    sum += (unsigned)spx_close_all();
    if (spx_open_count() != 0) fail("spellers were left open", "");
    hold_rules();
    sum += damaged_copies(k_rules_aff, sizeof k_rules_aff - 1, k_rules_dic, sizeof k_rules_dic - 1, 150);
    sum += damaged_copies(k_plain_aff, sizeof k_plain_aff - 1, k_plain_dic, sizeof k_plain_dic - 1, 40);
    sum += damaged_copies(k_latin1_aff, sizeof k_latin1_aff - 1, k_latin1_dic, sizeof k_latin1_dic - 1, 40);
    if (spx_open_count() != 0) fail("damaged dictionaries were left open", "");
    return sum;
}

int main(int argc, char **argv)
{
    unsigned sum = 0;
    /* A failure must not lose its own line. fail() ends the process with
     * spellers still open, and under ASan the leak checker then ends it
     * before stdio is flushed: with the output going to a file or a pipe
     * (CI), the report of the leaks was all that arrived (2026-12-26). */
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!write_dictionaries()) {
        printf("spellxt fuzz: cannot write its dictionaries\n");
        return 1;
    }
    if (argc == 4) {
        size_t aff_n = 0, dic_n = 0;
        char *aff = read_file(argv[2], &aff_n), *dic = read_file(argv[3], &dic_n);
        s_seed = (uint32_t)strtoul(argv[1], NULL, 10);
        s_rng = s_seed ? s_seed : 1;
        sum = damaged_copies(aff, aff_n, dic, dic_n, 200);
        free(aff);
        free(dic);
        remove_dictionaries();
        printf("spellxt fuzz: 200 damaged copies ended, seed %s (checksum %u)\n", argv[1], sum);
        return 0;
    }
    if (argc > 1) {
        sum = run_seed((uint32_t)strtoul(argv[1], NULL, 10));
        remove_dictionaries();
        printf("spellxt fuzz: seed %s ended (checksum %u)\n", argv[1], sum);
        return 0;
    }
    sum += run_seed(1);
    sum += run_seed(2);
    sum += run_seed(3);
    remove_dictionaries();
    printf("spellxt fuzz: 3 seeds ended (checksum %u)\n", sum);
    return 0;
}
