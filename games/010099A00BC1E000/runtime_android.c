// Resident Evil 4 (010099A00BC1E000, main build 82c2a04a21d3e0b850f273d4149c9003):
// Live in-scene Ashley costume switching with extensible mod library under
// /sdcard/Games/ResidentEvil4/mods/ashley-costumes/ (plus all 3 vanilla outfits).
#include "dm.h"
#include <ctype.h>
#include <dirent.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define RE4_MAIN_BUILD "82c2a04a21d3e0b850f273d4149c9003"
#define MAX_COSTUMES 64
#define MOD_LIB_DIR "/sdcard/Games/ResidentEvil4/mods/ashley-costumes"
#define VANILLA_ROMFS "/sdcard/Games/ResidentEvil4/RomFS"

// Verified addresses in main build 82c2a04a21d3e0b850f273d4149c9003:
#define OFF_PG_PTR           0x00b25d78ULL   // cGlobalWork **pG
#define OFF_PG_SUB_COSTUME   0x0000503fULL   // pG->sub_costume (0=pl01, 1=pl11, 2=pl16)
#define OFF_PSUBCHAR_PTR     0x00b25e08ULL   // cSubChar **pSubChar
#define OFF_SUBCHAR_VTABLE   0x00b06570ULL   // cSubChar vtable
#define OFF_SUBCHAR_MOVE_VT  0x00000028ULL   // vtable[+0x28] = cSubChar::move() (0x328ce0)
#define OFF_SUBCHAR_MODELSET 0x0030ce10ULL   // cSubChar::modelSet(cSubChar *)
#define OFF_SUBMODEL_MGR_PTR 0x00b279d0ULL   // cModel sub-model pool manager **
#define OFF_GX_LOAD_PACK     0x0024c310ULL   // __GXLoadImagePack(void *, uint32_t pack_id, uint32_t flags)
#define OFF_GX_STATE         0x01180d40ULL   // GX global state (+0x140 = queue ptr)
#define OFF_GX_WAIT_IDLE     0x0026f430ULL   // GX queue wait idle
#define OFF_GX_FREE_MEM      0x00255b60ULL   // GX free pack buffer
#define OFF_GX_TEX_FREE_A    0x00000220ULL   // free(tex_data)
#define OFF_GX_TEX_FREE_B    0x00492fc0ULL   // release GPU texture object
#define OFF_GX_TEX_META      0x011519a0ULL   // 3000 * 0x40 bytes (+0x2c = pack_id)
#define OFF_GX_TEX_GPU       0x0113e750ULL   // 3000 * 0x18 bytes
#define OFF_GX_PACK_TBL      0x011829b0ULL   // 64 * 0x10 bytes (+0x00 = buf, +0x08 = pack_id)

typedef struct {
    char name[96];
    int slot;              // 0 = pl01, 1 = pl11, 2 = pl16
    uint32_t pack_id;      // 0x01000001, 0x01000011, 0x01000016
    int is_mod;            // 0 = vanilla RomFS, 1 = external mod files
    char udas_path[512];
    char pack_path[512];
} costume_t;

static const char *const k_slot_udas[3] = {"pl01.udas", "pl11.udas", "pl16.udas"};
static const char *const k_slot_pack[3] = {"01000001.pack.fen", "01000011.pack.fen", "01000016.pack.fen"};
static const uint32_t k_slot_pack_id[3] = {0x01000001u, 0x01000011u, 0x01000016u};

static costume_t g_costumes[MAX_COSTUMES];
static int g_ncostumes = 0;
static int g_scanned = 0;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

static uint64_t g_main_base = 0;
static void (*g_orig_subchar_move)(uint64_t) = NULL;
static _Atomic int g_active_idx = 0;
static _Atomic int g_pending_idx = -1;

// Keep 2 rotating .udas buffers so the previous buffer stays valid through the switch frame
static uint8_t *g_udas_buf[2] = {NULL, NULL};
static int g_udas_slot = 0;

