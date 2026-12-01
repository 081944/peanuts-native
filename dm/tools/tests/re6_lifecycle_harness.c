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
static uint64_t released[9];
static unsigned release_calls;
static void release_resource(uint64_t manager, uint64_t resource) {
    assert(manager && release_calls < 9);
    released[release_calls++] = resource;
}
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
    memset(module.base, 0, 0x2b00000);
    strcpy(module.build_id, "061d2a06cd700785e987c42ce2d72231");
    *slot(0x30) = (uint64_t)module.base + 0xbcbd70;
    *slot(0x48) = (uint64_t)module.base + 0x44cc50;
    *slot(0x08) = (uint64_t)module.base + 0xb4bad0;
    *(uint32_t *)(module.base + 0xbcbd70) = 0xd10203ff;
    *(uint32_t *)(module.base + 0x44cc50) = 0xd10283ff;
    *(uint32_t *)(module.base + 0xb4bad0) = 0xa9be4ff4;
    *(uint32_t *)(module.base + 0x49bca0) = 0xa9be4ff4;
    *(uint32_t *)(module.base + 0x124d3c0) = 0xa9bd57f6;
    *(uint32_t *)(module.base + 0x138e8f0) = 0x6db82beb;
    protects = open_fail = restore_fail = descriptions = calls = 0;
    mode = "observe";
}

