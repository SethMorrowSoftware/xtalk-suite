/*
 * render3d_gpu.c
 * ----------------------------------------------------------------------------
 * render3dxt's GPU renderer. This file is #included by render3d_shim.c, just
 * above render_scene(), and is never compiled on its own: it reads the
 * shim's scenes, nodes, meshes, materials, textures and lights directly, as
 * the processor renderer does, and every export stays in the shim.
 *
 * WHAT IT IS. The same scene, drawn by the graphics card into an offscreen
 * framebuffer and read back into the scene's own picture, so a script gets
 * exactly what r3SceneRender always gave it: imageData, 0,R,G,B a pixel,
 * rows from the top. A stack asks for it per scene (r3SceneSetRenderer);
 * the processor renderer stays the default, and the fallback whenever no GPU
 * can be had or one fails: a stack that never asks sees no change at all.
 *
 * ONE RENDERER, FIVE PLATFORMS. The drawing is OpenGL 3.3 core / OpenGL ES
 * 3.0 / WebGL 2, the one subset all three share, with one shader source
 * (only its first lines differ). The context comes from the platform:
 *
 *     Linux     EGL (libEGL.so.1, loaded at run time), OpenGL ES 3
 *     Android   EGL (libEGL.so, loaded at run time), OpenGL ES 3
 *     Windows   WGL (opengl32.dll, loaded at run time), OpenGL 3.3 core
 *     macOS     CGL (OpenGL.framework, loaded at run time), OpenGL 3.2+ core
 *     web       WebGL 2 on a canvas the library makes and never shows
 *
 * Nothing is linked: every system library is opened when a script first
 * asks for the GPU, so the library loads exactly where it loaded before,
 * on a server with no display and no GL at all. No GL header is used either
 * (the types and numbers it needs are below, under r3GL names, with their
 * registry values), so it builds anywhere the shim builds.
 *
 * Every call is made on the calling thread (the engine's), with this
 * library's context made current for the call and the caller's own put back
 * after it (OXT's Android engine draws its windows with GL on its own
 * context). No thread is started and nothing calls script (suite rule 1).
 *
 * WHAT IT DRAWS. The processor renderer's scene, lit per PIXEL (the same
 * Blinn-Phong sums the processor makes per vertex, so a large floor under a
 * point light, or a highlight on a low-polygon ball, comes out right), plus
 * what only this renderer draws: shadows from a directional light
 * (r3LightSetCastsShadows), normal maps (r3MaterialSetNormalMap), mipmapped
 * textures, and supersampling done as multisampling. The processor renderer
 * ignores the GPU-only settings, so a scene that sets them still draws, as
 * before, where there is no GPU.
 * ----------------------------------------------------------------------------
 */

#if defined(__EMSCRIPTEN__)
    #include <emscripten.h>
    #include <emscripten/html5_webgl.h>
#elif defined(_WIN32)
    /* windows.h is the shim's */
#else
    #include <dlfcn.h>
#endif

/* ------------------------------------------------------------------ */
/* GL: types and numbers (Khronos registry values), under own names    */
/* ------------------------------------------------------------------ */
typedef unsigned int   r3GLenum;
typedef unsigned int   r3GLuint;
typedef int            r3GLint;
typedef int            r3GLsizei;
typedef unsigned int   r3GLbitfield;
typedef unsigned char  r3GLboolean;
typedef float          r3GLfloat;
typedef char           r3GLchar;
typedef unsigned char  r3GLubyte;
typedef ptrdiff_t      r3GLintptr;
typedef ptrdiff_t      r3GLsizeiptr;
typedef void          *r3GLsync;
typedef uint64_t       r3GLuint64;

#define R3GL_NO_ERROR                 0
#define R3GL_FALSE                    0
#define R3GL_TRUE                     1
#define R3GL_NONE                     0
#define R3GL_ONE                      1
#define R3GL_TRIANGLES                0x0004
#define R3GL_DEPTH_BUFFER_BIT         0x00000100
#define R3GL_COLOR_BUFFER_BIT         0x00004000
#define R3GL_LESS                     0x0201
#define R3GL_LEQUAL                   0x0203
#define R3GL_FRONT                    0x0404
#define R3GL_BACK                     0x0405
#define R3GL_OUT_OF_MEMORY            0x0505
#define R3GL_CONTEXT_LOST             0x0507
#define R3GL_CW                       0x0900
#define R3GL_CCW                      0x0901
#define R3GL_CULL_FACE                0x0B44
#define R3GL_DEPTH_TEST               0x0B71
#define R3GL_BLEND                    0x0BE2
#define R3GL_SCISSOR_TEST             0x0C11
#define R3GL_UNPACK_ALIGNMENT         0x0CF5
#define R3GL_PACK_ALIGNMENT           0x0D05
#define R3GL_MAX_TEXTURE_SIZE         0x0D33
#define R3GL_COLOR                    0x1800
#define R3GL_TEXTURE_2D               0x0DE1
#define R3GL_UNSIGNED_BYTE            0x1401
#define R3GL_UNSIGNED_INT             0x1405
#define R3GL_FLOAT                    0x1406
#define R3GL_DEPTH_COMPONENT          0x1902
#define R3GL_RGBA                     0x1908
#define R3GL_VENDOR                   0x1F00
#define R3GL_RENDERER                 0x1F01
#define R3GL_VERSION                  0x1F02
#define R3GL_EXTENSIONS               0x1F03
#define R3GL_NEAREST                  0x2600
#define R3GL_LINEAR                   0x2601
#define R3GL_LINEAR_MIPMAP_LINEAR     0x2703
#define R3GL_TEXTURE_MAG_FILTER       0x2800
#define R3GL_TEXTURE_MIN_FILTER       0x2801
#define R3GL_TEXTURE_WRAP_S           0x2802
#define R3GL_TEXTURE_WRAP_T           0x2803
#define R3GL_REPEAT                   0x2901
#define R3GL_POLYGON_OFFSET_FILL      0x8037
#define R3GL_CONSTANT_ALPHA           0x8003
#define R3GL_ONE_MINUS_CONSTANT_ALPHA 0x8004
#define R3GL_RGBA8                    0x8058
#define R3GL_CLAMP_TO_EDGE            0x812F
#define R3GL_TEXTURE_BASE_LEVEL       0x813C
#define R3GL_TEXTURE_MAX_LEVEL        0x813D
#define R3GL_DEPTH_COMPONENT24        0x81A6
#define R3GL_NUM_EXTENSIONS           0x821D
#define R3GL_TEXTURE0                 0x84C0
#define R3GL_MAX_RENDERBUFFER_SIZE    0x84E8
#define R3GL_TEXTURE_MAX_ANISOTROPY   0x84FE
#define R3GL_MAX_TEXTURE_MAX_ANISOTROPY 0x84FF
#define R3GL_TEXTURE_COMPARE_MODE     0x884C
#define R3GL_TEXTURE_COMPARE_FUNC     0x884D
#define R3GL_COMPARE_REF_TO_TEXTURE   0x884E
#define R3GL_ARRAY_BUFFER             0x8892
#define R3GL_ELEMENT_ARRAY_BUFFER     0x8893
#define R3GL_STREAM_READ              0x88E1
#define R3GL_STATIC_DRAW              0x88E4
#define R3GL_PIXEL_PACK_BUFFER        0x88EB
#define R3GL_FRAGMENT_SHADER          0x8B30
#define R3GL_VERTEX_SHADER            0x8B31
#define R3GL_COMPILE_STATUS           0x8B81
#define R3GL_LINK_STATUS              0x8B82
#define R3GL_INFO_LOG_LENGTH          0x8B84
#define R3GL_SHADING_LANGUAGE_VERSION 0x8B8C
#define R3GL_READ_FRAMEBUFFER         0x8CA8
#define R3GL_DRAW_FRAMEBUFFER         0x8CA9
#define R3GL_FRAMEBUFFER_COMPLETE     0x8CD5
#define R3GL_COLOR_ATTACHMENT0        0x8CE0
#define R3GL_COLOR_ATTACHMENT1        0x8CE1
#define R3GL_DEPTH_ATTACHMENT         0x8D00
#define R3GL_FRAMEBUFFER              0x8D40
#define R3GL_RENDERBUFFER             0x8D41
#define R3GL_MAX_SAMPLES              0x8D57
#define R3GL_SYNC_FLUSH_COMMANDS_BIT  0x00000001
#define R3GL_MAP_READ_BIT             0x0001
#define R3GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#define R3GL_ALREADY_SIGNALED         0x911A
#define R3GL_TIMEOUT_EXPIRED          0x911B
#define R3GL_CONDITION_SATISFIED      0x911C
#define R3GL_WAIT_FAILED              0x911D

#if defined(_WIN32) && !defined(_WIN64)
    #define R3GLAPI __stdcall
#else
    #define R3GLAPI
#endif

/* Every GL function used, once: the table, its loader and (on the web,
 * where the browser's WebGL is linked by name) its declarations are all
 * made from this list. OPT entries may be missing; the rest may not. */
#define R3GL_FUNCS(X, OPT) \
    X(void, ActiveTexture, (r3GLenum texture)) \
    X(void, AttachShader, (r3GLuint program, r3GLuint shader)) \
    X(void, BindAttribLocation, (r3GLuint program, r3GLuint index, const r3GLchar *name)) \
    X(void, BindBuffer, (r3GLenum target, r3GLuint buffer)) \
    X(void, BindFramebuffer, (r3GLenum target, r3GLuint framebuffer)) \
    X(void, BindRenderbuffer, (r3GLenum target, r3GLuint renderbuffer)) \
    X(void, BindTexture, (r3GLenum target, r3GLuint texture)) \
    X(void, BindVertexArray, (r3GLuint array)) \
    X(void, BlendColor, (r3GLfloat r, r3GLfloat g, r3GLfloat b, r3GLfloat a)) \
    X(void, BlendFunc, (r3GLenum sfactor, r3GLenum dfactor)) \
    X(void, BlitFramebuffer, (r3GLint sx0, r3GLint sy0, r3GLint sx1, r3GLint sy1, r3GLint dx0, r3GLint dy0, r3GLint dx1, r3GLint dy1, r3GLbitfield mask, r3GLenum filter)) \
    X(void, BufferData, (r3GLenum target, r3GLsizeiptr size, const void *data, r3GLenum usage)) \
    X(r3GLenum, CheckFramebufferStatus, (r3GLenum target)) \
    X(void, Clear, (r3GLbitfield mask)) \
    X(void, ClearBufferfv, (r3GLenum buffer, r3GLint drawbuffer, const r3GLfloat *value)) \
    X(void, ClearColor, (r3GLfloat r, r3GLfloat g, r3GLfloat b, r3GLfloat a)) \
    X(r3GLenum, ClientWaitSync, (r3GLsync sync, r3GLbitfield flags, r3GLuint64 timeout)) \
    X(void, ColorMask, (r3GLboolean r, r3GLboolean g, r3GLboolean b, r3GLboolean a)) \
    X(void, CompileShader, (r3GLuint shader)) \
    X(r3GLuint, CreateProgram, (void)) \
    X(r3GLuint, CreateShader, (r3GLenum type)) \
    X(void, CullFace, (r3GLenum mode)) \
    X(void, DeleteBuffers, (r3GLsizei n, const r3GLuint *buffers)) \
    X(void, DeleteFramebuffers, (r3GLsizei n, const r3GLuint *framebuffers)) \
    X(void, DeleteProgram, (r3GLuint program)) \
    X(void, DeleteRenderbuffers, (r3GLsizei n, const r3GLuint *renderbuffers)) \
    X(void, DeleteShader, (r3GLuint shader)) \
    X(void, DeleteSync, (r3GLsync sync)) \
    X(void, DeleteTextures, (r3GLsizei n, const r3GLuint *textures)) \
    X(void, DeleteVertexArrays, (r3GLsizei n, const r3GLuint *arrays)) \
    X(void, DepthFunc, (r3GLenum func)) \
    X(void, DepthMask, (r3GLboolean flag)) \
    X(void, Disable, (r3GLenum cap)) \
    X(void, DrawArrays, (r3GLenum mode, r3GLint first, r3GLsizei count)) \
    X(void, DrawBuffers, (r3GLsizei n, const r3GLenum *bufs)) \
    X(void, DrawElements, (r3GLenum mode, r3GLsizei count, r3GLenum type, const void *indices)) \
    X(void, Enable, (r3GLenum cap)) \
    X(void, EnableVertexAttribArray, (r3GLuint index)) \
    X(r3GLsync, FenceSync, (r3GLenum condition, r3GLbitfield flags)) \
    X(void, Finish, (void)) \
    X(void, Flush, (void)) \
    X(void, FramebufferRenderbuffer, (r3GLenum target, r3GLenum attachment, r3GLenum rbtarget, r3GLuint renderbuffer)) \
    X(void, FramebufferTexture2D, (r3GLenum target, r3GLenum attachment, r3GLenum textarget, r3GLuint texture, r3GLint level)) \
    X(void, FrontFace, (r3GLenum mode)) \
    X(void, GenBuffers, (r3GLsizei n, r3GLuint *buffers)) \
    X(void, GenFramebuffers, (r3GLsizei n, r3GLuint *framebuffers)) \
    X(void, GenRenderbuffers, (r3GLsizei n, r3GLuint *renderbuffers)) \
    X(void, GenTextures, (r3GLsizei n, r3GLuint *textures)) \
    X(void, GenVertexArrays, (r3GLsizei n, r3GLuint *arrays)) \
    X(void, GenerateMipmap, (r3GLenum target)) \
    X(r3GLenum, GetError, (void)) \
    X(void, GetFloatv, (r3GLenum pname, r3GLfloat *data)) \
    X(void, GetIntegerv, (r3GLenum pname, r3GLint *data)) \
    X(void, GetProgramInfoLog, (r3GLuint program, r3GLsizei bufSize, r3GLsizei *length, r3GLchar *infoLog)) \
    X(void, GetProgramiv, (r3GLuint program, r3GLenum pname, r3GLint *params)) \
    X(void, GetShaderInfoLog, (r3GLuint shader, r3GLsizei bufSize, r3GLsizei *length, r3GLchar *infoLog)) \
    X(void, GetShaderiv, (r3GLuint shader, r3GLenum pname, r3GLint *params)) \
    X(const r3GLubyte *, GetString, (r3GLenum name)) \
    X(const r3GLubyte *, GetStringi, (r3GLenum name, r3GLuint index)) \
    X(r3GLint, GetUniformLocation, (r3GLuint program, const r3GLchar *name)) \
    X(void, LinkProgram, (r3GLuint program)) \
    X(void, PixelStorei, (r3GLenum pname, r3GLint param)) \
    X(void, PolygonOffset, (r3GLfloat factor, r3GLfloat units)) \
    X(void, ReadBuffer, (r3GLenum src)) \
    X(void, ReadPixels, (r3GLint x, r3GLint y, r3GLsizei width, r3GLsizei height, r3GLenum format, r3GLenum type, void *pixels)) \
    X(void, RenderbufferStorage, (r3GLenum target, r3GLenum internalformat, r3GLsizei width, r3GLsizei height)) \
    X(void, RenderbufferStorageMultisample, (r3GLenum target, r3GLsizei samples, r3GLenum internalformat, r3GLsizei width, r3GLsizei height)) \
    X(void, ShaderSource, (r3GLuint shader, r3GLsizei count, const r3GLchar *const *string, const r3GLint *length)) \
    X(void, TexImage2D, (r3GLenum target, r3GLint level, r3GLint internalformat, r3GLsizei width, r3GLsizei height, r3GLint border, r3GLenum format, r3GLenum type, const void *pixels)) \
    X(void, TexParameterf, (r3GLenum target, r3GLenum pname, r3GLfloat param)) \
    X(void, TexParameteri, (r3GLenum target, r3GLenum pname, r3GLint param)) \
    X(void, Uniform1f, (r3GLint location, r3GLfloat v0)) \
    X(void, Uniform1i, (r3GLint location, r3GLint v0)) \
    X(void, Uniform2f, (r3GLint location, r3GLfloat v0, r3GLfloat v1)) \
    X(void, Uniform3f, (r3GLint location, r3GLfloat v0, r3GLfloat v1, r3GLfloat v2)) \
    X(void, Uniform4fv, (r3GLint location, r3GLsizei count, const r3GLfloat *value)) \
    X(void, UniformMatrix3fv, (r3GLint location, r3GLsizei count, r3GLboolean transpose, const r3GLfloat *value)) \
    X(void, UniformMatrix4fv, (r3GLint location, r3GLsizei count, r3GLboolean transpose, const r3GLfloat *value)) \
    X(void, UseProgram, (r3GLuint program)) \
    X(void, VertexAttribPointer, (r3GLuint index, r3GLint size, r3GLenum type, r3GLboolean normalized, r3GLsizei stride, const void *pointer)) \
    X(void, Viewport, (r3GLint x, r3GLint y, r3GLsizei width, r3GLsizei height)) \
    OPT(void *, MapBufferRange, (r3GLenum target, r3GLintptr offset, r3GLsizeiptr length, r3GLbitfield access)) \
    OPT(r3GLboolean, UnmapBuffer, (r3GLenum target)) \
    OPT(void, GetBufferSubData, (r3GLenum target, r3GLintptr offset, r3GLsizeiptr size, void *data))

#define R3GL_SKIP(ret, name, params)
#define R3GL_FIELD(ret, name, params) ret (R3GLAPI *name) params;
typedef struct R3GL {
    R3GL_FUNCS(R3GL_FIELD, R3GL_FIELD)
} R3GL;
static R3GL gl;

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */
#define R3X_GPU_UNTRIED      0
#define R3X_GPU_READY        1
#define R3X_GPU_UNAVAILABLE -1   /* no context could be made              */
#define R3X_GPU_FAILED      -2   /* one was, and a frame failed on it      */

static int s_gpuState = R3X_GPU_UNTRIED;
static char s_gpuWhy[256] = "";        /* why the GPU is not used, or ""  */
/* the smoke test's --canary fail-a-readback: the first begun picture's
 * readback fails, as a lost context or a driver's failed map makes it */
static int s_testFailReadback = 0;
static char s_gpuApi[160] = "";        /* "OpenGL ES 3.2 Mesa ..."        */
static char s_gpuDevice[160] = "";     /* "llvmpipe (LLVM ...)"           */
static int s_gpuSoftware = 0;          /* a renderer that is the processor */
static int s_gpuGLES = 0;              /* the ES / WebGL shading dialect  */
static int s_gpuMaxTex = 2048, s_gpuMaxRB = 2048, s_gpuMaxSamples = 1;
static float s_gpuMaxAniso = 1.0f;

static void gpu_why(const char *what)
{
    snprintf(s_gpuWhy, sizeof s_gpuWhy, "render3dxt: %s", what);
}

/* Whether a renderer name is a processor standing in for a graphics card:
 * "auto" keeps the processor renderer then (it is as fast, or faster, and
 * draws the picture the stack was made with). */
static int gpu_name_is_software(const char *s)
{
    static const char *const k[] = { "llvmpipe", "softpipe", "SwiftShader", "swiftshader",
                                     "Software", "software", "GDI Generic", "Basic Render",
                                     "Apple Software Renderer", "lavapipe", NULL };
    if (!s) return 0;
    for (int i = 0; k[i]; i++) if (strstr(s, k[i])) return 1;
    return 0;
}

/* ================================================================== */
/* The platforms: make a context, find GL's functions, make it current */
/* for one call and put the caller's back after it.                    */
/* ================================================================== */
#if defined(__EMSCRIPTEN__)
/* ---- web: WebGL 2 ------------------------------------------------- */
#define R3GL_EXTERN(ret, name, params) extern ret gl##name params;
R3GL_FUNCS(R3GL_EXTERN, R3GL_EXTERN)

/* A canvas nobody sees, registered under a name Emscripten's WebGL code can
 * look up: an OffscreenCanvas where the browser has one (it works in a
 * worker too), else a page's canvas, never added to the page. */
EM_JS(int, r3x_web_canvas, (int offscreen), {
    try {
        var c = null;
        if (offscreen && typeof OffscreenCanvas !== "undefined") c = new OffscreenCanvas(1, 1);
        else if (!offscreen && typeof document !== "undefined" && document.createElement) {
            c = document.createElement("canvas");
            c.width = 1; c.height = 1;
        }
        if (!c) return 0;
        specialHTMLTargets["!render3dxt"] = c;
        return 1;
    } catch (e) {
        return 0;
    }
});

/* The real device behind WebGL's masked RENDERER string, when the browser
 * tells it, as ASCII into buf. */
EM_JS(void, r3x_web_device, (char *buf, int cap), {
    var s = "";
    try {
        var ext = GLctx.getExtension("WEBGL_debug_renderer_info");
        if (ext) s = String(GLctx.getParameter(ext.UNMASKED_RENDERER_WEBGL) || "");
    } catch (e) {
        s = "";
    }
    var n = 0;
    for (var i = 0; i < s.length && n < cap - 1; i++) {
        var ch = s.charCodeAt(i);
        HEAPU8[buf + n++] = (ch >= 32 && ch < 127) ? ch : 63;
    }
    HEAPU8[buf + n] = 0;
});

