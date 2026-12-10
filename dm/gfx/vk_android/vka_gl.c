// PEANUTS: EGL and OpenGL ES forwarding on Android, and the GL side of NVN's GL interop (hle_nvn.c "GL interop").
// Some NVN games draw part of the frame with OpenGL through EGL: NARUTO X BORUTO Ultimate Ninja STORM CONNECTIONS draws its whole UI with Scaleform's GL renderer (90 GL ES 3.0 functions,
// counted with dm/tools/loader_census.py) into one texture that NVN samples over the 3D frame, with fences both ways. NVIDIA's GL driver (its subsdk2) is never loaded; main's EGL
// imports and eglGetProcAddress bind to the functions here (the host's import table, hle.h swhle), which forward to the phone's own EGL and OpenGL ES. Nothing here runs, and the
// system's GL libraries are not opened, until a game calls eglGetDisplay.
//   EGL: the desktop GL API (eglBindAPI EGL_OPENGL_API) becomes OpenGL ES, and in the game's attribute lists only what ES cannot take changes (the renderable type's desktop bit
//     becomes the ES 3 bit, the context's desktop profile mask goes); a context the game makes current with no surface gets a 1x1 pbuffer (eglMakeCurrent below)
//   GL: one wrapper per function the game calls, run on the thread's big host stack (hle_bigstack.c: glTexImage2D has nine arguments) with the host's FPCR (the driver's shader
//     compiler runs inside these calls: vka_fpenv.h); every other name the system has goes to its function as it is, through a stub on the big host stack
//     with the host's FPCR too (one with more than ten integer arguments gets a null pointer instead: fwd_wide, unless it has a wrapper of its own: WIDE)   // PEANUTS: WIDE
//   the shared image (nvn_gl_tex_desc): the GL texture an NVN texture names is given an AHardwareBuffer: a GL texture over it (an EGLImage) takes the game's texture name in the
//     calls that take one (glBindTexture, glFramebufferTexture2D, glDeleteTextures), with the game's current content copied in once, and the replay imports the same buffer as
//     the NVN texture's image (vka_tex.c img_create_gl). No copy per frame
//   GL -> NVN (nvn_gl_sync_from_gl): an EGL fence at the game's glFenceSync; QueueWaitSync waits for it before NVN commands that read the image are recorded
//   NVN -> GL (nvn_gl_sync_to_gl): a GLsync of this layer's own; glWaitSync / glClientWaitSync on it wait for the NVN fence on the CPU (mtl_wait)
#include "vka.h"
#include "vka_glattr.h"
#include "vk_android.h"   // PEANUTS: vka_guest_acquire_window, the launcher's window for an EGL window surface
#include "../nvn/nvn_mtl.h"
#include "../../host/hle.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>
#include <GLES2/gl2ext.h>
#include <android/hardware_buffer.h>
#include <dlfcn.h>
#include <string.h>

_Static_assert(VKG_RENDERABLE_TYPE == EGL_RENDERABLE_TYPE && VKG_CONFORMANT == EGL_CONFORMANT && VKG_OPENGL_BIT == EGL_OPENGL_BIT && VKG_OPENGL_ES3_BIT == EGL_OPENGL_ES3_BIT && VKG_OPENGL_API == EGL_OPENGL_API &&
               VKG_OPENGL_ES_API == EGL_OPENGL_ES_API && VKG_CONTEXT_FLAGS == EGL_CONTEXT_FLAGS_KHR && VKG_CONTEXT_PROFILE_MASK == EGL_CONTEXT_OPENGL_PROFILE_MASK &&
               VKG_FORWARD_COMPATIBLE_BIT == EGL_CONTEXT_OPENGL_FORWARD_COMPATIBLE_BIT_KHR && VKG_NONE == EGL_NONE, "vka_glattr.h names EGL's values");
#define GLOG(...) LOG("[gl] " __VA_ARGS__)
#define GRED(...) do { static _Atomic int once_; if (!atomic_exchange(&once_, 1)) LOG("[RED] [gl] " __VA_ARGS__); } while (0)

// ---------- The system's libraries ----------
static void *g_egl_lib, *g_gles_lib;
static pthread_once_t g_lib_once = PTHREAD_ONCE_INIT;
static void lib_open(void) {
    g_egl_lib = dlopen("libEGL.so", RTLD_NOW | RTLD_LOCAL);
    g_gles_lib = dlopen("libGLESv2.so", RTLD_NOW | RTLD_LOCAL);   // (libGLESv3.so is the same library)
    if (!g_egl_lib || !g_gles_lib) LOG("[RED] [gl] the system's EGL / OpenGL ES libraries did not open (%s): the game's GL calls do nothing", dlerror());
}
static __eglMustCastToProperFunctionPointerType (*r_eglGetProcAddress)(const char *);
static void *sym(const char *name) {   // a system EGL / GL function: exported, else the driver's (extensions)
    pthread_once(&g_lib_once, lib_open);
    void *f = g_egl_lib ? dlsym(g_egl_lib, name) : NULL;
    if (!f && g_gles_lib) f = dlsym(g_gles_lib, name);
    if (!f && g_egl_lib) { if (!r_eglGetProcAddress) r_eglGetProcAddress = dlsym(g_egl_lib, "eglGetProcAddress"); if (r_eglGetProcAddress) f = (void *)r_eglGetProcAddress(name); }
    return f;
}
#define REAL(name) static __typeof__(&name) r_ = NULL; if (!r_) r_ = (__typeof__(&name))sym(#name)   // r_: the system's function of that name (NULL when it has none)
static GLenum take_error(void);   // the layer's own call's error, defined below with the GL function table
static GLuint g_blit_tex; static GLint g_blit_w, g_blit_h, g_blit_fmt;   // PEANUTS diagnostic: the final blit's source texture

