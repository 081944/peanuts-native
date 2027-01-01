// Persona 5 Royal 1.0.2 costume extension, adapted from the NX2Android port.
// Game-owned hooks: exact build, original instructions and relocated pointers required.
#include "dm.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define P5R_BUILD "d4b150b29a931cd381e2a30318fc299f"
#define VANILLA_COUNT 286u
#define TOTAL_COUNT 406u
#define ENTRY_SIZE 32u
#define PARSE_OFF 0x89ff30u
#define BMD_OFF 0xee41e0u
#define HELP_IDS_OFF 0x1ded134u
#define DRESS_HELP_INDEX 11u
#define COUNT_OFF 0x22ab4f8u
#define TABLE_OFF 0x22ab5b0u

typedef struct { uint16_t index, character, source, model; const char *name; } costume;
static const costume outfits[] = {
#define P5R_OUTFIT(i, c, s, m, n) {i, c, s, m, n},
#include "costumes.inc"
#undef P5R_OUTFIT
};
static uint8_t *main_base;
static void (*parse_original)(void *);
static const char *(*name_original[2])(uint32_t);
static uint32_t (*count_original)(uint32_t);
static void (*set_original)(uint32_t, uint32_t, uint32_t);
typedef uint64_t (*bmd_fn)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, float, float, float);
static bmd_fn bmd_original;
static int expanded;

static const costume *find_outfit(uint32_t index) {
    for (size_t i = 0; i < sizeof outfits / sizeof outfits[0]; i++)
        if (outfits[i].index == index) return &outfits[i];
    return NULL;
}
static unsigned template_index(unsigned index) { return 96u + (index - 16u) % 10u; }

static void parse_hook(void *data) {
    parse_original(data);
    expanded = 0;
    uint16_t *count = (uint16_t *)(main_base + COUNT_OFF);
    uint8_t **table = (uint8_t **)(main_base + TABLE_OFF);
    if (*count != VANILLA_COUNT || !*table) {
        LOG("[RED] p5r mods: outfit table has unexpected count %u; extension refused", *count);
        return;
    }
    void *(*allocate)(size_t) = (void *)(main_base + 0xfb7dd0);
    void (*release)(void *) = (void *)(main_base + 0xfb7e10);
    uint8_t *next = allocate(TOTAL_COUNT * ENTRY_SIZE);
    if (!next) { LOG("[RED] p5r mods: outfit table allocation failed"); return; }
    memcpy(next, *table, VANILLA_COUNT * ENTRY_SIZE);
    for (unsigned i = VANILLA_COUNT; i < TOTAL_COUNT; i++)
        memcpy(next + i * ENTRY_SIZE, *table + template_index(i) * ENTRY_SIZE, ENTRY_SIZE);
    uint8_t *old = *table;
    *table = next; *count = TOTAL_COUNT; expanded = 1;
    release(old);
    LOG("p5r mods: outfit table 286 -> 406; %zu virtual costumes; vanilla inventory unchanged",
        sizeof outfits / sizeof outfits[0]);
}
static uint32_t count_hook(uint32_t index) {
    unsigned i = index & 0xffffu;
    return i < VANILLA_COUNT ? count_original(index) : expanded && find_outfit(i) ? 1u : 0u;
}
static void set_hook(uint32_t index, uint32_t count, uint32_t maximum) {
    if ((index & 0xffffu) < VANILLA_COUNT) set_original(index, count, maximum);
}
static const char *outfit_name(uint32_t index, int which) {
    unsigned i = index & 0xffffu;
    if (i < VANILLA_COUNT) return name_original[which](index);
    const costume *entry = find_outfit(i);
    return entry && expanded ? entry->name : "MOD Unavailable";
}
static const char *name_hook0(uint32_t index) { return outfit_name(index, 0); }
static const char *name_hook1(uint32_t index) { return outfit_name(index, 1); }

static uint64_t bmd_hook(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t bank,
                         uint32_t index, float x, float y, float z) {
    // datDressHelp is registered at help slot 11 (main+0x98515c..0x985164).
    // Only expanded costume descriptions reuse their cloned vanilla entry's help.
    // Keep all other message banks and their original bounds behavior unchanged.
    int32_t dress_bank;
    memcpy(&dress_bank, main_base + HELP_IDS_OFF + DRESS_HELP_INDEX * 4, sizeof dress_bank);
    if (expanded && dress_bank >= 0 && bank == (uint32_t)dress_bank &&
        index >= VANILLA_COUNT && index < TOTAL_COUNT) index = template_index(index);
    return bmd_original(a, b, c, d, bank, index, x, y, z);
}

