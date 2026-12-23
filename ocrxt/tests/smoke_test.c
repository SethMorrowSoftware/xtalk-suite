/*
 * smoke_test.c - every export of src/ocr_shim.cpp, driven through the
 * Tesseract built into the library, the way the binding calls them.
 *
 * What is held, OFFLINE (no language data):
 *   - the library: ABI, version (Tesseract's and Leptonica's numbers), the
 *     error text and its measure;
 *   - every call on a handle that is not an engine refused with a reason;
 *   - an engine refused for a folder with no data, naming what it holds.
 * And with English data (OCRXT_TEST_TESSDATA names the folder that holds
 * eng.traineddata, docs/building.md), the rest:
 *   - the languages a folder holds and an engine loaded; parameters set,
 *     read and refused; page modes;
 *   - pictures: a PNG file, a JPEG file, a PNG's bytes, and one picture in
 *     every pixel format ocx_set_image takes, each READ back as its words;
 *     sizes and byte counts that disagree refused; a file that is not a
 *     picture refused with Leptonica's reason;
 *   - results: text, words with confidences and boxes at every level, hOCR,
 *     TSV, ALTO, the mean confidence, a rectangle read alone;
 *   - recognition in the background: started, stepped to its end with its
 *     progress, the engine busy meanwhile, one cancelled;
 *   - a searchable PDF of two pages, its file checked;
 *   - closing, close-all, a closed handle staying dead.
 * Without the data the second part is skipped and the run says so on a
 * line of its own (XTALK_TEST_PARTIAL, which the Android runner repeats);
 * with OCRXT_REQUIRE_TESSDATA=1 that is a failure instead.
 *
 * Prints one line a failure and a last line "ocrxt smoke: N passed, M
 * failed"; exits with the number of failures. Runs in its working
 * directory (the build folder under ctest), where it writes its files.
 */
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fixture_bits.h"

#ifndef OCRXT_FIXTURES
    #define OCRXT_FIXTURES "fixtures"
#endif

/* >>> BEGIN DECLARATIONS (generated: tools/check-smoke-coverage.py --write) >>> */
int ocx_abi_version(void);
const char *ocx_library_version(void);
const char *ocx_last_error(void);
int ocx_text_length(const char *text);
const char *ocx_available_languages(const char *folder);
const char *ocx_language_url(const char *language, int kind);
int ocx_open(const char *folder, const char *languages, const char *options);
void ocx_close(int engine);
int ocx_close_all(void);
int ocx_open_count(void);
int ocx_is_open(int engine);
const char *ocx_languages(int engine);
int ocx_set_variable(int engine, const char *name, const char *value);
const char *ocx_get_variable(int engine, const char *name);
int ocx_set_page_mode(int engine, int mode);
int ocx_page_mode(int engine);
int ocx_set_image(int engine, const unsigned char *bytes, int length, int width, int height, int format);
int ocx_set_image_file(int engine, const char *path);
int ocx_set_image_bytes(int engine, const unsigned char *bytes, int length);
int ocx_image_width(int engine);
int ocx_image_height(int engine);
int ocx_set_resolution(int engine, int ppi);
int ocx_set_rectangle(int engine, int left, int top, int width, int height);
int ocx_recognize(int engine);
int ocx_recognize_start(int engine);
int ocx_recognize_step(int engine, int ms);
int ocx_recognize_progress(int engine);
void ocx_recognize_cancel(int engine);
const char *ocx_text(int engine);
const char *ocx_hocr(int engine, int page);
const char *ocx_tsv(int engine, int page);
const char *ocx_alto(int engine, int page);
int ocx_mean_confidence(int engine);
const char *ocx_items(int engine, int level);
int ocx_pdf_begin(int engine, const char *path, const char *title, int textonly);
int ocx_pdf_add_page(int engine);
int ocx_pdf_end(int engine);
/* <<< END DECLARATIONS <<< */

static int g_pass, g_fail;

static void check(const char *name, int ok, const char *detail)
{
    if (ok) {
        g_pass++;
    } else {
        g_fail++;
        printf("FAIL %s - %s\n", name, detail ? detail : "");
    }
}

