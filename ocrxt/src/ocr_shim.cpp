/*
 * ocr_shim.cpp - the flat C ABI that src/ocrxt.lcb binds, over Tesseract's
 * C++ API. Part of ocrxt for OpenXTalk (OXT).
 *
 * Tesseract (Apache 2.0) and Leptonica (BSD 2-clause) are built from source
 * at pinned commits (CMakeLists.txt), with zlib, libpng and libjpeg-turbo
 * under Leptonica so it reads PNG and JPEG files and writes the pictures of
 * a searchable PDF, and linked STATICALLY into this one library:
 * ocrxt.{so,dll,dylib}, exporting ocx_* and nothing else (src/ocrxt.map,
 * the derived ld64 list, MSVC's dllexport). Language data (the
 * .traineddata files) is NOT inside it: a stack downloads the languages it
 * needs into a folder of its own and names that folder (docs/getting-
 * started.md).
 *
 * The shape every export keeps (the binding and the gates rely on it):
 *
 *   - Handles are positive ints: a KIND (only the engine, here) in the top
 *     bits, a generation above a slot index. A handle of the wrong kind, a
 *     closed one or 0 is refused: getters answer 0 or empty, actions do
 *     nothing and say so in ocx_last_error.
 *   - A text result is a const char * into ONE buffer the shim owns (the
 *     next text call overwrites it), measured by ocx_text_length. The
 *     binding copies it at once; it is never a string the caller frees.
 *   - Every export is wrapped in guard(): Tesseract is C++ and so is the
 *     shim, and nothing may throw across extern "C" (suite rule 2).
 *   - Nothing here calls out of the library (suite rule 1). A recognition
 *     started with ocx_recognize_start runs on a thread of the shim's own,
 *     which touches only its engine and that engine's job record; the
 *     script polls it from a timer (ocx_recognize_step) and nothing is
 *     ever called back. While it runs, every other call on that engine is
 *     refused as busy.
 */

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
    #include <windows.h>
#else
    #include <dirent.h>
#endif

#include <tesseract/baseapi.h>
#include <tesseract/ocrclass.h>
#include <tesseract/renderer.h>
#include <tesseract/resultiterator.h>
#include <leptonica/allheaders.h>

#if defined(_WIN32)
    #define LC_API extern "C" __declspec(dllexport)
#else
    #define LC_API extern "C" __attribute__((visibility("default")))
#endif

/* The binding's checkABI() holds the same number (tools/check-lcb-
 * signatures.py and the suite's check-binary-freshness.py compare them).
 * Bump it with ANY change to the exported surface. */
#define OCX_ABI_VERSION 1

/* Bounds. A picture is refused above OCX_MAX_PIXELS (a 600 ppi A3 page is
 * about 70 million): Tesseract would try, and take the engine's memory
 * with it. OCX_MAX_FILE bounds an encoded file handed over as bytes. */
#define OCX_MAX_PIXELS   (200 * 1000 * 1000)
#define OCX_MAX_SIDE     65535
#define OCX_MAX_FILE     (512 * 1024 * 1024)
#define OCX_MAX_SLOTS    4095

/* The picture formats ocx_set_image takes (the binding's docs name them). */
#define OCX_FORMAT_XRGB  0  /* the engine's imageData: unused, R, G, B */
#define OCX_FORMAT_GRAY  1  /* one byte a pixel */
#define OCX_FORMAT_RGB   2  /* R, G, B */
#define OCX_FORMAT_RGBA  3  /* R, G, B, A (alpha ignored) */

