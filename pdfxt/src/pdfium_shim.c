/*
 * pdfium_shim.c
 * ----------------------------------------------------------------------------
 * The C shim of pdfxt: PDFium (the PDF engine of Chromium) behind a flat C
 * ABI that the xTalk Builder (LCB) foreign function interface can call, so
 * OpenXTalk and LiveCode-compatible engines can open a PDF, draw its pages,
 * and read its text, outline and links. box3dxt/src/box3d_shim.c is this
 * file's ancestor and its conventions are kept:
 *
 *   - A document is a positive 32-bit int handle (0 = invalid), generation
 *     tagged: a closed handle stays dead after its slot is reused.
 *   - A page is a NUMBER, 1 for the first, as script counts. So is a
 *     character of a page's text.
 *   - Every real crosses as `double`, every boolean as `int`.
 *   - A result that is text crosses as a pointer to a buffer this file owns
 *     (UTF-8), measured by pdx_text_length; a result that is bytes (a drawn
 *     page) the same way, measured by pdx_data_length. The binding copies at
 *     once and script is single-threaded. NEVER a string the engine would
 *     free: that killed box3dxt's first engine run.
 *   - A point or a rectangle of a page is in POINTS (1/72 inch) from the TOP
 *     LEFT of the page as it is displayed, y growing downwards: left, top,
 *     right, bottom, the order of an xTalk rect. A page drawn at one pixel
 *     per point has its text exactly where these say; multiply by the zoom.
 *     (PDF's own space starts bottom left and ignores the page's rotation;
 *     PDFium converts, see to_view.)
 *
 * PDFIUM IS NOT LINKED. IT IS LOADED. PDFium has no build but Google's own
 * (gn and a multi-gigabyte checkout), so pdfxt ships the pinned prebuilt
 * shared library of bblanchon/pdfium-binaries as a SECOND file beside this
 * one: pdfium.dll, pdfium.so or pdfium.dylib. This shim finds its own folder
 * and loads that file from there on first use, by full path, and resolves
 * each function by name. Three things follow:
 *   - if the file is missing, nothing crashes and nothing fails to load: every
 *     call returns 0 or empty and pdx_last_error says where it looked;
 *   - on Linux the load is RTLD_DEEPBIND. PDFium carries its own FreeType
 *     and exports it, and calls it through the PLT, so without that flag
 *     its calls would bind to the FreeType the host engine already loaded
 *     (another version, another layout). Measured on the pinned file:
 *     218 jump slots, FT_* among them, no -Bsymbolic;
 *   - the headers of the SAME pinned archive are compiled against, and each
 *     pointer is declared with typeof the header's own declaration, so a
 *     changed signature in a new pin is a compile error here.
 *
 * Safety. A PDF is a stranger's file. PDFium parses it; this build has no
 * JavaScript engine (V8) and no XFA, so a document cannot run code. What this
 * file adds: every handle and every number is validated before PDFium sees
 * it, a page drawing is bounded (PDX_MAX_SIDE, PDX_MAX_PIXELS), text results
 * are bounded, the outline walk is bounded against a cyclic file, and no
 * callback reaches script: the file reader runs inside the call that asked,
 * on the caller's thread (suite rule 1), and the form module's callbacks
 * (see "Forms" below) do nothing at all.
 *
 * PDFium is NOT thread-safe and neither is this file: one thread, the
 * script's.
 * ----------------------------------------------------------------------------
 */

#if !defined(_WIN32)
    #define _GNU_SOURCE 1          /* dladdr, RTLD_DEEPBIND, fseeko */
    /* NOT on Android: 32-bit bionic declares fseeko and ftello under a
     * 64-bit off_t only from API 24, and this file builds at API 21 (the
     * first armv7 and x86 builds, 2026-11-20, stopped right there). 64-bit
     * Android has a 64-bit off_t without it; on 32-bit, off_t still holds
     * every position below PDX_MAX_FILE, and a larger file is refused by
     * the seek to its end rather than by the size check. */
    #if !defined(__ANDROID__)
        #define _FILE_OFFSET_BITS 64
    #endif
#endif

#include "fpdfview.h"
#include "fpdf_annot.h"
#include "fpdf_attachment.h"
#include "fpdf_doc.h"
#include "fpdf_edit.h"
#include "fpdf_flatten.h"
#include "fpdf_formfill.h"
#include "fpdf_ppo.h"
#include "fpdf_save.h"
#include "fpdf_text.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
    #define LC_API __declspec(dllexport)
#else
    #include <dlfcn.h>
    #define LC_API __attribute__((visibility("default")))
#endif

/* Bump when the exported ABI changes; src/pdfxt.lcb's checkABI() names the
 * same number and refuses a library that answers another. */
#define PDX_ABI_VERSION 2

/* The PDFium this was compiled against, as bblanchon/pdfium-binaries names
 * its release. CMakeLists.txt passes the pin it fetched. */
#ifndef PDX_PDFIUM_PIN
    #define PDX_PDFIUM_PIN "unknown"
#endif

/* THE LIMITS. Each is far above what a viewer asks for and is named in the
 * API page; a request outside one is refused like any other bad argument.
 *
 *   one side of a drawing           1 .. 16384 pixels
 *   a whole drawing                 40 000 000 pixels (160 MB as imageData)
 *   the page a region is cut from   1 .. 1 000 000 pixels a side
 *   a file                          2 GB less a byte (PDFium's reader takes
 *                                   an unsigned long, 32 bits on Windows)
 *   a text result                   64 MB
 *   an outline                      100 000 entries, 64 levels deep
 *   open documents                  4095
 *
 * and for writing (ABI 2):
 *   a new page                      1 .. 14400 points a side (200 inches,
 *                                   the PDF specification's own limit)
 *   a font file                     32 MB; 256 fonts a document
 *   a size of text                  0.1 .. 10000 points
 *   a line's width                  0 .. 1000 points
 *   a text to place                 1 MB
 *   an attachment's name            1024 bytes
 */
#define PDX_MAX_SIDE      16384
#define PDX_MAX_PIXELS    40000000
#define PDX_MAX_ZOOMED    1000000
#define PDX_MAX_FILE      2147483647L
#define PDX_MAX_TEXT      (64u * 1024u * 1024u)
#define PDX_MAX_OUTLINE   100000
#define PDX_MAX_DEPTH     64
#define PDX_MAX_DOCS      4095   /* slot + 1 must fit PDX_H_SLOT_BITS */
#define PDX_MAX_PAGE_SIDE 14400.0
#define PDX_MAX_FONT_FILE (32L * 1024L * 1024L)
#define PDX_MAX_FONTS     256
#define PDX_MAX_PLACE     (1024u * 1024u)
#define PDX_MAX_NAME      1024

/* ------------------------------------------------------------------ */
/* The last refusal, for pdfLastError(). A short text, or "".          */
/* ------------------------------------------------------------------ */
static char s_error[512] = "";
static int fail(const char *why)
{
    snprintf(s_error, sizeof s_error, "%s", why);
    return 0;
}
static void ok_clear(void) { s_error[0] = 0; }

/* ------------------------------------------------------------------ */
/* PDFium, loaded by name.                                             */
/* ------------------------------------------------------------------ */
#define PDX_SYMBOLS(X)                \
    X(FPDF_InitLibraryWithConfig)     \
    X(FPDF_DestroyLibrary)            \
    X(FPDF_GetLastError)              \
    X(FPDF_LoadCustomDocument)        \
    X(FPDF_LoadMemDocument64)         \
    X(FPDF_CloseDocument)             \
    X(FPDF_GetPageCount)              \
    X(FPDF_GetFileVersion)            \
    X(FPDF_GetDocPermissions)         \
    X(FPDF_GetMetaText)               \
    X(FPDF_GetPageLabel)              \
    X(FPDF_GetPageSizeByIndexF)       \
    X(FPDF_LoadPage)                  \
    X(FPDF_ClosePage)                 \
    X(FPDF_GetPageWidthF)             \
    X(FPDF_GetPageHeightF)            \
    X(FPDFPage_GetRotation)           \
    X(FPDF_PageToDevice)              \
    X(FPDF_DeviceToPage)              \
    X(FPDFBitmap_CreateEx)            \
    X(FPDFBitmap_FillRect)            \
    X(FPDFBitmap_Destroy)             \
    X(FPDF_RenderPageBitmap)          \
    X(FPDFDOC_InitFormFillEnvironment) \
    X(FPDFDOC_ExitFormFillEnvironment) \
    X(FORM_OnAfterLoadPage)           \
    X(FORM_OnBeforeClosePage)         \
    X(FPDF_FFLDraw)                   \
    X(FPDFText_LoadPage)              \
    X(FPDFText_ClosePage)             \
    X(FPDFText_CountChars)            \
    X(FPDFText_GetText)               \
    X(FPDFText_GetBoundedText)        \
    X(FPDFText_GetCharBox)            \
    X(FPDFText_GetCharIndexAtPos)     \
    X(FPDFText_CountRects)            \
    X(FPDFText_GetRect)               \
    X(FPDFText_FindStart)             \
    X(FPDFText_FindNext)              \
    X(FPDFText_GetSchResultIndex)     \
    X(FPDFText_GetSchCount)           \
    X(FPDFText_FindClose)             \
    X(FPDFBookmark_GetFirstChild)     \
    X(FPDFBookmark_GetNextSibling)    \
    X(FPDFBookmark_GetTitle)          \
    X(FPDFBookmark_GetDest)           \
    X(FPDFBookmark_GetAction)         \
    X(FPDFAction_GetType)             \
    X(FPDFAction_GetDest)             \
    X(FPDFAction_GetURIPath)          \
    X(FPDFDest_GetDestPageIndex)      \
    X(FPDFLink_Enumerate)             \
    X(FPDFLink_GetAnnotRect)          \
    X(FPDFLink_GetDest)               \
    X(FPDFLink_GetAction)             \
    /* writing (ABI 2): see "Writing" at the end of this file */ \
    X(FPDF_CreateNewDocument)         \
    X(FPDFPage_New)                   \
    X(FPDFPage_Delete)                \
    X(FPDFPage_SetRotation)           \
    X(FPDFPage_GenerateContent)       \
    X(FPDFPage_InsertObject)          \
    X(FPDFPage_Flatten)               \
    X(FPDF_ImportPages)               \
    X(FPDF_SaveAsCopy)                \
    X(FPDFText_LoadStandardFont)      \
    X(FPDFText_LoadFont)              \
    X(FPDFFont_Close)                 \
    X(FPDFFont_GetAscent)             \
    X(FPDFFont_GetDescent)            \
    X(FPDFFont_GetGlyphWidth)         \
    X(FPDFPageObj_CreateTextObj)      \
    X(FPDFText_SetText)               \
    X(FPDFPageObj_Transform)          \
    X(FPDFPageObj_Destroy)            \
    X(FPDFPageObj_SetFillColor)       \
    X(FPDFPageObj_SetStrokeColor)     \
    X(FPDFPageObj_SetStrokeWidth)     \
    X(FPDFPageObj_CreateNewPath)      \
    X(FPDFPath_LineTo)                \
    X(FPDFPath_Close)                 \
    X(FPDFPath_SetDrawMode)           \
    X(FPDFPageObj_NewImageObj)        \
    X(FPDFImageObj_SetBitmap)         \
    X(FPDFImageObj_LoadJpegFileInline) \
    X(FPDFImageObj_SetMatrix)         \
    X(FPDFPage_GetAnnotCount)         \
    X(FPDFPage_GetAnnot)              \
    X(FPDFPage_CloseAnnot)            \
    X(FPDFAnnot_GetSubtype)           \
    X(FPDFAnnot_GetRect)              \
    X(FPDFAnnot_GetFormFieldName)     \
    X(FPDFAnnot_GetFormFieldType)     \
    X(FPDFAnnot_GetFormFieldValue)    \
    X(FPDFAnnot_GetFormFieldExportValue) \
    X(FPDFAnnot_IsChecked)            \
    X(FPDFAnnot_GetOptionCount)       \
    X(FPDFAnnot_GetOptionLabel)       \
    X(FORM_SetFocusedAnnot)           \
    X(FORM_SelectAllText)             \
    X(FORM_ReplaceSelection)          \
    X(FORM_SetIndexSelected)          \
    X(FORM_ForceToKillFocus)          \
    X(FORM_OnLButtonDown)             \
    X(FORM_OnLButtonUp)               \
    X(FPDFDoc_AddAttachment)          \
    X(FPDFAttachment_SetFile)         \
    X(FPDFDoc_GetAttachmentCount)     \
    X(FPDFDoc_GetAttachment)          \
    X(FPDFAttachment_GetName)         \
    X(FPDFAttachment_GetFile)

/* One pointer per function, typed by the pinned header's own declaration. */
#define PDX_DECLARE(name) static __typeof__(name) *p_##name = NULL;
PDX_SYMBOLS(PDX_DECLARE)

#if defined(_WIN32)
    typedef HMODULE pdx_lib;
#else
    typedef void *pdx_lib;
#endif
static pdx_lib s_lib = NULL;      /* the loaded PDFium, never unloaded     */
static int s_inited = 0;          /* FPDF_InitLibraryWithConfig has run    */

#define PDX_PATH_MAX 4096

#if defined(_WIN32)
static wchar_t *widen(const char *utf8)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t *w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (!w) return NULL;
    if (MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, n) <= 0) { free(w); return NULL; }
    return w;
}
#endif

/* The folder this library was loaded from, UTF-8, no trailing separator. */
static int own_folder(char *out, size_t cap)
{
#if defined(_WIN32)
    HMODULE self = NULL;
    wchar_t wide[PDX_PATH_MAX];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(void *)&own_folder, &self))
        return 0;
    DWORD n = GetModuleFileNameW(self, wide, PDX_PATH_MAX);
    if (n == 0 || n >= PDX_PATH_MAX) return 0;
    while (n > 0 && wide[n - 1] != L'\\' && wide[n - 1] != L'/') n--;
    if (n == 0) return 0;
    wide[n - 1] = 0;
    return WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, (int)cap, NULL, NULL) > 0;
#else
    Dl_info info;
    if (!dladdr((void *)&own_folder, &info) || !info.dli_fname) return 0;
    const char *slash = strrchr(info.dli_fname, '/');
    if (!slash) return 0;
    size_t n = (size_t)(slash - info.dli_fname);
    if (n == 0) n = 1;                       /* "/lib.so" lives in "/" */
    if (n >= cap) return 0;
    memcpy(out, info.dli_fname, n);
    out[n] = 0;
    return 1;
#endif
}