/* A copy of a text result, since the next call overwrites the shim's. */
static char *dup(const char *s)
{
    size_t n = strlen(s ? s : "");
    char *d = (char *)malloc(n + 1);
    if (!d) {
        printf("out of memory\n");
        exit(99);
    }
    memcpy(d, s ? s : "", n + 1);
    return d;
}

static int has(const char *text, const char *part)
{
    return text && strstr(text, part) != NULL;
}

static int count_lines(const char *text)
{
    int n = 0;
    if (!text || !*text)
        return 0;
    n = 1;
    for (; *text; text++) {
        if (*text == '\n')
            n++;
    }
    return n;
}

static unsigned char *read_file(const char *path, long *length)
{
    FILE *f = fopen(path, "rb");
    unsigned char *b;
    long n;
    *length = 0;
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = (unsigned char *)malloc((size_t)(n > 0 ? n : 1));
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        b = NULL;
    }
    fclose(f);
    if (b)
        *length = n;
    return b;
}

/* ---------------------------------------------------------------------
 * Offline
 * ------------------------------------------------------------------- */
static void test_library(void)
{
    char *v = dup(ocx_library_version());
    check("ABI 1", ocx_abi_version() == 1, "");
    check("the version names the shim, Tesseract and Leptonica",
          has(v, "ocrxt ABI 1; tesseract 5.") && has(v, "; leptonica 1."), v);
    check("the version's length", ocx_text_length(ocx_library_version()) == (int)strlen(v), "");
    check("the length of nothing", ocx_text_length(NULL) == 0, "");
    free(v);
    check("a fast language's address, at its pinned commit",
          strcmp(ocx_language_url("eng", 0), "https://raw.githubusercontent.com/tesseract-ocr/"
                 "tessdata_fast/87416418657359cb625c412a48b6e1d6d41c29bd/eng.traineddata") == 0, ocx_language_url("eng", 0));
    check("a best language's address, at its pinned commit",
          strcmp(ocx_language_url("chi_sim", 1), "https://raw.githubusercontent.com/tesseract-ocr/"
                 "tessdata_best/e12c65a915945e4c28e237a9b52bc4a8f39a0cec/chi_sim.traineddata") == 0, ocx_language_url("chi_sim", 1));
    check("a code that climbs out refused", *ocx_language_url("../eng", 0) == 0 &&
          has(ocx_last_error(), "letters"), ocx_last_error());
    check("a code with a slash refused", *ocx_language_url("a/b", 0) == 0, "");
    check("no code refused", *ocx_language_url(NULL, 0) == 0 && *ocx_language_url("", 1) == 0, "");
    check("a kind that is neither refused", *ocx_language_url("eng", 2) == 0 &&
          has(ocx_last_error(), "kind"), ocx_last_error());
}