static int archive_matches(const char *root) {
    char path[2048], tag[32], build[40], expected[65], tail;
    if (snprintf(path, sizeof path, "%s/.p5r-costumes-v1", root) >= (int)sizeof path) return 0;
    FILE *f = fopen(path, "r"); if (!f) return 0;
    int n = fscanf(f, "%31s %39s %64s %c", tag, build, expected, &tail); fclose(f);
    if (n != 3 || strcmp(tag, "p5r-costumes-v1") || strcmp(build, P5R_BUILD) || strlen(expected) != 64) return 0;
    snprintf(path, sizeof path, "%s/CPK/PATCH1.CPK", root);
    int fd = open(path, O_RDONLY); struct stat st;
    if (fd < 0) return 0;
    if (fstat(fd, &st) || st.st_size <= 0 || st.st_size > 512ll * 1024 * 1024) { close(fd); return 0; }
    void *p = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); close(fd);
    if (p == MAP_FAILED) return 0;
    uint8_t digest[32]; char hex[65]; plat_sha256(p, (size_t)st.st_size, digest);
    munmap(p, (size_t)st.st_size);
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    return !strcmp(hex, expected);
}

static int selected_archive(void) {
    const char *off = getenv("DM_P5R_COSTUMES"); if (off && !atoi(off)) return 0;
    const char *env = getenv("DM_ROMFS_OVERLAY"); if (!env) return 0;
    char *roots = strdup(env), *save = NULL, *root; int active = 0;
    if (!roots) return 0;
    for (root = strtok_r(roots, ":", &save); root; root = strtok_r(NULL, ":", &save)) {
        char path[2048]; snprintf(path, sizeof path, "%s/CPK/PATCH1.CPK", root);
        // Only the highest-priority replacement archive may enable these hooks.
        if (!access(path, R_OK)) { active = archive_matches(root); break; }
    }
    free(roots); return active;
}

static void absolute_jump(uint8_t *out, uintptr_t target) {
    const uint32_t code[] = {0x58000050, 0xd61f0200};
    memcpy(out, code, 8); memcpy(out + 8, &target, 8);
}

extern void nxhost_env_changed(void);
__attribute__((weak)) extern void nxhost_peanuts_record_orig(uint64_t addr, const void *orig, size_t len);

