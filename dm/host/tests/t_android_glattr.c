// PEANUTS: the EGL attribute lists the Android GL layer hands the system's EGL (vka_glattr.h; vka_gl.c eglBindAPI, eglChooseConfig, eglCreateContext)
#include "../../gfx/vk_android/vka_glattr.h"
#include <stdio.h>

static int checks, fails;
#define CHECK(c, msg) do { checks++; if (!(c)) { fails++; fprintf(stderr, "FAIL: %s\n", msg); } } while (0)

int main(void) {
    CHECK(vkg_api(VKG_OPENGL_API) == VKG_OPENGL_ES_API, "the desktop GL API becomes OpenGL ES");
    CHECK(vkg_api(VKG_OPENGL_ES_API) == VKG_OPENGL_ES_API && vkg_api(0) == 0, "other APIs pass");

    // a config list as a desktop GL game gives it: RGBA8, depth 24, window and pbuffer surfaces, the desktop GL renderable type, conformant to GL and ES 2
    const int32_t cfg[] = {0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3025, 24, 0x3033, 0x5, VKG_RENDERABLE_TYPE, VKG_OPENGL_BIT, VKG_CONFORMANT, VKG_OPENGL_BIT | 0x4, VKG_NONE};
    int32_t out[64];
    int n = vkg_config_attrs(cfg, out, 64);
    CHECK(n == 8 && out[16] == VKG_NONE, "every pair kept, the list ended");
    CHECK(out[12] == VKG_RENDERABLE_TYPE && out[13] == VKG_OPENGL_ES3_BIT, "the renderable type's desktop bit becomes the ES 3 bit");
    CHECK(out[14] == VKG_CONFORMANT && out[15] == (VKG_OPENGL_ES3_BIT | 0x4), "conformance too, its other bits kept");
    CHECK(out[0] == 0x3024 && out[1] == 8 && out[10] == 0x3033 && out[11] == 0x5, "the other attributes as the game gave them");
    CHECK(vkg_config_attrs(NULL, out, 64) == 0 && out[0] == VKG_NONE, "no list: an empty one");
    CHECK(vkg_config_attrs(cfg, out, 5) == 2 && out[4] == VKG_NONE, "a small output keeps whole pairs and its end");

    // the game's context list (client version 3), with the desktop attributes a GL 4 game could add
    const int32_t ctx[] = {0x3098, 3, VKG_CONTEXT_PROFILE_MASK, 0x1, VKG_CONTEXT_FLAGS, VKG_FORWARD_COMPATIBLE_BIT | 0x1, VKG_NONE};
    n = vkg_context_attrs(ctx, out, 64);
    CHECK(n == 2 && out[0] == 0x3098 && out[1] == 3, "the version kept");
    CHECK(out[2] == VKG_CONTEXT_FLAGS && out[3] == 0x1 && out[4] == VKG_NONE, "the profile mask gone, forward compatibility dropped from the flags");

    // PEANUTS: a desktop GL 4.5 request (NVIDIA's driver on the console) is clamped to the OpenGL ES 3.2 the system has
    const int32_t ctx45[] = {VKG_CONTEXT_MAJOR_VERSION, 4, VKG_CONTEXT_MINOR_VERSION, 5, VKG_CONTEXT_PROFILE_MASK, 0x1, VKG_NONE};
    n = vkg_context_attrs(ctx45, out, 64);
    CHECK(n == 2 && out[0] == VKG_CONTEXT_MAJOR_VERSION && out[1] == 3 && out[2] == VKG_CONTEXT_MINOR_VERSION && out[3] == 2 && out[4] == VKG_NONE, "a 4.5 request becomes 3.2");

    // PEANUTS begin: the GL names with more than two stack-passed arguments: the ones with a wrapper (vka_gl.c WIDE) are no longer refused, the rest still are
    const char *wrapped[] = {"glTexSubImage3D", "glTexSubImage3DOES", "glCompressedTexSubImage3D", "glCompressedTexSubImage3DOES", "glCopyImageSubData", "glCopyImageSubDataEXT", "glCopyImageSubDataOES"};
    const char *refused[] = {"glCopyImageSubDataNV", "glTexSubImage3DNV", "glCompressedTexSubImage3DNV", "glExtGetTexSubImageQCOM", "glClearTexSubImageEXT", "glGetPerfCounterInfoINTEL"};
    int w = 1, r = 1;
    for (size_t i = 0; i < sizeof wrapped / sizeof *wrapped; i++) w &= vkg_wide_is_wrapped(wrapped[i]) && !vkg_wide_is_refused(wrapped[i]);
    for (size_t i = 0; i < sizeof refused / sizeof *refused; i++) r &= vkg_wide_is_refused(refused[i]) && !vkg_wide_is_wrapped(refused[i]);
    CHECK(w && sizeof vkg_wide_wrapped / sizeof *vkg_wide_wrapped == sizeof wrapped / sizeof *wrapped, "the wrapped wide names are served, not refused");
    CHECK(r && sizeof vkg_wide_refused / sizeof *vkg_wide_refused == sizeof refused / sizeof *refused, "the other wide names are still refused");
    CHECK(!vkg_wide_is_wrapped("glTexSubImage2D") && !vkg_wide_is_refused("glTexSubImage2D") && !vkg_wide_is_wrapped("glTexImage3D") && !vkg_wide_is_refused("glTexImage3D"), "names with ten arguments or fewer are neither");
    CHECK(vkg_wide_is_refused("glTexSubImage3DNV") && vkg_wide_is_refused("glCompressedTexSubImage3DNV"), "GL_NV_texture_array's eleven-argument functions are refused");

    // PEANUTS: GLSL ES source adaptation (vkg_sanitize_glsl)
    {
        const char *plain = "#version 300 es\nvoid main() { gl_Position = vec4(0.0); }\n";
        CHECK(vkg_sanitize_glsl(1, &plain, NULL, "GL_EXT_gpu_shader5") == NULL, "plain ES 3.00 shader needs no rewrite");

        const char *nv_req = "#version 300 es\n#extension GL_EXT_gpu_shader4 : enable\n#extension GL_NV_gpu_shader5  : require\nvoid main() {}\n";
        char *r1 = vkg_sanitize_glsl(1, &nv_req, NULL, "GL_OES_EGL_image GL_EXT_gpu_shader5");
        CHECK(r1 && strstr(r1, "#extension GL_EXT_gpu_shader5 : enable\n") && !strstr(r1, "GL_NV_gpu_shader5"), "GL_NV_gpu_shader5 : require -> GL_EXT_gpu_shader5 : enable when driver supports EXT");
        free(r1);

        char *r2 = vkg_sanitize_glsl(1, &nv_req, NULL, "GL_OES_EGL_image");
        CHECK(r2 && strstr(r2, "// #extension GL_NV_gpu_shader5  : require\n"), "GL_NV_gpu_shader5 : require commented out when driver lacks EXT");
        free(r2);

        char *r3 = vkg_sanitize_glsl(1, &nv_req, NULL, "GL_NV_gpu_shader5");
        CHECK(r3 == NULL, "supported GL_NV_gpu_shader5 stays untouched");

        const char *mrt = "#version 300 es\n#extension GL_NV_gpu_shader5  : enable\nprecision mediump float;out vec4 out_FragColor;in vec4 uv;\nvoid main() { gl_FragData[1] = uv; gl_FragData[0] = uv; }\n";
        char *r4 = vkg_sanitize_glsl(1, &mrt, NULL, "GL_EXT_gpu_shader5");
        CHECK(r4 && strstr(r4, "layout(location=0) out vec4 _vkg_fd[2];") && !strstr(r4, "out_FragColor") && strstr(r4, "_vkg_fd[1] = uv; _vkg_fd[0] = uv;"),
              "gl_FragData in ES 3.00 rewritten to layout(location=0) out vec4 _vkg_fd[2] and unused out_FragColor removed");
        free(r4);

        const char *parts[2] = {"#version 300 es\n#extension GL_NV_gpu_shader5 : require\nXXXX", "void main() {}\nYYYY"};
        int lens[2] = {55, 15};
        char *r5 = vkg_sanitize_glsl(2, parts, lens, "GL_EXT_gpu_shader5");
        CHECK(r5 && !strcmp(r5, "#version 300 es\n#extension GL_EXT_gpu_shader5 : enable\nvoid main() {}\n"), "multi-part glShaderSource with explicit lengths");
        free(r5);
    }
    // PEANUTS end

    printf("GL layer attributes: %d/%d checks %s\n", checks - fails, checks, fails ? "FAIL" : "ok");
    return fails != 0;
}