namespace {

/* ---------------------------------------------------------------------
 * The one text buffer and the error text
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

template <typename F>
void guard_void(F body)
{
    try {
        body();
    } catch (...) {
        try { set_error("internal error"); } catch (...) {}
    }
}

/* Tesseract and Leptonica talk on stderr. Tesseract's tprintf goes to its
 * debug_file parameter, which every engine sets to the null device; and
 * Leptonica's messages are routed here, where the LAST one is kept: when
 * it refuses a file, its words say why ("pixReadMem: unknown format"). */
std::mutex g_lept_mutex;
std::string g_lept_last;

void lept_handler(const char *msg)
{
    try {
        std::lock_guard<std::mutex> lock(g_lept_mutex);
        g_lept_last = msg ? msg : "";
        while (!g_lept_last.empty() &&
               (g_lept_last.back() == '\n' || g_lept_last.back() == '\r'))
            g_lept_last.pop_back();
    } catch (...) {
    }
}

std::string lept_take()
{
    std::lock_guard<std::mutex> lock(g_lept_mutex);
    std::string s = g_lept_last;
    g_lept_last.clear();
    return s;
}

void quiet_once()
{
    static bool done = false;
    if (done)
        return;
    leptSetStderrHandler(lept_handler);
    /* debug_file is one of Tesseract's global parameters, and Init talks
     * before the options it is handed apply: so it is set here, once,
     * before any engine is opened. */
    tesseract::TessBaseAPI quiet;
    quiet.SetVariable("debug_file", "/dev/null");
    done = true;
}

/* ---------------------------------------------------------------------
 * Handles: kind (3 bits) | generation (12 bits) | slot (16 bits)
 * ------------------------------------------------------------------- */
enum Kind { K_ENGINE = 1 };

/* A recognition in the background. The worker thread writes `state`
 * last; the caller's thread reads it, and joins the thread before it
 * touches the engine again. */
struct Job {
    std::thread worker;
    tesseract::ETEXT_DESC monitor;
    std::atomic<bool> cancel{false};
    std::atomic<int> state{0};      /* 0 running, 1 done, -1 failed or cancelled */
    std::mutex m;
    std::condition_variable cv;
    std::string error;
};

struct Engine {
    tesseract::TessBaseAPI api;
    std::string datapath;
    std::string languages;
    bool has_image = false;
    bool recognized = false;
    std::unique_ptr<Job> job;
    std::unique_ptr<tesseract::TessPDFRenderer> pdf;
    std::string pdf_path;
    int pdf_pages = 0;
};

struct Slot {
    int gen = 0;
    Engine *obj = nullptr;
};

std::vector<Slot> g_slots;

int make_handle(int slot, int gen)
{
    return (int)(((unsigned)K_ENGINE << 28) | ((unsigned)(gen & 0xFFF) << 16) |
                 (unsigned)(slot + 1));
}

int add_handle(Engine *obj)
{
    for (size_t i = 0; i < g_slots.size(); i++) {
        if (g_slots[i].obj == nullptr && g_slots[i].gen < 0xFFF) {
            g_slots[i].gen++;
            g_slots[i].obj = obj;
            return make_handle((int)i, g_slots[i].gen);
        }
    }
    if (g_slots.size() >= OCX_MAX_SLOTS) {
        set_error("too many open engines");
        return 0;
    }
    Slot s;
    s.gen = 1;
    s.obj = obj;
    g_slots.push_back(s);
    return make_handle((int)g_slots.size() - 1, 1);
}

Engine *find_engine(int h)
{
    if (h <= 0 || ((unsigned)h >> 28) != (unsigned)K_ENGINE)
        return nullptr;
    int slot = (h & 0xFFFF) - 1;
    int gen = (h >> 16) & 0xFFF;
    if (slot < 0 || (size_t)slot >= g_slots.size() || g_slots[slot].gen != gen)
        return nullptr;
    return g_slots[slot].obj;
}

void drop_handle(int h)
{
    int slot = (h & 0xFFFF) - 1;
    if (slot >= 0 && (size_t)slot < g_slots.size())
        g_slots[slot].obj = nullptr;
}

/* The engine behind a handle, or null with the reason. */
Engine *need(int h)
{
    Engine *e = find_engine(h);
    if (!e)
        set_error("not an open engine handle");
    return e;
}

/* The same, and refused while a recognition runs in the background: the
 * worker owns the engine until ocx_recognize_step has seen it finish. */
Engine *need_idle(int h)
{
    Engine *e = need(h);
    if (e && e->job) {
        set_error("the engine is busy: a recognition is running "
                  "(ocx_recognize_step until it ends, or ocx_recognize_cancel)");
        return nullptr;
    }
    return e;
}

/* ---------------------------------------------------------------------
 * The background job
 * ------------------------------------------------------------------- */
bool job_cancelled(void *job, int /*words*/)
{
    return static_cast<Job *>(job)->cancel.load();
}

void run_job(Engine *e, Job *j)
{
    int rc = -1;
    std::string err;
    try {
        rc = e->api.Recognize(&j->monitor);
        if (rc != 0)
            err = j->cancel.load() ? "the recognition was cancelled"
                                   : "Tesseract could not recognize the picture";
    } catch (...) {
        rc = -1;
        err = "internal error during recognition";
    }
    {
        std::lock_guard<std::mutex> lock(j->m);
        j->error = err;
        j->state.store(rc == 0 ? 1 : -1);
    }
    j->cv.notify_all();
}

/* Waits for the job to end, joins it and records how it ended. */
int finish_job(Engine *e)
{
    Job *j = e->job.get();
    if (j->worker.joinable())
        j->worker.join();
    int st = j->state.load();
    std::string err = j->error;
    e->job.reset();
    e->recognized = (st == 1);
    if (st != 1)
        set_error(err.empty() ? "the recognition failed" : err);
    return st;
}

void stop_job(Engine *e)
{
    if (!e->job)
        return;
    e->job->cancel.store(true);
    finish_job(e);
}

void close_engine(int h)
{
    Engine *e = find_engine(h);
    if (!e)
        return;
    stop_job(e);
    if (e->pdf) {
        /* An unfinished PDF is ended, so the file it began is whole. */
        e->pdf->EndDocument();
        e->pdf.reset();
    }
    e->api.End();
    delete e;
    drop_handle(h);
}

/* ---------------------------------------------------------------------
 * Helpers
 * ------------------------------------------------------------------- */
std::string take_tess_text(char *t)
{
    std::string s = t ? t : "";
    delete[] t;
    return s;
}

/* Text inside one field of a tab-delimited line: a tab, return or line
 * feed becomes a space, so a line is always one item. */
std::string field(const char *t)
{
    std::string s = t ? t : "";
    for (char &c : s) {
        if (c == '\t' || c == '\r' || c == '\n')
            c = ' ';
    }
    while (!s.empty() && s.back() == ' ')
        s.pop_back();
    return s;
}

/* "name=value" lines (return or line feed between them). */
bool parse_pairs(const char *text, std::vector<std::string> &names,
                 std::vector<std::string> &values)
{
    std::string s = text ? text : "";
    size_t i = 0;
    while (i <= s.size()) {
        size_t eol = s.find_first_of("\r\n", i);
        if (eol == std::string::npos)
            eol = s.size();
        std::string line = s.substr(i, eol - i);
        i = eol + 1;
        if (line.empty())
            continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) {
            set_error("an option is not name=value: " + line);
            return false;
        }
        names.push_back(line.substr(0, eq));
        values.push_back(line.substr(eq + 1));
    }
    return true;
}