// ---------- Entry points ----------
// A hooked function runs on the big host stack (the system driver's calls can be deep) with the host's FPCR around the driver's code
#define GLSTUB(fn) extern const char fn##_bs[];                                                       \
    __asm__(".text\n.p2align 2\n.globl " PLAT_ASM_SYM(fn##_bs) "\n" PLAT_ASM_HIDDEN " " PLAT_ASM_SYM(fn##_bs) "\n" PLAT_ASM_SYM(fn##_bs) ":\n" \
            "    adrp x16, " PLAT_ASM_PAGE(fn) "\n    add x16, x16, " PLAT_ASM_PAGEOFF(fn) "\n    b " PLAT_ASM_SYM(dm_bigstack_enter) "\n")
#define HOOK(name, ret, ...)                                                                       \
    static ret h_##name(__VA_ARGS__) __attribute__((used));                                       \
    GLSTUB(h_##name);                                                                              \
    PLAT_TABLE(swhle) static const hle_ent e_##name = {#name, (void *)h_##name##_bs};            \
    static ret h_##name(__VA_ARGS__)
#define FP_IN uint64_t fp_ = vka_fp_enter(vka_fp_guest())
#define FP_OUT vka_fp_leave(fp_)
#define UNPAREN(...) __VA_ARGS__
// A plain forward: the system's function with the game's arguments. Arguments narrower than 32 bits (GLboolean) are taken as uint32_t (hle.h) and passed on as they are: the callee reads the low byte
#define FWD(ret, name, params, args) HOOK(name, ret, UNPAREN params) {                                     static ret (*fwd_) params; if (!fwd_ && !(fwd_ = (ret (*) params)sym(#name))) { GRED(#name ": not in the system's OpenGL ES"); return (ret)0; }         FP_IN; ret fwd_r_ = fwd_ args; FP_OUT; return fwd_r_; }
#define FWDV(name, params, args) HOOK(name, void, UNPAREN params) {                                        static void (*fwd_) params; if (!fwd_ && !(fwd_ = (void (*) params)sym(#name))) { GRED(#name ": not in the system's OpenGL ES"); return; }         FP_IN; fwd_ args; FP_OUT; }
// PEANUTS begin: a hooked function with more than two stack-passed arguments (vka_glattr.h vkg_wide_wrapped). dm_bigstack_enter carries x0-x7 and the caller's first two stack
// slots; this stub, on the caller's stack, puts the address of the caller's stack-passed arguments (the caller's sp at the call) in the first of those slots, so the C function takes
// x0-x7 and that address as a 9th argument and reads the rest from the caller's stack (AAPCS64: one 8-byte slot each, the value in the low bytes), which stays where it is while the
// function runs on the big host stack. Off the guest block the entry jumps straight to the function with the stub's sp, where the same address is. 32 bytes: the address, a zero,
// x29 / x30; x0 comes back untouched
#define WIDESTUB(fn) extern const char fn##_ws[];                                                     \
    __asm__(".text\n.p2align 2\n.globl " PLAT_ASM_SYM(fn##_ws) "\n" PLAT_ASM_HIDDEN " " PLAT_ASM_SYM(fn##_ws) "\n" PLAT_ASM_SYM(fn##_ws) ":\n" \
            "    sub sp, sp, #32\n    stp x29, x30, [sp, #16]\n    add x29, sp, #16\n"            \
            "    add x9, sp, #32\n    stp x9, xzr, [sp]\n"                                         \
            "    adrp x16, " PLAT_ASM_PAGE(fn) "\n    add x16, x16, " PLAT_ASM_PAGEOFF(fn) "\n    bl " PLAT_ASM_SYM(dm_bigstack_enter) "\n" \
            "    ldp x29, x30, [sp, #16]\n    add sp, sp, #32\n    ret\n")
#define WIDE(name, ...)                                                                            \
    static void h_##name(__VA_ARGS__, const uint64_t *sa) __attribute__((used));                  \
    WIDESTUB(h_##name);                                                                            \
    PLAT_TABLE(swhle) static const hle_ent e_##name = {#name, (void *)h_##name##_ws};            \
    static void h_##name(__VA_ARGS__, const uint64_t *sa)
// PEANUTS end

// ---------- EGL ----------
static EGLDisplay g_dpy = EGL_NO_DISPLAY;
static int g_surfaceless, g_fence_sync, g_native_buffer;   // (surfaceless: logged only, see eglMakeCurrent)
// The surfaces the game made (eglCreateWindowSurface / eglCreatePbufferSurface): a window surface holds a loan of the launcher's window (vka_guest_acquire_window),
// given back when the surface or the display goes. Set by the hooks below, read by eglTerminate.
typedef struct { EGLSurface s; int window; } glsurf_t;
#define GLSURF_MAX 16
static glsurf_t g_surf[GLSURF_MAX]; static int g_nsurf; static pthread_mutex_t g_surf_mu = PTHREAD_MUTEX_INITIALIZER;
static void surf_add(EGLSurface s, int window) {
    pthread_mutex_lock(&g_surf_mu);
    if (g_nsurf < GLSURF_MAX) g_surf[g_nsurf++] = (glsurf_t){s, window};
    pthread_mutex_unlock(&g_surf_mu);
}
static int surf_take(EGLSurface s) {   // 1 = it was a window surface: its loan is the caller's to give back
    int window = 0;
    pthread_mutex_lock(&g_surf_mu);
    for (int i = 0; i < g_nsurf; i++) if (g_surf[i].s == s) { window = g_surf[i].window; g_surf[i] = g_surf[--g_nsurf]; break; }
    pthread_mutex_unlock(&g_surf_mu);
    return window;
}
static int has_word(const char *list, const char *w) { size_t n = strlen(w); for (const char *p = list; p && (p = strstr(p, w)); p += n) if ((p == list || p[-1] == ' ') && (p[n] == ' ' || !p[n])) return 1; return 0; }

HOOK(eglGetDisplay, EGLDisplay, void *native) {
    (void)native;   // the game's EGL_DEFAULT_DISPLAY
    REAL(eglGetDisplay); if (!r_) return EGL_NO_DISPLAY;
    FP_IN; g_dpy = r_(EGL_DEFAULT_DISPLAY); FP_OUT;
    return g_dpy;
}
HOOK(eglInitialize, EGLBoolean, EGLDisplay d, EGLint *major, EGLint *minor) {
    REAL(eglInitialize); if (!r_) return EGL_FALSE;
    FP_IN; EGLint ma = 0, mi = 0; EGLBoolean ok = r_(d, &ma, &mi);
    if (ok) {
        REAL(eglQueryString); const char *x = r_ ? r_(d, EGL_EXTENSIONS) : NULL;
        g_surfaceless = has_word(x, "EGL_KHR_surfaceless_context");
        g_fence_sync = has_word(x, "EGL_KHR_fence_sync");
        g_native_buffer = has_word(x, "EGL_ANDROID_get_native_client_buffer") && has_word(x, "EGL_ANDROID_image_native_buffer") && has_word(x, "EGL_KHR_image_base");
        GLOG("EGL %d.%d of the system (%s): the game's OpenGL is forwarded to OpenGL ES; surfaceless contexts %d, fence syncs %d, AHardwareBuffer images %d",
             ma, mi, r_ ? r_(d, EGL_VENDOR) : "?", g_surfaceless, g_fence_sync, g_native_buffer);
    }
    FP_OUT;
    if (major) *major = ma;
    if (minor) *minor = mi;
    return ok;
}
static _Atomic unsigned g_egl_gen;   // eglTerminate's count: a thread's 1x1 pbuffer (eglMakeCurrent) made before the last one is gone with the display's other surfaces
HOOK(eglTerminate, EGLBoolean, EGLDisplay d) {
    REAL(eglTerminate); if (!r_) return EGL_FALSE;
    FP_IN; EGLBoolean ok = r_(d); FP_OUT;
    if (ok) {   // its surfaces are gone with it: their window loans are given back
        atomic_fetch_add(&g_egl_gen, 1);
        pthread_mutex_lock(&g_surf_mu);
        while (g_nsurf) if (g_surf[--g_nsurf].window) vka_guest_end_wsi();
        pthread_mutex_unlock(&g_surf_mu);
    }
    return ok;
}
HOOK(eglReleaseThread, EGLBoolean, void) { REAL(eglReleaseThread); if (!r_) return EGL_FALSE; FP_IN; EGLBoolean ok = r_(); FP_OUT; return ok; }
HOOK(eglGetError, EGLint, void) { REAL(eglGetError); return r_ ? r_() : EGL_NOT_INITIALIZED; }
// NVIDIA's driver takes the desktop GL API with ES shaders; the system's takes ES
HOOK(eglBindAPI, EGLBoolean, uint32_t api) {
    REAL(eglBindAPI); if (!r_) return EGL_FALSE;
    FP_IN; EGLBoolean ok = r_(vkg_api(api)); FP_OUT; return ok;
}
// The game's attributes with the renderable type's (and conformance's) desktop OpenGL bit replaced by the OpenGL ES 3 bit (vka_glattr.h)
HOOK(eglChooseConfig, EGLBoolean, EGLDisplay d, const EGLint *attr, EGLConfig *cfg, EGLint n, EGLint *num) {
    REAL(eglChooseConfig); if (!r_) return EGL_FALSE;
    EGLint a[64]; int k = vkg_config_attrs(attr, a, 64);
    FP_IN; EGLBoolean ok = r_(d, a, cfg, n, num); FP_OUT;
    if (!ok || (num && !*num)) GRED("eglChooseConfig: the system has no configuration for the game's attributes (%d of them)", k);
    return ok;
}
// The game's attributes without the desktop ones (the profile mask, the forward-compatible flag; vka_glattr.h); it asks for version 3
HOOK(eglCreateContext, EGLContext, EGLDisplay d, EGLConfig cfg, EGLContext share, const EGLint *attr) {
    REAL(eglCreateContext); if (!r_) return EGL_NO_CONTEXT;
    EGLint a[64]; vkg_context_attrs(attr, a, 64);
    FP_IN; EGLContext c = r_(d, cfg, share, a); FP_OUT;
    if (c == EGL_NO_CONTEXT) GRED("eglCreateContext failed (%#x)", h_eglGetError());
    return c;
}
static void fba_forget(EGLContext c);
HOOK(eglDestroyContext, EGLBoolean, EGLDisplay d, EGLContext c) {
    REAL(eglDestroyContext); if (!r_) return EGL_FALSE;
    FP_IN; EGLBoolean ok = r_(d, c); FP_OUT;
    if (ok) fba_forget(c);   // its framebuffers go with it: a later context of the same handle must not find them
    return ok;
}
// A context made current with no surface (the game's way: it draws only into framebuffer objects) gets a 1x1 pbuffer of its configuration on this thread. Qualcomm's OpenGL ES takes
// surfaceless contexts but faults reading the default framebuffer's state without one: Scaleform's glGetIntegerv(GL_RED_BITS) (main+0xd87ad4) read address 0x38 in
// libGLESv2_adreno.so (Adreno 740, V@0676.32). With the pbuffer the query answers the configuration's sizes, as the console's driver does for its surfaceless contexts
HOOK(eglMakeCurrent, EGLBoolean, EGLDisplay d, EGLSurface dr, EGLSurface rd, EGLContext c) {
    REAL(eglMakeCurrent); if (!r_) return EGL_FALSE;
    FP_IN;
    if (c != EGL_NO_CONTEXT && dr == EGL_NO_SURFACE && rd == EGL_NO_SURFACE) {
        static _Thread_local EGLSurface pb = EGL_NO_SURFACE; static _Thread_local EGLint pb_id = -1; static _Thread_local unsigned pb_gen;
        if (pb != EGL_NO_SURFACE && pb_gen != atomic_load(&g_egl_gen)) { pb = EGL_NO_SURFACE; pb_id = -1; }   // (eglTerminate destroyed it)
        __typeof__(&eglQueryContext) qc = (__typeof__(&eglQueryContext))sym("eglQueryContext");
        __typeof__(&eglChooseConfig) choose = (__typeof__(&eglChooseConfig))sym("eglChooseConfig");
        __typeof__(&eglCreatePbufferSurface) mk = (__typeof__(&eglCreatePbufferSurface))sym("eglCreatePbufferSurface");
        EGLint id = -1, n = 0; EGLConfig cfg = NULL;
        if (qc && choose && mk && qc(d, c, EGL_CONFIG_ID, &id) && (pb == EGL_NO_SURFACE || id != pb_id)) {   // (one pbuffer a thread: the contexts of one configuration share it)
            const EGLint q[] = {EGL_CONFIG_ID, id, EGL_NONE}, one[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
            unsigned gen = atomic_load(&g_egl_gen);   // (read before the pbuffer is made: an eglTerminate in between leaves it stamped stale)
            EGLSurface s = choose(d, q, &cfg, 1, &n) && n ? mk(d, cfg, one) : EGL_NO_SURFACE;
            if (s != EGL_NO_SURFACE) {   // the previous configuration's pbuffer goes (EGL keeps it until it is no longer current on this thread)
                __typeof__(&eglDestroySurface) ds = (__typeof__(&eglDestroySurface))sym("eglDestroySurface");
                if (pb != EGL_NO_SURFACE && ds) ds(d, pb);
                pb = s; pb_id = id; pb_gen = gen;
            }
            else GRED("no 1x1 pbuffer for configuration %d (%#x): the context is made current without a surface", id, h_eglGetError());
        }
        if (pb != EGL_NO_SURFACE && id == pb_id) dr = rd = pb;
    }
    EGLBoolean ok = r_(d, dr, rd, c);
    if (ok && c != EGL_NO_CONTEXT) {
        static _Atomic int told;
        __typeof__(&glGetString) gs = (__typeof__(&glGetString))sym("glGetString");
        if (gs && !atomic_exchange(&told, 1)) GLOG("context current: %s, %s%s", (const char *)gs(GL_VERSION), (const char *)gs(GL_RENDERER), dr == EGL_NO_SURFACE ? " (a 1x1 pbuffer stands for the game's missing surface)" : " (the game's own surface)");
        if (dr != EGL_NO_SURFACE) {
            static _Atomic int told_s;
            if (!atomic_exchange(&told_s, 1)) GLOG("the game made its own surface current: it draws to it, not to a 1x1 pbuffer");
        }
        static _Atomic int told_ext;
        if (gs && !atomic_exchange(&told_ext, 1)) {
            // PEANUTS diagnostic: the driver's GL ES extensions, so a missing compressed format can be told from a missing translation
            __typeof__(&glGetIntegerv) gi = (__typeof__(&glGetIntegerv))sym("glGetIntegerv");
            __typeof__(&glGetStringi) gsi = (__typeof__(&glGetStringi))sym("glGetStringi");
            GLint ne = 0; char line[2048] = "";
            if (gi && gsi) { gi(GL_NUM_EXTENSIONS, &ne); for (GLint i = 0; i < ne && strlen(line) < 1800; i++) { const char *e = (const char *)gsi(GL_EXTENSIONS, i); if (e) { if (line[0]) strncat(line, " ", sizeof line - strlen(line) - 1); strncat(line, e, sizeof line - strlen(line) - 1); } } }
            GLOG("GL ES extensions (%d): %s", ne, line);
        }
    }
    FP_OUT;
    return ok;
}

// ---------- Surfaces ----------
// A GL-only game (vka_dev.c: its main imports EGL and no nvnBootstrapLoader) has no NVN present path: it draws with EGL on the vi layer's native window.
// The system's EGL presents to the launcher's window, borrowed through the guest-window loan (vk_android.h: the same one guest Vulkan uses; no present thread
// exists to own it). The game's own native-window handle (vi::GetNativeWindow's static object) is a token, not an ANativeWindow: eglCreateWindowSurface uses
// the loan, not it.
HOOK(eglGetConfigAttrib, EGLBoolean, EGLDisplay d, EGLConfig cfg, EGLint attr, EGLint *val) {
    REAL(eglGetConfigAttrib); if (!r_) return EGL_FALSE;
    FP_IN; EGLBoolean ok = r_(d, cfg, attr, val); FP_OUT; return ok;
}
HOOK(eglCreateWindowSurface, EGLSurface, EGLDisplay d, EGLConfig cfg, void *win, const EGLint *attr) {
    REAL(eglCreateWindowSurface); if (!r_) return EGL_NO_SURFACE;
    (void)win;   // a token from vi::GetNativeWindow, not an ANativeWindow
    uint64_t epoch = 0; ANativeWindow *w = vka_guest_acquire_window(&epoch);
    if (!w) { GRED("eglCreateWindowSurface: the launcher's window is not free: no surface is drawn to"); return EGL_NO_SURFACE; }
    FP_IN; EGLSurface s = r_(d, cfg, w, attr); FP_OUT;
    if (s == EGL_NO_SURFACE) { vka_guest_end_wsi(); GRED("eglCreateWindowSurface: the system's EGL refused the window (%#x)", h_eglGetError()); return s; }
    surf_add(s, 1);
    GLOG("window surface on the launcher's window (%dx%d)", ANativeWindow_getWidth(w), ANativeWindow_getHeight(w));
    return s;
}
HOOK(eglCreatePbufferSurface, EGLSurface, EGLDisplay d, EGLConfig cfg, const EGLint *attr) {
    REAL(eglCreatePbufferSurface); if (!r_) return EGL_NO_SURFACE;
    FP_IN; EGLSurface s = r_(d, cfg, attr); FP_OUT;
    if (s != EGL_NO_SURFACE) surf_add(s, 0);
    return s;
}
HOOK(eglDestroySurface, EGLBoolean, EGLDisplay d, EGLSurface s) {
    REAL(eglDestroySurface); if (!r_) return EGL_FALSE;
    FP_IN; EGLBoolean ok = r_(d, s); FP_OUT;
    if (ok && surf_take(s)) vka_guest_end_wsi();
    return ok;
}
HOOK(eglQuerySurface, EGLBoolean, EGLDisplay d, EGLSurface s, EGLint attr, EGLint *val) {
    REAL(eglQuerySurface); if (!r_) return EGL_FALSE;
    FP_IN; EGLBoolean ok = r_(d, s, attr, val); FP_OUT; return ok;
}
HOOK(eglSwapInterval, EGLBoolean, EGLDisplay d, EGLint i) {
    REAL(eglSwapInterval); if (!r_) return EGL_FALSE;
    FP_IN; EGLBoolean ok = r_(d, i); FP_OUT; return ok;
}
HOOK(eglGetCurrentSurface, EGLSurface, EGLint readdraw) {
    REAL(eglGetCurrentSurface); return r_ ? r_(readdraw) : EGL_NO_SURFACE;
}
HOOK(eglGetCurrentContext, EGLContext, void) {
    REAL(eglGetCurrentContext); return r_ ? r_() : EGL_NO_CONTEXT;
}
HOOK(eglSwapBuffers, EGLBoolean, EGLDisplay d, EGLSurface s) {
    REAL(eglSwapBuffers); if (!r_) return EGL_FALSE;
    static _Atomic int n;
    int k = atomic_fetch_add(&n, 1) + 1;
    if (k <= 3) {
        // PEANUTS diagnostic: what the frame put in the surface, before it is handed to the compositor
        __typeof__(&glGetIntegerv) gi = (__typeof__(&glGetIntegerv))sym("glGetIntegerv");
        __typeof__(&glReadPixels) rp = (__typeof__(&glReadPixels))sym("glReadPixels");
        if (gi && rp) {
            GLint fbo = -1, vp[4] = {0}; gi(GL_DRAW_FRAMEBUFFER_BINDING, &fbo); gi(GL_VIEWPORT, vp);
            unsigned char a[4] = {0}, b[4] = {0};
            rp(960, 540, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, a);
            rp(100, 100, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, b);
            GLOG("swap #%d: fbo %d viewport %d,%d %dx%d; pixel (960,540) %u,%u,%u,%u (100,100) %u,%u,%u,%u", k, fbo, vp[0], vp[1], vp[2], vp[3], a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3]);
        }
        { static _Atomic int warned; GLenum e = take_error(); if (e && atomic_fetch_add(&warned, 1) < 8) GLOG("a GL error before swap #%d: %#x", k, e); }
        if (k == 1 && g_blit_tex) {
            // PEANUTS diagnostic: the final blit's source texture read on its own, so a black frame can be placed in the engine or in the blit
            __typeof__(&glGenFramebuffers) gf = (__typeof__(&glGenFramebuffers))sym("glGenFramebuffers");
            __typeof__(&glDeleteFramebuffers) df = (__typeof__(&glDeleteFramebuffers))sym("glDeleteFramebuffers");
            __typeof__(&glCheckFramebufferStatus) cf = (__typeof__(&glCheckFramebufferStatus))sym("glCheckFramebufferStatus");
            __typeof__(&glBindFramebuffer) bf = (__typeof__(&glBindFramebuffer))sym("glBindFramebuffer");
            __typeof__(&glFramebufferTexture2D) ft = (__typeof__(&glFramebufferTexture2D))sym("glFramebufferTexture2D");
            if (gf && cf && bf && ft && gi) {
                GLint rfbo = 0; gi(GL_READ_FRAMEBUFFER_BINDING, &rfbo);
                GLuint fb = 0; gf(1, &fb);
                bf(GL_READ_FRAMEBUFFER, fb);
                ft(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_blit_tex, 0);
                GLenum st = cf(GL_READ_FRAMEBUFFER);
                unsigned char t[4] = {0};
                if (st == GL_FRAMEBUFFER_COMPLETE) rp(g_blit_w / 2, g_blit_h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, t);
                bf(GL_READ_FRAMEBUFFER, (GLuint)rfbo);
                if (df) df(1, &fb);
                GLOG("blit source texture %u center: %u,%u,%u,%u (fbo status %#x)", g_blit_tex, t[0], t[1], t[2], t[3], st);
            }
        }
    }
    FP_IN; EGLBoolean ok = r_(d, s); FP_OUT;
    if (k <= 3 || !(k % 600)) GLOG("eglSwapBuffers #%d: %s", k, ok ? "presented" : "failed");
    return ok;
}
HOOK(eglWaitClient, EGLBoolean, void) {
    REAL(eglWaitClient); if (!r_) return EGL_FALSE;
    FP_IN; EGLBoolean ok = r_(); FP_OUT; return ok;
}

// ---------- The shared image ----------
// A GL texture an NVN texture names (nvn_gl_tex_desc), and the textures of NVN that show it (nvn_gl_tex_bind)
typedef struct { GLuint game, ours; AHardwareBuffer *ahb; EGLImageKHR img; uint32_t w, h; } share_t;
typedef struct { uint64_t serial; AHardwareBuffer *ahb; } bind_t;
typedef struct { EGLContext ctx; GLuint fbo; GLenum att; GLuint tex; GLint level; } fbatt_t;   // the game's glFramebufferTexture2D calls: re-attached when their texture becomes shared
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static share_t g_sh[8]; static int g_nsh;
static bind_t g_bind[32]; static int g_nbind;
static fbatt_t g_fba[64]; static int g_nfba;
static _Atomic int g_any_share;   // a share exists: the name-taking calls look names up
static _Atomic int g_any_bind;    // an NVN texture of a GL texture was made: nvn_gl_tex_release looks serials up (other games never take g_mu there)
static _Thread_local GLenum g_pend_err;   // an error this layer's own check took from the driver, given to the game's next glGetError

// PEANUTS diagnostic: the distinct pixel formats the game names (upload, render buffer, storage), once each with its call site
static int trace_fmt(const char *what, uint32_t a, uint32_t b, uint32_t c, int w, int h) {
    static uint32_t seen[48][3]; static int n; int fresh = 0;
    pthread_mutex_lock(&g_mu);
    int i = 0; for (; i < n; i++) if (seen[i][0] == a && seen[i][1] == b && seen[i][2] == c) break;
    if (i == n && n < 48) { seen[n][0] = a; seen[n][1] = b; seen[n][2] = c; n++; fresh = 1; }
    pthread_mutex_unlock(&g_mu);
    if (fresh) GLOG("%s format %#x / %#x / %#x (%dx%d)", what, a, b, c, w, h);
    return fresh;
}
// A desktop-only internal format the system's OpenGL ES names differently: GL_DEPTH_STENCIL (0x84f9) is ES's GL_DEPTH24_STENCIL8.
static GLint es_ifmt(GLint f) { return f == 0x84f9 ? 0x88f0 : f; }

static void fba_forget(EGLContext c) {
    pthread_mutex_lock(&g_mu);
    for (int i = 0; i < g_nfba; i++) if (g_fba[i].ctx == c) g_fba[i--] = g_fba[--g_nfba];
    pthread_mutex_unlock(&g_mu);
}
static GLuint ours_of(GLuint game) {   // caller holds g_mu
    for (int i = 0; i < g_nsh; i++) if (g_sh[i].game == game) return g_sh[i].ours;
    return game;
}
static GLuint remap(GLuint name) {
    if (!name || !atomic_load_explicit(&g_any_share, memory_order_acquire)) return name;
    pthread_mutex_lock(&g_mu); GLuint r = ours_of(name); pthread_mutex_unlock(&g_mu); return r;
}

typedef struct {
    __typeof__(&glGetIntegerv) GetIntegerv; __typeof__(&glBindTexture) BindTexture; __typeof__(&glGetTexLevelParameteriv) GetTexLevelParameteriv;
    __typeof__(&glGetTexParameteriv) GetTexParameteriv; __typeof__(&glTexParameteri) TexParameteri; __typeof__(&glGenTextures) GenTextures; __typeof__(&glDeleteTextures) DeleteTextures;
    __typeof__(&glCopyImageSubData) CopyImageSubData; __typeof__(&glBindFramebuffer) BindFramebuffer; __typeof__(&glFramebufferTexture2D) FramebufferTexture2D;
    __typeof__(&glGetError) GetError; __typeof__(&glFlush) Flush; __typeof__(&glFinish) Finish;
    PFNGLEGLIMAGETARGETTEXSTORAGEEXTPROC ImageTexStorage; PFNGLEGLIMAGETARGETTEXTURE2DOESPROC ImageTexture2D;
    PFNEGLGETNATIVECLIENTBUFFERANDROIDPROC NativeClientBuffer; PFNEGLCREATEIMAGEKHRPROC CreateImage; PFNEGLDESTROYIMAGEKHRPROC DestroyImage;
    PFNEGLCREATESYNCKHRPROC CreateSync; PFNEGLCLIENTWAITSYNCKHRPROC ClientWaitSync; PFNEGLDESTROYSYNCKHRPROC DestroySync;
    __typeof__(&eglGetCurrentContext) CurrentContext;
} glfn_t;
static glfn_t G;
static pthread_once_t g_fn_once = PTHREAD_ONCE_INIT;
static void fn_load(void) {
#define L(f, n) G.f = (__typeof__(G.f))sym(n)
    L(GetIntegerv, "glGetIntegerv"); L(BindTexture, "glBindTexture"); L(GetTexLevelParameteriv, "glGetTexLevelParameteriv"); L(GetTexParameteriv, "glGetTexParameteriv");
    L(TexParameteri, "glTexParameteri"); L(GenTextures, "glGenTextures"); L(DeleteTextures, "glDeleteTextures"); L(CopyImageSubData, "glCopyImageSubData");
    L(BindFramebuffer, "glBindFramebuffer"); L(FramebufferTexture2D, "glFramebufferTexture2D"); L(GetError, "glGetError"); L(Flush, "glFlush"); L(Finish, "glFinish");
    L(ImageTexStorage, "glEGLImageTargetTexStorageEXT"); L(ImageTexture2D, "glEGLImageTargetTexture2DOES");
    L(NativeClientBuffer, "eglGetNativeClientBufferANDROID"); L(CreateImage, "eglCreateImageKHR"); L(DestroyImage, "eglDestroyImageKHR");
    L(CreateSync, "eglCreateSyncKHR"); L(ClientWaitSync, "eglClientWaitSyncKHR"); L(DestroySync, "eglDestroySyncKHR"); L(CurrentContext, "eglGetCurrentContext");
#undef L
}
// The error this layer's own call made, after the game's pending ones are cleared (an old error would be mistaken for this call's)
static GLenum take_error(void) {
    GLenum e = 0; if (!G.GetError) return 0;
    for (int i = 0; i < 16; i++) { GLenum x = G.GetError(); if (!x) break; e = x; }
    return e;
}

static void share_free(share_t *s) {   // caller holds g_mu, with a context current (GL objects); the NVN textures' imports keep their own references to the buffer
    if (s->ours && G.DeleteTextures) G.DeleteTextures(1, &s->ours);
    if (s->img != EGL_NO_IMAGE_KHR && G.DestroyImage) G.DestroyImage(g_dpy, s->img);
    if (s->ahb) AHardwareBuffer_release(s->ahb);
    *s = g_sh[--g_nsh];
}
// The game's texture name -> a GL texture over a new AHardwareBuffer of its size, with its content; the game's FBOs that attach it attach ours. Caller holds g_mu
static share_t *share_make(GLuint game, uint32_t w, uint32_t h) {
    if (g_nsh == (int)(sizeof g_sh / sizeof *g_sh)) { GRED("more than %d GL textures shared with NVN at once: not shared", g_nsh); return NULL; }
    if (!g_native_buffer || !G.NativeClientBuffer || !G.CreateImage || !(G.ImageTexStorage || G.ImageTexture2D)) {
        GRED("the system's EGL cannot make an image of an AHardwareBuffer: GL texture %u is not shared with NVN (its NVN texture stays empty)", game); return NULL; }
    // CPU_READ_RARELY: a linear buffer (Qualcomm's allocator compresses GPU-only RGBA8 buffers), the one layout both GL and Vulkan drivers read the same way without metadata
    AHardwareBuffer_Desc ad = {.width = w, .height = h, .layers = 1, .format = AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM,
                               .usage = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT | AHARDWAREBUFFER_USAGE_CPU_READ_RARELY};
    share_t s = {.game = game, .img = EGL_NO_IMAGE_KHR, .w = w, .h = h};
    int e = AHardwareBuffer_allocate(&ad, &s.ahb);
    if (e || !s.ahb) { GRED("AHardwareBuffer_allocate %ux%u RGBA8: %d: GL texture %u is not shared with NVN", w, h, e, game); return NULL; }
    const EGLint ia[] = {EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};
    s.img = G.CreateImage(g_dpy, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, G.NativeClientBuffer(s.ahb), ia);
    if (s.img == EGL_NO_IMAGE_KHR) { GRED("eglCreateImageKHR of an AHardwareBuffer failed (%#x): GL texture %u is not shared with NVN", h_eglGetError(), game); AHardwareBuffer_release(s.ahb); return NULL; }
    GLint was = 0, minf = GL_LINEAR, magf = GL_LINEAR, ws = GL_CLAMP_TO_EDGE, wt = GL_CLAMP_TO_EDGE;
    G.GetIntegerv(GL_TEXTURE_BINDING_2D, &was);
    G.BindTexture(GL_TEXTURE_2D, game);
    G.GetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minf); G.GetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magf);
    G.GetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &ws); G.GetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wt);
    G.GenTextures(1, &s.ours);
    G.BindTexture(GL_TEXTURE_2D, s.ours);
    if (G.ImageTexStorage) G.ImageTexStorage(GL_TEXTURE_2D, s.img, NULL); else G.ImageTexture2D(GL_TEXTURE_2D, s.img);   // immutable like the game's own (glTexStorage2D), where the driver can
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minf); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magf);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, ws); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wt);
    G.BindTexture(GL_TEXTURE_2D, (GLuint)was);
    GLenum err = G.GetError();
    if (err) { GRED("the GL texture over the AHardwareBuffer: GL error %#x: GL texture %u is not shared with NVN", err, game); g_sh[g_nsh++] = s; share_free(&g_sh[g_nsh - 1]); return NULL; }
    if (G.CopyImageSubData) G.CopyImageSubData(game, GL_TEXTURE_2D, 0, 0, 0, 0, s.ours, GL_TEXTURE_2D, 0, 0, 0, 0, (GLsizei)w, (GLsizei)h, 1);   // what the game drew into it so far (its clear)
    // The game's framebuffers of this context that attach its texture attach ours (both bindings restored)
    EGLContext ctx = G.CurrentContext(); GLint dfb = 0, rfb = 0; int moved = 0;
    G.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &dfb); G.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &rfb);
    for (int i = 0; i < g_nfba; i++) if (g_fba[i].tex == game) {
        if (g_fba[i].ctx != ctx) { GRED("GL texture %u is attached to a framebuffer of another context: that framebuffer keeps drawing into the unshared texture", game); continue; }
        G.BindFramebuffer(GL_FRAMEBUFFER, g_fba[i].fbo); G.FramebufferTexture2D(GL_FRAMEBUFFER, g_fba[i].att, GL_TEXTURE_2D, s.ours, g_fba[i].level); moved++;
    }
    G.BindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)dfb); G.BindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)rfb);
    if ((err = G.GetError())) GRED("sharing GL texture %u: GL error %#x after the copy and %d framebuffer attachments", game, err, moved);
    g_sh[g_nsh++] = s; atomic_store_explicit(&g_any_share, 1, memory_order_release);
    GLOG("GL texture %u (%ux%u RGBA8) shared with NVN through an AHardwareBuffer: GL draws into texture %u over it (%d framebuffer attachments moved)", game, w, h, s.ours, moved);
    return &g_sh[g_nsh - 1];
}