static pdx_lib open_library(const char *path)
{
#if defined(_WIN32)
    wchar_t *w = widen(path);
    if (!w) return NULL;
    /* The altered search path looks for PDFium's own imports beside IT; it
     * has none but system DLLs, and a full path names exactly one file. */
    HMODULE h = LoadLibraryExW(w, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    free(w);
    return h;
#else
    int flags = RTLD_NOW | RTLD_LOCAL;
    /* See the header: PDFium must bind to its OWN FreeType. The sanitizers'
     * runtime refuses RTLD_DEEPBIND (it would hide their malloc), and a test
     * process has loaded no other FreeType, so a sanitized build goes
     * without. bionic and macOS have no such flag and no such problem: both
     * resolve a library's own symbols first. */
    #if defined(RTLD_DEEPBIND) && !defined(__SANITIZE_ADDRESS__) && !defined(PDX_NO_DEEPBIND)
    flags |= RTLD_DEEPBIND;
    #endif
    return dlopen(path, flags);
#endif
}

static void *find_symbol(pdx_lib lib, const char *name)
{
#if defined(_WIN32)
    return (void *)GetProcAddress(lib, name);
#else
    return dlsym(lib, name);
#endif
}

/* The names PDFium's file may have, most likely first. The suite's tree
 * holds every library under its bare name ("pdfium.so"); the upstream
 * archive and Android's packager (which adds "lib") spell it "libpdfium". */
#if defined(_WIN32)
    static const char *const k_names[] = { "pdfium.dll", NULL };
    #define PDX_SEP "\\"
#elif defined(__APPLE__)
    static const char *const k_names[] = { "pdfium.dylib", "libpdfium.dylib", NULL };
    #define PDX_SEP "/"
#else
    static const char *const k_names[] = { "pdfium.so", "libpdfium.so", NULL };
    #define PDX_SEP "/"
#endif

static int resolve_all(pdx_lib lib, const char **missing)
{
#define PDX_RESOLVE(name)                                            \
    p_##name = (__typeof__(name) *)find_symbol(lib, #name);          \
    if (!p_##name) { *missing = #name; return 0; }
    PDX_SYMBOLS(PDX_RESOLVE)
    return 1;
}

static void forget_all(void)
{
#define PDX_FORGET(name) p_##name = NULL;
    PDX_SYMBOLS(PDX_FORGET)
}

static int init_library(void)
{
    if (s_inited) return 1;
    FPDF_LIBRARY_CONFIG config;
    memset(&config, 0, sizeof config);
    config.version = 2;               /* no V8 in this build: the rest is 0 */
    p_FPDF_InitLibraryWithConfig(&config);
    s_inited = 1;
    return 1;
}

/* Load PDFium from `folder` ("" or NULL: this library's own folder). */
static int load_from(const char *folder)
{
    char own[PDX_PATH_MAX];
    char path[PDX_PATH_MAX + 32];
    if (s_lib) return init_library();
    if (!folder || !folder[0]) {
        if (!own_folder(own, sizeof own)) {
            own[0] = 0;
        }
        folder = own;
    }
    if (strlen(folder) >= PDX_PATH_MAX) return fail("the folder path is too long");
    pdx_lib lib = NULL;
    if (folder[0]) {
        for (int i = 0; k_names[i] && !lib; i++) {
            snprintf(path, sizeof path, "%s%s%s", folder, PDX_SEP, k_names[i]);
            lib = open_library(path);
        }
    }
    /* NEVER by bare name. Android carries a PDFium of its own
     * (libpdfium.so under /system, another build with another surface), and a
     * bare "libpdfium.so" finds THAT one: the first Android 6.0 run
     * (2026-11-20) loaded it for a folder that held nothing. A library that
     * stays inside its APK needs no bare name either: this library's own
     * path is then "<apk>!/lib/<abi>/libpdfxt.so", and the linker opens the
     * sibling path built from it (Android 6.0 and later, which PDFium needs
     * anyway). */
    if (!lib) {
        snprintf(s_error, sizeof s_error,
                 "the PDFium library (%s) was not found or could not be loaded in: %.300s",
                 k_names[0], folder[0] ? folder : "(the folder of pdfxt could not be found)");
        return 0;
    }
    const char *missing = NULL;
    if (!resolve_all(lib, &missing)) {
        /* Not the pinned PDFium. Leave it loaded (unloading a library that
         * ran initialisers is the riskier act) but use none of it. */
        forget_all();
        snprintf(s_error, sizeof s_error,
                 "the PDFium library found has no %s: it is not the build pdfxt was made for (%s)",
                 missing, PDX_PDFIUM_PIN);
        return 0;
    }
    s_lib = lib;
    return init_library();
}

/* Every export that needs PDFium starts here. */
static int ready(void)
{
    if (s_lib && s_inited) return 1;
    return load_from(NULL);
}

/* ------------------------------------------------------------------ */
/* Documents: the handle table.                                        */
/* A handle packs an 11-bit generation above a 12-bit slot number      */
/* (slot + 1). A slot whose generation would wrap is retired, never    */
/* reused (box3dxt's change: the 2048th reuse would hand out the bits  */
/* of the first handle again).                                         */
/* ------------------------------------------------------------------ */
#define PDX_H_SLOT_BITS 12
#define PDX_H_SLOT_MASK 0xFFF
#define PDX_H_GEN_MASK  0x7FF

typedef struct pdx_doc {
    FPDF_DOCUMENT doc;
    FILE *fp;                    /* a document opened from a path        */
    unsigned char *mem;          /* a document opened from bytes (ours)  */
    FPDF_FILEACCESS access;      /* must outlive doc: it lives here      */
    int pages;
    /* ONE loaded page, kept between calls: a viewer asks many things of
     * the page it shows, and loading is the expensive part. */
    int pageNo;                  /* 1-based; 0 = none loaded             */
    FPDF_PAGE page;
    FPDF_TEXTPAGE text;          /* loaded on first text call, or NULL   */
    /* The form module (see "Forms"): its callbacks must outlive it, so
     * they live here too. formPage is 1 once the loaded page has been told
     * to it, which happens on the first drawing that draws form fields. */
    FPDF_FORMFILLINFO forms;
    FPDF_FORMHANDLE form;        /* NULL if PDFium would not start it    */
    int formPage;
    /* Writing (ABI 2). dirty: objects were added to the loaded page and
     * its content stream is not yet written (commit_page writes it before
     * the page closes, before a save, an import or a flatten). The fonts
     * a script loaded, numbered from 1, closed with the document. */
    int dirty;
    int fontCount;
    FPDF_FONT fonts[PDX_MAX_FONTS];
    struct pdx_twins *twins[PDX_MAX_FONTS];  /* NULL for most fonts: see "Fonts" */
} pdx_doc;

static pdx_doc *s_docs[PDX_MAX_DOCS];
static unsigned short s_gen[PDX_MAX_DOCS];
static unsigned char s_retired[PDX_MAX_DOCS];
static int s_slots = 0;          /* slots ever used                      */
static int s_open = 0;           /* documents open now                   */

static pdx_doc *doc_of(int h)
{
    if (h <= 0) return NULL;
    int idx = (h & PDX_H_SLOT_MASK) - 1;
    unsigned gen = ((unsigned)h >> PDX_H_SLOT_BITS) & PDX_H_GEN_MASK;
    if (idx < 0 || idx >= s_slots) return NULL;
    if (!s_docs[idx] || s_gen[idx] != gen) return NULL;
    return s_docs[idx];
}

static int doc_add(pdx_doc *d)
{
    int idx = -1;
    for (int i = 0; i < s_slots; i++) {
        if (!s_docs[i] && !s_retired[i]) { idx = i; break; }
    }
    if (idx < 0) {
        if (s_slots >= PDX_MAX_DOCS) return 0;
        idx = s_slots++;
    }
    s_docs[idx] = d;
    s_open++;
    return (int)(((unsigned)s_gen[idx] << PDX_H_SLOT_BITS) | (unsigned)(idx + 1));
}

/* Write what was added to the loaded page into its content stream. PDFium
 * draws and reads page objects from memory, so only what leaves memory (a
 * save, an import, a flatten, the page closing) needs this. */
static void commit_page(pdx_doc *d)
{
    if (d->dirty && d->page) p_FPDFPage_GenerateContent(d->page);
    d->dirty = 0;
}

static void drop_page(pdx_doc *d)
{
    commit_page(d);
    if (d->text) { p_FPDFText_ClosePage(d->text); d->text = NULL; }
    if (d->formPage) {
        /* before the page closes, as fpdf_formfill.h asks */
        if (d->page && d->form) p_FORM_OnBeforeClosePage(d->page, d->form);
        d->formPage = 0;
    }
    if (d->page) { p_FPDF_ClosePage(d->page); d->page = NULL; }
    d->pageNo = 0;
}

/* A loaded TrueType font's letters that share their drawing with a lower
 * letter (see "Fonts"): from[i] is written as to[i], sorted by from. */
typedef struct pdx_twins {
    size_t n;
    uint32_t *from;
    uint32_t *to;
} pdx_twins;

static void twins_free(pdx_twins *t)
{
    if (!t) return;
    free(t->from);
    free(t->to);
    free(t);
}

static void doc_destroy(pdx_doc *d)
{
    drop_page(d);
    /* the pages first, then the fonts and the form module, then the document */
    for (int i = 0; i < d->fontCount; i++) {
        if (d->fonts[i]) p_FPDFFont_Close(d->fonts[i]);
        d->fonts[i] = NULL;
        twins_free(d->twins[i]);
        d->twins[i] = NULL;
    }
    d->fontCount = 0;
    if (d->form) { p_FPDFDOC_ExitFormFillEnvironment(d->form); d->form = NULL; }
    if (d->doc) p_FPDF_CloseDocument(d->doc);
    if (d->fp) fclose(d->fp);
    free(d->mem);
    free(d);
}

static void doc_free_slot(int idx)
{
    doc_destroy(s_docs[idx]);
    s_docs[idx] = NULL;
    s_open--;
    if (s_gen[idx] >= PDX_H_GEN_MASK) s_retired[idx] = 1;
    else s_gen[idx] = (unsigned short)(s_gen[idx] + 1);
}

/* The document and one of its pages, loaded. */
static pdx_doc *page_of(int h, int pageNo)
{
    pdx_doc *d = doc_of(h);
    if (!d) { fail("not an open document"); return NULL; }
    if (pageNo < 1 || pageNo > d->pages) { fail("no such page"); return NULL; }
    if (d->pageNo != pageNo) {
        drop_page(d);
        d->page = p_FPDF_LoadPage(d->doc, pageNo - 1);
        if (!d->page) { fail("the page could not be loaded"); return NULL; }
        d->pageNo = pageNo;
    }
    return d;
}

static pdx_doc *text_of(int h, int pageNo)
{
    pdx_doc *d = page_of(h, pageNo);
    if (!d) return NULL;
    if (!d->text) {
        d->text = p_FPDFText_LoadPage(d->page);
        if (!d->text) { fail("the page's text could not be read"); return NULL; }
    }
    return d;
}

/* ------------------------------------------------------------------ */
/* Results: one text buffer, one byte buffer.                          */
/* ------------------------------------------------------------------ */
static char *s_text = NULL;
static size_t s_textLen = 0, s_textCap = 0;
static int s_textFull = 0;        /* a result hit PDX_MAX_TEXT            */
static char s_empty[1] = "";

static void tb_reset(void) { s_textLen = 0; s_textFull = 0; if (s_text) s_text[0] = 0; }

static int tb_room(size_t more)
{
    if (s_textFull) return 0;
    if (s_textLen + more + 1 > PDX_MAX_TEXT) { s_textFull = 1; return 0; }
    if (s_textLen + more + 1 > s_textCap) {
        size_t nc = s_textCap ? s_textCap : 4096;
        while (nc < s_textLen + more + 1) nc *= 2;
        char *nt = (char *)realloc(s_text, nc);
        if (!nt) { s_textFull = 1; return 0; }
        s_text = nt; s_textCap = nc;
    }
    return 1;
}

static void tb_bytes(const char *p, size_t n)
{
    if (!tb_room(n)) return;
    memcpy(s_text + s_textLen, p, n);
    s_textLen += n;
    s_text[s_textLen] = 0;
}
static void tb_str(const char *p) { tb_bytes(p, strlen(p)); }
static void tb_char(char c) { tb_bytes(&c, 1); }

static void tb_int(long v)
{
    char b[32];
    snprintf(b, sizeof b, "%ld", v);
    tb_str(b);
}

/* A number with at most two decimals and a "." in every locale (an engine
 * built on GTK calls setlocale, and "1,5" would be two items): made from
 * integers, so no locale is ever asked. */
static void tb_num(double v)
{
    char b[48];
    if (!isfinite(v)) { tb_char('0'); return; }
    if (v > 1.0e12) v = 1.0e12;
    if (v < -1.0e12) v = -1.0e12;
    long long h = llround(v * 100.0);
    const char *sign = h < 0 ? "-" : "";
    if (h < 0) h = -h;
    long long whole = h / 100;
    int frac = (int)(h % 100);
    if (frac == 0) snprintf(b, sizeof b, "%s%lld", sign, whole);
    else if (frac % 10 == 0) snprintf(b, sizeof b, "%s%lld.%d", sign, whole, frac / 10);
    else snprintf(b, sizeof b, "%s%lld.%02d", sign, whole, frac);
    tb_str(b);
}

static void tb_codepoint(unsigned cp)
{
    char b[4];
    if (cp < 0x80) { b[0] = (char)cp; tb_bytes(b, 1); }
    else if (cp < 0x800) {
        b[0] = (char)(0xC0 | (cp >> 6)); b[1] = (char)(0x80 | (cp & 0x3F));
        tb_bytes(b, 2);
    } else if (cp < 0x10000) {
        b[0] = (char)(0xE0 | (cp >> 12)); b[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (char)(0x80 | (cp & 0x3F));
        tb_bytes(b, 3);
    } else {
        b[0] = (char)(0xF0 | (cp >> 18)); b[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        b[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[3] = (char)(0x80 | (cp & 0x3F));
        tb_bytes(b, 4);
    }
}

/* UTF-16 (PDFium's text, host byte order as unsigned short) to UTF-8.
 * A lone surrogate becomes U+FFFD; a NUL ends nothing and becomes a space.
 * oneLine: the text is one FIELD of a line of a list, so a return, a line
 * feed or a tab in it becomes a space. Otherwise CR LF and a lone CR become
 * the one line end script splits on, LF. */
static void tb_utf16(const unsigned short *p, size_t n, int oneLine)
{
    for (size_t i = 0; i < n; i++) {
        unsigned cp = p[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < n && p[i + 1] >= 0xDC00 && p[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (p[i + 1] - 0xDC00);
            i++;
        } else if (cp >= 0xD800 && cp <= 0xDFFF) {
            cp = 0xFFFD;
        }
        if (cp == 0) cp = ' ';
        if (cp == '\r') {
            if (i + 1 < n && p[i + 1] == '\n') continue;
            cp = '\n';
        }
        if (oneLine && (cp == '\n' || cp == '\t')) cp = ' ';
        tb_codepoint(cp);
    }
}

/* UTF-16LE BYTES (what the metadata calls fill) to UTF-8, the same way. */
static void tb_utf16le_bytes(const unsigned char *p, size_t bytes, int oneLine)
{
    size_t n = bytes / 2;
    while (n > 0 && p[2 * n - 2] == 0 && p[2 * n - 1] == 0) n--;   /* the NUL */
    unsigned short *w = (unsigned short *)malloc((n ? n : 1) * sizeof(unsigned short));
    if (!w) return;
    for (size_t i = 0; i < n; i++) w[i] = (unsigned short)(p[2 * i] | (p[2 * i + 1] << 8));
    tb_utf16(w, n, oneLine);
    free(w);
}

static const char *tb_result(void)
{
    if (!s_text) return s_empty;
    return s_text;
}

/* UTF-8 (script's text) to NUL-terminated UTF-16, for a search. malloc'd.
 * A malformed byte becomes U+FFFD. */
static unsigned short *utf8_to_utf16(const char *s, size_t *count)
{
    size_t n = strlen(s);
    unsigned short *w = (unsigned short *)malloc((n + 1) * 2 * sizeof(unsigned short));
    if (!w) return NULL;
    size_t o = 0;
    const unsigned char *p = (const unsigned char *)s;
    for (size_t i = 0; i < n;) {
        unsigned cp = 0xFFFD;
        int len = 1;
        unsigned char c = p[i];
        if (c < 0x80) { cp = c; }
        else if ((c & 0xE0) == 0xC0 && i + 1 < n && (p[i + 1] & 0xC0) == 0x80) {
            cp = ((c & 0x1Fu) << 6) | (p[i + 1] & 0x3Fu); len = 2;
            if (cp < 0x80) cp = 0xFFFD;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < n && (p[i + 1] & 0xC0) == 0x80 && (p[i + 2] & 0xC0) == 0x80) {
            cp = ((c & 0x0Fu) << 12) | ((p[i + 1] & 0x3Fu) << 6) | (p[i + 2] & 0x3Fu); len = 3;
            if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < n && (p[i + 1] & 0xC0) == 0x80 && (p[i + 2] & 0xC0) == 0x80
                   && (p[i + 3] & 0xC0) == 0x80) {
            cp = ((c & 0x07u) << 18) | ((p[i + 1] & 0x3Fu) << 12) | ((p[i + 2] & 0x3Fu) << 6) | (p[i + 3] & 0x3Fu);
            len = 4;
            if (cp < 0x10000 || cp > 0x10FFFF) cp = 0xFFFD;
        }
        i += (size_t)len;
        if (cp >= 0x10000) {
            cp -= 0x10000;
            w[o++] = (unsigned short)(0xD800 + (cp >> 10));
            w[o++] = (unsigned short)(0xDC00 + (cp & 0x3FF));
        } else {
            w[o++] = (unsigned short)cp;
        }
    }
    w[o] = 0;
    *count = o;
    return w;
}

static unsigned char *s_data = NULL;
static size_t s_dataLen = 0, s_dataCap = 0;
static unsigned char s_noData[1] = { 0 };

static unsigned char *data_take(size_t n)
{
    s_dataLen = 0;
    if (n > s_dataCap) {
        unsigned char *nd = (unsigned char *)realloc(s_data, n);
        if (!nd) return NULL;
        s_data = nd; s_dataCap = n;
    }
    return s_data;
}

/* ------------------------------------------------------------------ */
/* Page space to view space (see the header).                          */
/* PDFium's FPDF_PageToDevice applies the page's rotation and its crop  */
/* box, and answers in whole device pixels. Asked for a device of 100   */
/* pixels a point, it answers in hundredths of a point.                 */
/* ------------------------------------------------------------------ */
typedef struct { int w100, h100; } pdx_view;

static pdx_view view_of(pdx_doc *d)
{
    pdx_view v;
    double w = (double)p_FPDF_GetPageWidthF(d->page);
    double h = (double)p_FPDF_GetPageHeightF(d->page);
    if (!(w >= 0.01) || w > 1.0e6) w = 1.0;
    if (!(h >= 0.01) || h > 1.0e6) h = 1.0;
    v.w100 = (int)lround(w * 100.0);
    v.h100 = (int)lround(h * 100.0);
    return v;
}

static void to_view(pdx_doc *d, pdx_view v, double px, double py, double *x, double *y)
{
    int dx = 0, dy = 0;
    if (!isfinite(px) || !isfinite(py)
        || !p_FPDF_PageToDevice(d->page, 0, 0, v.w100, v.h100, 0, px, py, &dx, &dy)) {
        *x = 0; *y = 0;
        return;
    }
    *x = dx / 100.0;
    *y = dy / 100.0;
}

static int to_page(pdx_doc *d, pdx_view v, double x, double y, double *px, double *py)
{
    if (!isfinite(x) || !isfinite(y) || fabs(x) > 1.0e6 || fabs(y) > 1.0e6) return 0;
    return p_FPDF_DeviceToPage(d->page, 0, 0, v.w100, v.h100, 0,
                               (int)lround(x * 100.0), (int)lround(y * 100.0), px, py) != 0;
}

/* A rectangle given by two opposite corners in page space, appended as
 * "left,top,right,bottom" in view space. */
static void tb_rect(pdx_doc *d, pdx_view v, double x1, double y1, double x2, double y2)
{
    double ax, ay, bx, by;
    to_view(d, v, x1, y1, &ax, &ay);
    to_view(d, v, x2, y2, &bx, &by);
    tb_num(ax < bx ? ax : bx); tb_char(',');
    tb_num(ay < by ? ay : by); tb_char(',');
    tb_num(ax < bx ? bx : ax); tb_char(',');
    tb_num(ay < by ? by : ay);
}

/* ------------------------------------------------------------------ */
/* The library                                                         */
/* ------------------------------------------------------------------ */
LC_API int pdx_abi_version(void) { return PDX_ABI_VERSION; }

/* "pdfxt ABI 2; PDFium chromium/NNNN". Says what this was BUILT for; whether
 * PDFium is loaded is pdx_is_loaded. */
LC_API const char *pdx_library_version(void)
{
    tb_reset();
    tb_str("pdfxt ABI ");
    tb_int(PDX_ABI_VERSION);
    tb_str("; PDFium ");
    tb_str(PDX_PDFIUM_PIN);
    return tb_result();
}

/* The length in bytes of a text result. There are two texts this file hands
 * out, the result buffer and the error, and the binding measures at once;
 * any other pointer measures 0, never a walk through a stranger's memory. */
LC_API int pdx_text_length(const char *text)
{
    if (!text) return 0;
    if (text == s_error) return (int)strlen(s_error);
    if (text != s_text) return 0;
    return (int)s_textLen;
}

/* The length in bytes of the last bytes result. */
LC_API int pdx_data_length(void) { return (int)s_dataLen; }

/* The binding calls this once it has copied a bytes result: a drawn page is
 * megabytes, and holding the last one for the life of the process is waste.
 * A small buffer is kept for the next call. */
LC_API void pdx_data_release(void)
{
    s_dataLen = 0;
    if (s_dataCap > (1u << 20)) {
        free(s_data);
        s_data = NULL;
        s_dataCap = 0;
    }
}

LC_API const char *pdx_last_error(void)
{
    /* Its own small buffer: reading the error must not disturb a result. */
    return s_error;
}

/* Load PDFium from a folder ("" = the folder pdfxt itself is in, which is
 * what every other call does on first use). 1 when PDFium is ready. */
LC_API int pdx_load(const char *folder)
{
    ok_clear();
    return load_from(folder) ? 1 : 0;
}

LC_API int pdx_is_loaded(void) { return (s_lib && s_inited) ? 1 : 0; }

/* Close every document and shut PDFium down. Idempotent; the next call that
 * needs PDFium starts it again. The library file stays loaded. */
LC_API void pdx_shutdown(void)
{
    ok_clear();
    if (!s_lib) return;
    for (int i = 0; i < s_slots; i++) {
        if (s_docs[i]) doc_free_slot(i);
    }
    if (s_inited) {
        p_FPDF_DestroyLibrary();
        s_inited = 0;
    }
    tb_reset();
    free(s_text); s_text = NULL; s_textCap = 0; s_textLen = 0;
    free(s_data); s_data = NULL; s_dataCap = 0; s_dataLen = 0;
}

/* ------------------------------------------------------------------ */
/* Forms                                                               */
/* FPDF_RenderPageBitmap draws every annotation but two kinds when    */
/* asked to (flag 1): widgets, which are a form's fields, and pop-ups */
/* (fpdfview.h says so). A filled-in form drawn that way comes out    */
/* blank. Its fields are drawn by PDFium's form module, FPDF_FFLDraw, */
/* over the page once the page is drawn, and that module needs        */
/* starting for each document (FPDFDOC_InitFormFillEnvironment) and   */
/* telling about each page it draws on (FORM_OnAfterLoadPage, then    */
/* FORM_OnBeforeClosePage before the page closes).                    */
/*                                                                    */
/* Nothing here makes a form INTERACTIVE: no click or key is ever     */
/* passed to it, no action is run, and this build has no JavaScript.  */
/* Its callbacks are the ones fpdf_formfill.h marks required, and     */
/* each does nothing: no timer is set (so none fires later), nothing  */
/* is invalidated, no named action ("next page", "print") is taken,   */
/* and no page is handed out. None reaches script (suite rule 1).     */
/* ------------------------------------------------------------------ */
static void form_invalidate(FPDF_FORMFILLINFO *self, FPDF_PAGE page,
                            double left, double top, double right, double bottom)
{
    (void)self; (void)page; (void)left; (void)top; (void)right; (void)bottom;
}
static void form_set_cursor(FPDF_FORMFILLINFO *self, int cursor) { (void)self; (void)cursor; }
static int form_set_timer(FPDF_FORMFILLINFO *self, int elapse, TimerCallback fn)
{
    (void)self; (void)elapse; (void)fn;
    return 0;                         /* no timer: 0 is never a timer's id */
}
static void form_kill_timer(FPDF_FORMFILLINFO *self, int id) { (void)self; (void)id; }
static FPDF_SYSTEMTIME form_local_time(FPDF_FORMFILLINFO *self)
{
    FPDF_SYSTEMTIME t;                /* read only by JavaScript, which this build lacks */
    (void)self;
    memset(&t, 0, sizeof t);
    return t;
}
static FPDF_PAGE form_get_page(FPDF_FORMFILLINFO *self, FPDF_DOCUMENT doc, int index)
{
    (void)self; (void)doc; (void)index;
    return NULL;                      /* this file loads its pages itself */
}
static int form_rotation(FPDF_FORMFILLINFO *self, FPDF_PAGE page) { (void)self; (void)page; return 0; }
static void form_named_action(FPDF_FORMFILLINFO *self, FPDF_BYTESTRING name) { (void)self; (void)name; }

/* Start the form module for a document just opened. A document with no
 * form gets one too (PDFium answers it cheaply); if PDFium will not start
 * it, the document is still opened, and drawn without its form fields. */
static void form_start(pdx_doc *d)
{
    memset(&d->forms, 0, sizeof d->forms);
    d->forms.version = 1;             /* the stable calls only; this build has no XFA */
    d->forms.FFI_Invalidate = form_invalidate;
    d->forms.FFI_SetCursor = form_set_cursor;
    d->forms.FFI_SetTimer = form_set_timer;
    d->forms.FFI_KillTimer = form_kill_timer;
    d->forms.FFI_GetLocalTime = form_local_time;
    d->forms.FFI_GetPage = form_get_page;
    d->forms.FFI_GetRotation = form_rotation;
    d->forms.FFI_ExecuteNamedAction = form_named_action;
    d->form = p_FPDFDOC_InitFormFillEnvironment(d->doc, &d->forms);
    d->formPage = 0;
}

/* ------------------------------------------------------------------ */
/* Opening and closing                                                 */
/* ------------------------------------------------------------------ */
static int open_failed(pdx_doc *d)
{
    unsigned long e = p_FPDF_GetLastError();
    free(d->mem);
    if (d->fp) fclose(d->fp);
    free(d);
    switch (e) {
        case FPDF_ERR_FILE:     return fail("the file could not be read");
        case FPDF_ERR_FORMAT:   return fail("not a PDF, or the file is damaged");
        case FPDF_ERR_PASSWORD: return fail("a password is needed, or the one given is wrong");
        case FPDF_ERR_SECURITY: return fail("the document uses a security scheme PDFium does not support");
        default:                return fail("the document could not be opened");
    }
}

static int open_finish(pdx_doc *d)
{
    d->pages = p_FPDF_GetPageCount(d->doc);
    if (d->pages < 0) d->pages = 0;
    form_start(d);
    int h = doc_add(d);
    if (!h) {
        doc_destroy(d);
        return fail("too many open documents");
    }
    return h;
}

/* PDFium's reader: `size` bytes at `position`, all of them or failure. */
static int read_block(void *param, unsigned long position, unsigned char *buf, unsigned long size)
{
    pdx_doc *d = (pdx_doc *)param;
    if (!d || !d->fp) return 0;
    if (size == 0) return 1;
    if (position > d->access.m_FileLen || size > d->access.m_FileLen - position) return 0;
#if defined(_WIN32)
    if (_fseeki64(d->fp, (__int64)position, SEEK_SET) != 0) return 0;
#else
    if (fseeko(d->fp, (off_t)position, SEEK_SET) != 0) return 0;
#endif
    return fread(buf, 1, (size_t)size, d->fp) == (size_t)size;
}

/* Open a PDF file. path is UTF-8; password may be "". Returns a document
 * handle, or 0 (pdx_last_error says why). The file stays open, and is read
 * as pages are asked for, until pdx_close. */
LC_API int pdx_open(const char *path, const char *password)
{
    ok_clear();
    if (!path || !path[0]) return fail("no file path");
    if (!ready()) return 0;
    FILE *fp;
#if defined(_WIN32)
    wchar_t *w = widen(path);
    if (!w) return fail("the file path is not valid text");
    fp = _wfopen(w, L"rb");
    free(w);
#else
    fp = fopen(path, "rb");
#endif
    if (!fp) return fail("the file could not be opened");
    long long size;
#if defined(_WIN32)
    if (_fseeki64(fp, 0, SEEK_END) != 0) { fclose(fp); return fail("the file could not be read"); }
    size = _ftelli64(fp);
#else
    if (fseeko(fp, 0, SEEK_END) != 0) { fclose(fp); return fail("the file could not be read"); }
    size = (long long)ftello(fp);
#endif
    if (size <= 0) { fclose(fp); return fail("the file is empty or could not be read"); }
    if (size > PDX_MAX_FILE) { fclose(fp); return fail("the file is larger than 2 GB"); }
    pdx_doc *d = (pdx_doc *)calloc(1, sizeof *d);
    if (!d) { fclose(fp); return fail("out of memory"); }
    d->fp = fp;
    d->access.m_FileLen = (unsigned long)size;
    d->access.m_GetBlock = read_block;
    d->access.m_Param = d;
    d->doc = p_FPDF_LoadCustomDocument(&d->access, password ? password : "");
    if (!d->doc) return open_failed(d);
    return open_finish(d);
}

/* Open a PDF held in memory. The bytes are COPIED: the caller's may go. */
LC_API int pdx_open_data(const unsigned char *bytes, int length, const char *password)
{
    ok_clear();
    if (!bytes || length <= 0) return fail("no data");
    if (!ready()) return 0;
    pdx_doc *d = (pdx_doc *)calloc(1, sizeof *d);
    if (!d) return fail("out of memory");
    d->mem = (unsigned char *)malloc((size_t)length);
    if (!d->mem) { free(d); return fail("out of memory"); }
    memcpy(d->mem, bytes, (size_t)length);
    d->doc = p_FPDF_LoadMemDocument64(d->mem, (size_t)length, password ? password : "");
    if (!d->doc) return open_failed(d);
    return open_finish(d);
}

LC_API void pdx_close(int doc)
{
    ok_clear();
    if (!doc_of(doc)) return;
    doc_free_slot((doc & PDX_H_SLOT_MASK) - 1);
}

/* Close every open document; returns how many were open. */
LC_API int pdx_close_all(void)
{
    ok_clear();
    int n = 0;
    for (int i = 0; i < s_slots; i++) {
        if (s_docs[i]) { doc_free_slot(i); n++; }
    }
    return n;
}

LC_API int pdx_open_count(void) { return s_open; }

LC_API int pdx_is_open(int doc) { return doc_of(doc) ? 1 : 0; }

/* ------------------------------------------------------------------ */
/* The document                                                        */
/* ------------------------------------------------------------------ */
LC_API int pdx_page_count(int doc)
{
    pdx_doc *d = doc_of(doc);
    return d ? d->pages : 0;
}

/* The PDF version the file declares, times ten: 17 for PDF 1.7. 0 unknown. */
LC_API int pdx_file_version(int doc)
{
    pdx_doc *d = doc_of(doc);
    int v = 0;
    if (!d || !p_FPDF_GetFileVersion(d->doc, &v)) return 0;
    return v;
}

/* The permission bits of the PDF specification (table 22), as a number:
 * 32 unsigned bits do not fit an int the boundary carries. A document with
 * no security handler answers 4294967295 (everything allowed). */
LC_API double pdx_permissions(int doc)
{
    pdx_doc *d = doc_of(doc);
    if (!d) return 0.0;
    return (double)(p_FPDF_GetDocPermissions(d->doc) & 0xFFFFFFFFul);
}

/* One entry of the document information: Title, Author, Subject, Keywords,
 * Creator, Producer, CreationDate or ModDate. */
LC_API const char *pdx_metadata(int doc, const char *tag)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = doc_of(doc);
    if (!d || !tag || !tag[0] || strlen(tag) > 64) return tb_result();
    unsigned long need = p_FPDF_GetMetaText(d->doc, tag, NULL, 0);
    if (need < 2 || need > PDX_MAX_TEXT) return tb_result();
    unsigned char *buf = (unsigned char *)malloc(need);
    if (!buf) return tb_result();
    unsigned long got = p_FPDF_GetMetaText(d->doc, tag, buf, need);
    if (got >= 2 && got <= need) tb_utf16le_bytes(buf, got, 0);
    free(buf);
    return tb_result();
}

/* The label a page is known by ("iv", "A-3"), or empty when the document
 * gives it none. */
LC_API const char *pdx_page_label(int doc, int pageNo)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = doc_of(doc);
    if (!d || pageNo < 1 || pageNo > d->pages) return tb_result();
    unsigned long need = p_FPDF_GetPageLabel(d->doc, pageNo - 1, NULL, 0);
    if (need < 2 || need > 65536) return tb_result();
    unsigned char *buf = (unsigned char *)malloc(need);
    if (!buf) return tb_result();
    unsigned long got = p_FPDF_GetPageLabel(d->doc, pageNo - 1, buf, need);
    if (got >= 2 && got <= need) tb_utf16le_bytes(buf, got, 1);
    free(buf);
    return tb_result();
}

static int page_size(int doc, int pageNo, double *w, double *h)
{
    pdx_doc *d = doc_of(doc);
    FS_SIZEF size;
    *w = 0; *h = 0;
    if (!d || pageNo < 1 || pageNo > d->pages) return 0;
    if (!p_FPDF_GetPageSizeByIndexF(d->doc, pageNo - 1, &size)) return 0;
    if (!isfinite(size.width) || !isfinite(size.height)) return 0;
    *w = (double)size.width;
    *h = (double)size.height;
    return 1;
}

/* "width,height" in points, as the page is displayed (its rotation applied).
 * Does not load the page, so it is cheap to ask of every page. */
LC_API const char *pdx_page_size(int doc, int pageNo)
{
    double w, h;
    ok_clear();
    tb_reset();
    if (!page_size(doc, pageNo, &w, &h)) return tb_result();
    tb_num(w); tb_char(','); tb_num(h);
    return tb_result();
}

LC_API double pdx_page_width(int doc, int pageNo)
{
    double w, h;
    page_size(doc, pageNo, &w, &h);
    return w;
}

LC_API double pdx_page_height(int doc, int pageNo)
{
    double w, h;
    page_size(doc, pageNo, &w, &h);
    return h;
}

/* The page's own rotation in degrees: 0, 90, 180 or 270. Every other call
 * here already accounts for it; this is for a viewer that wants to say so. */
LC_API int pdx_page_rotation(int doc, int pageNo)
{
    ok_clear();
    pdx_doc *d = page_of(doc, pageNo);
    if (!d) return 0;
    int r = p_FPDFPage_GetRotation(d->page);
    return (r >= 1 && r <= 3) ? r * 90 : 0;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */
/* ------------------------------------------------------------------ */
/* The flags a script may pass, PDFium's own values: 1 draw annotations
 * and form fields (the fields by FPDF_FFLDraw, see "Forms"), 2
 * LCD-optimised text, 8 grayscale, 2048 draw for print, 4096 / 8192 /
 * 16384 no smoothing of text / images / paths. Any other bit is dropped:
 * FPDF_REVERSE_BYTE_ORDER would change the bytes this file reorders
 * itself. */
#define PDX_RENDER_FLAGS (0x01 | 0x02 | 0x08 | 0x800 | 0x1000 | 0x2000 | 0x4000)

/* Gray, in place, by PDFium's own formula (FXRGB2GRAY: 30% red, 59% green,
 * 11% blue), over BGRx. A pixel that is already gray stays exactly as it
 * is, so this changes only what was drawn in colour. It is needed because
 * the form module ignores gray: asked for flag 1 and 8 together, the
 * pinned PDFium drew form.pdf's green field green (the smoke test,
 * 2026-11-21) over a page it had drawn gray. */
static void to_gray(unsigned char *p, size_t pixels)
{
    for (size_t i = 0; i < pixels; i++, p += 4) {
        unsigned g = (p[0] * 11u + p[1] * 59u + p[2] * 30u) / 100u;
        p[0] = p[1] = p[2] = (unsigned char)g;
    }
}

/* Draw into s_data as BGRx rows, top row first. The page is scaled to
 * zoomW x zoomH and the window width x height is cut from it at left, top. */
static unsigned char *draw(int doc, int pageNo, int zoomW, int zoomH, int left, int top,
                           int width, int height, int flags, size_t extra)
{
    if (!ready()) return NULL;
    if (width < 1 || height < 1 || width > PDX_MAX_SIDE || height > PDX_MAX_SIDE
        || (long long)width * height > PDX_MAX_PIXELS) {
        fail("the size asked for is outside 1 to 16384 pixels a side, 40 million in all");
        return NULL;
    }
    if (zoomW < 1 || zoomH < 1 || zoomW > PDX_MAX_ZOOMED || zoomH > PDX_MAX_ZOOMED
        || left < 0 || top < 0 || left >= zoomW || top >= zoomH) {
        fail("the region asked for is outside the page");
        return NULL;
    }
    pdx_doc *d = page_of(doc, pageNo);
    if (!d) return NULL;
    size_t bytes = (size_t)width * (size_t)height * 4u;
    unsigned char *buf = data_take(bytes + extra);
    if (!buf) { fail("out of memory"); return NULL; }
    FPDF_BITMAP bmp = p_FPDFBitmap_CreateEx(width, height, FPDFBitmap_BGRx, buf, width * 4);
    if (!bmp) { fail("the bitmap could not be made"); return NULL; }
    p_FPDFBitmap_FillRect(bmp, 0, 0, width, height, 0xFFFFFFFFu);      /* white paper */
    p_FPDF_RenderPageBitmap(bmp, d->page, -left, -top, zoomW, zoomH, 0, flags & PDX_RENDER_FLAGS);
    if ((flags & 0x01) && d->form) {
        /* the form's fields over the page, on the same window of it */
        if (!d->formPage) {
            p_FORM_OnAfterLoadPage(d->page, d->form);
            d->formPage = 1;
        }
        p_FPDF_FFLDraw(d->form, bmp, d->page, -left, -top, zoomW, zoomH, 0, flags & PDX_RENDER_FLAGS);
        if (flags & 0x08) to_gray(buf, (size_t)width * (size_t)height);
    }
    p_FPDFBitmap_Destroy(bmp);                                  /* not our buffer */
    return buf;
}

/* BGRx to the engine's imageData order, in place: 0, red, green, blue. */
static void to_image_data(unsigned char *p, size_t pixels)
{
    for (size_t i = 0; i < pixels; i++, p += 4) {
        unsigned char b = p[0], g = p[1], r = p[2];
        p[0] = 0; p[1] = r; p[2] = g; p[3] = b;
    }
}

/* Draw a whole page into width x height pixels. The result is width *
 * height * 4 bytes in the engine's imageData order, ready for
 * `set the imageData of image`; its length is pdx_data_length. Empty (a
 * length of 0) on failure. */
LC_API const unsigned char *pdx_render_page(int doc, int pageNo, int width, int height, int flags)
{
    ok_clear();
    s_dataLen = 0;
    unsigned char *buf = draw(doc, pageNo, width, height, 0, 0, width, height, flags, 0);
    if (!buf) return s_noData;
    to_image_data(buf, (size_t)width * (size_t)height);
    s_dataLen = (size_t)width * (size_t)height * 4u;
    return buf;
}

/* Draw PART of a page: the page is scaled to zoomWidth x zoomHeight pixels
 * and the window of width x height at left, top is what comes back. A viewer
 * zoomed far in draws only what its window shows. */
LC_API const unsigned char *pdx_render_page_region(int doc, int pageNo, int zoomWidth, int zoomHeight,
                                                   int left, int top, int width, int height, int flags)
{
    ok_clear();
    s_dataLen = 0;
    unsigned char *buf = draw(doc, pageNo, zoomWidth, zoomHeight, left, top, width, height, flags, 0);
    if (!buf) return s_noData;
    to_image_data(buf, (size_t)width * (size_t)height);
    s_dataLen = (size_t)width * (size_t)height * 4u;
    return buf;
}

static void put_le32(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}

/* Draw a whole page as a BMP FILE (24 bits, uncompressed): bytes an engine
 * takes as `set the text of image`, or a script writes to disk, with no
 * image of the right size made first. */
LC_API const unsigned char *pdx_render_page_bmp(int doc, int pageNo, int width, int height, int flags)
{
    ok_clear();
    s_dataLen = 0;
    if (width < 1 || height < 1 || width > PDX_MAX_SIDE || height > PDX_MAX_SIDE) {
        fail("the size asked for is outside 1 to 16384 pixels a side, 40 million in all");
        return s_noData;
    }
    size_t row = ((size_t)width * 3u + 3u) & ~(size_t)3u;
    size_t fileBytes = 54u + row * (size_t)height;
    /* The pixels are drawn at the front of the buffer and the file is built
     * behind them, then moved down: one allocation holds both. */
    size_t pixelBytes = (size_t)width * (size_t)height * 4u;
    unsigned char *buf = draw(doc, pageNo, width, height, 0, 0, width, height, flags, fileBytes);
    if (!buf) return s_noData;
    unsigned char *file = buf + pixelBytes;
    memset(file, 0, 54);
    file[0] = 'B'; file[1] = 'M';
    put_le32(file + 2, (unsigned)fileBytes);
    put_le32(file + 10, 54);
    put_le32(file + 14, 40);
    put_le32(file + 18, (unsigned)width);
    put_le32(file + 22, (unsigned)height);          /* positive: bottom row first */
    file[26] = 1; file[28] = 24;
    put_le32(file + 34, (unsigned)(row * (size_t)height));
    put_le32(file + 38, 2835); put_le32(file + 42, 2835);     /* 72 dpi */
    for (int y = 0; y < height; y++) {
        const unsigned char *src = buf + (size_t)(height - 1 - y) * (size_t)width * 4u;
        unsigned char *dst = file + 54 + (size_t)y * row;
        for (int x = 0; x < width; x++) {
            dst[3 * x] = src[4 * x]; dst[3 * x + 1] = src[4 * x + 1]; dst[3 * x + 2] = src[4 * x + 2];
        }
        for (size_t pad = (size_t)width * 3u; pad < row; pad++) dst[pad] = 0;
    }
    memmove(buf, file, fileBytes);
    s_dataLen = fileBytes;
    return buf;
}

/* ------------------------------------------------------------------ */
/* Text                                                                */
/* ------------------------------------------------------------------ */
LC_API int pdx_page_char_count(int doc, int pageNo)
{
    ok_clear();
    pdx_doc *d = text_of(doc, pageNo);
    if (!d) return 0;
    int n = p_FPDFText_CountChars(d->text);
    return n > 0 ? n : 0;
}

static const char *text_range(int doc, int pageNo, int start, int count, int whole)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = text_of(doc, pageNo);
    if (!d) return tb_result();
    int total = p_FPDFText_CountChars(d->text);
    if (total <= 0) return tb_result();
    if (whole) { start = 1; count = total; }
    if (start < 1 || start > total || count < 1) return tb_result();
    if (count > total - (start - 1)) count = total - (start - 1);
    unsigned short *w = (unsigned short *)malloc(((size_t)count + 1) * sizeof(unsigned short));
    if (!w) { fail("out of memory"); return tb_result(); }
    int got = p_FPDFText_GetText(d->text, start - 1, count, w);     /* counts the NUL */
    if (got > 1 && got <= count + 1) tb_utf16(w, (size_t)(got - 1), 0);
    free(w);
    return tb_result();
}

/* All the text of a page, lines ended by a line feed. */
LC_API const char *pdx_page_text(int doc, int pageNo)
{
    return text_range(doc, pageNo, 0, 0, 1);
}

/* `count` characters of a page's text from character `start` (1-based). */
LC_API const char *pdx_page_text_range(int doc, int pageNo, int start, int count)
{
    return text_range(doc, pageNo, start, count, 0);
}

/* The text inside a rectangle of the page (view space, see the header). */
LC_API const char *pdx_page_text_in_rect(int doc, int pageNo, double left, double top, double right, double bottom)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = text_of(doc, pageNo);
    if (!d) return tb_result();
    pdx_view v = view_of(d);
    double ax, ay, bx, by;
    if (!to_page(d, v, left, top, &ax, &ay) || !to_page(d, v, right, bottom, &bx, &by)) {
        fail("the rectangle is not numbers a page can hold");
        return tb_result();
    }
    double l = ax < bx ? ax : bx, r = ax < bx ? bx : ax;
    double b = ay < by ? ay : by, t = ay < by ? by : ay;
    int need = p_FPDFText_GetBoundedText(d->text, l, t, r, b, NULL, 0);
    if (need <= 0 || (unsigned)need > PDX_MAX_TEXT / 4) return tb_result();
    unsigned short *w = (unsigned short *)malloc(((size_t)need + 1) * sizeof(unsigned short));
    if (!w) { fail("out of memory"); return tb_result(); }
    int got = p_FPDFText_GetBoundedText(d->text, l, t, r, b, w, need);
    if (got > 0 && got <= need) {
        while (got > 0 && w[got - 1] == 0) got--;
        tb_utf16(w, (size_t)got, 0);
    }
    free(w);
    return tb_result();
}

/* "left,top,right,bottom" of one character (1-based), or empty. */
LC_API const char *pdx_page_char_box(int doc, int pageNo, int index)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = text_of(doc, pageNo);
    if (!d) return tb_result();
    double l, r, b, t;
    if (index < 1 || index > p_FPDFText_CountChars(d->text)
        || !p_FPDFText_GetCharBox(d->text, index - 1, &l, &r, &b, &t)) return tb_result();
    tb_rect(d, view_of(d), l, t, r, b);
    return tb_result();
}

/* The character (1-based) at or nearest a point of the page, within
 * `tolerance` points; 0 when there is none. */
LC_API int pdx_page_char_at(int doc, int pageNo, double x, double y, double tolerance)
{
    ok_clear();
    pdx_doc *d = text_of(doc, pageNo);
    if (!d) return 0;
    double px, py;
    if (!isfinite(tolerance) || tolerance < 0.0 || tolerance > 1.0e4
        || !to_page(d, view_of(d), x, y, &px, &py)) return fail("the point is not numbers a page can hold");
    int i = p_FPDFText_GetCharIndexAtPos(d->text, px, py, tolerance, tolerance);
    return i >= 0 ? i + 1 : 0;
}

/* Every place `needle` occurs in a page's text: one line a match,
 * "start,count" (start 1-based), in reading order. flags: 1 match case,
 * 2 whole words only. */
LC_API const char *pdx_page_search(int doc, int pageNo, const char *needle, int flags)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = text_of(doc, pageNo);
    if (!d) return tb_result();
    if (!needle || !needle[0]) return tb_result();
    if (strlen(needle) > 4096) { fail("the text to find is longer than 4096 bytes"); return tb_result(); }
    size_t n = 0;
    unsigned short *w = utf8_to_utf16(needle, &n);
    if (!w) { fail("out of memory"); return tb_result(); }
    FPDF_SCHHANDLE s = p_FPDFText_FindStart(d->text, w, (unsigned long)(flags & 3), 0);
    if (s) {
        int found = 0;
        while (found < 100000 && p_FPDFText_FindNext(s)) {
            int at = p_FPDFText_GetSchResultIndex(s);
            int count = p_FPDFText_GetSchCount(s);
            if (at < 0 || count < 1) break;
            if (found++) tb_char('\n');
            tb_int(at + 1); tb_char(','); tb_int(count);
        }
        p_FPDFText_FindClose(s);
    }
    free(w);
    return tb_result();
}

/* The rectangles a run of text covers (a run that wraps covers one a line):
 * one line each, "left,top,right,bottom". What a viewer highlights. */
LC_API const char *pdx_page_text_rects(int doc, int pageNo, int start, int count)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = text_of(doc, pageNo);
    if (!d) return tb_result();
    int total = p_FPDFText_CountChars(d->text);
    if (start < 1 || start > total || count < 1) return tb_result();
    if (count > total - (start - 1)) count = total - (start - 1);
    int rects = p_FPDFText_CountRects(d->text, start - 1, count);
    pdx_view v = view_of(d);
    int out = 0;
    for (int i = 0; i < rects && i < 100000; i++) {
        double l, t, r, b;
        if (!p_FPDFText_GetRect(d->text, i, &l, &t, &r, &b)) continue;
        if (out++) tb_char('\n');
        tb_rect(d, v, l, t, r, b);
    }
    return tb_result();
}