static EMSCRIPTEN_WEBGL_CONTEXT_HANDLE s_webCtx = 0;
static EMSCRIPTEN_WEBGL_CONTEXT_HANDLE s_webPrev = 0;

static int plat_create(void)
{
    EmscriptenWebGLContextAttributes a;
    emscripten_webgl_init_context_attributes(&a);
    a.alpha = 0; a.depth = 0; a.stencil = 0; a.antialias = 0;
    a.premultipliedAlpha = 0; a.preserveDrawingBuffer = 0;
    a.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
    a.failIfMajorPerformanceCaveat = 0;
    a.majorVersion = 2; a.minorVersion = 0;
    a.enableExtensionsByDefault = 1;
    for (int offscreen = 1; offscreen >= 0 && s_webCtx <= 0; offscreen--) {
        if (!r3x_web_canvas(offscreen)) continue;
        s_webCtx = emscripten_webgl_create_context("!render3dxt", &a);
    }
    if (s_webCtx <= 0) {
        s_webCtx = 0;
        gpu_why("this browser gave no WebGL 2 context");
        return 0;
    }
#define R3GL_WEB(ret, name, params) gl.name = gl##name;
    R3GL_FUNCS(R3GL_WEB, R3GL_WEB)
#undef R3GL_WEB
    gl.MapBufferRange = NULL; gl.UnmapBuffer = NULL;   /* WebGL maps no buffer for reading */
    s_gpuGLES = 1;
    return 1;
}

static void plat_begin(void)
{
    s_webPrev = emscripten_webgl_get_current_context();
    if (s_webPrev != s_webCtx) emscripten_webgl_make_context_current(s_webCtx);
}

static void plat_end(void)
{
    if (s_webPrev != s_webCtx) emscripten_webgl_make_context_current(s_webPrev);
}

static int plat_lost(void) { return s_webCtx && emscripten_is_webgl_context_lost(s_webCtx); }

/* Called only from gpu_start, between its plat_begin and plat_end, so the
 * context is current already. It began and ended its own pair until
 * 2026-12-01, and the nested begin saved render3dxt's context as the one to
 * put back: the host's WebGL context was never made current again after the
 * GPU started (the audit of 2026-12-01; a page whose engine draws with
 * WebGL of its own would then have drawn into render3dxt's canvas). */
static void plat_device(char *buf, int cap)
{
    r3x_web_device(buf, cap);
}

#elif defined(_WIN32)
/* ---- Windows: WGL, OpenGL 3.3 core --------------------------------- */
typedef HGLRC (WINAPI *PFN_wglCreateContext)(HDC);
typedef BOOL (WINAPI *PFN_wglDeleteContext)(HGLRC);
typedef BOOL (WINAPI *PFN_wglMakeCurrent)(HDC, HGLRC);
typedef HGLRC (WINAPI *PFN_wglGetCurrentContext)(void);
typedef HDC (WINAPI *PFN_wglGetCurrentDC)(void);
typedef PROC (WINAPI *PFN_wglGetProcAddress)(LPCSTR);
typedef HGLRC (WINAPI *PFN_wglCreateContextAttribsARB)(HDC, HGLRC, const int *);
typedef int (WINAPI *PFN_ChoosePixelFormat)(HDC, const PIXELFORMATDESCRIPTOR *);
typedef BOOL (WINAPI *PFN_SetPixelFormat)(HDC, int, const PIXELFORMATDESCRIPTOR *);
typedef ATOM (WINAPI *PFN_RegisterClassW)(const WNDCLASSW *);
typedef HWND (WINAPI *PFN_CreateWindowExW)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int,
                                          HWND, HMENU, HINSTANCE, LPVOID);
typedef BOOL (WINAPI *PFN_DestroyWindow)(HWND);
typedef HDC (WINAPI *PFN_GetDC)(HWND);

static HMODULE s_ogl = NULL;
static PFN_wglMakeCurrent p_wglMakeCurrent;
static PFN_wglGetCurrentContext p_wglGetCurrentContext;
static PFN_wglGetCurrentDC p_wglGetCurrentDC;
static PFN_wglGetProcAddress p_wglGetProcAddress;
static HWND s_wnd = NULL;
static HDC s_dc = NULL;
static HGLRC s_rc = NULL;
static HGLRC s_prevRC = NULL;
static HDC s_prevDC = NULL;

static void *plat_proc(const char *name)
{
    PROC p = p_wglGetProcAddress ? p_wglGetProcAddress(name) : NULL;
    intptr_t v = (intptr_t)p;
    if (v == 0 || v == 1 || v == 2 || v == 3 || v == -1) p = GetProcAddress(s_ogl, name);
    return (void *)p;
}

static int plat_create(void)
{
    s_ogl = LoadLibraryA("opengl32.dll");
    HMODULE gdi = LoadLibraryA("gdi32.dll"), usr = LoadLibraryA("user32.dll");
    if (!s_ogl || !gdi || !usr) { gpu_why("opengl32.dll could not be loaded"); return 0; }
    PFN_wglCreateContext p_wglCreateContext = (PFN_wglCreateContext)(void *)GetProcAddress(s_ogl, "wglCreateContext");
    PFN_wglDeleteContext p_wglDeleteContext = (PFN_wglDeleteContext)(void *)GetProcAddress(s_ogl, "wglDeleteContext");
    p_wglMakeCurrent = (PFN_wglMakeCurrent)(void *)GetProcAddress(s_ogl, "wglMakeCurrent");
    p_wglGetCurrentContext = (PFN_wglGetCurrentContext)(void *)GetProcAddress(s_ogl, "wglGetCurrentContext");
    p_wglGetCurrentDC = (PFN_wglGetCurrentDC)(void *)GetProcAddress(s_ogl, "wglGetCurrentDC");
    p_wglGetProcAddress = (PFN_wglGetProcAddress)(void *)GetProcAddress(s_ogl, "wglGetProcAddress");
    PFN_ChoosePixelFormat p_ChoosePixelFormat = (PFN_ChoosePixelFormat)(void *)GetProcAddress(gdi, "ChoosePixelFormat");
    PFN_SetPixelFormat p_SetPixelFormat = (PFN_SetPixelFormat)(void *)GetProcAddress(gdi, "SetPixelFormat");
    PFN_RegisterClassW p_RegisterClassW = (PFN_RegisterClassW)(void *)GetProcAddress(usr, "RegisterClassW");
    PFN_CreateWindowExW p_CreateWindowExW = (PFN_CreateWindowExW)(void *)GetProcAddress(usr, "CreateWindowExW");
    PFN_DestroyWindow p_DestroyWindow = (PFN_DestroyWindow)(void *)GetProcAddress(usr, "DestroyWindow");
    PFN_GetDC p_GetDC = (PFN_GetDC)(void *)GetProcAddress(usr, "GetDC");
    WNDPROC defProc = (WNDPROC)(void *)GetProcAddress(usr, "DefWindowProcW");
    if (!p_wglCreateContext || !p_wglDeleteContext || !p_wglMakeCurrent || !p_wglGetCurrentContext ||
        !p_wglGetCurrentDC || !p_wglGetProcAddress || !p_ChoosePixelFormat || !p_SetPixelFormat ||
        !p_RegisterClassW || !p_CreateWindowExW || !p_DestroyWindow || !p_GetDC || !defProc) {
        gpu_why("opengl32.dll lacks the WGL functions");
        return 0;
    }
    /* A window nobody sees: WGL makes a context only for a window's device
     * context. The picture is drawn into a framebuffer of this library's,
     * never into the window. */
    WNDCLASSW wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = defProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"render3dxt_gpu";
    p_RegisterClassW(&wc);              /* fails harmlessly if registered */
    s_wnd = p_CreateWindowExW(0, L"render3dxt_gpu", L"", WS_POPUP, 0, 0, 1, 1,
                              NULL, NULL, wc.hInstance, NULL);
    if (!s_wnd) { gpu_why("no window could be made for the GPU context"); return 0; }
    s_dc = p_GetDC(s_wnd);
    PIXELFORMATDESCRIPTOR pfd;
    memset(&pfd, 0, sizeof pfd);
    pfd.nSize = sizeof pfd; pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA; pfd.cColorBits = 32; pfd.cDepthBits = 24;
    pfd.iLayerType = PFD_MAIN_PLANE;
    int pf = s_dc ? p_ChoosePixelFormat(s_dc, &pfd) : 0;
    if (!pf || !p_SetPixelFormat(s_dc, pf, &pfd)) {
        p_DestroyWindow(s_wnd); s_wnd = NULL;
        gpu_why("no OpenGL pixel format");
        return 0;
    }
    HGLRC prevRC = p_wglGetCurrentContext();
    HDC prevDC = p_wglGetCurrentDC();
    HGLRC legacy = p_wglCreateContext(s_dc);
    if (!legacy || !p_wglMakeCurrent(s_dc, legacy)) {
        if (legacy) p_wglDeleteContext(legacy);
        p_DestroyWindow(s_wnd); s_wnd = NULL;
        gpu_why("no OpenGL context");
        return 0;
    }
    PFN_wglCreateContextAttribsARB createAttribs =
        (PFN_wglCreateContextAttribsARB)plat_proc("wglCreateContextAttribsARB");
    static const int attribs[] = { 0x2091, 3, 0x2092, 3, 0x9126, 0x0001, 0 };
    s_rc = createAttribs ? createAttribs(s_dc, NULL, attribs) : NULL;
    p_wglMakeCurrent(prevDC, prevRC);
    p_wglDeleteContext(legacy);
    if (!s_rc) {
        p_DestroyWindow(s_wnd); s_wnd = NULL;
        gpu_why("the graphics driver has no OpenGL 3.3");
        return 0;
    }
    s_gpuGLES = 0;
    return 1;
}

static void plat_begin(void)
{
    s_prevRC = p_wglGetCurrentContext();
    s_prevDC = p_wglGetCurrentDC();
    if (s_prevRC != s_rc) p_wglMakeCurrent(s_dc, s_rc);
}

static void plat_end(void)
{
    if (s_prevRC != s_rc) p_wglMakeCurrent(s_prevDC, s_prevRC);
}

static int plat_lost(void) { return 0; }

#elif defined(__APPLE__)
/* ---- macOS: CGL, OpenGL 3.2+ core ---------------------------------- */
typedef void *r3CGLObj;
typedef int (*PFN_CGLChoosePixelFormat)(const int *, r3CGLObj *, int *);
typedef int (*PFN_CGLCreateContext)(r3CGLObj, r3CGLObj, r3CGLObj *);
typedef int (*PFN_CGLDestroyPixelFormat)(r3CGLObj);
typedef int (*PFN_CGLSetCurrentContext)(r3CGLObj);
typedef r3CGLObj (*PFN_CGLGetCurrentContext)(void);

static void *s_cglLib = NULL;
static PFN_CGLSetCurrentContext p_CGLSetCurrentContext;
static PFN_CGLGetCurrentContext p_CGLGetCurrentContext;
static r3CGLObj s_cgl = NULL, s_cglPrev = NULL;

static void *plat_proc(const char *name) { return dlsym(s_cglLib, name); }

static int plat_create(void)
{
    s_cglLib = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY | RTLD_LOCAL);
    if (!s_cglLib) { gpu_why("OpenGL.framework could not be loaded"); return 0; }
    PFN_CGLChoosePixelFormat choose = (PFN_CGLChoosePixelFormat)dlsym(s_cglLib, "CGLChoosePixelFormat");
    PFN_CGLCreateContext create = (PFN_CGLCreateContext)dlsym(s_cglLib, "CGLCreateContext");
    PFN_CGLDestroyPixelFormat destroyPF = (PFN_CGLDestroyPixelFormat)dlsym(s_cglLib, "CGLDestroyPixelFormat");
    p_CGLSetCurrentContext = (PFN_CGLSetCurrentContext)dlsym(s_cglLib, "CGLSetCurrentContext");
    p_CGLGetCurrentContext = (PFN_CGLGetCurrentContext)dlsym(s_cglLib, "CGLGetCurrentContext");
    if (!choose || !create || !destroyPF || !p_CGLSetCurrentContext || !p_CGLGetCurrentContext) {
        gpu_why("OpenGL.framework lacks the CGL functions");
        return 0;
    }
    /* kCGLPFAOpenGLProfile = 99, kCGLOGLPVersion_3_2_Core = 0x3200,
     * kCGLPFAColorSize = 8, kCGLPFADepthSize = 12, kCGLPFAAccelerated = 73,
     * kCGLPFAAllowOfflineRenderers = 96: a graphics card first, any second
     * (a Mac with none, such as a virtual one, has Apple's own renderer) */
    static const int withCard[] = { 99, 0x3200, 8, 24, 12, 24, 73, 96, 0 };
    static const int anyOne[] = { 99, 0x3200, 8, 24, 12, 24, 96, 0 };
    r3CGLObj pf = NULL;
    int n = 0;
    if (choose(withCard, &pf, &n) != 0 || !pf) { pf = NULL; choose(anyOne, &pf, &n); }
    if (!pf) { gpu_why("no OpenGL 3.2 core renderer"); return 0; }
    int e = create(pf, NULL, &s_cgl);
    destroyPF(pf);
    if (e != 0 || !s_cgl) { s_cgl = NULL; gpu_why("no OpenGL context"); return 0; }
    s_gpuGLES = 0;
    return 1;
}

static void plat_begin(void)
{
    s_cglPrev = p_CGLGetCurrentContext();
    if (s_cglPrev != s_cgl) p_CGLSetCurrentContext(s_cgl);
}

static void plat_end(void)
{
    if (s_cglPrev != s_cgl) p_CGLSetCurrentContext(s_cglPrev);
}

static int plat_lost(void) { return 0; }

#else
/* ---- Linux and Android: EGL, OpenGL ES 3 --------------------------- */
typedef void *r3EGLDisplay;
typedef void *r3EGLConfig;
typedef void *r3EGLContext;
typedef void *r3EGLSurface;
typedef int r3EGLint;
typedef unsigned int r3EGLBoolean;
typedef unsigned int r3EGLenum;

#define R3EGL_NONE                 0x3038
#define R3EGL_ALPHA_SIZE           0x3021
#define R3EGL_BLUE_SIZE            0x3022
#define R3EGL_GREEN_SIZE           0x3023
#define R3EGL_RED_SIZE             0x3024
#define R3EGL_DEPTH_SIZE           0x3025
#define R3EGL_SURFACE_TYPE         0x3033
#define R3EGL_RENDERABLE_TYPE      0x3040
#define R3EGL_EXTENSIONS           0x3055
#define R3EGL_HEIGHT               0x3056
#define R3EGL_WIDTH                0x3057
#define R3EGL_DRAW                 0x3059
#define R3EGL_READ                 0x305A
#define R3EGL_CONTEXT_CLIENT_VERSION 0x3098
#define R3EGL_OPENGL_ES_API        0x30A0
#define R3EGL_PBUFFER_BIT          0x0001
#define R3EGL_OPENGL_ES3_BIT       0x0040
#define R3EGL_PLATFORM_DEVICE_EXT  0x313F
#define R3EGL_PLATFORM_SURFACELESS_MESA 0x31DD

typedef r3EGLDisplay (*PFN_eglGetDisplay)(void *);
typedef r3EGLDisplay (*PFN_eglGetPlatformDisplayEXT)(r3EGLenum, void *, const r3EGLint *);
typedef r3EGLBoolean (*PFN_eglQueryDevicesEXT)(r3EGLint, void **, r3EGLint *);
typedef r3EGLBoolean (*PFN_eglInitialize)(r3EGLDisplay, r3EGLint *, r3EGLint *);
typedef r3EGLBoolean (*PFN_eglTerminate)(r3EGLDisplay);
typedef r3EGLBoolean (*PFN_eglBindAPI)(r3EGLenum);
typedef r3EGLenum (*PFN_eglQueryAPI)(void);
typedef r3EGLBoolean (*PFN_eglChooseConfig)(r3EGLDisplay, const r3EGLint *, r3EGLConfig *, r3EGLint, r3EGLint *);
typedef r3EGLContext (*PFN_eglCreateContext)(r3EGLDisplay, r3EGLConfig, r3EGLContext, const r3EGLint *);
typedef r3EGLBoolean (*PFN_eglDestroyContext)(r3EGLDisplay, r3EGLContext);
typedef r3EGLSurface (*PFN_eglCreatePbufferSurface)(r3EGLDisplay, r3EGLConfig, const r3EGLint *);
typedef r3EGLBoolean (*PFN_eglDestroySurface)(r3EGLDisplay, r3EGLSurface);
typedef r3EGLBoolean (*PFN_eglMakeCurrent)(r3EGLDisplay, r3EGLSurface, r3EGLSurface, r3EGLContext);
typedef r3EGLContext (*PFN_eglGetCurrentContext)(void);
typedef r3EGLDisplay (*PFN_eglGetCurrentDisplay)(void);
typedef r3EGLSurface (*PFN_eglGetCurrentSurface)(r3EGLint);
typedef const char *(*PFN_eglQueryString)(r3EGLDisplay, r3EGLint);
typedef void *(*PFN_eglGetProcAddress)(const char *);

static void *s_eglLib = NULL, *s_glesLib = NULL;
static PFN_eglGetDisplay p_eglGetDisplay;
static PFN_eglInitialize p_eglInitialize;
static PFN_eglTerminate p_eglTerminate;
static PFN_eglBindAPI p_eglBindAPI;
static PFN_eglQueryAPI p_eglQueryAPI;
static PFN_eglChooseConfig p_eglChooseConfig;
static PFN_eglCreateContext p_eglCreateContext;
static PFN_eglDestroyContext p_eglDestroyContext;
static PFN_eglCreatePbufferSurface p_eglCreatePbufferSurface;
static PFN_eglDestroySurface p_eglDestroySurface;
static PFN_eglMakeCurrent p_eglMakeCurrent;
static PFN_eglGetCurrentContext p_eglGetCurrentContext;
static PFN_eglGetCurrentDisplay p_eglGetCurrentDisplay;
static PFN_eglGetCurrentSurface p_eglGetCurrentSurface;
static PFN_eglQueryString p_eglQueryString;
static PFN_eglGetProcAddress p_eglGetProcAddress;

static r3EGLDisplay s_eglDpy = NULL;
static r3EGLContext s_eglCtx = NULL;
static r3EGLSurface s_eglSurf = NULL;
static r3EGLDisplay s_prevDpy = NULL;
static r3EGLContext s_prevCtx = NULL;
static r3EGLSurface s_prevDraw = NULL, s_prevRead = NULL;
static r3EGLenum s_prevApi = 0;

static void *plat_proc(const char *name)
{
    void *p = s_glesLib ? dlsym(s_glesLib, name) : NULL;
    if (!p && p_eglGetProcAddress) p = p_eglGetProcAddress(name);
    return p;
}

static int egl_has(const char *list, const char *ext)
{
    if (!list) return 0;
    size_t n = strlen(ext);
    for (const char *p = list; (p = strstr(p, ext)) != NULL; p += n)
        if ((p == list || p[-1] == ' ') && (p[n] == ' ' || p[n] == 0)) return 1;
    return 0;
}

/* One display tried: initialised, an ES 3 context made and made current.
 * Leaves it current (the caller's is saved by plat_create) and returns 1,
 * or cleans up and returns 0. */
static int egl_try(r3EGLDisplay dpy)
{
    if (!dpy) return 0;
    r3EGLint major = 0, minor = 0;
    if (!p_eglInitialize(dpy, &major, &minor)) return 0;
    if (!p_eglBindAPI(R3EGL_OPENGL_ES_API)) { p_eglTerminate(dpy); return 0; }
    static const r3EGLint withPbuffer[] = { R3EGL_RENDERABLE_TYPE, R3EGL_OPENGL_ES3_BIT,
        R3EGL_SURFACE_TYPE, R3EGL_PBUFFER_BIT, R3EGL_RED_SIZE, 8, R3EGL_GREEN_SIZE, 8,
        R3EGL_BLUE_SIZE, 8, R3EGL_NONE };
    static const r3EGLint anySurface[] = { R3EGL_RENDERABLE_TYPE, R3EGL_OPENGL_ES3_BIT,
        R3EGL_RED_SIZE, 8, R3EGL_GREEN_SIZE, 8, R3EGL_BLUE_SIZE, 8, R3EGL_NONE };
    r3EGLConfig cfg = NULL;
    r3EGLint n = 0;
    int pbuffer = 1;
    if (!p_eglChooseConfig(dpy, withPbuffer, &cfg, 1, &n) || n < 1) {
        pbuffer = 0;
        if (!p_eglChooseConfig(dpy, anySurface, &cfg, 1, &n) || n < 1) { p_eglTerminate(dpy); return 0; }
    }
    static const r3EGLint ctxAttribs[] = { R3EGL_CONTEXT_CLIENT_VERSION, 3, R3EGL_NONE };
    r3EGLContext ctx = p_eglCreateContext(dpy, cfg, NULL, ctxAttribs);
    if (!ctx) { p_eglTerminate(dpy); return 0; }
    r3EGLSurface surf = NULL;
    const char *ext = p_eglQueryString(dpy, R3EGL_EXTENSIONS);
    if (!egl_has(ext, "EGL_KHR_surfaceless_context")) {
        static const r3EGLint pb[] = { R3EGL_WIDTH, 1, R3EGL_HEIGHT, 1, R3EGL_NONE };
        surf = pbuffer ? p_eglCreatePbufferSurface(dpy, cfg, pb) : NULL;
        if (!surf) { p_eglDestroyContext(dpy, ctx); p_eglTerminate(dpy); return 0; }
    }
    if (!p_eglMakeCurrent(dpy, surf, surf, ctx)) {
        if (surf) p_eglDestroySurface(dpy, surf);
        p_eglDestroyContext(dpy, ctx);
        p_eglTerminate(dpy);
        return 0;
    }
    s_eglDpy = dpy; s_eglCtx = ctx; s_eglSurf = surf;
    return 1;
}

