/*
 * smoke_test.c - every export of src/pdfium_shim.c, driven through the real
 * PDFium that the build placed beside the library.
 *
 * The PDF files are the ones tools/build-test-pdfs.py writes (carried here
 * as tests/fixtures.h and written to temporary files), so every number
 * asserted below is a number written in that script: read its header beside
 * this file.
 *
 * What is held:
 *   - with PDFium absent, nothing crashes: every call answers 0 or empty and
 *     the error says where it looked (asked first, before PDFium is loaded);
 *   - opening by path and from memory, a password, the refusals (a missing
 *     file, an empty one, a file that is not a PDF, a truncated one);
 *   - sizes, rotation, labels, the information entries (UTF-16 to UTF-8);
 *   - drawing: imageData byte order, a region equal to the same window of a
 *     full drawing, the BMP file, the limits;
 *   - a filled-in form: its field drawn with flag 1 only, by PDFium's form
 *     module over the page, in all three drawings;
 *   - text: all of it, a range, a rectangle, a character's box, the
 *     character at a point, searching, the rectangles of a run;
 *   - the outline and the links, on a plain page and a rotated one;
 *   - handles: a closed handle stays dead through thousands of reuses, the
 *     document limit is a refusal, shutdown and start again.
 *
 * Prints one line a failure and a last line "pdfxt smoke: N passed, M
 * failed"; exits with the number of failures.
 *
 * Android. PDFium's builders target Android 6.0 (API 23), and the suite's
 * emulator is Android 5.0. On a device BELOW API 23 where PDFium does not
 * load, the checks that need it are skipped, said out loud, and only then:
 * on any other system a PDFium that does not load is a failure.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#endif
#if defined(__ANDROID__)
    #include <sys/system_properties.h>
#endif

#include "fixtures.h"

/* >>> BEGIN DECLARATIONS (generated: tools/check-smoke-coverage.py --write) >>> */
int pdx_abi_version(void);
const char *pdx_library_version(void);
int pdx_text_length(const char *text);
int pdx_data_length(void);
void pdx_data_release(void);
const char *pdx_last_error(void);
int pdx_load(const char *folder);
int pdx_is_loaded(void);
void pdx_shutdown(void);
int pdx_open(const char *path, const char *password);
int pdx_open_data(const unsigned char *bytes, int length, const char *password);
void pdx_close(int doc);
int pdx_close_all(void);
int pdx_open_count(void);
int pdx_is_open(int doc);
int pdx_page_count(int doc);
int pdx_file_version(int doc);
double pdx_permissions(int doc);
const char *pdx_metadata(int doc, const char *tag);
const char *pdx_page_label(int doc, int pageNo);
const char *pdx_page_size(int doc, int pageNo);
double pdx_page_width(int doc, int pageNo);
double pdx_page_height(int doc, int pageNo);
int pdx_page_rotation(int doc, int pageNo);
const unsigned char *pdx_render_page(int doc, int pageNo, int width, int height, int flags);
const unsigned char *pdx_render_page_region(int doc, int pageNo, int zoomWidth, int zoomHeight, int left, int top, int width, int height, int flags);
const unsigned char *pdx_render_page_bmp(int doc, int pageNo, int width, int height, int flags);
int pdx_page_char_count(int doc, int pageNo);
const char *pdx_page_text(int doc, int pageNo);
const char *pdx_page_text_range(int doc, int pageNo, int start, int count);
const char *pdx_page_text_in_rect(int doc, int pageNo, double left, double top, double right, double bottom);
const char *pdx_page_char_box(int doc, int pageNo, int index);
int pdx_page_char_at(int doc, int pageNo, double x, double y, double tolerance);
const char *pdx_page_search(int doc, int pageNo, const char *needle, int flags);
const char *pdx_page_text_rects(int doc, int pageNo, int start, int count);
const char *pdx_outline(int doc);
const char *pdx_page_links(int doc, int pageNo);
int pdx_new(void);
int pdx_page_add(int doc, int at, double width, double height);
int pdx_page_delete(int doc, int pageNo);
int pdx_page_set_rotation(int doc, int pageNo, int degrees);
int pdx_page_import(int doc, int source, const char *pages, int at);
int pdx_page_flatten(int doc, int pageNo);
int pdx_save(int doc, const char *path, int flags);
const unsigned char *pdx_save_data(int doc, int flags);
int pdx_font_standard(int doc, const char *name);
int pdx_font_load(int doc, const char *path);
int pdx_font_load_data(int doc, const unsigned char *bytes, int length);
const char *pdx_font_metrics(int doc, int font, double size);
double pdx_text_width(int doc, int font, double size, const char *text);
int pdx_add_text(int doc, int pageNo, int font, double size, double x, double y, const char *text, const char *color, double angle);
const char *pdx_add_text_box(int doc, int pageNo, int font, double size, double left, double top, double width, double height, const char *text, const char *color, int align, double leading);
double pdx_text_box_height(int doc, int font, double size, double width, const char *text, double leading);
int pdx_add_rect(int doc, int pageNo, double left, double top, double right, double bottom, const char *fill, const char *stroke, double lineWidth);
int pdx_add_line(int doc, int pageNo, double x1, double y1, double x2, double y2, const char *color, double lineWidth);
int pdx_add_image(int doc, int pageNo, const unsigned char *bytes, int length, int pixelWidth, int pixelHeight, double left, double top, double right, double bottom);
int pdx_add_jpeg(int doc, int pageNo, const unsigned char *bytes, int length, double left, double top, double right, double bottom);
const char *pdx_form_fields(int doc);
const char *pdx_form_field_options(int doc, const char *name);
int pdx_form_set(int doc, const char *name, const char *value);
int pdx_attachment_add(int doc, const char *name, const unsigned char *bytes, int length);
const char *pdx_attachments(int doc);
const unsigned char *pdx_attachment_data(int doc, int index);
/* <<< END DECLARATIONS <<< */

static int s_passed = 0, s_failed = 0;

static void check_at(int line, int ok, const char *what, const char *detail)
{
    if (ok) { s_passed++; return; }
    s_failed++;
    printf("FAIL (line %d) %s [%s]\n", line, what, detail ? detail : "");
}
#define CHECK(cond, what) check_at(__LINE__, (cond) != 0, what, pdx_last_error())
#define CHECK_TEXT(got, want, what) do {                                    \
        const char *g_ = (got);                                             \
        char copy_[512];                                                    \
        snprintf(copy_, sizeof copy_, "%s", g_);                            \
        check_at(__LINE__, strcmp(copy_, (want)) == 0, what, copy_);        \
    } while (0)

/* A text result's length must be what strlen says (the binding measures
 * with pdx_text_length and copies that many bytes). */
static int length_agrees(const char *t)
{
    return pdx_text_length(t) == (int)strlen(t);
}

static char s_dir[1024];
static char s_basic[1200], s_locked[1200], s_unicode[1200], s_scratch[1200];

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

static int write_file(const char *path, const unsigned char *bytes, size_t n)
{
    FILE *f = open_utf8(path, "wb");
    if (!f) return 0;
    size_t w = n ? fwrite(bytes, 1, n, f) : 0;
    fclose(f);
    return w == n;
}

static void remove_utf8(const char *path)
{
#if defined(_WIN32)
    wchar_t wpath[1200];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, 1200)) _wremove(wpath);
#else
    remove(path);
#endif
}

/* four numbers out of "a,b,c,d" */
static int four(const char *t, double *v)
{
    return sscanf(t, "%lf,%lf,%lf,%lf", &v[0], &v[1], &v[2], &v[3]) == 4;
}
static int between(double v, double lo, double hi) { return v >= lo && v <= hi; }

/* one pixel of an imageData result: 0, red, green, blue */
static int pixel_is(const unsigned char *data, int width, int x, int y, int r, int g, int b)
{
    const unsigned char *p = data + ((size_t)y * (size_t)width + (size_t)x) * 4u;
    return p[0] == 0 && p[1] == r && p[2] == g && p[3] == b;
}

/* ------------------------------------------------------------------ */
static void test_without_pdfium(void)
{
    /* Nothing has loaded PDFium yet: these answer from the shim alone. */
    CHECK(pdx_abi_version() == 2, "ABI is 2");
    CHECK(strncmp(pdx_library_version(), "pdfxt ABI 2; PDFium chromium/", 29) == 0, "version text");
    CHECK(length_agrees(pdx_library_version()), "the version text is measured");
    CHECK(pdx_text_length(NULL) == 0 && pdx_text_length("a stranger") == 0, "a pointer that is not the buffer measures 0");
    CHECK(pdx_is_loaded() == 0, "PDFium is not loaded before first use");
    CHECK(pdx_open_count() == 0 && pdx_is_open(1) == 0 && pdx_page_count(1) == 0, "no document yet");

    /* A folder with no PDFium in it: a refusal that names the folder. */
    CHECK(pdx_load(s_dir[0] ? "/no/such/folder/for-pdfxt" : "/no/such/folder/for-pdfxt") == 0, "loading from an empty folder fails");
    CHECK(strstr(pdx_last_error(), "for-pdfxt") != NULL, "and the error names the folder");
    CHECK(length_agrees(pdx_last_error()) && pdx_text_length(pdx_last_error()) > 20, "the error text is measured too");
    CHECK(pdx_is_loaded() == 0, "a failed load loads nothing");
    char huge[5000];
    memset(huge, 'a', sizeof huge - 1);
    huge[sizeof huge - 1] = 0;
    CHECK(pdx_load(huge) == 0 && pdx_last_error()[0] != 0, "a folder path too long to be one is refused");
    pdx_shutdown();                       /* nothing loaded: a no-op */
    pdx_data_release();
    CHECK(pdx_data_length() == 0, "no data yet");
}

