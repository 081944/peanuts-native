// RE6's verified Ada lifecycle, main build 061d2a06cd700785e987c42ce2d72231.
// In-scene costume switching runs on the unit's game thread and coordinates model, material and chain physics.
#include "dm.h"
#include <stdatomic.h>
#include <sys/mman.h>

#define COSTUME_COUNT 3

typedef uint64_t (*unit_fn)(uint64_t);
typedef void (*set_obj_fn)(uint64_t, uint64_t);
typedef void (*lookat_setup_fn)(uint64_t, uint64_t, int, int, int, int, int, int);
static uint64_t main_base;
static _Atomic uint64_t active_actor;
static _Atomic unsigned actor_generation;
static unit_fn start_original, frame_original, destroy_original;
static set_obj_fn set_model_fn, set_material_fn, set_chain_resource_fn;
static lookat_setup_fn lookat_setup;
static _Atomic int runtime_state, switch_status;
static _Atomic uint64_t pending_request;
static _Atomic int switch_enabled;
static uint64_t cached_models[COSTUME_COUNT], cached_materials[COSTUME_COUNT], cached_chains[COSTUME_COUNT], loading_model;
static _Atomic char material_variant;
static int loading_costume, current_costume = 1;
extern uint32_t thr_cur_handle(void);

static const char *const costume_paths[COSTUME_COUNT] = {
    "data\\chara\\pl\\pl0600\\model\\pl0600",
    "data\\chara\\pl\\pl06a0\\model\\pl0600",
    "data\\chara\\pl\\pl06b0\\model\\pl0600",
};
static const uint32_t costume_bones[COSTUME_COUNT] = {51, 51, 48};

static int read64(uint64_t at, uint64_t *value) { return !plat_mem_read(at, value, sizeof *value); }
static int read32(uint64_t at, uint32_t *value) { return !plat_mem_read(at, value, sizeof *value); }
static int read16(uint64_t at, uint16_t *value) { return !plat_mem_read(at, value, sizeof *value); }

// Collect unique cConstraint instances attached to actor->mJoint[0..bones-1]
// (excluding chain and lookat's 6 constraints, which are rebound separately).
static unsigned collect_constraints(uint64_t actor, uint32_t bones, uint64_t chain,
                                    const uint64_t lookat_cns[6], uint64_t *out, unsigned cap) {
    uint64_t joints = 0;
    unsigned count = 0;
    if (!read64(actor + 0x568, &joints) || !joints) return 0;
    for (uint32_t i = 0; i < bones; ++i) {
        uint64_t node = 0, node_vt = 0, cns = 0;
        if (!read64(joints + (uint64_t)i * 0xc0 + 0x08, &node) || !node) continue;
        if (!read64(node, &node_vt) || node_vt != main_base + 0x28a3ee0) continue;
        if (!read64(node + 0x08, &cns)) continue;
        for (unsigned hop = 0; cns && hop < 256; ++hop) {
            uint64_t next = 0, cns_vt = 0, set_target = 0, cns_model = 0;
            if (!read64(cns + 0x60, &next)) break;
            int skip = (cns == chain);
            for (int k = 0; !skip && k < 6; ++k) if (lookat_cns[k] && cns == lookat_cns[k]) skip = 1;
            for (unsigned j = 0; !skip && j < count; ++j) if (out[j] == cns) skip = 1;
            if (!skip && read64(cns, &cns_vt) && cns_vt &&
                read64(cns_vt + 0xf0, &set_target) && set_target == main_base + 0x1397ff0 &&
                read64(cns + 0x80, &cns_model) && cns_model == actor) {
                if (count < cap) out[count++] = cns;
                else LOG("[RED] RE6 costume: constraint buffer full (cap=%u)", cap);
            }
            cns = next;
        }
    }
    return count;
}

static void call_cns_detach(uint64_t cns) {
    uint64_t vt = 0, detach = 0;
    if (cns && read64(cns, &vt) && vt && read64(vt + 0xd0, &detach) && detach)
        ((void (*)(uint64_t))detach)(cns);
}