static int file_exists(const char *path) {
    struct stat st;
    return path && *path && !stat(path, &st) && S_ISREG(st.st_mode);
}

static int cmp_str(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void add_costume(const char *name, int slot, int is_mod, const char *udas, const char *pack) {
    if (g_ncostumes >= MAX_COSTUMES) return;
    costume_t *c = &g_costumes[g_ncostumes++];
    memset(c, 0, sizeof *c);
    snprintf(c->name, sizeof c->name, "%s", name);
    c->slot = slot;
    c->pack_id = k_slot_pack_id[slot];
    c->is_mod = is_mod;
    if (udas) snprintf(c->udas_path, sizeof c->udas_path, "%s", udas);
    if (pack) snprintf(c->pack_path, sizeof c->pack_path, "%s", pack);
}

static void scan_costumes(void) {
    pthread_mutex_lock(&g_lock);
    if (g_scanned) { pthread_mutex_unlock(&g_lock); return; }
    g_scanned = 1;
    g_ncostumes = 0;

    // 0..2: Vanilla Ashley outfits (always preserved)
    add_costume("Original: Normal (pl01)",  0, 0, VANILLA_ROMFS "/bio4/em/pl01.udas", VANILLA_ROMFS "/bio4/imagepackhd/01000001.pack.fen");
    add_costume("Original: Popstar (pl11)", 1, 0, VANILLA_ROMFS "/bio4/em/pl11.udas", VANILLA_ROMFS "/bio4/imagepackhd/01000011.pack.fen");
    add_costume("Original: Armor (pl16)",   2, 0, VANILLA_ROMFS "/bio4/em/pl16.udas", VANILLA_ROMFS "/bio4/imagepackhd/01000016.pack.fen");

    // 3..: Extensible mod library under MOD_LIB_DIR/<subfolder>/
    DIR *d = opendir(MOD_LIB_DIR);
    if (d) {
        char *dirs[MAX_COSTUMES];
        int ndirs = 0;
        struct dirent *ent;
        while ((ent = readdir(d)) && ndirs < MAX_COSTUMES) {
            if (ent->d_name[0] == '.') continue;
            char sub[512];
            struct stat st;
            if (snprintf(sub, sizeof sub, "%s/%s", MOD_LIB_DIR, ent->d_name) < (int)sizeof sub &&
                !stat(sub, &st) && S_ISDIR(st.st_mode)) {
                dirs[ndirs++] = strdup(ent->d_name);
            }
        }
        closedir(d);
        qsort(dirs, (size_t)ndirs, sizeof dirs[0], cmp_str);

        for (int i = 0; i < ndirs; i++) {
            char label[96];
            snprintf(label, sizeof label, "%s", dirs[i]);
            // Optional custom display name in <subfolder>/name.txt
            char npath[512];
            if (snprintf(npath, sizeof npath, "%s/%s/name.txt", MOD_LIB_DIR, dirs[i]) < (int)sizeof npath) {
                FILE *nf = fopen(npath, "rb");
                if (nf) {
                    size_t nr = fread(label, 1, sizeof label - 1, nf);
                    fclose(nf);
                    while (nr > 0 && (label[nr - 1] == '\n' || label[nr - 1] == '\r' || label[nr - 1] == ' ')) nr--;
                    label[nr] = 0;
                    if (!label[0]) snprintf(label, sizeof label, "%s", dirs[i]);
                }
            }

            int found_in_dir = 0;
            for (int s = 0; s < 3; s++) {
                char u[512], p[512];
                snprintf(u, sizeof u, "%s/%s/%s", MOD_LIB_DIR, dirs[i], k_slot_udas[s]);
                snprintf(p, sizeof p, "%s/%s/%s", MOD_LIB_DIR, dirs[i], k_slot_pack[s]);
                if (file_exists(u) && file_exists(p)) found_in_dir++;
            }
            for (int s = 0; s < 3; s++) {
                char u[512], p[512];
                snprintf(u, sizeof u, "%s/%s/%s", MOD_LIB_DIR, dirs[i], k_slot_udas[s]);
                snprintf(p, sizeof p, "%s/%s/%s", MOD_LIB_DIR, dirs[i], k_slot_pack[s]);
                if (!file_exists(u) || !file_exists(p)) continue;
                char full_name[96];
                if (found_in_dir > 1)
                    snprintf(full_name, sizeof full_name, "%s (%s)", label, s == 0 ? "pl01" : s == 1 ? "pl11" : "pl16");
                else
                    snprintf(full_name, sizeof full_name, "%s", label);
                add_costume(full_name, s, 1, u, p);
            }
            free(dirs[i]);
        }
    }
    LOG("RE4 costume: discovered %d Ashley costumes (%d mods) in %s", g_ncostumes, g_ncostumes - 3, MOD_LIB_DIR);
    pthread_mutex_unlock(&g_lock);
}

static int is_ashley_pack_id(uint32_t id) {
    return id == 0x01000001u || id == 0x01000011u || id == 0x01000016u;
}

static void release_ashley_image_packs(void) {
    uint64_t gx_q = *(uint64_t *)(g_main_base + OFF_GX_STATE + 0x140);
    if (gx_q) ((void (*)(uint64_t))(g_main_base + OFF_GX_WAIT_IDLE))(gx_q);

    uint8_t *meta = (uint8_t *)(g_main_base + OFF_GX_TEX_META);
    uint8_t *gpu  = (uint8_t *)(g_main_base + OFF_GX_TEX_GPU);
    void (*free_a)(uint64_t) = (void (*)(uint64_t))(g_main_base + OFF_GX_TEX_FREE_A);
    void (*free_b)(uint64_t) = (void (*)(uint64_t))(g_main_base + OFF_GX_TEX_FREE_B);
    const uint32_t k_tag = 0x54333630u;   // '063T' check from 0x24c7a8

    for (int i = 0; i < 3000; i++, meta += 0x40, gpu += 0x18) {
        uint32_t pid = *(uint32_t *)(meta + 0x2c);
        if (!is_ashley_pack_id(pid)) continue;
        uint64_t h8 = *(uint64_t *)(gpu + 0x08);
        if (h8) {
            uint64_t h0 = *(uint64_t *)(gpu + 0x00);
            if (*(uint32_t *)h8 == k_tag) {
                if (h0) { free_a(h0); *(uint64_t *)(gpu + 0x00) = 0; }
                uint64_t h10 = *(uint64_t *)(gpu + 0x10);
                if (h10) { free_b(h10); *(uint64_t *)(gpu + 0x10) = 0; }
            } else {
                if (h0) { free_a(h0); *(uint64_t *)(gpu + 0x00) = 0; }
            }
            *(uint64_t *)(gpu + 0x00) = 0;
            *(uint64_t *)(gpu + 0x08) = 0;
        }
        memset(meta, 0, 0x40);
    }

    uint8_t *ptbl = (uint8_t *)(g_main_base + OFF_GX_PACK_TBL);
    void (*gx_free)(uint64_t) = (void (*)(uint64_t))(g_main_base + OFF_GX_FREE_MEM);
    for (int i = 0; i < 64; i++, ptbl += 0x10) {
        uint32_t pid = *(uint32_t *)(ptbl + 0x08);
        if (!is_ashley_pack_id(pid)) continue;
        uint64_t buf = *(uint64_t *)(ptbl + 0x00);
        if (buf) gx_free(buf);
        *(uint64_t *)(ptbl + 0x00) = 0;
        *(uint32_t *)(ptbl + 0x08) = 0xffffffffu;
        *(uint16_t *)(ptbl + 0x0e) = 0;
    }
}

static void release_subchar_submodels(uint64_t pSubChar) {
    uint64_t sub = *(uint64_t *)(pSubChar + 0x180);
    if (!sub) return;
    uint64_t mgr_pp = *(uint64_t *)(g_main_base + OFF_SUBMODEL_MGR_PTR);
    uint64_t mgr = mgr_pp ? *(uint64_t *)mgr_pp : 0;
    if (mgr) {
        uint64_t vt = *(uint64_t *)mgr;
        void (*release_fn)(uint64_t, uint64_t) = (void (*)(uint64_t, uint64_t))(*(uint64_t *)(vt + 0x30));
        while (sub) {
            uint64_t next = *(uint64_t *)(sub + 0x28);
            release_fn(mgr, sub);
            sub = next;
        }
    }
    *(uint64_t *)(pSubChar + 0x180) = 0;
    *(uint64_t *)(pSubChar + 0x998) = 0;
}

static uint8_t *load_udas_file(const char *path, uint32_t *out_chunk0_off) {
    FILE *f = fopen(path, "rb");
    if (!f) { LOG("[RED] RE4 costume: cannot open %s", path); return NULL; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0x100 || sz > 32 * 1024 * 1024) { fclose(f); LOG("[RED] RE4 costume: bad size %ld for %s", sz, path); return NULL; }
    uint8_t *buf = NULL;
    if (posix_memalign((void **)&buf, 64, (size_t)sz) != 0 || !buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); free(buf); return NULL; }
    fclose(f);
    uint32_t c0_off = *(uint32_t *)(buf + 0x2c);
    if (c0_off < 0x40 || c0_off + 0x40 > (uint32_t)sz) {
        LOG("[RED] RE4 costume: bad udas chunk0 offset 0x%x in %s", c0_off, path);
        free(buf);
        return NULL;
    }
    *out_chunk0_off = c0_off;
    return buf;
}

