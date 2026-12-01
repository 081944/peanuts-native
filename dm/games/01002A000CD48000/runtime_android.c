// RE6's verified Ada lifecycle, main build 061d2a06cd700785e987c42ce2d72231.
// Opt-in observation only: no costume request or model mutation is implemented yet.
#include "dm.h"
#include <stdatomic.h>
#include <sys/mman.h>

typedef uint64_t (*unit_fn)(uint64_t);
static uint64_t main_base;
static _Atomic uint64_t active_actor;
static _Atomic unsigned actor_generation;
static unit_fn start_original, frame_original, destroy_original;
extern uint32_t thr_cur_handle(void);

static int read64(uint64_t at, uint64_t *value) { return !plat_mem_read(at, value, sizeof *value); }
static int read32(uint64_t at, uint32_t *value) { return !plat_mem_read(at, value, sizeof *value); }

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
    atomic_fetch_add(&actor_generation, 1);
    atomic_store_explicit(&active_actor, actor, memory_order_release);
    describe_actor("started", actor);
    return result;
}

static uint64_t ada_frame(uint64_t actor) {
    // The original unit update remains responsible for animation, physics and game state.
    uint64_t result = frame_original(actor);
    static _Atomic unsigned logged_generation;
    unsigned generation = atomic_load(&actor_generation);
    if (actor == atomic_load_explicit(&active_actor, memory_order_acquire) &&
        generation != atomic_exchange(&logged_generation, generation)) {
        describe_actor("first update", actor);
    }
    return result;
}

static uint64_t ada_destroy(uint64_t actor) {
    uint64_t expected = actor;
    atomic_compare_exchange_strong_explicit(&active_actor, &expected, 0,
                                          memory_order_acq_rel, memory_order_acquire);
    describe_actor("destroying", actor);
    return destroy_original(actor);
}

void dm_game_loaded(void) {
    const char *mode = getenv("DM_RE6_LIFECYCLE");
    if (!mode || strcmp(mode, "observe")) return;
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
        {0xbcbd70, 0xd10203ff}, {0x44cc50, 0xd10283ff}, {0xb4bad0, 0xa9be4ff4}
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
    LOG("RE6 lifecycle: original Ada observers installed; live costume switching unavailable");
}