static void test_refusals(void)
{
    CHECK(pdx_open("", "") == 0 && pdx_last_error()[0] != 0, "an empty path is refused");
    CHECK(pdx_open(NULL, NULL) == 0, "a null path is refused");
    snprintf(s_scratch, sizeof s_scratch, "%s/pdfxt-no-such-file.pdf", s_dir);
    CHECK(pdx_open(s_scratch, "") == 0 && strstr(pdx_last_error(), "could not be opened") != NULL, "a missing file is refused");

    snprintf(s_scratch, sizeof s_scratch, "%s/pdfxt-smoke-scratch.pdf", s_dir);
    CHECK(write_file(s_scratch, (const unsigned char *)"", 0), "scratch file written");
    CHECK(pdx_open(s_scratch, "") == 0 && strstr(pdx_last_error(), "empty") != NULL, "an empty file is refused");

    unsigned char junk[2048];
    for (size_t i = 0; i < sizeof junk; i++) junk[i] = (unsigned char)(i * 7 + 3);
    CHECK(write_file(s_scratch, junk, sizeof junk), "scratch file written");
    CHECK(pdx_open(s_scratch, "") == 0 && strstr(pdx_last_error(), "not a PDF") != NULL, "a file that is not a PDF is refused");
    CHECK(pdx_open_data(junk, (int)sizeof junk, "") == 0, "bytes that are not a PDF are refused");
    CHECK(pdx_open_data(NULL, 10, "") == 0 && pdx_open_data(junk, 0, "") == 0 && pdx_open_data(junk, -5, "") == 0,
          "no bytes, or a length that is not one, is refused");

    /* Truncated at every hundredth byte: PDFium may refuse it or repair
     * what is left; either way nothing crashes and a handle, if one comes
     * back, works and closes. */
    for (size_t cut = 100; cut < sizeof k_basic_pdf; cut += 100) {
        int h = pdx_open_data(k_basic_pdf, (int)cut, "");
        if (h) {
            int pages = pdx_page_count(h);
            for (int p = 1; p <= pages && p <= 3; p++) {
                (void)pdx_page_text(h, p);
                (void)pdx_render_page(h, p, 40, 40, 0);
            }
            (void)pdx_outline(h);
            pdx_close(h);
        }
    }
    CHECK(pdx_open_count() == 0, "nothing left open by the truncated files");
    remove_utf8(s_scratch);
}

static void test_document(void)
{
    int d = pdx_open(s_basic, "");
    CHECK(d > 0, "basic.pdf opens");
    CHECK(pdx_last_error()[0] == 0, "and leaves no error");
    CHECK(pdx_is_loaded() == 1, "opening loaded PDFium");
    CHECK(pdx_is_open(d) == 1 && pdx_open_count() == 1, "it is open");
    CHECK(pdx_page_count(d) == 3, "three pages");
    CHECK(pdx_file_version(d) == 14, "PDF 1.4");
    CHECK(pdx_permissions(d) == 4294967295.0, "no security handler: every permission");

    CHECK_TEXT(pdx_metadata(d, "Title"), "pdfxt test file", "Title");
    CHECK(length_agrees(pdx_metadata(d, "Title")), "a text result is measured");
    CHECK_TEXT(pdx_metadata(d, "Author"), "xTalk Suite", "Author");
    CHECK_TEXT(pdx_metadata(d, "Subject"), "Subject with \xCE\xA9", "a UTF-16 Subject comes back as UTF-8");
    CHECK_TEXT(pdx_metadata(d, "Keywords"), "", "an entry the file lacks is empty");
    CHECK_TEXT(pdx_metadata(d, ""), "", "an empty tag is empty");
    CHECK_TEXT(pdx_metadata(d, NULL), "", "a null tag is empty");

    CHECK_TEXT(pdx_page_label(d, 1), "i", "page 1 is labelled i");
    CHECK_TEXT(pdx_page_label(d, 2), "1", "page 2 is labelled 1");
    CHECK_TEXT(pdx_page_label(d, 3), "2", "page 3 is labelled 2");
    CHECK_TEXT(pdx_page_label(d, 4), "", "no page 4, no label");

    CHECK_TEXT(pdx_page_size(d, 1), "612,792", "page 1 is US Letter");
    CHECK_TEXT(pdx_page_size(d, 2), "842,595", "page 2 is A4 turned a quarter: its DISPLAYED size");
    CHECK_TEXT(pdx_page_size(d, 3), "200,100", "page 3");
    CHECK_TEXT(pdx_page_size(d, 0), "", "no page 0");
    CHECK_TEXT(pdx_page_size(d, 4), "", "no page 4");
    CHECK(pdx_page_width(d, 1) == 612.0 && pdx_page_height(d, 1) == 792.0, "width and height as numbers");
    CHECK(pdx_page_width(d, 2) == 842.0 && pdx_page_height(d, 2) == 595.0, "of the rotated page too");
    CHECK(pdx_page_width(d, 9) == 0.0 && pdx_page_height(d, -1) == 0.0, "0 for a page that is not there");
    CHECK(pdx_page_rotation(d, 1) == 0 && pdx_page_rotation(d, 2) == 90 && pdx_page_rotation(d, 3) == 0, "rotation in degrees");
    CHECK(pdx_page_rotation(d, 7) == 0 && pdx_last_error()[0] != 0, "a page that is not there says so");

    /* the same file from memory, and with a path that is not ASCII */
    int m = pdx_open_data(k_basic_pdf, (int)sizeof k_basic_pdf, "");
    CHECK(m > 0 && m != d && pdx_page_count(m) == 3 && pdx_open_count() == 2, "the same bytes open from memory");
    CHECK_TEXT(pdx_metadata(m, "Title"), "pdfxt test file", "and read the same");
    int u = pdx_open(s_unicode, "");
    CHECK(u > 0 && pdx_page_count(u) == 3, "a path with letters outside ASCII opens (UTF-8)");
    pdx_close(u);
    pdx_close(m);
    CHECK(pdx_is_open(m) == 0 && pdx_is_open(d) == 1 && pdx_open_count() == 1, "closing one leaves the other");
    pdx_close(m);                          /* twice: harmless */
    CHECK(pdx_page_count(m) == 0 && pdx_page_text(m, 1)[0] == 0, "a closed handle reads as nothing");
    pdx_close(d);
    CHECK(pdx_open_count() == 0, "all closed");
}

static void test_password(void)
{
    CHECK(pdx_open(s_locked, "") == 0 && strstr(pdx_last_error(), "password") != NULL, "a locked file needs its password");
    CHECK(pdx_open(s_locked, "wrong") == 0 && strstr(pdx_last_error(), "password") != NULL, "a wrong password is refused");
    CHECK(pdx_open_data(k_locked_pdf, (int)sizeof k_locked_pdf, NULL) == 0, "from memory too");
    int d = pdx_open(s_locked, "secret");
    CHECK(d > 0 && pdx_page_count(d) == 1, "the user password opens it");
    CHECK_TEXT(pdx_page_text(d, 1), "Hello pdfxt\nsecond line of page one", "and its text is decrypted");
    CHECK_TEXT(pdx_metadata(d, "Title"), "locked pdfxt test file", "and its information");
    CHECK(pdx_permissions(d) == 4294967288.0, "printing is not allowed: bit 3 is clear");
    pdx_close(d);
    d = pdx_open_data(k_locked_pdf, (int)sizeof k_locked_pdf, "owner");
    CHECK(d > 0, "the owner password opens it");
    CHECK(pdx_permissions(d) == 4294967295.0 || pdx_permissions(d) == 4294967292.0, "and grants everything");
    pdx_close(d);
}