/* ------------------------------------------------------------------ */
/* Outline and links                                                   */
/* ------------------------------------------------------------------ */
/* Where a bookmark or a link leads: a page number (0 none) and, for a web
 * link, its address appended to the text buffer. */
static int target_page(pdx_doc *d, FPDF_DEST dest, FPDF_ACTION action, int wantUri)
{
    int page = 0;
    if (!dest && action && p_FPDFAction_GetType(action) == PDFACTION_GOTO)
        dest = p_FPDFAction_GetDest(d->doc, action);
    if (dest) {
        int i = p_FPDFDest_GetDestPageIndex(d->doc, dest);
        if (i >= 0 && i < d->pages) page = i + 1;
    }
    if (wantUri && action && p_FPDFAction_GetType(action) == PDFACTION_URI) {
        unsigned long need = p_FPDFAction_GetURIPath(d->doc, action, NULL, 0);
        if (need > 1 && need <= 8192) {
            char *buf = (char *)malloc(need);
            if (buf) {
                unsigned long got = p_FPDFAction_GetURIPath(d->doc, action, buf, need);
                if (got > 1 && got <= need) {
                    /* Bytes a file wrote: keep the printable ASCII of a URI
                     * and nothing that could split a line or a field. */
                    for (unsigned long i = 0; i + 1 < got && buf[i]; i++) {
                        unsigned char c = (unsigned char)buf[i];
                        tb_char((c >= 0x21 && c <= 0x7E) ? (char)c : '_');
                    }
                }
                free(buf);
            }
        }
    }
    return page;
}