static void egl_drop(void)
{
    if (!s_eglCtx) return;
    p_eglMakeCurrent(s_eglDpy, NULL, NULL, NULL);
    if (s_eglSurf) p_eglDestroySurface(s_eglDpy, s_eglSurf);
    p_eglDestroyContext(s_eglDpy, s_eglCtx);
    p_eglTerminate(s_eglDpy);
    s_eglDpy = NULL; s_eglCtx = NULL; s_eglSurf = NULL;
}

static int egl_current_is_software(void)
{
    typedef const r3GLubyte *(*PFN_getString)(r3GLenum);
    PFN_getString gs = (PFN_getString)plat_proc("glGetString");
    const char *r = gs ? (const char *)gs(R3GL_RENDERER) : NULL;
    return gpu_name_is_software(r);
}

static int plat_create(void)
{
#if defined(__ANDROID__)
    s_eglLib = dlopen("libEGL.so", RTLD_NOW | RTLD_LOCAL);
    s_glesLib = dlopen("libGLESv3.so", RTLD_NOW | RTLD_LOCAL);
    if (!s_glesLib) s_glesLib = dlopen("libGLESv2.so", RTLD_NOW | RTLD_LOCAL);
#else
    s_eglLib = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
    s_glesLib = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_LOCAL);
#endif
    if (!s_eglLib) { gpu_why("libEGL could not be loaded (no OpenGL driver is installed)"); return 0; }
#define R3EGL_LOAD(var, name) var = (PFN_##name)dlsym(s_eglLib, #name)
    R3EGL_LOAD(p_eglGetDisplay, eglGetDisplay);
    R3EGL_LOAD(p_eglInitialize, eglInitialize);
    R3EGL_LOAD(p_eglTerminate, eglTerminate);
    R3EGL_LOAD(p_eglBindAPI, eglBindAPI);
    R3EGL_LOAD(p_eglQueryAPI, eglQueryAPI);
    R3EGL_LOAD(p_eglChooseConfig, eglChooseConfig);
    R3EGL_LOAD(p_eglCreateContext, eglCreateContext);
    R3EGL_LOAD(p_eglDestroyContext, eglDestroyContext);
    R3EGL_LOAD(p_eglCreatePbufferSurface, eglCreatePbufferSurface);
    R3EGL_LOAD(p_eglDestroySurface, eglDestroySurface);
    R3EGL_LOAD(p_eglMakeCurrent, eglMakeCurrent);
    R3EGL_LOAD(p_eglGetCurrentContext, eglGetCurrentContext);
    R3EGL_LOAD(p_eglGetCurrentDisplay, eglGetCurrentDisplay);
    R3EGL_LOAD(p_eglGetCurrentSurface, eglGetCurrentSurface);
    R3EGL_LOAD(p_eglQueryString, eglQueryString);
    R3EGL_LOAD(p_eglGetProcAddress, eglGetProcAddress);
#undef R3EGL_LOAD
    if (!p_eglGetDisplay || !p_eglInitialize || !p_eglTerminate || !p_eglBindAPI || !p_eglQueryAPI ||
        !p_eglChooseConfig || !p_eglCreateContext || !p_eglDestroyContext ||
        !p_eglCreatePbufferSurface || !p_eglDestroySurface || !p_eglMakeCurrent ||
        !p_eglGetCurrentContext || !p_eglGetCurrentDisplay || !p_eglGetCurrentSurface ||
        !p_eglQueryString || !p_eglGetProcAddress) {
        gpu_why("libEGL lacks functions it must have");
        return 0;
    }
    /* the caller's context, put back whatever happens below */
    r3EGLenum api = p_eglQueryAPI();
    r3EGLDisplay pd = p_eglGetCurrentDisplay();
    r3EGLContext pc = p_eglGetCurrentContext();
    r3EGLSurface pdr = p_eglGetCurrentSurface(R3EGL_DRAW), prd = p_eglGetCurrentSurface(R3EGL_READ);
    int ok = 0;
#if defined(__ANDROID__)
    ok = egl_try(p_eglGetDisplay(NULL));
#else
    /* The display a desktop session names first (it is the card the
     * desktop draws with); then each device EGL can list, a card before a
     * processor; then Mesa's display that needs no window system at all, as
     * a server or a CI machine has. The first that is a graphics card wins;
     * failing one, the first that worked. */
    const char *client = p_eglQueryString(NULL, R3EGL_EXTENSIONS);
    PFN_eglGetPlatformDisplayEXT getPlatform =
        (PFN_eglGetPlatformDisplayEXT)p_eglGetProcAddress("eglGetPlatformDisplayEXT");
    PFN_eglQueryDevicesEXT queryDevices = (PFN_eglQueryDevicesEXT)p_eglGetProcAddress("eglQueryDevicesEXT");
    r3EGLDisplay cand[12];
    int nc = 0;
    if (getenv("DISPLAY") || getenv("WAYLAND_DISPLAY")) cand[nc++] = p_eglGetDisplay(NULL);
    if (getPlatform && queryDevices && egl_has(client, "EGL_EXT_platform_device")) {
        void *dev[8];
        r3EGLint nd = 0;
        if (queryDevices(8, dev, &nd))
            for (int i = 0; i < nd && nc < 10; i++) cand[nc++] = getPlatform(R3EGL_PLATFORM_DEVICE_EXT, dev[i], NULL);
    }
    if (getPlatform && egl_has(client, "EGL_MESA_platform_surfaceless"))
        cand[nc++] = getPlatform(R3EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL);
    if (nc == 0) cand[nc++] = p_eglGetDisplay(NULL);
    r3EGLDisplay fallback = NULL;
    for (int i = 0; i < nc && !ok; i++) {
        if (!cand[i] || cand[i] == fallback) continue;
        if (!egl_try(cand[i])) continue;
        if (!egl_current_is_software()) { ok = 1; break; }
        if (!fallback) fallback = cand[i];
        egl_drop();
    }
    if (!ok && fallback) ok = egl_try(fallback);
#endif
    p_eglBindAPI(api ? api : R3EGL_OPENGL_ES_API);
    if (pc) p_eglMakeCurrent(pd, pdr, prd, pc);
    else if (ok) p_eglMakeCurrent(s_eglDpy, NULL, NULL, NULL);
    if (!ok) { gpu_why("EGL gave no OpenGL ES 3 context"); return 0; }
    s_gpuGLES = 1;
    return 1;
}

static void plat_begin(void)
{
    s_prevApi = p_eglQueryAPI();
    s_prevCtx = p_eglGetCurrentContext();
    s_prevDpy = p_eglGetCurrentDisplay();
    s_prevDraw = p_eglGetCurrentSurface(R3EGL_DRAW);
    s_prevRead = p_eglGetCurrentSurface(R3EGL_READ);
    if (s_prevApi != R3EGL_OPENGL_ES_API) p_eglBindAPI(R3EGL_OPENGL_ES_API);
    if (s_prevCtx != s_eglCtx) p_eglMakeCurrent(s_eglDpy, s_eglSurf, s_eglSurf, s_eglCtx);
}

static void plat_end(void)
{
    if (s_prevCtx != s_eglCtx) {
        if (s_prevCtx) p_eglMakeCurrent(s_prevDpy, s_prevDraw, s_prevRead, s_prevCtx);
        else p_eglMakeCurrent(s_eglDpy, NULL, NULL, NULL);
    }
    if (s_prevApi && s_prevApi != R3EGL_OPENGL_ES_API) p_eglBindAPI(s_prevApi);
}

static int plat_lost(void) { return 0; }
#endif

#if !defined(__EMSCRIPTEN__)
static void plat_device(char *buf, int cap)
{
    const char *r = (const char *)gl.GetString(R3GL_RENDERER);
    snprintf(buf, (size_t)cap, "%s", r ? r : "");
}
#endif

/* ================================================================== */
/* The shaders: one source, two first lines                            */
/* ================================================================== */
/* the light arrays and their loop are as long as a scene's lights can be */
#define R3X_STR2(x) #x
#define R3X_STR(x) R3X_STR2(x)

static const char *k_vs_scene =
    "in vec3 aPos;\n"
    "in vec3 aNrm;\n"
    "in vec2 aUV;\n"
    "in vec4 aTan;\n"
    "uniform mat4 uModel;\n"
    "uniform mat3 uNormalMat;\n"
    "uniform mat4 uViewProj;\n"
    "uniform vec3 uEye;\n"
    "uniform vec3 uFwd;\n"
    "out vec3 vWorld;\n"
    "out vec3 vNrm;\n"
    "out vec2 vUV;\n"
    "out vec4 vTan;\n"
    "out float vViewZ;\n"
    "void main() {\n"
    "    vec4 w = uModel * vec4(aPos, 1.0);\n"
    "    vWorld = w.xyz;\n"
    "    vNrm = uNormalMat * aNrm;\n"
    "    vTan = vec4(mat3(uModel) * aTan.xyz, aTan.w);\n"
    "    vUV = aUV;\n"
    "    vViewZ = dot(w.xyz - uEye, uFwd);\n"
    "    gl_Position = uViewProj * w;\n"
    "}\n";

/* The processor renderer's sums (shade_vertex), per pixel: ambient plus
 * each light's diffuse times the base colour (texture times material),
 * the highlight added after the texture, then emission, then fog. */
static const char *k_fs_scene =
    "in vec3 vWorld;\n"
    "in vec3 vNrm;\n"
    "in vec2 vUV;\n"
    "in vec4 vTan;\n"
    "in float vViewZ;\n"
    "uniform vec3 uEye;\n"
    "uniform vec3 uKd;\n"
    "uniform vec3 uKe;\n"
    "uniform float uKs;\n"
    "uniform float uShin;\n"
    "uniform int uUnlit;\n"
    "uniform int uFlat;\n"
    "uniform int uCutout;\n"
    "uniform int uHasTex;\n"
    "uniform int uHasNrm;\n"
    "uniform float uMirror;\n"
    "uniform int uFacingFlip;\n"
    "uniform sampler2D uTex;\n"
    "uniform sampler2D uNrmTex;\n"
    "uniform sampler2DShadow uShadowTex;\n"
    "uniform vec3 uAmbient;\n"
    "uniform int uNumLights;\n"
    "uniform vec4 uLightA[" R3X_STR(R3X_MAX_LIGHTS) "];\n"
    "uniform vec4 uLightB[" R3X_STR(R3X_MAX_LIGHTS) "];\n"
    "uniform int uShadowLight;\n"
    "uniform mat4 uShadowMat;\n"
    "uniform float uShadowTexel;\n"
    "uniform float uShadowOffset;\n"
    "uniform int uFogOn;\n"
    "uniform vec3 uFogColor;\n"
    "uniform float uFogNear;\n"
    "uniform float uFogFar;\n"
    "uniform float uBloomCut;\n"
    /* the picture, and what of it spreads as bloom: drawn into only while
     * a scene asks for bloom (gpu_bloom); otherwise its draw buffer is none */
    "layout(location = 0) out vec4 oColor;\n"
    "layout(location = 1) out vec4 oGlow;\n"
    "float shadowAt(vec3 P, vec3 N) {\n"
    "    vec4 s = uShadowMat * vec4(P + N * uShadowOffset, 1.0);\n"
    "    vec3 p = s.xyz / s.w;\n"
    "    if (p.x <= 0.0 || p.x >= 1.0 || p.y <= 0.0 || p.y >= 1.0 || p.z >= 1.0) return 1.0;\n"
    "    float sum = 0.0;\n"
    "    for (int y = -1; y <= 1; y++)\n"
    "        for (int x = -1; x <= 1; x++)\n"
    "            sum += texture(uShadowTex, vec3(p.xy + vec2(float(x), float(y)) * uShadowTexel, p.z - 0.0005));\n"
    "    return sum / 9.0;\n"
    "}\n"
    "void main() {\n"
    "    vec3 base = uKd;\n"
    "    if (uHasTex != 0) {\n"
    "        vec4 t = texture(uTex, vUV);\n"
    "        if (uCutout != 0 && t.a < 0.50196) discard;\n"
    "        base *= t.rgb;\n"
    "    }\n"
    "    vec3 col = base;\n"
    "    vec3 glow = uKe;\n"
    "    if (uUnlit == 0) {\n"
    "        vec3 V = normalize(uEye - vWorld);\n"
    "        vec3 N;\n"
    "        if (uFlat != 0) {\n"
    "            N = normalize(cross(dFdx(vWorld), dFdy(vWorld)));\n"
    "            if (dot(N, V) < 0.0) N = -N;\n"
    "        } else {\n"
    "            N = normalize(vNrm);\n"
    "            if (uHasNrm != 0) {\n"
    "                vec3 T = vTan.xyz - N * dot(N, vTan.xyz);\n"
    "                float tl = length(T);\n"
    "                if (tl > 1e-6) {\n"
    "                    T /= tl;\n"
    "                    vec3 B = cross(N, T) * vTan.w * uMirror;\n"
    "                    vec3 m = texture(uNrmTex, vUV).xyz * 2.0 - 1.0;\n"
    "                    N = normalize(T * m.x - B * m.y + N * max(m.z, 0.0));\n"
    "                }\n"
    "            }\n"
    /* uFacingFlip: set where gpu_canary saw this driver's gl_FrontFacing
     * disagree with its culling (the Android 5.0 emulator's) */
    "            bool front = gl_FrontFacing;\n"
    "            if (uFacingFlip != 0) front = !front;\n"
    "            if (!front) N = -N;\n"
    "        }\n"
    "        vec3 d = uAmbient;\n"
    "        vec3 sp = vec3(0.0);\n"
    "        for (int i = 0; i < " R3X_STR(R3X_MAX_LIGHTS) "; i++) {\n"
    "            if (i >= uNumLights) break;\n"
    "            vec3 L;\n"
    "            float att = 1.0;\n"
    "            if (uLightA[i].w < 0.5) {\n"
    "                L = -uLightA[i].xyz;\n"
    "            } else {\n"
    "                L = uLightA[i].xyz - vWorld;\n"
    "                float dist = length(L);\n"
    "                if (dist < 1e-6) continue;\n"
    "                L /= dist;\n"
    "                if (uLightB[i].w > 0.0) {\n"
    "                    float f = 1.0 - dist / uLightB[i].w;\n"
    "                    if (f <= 0.0) continue;\n"
    "                    att = f * f;\n"
    "                } else {\n"
    "                    att = 1.0 / (1.0 + dist * dist);\n"
    "                }\n"
    "            }\n"
    "            float ndl = dot(N, L);\n"
    "            if (ndl <= 0.0) continue;\n"
    "            if (i == uShadowLight) att *= shadowAt(vWorld, N);\n"
    "            d += uLightB[i].rgb * (ndl * att);\n"
    "            if (uKs > 0.0) {\n"
    "                vec3 H = L + V;\n"
    "                float hl = length(H);\n"
    "                if (hl > 0.0) {\n"
    "                    float ndh = dot(N, H) / hl;\n"
    "                    if (ndh > 0.0) sp += uLightB[i].rgb * (pow(ndh, uShin) * uKs * att);\n"
    "                }\n"
    "            }\n"
    "        }\n"
    "        col = base * d + sp;\n"
    "        glow += max(col - vec3(uBloomCut), vec3(0.0));\n"
    "    }\n"
    "    col += uKe;\n"
    "    if (uFogOn != 0) {\n"
    "        float f = clamp((vViewZ - uFogNear) / (uFogFar - uFogNear), 0.0, 1.0);\n"
    "        col = clamp(col, 0.0, 1.0);\n"
    "        col += (uFogColor - col) * f;\n"
    "        glow *= 1.0 - f;\n"
    "    }\n"
    /* the picture's bytes are 0,R,G,B: the colour goes out one place along */
    "    oColor = vec4(0.0, clamp(col, 0.0, 1.0));\n"
    "    oGlow = vec4(0.0, clamp(glow, 0.0, 1.0));\n"
    "}\n";

static const char *k_vs_shadow =
    "in vec3 aPos;\n"
    "in vec2 aUV;\n"
    "uniform mat4 uModel;\n"
    "uniform mat4 uLightVP;\n"
    "out vec2 vUV;\n"
    "void main() {\n"
    "    vUV = aUV;\n"
    "    gl_Position = uLightVP * (uModel * vec4(aPos, 1.0));\n"
    "}\n";

static const char *k_fs_shadow =
    "in vec2 vUV;\n"
    "uniform int uCutout;\n"
    "uniform sampler2D uTex;\n"
    "out vec4 oColor;\n"
    "void main() {\n"
    "    if (uCutout != 0 && texture(uTex, vUV).a < 0.50196) discard;\n"
    "    oColor = vec4(0.0);\n"
    "}\n";

/* Bloom's passes (gpu_bloom): one triangle over the whole target, made
 * from the vertex's number alone (no buffer), and two filters. Going down,
 * each level is half the one above, its pixel a weighted 13-sample average
 * of the 4 x 4 it covers (the filter of Jimenez's "Next Generation Post
 * Processing in Call of Duty: Advanced Warfare", SIGGRAPH 2014), so a small
 * bright point does not flicker as it moves; coming back up, each level is
 * a 3 x 3 tent over the smaller one. Every channel is filtered alike, so
 * the 0 in the first stays 0. */
static const char *k_vs_post =
    "out vec2 vUV;\n"
    "void main() {\n"
    "    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
    "    vUV = p;\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

static const char *k_fs_down =
    "in vec2 vUV;\n"
    "uniform sampler2D uSrc;\n"
    "uniform vec2 uTexel;\n"
    "out vec4 oColor;\n"
    "vec4 at(float x, float y) { return texture(uSrc, vUV + vec2(x, y) * uTexel); }\n"
    "void main() {\n"
    "    vec4 c = at(0.0, 0.0) * 0.125;\n"
    "    c += (at(-1.0, 1.0) + at(1.0, 1.0) + at(-1.0, -1.0) + at(1.0, -1.0)) * 0.125;\n"
    "    c += (at(0.0, 2.0) + at(-2.0, 0.0) + at(2.0, 0.0) + at(0.0, -2.0)) * 0.0625;\n"
    "    c += (at(-2.0, 2.0) + at(2.0, 2.0) + at(-2.0, -2.0) + at(2.0, -2.0)) * 0.03125;\n"
    "    oColor = c;\n"
    "}\n";

static const char *k_fs_up =
    "in vec2 vUV;\n"
    "uniform sampler2D uSrc;\n"
    "uniform vec2 uTexel;\n"
    "uniform float uGain;\n"
    "out vec4 oColor;\n"
    "vec4 at(float x, float y) { return texture(uSrc, vUV + vec2(x, y) * uTexel); }\n"
    "void main() {\n"
    "    vec4 c = at(0.0, 0.0) * 4.0;\n"
    "    c += (at(0.0, 1.0) + at(-1.0, 0.0) + at(1.0, 0.0) + at(0.0, -1.0)) * 2.0;\n"
    "    c += at(-1.0, 1.0) + at(1.0, 1.0) + at(-1.0, -1.0) + at(1.0, -1.0);\n"
    "    oColor = c * (uGain / 16.0);\n"
    "}\n";

enum {
    U_MODEL, U_NORMALMAT, U_VIEWPROJ, U_EYE, U_FWD, U_KD, U_KE, U_KS, U_SHIN, U_UNLIT, U_FLAT,
    U_CUTOUT, U_HASTEX, U_HASNRM, U_MIRROR, U_TEX, U_NRMTEX, U_SHADOWTEX, U_AMBIENT, U_NUMLIGHTS,
    U_LIGHTA, U_LIGHTB, U_SHADOWLIGHT, U_SHADOWMAT, U_SHADOWTEXEL, U_SHADOWOFFSET, U_FOGON,
    U_FOGCOLOR, U_FOGNEAR, U_FOGFAR, U_FACINGFLIP, U_BLOOMCUT, U_COUNT
};
static const char *const k_uniforms[U_COUNT] = {
    "uModel", "uNormalMat", "uViewProj", "uEye", "uFwd", "uKd", "uKe", "uKs", "uShin", "uUnlit",
    "uFlat", "uCutout", "uHasTex", "uHasNrm", "uMirror", "uTex", "uNrmTex", "uShadowTex",
    "uAmbient", "uNumLights", "uLightA[0]", "uLightB[0]", "uShadowLight", "uShadowMat",
    "uShadowTexel", "uShadowOffset", "uFogOn", "uFogColor", "uFogNear", "uFogFar",
    "uFacingFlip", "uBloomCut"
};
enum { S_MODEL, S_LIGHTVP, S_CUTOUT, S_TEX, S_COUNT };
static const char *const k_shadowUniforms[S_COUNT] = { "uModel", "uLightVP", "uCutout", "uTex" };