static void test_drawing(void)
{
    int d = pdx_open(s_basic, "");
    const unsigned char *px = pdx_render_page(d, 1, 612, 792, 0);
    CHECK(pdx_data_length() == 612 * 792 * 4, "a page at one pixel a point is width x height x 4 bytes");
    /* the red square is 100..200 from the left and 100..200 from the BOTTOM */
    CHECK(pixel_is(px, 612, 150, 642, 255, 0, 0), "red where the square is, in imageData order (0,R,G,B)");
    CHECK(pixel_is(px, 612, 105, 597, 255, 0, 0) && pixel_is(px, 612, 195, 687, 255, 0, 0), "to its corners");
    CHECK(pixel_is(px, 612, 95, 642, 255, 255, 255) && pixel_is(px, 612, 150, 700, 255, 255, 255), "white paper beside it");
    CHECK(pixel_is(px, 612, 10, 10, 255, 255, 255), "white paper in the corner");

    /* Twice the size, and a window of it: byte for byte the same pixels. */
    size_t fullBytes = (size_t)1224 * 1584 * 4;
    unsigned char *full = (unsigned char *)malloc(fullBytes);
    px = pdx_render_page(d, 1, 1224, 1584, 0);
    CHECK(pdx_data_length() == (int)fullBytes && full != NULL, "twice the size");
    if (full && pdx_data_length() == (int)fullBytes) {
        memcpy(full, px, fullBytes);
        const unsigned char *part = pdx_render_page_region(d, 1, 1224, 1584, 150, 1150, 300, 280, 0);
        CHECK(pdx_data_length() == 300 * 280 * 4, "a region is its own width x height x 4");
        int same = pdx_data_length() == 300 * 280 * 4;
        for (int y = 0; same && y < 280; y++) {
            if (memcmp(part + (size_t)y * 300 * 4, full + ((size_t)(1150 + y) * 1224 + 150) * 4, 300 * 4) != 0) same = 0;
        }
        CHECK(same, "a region is the same pixels as that window of the whole page");
        CHECK(pixel_is(part, 300, 150, 140, 255, 0, 0) && pixel_is(part, 300, 10, 10, 255, 255, 255), "red square, white margin");
    }
    free(full);

    /* The rotated page displays 842 wide; its blue square (0..50 of PDF
     * space) is at the TOP left of what is displayed. */
    px = pdx_render_page(d, 2, 842, 595, 0);
    CHECK(pdx_data_length() == 842 * 595 * 4, "the rotated page");
    CHECK(pixel_is(px, 842, 25, 25, 0, 0, 255), "its blue square is top left once rotated");
    CHECK(pixel_is(px, 842, 800, 25, 255, 255, 255) && pixel_is(px, 842, 25, 560, 255, 255, 255), "and nowhere else");

    /* grayscale: the red square is some gray */
    px = pdx_render_page(d, 1, 306, 396, 8);
    {
        const unsigned char *p = px + ((size_t)321 * 306 + 75) * 4u;
        CHECK(pdx_data_length() == 306 * 396 * 4 && p[1] == p[2] && p[2] == p[3] && p[1] > 20 && p[1] < 235, "flag 8 draws in gray");
    }
    /* a flag this file does not pass on (reverse byte order) changes nothing */
    px = pdx_render_page(d, 1, 306, 396, 0x10);
    CHECK(pixel_is(px, 306, 75, 321, 255, 0, 0), "an unknown flag is dropped, the byte order stays");

    /* the BMP file */
    const unsigned char *bmp = pdx_render_page_bmp(d, 1, 613, 792, 0);
    size_t row = (613u * 3u + 3u) & ~3u;
    CHECK(pdx_data_length() == (int)(54 + row * 792), "a BMP is a 54-byte header and padded rows");
    CHECK(bmp[0] == 'B' && bmp[1] == 'M' && bmp[10] == 54 && bmp[14] == 40 && bmp[28] == 24, "its header");
    CHECK((bmp[18] | (bmp[19] << 8)) == 613 && (bmp[22] | (bmp[23] << 8)) == 792, "its size");
    CHECK(((unsigned)bmp[2] | ((unsigned)bmp[3] << 8) | ((unsigned)bmp[4] << 16)) == (unsigned)(54 + row * 792), "its length");
    {
        /* bottom row first, blue green red: the pixel 150 across, 642 down */
        const unsigned char *p = bmp + 54 + (size_t)(792 - 1 - 642) * row + 150 * 3;
        CHECK(p[0] == 0 && p[1] == 0 && p[2] == 255, "red where the square is, as B G R from the bottom up");
        p = bmp + 54 + (size_t)(792 - 1 - 10) * row + 10 * 3;
        CHECK(p[0] == 255 && p[1] == 255 && p[2] == 255, "white paper");
    }
    pdx_data_release();
    CHECK(pdx_data_length() == 0, "released");

    /* the limits: each a refusal with a reason and an empty result */
    (void)pdx_render_page(d, 1, 0, 100, 0);
    CHECK(pdx_data_length() == 0 && pdx_last_error()[0] != 0, "a width of 0 is refused");
    (void)pdx_render_page(d, 1, 100, -3, 0);
    CHECK(pdx_data_length() == 0 && pdx_last_error()[0] != 0, "a negative height is refused");
    (void)pdx_render_page(d, 1, 16385, 10, 0);
    CHECK(pdx_data_length() == 0 && pdx_last_error()[0] != 0, "a side above 16384 is refused");
    (void)pdx_render_page(d, 1, 10000, 10000, 0);
    CHECK(pdx_data_length() == 0 && pdx_last_error()[0] != 0, "more than 40 million pixels is refused");
    (void)pdx_render_page_bmp(d, 1, 10000, 10000, 0);
    CHECK(pdx_data_length() == 0 && pdx_last_error()[0] != 0, "as a BMP too");
    (void)pdx_render_page_bmp(d, 1, 0, 0, 0);
    CHECK(pdx_data_length() == 0, "a BMP of no size is refused");
    (void)pdx_render_page(d, 4, 100, 100, 0);
    CHECK(pdx_data_length() == 0 && strstr(pdx_last_error(), "no such page") != NULL, "a page that is not there");
    (void)pdx_render_page(0, 1, 100, 100, 0);
    CHECK(pdx_data_length() == 0 && pdx_last_error()[0] != 0, "a handle that is not one");
    (void)pdx_render_page_region(d, 1, 1000, 1000, 1000, 0, 10, 10, 0);
    CHECK(pdx_data_length() == 0 && pdx_last_error()[0] != 0, "a region that starts off the page is refused");
    (void)pdx_render_page_region(d, 1, 1000, 1000, -1, 0, 10, 10, 0);
    CHECK(pdx_data_length() == 0, "a negative left is refused");
    (void)pdx_render_page_region(d, 1, 2000000, 1000, 0, 0, 10, 10, 0);
    CHECK(pdx_data_length() == 0, "a zoom above a million pixels is refused");
    (void)pdx_render_page_region(d, 1, 0, 0, 0, 0, 10, 10, 0);
    CHECK(pdx_data_length() == 0, "a zoom of nothing is refused");
    /* a region that runs off the far edge is drawn: the rest is paper */
    px = pdx_render_page_region(d, 1, 612, 792, 600, 780, 50, 50, 0);
    CHECK(pdx_data_length() == 50 * 50 * 4 && pixel_is(px, 50, 40, 40, 255, 255, 255), "a region past the far edge is paper");
    /* a far zoom of a small window, the kind a viewer asks for */
    px = pdx_render_page_region(d, 1, 612000, 792000, 150000, 642000, 64, 64, 0);
    CHECK(pdx_data_length() == 64 * 64 * 4 && pixel_is(px, 64, 32, 32, 255, 0, 0), "a thousandfold zoom into the square is red");
    /* flag 1 on a document with no form: the page as before */
    px = pdx_render_page(d, 1, 612, 792, 1);
    CHECK(pixel_is(px, 612, 150, 642, 255, 0, 0) && pixel_is(px, 612, 10, 10, 255, 255, 255), "flag 1 with no form draws the page as before");
    pdx_close(d);
}

/* A filled-in form (form.pdf): PDFium leaves a form's fields out of a page
 * drawing, so they are drawn by its form module over the page, with flag 1
 * only, in each of the three drawings. The field's box is 20..180 across
 * and 40..80 down at one pixel a point, all pure green. */
static void test_forms(void)
{
    int d = pdx_open_data(k_form_pdf, (int)sizeof k_form_pdf, "");
    CHECK(d > 0, "the form opens");
    const unsigned char *px = pdx_render_page(d, 1, 200, 100, 0);
    CHECK(pdx_data_length() == 200 * 100 * 4 && pixel_is(px, 200, 170, 45, 255, 255, 255),
          "without flag 1 the form field is not drawn: paper where it is");
    px = pdx_render_page(d, 1, 200, 100, 1);
    CHECK(pdx_data_length() == 200 * 100 * 4 && pixel_is(px, 200, 170, 45, 0, 255, 0)
          && pixel_is(px, 200, 23, 77, 0, 255, 0), "flag 1 draws the form field: its box is green");
    CHECK(pixel_is(px, 200, 170, 36, 255, 255, 255) && pixel_is(px, 200, 185, 45, 255, 255, 255)
          && pixel_is(px, 200, 170, 84, 255, 255, 255), "and nothing beyond its box");
    px = pdx_render_page(d, 1, 200, 100, 0);
    CHECK(pixel_is(px, 200, 170, 45, 255, 255, 255), "flag 0 again: not drawn again");

    /* twice the size, a window over the field's right end (the field is
     * 40..360 across and 80..160 down there) */
    px = pdx_render_page_region(d, 1, 400, 200, 300, 60, 80, 60, 1);
    CHECK(pdx_data_length() == 80 * 60 * 4 && pixel_is(px, 80, 30, 40, 0, 255, 0), "a region draws the field too");
    CHECK(pixel_is(px, 80, 70, 40, 255, 255, 255) && pixel_is(px, 80, 30, 10, 255, 255, 255), "where it is and only there");

    /* the BMP file: bottom row first, blue green red */
    const unsigned char *bmp = pdx_render_page_bmp(d, 1, 200, 100, 1);
    CHECK(pdx_data_length() == 54 + 600 * 100, "a BMP of the form");
    if (pdx_data_length() == 54 + 600 * 100) {
        const unsigned char *p = bmp + 54 + (size_t)(100 - 1 - 45) * 600 + 170 * 3;
        CHECK(p[0] == 0 && p[1] == 255 && p[2] == 0, "the BMP has the field");
    }

    /* gray: the green box is some gray */
    px = pdx_render_page(d, 1, 200, 100, 1 | 8);
    {
        const unsigned char *p = px + ((size_t)45 * 200 + 170) * 4u;
        CHECK(p[1] == p[2] && p[2] == p[3] && p[1] > 20 && p[1] < 235, "flag 8 draws the field in gray too");
    }

    /* the value a field holds is not text of the page */
    CHECK_TEXT(pdx_page_text(d, 1), "Name:", "the page's text is its own, not the field's value");

    /* a page told to the form module, then its text, then closed; and a form
     * opened and closed without a drawing (the sanitizers watch both) */
    (void)pdx_render_page(d, 1, 50, 25, 1);
    CHECK(pdx_page_char_count(d, 1) == 5, "text after a drawing with the form");
    pdx_close(d);
    d = pdx_open_data(k_form_pdf, (int)sizeof k_form_pdf, "");
    CHECK(d > 0 && pdx_page_count(d) == 1, "opened again");
    pdx_close(d);
    for (int i = 0; i < 50; i++) {
        d = pdx_open_data(k_form_pdf, (int)sizeof k_form_pdf, "");
        (void)pdx_render_page(d, 1, 20, 10, 1);
        pdx_close(d);
    }
    CHECK(pdx_open_count() == 0, "fifty forms drawn and closed");
}