/* The document's outline (its bookmarks), one line an entry, in reading
 * order: level TAB page TAB title. level is 1 for a top entry; page is 0
 * for an entry that leads nowhere in this document. */
LC_API const char *pdx_outline(int doc)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = doc_of(doc);
    if (!d) return tb_result();
    FPDF_BOOKMARK stack[PDX_MAX_DEPTH];
    int depth = 0, entries = 0;
    FPDF_BOOKMARK cur = p_FPDFBookmark_GetFirstChild(d->doc, NULL);
    while (cur && entries < PDX_MAX_OUTLINE) {
        if (entries++) tb_char('\n');
        tb_int(depth + 1); tb_char('\t');
        tb_int(target_page(d, p_FPDFBookmark_GetDest(d->doc, cur), p_FPDFBookmark_GetAction(cur), 0));
        tb_char('\t');
        unsigned long need = p_FPDFBookmark_GetTitle(cur, NULL, 0);
        if (need >= 2 && need <= 65536) {
            unsigned char *buf = (unsigned char *)malloc(need);
            if (buf) {
                unsigned long got = p_FPDFBookmark_GetTitle(cur, buf, need);
                if (got >= 2 && got <= need) tb_utf16le_bytes(buf, got, 1);
                free(buf);
            }
        }
        /* depth first: a child, else a sibling, else an ancestor's sibling */
        FPDF_BOOKMARK next = (depth < PDX_MAX_DEPTH - 1) ? p_FPDFBookmark_GetFirstChild(d->doc, cur) : NULL;
        if (next) {
            stack[depth++] = cur;
        } else {
            next = p_FPDFBookmark_GetNextSibling(d->doc, cur);
            while (!next && depth > 0) next = p_FPDFBookmark_GetNextSibling(d->doc, stack[--depth]);
        }
        cur = next;
    }
    return tb_result();
}

/* The links of a page, one line each: left,top,right,bottom TAB page TAB
 * address. page is 0 for a link that leaves the document; address is empty
 * for one that stays. */
LC_API const char *pdx_page_links(int doc, int pageNo)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = page_of(doc, pageNo);
    if (!d) return tb_result();
    pdx_view v = view_of(d);
    int pos = 0, out = 0;
    FPDF_LINK link = NULL;
    while (out < 100000 && p_FPDFLink_Enumerate(d->page, &pos, &link)) {
        FS_RECTF r;
        if (!link || !p_FPDFLink_GetAnnotRect(link, &r)) continue;
        if (out++) tb_char('\n');
        tb_rect(d, v, r.left, r.top, r.right, r.bottom);
        tb_char('\t');
        /* The page first, the address after it: the address is appended by
         * target_page, so the page number is written in between. */
        FPDF_DEST dest = p_FPDFLink_GetDest(d->doc, link);
        FPDF_ACTION action = p_FPDFLink_GetAction(link);
        tb_int(target_page(d, dest, action, 0));
        tb_char('\t');
        target_page(d, NULL, action, 1);
    }
    return tb_result();
}

/* ================================================================== */
/* Writing (ABI 2)                                                     */
/*                                                                    */
/* A script makes a new document (pdx_new) or opens one, adds pages,  */
/* text, boxes, lines and pictures to them, fills in form fields,     */
/* takes pages from other documents, attaches files, and saves the    */
/* result to a file or to bytes. Everything is PDFium's own editing   */
/* code; this file only turns script's terms into its terms:          */
/*                                                                    */
/*   - a position is in points from the TOP LEFT of the page as it is */
/*     displayed, like every other position here. A page that is      */
/*     turned (/Rotate) is written so that what a script places reads */
/*     upright on the screen: frame_of() asks PDFium where three      */
/*     points of the display fall in the page's own space and builds  */
/*     the matrix from them, so the turn and the crop box are handled */
/*     by PDFium, once (rule 7);                                      */
/*   - text is UTF-8 in, a colour is "red,green,blue" or              */
/*     "red,green,blue,alpha", each 0 to 255, like the engine's own   */
/*     colours; empty means black for ink and nothing for a fill;     */
/*   - a font is a NUMBER, 1 for the first a document was given: a    */
/*     standard font (pdx_font_standard) or a TrueType file           */
/*     (pdx_font_load), closed with the document;                     */
/*   - what is added to a page lives in memory until the page's       */
/*     content is written (commit_page), which happens before the     */
/*     page closes, a save, an import or a flatten. Nothing a script  */
/*     sees depends on when.                                          */
/*                                                                    */
/* Filling in a form goes through PDFium's form module, as a person   */
/* typing would: the field is focused, its text replaced, and the     */
/* focus taken away, so PDFium writes the field's value AND redraws   */
/* its look. A check box or a radio button is clicked at its centre.  */
/* The callbacks stay the eight that do nothing; this build has no    */
/* JavaScript, so a field's own scripts never run.                    */
/* ================================================================== */

/* UTF-8 of `n` bytes to NUL-terminated UTF-16 (malloc'd), a malformed
 * byte becoming U+FFFD, as utf8_to_utf16 does for a whole string. */
static unsigned short *utf8n_to_utf16(const char *s, size_t n, size_t *count)
{
    char *copy = (char *)malloc(n + 1);
    if (!copy) return NULL;
    memcpy(copy, s, n);
    copy[n] = 0;
    /* A NUL inside the bytes would end the string early; script text has
     * none, and if it had, what follows it is simply not placed. */
    unsigned short *w = utf8_to_utf16(copy, count);
    free(copy);
    return w;
}

/* UTF-16LE bytes (what PDFium's name and value calls fill) to a malloc'd
 * UTF-8 string, for comparing; NULL when out of memory. */