static r3GLuint s_prog = 0, s_shadowProg = 0;
/* gl_FrontFacing turned over, for faces drawn clockwise on screen [0] (a
 * scene's own, under the projection turned top to bottom) and counter-
 * clockwise [1] (a mirrored node's): set by gpu_canary for a driver that
 * says front where it culls as back */
static int s_facingFlip[2] = { 0, 0 };
static r3GLint s_u[U_COUNT], s_su[S_COUNT];

static r3GLuint gpu_shader(r3GLenum type, const char *body)
{
    const char *head = s_gpuGLES
        ? "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2DShadow;\n"
        : "#version 330 core\n";
    const char *src[2] = { head, body };
    r3GLuint sh = gl.CreateShader(type);
    if (!sh) return 0;
    gl.ShaderSource(sh, 2, src, NULL);
    gl.CompileShader(sh);
    r3GLint ok = 0;
    gl.GetShaderiv(sh, R3GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[200] = "";
        gl.GetShaderInfoLog(sh, (r3GLsizei)sizeof log, NULL, log);
        for (char *p = log; *p; p++) if (*p == '\n' || *p == '\r') *p = ' ';
        snprintf(s_gpuWhy, sizeof s_gpuWhy, "render3dxt: a GPU shader did not compile: %s", log);
        gl.DeleteShader(sh);
        return 0;
    }
    return sh;
}

static r3GLuint gpu_program(const char *vs, const char *fs, int shadow)
{
    r3GLuint v = gpu_shader(R3GL_VERTEX_SHADER, vs);
    if (!v) return 0;
    r3GLuint f = gpu_shader(R3GL_FRAGMENT_SHADER, fs);
    if (!f) { gl.DeleteShader(v); return 0; }
    r3GLuint p = gl.CreateProgram();
    gl.AttachShader(p, v);
    gl.AttachShader(p, f);
    gl.BindAttribLocation(p, 0, "aPos");
    if (shadow) {
        gl.BindAttribLocation(p, 2, "aUV");
    } else {
        gl.BindAttribLocation(p, 1, "aNrm");
        gl.BindAttribLocation(p, 2, "aUV");
        gl.BindAttribLocation(p, 3, "aTan");
    }
    gl.LinkProgram(p);
    gl.DeleteShader(v);
    gl.DeleteShader(f);
    r3GLint ok = 0;
    gl.GetProgramiv(p, R3GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[200] = "";
        gl.GetProgramInfoLog(p, (r3GLsizei)sizeof log, NULL, log);
        for (char *q = log; *q; q++) if (*q == '\n' || *q == '\r') *q = ' ';
        snprintf(s_gpuWhy, sizeof s_gpuWhy, "render3dxt: a GPU shader did not link: %s", log);
        gl.DeleteProgram(p);
        return 0;
    }
    return p;
}

/* ================================================================== */
/* Bringing the GPU up, once                                           */
/* ================================================================== */
static int gpu_has_extension(const char *name)
{
    r3GLint n = 0;
    gl.GetIntegerv(R3GL_NUM_EXTENSIONS, &n);
    for (r3GLint i = 0; i < n; i++) {
        const char *e = (const char *)gl.GetStringi(R3GL_EXTENSIONS, (r3GLuint)i);
        if (e && strcmp(e, name) == 0) return 1;
    }
    return 0;
}

static int gpu_load_functions(void)
{
#if !defined(__EMSCRIPTEN__)
    const char *missing = NULL;
#define R3GL_LOAD_OPT(ret, name, params) gl.name = (ret (R3GLAPI *) params)plat_proc("gl" #name);
    R3GL_FUNCS(R3GL_LOAD_OPT, R3GL_LOAD_OPT)
    /* the list's required entries, checked apart */
#define R3GL_CHECK(ret, name, params) \
    if (!gl.name && !missing) missing = "gl" #name;
    R3GL_FUNCS(R3GL_CHECK, R3GL_SKIP)
#undef R3GL_CHECK
#undef R3GL_LOAD_OPT
    if (missing) {
        snprintf(s_gpuWhy, sizeof s_gpuWhy, "render3dxt: the OpenGL driver lacks %s", missing);
        return 0;
    }
    /* OpenGL ES has no glGetBufferSubData, though a driver that serves
     * both APIs (Mesa) hands out a pointer for it that fails when called:
     * an ES context reads back through a mapping only */
    if (s_gpuGLES) gl.GetBufferSubData = NULL;
    if (!gl.UnmapBuffer) gl.MapBufferRange = NULL;
    if (!gl.MapBufferRange && !gl.GetBufferSubData) {
        gpu_why("the OpenGL driver can read no buffer back");
        return 0;
    }
#endif
    return 1;
}

static int gpu_canary(void);

#if !defined(__EMSCRIPTEN__)
/* An environment variable's value into t ("" when it is not set or too
 * long). A Windows library with its own C runtime keeps its own copy of
 * the environment, made when it loaded, so a value a stack sets after its
 * first r3 call is seen only by asking the system there. Until 2026-12-01
 * RENDER3DXT_GPU was read with getenv, and on Windows a stack that turned
 * the GPU off after loading the library did not (the audit of
 * 2026-12-01; the canary's setting had been read this way since it came). */
static void gpu_env(const char *name, char *t, size_t cap)
{
    t[0] = 0;
#if defined(_WIN32)
    DWORD n = GetEnvironmentVariableA(name, t, (DWORD)cap);
    if (n == 0 || n >= cap) t[0] = 0;
#else
    const char *e = getenv(name);
    if (e && strlen(e) < cap) snprintf(t, cap, "%s", e);
#endif
}
#endif

static int gpu_start(void)
{
#if !defined(__EMSCRIPTEN__)
    {
        char off[16];
        gpu_env("RENDER3DXT_GPU", off, sizeof off);
        if (strcmp(off, "off") == 0 || strcmp(off, "0") == 0) {
            gpu_why("the GPU is turned off (RENDER3DXT_GPU=off)");
            return 0;
        }
    }
#endif
    if (!plat_create()) return 0;
    plat_begin();
    int ok = gpu_load_functions();
    if (ok) {
        const char *ver = (const char *)gl.GetString(R3GL_VERSION);
        snprintf(s_gpuApi, sizeof s_gpuApi, "%s%s", s_gpuGLES ? "" : "OpenGL ", ver ? ver : "?");
#if defined(__EMSCRIPTEN__)
        /* Emscripten wraps the browser's answer as "OpenGL ES 3.0 (WebGL
         * 2.0 (...))": the browser's own words are the useful part */
        {
            const char *in = strstr(s_gpuApi, "(WebGL");
            size_t n = in ? strlen(in) : 0;
            if (n > 2 && in[n - 1] == ')') {
                memmove(s_gpuApi, in + 1, n - 2);
                s_gpuApi[n - 2] = 0;
            }
        }
#endif
        plat_device(s_gpuDevice, (int)sizeof s_gpuDevice);
        if (!s_gpuDevice[0]) {
            const char *r = (const char *)gl.GetString(R3GL_RENDERER);
            snprintf(s_gpuDevice, sizeof s_gpuDevice, "%s", r ? r : "?");
        }
        for (char *p = s_gpuApi; *p; p++) if (*p == '\n' || *p == '\r') *p = ' ';
        for (char *p = s_gpuDevice; *p; p++) if (*p == '\n' || *p == '\r') *p = ' ';
        s_gpuSoftware = gpu_name_is_software(s_gpuDevice);
        gl.GetIntegerv(R3GL_MAX_TEXTURE_SIZE, &s_gpuMaxTex);
        gl.GetIntegerv(R3GL_MAX_RENDERBUFFER_SIZE, &s_gpuMaxRB);
        gl.GetIntegerv(R3GL_MAX_SAMPLES, &s_gpuMaxSamples);
        if (s_gpuMaxSamples < 1) s_gpuMaxSamples = 1;
        if (gpu_has_extension("GL_EXT_texture_filter_anisotropic") ||
            gpu_has_extension("GL_ARB_texture_filter_anisotropic") ||
            gpu_has_extension("EXT_texture_filter_anisotropic")) {
            gl.GetFloatv(R3GL_MAX_TEXTURE_MAX_ANISOTROPY, &s_gpuMaxAniso);
            if (!(s_gpuMaxAniso >= 1.0f)) s_gpuMaxAniso = 1.0f;
        }
        s_prog = gpu_program(k_vs_scene, k_fs_scene, 0);
        s_shadowProg = s_prog ? gpu_program(k_vs_shadow, k_fs_shadow, 1) : 0;
        ok = s_prog && s_shadowProg;
        if (ok) {
            for (int i = 0; i < U_COUNT; i++) s_u[i] = gl.GetUniformLocation(s_prog, k_uniforms[i]);
            for (int i = 0; i < S_COUNT; i++) s_su[i] = gl.GetUniformLocation(s_shadowProg, k_shadowUniforms[i]);
            gl.UseProgram(s_prog);
            gl.Uniform1i(s_u[U_TEX], 0);
            gl.Uniform1i(s_u[U_NRMTEX], 1);
            gl.Uniform1i(s_u[U_SHADOWTEX], 2);
            gl.UseProgram(s_shadowProg);
            gl.Uniform1i(s_su[S_TEX], 0);
            gl.UseProgram(0);
            ok = gpu_canary();
        }
        while (gl.GetError() != R3GL_NO_ERROR) {}
    }
    plat_end();
    return ok;
}

/* 1 if this library has a GPU context to draw with, trying once. */
static int gpu_ready(void)
{
    if (s_gpuState == R3X_GPU_UNTRIED) {
        s_gpuState = gpu_start() ? R3X_GPU_READY : R3X_GPU_UNAVAILABLE;
        if (s_gpuState == R3X_GPU_READY) s_gpuWhy[0] = 0;
    }
    if (s_gpuState == R3X_GPU_READY && plat_lost()) {
        s_gpuState = R3X_GPU_FAILED;
        gpu_why("the browser took the GPU context away; drawing on the processor");
    }
    return s_gpuState == R3X_GPU_READY;
}

/* ================================================================== */
/* What the GPU holds: meshes and textures, made the first time a      */
/* picture needs them and made again when they change. Freed GL names  */
/* wait in a list until this library's context is next current.        */
/* ================================================================== */
typedef struct GpuMesh {
    int handle;            /* the mesh this is for, or 0 */
    unsigned version;      /* its version when uploaded */
    r3GLuint vao, vbo, ibo;
    int nGroups;
    int *groupSlot, *groupStart, *groupCount;   /* triangles grouped by slot */
} GpuMesh;

typedef struct GpuTex {
    int handle;
    r3GLuint tex;
    int smooth, repeat;    /* the sampler state the texture object has now */
} GpuTex;

typedef struct GpuScene {
    r3GLuint pbo;
    size_t pboBytes;
    r3GLsync fence;
    int pending, w, h;
    double t0;
    int tris;
} GpuScene;

static GpuMesh *s_gm = NULL;
static int s_gmCap = 0;
static GpuTex *s_gt = NULL;
static int s_gtCap = 0;
static r3GLuint *s_trashBuf = NULL, *s_trashVao = NULL, *s_trashTex = NULL;
static r3GLsync *s_trashSync = NULL;
static int s_trashBufN = 0, s_trashVaoN = 0, s_trashTexN = 0, s_trashSyncN = 0;
static int s_trashBufCap = 0, s_trashVaoCap = 0, s_trashTexCap = 0, s_trashSyncCap = 0;

#define R3X_TRASH(KIND, TYPE, v) do {                                              \
        if (s_trash##KIND##N == s_trash##KIND##Cap) {                              \
            int nc_ = s_trash##KIND##Cap ? s_trash##KIND##Cap * 2 : 64;             \
            TYPE *np_ = (TYPE *)realloc(s_trash##KIND, (size_t)nc_ * sizeof(TYPE)); \
            if (!np_) break;                       /* leaked, not double freed */ \
            s_trash##KIND = np_; s_trash##KIND##Cap = nc_;                         \
        }                                                                          \
        s_trash##KIND[s_trash##KIND##N++] = (v);                                   \
    } while (0)

static void gpu_mesh_clear(GpuMesh *g)
{
    if (g->vbo) R3X_TRASH(Buf, r3GLuint, g->vbo);
    if (g->ibo) R3X_TRASH(Buf, r3GLuint, g->ibo);
    if (g->vao) R3X_TRASH(Vao, r3GLuint, g->vao);
    free(g->groupSlot); free(g->groupStart); free(g->groupCount);
    memset(g, 0, sizeof *g);
}

static void gpu_tex_clear(GpuTex *g)
{
    if (g->tex) R3X_TRASH(Tex, r3GLuint, g->tex);
    memset(g, 0, sizeof *g);
}

/* Called by the shim as a mesh, a texture or a scene goes. */
static void gpu_forget_mesh(int h)
{
    int i = (h & R3X_H_SLOT_MASK) - 1;
    if (i >= 0 && i < s_gmCap && s_gm[i].handle == h) gpu_mesh_clear(&s_gm[i]);
}

static void gpu_forget_texture(int h)
{
    int i = (h & R3X_H_SLOT_MASK) - 1;
    if (i >= 0 && i < s_gtCap && s_gt[i].handle == h) gpu_tex_clear(&s_gt[i]);
}

static void gpu_forget_scene(Scene *s)
{
    GpuScene *g = (GpuScene *)s->gpu;
    if (!g) return;
    if (g->pbo) R3X_TRASH(Buf, r3GLuint, g->pbo);
    if (g->fence) R3X_TRASH(Sync, r3GLsync, g->fence);
    free(g);
    s->gpu = NULL;
}

/* A begun picture that will not be taken is dropped, its fence to the
 * trash (emptied the next time the context is current): by any picture of
 * the scene drawn in its place, on either renderer. Until 2026-12-01 only
 * a GPU picture dropped one, deep in gpu_render, so a begun GPU picture
 * came back at the next collect over a processor picture drawn since (a
 * switch to "cpu", or "auto" on a software device), or over the next
 * picture after one of gpu_render's early returns, and r3SceneRender handed
 * out the old pixels at the new picture's length (the audit of 2026-12-01;
 * a Kit game that switched renderers while its loop's picture was begun
 * showed the old frame). */
static void gpu_drop_pending(Scene *s)
{
    GpuScene *g = (GpuScene *)s->gpu;
    if (!g) return;
    g->pending = 0;
    if (g->fence) {
        R3X_TRASH(Sync, r3GLsync, g->fence);
        g->fence = NULL;
    }
}

static void gpu_empty_trash(void)
{
    if (s_trashBufN) gl.DeleteBuffers(s_trashBufN, s_trashBuf);
    if (s_trashVaoN) gl.DeleteVertexArrays(s_trashVaoN, s_trashVao);
    if (s_trashTexN) gl.DeleteTextures(s_trashTexN, s_trashTex);
    for (int i = 0; i < s_trashSyncN; i++) gl.DeleteSync(s_trashSync[i]);
    s_trashBufN = s_trashVaoN = s_trashTexN = s_trashSyncN = 0;
}

static int gpu_grow(void **arr, int *cap, int need, size_t elem)
{
    if (need <= *cap) return 1;
    int nc = *cap ? *cap : 64;
    while (nc < need) nc *= 2;
    void *p = realloc(*arr, (size_t)nc * elem);
    if (!p) return 0;
    memset((char *)p + (size_t)*cap * elem, 0, (size_t)(nc - *cap) * elem);
    *arr = p; *cap = nc;
    return 1;
}

/* A tangent per vertex for normal maps: the direction u grows along the
 * surface, and in w which way v grows (+1 or -1), from the triangles that
 * use the vertex (the usual sums; a vertex with no usable texture
 * coordinates gets any direction at right angles to its normal). */
static void gpu_tangents(const Mesh *m, float *vtx)
{
    float *acc = (float *)calloc((size_t)m->nv * 6, sizeof(float));
    if (acc) {
        for (int t = 0; t < m->nt; t++) {
            const int *ti = m->tri + t * 3;
            const float *p0 = m->pos + ti[0] * 3, *p1 = m->pos + ti[1] * 3, *p2 = m->pos + ti[2] * 3;
            const float *t0 = m->uv + ti[0] * 2, *t1 = m->uv + ti[1] * 2, *t2 = m->uv + ti[2] * 2;
            float e1[3] = { p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2] };
            float e2[3] = { p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2] };
            float du1 = t1[0] - t0[0], dv1 = t1[1] - t0[1], du2 = t2[0] - t0[0], dv2 = t2[1] - t0[1];
            float den = du1 * dv2 - du2 * dv1;
            if (!(fabsf(den) > 1e-12f) || !isfinite(den)) continue;
            float r = 1.0f / den;
            float sd[3], td[3];
            for (int k = 0; k < 3; k++) {
                sd[k] = (e1[k] * dv2 - e2[k] * dv1) * r;
                td[k] = (e2[k] * du1 - e1[k] * du2) * r;
            }
            for (int c = 0; c < 3; c++)
                for (int k = 0; k < 3; k++) {
                    acc[ti[c] * 6 + k] += sd[k];
                    acc[ti[c] * 6 + 3 + k] += td[k];
                }
        }
    }
    for (int i = 0; i < m->nv; i++) {
        const float *n = m->nrm + i * 3;
        float s[3] = { 0, 0, 0 }, tt[3] = { 0, 0, 0 };
        if (acc) for (int k = 0; k < 3; k++) { s[k] = acc[i * 6 + k]; tt[k] = acc[i * 6 + 3 + k]; }
        float d = s[0] * n[0] + s[1] * n[1] + s[2] * n[2];
        for (int k = 0; k < 3; k++) s[k] -= n[k] * d;
        float l = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
        if (!(l > 1e-12f) || !isfinite(l)) {
            /* any direction at right angles to the normal */
            float a[3] = { fabsf(n[0]) < 0.9f ? 1.0f : 0.0f, fabsf(n[0]) < 0.9f ? 0.0f : 1.0f, 0 };
            d = a[0] * n[0] + a[1] * n[1];
            for (int k = 0; k < 3; k++) s[k] = a[k] - n[k] * d;
            l = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
            if (!(l > 0)) { s[0] = 1; s[1] = 0; s[2] = 0; l = 1; }
        }
        float *o = vtx + (size_t)i * 12 + 8;
        o[0] = s[0] / l; o[1] = s[1] / l; o[2] = s[2] / l;
        float c[3] = { n[1] * o[2] - n[2] * o[1], n[2] * o[0] - n[0] * o[2], n[0] * o[1] - n[1] * o[0] };
        o[3] = (c[0] * tt[0] + c[1] * tt[1] + c[2] * tt[2]) < 0 ? -1.0f : 1.0f;
    }
    free(acc);
}

/* The GPU's copy of a mesh, made or remade as needed; NULL if it could
 * not be (out of memory). */
