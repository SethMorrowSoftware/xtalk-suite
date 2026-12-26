/*
 * smoke_test.c - the runtime test of the spellxt shim.
 *
 * Links against the spellxt library (or, for the web, the archive) and
 * drives Hunspell through the same C entry points the LCB binding calls. It
 * proves what a compile cannot: that a dictionary in UTF-8 and in an 8-bit
 * encoding is read and answered in UTF-8, that a path in any alphabet opens,
 * that a file past the size limit is refused before it is read, that a
 * refusal is a value with a reason and never a crash, that a stale handle
 * is harmless, and above all that the places of the misspelled words of a
 * text are a FIELD's chars whatever the engine's rules for a char are.
 *
 * That last part is the reason this file plays the engine. The shim never
 * decides which code units make one char: it leaves jobs, and the binding
 * answers them with the engine's own chunks. Here four stand-in engines
 * answer them (every code unit a char; every code point a char; marks,
 * joiners and emoji sequences clustered; and a random cut that no engine
 * would make), and for each the ranges must be the ones this file works out
 * for itself from the same cut.
 *
 * It writes its own dictionaries, a few dozen words each, so it needs no
 * download. Where SPELLXT_TEST_DICTIONARIES names a folder holding
 * en/index.aff, en/index.dic and en/license from the catalog's commit, the
 * real English dictionary is verified against the catalog, opened and
 * asked; SPELLXT_REQUIRE_DICTIONARIES=1 makes its absence a failure (CI).
 *
 * EVERY export of src/spell_shim.cpp is called here:
 * tools/check-shim-coverage.py refuses an export this file never calls.
 *
 * Enable with -DSPELLXT_BUILD_TESTS=ON, then run `ctest` (or the binary).
 * Run under ASan/UBSan in CI (native-spellxt.yml).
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

/* The shim's exports, declared as the engine's FFI sees them: plain C. */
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

static int s_checks = 0;
static int s_failed = 0;

#define CHECK(cond, ...)                                                      \
    do {                                                                      \
        s_checks++;                                                           \
        if (!(cond)) {                                                        \
            s_failed++;                                                       \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                       \
            printf(__VA_ARGS__);                                              \
            printf(" [last error: %s]\n", spx_last_error());                  \
        }                                                                     \
    } while (0)

/* ---------------------------------------------------------------------
 * The characters this file needs that are not ASCII, by name. The source
 * stays ASCII (a compiler's guess at a source file's encoding is not part
 * of the test), and each literal is closed after its bytes, so no letter
 * that follows can be read as one more hex digit.
 * ------------------------------------------------------------------- */
#define E_ACUTE "\xC3\xA9"          /* U+00E9, e with an acute accent */
#define I_DIAERESIS "\xC3\xAF"      /* U+00EF, i with a diaeresis */
#define SHARP_S "\xC3\x9F"          /* U+00DF */
#define A_UMLAUT "\xC3\xA4"         /* U+00E4 */
#define U_UMLAUT "\xC3\xBC"         /* U+00FC */
#define U_UMLAUT_CAP "\xC3\x9C"     /* U+00DC */
#define MIDDLE_DOT "\xC2\xB7"       /* U+00B7 */
#define SOFT_HYPHEN "\xC2\xAD"      /* U+00AD */
#define ACUTE "\xCC\x81"            /* U+0301, a combining acute accent */
#define DIAERESIS "\xCC\x88"        /* U+0308, a combining diaeresis */
#define QUOTE_OPEN "\xE2\x80\x98"   /* U+2018 */
#define QUOTE_CLOSE "\xE2\x80\x99"  /* U+2019, which is also the typographic apostrophe */
#define HYPHEN "\xE2\x80\x90"       /* U+2010 */
#define NB_HYPHEN "\xE2\x80\x91"    /* U+2011, the hyphen no line breaks at */
#define ZWNJ "\xE2\x80\x8C"         /* U+200C */
#define ZWJ "\xE2\x80\x8D"          /* U+200D */
#define DASH "\xE2\x80\x94"         /* U+2014 */
#define EN_DASH "\xE2\x80\x93"      /* U+2013 */
#define E_GRAVE "\xC3\xA8"          /* U+00E8 */
#define GRAVE "\xCC\x80"            /* U+0300, a combining grave accent */
#define SUB_TWO "\xE2\x82\x82"      /* U+2082, a subscript two */
#define SUPER_TWO "\xC2\xB2"        /* U+00B2, a superscript two */
#define ORDINAL "\xC2\xBA"          /* U+00BA, the raised o of "no." in Spanish */
#define LETTER_APOS "\xCA\xBC"      /* U+02BC, a letter to Unicode: the apostrophe of Breton and Ukrainian texts */
#define GERESH "\xD7\xB3"           /* U+05F3, Hebrew's own apostrophe */
#define GERSHAYIM "\xD7\xB4"        /* U+05F4, its double */
#define GRIN "\xF0\x9F\x98\x80"     /* U+1F600: two code units */
#define MAN "\xF0\x9F\x91\xA8"      /* U+1F468 */
#define WOMAN "\xF0\x9F\x91\xA9"    /* U+1F469 */
#define GIRL "\xF0\x9F\x91\xA7"     /* U+1F467 */
#define FAMILY MAN ZWJ WOMAN ZWJ GIRL                       /* one char where emoji sequences cluster: eight code units */
#define NIHONGO "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E"      /* U+65E5 U+672C U+8A9E: three Han characters */
#define KANA_NO "\xE3\x81\xAE"                              /* U+306E */
#define THAI_THI "\xE0\xB8\x97\xE0\xB8\xB5\xE0\xB9\x88"     /* U+0E17 U+0E35 U+0E48: a Thai letter under two marks */
#define REPLACEMENT "\xEF\xBF\xBD"                          /* U+FFFD, for what is not text */
#define LONE_HALF "\xED\xA0\x80"                            /* U+D800 as three bytes: half a pair, alone */
#define LAST_HALF "\xED\xBF\xBF"                            /* U+DFFF: the last half there is */
#define DESERET_FIRST "\xF0\x90\x90\x80"                    /* U+10400 */
#define DESERET_LAST "\xF0\x90\x90\xA7"                     /* U+10427 */
#define DESERET_SMALL_FIRST "\xF0\x90\x90\xA8"              /* U+10428 */
#define DESERET_SMALL_LAST "\xF0\x90\x91\x8F"               /* U+1044F */
#define LINEAR_B_FIRST "\xF0\x90\x80\x80"                   /* U+10000, the first there is */
#define LINEAR_B_LAST "\xF0\x90\x80\x8B"                    /* U+1000B */

/* Hebrew: the letters of prof' ("professor"), of tsah"l (an abbreviation),
 * of g'irafa ("giraffe"), and a final mem to misspell the second with. */
#define HE_PROF "\xD7\xA4\xD7\xA8\xD7\x95\xD7\xA4"
#define HE_TSAH "\xD7\xA6\xD7\x94"
#define HE_L "\xD7\x9C"
#define HE_MEM "\xD7\x9D"
#define HE_G "\xD7\x92"
#define HE_IRAFA "\xD7\x99\xD7\xA8\xD7\xA4\xD7\x94"

/* Devanagari: the letter ka, and ka with a vowel sign on it. */
#define NE_KA "\xE0\xA4\x95"
#define NE_KU "\xE0\xA4\x95\xE0\xA5\x81"

/* Ukrainian: ob and yekt, the two halves of "object" around its apostrophe. */
#define UK_OB "\xD0\xBE\xD0\xB1"
#define UK_YEKT "\xD1\x94\xD0\xBA\xD1\x82"

/* Russian: privet ("hello") and mir ("world"), in UTF-8. */
#define RU_PRIVET "\xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82"
#define RU_PRIVET_CAP "\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82"
#define RU_PRIVET_CAPS "\xD0\x9F\xD0\xA0\xD0\x98\xD0\x92\xD0\x95\xD0\xA2"
#define RU_PREVET "\xD0\xBF\xD1\x80\xD0\xB5\xD0\xB2\xD0\xB5\xD1\x82"       /* privet, misspelled */
#define RU_MIR "\xD0\xBC\xD0\xB8\xD1\x80"
/* A Serbian name, whose first letter (U+0402) is byte 0x80 in CP1251, and the rest of it. */
#define SR_URA "\xD1\x83\xD1\x80\xD0\xB0"
#define SR_DJURA "\xD0\x82" SR_URA

/* One letter in all its ways. Vietnamese's o with a circumflex and a dot
 * below: one character; the o with either accent and then the other one
 * (Windows' keyboard gives the first of these); and three characters. */
#define VI_O "\xE1\xBB\x99"                                /* U+1ED9 */
#define DOT_BELOW "\xCC\xA3"                               /* U+0323 */
#define CIRCUMFLEX "\xCC\x82"                              /* U+0302 */
#define VI_O_WINDOWS "\xC3\xB4" DOT_BELOW                  /* U+00F4 U+0323 */
#define VI_O_DOT "\xE1\xBB\x8D" CIRCUMFLEX                 /* U+1ECD U+0302 */
#define VI_O_APART "o" DOT_BELOW CIRCUMFLEX
#define VI_O_UPSIDE "o" CIRCUMFLEX DOT_BELOW
/* Greek kala and gnous: with the accent of today's Greek, and with the second
 * copy Unicode has of it for ancient Greek (the oxia). */
#define EL_KAL "\xCE\xBA\xCE\xB1\xCE\xBB"
#define EL_A "\xCE\xAC"                                     /* U+03AC */
#define EL_A_OXIA "\xE1\xBD\xB1"                            /* U+1F71 */
#define EL_A_APART "\xCE\xB1" ACUTE
#define EL_GNO "\xCE\xB3\xCE\xBD\xCE\xBF"
#define EL_U "\xCF\x8D"                                     /* U+03CD */
#define EL_U_OXIA "\xE1\xBD\xBB"                            /* U+1F7B */
#define EL_S "\xCF\x82"
/* Bengali bari, "house": its r with a dot is one character or two, and NFC
 * says two. */
#define BN_BA "\xE0\xA6\xAC\xE0\xA6\xBE"
#define BN_R "\xE0\xA7\x9C"                                /* U+09DC */
#define BN_R_TWO "\xE0\xA6\xA1\xE0\xA6\xBC"                /* U+09A1 U+09BC */
#define BN_I "\xE0\xA6\xBF"
#define NE_NUKTA "\xE0\xA4\xBC"                            /* U+093C */
#define RING "\xCC\x8A"                                    /* U+030A */
#define ANGSTROM "\xE2\x84\xAB"                            /* U+212B, the unit's sign */
#define A_RING "\xC3\x85"                                  /* U+00C5, the letter */

/* ---------------------------------------------------------------------
 * The dictionaries this test writes
 * ------------------------------------------------------------------- */

/* "plain": UTF-8, a little English. Its WORDCHARS name the middle dot, so
 * a word may hold one (Catalan's "col.legi" with a raised dot). */
static const char k_plain_aff[] =
    "SET UTF-8\n"
    "TRY esianrtolcdugmphbyfvkwzESIANRTOLCDUGMPHBYFVKWZ'\n"
    "WORDCHARS 0123456789'" QUOTE_CLOSE MIDDLE_DOT "\n"
    "REP 2\n"
    "REP ie ei\n"
    "REP teh the\n"
    "MAP 1\n"
    "MAP e" E_ACUTE "\n"
    "PFX U Y 1\n"
    "PFX U 0 un .\n"
    "SFX S Y 1\n"
    "SFX S 0 s .\n"
    "SFX D Y 2\n"
    "SFX D 0 ed [^e]\n"
    "SFX D 0 d e\n"
    "SFX G Y 2\n"
    "SFX G 0 ing [^e]\n"
    "SFX G e ing e\n";

static const char k_plain_dic[] =
    "36\n"
    "hello\n" "world/S\n" "the\n" "quick\n" "brown\n" "fox\n" "jump/SDG\n" "over\n" "lazy\n"
    "dog/S\n" "well\n" "known/U\n" "don't\n" "etc.\n" "e.g.\n" "Wi-Fi\n"
    "caf" E_ACUTE "\n" "na" I_DIAERESIS "ve\n" "col" MIDDLE_DOT "legi\n"
    "log/SDG\n" "Paris\n" "NASA\n" "receive/DG\n" "I\n" "a\n" "is\n" "this\n" "test/SDG\n"
    "of\n" "spell/SDG\n" "checker/S\n" "and\n" "mail\n" "visit\n" "or\n" "it's\n";

/* "nobreak": the same words, and a dictionary's way of saying that two of
 * its words with a hyphen between them are NOT thereby a word. */
static const char k_nobreak_extra[] = "BREAK 0\n";

/* A second word list for spx_add_dictionary. */
static const char k_extra_dic[] = "2\nfoobar\nbazqux/S\n";

/* "latin1": German words in ISO 8859-1, one byte a letter. */
static const char k_latin1_aff[] =
    "SET ISO8859-1\n"
    "TRY esianrtolcdugmphbyfvkwz\xE4\xF6\xFC\xDF\n"
    "REP 1\n"
    "REP ss \xDF\n"
    "SFX N Y 1\n"
    "SFX N 0 n [^n]\n";
static const char k_latin1_dic[] =
    "6\n"
    "Stra\xDF" "e/N\n" "M\xE4" "dchen\n" "\xFC" "ber\n" "gr\xFC" "n\n" "und\n" "die\n";

/* "koi8r": Russian words in KOI8-R (privet, mir, slovo). */
static const char k_koi8r_aff[] =
    "SET KOI8-R\n"
    "TRY \xCF\xC5\xC1\xC9\xCE\xD4\xD3\xD2\xD7\xCC\xCB\xCD\xC4\xD0\xD5\n";
static const char k_koi8r_dic[] =
    "3\n"
    "\xD0\xD2\xC9\xD7\xC5\xD4\n" "\xCD\xC9\xD2\n" "\xD3\xCC\xCF\xD7\xCF\n";

/* "ways": words a dictionary lists with the hyphen or the apostrophe that
 * touches them, with an apostrophe AND an accent, with digits, with stops,
 * and Hebrew ones with the ' and " that stand for its own two marks. */
static const char k_ways_aff[] =
    "SET UTF-8\n"
    "TRY esianrtolcdugmphbyfvkwz'" HE_L "\n"
    "WORDCHARS \"'\n";
static const char k_ways_dic[] =
    "20\n"
    "schul-\n" "-ausgang\n" "garten\n" "kinder\n" "und\n" "der\n"
    "co'\n" "'nd'\n" "dell'acqua\n" "c'" E_GRAVE "\n"
    "utf-8\n" "7-zip\n" "co" SUB_TWO "\n" "ph.d.\n" "un\n" "ora\n"
    HE_PROF "'\n" HE_TSAH "\"" HE_L "\n" HE_G "'" HE_IRAFA "\n" HE_L HE_L "\n";

/* "curly": a dictionary that writes its apostrophes U+2019, in UTF-8 and in
 * an 8-bit encoding that has a byte for it. */
static const char k_curly_aff[] = "SET UTF-8\n" "TRY esianrtolcdu\n" "SFX S Y 1\n" "SFX S 0 s .\n";
static const char k_curly_dic[] = "2\n" "aujourd" QUOTE_CLOSE "hui/S\n" "et\n";
/* "breton": one that writes them U+02BC. */
static const char k_breton_dic[] = "2\n" "c" LETTER_APOS "hoar/S\n" "ha\n";
/* "mixed" and "both": two that write more than one kind, the one that is
 * asked with (U+2019 before U+02BC, and ' before either) first in one and
 * last in the other. */
static const char k_mixed_dic[] = "2\n" "c" QUOTE_CLOSE E_GRAVE "\n" "c" LETTER_APOS "hoar\n";
static const char k_both_dic[] = "2\n" "aujourd" QUOTE_CLOSE "hui\n" "c'" E_GRAVE "\n";
static const char k_cp1251_aff[] = "SET microsoft-cp1251\n" "TRY \xEE\xE1\xBA\xEA\xF2\n";
static const char k_cp1251_dic[] = "2\n" "\xEE\xE1\x92\xBA\xEA\xF2\n" "\x80\xF3\xF0\xE0\n";

/* "bare": no word of it has an apostrophe, though one stands in a comment,
 * is a flag, is in what an ending is put after, and is in a word's
 * description. "endings": no word has one and an ending does. */
static const char k_bare_aff[] = "SET UTF-8\n" "# here is it's comment\n" "TRY es'\n" "SFX ' Y 1\n" "SFX ' 0 s .\n"
                                 "SFX Q Y 1\n" "SFX Q 0 t [^']\n";