// hle_nvn.c calls these on the game thread's own stack; the parts that call into the system's drivers (gralloc, EGL, GL) run on its big host stack, as the hooked functions do
#define BIG(fn, ret, ...) static ret fn(__VA_ARGS__) __attribute__((used)); GLSTUB(fn)
BIG(tex_desc, int, uint32_t name, nvn_texdesc *d);
BIG(sync_from_gl, uint64_t, const void *glsync);
BIG(sync_wait, int, uint64_t h, uint64_t timeout_ns);
BIG(sync_free, void, uint64_t h);
int nvn_gl_tex_desc(uint32_t name, nvn_texdesc *d) { return ((int (*)(uint32_t, nvn_texdesc *))(const void *)tex_desc_bs)(name, d); }
uint64_t nvn_gl_sync_from_gl(const void *glsync) { return ((uint64_t (*)(const void *))(const void *)sync_from_gl_bs)(glsync); }
int nvn_gl_sync_wait(uint64_t h, uint64_t timeout_ns) { return ((int (*)(uint64_t, uint64_t))(const void *)sync_wait_bs)(h, timeout_ns); }
void nvn_gl_sync_free(uint64_t h) { ((void (*)(uint64_t))(const void *)sync_free_bs)(h); }

// hle_nvn.c: the NVN description of the GL texture `name` (TextureBuilderSetGLTextureName), and the shared image made for it
static int tex_desc(uint32_t name, nvn_texdesc *d) {
    pthread_once(&g_fn_once, fn_load);
    if (!G.CurrentContext || G.CurrentContext() == EGL_NO_CONTEXT || !G.GetTexLevelParameteriv) { GRED("TextureBuilderSetGLTextureName(%u) with no GL context current on the thread: not shared", name); return 0; }
    FP_IN;
    pthread_mutex_lock(&g_mu);
    share_t *s = NULL; for (int i = 0; i < g_nsh; i++) if (g_sh[i].game == name) s = &g_sh[i];
    GLint w = 0, h = 0, fmt = 0, lv = 1, was = 0;
    if (!s) {
        // errors the game has pending stay the game's (its next glGetError gets the first), and this layer's checks below see only their own
        for (int k = 0; k < 8 && G.GetError; k++) { GLenum pre = G.GetError(); if (!pre) break; if (!g_pend_err) g_pend_err = pre; }
        G.GetIntegerv(GL_TEXTURE_BINDING_2D, &was); G.BindTexture(GL_TEXTURE_2D, name);
        G.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w); G.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
        G.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &fmt); G.GetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_IMMUTABLE_LEVELS, &lv);
        G.BindTexture(GL_TEXTURE_2D, (GLuint)was);
        GLenum err = G.GetError();
        if (err || w <= 0 || h <= 0) GRED("TextureBuilderSetGLTextureName(%u): not a 2D texture with storage (GL error %#x, %dx%d): not shared", name, err, w, h);
        else if (fmt != GL_RGBA8) GRED("TextureBuilderSetGLTextureName(%u): internal format %#x: only GL_RGBA8 is shared", name, fmt);
        else { if (lv > 1) GRED("GL texture %u has %d levels: only level 0 is shared with NVN", name, lv); s = share_make(name, (uint32_t)w, (uint32_t)h); }
    }
    if (s) { d->target = NVN_TEXTURE_TARGET_2D; d->format = NVN_FORMAT_RGBA8; d->width = s->w; d->height = s->h; d->depth = 1; d->levels = 1; d->samples = 0; d->stride = 0; }
    pthread_mutex_unlock(&g_mu);
    FP_OUT;
    return s != NULL;
}
void nvn_gl_tex_bind(uint64_t serial, uint32_t name) {
    pthread_mutex_lock(&g_mu);
    share_t *s = NULL; for (int i = 0; i < g_nsh; i++) if (g_sh[i].game == name) s = &g_sh[i];
    if (s && g_nbind < (int)(sizeof g_bind / sizeof *g_bind)) { AHardwareBuffer_acquire(s->ahb); g_bind[g_nbind++] = (bind_t){serial, s->ahb}; atomic_store(&g_any_bind, 1); }
    else if (s) GRED("more than %d NVN textures of GL textures: serial %llu stays empty", g_nbind, (unsigned long long)serial);
    pthread_mutex_unlock(&g_mu);
    if (s && !V.gl_ahb) GRED("the Vulkan driver cannot import AHardwareBuffers (VK_ANDROID_external_memory_android_hardware_buffer): NVN shows nothing of GL texture %u", name);
}
void nvn_gl_tex_release(uint64_t serial) {
    if (!atomic_load_explicit(&g_any_bind, memory_order_acquire)) return;   // (every TextureFinalize of every game comes here)
    pthread_mutex_lock(&g_mu);
    for (int i = 0; i < g_nbind; i++) if (g_bind[i].serial == serial) { AHardwareBuffer_release(g_bind[i].ahb); g_bind[i--] = g_bind[--g_nbind]; }
    pthread_mutex_unlock(&g_mu);
}
// vka_tex.c: the buffer of an NVN texture made from a GL texture, acquired (the caller releases it); NULL for any other texture
AHardwareBuffer *vka_gl_ahb(uint64_t serial) {
    AHardwareBuffer *b = NULL;
    pthread_mutex_lock(&g_mu);
    for (int i = 0; i < g_nbind && !b; i++) if (g_bind[i].serial == serial) { b = g_bind[i].ahb; AHardwareBuffer_acquire(b); }
    pthread_mutex_unlock(&g_mu);
    return b;
}