static GpuMesh *gpu_mesh(int h, Mesh *m)
{
    int i = (h & R3X_H_SLOT_MASK) - 1;
    if (i < 0) return NULL;
    if (!gpu_grow((void **)&s_gm, &s_gmCap, i + 1, sizeof(GpuMesh))) return NULL;
    GpuMesh *g = &s_gm[i];
    if (g->handle == h && g->version == m->version && g->vao) return g;
    gpu_mesh_clear(g);
    /* vertices: position, normal, texture coordinate, tangent */
    float *vtx = (float *)malloc((size_t)m->nv * 12 * sizeof(float));
    uint32_t *idx = (uint32_t *)malloc((size_t)m->nt * 3 * sizeof(uint32_t));
    int ng = m->nslots + 1;
    int *cnt = (int *)calloc((size_t)ng, sizeof(int)), *at = (int *)calloc((size_t)ng, sizeof(int));
    if (!vtx || !idx || !cnt || !at) { free(vtx); free(idx); free(cnt); free(at); return NULL; }
    for (int v = 0; v < m->nv; v++) {
        float *o = vtx + (size_t)v * 12;
        memcpy(o, m->pos + v * 3, 3 * sizeof(float));
        memcpy(o + 3, m->nrm + v * 3, 3 * sizeof(float));
        memcpy(o + 6, m->uv + v * 2, 2 * sizeof(float));
    }
    gpu_tangents(m, vtx);
    /* triangles grouped by slot, in their own order within a slot (a slot
     * outside the mesh's list draws with no material, as on the processor) */
    for (int t = 0; t < m->nt; t++) {
        int sl = m->triSlot[t];
        cnt[(sl >= 0 && sl < m->nslots) ? sl : m->nslots]++;
    }
    int nGroups = 0;
    for (int k = 0, run = 0; k < ng; k++) { at[k] = run; run += cnt[k]; if (cnt[k]) nGroups++; }
    g->groupSlot = (int *)malloc((size_t)(nGroups ? nGroups : 1) * sizeof(int));
    g->groupStart = (int *)malloc((size_t)(nGroups ? nGroups : 1) * sizeof(int));
    g->groupCount = (int *)malloc((size_t)(nGroups ? nGroups : 1) * sizeof(int));
    if (!g->groupSlot || !g->groupStart || !g->groupCount) {
        free(vtx); free(idx); free(cnt); free(at); gpu_mesh_clear(g); return NULL;
    }
    for (int k = 0, n = 0; k < ng; k++) if (cnt[k]) {
        g->groupSlot[n] = k < m->nslots ? k : -1;
        g->groupStart[n] = at[k] * 3;
        g->groupCount[n] = cnt[k] * 3;
        n++;
    }
    g->nGroups = nGroups;
    for (int t = 0; t < m->nt; t++) {
        int sl = m->triSlot[t];
        int k = (sl >= 0 && sl < m->nslots) ? sl : m->nslots;
        uint32_t *o = idx + (size_t)at[k]++ * 3;
        o[0] = (uint32_t)m->tri[t * 3]; o[1] = (uint32_t)m->tri[t * 3 + 1]; o[2] = (uint32_t)m->tri[t * 3 + 2];
    }
    free(cnt); free(at);
    gl.GenVertexArrays(1, &g->vao);
    gl.GenBuffers(1, &g->vbo);
    gl.GenBuffers(1, &g->ibo);
    gl.BindVertexArray(g->vao);
    gl.BindBuffer(R3GL_ARRAY_BUFFER, g->vbo);
    gl.BufferData(R3GL_ARRAY_BUFFER, (r3GLsizeiptr)((size_t)m->nv * 12 * sizeof(float)), vtx, R3GL_STATIC_DRAW);
    gl.BindBuffer(R3GL_ELEMENT_ARRAY_BUFFER, g->ibo);
    gl.BufferData(R3GL_ELEMENT_ARRAY_BUFFER, (r3GLsizeiptr)((size_t)m->nt * 3 * sizeof(uint32_t)), idx,
                  R3GL_STATIC_DRAW);
    const r3GLsizei stride = 12 * sizeof(float);
    gl.EnableVertexAttribArray(0);
    gl.VertexAttribPointer(0, 3, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)0);
    gl.EnableVertexAttribArray(1);
    gl.VertexAttribPointer(1, 3, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)(3 * sizeof(float)));
    gl.EnableVertexAttribArray(2);
    gl.VertexAttribPointer(2, 2, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)(6 * sizeof(float)));
    gl.EnableVertexAttribArray(3);
    gl.VertexAttribPointer(3, 4, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)(8 * sizeof(float)));
    gl.BindVertexArray(0);
    free(vtx); free(idx);
    g->handle = h;
    g->version = m->version;
    return g;
}

/* The GPU's copy of a texture, made the first time and given the
 * texture's smooth and repeat settings each time it is used. A picture
 * larger than the card takes is halved until it fits. Smooth textures are
 * mipmapped (and filtered across angles where the card can): the GPU's
 * one difference from the processor's sampling, and the reason a far
 * floor does not shimmer. */
static r3GLuint gpu_texture(int h)
{
    Texture *t = textures_get(h);
    if (!t) return 0;
    int i = (h & R3X_H_SLOT_MASK) - 1;
    if (i < 0 || !gpu_grow((void **)&s_gt, &s_gtCap, i + 1, sizeof(GpuTex))) return 0;
    GpuTex *g = &s_gt[i];
    if (g->handle != h || !g->tex) {
        gpu_tex_clear(g);
        int w = t->w, hh = t->h;
        unsigned char *rgba = (unsigned char *)malloc((size_t)w * (size_t)hh * 4);
        if (!rgba) return 0;
        for (size_t k = 0, n = (size_t)w * (size_t)hh; k < n; k++) {
            uint32_t c = t->px[k];
            rgba[k * 4] = (unsigned char)(c >> 16); rgba[k * 4 + 1] = (unsigned char)(c >> 8);
            rgba[k * 4 + 2] = (unsigned char)c; rgba[k * 4 + 3] = (unsigned char)(c >> 24);
        }
        while (w > s_gpuMaxTex || hh > s_gpuMaxTex) {
            int nw = w > 1 ? w / 2 : 1, nh = hh > 1 ? hh / 2 : 1;
            for (int y = 0; y < nh; y++)
                for (int x = 0; x < nw; x++)
                    for (int c = 0; c < 4; c++) {
                        int x0 = x * 2, y0 = y * 2, x1 = x0 + 1 < w ? x0 + 1 : x0, y1 = y0 + 1 < hh ? y0 + 1 : y0;
                        unsigned s = rgba[((size_t)y0 * w + x0) * 4 + c] + rgba[((size_t)y0 * w + x1) * 4 + c] +
                                     rgba[((size_t)y1 * w + x0) * 4 + c] + rgba[((size_t)y1 * w + x1) * 4 + c];
                        rgba[((size_t)y * nw + x) * 4 + c] = (unsigned char)((s + 2) / 4);
                    }
            w = nw; hh = nh;
        }
        gl.GenTextures(1, &g->tex);
        gl.BindTexture(R3GL_TEXTURE_2D, g->tex);
        gl.PixelStorei(R3GL_UNPACK_ALIGNMENT, 1);
        gl.TexImage2D(R3GL_TEXTURE_2D, 0, R3GL_RGBA8, w, hh, 0, R3GL_RGBA, R3GL_UNSIGNED_BYTE, rgba);
        gl.GenerateMipmap(R3GL_TEXTURE_2D);
        free(rgba);
        g->handle = h;
        g->smooth = -1; g->repeat = -1;
    } else {
        gl.BindTexture(R3GL_TEXTURE_2D, g->tex);
    }
    if (g->smooth != t->smooth) {
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_MIN_FILTER, t->smooth ? R3GL_LINEAR_MIPMAP_LINEAR : R3GL_NEAREST);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_MAG_FILTER, t->smooth ? R3GL_LINEAR : R3GL_NEAREST);
        /* anisotropic filtering only for a smooth texture: a driver may
         * filter a nearest one linearly once it is on (llvmpipe does) */
        if (s_gpuMaxAniso > 1.0f)
            gl.TexParameterf(R3GL_TEXTURE_2D, R3GL_TEXTURE_MAX_ANISOTROPY,
                             t->smooth ? (s_gpuMaxAniso < 8.0f ? s_gpuMaxAniso : 8.0f) : 1.0f);
        g->smooth = t->smooth;
    }
    if (g->repeat != t->repeat) {
        r3GLint wrap = t->repeat ? R3GL_REPEAT : R3GL_CLAMP_TO_EDGE;
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_WRAP_S, wrap);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_WRAP_T, wrap);
        g->repeat = t->repeat;
    }
    return g->tex;
}

/* A 1 x 1 white texture bound where a material has none (a sampler must
 * always have something), and the shadow map's stand-in. */
static r3GLuint s_white = 0, s_noShadow = 0;

static void gpu_fallback_textures(void)
{
    if (!s_white) {
        static const unsigned char px[4] = { 255, 255, 255, 255 };
        gl.GenTextures(1, &s_white);
        gl.BindTexture(R3GL_TEXTURE_2D, s_white);
        gl.PixelStorei(R3GL_UNPACK_ALIGNMENT, 1);
        gl.TexImage2D(R3GL_TEXTURE_2D, 0, R3GL_RGBA8, 1, 1, 0, R3GL_RGBA, R3GL_UNSIGNED_BYTE, px);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_MIN_FILTER, R3GL_NEAREST);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_MAG_FILTER, R3GL_NEAREST);
    }
    if (!s_noShadow) {
        static const uint32_t far1 = 0xFFFFFFFFu;
        gl.GenTextures(1, &s_noShadow);
        gl.BindTexture(R3GL_TEXTURE_2D, s_noShadow);
        gl.TexImage2D(R3GL_TEXTURE_2D, 0, R3GL_DEPTH_COMPONENT24, 1, 1, 0, R3GL_DEPTH_COMPONENT,
                      R3GL_UNSIGNED_INT, &far1);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_MIN_FILTER, R3GL_NEAREST);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_MAG_FILTER, R3GL_NEAREST);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_COMPARE_MODE, R3GL_COMPARE_REF_TO_TEXTURE);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_COMPARE_FUNC, R3GL_LEQUAL);
    }
}

/* A test picture, drawn when the GPU is brought up, the way gpu_render
 * draws a scene: the projection turned top to bottom, so a face the scene
 * calls front is clockwise on screen and FrontFace(CW) says so (a mirrored
 * node's, counter-clockwise and FrontFace(CCW)); back faces culled; a
 * depth buffer tested LESS; s_white on units 0 and 1 and s_noShadow on
 * unit 2; the lights sent with the count drawn. An 8 x 8 square, its front
 * to the eye, is lit by four lights, one colour channel each (red straight
 * on, green from a lamp in front, everything from behind, blue at 60
 * degrees), with four more beyond the count, and two pixels are checked
 * against the same sums done here. It is drawn as it is and mirrored.
 *
 * A driver whose gl_FrontFacing says front where it culls as back lights
 * every face from behind: the Android 5.0 emulator's (OpenGL ES 3.0,
 * SwiftShader 4.0.0.1) drew every scene lit by ambient light alone, 9 of
 * the smoke test's checks failing (release run 46533728764, 2026-11-30),
 * and turning gl_FrontFacing over in the shader here gave the same nine
 * failures with the same numbers. So a picture that comes out wrong is
 * drawn again with gl_FrontFacing turned over (uFacingFlip); if that one
 * is right, every face drawn that way is turned over from then on. A
 * driver that draws it wrong either way is refused, and the processor
 * draws. */
enum { CANARY_W = 8 };

/* the canary's picture, drawn into the bound framebuffer and read back */
static void gpu_canary_draw(int mirrored, int flip, int lights, unsigned char *px)
{
    static const float ident4[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    static const float mirror4[16] = { -1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    static const float flipY[16] = { 1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    static const float ident3[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    static const float mirror3[9] = { -1, 0, 0, 0, 1, 0, 0, 0, 1 };
    /* A: the direction the light travels (w 0) or a lamp's place (w 1);
     * B: colour, and a lamp's range (0: fading as 1 / (1 + d^2)) */
    static const float LA[32] = {
        0, 0, -1, 0,                /* red, straight on: n.l 1 */
        0, 0, 1, 1,                 /* green, a lamp 1 in front of the middle */
        0, 0, 1, 0,                 /* everything, from behind: adds nothing */
        -0.8660254f, 0, -0.5f, 0,   /* blue, 60 degrees off: n.l 0.5 */
        0, 0, -1, 0, 0, 0, -1, 0, 0, 0, -1, 0, 0, 0, -1, 0,   /* beyond the count */
    };
    static const float LB[32] = {
        0.2f, 0, 0, 0,
        0, 0.4f, 0, 0,
        0.5f, 0.5f, 0.5f, 0,
        0, 0, 0.4f, 0,
        0.3f, 0.3f, 0.3f, 0, 0.3f, 0.3f, 0.3f, 0, 0.3f, 0.3f, 0.3f, 0, 0.3f, 0.3f, 0.3f, 0,
    };
    gl.Viewport(0, 0, CANARY_W, CANARY_W);
    gl.Disable(R3GL_BLEND);
    gl.Disable(R3GL_SCISSOR_TEST);
    gl.Enable(R3GL_DEPTH_TEST);
    gl.DepthFunc(R3GL_LESS);
    gl.Enable(R3GL_CULL_FACE);
    gl.CullFace(R3GL_BACK);
    gl.FrontFace(mirrored ? R3GL_CCW : R3GL_CW);
    gl.ClearColor(0.0f, 1.0f, 1.0f, 1.0f);
    gl.Clear(R3GL_COLOR_BUFFER_BIT | R3GL_DEPTH_BUFFER_BIT);
    gl.UseProgram(s_prog);
    gl.ActiveTexture(R3GL_TEXTURE0);
    gl.BindTexture(R3GL_TEXTURE_2D, s_white);
    gl.ActiveTexture(R3GL_TEXTURE0 + 1);
    gl.BindTexture(R3GL_TEXTURE_2D, s_white);
    gl.ActiveTexture(R3GL_TEXTURE0 + 2);
    gl.BindTexture(R3GL_TEXTURE_2D, s_noShadow);
    gl.ActiveTexture(R3GL_TEXTURE0);
    gl.UniformMatrix4fv(s_u[U_MODEL], 1, R3GL_FALSE, mirrored ? mirror4 : ident4);
    gl.UniformMatrix3fv(s_u[U_NORMALMAT], 1, R3GL_FALSE, mirrored ? mirror3 : ident3);
    gl.UniformMatrix4fv(s_u[U_VIEWPROJ], 1, R3GL_FALSE, flipY);
    gl.Uniform3f(s_u[U_EYE], 0.0f, 0.0f, 5.0f);
    gl.Uniform3f(s_u[U_FWD], 0.0f, 0.0f, -1.0f);
    gl.Uniform3f(s_u[U_KD], 1.0f, 1.0f, 1.0f);
    gl.Uniform3f(s_u[U_KE], 0.0f, 0.0f, 0.0f);
    gl.Uniform1f(s_u[U_KS], 0.0f);
    gl.Uniform1f(s_u[U_SHIN], 32.0f);
    gl.Uniform1i(s_u[U_UNLIT], 0);
    gl.Uniform1i(s_u[U_FLAT], 0);
    gl.Uniform1i(s_u[U_CUTOUT], 0);
    gl.Uniform1i(s_u[U_HASTEX], 0);
    gl.Uniform1i(s_u[U_HASNRM], 0);
    gl.Uniform1f(s_u[U_MIRROR], mirrored ? -1.0f : 1.0f);
    gl.Uniform1i(s_u[U_FACINGFLIP], flip);
    gl.Uniform3f(s_u[U_AMBIENT], 0.1f, 0.1f, 0.1f);
    /* all eight, then the count drawn, as gpu_render sends them */
    gl.Uniform4fv(s_u[U_LIGHTA], 8, LA);
    gl.Uniform4fv(s_u[U_LIGHTB], 8, LB);
    gl.Uniform1i(s_u[U_NUMLIGHTS], lights);
    gl.Uniform4fv(s_u[U_LIGHTA], lights, LA);
    gl.Uniform4fv(s_u[U_LIGHTB], lights, LB);
    gl.Uniform1i(s_u[U_SHADOWLIGHT], -1);
    gl.Uniform1i(s_u[U_FOGON], 0);
    gl.DrawElements(R3GL_TRIANGLES, 6, R3GL_UNSIGNED_INT, (const void *)0);
    memset(px, 0, (size_t)CANARY_W * CANARY_W * 4);
    gl.PixelStorei(R3GL_PACK_ALIGNMENT, 1);
    gl.ReadPixels(0, 0, CANARY_W, CANARY_W, R3GL_RGBA, R3GL_UNSIGNED_BYTE, px);
    gl.UseProgram(0);
}

/* 1 if the canary's picture is right; else 0, and why in s_gpuWhy. Two
 * pixels: one by the middle (4,4) and a corner (0,0); the square fills
 * the picture, so a pixel is at (p + 0.5) / 4 - 1 each way (turned over
 * top to bottom, and mirrored, neither of which a sum here can see). Only
 * the lamp's share differs between them. */
static int gpu_canary_right(const unsigned char *px, int mirrored)
{
    static const int at[2][2] = { { 4, 4 }, { 0, 0 } };
    for (int k = 0; k < 2; k++) {
        double x = (at[k][0] + 0.5) / 4.0 - 1.0, y = (at[k][1] + 0.5) / 4.0 - 1.0;
        double d2 = x * x + y * y + 1.0, dist = sqrt(d2);
        double want[3] = { 0.1 + 0.2, 0.1 + 0.4 * (1.0 / dist) / (1.0 + d2), 0.1 + 0.4 * 0.5 };
        /* the shader writes 0,R,G,B, so the red is the second byte */
        const unsigned char *p = px + ((size_t)at[k][1] * CANARY_W + (size_t)at[k][0]) * 4;
        for (int c = 0; c < 3; c++) {
            if (fabs(p[c + 1] - want[c] * 255.0) > 4.0) {
                snprintf(s_gpuWhy, sizeof s_gpuWhy,
                         "render3dxt: the GPU drew its test picture%s wrong (%d,%d,%d at %d,%d; wanted "
                         "%.0f,%.0f,%.0f), so the processor draws", mirrored ? " mirrored" : "",
                         p[1], p[2], p[3], at[k][0], at[k][1], want[0] * 255.0, want[1] * 255.0,
                         want[2] * 255.0);
                return 0;
            }
        }
    }
    return 1;
}

static void gpu_send_view(const CamFrame *cam, double aspect, double nearZ, double farZ);

/* The test picture's second part: a floor seen from just above its near
 * edge, as the smoke test's fog picture sees it (the camera at 0,1.5,5
 * looking at 0,0,-5, 50 degrees, an 80 x 80 picture, r3x_mesh_plane(5, 5)
 * with its two triangles), drawn unlit and white through gpu_send_view, so
 * the only question is which pixels it covers. The near triangle's two
 * corners are a fifth of a metre in front of the eye and some 48 picture
 * widths to either side of it.
 *
 * Why: on the macOS runner's Apple Software Renderer (OpenGL 4.1
 * APPLE-21.1.1) that triangle was left out, fog or no fog, while the far
 * one beside it, every other GPU picture of the smoke test and the parity
 * scene (mean difference 0.00) were right (native lane run 46546654750,
 * 2026-12-01: the column read 251,15,251 and 255,106,255 on the far
 * triangle and the background from the near one down; the run before it
 * the same). llvmpipe, softpipe and both SwiftShaders draw it. A driver
 * that leaves out part of a triangle draws a scene's ground with holes, so
 * it is refused; and the floor is drawn again with culling off, so that
 * the refusal says whether that drew it (a lead for working round such a
 * driver, not a cure). On the next run (native lane run 46564695438) that
 * driver drew this floor right, and then every smoke picture, the fog
 * floor included: whatever made it drop the triangle in a scene did not
 * happen once this picture had been drawn first. Why is not known; the
 * check stays, as the guard it was written to be. */
enum { FLOOR_W = 80 };

static void gpu_canary_floor_draw(int cull, int oneTriangle, unsigned char *px)
{
    static const float ident4[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    static const float ident3[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    Scene sc;
    memset(&sc, 0, sizeof sc);
    sc.eye[1] = 1.5; sc.eye[2] = 5; sc.target[2] = -5; sc.fov = 50;
    CamFrame cam;
    cam_frame(&sc, &cam);
    /* gpu_render's far plane for this floor: the far side of its bounding
     * sphere (radius 5 root 2, about the origin), and a little more */
    double vz = -(cam.eye[0] * cam.f[0] + cam.eye[1] * cam.f[1] + cam.eye[2] * cam.f[2]);
    double farZ = (vz + sqrt(50.0)) * 1.01 + 1.0;
    gl.Viewport(0, 0, FLOOR_W, FLOOR_W);
    gl.Disable(R3GL_BLEND);
    gl.Disable(R3GL_SCISSOR_TEST);
    gl.Enable(R3GL_DEPTH_TEST);
    gl.DepthFunc(R3GL_LESS);
    if (cull) gl.Enable(R3GL_CULL_FACE);
    else gl.Disable(R3GL_CULL_FACE);
    gl.CullFace(R3GL_BACK);
    gl.FrontFace(R3GL_CW);
    gl.ClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    gl.Clear(R3GL_COLOR_BUFFER_BIT | R3GL_DEPTH_BUFFER_BIT);
    gl.UseProgram(s_prog);
    gpu_send_view(&cam, 1.0, R3X_DEFAULT_NEAR, farZ);
    gl.UniformMatrix4fv(s_u[U_MODEL], 1, R3GL_FALSE, ident4);
    gl.UniformMatrix3fv(s_u[U_NORMALMAT], 1, R3GL_FALSE, ident3);
    gl.Uniform3f(s_u[U_KD], 1.0f, 1.0f, 1.0f);
    gl.Uniform3f(s_u[U_KE], 0.0f, 0.0f, 0.0f);
    gl.Uniform1i(s_u[U_UNLIT], 1);
    gl.Uniform1i(s_u[U_CUTOUT], 0);
    gl.Uniform1i(s_u[U_HASTEX], 0);
    gl.Uniform1i(s_u[U_HASNRM], 0);
    gl.Uniform1f(s_u[U_MIRROR], 1.0f);
    gl.Uniform1i(s_u[U_FACINGFLIP], 0);
    gl.Uniform1i(s_u[U_NUMLIGHTS], 0);
    gl.Uniform1i(s_u[U_SHADOWLIGHT], -1);
    gl.Uniform1i(s_u[U_FOGON], 0);
    /* the near triangle is the first, as r3x_mesh_plane makes them */
    if (oneTriangle) gl.DrawElements(R3GL_TRIANGLES, 3, R3GL_UNSIGNED_INT, (const void *)(3 * sizeof(uint32_t)));
    else gl.DrawElements(R3GL_TRIANGLES, 6, R3GL_UNSIGNED_INT, (const void *)0);
    memset(px, 0, (size_t)FLOOR_W * FLOOR_W * 4);
    gl.PixelStorei(R3GL_PACK_ALIGNMENT, 1);
    gl.ReadPixels(0, 0, FLOOR_W, FLOOR_W, R3GL_RGBA, R3GL_UNSIGNED_BYTE, px);
    gl.UseProgram(0);
}

/* The pixel of column 40 (from the top) where the floor is wrong, or -1:
 * rows 46 (the far triangle), 62 and 78 (the near one) white, row 20 (the
 * sky) not drawn. */
static int gpu_canary_floor_wrong(const unsigned char *px)
{
    static const int rows[4] = { 46, 62, 78, 20 };
    for (int k = 0; k < 4; k++) {
        const unsigned char *p = px + ((size_t)rows[k] * FLOOR_W + 40) * 4;
        int want = k < 3 ? 255 : 0;
        for (int c = 1; c < 4; c++)
            if (abs((int)p[c] - want) > 4) return rows[k];
    }
    return -1;
}

/* 1 if the floor is drawn right; else 0, and why in s_gpuWhy */
static int gpu_canary_floor(int oneTriangle)
{
    static const float plane[4 * 12] = {
        -5, 0, -5,  0, 1, 0,  0, 0,  1, 0, 0, 1,
         5, 0, -5,  0, 1, 0,  1, 0,  1, 0, 0, 1,
         5, 0,  5,  0, 1, 0,  1, 1,  1, 0, 0, 1,
        -5, 0,  5,  0, 1, 0,  0, 1,  1, 0, 0, 1,
    };
    static const uint32_t tri[6] = { 0, 3, 2, 0, 2, 1 };
    static unsigned char px[FLOOR_W * FLOOR_W * 4];
    r3GLuint fbo = 0, rb = 0, db = 0, vao = 0, vbo = 0, ibo = 0;
    int ok = 0;
    gl.GenFramebuffers(1, &fbo);
    gl.GenRenderbuffers(1, &rb);
    gl.BindRenderbuffer(R3GL_RENDERBUFFER, rb);
    gl.RenderbufferStorage(R3GL_RENDERBUFFER, R3GL_RGBA8, FLOOR_W, FLOOR_W);
    gl.GenRenderbuffers(1, &db);
    gl.BindRenderbuffer(R3GL_RENDERBUFFER, db);
    gl.RenderbufferStorage(R3GL_RENDERBUFFER, R3GL_DEPTH_COMPONENT24, FLOOR_W, FLOOR_W);
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, fbo);
    gl.FramebufferRenderbuffer(R3GL_FRAMEBUFFER, R3GL_COLOR_ATTACHMENT0, R3GL_RENDERBUFFER, rb);
    gl.FramebufferRenderbuffer(R3GL_FRAMEBUFFER, R3GL_DEPTH_ATTACHMENT, R3GL_RENDERBUFFER, db);
    if (gl.CheckFramebufferStatus(R3GL_FRAMEBUFFER) != R3GL_FRAMEBUFFER_COMPLETE) {
        gpu_why("the GPU could not draw its test picture");
    } else {
        gl.GenVertexArrays(1, &vao);
        gl.GenBuffers(1, &vbo);
        gl.GenBuffers(1, &ibo);
        gl.BindVertexArray(vao);
        gl.BindBuffer(R3GL_ARRAY_BUFFER, vbo);
        gl.BufferData(R3GL_ARRAY_BUFFER, (r3GLsizeiptr)sizeof plane, plane, R3GL_STATIC_DRAW);
        gl.BindBuffer(R3GL_ELEMENT_ARRAY_BUFFER, ibo);
        gl.BufferData(R3GL_ELEMENT_ARRAY_BUFFER, (r3GLsizeiptr)sizeof tri, tri, R3GL_STATIC_DRAW);
        const r3GLsizei stride = 12 * sizeof(float);
        gl.EnableVertexAttribArray(0);
        gl.VertexAttribPointer(0, 3, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)0);
        gl.EnableVertexAttribArray(1);
        gl.VertexAttribPointer(1, 3, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)(3 * sizeof(float)));
        gl.EnableVertexAttribArray(2);
        gl.VertexAttribPointer(2, 2, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)(6 * sizeof(float)));
        gl.EnableVertexAttribArray(3);
        gl.VertexAttribPointer(3, 4, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)(8 * sizeof(float)));
        gpu_canary_floor_draw(1, oneTriangle, px);
        int row = gpu_canary_floor_wrong(px);
        if (row < 0) {
            ok = 1;
        } else {
            const unsigned char *p = px + ((size_t)row * FLOOR_W + 40) * 4;
            int got[3] = { p[1], p[2], p[3] };
            gpu_canary_floor_draw(0, oneTriangle, px);
            int unculled = gpu_canary_floor_wrong(px);
            snprintf(s_gpuWhy, sizeof s_gpuWhy,
                     "render3dxt: the GPU drew its test picture's floor wrong (%d,%d,%d at 40,%d; wanted "
                     "%s; with culling off it was %s), so the processor draws", got[0], got[1], got[2], row,
                     row == 20 ? "0,0,0" : "255,255,255", unculled < 0 ? "right" : "wrong too");
        }
        gl.BindVertexArray(0);
        gl.Disable(R3GL_CULL_FACE);
        gl.FrontFace(R3GL_CCW);
    }
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, 0);
    gl.BindRenderbuffer(R3GL_RENDERBUFFER, 0);
    if (ibo) gl.DeleteBuffers(1, &ibo);
    if (vbo) gl.DeleteBuffers(1, &vbo);
    if (vao) gl.DeleteVertexArrays(1, &vao);
    gl.DeleteRenderbuffers(1, &db);
    gl.DeleteRenderbuffers(1, &rb);
    gl.DeleteFramebuffers(1, &fbo);
    return ok;
}