static char *utf16le_to_utf8(const unsigned char *p, unsigned long bytes)
{
    size_t n = bytes / 2;
    while (n > 0 && p[2 * n - 2] == 0 && p[2 * n - 1] == 0) n--;
    char *out = (char *)malloc(n * 3 + 1);
    if (!out) return NULL;
    size_t o = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned cp = (unsigned)(p[2 * i] | (p[2 * i + 1] << 8));
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < n) {
            unsigned lo = (unsigned)(p[2 * i + 2] | (p[2 * i + 3] << 8));
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                i++;
            } else {
                cp = 0xFFFD;
            }
        } else if (cp >= 0xD800 && cp <= 0xDFFF) {
            cp = 0xFFFD;
        }
        /* at most 3 bytes for a BMP letter; a pair (2 units) makes 4 */
        if (cp < 0x80) out[o++] = (char)cp;
        else if (cp < 0x800) { out[o++] = (char)(0xC0 | (cp >> 6)); out[o++] = (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) {
            out[o++] = (char)(0xE0 | (cp >> 12)); out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (cp & 0x3F));
        } else {
            out[o++] = (char)(0xF0 | (cp >> 18)); out[o++] = (char)(0x80 | ((cp >> 12) & 0x3F));
            out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[o++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    out[o] = 0;
    return out;
}

/* A colour as script writes one: "", "r,g,b" or "r,g,b,a", each a whole
 * number 0..255, spaces allowed around each. 1 parsed (given says whether
 * anything was), 0 malformed. */
static int parse_color(const char *s, unsigned rgba[4], int *given)
{
    rgba[0] = rgba[1] = rgba[2] = 0;
    rgba[3] = 255;
    *given = 0;
    if (!s) return 1;
    while (*s == ' ') s++;
    if (!*s) return 1;
    int parts = 0;
    while (parts < 4) {
        while (*s == ' ') s++;
        if (*s < '0' || *s > '9') return 0;
        unsigned v = 0;
        int digits = 0;
        while (*s >= '0' && *s <= '9') {
            v = v * 10u + (unsigned)(*s - '0');
            if (++digits > 3) return 0;
            s++;
        }
        if (v > 255) return 0;
        rgba[parts++] = v;
        while (*s == ' ') s++;
        if (*s == ',') { s++; continue; }
        if (*s == 0) break;
        return 0;
    }
    if (*s != 0 || parts < 3) return 0;
    *given = 1;
    return 1;
}

static int color_or_fail(const char *s, unsigned rgba[4], int *given)
{
    if (!parse_color(s, rgba, given)) {
        fail("a colour is three or four whole numbers from 0 to 255: red,green,blue or red,green,blue,alpha");
        return 0;
    }
    return 1;
}

static int finite_in(double v, double lo, double hi)
{
    return isfinite(v) && v >= lo && v <= hi;
}

/* Where the display's axes fall in the page's own space, at one point of
 * the display: the point itself (ox, oy), one point to the right (ex) and
 * one point UP (ey), each a unit vector in page space. */
typedef struct { double ox, oy, ex_x, ex_y, ey_x, ey_y; } pdx_frame;

static int frame_of(pdx_doc *d, double x, double y, pdx_frame *f)
{
    pdx_view v = view_of(d);
    double ax, ay, bx, by, cx, cy;
    /* 100 points apart: to_page answers in hundredths of a point */
    if (!to_page(d, v, x, y, &ax, &ay) || !to_page(d, v, x + 100.0, y, &bx, &by)
        || !to_page(d, v, x, y - 100.0, &cx, &cy)) {
        fail("a position is not numbers a page can hold");
        return 0;
    }
    f->ox = ax; f->oy = ay;
    f->ex_x = (bx - ax) / 100.0; f->ex_y = (by - ay) / 100.0;
    f->ey_x = (cx - ax) / 100.0; f->ey_y = (cy - ay) / 100.0;
    return 1;
}

static int page_point(pdx_doc *d, double x, double y, double *px, double *py)
{
    if (!to_page(d, view_of(d), x, y, px, py)) {
        fail("a position is not numbers a page can hold");
        return 0;
    }
    return 1;
}

/* The page as written on: its text page (if read before) is now stale. */
static void page_changed(pdx_doc *d)
{
    d->dirty = 1;
    if (d->text) { p_FPDFText_ClosePage(d->text); d->text = NULL; }
}

static FPDF_FONT font_of(pdx_doc *d, int font)
{
    if (font < 1 || font > d->fontCount || !d->fonts[font - 1]) {
        fail("no such font in this document: load one with pdfFontStandard or pdfFontLoad");
        return NULL;
    }
    return d->fonts[font - 1];
}

static int size_ok(double size)
{
    if (!finite_in(size, 0.1, 10000.0)) return fail("a size of text is from 0.1 to 10000 points");
    return 1;
}

/* The width in points of one run of UTF-16 text in a font and size: the
 * sum of its letters' advances, which is how far PDFium moves along the
 * line for each (it does not kern what it places), so a space counts and
 * the widths of two runs add up to the width of both. NOT a text object's
 * bounds: those are the ink's, which a space has none of. */
static double measure(pdx_doc *d, FPDF_FONT font, double size, const unsigned short *w)
{
    (void)d;
    double width = 0.0;
    for (size_t i = 0; w[i]; i++) {
        unsigned cp = w[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (w[i + 1] - 0xDC00u);
            i++;
        }
        float g = 0.0f;
        /* PDFium takes the letter's Unicode value and finds its glyph */
        if (p_FPDFFont_GetGlyphWidth(font, cp, (float)size, &g) && isfinite(g) && g > 0.0f) width += (double)g;
    }
    return width;
}

/* The twins of a document's font, or NULL. */
static const pdx_twins *twins_of(pdx_doc *d, FPDF_FONT font)
{
    for (int i = 0; i < d->fontCount; i++)
        if (d->fonts[i] == font) return d->twins[i];
    return NULL;
}

/* Write each letter that has a lower twin in this font as that twin, in
 * place: the page shows the same drawing, and a reader reads the letter
 * the drawing is filed under. A twin is never above its letter, so the
 * UTF-16 never grows (a letter beyond U+FFFF may shrink to one unit). */
static void apply_twins(const pdx_twins *t, unsigned short *w)
{
    if (!t || t->n == 0) return;
    size_t i = 0, o = 0;
    while (w[i]) {
        uint32_t cp = w[i];
        size_t units = 1;
        if (cp >= 0xD800 && cp <= 0xDBFF && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (uint32_t)(w[i + 1] - 0xDC00u);
            units = 2;
        }
        size_t lo = 0, hi = t->n;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2;
            if (t->from[mid] < cp) lo = mid + 1;
            else hi = mid;
        }
        if (lo < t->n && t->from[lo] == cp) cp = t->to[lo];
        if (cp >= 0x10000) {
            w[o++] = (unsigned short)(0xD800 + ((cp - 0x10000) >> 10));
            w[o++] = (unsigned short)(0xDC00 + ((cp - 0x10000) & 0x3FF));
        } else {
            w[o++] = (unsigned short)cp;
        }
        i += units;
    }
    w[o] = 0;
}

static double measure_utf8(pdx_doc *d, FPDF_FONT font, double size, const char *s, size_t n)
{
    if (n == 0) return 0.0;
    size_t count = 0;
    unsigned short *w = utf8n_to_utf16(s, n, &count);
    if (!w) return 0.0;
    apply_twins(twins_of(d, font), w);
    double width = measure(d, font, size, w);
    free(w);
    return width;
}

/* One line of text, placed with its baseline's left end at page point
 * (ox, oy), along the frame's axes turned by `angle` degrees. */
static int place_line(pdx_doc *d, FPDF_FONT font, double size, const pdx_frame *f, double angle,
                      double ox, double oy, const char *s, size_t n, const unsigned rgba[4])
{
    if (n == 0) return 1;
    size_t count = 0;
    unsigned short *w = utf8n_to_utf16(s, n, &count);
    if (!w) return fail("out of memory");
    apply_twins(twins_of(d, font), w);
    FPDF_PAGEOBJECT t = p_FPDFPageObj_CreateTextObj(d->doc, font, (float)size);
    if (!t) { free(w); return fail("the text could not be made"); }
    if (!p_FPDFText_SetText(t, (FPDF_WIDESTRING)w)) {
        free(w);
        p_FPDFPageObj_Destroy(t);
        return fail("the text could not be set in that font");
    }
    free(w);
    double rad = angle * 3.14159265358979323846 / 180.0;
    double cs = cos(rad), sn = sin(rad);
    /* the text's own x axis (u) and y axis (v), in page space */
    double ux = cs * f->ex_x + sn * f->ey_x, uy = cs * f->ex_y + sn * f->ey_y;
    double vx = -sn * f->ex_x + cs * f->ey_x, vy = -sn * f->ex_y + cs * f->ey_y;
    p_FPDFPageObj_SetFillColor(t, rgba[0], rgba[1], rgba[2], rgba[3]);
    p_FPDFPageObj_Transform(t, ux, uy, vx, vy, ox, oy);
    if (!p_FPDFPage_InsertObject(d->page, t)) {
        p_FPDFPageObj_Destroy(t);
        return fail("the text could not be added to the page");
    }
    page_changed(d);
    return 1;
}

/* ------------------------------------------------------------------ */
/* New documents and pages                                             */
/* ------------------------------------------------------------------ */

/* A new, empty document (no pages). Returns its handle, or 0. */
LC_API int pdx_new(void)
{
    ok_clear();
    if (!ready()) return 0;
    pdx_doc *d = (pdx_doc *)calloc(1, sizeof *d);
    if (!d) return fail("out of memory");
    d->doc = p_FPDF_CreateNewDocument();
    if (!d->doc) { free(d); return fail("PDFium could not make a new document"); }
    return open_finish(d);
}

/* A blank page of width x height points, put before page `at` (0, or a
 * number past the last page, puts it at the end). Returns the new page's
 * number, or 0. */
LC_API int pdx_page_add(int doc, int at, double width, double height)
{
    ok_clear();
    pdx_doc *d = doc_of(doc);
    if (!d) return fail("not an open document");
    if (!finite_in(width, 1.0, PDX_MAX_PAGE_SIDE) || !finite_in(height, 1.0, PDX_MAX_PAGE_SIDE))
        return fail("a page is from 1 to 14400 points a side");
    if (at < 0) return fail("no such page to put it before");
    int index = (at == 0 || at > d->pages) ? d->pages : at - 1;
    drop_page(d);                 /* the numbers of the pages after it move */
    FPDF_PAGE page = p_FPDFPage_New(d->doc, index, width, height);
    if (!page) return fail("PDFium could not add the page");
    d->pages = p_FPDF_GetPageCount(d->doc);
    /* the new page is the loaded one: a script writes on it next */
    d->page = page;
    d->pageNo = index + 1;
    d->dirty = 1;                 /* an empty content stream is written too */
    return index + 1;
}

/* Delete a page. 1 done, 0 refused. */
LC_API int pdx_page_delete(int doc, int pageNo)
{
    ok_clear();
    pdx_doc *d = doc_of(doc);
    if (!d) return fail("not an open document");
    if (pageNo < 1 || pageNo > d->pages) return fail("no such page");
    drop_page(d);
    p_FPDFPage_Delete(d->doc, pageNo - 1);
    d->pages = p_FPDF_GetPageCount(d->doc);
    if (d->pages < 0) d->pages = 0;
    return 1;
}

/* Turn a page: 0, 90, 180 or 270 degrees clockwise, as PDF's /Rotate. */
LC_API int pdx_page_set_rotation(int doc, int pageNo, int degrees)
{
    ok_clear();
    if (degrees != 0 && degrees != 90 && degrees != 180 && degrees != 270)
        return fail("a page turns by 0, 90, 180 or 270 degrees");
    pdx_doc *d = page_of(doc, pageNo);
    if (!d) return 0;
    p_FPDFPage_SetRotation(d->page, degrees / 90);
    page_changed(d);
    return 1;
}

/* Copy pages of document `source` into document `doc`, before page `at`
 * (0: at the end). `pages` is "1-3,5" (numbers from 1) or "" for every
 * page. Returns how many pages were added, or 0. */
LC_API int pdx_page_import(int doc, int source, const char *pages, int at)
{
    ok_clear();
    pdx_doc *d = doc_of(doc);
    pdx_doc *src = doc_of(source);
    if (!d || !src) return fail("not an open document");
    if (d == src) return fail("pages are copied from another document: open the file a second time to copy within it");
    if (at < 0) return fail("no such page to put them before");
    if (!pages) pages = "";
    size_t n = strlen(pages);
    if (n > 4096) return fail("the list of pages is longer than 4096 characters");
    for (size_t i = 0; i < n; i++) {
        char c = pages[i];
        if (!((c >= '0' && c <= '9') || c == ',' || c == '-' || c == ' '))
            return fail("a list of pages is numbers, commas and dashes, such as 1-3,5");
    }
    int index = (at == 0 || at > d->pages) ? d->pages : at - 1;
    commit_page(src);
    drop_page(d);
    int before = d->pages;
    if (!p_FPDF_ImportPages(d->doc, src->doc, n ? pages : NULL, index))
        return fail("the pages could not be copied (is every page number in the list a page of that document?)");
    d->pages = p_FPDF_GetPageCount(d->doc);
    if (d->pages < 0) d->pages = 0;
    return d->pages - before;
}

/* Flatten a page: its form fields and other annotations become part of
 * the page, drawn as they look, and can no longer be changed. 1 done. */
LC_API int pdx_page_flatten(int doc, int pageNo)
{
    ok_clear();
    pdx_doc *d = page_of(doc, pageNo);
    if (!d) return 0;
    commit_page(d);
    if (d->form) p_FORM_ForceToKillFocus(d->form);
    int r = p_FPDFPage_Flatten(d->page, FLAT_PRINT);
    if (r != FLATTEN_SUCCESS && r != FLATTEN_NOTHINGTODO) return fail("the page could not be flattened");
    /* PDFium wrote the page's content itself: load it again from that */
    d->dirty = 0;
    drop_page(d);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Saving                                                              */
/* ------------------------------------------------------------------ */
typedef struct {
    FPDF_FILEWRITE base;          /* first: PDFium hands this pointer back */
    FILE *fp;                     /* to a file, or                         */
    int toData;                   /* to s_data                             */
    int failed;
} pdx_writer;

static int write_block(FPDF_FILEWRITE *self, const void *data, unsigned long size)
{
    pdx_writer *w = (pdx_writer *)self;
    if (w->failed) return 0;
    if (size == 0) return 1;
    if (w->fp) {
        if (fwrite(data, 1, (size_t)size, w->fp) != (size_t)size) { w->failed = 1; return 0; }
        return 1;
    }
    if (w->toData) {
        if ((unsigned long long)s_dataLen + size > (unsigned long long)PDX_MAX_FILE) { w->failed = 1; return 0; }
        if (s_dataLen + size > s_dataCap) {
            size_t nc = s_dataCap ? s_dataCap : 65536;
            while (nc < s_dataLen + size) nc *= 2;
            unsigned char *nd = (unsigned char *)realloc(s_data, nc);
            if (!nd) { w->failed = 1; return 0; }
            s_data = nd;
            s_dataCap = nc;
        }
        memcpy(s_data + s_dataLen, data, (size_t)size);
        s_dataLen += size;
        return 1;
    }
    w->failed = 1;
    return 0;
}

static int save_flags(int flags, FPDF_DWORD *out)
{
    if (flags == 0) { *out = FPDF_NO_INCREMENTAL; return 1; }
    if (flags == 1) { *out = FPDF_INCREMENTAL; return 1; }
    return fail("save flags are 0 (write the whole file) or 1 (add the changes to the end)");
}

static int save_prepare(pdx_doc *d)
{
    commit_page(d);
    if (d->form) p_FORM_ForceToKillFocus(d->form);
    return 1;
}

#if defined(_WIN32)
static FILE *open_for_write(const char *path)
{
    wchar_t *w = widen(path);
    if (!w) return NULL;
    FILE *fp = _wfopen(w, L"wb");
    free(w);
    return fp;
}
static int replace_file(const char *from, const char *to)
{
    wchar_t *wf = widen(from), *wt = widen(to);
    int ok = wf && wt && MoveFileExW(wf, wt, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    free(wf); free(wt);
    return ok;
}
static void remove_file(const char *path)
{
    wchar_t *w = widen(path);
    if (w) { _wremove(w); free(w); }
}
#else
static FILE *open_for_write(const char *path) { return fopen(path, "wb"); }
static int replace_file(const char *from, const char *to) { return rename(from, to) == 0; }
static void remove_file(const char *path) { remove(path); }
#endif

/* Save a document to a file (UTF-8 path). flags: 0 writes the whole file
 * anew, 1 adds the changes to the end of the original (what keeps a
 * signed PDF's signature intact). The file is written beside its final
 * name first and moved into place, so a failed save leaves any file that
 * was there as it was. 1 saved, 0 refused. */
LC_API int pdx_save(int doc, const char *path, int flags)
{
    ok_clear();
    pdx_doc *d = doc_of(doc);
    if (!d) return fail("not an open document");
    if (!path || !path[0]) return fail("no file path");
    if (strlen(path) > PDX_PATH_MAX) return fail("the file path is too long");
    FPDF_DWORD how;
    if (!save_flags(flags, &how)) return 0;
    char temp[PDX_PATH_MAX + 32];
    snprintf(temp, sizeof temp, "%s.pdfxt-saving", path);
    FILE *fp = open_for_write(temp);
    if (!fp) return fail("the file could not be written there (does the folder exist, and may it be written to?)");
    save_prepare(d);
    pdx_writer w;
    memset(&w, 0, sizeof w);
    w.base.version = 1;
    w.base.WriteBlock = write_block;
    w.fp = fp;
    int ok = p_FPDF_SaveAsCopy(d->doc, &w.base, how) && !w.failed;
    if (fclose(fp) != 0) ok = 0;
    if (!ok) {
        remove_file(temp);
        return fail("the document could not be written (is the disk full?)");
    }
    if (!replace_file(temp, path)) {
        remove_file(temp);
        return fail("the file could not be replaced (is it open in another program, or is this the file the document was opened from? Save under another name)");
    }
    return 1;
}

/* The saved document as bytes (pdx_data_length long), for a script to
 * send, store or attach without a file. Empty when refused. */
LC_API const unsigned char *pdx_save_data(int doc, int flags)
{
    ok_clear();
    s_dataLen = 0;
    pdx_doc *d = doc_of(doc);
    if (!d) { fail("not an open document"); return s_noData; }
    FPDF_DWORD how;
    if (!save_flags(flags, &how)) return s_noData;
    save_prepare(d);
    pdx_writer w;
    memset(&w, 0, sizeof w);
    w.base.version = 1;
    w.base.WriteBlock = write_block;
    w.toData = 1;
    if (!p_FPDF_SaveAsCopy(d->doc, &w.base, how) || w.failed || s_dataLen == 0) {
        s_dataLen = 0;
        fail("the document could not be written (it may be larger than 2 GB)");
        return s_noData;
    }
    return s_data;
}

/* ------------------------------------------------------------------ */
/* Fonts                                                               */
/* ------------------------------------------------------------------ */
static int font_add(pdx_doc *d, FPDF_FONT f, pdx_twins *twins)
{
    if (d->fontCount >= PDX_MAX_FONTS) {
        p_FPDFFont_Close(f);
        twins_free(twins);
        return fail("a document holds at most 256 fonts");
    }
    d->twins[d->fontCount] = twins;
    d->fonts[d->fontCount++] = f;
    return d->fontCount;
}

/* ONE LETTER PER DRAWING. A TrueType font may draw two letters with one
 * glyph: Arial draws a space and a no-break space alike, the Greek capital
 * omega and the ohm sign, a hyphen and a soft hyphen. PDFium writes a
 * loaded font's text as glyph numbers and files each glyph under ONE
 * letter for readers (the PDF's ToUnicode map), the HIGHER of the two: so
 * "Hello world" written in Arial read back, searched for and copied out of
 * every reader as "Hello", a no-break space, "world" (the smoke test's
 * Greek word failed so on Windows and macOS, release run 46499500834,
 * 2026-11-30, and a font made to share a space's glyph did the same on
 * Linux). PDFium has no call to say which letter a glyph is.
 *
 * So the font PDFium is given maps each glyph from its LOWEST letter only
 * (a new cmap table, format 12, in place of the old), and each letter it
 * no longer maps is written as that lowest twin (apply_twins): the page
 * shows the same glyph, and a reader reads a space as a space. A font
 * with no shared glyph (most, DejaVu Sans among them) is given to PDFium
 * untouched. Anything this cannot read leaves the font untouched too: the
 * rewrite is an improvement, never a reason to refuse a font. */

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static unsigned be16(const unsigned char *p) { return ((unsigned)p[0] << 8) | (unsigned)p[1]; }

static void put32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);  p[3] = (unsigned char)v;
}