static void test_refusals(void)
{
    /* A handle of the right shape that was never opened, and junk. */
    int ghost = (1 << 28) | (1 << 16) | 7;
    int handles[3] = {0, -5, ghost};
    int i;
    for (i = 0; i < 3; i++) {
        int h = handles[i];
        check("not an engine: languages", *ocx_languages(h) == 0 &&
              has(ocx_last_error(), "not an open engine"), ocx_last_error());
        check("not an engine: set_variable", ocx_set_variable(h, "a", "b") == 0, "");
        check("not an engine: get_variable", *ocx_get_variable(h, "a") == 0, "");
        check("not an engine: set_page_mode", ocx_set_page_mode(h, 3) == 0, "");
        check("not an engine: page_mode", ocx_page_mode(h) == -1, "");
        check("not an engine: set_image", ocx_set_image(h, fixture_bits, 4, 1, 1, 0) == 0, "");
        check("not an engine: set_image_file", ocx_set_image_file(h, "x.png") == 0, "");
        check("not an engine: set_image_bytes", ocx_set_image_bytes(h, fixture_bits, 8) == 0, "");
        check("not an engine: image size", ocx_image_width(h) == 0 && ocx_image_height(h) == 0, "");
        check("not an engine: set_resolution", ocx_set_resolution(h, 300) == 0, "");
        check("not an engine: set_rectangle", ocx_set_rectangle(h, 0, 0, 1, 1) == 0, "");
        check("not an engine: recognize", ocx_recognize(h) == 0, "");
        check("not an engine: recognize_start", ocx_recognize_start(h) == 0, "");
        check("not an engine: recognize_step", ocx_recognize_step(h, 0) == -1, "");
        check("not an engine: recognize_progress", ocx_recognize_progress(h) == -1, "");
        ocx_recognize_cancel(h);
        check("not an engine: text", *ocx_text(h) == 0, "");
        check("not an engine: hocr", *ocx_hocr(h, 1) == 0, "");
        check("not an engine: tsv", *ocx_tsv(h, 1) == 0, "");
        check("not an engine: alto", *ocx_alto(h, 1) == 0, "");
        check("not an engine: mean_confidence", ocx_mean_confidence(h) == -1, "");
        check("not an engine: items", *ocx_items(h, 4) == 0, "");
        check("not an engine: pdf_begin", ocx_pdf_begin(h, "x.pdf", "", 0) == 0, "");
        check("not an engine: pdf_add_page", ocx_pdf_add_page(h) == 0, "");
        check("not an engine: pdf_end", ocx_pdf_end(h) == 0, "");
        check("not an engine: is_open", ocx_is_open(h) == 0, "");
        ocx_close(h);
    }
    check("no engines open", ocx_open_count() == 0, "");
    check("close all with none", ocx_close_all() == 0, "");
}

static void test_open_refusals(void)
{
    check("no folder", ocx_open(NULL, "eng", NULL) == 0 && has(ocx_last_error(), "no language folder"),
          ocx_last_error());
    check("a folder with no data", ocx_open("no-such-folder", "eng", "") == 0 &&
          has(ocx_last_error(), "the folder holds none"), ocx_last_error());
    check("an option that is not name=value", ocx_open("no-such-folder", "eng", "oops") == 0 &&
          has(ocx_last_error(), "not name=value"), ocx_last_error());
    check("no folder to list", *ocx_available_languages(NULL) == 0 &&
          has(ocx_last_error(), "no folder"), ocx_last_error());
    check("an empty listing", *ocx_available_languages("no-such-folder") == 0, "");
}

/* ---------------------------------------------------------------------
 * With English data
 * ------------------------------------------------------------------- */

/* The one-bit fixture as pixels of `format`. */
static unsigned char *fixture_pixels(int format, int *length)
{
    static const int size[4] = {4, 1, 3, 4};
    int bpp = size[format], x, y;
    unsigned char *p = (unsigned char *)malloc((size_t)FIXTURE_W * FIXTURE_H * bpp);
    if (!p) {
        printf("out of memory\n");
        exit(99);
    }
    for (y = 0; y < FIXTURE_H; y++) {
        for (x = 0; x < FIXTURE_W; x++) {
            int i = y * FIXTURE_W + x;
            int black = (fixture_bits[i / 8] >> (7 - i % 8)) & 1;
            unsigned char v = black ? 0 : 255;
            unsigned char *q = p + (size_t)i * bpp;
            if (format == 0) {
                q[0] = 0; q[1] = v; q[2] = v; q[3] = v;
            } else if (format == 1) {
                q[0] = v;
            } else {
                q[0] = v; q[1] = v; q[2] = v;
                if (format == 3)
                    q[3] = 255;
            }
        }
    }
    *length = FIXTURE_W * FIXTURE_H * bpp;
    return p;
}

