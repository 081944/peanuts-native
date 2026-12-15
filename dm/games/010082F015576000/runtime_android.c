// FATAL FRAME: Maiden of Black Water (1.0.5) additive costume/accessory extension.
// Follows the P5R runtime_android.c pattern: exact build & prologue verification required;
// vanilla costumes and GAMEDATA save layout stay completely untouched.
#include "dm.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define FFMOBW_BUILD       "8bfbf5b8a7098443eccb7b250592f251"
#define MOD_TEXT_BASE      30000

// Data offsets in main
#define UI_COUNTS_OFF      0xe94510u   // int32_t [4][5]
#define UI_ENTRIES_OFF     0x1282ba0u  // ui_entry_t **[5] -> [4] -> array
#define COS_COUNTS_OFF     0xe84360u   // uint64_t [4]
#define ACC_COUNTS_OFF     0xe84540u   // uint64_t [4]
#define COS_MODELS_OFF     0x121ce00u  // uint32_t *[4] (stride 4 u32)
#define ACC_MODELS_OFF     0x121ce20u  // uint32_t *[4] (stride 4 u32)

// Function offsets in main
#define FN_GET_UI_COUNT    0x81df10u
#define FN_GET_UI_ENTRY    0x81dee0u
#define FN_IS_UI_UNLOCKED  0x81dfb0u
#define FN_IS_COS_UNLOCKED 0x4a6340u
#define FN_IS_ACC_UNLOCKED 0x4a65f0u
#define FN_GET_MSG_STR     0x8538c0u
#define FN_GET_MSG_ATTR    0x853960u
#define FN_SET_COSTUME     0x4a6260u
#define FN_SET_ACCESSORY   0x4a6530u
#define FN_GET_COS_MODEL   0x4a6b70u
#define FN_GET_ACC_MODEL   0x4a6bc0u

typedef struct {
    int32_t id;
    int32_t text_id;
    int32_t price;
    int32_t pad;
    const char *tag;
} ui_entry_t;

typedef struct {
    int ch;
    int slot;
    int mod_id;
    int base_id;
    int text_id;
    const char *base_gmpk;
    const char *mod_gmpk;
    const char *name;
} ff_mod_def_t;

static const ff_mod_def_t g_defs[] = {
#define FF_MOD(ch, sl, mid, bid, tid, bg, mg, nm) {ch, sl, mid, bid, tid, bg, mg, nm},
#include "costumes.inc"
#undef FF_MOD
};
#define N_DEFS ((int)(sizeof(g_defs) / sizeof(g_defs[0])))

static uint8_t *g_main_base;
static char g_mod_gmpk_dir[512];
static int g_active[N_DEFS];
static int g_active_count;
static ui_entry_t g_ui_entries[N_DEFS];

// Equipped & preview state: index into g_defs, or -1 for vanilla
static int32_t g_eq_cos[4] = {-1, -1, -1, -1};
static int32_t g_eq_acc[4][4] = {
    {-1, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}, {-1, -1, -1, -1}
};
static int32_t g_prev_cos[4] = {-1, -1, -1, -1};
static int32_t g_prev_acc[4] = {-1, -1, -1, -1};
static int g_in_preview;

// Trampolines for functions with clean 16-byte stack-frame prologues
static const char *(*orig_get_msg_str)(void *, int);
static int (*orig_get_msg_attr)(void *, int);
static void (*orig_set_costume)(int, int);
static void (*orig_set_accessory)(int, int, int);

// Sidecar persistence beside GAMEDATA so selected mod costumes survive restarts
typedef struct {
    uint32_t magic;
    int32_t cos[4];
    int32_t acc[4][4];
} mod_sidecar_t;
#define SIDECAR_MAGIC 0x46464D43u