static uint32_t sfnt_sum(const unsigned char *p, size_t n)
{
    uint32_t sum = 0;
    size_t i = 0;
    for (; i + 4 <= n; i += 4) sum += be32(p + i);
    if (i < n) {
        unsigned char last[4] = {0, 0, 0, 0};
        memcpy(last, p + i, n - i);
        sum += be32(last);
    }
    return sum;
}

#define PDX_CODEPOINTS 0x110000u

/* gid[cp] for every letter of the font's Unicode cmap (0: none). 1 read,
 * 0 not a table this reads. */
static int cmap_read(const unsigned char *f, size_t len, size_t cmapAt, size_t cmapLen, unsigned numGlyphs,
                     uint16_t *gid)
{
    if (cmapLen < 4) return 0;
    unsigned nt = be16(f + cmapAt + 2);
    if (4 + (size_t)nt * 8 > cmapLen) return 0;
    size_t best12 = 0, best4 = 0;
    for (unsigned i = 0; i < nt; i++) {
        const unsigned char *r = f + cmapAt + 4 + (size_t)i * 8;
        unsigned pid = be16(r), eid = be16(r + 2);
        uint32_t off = be32(r + 4);
        /* Subtracted, never added: `off + 8` is 32-bit arithmetic, so an
         * offset of 0xFFFFFFF9 wrapped to 1, passed, and the read below went
         * 4 GB past the font (review of PR 238, 2026-12-01). */
        if (off > cmapLen || cmapLen - off < 8) continue;
        unsigned fmt = be16(f + cmapAt + off);
        int unicode = pid == 0 || (pid == 3 && (eid == 1 || eid == 10));
        if (!unicode) continue;
        if (fmt == 12 && !best12) best12 = cmapAt + off;
        if (fmt == 4 && !best4) best4 = cmapAt + off;
    }
    if (best12) {
        const unsigned char *t = f + best12;
        if (len - best12 < 16) return 0;
        uint32_t tlen = be32(t + 4), ng = be32(t + 12);
        /* len - best12, not best12 + tlen: where size_t is 32 bits (the
         * x86 and armv7 rows) the sum can wrap past a 4 GB length too. */
        if (tlen < 16 || tlen > len - best12 || ng > (tlen - 16) / 12) return 0;
        for (uint32_t g = 0; g < ng; g++) {
            const unsigned char *e = t + 16 + (size_t)g * 12;
            uint32_t a = be32(e), b = be32(e + 4), sg = be32(e + 8);
            if (a > b || b >= PDX_CODEPOINTS) return 0;
            for (uint32_t c = a; c <= b; c++) {
                uint32_t gi = sg + (c - a);
                if (gi == 0 || gi >= numGlyphs) continue;
                if (!gid[c]) gid[c] = (uint16_t)gi;
            }
        }
        return 1;
    }
    if (best4) {
        const unsigned char *t = f + best4;
        if (len - best4 < 14) return 0;
        unsigned tlen = be16(t + 2), segx2 = be16(t + 6);
        size_t seg = segx2 / 2;
        if (tlen < 16 + 4 * (size_t)segx2 || tlen > len - best4 || seg == 0) return 0;
        const unsigned char *ends = t + 14, *starts = t + 16 + segx2, *deltas = t + 16 + 2 * (size_t)segx2,
                            *roffs = t + 16 + 3 * (size_t)segx2;
        for (size_t s = 0; s < seg; s++) {
            unsigned end = be16(ends + 2 * s), start = be16(starts + 2 * s);
            unsigned delta = be16(deltas + 2 * s), roff = be16(roffs + 2 * s);
            if (start > end) continue;
            for (unsigned c = start; c <= end && c < 0xFFFF; c++) {
                unsigned gi;
                if (roff == 0) {
                    gi = (c + delta) & 0xFFFF;
                } else {
                    size_t at = (size_t)(roffs + 2 * s - t) + roff + 2 * (size_t)(c - start);
                    if (at + 2 > tlen) continue;
                    gi = be16(t + at);
                    if (gi) gi = (gi + delta) & 0xFFFF;
                }
                if (gi == 0 || gi >= numGlyphs) continue;
                if (!gid[c]) gid[c] = (uint16_t)gi;
            }
        }
        return 1;
    }
    return 0;
}

/* The font with one letter per glyph, and its twins; NULL (and *twins
 * NULL) when the font is better given to PDFium as it came. */
static unsigned char *one_letter_per_glyph(const unsigned char *f, size_t len, size_t *outLen, pdx_twins **twins)
{
    *twins = NULL;
    *outLen = 0;
    if (len < 12) return NULL;
    uint32_t version = be32(f);
    if (version != 0x00010000u && version != 0x74727565u /* true */ && version != 0x4F54544Fu /* OTTO */) return NULL;
    unsigned numTables = be16(f + 4);
    if (numTables == 0 || 12 + (size_t)numTables * 16 > len) return NULL;
    size_t cmapRec = 0, cmapAt = 0, cmapLen = 0, headAt = 0, headLen = 0;
    unsigned numGlyphs = 0;
    for (unsigned i = 0; i < numTables; i++) {
        const unsigned char *r = f + 12 + (size_t)i * 16;
        uint32_t off = be32(r + 8), tl = be32(r + 12);
        if (off > len || tl > len - off) return NULL;
        if (!memcmp(r, "cmap", 4)) { cmapRec = 12 + (size_t)i * 16; cmapAt = off; cmapLen = tl; }
        else if (!memcmp(r, "head", 4)) { headAt = off; headLen = tl; }
        else if (!memcmp(r, "maxp", 4) && tl >= 6) numGlyphs = be16(f + off + 4);
    }
    if (!cmapRec || numGlyphs == 0 || headLen < 12) return NULL;

    uint16_t *gid = (uint16_t *)calloc(PDX_CODEPOINTS, sizeof *gid);
    uint32_t *owner = (uint32_t *)malloc((size_t)numGlyphs * sizeof *owner);
    unsigned char *out = NULL;
    pdx_twins *tw = NULL;
    if (!gid || !owner || !cmap_read(f, len, cmapAt, cmapLen, numGlyphs, gid)) goto done;
    for (unsigned g = 0; g < numGlyphs; g++) owner[g] = PDX_CODEPOINTS;
    size_t shared = 0, groups = 0;
    for (uint32_t c = 0; c < PDX_CODEPOINTS; c++) {
        if (!gid[c]) continue;
        if (owner[gid[c]] == PDX_CODEPOINTS) owner[gid[c]] = c;
        else shared++;
    }
    if (shared == 0) goto done;   /* nothing to change: the font as it came */

    tw = (pdx_twins *)calloc(1, sizeof *tw);
    if (!tw) goto done;
    tw->from = (uint32_t *)malloc(shared * sizeof(uint32_t));
    tw->to = (uint32_t *)malloc(shared * sizeof(uint32_t));
    if (!tw->from || !tw->to) goto done;
    /* the kept letters as format 12 groups: consecutive letters on
     * consecutive glyphs share a group */
    uint32_t prevC = 0, prevG = 0;
    int have = 0;
    for (uint32_t c = 0; c < PDX_CODEPOINTS; c++) {
        if (!gid[c]) continue;
        if (owner[gid[c]] != c) {
            tw->from[tw->n] = c;
            tw->to[tw->n] = owner[gid[c]];
            tw->n++;
            continue;
        }
        if (!have || c != prevC + 1 || gid[c] != prevG + 1) groups++;
        have = 1;
        prevC = c;
        prevG = gid[c];
    }
    size_t subLen = 16 + groups * 12, newCmapLen = 4 + 8 + subLen;
    size_t at = (len + 3) & ~(size_t)3;
    size_t total = at + ((newCmapLen + 3) & ~(size_t)3);
    out = (unsigned char *)calloc(1, total);
    if (!out) goto done;
    memcpy(out, f, len);
    unsigned char *c12 = out + at;
    c12[0] = 0; c12[1] = 0; c12[2] = 0; c12[3] = 1;            /* version 0, one subtable  */
    c12[4] = 0; c12[5] = 3; c12[6] = 0; c12[7] = 10;           /* Windows, UCS-4           */
    put32(c12 + 8, 12);
    unsigned char *t = c12 + 12;
    t[0] = 0; t[1] = 12; t[2] = 0; t[3] = 0;                   /* format 12                */
    put32(t + 4, (uint32_t)subLen);
    put32(t + 8, 0);
    put32(t + 12, (uint32_t)groups);
    unsigned char *e = t + 16 - 12;
    have = 0;
    for (uint32_t c = 0; c < PDX_CODEPOINTS; c++) {
        if (!gid[c] || owner[gid[c]] != c) continue;
        if (!have || c != prevC + 1 || gid[c] != prevG + 1) {
            e += 12;
            put32(e, c);
            put32(e + 8, gid[c]);
        }
        put32(e + 4, c);
        have = 1;
        prevC = c;
        prevG = gid[c];
    }
    /* the table record, its checksum, and the font's checksum adjustment */
    put32(out + cmapRec + 4, sfnt_sum(c12, newCmapLen));
    put32(out + cmapRec + 8, (uint32_t)at);
    put32(out + cmapRec + 12, (uint32_t)newCmapLen);
    put32(out + headAt + 8, 0);
    put32(out + headAt + 8, 0xB1B0AFBAu - sfnt_sum(out, total));
    *outLen = total;
done:
    free(gid);
    free(owner);
    if (out && tw && tw->n == shared) {
        *twins = tw;
        return out;
    }
    free(out);
    twins_free(tw);
    return NULL;
}

/* One of the 14 fonts every PDF reader has (Helvetica, Helvetica-Bold,
 * Times-Roman, Courier, ...). Not stored in the file, so it adds nothing
 * to its size; it covers Western European letters. Returns the font's
 * number in this document, or 0. */
LC_API int pdx_font_standard(int doc, const char *name)
{
    ok_clear();
    pdx_doc *d = doc_of(doc);
    if (!d) return fail("not an open document");
    if (!name || !name[0] || strlen(name) > 64) return fail("no font name");
    FPDF_FONT f = p_FPDFText_LoadStandardFont(d->doc, name);
    if (!f) return fail("not one of the 14 standard PDF fonts (Helvetica, Times-Roman, Courier, Symbol, ZapfDingbats and their bold and italic faces)");
    return font_add(d, f, NULL);
}

static int font_from_bytes(pdx_doc *d, const unsigned char *bytes, size_t length)
{
    if (length < 12) return fail("not a font file");
    if (d->fontCount >= PDX_MAX_FONTS) return fail("a document holds at most 256 fonts");
    pdx_twins *twins = NULL;
    size_t oneLen = 0;
    unsigned char *one = one_letter_per_glyph(bytes, length, &oneLen, &twins);
    FPDF_FONT f = NULL;
    if (one) {
        f = p_FPDFText_LoadFont(d->doc, one, (uint32_t)oneLen, FPDF_FONT_TRUETYPE, 1);
        free(one);                /* PDFium keeps its own copy */
        if (!f) {                 /* the font as it came, rather than none */
            twins_free(twins);
            twins = NULL;
        }
    }
    if (!f) f = p_FPDFText_LoadFont(d->doc, bytes, (uint32_t)length, FPDF_FONT_TRUETYPE, 1);
    if (!f) return fail("PDFium could not read the font (a TrueType .ttf file is needed)");
    return font_add(d, f, twins);
}

/* A TrueType font file, stored in the document whole, so every letter it
 * has can be written and every reader shows it. Returns its number. */
LC_API int pdx_font_load(int doc, const char *path)
{
    ok_clear();
    pdx_doc *d = doc_of(doc);
    if (!d) return fail("not an open document");
    if (!path || !path[0]) return fail("no file path");
    FILE *fp;
#if defined(_WIN32)
    wchar_t *w = widen(path);
    if (!w) return fail("the file path is not valid text");
    fp = _wfopen(w, L"rb");
    free(w);
#else
    fp = fopen(path, "rb");
#endif
    if (!fp) return fail("the font file could not be opened");
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return fail("the font file could not be read"); }
    long size = ftell(fp);
    if (size <= 0 || size > PDX_MAX_FONT_FILE) { fclose(fp); return fail("a font file is from 1 byte to 32 MB"); }
    rewind(fp);
    unsigned char *buf = (unsigned char *)malloc((size_t)size);
    if (!buf) { fclose(fp); return fail("out of memory"); }
    size_t got = fread(buf, 1, (size_t)size, fp);
    fclose(fp);
    if (got != (size_t)size) { free(buf); return fail("the font file could not be read"); }
    int r = font_from_bytes(d, buf, (size_t)size);
    free(buf);                    /* PDFium keeps its own copy */
    return r;
}

/* The same, from the bytes of a font file. */
LC_API int pdx_font_load_data(int doc, const unsigned char *bytes, int length)
{
    ok_clear();
    pdx_doc *d = doc_of(doc);
    if (!d) return fail("not an open document");
    if (!bytes || length <= 0 || length > PDX_MAX_FONT_FILE) return fail("a font file is from 1 byte to 32 MB");
    return font_from_bytes(d, bytes, (size_t)length);
}

/* "ascent,descent" of a font at a size, in points: how far its letters
 * reach above the baseline and below it (both positive). A line of text
 * whose top is at y has its baseline at y + ascent. */
LC_API const char *pdx_font_metrics(int doc, int font, double size)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = doc_of(doc);
    if (!d) { fail("not an open document"); return tb_result(); }
    FPDF_FONT f = font_of(d, font);
    if (!f || !size_ok(size)) return tb_result();
    float a = 0, de = 0;
    if (!p_FPDFFont_GetAscent(f, (float)size, &a) || !p_FPDFFont_GetDescent(f, (float)size, &de)) {
        fail("PDFium could not measure the font");
        return tb_result();
    }
    tb_num((double)a); tb_char(','); tb_num(fabs((double)de));
    return tb_result();
}

/* The width in points of one line of text in a font and size. */
LC_API double pdx_text_width(int doc, int font, double size, const char *text)
{
    ok_clear();
    pdx_doc *d = doc_of(doc);
    if (!d) { fail("not an open document"); return 0.0; }
    FPDF_FONT f = font_of(d, font);
    if (!f || !size_ok(size) || !text) return 0.0;
    size_t n = strlen(text);
    if (n > PDX_MAX_PLACE) { fail("the text is longer than 1 MB"); return 0.0; }
    return measure_utf8(d, f, size, text, n);
}

/* ------------------------------------------------------------------ */
/* Text                                                                */
/* ------------------------------------------------------------------ */

/* Text on a page: the LEFT END OF THE BASELINE of its first line is at
 * x, y (points from the top left as displayed), turned `angle` degrees
 * counter-clockwise about that point. A line break starts a new line
 * 1.2 sizes further down. 1 placed, 0 refused. */
