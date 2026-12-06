/*
 * cam_shim.cpp
 * ----------------------------------------------------------------------------
 * The C++ shim of camxt: the webcams of a computer behind a flat C ABI that
 * the xTalk Builder (LCB) foreign function interface can call. A stack lists
 * the cameras, opens one at a picture size, and reads each new frame as an
 * image's imageData.
 *
 * The camera work is openpnp-capture (src/third_party/openpnp-capture, MIT):
 * Video4Linux2 on Linux, DirectShow on Windows, AVFoundation on macOS. What
 * this file adds is the suite's conventions, and a SIMULATED CAMERA:
 *
 *   - A HANDLE is a positive int, generation-tagged, 0 = invalid: one open
 *     camera. A stale or never-opened handle is a harmless no-op: getters
 *     return 0 or empty, actions return 0.
 *   - NO SCRIPT FROM ANOTHER THREAD (suite rule 1). openpnp-capture
 *     receives frames on a thread of its own and keeps the newest one under
 *     its own lock. Nothing here is called by that thread: the stack asks
 *     for the newest frame (cmx_grab) from its own timer, and that call
 *     copies it out.
 *   - TEXT IS UTF-8. Text and pixels out are pointers to buffers this file
 *     owns (read as a Pointer by the binding, never as ZStringNative: the
 *     engine FREES a returned C string), valid until the next call on this
 *     library. One getter per statement.
 *   - NOTHING THROWS ACROSS THE BOUNDARY (suite rule 2): every exported
 *     body is inside CMX_TRY / CMX_CATCH. A refusal returns 0 (or -1 where
 *     0 is an answer) and cmx_last_error() says why.
 *   - A DEVICE and a FORMAT are numbered from 1, as a script counts.
 *
 * THE SIMULATED CAMERA. cmx_open_sim opens a camera that exists only in
 * memory, on every platform. It shows a fixed test picture (eight colour
 * bars over a grey ramp, with a block that moves four pixels a frame), or
 * whatever picture the stack feeds it (cmx_sim_feed). Its frames come from
 * a clock the stack moves (cmx_sim_advance), so a test is exact, or from
 * the real clock when it is opened "live", so a stack at a desk with no
 * camera still shows a moving picture. Every call a stack makes on it runs
 * the same argument checks and the same picture code as on a real camera.
 * It is how this library is tested on machines with no camera.
 *
 * REAL CAMERAS need CMX_HAVE_OPENPNP (set by CMakeLists.txt unless
 * CAMXT_SIMULATOR_ONLY is on): without it the list of cameras is empty and
 * the simulated camera is the whole library.
 *
 * Build: compiled into ONE shared library named "camxt" (camxt.so /
 * camxt.dll / camxt.dylib). See CMakeLists.txt.
 * ----------------------------------------------------------------------------
 */

#if defined(_WIN32)
    #define CMX_API __declspec(dllexport)
#else
    #define CMX_API __attribute__((visibility("default")))
#endif

#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

#if defined(CMX_HAVE_OPENPNP)
    #include "openpnp-capture.h"
    #if defined(_WIN32)
        #include <objbase.h>
    #endif
#endif

/* Bump when the exported ABI changes; src/camxt.lcb's checkABI() names the
 * same number and refuses a library that answers another. */
#define CMX_ABI_VERSION 1

/* The version of openpnp-capture vendored in src/third_party. */
#define CMX_OPENPNP_VERSION "0.0.30"

/* Cameras open at one time (real and simulated together). */
#define CMX_MAX_HANDLES 16

/* The largest picture, each way: 8K is 7680. */
#define CMX_MAX_SIDE 8192

/* The smallest simulated picture, each way. */
#define CMX_MIN_SIDE 2

/* The fastest simulated camera, frames a second. */
#define CMX_MAX_FPS 240

/* The most the picture handed out is shrunk by, each way. */
#define CMX_MAX_SHRINK 8

/* Pixel layouts of a frame handed out. */
#define CMX_LAYOUT_IMAGEDATA 1 /* 4 bytes a pixel: 0, red, green, blue (the engine's imageData) */
#define CMX_LAYOUT_RGB 2       /* 3 bytes a pixel: red, green, blue */
#define CMX_LAYOUT_RGBA 3      /* 4 bytes a pixel: red, green, blue, 255 */
#define CMX_LAYOUT_GREY 4      /* 1 byte a pixel: brightness */

/* Settings, by openpnp-capture's numbers (CAPPROPID_). */
#define CMX_PROP_EXPOSURE 1
#define CMX_PROP_FOCUS 2
#define CMX_PROP_ZOOM 3
#define CMX_PROP_WHITEBALANCE 4
#define CMX_PROP_GAIN 5
#define CMX_PROP_BRIGHTNESS 6
#define CMX_PROP_CONTRAST 7
#define CMX_PROP_SATURATION 8
#define CMX_PROP_GAMMA 9
#define CMX_PROP_HUE 10
#define CMX_PROP_SHARPNESS 11
#define CMX_PROP_BACKLIGHT 12 /* backlight compensation */
#define CMX_PROP_POWERLINE 13 /* mains frequency, against flicker */
#define CMX_PROP_LAST 13

/* What cmx_permission answers (the macOS privacy question; elsewhere 0). */
#define CMX_PERMISSION_GRANTED 0
#define CMX_PERMISSION_ASK 1        /* not asked yet: an open asks, and is refused until answered */
#define CMX_PERMISSION_DENIED 2
#define CMX_PERMISSION_RESTRICTED 3 /* a policy on the machine forbids it */
#define CMX_PERMISSION_NO_TEXT 4    /* the application has no NSCameraUsageDescription */

#if defined(__APPLE__) && defined(CMX_HAVE_OPENPNP)
/* src/cam_mac.mm */
extern "C" int cmx_mac_permission(void);
extern "C" void cmx_mac_request(void);
#endif