bool ends_with(const std::string &s, const char *suffix)
{
    size_t n = std::strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

/* The *.traineddata files in a folder, by name without the extension,
 * sorted. osd (orientation) is listed like any other. */
std::vector<std::string> list_languages(const std::string &folder)
{
    std::vector<std::string> out;
    const char *ext = ".traineddata";
#if defined(_WIN32)
    std::string pattern = folder + "\\*.traineddata";
    int wn = MultiByteToWideChar(CP_UTF8, 0, pattern.c_str(), -1, nullptr, 0);
    if (wn <= 0)
        return out;
    std::vector<wchar_t> wp((size_t)wn);
    MultiByteToWideChar(CP_UTF8, 0, pattern.c_str(), -1, wp.data(), wn);
    WIN32_FIND_DATAW fd;
    HANDLE hf = FindFirstFileW(wp.data(), &fd);
    if (hf == INVALID_HANDLE_VALUE)
        return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        int n = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, nullptr, 0, nullptr, nullptr);
        if (n <= 0)
            continue;
        std::string name((size_t)n - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, &name[0], n, nullptr, nullptr);
        if (ends_with(name, ext))
            out.push_back(name.substr(0, name.size() - std::strlen(ext)));
    } while (FindNextFileW(hf, &fd));
    FindClose(hf);
#else
    DIR *d = opendir(folder.c_str());
    if (!d)
        return out;
    while (struct dirent *ent = readdir(d)) {
        std::string name = ent->d_name;
        if (name.size() > std::strlen(ext) && ends_with(name, ext))
            out.push_back(name.substr(0, name.size() - std::strlen(ext)));
    }
    closedir(d);
#endif
    std::sort(out.begin(), out.end());
    return out;
}

std::string join_lines(const std::vector<std::string> &v)
{
    std::string s;
    for (size_t i = 0; i < v.size(); i++) {
        if (i)
            s += '\n';
        s += v[i];
    }
    return s;
}

const char *const k_too_large = "the picture is empty or larger than 200 million pixels";

bool too_large(l_int32 w, l_int32 h) { return (double)w * (double)h > OCX_MAX_PIXELS; }

/* A picture handed to Tesseract: it copies the pixels, so the Pix is
 * destroyed here either way. */
int take_pix(Engine *e, Pix *pix, const char *what)
{
    if (!pix) {
        std::string why = lept_take();
        set_error(std::string("could not read the ") + what +
                  (why.empty() ? "" : ": " + why));
        return 0;
    }
    l_int32 w = pixGetWidth(pix), h = pixGetHeight(pix);
    if (w <= 0 || h <= 0 || too_large(w, h)) {
        pixDestroy(&pix);
        set_error(k_too_large);
        return 0;
    }
    /* A file's own resolution is kept (Tesseract reads it from the Pix);
     * a picture with none is taken as 300 ppi, the size Tesseract's models
     * were trained near, rather than Tesseract's guess of 70. */
    if (pixGetXRes(pix) <= 0 || pixGetYRes(pix) <= 0)
        pixSetResolution(pix, 300, 300);
    e->api.SetImage(pix);
    pixDestroy(&pix);
    e->has_image = true;
    e->recognized = false;
    return 1;
}