static void apply_live_switch(uint64_t pSubChar, int idx) {
    if (idx < 0 || idx >= g_ncostumes) return;
    const costume_t *c = &g_costumes[idx];

    uint64_t pg_pp = *(uint64_t *)(g_main_base + OFF_PG_PTR);
    uint64_t pG = pg_pp ? *(uint64_t *)pg_pp : 0;
    uint64_t res = *(uint64_t *)(pSubChar + 0x4c8);
    if (!pG || !res) {
        LOG("[RED] RE4 costume: pG=%#llx res=%#llx not ready", (unsigned long long)pG, (unsigned long long)res);
        return;
    }

    uint32_t c0_off = 0;
    uint8_t *buf = load_udas_file(c->udas_path, &c0_off);
    if (!buf) return;

    // 1. Update active costume index first so dm_game_fs_redirect serves the new .pack.fen
    atomic_store(&g_active_idx, idx);
    *(uint8_t *)(pG + OFF_PG_SUB_COSTUME) = (uint8_t)c->slot;

    // 2. Release old Ashley HD texture pack(s) and load the new one
    release_ashley_image_packs();
    ((void (*)(uint64_t, uint32_t, uint32_t))(g_main_base + OFF_GX_LOAD_PACK))(0, c->pack_id, 0);

    // 3. Release old sub-models, swap .udas chunk0 pointer, and re-run cSubChar::modelSet
    release_subchar_submodels(pSubChar);
    int next_slot = g_udas_slot ^ 1;
    if (g_udas_buf[next_slot]) free(g_udas_buf[next_slot]);
    g_udas_buf[next_slot] = buf;
    g_udas_slot = next_slot;

    *(uint64_t *)(res + 0x428) = (uint64_t)(buf + c0_off);
    ((void (*)(uint64_t))(g_main_base + OFF_SUBCHAR_MODELSET))(pSubChar);

    LOG("RE4 costume: live switched to [%d] %s (slot=%d pack=0x%08x)", idx, c->name, c->slot, c->pack_id);
}