static void sidecar_path(char *out, size_t n) {
    const char *sv = getenv("DM_SAVE");
    if (sv && sv[0]) snprintf(out, n, "%s/mod_costumes.bin", sv);
    else out[0] = 0;
}
static void sidecar_load(void) {
    char p[512]; sidecar_path(p, sizeof p);
    if (!p[0]) return;
    int fd = open(p, O_RDONLY);
    if (fd < 0) return;
    mod_sidecar_t sc;
    if (read(fd, &sc, sizeof sc) == (ssize_t)sizeof sc && sc.magic == SIDECAR_MAGIC) {
        for (int c = 0; c < 4; c++) {
            g_eq_cos[c] = (sc.cos[c] >= 0 && sc.cos[c] < N_DEFS && g_active[sc.cos[c]]) ? sc.cos[c] : -1;
            for (int s = 0; s < 4; s++)
                g_eq_acc[c][s] = (sc.acc[c][s] >= 0 && sc.acc[c][s] < N_DEFS && g_active[sc.acc[c][s]]) ? sc.acc[c][s] : -1;
        }
    }
    close(fd);
}
static void sidecar_save(void) {
    char p[512]; sidecar_path(p, sizeof p);
    if (!p[0]) return;
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;
    mod_sidecar_t sc = { .magic = SIDECAR_MAGIC };
    memcpy(sc.cos, g_eq_cos, sizeof sc.cos);
    memcpy(sc.acc, g_eq_acc, sizeof sc.acc);
    (void)write(fd, &sc, sizeof sc);
    close(fd);
}

static int vanilla_ui_count(int ch, int slot) {
    if (ch < 0 || ch > 3 || slot < 0 || slot > 4) return 0;
    return ((const int32_t *)(g_main_base + UI_COUNTS_OFF))[ch * 5 + slot];
}
static ui_entry_t *vanilla_ui_entry(int ch, int slot, int idx) {
    if (ch < 0 || ch > 3 || slot < 0 || slot > 4) return NULL;
    ui_entry_t ***slots = (ui_entry_t ***)(g_main_base + UI_ENTRIES_OFF);
    return slots[slot][ch] + idx;
}

static int mod_count_for(int ch, int slot) {
    int n = 0;
    for (int i = 0; i < N_DEFS; i++)
        if (g_active[i] && g_defs[i].ch == ch && g_defs[i].slot == slot) n++;
    return n;
}
static int mod_nth_for(int ch, int slot, int nth) {
    int n = 0;
    for (int i = 0; i < N_DEFS; i++) {
        if (g_active[i] && g_defs[i].ch == ch && g_defs[i].slot == slot) {
            if (n == nth) return i;
            n++;
        }
    }
    return -1;
}
static int find_mod_by_cos_id(int ch, int mod_id) {
    for (int i = 0; i < N_DEFS; i++)
        if (g_active[i] && g_defs[i].slot == 0 && g_defs[i].ch == ch && g_defs[i].mod_id == mod_id)
            return i;
    return -1;
}
static int find_mod_by_acc_id(int acc_slot, int mod_id) {
    int ui_slot = acc_slot + 1;
    for (int i = 0; i < N_DEFS; i++)
        if (g_active[i] && g_defs[i].slot == ui_slot && g_defs[i].mod_id == mod_id)
            return i;
    return -1;
}

// ---- Hooks ----

static int hook_get_ui_count(int ch, int slot) {
    return vanilla_ui_count(ch, slot) + mod_count_for(ch, slot);
}

static ui_entry_t *hook_get_ui_entry(int ch, int slot, int idx) {
    if (slot < 0 || slot > 4) return NULL;
    int vc = vanilla_ui_count(ch, slot);
    if (idx < vc) return vanilla_ui_entry(ch, slot, idx);
    int mi = mod_nth_for(ch, slot, idx - vc);
    if (mi < 0) return NULL;
    if (!g_ui_entries[mi].tag) {
        ui_entry_t *base = vanilla_ui_entry(ch, slot, 0);
        g_ui_entries[mi].id = g_defs[mi].mod_id;
        g_ui_entries[mi].text_id = g_defs[mi].text_id;
        g_ui_entries[mi].price = 0;
        g_ui_entries[mi].pad = 0;
        g_ui_entries[mi].tag = base ? base->tag : "default";
    }
    return &g_ui_entries[mi];
}

static int hook_is_ui_unlocked(int ch, int slot, int idx) {
    if (slot < 0 || slot > 4) return 0;
    int vc = vanilla_ui_count(ch, slot);
    if (idx >= vc) return mod_nth_for(ch, slot, idx - vc) >= 0 ? 1 : 0;
    ui_entry_t *e = vanilla_ui_entry(ch, slot, idx);
    if (!e) return 0;
    if (slot == 0) {
        int (*fn)(int, int) = (int (*)(int, int))(g_main_base + FN_IS_COS_UNLOCKED);
        int ch2 = ((uint32_t)(ch - 1) < 3u) ? ch : 0;
        return fn(ch2, e->id);
    }
    int (*fn)(int, int) = (int (*)(int, int))(g_main_base + FN_IS_ACC_UNLOCKED);
    return fn(slot - 1, e->id);
}