/* Text out of a recognized engine. Tesseract recognizes on first ask; the
 * shim keeps that, so ocx_text works after only ocx_set_image. */
bool ready_for_text(Engine *e)
{
    if (!e->has_image) {
        set_error("no picture: ocx_set_image, ocx_set_image_file or ocx_set_image_bytes first");
        return false;
    }
    if (!e->recognized) {
        if (e->api.Recognize(nullptr) != 0) {
            set_error("Tesseract could not recognize the picture");
            return false;
        }
        e->recognized = true;
    }
    return true;
}

}  // namespace

/* =====================================================================
 * The library
 * =================================================================== */

LC_API int ocx_abi_version(void)
{
    return OCX_ABI_VERSION;
}

LC_API const char *ocx_library_version(void)
{
    return guard<const char *>("", [] {
        char *lv = getLeptonicaVersion();          /* "leptonica-1.87.0" */
        std::string l = lv ? lv : "leptonica";
        lept_free(lv);
        size_t dash = l.find('-');
        if (dash != std::string::npos)
            l = "leptonica " + l.substr(dash + 1);
        return set_text(std::string("ocrxt ABI ") + std::to_string(OCX_ABI_VERSION) +
                        "; tesseract " + tesseract::TessBaseAPI::Version() + "; " + l);
    });
}

LC_API const char *ocx_last_error(void)
{
    return guard<const char *>("", [] { return set_text(g_error); });
}

LC_API int ocx_text_length(const char *text)
{
    return guard(0, [&] { return text ? (int)std::strlen(text) : 0; });
}

/* The languages a folder holds (each NAME.traineddata as NAME), one a
 * line, sorted. Empty for a folder with none or no folder; no engine. */
LC_API const char *ocx_available_languages(const char *folder)
{
    return guard<const char *>("", [&] {
        clear_error();
        if (!folder || !*folder) {
            set_error("no folder named");
            return empty_text();
        }
        return set_text(join_lines(list_languages(folder)));
    });
}

/* Where a language's data can be downloaded: Tesseract's own "fast"
 * (`kind` 0, smaller and quicker, what most stacks want) or "best" (1,
 * larger and slower, a little more accurate) model for the language code
 * ("eng", "deu", "chi_sim", ...), at the commit of its repository this
 * release was tested with, so the file at the address never changes. The
 * shim downloads nothing: a stack fetches the URL itself and saves it as
 * NAME.traineddata in its language folder (docs/getting-started.md). */
LC_API const char *ocx_language_url(const char *language, int kind)
{
    return guard<const char *>("", [&] {
        clear_error();
        std::string l = language ? language : "";
        if (l.empty() || l.size() > 64) {
            set_error("no language code (such as eng)");
            return empty_text();
        }
        for (char c : l) {
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                  c == '_' || c == '-')) {
                set_error("a language code is letters, digits, - and _ (such as eng or chi_sim)");
                return empty_text();
            }
        }
        const char *repo;
        switch (kind) {
        case 0: repo = "tessdata_fast/87416418657359cb625c412a48b6e1d6d41c29bd"; break;
        case 1: repo = "tessdata_best/e12c65a915945e4c28e237a9b52bc4a8f39a0cec"; break;
        default:
            set_error("a kind is 0 (fast) or 1 (best)");
            return empty_text();
        }
        return set_text(std::string("https://raw.githubusercontent.com/tesseract-ocr/") + repo + "/" + l +
                        ".traineddata");
    });
}

/* =====================================================================
 * Engines
 * =================================================================== */

/* Opens an engine over the languages ("eng", or "eng+deu") whose
 * .traineddata files are in `folder`. `options` is empty or name=value
 * lines of Tesseract's parameters, including those only Init reads. Only
 * the LSTM recognizer is built in (the "fast" and "best" data both carry
 * it). Answers an engine handle, or 0 and the reason. */