static int gpu_canary(void)
{
    static const float quad[4 * 12] = {
        -1, -1, 0,  0, 0, 1,  0, 0,  1, 0, 0, 1,
         1, -1, 0,  0, 0, 1,  1, 0,  1, 0, 0, 1,
         1,  1, 0,  0, 0, 1,  1, 1,  1, 0, 0, 1,
        -1,  1, 0,  0, 0, 1,  0, 1,  1, 0, 0, 1,
    };
    static const uint32_t tri[6] = { 0, 1, 2, 0, 2, 3 };
    r3GLuint fbo = 0, rb = 0, db = 0, vao = 0, vbo = 0, ibo = 0;
    unsigned char px[CANARY_W * CANARY_W * 4];
    int ok = 0, drawn = 0, lights = 4, oneTriangle = 0;
    char why[sizeof s_gpuWhy];
    why[0] = 0;
#if !defined(__EMSCRIPTEN__)
    /* render3dxt's own tests (ctest's smoke_canary and
     * smoke_canary_floor) draw the picture with the blue light left out,
     * as a driver that loses one would, or the floor's near triangle, as
     * the Apple Software Renderer did, and check that the GPU is refused:
     * a check never seen to fail proves nothing */
    {
        /* the test sets it in its own process, and a Windows library with
         * its own C runtime keeps its own copy of the environment, made
         * when it loaded: gpu_env asks the system there */
        char t[16];
        gpu_env("RENDER3DXT_GPU_CANARY", t, sizeof t);
        if (strcmp(t, "drop-a-light") == 0) lights = 3;
        if (strcmp(t, "drop-a-triangle") == 0) oneTriangle = 1;
        if (strcmp(t, "fail-a-readback") == 0) s_testFailReadback = 1;
    }
#endif
    gpu_fallback_textures();
    gl.GenFramebuffers(1, &fbo);
    gl.GenRenderbuffers(1, &rb);
    gl.BindRenderbuffer(R3GL_RENDERBUFFER, rb);
    gl.RenderbufferStorage(R3GL_RENDERBUFFER, R3GL_RGBA8, CANARY_W, CANARY_W);
    gl.GenRenderbuffers(1, &db);
    gl.BindRenderbuffer(R3GL_RENDERBUFFER, db);
    gl.RenderbufferStorage(R3GL_RENDERBUFFER, R3GL_DEPTH_COMPONENT24, CANARY_W, CANARY_W);
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, fbo);
    gl.FramebufferRenderbuffer(R3GL_FRAMEBUFFER, R3GL_COLOR_ATTACHMENT0, R3GL_RENDERBUFFER, rb);
    gl.FramebufferRenderbuffer(R3GL_FRAMEBUFFER, R3GL_DEPTH_ATTACHMENT, R3GL_RENDERBUFFER, db);
    if (gl.CheckFramebufferStatus(R3GL_FRAMEBUFFER) == R3GL_FRAMEBUFFER_COMPLETE) {
        drawn = 1;
        gl.GenVertexArrays(1, &vao);
        gl.GenBuffers(1, &vbo);
        gl.GenBuffers(1, &ibo);
        gl.BindVertexArray(vao);
        gl.BindBuffer(R3GL_ARRAY_BUFFER, vbo);
        gl.BufferData(R3GL_ARRAY_BUFFER, (r3GLsizeiptr)sizeof quad, quad, R3GL_STATIC_DRAW);
        gl.BindBuffer(R3GL_ELEMENT_ARRAY_BUFFER, ibo);
        gl.BufferData(R3GL_ELEMENT_ARRAY_BUFFER, (r3GLsizeiptr)sizeof tri, tri, R3GL_STATIC_DRAW);
        const r3GLsizei stride = 12 * sizeof(float);
        gl.EnableVertexAttribArray(0);
        gl.VertexAttribPointer(0, 3, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)0);
        gl.EnableVertexAttribArray(1);
        gl.VertexAttribPointer(1, 3, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)(3 * sizeof(float)));
        gl.EnableVertexAttribArray(2);
        gl.VertexAttribPointer(2, 2, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)(6 * sizeof(float)));
        gl.EnableVertexAttribArray(3);
        gl.VertexAttribPointer(3, 4, R3GL_FLOAT, R3GL_FALSE, stride, (const void *)(8 * sizeof(float)));
        ok = 1;
        for (int mirrored = 0; mirrored < 2 && ok; mirrored++) {
            gpu_canary_draw(mirrored, 0, lights, px);
            if (gpu_canary_right(px, mirrored)) {
                s_facingFlip[mirrored] = 0;
                continue;
            }
            /* wrong: once more with gl_FrontFacing turned over, keeping the
             * first picture's numbers for the refusal */
            snprintf(why, sizeof why, "%s", s_gpuWhy);
            gpu_canary_draw(mirrored, 1, lights, px);
            if (gpu_canary_right(px, mirrored)) {
                s_facingFlip[mirrored] = 1;
                continue;
            }
            snprintf(s_gpuWhy, sizeof s_gpuWhy, "%s", why);
            ok = 0;
        }
        gl.BindVertexArray(0);
        gl.Disable(R3GL_CULL_FACE);
        gl.FrontFace(R3GL_CCW);
    }
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, 0);
    gl.BindRenderbuffer(R3GL_RENDERBUFFER, 0);
    if (ibo) gl.DeleteBuffers(1, &ibo);
    if (vbo) gl.DeleteBuffers(1, &vbo);
    if (vao) gl.DeleteVertexArrays(1, &vao);
    gl.DeleteRenderbuffers(1, &db);
    gl.DeleteRenderbuffers(1, &rb);
    gl.DeleteFramebuffers(1, &fbo);
    if (!drawn) {
        gpu_why("the GPU could not draw its test picture");
        return 0;
    }
    /* and the floor, whose pixels no facing touches (it is unlit) */
    if (ok) ok = gpu_canary_floor(oneTriangle);
    if (!ok) s_facingFlip[0] = s_facingFlip[1] = 0;
    return ok;
}

/* ================================================================== */
/* Where the picture is drawn: a framebuffer as large as the largest   */
/* picture asked for so far (multisampled when supersampling is on),   */
/* a plain one it is resolved into, and the shadow map.                */
/* ================================================================== */
typedef struct GpuTargets {
    int w, h, samples, glow;
    r3GLuint fbo, color, depth;     /* drawn into */
    r3GLuint gcolor;                /* and what spreads as bloom, when glow */
    r3GLuint rfbo, rcolor;          /* resolved into, when samples > 1 */
} GpuTargets;
static GpuTargets s_tg;

#define R3X_SHADOW_SIZE 2048
static r3GLuint s_shadowFbo = 0, s_shadowTex = 0;
static int s_shadowSize = 0;

static void gpu_targets_free(void)
{
    if (s_tg.fbo) gl.DeleteFramebuffers(1, &s_tg.fbo);
    if (s_tg.rfbo) gl.DeleteFramebuffers(1, &s_tg.rfbo);
    r3GLuint rb[4] = { s_tg.color, s_tg.depth, s_tg.rcolor, s_tg.gcolor };
    for (int i = 0; i < 4; i++) if (rb[i]) gl.DeleteRenderbuffers(1, &rb[i]);
    memset(&s_tg, 0, sizeof s_tg);
}

/* glow: with a second colour buffer beside the picture, for bloom */
static int gpu_targets(int w, int h, int samples, int glow)
{
    if (s_tg.fbo && s_tg.w >= w && s_tg.h >= h && s_tg.samples == samples && (s_tg.glow || !glow)) return 1;
    int nw = w > s_tg.w ? w : s_tg.w, nh = h > s_tg.h ? h : s_tg.h;
    if (s_tg.samples != samples) { nw = w; nh = h; }
    gpu_targets_free();
    gl.GenFramebuffers(1, &s_tg.fbo);
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, s_tg.fbo);
    gl.GenRenderbuffers(1, &s_tg.color);
    gl.BindRenderbuffer(R3GL_RENDERBUFFER, s_tg.color);
    if (samples > 1) gl.RenderbufferStorageMultisample(R3GL_RENDERBUFFER, samples, R3GL_RGBA8, nw, nh);
    else gl.RenderbufferStorage(R3GL_RENDERBUFFER, R3GL_RGBA8, nw, nh);
    gl.FramebufferRenderbuffer(R3GL_FRAMEBUFFER, R3GL_COLOR_ATTACHMENT0, R3GL_RENDERBUFFER, s_tg.color);
    gl.GenRenderbuffers(1, &s_tg.depth);
    gl.BindRenderbuffer(R3GL_RENDERBUFFER, s_tg.depth);
    if (samples > 1) gl.RenderbufferStorageMultisample(R3GL_RENDERBUFFER, samples, R3GL_DEPTH_COMPONENT24, nw, nh);
    else gl.RenderbufferStorage(R3GL_RENDERBUFFER, R3GL_DEPTH_COMPONENT24, nw, nh);
    gl.FramebufferRenderbuffer(R3GL_FRAMEBUFFER, R3GL_DEPTH_ATTACHMENT, R3GL_RENDERBUFFER, s_tg.depth);
    if (glow) {
        gl.GenRenderbuffers(1, &s_tg.gcolor);
        gl.BindRenderbuffer(R3GL_RENDERBUFFER, s_tg.gcolor);
        if (samples > 1) gl.RenderbufferStorageMultisample(R3GL_RENDERBUFFER, samples, R3GL_RGBA8, nw, nh);
        else gl.RenderbufferStorage(R3GL_RENDERBUFFER, R3GL_RGBA8, nw, nh);
        gl.FramebufferRenderbuffer(R3GL_FRAMEBUFFER, R3GL_COLOR_ATTACHMENT1, R3GL_RENDERBUFFER, s_tg.gcolor);
    }
    int ok = gl.CheckFramebufferStatus(R3GL_FRAMEBUFFER) == R3GL_FRAMEBUFFER_COMPLETE;
    if (ok && samples > 1) {
        gl.GenFramebuffers(1, &s_tg.rfbo);
        gl.BindFramebuffer(R3GL_FRAMEBUFFER, s_tg.rfbo);
        gl.GenRenderbuffers(1, &s_tg.rcolor);
        gl.BindRenderbuffer(R3GL_RENDERBUFFER, s_tg.rcolor);
        gl.RenderbufferStorage(R3GL_RENDERBUFFER, R3GL_RGBA8, nw, nh);
        gl.FramebufferRenderbuffer(R3GL_FRAMEBUFFER, R3GL_COLOR_ATTACHMENT0, R3GL_RENDERBUFFER, s_tg.rcolor);
        ok = gl.CheckFramebufferStatus(R3GL_FRAMEBUFFER) == R3GL_FRAMEBUFFER_COMPLETE;
    }
    gl.BindRenderbuffer(R3GL_RENDERBUFFER, 0);
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, 0);
    if (!ok) { gpu_targets_free(); return 0; }
    s_tg.w = nw; s_tg.h = nh; s_tg.samples = samples; s_tg.glow = glow;
    return 1;
}

/* ================================================================== */
/* Bloom (r3x_scene_set_bloom): the glow the scene's shader wrote      */
/* beside the picture, resolved, taken down a chain of half-size       */
/* levels and back up, each level blurring it twice as wide, and added */
/* onto the resolved picture. Eight-bit levels, as every target here   */
/* is: OpenGL ES 3.0 and WebGL 2 promise no floating-point one.        */
/* ================================================================== */
#define R3X_BLOOM_LEVELS 8
typedef struct GpuBloom {
    int w, h, n;                    /* the picture's size; levels below it */
    r3GLuint tex[R3X_BLOOM_LEVELS + 1], fbo[R3X_BLOOM_LEVELS + 1];   /* [k] is w >> k by h >> k */
} GpuBloom;
static GpuBloom s_bl;
static int s_bloomState = 0;        /* 0 untried, 1 ready, -1 its shaders failed */
static r3GLuint s_downProg = 0, s_upProg = 0, s_postVao = 0;
static r3GLint s_downTexel = -1, s_upTexel = -1, s_upGain = -1;

/* 1 if bloom can be drawn, making its shaders the first time. A driver
 * that will not build them draws every picture without bloom: bloom is
 * an extra, never a reason to leave the GPU. */
static int gpu_bloom_ready(void)
{
    if (s_bloomState == 0) {
        char keep[sizeof s_gpuWhy];
        memcpy(keep, s_gpuWhy, sizeof keep);
        s_downProg = gpu_program(k_vs_post, k_fs_down, 1);
        s_upProg = s_downProg ? gpu_program(k_vs_post, k_fs_up, 1) : 0;
        memcpy(s_gpuWhy, keep, sizeof keep);
        if (s_downProg && s_upProg) {
            s_downTexel = gl.GetUniformLocation(s_downProg, "uTexel");
            s_upTexel = gl.GetUniformLocation(s_upProg, "uTexel");
            s_upGain = gl.GetUniformLocation(s_upProg, "uGain");
            gl.UseProgram(s_downProg);
            gl.Uniform1i(gl.GetUniformLocation(s_downProg, "uSrc"), 0);
            gl.UseProgram(s_upProg);
            gl.Uniform1i(gl.GetUniformLocation(s_upProg, "uSrc"), 0);
            gl.UseProgram(0);
            /* a core profile draws nothing with no vertex array bound */
            if (!s_postVao) gl.GenVertexArrays(1, &s_postVao);
            s_bloomState = 1;
        } else {
            if (s_downProg) gl.DeleteProgram(s_downProg);
            s_downProg = 0;
            s_bloomState = -1;
        }
    }
    return s_bloomState > 0;
}

static void gpu_bloom_free(void)
{
    for (int k = 0; k <= R3X_BLOOM_LEVELS; k++) {
        if (s_bl.fbo[k]) gl.DeleteFramebuffers(1, &s_bl.fbo[k]);
        if (s_bl.tex[k]) gl.DeleteTextures(1, &s_bl.tex[k]);
    }
    memset(&s_bl, 0, sizeof s_bl);
}

static int bloom_side(int side, int k) { side >>= k; return side < 1 ? 1 : side; }

static int gpu_bloom_targets(int w, int h, int n)
{
    if (s_bl.fbo[0] && s_bl.w == w && s_bl.h == h && s_bl.n == n) return 1;
    gpu_bloom_free();
    for (int k = 0; k <= n; k++) {
        gl.GenTextures(1, &s_bl.tex[k]);
        gl.BindTexture(R3GL_TEXTURE_2D, s_bl.tex[k]);
        gl.TexImage2D(R3GL_TEXTURE_2D, 0, R3GL_RGBA8, bloom_side(w, k), bloom_side(h, k), 0, R3GL_RGBA,
                      R3GL_UNSIGNED_BYTE, NULL);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_MIN_FILTER, R3GL_LINEAR);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_MAG_FILTER, R3GL_LINEAR);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_WRAP_S, R3GL_CLAMP_TO_EDGE);
        gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_WRAP_T, R3GL_CLAMP_TO_EDGE);
        gl.GenFramebuffers(1, &s_bl.fbo[k]);
        gl.BindFramebuffer(R3GL_FRAMEBUFFER, s_bl.fbo[k]);
        gl.FramebufferTexture2D(R3GL_FRAMEBUFFER, R3GL_COLOR_ATTACHMENT0, R3GL_TEXTURE_2D, s_bl.tex[k], 0);
        if (gl.CheckFramebufferStatus(R3GL_FRAMEBUFFER) != R3GL_FRAMEBUFFER_COMPLETE) {
            gl.BindFramebuffer(R3GL_FRAMEBUFFER, 0);
            gpu_bloom_free();
            return 0;
        }
    }
    gl.BindTexture(R3GL_TEXTURE_2D, 0);
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, 0);
    s_bl.w = w; s_bl.h = h; s_bl.n = n;
    return 1;
}