int main(void) {
    module.base = calloc(1, 0x2b00000);
    assert(module.base); strcpy(module.name, "main");
    reset(); mode = "off"; dm_game_loaded(); assert(protects == 0);
    reset(); mode = "invalid"; dm_game_loaded(); assert(protects == 0);
    reset(); mode = NULL; dm_game_loaded();
    assert(protects == 2 && switch_enabled == 1 && atomic_load(&runtime_state) == 1);
    reset(); module.build_id[0] = 'f'; dm_game_loaded(); assert(protects == 0);
    reset(); *slot(0x08) = 1; dm_game_loaded(); assert(protects == 0);
    reset(); *(uint32_t *)(module.base + 0x44cc50) = 0xd43e0000;
    dm_game_loaded(); assert(protects == 0); // Existing probes must not combine with these hooks.
    reset(); *(uint32_t *)(module.base + 0x138e8f0) = 0;
    dm_game_loaded(); assert(protects == 0); // Chain setter entry word must match.
    reset(); open_fail = 1; dm_game_loaded();
    assert(*slot(0x30) == (uint64_t)module.base + 0xbcbd70);
    reset(); restore_fail = 1; dm_game_loaded();
    assert(protects == 3 && *slot(0x08) == (uint64_t)module.base + 0xb4bad0);
    reset(); dm_game_loaded();
    assert(protects == 2 && switch_enabled == 0 && *slot(0x30) == (uint64_t)ada_start);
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
    assert(!request_costume(2)); // Observation mode cannot request a change.
    switch_enabled = 1;
    atomic_store(&runtime_state, 1);
    uint8_t original_material[128] = {0};
    strcpy((char *)original_material + 12, "data\\chara\\pl\\pl0600\\model\\pl0600_0");
    ada_start((uint64_t)actor);
    assert(atomic_load(&switch_status) == -4 && !request_costume(2));
    costume_update((uint64_t)actor);
    assert(!atomic_load(&material_variant)); // start and early updates can precede material binding.
    *(uint32_t *)(actor + 0x14) = 2;
    *(uint64_t *)(actor + 0x130) = (uint64_t)original_material;
    costume_update((uint64_t)actor);
    assert(atomic_load(&material_variant) == '0' && atomic_load(&switch_status) == 1);
    assert(!request_costume(4)); // Out-of-range costume index is refused.
    assert(request_costume(1));
    assert(!request_costume(2)); // A pending request is never overwritten by another click.
    costume_update((uint64_t)actor);
    assert(atomic_load(&switch_status) == 1 && !atomic_load(&pending_request));
    atomic_store(&pending_request, ((uint64_t)(atomic_load(&actor_generation) - 1) << 32) | 2);
    costume_update((uint64_t)actor); assert(!loading_model); // Discard the previous actor's request.
    uint8_t model[256] = {0}, other_model[256] = {0}, other_material[256] = {0};
    uint8_t dress_model[256] = {0}, dress_material[256] = {0}, dress_chain[256] = {0};
    uint8_t chain_obj[0x400] = {0};
    *(uint64_t *)(actor + 0x120) = (uint64_t)model;
    *(uint32_t *)(actor + 0x560) = 51;
    *(uint32_t *)(actor + 0x14) = 2;
    *(uint32_t *)(other_model + 0x54) = 1;
    *(uint32_t *)(other_model + 0x78) = 48; // Wrong bone count for costume 2 (expects 51).
    cached_models[1] = (uint64_t)other_model;
    cached_materials[1] = (uint64_t)other_material;
    assert(request_costume(2)); costume_update((uint64_t)actor);
    assert(loading_model && atomic_load(&switch_status) == 12);
    assert(*(uint64_t *)(actor + 0x120) == (uint64_t)model); // Never install geometry before its material is ready.
    *(uint32_t *)(other_material + 0x54) = 1;
    costume_update((uint64_t)actor);
    assert(atomic_load(&switch_status) == -2 && !loading_model);
    assert(*(uint64_t *)(actor + 0x120) == (uint64_t)model);

    // Costume 3 (White dress / Qipao, 48 bones) waits for model, material and chain when chain is present.
    *(uint64_t *)(actor + 0x4f18) = (uint64_t)chain_obj;
    *(uint32_t *)(dress_model + 0x54) = 1;
    *(uint32_t *)(dress_model + 0x78) = 47; // Wrong bone count for costume 3 (expects 48).
    *(uint32_t *)(dress_material + 0x54) = 1;
    cached_models[2] = (uint64_t)dress_model;
    cached_materials[2] = (uint64_t)dress_material;
    cached_chains[2] = (uint64_t)dress_chain;
    assert(request_costume(3)); costume_update((uint64_t)actor);
    assert(loading_model == (uint64_t)dress_model && atomic_load(&switch_status) == 13);
    costume_update((uint64_t)actor);
    assert(loading_model == (uint64_t)dress_model); // Waits until chain resource is ready.
    *(uint32_t *)(dress_chain + 0x54) = 1;
    costume_update((uint64_t)actor);
    assert(atomic_load(&switch_status) == -2 && !loading_model); // Refuses 47-bone dress model.

    uint64_t manager_vtable[16] = {0}, manager = (uint64_t)manager_vtable;
    manager_vtable[0x78 / 8] = (uint64_t)release_resource;
    *(uint64_t *)(module.base + 0x2a5ff98) = (uint64_t)&manager;
    cached_models[0] = (uint64_t)model;
    cached_materials[0] = (uint64_t)original_material;
    assert(request_costume(1));
    assert(ada_destroy((uint64_t)actor) == 0x12345678);
    assert(calls == 5 && atomic_load(&active_actor) == 0);
    assert(release_calls == 7);
    assert(released[0] == (uint64_t)model && released[1] == (uint64_t)other_model && released[2] == (uint64_t)dress_model);
    assert(released[3] == (uint64_t)original_material && released[4] == (uint64_t)other_material && released[5] == (uint64_t)dress_material);
    assert(released[6] == (uint64_t)dress_chain);
    for (int i = 0; i < COSTUME_COUNT; ++i)
        assert(!cached_models[i] && !cached_materials[i] && !cached_chains[i]);
    assert(!atomic_load(&pending_request) && atomic_load(&switch_status) == 0);
    assert(!request_costume(2) && !request_costume(3)); // Destruction invalidates UI requests as well as retained resources.
    free(actor); free(module.base);
    puts("RE6 lifecycle gates, rollback, forwarding and invalidation passed");
    return 0;
}