LC_API int ocx_open(const char *folder, const char *languages, const char *options)
{
    return guard(0, [&] {
        clear_error();
        quiet_once();
        std::string dir = folder ? folder : "";
        std::string langs = (languages && *languages) ? languages : "eng";
        if (dir.empty()) {
            set_error("no language folder named");
            return 0;
        }
        std::vector<std::string> names, values;
        if (!parse_pairs(options, names, values))
            return 0;
        /* Tesseract's own chatter goes nowhere (set before Init, which
         * already talks). */
        names.insert(names.begin(), "debug_file");
        values.insert(values.begin(), "/dev/null");
        std::unique_ptr<Engine> e(new Engine());
        int rc = e->api.Init(dir.c_str(), langs.c_str(), tesseract::OEM_LSTM_ONLY, nullptr, 0,
                             &names, &values, false);
        if (rc != 0) {
            std::vector<std::string> have = list_languages(dir);
            std::string err = "could not open the languages \"" + langs + "\" from " + dir +
                              ": each needs its NAME.traineddata file there";
            if (have.empty())
                err += " (the folder holds none)";
            else
                err += " (it holds: " + join_lines(have) + ")";
            for (char &c : err) {
                if (c == '\n')
                    c = ' ';
            }
            set_error(err);
            return 0;
        }
        /* Tesseract's API starts in mode 6 (one block of text); its
         * command line, and this library, in 3 (find the blocks), which is
         * what a page, a receipt or a form needs. */
        e->api.SetPageSegMode(tesseract::PSM_AUTO);
        e->datapath = dir;
        e->languages = langs;
        int h = add_handle(e.get());
        if (h)
            e.release();
        return h;
    });
}

LC_API void ocx_close(int engine)
{
    guard_void([&] { close_engine(engine); });
}

LC_API int ocx_close_all(void)
{
    return guard(0, [] {
        int n = 0;
        for (size_t i = 0; i < g_slots.size(); i++) {
            if (g_slots[i].obj) {
                close_engine(make_handle((int)i, g_slots[i].gen));
                n++;
            }
        }
        return n;
    });
}

LC_API int ocx_open_count(void)
{
    return guard(0, [] {
        int n = 0;
        for (const Slot &s : g_slots) {
            if (s.obj)
                n++;
        }
        return n;
    });
}

LC_API int ocx_is_open(int engine)
{
    return guard(0, [&] { return find_engine(engine) ? 1 : 0; });
}

/* The languages the engine loaded, one a line. */
LC_API const char *ocx_languages(int engine)
{
    return guard<const char *>("", [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return empty_text();
        std::vector<std::string> v;
        e->api.GetLoadedLanguagesAsVector(&v);
        return set_text(join_lines(v));
    });
}

LC_API int ocx_set_variable(int engine, const char *name, const char *value)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        if (!name || !*name) {
            set_error("no parameter named");
            return 0;
        }
        if (!e->api.SetVariable(name, value ? value : "")) {
            set_error(std::string("Tesseract has no parameter \"") + name +
                      "\" it can set after opening (an Init-only one goes in ocx_open's options)");
            return 0;
        }
        e->recognized = false;
        return 1;
    });
}

LC_API const char *ocx_get_variable(int engine, const char *name)
{
    return guard<const char *>("", [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return empty_text();
        std::string v;
        if (!name || !e->api.GetVariableAsString(name, &v)) {
            set_error(std::string("Tesseract has no parameter \"") + (name ? name : "") + "\"");
            return empty_text();
        }
        return set_text(v);
    });
}

/* Tesseract's page segmentation modes, by their numbers (0 to 13; the
 * binding's docs list them). 0 (orientation only) needs osd data and the
 * legacy engine, which this build has not got, so it is refused. */
LC_API int ocx_set_page_mode(int engine, int mode)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        if (mode < 1 || mode > 13 || mode == 2) {
            set_error("a page mode is 1 or 3 to 13 (0 and 2 need the legacy engine, not built in)");
            return 0;
        }
        e->api.SetPageSegMode((tesseract::PageSegMode)mode);
        e->recognized = false;
        return 1;
    });
}

LC_API int ocx_page_mode(int engine)
{
    return guard(-1, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return -1;
        return (int)e->api.GetPageSegMode();
    });
}

/* =====================================================================
 * The picture
 * =================================================================== */

/* Pixels in memory: `format` is OCX_FORMAT_* and the rows are packed
 * (width times the pixel size, no padding). The engine's imageData is
 * OCX_FORMAT_XRGB. */
