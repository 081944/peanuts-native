// PEANUTS: new file. Resolution scale (DM_RES_SCALE, vka_resscale.inc "Resolution scale"): the arithmetic, free of Vulkan so the unit test
// (dm/host/tests/t_android_resscale.c) can check it. The factor is kept in quarters (2 = 0.5x, 3 = 0.75x, 4 = 1x: off, 5 = 1.25x, 6 = 1.5x, 8 = 2x), so every size and
// rectangle is integer arithmetic and the same on every device. A scaled image is the texture's size times the factor, rounded down, at least 1 a side; a rectangle the
// game names in the texture's pixels (a scissor, a clear, a copy region, the present's crop) becomes the image's pixels by rounding both of its edges down, so two
// rectangles that touch still touch and neither a gap nor a doubled row appears between them, and a rectangle that covers the texture covers the image exactly
#ifndef VKA_RESSCALE_H
#define VKA_RESSCALE_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { VKRS_ONE = 12 };   // the factor's unit: twelfths (supports quarters 0.5..2 and 2/3 = 0.67 for exact 1080p -> 720p)
// DM_RES_SCALE's value in twelfths: one of the factors offered, else 1x (an unknown value changes nothing rather than guessing)
static inline uint32_t vkrs_parse(const char *s) {
    if (!s || !*s) return VKRS_ONE;
    char *e = NULL; double v = strtod(s, &e);
    if (e == s || !(v > 0.0 && v < 16.0)) return VKRS_ONE;
    uint32_t t = (uint32_t)(v * 12.0 + 0.5); double d = v * 12.0 - t;
    if (t == 8 && d > -0.1 && d < 0.1) return 8;   // 0.66 / 0.667 / 0.67 -> exact 2/3 (1920x1080 -> 1280x720)
    return d > -0.03 && d < 0.03 && (t == 6 || t == 9 || t == 15 || t == 18 || t == 24) ? t : VKRS_ONE;   // (1.4 is not 1.5)
}
static inline float vkrs_float(uint32_t q) { return (float)q / (float)VKRS_ONE; }
// An image side of a texture side v: rounded down, at least 1
static inline uint32_t vkrs_dim(uint32_t v, uint32_t q) { uint64_t r = (uint64_t)v * q / VKRS_ONE; return r ? (uint32_t)r : 1; }
// An edge at texture pixel v as the image's pixel: rounded down (toward minus infinity, for the negative origins a scissor may have)
static inline int64_t vkrs_px(int64_t v, uint32_t q) { int64_t p = v * (int64_t)q; return p >= 0 ? p / VKRS_ONE : -((-p + VKRS_ONE - 1) / VKRS_ONE); }
// The span [*x0, *x1) of texture pixels as image pixels: both edges rounded down; a span that was not empty keeps at least one pixel (0.5x of a 1-pixel scissor)
static inline void vkrs_span(int64_t *x0, int64_t *x1, uint32_t q) {
    int64_t a = vkrs_px(*x0, q), b = vkrs_px(*x1, q);
    if (*x1 > *x0 && b <= a) b = a + 1;
    *x0 = a; *x1 = b;
}
// The same for an offset and a size inside a texture side of `side` pixels (a copy or clear region): the result lies inside the image's side (vkrs_dim), so a region
// valid for the texture is valid for the image. 0 = nothing of it is inside. The region is cut to the texture before it is scaled: one that starts past the last
// pixel has nothing inside (it was answered with the image's last pixel), and one that starts before pixel 0 keeps what it covers (below 1x its span rounded to nothing)
static inline int vkrs_region(int32_t *off, int32_t *len, uint32_t side, uint32_t q) {
    int64_t a = *off, b = (int64_t)*off + *len, lim = vkrs_dim(side, q);
    if (*len <= 0) return 0;
    if (a < 0) a = 0;
    if (b > (int64_t)side) b = side;
    if (b <= a) return 0;
    vkrs_span(&a, &b, q);
    if (b > lim) b = lim;
    if (a >= lim) { a = lim - 1; b = lim; }   // (the forced single pixel of a span at the texture's last pixel)
    *off = (int32_t)a; *len = (int32_t)(b - a);
    return 1;
}
// The bytes a scaled image takes for one that takes `bytes` at 1x (an estimate before it is made: the memory limit's question)
static inline uint64_t vkrs_bytes(uint64_t bytes, uint32_t q) { return bytes * q * q / ((uint64_t)VKRS_ONE * VKRS_ONE); }