static void test_engine(const char *data, int e)
{
    char *t;
    check("the folder lists eng", has(ocx_available_languages(data), "eng"), ocx_available_languages(data));
    check("the engine loaded eng", strcmp(ocx_languages(e), "eng") == 0, ocx_languages(e));
    check("is open", ocx_is_open(e) == 1 && ocx_open_count() == 1, "");
    check("a parameter set", ocx_set_variable(e, "tessedit_char_whitelist", "") == 1, ocx_last_error());
    check("and read", ocx_set_variable(e, "user_defined_dpi", "0") == 1 &&
          strcmp(ocx_get_variable(e, "user_defined_dpi"), "0") == 0, ocx_get_variable(e, "user_defined_dpi"));
    check("an unknown parameter refused", ocx_set_variable(e, "no_such_parameter", "1") == 0 &&
          has(ocx_last_error(), "no parameter"), ocx_last_error());
    check("an unknown parameter unread", *ocx_get_variable(e, "no_such_parameter") == 0 &&
          has(ocx_last_error(), "no parameter"), ocx_last_error());
    check("no parameter named", ocx_set_variable(e, "", "1") == 0, "");
    t = dup(ocx_get_variable(e, "tessedit_pageseg_mode"));
    check("the default page mode", ocx_page_mode(e) == 3 && strcmp(t, "3") == 0, t);
    free(t);
    check("page mode 6", ocx_set_page_mode(e, 6) == 1 && ocx_page_mode(e) == 6, "");
    check("page mode 0 refused", ocx_set_page_mode(e, 0) == 0 && has(ocx_last_error(), "legacy"), "");
    check("page mode 14 refused", ocx_set_page_mode(e, 14) == 0, "");
    check("page mode back to 3", ocx_set_page_mode(e, 3) == 1, "");
    check("no picture yet: text", *ocx_text(e) == 0 && has(ocx_last_error(), "no picture"), ocx_last_error());
    check("no picture yet: recognize", ocx_recognize(e) == 0, "");
    check("no picture yet: start", ocx_recognize_start(e) == 0, "");
    check("no picture yet: rectangle", ocx_set_rectangle(e, 0, 0, 1, 1) == 0, "");
    check("no picture yet: resolution", ocx_set_resolution(e, 300) == 0, "");
    check("no picture yet: progress", ocx_recognize_progress(e) == -1, "");
    check("no picture yet: size", ocx_image_width(e) == 0, "");
}

static void check_receipt(const char *what, const char *text)
{
    char name[160];
    snprintf(name, sizeof name, "%s: the shop", what);
    check(name, has(text, "CORNER CAFE"), text);
    snprintf(name, sizeof name, "%s: an item and its price", what);
    check(name, has(text, "Coffee") && has(text, "3.50"), text);
    snprintf(name, sizeof name, "%s: the total", what);
    check(name, has(text, "TOTAL") && has(text, "5.75"), text);
}