LC_API int ocx_set_image(int engine, const unsigned char *bytes, int length, int width, int height,
                         int format)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        int bpp;
        switch (format) {
        case OCX_FORMAT_XRGB: bpp = 4; break;
        case OCX_FORMAT_GRAY: bpp = 1; break;
        case OCX_FORMAT_RGB:  bpp = 3; break;
        case OCX_FORMAT_RGBA: bpp = 4; break;
        default:
            set_error("an image format is 0 (imageData), 1 (gray), 2 (RGB) or 3 (RGBA)");
            return 0;
        }
        if (width <= 0 || height <= 0 || width > OCX_MAX_SIDE || height > OCX_MAX_SIDE ||
            (double)width * (double)height > OCX_MAX_PIXELS) {
            set_error("the width and height must be 1 to 65535 and at most 200 million pixels");
            return 0;
        }
        double want = (double)width * (double)height * bpp;
        if (!bytes || length <= 0 || (double)length != want) {
            set_error("the picture is " + std::to_string(length) + " bytes; " +
                      std::to_string(width) + " x " + std::to_string(height) + " in this format is " +
                      std::to_string((long long)want));
            return 0;
        }
        Pix *pix = pixCreate(width, height, bpp == 1 ? 8 : 32);
        if (!pix) {
            set_error("out of memory for the picture");
            return 0;
        }
        l_uint32 *data = pixGetData(pix);
        l_int32 wpl = pixGetWpl(pix);
        for (int y = 0; y < height; y++) {
            const unsigned char *row = bytes + (size_t)y * (size_t)width * (size_t)bpp;
            l_uint32 *line = data + (size_t)y * (size_t)wpl;
            for (int x = 0; x < width; x++) {
                const unsigned char *p = row + (size_t)x * (size_t)bpp;
                if (bpp == 1) {
                    SET_DATA_BYTE(line, x, p[0]);
                } else if (format == OCX_FORMAT_XRGB) {
                    composeRGBPixel(p[1], p[2], p[3], line + x);
                } else {
                    composeRGBPixel(p[0], p[1], p[2], line + x);
                }
            }
        }
        if (bpp != 1)
            pixSetSpp(pix, 3);
        return take_pix(e, pix, "picture");
    });
}

/* A picture file: PNG, JPEG, BMP or PNM (Leptonica's readers built in).
 * The path is UTF-8. */
LC_API int ocx_set_image_file(int engine, const char *path)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        if (!path || !*path) {
            set_error("no file named");
            return 0;
        }
        lept_take();
        /* The size a file claims is read from its header first: decoding
         * is what allocates, and a few bytes can claim a picture of
         * gigabytes. A header that cannot be read is left to pixRead,
         * whose refusal says why. */
        l_int32 w = 0, h = 0;
        if (pixReadHeader(path, nullptr, &w, &h, nullptr, nullptr, nullptr) == 0 && too_large(w, h)) {
            set_error(k_too_large);
            return 0;
        }
        lept_take();
        return take_pix(e, pixRead(path), std::string("file " + std::string(path)).c_str());
    });
}

/* The same, from the file's bytes in memory (as `url "binfile:..."` or a
 * download gives them). */
LC_API int ocx_set_image_bytes(int engine, const unsigned char *bytes, int length)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        if (!bytes || length <= 0 || length > OCX_MAX_FILE) {
            set_error("no picture bytes, or more than 512 MB");
            return 0;
        }
        lept_take();
        l_int32 w = 0, h = 0;   /* as ocx_set_image_file: the header before the pixels */
        if (pixReadHeaderMem(bytes, (size_t)length, nullptr, &w, &h, nullptr, nullptr, nullptr) == 0 &&
            too_large(w, h)) {
            set_error(k_too_large);
            return 0;
        }
        lept_take();
        return take_pix(e, pixReadMem(bytes, (size_t)length), "picture's bytes");
    });
}

LC_API int ocx_image_width(int engine)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e || !e->has_image)
            return 0;
        Pix *p = e->api.GetInputImage();
        return p ? (int)pixGetWidth(p) : 0;
    });
}

LC_API int ocx_image_height(int engine)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e || !e->has_image)
            return 0;
        Pix *p = e->api.GetInputImage();
        return p ? (int)pixGetHeight(p) : 0;
    });
}

/* The picture's resolution in pixels an inch. Tesseract sizes text by it;
 * a file's own is kept, and 300 is assumed for a picture with none. */
LC_API int ocx_set_resolution(int engine, int ppi)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        if (!e->has_image) {
            set_error("no picture: set one first");
            return 0;
        }
        if (ppi < 30 || ppi > 2400) {
            set_error("a resolution is 30 to 2400 pixels an inch");
            return 0;
        }
        e->api.SetSourceResolution(ppi);
        e->recognized = false;
        return 1;
    });
}

/* Recognize only a part of the picture (pixels, from the top left). A
 * width or height of 0 means the whole picture again. Setting a new
 * picture forgets it. */
LC_API int ocx_set_rectangle(int engine, int left, int top, int width, int height)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        Pix *p = e->has_image ? e->api.GetInputImage() : nullptr;
        if (!p) {
            set_error("no picture: set one first");
            return 0;
        }
        int w = pixGetWidth(p), h = pixGetHeight(p);
        if (width == 0 || height == 0) {
            e->api.SetRectangle(0, 0, w, h);
        } else if (left < 0 || top < 0 || width < 0 || height < 0 || left >= w || top >= h) {
            set_error("the rectangle is not inside the picture");
            return 0;
        } else {
            e->api.SetRectangle(left, top, width, height);
        }
        e->recognized = false;
        return 1;
    });
}