namespace {

struct Camera {
    bool used = false;
    int generation = 0;
    bool sim = false;
    bool live = false;
    int stream = -1;        /* openpnp-capture's stream */
    int device = 0;         /* real: the device it was opened from, from 1 */
    int width = 0;          /* the camera's own picture */
    int height = 0;
    int fps = 0;
    bool mirror = false;    /* left and right swapped on the way out */
    bool flip = false;      /* top and bottom swapped on the way out */
    int shrink = 1;         /* the picture handed out is 1/shrink each way */
    bool have = false;      /* a frame has been grabbed */
    long long grabbed = 0;  /* frames grabbed */
    std::vector<unsigned char> rgb; /* the frame last grabbed, as the camera gave it */
    std::vector<unsigned char> out; /* the frame as last handed out */
    /* the simulated camera */
    double clock_ms = 0.0;  /* its clock (advanced by the stack, or the real one) */
    long long produced = 0; /* frames it has made */
    bool fresh = false;     /* a frame nobody has grabbed yet */
    std::vector<unsigned char> fed; /* a picture the stack fed it, RGB; empty = the test picture */
    int brightness = 0;     /* -255 .. 255, added to every channel */
    int exposure = 100;     /* 1 .. 10000; kept, changes nothing */
    bool exposure_auto = true;
    std::chrono::steady_clock::time_point live_since;
};

Camera g_cams[CMX_MAX_HANDLES];
int g_generation = 0;
std::string g_error;
std::string g_text;
int g_bytes = 0;

/* cmx_setting_query's answer, read by cmx_setting_field. */
int g_setting[6] = {0, 0, 0, 0, 0, 0}; /* minimum, maximum, value, automatic (0, 1, -1 = no such thing), the maker's default, 1 = filled */

#if defined(CMX_HAVE_OPENPNP)
CapContext g_ctx = nullptr;
int g_log_level = 0;
#endif

void set_error(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    g_error = buf;
}

void clear_error() { g_error.clear(); }

/* A handle is slot + 1 in its low five bits and the slot's generation above
 * them: a closed camera's number never names the next camera in its slot. */
int make_handle(int slot) { return (g_cams[slot].generation << 5) | (slot + 1); }

Camera *lookup(int handle)
{
    if (handle <= 0) return nullptr;
    int slot = (handle & 31) - 1;
    if (slot < 0 || slot >= CMX_MAX_HANDLES) return nullptr;
    Camera *c = &g_cams[slot];
    if (!c->used || c->generation != (handle >> 5)) return nullptr;
    return c;
}

Camera *need(int handle)
{
    Camera *c = lookup(handle);
    if (!c) set_error("camxt: %d is not an open camera", handle);
    return c;
}

int free_slot()
{
    for (int i = 0; i < CMX_MAX_HANDLES; i++)
        if (!g_cams[i].used) return i;
    set_error("camxt: %d cameras are open already; close one first", CMX_MAX_HANDLES);
    return -1;
}

int claim(int slot)
{
    Camera fresh;
    g_cams[slot] = fresh;
    g_generation = (g_generation % 1000000) + 1;
    g_cams[slot].used = true;
    g_cams[slot].generation = g_generation;
    return make_handle(slot);
}

#if defined(CMX_HAVE_OPENPNP)
int real_open_count()
{
    int n = 0;
    for (int i = 0; i < CMX_MAX_HANDLES; i++)
        if (g_cams[i].used && !g_cams[i].sim) n++;
    return n;
}

#if defined(_WIN32)
/* openpnp-capture's context enters COM (apartment-threaded) when it is made
 * and leaves it when it is destroyed, whether or not its entry succeeded.
 * On a thread the application already put into the OTHER COM model its
 * entry fails and its leaving would then take away one of the
 * application's own. So this file holds an entry of its own in whichever
 * model the thread has: taken first, it makes the context's entry succeed
 * where it can, and where it cannot, it is the one the context's
 * destructor gives back (and we then give back none). */
bool g_com_ours = false;

void com_enter()
{
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (hr == S_OK || hr == S_FALSE) {
        g_com_ours = true; /* same model: the context's entry will count too */
    } else {
        /* the other model: take one there for the context's destructor to give back */
        (void)CoInitializeEx(NULL, COINIT_MULTITHREADED);
        g_com_ours = false;
    }
}

void com_leave()
{
    if (g_com_ours) CoUninitialize();
    g_com_ours = false;
}
#endif

/* May the cameras be asked about at all? Only macOS has a say: making
 * openpnp-capture's context there asks the person for the camera, which
 * CLOSES an application that has no NSCameraUsageDescription, and waits
 * (holding the whole application) until the question is answered. So the
 * context is made only once the answer is yes. Until then the first call
 * puts the question up and every call is refused with the reason. */
bool may_look()
{
#if defined(__APPLE__)
    switch (cmx_mac_permission()) {
    case CMX_PERMISSION_GRANTED:
        return true;
    case CMX_PERMISSION_ASK:
        cmx_mac_request();
        set_error("camxt: macOS is asking whether this application may use the camera; try again once that is answered");
        return false;
    case CMX_PERMISSION_DENIED:
        set_error("camxt: this application is not allowed to use the camera (System Settings, Privacy & Security, Camera)");
        return false;
    case CMX_PERMISSION_RESTRICTED:
        set_error("camxt: a policy on this Mac forbids the camera");
        return false;
    default:
        set_error("camxt: this application says nothing about why it wants the camera (its Info.plist has no NSCameraUsageDescription), and macOS closes an application that asks for one without it");
        return false;
    }
#else
    return true;
#endif
}

/* The one openpnp-capture context, made when a camera is first asked
 * about: making it lists the machine's cameras. Null (with the error set)
 * while macOS has not said yes. */
CapContext context()
{
    if (!g_ctx) {
        if (!may_look()) return nullptr;
        Cap_setLogLevel((uint32_t)g_log_level);
#if defined(_WIN32)
        com_enter();
#endif
        g_ctx = Cap_createContext();
    }
    return g_ctx;
}

void drop_context()
{
    if (g_ctx) {
        Cap_releaseContext(g_ctx);
        g_ctx = nullptr;
#if defined(_WIN32)
        com_leave();
#endif
    }
}

int real_device_count()
{
    CapContext ctx = context();
    return ctx ? (int)Cap_getDeviceCount(ctx) : 0;
}

/* The refusal for a camera number that is none. Where the list could not
 * be made at all (macOS has not said yes) the reason already set stands. */
void no_such_camera(int device, int n)
{
    if (!g_ctx) return;
    set_error("camxt: there is no camera %d (this computer has %d)", device, n);
}

/* The format (from 1) of a device (from 1), or false with the error set. */
bool format_of(int device, int format, CapFormatInfo *info)
{
    int n = real_device_count();
    if (device < 1 || device > n) {
        no_such_camera(device, n);
        return false;
    }
    int formats = Cap_getNumFormats(context(), (CapDeviceID)(device - 1));
    if (formats < 0) formats = 0;
    if (format < 1 || format > formats) {
        set_error("camxt: camera %d has no format %d (it has %d)", device, format, formats);
        return false;
    }
    if (Cap_getFormatInfo(context(), (CapDeviceID)(device - 1), (CapFormatID)(format - 1), info) != CAPRESULT_OK) {
        set_error("camxt: camera %d would not describe its format %d", device, format);
        return false;
    }
    return true;
}

/* Can frames of this format be turned into pixels? On Windows and macOS
 * the system converts whatever the camera sends. On Linux openpnp-capture
 * converts four packings itself (YUYV, NV12, Motion-JPEG and plain RGB) and
 * silently drops frames of any other, so a format of another packing would
 * open and never show a picture: it is listed, marked, never chosen by
 * cmx_format_find and refused by cmx_open. */
bool format_usable(const CapFormatInfo &info)
{
#if defined(__linux__)
    const uint32_t yuyv = 0x56595559u, mjpg = 0x47504A4Du, rgb3 = 0x33424752u, nv12 = 0x3231564Eu;
    return info.fourcc == yuyv || info.fourcc == mjpg || info.fourcc == rgb3 || info.fourcc == nv12;
#else
    (void)info;
    return true;
#endif
}
#endif

int clamp255(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

/* The test picture: eight colour bars over the top three quarters, a grey
 * ramp from black to white under them, and an orange block one eighth of
 * the height (2 at least) that sits across the middle line and starts
 * four pixels further right each frame, wrapping. Frame 1 has the block's
 * left edge at 4. tests/smoke_test.c and the engine self-test compute the
 * same picture; change one and change them all. */
void sim_pixel(const Camera *c, long long frame, int x, int y, unsigned char *p)
{
    static const unsigned char bars[8][3] = {
        {255, 255, 255}, {255, 255, 0}, {0, 255, 255}, {0, 255, 0},
        {255, 0, 255}, {255, 0, 0}, {0, 0, 255}, {0, 0, 0}};
    int w = c->width, h = c->height;
    int side = h / 8;
    if (side < 2) side = 2;
    int top = h / 2 - side / 2;
    int left = (int)((frame * 4) % w);
    int dx = x - left;
    if (dx < 0) dx += w;
    if (y >= top && y < top + side && dx < side) {
        p[0] = 255; p[1] = 128; p[2] = 0;
    } else if (y < (h * 3) / 4) {
        const unsigned char *b = bars[(x * 8) / w];
        p[0] = b[0]; p[1] = b[1]; p[2] = b[2];
    } else {
        unsigned char g = (unsigned char)((x * 255) / (w - 1));
        p[0] = g; p[1] = g; p[2] = g;
    }
}

void sim_render(Camera *c)
{
    size_t need_bytes = (size_t)c->width * (size_t)c->height * 3;
    c->rgb.resize(need_bytes);
    if (c->fed.size() == need_bytes) {
        memcpy(c->rgb.data(), c->fed.data(), need_bytes);
    } else {
        unsigned char *p = c->rgb.data();
        for (int y = 0; y < c->height; y++)
            for (int x = 0; x < c->width; x++, p += 3)
                sim_pixel(c, c->produced, x, y, p);
    }
    if (c->brightness != 0) {
        unsigned char *p = c->rgb.data();
        for (size_t i = 0; i < need_bytes; i++) p[i] = (unsigned char)clamp255((int)p[i] + c->brightness);
    }
}

/* Frames the simulated camera owes for its clock. */
void sim_tick(Camera *c)
{
    if (c->live) {
        auto now = std::chrono::steady_clock::now();
        c->clock_ms = std::chrono::duration<double, std::milli>(now - c->live_since).count();
    }
    long long due = (long long)((c->clock_ms * (double)c->fps) / 1000.0 + 1e-9);
    if (due > c->produced) {
        c->produced = due;
        c->fresh = true;
    }
}

int out_width(const Camera *c) { return c->width / c->shrink; }
int out_height(const Camera *c) { return c->height / c->shrink; }

int layout_bytes(int layout)
{
    switch (layout) {
    case CMX_LAYOUT_IMAGEDATA: return 4;
    case CMX_LAYOUT_RGB: return 3;
    case CMX_LAYOUT_RGBA: return 4;
    case CMX_LAYOUT_GREY: return 1;
    }
    return 0;
}

/* The grabbed frame, shrunk (each pixel the mean of a shrink x shrink
 * block), mirrored and flipped as asked, in the layout asked for. */
void convert(Camera *c, int layout)
{
    int ow = out_width(c), oh = out_height(c), s = c->shrink, per = layout_bytes(layout);
    c->out.resize((size_t)ow * (size_t)oh * (size_t)per);
    unsigned char *o = c->out.data();
    const unsigned char *src = c->rgb.data();
    for (int y = 0; y < oh; y++) {
        int sy = c->flip ? (oh - 1 - y) : y;
        for (int x = 0; x < ow; x++) {
            int sx = c->mirror ? (ow - 1 - x) : x;
            int r, g, b;
            if (s == 1) {
                const unsigned char *p = src + ((size_t)sy * (size_t)c->width + (size_t)sx) * 3;
                r = p[0]; g = p[1]; b = p[2];
            } else {
                int tr = 0, tg = 0, tb = 0;
                for (int by = 0; by < s; by++) {
                    const unsigned char *p = src + ((size_t)(sy * s + by) * (size_t)c->width + (size_t)(sx * s)) * 3;
                    for (int bx = 0; bx < s; bx++, p += 3) {
                        tr += p[0]; tg += p[1]; tb += p[2];
                    }
                }
                int n = s * s;
                r = (tr + n / 2) / n; g = (tg + n / 2) / n; b = (tb + n / 2) / n;
            }
            switch (layout) {
            case CMX_LAYOUT_IMAGEDATA:
                o[0] = 0; o[1] = (unsigned char)r; o[2] = (unsigned char)g; o[3] = (unsigned char)b;
                break;
            case CMX_LAYOUT_RGB:
                o[0] = (unsigned char)r; o[1] = (unsigned char)g; o[2] = (unsigned char)b;
                break;
            case CMX_LAYOUT_RGBA:
                o[0] = (unsigned char)r; o[1] = (unsigned char)g; o[2] = (unsigned char)b; o[3] = 255;
                break;
            default: /* grey: the usual weights, in whole numbers */
                o[0] = (unsigned char)((r * 299 + g * 587 + b * 114 + 500) / 1000);
                break;
            }
            o += per;
        }
    }
}

void close_camera(Camera *c)
{
#if defined(CMX_HAVE_OPENPNP)
    if (!c->sim && g_ctx && c->stream >= 0) Cap_closeStream(g_ctx, c->stream);
#endif
    int generation = c->generation;
    Camera fresh;
    *c = fresh;
    c->generation = generation; /* kept: the closed handle stays stale */
}

bool setting_known(int setting)
{
    if (setting < 1 || setting > CMX_PROP_LAST) {
        set_error("camxt: %d is not a setting (1 to %d)", setting, CMX_PROP_LAST);
        return false;
    }
    return true;
}

const char *setting_name(int setting)
{
    static const char *names[] = {"", "exposure", "focus", "zoom", "whitebalance", "gain",
                                  "brightness", "contrast", "saturation", "gamma", "hue",
                                  "sharpness", "backlight", "powerline"};
    return names[setting];
}

bool sim_has(int setting) { return setting == CMX_PROP_BRIGHTNESS || setting == CMX_PROP_EXPOSURE; }

const char *text_out(const std::string &s)
{
    g_text = s;
    g_bytes = (int)g_text.size();
    return g_text.c_str();
}

} /* namespace */

#define CMX_TRY try {
#define CMX_CATCH(answer) \
    } catch (const std::exception &e) { set_error("camxt: %s", e.what()); return answer; } \
    catch (...) { set_error("camxt: something went wrong inside the library"); return answer; }

