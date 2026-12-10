// PEANUTS: what vka_gl.c changes in a game's EGL calls before the system's EGL gets them (NVIDIA's driver takes the desktop GL API with ES shaders; the system's takes ES).
// Free of EGL's headers so the Mac's unit test (dm/host/tests/t_android_glattr.c) can check it
#ifndef VKA_GLATTR_H
#define VKA_GLATTR_H
#include <stdint.h>
#include <stdlib.h>   // PEANUTS: malloc / free (vkg_sanitize_glsl)
#include <stdio.h>    // PEANUTS: snprintf (vkg_sanitize_glsl)
#include <string.h>   // PEANUTS: strcmp (the wide-name tables below)

#define VKG_NONE 0x3038
#define VKG_RENDERABLE_TYPE 0x3040
#define VKG_CONFORMANT 0x3042
#define VKG_OPENGL_BIT 0x0008
#define VKG_OPENGL_ES3_BIT 0x0040
#define VKG_OPENGL_API 0x30A2
#define VKG_OPENGL_ES_API 0x30A0
#define VKG_CONTEXT_FLAGS 0x30FC
#define VKG_CONTEXT_PROFILE_MASK 0x30FD
#define VKG_CONTEXT_MAJOR_VERSION 0x3098
#define VKG_CONTEXT_MINOR_VERSION 0x3099
#define VKG_FORWARD_COMPATIBLE_BIT 0x0002

static inline uint32_t vkg_api(uint32_t api) { return api == VKG_OPENGL_API ? VKG_OPENGL_ES_API : api; }

// The game's config attributes (NULL: none) into out (cap ints, at least 1), with the renderable type's and conformance's desktop GL bit replaced by the ES 3 bit; the pairs that do
// not fit are left out. Returns the number of pairs written; out ends with VKG_NONE
static inline int vkg_config_attrs(const int32_t *in, int32_t *out, int cap) {
    int k = 0;
    for (int i = 0; in && in[i] != VKG_NONE && k + 2 < cap; i += 2) {
        out[k] = in[i]; out[k + 1] = in[i + 1];
        if ((in[i] == VKG_RENDERABLE_TYPE || in[i] == VKG_CONFORMANT) && (in[i + 1] & VKG_OPENGL_BIT)) out[k + 1] = (in[i + 1] & ~VKG_OPENGL_BIT) | VKG_OPENGL_ES3_BIT;
        k += 2;
    }
    out[k] = VKG_NONE;
    return k / 2;
}
// The game's context attributes without the desktop ones: the profile mask goes, the flags lose forward compatibility; the version is clamped to the OpenGL ES 3.2 the system has
// (a desktop GL 4.x title asks for what the console's NVIDIA driver gave it)
static inline int vkg_context_attrs(const int32_t *in, int32_t *out, int cap) {
    int k = 0;
    for (int i = 0; in && in[i] != VKG_NONE && k + 2 < cap; i += 2) {
        if (in[i] == VKG_CONTEXT_PROFILE_MASK) continue;
        out[k] = in[i]; out[k + 1] = in[i] == VKG_CONTEXT_FLAGS ? in[i + 1] & ~VKG_FORWARD_COMPATIBLE_BIT : in[i + 1];
        k += 2;
    }
    out[k] = VKG_NONE;
    for (int i = 0; i + 1 < k; i += 2) {
        if (out[i] == VKG_CONTEXT_MAJOR_VERSION && out[i + 1] > 3) out[i + 1] = 3;
        if (out[i] == VKG_CONTEXT_MINOR_VERSION && out[i + 1] > 2) out[i + 1] = 2;
    }
    return k / 2;
}