static void hooked_subchar_move(uint64_t pSubChar) {
    int req = atomic_exchange(&g_pending_idx, -1);
    if (req >= 0) apply_live_switch(pSubChar, req);
    if (g_orig_subchar_move) g_orig_subchar_move(pSubChar);
}

// Intercept RomFS opens so room transitions, cutscenes, and __GXLoadImagePack use the selected mod
int dm_game_fs_redirect(const char *rest, char *out, size_t n) {
    if (!rest || !*rest) return 0;
    int idx = atomic_load(&g_active_idx);
    if (idx < 0 || idx >= g_ncostumes) return 0;
    const costume_t *c = &g_costumes[idx];
    if (!c->is_mod) return 0;

    // Match bio4/em/plXX.udas or bio4/imagepackhd/010000XX.pack.fen (case-insensitive)
    const char *base = strrchr(rest, '/');
    base = base ? base + 1 : rest;
    if (!strcasecmp(base, k_slot_udas[c->slot])) {
        return snprintf(out, n, "%s", c->udas_path) < (int)n;
    }
    if (!strcasecmp(base, k_slot_pack[c->slot])) {
        return snprintf(out, n, "%s", c->pack_path) < (int)n;
    }
    return 0;
}

// Install the cSubChar::move vtable hook once main is loaded
void dm_game_loaded(void) {
    scan_costumes();
    const char *bid = dm_main_build();
    if (!bid || strcasecmp(bid, RE4_MAIN_BUILD) != 0) {
        LOG("RE4 costume: main build %s != %s, live hook disabled", bid ? bid : "?", RE4_MAIN_BUILD);
        return;
    }
    for (int i = 0; i < g_nmod; i++) {
        if (!strcmp(g_mod[i].name, "main")) { g_main_base = (uint64_t)(uintptr_t)g_mod[i].base; break; }
    }
    if (!g_main_base) return;

    uint64_t vt_slot = g_main_base + OFF_SUBCHAR_VTABLE + OFF_SUBCHAR_MOVE_VT;
    uint64_t page = vt_slot & ~0xFFFULL;
    if (mprotect((void *)page, 0x1000, PROT_READ | PROT_WRITE) != 0) {
        LOG("[RED] RE4 costume: mprotect failed on cSubChar vtable %#llx", (unsigned long long)vt_slot);
        return;
    }
    g_orig_subchar_move = (void (*)(uint64_t))(*(uint64_t *)vt_slot);
    *(uint64_t *)vt_slot = (uint64_t)&hooked_subchar_move;
    LOG("RE4 costume: installed cSubChar::move hook at %#llx (orig=%p)", (unsigned long long)vt_slot, (void *)g_orig_subchar_move);
}