static void call_cns_set_model(uint64_t cns, uint64_t model) {
    uint64_t vt = 0, set_model = 0;
    if (cns && read64(cns, &vt) && vt && read64(vt + 0xf8, &set_model) && set_model)
        ((void (*)(uint64_t, uint64_t))set_model)(cns, model);
}

static uint64_t resource_manager(void) {
    uint64_t manager = 0;
    read64(main_base + 0x2a5ff98, &manager);
    return manager;
}

static void release_models(void) {
    uint64_t manager = resource_manager(), vt = 0, release = 0;
    if (manager && read64(manager, &vt) && read64(vt + 0x78, &release)) {
        for (int i = 0; i < COSTUME_COUNT; ++i) if (cached_models[i])
            ((void (*)(uint64_t, uint64_t))release)(manager, cached_models[i]);
        for (int i = 0; i < COSTUME_COUNT; ++i) if (cached_materials[i])
            ((void (*)(uint64_t, uint64_t))release)(manager, cached_materials[i]);
        for (int i = 0; i < COSTUME_COUNT; ++i) if (cached_chains[i])
            ((void (*)(uint64_t, uint64_t))release)(manager, cached_chains[i]);
    }
    memset(cached_models, 0, sizeof cached_models);
    memset(cached_materials, 0, sizeof cached_materials);
    memset(cached_chains, 0, sizeof cached_chains);
    loading_model = 0;
}

// The UI publishes a generation-tagged request; only the actor's update consumes it.
static int request_costume(int costume) {
    if (!switch_enabled || !material_variant || atomic_load(&runtime_state) != 1 ||
        costume < 1 || costume > COSTUME_COUNT ||
        !atomic_load_explicit(&active_actor, memory_order_acquire)) return 0;
    uint64_t request = ((uint64_t)atomic_load(&actor_generation) << 32) | (unsigned)costume;
    uint64_t empty = 0;
    return atomic_compare_exchange_strong(&pending_request, &empty, request);
}

static void capture_material_variant(uint64_t actor) {
    if (atomic_load(&material_variant)) return;
    uint64_t material = 0;
    uint32_t state = 0;
    char path[64] = {0};
    const char *prefix = "data\\chara\\pl\\pl0600\\model\\pl0600_";
    // start() can return before the asynchronous material binding is installed.
    // Retry on the actor's game-thread update; never infer a variant from the model.
    if (!read32(actor + 0x14, &state) || (state & 7) != 2 ||
        !read64(actor + 0x130, &material) || !material ||
        plat_mem_read(material + 12, path, sizeof path - 1)) return;
    if (strncmp(path, prefix, strlen(prefix)) ||
        path[strlen(prefix)] < '0' || path[strlen(prefix)] > '9' ||
        path[strlen(prefix) + 1] != 0) return;
    atomic_store(&material_variant, path[strlen(prefix)]);
    atomic_store(&switch_status, 1);
    LOG("RE6 costume: original material ready path=%s thread=%x", path, thr_cur_handle());
}