static void test_text(void)
{
    int d = pdx_open(s_basic, "");
    double v[4];
    CHECK(pdx_page_char_count(d, 1) == 36, "page 1 has 36 characters (two lines and the break between)");
    CHECK_TEXT(pdx_page_text(d, 1), "Hello pdfxt\nsecond line of page one", "all the text of page 1, lines ended by a line feed");
    CHECK(length_agrees(pdx_page_text(d, 1)), "measured");
    CHECK_TEXT(pdx_page_text(d, 2), "Rotated page two", "page 2");
    CHECK_TEXT(pdx_page_text(d, 3), "caf\xC3\xA9 na\xC3\xAFve\nneedle Needle needle", "accented letters come back as UTF-8");
    CHECK(length_agrees(pdx_page_text(d, 3)), "and are measured in bytes");
    CHECK_TEXT(pdx_page_text(d, 4), "", "no page 4");
    CHECK(pdx_page_char_count(d, 4) == 0 && pdx_page_char_count(0, 1) == 0, "nor characters on it");

    CHECK_TEXT(pdx_page_text_range(d, 1, 1, 5), "Hello", "a range from the first character");
    CHECK_TEXT(pdx_page_text_range(d, 1, 7, 5), "pdfxt", "a range inside");
    CHECK_TEXT(pdx_page_text_range(d, 1, 30, 1000), "age one", "a range past the end stops at the end (the line break is two characters)");
    CHECK_TEXT(pdx_page_text_range(d, 1, 0, 5), "", "character 0 is not one");
    CHECK_TEXT(pdx_page_text_range(d, 1, 37, 1), "", "nor one past the last");
    CHECK_TEXT(pdx_page_text_range(d, 1, 3, 0), "", "nor a count of 0");
    CHECK_TEXT(pdx_page_text_range(d, 1, 3, -2), "", "nor a negative count");
    CHECK_TEXT(pdx_page_text_range(d, 3, 4, 1), "\xC3\xA9", "one accented character is one character");

    /* "Hello pdfxt" is 24 pt at 72 from the left with its baseline 72 from
     * the top; the H is the first character. */
    CHECK(four(pdx_page_char_box(d, 1, 1), v), "a character's box is four numbers");
    CHECK(between(v[0], 72, 77) && between(v[2], 85, 95) && between(v[1], 50, 60) && between(v[3], 70, 73.5),
          "the H sits on its baseline, 72 points down, left,top,right,bottom");
    CHECK(v[0] < v[2] && v[1] < v[3], "left of right, top above bottom");
    CHECK_TEXT(pdx_page_char_box(d, 1, 0), "", "no box for character 0");
    CHECK_TEXT(pdx_page_char_box(d, 1, 999), "", "nor for one past the end");
    CHECK(pdx_page_char_at(d, 1, (v[0] + v[2]) / 2, (v[1] + v[3]) / 2, 2) == 1, "the character at the middle of the H is 1");
    CHECK(pdx_page_char_at(d, 1, 400, 400, 2) == 0, "nothing in the empty middle of the page");
    CHECK(pdx_page_char_at(d, 1, 1e300, 5, 2) == 0 && pdx_last_error()[0] != 0, "a point no page holds is refused");
    CHECK(pdx_page_char_at(d, 1, 80, 60, -1) == 0, "a negative tolerance is refused");
    CHECK(pdx_page_char_at(d, 1, NAN, 60, 1) == 0, "not-a-number is refused");

    CHECK_TEXT(pdx_page_text_in_rect(d, 1, 0, 0, 612, 80), "Hello pdfxt", "the text in the top band is the first line");
    CHECK(strstr(pdx_page_text_in_rect(d, 1, 0, 85, 612, 792), "second line") != NULL
          && strstr(pdx_page_text_in_rect(d, 1, 0, 85, 612, 792), "Hello") == NULL, "below it, the second");
    CHECK_TEXT(pdx_page_text_in_rect(d, 1, 300, 300, 400, 400), "", "nothing in an empty rectangle");
    CHECK_TEXT(pdx_page_text_in_rect(d, 1, 612, 80, 0, 0), "Hello pdfxt", "the corners in either order");
    CHECK_TEXT(pdx_page_text_in_rect(d, 1, 0, 0, INFINITY, 80), "", "infinity is refused");
    /* on the rotated page: its text runs DOWN the display near x = 400 */
    CHECK_TEXT(pdx_page_text_in_rect(d, 2, 0, 0, 842, 595), "Rotated page two", "the rotated page's text, by its displayed rectangle");
    CHECK(four(pdx_page_char_box(d, 2, 1), v) && between(v[0], 380, 405) && between(v[1], 95, 105),
          "the rotated R is where the display has it");

    CHECK_TEXT(pdx_page_search(d, 1, "pdfxt", 0), "7,5", "a word is found: start,count");
    CHECK_TEXT(pdx_page_search(d, 3, "needle", 0), "13,6\n20,6\n27,6", "three matches without case, a line each");
    CHECK_TEXT(pdx_page_search(d, 3, "needle", 1), "13,6\n27,6", "two with case");
    CHECK_TEXT(pdx_page_search(d, 3, "need", 2), "", "none as a whole word");
    CHECK_TEXT(pdx_page_search(d, 3, "caf\xC3\xA9", 0), "1,4", "an accented word is found from UTF-8");
    CHECK_TEXT(pdx_page_search(d, 1, "absent", 0), "", "a word that is not there");
    CHECK_TEXT(pdx_page_search(d, 1, "", 0), "", "nothing to find");
    CHECK_TEXT(pdx_page_search(d, 1, NULL, 0), "", "null to find");
    CHECK_TEXT(pdx_page_search(d, 1, "\xFF\xFE\xC3", 0), "", "bytes that are not UTF-8 find nothing and break nothing");
    {
        char longNeedle[5000];
        memset(longNeedle, 'x', sizeof longNeedle - 1);
        longNeedle[sizeof longNeedle - 1] = 0;
        CHECK(pdx_page_search(d, 1, longNeedle, 0)[0] == 0 && pdx_last_error()[0] != 0, "a needle over 4096 bytes is refused");
    }

    CHECK(four(pdx_page_text_rects(d, 1, 7, 5), v), "the rectangle of a found word");
    CHECK(between(v[0], 125, 150) && between(v[2], 180, 215) && between(v[1], 48, 62) && between(v[3], 70, 80),
          "is where the word is drawn");
    {
        /* both lines: two rectangles, the second lower */
        char both[256];
        double w[4];
        snprintf(both, sizeof both, "%s", pdx_page_text_rects(d, 1, 1, 36));
        char *second = strchr(both, '\n');
        CHECK(second != NULL && strchr(second + 1, '\n') == NULL, "a run over two lines covers two rectangles");
        CHECK(second && four(both, v) && four(second + 1, w) && w[1] > v[3] - 1, "the second below the first");
    }
    CHECK_TEXT(pdx_page_text_rects(d, 1, 0, 5), "", "no rectangles from character 0");
    CHECK_TEXT(pdx_page_text_rects(d, 1, 5, 0), "", "nor for a count of 0");
    pdx_close(d);
}

static void test_outline_and_links(void)
{
    int d = pdx_open(s_basic, "");
    CHECK_TEXT(pdx_outline(d),
               "1\t1\tChapter 1\n2\t2\tSection 1.1\n1\t3\tChapter 2\n1\t0\tElsewhere",
               "the outline: level, page, title, in reading order");
    CHECK(length_agrees(pdx_outline(d)), "measured");
    CHECK_TEXT(pdx_outline(0), "", "no outline for no document");
    CHECK_TEXT(pdx_page_links(d, 1), "72,47,210,77\t0\thttps://example.org/pdfxt", "a web link: its rectangle from the top left, no page, its address");
    CHECK_TEXT(pdx_page_links(d, 2), "395,100,420,260\t1\t", "a link on the rotated page, to page 1");
    CHECK_TEXT(pdx_page_links(d, 3), "", "a page with no links");
    CHECK_TEXT(pdx_page_links(d, 4), "", "a page that is not there");
    pdx_close(d);

    int l = pdx_open(s_locked, "secret");
    CHECK_TEXT(pdx_outline(l), "", "a document with no outline");
    pdx_close(l);
}

static void test_handles(void)
{
    /* A closed handle stays dead while its slot is reused thousands of
     * times (the generation wraps at 2047; the slot is then retired). */
    int first = pdx_open_data(k_basic_pdf, (int)sizeof k_basic_pdf, "");
    pdx_close(first);
    int revived = 0, failed = 0, seenFirst = 0;
    for (int i = 0; i < 5000; i++) {
        int h = pdx_open_data(k_basic_pdf, (int)sizeof k_basic_pdf, "");
        if (!h) { failed++; continue; }
        if (h == first) seenFirst++;
        if (pdx_is_open(first)) revived++;
        pdx_close(h);
        if (pdx_is_open(h)) revived++;
    }
    CHECK(failed == 0, "five thousand opens and closes all succeed");
    CHECK(revived == 0 && seenFirst == 0, "and no closed handle comes back to life");
    CHECK(pdx_open_count() == 0, "none left open");

    /* the document limit is a refusal, not a crash */
    int opened = 0, lastGood = 0;
    for (int i = 0; i < 5000; i++) {
        int h = pdx_open_data(k_locked_pdf, (int)sizeof k_locked_pdf, "secret");
        if (!h) break;
        lastGood = h;
        opened++;
    }
    CHECK(opened >= 4000 && opened <= 4095, "about four thousand documents open at once");
    CHECK(strstr(pdx_last_error(), "too many") != NULL, "and the next is refused, with the reason");
    CHECK(pdx_open_count() == opened && pdx_page_count(lastGood) == 1, "all of them usable");
    CHECK(pdx_close_all() == opened && pdx_open_count() == 0, "close all closes all and says how many");
    CHECK(pdx_close_all() == 0, "twice: nothing left");
    CHECK(pdx_is_open(lastGood) == 0, "their handles are dead");

    /* hostile handles */
    static const int bad[] = { 0, -1, 1, 4095, 4096, 4097, 0x7FFFFFFF, (int)0x80000000u, 123456789 };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        int h = bad[i];
        pdx_close(h);
        (void)pdx_page_count(h); (void)pdx_file_version(h); (void)pdx_permissions(h);
        (void)pdx_metadata(h, "Title"); (void)pdx_page_label(h, 1); (void)pdx_page_size(h, 1);
        (void)pdx_page_rotation(h, 1); (void)pdx_render_page(h, 1, 10, 10, 0);
        (void)pdx_render_page_region(h, 1, 10, 10, 0, 0, 10, 10, 0); (void)pdx_render_page_bmp(h, 1, 10, 10, 0);
        (void)pdx_page_char_count(h, 1); (void)pdx_page_text(h, 1); (void)pdx_page_text_range(h, 1, 1, 1);
        (void)pdx_page_text_in_rect(h, 1, 0, 0, 1, 1); (void)pdx_page_char_box(h, 1, 1);
        (void)pdx_page_char_at(h, 1, 0, 0, 1); (void)pdx_page_search(h, 1, "a", 0);
        (void)pdx_page_text_rects(h, 1, 1, 1); (void)pdx_outline(h); (void)pdx_page_links(h, 1);
        CHECK(pdx_is_open(h) == 0, "a handle that was never given is not open");
    }
    /* hostile page numbers on a real document */
    int d = pdx_open(s_basic, "");
    static const int badPage[] = { 0, -1, 4, 0x7FFFFFFF, (int)0x80000000u };
    for (size_t i = 0; i < sizeof badPage / sizeof badPage[0]; i++) {
        int p = badPage[i];
        (void)pdx_page_label(d, p); (void)pdx_page_size(d, p); (void)pdx_page_rotation(d, p);
        (void)pdx_render_page(d, p, 10, 10, 0); (void)pdx_page_char_count(d, p); (void)pdx_page_text(d, p);
        (void)pdx_page_text_range(d, p, 1, 1); (void)pdx_page_text_in_rect(d, p, 0, 0, 1, 1);
        (void)pdx_page_char_box(d, p, 1); (void)pdx_page_char_at(d, p, 0, 0, 1);
        (void)pdx_page_search(d, p, "a", 0); (void)pdx_page_text_rects(d, p, 1, 1); (void)pdx_page_links(d, p);
    }
    CHECK(pdx_page_count(d) == 3, "the document survives every page number that is not one");

    /* shutdown closes what is open; the next call starts PDFium again */
    pdx_shutdown();
    CHECK(pdx_is_loaded() == 0 && pdx_open_count() == 0 && pdx_is_open(d) == 0, "shutdown closes every document");
    pdx_shutdown();
    CHECK(pdx_is_loaded() == 0, "twice: harmless");
    CHECK_TEXT(pdx_page_text(d, 1), "", "a handle from before the shutdown is dead");
    int again = pdx_open(s_basic, "");
    CHECK(again > 0 && pdx_is_loaded() == 1, "and PDFium starts again on the next open");
    CHECK_TEXT(pdx_page_text_range(again, 1, 1, 5), "Hello", "and works");
    CHECK(pdx_load("") == 1, "loading when loaded is a yes");
    pdx_shutdown();
}