/* =====================================================================
 * Recognition
 * =================================================================== */

/* Recognizes the picture now, on the caller's thread (seconds for a page:
 * ocx_recognize_start keeps a stack responsive instead). */
LC_API int ocx_recognize(int engine)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        if (!e->has_image) {
            set_error("no picture: set one first");
            return 0;
        }
        e->recognized = false;
        if (e->api.Recognize(nullptr) != 0) {
            set_error("Tesseract could not recognize the picture");
            return 0;
        }
        e->recognized = true;
        return 1;
    });
}

/* Starts recognizing on a thread of the shim's own and returns at once.
 * Step it from a timer with ocx_recognize_step; until that answers 1 or
 * -1 every other call on the engine is refused as busy. */
LC_API int ocx_recognize_start(int engine)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        if (!e->has_image) {
            set_error("no picture: set one first");
            return 0;
        }
        e->recognized = false;
        std::unique_ptr<Job> j(new Job());
        j->monitor.cancel = job_cancelled;
        j->monitor.cancel_this = j.get();
        Job *jp = j.get();
        e->job = std::move(j);
        try {
            jp->worker = std::thread(run_job, e, jp);
        } catch (...) {
            e->job.reset();
            set_error("could not start a thread for the recognition");
            return 0;
        }
        return 1;
    });
}

/* Waits up to `ms` milliseconds (0 to 1000) for a started recognition.
 * Answers 0 while it runs, 1 once it has finished (the engine is free and
 * its text is ready), -1 if it failed or was cancelled (the reason in
 * ocx_last_error), and -1 for an engine with none started. */
LC_API int ocx_recognize_step(int engine, int ms)
{
    return guard(-1, [&] {
        clear_error();
        Engine *e = need(engine);
        if (!e)
            return -1;
        if (!e->job) {
            set_error("no recognition is running on this engine");
            return -1;
        }
        if (ms < 0)
            ms = 0;
        if (ms > 1000)
            ms = 1000;
        Job *j = e->job.get();
        {
            std::unique_lock<std::mutex> lock(j->m);
            j->cv.wait_for(lock, std::chrono::milliseconds(ms),
                           [j] { return j->state.load() != 0; });
        }
        if (j->state.load() == 0)
            return 0;
        return finish_job(e) == 1 ? 1 : -1;
    });
}

/* How far a started recognition has come, 0 to 100 (Tesseract's own
 * count, which moves in steps), or -1 for an engine with none running. */
LC_API int ocx_recognize_progress(int engine)
{
    return guard(-1, [&] {
        clear_error();
        Engine *e = need(engine);
        if (!e)
            return -1;
        if (!e->job)
            return e->recognized ? 100 : -1;
        int p = e->job->monitor.progress;
        return p < 0 ? 0 : (p > 100 ? 100 : p);
    });
}

/* Asks a started recognition to stop; it ends at Tesseract's next check
 * (between words), and the next ocx_recognize_step answers -1. */
LC_API void ocx_recognize_cancel(int engine)
{
    guard_void([&] {
        Engine *e = find_engine(engine);
        if (e && e->job)
            e->job->cancel.store(true);
    });
}

/* =====================================================================
 * The results
 * =================================================================== */

LC_API const char *ocx_text(int engine)
{
    return guard<const char *>("", [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e || !ready_for_text(e))
            return empty_text();
        return set_text(take_tess_text(e->api.GetUTF8Text()));
    });
}

/* hOCR (HTML with the words' boxes), Tesseract's TSV, or ALTO XML; the
 * page number written into them is `page` (1 for the first). */
LC_API const char *ocx_hocr(int engine, int page)
{
    return guard<const char *>("", [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e || !ready_for_text(e))
            return empty_text();
        return set_text(take_tess_text(e->api.GetHOCRText(page > 0 ? page - 1 : 0)));
    });
}

LC_API const char *ocx_tsv(int engine, int page)
{
    return guard<const char *>("", [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e || !ready_for_text(e))
            return empty_text();
        return set_text(take_tess_text(e->api.GetTSVText(page > 0 ? page - 1 : 0)));
    });
}

LC_API const char *ocx_alto(int engine, int page)
{
    return guard<const char *>("", [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e || !ready_for_text(e))
            return empty_text();
        return set_text(take_tess_text(e->api.GetAltoText(page > 0 ? page - 1 : 0)));
    });
}

/* The mean confidence of the words, 0 to 100. */
LC_API int ocx_mean_confidence(int engine)
{
    return guard(-1, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e || !ready_for_text(e))
            return -1;
        return e->api.MeanTextConf();
    });
}