static void costume_update(uint64_t actor) {
    capture_material_variant(actor);
    uint64_t chain = 0;
    read64(actor + 0x4f18, &chain);
    uint64_t request = atomic_exchange(&pending_request, 0);
    if (request && (request >> 32) == atomic_load(&actor_generation)) {
        int target = (unsigned)request;
        if (loading_model) return;
        if (target == current_costume) { atomic_store(&switch_status, target); return; }
        if (target < 1 || target > COSTUME_COUNT) return;
        loading_costume = target;
        int slot = target - 1;
        if (!cached_models[slot] || !cached_materials[slot] || (chain && !cached_chains[slot])) {
            uint64_t manager = resource_manager(), vt = 0, load = 0;
            if (!manager || !read64(manager, &vt) || !read64(vt + 0x60, &load)) {
                atomic_store(&switch_status, -1); return;
            }
            const char *path = costume_paths[slot];
            if (!cached_models[slot])
                cached_models[slot] = ((uint64_t (*)(uint64_t, uint64_t, const char *, unsigned))load)(
                    manager, main_base + 0x2a5c868, path, 1);
            char material_path[80];
            snprintf(material_path, sizeof material_path, "%s_%c", path, material_variant);
            if (!cached_materials[slot])
                cached_materials[slot] = ((uint64_t (*)(uint64_t, uint64_t, const char *, unsigned))load)(
                    manager, main_base + 0x2a5c718, material_path, 1);
            if (chain && !cached_chains[slot])
                cached_chains[slot] = ((uint64_t (*)(uint64_t, uint64_t, const char *, unsigned))load)(
                    manager, main_base + 0x2a5e040, path, 1);
            LOG("RE6 costume: requested model %d resource=%#llx thread=%x", target,
                (unsigned long long)cached_models[slot], thr_cur_handle());
            LOG("RE6 costume: requested material %d resource=%#llx path=%s", target,
                (unsigned long long)cached_materials[slot], material_path);
            if (chain)
                LOG("RE6 costume: requested chain %d resource=%#llx path=%s", target,
                    (unsigned long long)cached_chains[slot], path);
        }
        loading_model = cached_models[slot];
        if (!cached_materials[slot] || (chain && !cached_chains[slot])) loading_model = 0;
        atomic_store(&switch_status, loading_model ? 10 + target : -1);
    }
    if (!loading_model) return;
    int slot = loading_costume - 1;
    uint32_t flags = 0;
    if (!read32(loading_model + 0x54, &flags)) { loading_model = 0; atomic_store(&switch_status, -1); return; }
    if ((flags & 0x11) != 1) return; // Keep the retained request while the engine's loader works.
    uint64_t material = cached_materials[slot];
    if (!material || !read32(material + 0x54, &flags)) {
        loading_model = 0; atomic_store(&switch_status, -1); return;
    }
    if ((flags & 0x11) != 1) return;
    uint64_t ctc = chain ? cached_chains[slot] : 0;
    if (chain) {
        if (!ctc || !read32(ctc + 0x54, &flags)) {
            loading_model = 0; atomic_store(&switch_status, -1); return;
        }
        if ((flags & 0x11) != 1) return;
    }
    uint32_t bones = 0, target_bones = 0, state = 0;
    uint64_t current = 0, current_bones = 0, new_bones = 0;
    uint8_t before[2048], after[2048];
    uint32_t expected_bones = costume_bones[slot];
    if (!read32(actor + 0x14, &state) || (state & 7) != 2 ||
        !read64(actor + 0x120, &current) || !current ||
        !read32(actor + 0x560, &bones) || !read32(loading_model + 0x78, &target_bones) ||
        (bones != 51 && bones != 48) || target_bones != expected_bones ||
        !read64(current + 0x70, &current_bones) || !read64(loading_model + 0x70, &new_bones) ||
        !current_bones || !new_bones) {
        LOG("[RED] RE6 costume: model/skeleton compatibility gate refused the switch (bones=%u target=%u expected=%u)",
            bones, target_bones, expected_bones);
        loading_model = 0; atomic_store(&switch_status, -2); return;
    }
    if (target_bones == bones &&
        (plat_mem_read(current_bones, before, bones * 24) ||
         plat_mem_read(new_bones, after, bones * 24) || memcmp(before, after, bones * 24))) {
        LOG("[RED] RE6 costume: same-count skeleton table mismatch refused the switch");
        loading_model = 0; atomic_store(&switch_status, -2); return;
    }
    uint8_t position[16], final_position[16];
    if (plat_mem_read(actor + 0x50, position, sizeof position)) {
        loading_model = 0; atomic_store(&switch_status, -2); return;
    }
    uint64_t target = loading_model;
    loading_model = 0;
    // Save LookAt joint IDs (actor+0x3618) before setModel destroys its 6 constraints.
    uint64_t lookat = 0, lookat_model = 0, lookat_cns[6] = {0};
    int lookat_joints[6] = {-1, -1, -1, -1, -1, -1};
    int restore_lookat = 0;
    if (read64(actor + 0x3618, &lookat) && lookat &&
        read64(lookat + 0x10, &lookat_model) && lookat_model == actor) {
        restore_lookat = 1;
        for (int k = 0; k < 6; ++k) {
            uint16_t jid = 0xffff;
            if (read16(lookat + 0x50 + (uint64_t)k * 0x20, &jid))
                lookat_joints[k] = (int)(int16_t)jid;
            read64(lookat + 0x1a0 + (uint64_t)k * 8, &lookat_cns[k]);
        }
    }
    // uModel::setModel frees actor+0x568 (cJoint[]) on bone-count changes (51 <-> 48)
    // without detaching cConstraints. Detach them while the old cJoint array is still live.
    static uint64_t saved_cns[512];
    unsigned saved_cns_count = collect_constraints(actor, bones, chain, lookat_cns, saved_cns, 512);
    for (unsigned i = 0; i < saved_cns_count; ++i)
        call_cns_detach(saved_cns[i]);
    if (chain && ctc)
        call_cns_set_model(chain, 0);
    // setModel (main+0x49bca0 -> main+0x12de800) reallocates bone/skinning buffers when bone count changes (51 <-> 48).
    set_model_fn(actor, target);
    // uModel retains an explicit rMaterial override at +0x130. setModel alone
    // rebuilds its slots from that old override, leaving retail clothes on new geometry.
    // The engine setter releases/retains the override and rebuilds the material slots.
    set_material_fn(actor, material);
    // cCnsTinyChain::setResource (main+0x138e8f0) only loads the .ctc nodes;
    // cCnsTinyChain::setModel (vtable+0xf8, main+0x13845e0) must re-attach to the new
    // skeleton and rebuild chain+0x374/0x378 bone indices through actor+0x570.
    if (chain && ctc) {
        set_chain_resource_fn(chain, ctc);
        call_cns_set_model(chain, actor);
        *(uint8_t *)(chain + 0x3d0) = 1;
    }
    if (restore_lookat)
        lookat_setup(lookat, actor, lookat_joints[0], lookat_joints[1], lookat_joints[2],
                     lookat_joints[3], lookat_joints[4], lookat_joints[5]);
    for (unsigned i = 0; i < saved_cns_count; ++i)
        call_cns_set_model(saved_cns[i], actor);
    // Mark joint evaluation order dirty so uModel::updateJoint rebuilds actor+0x578 for re-attached constraints.
    *(uint8_t *)(actor + 0x126d) = 1;
    uint64_t installed = 0, installed_material = 0, installed_chain = 0, installed_chain_model = 0;
    uint32_t installed_bones = 0;
    read64(actor + 0x120, &installed);
    read64(actor + 0x130, &installed_material);
    read32(actor + 0x560, &installed_bones);
    if (chain && ctc) {
        read64(chain + 0xd8, &installed_chain);
        read64(chain + 0x80, &installed_chain_model);
    }
    int same_position = !plat_mem_read(actor + 0x50, final_position, sizeof final_position) &&
                        !memcmp(position, final_position, sizeof position);
    if (installed != target || installed_material != material || installed_bones != expected_bones ||
        (chain && ctc && (installed_chain != ctc || installed_chain_model != actor)) || !same_position) {
        LOG("[RED] RE6 costume: post-set model/chain/transform check failed");
        atomic_store(&switch_status, -3); return;
    }
    current_costume = loading_costume;
    atomic_store(&switch_status, current_costume);
    LOG("RE6 costume: model, material and chain %d installed on thread=%x (bones=%u, rebound_cns=%u); actor and transform retained",
        current_costume, thr_cur_handle(), installed_bones, saved_cns_count);
}