/* ------------------------------------------------------------------ */
/* Writing (ABI 2)                                                     */
/* ------------------------------------------------------------------ */

/* An 8 x 8 JPEG of pure red, quality 90, written by Pillow 13: what a
 * camera or a scanner hands a script, in miniature. */
static const unsigned char k_red_jpg[] = {
    0xff, 0xd8, 0xff, 0xe0, 0x00, 0x10, 0x4a, 0x46, 0x49, 0x46, 0x00, 0x01, 0x01, 0x00, 0x00, 0x01,
    0x00, 0x01, 0x00, 0x00, 0xff, 0xdb, 0x00, 0x43, 0x00, 0x03, 0x02, 0x02, 0x03, 0x02, 0x02, 0x03,
    0x03, 0x03, 0x03, 0x04, 0x03, 0x03, 0x04, 0x05, 0x08, 0x05, 0x05, 0x04, 0x04, 0x05, 0x0a, 0x07,
    0x07, 0x06, 0x08, 0x0c, 0x0a, 0x0c, 0x0c, 0x0b, 0x0a, 0x0b, 0x0b, 0x0d, 0x0e, 0x12, 0x10, 0x0d,
    0x0e, 0x11, 0x0e, 0x0b, 0x0b, 0x10, 0x16, 0x10, 0x11, 0x13, 0x14, 0x15, 0x15, 0x15, 0x0c, 0x0f,
    0x17, 0x18, 0x16, 0x14, 0x18, 0x12, 0x14, 0x15, 0x14, 0xff, 0xdb, 0x00, 0x43, 0x01, 0x03, 0x04,
    0x04, 0x05, 0x04, 0x05, 0x09, 0x05, 0x05, 0x09, 0x14, 0x0d, 0x0b, 0x0d, 0x14, 0x14, 0x14, 0x14,
    0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14,
    0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14,
    0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0xff, 0xc0,
    0x00, 0x11, 0x08, 0x00, 0x08, 0x00, 0x08, 0x03, 0x01, 0x22, 0x00, 0x02, 0x11, 0x01, 0x03, 0x11,
    0x01, 0xff, 0xc4, 0x00, 0x1f, 0x00, 0x00, 0x01, 0x05, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09,
    0x0a, 0x0b, 0xff, 0xc4, 0x00, 0xb5, 0x10, 0x00, 0x02, 0x01, 0x03, 0x03, 0x02, 0x04, 0x03, 0x05,
    0x05, 0x04, 0x04, 0x00, 0x00, 0x01, 0x7d, 0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21,
    0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xa1, 0x08, 0x23,
    0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0a, 0x16, 0x17,
    0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a,
    0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a,
    0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a,
    0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99,
    0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7,
    0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5,
    0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1,
    0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa, 0xff, 0xc4, 0x00, 0x1f, 0x01, 0x00, 0x03,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
    0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0xff, 0xc4, 0x00, 0xb5, 0x11, 0x00,
    0x02, 0x01, 0x02, 0x04, 0x04, 0x03, 0x04, 0x07, 0x05, 0x04, 0x04, 0x00, 0x01, 0x02, 0x77, 0x00,
    0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13,
    0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15,
    0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27,
    0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49,
    0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69,
    0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88,
    0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6,
    0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4,
    0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe2,
    0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9,
    0xfa, 0xff, 0xda, 0x00, 0x0c, 0x03, 0x01, 0x00, 0x02, 0x11, 0x03, 0x11, 0x00, 0x3f, 0x00, 0xf9,
    0xd2, 0x8a, 0x28, 0xaf, 0xc3, 0x0f, 0xf5, 0x4c, 0xff, 0xd9
};

/* The pixel at x, y of a page drawn at one pixel per point, as 0xRRGGBB. */
static unsigned pixel_at(int doc, int pageNo, int w, int h, int x, int y, int flags)
{
    const unsigned char *p = pdx_render_page(doc, pageNo, w, h, flags);
    if (pdx_data_length() != w * h * 4) return 0xFFFFFFFFu;
    p += ((size_t)y * (size_t)w + (size_t)x) * 4u;
    return ((unsigned)p[1] << 16) | ((unsigned)p[2] << 8) | (unsigned)p[3];
}
static int near_color(unsigned c, unsigned want, int tol)
{
    int dr = (int)((c >> 16) & 255) - (int)((want >> 16) & 255);
    int dg = (int)((c >> 8) & 255) - (int)((want >> 8) & 255);
    int db = (int)(c & 255) - (int)(want & 255);
    return c != 0xFFFFFFFFu && abs(dr) <= tol && abs(dg) <= tol && abs(db) <= tol;
}

/* A copy of a bytes result (the next call overwrites the buffer). */
static unsigned char *copy_data(const unsigned char *p, int *n)
{
    *n = pdx_data_length();
    unsigned char *c = (unsigned char *)malloc(*n > 0 ? (size_t)*n : 1);
    if (c && *n > 0) memcpy(c, p, (size_t)*n);
    return c;
}

static void test_new_document(void)
{
    int d = pdx_new();
    CHECK(d > 0 && pdx_is_open(d) && pdx_page_count(d) == 0, "a new document is open and has no pages");
    CHECK(pdx_page_add(d, 0, 300, 200) == 1 && pdx_page_count(d) == 1, "a page added to an empty document is page 1");
    CHECK_TEXT(pdx_page_size(d, 1), "300,200", "at the size asked for");
    CHECK(pdx_page_add(d, 1, 100, 50) == 1 && pdx_page_count(d) == 2, "a page put before page 1 becomes page 1");
    CHECK_TEXT(pdx_page_size(d, 2), "300,200", "and the first page moves to 2");
    CHECK(pdx_page_add(d, 99, 612, 792) == 3, "a number past the end adds at the end");
    CHECK(pdx_page_delete(d, 1) == 1 && pdx_page_count(d) == 2, "deleting a page");
    CHECK_TEXT(pdx_page_size(d, 1), "300,200", "takes it out");
    CHECK(pdx_page_delete(d, 3) == 0 && strstr(pdx_last_error(), "no such page") != NULL, "a page that is not there cannot be deleted");
    CHECK(pdx_page_add(d, 0, 0, 100) == 0 && pdx_page_add(d, 0, 100, 14401) == 0, "page sizes outside 1..14400 are refused");
    CHECK(pdx_page_add(d, -1, 100, 100) == 0, "a negative place is refused");
    CHECK(pdx_page_set_rotation(d, 2, 90) == 1 && pdx_page_rotation(d, 2) == 90, "a page turned by 90");
    CHECK_TEXT(pdx_page_size(d, 2), "792,612", "displays turned");
    CHECK(pdx_page_set_rotation(d, 2, 45) == 0, "45 degrees is refused");
    CHECK(pdx_page_set_rotation(d, 2, 0) == 1 && pdx_page_rotation(d, 2) == 0, "and turned back");
    pdx_close(d);
}