LC_API int pdx_add_text(int doc, int pageNo, int font, double size, double x, double y,
                        const char *text, const char *color, double angle)
{
    ok_clear();
    pdx_doc *d = page_of(doc, pageNo);
    if (!d) return 0;
    FPDF_FONT f = font_of(d, font);
    if (!f || !size_ok(size)) return 0;
    if (!finite_in(angle, -36000.0, 36000.0)) return fail("an angle is a number of degrees");
    if (!text) text = "";
    size_t n = strlen(text);
    if (n > PDX_MAX_PLACE) return fail("the text is longer than 1 MB");
    unsigned rgba[4];
    int given;
    if (!color_or_fail(color, rgba, &given)) return 0;
    pdx_frame fr;
    if (!frame_of(d, x, y, &fr)) return 0;
    double rad = angle * 3.14159265358979323846 / 180.0;
    /* "down" for the next line: minus the text's own y axis */
    double vx = -sin(rad) * fr.ex_x + cos(rad) * fr.ey_x;
    double vy = -sin(rad) * fr.ex_y + cos(rad) * fr.ey_y;
    double lead = size * 1.2;
    size_t start = 0;
    int line = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i < n && text[i] != '\n' && text[i] != '\r') continue;
        size_t len = i - start;
        if (!place_line(d, f, size, &fr, angle, fr.ox - line * lead * vx, fr.oy - line * lead * vy,
                        text + start, len, rgba))
            return 0;
        line++;
        if (i < n && text[i] == '\r' && i + 1 < n && text[i + 1] == '\n') i++;
        start = i + 1;
    }
    return 1;
}

/* The layout of a text box, shared by placing and measuring. Words are
 * runs of anything but a space, a tab or a line break; a line break ends
 * a paragraph; a word wider than the box is cut between letters. */
typedef struct {
    pdx_doc *d;
    FPDF_FONT font;
    double size, left, top, width, height, lead, ascent, descent;
    int align;                    /* 0 left, 1 centre, 2 right             */
    int place;                    /* 1 place the lines, 0 only measure     */
    unsigned rgba[4];
    pdx_frame frame;              /* place: the display's axes             */
    int lines;                    /* lines laid out                        */
    size_t rest;                  /* place: the byte the unplaced text starts at */
    int full;                     /* the box ran out of room               */
} pdx_box;

/* The byte length of the UTF-8 letter starting at s[i]. */
static size_t letter_len(const char *s, size_t i, size_t n)
{
    unsigned char c = (unsigned char)s[i];
    size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
    if (i + len > n) len = n - i;
    return len ? len : 1;
}

/* Lay out (and place) one line made of the bytes s[a..b), words joined by
 * one space. 0 when the box is full (nothing placed), -1 refused. */
static int box_line(pdx_box *bx, const char *line, size_t len)
{
    double baseline = bx->ascent + bx->lines * bx->lead;
    if (bx->height > 0.0 && baseline + bx->descent > bx->height + 0.001) {
        bx->full = 1;
        return 0;
    }
    if (bx->place && len > 0) {
        double x = bx->left;
        if (bx->align) {
            double w = measure_utf8(bx->d, bx->font, bx->size, line, len);
            x += bx->align == 1 ? (bx->width - w) / 2.0 : (bx->width - w);
        }
        pdx_frame fr;
        if (!frame_of(bx->d, x, bx->top + baseline, &fr)) return -1;
        if (!place_line(bx->d, bx->font, bx->size, &fr, 0.0, fr.ox, fr.oy, line, len, bx->rgba)) return -1;
    }
    bx->lines++;
    return 1;
}

static int box_layout(pdx_box *bx, const char *text, size_t n)
{
    double space = measure_utf8(bx->d, bx->font, bx->size, "a a", 3)
                 - measure_utf8(bx->d, bx->font, bx->size, "aa", 2);
    if (space < 0.0) space = 0.0;
    char *line = (char *)malloc(n + 1);
    if (!line) return fail("out of memory");
    size_t i = 0;
    while (i < n) {
        /* one paragraph: up to a line break */
        size_t para = i;
        size_t end = i;
        while (end < n && text[end] != '\n' && text[end] != '\r') end++;
        size_t lineLen = 0;
        double lineWidth = 0.0;
        size_t lineStart = para;       /* where the current line's text began */
        size_t k = i;
        int placedAny = 0;
        while (k < end) {
            while (k < end && (text[k] == ' ' || text[k] == '\t')) k++;
            if (k >= end) break;
            size_t ws = k;
            while (k < end && text[k] != ' ' && text[k] != '\t') k++;
            size_t wl = k - ws;
            double ww = measure_utf8(bx->d, bx->font, bx->size, text + ws, wl);
            double need = lineLen ? lineWidth + space + ww : ww;
            if (lineLen && need > bx->width + 0.001) {
                int r = box_line(bx, line, lineLen);
                if (r <= 0) { free(line); bx->rest = lineStart; return r < 0 ? 0 : 1; }
                placedAny = 1;
                lineLen = 0;
                lineWidth = 0.0;
                lineStart = ws;
                need = ww;
            }
            if (!lineLen) lineStart = ws;
            if (ww > bx->width + 0.001) {
                /* a word wider than the box: cut it between letters */
                size_t p = ws;
                while (p < ws + wl) {
                    size_t q = p, best = p;
                    while (q < ws + wl) {
                        size_t nq = q + letter_len(text, q, ws + wl);
                        if (measure_utf8(bx->d, bx->font, bx->size, text + p, nq - p) > bx->width + 0.001 && best > p)
                            break;
                        best = q = nq;
                    }
                    if (q >= ws + wl) {
                        /* the last piece starts a line the next words may join */
                        memcpy(line, text + p, ws + wl - p);
                        lineLen = ws + wl - p;
                        lineWidth = measure_utf8(bx->d, bx->font, bx->size, text + p, lineLen);
                        lineStart = p;
                        break;
                    }
                    int r = box_line(bx, text + p, best - p);
                    if (r <= 0) { free(line); bx->rest = p; return r < 0 ? 0 : 1; }
                    placedAny = 1;
                    p = best;
                }
                continue;
            }
            if (lineLen) line[lineLen++] = ' ';
            memcpy(line + lineLen, text + ws, wl);
            lineLen += wl;
            lineWidth = need;
        }
        if (lineLen || !placedAny) {
            /* the paragraph's last line, or an empty paragraph's one line */
            int r = box_line(bx, line, lineLen);
            if (r <= 0) { free(line); bx->rest = lineLen ? lineStart : para; return r < 0 ? 0 : 1; }
        }
        i = end;
        if (i < n && text[i] == '\r' && i + 1 < n && text[i + 1] == '\n') i++;
        if (i < n) i++;
    }
    free(line);
    bx->rest = n;
    return 1;
}

static int box_start(pdx_box *bx, pdx_doc *d, int font, double size, double width, double leading)
{
    memset(bx, 0, sizeof *bx);
    bx->d = d;
    bx->font = font_of(d, font);
    if (!bx->font || !size_ok(size)) return 0;
    if (!finite_in(width, 1.0, 1.0e6)) return fail("a box is at least 1 point wide");
    if (!isfinite(leading) || leading < 0.0 || leading > 100.0) return fail("line spacing is from 0 (1.2, the default) to 100 sizes");
    bx->size = size;
    bx->width = width;
    bx->lead = size * (leading > 0.0 ? leading : 1.2);
    float a = 0, de = 0;
    if (!p_FPDFFont_GetAscent(bx->font, (float)size, &a) || !p_FPDFFont_GetDescent(bx->font, (float)size, &de))
        return fail("PDFium could not measure the font");
    bx->ascent = (double)a;
    bx->descent = fabs((double)de);
    return 1;
}

/* Text set in a box: wrapped at spaces to `width` points, from the box's
 * top down, `leading` sizes apart (0 for 1.2), aligned 0 left, 1 centred
 * or 2 right. `height` 0 means no limit. Returns the text that did NOT
 * fit (empty when all of it did), so a script can carry it to the next
 * page; on a refusal it returns empty and pdx_last_error says why. */
LC_API const char *pdx_add_text_box(int doc, int pageNo, int font, double size, double left, double top,
                                    double width, double height, const char *text, const char *color,
                                    int align, double leading)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = page_of(doc, pageNo);
    if (!d) return tb_result();
    pdx_box bx;
    if (!box_start(&bx, d, font, size, width, leading)) return tb_result();
    if (!finite_in(left, -1.0e6, 1.0e6) || !finite_in(top, -1.0e6, 1.0e6)) {
        fail("a position is not numbers a page can hold");
        return tb_result();
    }
    if (!isfinite(height) || height < 0.0 || height > 1.0e6) { fail("a box's height is 0 (no limit) or more"); return tb_result(); }
    if (align < 0 || align > 2) { fail("align is 0 (left), 1 (centre) or 2 (right)"); return tb_result(); }
    int given;
    if (!color_or_fail(color, bx.rgba, &given)) return tb_result();
    if (!text) text = "";
    size_t n = strlen(text);
    if (n > PDX_MAX_PLACE) { fail("the text is longer than 1 MB"); return tb_result(); }
    bx.left = left;
    bx.top = top;
    bx.height = height;
    bx.align = align;
    bx.place = 1;
    if (!box_layout(&bx, text, n)) return tb_result();
    if (bx.rest < n) tb_bytes(text + bx.rest, n - bx.rest);
    return tb_result();
}

/* The height in points that pdx_add_text_box would fill with all of the
 * text in a box `width` wide: from the box's top to the lowest letter's
 * bottom. 0 for no text, or refused. */
LC_API double pdx_text_box_height(int doc, int font, double size, double width, const char *text, double leading)
{
    ok_clear();
    pdx_doc *d = doc_of(doc);
    if (!d) { fail("not an open document"); return 0.0; }
    pdx_box bx;
    if (!box_start(&bx, d, font, size, width, leading)) return 0.0;
    if (!text || !text[0]) return 0.0;
    size_t n = strlen(text);
    if (n > PDX_MAX_PLACE) { fail("the text is longer than 1 MB"); return 0.0; }
    if (!box_layout(&bx, text, n) || bx.lines == 0) return 0.0;
    return bx.ascent + (bx.lines - 1) * bx.lead + bx.descent;
}

/* ------------------------------------------------------------------ */
/* Shapes and pictures                                                 */
/* ------------------------------------------------------------------ */
static int width_ok(double w)
{
    if (!finite_in(w, 0.0, 1000.0)) return fail("a line's width is from 0 to 1000 points");
    return 1;
}

static int insert_path(pdx_doc *d, FPDF_PAGEOBJECT path)
{
    if (!p_FPDFPage_InsertObject(d->page, path)) {
        p_FPDFPageObj_Destroy(path);
        return fail("the shape could not be added to the page");
    }
    page_changed(d);
    return 1;
}

/* A rectangle (left, top, right, bottom as displayed), filled with `fill`
 * and outlined in `stroke` `lineWidth` points wide; an empty colour is not
 * drawn, and one of the two must be given. 1 drawn. */
LC_API int pdx_add_rect(int doc, int pageNo, double left, double top, double right, double bottom,
                        const char *fill, const char *stroke, double lineWidth)
{
    ok_clear();
    pdx_doc *d = page_of(doc, pageNo);
    if (!d) return 0;
    unsigned f[4], s[4];
    int hasFill, hasStroke;
    if (!color_or_fail(fill, f, &hasFill) || !color_or_fail(stroke, s, &hasStroke) || !width_ok(lineWidth)) return 0;
    if (!hasFill && !hasStroke) return fail("a rectangle needs a fill colour, an outline colour or both");
    double x[4] = { left, right, right, left }, y[4] = { top, top, bottom, bottom };
    double px[4], py[4];
    for (int i = 0; i < 4; i++)
        if (!page_point(d, x[i], y[i], &px[i], &py[i])) return 0;
    FPDF_PAGEOBJECT path = p_FPDFPageObj_CreateNewPath((float)px[0], (float)py[0]);
    if (!path) return fail("the shape could not be made");
    for (int i = 1; i < 4; i++) p_FPDFPath_LineTo(path, (float)px[i], (float)py[i]);
    p_FPDFPath_Close(path);
    if (hasFill) p_FPDFPageObj_SetFillColor(path, f[0], f[1], f[2], f[3]);
    if (hasStroke) {
        p_FPDFPageObj_SetStrokeColor(path, s[0], s[1], s[2], s[3]);
        p_FPDFPageObj_SetStrokeWidth(path, (float)lineWidth);
    }
    p_FPDFPath_SetDrawMode(path, hasFill ? FPDF_FILLMODE_WINDING : FPDF_FILLMODE_NONE, hasStroke ? 1 : 0);
    return insert_path(d, path);
}

/* A straight line from x1, y1 to x2, y2 (as displayed), `color` (empty:
 * black), `lineWidth` points wide. 1 drawn. */
LC_API int pdx_add_line(int doc, int pageNo, double x1, double y1, double x2, double y2,
                        const char *color, double lineWidth)
{
    ok_clear();
    pdx_doc *d = page_of(doc, pageNo);
    if (!d) return 0;
    unsigned c[4];
    int given;
    if (!color_or_fail(color, c, &given) || !width_ok(lineWidth)) return 0;
    double ax, ay, bx, by;
    if (!page_point(d, x1, y1, &ax, &ay) || !page_point(d, x2, y2, &bx, &by)) return 0;
    FPDF_PAGEOBJECT path = p_FPDFPageObj_CreateNewPath((float)ax, (float)ay);
    if (!path) return fail("the shape could not be made");
    p_FPDFPath_LineTo(path, (float)bx, (float)by);
    p_FPDFPageObj_SetStrokeColor(path, c[0], c[1], c[2], c[3]);
    p_FPDFPageObj_SetStrokeWidth(path, (float)lineWidth);
    p_FPDFPath_SetDrawMode(path, FPDF_FILLMODE_NONE, 1);
    return insert_path(d, path);
}

/* An image object stretched over a rectangle of the display: PDF maps an
 * image's unit square, its bottom left corner to (e, f). */
static int place_image(pdx_doc *d, FPDF_PAGEOBJECT img, double left, double top, double right, double bottom)
{
    double blx, bly, brx, bry, tlx, tly;
    if (!page_point(d, left, bottom, &blx, &bly) || !page_point(d, right, bottom, &brx, &bry)
        || !page_point(d, left, top, &tlx, &tly)) {
        p_FPDFPageObj_Destroy(img);
        return 0;
    }
    p_FPDFImageObj_SetMatrix(img, brx - blx, bry - bly, tlx - blx, tly - bly, blx, bly);
    if (!p_FPDFPage_InsertObject(d->page, img)) {
        p_FPDFPageObj_Destroy(img);
        return fail("the picture could not be added to the page");
    }
    page_changed(d);
    return 1;
}

static int rect_ok(double left, double top, double right, double bottom)
{
    if (!finite_in(left, -1.0e6, 1.0e6) || !finite_in(top, -1.0e6, 1.0e6)
        || !finite_in(right, -1.0e6, 1.0e6) || !finite_in(bottom, -1.0e6, 1.0e6)
        || right - left < 0.01 || bottom - top < 0.01)
        return fail("a picture needs a rectangle with its right of its left and its bottom below its top");
    return 1;
}

/* A picture from the engine's imageData (pixelWidth x pixelHeight, 4
 * bytes a pixel: 0, red, green, blue), optionally followed by its
 * alphaData (1 byte a pixel), stretched over left, top, right, bottom.
 * 1 placed. */
LC_API int pdx_add_image(int doc, int pageNo, const unsigned char *bytes, int length, int pixelWidth,
                         int pixelHeight, double left, double top, double right, double bottom)
{
    ok_clear();
    pdx_doc *d = page_of(doc, pageNo);
    if (!d) return 0;
    if (pixelWidth < 1 || pixelHeight < 1 || pixelWidth > PDX_MAX_SIDE || pixelHeight > PDX_MAX_SIDE
        || (long long)pixelWidth * pixelHeight > PDX_MAX_PIXELS)
        return fail("a picture is from 1 to 16384 pixels a side, 40 million in all");
    size_t pixels = (size_t)pixelWidth * (size_t)pixelHeight;
    int alpha;
    if (bytes && length > 0 && (size_t)length == pixels * 4u) alpha = 0;
    else if (bytes && length > 0 && (size_t)length == pixels * 5u) alpha = 1;
    else return fail("the picture's bytes are not its imageData (4 bytes a pixel), or that followed by its alphaData (1 more)");
    if (!rect_ok(left, top, right, bottom)) return 0;
    unsigned char *buf = (unsigned char *)malloc(pixels * 4u);
    if (!buf) return fail("out of memory");
    const unsigned char *a = bytes + pixels * 4u;
    for (size_t i = 0; i < pixels; i++) {
        const unsigned char *p = bytes + i * 4u;
        buf[i * 4u] = p[3]; buf[i * 4u + 1] = p[2]; buf[i * 4u + 2] = p[1];
        buf[i * 4u + 3] = alpha ? a[i] : 255;
    }
    FPDF_BITMAP bmp = p_FPDFBitmap_CreateEx(pixelWidth, pixelHeight, alpha ? FPDFBitmap_BGRA : FPDFBitmap_BGRx,
                                            buf, pixelWidth * 4);
    FPDF_PAGEOBJECT img = bmp ? p_FPDFPageObj_NewImageObj(d->doc) : NULL;
    int ok = img && p_FPDFImageObj_SetBitmap(&d->page, 1, img, bmp);
    if (bmp) p_FPDFBitmap_Destroy(bmp);
    free(buf);                    /* the image object holds its own copy */
    if (!ok) {
        if (img) p_FPDFPageObj_Destroy(img);
        return fail("the picture could not be made");
    }
    return place_image(d, img, left, top, right, bottom);
}

