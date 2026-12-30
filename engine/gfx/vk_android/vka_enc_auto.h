// PEANUTS: adaptive command encoder gate (vka_enc.c, DM_VK_ENC_AUTO).
// Light frames (few draws, short recording) cost more CPU and power when split across vk-replay + vk-enc (ring copies, second core wake, sync drains) than recording directly on
// the replay thread. Heavy frames (many draws or long recording) benefit from overlapping Vulkan command encoding on vk-enc. Pure logic so host unit tests can exercise it directly.
#pragma once
#include <stdint.h>

enum {
    VKA_ENC_ON_DRAWS = 800,
    VKA_ENC_ON_FRAMES = 8,
    VKA_ENC_BURST_DRAWS = 1500,
    VKA_ENC_BURST_FRAMES = 3,
    VKA_ENC_OFF_DRAWS = 550,
    VKA_ENC_OFF_FRAMES = 60,
};
#define VKA_ENC_ON_NS     6000000ull   // 6.0 ms recording
#define VKA_ENC_BURST_NS 10000000ull   // 10.0 ms recording
#define VKA_ENC_OFF_NS    4500000ull   // 4.5 ms recording

typedef struct {
    int on;
    int hi_run;
    int lo_run;
    int burst_run;
} vka_enc_auto;

// Advance one frame with that frame's draw count and replay recording time (ns). Returns 1 if `a->on` changed, 0 otherwise.
static inline int vka_enc_auto_step(vka_enc_auto *a, uint64_t draws, uint64_t rec_ns) {
    if (!a->on) {
        int burst = draws >= VKA_ENC_BURST_DRAWS || rec_ns >= VKA_ENC_BURST_NS;
        int hi = burst || draws >= VKA_ENC_ON_DRAWS || rec_ns >= VKA_ENC_ON_NS;
        a->burst_run = burst ? a->burst_run + 1 : 0;
        a->hi_run = hi ? a->hi_run + 1 : 0;
        if (a->burst_run >= VKA_ENC_BURST_FRAMES || a->hi_run >= VKA_ENC_ON_FRAMES) {
            a->on = 1;
            a->hi_run = a->lo_run = a->burst_run = 0;
            return 1;
        }
        return 0;
    }
    if (draws <= VKA_ENC_OFF_DRAWS && rec_ns <= VKA_ENC_OFF_NS) a->lo_run++;
    else a->lo_run = 0;
    if (a->lo_run >= VKA_ENC_OFF_FRAMES) {
        a->on = 0;
        a->hi_run = a->lo_run = a->burst_run = 0;
        return 1;
    }
    return 0;
}