void dm_game_loaded(void) {
    // P5R issues ~485 SAMPLES_PASSED occlusion queries per frame inside its 720p G-buffer pass;
    // on Adreno/Turnip (TBDR), each vkCmdEndQuery emits per-tile ZPASS_DONE + CP_WAIT_REG_MEM stalls
    // (+5.6 ms GPU at 401 MHz). Without queries, mid-pass chunking (DM_VK_CHUNK_PASS=150) adds
    // 8 extra GMEM store+loads (+1.9 ms). Default both off unless explicitly overridden by env/ctl.
    int env_set = 0;
    if (!getenv("DM_VK_OCCLUSION") && !getenv("DM_VK_NO_OCCLUSION")) { setenv("DM_VK_OCCLUSION", "0", 0); env_set = 1; }
    if (!getenv("DM_VK_CHUNK_PASS")) { setenv("DM_VK_CHUNK_PASS", "0", 0); env_set = 1; }
    if (env_set) nxhost_env_changed();
    if (!selected_archive()) { LOG("p5r mods: no verified expanded-costume archive selected"); return; }
    module_t *m = NULL;
    for (int i = 0; i < g_nmod; i++) if (!strcmp(g_mod[i].name, "main")) { m = &g_mod[i]; break; }
    if (!m || strcmp(m->build_id, P5R_BUILD) || m->size <= TABLE_OFF + 8) {
        LOG("[RED] p5r mods: exact main build required; hooks refused"); return;
    }
    static const uint32_t offsets[] = {PARSE_OFF, BMD_OFF};
    static const uint32_t original[2][4] = {
        {0xa9bd7bfd, 0xf9000bf5, 0x910003fd, 0xa9024ff4},
        {0xd10143ff, 0xfd000be8, 0xa9027bfd, 0x910083fd},
    };
    static const uint32_t slots[] = {0x1d835a8, 0x1d835f0, 0x1d83638, 0x1d83680};
    static const uint32_t targets[] = {0x89be70, 0x89be70, 0x88c130, 0x88c460};
    uint64_t old_ptr[4];
    for (int i = 0; i < 2; i++) if (memcmp(m->base + offsets[i], original[i], 16)) {
        LOG("[RED] p5r mods: prologue mismatch at %#x; hooks refused", offsets[i]); return;
    }
    for (int i = 0; i < 4; i++) {
        memcpy(&old_ptr[i], m->base + slots[i], 8);
        if (old_ptr[i] != (uintptr_t)m->base + targets[i]) {
            LOG("[RED] p5r mods: relocated dispatch mismatch at %#x; hooks refused", slots[i]); return;
        }
    }
    long page = sysconf(_SC_PAGESIZE); if (page <= 0 || (page & (page - 1))) return;
    uint8_t *trampoline = mmap(NULL, (size_t)page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (trampoline == MAP_FAILED) return;
    for (int i = 0; i < 2; i++) {
        memcpy(trampoline + i * 32, original[i], 16);
        absolute_jump(trampoline + i * 32 + 16, (uintptr_t)m->base + offsets[i] + 16);
    }
    __builtin___clear_cache((char *)trampoline, (char *)trampoline + 64);
    if (mprotect(trampoline, (size_t)page, PROT_READ | PROT_EXEC)) { munmap(trampoline, (size_t)page); return; }
    uint8_t *pages[2]; int opened = 0;
    for (int i = 0; i < 2; i++) {
        pages[i] = (uint8_t *)((uintptr_t)(m->base + offsets[i]) & ~((uintptr_t)page - 1));
        if (mprotect(pages[i], (size_t)page, PROT_READ | PROT_WRITE)) break;
        opened++;
    }
    if (opened != 2) {
        for (int i = 0; i < opened; i++) if (mprotect(pages[i], (size_t)page, PROT_READ | PROT_EXEC)) die("p5r mods: restore text permissions");
        munmap(trampoline, (size_t)page); LOG("[RED] p5r mods: text unavailable; no hooks written"); return;
    }
    main_base = m->base;
    parse_original = (void *)trampoline; bmd_original = (void *)(trampoline + 32);
    name_original[0] = (void *)(uintptr_t)old_ptr[0]; name_original[1] = (void *)(uintptr_t)old_ptr[1];
    count_original = (void *)(uintptr_t)old_ptr[2]; set_original = (void *)(uintptr_t)old_ptr[3];
    uintptr_t hooks[] = {(uintptr_t)name_hook0, (uintptr_t)name_hook1, (uintptr_t)count_hook, (uintptr_t)set_hook};
    for (int i = 0; i < 4; i++) memcpy(m->base + slots[i], &hooks[i], 8);
    absolute_jump(m->base + PARSE_OFF, (uintptr_t)parse_hook);
    absolute_jump(m->base + BMD_OFF, (uintptr_t)bmd_hook);
    int sealed = 1;
    for (int i = 0; i < 2; i++) if (mprotect(pages[i], (size_t)page, PROT_READ | PROT_EXEC)) sealed = 0;
    if (!sealed) {
        for (int i = 0; i < 2; i++) if (mprotect(pages[i], (size_t)page, PROT_READ | PROT_WRITE)) die("p5r mods: rollback text unavailable");
        for (int i = 0; i < 4; i++) memcpy(m->base + slots[i], &old_ptr[i], 8);
        for (int i = 0; i < 2; i++) { memcpy(m->base + offsets[i], original[i], 16); if (mprotect(pages[i], (size_t)page, PROT_READ | PROT_EXEC)) die("p5r mods: rollback permissions"); }
        munmap(trampoline, (size_t)page); LOG("[RED] p5r mods: installation rolled back"); return;
    }
    for (int i = 0; i < 2; i++) __builtin___clear_cache((char *)m->base + offsets[i], (char *)m->base + offsets[i] + 16);
    if (nxhost_peanuts_record_orig) {
        for (int i = 0; i < 4; i++)
            nxhost_peanuts_record_orig((uint64_t)(uintptr_t)(m->base + slots[i]), &old_ptr[i], 8);
        for (int i = 0; i < 2; i++)
            nxhost_peanuts_record_orig((uint64_t)(uintptr_t)(m->base + offsets[i]), original[i], 16);
    }
    LOG("p5r mods: installed verified outfit hooks and dress-help remapping; 37 costumes available after ITEM.TBL loads");
}