// ---------- Syncs ----------
// GL -> NVN: an EGL fence right after the game's glFenceSync and glFlush (the same point in the GL stream). Without fence syncs: glFinish here, and a handle that is already signalled
#define SYNC_DONE 1u
static uint64_t sync_from_gl(const void *glsync) {
    (void)glsync;
    pthread_once(&g_fn_once, fn_load);
    FP_IN; uint64_t h = 0;
    EGLSyncKHR s = g_fence_sync && G.CreateSync ? G.CreateSync(g_dpy, EGL_SYNC_FENCE_KHR, NULL) : EGL_NO_SYNC_KHR;
    if (s != EGL_NO_SYNC_KHR) { if (G.Flush) G.Flush(); h = (uint64_t)(uintptr_t)s; }
    else { GRED("no EGL fence sync (%#x): GL finishes on the CPU at every SyncInitializeFromFencedGLSync", h_eglGetError()); if (G.Finish) G.Finish(); h = SYNC_DONE; }
    FP_OUT;
    return h;
}
static int sync_wait(uint64_t h, uint64_t timeout_ns) {
    if (h == SYNC_DONE) return 1;
    if (!h || !G.ClientWaitSync) return 0;
    FP_IN; EGLint r = G.ClientWaitSync(g_dpy, (EGLSyncKHR)(uintptr_t)h, 0, timeout_ns == UINT64_MAX ? EGL_FOREVER_KHR : (EGLTimeKHR)timeout_ns); FP_OUT;
    if (r == EGL_FALSE) GRED("eglClientWaitSyncKHR failed (%#x)", h_eglGetError());
    return r == EGL_CONDITION_SATISFIED_KHR;
}
static void sync_free(uint64_t h) { if (h && h != SYNC_DONE && G.DestroySync) { FP_IN; G.DestroySync(g_dpy, (EGLSyncKHR)(uintptr_t)h); FP_OUT; } }