// PEANUTS begin: the OpenGL ES 3.2 functions and extensions (the NDK's gl32.h and gl2ext.h) with more than two stack-passed arguments (AAPCS64: integers and pointers in x0-x7,
// floats in s0-s7 apart; glDrawVkImageNV's ninth float is one stack slot and fits). The plain forward stub carries x0-x7 and two stack slots, so these never go through it.
// Wrapped (vka_gl.c WIDE): a wrapper of its own reads the arguments past x7 from the game's stack. The NDK declares each of them with the same parameters as its core function
static const char *const vkg_wide_wrapped[] = {
    "glTexSubImage3D", "glTexSubImage3DOES",                             // 11
    "glCompressedTexSubImage3D", "glCompressedTexSubImage3DOES",         // 11
    "glCopyImageSubData", "glCopyImageSubDataEXT", "glCopyImageSubDataOES",   // 15
};
// Refused: eglGetProcAddress gives a null pointer and a red line (their 11th and later integer arguments would be garbage). glCopyImageSubDataNV and GL_NV_texture_array's
// glTexSubImage3DNV / glCompressedTexSubImage3DNV are not in the NDK's headers (the Khronos registry's prototypes)
static const char *const vkg_wide_refused[] = {
    "glCopyImageSubDataNV",                                              // 15
    "glTexSubImage3DNV", "glCompressedTexSubImage3DNV",                  // 11
    "glExtGetTexSubImageQCOM",                                           // 11
    "glClearTexSubImageEXT",                                             // 11
    "glGetPerfCounterInfoINTEL",                                         // 11
};
static inline int vkg_name_in(const char *const *list, size_t n, const char *name) { for (size_t i = 0; i < n; i++) if (!strcmp(list[i], name)) return 1; return 0; }
static inline int vkg_wide_is_wrapped(const char *name) { return vkg_name_in(vkg_wide_wrapped, sizeof vkg_wide_wrapped / sizeof *vkg_wide_wrapped, name); }
static inline int vkg_wide_is_refused(const char *name) { return vkg_name_in(vkg_wide_refused, sizeof vkg_wide_refused / sizeof *vkg_wide_refused, name); }