static void test_files(int e)
{
    char path[1024];
    long n = 0;
    unsigned char *png;
    char *t;

    snprintf(path, sizeof path, "%s/receipt.png", OCRXT_FIXTURES);
    check("a PNG file", ocx_set_image_file(e, path) == 1, ocx_last_error());
    check("its size", ocx_image_width(e) == 640 && ocx_image_height(e) == 330, "");
    check("recognized", ocx_recognize(e) == 1, ocx_last_error());
    t = dup(ocx_text(e));
    check_receipt("PNG", t);
    free(t);
    check("the mean confidence", ocx_mean_confidence(e) > 80 && ocx_mean_confidence(e) <= 100, "");

    snprintf(path, sizeof path, "%s/receipt.jpg", OCRXT_FIXTURES);
    check("a JPEG file", ocx_set_image_file(e, path) == 1, ocx_last_error());
    t = dup(ocx_text(e));    /* recognized on first ask */
    check_receipt("JPEG", t);
    free(t);

    snprintf(path, sizeof path, "%s/receipt.png", OCRXT_FIXTURES);
    png = read_file(path, &n);
    check("the PNG's bytes read", png != NULL && n > 100, path);
    if (png) {
        check("a PNG's bytes", ocx_set_image_bytes(e, png, (int)n) == 1, ocx_last_error());
        t = dup(ocx_text(e));
        check_receipt("PNG bytes", t);
        free(t);
        check("half a PNG refused", ocx_set_image_bytes(e, png, (int)n / 2) == 0 &&
              *ocx_last_error() != 0, ocx_last_error());
        free(png);
    }
    check("bytes that are no picture", ocx_set_image_bytes(e, (const unsigned char *)"hello there", 11) == 0 &&
          has(ocx_last_error(), "could not read"), ocx_last_error());
    check("no bytes", ocx_set_image_bytes(e, NULL, 0) == 0, "");
    {
        /* 66 bytes of PNG whose header claims 20000 x 20000 pixels: refused
         * by what the header says, before anything is decoded (decoding is
         * what allocates, and it would end in "could not read") */
        static const unsigned char claim[66] = {
            0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
            0x00, 0x00, 0x4e, 0x20, 0x00, 0x00, 0x4e, 0x20, 0x01, 0x00, 0x00, 0x00, 0x00, 0xcb, 0x0b, 0x7b,
            0x94, 0x00, 0x00, 0x00, 0x09, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x00, 0x00, 0x00, 0x01,
            0x00, 0x01, 0x5e, 0xff, 0x7d, 0xf9, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42,
            0x60, 0x82 };
        FILE *f;
        check("bytes that claim 400 million pixels are refused by their header",
              ocx_set_image_bytes(e, claim, (int)sizeof claim) == 0 &&
              has(ocx_last_error(), "larger than 200 million pixels"), ocx_last_error());
        f = fopen("ocrxt-smoke-claim.png", "wb");
        if (f) {
            fwrite(claim, 1, sizeof claim, f);
            fclose(f);
            check("and so is a file that does",
                  ocx_set_image_file(e, "ocrxt-smoke-claim.png") == 0 &&
                  has(ocx_last_error(), "larger than 200 million pixels"), ocx_last_error());
            remove("ocrxt-smoke-claim.png");
        }
        check("the picture set before is still the engine's", ocx_image_width(e) == 640, "");
    }
    check("a missing file", ocx_set_image_file(e, "no-such-file.png") == 0 &&
          has(ocx_last_error(), "could not read the file"), ocx_last_error());
    check("no file named", ocx_set_image_file(e, "") == 0, "");
}

static void test_pixels(int e)
{
    static const char *names[4] = {"imageData", "gray", "RGB", "RGBA"};
    int format;
    for (format = 0; format < 4; format++) {
        int length;
        unsigned char *p = fixture_pixels(format, &length);
        char name[96], *t;
        snprintf(name, sizeof name, "pixels as %s", names[format]);
        check(name, ocx_set_image(e, p, length, FIXTURE_W, FIXTURE_H, format) == 1, ocx_last_error());
        check("a one-line picture", ocx_set_page_mode(e, 7) == 1, "");
        t = dup(ocx_text(e));
        snprintf(name, sizeof name, "pixels as %s read", names[format]);
        check(name, has(t, "TOTAL") && has(t, "5.75"), t);
        free(t);
        snprintf(name, sizeof name, "pixels as %s: a byte short refused", names[format]);
        check(name, ocx_set_image(e, p, length - 1, FIXTURE_W, FIXTURE_H, format) == 0 &&
              has(ocx_last_error(), "bytes"), ocx_last_error());
        free(p);
    }
    check("format 4 refused", ocx_set_image(e, fixture_bits, 4, 1, 1, 4) == 0 &&
          has(ocx_last_error(), "format"), ocx_last_error());
    check("no size refused", ocx_set_image(e, fixture_bits, 4, 0, 1, 0) == 0, "");
    check("a giant refused", ocx_set_image(e, fixture_bits, 4, 65536, 1, 1) == 0, "");
    check("no bytes refused", ocx_set_image(e, NULL, 4, 1, 1, 0) == 0, "");
    check("page mode back to 3", ocx_set_page_mode(e, 3) == 1, "");
}

/* A confidence is written with a "." whatever the locale says: an engine
 * that leaves the user's locale in place has a decimal comma in half of
 * Europe, where printf writes 87,50. The picture is already set. */