// NVN -> GL: GLsync handles of this layer, which glWaitSync / glClientWaitSync / glDeleteSync / glIsSync recognize by address; any other GLsync is the system's
typedef struct { uint64_t fence; uint32_t fenced, used; } nsync_t;
static nsync_t g_ns[64];
static nsync_t *ns_of(const void *p) { return (const char *)p >= (const char *)g_ns && (const char *)p < (const char *)(g_ns + 64) ? (nsync_t *)p : NULL; }
uint64_t nvn_gl_sync_to_gl(uint64_t fence, uint32_t fenced) {
    pthread_mutex_lock(&g_mu);
    nsync_t *s = NULL; for (int i = 0; i < 64 && !s; i++) if (!g_ns[i].used) s = &g_ns[i];
    if (s) *s = (nsync_t){fence, fenced, 1};
    pthread_mutex_unlock(&g_mu);
    if (!s) GRED("SyncCreateGLSync: 64 of its GL syncs are alive (the game deletes none?): no more");
    return (uint64_t)(uintptr_t)s;
}
static int ns_wait(const nsync_t *s, uint64_t timeout_ns) { return s->fenced == 2 ? mtl_wait_acq(s->fence, timeout_ns) : mtl_wait(s->fence, timeout_ns); }

// ---------- GL ----------
HOOK(glGetError, GLenum, void) {
    if (g_pend_err) { GLenum e = g_pend_err; g_pend_err = 0; return e; }
    REAL(glGetError); if (!r_) return GL_NO_ERROR;
    FP_IN; GLenum e = r_(); FP_OUT; return e;
}
HOOK(glBindTexture, void, GLenum target, GLuint name) { REAL(glBindTexture); if (!r_) return; FP_IN; r_(target, remap(name)); FP_OUT; }
HOOK(glFramebufferTexture2D, void, GLenum target, GLenum att, GLenum textarget, GLuint tex, GLint level) {
    REAL(glFramebufferTexture2D); if (!r_) return;
    pthread_once(&g_fn_once, fn_load);
    FP_IN;
    GLint fbo = 0; G.GetIntegerv(target == GL_READ_FRAMEBUFFER ? GL_READ_FRAMEBUFFER_BINDING : GL_DRAW_FRAMEBUFFER_BINDING, &fbo);
    EGLContext ctx = G.CurrentContext ? G.CurrentContext() : EGL_NO_CONTEXT;
    pthread_mutex_lock(&g_mu);
    int i = 0; while (i < g_nfba && !(g_fba[i].ctx == ctx && g_fba[i].fbo == (GLuint)fbo && g_fba[i].att == att)) i++;
    if (tex && i == g_nfba && g_nfba < 64) g_nfba++;
    if (tex && i < g_nfba) g_fba[i] = (fbatt_t){ctx, (GLuint)fbo, att, tex, level};
    else if (!tex && i < g_nfba) g_fba[i] = g_fba[--g_nfba];
    GLuint t = ours_of(tex);
    pthread_mutex_unlock(&g_mu);
    r_(target, att, textarget, t, level);
    FP_OUT;
}
HOOK(glDeleteFramebuffers, void, GLsizei n, const GLuint *fbs) {
    REAL(glDeleteFramebuffers); if (!r_) return;
    pthread_once(&g_fn_once, fn_load);
    EGLContext ctx = G.CurrentContext ? G.CurrentContext() : EGL_NO_CONTEXT;
    pthread_mutex_lock(&g_mu);
    for (GLsizei k = 0; k < n && fbs; k++) for (int i = 0; i < g_nfba; i++) if (g_fba[i].ctx == ctx && g_fba[i].fbo == fbs[k]) g_fba[i--] = g_fba[--g_nfba];
    pthread_mutex_unlock(&g_mu);
    FP_IN; r_(n, fbs); FP_OUT;
}
// The game's texture goes, and with it a shared one over it (the NVN texture's image keeps its own reference to the buffer until the game finalizes it)
HOOK(glDeleteTextures, void, GLsizei n, const GLuint *names) {
    REAL(glDeleteTextures); if (!r_) return;
    FP_IN;
    if (atomic_load_explicit(&g_any_share, memory_order_acquire)) {
        pthread_once(&g_fn_once, fn_load);
        pthread_mutex_lock(&g_mu);
        for (GLsizei k = 0; k < n && names; k++) {
            for (int i = 0; i < g_nsh; i++) if (g_sh[i].game == names[k]) { GLOG("GL texture %u deleted: its shared image goes", names[k]); share_free(&g_sh[i]); break; }
            for (int i = 0; i < g_nfba; i++) if (g_fba[i].tex == names[k]) g_fba[i--] = g_fba[--g_nfba];
        }
        pthread_mutex_unlock(&g_mu);
    }
    r_(n, names);
    FP_OUT;
}
// The game's syncs are the system's; this layer's own (SyncCreateGLSync) wait for an NVN fence on the CPU
HOOK(glWaitSync, void, GLsync s, GLbitfield flags, GLuint64 timeout) {
    nsync_t *o = ns_of(s);
    if (o) { if (!ns_wait(o, 5000000000ull)) GRED("glWaitSync on an NVN fence: not reached in 5 s, GL goes on"); return; }
    REAL(glWaitSync); if (!r_) return; FP_IN; r_(s, flags, timeout); FP_OUT;
}
HOOK(glClientWaitSync, GLenum, GLsync s, GLbitfield flags, GLuint64 timeout) {
    nsync_t *o = ns_of(s);
    if (o) return ns_wait(o, 0) ? GL_ALREADY_SIGNALED : ns_wait(o, timeout) ? GL_CONDITION_SATISFIED : GL_TIMEOUT_EXPIRED;
    REAL(glClientWaitSync); if (!r_) return GL_WAIT_FAILED; FP_IN; GLenum r = r_(s, flags, timeout); FP_OUT; return r;
}
HOOK(glDeleteSync, void, GLsync s) {
    nsync_t *o = ns_of(s);
    if (o) { pthread_mutex_lock(&g_mu); o->used = 0; pthread_mutex_unlock(&g_mu); return; }
    REAL(glDeleteSync); if (!r_) return; FP_IN; r_(s); FP_OUT;
}
HOOK(glIsSync, GLboolean, GLsync s) { if (ns_of(s)) return ns_of(s)->used ? GL_TRUE : GL_FALSE; REAL(glIsSync); if (!r_) return GL_FALSE; FP_IN; GLboolean r = r_(s); FP_OUT; return r; }
// A compressed format the system's driver lacks (the console's driver had BC): said once per format, the error kept for the game's glGetError
HOOK(glCompressedTexImage2D, void, GLenum target, GLint level, GLenum fmt, GLsizei w, GLsizei h, GLint border, GLsizei size, const void *data) {
    REAL(glCompressedTexImage2D); if (!r_) return;
    pthread_once(&g_fn_once, fn_load);
    take_error();   // PEANUTS diagnostic: an older error must not be read as this call's
    FP_IN; r_(target, level, fmt, w, h, border, size, data); GLenum e = G.GetError ? G.GetError() : 0; FP_OUT;
    trace_fmt("glCompressedTexImage2D", fmt, 0, 0, w, h);   // PEANUTS diagnostic: every format the game ships, taken or not
    if (e) {
        static uint32_t seen[16]; static int nseen; int k = 0;
        pthread_mutex_lock(&g_mu); while (k < nseen && seen[k] != fmt) k++; int fresh = k == nseen && nseen < 16; if (fresh) seen[nseen++] = fmt; pthread_mutex_unlock(&g_mu);
        if (fresh) LOG("[RED] [gl] glCompressedTexImage2D format %#x %dx%d: GL error %#x (the system's OpenGL ES may not have the format)", fmt, w, h, e);
        if (!g_pend_err) g_pend_err = e;
        // PEANUTS diagnostic: a magenta placeholder of the same size, so the rest of the frame can be judged while BC formats are not translated
        __typeof__(&glTexImage2D) ti = (__typeof__(&glTexImage2D))sym("glTexImage2D");
        if (ti && level == 0 && w > 0 && h > 0 && w <= 4096 && h <= 4096) {
            size_t bytes = (size_t)w * h * 4; void *px = malloc(bytes);
            if (px) { memset(px, 0, bytes); for (size_t i = 0; i < bytes; i += 4) { ((unsigned char *)px)[i] = 255; ((unsigned char *)px)[i + 1] = 0; ((unsigned char *)px)[i + 2] = 255; ((unsigned char *)px)[i + 3] = 255; }
                ti(target, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); free(px); }
        }
    }
}
// A shader the system's OpenGL ES refuses: the first three, with the driver's log (a game written for the console's desktop GL driver can name GLSL it does not take)
HOOK(glCompileShader, void, GLuint s) {
    REAL(glCompileShader); if (!r_) return; FP_IN; r_(s); FP_OUT;
    __typeof__(&glGetShaderiv) gv = (__typeof__(&glGetShaderiv))sym("glGetShaderiv");
    __typeof__(&glGetShaderInfoLog) gl = (__typeof__(&glGetShaderInfoLog))sym("glGetShaderInfoLog");
    GLint ok = 1; static _Atomic int told, nok;
    if (gv && gl) { gv(s, GL_COMPILE_STATUS, &ok); }
    if (ok && atomic_fetch_add(&nok, 1) < 3) GLOG("glCompileShader: shader %u compiled", s);
    if (!ok && atomic_fetch_add(&told, 1) < 3) {
        char log[400] = ""; GLsizei n = 0; gl(s, sizeof log - 1, &n, log); log[n < 399 ? n : 399] = 0;
        GRED("glCompileShader failed: %s", log);
    }
}
HOOK(glLinkProgram, void, GLuint p) {
    REAL(glLinkProgram); if (!r_) return; FP_IN; r_(p); FP_OUT;
    __typeof__(&glGetProgramiv) gv = (__typeof__(&glGetProgramiv))sym("glGetProgramiv");
    __typeof__(&glGetProgramInfoLog) gl = (__typeof__(&glGetProgramInfoLog))sym("glGetProgramInfoLog");
    GLint ok = 1; static _Atomic int told;
    if (gv && gl) { gv(p, GL_LINK_STATUS, &ok); }
    if (!ok && atomic_fetch_add(&told, 1) < 3) {
        char log[400] = ""; GLsizei n = 0; gl(p, sizeof log - 1, &n, log); log[n < 399 ? n : 399] = 0;
        GRED("glLinkProgram failed: %s", log);
    }
}
// PEANUTS diagnostic: what the frame submits (removed once this title's GL path draws)
HOOK(glClear, void, GLbitfield m) {
    REAL(glClear); if (!r_) return; FP_IN; r_(m); FP_OUT;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 3 || !(k % 600)) GLOG("glClear #%d mask %#x", k, m);
}
HOOK(glDrawArrays, void, GLenum m, GLint f, GLsizei n) {
    REAL(glDrawArrays); if (!r_) return; FP_IN; r_(m, f, n); FP_OUT;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 3 || !(k % 600)) GLOG("glDrawArrays #%d (%d vertices)", k, n);
}
HOOK(glDrawElements, void, GLenum m, GLsizei n, GLenum t, const void *i) {
    REAL(glDrawElements); if (!r_) return;
    // PEANUTS diagnostic: the first blit's program and its source texture
    static _Atomic int told; static GLint src_prog;
    if (!atomic_exchange(&told, 1)) {
        __typeof__(&glGetIntegerv) gi = (__typeof__(&glGetIntegerv))sym("glGetIntegerv");
        __typeof__(&glGetTexLevelParameteriv) gp = (__typeof__(&glGetTexLevelParameteriv))sym("glGetTexLevelParameteriv");
        if (gi && gp) {
            GLint at = 0; gi(GL_ACTIVE_TEXTURE, &at); gi(GL_CURRENT_PROGRAM, &src_prog);
            __typeof__(&glActiveTexture) ga = (__typeof__(&glActiveTexture))sym("glActiveTexture");
            if (ga) ga(GL_TEXTURE0);
            gi(GL_TEXTURE_BINDING_2D, (GLint *)&g_blit_tex);
            if (g_blit_tex) { gp(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &g_blit_w); gp(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &g_blit_h); gp(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &g_blit_fmt); }
            if (ga) ga((GLenum)at);
            GLOG("first blit: program %d, texture %u %dx%d internal %#x", src_prog, g_blit_tex, g_blit_w, g_blit_h, g_blit_fmt);
        }
    }
    FP_IN; r_(m, n, t, i); FP_OUT;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 3 || !(k % 600)) {
        // PEANUTS diagnostic: the pipeline, its stage programs and the state that could hide a draw, plus the pixel it should have written
        __typeof__(&glGetIntegerv) gi = (__typeof__(&glGetIntegerv))sym("glGetIntegerv");
        __typeof__(&glGetProgramPipelineiv) gpi = (__typeof__(&glGetProgramPipelineiv))sym("glGetProgramPipelineiv");
        __typeof__(&glGetProgramiv) gv = (__typeof__(&glGetProgramiv))sym("glGetProgramiv");
        __typeof__(&glReadPixels) rp = (__typeof__(&glReadPixels))sym("glReadPixels");
        if (gi && gpi && gv) {
            GLint pipe = 0, prog = 0, vprog = 0, fprog = 0, vok = -1, fok = -1, vp[4] = {0}, sc[4] = {0}, cm[4] = {0}, scissor = 0, blend = 0, vao = 0;
            gi(0x825A, &pipe); gi(0x8B8D, &prog); gi(GL_VIEWPORT, vp); gi(GL_SCISSOR_TEST, &scissor); gi(0x0C10, sc); gi(0x0C23, cm); gi(0x0BE2, &blend); gi(0x85B5, &vao);
            if (pipe) { gpi(pipe, 0x8B31, &vprog); gpi(pipe, 0x8B30, &fprog); if (vprog) gv(vprog, 0x8B82, &vok); if (fprog) gv(fprog, 0x8B82, &fok); }
            unsigned char px[4] = {0};
            if (rp) rp(960, 540, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
            GLOG("draw #%d mode %#x n %d: pipeline %d (v %d link %d, f %d link %d) program %d vao %d scissor %d [%d,%d %dx%d] blend %d mask %d%d%d%d viewport %d,%d %dx%d pixel %u,%u,%u,%u",
                 k, m, n, pipe, vprog, vok, fprog, fok, prog, vao, scissor, sc[0], sc[1], sc[2], sc[3], blend, cm[0], cm[1], cm[2], cm[3], vp[0], vp[1], vp[2], vp[3], px[0], px[1], px[2], px[3]);
        }
        if (k == 1 && g_blit_tex) {
            // PEANUTS diagnostic: the texture the first UI quad samples, read on its own
            __typeof__(&glGenFramebuffers) gf = (__typeof__(&glGenFramebuffers))sym("glGenFramebuffers");
            __typeof__(&glDeleteFramebuffers) df = (__typeof__(&glDeleteFramebuffers))sym("glDeleteFramebuffers");
            __typeof__(&glCheckFramebufferStatus) cf = (__typeof__(&glCheckFramebufferStatus))sym("glCheckFramebufferStatus");
            __typeof__(&glBindFramebuffer) bf = (__typeof__(&glBindFramebuffer))sym("glBindFramebuffer");
            __typeof__(&glFramebufferTexture2D) ft = (__typeof__(&glFramebufferTexture2D))sym("glFramebufferTexture2D");
            if (gf && cf && bf && ft && gi) {
                GLint rfbo = 0; gi(GL_READ_FRAMEBUFFER_BINDING, &rfbo);
                GLuint fb = 0; gf(1, &fb);
                bf(GL_READ_FRAMEBUFFER, fb);
                ft(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_blit_tex, 0);
                GLenum st = cf(GL_READ_FRAMEBUFFER);
                unsigned char t[4] = {0};
                if (st == GL_FRAMEBUFFER_COMPLETE) rp(g_blit_w / 2, g_blit_h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, t);
                bf(GL_READ_FRAMEBUFFER, (GLuint)rfbo);
                if (df) df(1, &fb);
                GLOG("the first quad's texture %u center: %u,%u,%u,%u (fbo status %#x)", g_blit_tex, t[0], t[1], t[2], t[3], st);
            }
        }
    }
}
// PEANUTS diagnostic: the draws the engine may make instead (an instanced or range draw would leave the counters above at one a frame)
HOOK(glDrawElementsInstanced, void, GLenum m, GLsizei n, GLenum t, const void *i, GLsizei p) {
    REAL(glDrawElementsInstanced); if (!r_) return; FP_IN; r_(m, n, t, i, p); FP_OUT;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 3 || !(k % 600)) GLOG("glDrawElementsInstanced #%d (%d indices x%d)", k, n, p);
}
HOOK(glDrawArraysInstanced, void, GLenum m, GLint f, GLsizei n, GLsizei p) {
    REAL(glDrawArraysInstanced); if (!r_) return; FP_IN; r_(m, f, n, p); FP_OUT;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 3 || !(k % 600)) GLOG("glDrawArraysInstanced #%d (%d vertices x%d)", k, n, p);
}
HOOK(glDrawRangeElements, void, GLenum m, GLuint a, GLuint b, GLsizei n, GLenum t, const void *i) {
    REAL(glDrawRangeElements); if (!r_) return; FP_IN; r_(m, a, b, n, t, i); FP_OUT;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 3 || !(k % 600)) GLOG("glDrawRangeElements #%d (%d indices)", k, n);
}
// PEANUTS diagnostic: the separable-program path the UI draws go through
HOOK(glBindProgramPipeline, void, GLuint p) {
    REAL(glBindProgramPipeline); if (!r_) return; FP_IN; r_(p); FP_OUT;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 8) GLOG("glBindProgramPipeline #%d: pipeline %u", k, p);
}
HOOK(glUseProgramStages, void, GLuint p, GLbitfield st, GLuint prog) {
    REAL(glUseProgramStages); if (!r_) return; FP_IN; r_(p, st, prog); FP_OUT;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 10) GLOG("glUseProgramStages #%d: pipeline %u stages %#x program %u", k, p, st, prog);
}
HOOK(glProgramBinary, void, GLuint p, GLenum fmt, const void *d, GLsizei n) {
    REAL(glProgramBinary); if (!r_) return; FP_IN; r_(p, fmt, d, n); FP_OUT;
    __typeof__(&glGetProgramiv) gv = (__typeof__(&glGetProgramiv))sym("glGetProgramiv");
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    GLint ok = -1; if (gv) gv(p, 0x8B82, &ok);
    if (k <= 8) GLOG("glProgramBinary #%d: program %u format %#x %d bytes, link status %d", k, p, fmt, n, ok);
}
HOOK(glGetProgramBinary, void, GLuint p, GLsizei n, GLsizei *len, GLenum *fmt, void *d) {
    REAL(glGetProgramBinary); if (!r_) return; FP_IN; r_(p, n, len, fmt, d); FP_OUT;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 5) GLOG("glGetProgramBinary #%d: program %u format %#x length %d", k, p, fmt ? *fmt : 0, len ? *len : 0);
}
HOOK(glProgramParameteri, void, GLuint p, GLenum pn, GLint v) {
    REAL(glProgramParameteri); if (!r_) return; FP_IN; r_(p, pn, v); FP_OUT;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 6) GLOG("glProgramParameteri #%d: program %u %#x %d", k, p, pn, v);
}