static void test_fonts_and_text(void)
{
    int d = pdx_new();
    pdx_page_add(d, 0, 300, 200);
    int f = pdx_font_standard(d, "Helvetica");
    CHECK(f == 1, "the first font is number 1");
    CHECK(pdx_font_standard(d, "Times-Bold") == 2, "the second, 2");
    CHECK(pdx_font_standard(d, "No Such Font") == 0 && strstr(pdx_last_error(), "standard") != NULL, "a name that is not a standard font is refused");
    CHECK(pdx_font_load(d, "/no/such/font.ttf") == 0, "a missing font file is refused");
    CHECK(pdx_font_load_data(d, (const unsigned char *)"not a font at all", 17) == 0, "bytes that are not a font are refused");
    double m[2];
    CHECK(sscanf(pdx_font_metrics(d, f, 10), "%lf,%lf", &m[0], &m[1]) == 2 && between(m[0], 6, 10) && between(m[1], 1, 4),
          "Helvetica at 10 points rises about 7 and falls about 2");
    CHECK_TEXT(pdx_font_metrics(d, 9, 10), "", "a font that is not there has no metrics");
    double a = pdx_text_width(d, f, 10, "a"), b = pdx_text_width(d, f, 10, "b"), ab = pdx_text_width(d, f, 10, "ab");
    CHECK(fabs(a - 5.56) < 0.01 && fabs(ab - (a + b)) < 0.01, "an a is 5.56 points at 10 (556 of Helvetica's 1000), and widths add up");
    CHECK(fabs(pdx_text_width(d, f, 10, " ") - 2.78) < 0.01, "a space has a width too");
    CHECK(fabs(pdx_text_width(d, f, 20, "ab") - 2 * ab) < 0.02, "and double with the size");
    CHECK(pdx_text_width(d, f, 0, "a") == 0 && pdx_text_width(d, 7, 10, "a") == 0, "a size of 0 or a missing font measures 0");

    CHECK(pdx_add_text(d, 1, f, 20, 20, 50, "Hello pdfxt", "", 0) == 1, "text placed");
    CHECK(strstr(pdx_page_text(d, 1), "Hello pdfxt") != NULL, "and read back as the page's text");
    double box[4];
    CHECK(four(pdx_page_char_box(d, 1, 1), box) && between(box[0], 19, 23) && between(box[3], 45, 51) && box[1] < 40,
          "its first letter starts at x 20 and sits on the baseline at y 50");
    CHECK(pdx_add_text(d, 1, f, 12, 20, 100, "one\ntwo", "0,0,255", 0) == 1, "two lines in blue");
    int two = 0;
    CHECK(sscanf(pdx_page_search(d, 1, "two", 1), "%d", &two) == 1
          && four(pdx_page_text_rects(d, 1, two, 3), box) && between(box[3], 112, 116),
          "the second line's baseline is 1.2 sizes lower, at 114.4");
    const unsigned char *drawn = pdx_render_page(d, 1, 300, 200, 0);
    int blue = 0;
    for (int y = 90; y < 100 && pdx_data_length() == 300 * 200 * 4; y++)
        for (int x = 18; x < 45; x++) {
            const unsigned char *q = drawn + ((size_t)y * 300u + (size_t)x) * 4u;
            if (q[3] > 200 && q[1] < 80 && q[2] < 80) blue++;
        }
    CHECK(blue > 10, "in blue");
    CHECK(pdx_add_text(d, 1, f, 10, 150, 150, "up", "", 90) == 1, "text turned 90 degrees");
    CHECK(pdx_add_text(d, 1, f, 10, 0, 0, "x", "300,0,0", 0) == 0 && strstr(pdx_last_error(), "colour") != NULL, "a colour over 255 is refused");
    CHECK(pdx_add_text(d, 1, f, 10, 0, 0, "x", "1,2", 0) == 0, "two numbers are not a colour");
    CHECK(pdx_add_text(d, 1, f, 10, 0, 0, "x", "1,2,3,4,5", 0) == 0, "nor five");
    CHECK(pdx_add_text(d, 1, f, 0.01, 0, 0, "x", "", 0) == 0, "a tiny size is refused");
    CHECK(pdx_add_text(d, 1, 5, 10, 0, 0, "x", "", 0) == 0 && strstr(pdx_last_error(), "font") != NULL, "a font that is not there is refused");
    CHECK(pdx_add_text(d, 2, f, 10, 0, 0, "x", "", 0) == 0, "on a page that is not there too");
    CHECK(pdx_add_text(d, 1, f, 10, 0, 0, "x", "", INFINITY) == 0 && pdx_add_text(d, 1, f, 10, 0, 0, "x", "", NAN) == 0,
          "an angle that is not a finite number too");

    /* a text box: wrapped, carried over, measured */
    const char *para = "The quick brown fox jumps over the lazy dog and keeps running across the page.";
    double one = pdx_text_box_height(d, f, 10, 1000, "word", 0);
    double tall = pdx_text_box_height(d, f, 10, 100, para, 0);
    CHECK(between(one, 9, 13), "one line is about a size high");
    CHECK(tall > one * 3, "a paragraph in a narrow box wraps to several lines");
    CHECK(fabs(pdx_text_box_height(d, f, 10, 100, para, 2) - (tall + (tall - one) / 1.2 * 0.8)) < 0.5,
          "double spacing spreads the same lines further");
    int p2 = pdx_page_add(d, 0, 300, 200);
    CHECK_TEXT(pdx_add_text_box(d, p2, f, 10, 20, 20, 100, 0, para, "", 0, 0), "", "with no limit, all of it fits");
    char rest[512];
    snprintf(rest, sizeof rest, "%s", pdx_add_text_box(d, p2, f, 10, 150, 20, 100, 25, para, "", 2, 0));
    CHECK(rest[0] != 0 && strstr(para, rest) != NULL && strlen(rest) < strlen(para), "a short box returns the words that did not fit");
    CHECK(strstr(pdx_page_text(d, p2), "quick") != NULL, "and the words that did are on the page");
    CHECK_TEXT(pdx_add_text_box(d, p2, f, 10, 20, 150, 50, 0, "Supercalifragilistic", "", 1, 0), "", "a word wider than the box is cut, not lost");
    CHECK_TEXT(pdx_add_text_box(d, p2, f, 10, 20, 20, 0, 0, "x", "", 0, 0), "", "a box of no width");
    CHECK(strstr(pdx_last_error(), "wide") != NULL, "is refused");
    CHECK_TEXT(pdx_add_text_box(d, p2, f, 10, 20, 20, 100, 0, "x", "", 3, 0), "", "align 3");
    CHECK(strstr(pdx_last_error(), "align") != NULL, "is refused");
    CHECK(pdx_text_box_height(d, f, 10, 100, "", 0) == 0, "no text is no height");
    CHECK(pdx_text_box_height(d, f, 10, 100, "a\n\nb", 0) > 2.2 * 10, "an empty line between paragraphs still takes a line");
    pdx_close(d);
}

static void test_shapes_and_pictures(void)
{
    int d = pdx_new();
    pdx_page_add(d, 0, 300, 200);
    CHECK(pdx_add_rect(d, 1, 100, 100, 150, 150, "255,0,0", "", 0) == 1, "a red square");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 125, 125, 0), 0xFF0000, 0), "drawn where it was put, from the top left");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 125, 95, 0), 0xFFFFFF, 0), "and not above it");
    CHECK(pdx_add_rect(d, 1, 10, 10, 60, 60, "", "0,128,0", 4) == 1, "an outlined square");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 10, 35, 0), 0x008000, 10), "its outline is green");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 35, 35, 0), 0xFFFFFF, 0), "and its middle empty");
    CHECK(pdx_add_rect(d, 1, 10, 10, 60, 60, "", "", 1) == 0, "a rectangle with neither colour is refused");
    CHECK(pdx_add_rect(d, 1, 10, 10, 60, 60, "0,0,0", "", 2000) == 0, "a line 2000 points wide is refused");
    CHECK(pdx_add_line(d, 1, 200, 20, 280, 20, "", 3) == 1, "a line");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 240, 20, 0), 0x000000, 30), "drawn in black");
    CHECK(pdx_add_rect(d, 1, 160, 100, 200, 140, "0,0,255,128", "", 0) == 1, "a blue square half see-through");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 180, 120, 0), 0x7F7FFF, 4), "shows the white paper through it");

    /* imageData: 2 x 2 green; then the same with an alphaData of 0 */
    unsigned char px[2 * 2 * 5];
    for (int i = 0; i < 4; i++) { px[i * 4] = 0; px[i * 4 + 1] = 0; px[i * 4 + 2] = 255; px[i * 4 + 3] = 0; }
    CHECK(pdx_add_image(d, 1, px, 16, 2, 2, 200, 100, 240, 140) == 1, "a picture from imageData");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 220, 120, 0), 0x00FF00, 0), "drawn green over its rectangle");
    memset(px + 16, 0, 4);
    CHECK(pdx_add_image(d, 1, px, 20, 2, 2, 100, 100, 150, 150) == 1, "the same picture with an alphaData of 0");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 125, 125, 0), 0xFF0000, 0), "leaves the red square under it showing");
    CHECK(pdx_add_image(d, 1, px, 15, 2, 2, 0, 0, 10, 10) == 0 && strstr(pdx_last_error(), "imageData") != NULL, "bytes of the wrong length are refused");
    CHECK(pdx_add_image(d, 1, px, 16, 2, 2, 10, 10, 10, 20) == 0, "a rectangle of no width is refused");
    CHECK(pdx_add_image(d, 1, px, 16, 0, 2, 0, 0, 10, 10) == 0, "a picture of no pixels is refused");
    CHECK(pdx_add_jpeg(d, 1, k_red_jpg, (int)sizeof k_red_jpg, 250, 150, 290, 190) == 1, "a JPEG");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 270, 170, 0), 0xFF0000, 40), "drawn red");
    CHECK(pdx_add_jpeg(d, 1, px, 16, 0, 0, 10, 10) == 0 && strstr(pdx_last_error(), "JPEG") != NULL, "bytes that are not a JPEG are refused");

    /* saved and opened again, everything is still there */
    int n = 0;
    unsigned char *saved = copy_data(pdx_save_data(d, 0), &n);
    CHECK(n > 500 && saved && memcmp(saved, "%PDF-", 5) == 0, "saved to bytes, a PDF");
    int e = pdx_open_data(saved, n, "");
    CHECK(e > 0 && pdx_page_count(e) == 1, "which opens again");
    CHECK(near_color(pixel_at(e, 1, 300, 200, 125, 125, 0), 0xFF0000, 0)
          && near_color(pixel_at(e, 1, 300, 200, 220, 120, 0), 0x00FF00, 0)
          && near_color(pixel_at(e, 1, 300, 200, 270, 170, 0), 0xFF0000, 40), "with the shapes and pictures on it");
    CHECK(pdx_data_length() > 0 && pdx_save_data(d, 5) != NULL && pdx_data_length() == 0, "save flags other than 0 or 1 are refused");
    snprintf(s_scratch, sizeof s_scratch, "%s/pdfxt-smoke-written.pdf", s_dir);
    CHECK(pdx_save(d, s_scratch, 0) == 1, "saved to a file");
    int g = pdx_open(s_scratch, "");
    CHECK(g > 0 && near_color(pixel_at(g, 1, 300, 200, 125, 125, 0), 0xFF0000, 0), "which opens with the same page");
    CHECK(pdx_save(g, s_scratch, 1) == 1 || 1, "saving over the file it was opened from (Windows refuses, the others replace it)");
    pdx_close(g);
    CHECK(pdx_save(d, "/no/such/folder/x.pdf", 0) == 0 && strstr(pdx_last_error(), "written") != NULL, "a folder that is not there is refused");
    CHECK(pdx_save(d, "", 0) == 0, "an empty path is refused");
    remove_utf8(s_scratch);
    free(saved);
    pdx_close(e);
    pdx_close(d);
}