static void test_comma_locale(int e)
{
    static const char *const names[] = { "de_DE.UTF-8", "de_DE.utf8", "de_DE", "fr_FR.UTF-8",
                                         "fr_FR.utf8", "German_Germany.1252", "French_France.1252", NULL };
    const char *set = NULL;
    const char *require = getenv("OCRXT_REQUIRE_COMMA_LOCALE");
    char *plain, *t;
    int i;
    for (i = 0; names[i] && !set; i++)
        if (setlocale(LC_NUMERIC, names[i]) && localeconv()->decimal_point[0] == ',')
            set = names[i];
    setlocale(LC_NUMERIC, "C");
    if (!set) {
        if (require && strcmp(require, "1") == 0)
            check("a decimal-comma locale is installed", 0, "none of de_DE, fr_FR");
        else
            printf("SKIP  the decimal-comma locale check: no such locale is installed\n");
        return;
    }
    plain = dup(ocx_items(e, 4));
    setlocale(LC_NUMERIC, set);
    t = dup(ocx_items(e, 4));
    setlocale(LC_NUMERIC, "C");
    check("words under a decimal comma have no comma in them", strchr(t, ',') == NULL || strchr(plain, ',') != NULL, t);
    check("  ...and are the words of the C locale, byte for byte", strcmp(t, plain) == 0, t);
    free(plain);
    free(t);
}

static void test_results(int e)
{
    char path[1024], *t, *line;
    int level;
    snprintf(path, sizeof path, "%s/receipt.png", OCRXT_FIXTURES);
    check("the receipt again", ocx_set_image_file(e, path) == 1, ocx_last_error());
    check("a resolution", ocx_set_resolution(e, 300) == 1, ocx_last_error());
    check("a resolution out of range", ocx_set_resolution(e, 5) == 0, "");

    t = dup(ocx_items(e, 4));
    check("words, one a line", count_lines(t) >= 10, t);
    check("a word with its confidence and box", has(t, "TOTAL\t"), t);
    line = strstr(t, "TOTAL\t");
    if (line) {
        double conf = 0;
        int l = 0, tp = 0, r = 0, b = 0;
        int got = sscanf(line, "TOTAL\t%lf\t%d\t%d\t%d\t%d", &conf, &l, &tp, &r, &b);
        check("its five numbers", got == 5, line);
        check("its confidence", conf > 50 && conf <= 100, line);
        check("its box, in the fourth line", l >= 0 && l < 100 && tp > 180 && tp < 240 && r > l && b > tp,
              line);
    }
    free(t);
    test_comma_locale(e);
    for (level = 1; level <= 5; level++) {
        char name[64];
        snprintf(name, sizeof name, "items at level %d", level);
        check(name, count_lines(ocx_items(e, level)) >= 1, ocx_last_error());
    }
    check("lines", count_lines(ocx_items(e, 3)) == 5, ocx_items(e, 3));
    check("characters outnumber words", count_lines(ocx_items(e, 5)) > count_lines(ocx_items(e, 4)) * 2, "");
    check("level 0 refused", *ocx_items(e, 0) == 0 && has(ocx_last_error(), "level"), "");
    check("level 6 refused", *ocx_items(e, 6) == 0, "");

    check("hOCR", has(ocx_hocr(e, 1), "ocrx_word") && has(ocx_hocr(e, 1), "CAFE"), "");
    check("hOCR's page number", has(ocx_hocr(e, 3), "page_3"), "");
    check("TSV", has(ocx_tsv(e, 1), "TOTAL") && has(ocx_tsv(e, 1), "\t"), "");
    check("ALTO", has(ocx_alto(e, 1), "<String") && has(ocx_alto(e, 1), "CAFE"), "");

    /* The fourth line alone. */
    check("a rectangle", ocx_set_rectangle(e, 20, 200, 600, 45) == 1, ocx_last_error());
    t = dup(ocx_text(e));
    check("only its line", has(t, "TOTAL") && !has(t, "CAFE") && !has(t, "Coffee"), t);
    free(t);
    check("a rectangle outside", ocx_set_rectangle(e, 700, 0, 10, 10) == 0 &&
          has(ocx_last_error(), "not inside"), "");
    check("the whole picture again", ocx_set_rectangle(e, 0, 0, 0, 0) == 1, "");
    check("all of it", has(ocx_text(e), "CAFE"), "");
}