// Exported JNI bridge hooks for InGamePanel (android/app/src/main/cpp/nxlaunch.c)
__attribute__((visibility("default"))) int nxhost_costume_count(void) {
    scan_costumes();
    return g_ncostumes;
}

__attribute__((visibility("default"))) const char *nxhost_costume_name(int index) {
    scan_costumes();
    if (index < 0 || index >= g_ncostumes) return "";
    return g_costumes[index].name;
}

__attribute__((visibility("default"))) int nxhost_costume_current(void) {
    return atomic_load(&g_active_idx);
}

__attribute__((visibility("default"))) int nxhost_costume_select(int index) {
    scan_costumes();
    if (index < 0 || index >= g_ncostumes) return -1;
    // Update active index + pG->sub_costume immediately so even if Ashley isn't in the current room yet,
    // she will spawn in the chosen costume as soon as you enter a room with her!
    atomic_store(&g_active_idx, index);
    if (g_main_base) {
        uint64_t pg_pp = *(uint64_t *)(g_main_base + OFF_PG_PTR);
        uint64_t pG = pg_pp ? *(uint64_t *)pg_pp : 0;
        if (pG) *(uint8_t *)(pG + OFF_PG_SUB_COSTUME) = (uint8_t)g_costumes[index].slot;
    }
    atomic_store(&g_pending_idx, index);
    LOG("RE4 costume: queued switch to [%d] %s", index, g_costumes[index].name);
    return index;
}