static void describe_actor(const char *event, uint64_t actor) {
    uint64_t vt = 0, model = 0, chain = 0;
    uint32_t state = 0, bones = 0;
    if (!read64(actor, &vt) || vt != main_base + 0x26a77c8 ||
        !read64(actor + 0x120, &model) || !read32(actor + 0x14, &state) ||
        !read32(actor + 0x560, &bones) || !read64(actor + 0x4f18, &chain)) {
        LOG("[RED] RE6 lifecycle: invalid original Ada instance during %s", event);
        return;
    }
    char path[80] = {0};
    if (model && !plat_mem_read(model + 12, path, sizeof path - 1)) {
        for (size_t i = 0; i < sizeof path - 1 && path[i]; ++i)
            if ((unsigned char)path[i] < 32 || (unsigned char)path[i] > 126) { path[i] = 0; break; }
    }
    LOG("RE6 lifecycle: %s generation=%u thread=%x actor=%#llx state=%u model=%#llx bones=%u chain=%#llx path=%s",
        event, atomic_load(&actor_generation), thr_cur_handle(),
        (unsigned long long)actor, state & 7, (unsigned long long)model,
        bones, (unsigned long long)chain, path);
}

static uint64_t ada_start(uint64_t actor) {
    uint64_t result = start_original(actor);
    if (switch_enabled) {
        release_models();
        atomic_store(&material_variant, 0);
        current_costume = 1;
        atomic_store(&pending_request, 0);
        atomic_store(&switch_status, -4);
    }
    atomic_fetch_add(&actor_generation, 1);
    atomic_store_explicit(&active_actor, actor, memory_order_release);
    describe_actor("started", actor);
    return result;
}