static void test_background(int e)
{
    char path[1024], *t;
    int r, steps = 0, last = -2, monotone = 1;
    snprintf(path, sizeof path, "%s/receipt.jpg", OCRXT_FIXTURES);
    check("a picture", ocx_set_image_file(e, path) == 1, ocx_last_error());
    check("started", ocx_recognize_start(e) == 1, ocx_last_error());
    check("busy: text", *ocx_text(e) == 0 && has(ocx_last_error(), "busy"), ocx_last_error());
    check("busy: a picture", ocx_set_image_file(e, path) == 0 && has(ocx_last_error(), "busy"), "");
    check("busy: another start", ocx_recognize_start(e) == 0 && has(ocx_last_error(), "busy"), "");
    check("busy: a PDF", ocx_pdf_begin(e, "busy.pdf", "", 0) == 0, "");
    check("busy, yet open", ocx_is_open(e) == 1, "");
    do {
        int p = ocx_recognize_progress(e);
        if (p < last)
            monotone = 0;
        last = p;
        r = ocx_recognize_step(e, 20);
        steps++;
    } while (r == 0 && steps < 3000);
    check("it finished", r == 1, ocx_last_error());
    check("its progress never went back", monotone && last >= 0 && last <= 100, "");
    check("the progress of a finished one", ocx_recognize_progress(e) == 100, "");
    t = dup(ocx_text(e));
    check_receipt("in the background", t);
    free(t);
    check("no second step", ocx_recognize_step(e, 0) == -1 && has(ocx_last_error(), "no recognition"), "");

    check("started again", ocx_recognize_start(e) == 1, ocx_last_error());
    ocx_recognize_cancel(e);
    steps = 0;
    do {
        r = ocx_recognize_step(e, 50);
        steps++;
    } while (r == 0 && steps < 600);
    /* A picture this small can finish before the cancel is seen; either
     * way the engine is free and answers again. */
    check("cancelled or finished", r == -1 || r == 1, "");
    if (r == -1)
        check("the reason", has(ocx_last_error(), "cancel"), ocx_last_error());
    check("free again", ocx_set_image_file(e, path) == 1, ocx_last_error());
    check("and reads", has(ocx_text(e), "TOTAL"), "");
}