/* Every block (1), paragraph (2), line (3), word (4) or character (5) of
 * the recognized text, one a line: its text, its confidence (0 to 100,
 * two decimals), and its box as left, top, right, bottom in the picture's
 * pixels, tab-delimited. A tab or return inside the text is a space. */
LC_API const char *ocx_items(int engine, int level)
{
    return guard<const char *>("", [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return empty_text();
        tesseract::PageIteratorLevel lv;
        switch (level) {
        case 1: lv = tesseract::RIL_BLOCK; break;
        case 2: lv = tesseract::RIL_PARA; break;
        case 3: lv = tesseract::RIL_TEXTLINE; break;
        case 4: lv = tesseract::RIL_WORD; break;
        case 5: lv = tesseract::RIL_SYMBOL; break;
        default:
            set_error("a level is 1 (blocks), 2 (paragraphs), 3 (lines), 4 (words) or 5 (characters)");
            return empty_text();
        }
        if (!ready_for_text(e))
            return empty_text();
        std::unique_ptr<tesseract::ResultIterator> it(e->api.GetIterator());
        std::string out;
        if (it) {
            it->Begin();
            do {
                if (it->Empty(lv))
                    continue;
                char *t = it->GetUTF8Text(lv);
                std::string text = field(t);
                delete[] t;
                int l = 0, tp = 0, r = 0, b = 0;
                it->BoundingBox(lv, &l, &tp, &r, &b);
                /* The confidence with a "." in every locale: printf's %f
                 * follows LC_NUMERIC, and an engine built on GTK may leave
                 * the user's in place, where "87,50" is no number to script. */
                char conf[48];
                std::snprintf(conf, sizeof conf, "%.2f", (double)it->Confidence(lv));
                for (char *c = conf; *c; c++)
                    if (*c == ',')
                        *c = '.';
                char nums[112];
                std::snprintf(nums, sizeof nums, "\t%s\t%d\t%d\t%d\t%d", conf, l, tp, r, b);
                if (!out.empty())
                    out += '\n';
                out += text;
                out += nums;
            } while (it->Next(lv));
        }
        return set_text(out);
    });
}

/* =====================================================================
 * Searchable PDF
 * =================================================================== */

/* Begins a PDF at `path` (which must end in .pdf): each ocx_pdf_add_page
 * adds the engine's current picture with its recognized text as an
 * invisible layer over it, so the page can be searched and its text
 * copied. With `textonly` 1 the pages hold the text layer alone. */
LC_API int ocx_pdf_begin(int engine, const char *path, const char *title, int textonly)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        if (e->pdf) {
            set_error("a PDF is already begun on this engine: ocx_pdf_end it first");
            return 0;
        }
        std::string p = path ? path : "";
        if (p.size() < 5 || !(ends_with(p, ".pdf") || ends_with(p, ".PDF"))) {
            set_error("the PDF's path must end in .pdf");
            return 0;
        }
        std::string base = p.substr(0, p.size() - 4);
        std::unique_ptr<tesseract::TessPDFRenderer> r(
            new tesseract::TessPDFRenderer(base.c_str(), e->datapath.c_str(), textonly != 0));
        if (!r->BeginDocument(title ? title : "") || !r->happy()) {
            set_error("could not begin the PDF at " + p + " (can the folder be written?)");
            return 0;
        }
        e->pdf = std::move(r);
        e->pdf_path = p;
        e->pdf_pages = 0;
        return 1;
    });
}

/* Adds the current picture and its text as the next page; answers the
 * page's number (1 for the first), or 0 and the reason. */
LC_API int ocx_pdf_add_page(int engine)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        if (!e->pdf) {
            set_error("no PDF begun on this engine: ocx_pdf_begin first");
            return 0;
        }
        if (!ready_for_text(e))
            return 0;
        lept_take();
        if (!e->pdf->AddImage(&e->api)) {
            std::string why = lept_take();
            set_error("could not add the page to the PDF" + (why.empty() ? "" : ": " + why));
            return 0;
        }
        e->pdf_pages++;
        return e->pdf_pages;
    });
}

/* Finishes the PDF and closes its file; answers 1, or 0 and the reason. */
LC_API int ocx_pdf_end(int engine)
{
    return guard(0, [&] {
        clear_error();
        Engine *e = need_idle(engine);
        if (!e)
            return 0;
        if (!e->pdf) {
            set_error("no PDF begun on this engine");
            return 0;
        }
        bool ok = e->pdf->EndDocument();
        e->pdf.reset();
        e->pdf_pages = 0;
        if (!ok) {
            set_error("could not finish the PDF at " + e->pdf_path);
            return 0;
        }
        return 1;
    });
}