static const char *hook_get_msg_str(void *mgr, int text_id) {
    if (text_id >= MOD_TEXT_BASE && text_id < MOD_TEXT_BASE + N_DEFS)
        return g_defs[text_id - MOD_TEXT_BASE].name;
    return orig_get_msg_str(mgr, text_id);
}

static int hook_get_msg_attr(void *mgr, int text_id) {
    if (text_id >= MOD_TEXT_BASE && text_id < MOD_TEXT_BASE + N_DEFS)
        return orig_get_msg_attr(mgr, 794);   // same font/attr as Yuri's default costume
    return orig_get_msg_attr(mgr, text_id);
}

static void hook_set_costume(int ch, int cos_id) {
    g_in_preview = 0;
    if (ch >= 0 && ch < 4) {
        int mi = find_mod_by_cos_id(ch, cos_id);
        if (mi >= 0) {
            g_eq_cos[ch] = mi;
            sidecar_save();
            orig_set_costume(ch, g_defs[mi].base_id);
            return;
        }
        g_eq_cos[ch] = -1;
        sidecar_save();
    }
    orig_set_costume(ch, cos_id);
}

static void hook_set_accessory(int ch, int acc_slot, int acc_id) {
    g_in_preview = 0;
    if (ch >= 0 && ch < 4 && acc_slot >= 0 && acc_slot < 4) {
        int mi = find_mod_by_acc_id(acc_slot, acc_id);
        if (mi >= 0) {
            g_eq_acc[ch][acc_slot] = mi;
            sidecar_save();
            orig_set_accessory(ch, acc_slot, g_defs[mi].base_id);
            return;
        }
        g_eq_acc[ch][acc_slot] = -1;
        sidecar_save();
    }
    orig_set_accessory(ch, acc_slot, acc_id);
}

static uint32_t hook_get_cos_model(int ch, int cos_id) {
    if (ch < 0 || ch > 3) return 0xffffu;
    g_in_preview = 1;
    int mi = find_mod_by_cos_id(ch, cos_id);
    if (mi >= 0) {
        g_prev_cos[ch] = mi;
        cos_id = g_defs[mi].base_id;
    } else {
        g_prev_cos[ch] = -1;
    }
    uint64_t cnt = ((const uint64_t *)(g_main_base + COS_COUNTS_OFF))[ch];
    if ((uint64_t)(uint32_t)cos_id >= cnt) return 0xffffu;
    const uint32_t *arr = ((const uint32_t *const *)(g_main_base + COS_MODELS_OFF))[ch];
    return arr[(uint32_t)cos_id * 4];
}

static uint32_t hook_get_acc_model(int acc_slot, int acc_id) {
    if (acc_slot < 0 || acc_slot > 3) return 0xffffu;
    g_in_preview = 1;
    int mi = find_mod_by_acc_id(acc_slot, acc_id);
    if (mi >= 0) {
        g_prev_acc[acc_slot] = mi;
        acc_id = g_defs[mi].base_id;
    } else {
        g_prev_acc[acc_slot] = -1;
    }
    uint64_t cnt = ((const uint64_t *)(g_main_base + ACC_COUNTS_OFF))[acc_slot];
    if ((uint64_t)(uint32_t)acc_id >= cnt) return 0xffffu;
    const uint32_t *arr = ((const uint32_t *const *)(g_main_base + ACC_MODELS_OFF))[acc_slot];
    return arr[(uint32_t)acc_id * 4];
}

// Host FS redirect hook called by hle_fs.c for read-only RomFS paths
int dm_game_fs_redirect(const char *rest, char *out, size_t n) {
    if (!g_active_count || !rest) return 0;
    const char *slash = strrchr(rest, '/');
    const char *base = slash ? slash + 1 : rest;
    // Fast reject anything that isn't a .gmpk
    size_t len = strlen(base);
    if (len < 6 || strcmp(base + len - 5, ".gmpk") != 0) return 0;

    // Check active costume/accessory mods (preview takes precedence while in Costume Select)
    int mi = -1;
    if (g_in_preview) {
        for (int c = 0; c < 4 && mi < 0; c++) {
            int idx = g_prev_cos[c];
            if (idx >= 0 && !strcmp(base, g_defs[idx].base_gmpk)) mi = idx;
        }
        for (int s = 0; s < 4 && mi < 0; s++) {
            int idx = g_prev_acc[s];
            if (idx >= 0 && !strcmp(base, g_defs[idx].base_gmpk)) mi = idx;
        }
    } else {
        for (int c = 0; c < 4 && mi < 0; c++) {
            int idx = g_eq_cos[c];
            if (idx >= 0 && !strcmp(base, g_defs[idx].base_gmpk)) mi = idx;
            for (int s = 0; s < 4 && mi < 0; s++) {
                int aidx = g_eq_acc[c][s];
                if (aidx >= 0 && !strcmp(base, g_defs[aidx].base_gmpk)) mi = aidx;
            }
        }
    }
    if (mi < 0) return 0;
    snprintf(out, n, "%s/%s", g_mod_gmpk_dir, g_defs[mi].mod_gmpk);
    return access(out, R_OK) == 0;
}