static const char k_bare_dic[] = "4\n" "ganz/'\n" "haus\tph:hau's\n" "und\n" "O\n";
static const char k_endings_aff[] = "SET UTF-8\n" "SFX P Y 1\n" "SFX P 0 's/P .\n";
static const char k_endings_dic[] = "2\n" "ganz/P\n" "haus\n";

/* "composed": letters and accents as nearly every dictionary writes them, and
 * a mark its .aff says to ignore. "apart" and "joined": all the other ways.
 * "few" and "split": one word of another way among those of the usual one. */
static const char k_composed_aff[] = "SET UTF-8\n" "TRY esianrtolcdu\n" "IGNORE " ACUTE "\n";
static const char k_composed_dic[] = "4\n" "h" VI_O "i\n" "cafe\n" EL_KAL EL_A "\n" A_RING "ngstr" "\xC3\xB6" "m\n";
static const char k_apart_aff[] = "SET UTF-8\n" "TRY esianrtolcdu\n" "SFX E Y 1\n" "SFX E 0 e" ACUTE " .\n";
static const char k_apart_dic[] = "3\n" "h" VI_O_APART "i\n" "cafe" ACUTE "\n" "pur/E\n";
static const char k_joined_dic[] = "2\n" BN_BA BN_R BN_I "\n" EL_GNO EL_U_OXIA EL_S "\n";
static const char k_split_dic[] = "3\n" BN_BA BN_R_TWO BN_I "\n" BN_BA BN_R_TWO "\n" BN_I BN_R BN_BA "\n";
static const char k_few_dic[] = "4\n" EL_GNO EL_U_OXIA EL_S "\n" EL_KAL EL_A "\n" EL_A EL_KAL "\n" EL_KAL EL_KAL EL_A "\n";

/* "dots": WORDCHARS that name the full stop, the hyphen and the apostrophes,
 * none of which is taken from there, and the middle dot, which is. */
static const char k_dots_aff[] = "SET UTF-8\n" "WORDCHARS .-'" QUOTE_CLOSE MIDDLE_DOT "\n";

/* An .aff that names no encoding: Hunspell's default is ISO 8859-1. */
static const char k_noset_aff[] = "TRY abc\n";
/* Encodings Hunspell knows and spellxt does not convert, and one nobody knows. */
static const char k_iscii_aff[] = "SET ISCII-DEVANAGARI\n";
static const char k_unknown_aff[] = "SET KLINGON-8\n";

static char s_dir[1024];
static char s_files[64][1400];
static int s_file_count = 0;

static FILE *open_utf8(const char *path, const char *mode)
{
#if defined(_WIN32)
    wchar_t wpath[1400], wmode[8];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, 1400)) return NULL;
    if (!MultiByteToWideChar(CP_UTF8, 0, mode, -1, wmode, 8)) return NULL;
    return _wfopen(wpath, wmode);
#else
    return fopen(path, mode);
#endif
}

static void remove_utf8(const char *path)
{
#if defined(_WIN32)
    wchar_t wpath[1400];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, 1400)) _wremove(wpath);
#else
    remove(path);
#endif
}

/* This process's number, for the names of the files the test writes: two
 * runs that share a temp folder must not write over, or remove, each
 * other's files (tests/fuzz_test.c has the day that happened). */
static unsigned long process_number(void)
{
#if defined(_WIN32)
    return (unsigned long)GetCurrentProcessId();
#else
    return (unsigned long)getpid();
#endif
}

/* Writes one of the test's files and remembers it, so main() can clear up.
 * The path it was written at, or NULL. */
static const char *write_file(const char *name, const char *bytes, size_t n)
{
    char *path = s_files[s_file_count];
    FILE *f;
    size_t w;
    if (s_file_count >= (int)(sizeof s_files / sizeof s_files[0])) return NULL;
    snprintf(path, sizeof s_files[0], "%s/spellxt-smoke-%lu-%s", s_dir, process_number(), name);
    f = open_utf8(path, "wb");
    if (!f) return NULL;
    w = n ? fwrite(bytes, 1, n, f) : 0;
    fclose(f);
    if (w != n) return NULL;
    s_file_count++;
    return path;
}

static const char *write_text(const char *name, const char *text)
{
    return write_file(name, text, strlen(text));
}

/* A whole file, for the real dictionary: malloc'ed, its size in *n. */
static unsigned char *read_file(const char *path, int *n)
{
    FILE *f = open_utf8(path, "rb");
    unsigned char *buf;
    long size;
    *n = 0;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = (unsigned char *)malloc((size_t)size + 1);
    if (!buf || fread(buf, 1, (size_t)size, f) != (size_t)size) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *n = (int)size;
    return buf;
}

static int error_has(const char *part)
{
    return strstr(spx_last_error(), part) != NULL;
}

/* A text result is exactly `want`, and its length is what the binding will
 * measure with spx_text_length before it copies. */
static int text_is(const char *got, const char *want)
{
    return got != NULL && strcmp(got, want) == 0 && spx_text_length(got) == (int)strlen(want);
}