// PEANUTS begin: the functions with more than two stack-passed arguments (vkg_wide_wrapped), each under its own name: an extension name the system lacks gets a null pointer
// (eglGetProcAddress). glTexSubImage3D writes the bound texture as glTexSubImage2D does (glBindTexture already gave the driver the shared texture's name); glCopyImageSubData
// names its textures itself, so a texture shared with NVN is copied from / to the texture over the shared image, as glBindTexture does (a renderbuffer's name stays)
#define WIDE_TEXSUB3D(name, fty, last_ty) WIDE(name, GLenum t, GLint l, GLint x, GLint y, GLint z, GLsizei w, GLsizei h, GLsizei d) {                              \
        static fty f_; if (!f_ && !(f_ = (fty)sym(#name))) { GRED(#name ": not in the system's OpenGL ES"); return; }                                            \
        FP_IN; f_(t, l, x, y, z, w, h, d, (GLenum)sa[0], (last_ty)sa[1], (const void *)(uintptr_t)sa[2]); FP_OUT; }
WIDE_TEXSUB3D(glTexSubImage3D, PFNGLTEXSUBIMAGE3DOESPROC, GLenum)
WIDE_TEXSUB3D(glTexSubImage3DOES, PFNGLTEXSUBIMAGE3DOESPROC, GLenum)
WIDE_TEXSUB3D(glCompressedTexSubImage3D, PFNGLCOMPRESSEDTEXSUBIMAGE3DOESPROC, GLsizei)
WIDE_TEXSUB3D(glCompressedTexSubImage3DOES, PFNGLCOMPRESSEDTEXSUBIMAGE3DOESPROC, GLsizei)
#define WIDE_COPYIMAGE(name) WIDE(name, GLuint sn, GLenum st, GLint sl, GLint sx, GLint sy, GLint sz, GLuint dn, GLenum dt) {                                       \
        static PFNGLCOPYIMAGESUBDATAEXTPROC f_; if (!f_ && !(f_ = (PFNGLCOPYIMAGESUBDATAEXTPROC)sym(#name))) { GRED(#name ": not in the system's OpenGL ES"); return; } \
        GLuint s_ = st == GL_RENDERBUFFER ? sn : remap(sn), d_ = dt == GL_RENDERBUFFER ? dn : remap(dn);                                                       \
        FP_IN; f_(s_, st, sl, sx, sy, sz, d_, dt, (GLint)sa[0], (GLint)sa[1], (GLint)sa[2], (GLint)sa[3], (GLsizei)sa[4], (GLsizei)sa[5], (GLsizei)sa[6]); FP_OUT; }
WIDE_COPYIMAGE(glCopyImageSubData)
WIDE_COPYIMAGE(glCopyImageSubDataEXT)
WIDE_COPYIMAGE(glCopyImageSubDataOES)
// PEANUTS end

// PEANUTS begin: desktop OpenGL and ES 2 extension names a title can link or ask for, served from the core ES functions (the system has no glClearDepth, and its EXT framebuffer
// names are not guaranteed); a name the system has itself is still forwarded by the plain stubs
HOOK(glClearDepth, void, double d) {
    __typeof__(&glClearDepthf) f = (__typeof__(&glClearDepthf))sym("glClearDepthf");
    if (!f) { GRED("glClearDepth: the system's OpenGL ES has no glClearDepthf"); return; }
    FP_IN; f((GLfloat)d); FP_OUT;
}
HOOK(glDepthRange, void, double n, double f) {
    __typeof__(&glDepthRangef) g = (__typeof__(&glDepthRangef))sym("glDepthRangef");
    if (!g) { GRED("glDepthRange: the system's OpenGL ES has no glDepthRangef"); return; }
    FP_IN; g((GLfloat)n, (GLfloat)f); FP_OUT;
}
#define HOOK_TO(fn, core, ret, params, args) HOOK(fn, ret, UNPAREN params) { static ret (*f_) params; if (!f_ && !(f_ = (ret (*) params)sym(core))) { GRED(#fn ": not in the system's OpenGL ES"); return (ret)0; } FP_IN; ret r_ = f_ args; FP_OUT; return r_; }
#define HOOK_TOV(fn, core, params, args) HOOK(fn, void, UNPAREN params) { static void (*f_) params; if (!f_ && !(f_ = (void (*) params)sym(core))) { GRED(#fn ": not in the system's OpenGL ES"); return; } FP_IN; f_ args; FP_OUT; }
HOOK_TOV(glClearTexImage, "glClearTexImage", (GLuint t, GLint l, GLenum f, GLenum ty, const void *p), (t, l, f, ty, p))
// GL_EXT_framebuffer_object and GL_EXT_framebuffer_multisample under their EXT names
HOOK_TOV(glGenFramebuffersEXT, "glGenFramebuffers", (GLsizei n, GLuint *f), (n, f))
HOOK_TOV(glBindFramebufferEXT, "glBindFramebuffer", (GLenum t, GLuint f), (t, f))
HOOK_TOV(glDeleteFramebuffersEXT, "glDeleteFramebuffers", (GLsizei n, const GLuint *f), (n, f))
HOOK_TO(glCheckFramebufferStatusEXT, "glCheckFramebufferStatus", GLenum, (GLenum t), (t))
HOOK_TOV(glFramebufferTexture2DEXT, "glFramebufferTexture2D", (GLenum t, GLenum a, GLenum tt, GLuint tex, GLint l), (t, a, tt, tex, l))
HOOK_TOV(glFramebufferRenderbufferEXT, "glFramebufferRenderbuffer", (GLenum t, GLenum a, GLenum rt, GLuint r), (t, a, rt, r))
HOOK_TOV(glGenRenderbuffersEXT, "glGenRenderbuffers", (GLsizei n, GLuint *r), (n, r))
HOOK_TOV(glBindRenderbufferEXT, "glBindRenderbuffer", (GLenum t, GLuint r), (t, r))
HOOK_TOV(glDeleteRenderbuffersEXT, "glDeleteRenderbuffers", (GLsizei n, const GLuint *r), (n, r))
HOOK_TOV(glRenderbufferStorageEXT, "glRenderbufferStorage", (GLenum t, GLenum f, GLsizei w, GLsizei h), (t, f, w, h))
HOOK_TOV(glRenderbufferStorageMultisampleEXT, "glRenderbufferStorageMultisample", (GLenum t, GLsizei s, GLenum f, GLsizei w, GLsizei h), (t, s, f, w, h))
HOOK_TOV(glGenerateMipmapEXT, "glGenerateMipmap", (GLenum t), (t))
// PEANUTS end

// The rest of the functions the game calls, forwarded as they are
FWDV(glActiveTexture, (GLenum t), (t))
FWDV(glAttachShader, (GLuint p, GLuint s), (p, s))
FWDV(glBindAttribLocation, (GLuint p, GLuint i, const GLchar *n), (p, i, n))
FWDV(glBindBuffer, (GLenum t, GLuint b), (t, b))
FWDV(glBindFramebuffer, (GLenum t, GLuint f), (t, f))
FWDV(glBindRenderbuffer, (GLenum t, GLuint r), (t, r))
FWDV(glBlendEquation, (GLenum m), (m))
FWDV(glBlendEquationSeparate, (GLenum a, GLenum b), (a, b))
FWDV(glBlendFunc, (GLenum s, GLenum d), (s, d))
FWDV(glBlendFuncSeparate, (GLenum a, GLenum b, GLenum c, GLenum d), (a, b, c, d))
FWDV(glBufferData, (GLenum t, GLsizeiptr n, const void *p, GLenum u), (t, n, p, u))
FWDV(glBufferSubData, (GLenum t, GLintptr o, GLsizeiptr n, const void *p), (t, o, n, p))
HOOK(glCheckFramebufferStatus, GLenum, GLenum t) {
    REAL(glCheckFramebufferStatus); if (!r_) return GL_FRAMEBUFFER_COMPLETE;
    GLenum s = r_(t);
    static _Atomic int warned;
    if (s != GL_FRAMEBUFFER_COMPLETE && atomic_fetch_add(&warned, 1) < 4) GRED("glCheckFramebufferStatus: incomplete (%#x)", s);
    return s;
}
FWDV(glClearColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a), (r, g, b, a))
FWDV(glColorMask, (uint32_t r, uint32_t g, uint32_t b, uint32_t a), (r, g, b, a))
FWD(GLuint, glCreateProgram, (void), ())
FWD(GLuint, glCreateShader, (GLenum t), (t))
FWDV(glDeleteBuffers, (GLsizei n, const GLuint *b), (n, b))
FWDV(glDeleteProgram, (GLuint p), (p))
FWDV(glDeleteRenderbuffers, (GLsizei n, const GLuint *r), (n, r))
FWDV(glDeleteShader, (GLuint s), (s))
FWDV(glDepthFunc, (GLenum f), (f))
FWDV(glDepthMask, (uint32_t f), (f))
FWDV(glDisable, (GLenum c), (c))
FWDV(glDisableVertexAttribArray, (GLuint i), (i))
FWDV(glEnable, (GLenum c), (c))
FWDV(glEnableVertexAttribArray, (GLuint i), (i))
FWD(GLsync, glFenceSync, (GLenum c, GLbitfield f), (c, f))
FWDV(glFinish, (void), ())
FWDV(glFlush, (void), ())
// PEANUTS: direct OpenGL imports (a title can link a GL function instead of requesting it through eglGetProcAddress)
FWDV(glFrontFace, (GLenum mode), (mode))
FWDV(glFramebufferRenderbuffer, (GLenum t, GLenum a, GLenum rt, GLuint r), (t, a, rt, r))
FWDV(glGenBuffers, (GLsizei n, GLuint *b), (n, b))
FWDV(glGenFramebuffers, (GLsizei n, GLuint *f), (n, f))
FWDV(glGenRenderbuffers, (GLsizei n, GLuint *r), (n, r))
FWDV(glGenTextures, (GLsizei n, GLuint *t), (n, t))
FWDV(glGenerateMipmap, (GLenum t), (t))
FWDV(glGetActiveUniform, (GLuint p, GLuint i, GLsizei n, GLsizei *len, GLint *sz, GLenum *ty, GLchar *name), (p, i, n, len, sz, ty, name))
FWD(GLint, glGetAttribLocation, (GLuint p, const GLchar *n), (p, n))   // PEANUTS: direct OpenGL imports
FWDV(glGetFloatv, (GLenum p, GLfloat *v), (p, v))
FWDV(glGetFramebufferAttachmentParameteriv, (GLenum t, GLenum a, GLenum p, GLint *v), (t, a, p, v))
// PEANUTS diagnostic: what the engine asks about program-binary caches and its GL version, once per name
HOOK(glGetIntegerv, void, GLenum p, GLint *v) {
    REAL(glGetIntegerv); if (!r_) return;
    FP_IN; r_(p, v); FP_OUT;
    if (p == 0x87FE || p == 0x87FF || p == 0x8DF8 || p == 0x8DF9 || p == 0x821B || p == 0x821C) {
        static GLenum seen[16]; static int nseen; int fresh = 0;
        pthread_mutex_lock(&g_mu);
        int i = 0; for (; i < nseen; i++) if (seen[i] == p) break;
        if (i == nseen && nseen < 16) { seen[nseen++] = p; fresh = 1; }
        pthread_mutex_unlock(&g_mu);
        if (fresh) GLOG("glGetIntegerv %#x: %d", p, v ? *v : -1);
    }
}
FWDV(glGetProgramInfoLog, (GLuint p, GLsizei n, GLsizei *len, GLchar *log), (p, n, len, log))
FWDV(glGetProgramiv, (GLuint p, GLenum q, GLint *v), (p, q, v))
FWDV(glGetRenderbufferParameteriv, (GLenum t, GLenum p, GLint *v), (t, p, v))
FWDV(glGetShaderInfoLog, (GLuint s, GLsizei n, GLsizei *len, GLchar *log), (s, n, len, log))
FWDV(glGetShaderiv, (GLuint s, GLenum q, GLint *v), (s, q, v))
FWD(const GLubyte *, glGetString, (GLenum n), (n))
FWDV(glGetTexParameteriv, (GLenum t, GLenum p, GLint *v), (t, p, v))
FWD(GLint, glGetUniformLocation, (GLuint p, const GLchar *n), (p, n))
FWD(GLboolean, glIsFramebuffer, (GLuint f), (f))
FWD(GLboolean, glIsProgram, (GLuint p), (p))
FWD(GLboolean, glIsRenderbuffer, (GLuint r), (r))
FWDV(glPixelStorei, (GLenum p, GLint v), (p, v))
FWDV(glReadPixels, (GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, void *p), (x, y, w, h, f, t, p))
FWDV(glReleaseShaderCompiler, (void), ())
HOOK(glRenderbufferStorage, void, GLenum t, GLenum f, GLsizei w, GLsizei h) {
    REAL(glRenderbufferStorage); if (!r_) return; GLint ef = es_ifmt((GLint)f);
    take_error(); FP_IN; r_(t, (GLenum)ef, w, h); GLenum e = G.GetError ? G.GetError() : 0; FP_OUT;
    trace_fmt("glRenderbufferStorage", f, 0, 0, w, h);
    if (e) { static uint32_t seen; if (seen != f) { seen = f; GRED("glRenderbufferStorage %#x: GL error %#x", f, e); } if (!g_pend_err) g_pend_err = e; }
}
FWDV(glScissor, (GLint x, GLint y, GLsizei w, GLsizei h), (x, y, w, h))
// PEANUTS diagnostic: the source the engine compiles (the first lines name its GLSL version)
HOOK(glShaderSource, void, GLuint s, GLsizei n, const GLchar *const *src, const GLint *len) {
    REAL(glShaderSource); if (!r_) return;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 4 && n > 0 && src && src[0]) {
        int L = len && len[0] > 0 ? len[0] : 100; if (L > 100) L = 100;
        char line[101]; memcpy(line, src[0], (size_t)L); line[L] = 0;
        for (char *q = line; *q; q++) if (*q == '\n' || *q == '\r' || *q == '\t') *q = ' ';
        GLOG("glShaderSource #%d: shader %u, %d source(s), starts \"%s\"", k, s, n, line);
    }
    FP_IN; r_(s, n, src, len); FP_OUT;
}
FWDV(glStencilFunc, (GLenum f, GLint r, GLuint m), (f, r, m))
FWDV(glStencilMask, (GLuint m), (m))
FWDV(glStencilOp, (GLenum a, GLenum b, GLenum c), (a, b, c))
HOOK(glTexImage2D, void, GLenum t, GLint l, GLint ifmt, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const void *p) {
    REAL(glTexImage2D); if (!r_) return; GLint ef = es_ifmt(ifmt);
    take_error(); FP_IN; r_(t, l, ef, w, h, b, f, ty, p); GLenum e = G.GetError ? G.GetError() : 0; FP_OUT;
    trace_fmt("glTexImage2D", (uint32_t)ifmt, f, ty, w, h);
    if (e) { static uint32_t seen; if (seen != (uint32_t)ifmt) { seen = (uint32_t)ifmt; GRED("glTexImage2D %#x / %#x / %#x: GL error %#x", ifmt, f, ty, e); } if (!g_pend_err) g_pend_err = e; }
}
FWDV(glTexParameteri, (GLenum t, GLenum p, GLint v), (t, p, v))
HOOK(glTexStorage2D, void, GLenum t, GLsizei l, GLenum f, GLsizei w, GLsizei h) {
    REAL(glTexStorage2D); if (!r_) return; GLenum ef = (GLenum)es_ifmt((GLint)f);
    take_error(); FP_IN; r_(t, l, ef, w, h); GLenum e = G.GetError ? G.GetError() : 0; FP_OUT;
    trace_fmt("glTexStorage2D", f, 0, 0, w, h);
    if (e) { static uint32_t seen; if (seen != f) { seen = f; GRED("glTexStorage2D %#x: GL error %#x", f, e); } if (!g_pend_err) g_pend_err = e; }
}
FWDV(glTexSubImage2D, (GLenum t, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const void *p), (t, l, x, y, w, h, f, ty, p))
FWDV(glUniform1f, (GLint l, GLfloat a), (l, a))
FWDV(glUniform1fv, (GLint l, GLsizei n, const GLfloat *v), (l, n, v))
FWDV(glUniform1i, (GLint l, GLint a), (l, a))
FWDV(glUniform1iv, (GLint l, GLsizei n, const GLint *v), (l, n, v))
FWDV(glUniform2f, (GLint l, GLfloat a, GLfloat b), (l, a, b))
FWDV(glUniform2fv, (GLint l, GLsizei n, const GLfloat *v), (l, n, v))
FWDV(glUniform2iv, (GLint l, GLsizei n, const GLint *v), (l, n, v))   // PEANUTS: direct OpenGL imports
FWDV(glUniform3fv, (GLint l, GLsizei n, const GLfloat *v), (l, n, v))
FWDV(glUniform3iv, (GLint l, GLsizei n, const GLint *v), (l, n, v))   // PEANUTS: direct OpenGL imports
FWDV(glUniform4fv, (GLint l, GLsizei n, const GLfloat *v), (l, n, v))
FWDV(glUniform4iv, (GLint l, GLsizei n, const GLint *v), (l, n, v))   // PEANUTS: direct OpenGL imports
FWDV(glUniformMatrix2fv, (GLint l, GLsizei n, uint32_t tr, const GLfloat *v), (l, n, tr, v))   // PEANUTS: direct OpenGL imports
FWDV(glUniformMatrix3fv, (GLint l, GLsizei n, uint32_t tr, const GLfloat *v), (l, n, tr, v))   // PEANUTS: direct OpenGL imports
FWDV(glUniformMatrix4fv, (GLint l, GLsizei n, uint32_t tr, const GLfloat *v), (l, n, tr, v))
HOOK(glUseProgram, void, GLuint p) {
    REAL(glUseProgram); if (!r_) return;
    static _Atomic int c; int k = atomic_fetch_add(&c, 1) + 1;
    if (k <= 20) GLOG("glUseProgram #%d: program %u", k, p);
    FP_IN; r_(p); FP_OUT;
}
FWDV(glVertexAttribPointer, (GLuint i, GLint sz, GLenum t, uint32_t norm, GLsizei st, const void *p), (i, sz, t, norm, st, p))
FWDV(glViewport, (GLint x, GLint y, GLsizei w, GLsizei h), (x, y, w, h))

// Every other GL name the game asks for that the system's OpenGL ES has: a stub of its own that runs the system's function as it is, on the big host stack (the registers and two
// stack slots carried over). The functions the code reaches through its GOT (loader_census.py) are wrapped above; Scaleform also keeps pointers in objects of its own and calls
// them from there (glGetStringi at main+0xdb497c, through a table at +0x258), which no census of GOT loads sees, so a name left null crashed the first frame (strlen of NULL).
// They run with the host's FPCR, as the wrapped ones do: the driver may compile shader variants inside draws and dispatches that come this way (glDrawElementsInstanced,
// glDrawRangeElements, glDispatchCompute) and inside glProgramBinary. The entry keeps the caller's two stack slots at its own sp for dm_bigstack_enter (a 9th and 10th integer
// argument), sets FPCR 0 unless DM_VK_GUEST_FPCR=1 (vka_gl_fwd_fp), calls the function through the big host stack and puts the caller's FPCR back; x0 / d0-d3 come back untouched.
// A function with more than two stack-passed arguments cannot come this way (fwd_wide below)
#define NFWD 2048
void *vka_gl_fwd[NFWD] __attribute__((visibility("hidden")));
int vka_gl_fwd_fp __attribute__((visibility("hidden")));   // 1: the stubs set the host's FPCR around the call (set before the first stub is handed out)
extern const char vka_gl_fwd_stubs[];   // 8 bytes a stub: mov x9, #k; b vka_gl_fwd_entry
__asm__(".text\n.p2align 2\n" PLAT_ASM_SYM(vka_gl_fwd_entry) ":\n"
        "    adrp x16, " PLAT_ASM_PAGE(vka_gl_fwd) "\n    add x16, x16, " PLAT_ASM_PAGEOFF(vka_gl_fwd) "\n    ldr x16, [x16, x9, lsl #3]\n"
        "    sub sp, sp, #48\n    stp x29, x30, [sp, #32]\n    add x29, sp, #32\n    str x19, [sp, #16]\n"
        "    ldp x9, x10, [sp, #48]\n    stp x9, x10, [sp, #0]\n"   // the caller's two stack slots, at the sp dm_bigstack_enter sees
        "    mrs x19, fpcr\n"
        "    adrp x9, " PLAT_ASM_PAGE(vka_gl_fwd_fp) "\n    add x9, x9, " PLAT_ASM_PAGEOFF(vka_gl_fwd_fp) "\n    ldr w9, [x9]\n"
        "    cbz w9, 1f\n    cbz x19, 1f\n    msr fpcr, xzr\n"
        "1:  bl " PLAT_ASM_SYM(dm_bigstack_enter) "\n"
        "    mrs x9, fpcr\n    cmp x9, x19\n    b.eq 2f\n    msr fpcr, x19\n"
        "2:  ldr x19, [sp, #16]\n    ldp x29, x30, [sp, #32]\n    add sp, sp, #48\n    ret\n"
        ".p2align 3\n.globl " PLAT_ASM_SYM(vka_gl_fwd_stubs) "\n" PLAT_ASM_HIDDEN " " PLAT_ASM_SYM(vka_gl_fwd_stubs) "\n" PLAT_ASM_SYM(vka_gl_fwd_stubs) ":\n"
        ".set vka_gl_fwd_k, 0\n.rept 2048\n    mov x9, #vka_gl_fwd_k\n    b " PLAT_ASM_SYM(vka_gl_fwd_entry) "\n.set vka_gl_fwd_k, vka_gl_fwd_k + 1\n.endr\n");
// The OpenGL ES 3.2 functions and extensions with more than two stack-passed arguments, which the stub cannot carry (vka_glattr.h): the wrapped ones are served above, and reach
// this only when the system lacks them; the others get a null pointer   // PEANUTS: the table moved to vka_glattr.h, its wrapped names served by WIDE
static int fwd_wide(const char *name) { return vkg_wide_is_refused(name); }
static char g_fwd_name[NFWD][64]; static int g_nfwd;   // copies: a game may build the names it asks for in a buffer it reuses
static void *fwd_of(const char *name) {   // caller holds g_mu
    if (strlen(name) >= sizeof *g_fwd_name) { LOG("[RED] [gl] eglGetProcAddress(%.60s...): name too long to forward: a null pointer", name); return NULL; }
    for (int i = 0; i < g_nfwd; i++) if (!strcmp(g_fwd_name[i], name)) return (void *)(vka_gl_fwd_stubs + 8 * i);
    vka_gl_fwd_fp = !vka_fp_guest();   // (before any stub is handed out)
    if (vkg_wide_is_wrapped(name)) return NULL;   // PEANUTS: a wrapped wide name the system lacks (eglGetProcAddress)
    if (fwd_wide(name)) { LOG("[RED] [gl] eglGetProcAddress(%s): more than ten integer arguments, which the plain forward cannot carry: a null pointer", name); return NULL; }
    void *f = sym(name);
    if (!f) return NULL;
    if (g_nfwd == NFWD) { GRED("more than %d GL names forwarded as they are: %s gets a null pointer", NFWD, name); return NULL; }
    strcpy(g_fwd_name[g_nfwd], name); vka_gl_fwd[g_nfwd] = f;
    return (void *)(vka_gl_fwd_stubs + 8 * g_nfwd++);
}

// eglGetProcAddress: the GL names above from the host's import table, then the system's functions as they are; a name the system lacks gets a null pointer
HOOK(eglGetProcAddress, void *, const char *name) {
    static const hle_ent *sec; static unsigned long sz; static int asked, wrapped, plain, missing;
    if (!sec) sec = (const hle_ent *)plat_table("swhle", &sz);
    // PEANUTS: egl* names too (a title may look an extension's entry point up this way), then gl* names
    void *fn = NULL; int gl = name && name[0] == 'g' && name[1] == 'l', egl = name && !strncmp(name, "egl", 3);
    if (gl || egl) for (unsigned long i = 0; sec && i < sz / sizeof *sec && !fn; i++) if (!strcmp(sec[i].name, name)) fn = sec[i].fn;
    pthread_mutex_lock(&g_mu);
    asked++;
    if (fn && vkg_wide_is_wrapped(name)) { FP_IN; if (!sym(name)) fn = NULL; FP_OUT; }   // PEANUTS: a wide wrapper serves only a name the system has (an extension's null pointer says it is absent)
    if (fn) wrapped++;
    else if (gl || egl) { FP_IN; fn = fwd_of(name); FP_OUT; if (fn) plain++; else missing++; }
    if (asked % 128 == 0) GLOG("eglGetProcAddress: %d names asked: %d wrapped, %d forwarded as they are, %d the system's OpenGL ES lacks (null)", asked, wrapped, plain, missing);
    pthread_mutex_unlock(&g_mu);
    return fn;
}