// ---- Mod discovery & hook installation ----

static int mod_manifest_enabled(const char *mod_dir) {
    char p[512];
    snprintf(p, sizeof p, "%s/mod.json", mod_dir);
    int fd = open(p, O_RDONLY);
    if (fd < 0) return 1;   // no manifest: enabled if files exist
    char buf[512];
    ssize_t r = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (r <= 0) return 1;
    buf[r] = 0;
    const char *en = strstr(buf, "\"enabled\"");
    if (!en) return 1;
    return strstr(en, "false") == NULL;
}

static int discover_mods(void) {
    const char *romfs = getenv("DM_ROMFS");
    if (!romfs || !romfs[0]) return 0;
    char game_home[512];
    strlcpy(game_home, romfs, sizeof game_home);
    char *slash = strrchr(game_home, '/');
    if (slash) *slash = 0;

    char mod_dir[512];
    snprintf(mod_dir, sizeof mod_dir, "%s/mods/costumes-expanded", game_home);
    if (!mod_manifest_enabled(mod_dir)) {
        LOG("ffmobw mods: costumes-expanded disabled in mod.json");
        return 0;
    }
    snprintf(g_mod_gmpk_dir, sizeof g_mod_gmpk_dir, "%s/gmpk", mod_dir);
    g_active_count = 0;
    for (int i = 0; i < N_DEFS; i++) {
        char p[640];
        snprintf(p, sizeof p, "%s/%s", g_mod_gmpk_dir, g_defs[i].mod_gmpk);
        if (access(p, R_OK) == 0) {
            g_active[i] = 1;
            g_active_count++;
        } else {
            g_active[i] = 0;
        }
    }
    return g_active_count;
}

static void absolute_jump(uint8_t *out, uintptr_t target) {
    const uint32_t code[] = {0x58000050u, 0xd61f0200u};
    memcpy(out, code, 8);
    memcpy(out + 8, &target, 8);
}

extern void nxhost_env_changed(void);