// Shapes that are not scaled again: a texture of this size, format and flags was scaled and then used in a way a scaled image does not take (vka_resscale.inc
// rs_set_locked's reasons), so the next image of that shape is made at 1x and nothing changes scale back and forth. For the run; a full table denies nothing new
// (the images then keep changing when the use comes again, each change logged)
enum { VKRS_DENY_MAX = 256 };
typedef struct { uint32_t w, h, fmt, flags; uint8_t why; } vkrs_shape;
typedef struct { uint32_t n; vkrs_shape e[VKRS_DENY_MAX]; } vkrs_deny;
static inline int vkrs_deny_find(const vkrs_deny *t, uint32_t w, uint32_t h, uint32_t fmt, uint32_t flags) {
    for (uint32_t i = 0; i < t->n; i++) if (t->e[i].w == w && t->e[i].h == h && t->e[i].fmt == fmt && t->e[i].flags == flags) return (int)i;
    return -1;
}
static inline int vkrs_deny_add(vkrs_deny *t, uint32_t w, uint32_t h, uint32_t fmt, uint32_t flags, uint8_t why) {   // 1 = added, 0 = there already, -1 = full
    if (vkrs_deny_find(t, w, h, fmt, flags) >= 0) return 0;
    if (t->n == VKRS_DENY_MAX) return -1;
    t->e[t->n++] = (vkrs_shape){w, h, fmt, flags, why};
    return 1;
}