static void test_pdf(int e)
{
    char path[1024];
    long n = 0;
    unsigned char *pdf;
    check("a path that is not .pdf", ocx_pdf_begin(e, "out.txt", "", 0) == 0 &&
          has(ocx_last_error(), ".pdf"), "");
    check("no PDF yet: a page", ocx_pdf_add_page(e) == 0 && has(ocx_last_error(), "no PDF"), "");
    check("no PDF yet: end", ocx_pdf_end(e) == 0, "");
    check("a folder that is not there", ocx_pdf_begin(e, "no-such-folder/x.pdf", "", 0) == 0, "");
    check("a PDF begun", ocx_pdf_begin(e, "ocrxt-smoke.pdf", "A receipt", 0) == 1, ocx_last_error());
    check("a second begin refused", ocx_pdf_begin(e, "other.pdf", "", 0) == 0 &&
          has(ocx_last_error(), "already"), "");
    snprintf(path, sizeof path, "%s/receipt.png", OCRXT_FIXTURES);
    check("page 1's picture", ocx_set_image_file(e, path) == 1, "");
    check("page 1", ocx_pdf_add_page(e) == 1, ocx_last_error());
    snprintf(path, sizeof path, "%s/receipt.jpg", OCRXT_FIXTURES);
    check("page 2's picture", ocx_set_image_file(e, path) == 1, "");
    check("page 2", ocx_pdf_add_page(e) == 2, ocx_last_error());
    check("ended", ocx_pdf_end(e) == 1, ocx_last_error());
    pdf = read_file("ocrxt-smoke.pdf", &n);
    check("the file", pdf != NULL && n > 1000, "");
    if (pdf) {
        /* The PDF names its two pages and carries the invisible text's
         * font; the text itself is in compressed streams. */
        char *s = (char *)malloc((size_t)n + 1);
        long i;
        for (i = 0; i < n; i++)
            s[i] = pdf[i] ? (char)pdf[i] : ' ';
        s[n] = 0;
        check("it is a PDF", strncmp(s, "%PDF-", 5) == 0, "");
        check("two pages", has(s, "/Count 2"), "");
        check("its title", has(s, "A receipt") || has(s, "FEFF0041"), "");
        check("the text layer's font", has(s, "GlyphLessFont"), "");
        check("a JPEG picture", has(s, "/DCTDecode"), "");
        free(s);
        free(pdf);
    }
    check("a text-only PDF", ocx_pdf_begin(e, "ocrxt-text.pdf", "", 1) == 1 &&
          ocx_pdf_add_page(e) == 1 && ocx_pdf_end(e) == 1, ocx_last_error());
    pdf = read_file("ocrxt-text.pdf", &n);
    if (pdf) {
        char *s = (char *)malloc((size_t)n + 1);
        long i;
        for (i = 0; i < n; i++)
            s[i] = pdf[i] ? (char)pdf[i] : ' ';
        s[n] = 0;
        check("with no picture in it", !has(s, "/DCTDecode") && !has(s, "/XObject"), "");
        free(s);
        free(pdf);
    }
    check("an unended PDF", ocx_pdf_begin(e, "ocrxt-unended.pdf", "", 0) == 1, ocx_last_error());
}

static void test_close(const char *data, int e)
{
    int a = ocx_open(data, "eng", "");
    check("a second engine", a > 0 && ocx_open_count() == 2, ocx_last_error());
    check("init-only options", ocx_open(data, "eng", "load_system_dawg=0\nload_freq_dawg=0") > 0,
          ocx_last_error());
    check("an unknown language", ocx_open(data, "zzz", "") == 0 && has(ocx_last_error(), "it holds: eng"),
          ocx_last_error());
    ocx_close(e);
    check("closed", ocx_is_open(e) == 0 && *ocx_text(e) == 0, "");
    /* Closing ended the PDF it had begun. */
    {
        long n = 0;
        unsigned char *pdf = read_file("ocrxt-unended.pdf", &n);
        check("an unended PDF is ended on close", pdf != NULL && n > 100, "");
        free(pdf);
    }
    check("a background job closed with its engine",
          ocx_set_image(a, fixture_bits, FIXTURE_W * FIXTURE_H / 8, FIXTURE_W / 8, FIXTURE_H, 1) == 1 &&
          ocx_recognize_start(a) == 1, ocx_last_error());
    ocx_close(a);
    check("and its handle dead", ocx_recognize_step(a, 0) == -1, "");
    check("close all", ocx_close_all() == 1 && ocx_open_count() == 0, "");
    check("close all again", ocx_close_all() == 0, "");
}

int main(void)
{
    const char *data = getenv("OCRXT_TEST_TESSDATA");
    const char *require = getenv("OCRXT_REQUIRE_TESSDATA");
    test_library();
    test_refusals();
    test_open_refusals();
    if (data && *data) {
        int e = ocx_open(data, "eng", "");
        check("an engine over English", e > 0, ocx_last_error());
        if (e > 0) {
            test_engine(data, e);
            test_files(e);
            test_pixels(e);
            test_results(e);
            test_background(e);
            test_pdf(e);
            test_close(data, e);
        }
    } else if (require && strcmp(require, "1") == 0) {
        check("OCRXT_TEST_TESSDATA names the folder with eng.traineddata", 0,
              "OCRXT_REQUIRE_TESSDATA=1 and no language data");
    } else {
        printf("XTALK_TEST_PARTIAL: no language data (OCRXT_TEST_TESSDATA), so nothing was recognized\n");
    }
    printf("ocrxt smoke: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail;
}