void dm_game_loaded(void) {
    // KTGL 3D scenes emit 400-485 draws/frame; mid-pass chunking (DM_VK_CHUNK_PASS=150) splits
    // them into 3 submits with extra Adreno GMEM store/loads and batches GPU timestamps across
    // presents. Default DM_VK_CHUNK_PASS=0 unless explicitly overridden by env/ctl.
    if (!getenv("DM_VK_CHUNK_PASS")) {
        setenv("DM_VK_CHUNK_PASS", "0", 0);
        nxhost_env_changed();
    }
    if (!discover_mods()) {
        LOG("ffmobw mods: no expanded costume files found under mods/costumes-expanded/gmpk");
        return;
    }
    module_t *m = NULL;
    for (int i = 0; i < g_nmod; i++)
        if (!strcmp(g_mod[i].name, "main")) { m = &g_mod[i]; break; }
    if (!m || strcmp(m->build_id, FFMOBW_BUILD) || m->size <= UI_ENTRIES_OFF + 40) {
        LOG("[RED] ffmobw mods: exact main build %s required; hooks refused", FFMOBW_BUILD);
        g_active_count = 0;
        return;
    }

    static const uint32_t offsets[9] = {
        FN_GET_MSG_STR, FN_GET_MSG_ATTR, FN_SET_COSTUME, FN_SET_ACCESSORY,
        FN_GET_UI_COUNT, FN_GET_UI_ENTRY, FN_IS_UI_UNLOCKED, FN_GET_COS_MODEL, FN_GET_ACC_MODEL
    };
    static const uint32_t expected[9][4] = {
        {0xa9bd57f6u, 0xa9014ff4u, 0xa9027bfdu, 0x910083fdu}, // FN_GET_MSG_STR
        {0xa9bd57f6u, 0xa9014ff4u, 0xa9027bfdu, 0x910083fdu}, // FN_GET_MSG_ATTR
        {0xa9be4ff4u, 0xa9017bfdu, 0x910043fdu, 0x2a0103f3u}, // FN_SET_COSTUME
        {0xf81d0ff5u, 0xa9014ff4u, 0xa9027bfdu, 0x910083fdu}, // FN_SET_ACCESSORY
        {0x52800288u, 0xf00033a9u, 0x91144129u, 0x9b282408u}, // FN_GET_UI_COUNT
        {0x7100103fu, 0x54000108u, 0xb0005328u, 0x912e8108u}, // FN_GET_UI_ENTRY
        {0x7100103fu, 0x54000248u, 0x2a0103e8u, 0xf00033a9u}, // FN_IS_UI_UNLOCKED
        {0x71000c1fu, 0x540001ccu, 0xd0004ee8u, 0x910d8108u}, // FN_GET_COS_MODEL
        {0x71000c1fu, 0x540001ccu, 0xd0004ee8u, 0x91150108u}, // FN_GET_ACC_MODEL
    };
    for (int i = 0; i < 9; i++) {
        if (memcmp(m->base + offsets[i], expected[i], 16) != 0) {
            LOG("[RED] ffmobw mods: prologue mismatch at %#x; hooks refused", offsets[i]);
            g_active_count = 0;
            return;
        }
    }

    long page = sysconf(_SC_PAGESIZE);
    if (page <= 0 || (page & (page - 1))) { g_active_count = 0; return; }
    uint8_t *tramp = mmap(NULL, (size_t)page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (tramp == MAP_FAILED) { g_active_count = 0; return; }

    // First 4 hooks use trampolines (clean stack-frame prologues, zero PC-relative insns)
    for (int i = 0; i < 4; i++) {
        memcpy(tramp + i * 32, expected[i], 16);
        absolute_jump(tramp + i * 32 + 16, (uintptr_t)m->base + offsets[i] + 16);
    }
    __builtin___clear_cache((char *)tramp, (char *)tramp + 4 * 32);
    if (mprotect(tramp, (size_t)page, PROT_READ | PROT_EXEC) != 0) {
        munmap(tramp, (size_t)page); g_active_count = 0; return;
    }

    // Collect unique pages covering all 9 hook sites
    uint8_t *pages[9]; int npages = 0;
    for (int i = 0; i < 9; i++) {
        uint8_t *pg = (uint8_t *)((uintptr_t)(m->base + offsets[i]) & ~((uintptr_t)page - 1));
        int dup = 0;
        for (int j = 0; j < npages; j++) if (pages[j] == pg) { dup = 1; break; }
        if (!dup) pages[npages++] = pg;
    }
    int opened = 0;
    for (; opened < npages; opened++)
        if (mprotect(pages[opened], (size_t)page, PROT_READ | PROT_WRITE) != 0) break;
    if (opened != npages) {
        for (int j = 0; j < opened; j++) (void)mprotect(pages[j], (size_t)page, PROT_READ | PROT_EXEC);
        munmap(tramp, (size_t)page);
        g_active_count = 0;
        LOG("[RED] ffmobw mods: text unavailable; no hooks written");
        return;
    }

    g_main_base = m->base;
    orig_get_msg_str   = (void *)(tramp + 0 * 32);
    orig_get_msg_attr  = (void *)(tramp + 1 * 32);
    orig_set_costume   = (void *)(tramp + 2 * 32);
    orig_set_accessory = (void *)(tramp + 3 * 32);

    const uintptr_t hooks[9] = {
        (uintptr_t)hook_get_msg_str,
        (uintptr_t)hook_get_msg_attr,
        (uintptr_t)hook_set_costume,
        (uintptr_t)hook_set_accessory,
        (uintptr_t)hook_get_ui_count,
        (uintptr_t)hook_get_ui_entry,
        (uintptr_t)hook_is_ui_unlocked,
        (uintptr_t)hook_get_cos_model,
        (uintptr_t)hook_get_acc_model,
    };
    for (int i = 0; i < 9; i++) {
        absolute_jump(m->base + offsets[i], hooks[i]);
        __builtin___clear_cache((char *)m->base + offsets[i], (char *)m->base + offsets[i] + 16);
    }
    for (int j = 0; j < npages; j++) (void)mprotect(pages[j], (size_t)page, PROT_READ | PROT_EXEC);

    sidecar_load();
    LOG("ffmobw mods: installed 9 additive costume/accessory hooks (%d mod entries active from %s)",
        g_active_count, g_mod_gmpk_dir);
}