/* How many half-size levels reach `spread` of the picture's height: each
 * level's tent reaches about two of its pixels, 2^(k+1) of the picture's,
 * and none is smaller than 2 x 2. 0: the picture is too small to bloom. */
static int gpu_bloom_levels(int w, int h, double spread)
{
    if (w < 8 || h < 8) return 0;
    double reach = spread * h;
    int n = 1;
    while (n < R3X_BLOOM_LEVELS && (double)(2 << n) < reach) n++;
    while (n > 1 && ((w >> n) < 2 || (h >> n) < 2)) n--;
    return n;
}

/* Adds the scene's bloom onto `picture` (bound to draw into after this). */
static void gpu_bloom(const Scene *s, int w, int h, r3GLuint picture)
{
    int n = gpu_bloom_levels(w, h, s->bloom[2]);
    if (n < 1 || !gpu_bloom_targets(w, h, n)) return;
    gl.Disable(R3GL_DEPTH_TEST);
    gl.Disable(R3GL_CULL_FACE);
    gl.Disable(R3GL_BLEND);
    /* the glow, resolved at the picture's size (its read buffer put back,
     * for the picture's own read below when it is not multisampled) */
    gl.BindFramebuffer(R3GL_READ_FRAMEBUFFER, s_tg.fbo);
    gl.ReadBuffer(R3GL_COLOR_ATTACHMENT1);
    gl.BindFramebuffer(R3GL_DRAW_FRAMEBUFFER, s_bl.fbo[0]);
    gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, R3GL_COLOR_BUFFER_BIT, R3GL_NEAREST);
    gl.ReadBuffer(R3GL_COLOR_ATTACHMENT0);
    gl.BindVertexArray(s_postVao);
    gl.ActiveTexture(R3GL_TEXTURE0);
    /* down */
    gl.UseProgram(s_downProg);
    for (int k = 1; k <= n; k++) {
        gl.BindFramebuffer(R3GL_FRAMEBUFFER, s_bl.fbo[k]);
        gl.Viewport(0, 0, bloom_side(w, k), bloom_side(h, k));
        gl.BindTexture(R3GL_TEXTURE_2D, s_bl.tex[k - 1]);
        gl.Uniform2f(s_downTexel, 1.0f / (float)bloom_side(w, k - 1), 1.0f / (float)bloom_side(h, k - 1));
        gl.DrawArrays(R3GL_TRIANGLES, 0, 3);
    }
    /* up: each level becomes a weighted average of itself and every wider
     * one below it, each wider level weighted twice the one above it (level
     * k's weight 2^(k-1)), so level 1 ends as that average of all n. A wide
     * level holds a small glowing thing spread thin, and weighting it this
     * way is what makes the halo show round something as small as an orb:
     * each wider level weighted half as much left the halo too faint to see
     * (a spread of 0.4 reached no farther than 0.1 at fifteen pixels, the
     * first try), and all alike turned small glowing things white before
     * their halo showed. Level k takes the wider ones' average with weight
     * deep / (deep + 2^(k-1)), deep the sum of their weights. */
    gl.UseProgram(s_upProg);
    gl.Uniform1f(s_upGain, 1.0f);
    gl.Enable(R3GL_BLEND);
    gl.BlendFunc(R3GL_CONSTANT_ALPHA, R3GL_ONE_MINUS_CONSTANT_ALPHA);
    double deep = (double)(1 << (n - 1));
    for (int k = n - 1; k >= 1; k--) {
        double wk = (double)(1 << (k - 1));
        gl.BlendColor(0.0f, 0.0f, 0.0f, (float)(deep / (deep + wk)));
        deep += wk;
        gl.BindFramebuffer(R3GL_FRAMEBUFFER, s_bl.fbo[k]);
        gl.Viewport(0, 0, bloom_side(w, k), bloom_side(h, k));
        gl.BindTexture(R3GL_TEXTURE_2D, s_bl.tex[k + 1]);
        gl.Uniform2f(s_upTexel, 1.0f / (float)bloom_side(w, k + 1), 1.0f / (float)bloom_side(h, k + 1));
        gl.DrawArrays(R3GL_TRIANGLES, 0, 3);
    }
    /* onto the picture, added */
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, picture);
    if (picture == s_tg.fbo) {
        static const r3GLenum first[1] = { R3GL_COLOR_ATTACHMENT0 };
        gl.DrawBuffers(1, first);
    }
    gl.Viewport(0, 0, w, h);
    gl.BlendFunc(R3GL_ONE, R3GL_ONE);
    gl.Uniform1f(s_upGain, (float)s->bloom[0]);
    gl.BindTexture(R3GL_TEXTURE_2D, s_bl.tex[1]);
    gl.Uniform2f(s_upTexel, 1.0f / (float)bloom_side(w, 1), 1.0f / (float)bloom_side(h, 1));
    gl.DrawArrays(R3GL_TRIANGLES, 0, 3);
    gl.Disable(R3GL_BLEND);
    gl.BindTexture(R3GL_TEXTURE_2D, 0);
    gl.BindVertexArray(0);
    gl.UseProgram(0);
}

static int gpu_shadow_target(void)
{
    if (s_shadowFbo) return 1;
    int size = R3X_SHADOW_SIZE < s_gpuMaxTex ? R3X_SHADOW_SIZE : s_gpuMaxTex;
    gl.GenTextures(1, &s_shadowTex);
    gl.BindTexture(R3GL_TEXTURE_2D, s_shadowTex);
    gl.TexImage2D(R3GL_TEXTURE_2D, 0, R3GL_DEPTH_COMPONENT24, size, size, 0, R3GL_DEPTH_COMPONENT,
                  R3GL_UNSIGNED_INT, NULL);
    gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_MIN_FILTER, R3GL_LINEAR);
    gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_MAG_FILTER, R3GL_LINEAR);
    gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_WRAP_S, R3GL_CLAMP_TO_EDGE);
    gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_WRAP_T, R3GL_CLAMP_TO_EDGE);
    gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_COMPARE_MODE, R3GL_COMPARE_REF_TO_TEXTURE);
    gl.TexParameteri(R3GL_TEXTURE_2D, R3GL_TEXTURE_COMPARE_FUNC, R3GL_LEQUAL);
    gl.GenFramebuffers(1, &s_shadowFbo);
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, s_shadowFbo);
    gl.FramebufferTexture2D(R3GL_FRAMEBUFFER, R3GL_DEPTH_ATTACHMENT, R3GL_TEXTURE_2D, s_shadowTex, 0);
    r3GLenum none = R3GL_NONE;
    gl.DrawBuffers(1, &none);
    gl.ReadBuffer(R3GL_NONE);
    int ok = gl.CheckFramebufferStatus(R3GL_FRAMEBUFFER) == R3GL_FRAMEBUFFER_COMPLETE;
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, 0);
    if (!ok) {
        gl.DeleteFramebuffers(1, &s_shadowFbo); gl.DeleteTextures(1, &s_shadowTex);
        s_shadowFbo = 0; s_shadowTex = 0;
        return 0;
    }
    s_shadowSize = size;
    return 1;
}

/* ================================================================== */
/* Matrices (column-major, as GL takes them)                           */
/* ================================================================== */
static void m4_mul(const double a[16], const double b[16], double o[16])
{
    double r[16];
    for (int c = 0; c < 4; c++)
        for (int rr = 0; rr < 4; rr++) {
            double s = 0;
            for (int k = 0; k < 4; k++) s += a[k * 4 + rr] * b[c * 4 + k];
            r[c * 4 + rr] = s;
        }
    memcpy(o, r, sizeof r);
}

static void m4_to_f(const double a[16], float o[16])
{
    for (int i = 0; i < 16; i++) o[i] = (float)a[i];
}

/* The view and projection a picture is drawn with, sent to s_prog (in use):
 * view right, up, back; the projection flipped top to bottom so that the
 * rows GL reads back first are the picture's top rows. gpu_render's, and
 * the test picture's floor (gpu_canary_floor), which must be drawn as a
 * scene is. */
/* ------------------------------------------------------------------ */
/* The sky (r3x_scene_set_sky): one triangle over the picture, drawn    */
/* before the scene and into no depth, each pixel the colour of the     */
/* sky's picture in the direction it looks.                             */
/* ------------------------------------------------------------------ */
/* The place in the picture and the sample are the processor's (sky_uv,
 * sky_texel), written out with texelFetch: round the horizon the picture
 * wraps, up and down it stops at its edge, whatever the texture's own
 * repeat says, and no mipmap is read, so the seam where the picture's two
 * ends meet does not show as a line (there the place jumps by the
 * picture's whole width between two pixels, and a filter that chose its
 * level by that would read the smallest). The projection is turned top to
 * bottom here (gpu_send_view), so the picture's up is clip space's down. */
static const char *k_fs_sky =
    "in vec2 vUV;\n"
    "uniform sampler2D uSky;\n"
    "uniform vec3 uF;\n"
    "uniform vec3 uR;\n"
    "uniform vec3 uU;\n"
    "uniform float uTurn;\n"
    "uniform vec3 uTint;\n"
    "uniform int uSmooth;\n"
    "layout(location = 0) out vec4 oColor;\n"
    "layout(location = 1) out vec4 oGlow;\n"
    "void main() {\n"
    "    vec2 n = vUV * 2.0 - 1.0;\n"
    "    vec3 d = normalize(uF + uR * n.x - uU * n.y);\n"
    "    float v = acos(clamp(d.y, -1.0, 1.0)) * 0.31830988618;\n"
    "    float u = 0.5 + uTurn;\n"
    "    if (abs(d.x) + abs(d.z) > 1e-6) u += atan(d.x, -d.z) * 0.15915494309;\n"
    "    ivec2 sz = textureSize(uSky, 0);\n"
    "    vec3 c;\n"
    "    if (uSmooth != 0) {\n"
    "        vec2 p = vec2(u * float(sz.x), v * float(sz.y)) - 0.5;\n"
    "        vec2 fl = floor(p);\n"
    "        vec2 fr = p - fl;\n"
    "        ivec2 i0 = ivec2(fl);\n"
    "        ivec2 i1 = i0 + ivec2(1);\n"
    "        i0.x = (i0.x + 2 * sz.x) % sz.x;\n"
    "        i1.x = (i1.x + 2 * sz.x) % sz.x;\n"
    "        i0.y = clamp(i0.y, 0, sz.y - 1);\n"
    "        i1.y = clamp(i1.y, 0, sz.y - 1);\n"
    "        vec3 t00 = texelFetch(uSky, ivec2(i0.x, i0.y), 0).rgb;\n"
    "        vec3 t10 = texelFetch(uSky, ivec2(i1.x, i0.y), 0).rgb;\n"
    "        vec3 t01 = texelFetch(uSky, ivec2(i0.x, i1.y), 0).rgb;\n"
    "        vec3 t11 = texelFetch(uSky, ivec2(i1.x, i1.y), 0).rgb;\n"
    "        c = mix(mix(t00, t10, fr.x), mix(t01, t11, fr.x), fr.y);\n"
    "    } else {\n"
    "        ivec2 i = ivec2(floor(vec2(u * float(sz.x), v * float(sz.y))));\n"
    "        i.x = (i.x + 2 * sz.x) % sz.x;\n"
    "        i.y = clamp(i.y, 0, sz.y - 1);\n"
    "        c = texelFetch(uSky, i, 0).rgb;\n"
    "    }\n"
    "    oColor = vec4(0.0, c * uTint);\n"
    "    oGlow = vec4(0.0);\n"
    "}\n";

static int s_skyState = 0;          /* 0 untried, 1 ready, -1 its shader failed */
static r3GLuint s_skyProg = 0;
static r3GLint s_skyF = -1, s_skyR = -1, s_skyU = -1, s_skyTurn = -1, s_skyTint = -1, s_skySmooth = -1;

/* 1 if a sky can be drawn, making its shader the first time. A driver
 * that will not build it draws every picture with the background colour
 * where the sky would be: as with bloom, never a reason to leave the GPU. */
static int gpu_sky_ready(void)
{
    if (s_skyState == 0) {
        char keep[sizeof s_gpuWhy];
        memcpy(keep, s_gpuWhy, sizeof keep);
        s_skyProg = gpu_program(k_vs_post, k_fs_sky, 1);
        memcpy(s_gpuWhy, keep, sizeof keep);
        if (s_skyProg) {
            s_skyF = gl.GetUniformLocation(s_skyProg, "uF");
            s_skyR = gl.GetUniformLocation(s_skyProg, "uR");
            s_skyU = gl.GetUniformLocation(s_skyProg, "uU");
            s_skyTurn = gl.GetUniformLocation(s_skyProg, "uTurn");
            s_skyTint = gl.GetUniformLocation(s_skyProg, "uTint");
            s_skySmooth = gl.GetUniformLocation(s_skyProg, "uSmooth");
            gl.UseProgram(s_skyProg);
            gl.Uniform1i(gl.GetUniformLocation(s_skyProg, "uSky"), 0);
            gl.UseProgram(0);
            /* a core profile draws nothing with no vertex array bound */
            if (!s_postVao) gl.GenVertexArrays(1, &s_postVao);
            s_skyState = 1;
        } else {
            s_skyState = -1;
        }
    }
    return s_skyState > 0;
}

/* Draws the scene's sky over the cleared picture (the picture's
 * framebuffer bound, its viewport set). Nothing, if the scene has none. */
static void gpu_sky(const Scene *s, const CamFrame *cam, double aspect)
{
    if (!s->skyTex) return;
    const Texture *t = textures_get(s->skyTex);
    if (!t || !gpu_sky_ready()) return;
    gl.ActiveTexture(R3GL_TEXTURE0);
    if (!gpu_texture(s->skyTex)) return;       /* bound to unit 0, if it could be copied */
    gl.UseProgram(s_skyProg);
    gl.Uniform3f(s_skyF, (float)cam->f[0], (float)cam->f[1], (float)cam->f[2]);
    gl.Uniform3f(s_skyR, (float)(cam->r[0] * cam->tanH * aspect), (float)(cam->r[1] * cam->tanH * aspect),
                 (float)(cam->r[2] * cam->tanH * aspect));
    gl.Uniform3f(s_skyU, (float)(cam->u[0] * cam->tanH), (float)(cam->u[1] * cam->tanH), (float)(cam->u[2] * cam->tanH));
    gl.Uniform1f(s_skyTurn, (float)(1.0 - s->skyTurn));     /* as the processor's frame has it */
    gl.Uniform3f(s_skyTint, (float)s->skyTint[0], (float)s->skyTint[1], (float)s->skyTint[2]);
    gl.Uniform1i(s_skySmooth, t->smooth);
    gl.Disable(R3GL_DEPTH_TEST);
    gl.DepthMask(R3GL_FALSE);
    gl.Disable(R3GL_CULL_FACE);
    gl.BindVertexArray(s_postVao);
    gl.DrawArrays(R3GL_TRIANGLES, 0, 3);
    gl.BindVertexArray(0);
    gl.Enable(R3GL_DEPTH_TEST);
    gl.DepthMask(R3GL_TRUE);
    gl.Enable(R3GL_CULL_FACE);
}

static void gpu_send_view(const CamFrame *cam, double aspect, double nearZ, double farZ)
{
    const double *r = cam->r, *u = cam->u, *f = cam->f, *e = cam->eye;
    double V[16] = {
        r[0], u[0], -f[0], 0,
        r[1], u[1], -f[1], 0,
        r[2], u[2], -f[2], 0,
        -(r[0] * e[0] + r[1] * e[1] + r[2] * e[2]),
        -(u[0] * e[0] + u[1] * e[1] + u[2] * e[2]),
        (f[0] * e[0] + f[1] * e[1] + f[2] * e[2]), 1
    };
    double t = cam->tanH;
    double P[16] = {
        1.0 / (aspect * t), 0, 0, 0,
        0, -1.0 / t, 0, 0,
        0, 0, (farZ + nearZ) / (nearZ - farZ), -1,
        0, 0, 2.0 * farZ * nearZ / (nearZ - farZ), 0
    };
    double VP[16];
    m4_mul(P, V, VP);
    float f16[16];
    m4_to_f(VP, f16);
    gl.UniformMatrix4fv(s_u[U_VIEWPROJ], 1, R3GL_FALSE, f16);
    gl.Uniform3f(s_u[U_EYE], (float)e[0], (float)e[1], (float)e[2]);
    gl.Uniform3f(s_u[U_FWD], (float)f[0], (float)f[1], (float)f[2]);
}

/* A node's model matrix, T * R * S, and its normal matrix, R * S^-1. */
static void node_matrices(const Node *nd, double M[16], float N[9])
{
    double R[9];
    quat_matrix(nd->rot, R);
    const double *S = nd->scale, *T = nd->pos;
    for (int c = 0; c < 3; c++) {
        for (int r = 0; r < 3; r++) M[c * 4 + r] = R[r * 3 + c] * S[c];
        M[c * 4 + 3] = 0;
    }
    M[12] = T[0]; M[13] = T[1]; M[14] = T[2]; M[15] = 1;
    for (int c = 0; c < 3; c++)
        for (int r = 0; r < 3; r++) N[c * 3 + r] = (float)(R[r * 3 + c] / S[c]);
}

/* ================================================================== */
/* A frame                                                             */
/* ================================================================== */
typedef struct GpuDraw {
    const Node *nd;
    Mesh *m;
    GpuMesh *g;            /* taken from gi only once every draw is gathered */
    int gi;                /* the mesh's place in s_gm */
    double centre[3], radius;
    /* out of the view: drawn into the shadow map only. A field of its own
     * since 2026-12-01: it was the radius made negative, and the casters'
     * reorder made it positive again for gpu_shadow_view and wrote it back,
     * so with a shadowing light the picture's pass drew (and counted) every
     * caster out of view (the audit of 2026-12-01; the card clipped them,
     * so no picture changed) */
    int shadowOnly;
} GpuDraw;

static GpuDraw *s_draws = NULL;
static int s_drawCap = 0;

/* The material a slot of a node draws with, as draw_node chooses it. */
static const Material *gpu_slot_material(const Node *nd, const Mesh *m, int slot)
{
    int mh = nd->material ? nd->material : ((slot >= 0 && slot < m->nslots) ? m->slotMat[slot] : 0);
    return materials_get(mh);
}

/* The orthographic view of the shadowing light: a sphere around the part
 * of the view nearer than the shadow distance, seen along the light,
 * deepened toward the light far enough to take in everything that can
 * cast into it. Its centre moves in whole texels, so a moving camera does
 * not make the shadows' edges crawl. */
static void gpu_shadow_view(const Scene *s, const CamFrame *cam, double aspect, double nearZ,
                            double farZ, const double d[3], int nd, double LVP[16], double *texelWorld)
{
    double reach = s->shadowDist;
    if (farZ > 0 && reach > farZ) reach = farZ;
    if (reach < nearZ * 2) reach = nearZ * 2;
    double ty = cam->tanH, tx = cam->tanH * aspect;
    /* the slice's bounding sphere: centred on the view axis */
    double zc = 0.5 * (nearZ + reach) * (1.0 + tx * tx + ty * ty);
    if (zc > reach) zc = reach;
    double r2n = (zc - nearZ) * (zc - nearZ) + nearZ * nearZ * (tx * tx + ty * ty);
    double r2f = (reach - zc) * (reach - zc) + reach * reach * (tx * tx + ty * ty);
    double r = sqrt(r2n > r2f ? r2n : r2f);
    double c[3] = { cam->eye[0] + cam->f[0] * zc, cam->eye[1] + cam->f[1] * zc, cam->eye[2] + cam->f[2] * zc };
    /* the light's own axes */
    double up[3] = { 0, 1, 0 };
    if (fabs(d[1]) > 0.99) { up[0] = 0; up[1] = 0; up[2] = 1; }
    double lx[3] = { up[1] * d[2] - up[2] * d[1], up[2] * d[0] - up[0] * d[2], up[0] * d[1] - up[1] * d[0] };
    double l = sqrt(lx[0] * lx[0] + lx[1] * lx[1] + lx[2] * lx[2]);
    for (int k = 0; k < 3; k++) lx[k] /= l;
    double ly[3] = { d[1] * lx[2] - d[2] * lx[1], d[2] * lx[0] - d[0] * lx[2], d[0] * lx[1] - d[1] * lx[0] };
    double texel = 2.0 * r / (double)s_shadowSize;
    double cx = c[0] * lx[0] + c[1] * lx[1] + c[2] * lx[2];
    double cy = c[0] * ly[0] + c[1] * ly[1] + c[2] * ly[2];
    double cz = c[0] * d[0] + c[1] * d[1] + c[2] * d[2];
    cx = floor(cx / texel + 0.5) * texel;
    cy = floor(cy / texel + 0.5) * texel;
    /* toward the light: every caster whose sphere meets the column */
    double zmin = cz - r, zmax = cz + r;
    for (int i = 0; i < nd; i++) {
        const GpuDraw *dw = &s_draws[i];
        const double *p = dw->centre;
        double px = p[0] * lx[0] + p[1] * lx[1] + p[2] * lx[2] - cx;
        double py = p[0] * ly[0] + p[1] * ly[1] + p[2] * ly[2] - cy;
        if (fabs(px) > r + dw->radius || fabs(py) > r + dw->radius) continue;
        double pz = p[0] * d[0] + p[1] * d[1] + p[2] * d[2];
        if (pz - dw->radius < zmin) zmin = pz - dw->radius;
    }
    if (zmin < cz - r - 1000.0) zmin = cz - r - 1000.0;
    double sx = 1.0 / r, sz = 2.0 / (zmax - zmin);
    /* rows: x along lx, y along ly, depth along the light's travel */
    double V[16] = {
        lx[0] * sx, ly[0] * sx, d[0] * sz, 0,
        lx[1] * sx, ly[1] * sx, d[1] * sz, 0,
        lx[2] * sx, ly[2] * sx, d[2] * sz, 0,
        -cx * sx,   -cy * sx,   -zmin * sz - 1.0, 1
    };
    memcpy(LVP, V, sizeof V);
    *texelWorld = texel;
}