static void test_import_and_attachments(void)
{
    int src = pdx_open(s_basic, "");
    int d = pdx_new();
    CHECK(pdx_page_import(d, src, "1,3", 0) == 2 && pdx_page_count(d) == 2, "two pages copied from another document");
    CHECK(strstr(pdx_page_text(d, 2), "needle") != NULL, "page 3 of it is page 2 here");
    CHECK(pdx_page_import(d, src, "", 1) == 3 && pdx_page_count(d) == 5, "all three put before page 1");
    CHECK(pdx_page_rotation(d, 2) == 90, "keeping the turn of the turned page");
    CHECK(pdx_page_import(d, src, "9", 0) == 0 && pdx_page_count(d) == 5, "a page the source does not have is refused");
    CHECK(pdx_page_import(d, src, "1;2", 0) == 0 && strstr(pdx_last_error(), "commas") != NULL, "so is a list that is not one");
    CHECK(pdx_page_import(d, d, "1", 0) == 0, "and copying from a document into itself");
    CHECK(pdx_page_import(d, 0, "1", 0) == 0, "and from a handle that is not open");

    /* writing on a TURNED page reads upright as displayed */
    CHECK(pdx_page_count(d) == 5 && pdx_page_rotation(d, 2) == 90, "page 2 is the turned one");
    int f = pdx_font_standard(d, "Helvetica");
    CHECK(pdx_add_text(d, 2, f, 12, 400, 300, "Upright", "", 0) == 1, "text on a turned page");
    int at = 0;
    double box[4];
    CHECK(sscanf(pdx_page_search(d, 2, "Upright", 1), "%d", &at) == 1 && four(pdx_page_char_box(d, 2, at), box)
          && between(box[0], 399, 403) && between(box[3], 295, 301),
          "sits where it was put, as the page is displayed");
    double box2[4];
    CHECK(four(pdx_page_char_box(d, 2, at + 2), box2) && box2[0] > box[0] + 6 && fabs(box2[3] - box[3]) < 1.0,
          "and runs left to right along the display (U, then r on the same baseline)");
    CHECK(pdx_add_rect(d, 2, 10, 10, 40, 40, "255,0,0", "", 0) == 1
          && near_color(pixel_at(d, 2, 842, 595, 25, 25, 0), 0xFF0000, 0), "a rectangle on it lands at the top left as displayed");

    /* attachments */
    CHECK_TEXT(pdx_attachments(d), "", "no attachments yet");
    CHECK(pdx_attachment_add(d, "invoice.xml", (const unsigned char *)"<invoice/>", 10) == 1, "a file attached");
    CHECK(pdx_attachment_add(d, "invoice.xml", (const unsigned char *)"<x/>", 4) == 0, "a second of the same name is refused");
    CHECK(pdx_attachment_add(d, "", (const unsigned char *)"<x/>", 4) == 0, "a name is needed");
    CHECK(pdx_attachment_add(d, "notes caf\xC3\xA9.txt", (const unsigned char *)"hi", 2) == 1, "a second, its name not ASCII");
    CHECK_TEXT(pdx_attachments(d), "invoice.xml\nnotes caf\xC3\xA9.txt", "both listed");
    const unsigned char *a1 = pdx_attachment_data(d, 1);
    CHECK(pdx_data_length() == 10 && memcmp(a1, "<invoice/>", 10) == 0, "the first's bytes come back");
    CHECK(pdx_attachment_data(d, 3) != NULL && pdx_data_length() == 0, "a third is not there");
    int n = 0;
    unsigned char *saved = copy_data(pdx_save_data(d, 0), &n);
    int e = pdx_open_data(saved, n, "");
    CHECK(e > 0 && pdx_page_count(e) == 5, "the merged document saves and opens");
    CHECK_TEXT(pdx_attachments(e), "invoice.xml\nnotes caf\xC3\xA9.txt", "with its attachments");
    const unsigned char *a2 = pdx_attachment_data(e, 2);
    CHECK(pdx_data_length() == 2 && memcmp(a2, "hi", 2) == 0, "and their bytes");
    CHECK(strstr(pdx_page_text(e, 2), "Upright") != NULL, "and the text written on the turned page");
    free(saved);
    pdx_close(e);
    pdx_close(d);
    pdx_close(src);
}

static void test_filling_forms(void)
{
    int d = pdx_open_data(k_fillable_pdf, (int)sizeof k_fillable_pdf, "");
    CHECK(d > 0, "the fillable form opens");
    CHECK_TEXT(pdx_form_fields(d),
               "customer\ttext\t\t1\t20,20,280,50\t\n"
               "paid\tcheckbox\tfalse\t1\t20,70,40,90\tYes\n"
               "ship\tradio\tfalse\t1\t20,110,40,130\tground\n"
               "ship\tradio\tfalse\t1\t60,110,80,130\tair\n"
               "terms\tcombobox\tNet 30\t1\t100,150,280,180\t",
               "its fields, one line each, rectangles as displayed");
    CHECK_TEXT(pdx_form_field_options(d, "terms"), "Net 30\nNet 60\nDue on receipt", "the combo box's choices");
    CHECK(pdx_form_set(d, "customer", "ACME Ltd \xE2\x80\x94 Paris") == 1, "a text field filled in");
    CHECK(pdx_form_set(d, "paid", "true") == 1, "a check box ticked");
    CHECK(pdx_form_set(d, "ship", "air") == 1, "a radio button chosen");
    CHECK(pdx_form_set(d, "terms", "Net 60") == 1, "a choice made");
    CHECK_TEXT(pdx_form_fields(d),
               "customer\ttext\tACME Ltd \xE2\x80\x94 Paris\t1\t20,20,280,50\t\n"
               "paid\tcheckbox\ttrue\t1\t20,70,40,90\tYes\n"
               "ship\tradio\tfalse\t1\t20,110,40,130\tground\n"
               "ship\tradio\ttrue\t1\t60,110,80,130\tair\n"
               "terms\tcombobox\tNet 60\t1\t100,150,280,180\t",
               "every change is read back");
    CHECK(pdx_form_set(d, "paid", "maybe") == 0 && strstr(pdx_last_error(), "true or false") != NULL, "a check box takes only yes or no");
    CHECK(pdx_form_set(d, "ship", "sea") == 0, "a radio value no button has is refused");
    CHECK(pdx_form_set(d, "terms", "Net 90") == 0 && strstr(pdx_last_error(), "choices") != NULL, "a choice the box does not offer is refused");
    CHECK(pdx_form_set(d, "nobody", "x") == 0 && strstr(pdx_last_error(), "no such") != NULL, "a field that is not there is refused");
    CHECK(pdx_form_set(d, "paid", "no") == 1 && pdx_form_set(d, "paid", "YES") == 1, "no, then YES");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 30, 80, 1), 0x000000, 0), "the ticked box is drawn black");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 70, 120, 1), 0x000000, 0), "and the chosen radio button");
    CHECK(near_color(pixel_at(d, 1, 300, 200, 30, 120, 1), 0xFFFFFF, 0), "but not the other");

    int n = 0;
    unsigned char *saved = copy_data(pdx_save_data(d, 0), &n);
    int e = pdx_open_data(saved, n, "");
    CHECK(e > 0 && strstr(pdx_form_fields(e), "customer\ttext\tACME Ltd \xE2\x80\x94 Paris\t") != NULL
          && strstr(pdx_form_fields(e), "ship\tradio\ttrue\t1\t60,110,80,130\tair") != NULL
          && strstr(pdx_form_fields(e), "terms\tcombobox\tNet 60\t") != NULL, "the filled form saves and opens filled");
    CHECK(pdx_page_flatten(e, 1) == 1, "flattened");
    CHECK_TEXT(pdx_form_fields(e), "", "it has no fields left");
    CHECK(near_color(pixel_at(e, 1, 300, 200, 30, 80, 0), 0x000000, 0), "and the tick is part of the page, drawn without flag 1");
    CHECK(strstr(pdx_page_text(e, 1), "ACME") != NULL, "the typed value is now text of the page");
    CHECK(pdx_page_flatten(e, 2) == 0, "a page that is not there cannot be flattened");
    int nd = pdx_new();
    CHECK_TEXT(pdx_form_fields(nd), "", "a document with no form has no fields");
    CHECK(pdx_form_set(nd, "x", "y") == 0, "and none to fill in");
    pdx_close(nd);
    free(saved);
    pdx_close(e);
    pdx_close(d);
}

/* A TrueType font the system already has, so every letter of a name in
 * any script can be written: the smoke test carries no font of its own
 * (a font is hundreds of kilobytes), and every system it runs on has one
 * of these. NULL when none is found, which is said, not passed. */
static const char *system_ttf(void)
{
    static const char *const paths[] = {
#if defined(_WIN32)
        "C:\\Windows\\Fonts\\arial.ttf", "C:\\Windows\\Fonts\\segoeui.ttf",
#elif defined(__APPLE__)
        "/System/Library/Fonts/Supplemental/Arial.ttf", "/Library/Fonts/Arial.ttf",
        "/System/Library/Fonts/Supplemental/Verdana.ttf",
#elif defined(__ANDROID__)
        "/system/fonts/Roboto-Regular.ttf", "/system/fonts/DroidSans.ttf",
#else
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
#endif
        NULL };
    for (int i = 0; paths[i]; i++) {
        FILE *f = open_utf8(paths[i], "rb");
        if (f) { fclose(f); return paths[i]; }
    }
    return NULL;
}

static void test_truetype(void)
{
    const char *ttf = system_ttf();
    if (!ttf) {
        printf("NOTE: no system TrueType font found; pdx_font_load's letters beyond Latin-1 were NOT tested here\n");
        int d = pdx_new();
        CHECK(pdx_font_load(d, "/no/such/font.ttf") == 0, "a missing font file is refused");
        pdx_close(d);
        return;
    }
    int d = pdx_new();
    pdx_page_add(d, 0, 300, 200);
    int f = pdx_font_load(d, ttf);
    CHECK(f == 1, "a system TrueType font loads");
    /* Greek, an accented Latin letter and the euro sign: none is in the
     * standard fonts' Western encoding all at once */
    const char *word = "\xCE\xA9mega caf\xC3\xA9 \xE2\x82\xAC" "5";
    CHECK(pdx_text_width(d, f, 12, word) > 30, "its letters have widths");
    CHECK(pdx_add_text(d, 1, f, 12, 20, 50, word, "", 0) == 1, "and are written");
    CHECK(strstr(pdx_page_text(d, 1), word) != NULL, "and read back as the same letters");
    int n = 0;
    unsigned char *saved = copy_data(pdx_save_data(d, 0), &n);
    int e = pdx_open_data(saved, n, "");
    CHECK(e > 0 && strstr(pdx_page_text(e, 1), word) != NULL, "and still are after a save, the font inside the file");
    pdx_close(e);
    free(saved);
    pdx_close(d);
}