// PEANUTS begin: OpenGL ES GLSL source adaptation for titles cooked for the console's NVIDIA OpenGL driver.
//   1. #extension GL_NV_*: NVIDIA's Tegra GL driver exposes GL_NV_gpu_shader5, so Switch shaders commonly write
//      `#extension GL_NV_gpu_shader5 : require` (or `: enable`). On non-NVIDIA OpenGL ES drivers (Adreno, Mali, Turnip)
//      a `: require` on an absent vendor extension fails compilation. When the host driver does not list that GL_NV_*
//      extension: GL_NV_gpu_shader5 becomes `#extension GL_EXT_gpu_shader5 : enable` if the driver has GL_EXT_gpu_shader5,
//      and any other unsupported `#extension GL_NV_* : require` line is commented out (preserving line numbers).
//   2. Legacy `gl_FragData[N]` in `#version 3xx es` fragment shaders: NVIDIA's driver tolerates `gl_FragData[N]` under
//      GLSL ES 3.00 alongside an unused `out vec4 out_FragColor;` (e.g. Cg-generated MRT shaders), while strict ES 3.00
//      rejects it. Rewrite `gl_FragData` to a `layout(location = 0) out vec4 _vkg_fd[count];` array and drop an unused
//      `out [precision] vec4 out_FragColor;` declaration when present.
// Returns NULL when the source needs no change (zero allocation on the common path), or a malloc'd NUL-terminated string.
static inline int vkg_is_ident(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }
static inline int vkg_has_word(const char *list, const char *w, size_t n) {
    if (!list || !n) return 0;
    for (const char *p = list; *p; ) {
        while (*p == ' ') p++;
        const char *e = p; while (*e && *e != ' ') e++;
        if ((size_t)(e - p) == n && !memcmp(p, w, n)) return 1;
        p = e;
    }
    return 0;
}
static inline char *vkg_sanitize_glsl(int count, const char *const *src, const int *len, const char *driver_exts) {
    if (count <= 0 || !src) return NULL;
    size_t total = 0; int interesting = 0;
    for (int i = 0; i < count; i++) {
        if (!src[i]) continue;
        size_t l = (len && len[i] >= 0) ? (size_t)len[i] : strlen(src[i]);
        total += l;
    }
    if (!total) return NULL;
    char *joined = (char *)malloc(total + 1);
    if (!joined) return NULL;
    size_t pos = 0;
    for (int i = 0; i < count; i++) {
        if (!src[i]) continue;
        size_t l = (len && len[i] >= 0) ? (size_t)len[i] : strlen(src[i]);
        memcpy(joined + pos, src[i], l);
        pos += l;
    }
    joined[pos] = 0;
    if (strstr(joined, "GL_NV_") || strstr(joined, "gl_FragData")) interesting = 1;
    if (!interesting) { free(joined); return NULL; }

    int has_ext_gs5 = vkg_has_word(driver_exts, "GL_EXT_gpu_shader5", 18);
    // Check whether `#version 3.. es` uses legacy `gl_FragData[k]`
    int need_fd = 0, fd_count = 0;
    const char *ver = strstr(joined, "#version 3");
    if (ver) {
        const char *p = joined;
        while ((p = strstr(p, "gl_FragData")) != NULL) {
            int pre_ok = (p == joined) || !vkg_is_ident((unsigned char)p[-1]);
            const char *q = p + 11;
            if (pre_ok && !vkg_is_ident((unsigned char)*q)) {
                while (*q == ' ' || *q == '\t') q++;
                if (*q == '[') {
                    q++; while (*q == ' ' || *q == '\t') q++;
                    int idx = 0, any = 0;
                    while (*q >= '0' && *q <= '9') { idx = idx * 10 + (*q - '0'); q++; any = 1; }
                    if (any && idx >= 0 && idx < 8) { if (idx + 1 > fd_count) fd_count = idx + 1; need_fd = 1; }
                }
            }
            p += 11;
        }
    }
    // Check if `out_FragColor` appears only as a single unused declaration when rewriting gl_FragData
    const char *unused_ofc_start = NULL, *unused_ofc_end = NULL;
    if (need_fd) {
        int ofc_refs = 0; const char *first_ofc = NULL;
        for (const char *p = joined; (p = strstr(p, "out_FragColor")) != NULL; p += 13) {
            int pre_ok = (p == joined) || !vkg_is_ident((unsigned char)p[-1]);
            int post_ok = !vkg_is_ident((unsigned char)p[13]);
            if (pre_ok && post_ok) { ofc_refs++; if (!first_ofc) first_ofc = p; }
        }
        if (ofc_refs == 1 && first_ofc) {
            // Walk back to `out ` on the same statement (bounded by `;` or `\n`)
            const char *st = first_ofc;
            while (st > joined && st[-1] != '\n' && st[-1] != ';') st--;
            while (st < first_ofc && (*st == ' ' || *st == '\t')) st++;
            const char *en = first_ofc + 13;
            while (*en == ' ' || *en == '\t') en++;
            if (!strncmp(st, "out ", 4) && *en == ';') { unused_ofc_start = st; unused_ofc_end = en + 1; }
        }
    }

    // Build output in one pass over lines + gl_FragData replacement
    size_t cap = total + 256;
    char *out = (char *)malloc(cap);
    if (!out) { free(joined); return NULL; }
    size_t olen = 0;
    int changed = 0, fd_declared = 0;
    char fd_decl[64];
    snprintf(fd_decl, sizeof fd_decl, "layout(location=0) out vec4 _vkg_fd[%d];", fd_count);

    #define VKG_ENSURE(extra) do { if (olen + (extra) + 1 > cap) { size_t nc = (cap + (extra) + 256) * 2; char *nb = (char *)realloc(out, nc); if (!nb) { free(out); free(joined); return NULL; } out = nb; cap = nc; } } while (0)
    #define VKG_APPEND(ptr, nbytes) do { size_t nb_ = (nbytes); VKG_ENSURE(nb_); memcpy(out + olen, (ptr), nb_); olen += nb_; } while (0)

    const char *p = joined;
    while (*p) {
        const char *nl = strchr(p, '\n');
        const char *line_end = nl ? nl + 1 : p + strlen(p);
        size_t line_len = (size_t)(line_end - p);
        // 1. Check for `#extension GL_NV_... : <behavior>`
        const char *s = p;
        while (s < line_end && (*s == ' ' || *s == '\t')) s++;
        if ((size_t)(line_end - s) > 10 && !strncmp(s, "#extension", 10) && (s[10] == ' ' || s[10] == '\t')) {
            const char *n0 = s + 10; while (n0 < line_end && (*n0 == ' ' || *n0 == '\t')) n0++;
            const char *n1 = n0; while (n1 < line_end && vkg_is_ident((unsigned char)*n1)) n1++;
            size_t nlen = (size_t)(n1 - n0);
            const char *col = n1; while (col < line_end && (*col == ' ' || *col == '\t')) col++;
            if (nlen > 6 && !strncmp(n0, "GL_NV_", 6) && col < line_end && *col == ':') {
                const char *b0 = col + 1; while (b0 < line_end && (*b0 == ' ' || *b0 == '\t')) b0++;
                const char *b1 = b0; while (b1 < line_end && vkg_is_ident((unsigned char)*b1)) b1++;
                size_t blen = (size_t)(b1 - b0);
                int is_req = blen == 7 && !memcmp(b0, "require", 7);
                int is_ena = blen == 6 && !memcmp(b0, "enable", 6);
                int supported = vkg_has_word(driver_exts, n0, nlen);
                if (!supported && (is_req || is_ena)) {
                    if (nlen == 17 && !memcmp(n0, "GL_NV_gpu_shader5", 17) && has_ext_gs5) {
                        const char *rep = "#extension GL_EXT_gpu_shader5 : enable";
                        VKG_APPEND(rep, strlen(rep));
                        if (nl) VKG_APPEND("\n", 1);
                        changed = 1; p = line_end; continue;
                    } else if (is_req) {
                        VKG_APPEND("// ", 3);
                        VKG_APPEND(p, line_len);
                        changed = 1; p = line_end; continue;
                    }
                }
            }
        }
        // 2. If rewriting gl_FragData, emit declaration after header directives if no unused out_FragColor was replaced
        if (need_fd && !fd_declared && !unused_ofc_start) {
            int is_hdr = (*s == '#') || ((size_t)(line_end - s) >= 9 && !strncmp(s, "precision", 9));
            if (!is_hdr && s < line_end && *s != '\n' && *s != '\r' && !(s[0] == '/' && s[1] == '/')) {
                VKG_APPEND(fd_decl, strlen(fd_decl));
                VKG_APPEND("\n", 1);
                fd_declared = 1; changed = 1;
            }
        }
        // 3. Emit the line, replacing unused `out_FragColor` decl and `gl_FragData` occurrences
        if (!need_fd) {
            VKG_APPEND(p, line_len);
        } else {
            const char *cur = p;
            while (cur < line_end) {
                if (unused_ofc_start && cur == unused_ofc_start) {
                    VKG_APPEND(fd_decl, strlen(fd_decl));
                    cur = unused_ofc_end; fd_declared = 1; changed = 1; continue;
                }
                if ((size_t)(line_end - cur) >= 11 && !memcmp(cur, "gl_FragData", 11)) {
                    int pre_ok = (cur == joined) || !vkg_is_ident((unsigned char)cur[-1]);
                    int post_ok = (cur + 11 == line_end) || !vkg_is_ident((unsigned char)cur[11]);
                    if (pre_ok && post_ok) {
                        VKG_APPEND("_vkg_fd", 7);
                        cur += 11; changed = 1; continue;
                    }
                }
                VKG_APPEND(cur, 1);
                cur++;
            }
        }
        p = line_end;
    }
    #undef VKG_APPEND
    #undef VKG_ENSURE
    out[olen] = 0;
    free(joined);
    if (!changed) { free(out); return NULL; }
    return out;
}
// PEANUTS end
#endif