typedef struct { const unsigned char *p; unsigned long n; } pdx_mem;

static int read_mem(void *param, unsigned long position, unsigned char *buf, unsigned long size)
{
    pdx_mem *m = (pdx_mem *)param;
    if (position > m->n || size > m->n - position) return 0;
    memcpy(buf, m->p + position, size);
    return 1;
}

/* A JPEG file's bytes, stored as they are (a photo stays its own size),
 * stretched over left, top, right, bottom. 1 placed. */
LC_API int pdx_add_jpeg(int doc, int pageNo, const unsigned char *bytes, int length,
                        double left, double top, double right, double bottom)
{
    ok_clear();
    pdx_doc *d = page_of(doc, pageNo);
    if (!d) return 0;
    if (!bytes || length < 4 || bytes[0] != 0xFF || bytes[1] != 0xD8 || bytes[2] != 0xFF)
        return fail("not the bytes of a JPEG file");
    if (!rect_ok(left, top, right, bottom)) return 0;
    pdx_mem m = { bytes, (unsigned long)length };
    FPDF_FILEACCESS access;
    memset(&access, 0, sizeof access);
    access.m_FileLen = (unsigned long)length;
    access.m_GetBlock = read_mem;
    access.m_Param = &m;
    FPDF_PAGEOBJECT img = p_FPDFPageObj_NewImageObj(d->doc);
    /* "Inline": the bytes are read now, so they need not outlive the call */
    if (!img || !p_FPDFImageObj_LoadJpegFileInline(&d->page, 1, img, &access)) {
        if (img) p_FPDFPageObj_Destroy(img);
        return fail("PDFium could not read the JPEG");
    }
    return place_image(d, img, left, top, right, bottom);
}

/* ------------------------------------------------------------------ */
/* Forms                                                               */
/* ------------------------------------------------------------------ */
static const char *field_type_name(int t)
{
    switch (t) {
        case FPDF_FORMFIELD_PUSHBUTTON:  return "button";
        case FPDF_FORMFIELD_CHECKBOX:    return "checkbox";
        case FPDF_FORMFIELD_RADIOBUTTON: return "radio";
        case FPDF_FORMFIELD_COMBOBOX:    return "combobox";
        case FPDF_FORMFIELD_LISTBOX:     return "listbox";
        case FPDF_FORMFIELD_TEXTFIELD:   return "text";
        case FPDF_FORMFIELD_SIGNATURE:   return "signature";
        default:                         return "unknown";
    }
}

/* The loaded page, told to the form module (it must know a page before
 * a field on it can be read by value or changed). */
static int form_page(pdx_doc *d)
{
    if (!d->form) return fail("PDFium could not start the form module for this document");
    if (!d->formPage) {
        p_FORM_OnAfterLoadPage(d->page, d->form);
        d->formPage = 1;
    }
    return 1;
}

typedef unsigned long (FPDF_CALLCONV *pdx_annot_text_fn)(FPDF_FORMHANDLE, FPDF_ANNOTATION, FPDF_WCHAR *, unsigned long);

/* A name, value or export value of a widget, as malloc'd UTF-8 ("" when
 * it has none); NULL only when out of memory. */
static char *annot_text(pdx_doc *d, FPDF_ANNOTATION a, pdx_annot_text_fn get)
{
    unsigned long need = get(d->form, a, NULL, 0);
    if (need < 2 || need > 1u << 20) { char *e = (char *)malloc(1); if (e) e[0] = 0; return e; }
    unsigned char *buf = (unsigned char *)malloc(need);
    if (!buf) return NULL;
    unsigned long got = get(d->form, a, (FPDF_WCHAR *)buf, need);
    char *s = (got >= 2 && got <= need) ? utf16le_to_utf8(buf, got) : NULL;
    free(buf);
    if (!s) { s = (char *)malloc(1); if (s) s[0] = 0; }
    return s;
}

static void tb_field(const char *s)
{
    /* one field of a tab-separated line: no tab or line break inside */
    for (; *s; s++) tb_char((*s == '\t' || *s == '\n' || *s == '\r') ? ' ' : *s);
}

/* Every form field's widget, one line each, in page order:
 * name TAB type TAB value TAB page TAB left,top,right,bottom TAB on-value.
 * type is text, checkbox, radio, combobox, listbox, button or signature;
 * a check box's or radio button's value is true or false, and its on-value
 * is the value it gives the field when chosen. */
LC_API const char *pdx_form_fields(int doc)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = doc_of(doc);
    if (!d) { fail("not an open document"); return tb_result(); }
    if (!d->form) return tb_result();
    int out = 0;
    for (int pg = 1; pg <= d->pages && out < 100000; pg++) {
        if (!page_of(doc, pg) || !form_page(d)) continue;
        pdx_view v = view_of(d);
        int count = p_FPDFPage_GetAnnotCount(d->page);
        for (int i = 0; i < count && out < 100000; i++) {
            FPDF_ANNOTATION a = p_FPDFPage_GetAnnot(d->page, i);
            if (!a) continue;
            if (p_FPDFAnnot_GetSubtype(a) == FPDF_ANNOT_WIDGET) {
                int type = p_FPDFAnnot_GetFormFieldType(d->form, a);
                char *name = annot_text(d, a, p_FPDFAnnot_GetFormFieldName);
                char *value = NULL, *on = NULL;
                int choice = type == FPDF_FORMFIELD_CHECKBOX || type == FPDF_FORMFIELD_RADIOBUTTON;
                if (!choice) value = annot_text(d, a, p_FPDFAnnot_GetFormFieldValue);
                else on = annot_text(d, a, p_FPDFAnnot_GetFormFieldExportValue);
                FS_RECTF r;
                if (name && (choice || value) && p_FPDFAnnot_GetRect(a, &r)) {
                    if (out++) tb_char('\n');
                    tb_field(name); tb_char('\t');
                    tb_str(field_type_name(type)); tb_char('\t');
                    if (choice) tb_str(p_FPDFAnnot_IsChecked(d->form, a) ? "true" : "false");
                    else tb_field(value);
                    tb_char('\t');
                    tb_int(pg); tb_char('\t');
                    tb_rect(d, v, r.left, r.top, r.right, r.bottom);
                    tb_char('\t');
                    if (on) tb_field(on);
                }
                free(name); free(value); free(on);
            }
            p_FPDFPage_CloseAnnot(a);
        }
    }
    return tb_result();
}

/* Find the first widget (from page 1) of the field `name`: loads its page
 * and returns the widget, which the caller closes; NULL if there is none. */
static FPDF_ANNOTATION find_field(int doc, pdx_doc *d, const char *name, int fromPage, int *pageOut, int *indexOut,
                                  int fromIndex)
{
    for (int pg = fromPage; pg <= d->pages; pg++) {
        if (!page_of(doc, pg) || !form_page(d)) continue;
        int count = p_FPDFPage_GetAnnotCount(d->page);
        for (int i = (pg == fromPage ? fromIndex : 0); i < count; i++) {
            FPDF_ANNOTATION a = p_FPDFPage_GetAnnot(d->page, i);
            if (!a) continue;
            if (p_FPDFAnnot_GetSubtype(a) == FPDF_ANNOT_WIDGET) {
                char *n = annot_text(d, a, p_FPDFAnnot_GetFormFieldName);
                int same = n && strcmp(n, name) == 0;
                free(n);
                if (same) { *pageOut = pg; *indexOut = i; return a; }
            }
            p_FPDFPage_CloseAnnot(a);
        }
    }
    return NULL;
}

/* The choices of a combo box or list box, one a line. */
LC_API const char *pdx_form_field_options(int doc, const char *name)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = doc_of(doc);
    if (!d) { fail("not an open document"); return tb_result(); }
    if (!name || !name[0] || !d->form) { fail("no such form field"); return tb_result(); }
    int pg, idx;
    FPDF_ANNOTATION a = find_field(doc, d, name, 1, &pg, &idx, 0);
    if (!a) { fail("no such form field"); return tb_result(); }
    int n = p_FPDFAnnot_GetOptionCount(d->form, a);
    for (int i = 0; i < n && i < 100000; i++) {
        unsigned long need = p_FPDFAnnot_GetOptionLabel(d->form, a, i, NULL, 0);
        if (i) tb_char('\n');
        if (need >= 2 && need <= 1u << 20) {
            unsigned char *buf = (unsigned char *)malloc(need);
            if (buf) {
                unsigned long got = p_FPDFAnnot_GetOptionLabel(d->form, a, i, (FPDF_WCHAR *)buf, need);
                if (got >= 2 && got <= need) tb_utf16le_bytes(buf, got, 1);
                free(buf);
            }
        }
    }
    p_FPDFPage_CloseAnnot(a);
    return tb_result();
}

static int truthy(const char *v, int *out)
{
    static const char *const yes[] = { "true", "yes", "on", "1", "x", NULL };
    static const char *const no[] = { "false", "no", "off", "0", "", NULL };
    char low[8];
    size_t n = strlen(v);
    if (n >= sizeof low) return 0;
    for (size_t i = 0; i <= n; i++) low[i] = (char)((v[i] >= 'A' && v[i] <= 'Z') ? v[i] + 32 : v[i]);
    for (int i = 0; yes[i]; i++) if (!strcmp(low, yes[i])) { *out = 1; return 1; }
    for (int i = 0; no[i]; i++) if (!strcmp(low, no[i])) { *out = 0; return 1; }
    return 0;
}

/* A click at the centre of a widget, as a person would make one. */
static void click(pdx_doc *d, FPDF_ANNOTATION a)
{
    FS_RECTF r;
    if (!p_FPDFAnnot_GetRect(a, &r)) return;
    double x = (r.left + r.right) / 2.0, y = (r.top + r.bottom) / 2.0;
    p_FORM_OnLButtonDown(d->form, d->page, 0, x, y);
    p_FORM_OnLButtonUp(d->form, d->page, 0, x, y);
}

/* Fill in a form field by its name. A text field takes any text; a check
 * box true or false (also yes/no, on/off, 1/0); a radio button group the
 * on-value of the button to choose; a combo box or list box the text of
 * one of its choices. 1 set, 0 refused. */
LC_API int pdx_form_set(int doc, const char *name, const char *value)
{
    ok_clear();
    pdx_doc *d = doc_of(doc);
    if (!d) return fail("not an open document");
    if (!name || !name[0]) return fail("no field name");
    if (!value) value = "";
    if (strlen(value) > PDX_MAX_PLACE) return fail("the value is longer than 1 MB");
    if (!d->form) return fail("PDFium could not start the form module for this document");
    int pg, idx;
    FPDF_ANNOTATION a = find_field(doc, d, name, 1, &pg, &idx, 0);
    if (!a) return fail("no such form field");
    int type = p_FPDFAnnot_GetFormFieldType(d->form, a);
    int ok = 0;
    if (type == FPDF_FORMFIELD_TEXTFIELD) {
        size_t n = 0;
        unsigned short *w = utf8_to_utf16(value, &n);
        if (!w) { p_FPDFPage_CloseAnnot(a); return fail("out of memory"); }
        if (p_FORM_SetFocusedAnnot(d->form, a)) {
            p_FORM_SelectAllText(d->form, d->page);
            p_FORM_ReplaceSelection(d->form, d->page, (FPDF_WIDESTRING)w);
            ok = 1;
        }
        free(w);
        p_FORM_ForceToKillFocus(d->form);
        p_FPDFPage_CloseAnnot(a);
        if (!ok) return fail("the field could not be changed (is it read-only?)");
    } else if (type == FPDF_FORMFIELD_CHECKBOX) {
        int want;
        if (!truthy(value, &want)) { p_FPDFPage_CloseAnnot(a); return fail("a check box takes true or false"); }
        if ((p_FPDFAnnot_IsChecked(d->form, a) ? 1 : 0) != want) click(d, a);
        p_FORM_ForceToKillFocus(d->form);
        ok = (p_FPDFAnnot_IsChecked(d->form, a) ? 1 : 0) == want;
        p_FPDFPage_CloseAnnot(a);
        if (!ok) return fail("the check box could not be changed (is it read-only?)");
    } else if (type == FPDF_FORMFIELD_RADIOBUTTON) {
        /* every button of the group, on every page, until one's on-value matches */
        for (;;) {
            char *on = annot_text(d, a, p_FPDFAnnot_GetFormFieldExportValue);
            int match = on && strcmp(on, value) == 0;
            free(on);
            if (match) {
                if (!p_FPDFAnnot_IsChecked(d->form, a)) click(d, a);
                p_FORM_ForceToKillFocus(d->form);
                ok = p_FPDFAnnot_IsChecked(d->form, a) ? 1 : 0;
                p_FPDFPage_CloseAnnot(a);
                if (!ok) return fail("the radio button could not be chosen (is it read-only?)");
                break;
            }
            p_FPDFPage_CloseAnnot(a);
            a = find_field(doc, d, name, pg, &pg, &idx, idx + 1);
            if (!a) return fail("no button of that radio group has that value (pdfFormFields lists each one's)");
        }
    } else if (type == FPDF_FORMFIELD_COMBOBOX || type == FPDF_FORMFIELD_LISTBOX) {
        int n = p_FPDFAnnot_GetOptionCount(d->form, a), found = -1;
        for (int i = 0; i < n && found < 0; i++) {
            unsigned long need = p_FPDFAnnot_GetOptionLabel(d->form, a, i, NULL, 0);
            if (need < 2 || need > 1u << 20) continue;
            unsigned char *buf = (unsigned char *)malloc(need);
            if (!buf) break;
            unsigned long got = p_FPDFAnnot_GetOptionLabel(d->form, a, i, (FPDF_WCHAR *)buf, need);
            char *label = (got >= 2 && got <= need) ? utf16le_to_utf8(buf, got) : NULL;
            free(buf);
            if (label && strcmp(label, value) == 0) found = i;
            free(label);
        }
        if (found < 0) { p_FPDFPage_CloseAnnot(a); return fail("that is not one of the field's choices (pdfFormFieldOptions lists them)"); }
        if (p_FORM_SetFocusedAnnot(d->form, a)) ok = p_FORM_SetIndexSelected(d->form, d->page, found, 1) ? 1 : 0;
        p_FORM_ForceToKillFocus(d->form);
        p_FPDFPage_CloseAnnot(a);
        if (!ok) return fail("the choice could not be made (is the field read-only?)");
    } else {
        p_FPDFPage_CloseAnnot(a);
        return fail("a button or a signature field cannot be filled in");
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Attachments                                                         */
/* ------------------------------------------------------------------ */

/* Attach a file's bytes to the document under `name` (what a reader shows;
 * an e-invoice's XML travels this way). 1 attached. */
LC_API int pdx_attachment_add(int doc, const char *name, const unsigned char *bytes, int length)
{
    ok_clear();
    pdx_doc *d = doc_of(doc);
    if (!d) return fail("not an open document");
    if (!name || !name[0] || strlen(name) > PDX_MAX_NAME) return fail("an attachment's name is from 1 to 1024 bytes");
    if (!bytes || length <= 0) return fail("no data");
    size_t n = 0;
    unsigned short *w = utf8_to_utf16(name, &n);
    if (!w) return fail("out of memory");
    FPDF_ATTACHMENT at = p_FPDFDoc_AddAttachment(d->doc, (FPDF_WIDESTRING)w);
    free(w);
    if (!at) return fail("the document already has an attachment of that name");
    if (!p_FPDFAttachment_SetFile(at, d->doc, bytes, (unsigned long)length))
        return fail("the attachment could not be stored");
    return 1;
}

/* The names of the document's attachments, one a line, in order. */
LC_API const char *pdx_attachments(int doc)
{
    ok_clear();
    tb_reset();
    pdx_doc *d = doc_of(doc);
    if (!d) { fail("not an open document"); return tb_result(); }
    int n = p_FPDFDoc_GetAttachmentCount(d->doc);
    for (int i = 0; i < n && i < 100000; i++) {
        FPDF_ATTACHMENT at = p_FPDFDoc_GetAttachment(d->doc, i);
        if (i) tb_char('\n');
        if (!at) continue;
        unsigned long need = p_FPDFAttachment_GetName(at, NULL, 0);
        if (need < 2 || need > 65536) continue;
        unsigned char *buf = (unsigned char *)malloc(need);
        if (!buf) continue;
        unsigned long got = p_FPDFAttachment_GetName(at, (FPDF_WCHAR *)buf, need);
        if (got >= 2 && got <= need) tb_utf16le_bytes(buf, got, 1);
        free(buf);
    }
    return tb_result();
}

/* The bytes of attachment number `index` (1 for the first). */
LC_API const unsigned char *pdx_attachment_data(int doc, int index)
{
    ok_clear();
    s_dataLen = 0;
    pdx_doc *d = doc_of(doc);
    if (!d) { fail("not an open document"); return s_noData; }
    int n = p_FPDFDoc_GetAttachmentCount(d->doc);
    if (index < 1 || index > n) { fail("no such attachment"); return s_noData; }
    FPDF_ATTACHMENT at = p_FPDFDoc_GetAttachment(d->doc, index - 1);
    unsigned long len = 0;
    if (!at || !p_FPDFAttachment_GetFile(at, NULL, 0, &len) || len == 0) {
        fail("the attachment holds no file");
        return s_noData;
    }
    if (len > (unsigned long)PDX_MAX_FILE) { fail("the attachment is larger than 2 GB"); return s_noData; }
    unsigned char *buf = data_take((size_t)len);
    if (!buf) { fail("out of memory"); return s_noData; }
    unsigned long got = 0;
    if (!p_FPDFAttachment_GetFile(at, buf, len, &got) || got != len) {
        fail("the attachment could not be read");
        return s_noData;
    }
    s_dataLen = (size_t)len;
    return buf;
}