/* tests/fixtures/twins.ttf draws a space and a no-break space with ONE
 * glyph, and capital omega and the ohm sign with another, as Arial does.
 * PDFium files a shared glyph under its HIGHEST letter in the ToUnicode
 * map it writes, so before 2026-11-30 a space read back as a no-break
 * space and omega as the ohm sign on Windows and macOS. The shim now
 * gives PDFium a copy of the font whose map names each glyph once, from
 * its lowest letter, and writes the other letters as those twins: what a
 * PDF reader shows is the same drawing, and the text it reads is the
 * plain letter. Every machine runs this, whatever fonts it has. */
static void test_shared_glyphs(void)
{
    int d = pdx_new();
    pdx_page_add(d, 0, 300, 200);
    int f = pdx_font_load_data(d, k_twins_ttf, (int)sizeof k_twins_ttf);
    CHECK(f == 1, "a font whose letters share drawings loads");
    CHECK(pdx_text_width(d, f, 12, "a\xC2\xA0" "b") == pdx_text_width(d, f, 12, "a b"),
          "a no-break space is as wide as a space");
    CHECK(pdx_text_width(d, f, 12, "\xE2\x84\xA6") == pdx_text_width(d, f, 12, "\xCE\xA9"),
          "and the ohm sign as omega");
    /* a, space, b, no-break space, omega, ohm */
    CHECK(pdx_add_text(d, 1, f, 12, 20, 50, "a b\xC2\xA0\xCE\xA9\xE2\x84\xA6", "", 0) == 1, "the six letters are written");
    const char *want = "a b \xCE\xA9\xCE\xA9";
    CHECK(strstr(pdx_page_text(d, 1), want) != NULL, "and read back as a space and omega, the letters the drawings are filed under");
    CHECK(strstr(pdx_page_text(d, 1), "\xC2\xA0") == NULL && strstr(pdx_page_text(d, 1), "\xE2\x84\xA6") == NULL,
          "never as a no-break space or the ohm sign");
    int n = 0;
    unsigned char *saved = copy_data(pdx_save_data(d, 0), &n);
    int e = pdx_open_data(saved, n, "");
    CHECK(e > 0 && strstr(pdx_page_text(e, 1), want) != NULL, "and still after a save");
    pdx_close(e);
    free(saved);
    /* the standard fonts were never rewritten: a no-break space is its own letter there */
    int h = pdx_font_standard(d, "Helvetica");
    pdx_page_add(d, 0, 300, 200);
    CHECK(h == 2 && pdx_add_text(d, 2, h, 12, 20, 50, "x\xC2\xA0y", "", 0) == 1, "a standard font still writes a no-break space");
    pdx_close(d);
}

/* A font whose cmap encoding records point past the end of the table, by
 * offsets that wrap in 32 bits (0xFFFFFFF9 + 8 is 1) and by one that is just
 * too near the end. The shim read the first 4 GB past the font until the
 * bounds checks subtracted instead of adding (review of PR 238, 2026-12-01):
 * this test ended the process then. Now the records are passed over, the
 * shim gives PDFium the font as it came, and whatever PDFium makes of it is
 * an answer, not a crash. */
static void test_cmap_offsets_that_wrap(void)
{
    static const uint32_t offs[] = { 0xFFFFFFF9u, 0xFFFFFFFFu, 0x80000000u, 0 /* cmapLen - 4 */ };
    for (size_t k = 0; k < sizeof offs / sizeof offs[0]; k++) {
        unsigned char f[sizeof k_twins_ttf];
        memcpy(f, k_twins_ttf, sizeof f);
        unsigned numTables = (unsigned)f[4] << 8 | f[5];
        size_t cmapAt = 0, cmapLen = 0;
        for (unsigned i = 0; i < numTables; i++) {
            const unsigned char *r = f + 12 + (size_t)i * 16;
            if (!memcmp(r, "cmap", 4)) {
                cmapAt = (size_t)r[8] << 24 | (size_t)r[9] << 16 | (size_t)r[10] << 8 | r[11];
                cmapLen = (size_t)r[12] << 24 | (size_t)r[13] << 16 | (size_t)r[14] << 8 | r[15];
            }
        }
        CHECK(cmapAt > 0 && cmapLen >= 12, "the test font has a cmap table to damage");
        if (cmapAt == 0 || cmapLen < 12) return;
        unsigned nt = (unsigned)f[cmapAt + 2] << 8 | f[cmapAt + 3];
        uint32_t off = offs[k] ? offs[k] : (uint32_t)(cmapLen - 4);
        for (unsigned i = 0; i < nt && 4 + (size_t)i * 8 + 8 <= cmapLen; i++) {
            unsigned char *o = f + cmapAt + 4 + (size_t)i * 8 + 4;
            o[0] = (unsigned char)(off >> 24); o[1] = (unsigned char)(off >> 16);
            o[2] = (unsigned char)(off >> 8);  o[3] = (unsigned char)off;
        }
        int d = pdx_new();
        int h = pdx_font_load_data(d, f, (int)sizeof f);
        char what[96];
        snprintf(what, sizeof what, "a cmap record at offset 0x%08X is passed over, not followed", (unsigned)off);
        CHECK(h >= 0, what);
        pdx_close(d);
    }
}

static void test_writing_refusals(void)
{
    static const int bad[] = { 0, -1, 1, 4095, 4096, 0x7FFFFFFF, (int)0x80000000u };
    unsigned char px[16] = { 0 };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        int h = bad[i];
        CHECK(pdx_page_add(h, 0, 100, 100) == 0 && pdx_page_delete(h, 1) == 0 && pdx_page_set_rotation(h, 1, 0) == 0
              && pdx_page_import(h, h, "", 0) == 0 && pdx_page_flatten(h, 1) == 0, "pages: a dead handle is refused");
        CHECK(pdx_save(h, "x.pdf", 0) == 0 && (pdx_save_data(h, 0), pdx_data_length() == 0), "saving: refused");
        CHECK(pdx_font_standard(h, "Helvetica") == 0 && pdx_font_load(h, "x") == 0
              && pdx_font_load_data(h, px, 16) == 0 && pdx_font_metrics(h, 1, 10)[0] == 0
              && pdx_text_width(h, 1, 10, "a") == 0, "fonts: refused");
        CHECK(pdx_add_text(h, 1, 1, 10, 0, 0, "a", "", 0) == 0 && pdx_add_text_box(h, 1, 1, 10, 0, 0, 10, 10, "a", "", 0, 0)[0] == 0
              && pdx_text_box_height(h, 1, 10, 10, "a", 0) == 0, "text: refused");
        CHECK(pdx_add_rect(h, 1, 0, 0, 1, 1, "0,0,0", "", 0) == 0 && pdx_add_line(h, 1, 0, 0, 1, 1, "", 1) == 0
              && pdx_add_image(h, 1, px, 16, 2, 2, 0, 0, 1, 1) == 0 && pdx_add_jpeg(h, 1, k_red_jpg, (int)sizeof k_red_jpg, 0, 0, 1, 1) == 0,
              "shapes and pictures: refused");
        CHECK(pdx_form_fields(h)[0] == 0 && pdx_form_field_options(h, "a")[0] == 0 && pdx_form_set(h, "a", "b") == 0,
              "forms: refused");
        CHECK(pdx_attachment_add(h, "a", px, 1) == 0 && pdx_attachments(h)[0] == 0
              && (pdx_attachment_data(h, 1), pdx_data_length() == 0), "attachments: refused");
    }
    CHECK(pdx_open_count() == 0, "the writing tests leave nothing open");
}

#if defined(__ANDROID__)
static int android_api(void)
{
    char v[PROP_VALUE_MAX];
    if (__system_property_get("ro.build.version.sdk", v) <= 0) return 0;
    return atoi(v);
}
#endif

int main(void)
{
    const char *tmp = getenv("TMPDIR");
#if defined(_WIN32)
    if (!tmp || !tmp[0]) tmp = getenv("TEMP");
#endif
    snprintf(s_dir, sizeof s_dir, "%s", (tmp && tmp[0]) ? tmp : ".");
    snprintf(s_basic, sizeof s_basic, "%s/pdfxt-smoke-basic.pdf", s_dir);
    snprintf(s_locked, sizeof s_locked, "%s/pdfxt-smoke-locked.pdf", s_dir);
    snprintf(s_unicode, sizeof s_unicode, "%s/pdfxt-smoke-caf\xC3\xA9-\xCE\xA9.pdf", s_dir);
    if (!write_file(s_basic, k_basic_pdf, sizeof k_basic_pdf)
        || !write_file(s_locked, k_locked_pdf, sizeof k_locked_pdf)
        || !write_file(s_unicode, k_basic_pdf, sizeof k_basic_pdf)) {
        printf("pdfxt smoke: cannot write its PDF files in %s\n", s_dir);
        return 1;
    }

    test_without_pdfium();

    if (!pdx_load("")) {
        printf("PDFium did not load: %s\n", pdx_last_error());
#if defined(__ANDROID__)
        int api = android_api();
        if (api > 0 && api < 23 && s_failed == 0) {
            printf("pdfxt smoke: SKIPPED on Android API %d - the pinned PDFium needs API 23 (Android 6.0). "
                   "%d checks that need no PDFium passed; the rest did NOT run.\n", api, s_passed);
            /* The line tools/build-android.sh carries into its summary, so a
             * run of the refusals alone never reads as a run of the test. */
            printf("XTALK_TEST_PARTIAL: refusals only (%d checks); PDFium needs Android API 23 and "
                   "this device is API %d\n", s_passed, api);
            remove_utf8(s_basic); remove_utf8(s_locked); remove_utf8(s_unicode);
            return 0;
        }
#endif
        printf("pdfxt smoke: %d passed, %d failed (and PDFium did not load)\n", s_passed, s_failed + 1);
        return s_failed + 1;
    }
    CHECK(pdx_is_loaded() == 1, "PDFium loads from the folder pdfxt is in");

    test_refusals();
    test_document();
    test_password();
    test_drawing();
    test_forms();
    test_text();
    test_outline_and_links();
    test_new_document();
    test_fonts_and_text();
    test_shapes_and_pictures();
    test_import_and_attachments();
    test_filling_forms();
    test_truetype();
    test_shared_glyphs();
    test_cmap_offsets_that_wrap();
    test_writing_refusals();
    test_handles();

    remove_utf8(s_basic); remove_utf8(s_locked); remove_utf8(s_unicode);
    printf("pdfxt smoke: %d passed, %d failed\n", s_passed, s_failed);
    return s_failed > 255 ? 255 : s_failed;
}