static uint64_t ada_frame(uint64_t actor) {
    // Apply pending costume switches before the frame update so updateMotion and
    // updateJoint immediately evaluate the new skeleton and re-attached constraints.
    if (switch_enabled && actor == atomic_load_explicit(&active_actor, memory_order_acquire))
        costume_update(actor);
    // The original unit update remains responsible for animation, physics and game state.
    uint64_t result = frame_original(actor);
    static _Atomic unsigned logged_generation;
    unsigned generation = atomic_load(&actor_generation);
    if (actor == atomic_load_explicit(&active_actor, memory_order_acquire) &&
        generation != atomic_exchange(&logged_generation, generation)) {
        describe_actor("first update", actor);
    }
    if (switch_enabled && actor == atomic_load_explicit(&active_actor, memory_order_acquire))
        capture_material_variant(actor);
    return result;
}

static uint64_t ada_destroy(uint64_t actor) {
    uint64_t expected = actor;
    if (atomic_compare_exchange_strong_explicit(&active_actor, &expected, 0,
                                              memory_order_acq_rel, memory_order_acquire) && switch_enabled) {
        atomic_store(&pending_request, 0);
        atomic_store(&switch_status, 0);
        release_models();
    }
    describe_actor("destroying", actor);
    return destroy_original(actor);
}