extern "C" {

/* ---- the library ---------------------------------------------------------- */

CMX_API int cmx_abi_version(void)
{
    return CMX_ABI_VERSION;
}

CMX_API const char *cmx_version(void)
{
    CMX_TRY
#if defined(CMX_HAVE_OPENPNP)
    return text_out("camxt ABI " + std::to_string(CMX_ABI_VERSION) + "; openpnp-capture " CMX_OPENPNP_VERSION);
#else
    return text_out("camxt ABI " + std::to_string(CMX_ABI_VERSION) + "; simulated camera only");
#endif
    CMX_CATCH("")
}

CMX_API const char *cmx_last_error(void)
{
    return g_error.c_str();
}

/* The length in bytes of a text this library handed out (the binding
 * copies it by pointer and length). */
CMX_API int cmx_text_length(const char *text)
{
    return text ? (int)strlen(text) : 0;
}

/* The length of the text or the pixels the last getter handed out. */
CMX_API int cmx_bytes(void)
{
    return g_bytes;
}

/* 1 when this library can reach real cameras, 0 when it is the simulated
 * camera alone. */
CMX_API int cmx_has_cameras(void)
{
#if defined(CMX_HAVE_OPENPNP)
    return 1;
#else
    return 0;
#endif
}

/* How much openpnp-capture writes to the standard error stream: 0 nothing
 * but an emergency (the start), 3 errors, 6 its account of each step, 8
 * everything. It takes effect at once. */
CMX_API int cmx_set_log_level(int level)
{
    CMX_TRY
    clear_error();
    if (level < 0 || level > 8) {
        set_error("camxt: a log level is 0 to 8, not %d", level);
        return 0;
    }
#if defined(CMX_HAVE_OPENPNP)
    g_log_level = level;
    Cap_setLogLevel((uint32_t)level);
#endif
    return 1;
    CMX_CATCH(0)
}

/* The privacy question (CMX_PERMISSION_). Only macOS has one this library
 * can ask about; elsewhere the answer is "granted" and an open that the
 * system forbids simply fails. */
CMX_API int cmx_permission(void)
{
    CMX_TRY
#if defined(__APPLE__) && defined(CMX_HAVE_OPENPNP)
    return cmx_mac_permission();
#else
    return CMX_PERMISSION_GRANTED;
#endif
    CMX_CATCH(CMX_PERMISSION_GRANTED)
}

/* ---- the cameras of this computer ------------------------------------------ */

/* Looks again for cameras (one plugged in since the library first looked is
 * not seen until this). Refused while a real camera is open: looking again
 * would close it. Answers the number of cameras, -1 refused. */
CMX_API int cmx_refresh(void)
{
    CMX_TRY
    clear_error();
#if defined(CMX_HAVE_OPENPNP)
    if (real_open_count() > 0) {
        set_error("camxt: close the open cameras before looking for cameras again");
        return -1;
    }
    drop_context();
    return real_device_count();
#else
    return 0;
#endif
    CMX_CATCH(-1)
}

CMX_API int cmx_device_count(void)
{
    CMX_TRY
    clear_error();
#if defined(CMX_HAVE_OPENPNP)
    return real_device_count();
#else
    return 0;
#endif
    CMX_CATCH(0)
}

/* The name of a camera for a person to read, UTF-8. */
CMX_API const char *cmx_device_name(int device)
{
    CMX_TRY
    clear_error();
#if defined(CMX_HAVE_OPENPNP)
    int n = real_device_count();
    if (device >= 1 && device <= n) {
        const char *name = Cap_getDeviceName(context(), (CapDeviceID)(device - 1));
        return text_out(name ? name : "");
    }
    no_such_camera(device, n);
#else
    set_error("camxt: there is no camera %d (this library is the simulated camera only)", device);
#endif
    return text_out("");
    CMX_CATCH("")
}

/* A text that tells this camera from another of the same model, as far as
 * the system can: to find the same camera again on the next run. */
CMX_API const char *cmx_device_id(int device)
{
    CMX_TRY
    clear_error();
#if defined(CMX_HAVE_OPENPNP)
    int n = real_device_count();
    if (device >= 1 && device <= n) {
        const char *id = Cap_getDeviceUniqueID(context(), (CapDeviceID)(device - 1));
        return text_out(id ? id : "");
    }
    no_such_camera(device, n);
#else
    set_error("camxt: there is no camera %d (this library is the simulated camera only)", device);
#endif
    return text_out("");
    CMX_CATCH("")
}

/* How many formats (a picture size at a frame rate) a camera offers. */
CMX_API int cmx_format_count(int device)
{
    CMX_TRY
    clear_error();
#if defined(CMX_HAVE_OPENPNP)
    int n = real_device_count();
    if (device >= 1 && device <= n) {
        int formats = Cap_getNumFormats(context(), (CapDeviceID)(device - 1));
        return formats < 0 ? 0 : formats;
    }
    no_such_camera(device, n);
#else
    set_error("camxt: there is no camera %d (this library is the simulated camera only)", device);
#endif
    return 0;
    CMX_CATCH(0)
}

/* One number of a format: what 1 width, 2 height, 3 frames a second, 4
 * whether this library can show it (1 or 0; see format_usable). */
CMX_API int cmx_format_number(int device, int format, int what)
{
    CMX_TRY
    clear_error();
    if (what < 1 || what > 4) {
        set_error("camxt: a format has a width (1), a height (2), a frame rate (3) and whether it can be shown (4), not %d", what);
        return 0;
    }
#if defined(CMX_HAVE_OPENPNP)
    CapFormatInfo info;
    if (!format_of(device, format, &info)) return 0;
    switch (what) {
    case 1: return (int)info.width;
    case 2: return (int)info.height;
    case 3: return (int)info.fps;
    }
    return format_usable(info) ? 1 : 0;
#else
    (void)format;
    set_error("camxt: there is no camera %d (this library is the simulated camera only)", device);
    return 0;
#endif
    CMX_CATCH(0)
}

/* How the camera itself packs that format, as its four-letter code (YUYV,
 * MJPG, ...). The frames handed out are plain pixels whatever it says. */
CMX_API const char *cmx_format_code(int device, int format)
{
    CMX_TRY
    clear_error();
#if defined(CMX_HAVE_OPENPNP)
    CapFormatInfo info;
    if (!format_of(device, format, &info)) return text_out("");
    std::string code;
    for (int i = 0; i < 4; i++) {
        unsigned char ch = (unsigned char)((info.fourcc >> (8 * i)) & 0xFF);
        code += (ch >= 32 && ch < 127) ? (char)ch : '?';
    }
    return text_out(code);
#else
    (void)format;
    set_error("camxt: there is no camera %d (this library is the simulated camera only)", device);
    return text_out("");
#endif
    CMX_CATCH("")
}

/* The format of a camera nearest a wanted picture, among those this
 * library can show: the one whose width and
 * height are closest (the two differences added), then the one whose frame
 * rate is closest to fps, or the fastest when fps is 0. 0 = no such camera
 * or it offers nothing. */
CMX_API int cmx_format_find(int device, int width, int height, int fps)
{
    CMX_TRY
    clear_error();
    if (width < 1 || height < 1 || fps < 0) {
        set_error("camxt: a wanted picture needs a width and a height above 0 and a frame rate of 0 or more");
        return 0;
    }
#if defined(CMX_HAVE_OPENPNP)
    int n = real_device_count();
    if (device < 1 || device > n) {
        no_such_camera(device, n);
        return 0;
    }
    int formats = Cap_getNumFormats(context(), (CapDeviceID)(device - 1));
    int best = 0;
    long long best_size = 0, best_rate = 0;
    for (int f = 1; f <= formats; f++) {
        CapFormatInfo info;
        if (Cap_getFormatInfo(context(), (CapDeviceID)(device - 1), (CapFormatID)(f - 1), &info) != CAPRESULT_OK) continue;
        if (!format_usable(info)) continue;
        long long size = llabs((long long)info.width - width) + llabs((long long)info.height - height);
        long long rate = fps == 0 ? -(long long)info.fps : llabs((long long)info.fps - fps);
        if (best == 0 || size < best_size || (size == best_size && rate < best_rate)) {
            best = f; best_size = size; best_rate = rate;
        }
    }
    if (best == 0) set_error("camxt: camera %d offers no format this library can show", device);
    return best;
#else
    set_error("camxt: there is no camera %d (this library is the simulated camera only)", device);
    return 0;
#endif
    CMX_CATCH(0)
}

/* ---- opening and closing --------------------------------------------------- */

/* Opens a camera at one of its formats. Its frames start arriving a moment
 * later: cmx_grab answers 0 until the first is there. */
CMX_API int cmx_open(int device, int format)
{
    CMX_TRY
    clear_error();
#if defined(CMX_HAVE_OPENPNP)
    CapFormatInfo info;
    if (!format_of(device, format, &info)) return 0;
    if (info.width < 1 || info.height < 1 || info.width > CMX_MAX_SIDE || info.height > CMX_MAX_SIDE) {
        set_error("camxt: camera %d's format %d is %u by %u, which is not a picture this library takes",
                  device, format, (unsigned)info.width, (unsigned)info.height);
        return 0;
    }
    if (!format_usable(info)) {
        set_error("camxt: camera %d packs its format %d in a way this library cannot show; choose another (camFindFormat never picks such a one)", device, format);
        return 0;
    }
    int slot = free_slot();
    if (slot < 0) return 0;
    CapStream stream = Cap_openStream(context(), (CapDeviceID)(device - 1), (CapFormatID)(format - 1));
    if (stream < 0) {
        set_error("camxt: camera %d would not open at its format %d (another program may be using it, or the system may forbid it)", device, format);
        return 0;
    }
    int handle = claim(slot);
    Camera *c = &g_cams[slot];
    c->stream = stream;
    c->device = device;
    c->width = (int)info.width;
    c->height = (int)info.height;
    c->fps = (int)info.fps;
    return handle;
#else
    (void)format;
    set_error("camxt: there is no camera %d (this library is the simulated camera only)", device);
    return 0;
#endif
    CMX_CATCH(0)
}

/* Opens a simulated camera. live 0: its frames come when the stack moves
 * its clock (cmx_sim_advance). live 1: they come with the real clock. */
CMX_API int cmx_open_sim(int width, int height, int fps, int live)
{
    CMX_TRY
    clear_error();
    if (width < CMX_MIN_SIDE || width > CMX_MAX_SIDE || height < CMX_MIN_SIDE || height > CMX_MAX_SIDE) {
        set_error("camxt: a simulated picture is %d to %d each way, not %d by %d", CMX_MIN_SIDE, CMX_MAX_SIDE, width, height);
        return 0;
    }
    if (fps < 1 || fps > CMX_MAX_FPS) {
        set_error("camxt: a simulated camera makes 1 to %d frames a second, not %d", CMX_MAX_FPS, fps);
        return 0;
    }
    int slot = free_slot();
    if (slot < 0) return 0;
    int handle = claim(slot);
    Camera *c = &g_cams[slot];
    c->sim = true;
    c->live = live != 0;
    c->width = width;
    c->height = height;
    c->fps = fps;
    c->live_since = std::chrono::steady_clock::now();
    return handle;
    CMX_CATCH(0)
}

CMX_API int cmx_close(int handle)
{
    CMX_TRY
    clear_error();
    Camera *c = lookup(handle);
    if (!c) return 0;
    close_camera(c);
    return 1;
    CMX_CATCH(0)
}

/* Closes every camera and lets the system's camera interface go. Answers
 * how many were open. */
CMX_API int cmx_close_all(void)
{
    CMX_TRY
    clear_error();
    int n = 0;
    for (int i = 0; i < CMX_MAX_HANDLES; i++)
        if (g_cams[i].used) {
            close_camera(&g_cams[i]);
            n++;
        }
#if defined(CMX_HAVE_OPENPNP)
    drop_context();
#endif
    return n;
    CMX_CATCH(0)
}

CMX_API int cmx_open_count(void)
{
    int n = 0;
    for (int i = 0; i < CMX_MAX_HANDLES; i++)
        if (g_cams[i].used) n++;
    return n;
}

CMX_API int cmx_is_valid(int handle)
{
    return lookup(handle) ? 1 : 0;
}

CMX_API int cmx_is_sim(int handle)
{
    Camera *c = lookup(handle);
    return (c && c->sim) ? 1 : 0;
}

/* One number of an open camera: what 1 the width of the picture handed
 * out, 2 its height, 3 the camera's frames a second, 4 the camera's own
 * width, 5 its own height, 6 the device it was opened from (0 simulated),
 * 7 how much the picture is shrunk. */
CMX_API int cmx_number(int handle, int what)
{
    CMX_TRY
    clear_error();
    Camera *c = need(handle);
    if (!c) return 0;
    switch (what) {
    case 1: return out_width(c);
    case 2: return out_height(c);
    case 3: return c->fps;
    case 4: return c->width;
    case 5: return c->height;
    case 6: return c->device;
    case 7: return c->shrink;
    }
    set_error("camxt: an open camera has numbers 1 to 7, not %d", what);
    return 0;
    CMX_CATCH(0)
}

/* ---- frames ------------------------------------------------------------------ */

/* 1 when the camera has a frame that has not been grabbed. */
CMX_API int cmx_has_frame(int handle)
{
    CMX_TRY
    clear_error();
    Camera *c = need(handle);
    if (!c) return 0;
    if (c->sim) {
        sim_tick(c);
        return c->fresh ? 1 : 0;
    }
#if defined(CMX_HAVE_OPENPNP)
    return Cap_hasNewFrame(context(), c->stream) ? 1 : 0;
#else
    return 0;
#endif
    CMX_CATCH(0)
}

/* Takes the camera's newest frame, if it has one that was not taken
 * before. 1 = a new frame is held (cmx_frame hands it out), 0 = nothing
 * new (the frame held before, if any, stays). */
CMX_API int cmx_grab(int handle)
{
    CMX_TRY
    clear_error();
    Camera *c = need(handle);
    if (!c) return 0;
    if (c->sim) {
        sim_tick(c);
        if (!c->fresh) return 0;
        sim_render(c);
        c->fresh = false;
    } else {
#if defined(CMX_HAVE_OPENPNP)
        if (!Cap_hasNewFrame(context(), c->stream)) return 0;
        size_t need_bytes = (size_t)c->width * (size_t)c->height * 3;
        c->rgb.resize(need_bytes);
        if (Cap_captureFrame(context(), c->stream, c->rgb.data(), (uint32_t)need_bytes) != CAPRESULT_OK) {
            set_error("camxt: the camera would not hand over its frame (was it unplugged?)");
            return 0;
        }
#else
        return 0;
#endif
    }
    c->have = true;
    c->grabbed++;
    return 1;
    CMX_CATCH(0)
}

/* Frames: what 1 grabbed through this handle, 2 delivered by the camera
 * since it opened (most are never grabbed by a stack that polls slower
 * than the camera runs). */
CMX_API double cmx_frame_count(int handle, int what)
{
    CMX_TRY
    clear_error();
    Camera *c = need(handle);
    if (!c) return 0;
    if (what == 1) return (double)c->grabbed;
    if (what != 2) {
        set_error("camxt: frames are counted as grabbed (1) or delivered (2), not %d", what);
        return 0;
    }
    if (c->sim) {
        sim_tick(c);
        return (double)c->produced;
    }
#if defined(CMX_HAVE_OPENPNP)
    return (double)Cap_getStreamFrameCount(context(), c->stream);
#else
    return 0;
#endif
    CMX_CATCH(0)
}

/* The frame last grabbed, in a layout (CMX_LAYOUT_), shrunk, mirrored and
 * flipped as set; cmx_bytes says how long it is. Empty (and 0 bytes)
 * before the first grab. */
CMX_API const unsigned char *cmx_frame(int handle, int layout)
{
    CMX_TRY
    clear_error();
    g_bytes = 0;
    Camera *c = need(handle);
    if (!c) return (const unsigned char *)"";
    if (layout_bytes(layout) == 0) {
        set_error("camxt: a frame comes as imageData (1), RGB (2), RGBA (3) or grey (4), not %d", layout);
        return (const unsigned char *)"";
    }
    if (!c->have) {
        set_error("camxt: no frame has been grabbed from this camera yet");
        return (const unsigned char *)"";
    }
    convert(c, layout);
    g_bytes = (int)c->out.size();
    return c->out.empty() ? (const unsigned char *)"" : c->out.data();
    CMX_CATCH((const unsigned char *)"")
}

/* How the picture is handed out: what 1 mirror (left and right swapped, as
 * a mirror shows a face), 2 flip (top and bottom swapped), each 0 or 1;
 * 3 shrink (1 to 8: the picture is that many times smaller each way, each
 * pixel the mean of a block). */
CMX_API int cmx_set_view(int handle, int what, int value)
{
    CMX_TRY
    clear_error();
    Camera *c = need(handle);
    if (!c) return 0;
    switch (what) {
    case 1: c->mirror = value != 0; return 1;
    case 2: c->flip = value != 0; return 1;
    case 3:
        if (value < 1 || value > CMX_MAX_SHRINK) {
            set_error("camxt: a picture is shrunk 1 to %d times, not %d", CMX_MAX_SHRINK, value);
            return 0;
        }
        if (c->width / value < 1 || c->height / value < 1) {
            set_error("camxt: a %d by %d picture cannot be shrunk %d times", c->width, c->height, value);
            return 0;
        }
        c->shrink = value;
        return 1;
    }
    set_error("camxt: a view is mirror (1), flip (2) or shrink (3), not %d", what);
    return 0;
    CMX_CATCH(0)
}

CMX_API int cmx_view(int handle, int what)
{
    CMX_TRY
    clear_error();
    Camera *c = need(handle);
    if (!c) return 0;
    switch (what) {
    case 1: return c->mirror ? 1 : 0;
    case 2: return c->flip ? 1 : 0;
    case 3: return c->shrink;
    }
    set_error("camxt: a view is mirror (1), flip (2) or shrink (3), not %d", what);
    return 0;
    CMX_CATCH(0)
}

/* ---- settings (exposure, focus, brightness, ...) ------------------------------ */

/* Asks a camera about one setting (CMX_PROP_). 1 = it has it, and
 * cmx_setting_field then answers; 0 = it does not (or the handle is not a
 * camera). */
CMX_API int cmx_setting_query(int handle, int setting)
{
    CMX_TRY
    clear_error();
    g_setting[5] = 0;
    Camera *c = need(handle);
    if (!c) return 0;
    if (!setting_known(setting)) return 0;
    if (c->sim) {
        if (!sim_has(setting)) {
            set_error("camxt: the simulated camera has no %s setting", setting_name(setting));
            return 0;
        }
        if (setting == CMX_PROP_BRIGHTNESS) {
            g_setting[0] = -255; g_setting[1] = 255; g_setting[2] = c->brightness; g_setting[3] = -1; g_setting[4] = 0;
        } else {
            g_setting[0] = 1; g_setting[1] = 10000; g_setting[2] = c->exposure; g_setting[3] = c->exposure_auto ? 1 : 0; g_setting[4] = 100;
        }
        g_setting[5] = 1;
        return 1;
    }
#if defined(CMX_HAVE_OPENPNP)
    int32_t lo = 0, hi = 0, value = 0;
    int normal = 0;
    uint32_t automatic = 0;
    if (Cap_getPropertyLimits(context(), c->stream, (CapPropertyID)setting, &lo, &hi, &normal) != CAPRESULT_OK) {
        set_error("camxt: this camera has no %s setting", setting_name(setting));
        return 0;
    }
    if (Cap_getProperty(context(), c->stream, (CapPropertyID)setting, &value) != CAPRESULT_OK) value = lo;
    g_setting[0] = (int)lo; g_setting[1] = (int)hi; g_setting[2] = (int)value;
    g_setting[3] = Cap_getAutoProperty(context(), c->stream, (CapPropertyID)setting, &automatic) == CAPRESULT_OK
                       ? (automatic ? 1 : 0) : -1;
    g_setting[4] = normal;
    g_setting[5] = 1;
    return 1;
#else
    return 0;
#endif
    CMX_CATCH(0)
}

/* One answer of the last cmx_setting_query that answered 1: what 1 the
 * least value, 2 the most, 3 the value now, 4 automatic (1 on, 0 off, -1
 * the setting has no automatic), 5 the value the camera's maker set. */
CMX_API int cmx_setting_field(int what)
{
    if (!g_setting[5] || what < 1 || what > 5) return 0;
    return g_setting[what - 1];
}

CMX_API int cmx_setting_set(int handle, int setting, int value)
{
    CMX_TRY
    clear_error();
    Camera *c = need(handle);
    if (!c) return 0;
    if (!setting_known(setting)) return 0;
    if (c->sim) {
        if (!sim_has(setting)) {
            set_error("camxt: the simulated camera has no %s setting", setting_name(setting));
            return 0;
        }
        int lo = setting == CMX_PROP_BRIGHTNESS ? -255 : 1;
        int hi = setting == CMX_PROP_BRIGHTNESS ? 255 : 10000;
        if (value < lo || value > hi) {
            set_error("camxt: %s goes from %d to %d here, not %d", setting_name(setting), lo, hi, value);
            return 0;
        }
        if (setting == CMX_PROP_BRIGHTNESS) {
            c->brightness = value;
        } else {
            c->exposure = value;
            c->exposure_auto = false; /* as a real camera: a value set by hand ends automatic */
        }
        return 1;
    }
#if defined(CMX_HAVE_OPENPNP)
    int32_t lo = 0, hi = 0;
    int normal = 0;
    if (Cap_getPropertyLimits(context(), c->stream, (CapPropertyID)setting, &lo, &hi, &normal) != CAPRESULT_OK) {
        set_error("camxt: this camera has no %s setting", setting_name(setting));
        return 0;
    }
    if (value < lo || value > hi) {
        set_error("camxt: %s goes from %d to %d on this camera, not %d", setting_name(setting), (int)lo, (int)hi, value);
        return 0;
    }
    if (Cap_setProperty(context(), c->stream, (CapPropertyID)setting, (int32_t)value) != CAPRESULT_OK) {
        set_error("camxt: the camera would not take %s %d (is it on automatic?)", setting_name(setting), value);
        return 0;
    }
    return 1;
#else
    (void)value;
    return 0;
#endif
    CMX_CATCH(0)
}

/* Turns a setting's automatic on or off (auto exposure, autofocus, auto
 * white balance), where the camera has one. */
CMX_API int cmx_setting_set_auto(int handle, int setting, int on)
{
    CMX_TRY
    clear_error();
    Camera *c = need(handle);
    if (!c) return 0;
    if (!setting_known(setting)) return 0;
    if (c->sim) {
        if (setting != CMX_PROP_EXPOSURE) {
            set_error("camxt: the simulated camera has no automatic %s", setting_name(setting));
            return 0;
        }
        c->exposure_auto = on != 0;
        return 1;
    }
#if defined(CMX_HAVE_OPENPNP)
    if (Cap_setAutoProperty(context(), c->stream, (CapPropertyID)setting, on ? 1u : 0u) != CAPRESULT_OK) {
        set_error("camxt: this camera has no automatic %s", setting_name(setting));
        return 0;
    }
    return 1;
#else
    (void)on;
    return 0;
#endif
    CMX_CATCH(0)
}

/* ---- the simulated camera's other side -------------------------------------- */

/* Moves a simulated camera's clock on by milliseconds; answers how many
 * frames that made (only the newest can be grabbed, as with a real
 * camera), -1 refused. Refused for a live one: the real clock moves it. */
CMX_API int cmx_sim_advance(int handle, double milliseconds)
{
    CMX_TRY
    clear_error();
    Camera *c = need(handle);
    if (!c) return -1;
    if (!c->sim) {
        set_error("camxt: only a simulated camera has a clock to move");
        return -1;
    }
    if (c->live) {
        set_error("camxt: a live simulated camera follows the real clock");
        return -1;
    }
    if (!(milliseconds >= 0.0) || milliseconds > 86400000.0) {
        set_error("camxt: the clock moves on by 0 to 86400000 milliseconds (a day) at a time");
        return -1;
    }
    long long before = c->produced;
    c->clock_ms += milliseconds;
    sim_tick(c);
    return (int)(c->produced - before);
    CMX_CATCH(-1)
}

/* Gives a simulated camera a picture to show in place of the test picture:
 * pixels in a layout (imageData, RGB or RGBA), exactly its own width by
 * height. length 0 goes back to the test picture. Its next frame shows
 * it. */
CMX_API int cmx_sim_feed(int handle, const unsigned char *pixels, int length, int layout)
{
    CMX_TRY
    clear_error();
    Camera *c = need(handle);
    if (!c) return 0;
    if (!c->sim) {
        set_error("camxt: only a simulated camera can be fed a picture");
        return 0;
    }
    if (length == 0) {
        c->fed.clear();
        return 1;
    }
    if (layout != CMX_LAYOUT_IMAGEDATA && layout != CMX_LAYOUT_RGB && layout != CMX_LAYOUT_RGBA) {
        set_error("camxt: a fed picture is imageData (1), RGB (2) or RGBA (3), not %d", layout);
        return 0;
    }
    size_t per = (size_t)layout_bytes(layout);
    size_t pixels_wanted = (size_t)c->width * (size_t)c->height;
    if (!pixels || length < 0 || (size_t)length != pixels_wanted * per) {
        set_error("camxt: a fed picture for this camera is %d by %d, %llu bytes in that layout, not %d",
                  c->width, c->height, (unsigned long long)(pixels_wanted * per), length);
        return 0;
    }
    c->fed.resize(pixels_wanted * 3);
    unsigned char *o = c->fed.data();
    const unsigned char *p = pixels;
    int skip = layout == CMX_LAYOUT_IMAGEDATA ? 1 : 0;
    for (size_t i = 0; i < pixels_wanted; i++, p += per, o += 3) {
        o[0] = p[skip]; o[1] = p[skip + 1]; o[2] = p[skip + 2];
    }
    return 1;
    CMX_CATCH(0)
}

} /* extern "C" */