/* Sets one material's uniforms and textures. */
static void gpu_use_material(const Material *mat)
{
    float kd[3] = { 1, 1, 1 }, ke[3] = { 0, 0, 0 };
    int texH = 0, nrmH = 0;
    if (mat) {
        memcpy(kd, mat->kd, sizeof kd);
        memcpy(ke, mat->ke, sizeof ke);
        texH = mat->texture; nrmH = mat->normalMap;
    }
    gl.Uniform3f(s_u[U_KD], kd[0], kd[1], kd[2]);
    gl.Uniform3f(s_u[U_KE], ke[0], ke[1], ke[2]);
    gl.Uniform1f(s_u[U_KS], mat ? mat->ks : 0.0f);
    gl.Uniform1f(s_u[U_SHIN], mat ? mat->shininess : 32.0f);
    gl.Uniform1i(s_u[U_UNLIT], mat ? mat->unlit : 0);
    gl.Uniform1i(s_u[U_FLAT], mat ? mat->flat : 0);
    gl.Uniform1i(s_u[U_CUTOUT], mat ? mat->cutout : 0);
    gl.ActiveTexture(R3GL_TEXTURE0);
    r3GLuint tex = texH ? gpu_texture(texH) : 0;
    if (!tex) gl.BindTexture(R3GL_TEXTURE_2D, s_white);
    gl.Uniform1i(s_u[U_HASTEX], tex ? 1 : 0);
    gl.ActiveTexture(R3GL_TEXTURE0 + 1);
    r3GLuint nrm = nrmH ? gpu_texture(nrmH) : 0;
    if (!nrm) gl.BindTexture(R3GL_TEXTURE_2D, s_white);
    gl.Uniform1i(s_u[U_HASNRM], nrm ? 1 : 0);
    gl.ActiveTexture(R3GL_TEXTURE0);
}

/* Draws the scene into the scene's picture (async: into the scene's
 * read-back buffer, to be collected by gpu_collect). Returns the byte
 * count, or 0 if the GPU could not draw it (the caller draws it on the
 * processor; a failure that is the GPU's turns the GPU off for good). */
static int gpu_render(Scene *s, int w, int h, int async)
{
    int ss = s->ss;
    int samples = ss <= 1 ? 1 : ss * ss;
    if (samples > s_gpuMaxSamples) samples = s_gpuMaxSamples;
    if (samples < 2) samples = 1;
    /* whatever this draws or does not, the picture begun before is not
     * the scene's picture any more */
    gpu_drop_pending(s);
    if (w > s_gpuMaxRB || h > s_gpuMaxRB) return 0;          /* too large for this card */
    size_t outBytes = (size_t)w * (size_t)h * 4;
    if (!frame_reserve(s, 0, outBytes)) return 0;
    GpuScene *gs = (GpuScene *)s->gpu;
    if (!gs) {
        gs = (GpuScene *)calloc(1, sizeof(GpuScene));
        if (!gs) return 0;
        s->gpu = gs;
    }
    double t0 = now_ms();
    plat_begin();
    gpu_empty_trash();
    while (gl.GetError() != R3GL_NO_ERROR) {}
    gpu_fallback_textures();
    int bloom = s->bloom[0] > 0 && gpu_bloom_levels(w, h, s->bloom[2]) > 0 && gpu_bloom_ready();
    if (!gpu_targets(w, h, samples, bloom)) {
        plat_end();
        gpu_why("the GPU could not make a framebuffer that size");
        return 0;
    }

    /* what is drawn: the visible nodes that can reach the picture */
    CamFrame cam;
    cam_frame(s, &cam);
    double aspect = (double)w / (double)h;
    int nd = 0;
    double maxDepth = 0;
    if (!gpu_grow((void **)&s_draws, &s_drawCap, s->nodeCount + 1, sizeof(GpuDraw))) { plat_end(); return 0; }
    for (int i = 0; i < s->nodeCount; i++) {
        Node *n = nodes_get(s->nodes[i]);
        if (!n || !n->visible) continue;
        Mesh *m = meshes_get(n->mesh);
        if (!m || m->nt == 0) continue;
        GpuDraw *dw = &s_draws[nd];
        double R[9];
        quat_matrix(n->rot, R);
        int outside = node_outside_view(s, &cam, n, m, R, aspect, dw->centre, &dw->radius);
        dw->nd = n; dw->m = m; dw->g = NULL;
        if (!isfinite(dw->radius)) continue;
        /* a node out of the picture still casts a shadow into it */
        dw->shadowOnly = outside ? 1 : 0;
        if (!outside) {
            double vz = (dw->centre[0] - cam.eye[0]) * cam.f[0] + (dw->centre[1] - cam.eye[1]) * cam.f[1] +
                        (dw->centre[2] - cam.eye[2]) * cam.f[2];
            if (vz + dw->radius > maxDepth) maxDepth = vz + dw->radius;
        }
        /* the place, not the pointer: a later mesh can grow s_gm (it
         * starts at 64), and realloc moves it. Holding &s_gm[i] here crashed
         * Orb Island's first GPU picture, a scene of some 300 meshes
         * (2026-11-30); the parity scenes had three */
        GpuMesh *g = gpu_mesh(n->mesh, m);
        if (!g) continue;
        dw->gi = (int)(g - s_gm);
        nd++;
    }
    for (int i = 0; i < nd; i++) s_draws[i].g = &s_gm[s_draws[i].gi];

    double nearZ = s->nearZ;
    double farZ = s->farZ > 0 ? s->farZ : maxDepth * 1.01 + 1.0;
    if (farZ < nearZ * 4) farZ = nearZ * 4;

    /* the shadowing light: the first directional one that is on and asks */
    int shadowLight = -1, nL = 0;
    float LA[R3X_MAX_LIGHTS * 4], LB[R3X_MAX_LIGHTS * 4];
    double shadowDir[3] = { 0, -1, 0 };
    for (int i = 0; i < s->lightCount; i++) {
        Light *L = lights_get(s->lights[i]);
        if (!L || !L->enabled || L->intensity <= 0) continue;
        for (int k = 0; k < 3; k++) {
            LA[nL * 4 + k] = (float)L->v[k];
            LB[nL * 4 + k] = (float)(L->color[k] * L->intensity);
        }
        LA[nL * 4 + 3] = L->kind == R3X_LIGHT_DIRECTIONAL ? 0.0f : 1.0f;
        LB[nL * 4 + 3] = (float)L->range;
        if (shadowLight < 0 && L->shadows && L->kind == R3X_LIGHT_DIRECTIONAL) {
            shadowLight = nL;
            memcpy(shadowDir, L->v, sizeof shadowDir);
        }
        nL++;
    }
    double LVP[16];
    double texelWorld = 0;
    int tris = 0;
    gl.Enable(R3GL_DEPTH_TEST);
    gl.DepthFunc(R3GL_LESS);
    gl.DepthMask(R3GL_TRUE);
    gl.Disable(R3GL_BLEND);
    gl.Disable(R3GL_SCISSOR_TEST);
    if (shadowLight >= 0 && gpu_shadow_target()) {
        /* casters: every drawable node whose material is lit and which has
         * not been told otherwise */
        int nCast = 0;
        for (int i = 0; i < nd; i++) if (!s_draws[i].nd->noShadow) {
            GpuDraw t = s_draws[i];
            s_draws[i] = s_draws[nCast];
            s_draws[nCast++] = t;
        }
        gpu_shadow_view(s, &cam, aspect, nearZ, s->farZ, shadowDir, nCast, LVP, &texelWorld);
        gl.BindFramebuffer(R3GL_FRAMEBUFFER, s_shadowFbo);
        gl.Viewport(0, 0, s_shadowSize, s_shadowSize);
        gl.Clear(R3GL_DEPTH_BUFFER_BIT);
        gl.Disable(R3GL_CULL_FACE);
        gl.Enable(R3GL_POLYGON_OFFSET_FILL);
        gl.PolygonOffset(1.5f, 3.0f);
        gl.UseProgram(s_shadowProg);
        float f16[16];
        m4_to_f(LVP, f16);
        gl.UniformMatrix4fv(s_su[S_LIGHTVP], 1, R3GL_FALSE, f16);
        gl.ActiveTexture(R3GL_TEXTURE0);
        for (int i = 0; i < nCast; i++) {
            GpuDraw *dw = &s_draws[i];
            double M[16];
            float Nm[9];
            node_matrices(dw->nd, M, Nm);
            m4_to_f(M, f16);
            gl.UniformMatrix4fv(s_su[S_MODEL], 1, R3GL_FALSE, f16);
            gl.BindVertexArray(dw->g->vao);
            for (int k = 0; k < dw->g->nGroups; k++) {
                const Material *mat = gpu_slot_material(dw->nd, dw->m, dw->g->groupSlot[k]);
                if (mat && mat->unlit) continue;            /* a sky or a sign casts nothing */
                r3GLuint tex = (mat && mat->cutout && mat->texture) ? gpu_texture(mat->texture) : 0;
                if (!tex) gl.BindTexture(R3GL_TEXTURE_2D, s_white);
                gl.Uniform1i(s_su[S_CUTOUT], tex ? 1 : 0);
                gl.DrawElements(R3GL_TRIANGLES, dw->g->groupCount[k], R3GL_UNSIGNED_INT,
                                (const void *)((size_t)dw->g->groupStart[k] * sizeof(uint32_t)));
            }
        }
        gl.Disable(R3GL_POLYGON_OFFSET_FILL);
    } else {
        shadowLight = -1;
    }

    /* the picture */
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, s_tg.fbo);
    gl.Viewport(0, 0, w, h);
    {
        /* the glow only while bloom is asked for: else its output goes nowhere */
        static const r3GLenum bufs[2] = { R3GL_COLOR_ATTACHMENT0, R3GL_COLOR_ATTACHMENT1 };
        gl.DrawBuffers(bloom ? 2 : 1, bufs);
    }
    gl.ClearColor(0.0f, (float)s->bg[0], (float)s->bg[1], (float)s->bg[2]);
    gl.Clear(R3GL_COLOR_BUFFER_BIT | R3GL_DEPTH_BUFFER_BIT);
    if (bloom) {
        /* the background gives off nothing */
        static const r3GLfloat none[4] = { 0, 0, 0, 0 };
        gl.ClearBufferfv(R3GL_COLOR, 1, none);
    }
    gpu_sky(s, &cam, aspect);
    gl.UseProgram(s_prog);
    gpu_send_view(&cam, aspect, nearZ, farZ);
    gl.Uniform3f(s_u[U_AMBIENT], (float)s->ambient[0], (float)s->ambient[1], (float)s->ambient[2]);
    gl.Uniform1i(s_u[U_NUMLIGHTS], nL);
    if (nL) {
        gl.Uniform4fv(s_u[U_LIGHTA], nL, LA);
        gl.Uniform4fv(s_u[U_LIGHTB], nL, LB);
    }
    gl.Uniform1i(s_u[U_SHADOWLIGHT], shadowLight);
    gl.ActiveTexture(R3GL_TEXTURE0 + 2);
    gl.BindTexture(R3GL_TEXTURE_2D, shadowLight >= 0 ? s_shadowTex : s_noShadow);
    gl.ActiveTexture(R3GL_TEXTURE0);
    if (shadowLight >= 0) {
        static const double B[16] = { 0.5, 0, 0, 0, 0, 0.5, 0, 0, 0, 0, 0.5, 0, 0.5, 0.5, 0.5, 1 };
        double SM[16];
        m4_mul(B, LVP, SM);
        float f16[16];
        m4_to_f(SM, f16);
        gl.UniformMatrix4fv(s_u[U_SHADOWMAT], 1, R3GL_FALSE, f16);
        gl.Uniform1f(s_u[U_SHADOWTEXEL], 1.0f / (float)s_shadowSize);
        gl.Uniform1f(s_u[U_SHADOWOFFSET], (float)(texelWorld * 1.5));
    }
    gl.Uniform1i(s_u[U_FOGON], s->fogOn);
    gl.Uniform3f(s_u[U_FOGCOLOR], (float)s->fogColor[0], (float)s->fogColor[1], (float)s->fogColor[2]);
    gl.Uniform1f(s_u[U_FOGNEAR], (float)s->fogNear);
    gl.Uniform1f(s_u[U_FOGFAR], (float)s->fogFar);
    gl.Uniform1f(s_u[U_BLOOMCUT], (float)s->bloom[1]);
    gl.CullFace(R3GL_BACK);
    for (int i = 0; i < nd; i++) {
        GpuDraw *dw = &s_draws[i];
        if (dw->shadowOnly) continue;
        double M[16];
        float Nm[9], f16[16];
        node_matrices(dw->nd, M, Nm);
        m4_to_f(M, f16);
        gl.UniformMatrix4fv(s_u[U_MODEL], 1, R3GL_FALSE, f16);
        gl.UniformMatrix3fv(s_u[U_NORMALMAT], 1, R3GL_FALSE, Nm);
        const double *S = dw->nd->scale;
        int mirrored = (S[0] < 0) ^ (S[1] < 0) ^ (S[2] < 0);
        gl.Uniform1f(s_u[U_MIRROR], mirrored ? -1.0f : 1.0f);
        /* front faces are counter-clockwise seen from outside; the flipped
         * projection, and a mirroring scale, each turn that over */
        gl.FrontFace(mirrored ? R3GL_CCW : R3GL_CW);
        gl.Uniform1i(s_u[U_FACINGFLIP], s_facingFlip[mirrored ? 1 : 0]);
        gl.BindVertexArray(dw->g->vao);
        for (int k = 0; k < dw->g->nGroups; k++) {
            const Material *mat = gpu_slot_material(dw->nd, dw->m, dw->g->groupSlot[k]);
            if (mat && mat->twoSided) gl.Disable(R3GL_CULL_FACE);
            else gl.Enable(R3GL_CULL_FACE);
            gpu_use_material(mat);
            gl.BindVertexArray(dw->g->vao);
            gl.DrawElements(R3GL_TRIANGLES, dw->g->groupCount[k], R3GL_UNSIGNED_INT,
                            (const void *)((size_t)dw->g->groupStart[k] * sizeof(uint32_t)));
            tris += dw->g->groupCount[k] / 3;
        }
    }
    gl.BindVertexArray(0);
    gl.UseProgram(0);

    /* resolved, then read back */
    r3GLuint readFbo = s_tg.fbo;
    if (s_tg.samples > 1) {
        gl.BindFramebuffer(R3GL_READ_FRAMEBUFFER, s_tg.fbo);
        gl.BindFramebuffer(R3GL_DRAW_FRAMEBUFFER, s_tg.rfbo);
        gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, R3GL_COLOR_BUFFER_BIT, R3GL_NEAREST);
        readFbo = s_tg.rfbo;
    }
    if (bloom) gpu_bloom(s, w, h, readFbo);
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, readFbo);
    gl.PixelStorei(R3GL_PACK_ALIGNMENT, 1);
    if (async) {
        if (!gs->pbo) gl.GenBuffers(1, &gs->pbo);
        gl.BindBuffer(R3GL_PIXEL_PACK_BUFFER, gs->pbo);
        if (gs->pboBytes != outBytes) {
            gl.BufferData(R3GL_PIXEL_PACK_BUFFER, (r3GLsizeiptr)outBytes, NULL, R3GL_STREAM_READ);
            gs->pboBytes = outBytes;
        }
        gl.ReadPixels(0, 0, w, h, R3GL_RGBA, R3GL_UNSIGNED_BYTE, (void *)0);
        gl.BindBuffer(R3GL_PIXEL_PACK_BUFFER, 0);
        gs->fence = gl.FenceSync(R3GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        gl.Flush();
    } else {
        gl.ReadPixels(0, 0, w, h, R3GL_RGBA, R3GL_UNSIGNED_BYTE, s->frame);
    }
    gl.BindFramebuffer(R3GL_FRAMEBUFFER, 0);
    r3GLenum err = gl.GetError();
    int lost = plat_lost();
    plat_end();
    if (err != R3GL_NO_ERROR || lost || (async && !gs->fence)) {
        s_gpuState = R3X_GPU_FAILED;
        if (lost) gpu_why("the GPU context was lost; drawing on the processor");
        else snprintf(s_gpuWhy, sizeof s_gpuWhy,
                      "render3dxt: the GPU failed a picture (GL error 0x%04X); drawing on the processor",
                      (unsigned)err);
        gs->pending = 0;
        return 0;
    }
    s->statTris = tris;
    s->statPixels = (double)w * (double)h;
    if (async) {
        gs->pending = 1; gs->w = w; gs->h = h; gs->t0 = t0; gs->tris = tris;
        s->frameLen = 0;
    } else {
        s->frameLen = (int)outBytes;
        s->statMs = now_ms() - t0;
    }
    return (int)outBytes;
}

/* A begun picture: 1 if it is ready to collect (or none is pending). */
static int gpu_is_ready(Scene *s)
{
    GpuScene *gs = (GpuScene *)s->gpu;
    if (!gs || !gs->pending || s_gpuState != R3X_GPU_READY) return 1;
    plat_begin();
    r3GLenum st = gl.ClientWaitSync(gs->fence, R3GL_SYNC_FLUSH_COMMANDS_BIT, 0);
    plat_end();
    return st == R3GL_ALREADY_SIGNALED || st == R3GL_CONDITION_SATISFIED || st == R3GL_WAIT_FAILED;
}

/* A begun picture taken into the scene's picture, waiting if it must. */
static void gpu_collect(Scene *s)
{
    GpuScene *gs = (GpuScene *)s->gpu;
    if (!gs || !gs->pending) return;
    gs->pending = 0;
    if (s_gpuState != R3X_GPU_READY) {
        /* the GPU failed after this picture was begun (another scene's
         * picture met a GL error or a lost context): the processor draws
         * it now. Until 2026-12-01 it was lost, an empty picture and no
         * error, though a GPU that fails never makes a picture fail (the
         * audit of 2026-12-01) */
        if (gs->fence) {
            R3X_TRASH(Sync, r3GLsync, gs->fence);
            gs->fence = NULL;
        }
        render_cpu(s, 0, gs->w, gs->h, 0);
        return;
    }
    size_t bytes = (size_t)gs->w * (size_t)gs->h * 4;
    plat_begin();
#if !defined(__EMSCRIPTEN__)
    /* a browser cannot wait: WebGL's read below waits for itself */
    for (int i = 0; i < 100; i++) {
        r3GLenum st = gl.ClientWaitSync(gs->fence, R3GL_SYNC_FLUSH_COMMANDS_BIT, 100000000ull);
        if (st != R3GL_TIMEOUT_EXPIRED) break;
    }
#endif
    gl.DeleteSync(gs->fence);
    gs->fence = NULL;
    gl.BindBuffer(R3GL_PIXEL_PACK_BUFFER, gs->pbo);
    int ok = 0;
    if (gl.MapBufferRange) {
        void *p = gl.MapBufferRange(R3GL_PIXEL_PACK_BUFFER, 0, (r3GLsizeiptr)bytes, R3GL_MAP_READ_BIT);
        if (p) {
            memcpy(s->frame, p, bytes);
            ok = gl.UnmapBuffer(R3GL_PIXEL_PACK_BUFFER) ? 1 : 0;
        }
    } else if (gl.GetBufferSubData) {
        /* WebGL 2, which maps nothing */
        gl.GetBufferSubData(R3GL_PIXEL_PACK_BUFFER, 0, (r3GLsizeiptr)bytes, s->frame);
        ok = 1;
    }
    gl.BindBuffer(R3GL_PIXEL_PACK_BUFFER, 0);
    r3GLenum err = gl.GetError();
    plat_end();
    if (s_testFailReadback) {
        s_testFailReadback = 0;
        ok = 0;
    }
    if (!ok || err != R3GL_NO_ERROR) {
        s_gpuState = R3X_GPU_FAILED;
        gpu_why("the GPU's picture could not be read back; drawing on the processor");
        render_cpu(s, 0, gs->w, gs->h, 0);      /* this picture too (above) */
        return;
    }
    s->frameLen = (int)bytes;
    s->statMs = now_ms() - gs->t0;
}

/* Whether a scene's next picture is the GPU's. */
static int gpu_wanted(const Scene *s)
{
    if (s->renderer == R3X_RENDERER_CPU) return 0;
    if (!gpu_ready()) return 0;
    if (s->renderer == R3X_RENDERER_AUTO && s_gpuSoftware) return 0;
    return 1;
}