void dm_game_loaded(void) {
    const char *mode = getenv("DM_RE6_LIFECYCLE");
    int enable_switch = 0;
    if (!mode || !mode[0] || !strcmp(mode, "switch") || !strcmp(mode, "switch-test")) {
        enable_switch = 1;
    } else if (!strcmp(mode, "observe")) {
        enable_switch = 0;
    } else {
        atomic_store(&runtime_state, 2); return;
    }
    atomic_store(&runtime_state, 3);
    switch_enabled = enable_switch;
    module_t *main = NULL;
    for (int i = 0; i < g_nmod; ++i) if (!strcmp(g_mod[i].name, "main")) main = &g_mod[i];
    if (!main || strcmp(main->build_id, "061d2a06cd700785e987c42ce2d72231")) {
        LOG("[RED] RE6 lifecycle: unsupported main build; no hooks installed");
        return;
    }
    main_base = (uint64_t)main->base;
    struct { unsigned slot; uint64_t offset; unit_fn hook; } hooks[] = {
        {0x30, 0xbcbd70, ada_start}, {0x48, 0x44cc50, ada_frame}, {0x08, 0xb4bad0, ada_destroy}
    };
    uint64_t vt = main_base + 0x26a77c8;
    // Validate every pointer before opening the page or changing any slot.
    for (unsigned i = 0; i < sizeof hooks / sizeof hooks[0]; ++i) {
        uint64_t value = 0;
        if (!read64(vt + hooks[i].slot, &value) || value != main_base + hooks[i].offset) {
            LOG("[RED] RE6 lifecycle: original vtable mismatch at +%x; no hooks installed", hooks[i].slot);
            return;
        }
    }
    const struct { uint64_t offset; uint32_t word; } entries[] = {
        {0xbcbd70, 0xd10203ff}, {0x44cc50, 0xd10283ff}, {0xb4bad0, 0xa9be4ff4},
        {0x49bca0, 0xa9be4ff4}, {0x124d3c0, 0xa9bd57f6}, {0x138e8f0, 0x6db82beb},
        {0x13845e0, 0xf81e0ff3}, {0x1033600, 0xa9ba6ffc}
    };
    for (unsigned i = 0; i < sizeof entries / sizeof entries[0]; ++i) {
        uint32_t word = 0;
        if (!read32(main_base + entries[i].offset, &word) || word != entries[i].word) {
            LOG("[RED] RE6 lifecycle: entry mismatch or existing probe at main+%llx; no hooks installed",
                (unsigned long long)entries[i].offset);
            return;
        }
    }
    uint64_t region = 0, length = 0;
    int protection = 0;
    size_t page_size = plat_page_size();
    uint64_t page = vt & ~((uint64_t)page_size - 1);
    if (plat_mem_region(vt, &region, &length, &protection) ||
        page < region || page + page_size > region + length ||
        mprotect((void *)page, page_size, protection | PROT_WRITE)) {
        LOG("[RED] RE6 lifecycle: cannot open original vtable page; no hooks installed");
        return;
    }
    start_original = (unit_fn)(main_base + 0xbcbd70);
    frame_original = (unit_fn)(main_base + 0x44cc50);
    destroy_original = (unit_fn)(main_base + 0xb4bad0);
    set_model_fn = (set_obj_fn)(main_base + 0x49bca0);
    set_material_fn = (set_obj_fn)(main_base + 0x124d3c0);
    set_chain_resource_fn = (set_obj_fn)(main_base + 0x138e8f0);
    lookat_setup = (lookat_setup_fn)(main_base + 0x1033600);
    for (unsigned i = 0; i < sizeof hooks / sizeof hooks[0]; ++i)
        atomic_store_explicit((_Atomic uint64_t *)(vt + hooks[i].slot),
                              (uint64_t)hooks[i].hook, memory_order_release);
    if (mprotect((void *)page, page_size, protection)) {
        // Restore the original pointers before retrying the original page permission.
        for (unsigned i = 0; i < sizeof hooks / sizeof hooks[0]; ++i)
            atomic_store((_Atomic uint64_t *)(vt + hooks[i].slot), main_base + hooks[i].offset);
        if (mprotect((void *)page, page_size, protection))
            die("RE6 lifecycle: cannot restore vtable page protection");
        LOG("[RED] RE6 lifecycle: page protection failed; original slots restored");
        return;
    }
    atomic_store(&runtime_state, switch_enabled ? 1 : 2);
    LOG("RE6 lifecycle: original Ada hooks installed; experimental model switching %s", switch_enabled ? "enabled" : "disabled");
}

#if defined(__ANDROID__)
#include <jni.h>
JNIEXPORT jint JNICALL Java_dev_peanuts_re6_AdaCostumes_backendState(JNIEnv *env, jclass cls) {
    return atomic_load(&runtime_state);
}
JNIEXPORT jint JNICALL Java_dev_peanuts_re6_AdaCostumes_costumeStatus(JNIEnv *env, jclass cls) {
    return atomic_load(&switch_status);
}
JNIEXPORT jboolean JNICALL Java_dev_peanuts_re6_AdaCostumes_requestCostume(JNIEnv *env, jclass cls, jint costume) {
    return request_costume(costume) ? JNI_TRUE : JNI_FALSE;
}
#endif
