// Standalone tests use fake module memory and page permissions, without game bytes.
#include <assert.h>
#include "runtime_under_test.c"

module_t module;
module_t *g_mod = &module;
int g_nmod = 1;
static int open_fail, restore_fail, protects, descriptions;
static const char *mode;
static uint64_t actor_arg;
static unsigned calls;
const char *mock_getenv(const char *name) { return mode; }
int plat_mem_read(uint64_t at, void *out, size_t size) { memcpy(out, (void *)at, size); return 0; }
int plat_mem_region(uint64_t at, uint64_t *start, uint64_t *size, int *prot) {
    *start = at & ~(uint64_t)4095; *size = 4096; *prot = PROT_READ; return 0;
}
size_t plat_page_size(void) { return 4096; }
int mprotect(void *at, size_t size, int prot) {
    protects++;
    if ((prot & PROT_WRITE) && open_fail) return -1;
    if (!(prot & PROT_WRITE) && restore_fail) { restore_fail = 0; return -1; }
    return 0;
}
uint32_t thr_cur_handle(void) { return 0x1001; }
void mock_log(void) { descriptions++; }
void die(const char *text) { abort(); }
static uint64_t original(uint64_t actor) { actor_arg = actor; calls++; return 0x12345678; }
static uint64_t *slot(unsigned off) { return (uint64_t *)(module.base + 0x26a77c8 + off); }

static void reset(void) {
    memset(module.base, 0, 0x2700000);
    strcpy(module.build_id, "061d2a06cd700785e987c42ce2d72231");
    *slot(0x30) = (uint64_t)module.base + 0xbcbd70;
    *slot(0x48) = (uint64_t)module.base + 0x44cc50;
    *slot(0x08) = (uint64_t)module.base + 0xb4bad0;
    *(uint32_t *)(module.base + 0xbcbd70) = 0xd10203ff;
    *(uint32_t *)(module.base + 0x44cc50) = 0xd10283ff;
    *(uint32_t *)(module.base + 0xb4bad0) = 0xa9be4ff4;
    protects = open_fail = restore_fail = descriptions = calls = 0;
    mode = "observe";
}

int main(void) {
    module.base = calloc(1, 0x2700000);
    assert(module.base); strcpy(module.name, "main");
    reset(); mode = NULL; dm_game_loaded(); assert(protects == 0);
    reset(); mode = "switch"; dm_game_loaded(); assert(protects == 0);
    reset(); module.build_id[0] = 'f'; dm_game_loaded(); assert(protects == 0);
    reset(); *slot(0x08) = 1; dm_game_loaded(); assert(protects == 0);
    reset(); *(uint32_t *)(module.base + 0x44cc50) = 0xd43e0000;
    dm_game_loaded(); assert(protects == 0); // Existing probes must not combine with these hooks.
    reset(); open_fail = 1; dm_game_loaded();
    assert(*slot(0x30) == (uint64_t)module.base + 0xbcbd70);
    reset(); restore_fail = 1; dm_game_loaded();
    assert(protects == 3 && *slot(0x08) == (uint64_t)module.base + 0xb4bad0);
    reset(); dm_game_loaded();
    assert(protects == 2 && *slot(0x30) == (uint64_t)ada_start);
    assert(*slot(0x48) == (uint64_t)ada_frame && *slot(0x08) == (uint64_t)ada_destroy);
    dm_game_loaded(); assert(protects == 2); // A repeated install leaves the original chain intact.

    uint8_t *actor = calloc(1, 0x5e00);
    assert(actor);
    *(uint64_t *)actor = (uint64_t)module.base + 0x26a77c8;
    start_original = frame_original = destroy_original = original;
    assert(ada_start((uint64_t)actor) == 0x12345678);
    assert(calls == 1 && actor_arg == (uint64_t)actor && atomic_load(&active_actor) == (uint64_t)actor);
    unsigned before = descriptions;
    assert(ada_frame((uint64_t)actor) == 0x12345678);
    assert(descriptions == before + 1 && calls == 2);
    ada_frame((uint64_t)actor); assert(descriptions == before + 1 && calls == 3);
    assert(ada_destroy((uint64_t)actor) == 0x12345678);
    assert(calls == 4 && atomic_load(&active_actor) == 0);
    free(actor); free(module.base);
    puts("RE6 lifecycle gates, rollback, forwarding and invalidation passed");
    return 0;
}