// What a translated module does with the resolution scale (the Ryujinx translator's own scale code, read from its support buffer: SupportBuffer.cs, member 5
// render_scale; InstEmitAttribute.cs, TexturePass.cs, HelperFunctionManager.cs): VKRS_SPV_RT: it divides gl_FragCoord by render_scale[0]; VKRS_SPV_TEX: it reads
// render_scale[1 + i] (the helpers of a fetch by integer coordinates from, or a size query of, a plain 2D texture); VKRS_SPV_PIXEL: it has a fetch, an image read or
// a size query of an image that is no buffer or 1D texture (with VKRS_SPV_TEX unset: none of them goes through a helper, which is how the translator leaves texture
// arrays, pool reads and other shapes). binding: the support buffer's binding in set 0 (UINT32_MAX: the module has none). 0 for words that are no module.   // PEANUTS: #734
// fb (may be NULL): the set 0 bindings of the plain 2D textures the module fetches from or sizes by pixel, the ones whose scale the helpers read; a texture it only
// samples by normalized coordinates reads right at any scale (#703: Digimon Story Time Stranger's lighting pass samples a 512x512 asset beside its scaled G-buffer).
// all: such a fetch or query whose image comes from no variable with a binding, or more bindings than b holds: every 2D texture of the stage counts
#define VKRS_FB_MAX 24
typedef struct { uint16_t b[VKRS_FB_MAX]; uint8_t slot[VKRS_FB_MAX]; uint8_t n, all, per_tex; } vkrs_fb;   // PEANUTS: slot[k] = 1..72 render_scale[] index for b[k]; per_tex = 1 when every fetched binding has a unique known slot
static inline int vkrs_fb_find(const vkrs_fb *f, uint32_t binding) {
    for (uint32_t i = 0; i < f->n; i++) if (f->b[i] == binding) return (int)i;
    return -1;
}
static inline int vkrs_fb_has(const vkrs_fb *f, uint32_t binding) {
    return f->all || vkrs_fb_find(f, binding) >= 0;
}
static inline uint8_t vkrs_slot_merge(uint8_t cur, uint8_t add) {
    if (!add) return cur;
    if (!cur || cur == add) return add;
    return 0xFF;
}
static inline void vkrs_fb_note(vkrs_fb *fb, uint32_t bind, uint8_t sl, int require_slot) {
    int k = vkrs_fb_find(fb, bind);
    if (k < 0) {
        if (fb->n >= VKRS_FB_MAX) { fb->all = 1; return; }
        k = fb->n++; fb->b[k] = (uint16_t)bind; fb->slot[k] = 0;
    }
    if (sl >= 1 && sl <= 72) fb->slot[k] = vkrs_slot_merge(fb->slot[k], sl);
    else if (require_slot) fb->slot[k] = 0xFF;
}
enum { VKRS_SPV_RT = 1, VKRS_SPV_TEX = 2, VKRS_SPV_PIXEL = 4, VKRS_RENDER_SCALE_MEMBER = 5 };
static inline unsigned vkrs_spv_scan(const uint32_t *w, size_t nw, uint32_t binding, vkrs_fb *fb) {   // PEANUTS: #734
    if (nw < 5 || w[0] != 0x07230203u) return 0;
    uint32_t bound = w[3]; if (!bound || bound > (1u << 22)) return 0;
    typedef struct {
        uint32_t cv, bind, src, qbind, param_add;
        uint8_t isc, hasb, set1, dim1, plain2d, param1, slot;
    } vkrs_id;
    typedef struct { uint32_t fn, add; uint8_t arg; } vkrs_helper;
    vkrs_id *id = (vkrs_id *)calloc(bound, sizeof *id); if (!id) return 0;
    vkrs_helper helpers[16]; int nhelp = 0;
    unsigned out = 0;
    if (fb) { fb->n = 0; fb->all = 0; fb->per_tex = 0; }   // PEANUTS: #734
    #define VKRS_OK(x) ((x) < bound)
    // Pass 1: decorations, constants, image dims, and scale-helper functions that index support_buffer.render_scale[add + param]
    uint32_t cur_fn = 0; uint8_t cur_pidx = 0;
    for (size_t p = 5; p < nw;) {
        uint32_t op = w[p] & 0xffff, n = w[p] >> 16; const uint32_t *a = w + p + 1;
        if (!n || p + n > nw) break;
        switch (op) {
        case 71: if (n >= 4 && VKRS_OK(a[0])) { if (a[1] == 33) { id[a[0]].bind = a[2]; id[a[0]].hasb = 1; } else if (a[1] == 34) id[a[0]].set1 = (uint8_t)(a[2] < 254 ? a[2] + 1 : 255); } break;
        case 43: if (n == 4 && VKRS_OK(a[1])) { id[a[1]].cv = a[2]; id[a[1]].isc = 1; } break;
        case 25: if (n >= 4 && VKRS_OK(a[0])) { id[a[0]].dim1 = (uint8_t)(a[2] < 254 ? a[2] + 1 : 0); id[a[0]].plain2d = (uint8_t)(a[2] == 1 && (n < 7 || (!a[4] && !a[5]))); } break;
        case 27: if (n >= 3 && VKRS_OK(a[0]) && VKRS_OK(a[1])) { id[a[0]].dim1 = id[a[1]].dim1; id[a[0]].plain2d = id[a[1]].plain2d; } break;
        case 28: case 29: if (n >= 3 && VKRS_OK(a[0]) && VKRS_OK(a[1])) id[a[0]].dim1 = id[a[1]].dim1; break;
        case 32: if (n >= 4 && VKRS_OK(a[0]) && VKRS_OK(a[2])) { id[a[0]].dim1 = id[a[2]].dim1; id[a[0]].plain2d = id[a[2]].plain2d; } break;
        case 54: cur_fn = n >= 3 ? a[1] : 0; cur_pidx = 0; break;                                                                                             // OpFunction
        case 55: if (cur_fn && n >= 3 && VKRS_OK(a[1]) && cur_pidx < 32) { id[a[1]].param1 = (uint8_t)(cur_pidx + 1); id[a[1]].param_add = 0; cur_pidx++; } break;   // OpFunctionParameter
        case 56: cur_fn = 0; cur_pidx = 0; break;                                                                                                             // OpFunctionEnd
        case 61: case 83: case 124:                                                                                                                           // OpLoad, OpCopyObject, OpBitcast
            if (cur_fn && n >= 4 && VKRS_OK(a[1]) && VKRS_OK(a[2]) && id[a[2]].param1) { id[a[1]].param1 = id[a[2]].param1; id[a[1]].param_add = id[a[2]].param_add; }
            break;
        case 128:                                                                                                                                             // OpIAdd
            if (cur_fn && n >= 5 && VKRS_OK(a[1]) && VKRS_OK(a[2]) && VKRS_OK(a[3])) {
                if (id[a[2]].param1 && id[a[3]].isc) { id[a[1]].param1 = id[a[2]].param1; id[a[1]].param_add = id[a[2]].param_add + id[a[3]].cv; }
                else if (id[a[3]].param1 && id[a[2]].isc) { id[a[1]].param1 = id[a[3]].param1; id[a[1]].param_add = id[a[3]].param_add + id[a[2]].cv; }
            }
            break;
        case 65: case 66:                                                                                                                                     // OpAccessChain, OpInBoundsAccessChain
            if (n >= 5 && VKRS_OK(a[2]) && VKRS_OK(a[3]) && id[a[2]].hasb && id[a[2]].bind == binding && id[a[2]].set1 <= 1 && id[a[3]].isc && id[a[3]].cv == VKRS_RENDER_SCALE_MEMBER) {
                int is_rt = n >= 6 && VKRS_OK(a[4]) && id[a[4]].isc && id[a[4]].cv == 0;
                out |= is_rt ? VKRS_SPV_RT : VKRS_SPV_TEX;
                if (!is_rt && cur_fn && n >= 6 && VKRS_OK(a[4]) && id[a[4]].param1 && nhelp < 16) {
                    int dup = 0; for (int h = 0; h < nhelp; h++) if (helpers[h].fn == cur_fn) dup = 1;
                    if (!dup) { helpers[nhelp].fn = cur_fn; helpers[nhelp].arg = (uint8_t)(id[a[4]].param1 - 1); helpers[nhelp].add = id[a[4]].param_add; nhelp++; }
                }
            }
            break;
        default: break;
        }
        p += n;
    }
    // Pass 2: track image variable sources and per-binding render_scale[1..72] slots across OpImageFetch / OpImageQuerySize*
    for (size_t p = 5; p < nw;) {
        uint32_t op = w[p] & 0xffff, n = w[p] >> 16; const uint32_t *a = w + p + 1;
        if (!n || p + n > nw) break;
        switch (op) {
        case 59: case 61: case 83: case 86: case 100:                                                                                                         // OpVariable, OpLoad, OpCopyObject, OpSampledImage, OpImage
            if (n >= 3 && VKRS_OK(a[0]) && VKRS_OK(a[1])) { id[a[1]].dim1 = id[a[0]].dim1; id[a[1]].plain2d = id[a[0]].plain2d; }
            if (n >= 3 && VKRS_OK(a[1])) id[a[1]].src = op == 59 ? a[1] + 1 : n >= 4 && VKRS_OK(a[2]) ? id[a[2]].src : 0;
            if (op == 59 && n >= 5 && VKRS_OK(a[1]) && VKRS_OK(a[3]) && id[a[3]].isc) { id[a[1]].cv = id[a[3]].cv; id[a[1]].isc = 1; }
            if (op != 59 && n >= 4 && VKRS_OK(a[1]) && VKRS_OK(a[2])) {
                id[a[1]].slot = vkrs_slot_merge(id[a[1]].slot, id[a[2]].slot);
                if (id[a[2]].qbind) id[a[1]].qbind = id[a[2]].qbind;
                if (op == 61 && id[a[2]].isc) { id[a[1]].cv = id[a[2]].cv; id[a[1]].isc = 1; }
            }
            break;
        case 62:                                                                                                                                              // OpStore (Function-scope temp holding a constant index or scaled coord)
            if (n >= 3 && VKRS_OK(a[0]) && VKRS_OK(a[1])) {
                if (id[a[1]].isc) { id[a[0]].cv = id[a[1]].cv; id[a[0]].isc = 1; } else id[a[0]].isc = 0;
                id[a[0]].slot = id[a[1]].slot;
                id[a[0]].qbind = id[a[1]].qbind;
            }
            break;
        case 65: case 66:                                                                                                                                     // OpAccessChain, OpInBoundsAccessChain
            if (n >= 4 && VKRS_OK(a[0]) && VKRS_OK(a[1])) { id[a[1]].dim1 = id[a[0]].dim1; id[a[1]].plain2d = id[a[0]].plain2d; }
            if (n >= 4 && VKRS_OK(a[1]) && VKRS_OK(a[2])) id[a[1]].src = id[a[2]].src;
            if (n >= 6 && VKRS_OK(a[1]) && VKRS_OK(a[2]) && VKRS_OK(a[3]) && VKRS_OK(a[4]) &&
                id[a[2]].hasb && id[a[2]].bind == binding && id[a[2]].set1 <= 1 &&
                id[a[3]].isc && id[a[3]].cv == VKRS_RENDER_SCALE_MEMBER && id[a[4]].isc && id[a[4]].cv >= 1 && id[a[4]].cv <= 72)
                id[a[1]].slot = (uint8_t)id[a[4]].cv;
            break;
        case 57:                                                                                                                                              // OpFunctionCall
            if (n >= 4 && VKRS_OK(a[1])) {
                uint32_t callee = a[2], nargs = n - 4;
                for (int h = 0; h < nhelp; h++) if (helpers[h].fn == callee && helpers[h].arg < nargs) {
                    uint32_t aid = a[3 + helpers[h].arg];
                    uint32_t sl = (VKRS_OK(aid) && id[aid].isc) ? id[aid].cv + helpers[h].add : 0;
                    uint8_t s8 = (sl >= 1 && sl <= 72) ? (uint8_t)sl : 0xFF;
                    id[a[1]].slot = vkrs_slot_merge(id[a[1]].slot, s8);
                    if (fb) for (uint32_t j = 0; j < nargs; j++) if (j != helpers[h].arg && VKRS_OK(a[3 + j]) && id[a[3 + j]].qbind)
                        vkrs_fb_note(fb, id[a[3 + j]].qbind - 1, s8, 1);
                    break;
                }
            }
            break;
        case 79: case 80: case 81: case 109: case 110: case 111: case 112: case 124:
        case 128: case 129: case 130: case 131: case 132: case 133: case 135: case 136: case 142: case 169: case 245:
            if (n >= 4 && VKRS_OK(a[1])) {
                uint32_t start = op == 169 ? 3 : 2, step = op == 245 ? 2 : 1;
                uint32_t end = op == 79 ? (n > 5 ? 5 : n - 1) : op == 81 ? 3 : n - 1;
                uint8_t sl = 0; uint32_t qb = 0;
                for (uint32_t j = start; j < end; j += step) if (VKRS_OK(a[j])) {
                    sl = vkrs_slot_merge(sl, id[a[j]].slot);
                    if (id[a[j]].qbind && !qb) qb = id[a[j]].qbind;
                }
                id[a[1]].slot = vkrs_slot_merge(id[a[1]].slot, sl);
                if (qb) id[a[1]].qbind = qb;
            }
            break;
        case 12:                                                                                                                                              // OpExtInst (e.g. Floor/Clamp)
            if (n >= 6 && VKRS_OK(a[1])) {
                uint8_t sl = 0; uint32_t qb = 0;
                for (uint32_t j = 4; j < n - 1; j++) if (VKRS_OK(a[j])) {
                    sl = vkrs_slot_merge(sl, id[a[j]].slot);
                    if (id[a[j]].qbind && !qb) qb = id[a[j]].qbind;
                }
                id[a[1]].slot = vkrs_slot_merge(id[a[1]].slot, sl);
                if (qb) id[a[1]].qbind = qb;
            }
            break;
        case 95: case 98: case 103: case 104:                                                                                                                 // OpImageFetch, OpImageRead, OpImageQuerySizeLod, OpImageQuerySize
            if (n >= 4 && VKRS_OK(a[2]) && id[a[2]].dim1 >= 2 && id[a[2]].dim1 <= 5) out |= VKRS_SPV_PIXEL;
            if (fb && op != 98 && n >= 4 && VKRS_OK(a[2]) && id[a[2]].plain2d) {
                uint32_t v = id[a[2]].src;
                if (!v || !VKRS_OK(v - 1) || !id[v - 1].hasb || id[v - 1].set1 > 1) fb->all = 1;
                else {
                    uint32_t bind = id[v - 1].bind;
                    if (op == 95) {
                        uint8_t sl = (n >= 5 && VKRS_OK(a[3])) ? id[a[3]].slot : 0;
                        vkrs_fb_note(fb, bind, sl, 1);
                    } else {
                        vkrs_fb_note(fb, bind, 0, 0);
                        if (VKRS_OK(a[1])) id[a[1]].qbind = bind + 1;
                    }
                }
            }
            break;
        default: break;
        }
        p += n;
    }
    if (fb && !fb->all && fb->n > 0) {
        int ok = 1, any_slot = 0;
        for (uint32_t i = 0; i < fb->n; i++) {
            if (fb->slot[i] == 0xFF) { ok = 0; break; }
            if (fb->slot[i] >= 1 && fb->slot[i] <= 72) any_slot = 1;
        }
        fb->per_tex = (uint8_t)(ok && any_slot);
    }
    #undef VKRS_OK
    free(id);
    return out;
}
#endif