/* Is `line` one of the lines of `text`? */
static int has_line(const char *text, const char *line)
{
    size_t n = strlen(line);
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

static int count_lines(const char *text)
{
    int n = 0;
    const char *p;
    if (!*text) return 0;
    n = 1;
    for (p = text; *p; p++)
        if (*p == '\n') n++;
    return n;
}

/* ---------------------------------------------------------------------
 * The engine's part
 * ------------------------------------------------------------------- */

#define MAX_BYTES 8192
#define MAX_UNITS 8192
#define MAX_MARKED 64

enum { M_UNITS = 0, M_POINTS = 1, M_CLUSTERS = 2, M_RANDOM = 3 };
static const char *const k_model_names[] = { "every code unit a char", "every code point a char",
                                             "clusters", "a random cut" };

static unsigned char s_text[MAX_BYTES];      /* the text checked: the pattern without its braces */
static int s_text_bytes;
static uint32_t s_point[MAX_UNITS];          /* the code point each code unit belongs to */
static unsigned char s_lead[MAX_UNITS];      /* 1 on the first unit of a code point */
static int s_unit_of_byte[MAX_BYTES + 1];
static int s_units;
static int s_char_of_unit[MAX_UNITS];        /* the 1-based char of the field each unit is in */
static int s_mark_b0[MAX_MARKED], s_mark_b1[MAX_MARKED];   /* the bytes of each {marked} word */
static int s_marked;

static uint32_t s_rng = 1;
static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

/* The pattern's text without its braces; each {word} is one this test
 * expects to be marked as misspelled. `n` bytes, so a pattern may hold a
 * NUL. */
static void take_pattern(const char *pattern, int n)
{
    int i;
    s_text_bytes = 0;
    s_marked = 0;
    for (i = 0; i < n; i++) {
        if (pattern[i] == '{') {
            s_mark_b0[s_marked] = s_text_bytes;
        } else if (pattern[i] == '}') {
            s_mark_b1[s_marked++] = s_text_bytes;
        } else {
            s_text[s_text_bytes++] = (unsigned char)pattern[i];
        }
    }
}

/* The text as an engine's string holds it: UTF-16 code units. The bytes
 * are this file's own, so they are trusted to be UTF-8 (a lone half of a
 * pair written as three bytes is one unit, as it is in an engine). */
static void to_units(void)
{
    const unsigned char *s = s_text;
    int i = 0, k;
    s_units = 0;
    while (i < s_text_bytes) {
        uint32_t cp;
        int len;
        unsigned char c = s[i];
        if (c < 0x80) {
            cp = c;
            len = 1;
        } else if (c < 0xE0) {
            cp = ((uint32_t)(c & 0x1F) << 6) | (s[i + 1] & 0x3F);
            len = 2;
        } else if (c < 0xF0) {
            cp = ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
            len = 3;
        } else {
            cp = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(s[i + 1] & 0x3F) << 12) |
                 ((uint32_t)(s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
            len = 4;
        }
        for (k = 0; k < len; k++) s_unit_of_byte[i + k] = s_units;
        s_point[s_units] = cp;
        s_lead[s_units++] = 1;
        if (cp >= 0x10000) {
            s_point[s_units] = cp;
            s_lead[s_units++] = 0;
        }
        i += len;
    }
    s_unit_of_byte[s_text_bytes] = s_units;
}

/* A code point that joins the char before it, for the cluster engine. */
static int extends(uint32_t cp)
{
    return (cp >= 0x0300 && cp <= 0x036F) || cp == 0x0E31 || (cp >= 0x0E34 && cp <= 0x0E3A) ||
           (cp >= 0x0E47 && cp <= 0x0E4E) || cp == 0x200C || cp == 0x200D ||
           (cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0x1F3FB && cp <= 0x1F3FF);
}

/* How many code units the char that starts at unit `at` of a line ending
 * at `end` takes, for one of the stand-in engines. */
static int char_units(int model, int at, int end)
{
    int n;
    switch (model) {
    case M_UNITS:
        return 1;
    case M_POINTS:
        return (at + 1 < end && !s_lead[at + 1]) ? 2 : 1;
    case M_CLUSTERS:
        n = (at + 1 < end && !s_lead[at + 1]) ? 2 : 1;
        while (at + n < end && (extends(s_point[at + n]) || s_point[at + n - 1] == 0x200D))
            n += (at + n + 1 < end && !s_lead[at + n + 1]) ? 2 : 1;
        return n;
    default:
        n = 1 + (int)(rnd() % 4);
        return n > end - at ? end - at : n;
    }
}

/* Is [a, b) the line of one of the shim's jobs? Its index, or -1. */
static int job_of_line(int a, int b)
{
    int j, jobs = spx_check_jobs();
    for (j = 0; j < jobs; j++)
        if (spx_check_job_start(j) == a && spx_check_job_end(j) == b) return j;
    return -1;
}

/* Cuts the whole text into chars as one engine would, a line at a time
 * (a line break is one char, and no char crosses one), and answers the
 * shim's jobs from that cut. A line the shim asked nothing about is one it
 * holds to be a unit a char: the random engine, which could cut it any
 * way, is given no say there; the others cut it by their rule, and if the
 * shim was wrong to hold so, the ranges will not agree. */
static void play_engine(int model, const char *what)
{
    int a = 0, chars = 0;
    for (;;) {
        int b = a, at, job, use, line_chars = 0, ok = 1;
        while (b < s_units && s_point[b] != '\n') b++;
        job = job_of_line(a, b);
        use = (model == M_RANDOM && job < 0) ? M_UNITS : model;
        at = a;
        while (at < b) {
            int n = char_units(use, at, b), k;
            chars++;
            line_chars++;
            for (k = 0; k < n; k++) s_char_of_unit[at + k] = chars;
            if (job >= 0 && spx_check_job_kind(job) == 2 && spx_check_job_step(job, n) != 1) ok = 0;
            at += n;
        }
        if (job >= 0 && spx_check_job_kind(job) == 1 && spx_check_job_count(job, line_chars) != 1) ok = 0;
        CHECK(ok, "%s (%s): the job of the line at unit %d was not taken", what, k_model_names[model], a);
        if (b >= s_units) break;
        s_char_of_unit[b] = ++chars;   /* the line break */
        a = b + 1;
    }
}

/* Checks a text and holds the shim to this file's own answer. In the
 * pattern each word in {braces} is one that must be marked; no other may
 * be. `kinds` names the jobs the shim must leave, in order: C a line to
 * count, W a line to walk; NULL where that is not the point of the case. */
static void expect_text_n(int h, const char *pattern, int n, const char *kinds, const char *what)
{
    static char want_ranges[MAX_MARKED * 24], want_words[MAX_BYTES];
    int model, seed, i, k;
    take_pattern(pattern, n);
    to_units();
    for (model = M_UNITS; model <= M_RANDOM; model++) {
        for (seed = 1; seed <= (model == M_RANDOM ? 5 : 1); seed++) {
            int count, jobs, at = 0;
            s_rng = (uint32_t)(seed * 2654435761u) | 1u;
            count = spx_check_text(h, (const char *)s_text, s_text_bytes, s_units);
            CHECK(count == s_marked, "%s: %d words marked, %d expected", what, count, s_marked);
            if (count < 0) return;
            jobs = spx_check_jobs();
            if (kinds) {
                int same = jobs == (int)strlen(kinds);
                for (k = 0; same && k < jobs; k++)
                    same = spx_check_job_kind(k) == (kinds[k] == 'C' ? 1 : 2);
                CHECK(same, "%s: the jobs left are not \"%s\" (%d left)", what, kinds, jobs);
            }
            for (k = 0; k < jobs; k++) {
                int a = spx_check_job_start(k), b = spx_check_job_end(k), u, whole;
                whole = a >= 0 && b > a && b <= s_units && (a == 0 || s_point[a - 1] == '\n') &&
                        (b == s_units || s_point[b] == '\n');
                for (u = a; whole && u < b; u++)
                    if (s_point[u] == '\n') whole = 0;
                CHECK(whole, "%s: job %d is units %d to %d, which is not one line", what, k, a, b);
                if (!whole) return;
            }
            if (jobs > 0)
                CHECK(text_is(spx_check_ranges(), "") && error_has("not finished"),
                      "%s: the ranges were given before the engine answered", what);
            play_engine(model, what);

            /* this file's own answer, from the same cut */
            want_ranges[0] = 0;
            want_words[0] = 0;
            for (i = 0; i < s_marked; i++) {
                int u0 = s_unit_of_byte[s_mark_b0[i]], u1 = s_unit_of_byte[s_mark_b1[i]];
                char word[MAX_BYTES];
                int len = s_mark_b1[i] - s_mark_b0[i];
                at += snprintf(want_ranges + at, sizeof want_ranges - (size_t)at, "%s%d,%d", i ? "\n" : "",
                               s_char_of_unit[u0], s_char_of_unit[u1 - 1]);
                memcpy(word, s_text + s_mark_b0[i], (size_t)len);
                word[len] = 0;
                if (!has_line(want_words, word)) {
                    if (want_words[0]) strcat(want_words, "\n");
                    strcat(want_words, word);
                }
            }
            CHECK(text_is(spx_check_ranges(), want_ranges), "%s (%s, seed %d): ranges \"%s\", expected \"%s\"",
                  what, k_model_names[model], seed, spx_check_ranges(), want_ranges);
            CHECK(text_is(spx_check_words(), want_words), "%s: words \"%s\", expected \"%s\"", what,
                  spx_check_words(), want_words);
        }
    }
}

static void expect_text(int h, const char *pattern, const char *kinds, const char *what)
{
    expect_text_n(h, pattern, (int)strlen(pattern), kinds, what);
}

/* ---------------------------------------------------------------------
 * The tests
 * ------------------------------------------------------------------- */

static const char *s_plain_aff, *s_plain_dic, *s_nobreak_aff, *s_extra_dic;
static const char *s_latin1_aff, *s_latin1_dic, *s_koi8r_aff, *s_koi8r_dic;
static const char *s_ways_aff, *s_ways_dic, *s_curly_aff, *s_curly_dic, *s_breton_dic, *s_mixed_dic, *s_both_dic;
static const char *s_cp1251_aff, *s_cp1251_dic;
static const char *s_bare_aff, *s_bare_dic, *s_endings_aff, *s_endings_dic;
static const char *s_composed_aff, *s_composed_dic, *s_apart_aff, *s_apart_dic, *s_joined_dic, *s_few_dic, *s_split_dic;

static void test_library(void)
{
    /* The pinned Hunspell's own version, by name, and written ONCE:
     * tools/check-pins.py holds this text to the pin, so a bump that
     * forgets this place fails there before anything is compiled. */
    static const char k_version_starts[] = "spellxt ABI 1; Hunspell 1.7.6; Unicode ";
    const char *v;
    CHECK(spx_abi_version() == 1, "ABI is %d", spx_abi_version());
    v = spx_library_version();
    CHECK(strncmp(v, k_version_starts, strlen(k_version_starts)) == 0 && strlen(v) > strlen(k_version_starts),
          "version text '%s'", v);
    CHECK(spx_text_length(v) == (int)strlen(v), "the version's length");
    CHECK(spx_text_length(NULL) == 0, "the length of no text is 0");
    CHECK(spx_text_length("abc") == 3, "the length of a text that is not the shim's is still its length");
    CHECK(spx_open_count() == 0, "nothing open at the start");
    CHECK(text_is(spx_check_ranges(), "") && error_has("no text has been checked"), "ranges before any check");
    CHECK(text_is(spx_check_words(), "") && error_has("no text has been checked"), "words before any check");
    CHECK(spx_check_jobs() == 0 && spx_check_job_kind(0) == 0, "no jobs before any check");
}

static void test_open_refusals(void)
{
    static char long_path[5000];
    static char edge[4096 + 64];
    const char *empty, *binary, *nocount, *blanks, *nine, *oldmac, *bom, *broken, *noset, *iscii, *unknown;
    int h;

    CHECK(spx_open(NULL, NULL) == 0 && error_has("no .aff file"), "no paths at all");
    CHECK(spx_open("", s_plain_dic) == 0 && error_has("no .aff file"), "an empty .aff path");
    CHECK(spx_open(s_plain_aff, NULL) == 0 && error_has("no .dic file"), "no .dic path");
    CHECK(spx_open("no-such-folder/x.aff", s_plain_dic) == 0 && error_has("could not open the .aff"), "an .aff that is not there");
    CHECK(spx_open(s_plain_aff, "no-such-folder/x.dic") == 0 && error_has("could not open the .dic"), "a .dic that is not there");
    CHECK(spx_open(s_dir, s_plain_dic) == 0 && spx_last_error()[0], "a folder is not an .aff file");

    memset(long_path, 'a', sizeof long_path - 1);
    CHECK(spx_open(long_path, s_plain_dic) == 0 && error_has("too long"), "a path longer than any path");
    CHECK(spx_open("bad-\xFF\xFE.aff", s_plain_dic) == 0 && error_has("not text"), "a path that is not UTF-8");

    empty = write_text("empty.dic", "");
    CHECK(empty && spx_open(s_plain_aff, empty) == 0 && error_has("is empty or could not be read"), "an empty .dic");
    binary = write_file("binary.dic", "5\nab\0cd\n", 8);
    CHECK(binary && spx_open(s_plain_aff, binary) == 0 && error_has("not a text file"), "a .dic with a NUL in it");
    nocount = write_text("nocount.dic", "hello\nworld\n");
    CHECK(nocount && spx_open(s_plain_aff, nocount) == 0 && error_has("number of words"), "a .dic with no count");
    blanks = write_text("blanks.dic", " \t ");
    CHECK(blanks && spx_open(s_plain_aff, blanks) == 0 && error_has("number of words"), "a .dic of nothing but blanks");
    /* the two files the wrong way round: an .aff does not begin with a count */
    CHECK(spx_open(s_plain_dic, s_plain_aff) == 0 && error_has("number of words"), "the two files swapped");
    /* lines that end with a CR alone, as `url "file:"` writes them on a Mac: Hunspell would read
     * such a file as ONE line, know no words, and not say so */
    oldmac = write_text("oldmac.dic", "2\rhello\rworld\r");
    CHECK(oldmac && spx_open(s_plain_aff, oldmac) == 0 && error_has("the .dic file end with a CR alone"), "a .dic whose lines end with a CR alone");
    oldmac = write_text("oldmac3.dic", "1\ra");
    CHECK(oldmac && spx_open(s_plain_aff, oldmac) == 0 && error_has("a CR alone"), "one letter after the CR is enough to tell");
    oldmac = write_text("oldmac.aff", "SET UTF-8\rTRY abc\r");
    CHECK(oldmac && spx_open(oldmac, s_plain_dic) == 0 && error_has("the .aff file end with a CR alone"), "an .aff whose lines do");
    CHECK(spx_open_count() == 0, "a refused open leaves nothing open");
    /* and not a CR LF that the first 4096 bytes, the ones looked at, end in the middle of */
    memset(edge, '#', 4095);
    memcpy(edge + 4095, "\r\nSET UTF-8\r\n", 14);
    oldmac = write_text("edge.aff", edge);
    h = oldmac ? spx_open(oldmac, s_plain_dic) : 0;
    CHECK(h != 0 && text_is(spx_encoding(h), "UTF-8") && spx_check(h, "hello") == 1, "a first line as long as what is looked at, that ends CR LF (%s)", spx_last_error());
    spx_close(h);

    nine = write_text("nine.dic", "9\nhello\none\ntwo\nthree\nfour\nfive\nsix\nseven\neight\n");
    h = nine ? spx_open(s_plain_aff, nine) : 0;
    CHECK(h != 0 && spx_check(h, "eight") == 1, "a .dic of nine words");
    spx_close(h);

    blanks = write_text("blanks2.dic", " \t 2\nhello\nworld\n");
    h = blanks ? spx_open(s_plain_aff, blanks) : 0;
    CHECK(h != 0 && spx_check(h, "hello") == 1 && spx_check(h, "world") == 1, "a .dic with blanks before its count, which Hunspell reads past");
    spx_close(h);

    bom = write_text("bom.dic", "\xEF\xBB\xBF" "1\nhello\n");
    h = bom ? spx_open(s_plain_aff, bom) : 0;
    CHECK(h != 0 && spx_check(h, "hello") == 1, "a .dic that begins with a byte order mark");
    spx_close(h);

    /* a byte that is not UTF-8 in what the dictionary says of a word: the answer is text all the same */
    broken = write_text("broken.dic", "2\nhello\tst:caf\xE9\nworld\tst:\xE9t\xE9\n");
    h = broken ? spx_open(s_plain_aff, broken) : 0;
    CHECK(h != 0 && text_is(spx_stem(h, "hello"), "caf" REPLACEMENT) && text_is(spx_stem(h, "world"), REPLACEMENT "t" REPLACEMENT),
          "a dictionary with a byte that is not UTF-8: \"%s\", \"%s\"", spx_stem(h, "hello"), spx_stem(h, "world"));
    spx_close(h);

    noset = write_text("noset.aff", k_noset_aff);
    h = noset ? spx_open(noset, s_latin1_dic) : 0;
    CHECK(h != 0 && text_is(spx_encoding(h), "ISO8859-1"), "an .aff that names no encoding is ISO 8859-1, as Hunspell holds");
    CHECK(spx_check(h, "Stra" SHARP_S "e") == 1, "and its words are read so");
    spx_close(h);

    iscii = write_text("iscii.aff", k_iscii_aff);
    CHECK(iscii && spx_open(iscii, s_plain_dic) == 0 && error_has("ISCII-DEVANAGARI") && error_has("UTF-8"),
          "an encoding spellxt does not convert is refused by name");
    unknown = write_text("unknown.aff", k_unknown_aff);
    CHECK(unknown && spx_open(unknown, s_plain_dic) == 0 && error_has("KLINGON-8"),
          "an encoding nobody knows is refused, not read as Latin-1");
    CHECK(spx_open_count() == 0, "nothing is left open");
}

static void test_handles(void)
{
    int h, h2, i, made, stale[8];
    static int many[80];

    h = spx_open(s_plain_aff, s_plain_dic);
    CHECK(h > 0 && spx_is_open(h) == 1 && spx_open_count() == 1, "a speller opens");
    h2 = spx_open(s_plain_aff, s_plain_dic);
    CHECK(h2 > 0 && h2 != h && spx_open_count() == 2, "a second speller is its own handle");
    CHECK(spx_close(h) == 1 && spx_is_open(h) == 0 && spx_is_open(h2) == 1 && spx_open_count() == 1, "closing one leaves the other");
    CHECK(spx_close(h) == 0 && error_has("not an open speller"), "closing it twice is refused");

    /* every call on a handle that is not open: a value and a reason, no crash */
    stale[0] = h;
    stale[1] = 0;
    stale[2] = -1;
    stale[3] = 0x7FFFFFFF;
    stale[4] = h2 + 0x10000;   /* the open slot, another generation */
    stale[5] = h2 & 0x0FFFFFFF;   /* the open slot, no kind */
    stale[6] = 0x20000000 | (h2 & 0x0FFFFFFF);   /* another kind */
    stale[7] = h2 + 1;         /* the slot after it */
    for (i = 0; i < 8; i++) {
        int s = stale[i];
        CHECK(spx_is_open(s) == 0, "handle %d is not open", s);
        CHECK(spx_close(s) == 0, "handle %d: close", s);
        CHECK(spx_add_dictionary(s, s_extra_dic) == 0 && error_has("not an open speller"), "handle %d: add_dictionary", s);
        CHECK(text_is(spx_encoding(s), "") && error_has("not an open speller"), "handle %d: encoding", s);
        CHECK(spx_check(s, "hello") == -1 && error_has("not an open speller"), "handle %d: check", s);
        CHECK(text_is(spx_suggest(s, "helo"), ""), "handle %d: suggest", s);
        CHECK(text_is(spx_stem(s, "dogs"), ""), "handle %d: stem", s);
        CHECK(text_is(spx_analyze(s, "dogs"), ""), "handle %d: analyze", s);
        CHECK(spx_add_word(s, "x") == 0 && spx_add_word_like(s, "x", "dog") == 0 && spx_remove_word(s, "x") == 0, "handle %d: the word calls", s);
        CHECK(spx_add_words(s, "x\ny") == -1, "handle %d: add_words", s);
        CHECK(spx_set_option(s, "ignoreNumbers", 1) == 0 && spx_option(s, "ignoreNumbers") == -1, "handle %d: options", s);
        CHECK(spx_check_text(s, "helo", 4, 4) == -1 && error_has("not an open speller"), "handle %d: check_text", s);
        CHECK(spx_check_jobs() == 0 && text_is(spx_check_ranges(), ""), "handle %d: a refused check leaves no old answer", s);
    }
    for (i = 0, made = 0; i < 100; i++)
        made += spx_is_open(0x10010001 + i);   /* the first generation of a hundred slots, most of which do not exist */
    CHECK(made <= 1, "a handle made up is not open (%d were)", made);
    CHECK(spx_is_open(h2) == 1 && spx_check(h2, "hello") == 1, "and the open one is untouched");
    CHECK(spx_check_text(h2, "helo", 4, 4) == 1 && !spx_last_error()[0] && spx_check_text(h2, "hello", 5, -1) == 0 && !spx_last_error()[0],
          "a check that went well leaves no error");
    CHECK(spx_check_text(h2, "helo", 4, 0) == -1 && error_has("0 code units") && spx_check_text(h2, "", 0, 0) == 0,
          "a text of no code units for the engine is an empty one");

    /* a slot is used again under a new generation: the old handle stays dead */
    for (i = 0; i < 300; i++) {
        int again = spx_open(s_plain_aff, s_plain_dic);
        if (!again || again == h || spx_is_open(h) || spx_close(again) != 1 || spx_is_open(again)) break;
    }
    CHECK(i == 300, "300 opens and closes never brought a dead handle back (stopped at %d)", i);

    /* the limit on open spellers */
    made = 0;
    for (i = 0; i < 80; i++) {
        many[i] = spx_open(s_plain_aff, s_plain_dic);
        if (many[i]) made++;
        else break;
    }
    CHECK(made == 63 && spx_open_count() == 64 && error_has("too many open spellers"), "the 65th speller is refused (%d more opened)", made);
    CHECK(spx_close_all() == 64 && spx_open_count() == 0 && spx_is_open(h2) == 0, "close_all closes them all");
    CHECK(spx_close_all() == 0, "and has nothing to do the second time");

    /* a slot has 4,095 generations. When they are used up it is left alone, so no old handle can
     * come back, and another takes its place: with 63 kept open, the 64th goes on being there, in
     * a slot that is used until then (the low half of a handle is its slot's number) */
    for (i = 0; i < 63; i++)
        many[i] = spx_open(s_bare_aff, s_bare_dic);
    CHECK(spx_open_count() == 63, "63 spellers are open");
    h = 0;
    for (i = 0; i < 4200; i++) {
        int again = spx_open(s_bare_aff, s_bare_dic);
        if (!again || again == h || (again & 0xFFFF) > 66 || spx_close(again) != 1) break;
        if (!h) h = again;
    }
    CHECK(i == 4200 && spx_is_open(h) == 0, "a 64th opened and closed 4200 times (stopped at %d: %s)", i, spx_last_error());
    CHECK(spx_open(s_bare_aff, s_bare_dic) != 0 && spx_open(s_bare_aff, s_bare_dic) == 0 && error_has("too many open spellers"),
          "and the limit is 64 still");
    CHECK(spx_close_all() == 64, "all closed");
}

static void test_words(void)
{
    int h = spx_open(s_plain_aff, s_plain_dic);
    static char long_word[400];
    const char *t;
    CHECK(h > 0, "the plain dictionary opens");
    if (!h) return;
    CHECK(text_is(spx_encoding(h), "UTF-8"), "its encoding is UTF-8");

    CHECK(spx_check(h, "hello") == 1 && spx_check(h, "Hello") == 1 && spx_check(h, "HELLO") == 1, "a word in its three cases");
    CHECK(spx_check(h, "hEllo") == 0, "a word in mixed case is wrong");
    CHECK(spx_check(h, "Paris") == 1 && spx_check(h, "PARIS") == 1 && spx_check(h, "paris") == 0, "a name must keep its capital");
    CHECK(spx_check(h, "worlds") == 1 && spx_check(h, "jumped") == 1 && spx_check(h, "jumping") == 1 &&
          spx_check(h, "unknown") == 1 && spx_check(h, "receiving") == 1, "the endings the rules give");
    CHECK(spx_check(h, "helo") == 0 && spx_check(h, "recieve") == 0 && spx_check(h, "worldz") == 0, "wrong words are wrong");
    CHECK(spx_check(h, "don't") == 1, "an apostrophe as typed");
    CHECK(spx_check(h, "don" QUOTE_CLOSE "t") == 1, "the typographic apostrophe against a dictionary's plain one");
    CHECK(spx_check(h, "etc.") == 1 && spx_check(h, "etc") == 0, "an abbreviation is right only with its stop");
    CHECK(spx_check(h, "e.g.") == 1 && spx_check(h, "Wi-Fi") == 1, "words the dictionary lists with a dot and a hyphen");
    CHECK(spx_check(h, "well-known") == 1 && spx_check(h, "well-knwon") == 0, "two words joined by a hyphen");
    CHECK(spx_check(h, "well" NB_HYPHEN "known") == 1 && spx_check(h, "well" HYPHEN "known") == 1, "the typographic hyphens are the hyphen");
    CHECK(spx_check(h, "caf" E_ACUTE) == 1 && spx_check(h, "cafe") == 0, "an accented word");
    CHECK(spx_check(h, "cafe" ACUTE) == 1 && spx_check(h, "nai" DIAERESIS "ve") == 1, "an accent typed as its own character is composed");
    CHECK(spx_check(h, "cafe" DIAERESIS) == 0, "and a wrong accent is still wrong");
    CHECK(spx_check(h, "hel" SOFT_HYPHEN "lo") == 1, "a soft hyphen is not part of a word");
    CHECK(spx_check(h, "hel" ZWNJ "lo") == 1 && spx_check(h, "hel" ZWJ "lo") == 1, "nor is a zero-width joiner the dictionary does not write");
    CHECK(spx_check(h, "col" MIDDLE_DOT "legi") == 1, "a word with the dictionary's own middle dot");

    /* refusals: -1, not "wrong" */
    CHECK(spx_check(h, NULL) == -1 && error_has("no word"), "no word");
    CHECK(spx_check(h, "") == -1 && error_has("no word"), "an empty word");
    memset(long_word, 'a', 257);
    long_word[257] = 0;
    CHECK(spx_check(h, long_word) == -1 && error_has("too long"), "a word of 257 bytes");
    long_word[256] = 0;
    CHECK(spx_check(h, long_word) == 0 && !spx_last_error()[0], "a word of 256 bytes is asked, and is wrong");
    CHECK(spx_check(h, "hel\xFFlo") == -1 && error_has("UTF-8"), "a word that is not UTF-8");
    CHECK(spx_check(h, "hello\xC3") == -1 && spx_check(h, "\xC0\x80") == -1 && spx_check(h, "\xE0\x80\xAF") == -1 &&
          spx_check(h, "\xF0\x80\x80\xAF") == -1 && spx_check(h, LONE_HALF) == -1 && spx_check(h, "\xF4\x90\x80\x80") == -1 &&
          spx_check(h, "\x80") == -1 && spx_check(h, "a\xBF") == -1,
          "cut, overlong in two, three and four bytes, half a pair, past the last code point, a stray tail");
    CHECK(spx_check(h, LAST_HALF) == -1 && spx_check(h, "\xE0\xA0\x80") == 0 && spx_check(h, "\xEE\x80\x80") == 0 && spx_check(h, "\xED\x9F\xBF") == 0,
          "the last half of a pair is refused; the first character of three bytes, and those on either side of the halves, are characters");
    {
        /* every place a sequence can end early, or have a byte that is no part of it */
        static const char *const broken[] = {
            "a\xC3" "a", "a\xE2\x80", "a\xE2" "a\x99", "a\xE2\x80" "a", "a\xF0\x9F\x98", "a\xF0" "a\x98\x80", "a\xF0\x9F" "a\x80",
            "a\xF0\x9F\x98" "a", "a\xF5\x80\x80\x80", "a\xC1\xBF", "a\xE0\x9F\xBF", "a\xF0\x8F\xBF\xBF", "a\xC3\xC3\xA9",
        };
        size_t k;
        for (k = 0; k < sizeof broken / sizeof broken[0]; k++) {
            CHECK(spx_check(h, broken[k]) == -1 && error_has("UTF-8"), "broken sequence %d as a word", (int)k);
            CHECK(spx_check_text(h, broken[k], (int)strlen(broken[k]), -1) == -1 && error_has("UTF-8"), "broken sequence %d in a text", (int)k);
        }
    }
    CHECK(text_is(spx_suggest(h, "hel\xFFlo"), "") && error_has("UTF-8"), "suggest refuses the same");
    CHECK(text_is(spx_suggest(h, NULL), "") && text_is(spx_stem(h, ""), "") && text_is(spx_analyze(h, NULL), ""), "no word, no answer");

    /* suggestions, stems, analysis */
    t = spx_suggest(h, "recieve");
    CHECK(has_line(t, "receive") && spx_text_length(t) == (int)strlen(t), "suggestions for recieve: \"%s\"", t);
    t = spx_suggest(h, "teh");
    CHECK(strncmp(t, "the", 3) == 0 && (t[3] == 0 || t[3] == '\n'), "the dictionary's own replacement comes first: \"%s\"", t);
    t = spx_suggest(h, "helo");
    CHECK(has_line(t, "hello"), "suggestions for helo: \"%s\"", t);
    t = spx_suggest(h, "cafe");
    CHECK(has_line(t, "caf" E_ACUTE), "a suggestion with an accent comes back as UTF-8: \"%s\"", t);
    t = spx_suggest(h, "zzzzqqqqxxxxjjjj");
    CHECK(t[0] == 0 && !spx_last_error()[0], "no suggestion is an empty answer and no error");
    CHECK(text_is(spx_stem(h, "jumped"), "jump") && text_is(spx_stem(h, "dogs"), "dog"), "stems");
    CHECK(text_is(spx_stem(h, "unknown"), "known"), "a stem under a prefix");
    CHECK(text_is(spx_stem(h, "qwxz"), "") && !spx_last_error()[0], "a word with no stem");
    t = spx_analyze(h, "dogs");
    CHECK(strstr(t, "st:dog") != NULL && strstr(t, "fl:S") != NULL, "analysis of dogs: \"%s\"", t);

    /* a person's own words */
    CHECK(spx_check(h, "blog") == 0, "blog is not a word yet");
    CHECK(spx_add_word(h, "blog") == 1 && spx_check(h, "blog") == 1 && spx_check(h, "blogs") == 0, "a word added (the wrong answer was not remembered)");
    CHECK(spx_add_word_like(h, "zump", "jump") == 1 && spx_check(h, "zump") == 1 && spx_check(h, "zumps") == 1 &&
          spx_check(h, "zumped") == 1 && spx_check(h, "zumping") == 1, "a word added with another's endings");
    CHECK(spx_add_word_like(h, "zork", "nosuchmodel") == 0 && error_has("model"), "a model that is not a word");
    CHECK(spx_remove_word(h, "hello") == 1 && !spx_last_error()[0] && spx_check(h, "hello") == 0, "a word made wrong");
    CHECK(spx_add_word(h, "hello") == 1 && spx_check(h, "hello") == 1, "and made right again");
    CHECK(spx_add_word(h, "") == 0 && spx_add_word(h, NULL) == 0 && spx_add_word(h, "a\xFF") == 0 &&
          spx_remove_word(h, "") == 0 && spx_add_word_like(h, "x", "") == 0, "the word calls refuse what check refuses");
    CHECK(spx_add_word(h, "caf" E_ACUTE "s") == 1 && spx_check(h, "cafe" ACUTE "s") == 1, "an accented word added, found typed in two characters");
    CHECK(spx_add_word(h, "re" ACUTE "sume" ACUTE) == 1 && spx_check(h, "r" E_ACUTE "sum" E_ACUTE) == 1 &&
          spx_check(h, "re" ACUTE "sume" ACUTE) == 1, "a word added in two characters an accent is kept composed, and found typed either way");
    CHECK(spx_add_word_like(h, "pre" ACUTE, "jump") == 1 && spx_check(h, "pr" E_ACUTE "s") == 1, "so is a word added with a model");
    CHECK(spx_remove_word(h, "re" ACUTE "sume" ACUTE) == 1 && spx_check(h, "r" E_ACUTE "sum" E_ACUTE) == 0, "and one made wrong");

    CHECK(spx_add_words(h, "alpha\nbeta/jump\n*world\n\n  gamma  \r\nbad/nosuchmodel\n") == 4 && error_has("bad/nosuchmodel"),
          "a list of words: four taken, the fifth named");
    CHECK(spx_check(h, "alpha") == 1 && spx_check(h, "betas") == 1 && spx_check(h, "world") == 0 && spx_check(h, "gamma") == 1,
          "the list's words, its model and its forbidden word");
    CHECK(spx_add_words(h, NULL) == 0 && spx_add_words(h, "") == 0 && !spx_last_error()[0], "an empty list is nothing to do");
    memset(long_word, 'x', 257);
    strcpy(long_word + 257, "\ndelta\n");
    CHECK(spx_add_words(h, long_word) == 1 && error_has("not taken: xxxxxxxx") && strlen(spx_last_error()) == strlen("a line of the list was not taken: ") + 80 &&
          spx_check(h, "delta") == 1, "a word of 257 bytes in a list is not taken, and 80 of them are shown");
    CHECK(spx_add_words(h, "*\n/jump\nzork/\n") == 0 && error_has("not taken: *"), "nor is a line with no word in it, or no model");
    CHECK(spx_add_words(h, "nai" DIAERESIS "f\n") == 1 && spx_check(h, "na" I_DIAERESIS "f") == 1, "a list's words are kept composed too");
    CHECK(spx_add_words(h, "ok\n\xFF\n") == -1 && error_has("UTF-8"), "a list that is not UTF-8 is refused whole");
    /* a list as Notepad saves it: a byte order mark, and lines that end CR LF */
    CHECK(spx_check(h, "bomword") == 0 && spx_check(h, "crlfword") == 0, "two words not yet known");
    CHECK(spx_add_words(h, "\xEF\xBB\xBF" "bomword\r\ncrlfword\r\n") == 2 && !spx_last_error()[0] &&
          spx_check(h, "bomword") == 1 && spx_check(h, "crlfword") == 1,
          "a byte order mark is not part of a list's first word (%s)", spx_last_error());
    CHECK(spx_add_words(h, "\xEF\xBB\xBF") == 0 && !spx_last_error()[0], "a list that is only a byte order mark is empty");
    CHECK(spx_add_words(h, "oldmacone\roldmactwo\r\roldmacthree") == 3 && !spx_last_error()[0] &&
          spx_check(h, "oldmacone") == 1 && spx_check(h, "oldmactwo") == 1 && spx_check(h, "oldmacthree") == 1,
          "a list whose lines end with a CR alone (%s)", spx_last_error());

    CHECK(spx_check(h, "foobar") == 0, "foobar is not a word yet");
    CHECK(spx_add_dictionary(h, s_extra_dic) == 1 && spx_check(h, "foobar") == 1 && spx_check(h, "bazquxs") == 1,
          "a second word list, read with the first's rules");
    CHECK(spx_add_dictionary(h, "no-such.dic") == 0 && error_has("could not open"), "a word list that is not there");
    CHECK(spx_add_dictionary(h, s_plain_aff) == 0 && error_has("number of words"), "a word list with no count");
    CHECK(spx_add_dictionary(h, write_text("oldmac2.dic", "1\rquxbar\r")) == 0 && error_has("CR alone") && spx_check(h, "quxbar") == 0,
          "a word list whose lines end with a CR alone");
    CHECK(spx_add_dictionary(h, NULL) == 0, "no word list");

    CHECK(spx_close(h) == 1, "closed");
}

/* One code point as UTF-8 (a half of a pair in three bytes, as an engine
 * sends one that stands alone). Its length. */
static int put_point(char *out, uint32_t cp)
{
    if (cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

/* Where an address begins and ends, a character at a time: the brackets
 * and quotes that may open one, the characters that may stand beside its
 * at sign, and every kind of space there is, which ends it. */
static void addresses(int h)
{
    static const char *const opened[] = { "(www.wrold.org)", "<www.wrold.org>", "[www.wrold.org]", "\"www.wrold.org\"", "'www.wrold.org'",
                                          "<\"[('bob@wrold.org" };
    static const uint32_t spaces[] = { 0x09, 0x0B, 0x0C, 0x0D, 0x20, 0x85, 0xA0, 0x1680, 0x2000, 0x2005, 0x200A, 0x2028, 0x2029, 0x202F, 0x205F, 0x3000 };
    size_t k;
    int c;
    char text[64];
    for (k = 0; k < sizeof opened / sizeof opened[0]; k++)
        CHECK(spx_check_text(h, opened[k], (int)strlen(opened[k]), -1) == 0, "an address in %s", opened[k]);
    for (c = '!'; c <= '~'; c++) {
        int alnum = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        snprintf(text, sizeof text, "wrold%c@wrold.org", c);
        CHECK(spx_check_text(h, text, (int)strlen(text), -1) == (alnum ? 0 : 3), "%s: %d words marked", text, spx_check_text(h, text, (int)strlen(text), -1));
        snprintf(text, sizeof text, "wrold@%cwrold.org", c);
        CHECK(spx_check_text(h, text, (int)strlen(text), -1) == (alnum ? 0 : 3), "%s: %d words marked", text, spx_check_text(h, text, (int)strlen(text), -1));
    }
    expect_text(h, "wrold\xC3\x80@wrold.org \xC3\x80" "bob@\xC3\x80wrold.org", "", "a letter past ASCII beside the at sign");
    for (k = 0; k < sizeof spaces / sizeof spaces[0]; k++) {
        int n = (int)strlen(strcpy(text, "{wrold}"));
        n += put_point(text + n, spaces[k]);
        n += (int)strlen(strcpy(text + n, "www.wrold.org"));
        n += put_point(text + n, spaces[k]);
        n += (int)strlen(strcpy(text + n, "{wrold}"));
        expect_text_n(h, text, n, NULL, "a space of any kind ends an address, and the word after it is asked");
    }
}

static void test_options(void)
{
    int h = spx_open(s_plain_aff, s_plain_dic);
    if (!h) return;
    CHECK(spx_option(h, "ignoreNumbers") == 1 && spx_option(h, "ignoreUppercase") == 0 && spx_option(h, "ignoreAddresses") == 1,
          "the options as a speller starts");
    CHECK(spx_option(h, "IGNORENUMBERS") == 1 && spx_option(h, "ignore numbers") == 1 && spx_option(h, "ignore_uppercase") == 0,
          "an option's name in any case and spacing");
    CHECK(spx_option(h, "ignoreEverything") == -1 && error_has("an option is"), "a name that is no option");
    CHECK(spx_option(h, NULL) == -1 && spx_set_option(h, NULL, 1) == 0 && spx_set_option(h, "", 1) == 0, "no name");

    expect_text(h, "the 3rd dog and mp3 of 42 dogs", "", "numbers are passed over");
    CHECK(spx_set_option(h, "ignoreNumbers", 0) == 1 && spx_option(h, "ignoreNumbers") == 0, "ignoreNumbers off");
    expect_text(h, "the {3rd} dog and {mp3} of 42 dogs", "", "words with digits are asked; a number alone never is");
    expect_text(h, "the \xD9\xA3\xD9\xA4 dogs and \xE0\xA5\xA7\xE0\xA5\xA8 dogs", NULL, "nor is one in another script's digits");
    CHECK(spx_set_option(h, "ignoreNumbers", 7) == 1 && spx_option(h, "ignoreNumbers") == 1, "any value but 0 is on");

    expect_text(h, "the NASA dog and the {QWXZ} fox, HELLO WORLD", "", "capitals are asked");
    CHECK(spx_set_option(h, "ignoreUppercase", 1) == 1, "ignoreUppercase on");
    expect_text(h, "the NASA dog and the QWXZ fox, {Qwxz} {qwxz}", "", "a word all in capitals is passed over, no other");
    CHECK(spx_set_option(h, "ignoreUppercase", 0) == 1, "ignoreUppercase off");

    expect_text(h, "Visit https://example.com/helo or mail bob@example.com and www.wrold.org.", "",
                "addresses are passed over");
    expect_text(h, "(mailto:bob@wrold.org) <HTTP://WROLD.ORG/> \"www.wrold.org\" and a@b.c", "", "in brackets, in capitals, short");
    expect_text(h, "the {wrold}@ and @{helo} and a {bq}@ dog and {helo}://", "", "an at sign or a scheme alone makes no address");
    expect_text(h, "the {www}. dog", "", "nor does www. alone");
    expect_text(h, "MAILTO:wrold Mailto:wrold WWW.wrold and {wrold}:a/{helo}", "", "the two beginnings in capitals; a colon, a letter and a slash are none");
    addresses(h);
    CHECK(spx_set_option(h, "ignoreAddresses", 0) == 1, "ignoreAddresses off");
    expect_text(h, "Visit {https}://{example}.{com}/{helo} or mail {bob}@{example}.{com} and {www}.{wrold}.{org}.", "",
                "an address is words like any other");
    CHECK(count_lines(spx_check_words()) == 8, "the same word twice is one line of the words");
    spx_close(h);
}

static void test_texts(void)
{
    int h = spx_open(s_plain_aff, s_plain_dic), nb, n;
    static char big[1200];
    if (!h) return;

    expect_text(h, "", "", "an empty text");
    expect_text(h, "\n\n\n", "", "nothing but line breaks");
    expect_text(h, "the quick brown fox", "", "nothing wrong");
    expect_text(h, "{Helo} {wrold}, this is a {tset} of the well-{knwon} {spel} checker.", "", "one plain line");
    expect_text(h, "{helo}", "", "the text is one wrong word");
    expect_text(h, " {helo} ", "", "between spaces");
    expect_text(h, "\t{helo}\tthe\t{wrold}", "", "between tabs");
    expect_text(h, "{helo}\n{wrold}\nthe dog\n\n{tset}\n", "", "plain lines: a line break is one char");

    /* abbreviations and dots */
    expect_text(h, "The dog etc. and e.g. the fox.", "", "abbreviations the dictionary lists with their stops");
    expect_text(h, "The dog {etc} and {qv}.{ie}. the fox", "", "and ones it does not");
    expect_text(h, "the {etc}, the ({etc}) and the etc., the (etc.)", "", "the stop is the word's only where there is one");
    expect_text(h, "the dog.the fox.{helo}.and", "", "words run together by stops are still asked one by one");
    expect_text(h, "the dog... and the {fx}...", "", "an ellipsis");
    expect_text(h, "E.G. the dog", "", "an abbreviation in capitals");

    /* apostrophes and quotes */
    expect_text(h, "don't and don" QUOTE_CLOSE "t and it" QUOTE_CLOSE "s the dogs' fox", "", "apostrophes inside a word, and one after");
    expect_text(h, "the " QUOTE_OPEN "quick" QUOTE_CLOSE " 'brown' \"fox\" and " QUOTE_OPEN "{helo}" QUOTE_CLOSE, NULL, "quotes are not part of a word");
    expect_text(h, "{dont't} the {dog's}", "", "an apostrophe does not make a wrong word right");
    expect_text(h, "the '{helo}', the '{helo}'; ('{wrold}') '{wrold}'. the 'dog', ('{dgo}')", "",
                "the quotes round a word are not marked with it, whatever follows them");

    /* hyphens */
    expect_text(h, "a well-known fox, a well-{knwon} dog, the Wi-Fi and {wel}-{knwon}", "", "only the wrong part of a hyphenated word is marked");
    expect_text(h, "well" NB_HYPHEN "known and well" HYPHEN "{knwon}", NULL, "the typographic hyphens divide a word too");
    expect_text(h, "the -dog- and - {helo} -- the--{wrold}", "", "hyphens at a word's edges and in pairs are not in it");
    expect_text(h, "the 3rd-{partie} mp3-dog", "", "a part with a digit is passed over, the others asked");
    for (n = 0, big[0] = 0; n < 70; n++) strcat(big, "dog-");
    strcat(big, "dog");
    expect_text(h, big, "", "right words joined by hyphens into one longer than any word are not marked");

    /* what cannot be seen */
    expect_text(h, "hel" SOFT_HYPHEN "lo wor" ZWNJ "ld the {hel" SOFT_HYPHEN "o} dog", "W", "a soft hyphen and a joiner stay inside the word they are in");
    expect_text(h, "the {hel" SOFT_HYPHEN SOFT_HYPHEN ZWJ "o}" SOFT_HYPHEN " dog", "W", "several in a row, and one after the word");

    /* accents */
    expect_text(h, "caf" E_ACUTE " and na" I_DIAERESIS "ve", "", "accented words on a plain line");
    expect_text(h, "the {caf" E_ACUTE "x} dog", "", "a wrong accented word on a plain line: still a unit a char");
    expect_text(h, "cafe" ACUTE " and nai" DIAERESIS "ve", "", "accents as their own characters: nothing wrong, so nothing owed");
    expect_text(h, "cafe" ACUTE " and {nai" DIAERESIS "v} the {helo}", "W", "a wrong word after a char of two code units");
    expect_text(h, "(" ACUTE "{helo" ACUTE "}) the dog " ACUTE "{wrold}", "W", "a mark on the bracket or the space before a word is not the word's; one after it is");

    /* the dictionary's own word characters */
    expect_text(h, "col" MIDDLE_DOT "legi and {col" MIDDLE_DOT "legis} " MIDDLE_DOT "the" MIDDLE_DOT, "", "a middle dot joins a word only between letters");

    /* scripts written without spaces are never asked */
    expect_text(h, NIHONGO KANA_NO " the {wrold} " NIHONGO "{helo}" NIHONGO, "", "Han and kana are not words to check, and divide them");
    expect_text(h, THAI_THI " the {wrold} " THAI_THI "{helo}", "W", "Thai is not checked either; its marks make the line the engine's");

    /* letters of two code units: the first and the last of a stretch are letters like the others */
    expect_text(h, "the {" DESERET_FIRST DESERET_LAST "} {" DESERET_SMALL_FIRST DESERET_SMALL_LAST "} {" LINEAR_B_FIRST LINEAR_B_LAST "} dog",
                "W", "words in letters past U+FFFF");

    /* chars of more than one code unit */
    expect_text(h, GRIN " {wrold} " FAMILY " {helo} the" GRIN "{tset}" GRIN, "W", "emoji before the words");
    expect_text(h, "the {helo} " GRIN, "W", "an emoji after the last word: the line is still the engine's to walk");
    expect_text(h, "{helo} " LONE_HALF " {wrold}", "W", "half a pair, alone, is one code unit");
    expect_text(h, "{helo} " LAST_HALF " {wrold}", "W", "the other half too");
    expect_text(h, LONE_HALF "{helo}" LONE_HALF " the" LONE_HALF "{wrold}", "W", "and stops no word beside it from being asked");
    expect_text_n(h, "{helo} \0 {wrold}", 16, "W", "a NUL in the text is a character like another");

    /* many lines: what the engine is asked, and what it is not */
    expect_text(h,
                "{helo} world\n"                           /* plain */
                "cafe" ACUTE " the dog\n"                  /* the engine counts it: C */
                "the {wrold}\n"                            /* plain */
                GRIN " {tset} and cafe" ACUTE " {wrold}\n" /* the engine walks it: W */
                "the " GRIN " dog",                        /* after the last wrong word: nothing owed */
                "CW", "plain lines, a counted line, a walked line and one nobody needs");
    expect_text(h, "the " GRIN " dog\n" GRIN "\n\n{helo}", "CC", "two lines to count before one plain wrong word");
    expect_text(h, "{helo}\n" GRIN GRIN "\n" FAMILY, "", "lines after the last wrong word owe nothing");
    expect_text(h, "{helo}\r\n{wrold}\r\nthe dog\r\n", "WW", "lines that end CR LF: the CR makes each the engine's");
    expect_text(h, GRIN "{helo}\n" GRIN "{helo}\n" GRIN "{helo}", "WWW", "a walk a line");

    /* the longest word that is asked, and the first that is not */
    memset(big, 'x', sizeof big);
    memcpy(big, "the {", 5);
    memcpy(big + 5 + 256, "} dog", 6);
    expect_text(h, big, "", "a word of 256 bytes is asked");
    memset(big, 'x', sizeof big);
    memcpy(big, "the ", 4);
    memcpy(big + 4 + 257, " dog {helo}", 12);
    expect_text(h, big, "", "a word of 257 bytes is passed over");

    /* a dictionary that does not let a hyphen join its words */
    nb = spx_open(s_nobreak_aff, s_plain_dic);
    CHECK(nb > 0, "the dictionary with BREAK 0 opens");
    if (nb) {
        CHECK(spx_check(nb, "well-known") == 0 && spx_check(nb, "Wi-Fi") == 1, "it joins nothing itself");
        expect_text(nb, "a {well-known} fox, the Wi-Fi and well-{knwon}", "", "both parts right and the whole wrong: the whole is marked");
        spx_close(nb);
    }
    {
        const char *dots = write_text("dots.aff", k_dots_aff);
        int d = dots ? spx_open(dots, s_plain_dic) : 0;
        CHECK(d > 0, "a dictionary whose WORDCHARS name the full stop opens");
        expect_text(d, "the dog.the fox.{helo}.and well-{knwon} 'dog' col" MIDDLE_DOT "legi", "",
                    "the stop, the hyphen and the apostrophe keep their own rules, and the middle dot joins");
        spx_close(d);
    }
    spx_close(h);
}

/* The ways a dictionary may have a word that a text writes otherwise, and
 * what a text's check passes over because no dictionary can tell. */
static void test_ways(void)
{
    int h = spx_open(s_ways_aff, s_ways_dic), k;
    const char *t;
    CHECK(h > 0, "the dictionary of ways opens");
    if (!h) return;

    /* the hyphen or the apostrophe that touches a word */
    expect_text(h, "schul- und kinder, schul" HYPHEN " und schul" NB_HYPHEN " und", NULL, "a word the dictionary lists with its hyphen");
    expect_text(h, "der {schul} und {schul}" EN_DASH " und {schul} - garten" EN_DASH "kinder", "", "and not without it; a dash is no hyphen");
    expect_text(h, "der -ausgang und der {ausgang}", "", "a hyphen before the word");
    expect_text(h, "der (-ausgang) und (" HYPHEN "ausgang) und -({ausgang})", NULL, "inside a bracket too, and only where it touches the word");
    expect_text(h, "garten- und {gerten}- und -{gerten} und '{gerten}'", "", "neither makes a wrong word right, and neither is marked");
    expect_text(h, "co' und co" QUOTE_CLOSE " und 'co' und {co}", "", "an apostrophe after the word");
    expect_text(h, "'nd' und " QUOTE_CLOSE "nd" QUOTE_CLOSE " und {nd}' und '{nd}", "", "one on each side");
    expect_text(h, "schul-garten und schul-{gerten} und {gerten}-{schul}", "", "a part it lists with the hyphen lets the words be joined");
    CHECK(spx_check(h, "schul-") == 1 && spx_check(h, "schul") == 0 && spx_check(h, "co" QUOTE_CLOSE) == 1, "asked alone, a word is what it is given as");

    /* two differences in one word */
    CHECK(spx_check(h, "c'" E_GRAVE) == 1 && spx_check(h, "c" QUOTE_CLOSE E_GRAVE) == 1 && spx_check(h, "c'e" GRAVE) == 1,
          "the apostrophe, or the accent, typed the other way");
    CHECK(spx_check(h, "c" QUOTE_CLOSE "e" GRAVE) == 1, "both");
    CHECK(spx_check(h, "c" QUOTE_CLOSE ZWNJ "e" GRAVE) == 1, "and a joiner between them");
    CHECK(spx_check(h, "c" QUOTE_CLOSE "e") == 0, "not one accent less");

    /* the apostrophe Unicode calls a letter is one like the others */
    CHECK(spx_check(h, "dell" LETTER_APOS "acqua") == 1 && spx_check(h, "c" LETTER_APOS "e" GRAVE) == 1 && spx_check(h, "co" LETTER_APOS) == 1 &&
          spx_check(h, "c" LETTER_APOS "e") == 0, "U+02BC for the dictionary's apostrophe");
    expect_text(h, "co" LETTER_APOS " und dell" LETTER_APOS "acqua, {dell" LETTER_APOS "acqa} und " LETTER_APOS "garten" LETTER_APOS " und {gerten}" LETTER_APOS,
                "", "in a word it stays, and at its end it is outside");
    t = spx_suggest(h, "dell" LETTER_APOS "acqa");
    CHECK(has_line(t, "dell" LETTER_APOS "acqua") && !strchr(t, '\'') && !strstr(t, QUOTE_CLOSE), "suggestions have it too: \"%s\"", t);

    /* suggestions, stems and readings with either apostrophe */
    t = spx_suggest(h, "dell'acqa");
    CHECK(has_line(t, "dell'acqua") && !strstr(t, QUOTE_CLOSE), "suggestions for dell'acqa: \"%s\"", t);
    t = spx_suggest(h, "dell" QUOTE_CLOSE "acqa");
    CHECK(has_line(t, "dell" QUOTE_CLOSE "acqua") && !strchr(t, '\'') && spx_text_length(t) == (int)strlen(t),
          "typed with the typographic apostrophe, they have it too: \"%s\"", t);
    /* asked as it is typed, this one is two letters off and has none */
    t = spx_suggest(h, "c" QUOTE_CLOSE "e");
    CHECK(text_is(t, "c" QUOTE_CLOSE E_GRAVE), "a short word: \"%s\"", t);
    CHECK(text_is(spx_stem(h, "dell" QUOTE_CLOSE "acqua"), "dell'acqua") && text_is(spx_stem(h, "dell'acqua"), "dell'acqua"), "a stem");
    CHECK(strstr(spx_analyze(h, "dell" QUOTE_CLOSE "acqua"), "st:dell'acqua") != NULL, "a reading");

    /* Hebrew's own marks */
    expect_text(h, HE_PROF GERESH " " HE_TSAH GERSHAYIM HE_L " " HE_G GERESH HE_IRAFA " " HE_PROF "' " HE_TSAH "\"" HE_L, "",
                "a geresh is the ' and gershayim are the \" of a Hebrew dictionary");
    expect_text(h, "{" HE_TSAH GERSHAYIM HE_MEM "} {" HE_PROF "}", "", "and a wrong abbreviation is marked whole");
    t = spx_suggest(h, HE_TSAH GERSHAYIM HE_MEM);
    CHECK(has_line(t, HE_TSAH GERSHAYIM HE_L), "its suggestion has the typed mark: \"%s\"", t);

    /* a word with a digit is asked whole, whatever is passed over */
    expect_text(h, "utf-8 und 7-zip und {utf}-9 und 8-{zip}", "", "a word with a digit and a hyphen the dictionary lists");
    expect_text(h, "co" SUB_TWO " und h" SUB_TWO "o, n" ORDINAL " 5, garten" SUPER_TWO " und {gerten}" SUPER_TWO, "W",
                "a subscript and an ordinal sign are digits; a superscript is a footnote's");
    CHECK(spx_set_option(h, "ignoreNumbers", 0) == 1, "ignoreNumbers off");
    expect_text(h, "co" SUB_TWO " und {h" SUB_TWO "o}, {n" ORDINAL "} 5", "W", "and are asked with the digits");
    CHECK(spx_set_option(h, "ignoreNumbers", 1) == 1, "ignoreNumbers on");

    /* one letter, a Roman number: nothing a dictionary can tell */
    expect_text(h, "garten B und C, J. S. garten, S&P, 1-q und x-garten", "", "one letter is not marked");
    expect_text(h, "der " E_ACUTE " und e" ACUTE " und {" E_ACUTE E_ACUTE "}", "W", "nor one with its accent, typed either way");
    expect_text(h, NE_KA " und {" NE_KU "}", "W", "a letter with a vowel sign is a word");
    expect_text(h, "der XXI und MMXXVI, XIV-garten, CDXLIV {CDXLIIII} {VX} {IC} {xxi} {XXIq}", "", "nor a Roman number, if it is one");

    /* what a stack removed is marked whatever it looks like */
    CHECK(spx_remove_word(h, "B") == 1 && spx_remove_word(h, "XXI") == 1 && spx_remove_word(h, "x-garten") == 1 &&
          spx_remove_word(h, "ph.d.") == 1, "a letter, a number, a joined and a dotted word removed");
    expect_text(h, "der {B} und C, {XXI} und XX, {x-garten} und q-garten, {ph.d}.", "", "are marked, and no others");
    CHECK(spx_remove_word(h, "gerten-garten") == 1, "a joined word with a wrong part removed");
    expect_text(h, "der {gerten}-garten", "", "is marked once, at that part: no two marks lie over each other");
    CHECK(spx_remove_word(h, "v.2x") == 1, "a dotted word with a number in it removed");
    expect_text(h, "der v.2x und {ph.d}.", "", "is passed over as the number is");
    CHECK(spx_add_word(h, "ph.d.") == 1, "one is added again");
    expect_text(h, "ph.d. und {ph}.{dx}.", "", "and is right again, as the dictionary's own word was");
    expect_text(h, "ph.d. und ({ph}.d) und {ph}.d; und {ph}.d", "", "with its last stop, and not without it");
    CHECK(spx_add_word(h, "abt.x") == 1, "a dotted word that ends in one letter added");
    expect_text(h, "der abt.x und (abt.x) und {abt}.{xy}", "", "is found where a space follows it at once");

    /* a word added or removed with one apostrophe is so with the other */
    CHECK(spx_remove_word(h, "dell" QUOTE_CLOSE "acqua") == 1 && spx_check(h, "dell" QUOTE_CLOSE "acqua") == 0 && spx_check(h, "dell'acqua") == 0 &&
          spx_check(h, "dell" LETTER_APOS "acqua") == 0, "removed typed one way, wrong in all");
    CHECK(spx_add_word(h, "dell" QUOTE_CLOSE "acqua") == 1 && spx_check(h, "dell" QUOTE_CLOSE "acqua") == 1 && spx_check(h, "dell'acqua") == 1 &&
          spx_check(h, "dell" LETTER_APOS "acqua") == 1, "and added again, right in all");
    CHECK(spx_add_words(h, "un" QUOTE_CLOSE "ora\n*c" QUOTE_CLOSE "e" GRAVE "\n") == 2 && spx_check(h, "un'ora") == 1 &&
          spx_check(h, "un" QUOTE_CLOSE "ora") == 1 && spx_check(h, "c'" E_GRAVE) == 0 && spx_check(h, "c" QUOTE_CLOSE E_GRAVE) == 0,
          "from a list as well");
    CHECK(spx_add_word(h, SOFT_HYPHEN) == 0 && error_has("no word") && spx_remove_word(h, SOFT_HYPHEN) == 0 && error_has("no word") &&
          spx_add_word_like(h, SOFT_HYPHEN, "ora") == 0 && error_has("no word") && spx_add_word_like(h, "ora", SOFT_HYPHEN) == 0,
          "a soft hyphen is no word to add or remove");
    CHECK(spx_check(h, SOFT_HYPHEN) == 1 && text_is(spx_suggest(h, SOFT_HYPHEN), "") && text_is(spx_stem(h, SOFT_HYPHEN), "") &&
          text_is(spx_analyze(h, SOFT_HYPHEN), ""), "and nothing is wrong with it, or known of it");
    spx_close(h);

    /* a dictionary that writes U+2019, in either kind of encoding */
    k = spx_open(s_curly_aff, s_curly_dic);
    CHECK(k > 0, "a dictionary with typographic apostrophes opens");
    if (k) {
        CHECK(spx_check(k, "aujourd'hui") == 1 && spx_check(k, "aujourd" QUOTE_CLOSE "hui") == 1 && spx_check(k, "aujourd" LETTER_APOS "hui") == 1,
              "its word typed any way");
        t = spx_suggest(k, "aujourd'hu");
        CHECK(has_line(t, "aujourd'hui"), "a suggestion for one typed with the plain apostrophe: \"%s\"", t);
        t = spx_suggest(k, "aujourd" QUOTE_CLOSE "hu");
        CHECK(has_line(t, "aujourd" QUOTE_CLOSE "hui"), "and with its own: \"%s\"", t);
        CHECK(text_is(spx_stem(k, "aujourd'hui"), "aujourd" QUOTE_CLOSE "hui"), "a stem is the dictionary's word");
        CHECK(spx_add_word_like(k, "quelqu'un", "aujourd'hui") == 1 && spx_check(k, "quelqu" QUOTE_CLOSE "uns") == 1 &&
              spx_check(k, "quelqu'uns") == 1, "a word and its model both typed with the plain apostrophe");
        CHECK(spx_remove_word(k, "aujourd'hui") == 1 && spx_check(k, "aujourd'hui") == 0 && spx_check(k, "aujourd" QUOTE_CLOSE "hui") == 0,
              "removed with the other apostrophe");
        expect_text(k, "et {et's}", "", "it has apostrophes, so a word with a wrong one is marked whole");
        spx_close(k);
    }
    k = spx_open(s_curly_aff, s_breton_dic);
    CHECK(k > 0, "a dictionary that writes U+02BC opens");
    if (k) {
        CHECK(spx_check(k, "c'hoars") == 1 && spx_check(k, "c" QUOTE_CLOSE "hoar") == 1 && spx_check(k, "c" LETTER_APOS "hoar") == 1, "its word typed any way");
        t = spx_suggest(k, "c'hoer");
        CHECK(has_line(t, "c'hoar") && !strstr(t, LETTER_APOS), "its suggestion for one with the plain apostrophe: \"%s\"", t);
        t = spx_suggest(k, "c" LETTER_APOS "hoer");
        CHECK(has_line(t, "c" LETTER_APOS "hoar"), "and for one with its own: \"%s\"", t);
        expect_text(k, "c'hoar ha {c'hoer} ha {h'a}", "", "it has apostrophes, so a word with a wrong one is marked whole");
        spx_close(k);
    }
    k = spx_open(s_curly_aff, s_mixed_dic);
    CHECK(k > 0, "a dictionary that writes two kinds opens");
    if (k) {
        CHECK(spx_check(k, "c'hoar") == 1 && spx_check(k, "c'" E_GRAVE) == 1, "its words typed any way");
        /* a short word: Hunspell finds nothing for one with another apostrophe */
        t = spx_suggest(k, "c'e");
        CHECK(text_is(t, "c'" E_GRAVE), "suggestions are asked with U+2019: \"%s\"", t);
        spx_close(k);
    }
    k = spx_open(s_curly_aff, s_both_dic);
    CHECK(k > 0, "another that does opens");
    if (k) {
        CHECK(spx_check(k, "c" QUOTE_CLOSE E_GRAVE) == 1 && spx_check(k, "aujourd'hui") == 1, "its words typed any way");
        t = spx_suggest(k, "c" QUOTE_CLOSE "e");
        CHECK(text_is(t, "c" QUOTE_CLOSE E_GRAVE), "suggestions are asked with the plain one, which stands last: \"%s\"", t);
        spx_close(k);
    }
    k = spx_open(s_cp1251_aff, s_cp1251_dic);
    CHECK(k > 0 && text_is(spx_encoding(k), "CP1251"), "one in an 8-bit encoding that has U+2019 (%s)", spx_encoding(k));
    if (k) {
        CHECK(spx_check(k, UK_OB "'" UK_YEKT) == 1 && spx_check(k, UK_OB QUOTE_CLOSE UK_YEKT) == 1, "its word typed either way");
        t = spx_suggest(k, UK_OB UK_OB "'" UK_YEKT);
        CHECK(has_line(t, UK_OB "'" UK_YEKT), "and suggested as typed: \"%s\"", t);
        CHECK(spx_check(k, SR_DJURA) == 1 && text_is(spx_stem(k, SR_DJURA), SR_DJURA), "a letter that is byte 0x80 there goes in and comes out: \"%s\"", spx_stem(k, SR_DJURA));
        CHECK(spx_check(k, "\xC2\x80" SR_URA) == 0, "and U+0080 is not that letter");
        expect_text(k, UK_OB "'" UK_YEKT " {" UK_OB "'" UK_OB "}", "", "it has apostrophes too");
        spx_close(k);
    }

    /* a dictionary with no apostrophe in any word cannot know a word that has one */
    k = spx_open(s_bare_aff, s_bare_dic);
    CHECK(k > 0, "a dictionary with no apostrophe in a word opens");
    if (k) {
        CHECK(spx_check(k, "ganzs") == 1 && spx_check(k, "haus's") == 0, "its words, and one with an apostrophe asked alone");
        expect_text(k, "haus's und ganz" QUOTE_CLOSE "s und O'haus und {gans}'s und haus'{xy} und'n'haus und haus" LETTER_APOS "s", "",
                    "what stands between the apostrophes is judged instead");
        CHECK(spx_remove_word(k, "ganz's-haus") == 1, "a joined word with one in it removed");
        expect_text(k, "{ganz's-haus} und ganz's-ganz", "", "is marked whole, and no other");
        CHECK(spx_remove_word(k, "haus's") == 1, "one removed");
        expect_text(k, "{haus's} und {haus" QUOTE_CLOSE "s} und ganz's", "", "is marked whole");
        CHECK(spx_add_word(k, "gans's") == 1, "one added");
        expect_text(k, "gans's und {gans}", "", "is right");
        spx_close(k);
    }
    k = spx_open(s_endings_aff, s_endings_dic);
    CHECK(k > 0, "a dictionary whose endings have an apostrophe opens");
    if (k) {
        expect_text(k, "ganz's ganz" QUOTE_CLOSE "s {haus's} haus", "", "it knows words with one, and marks the others");
        spx_close(k);
    }
}

/* Which characters the shim holds to be one code unit and one char in
 * every engine, said here a second time and from both sides: the first
 * and the last of each stretch it trusts, and their neighbours it must
 * not (marks, joiners, controls, jamo, anything of two code units, and
 * whole scripts it leaves to the engine). A line with one of the first
 * kind and a wrong word owes the engine nothing; with one of the second
 * it is the engine's to walk. The character stands after a digit, so
 * that where it is a letter the word it makes is passed over. */
static void test_units_and_chars(void)
{
    static const uint32_t plain[] = {
        0x09, 0x20, 0x41, 0x7E, 0xA0, 0xAC, 0xAE, 0xE9, 0x17F, 0x2FF, 0x370, 0x3A9, 0x3FF, 0x400, 0x416, 0x482,
        0x48A, 0x52F, 0x531, 0x58F, 0x5D0, 0x5EA, 0x5EF, 0x5F4, 0x60C, 0x61B, 0x61E, 0x627, 0x64A, 0x660, 0x66F,
        0x671, 0x6D5, 0x6EE, 0x6FF, 0x10A0, 0x10FF, 0x1E00, 0x1FFF, 0x2010, 0x2019, 0x2027, 0x2030, 0x205E,
        0x20A0, 0x20AC, 0x20C0, 0x2100, 0x2122, 0x218B, 0x2190, 0x22FF, 0x3001, 0x3029, 0x3030, 0x303F,
        0x3041, 0x3096, 0x309B, 0x30FF, 0x3105, 0x312F, 0x3400, 0x4DBF, 0x4E00, 0x4E2D, 0x9FFF, 0xAC00, 0xD7A3,
        0xFF01, 0xFF9D,
    };
    static const uint32_t engines[] = {
        0x00, 0x01, 0x08, 0x0B, 0x0C, 0x0D, 0x1F, 0x7F, 0x80, 0x85, 0x9F, 0xAD, 0x300, 0x36F, 0x483, 0x489,
        0x530, 0x590, 0x591, 0x5B0, 0x5C7, 0x5EB, 0x5F5, 0x600, 0x60B, 0x610, 0x61A, 0x61C, 0x64B, 0x65F, 0x670,
        0x6D6, 0x6DD, 0x6ED, 0x700, 0x900, 0x915, 0x94D, 0xE01, 0xE31, 0x1000, 0x1100, 0x11A8, 0x1AB0, 0x1DC0,
        0x2000, 0x200B, 0x200C, 0x200D, 0x200E, 0x200F, 0x2028, 0x2029, 0x202A, 0x202F, 0x205F, 0x2060, 0x206F,
        0x209F, 0x20C1, 0x20D0, 0x20E3, 0x218C, 0x2300, 0x2600, 0x2764, 0x3000, 0x302A, 0x302F, 0x3040,
        0x3097, 0x3099, 0x309A, 0x3100, 0x3130, 0x33FF, 0x4DC0, 0xA000, 0xA960, 0xABFF, 0xD7A4, 0xD7B0, 0xD800,
        0xDFFF, 0xE000, 0xFE00, 0xFE0F, 0xFE20, 0xFEFF, 0xFF00, 0xFF9E, 0xFF9F, 0xFFF9, 0xFFFD, 0x10000,
        0x1F1E6, 0x1F3FB, 0x1F600, 0xE0020, 0xE0100, 0x10FFFF,
    };
    int h = spx_open(s_plain_aff, s_plain_dic);
    size_t k;
    char pattern[64], what[96];
    if (!h) return;
    for (k = 0; k < sizeof plain / sizeof plain[0]; k++) {
        int n = (int)strlen(strcpy(pattern, "the 9"));
        n += put_point(pattern + n, plain[k]);
        memcpy(pattern + n, " {wrold}", 9);
        snprintf(what, sizeof what, "U+%04X is a unit and a char everywhere", (unsigned)plain[k]);
        expect_text_n(h, pattern, n + 8, "", what);
    }
    for (k = 0; k < sizeof engines / sizeof engines[0]; k++) {
        int n = (int)strlen(strcpy(pattern, "the 9"));
        n += put_point(pattern + n, engines[k]);
        memcpy(pattern + n, " {wrold}", 9);
        snprintf(what, sizeof what, "U+%04X is the engine's to count", (unsigned)engines[k]);
        expect_text_n(h, pattern, n + 8, "W", what);
    }
    spx_close(h);
}

/* The calls of a text's check in the wrong order and with the wrong
 * values: each a refusal with a reason, and the answer never a guess. */
static void test_jobs(void)
{
    int h = spx_open(s_plain_aff, s_plain_dic), n;
    const char *two = "cafe" ACUTE " dog\n" GRIN " {helo}\nthe {wrold}";   /* a line to count, a line to walk, a plain one */
    if (!h) return;

    take_pattern(two, (int)strlen(two));
    to_units();
    CHECK(spx_check_text(h, (const char *)s_text, s_text_bytes, s_units) == 2 && spx_check_jobs() == 2, "two jobs left");
    CHECK(spx_check_job_kind(0) == 1 && spx_check_job_kind(1) == 2, "a line to count and a line to walk");
    CHECK(spx_check_job_start(0) == 0 && spx_check_job_end(0) == 9, "the first line is code units 0 to 9");
    CHECK(spx_check_job_start(1) == 10 && spx_check_job_end(1) == 17, "the second is 10 to 17");
    CHECK(spx_check_job_kind(-1) == 0 && error_has("no such job") && spx_check_job_kind(2) == 0, "a job that is not there");
    CHECK(spx_check_job_start(2) == 0 && spx_check_job_end(-1) == 0, "has no line");
    CHECK(spx_check_job_count(2, 3) == 0 && spx_check_job_step(-1, 1) == 0, "and takes no answer");
    CHECK(spx_check_job_count(1, 3) == 0 && error_has("to walk, not to count"), "a count for a line to walk");
    CHECK(spx_check_job_step(0, 1) == 0 && error_has("to count, not to walk"), "a step for a line to count");

    CHECK(spx_check_job_count(0, 0) == 0 && error_has("that many chars"), "a line of no chars");
    CHECK(text_is(spx_check_ranges(), "") && error_has("job 0"), "a refused count leaves the job undone");
    CHECK(spx_check_job_count(0, 10) == 0, "more chars than code units");
    CHECK(spx_check_job_count(0, 8) == 1, "the count taken after a refused one");
    CHECK(spx_check_job_count(0, 9) == 1, "and taken again: the last answer stands");
    CHECK(text_is(spx_check_ranges(), "") && error_has("job 1"), "one job still open");

    CHECK(spx_check_job_step(1, 2) == 1 && spx_check_job_step(1, 1) == 1, "two chars walked");
    CHECK(text_is(spx_check_ranges(), "") && error_has("job 1"), "a walk half done is not done");
    CHECK(spx_check_job_step(1, 9) == 0 && error_has("past the end"), "a char that runs past its line");
    CHECK(spx_check_job_step(1, 1) == 0 && error_has("went wrong before"), "after which the walk is over");
    CHECK(text_is(spx_check_ranges(), "") && error_has("job 1"), "and there are no ranges, rather than wrong ones");
    CHECK(text_is(spx_check_words(), "helo\nwrold"), "the words need no engine");

    /* again, rightly: the same text gives the same jobs */
    CHECK(spx_check_text(h, (const char *)s_text, s_text_bytes, s_units) == 2, "the text checked again");
    CHECK(spx_check_job_count(0, 9) == 1, "counted as code units");
    for (n = 0; n < 6; n++) spx_check_job_step(1, n == 0 ? 2 : 1);
    CHECK(text_is(spx_check_ranges(), "13,16\n22,26"), "ranges \"%s\"", spx_check_ranges());
    CHECK(spx_check_job_step(1, 1) == 0 && error_has("to its end already"), "a step after the last");
    CHECK(text_is(spx_check_ranges(), "13,16\n22,26"), "which changes nothing");
    CHECK(spx_check_job_count(0, 8) == 1 && text_is(spx_check_ranges(), "12,15\n21,25"), "a count given again moves what follows it");
    CHECK(spx_check_job_step(1, 0) == 0 && spx_check_job_step(1, -3) == 0, "a char of no code units, on a walk that is done");

    /* a char of no code units, on a walk that is not */
    CHECK(spx_check_text(h, (const char *)s_text, s_text_bytes, s_units) == 2, "checked a third time");
    CHECK(spx_check_job_step(1, 0) == 0 && error_has("at least one code unit"), "a char of no code units");
    CHECK(spx_check_job_step(1, 2) == 0, "ends the walk");

    /* the engine's count of code units is compared with the shim's own */
    CHECK(spx_check_text(h, "helo", 4, 5) == -1 && error_has("code units"), "a text the engine holds otherwise");
    CHECK(spx_check_jobs() == 0 && text_is(spx_check_words(), "") && error_has("no text has been checked"), "leaves no answer");
    CHECK(spx_check_text(h, "helo", 4, -1) == 1 && text_is(spx_check_ranges(), "1,4"), "no count given, none compared");
    CHECK(spx_check_text(h, GRIN, 4, 2) == 0 && spx_check_text(h, GRIN, 4, 1) == -1, "a pair is two code units");

    /* text that is not text */
    CHECK(spx_check_text(h, "helo \xFF wrold", 12, -1) == -1 && error_has("not valid UTF-8"), "a byte that is not UTF-8");
    CHECK(spx_check_text(h, "helo \xC3", 6, -1) == -1 && spx_check_text(h, "\xC0\x80", 2, -1) == -1 &&
          spx_check_text(h, "\xE0\x80\xAF", 3, -1) == -1 && spx_check_text(h, "\xF0\x80\x80\xAF", 4, -1) == -1 &&
          spx_check_text(h, "\xF4\x90\x80\x80", 4, -1) == -1 && spx_check_text(h, "a\xE2\x82", 3, -1) == -1 &&
          spx_check_text(h, "\x80", 1, -1) == -1,
          "cut short, overlong in two, three and four bytes, past the last code point, a stray tail");
    CHECK(spx_check_text(h, NULL, 4, -1) == -1 && error_has("no text") && spx_check_text(h, "helo", -1, -1) == -1, "no text, a length below 0");
    CHECK(spx_check_text(h, NULL, 0, 0) == 0 && text_is(spx_check_ranges(), "") && !spx_last_error()[0], "no text of no length is an empty text");
    CHECK(spx_check_text(h, "helo", (64 << 20) + 1, -1) == -1 && error_has("too large"), "a text past the limit is refused before a byte is read");
    spx_close(h);
}

/* More wrong words than are kept: the count stops, and says so. */
static void test_many(void)
{
    int h = spx_open(s_plain_aff, s_plain_dic), words = 1000050, i, n, last_a = 0, last_b = 0;
    char *text = (char *)malloc((size_t)words * 3 + 1);
    const char *r, *p;
    if (!h || !text) {
        CHECK(0, "the large text could not be made");
        free(text);
        return;
    }
    for (i = 0; i < words; i++) memcpy(text + (size_t)i * 3, "zq ", 3);
    n = spx_check_text(h, text, words * 3, words * 3);
    CHECK(n == 1000000 && error_has("only the first 1000000"), "a million wrong words are kept and the rest are not (%d)", n);
    r = spx_check_ranges();
    CHECK(count_lines(r) == 1000000 && strncmp(r, "1,2\n4,5\n", 8) == 0, "their ranges");
    p = strrchr(r, '\n');
    if (p) sscanf(p + 1, "%d,%d", &last_a, &last_b);
    CHECK(last_a == 2999998 && last_b == 2999999, "the last is the millionth word's (%d,%d)", last_a, last_b);
    CHECK(text_is(spx_check_words(), "zq"), "and they are one word");
    free(text);
    spx_close(h);
}

static void test_encodings(void)
{
    int h = spx_open(s_latin1_aff, s_latin1_dic), k;
    const char *t;
    CHECK(h > 0 && text_is(spx_encoding(h), "ISO8859-1"), "a dictionary in ISO 8859-1 opens");
    if (h) {
        CHECK(spx_check(h, "Stra" SHARP_S "e") == 1 && spx_check(h, "Stra" SHARP_S "en") == 1 && spx_check(h, "M" A_UMLAUT "dchen") == 1 &&
              spx_check(h, U_UMLAUT "ber") == 1 && spx_check(h, "gr" U_UMLAUT "n") == 1, "its words are asked in UTF-8");
        CHECK(spx_check(h, U_UMLAUT_CAP "BER") == 1 && spx_check(h, U_UMLAUT_CAP "ber") == 1, "capitals outside ASCII");
        CHECK(spx_check(h, "Strasse") == 0 && spx_check(h, "grun") == 0, "and wrong ones are wrong");
        t = spx_suggest(h, "Strasse");
        CHECK(has_line(t, "Stra" SHARP_S "e"), "a suggestion comes back as UTF-8: \"%s\"", t);
        CHECK(text_is(spx_stem(h, "Stra" SHARP_S "en"), "Stra" SHARP_S "e"), "and a stem");
        CHECK(spx_check(h, RU_PRIVET) == 0 && !spx_last_error()[0], "a word the encoding cannot write is simply not in the dictionary");
        CHECK(text_is(spx_suggest(h, RU_PRIVET), "") && text_is(spx_stem(h, GRIN), ""), "and has no suggestion");
        CHECK(spx_add_word(h, RU_PRIVET) == 0 && error_has("cannot write that word"), "nor can it be added");
        CHECK(spx_add_word(h, "Gr" U_UMLAUT SHARP_S "e") == 1 && spx_check(h, "Gr" U_UMLAUT SHARP_S "e") == 1, "a word it can write is added");
        CHECK(spx_check(h, "u" DIAERESIS "ber") == 1, "an accent typed as its own character is composed here too");
        CHECK(spx_remove_word(h, RU_PRIVET) == 0 && error_has("cannot write that word"), "nor removed");

        /* No word of this dictionary has an apostrophe, and its encoding has no byte for the
         * typographic one, which a phone and a word processor type by themselves: the word is
         * kept, and asked about, with the plain one. */
        CHECK(spx_check(h, "geht's") == 0 && spx_add_word(h, "geht" QUOTE_CLOSE "s") == 1 && spx_check(h, "geht" QUOTE_CLOSE "s") == 1 &&
              spx_check(h, "geht's") == 1 && spx_check(h, "geht" LETTER_APOS "s") == 1, "a word typed with a typographic apostrophe is added (%s)", spx_last_error());
        CHECK(spx_add_words(h, "gib" QUOTE_CLOSE "s\nhab" LETTER_APOS "s\n") == 2 && spx_check(h, "gib's") == 1 && spx_check(h, "hab" QUOTE_CLOSE "s") == 1,
              "from a list too (%s)", spx_last_error());
        CHECK(spx_add_word_like(h, "d" QUOTE_CLOSE "Stra" SHARP_S "e", "Stra" SHARP_S "e") == 1 && spx_check(h, "d'Stra" SHARP_S "en") == 1,
              "and with another's endings (%s)", spx_last_error());
        t = spx_suggest(h, "Stra" QUOTE_CLOSE SHARP_S "e");
        CHECK(has_line(t, "Stra" SHARP_S "e"), "one with a stray apostrophe has suggestions: \"%s\"", t);
        t = spx_suggest(h, "get" QUOTE_CLOSE "s");
        CHECK(has_line(t, "geht" QUOTE_CLOSE "s") && !strchr(t, '\''), "which have the apostrophe that was typed: \"%s\"", t);
        CHECK(text_is(spx_stem(h, "geht" QUOTE_CLOSE "s"), "geht's"), "a stem is the word as it is kept");
        CHECK(spx_remove_word(h, "geht" QUOTE_CLOSE "s") == 1 && !spx_last_error()[0] && spx_check(h, "geht's") == 0 && spx_check(h, "geht" QUOTE_CLOSE "s") == 0,
              "and it is removed typed so (%s)", spx_last_error());
        /* a joiner between two letters keeps them from being drawn as one: no part of the word */
        CHECK(spx_add_word(h, "Auf" ZWNJ "lage") == 1 && spx_check(h, "Auflage") == 1 && spx_check(h, "Auf" ZWNJ "lage") == 1 && spx_check(h, "Auf" ZWJ "lage") == 1,
              "a word typed with a joiner is added without it (%s)", spx_last_error());
        t = spx_suggest(h, "Stra" ZWNJ "sse");
        CHECK(has_line(t, "Stra" SHARP_S "e"), "and one has suggestions: \"%s\"", t);
        expect_text(h, "Die Stra" SHARP_S "e und die M" A_UMLAUT "dchen " U_UMLAUT "ber {grun} {Strase} {" RU_PRIVET "}", "",
                    "a text against an 8-bit dictionary");
        spx_close(h);
    }

    k = spx_open(s_koi8r_aff, s_koi8r_dic);
    CHECK(k > 0 && text_is(spx_encoding(k), "KOI8-R"), "a dictionary in KOI8-R opens");
    if (k) {
        CHECK(spx_check(k, RU_PRIVET) == 1 && spx_check(k, RU_MIR) == 1, "Russian words");
        CHECK(spx_check(k, RU_PRIVET_CAP) == 1 && spx_check(k, RU_PRIVET_CAPS) == 1, "in capitals");
        CHECK(spx_check(k, RU_PREVET) == 0, "and misspelled");
        t = spx_suggest(k, RU_PREVET);
        CHECK(has_line(t, RU_PRIVET), "a Russian suggestion: \"%s\"", t);
        CHECK(spx_check(k, "Stra" SHARP_S "e") == 0, "a letter KOI8-R does not have");
        expect_text(k, RU_PRIVET " {" RU_PREVET "} " RU_MIR " {hello}", "", "a Russian text");
        spx_close(k);
    }
}

/* The same letters written in more ways than one: what a person typed is
 * found whichever way the dictionary has it. */
static void test_accents(void)
{
    static const char *const k_hoi[] = { "h" VI_O "i", "h" VI_O_WINDOWS "i", "h" VI_O_DOT "i", "h" VI_O_APART "i", "h" VI_O_UPSIDE "i" };
    const char *t;
    int h, i, right;

    h = spx_open(s_composed_aff, s_composed_dic);
    CHECK(h > 0, "a dictionary in the usual way opens");
    if (h) {
        for (right = 0, i = 0; i < 5; i++) right += spx_check(h, k_hoi[i]) == 1;
        CHECK(right == 5, "a letter with two accents, typed in any of five ways (%d)", right);
        CHECK(spx_check(h, "H" "\xE1\xBB\x98" "I") == 1 && spx_check(h, "HO" CIRCUMFLEX DOT_BELOW "I") == 1, "and in capitals");
        CHECK(spx_check(h, "h" VI_O DOT_BELOW "i") == 0 && spx_check(h, "h" VI_O_WINDOWS DOT_BELOW "i") == 0 && spx_check(h, "ho" CIRCUMFLEX "i") == 0 &&
              spx_check(h, "ho" DIAERESIS DOT_BELOW "i") == 0, "an accent more, one less or another one is wrong");
        expect_text(h, "h" VI_O_WINDOWS "i {h" VI_O_WINDOWS "t} h" VI_O "i {hoi}, h" VI_O_UPSIDE "i. {h" VI_O_DOT DOT_BELOW "i}", "W",
                    "a text typed on Windows' keyboard");
        CHECK(has_line(spx_suggest(h, "h" VI_O_WINDOWS "it"), "h" VI_O "i"), "a suggestion for a word typed so: \"%s\"", spx_suggest(h, "h" VI_O_WINDOWS "it"));
        expect_text(h, VI_O_UPSIDE " {" VI_O_UPSIDE VI_O "} " NE_KA NE_NUKTA, "W", "one letter is one letter however it is typed");
        CHECK(spx_check(h, EL_KAL EL_A) == 1 && spx_check(h, EL_KAL EL_A_OXIA) == 1 && spx_check(h, EL_KAL EL_A_APART) == 1 && spx_check(h, EL_KAL "\xCE\xB1") == 0,
              "the accent of ancient Greek in a dictionary of today's");
        CHECK(spx_check(h, ANGSTROM "ngstr" "\xC3\xB6" "m") == 1 && spx_check(h, "A" RING "ngstro" DIAERESIS "m") == 1, "and the sign of a unit for its letter");
        /* Typed as two characters the accent is ignored, as the .aff says;
         * typed as one it is a letter this dictionary does not have there. */
        CHECK(spx_check(h, "cafe" ACUTE) == 1 && spx_check(h, "caf" E_ACUTE) == 0, "a mark that is ignored does not come off its letter");
        CHECK(spx_add_dictionary(h, s_apart_dic) == 1 && spx_check(h, "caf" E_ACUTE) == 1 && spx_check(h, "h" VI_O "i") == 1,
              "until a word list is added that writes it so");
        t = spx_suggest(h, "h" VI_O_WINDOWS "it");
        CHECK(has_line(t, "h" VI_O "i"), "which does not change the way a suggestion is asked for: \"%s\"", t);
        /* A second mark above the letter stands on the first, so the two
         * are another text the other way round, and only the first can join. */
        CHECK(spx_add_word(h, "t" "\xC3\xB4" RING "t") == 1 && spx_check(h, "to" CIRCUMFLEX RING "t") == 1 && spx_check(h, "to" RING CIRCUMFLEX "t") == 0,
              "two marks that Unicode does not let change places");
        spx_close(h);
    }

    h = spx_open(s_apart_aff, s_apart_dic);
    CHECK(h > 0, "a dictionary that writes every accent apart opens");
    if (h) {
        for (right = 0, i = 0; i < 5; i++) right += spx_check(h, k_hoi[i]) == 1;
        CHECK(right == 5, "its word typed in any of five ways (%d)", right);
        CHECK(spx_check(h, "caf" E_ACUTE) == 1 && spx_check(h, "pur" E_ACUTE) == 1 && spx_check(h, "purre" ACUTE) == 0 && spx_check(h, "cafe") == 0,
              "and one with an ending");
        t = spx_suggest(h, "caff" E_ACUTE);
        CHECK(has_line(t, "cafe" ACUTE), "a suggestion is as the dictionary has it: \"%s\"", t);
        t = spx_suggest(h, "h" VI_O);
        CHECK(has_line(t, "h" VI_O_APART "i"), "and is asked for in its way, or it would have none: \"%s\"", t);
        CHECK(spx_add_word(h, "r" E_ACUTE "sum" E_ACUTE) == 1 && spx_check(h, "re" ACUTE "sum" E_ACUTE) == 1 && spx_check(h, "resume") == 0 &&
              spx_remove_word(h, "caf" E_ACUTE) == 1 && spx_check(h, "cafe" ACUTE) == 0, "a word added or removed in one way is so in all");
        spx_close(h);
    }

    h = spx_open(s_curly_aff, s_joined_dic);
    CHECK(h > 0, "a dictionary of letters NFC does not leave opens");
    if (h) {
        CHECK(spx_check(h, BN_BA BN_R BN_I) == 1 && spx_check(h, BN_BA BN_R_TWO BN_I) == 1 && spx_check(h, BN_BA "\xE0\xA6\xA1" BN_I) == 0,
              "a letter Unicode's NFC always keeps in two");
        CHECK(spx_check(h, EL_GNO EL_U_OXIA EL_S) == 1 && spx_check(h, EL_GNO EL_U EL_S) == 1 && spx_check(h, EL_GNO "\xCF\x85" ACUTE EL_S) == 1,
              "and one it has another copy of");
        t = spx_suggest(h, BN_BA BN_R_TWO BN_R_TWO BN_I);
        CHECK(text_is(t, BN_BA BN_R BN_I), "a suggestion is asked for as the dictionary writes: \"%s\"", t);
        spx_close(h);
    }

    h = spx_open(s_curly_aff, s_split_dic);
    CHECK(h > 0, "a dictionary that has that letter as NFC leaves it opens");
    if (h) {
        CHECK(spx_check(h, BN_BA BN_R BN_I) == 1 && spx_check(h, BN_BA BN_R_TWO BN_I) == 1 && spx_check(h, BN_I BN_R_TWO BN_BA) == 1, "its words, typed either way");
        t = spx_suggest(h, BN_BA BN_R BN_R BN_I);
        CHECK(has_line(t, BN_BA BN_R_TWO BN_I), "a suggestion, asked for as most of them are written: \"%s\"", t);
        spx_close(h);
    }

    h = spx_open(s_curly_aff, s_few_dic);
    CHECK(h > 0, "a dictionary with one word of another way opens");
    if (h) {
        CHECK(spx_check(h, EL_GNO EL_U EL_S) == 1 && spx_check(h, EL_GNO EL_U_OXIA EL_S) == 1, "that word is found");
        CHECK(spx_check(h, EL_KAL EL_A) == 1 && spx_check(h, EL_KAL EL_A_OXIA) == 1, "and so are the others");
        t = spx_suggest(h, EL_KAL EL_A_OXIA "\xCE\xB1");
        CHECK(has_line(t, EL_KAL EL_A), "which are most of it, so a suggestion is asked for in their way: \"%s\"", t);
        spx_close(h);
    }
}

/* A dictionary whose files are named in three alphabets: on Windows this
 * is the path Hunspell would open in the system code page and not find. */
/* The marks of one letter. Unicode gives each mark a place, by number: two
 * in different places are the same text either way round, two in the same
 * place are not. Said here a second time for the marks of U+0300 to U+036F
 * (Unicode never changes a mark's number), each beside a dot below the
 * letter (220) and an accent above it (230). */
static void test_mark_orders(void)
{
    static const struct { uint32_t last; int order; } marks[] = {
        { 0x0314, 230 }, { 0x0315, 232 }, { 0x0319, 220 }, { 0x031A, 232 }, { 0x031B, 216 }, { 0x0320, 220 }, { 0x0322, 202 },
        { 0x0326, 220 }, { 0x0328, 202 }, { 0x0333, 220 }, { 0x0338, 1 }, { 0x033C, 220 }, { 0x0344, 230 }, { 0x0345, 240 },
        { 0x0346, 230 }, { 0x0349, 220 }, { 0x034C, 230 }, { 0x034E, 220 }, { 0x034F, 0 }, { 0x0352, 230 }, { 0x0356, 220 },
        { 0x0357, 230 }, { 0x0358, 232 }, { 0x035A, 220 }, { 0x035B, 230 }, { 0x035C, 233 }, { 0x035E, 234 }, { 0x035F, 233 },
        { 0x0361, 234 }, { 0x0362, 233 }, { 0x036F, 230 },
    };
    static const struct { const char *mark; int order; } beside[] = { { DOT_BELOW, 220 }, { ACUTE, 230 } };
    int h = spx_open(s_plain_aff, s_plain_dic);
    uint32_t cp = 0x0300;
    size_t k, b;
    if (!h) return;
    for (k = 0; k < sizeof marks / sizeof marks[0]; k++) {
        for (; cp <= marks[k].last; cp++) {
            char mark[8], one[32], two[32];
            mark[put_point(mark, cp)] = 0;
            for (b = 0; b < 2; b++) {
                int same = marks[k].order != 0 && marks[k].order != beside[b].order;
                if (cp == 0x0341 && beside[b].order == 230) same = 1;   /* a second copy of that very accent */
                snprintf(one, sizeof one, "to%s%st", mark, beside[b].mark);
                snprintf(two, sizeof two, "to%s%st", beside[b].mark, mark);
                if (strcmp(one, two) == 0) continue;
                CHECK(spx_add_word(h, one) == 1 && spx_check(h, one) == 1 && spx_check(h, two) == same,
                      "U+%04X beside a mark of order %d: the other way round it is %s", (unsigned)cp, beside[b].order,
                      same ? "the same word" : "another word");
            }
        }
    }
    CHECK(cp == 0x0370, "every mark of the block was asked");
    /* and one in three characters: alpha, the iota below it, the accent above */
    CHECK(spx_add_word(h, "\xE1\xBE\xB4") == 1 && spx_check(h, "\xCE\xB1\xCD\x85" ACUTE) == 1 && spx_check(h, "\xCE\xB1" ACUTE "\xCD\x85") == 1 &&
          spx_check(h, "\xE1\xBE\xB3" ACUTE) == 1, "a letter under an accent and over an iota, typed in any order");
    spx_close(h);
}

static void test_paths(void)
{
    const char *aff = write_text("caf" E_ACUTE "-" RU_MIR "-" NIHONGO ".aff", k_plain_aff);
    const char *dic = write_text("caf" E_ACUTE "-" RU_MIR "-" NIHONGO ".dic", k_plain_dic);
    int h;
    CHECK(aff && dic, "files with names in three alphabets are written");
    if (!aff || !dic) return;
    h = spx_open(aff, dic);
    CHECK(h > 0, "they open");
    /* Hunspell cannot fail to open: only a word it knows proves the files were read */
    CHECK(spx_check(h, "hello") == 1 && spx_check(h, "jumping") == 1 && spx_check(h, "helo") == 0, "and their words and rules were read");
    CHECK(spx_add_dictionary(h, dic) == 1, "the same path as a second word list");
    spx_close(h);
}

/* The size limit of a dictionary file: an .aff one byte past it is refused
 * by its size, before Hunspell reads a byte of it. The file is a real
 * .aff, a gap of 256 MB and one byte. Where the file system keeps a gap as
 * a hole (Linux, macOS, and node's on either) it costs no disk and no
 * time; on Windows the gap is written out, which takes a second or two.
 * Not on Android, whose test folder is on a small partition: there the
 * output says the limit was not tested. */
static void test_file_size(void)
{
#if defined(__ANDROID__)
    printf("NOTE: the file size limit was not tested (no room for a 256 MB file on the device)\n");
#else
    const char *big = write_text("big.aff", k_plain_aff);
    FILE *f;
    int h, grown = 0;
    CHECK(big != NULL, "a file to grow is written");
    if (!big) return;
    f = open_utf8(big, "r+b");
    if (f) {
        grown = fseek(f, (long)(256u << 20), SEEK_SET) == 0 && fputc('\n', f) != EOF;
        grown = (fclose(f) == 0) && grown;
    }
    CHECK(grown, "it is grown to one byte past 256 MB");
    if (!grown) return;
    h = spx_open(big, s_plain_dic);
    CHECK(h == 0 && error_has("too large") && error_has("big.aff"),
          "an .aff past the limit is refused by its size: \"%s\"", spx_last_error());
    if (h > 0) spx_close(h);
#endif
}

static void test_catalog(void)
{
    const char *list = spx_dictionary_list(), *url;
    static unsigned char zeros[70000];
    char newest[41];
    int lines = count_lines(list), bytes;
    CHECK(lines >= 80 && has_line(list, "en") && has_line(list, "de") && has_line(list, "fr") && has_line(list, "en-GB"),
          "the catalog lists its dictionaries (%d)", lines);
    CHECK(has_line(list, "hyw") && !has_line(list, "hy"), "Western Armenian is there, and Armenian is not");
    CHECK(spx_text_length(list) == (int)strlen(list), "the list's length");
    CHECK(text_is(spx_dictionary_name("en"), "English") && text_is(spx_dictionary_name("en-GB"), "English (United Kingdom)"), "names");
    CHECK(text_is(spx_dictionary_name("EN_gb"), "English (United Kingdom)"), "a tag in any case, with _ for -");
    CHECK(text_is(spx_dictionary_license("en"), "(MIT AND BSD)") && text_is(spx_dictionary_license("fr"), "MPL-2.0"), "licenses");
    CHECK(text_is(spx_dictionary_name("xx"), "") && error_has("no dictionary tagged \"xx\""), "a tag that is not in the catalog");
    CHECK(text_is(spx_dictionary_license(NULL), "") && text_is(spx_dictionary_name(""), ""), "no tag");

    url = spx_dictionary_url("en", "aff");
    CHECK(strncmp(url, "https://raw.githubusercontent.com/wooorm/dictionaries/", 54) == 0 &&
          strlen(url) == 54 + 40 + strlen("/dictionaries/en/index.aff") && strcmp(url + 54 + 40, "/dictionaries/en/index.aff") == 0,
          "an address names a commit, not a branch: \"%s\"", url);
    snprintf(newest, sizeof newest, "%.40s", url + 54);
    CHECK(strstr(spx_dictionary_url("de", "dic"), "/dictionaries/de/index.dic") != NULL, "the .dic");
    CHECK(strstr(spx_dictionary_url("fr", "license"), "/dictionaries/fr/license") != NULL, "the license");
    CHECK(strstr(spx_dictionary_url("fr", "license"), newest) != NULL, "at the same commit");
    /* One dictionary has a mistake in its .aff there, and is taken from an
     * older commit; another has it at every commit, and is not here at all. */
    url = spx_dictionary_url("en-ZA", "aff");
    CHECK(strlen(url) == 54 + 40 + strlen("/dictionaries/en-ZA/index.aff") && strcmp(url + 54 + 40, "/dictionaries/en-ZA/index.aff") == 0 &&
          strstr(url, newest) == NULL, "a dictionary of an older commit: \"%s\"", url);
    CHECK(text_is(spx_dictionary_url("hy", "aff"), "") && error_has("no dictionary tagged \"hy\""),
          "a dictionary Hunspell cannot read whole");
    CHECK(text_is(spx_dictionary_url("en", "exe"), "") && error_has("a part is"), "a part that is none");
    CHECK(text_is(spx_dictionary_url("en", NULL), "") && text_is(spx_dictionary_url(NULL, "aff"), ""), "no part, no tag");
    /* two dictionaries carry no license file where they come from */
    CHECK(text_is(spx_dictionary_url("et", "license"), "") && error_has("no license file"), "a license file that does not exist");
    CHECK(spx_dictionary_bytes("et", "license") == 0 && text_is(spx_dictionary_license("et"), "LGPL-2.1"), "its license is still named");
    CHECK(spx_dictionary_verify("et", "license", "", 0) == -1, "and there is nothing to verify");

    bytes = spx_dictionary_bytes("en", "license");
    CHECK(spx_dictionary_bytes("en", "aff") > 1000 && spx_dictionary_bytes("en", "dic") > 100000 && bytes > 100 && bytes < 70000, "sizes");
    CHECK(spx_dictionary_bytes("xx", "aff") == -1 && spx_dictionary_bytes("en", "txt") == -1 && spx_dictionary_bytes(NULL, NULL) == -1, "no size");

    CHECK(spx_dictionary_verify("xx", "aff", "x", 1) == -1 && spx_dictionary_verify("en", "zip", "x", 1) == -1, "nothing to verify against");
    CHECK(spx_dictionary_verify("en", "license", zeros, bytes - 1) == 0 && error_has("bytes"), "a download of the wrong size");
    CHECK(spx_dictionary_verify("en", "license", zeros, bytes) == 0 && error_has("SHA-256"), "the right size and the wrong bytes");
    CHECK(spx_dictionary_verify("en", "license", NULL, bytes) == 0 && error_has("no data") && spx_dictionary_verify("en", "license", zeros, -1) == 0 && error_has("no data"), "no data");
    CHECK(spx_dictionary_verify("en", "license", NULL, 0) == 0 && error_has("the file is 0 bytes") && spx_dictionary_verify("en", "license", zeros, 0) == 0 && error_has("the file is 0 bytes"),
          "a download of nothing");
}

static void test_digests(void)
{
    char *million = (char *)malloc(1000000);
    CHECK(spx_data_matches("", 0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 1, "SHA-256 of nothing");
    CHECK(spx_data_matches(NULL, 0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 1, "of no data of no length");
    CHECK(spx_data_matches("abc", 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 1, "of abc");
    CHECK(spx_data_matches("abc", 3, "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD") == 1, "a digest in capitals");
    CHECK(spx_data_matches("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56,
                           "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 1, "of 56 bytes, which pad into a second block");
    if (million) {
        /* on either side of where the padding needs a second block, and of a block's end */
        static const struct { int n; const char *digest; } k_edges[] = {
            { 55, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318" },
            { 63, "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34" },
            { 64, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb" },
            { 119, "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb" },
            { 120, "2f3d335432c70b580af0e8e1b3674a7c020d683aa5f73aaaedfdc55af904c21c" },
        };
        size_t k;
        memset(million, 'a', 1000000);
        for (k = 0; k < sizeof k_edges / sizeof k_edges[0]; k++)
            CHECK(spx_data_matches(million, k_edges[k].n, k_edges[k].digest) == 1, "of %d bytes", k_edges[k].n);
        CHECK(spx_data_matches(million, 1000000, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 1, "of a million bytes");
        CHECK(spx_data_matches(million, 999999, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0, "one byte short");
        free(million);
    }
    CHECK(spx_data_matches("abd", 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0 && !spx_last_error()[0],
          "other data: no match, and no error");
    CHECK(spx_data_matches("abc", 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015a") == -1 && error_has("64 hex digits"), "a digest one digit short");
    CHECK(spx_data_matches("abc", 3, "ga7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == -1, "a digest that is not hex");
    CHECK(spx_data_matches("abc", 3, NULL) == -1 && spx_data_matches("abc", 3, "") == -1, "no digest");
    CHECK(spx_data_matches(NULL, 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == -1 &&
          spx_data_matches("abc", -1, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == -1, "no data");
}

/* The real English dictionary, where one was downloaded: verified against
 * the catalog as a stack would, opened, and asked. 1 when it ran. */
static int test_real_dictionary(void)
{
    const char *folder = getenv("SPELLXT_TEST_DICTIONARIES");
    const char *require = getenv("SPELLXT_REQUIRE_DICTIONARIES");
    static char aff[1200], dic[1200], lic[1200];
    unsigned char *data;
    const char *t;
    int n, h;
    if (!folder || !folder[0]) {
        if (require && require[0] == '1') CHECK(0, "SPELLXT_REQUIRE_DICTIONARIES is set and SPELLXT_TEST_DICTIONARIES is not");
        return 0;
    }
    snprintf(aff, sizeof aff, "%s/en/index.aff", folder);
    snprintf(dic, sizeof dic, "%s/en/index.dic", folder);
    snprintf(lic, sizeof lic, "%s/en/license", folder);

    data = read_file(aff, &n);
    CHECK(data && spx_dictionary_verify("en", "aff", data, n) == 1, "the downloaded .aff is the catalog's");
    if (data && n > 10) {
        data[n / 2] ^= 1;
        CHECK(spx_dictionary_verify("en", "aff", data, n) == 0 && error_has("SHA-256"), "and with one bit changed it is not");
    }
    free(data);
    data = read_file(dic, &n);
    CHECK(data && spx_dictionary_verify("en", "dic", data, n) == 1, "the downloaded .dic is the catalog's");
    CHECK(data && spx_dictionary_verify("en", "aff", data, n) == 0, "and is not the .aff");
    free(data);
    data = read_file(lic, &n);
    CHECK(data && spx_dictionary_verify("en", "license", data, n) == 1, "the downloaded license is the catalog's");
    free(data);

    h = spx_open(aff, dic);
    CHECK(h > 0 && text_is(spx_encoding(h), "UTF-8"), "the English dictionary opens");
    if (!h) return 1;
    CHECK(spx_check(h, "hello") == 1 && spx_check(h, "spelling") == 1 && spx_check(h, "dictionaries") == 1 &&
          spx_check(h, "color") == 1 && spx_check(h, "don't") == 1 && spx_check(h, "don" QUOTE_CLOSE "t") == 1,
          "English words");
    CHECK(spx_check(h, "recieve") == 0 && spx_check(h, "wrold") == 0 && spx_check(h, "colour") == 0, "and words that are not (it is American)");
    t = spx_suggest(h, "recieve");
    CHECK(strncmp(t, "receive", 7) == 0, "its first suggestion for recieve: \"%s\"", t);
    CHECK(has_line(spx_stem(h, "dictionaries"), "dictionary"), "a stem");
    expect_text(h, "The quick brown fox {jumpd} over the lazy dog, and it's a well-{knwon} fact: {recieve} the 3rd.",
                "", "a line of English");
    expect_text(h, "It" QUOTE_CLOSE "s a {tset} " DASH " " GRIN " {agian}\nthe {wrold} is {closd}", "W",
                "two lines of English with typographic marks");
    spx_close(h);
    return 1;
}

int main(void)
{
    const char *tmp = getenv("TMPDIR");
    int i, real;
    /* A crash or a leak report must not lose the lines before it: with the
     * output going to a file or a pipe (CI), stdio would hold them back. */
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!tmp || !tmp[0]) tmp = getenv("TEMP");
    snprintf(s_dir, sizeof s_dir, "%s", (tmp && tmp[0]) ? tmp : ".");

    s_plain_aff = write_text("plain.aff", k_plain_aff);
    s_plain_dic = write_text("plain.dic", k_plain_dic);
    {
        static char nobreak[sizeof k_plain_aff + sizeof k_nobreak_extra];
        snprintf(nobreak, sizeof nobreak, "%s%s", k_plain_aff, k_nobreak_extra);
        s_nobreak_aff = write_text("nobreak.aff", nobreak);
    }
    s_extra_dic = write_text("extra.dic", k_extra_dic);
    s_latin1_aff = write_text("latin1.aff", k_latin1_aff);
    s_latin1_dic = write_text("latin1.dic", k_latin1_dic);
    s_koi8r_aff = write_text("koi8r.aff", k_koi8r_aff);
    s_koi8r_dic = write_text("koi8r.dic", k_koi8r_dic);
    s_ways_aff = write_text("ways.aff", k_ways_aff);
    s_ways_dic = write_text("ways.dic", k_ways_dic);
    s_curly_aff = write_text("curly.aff", k_curly_aff);
    s_curly_dic = write_text("curly.dic", k_curly_dic);
    s_breton_dic = write_text("breton.dic", k_breton_dic);
    s_mixed_dic = write_text("mixed.dic", k_mixed_dic);
    s_both_dic = write_text("both.dic", k_both_dic);
    s_cp1251_aff = write_text("cp1251.aff", k_cp1251_aff);
    s_cp1251_dic = write_text("cp1251.dic", k_cp1251_dic);
    s_bare_aff = write_text("bare.aff", k_bare_aff);
    s_bare_dic = write_text("bare.dic", k_bare_dic);
    s_endings_aff = write_text("endings.aff", k_endings_aff);
    s_endings_dic = write_text("endings.dic", k_endings_dic);
    s_composed_aff = write_text("composed.aff", k_composed_aff);
    s_composed_dic = write_text("composed.dic", k_composed_dic);
    s_apart_aff = write_text("apart.aff", k_apart_aff);
    s_apart_dic = write_text("apart.dic", k_apart_dic);
    s_joined_dic = write_text("joined.dic", k_joined_dic);
    s_few_dic = write_text("few.dic", k_few_dic);
    s_split_dic = write_text("split.dic", k_split_dic);
    if (!s_plain_aff || !s_plain_dic || !s_nobreak_aff || !s_extra_dic || !s_latin1_aff || !s_latin1_dic ||
        !s_koi8r_aff || !s_koi8r_dic || !s_ways_aff || !s_ways_dic || !s_curly_aff || !s_curly_dic ||
        !s_breton_dic || !s_mixed_dic || !s_both_dic || !s_cp1251_aff || !s_cp1251_dic || !s_bare_aff || !s_bare_dic || !s_endings_aff || !s_endings_dic ||
        !s_composed_aff || !s_composed_dic || !s_apart_aff || !s_apart_dic || !s_joined_dic || !s_few_dic || !s_split_dic) {
        printf("spellxt smoke: cannot write its dictionaries in %s\n", s_dir);
        return 1;
    }

    test_library();
    test_open_refusals();
    test_handles();
    test_words();
    test_options();
    test_texts();
    test_ways();
    test_units_and_chars();
    test_jobs();
    test_many();
    test_encodings();
    test_accents();
    test_mark_orders();
    test_paths();
    test_file_size();
    test_catalog();
    test_digests();
    real = test_real_dictionary();
    CHECK(spx_open_count() == 0, "nothing is left open (%d)", spx_open_count());

    for (i = 0; i < s_file_count; i++) remove_utf8(s_files[i]);
    if (!real) printf("NOTE: no real dictionary was tested (SPELLXT_TEST_DICTIONARIES names no folder)\n");
    printf("spellxt smoke: %d checks, %d failed (%s)\n", s_checks, s_failed, spx_library_version());
    return s_failed == 0 ? 0 : 1;
}
