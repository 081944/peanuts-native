// Read-only live field state, following the user's NX2Android P5R companion.
// Included only in this game's dedicated host; every memory copy goes through the kernel.
#include <jni.h>
#include <math.h>
#include <stdatomic.h>
#include "plat/plat.h"

static _Atomic uintptr_t map_main;
static _Atomic int map_ready;

static void p5r_map_loaded(void) {
    int valid = 0;
    for (int i = 0; i < g_nmod; i++) {
        module_t *m = &g_mod[i];
        if (!strcmp(m->name, "main") && !strcmp(m->build_id, P5R_BUILD) && m->size > 0x22cbc20) {
            atomic_store(&map_main, (uintptr_t)m->base);
            valid = 1;
            break;
        }
    }
    atomic_store(&map_ready, valid ? 1 : 3);
    LOG("p5r map: exact-build live reader %s", valid ? "ready" : "refused");
}

static int map_read(uint64_t at, void *out, size_t n) {
    return (at & 0x00ffffffffffffffull) >= 0x10000 && !plat_mem_read(at, out, n);
}

static uint64_t map_node(uint64_t model) {
    uint64_t header, flags, node = 0;
    if (!map_read(model, &header, 8) || !map_read(model + 0x10, &flags, 8) || (flags & 32)) return 0;
    unsigned type = header >> 58, offset;
    if (type <= 7 ? (flags & 0x40200) != 0x200 : !(flags & 1)) return 0;
    switch (type) {
    case 1: case 2: case 5: case 6: case 30: offset = 0x2e8; break;
    case 3: case 4: case 7: case 15: case 16: case 19: case 23: case 24: case 29: case 31: offset = 0x2e0; break;
    case 8: case 9: case 10: offset = 0x308; break;
    case 12: offset = 0x400; break;
    case 13: offset = 0x300; break;
    case 28: offset = 0x2f0; break;
    default: return 0;
    }
    return map_read(model + offset, &node, 8) ? node : 0;
}

JNIEXPORT jint JNICALL Java_dev_p5r_P5RCompanion_ready(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    return atomic_load(&map_ready);
}

JNIEXPORT void JNICALL Java_dev_p5r_P5RCompanion_snapshot(JNIEnv *env, jclass cls, jfloatArray result) {
    (void)cls;
    float out[10] = {0};
    if (!result || (*env)->GetArrayLength(env, result) < 10) return;
    uint64_t base = atomic_load(&map_main), task = 0, tag = 0, task_tag = 0, manager = 0, calendar = 0;
    static _Thread_local uint64_t cached_model;
    if (!base) goto done;
    if (map_read(base + 0x22162c8, &calendar, 8) && calendar) {
        uint8_t data[4];
        if (map_read(calendar, data, 4)) { out[7] = data[0] | data[1] << 8; out[8] = data[2]; }
    }
    if (!map_read(base + 0x22c5468, &task, 8) || !task ||
        !map_read(base + 0x22c5460, &tag, 8) || !tag ||
        !map_read(task + 0xb8, &task_tag, 8) || task_tag != tag ||
        !map_read(task + 0x48, &manager, 8) || !manager) goto done;
    uint16_t ids[2];
    if (!map_read(manager + 0x1f0, ids, sizeof ids)) goto done;
    out[1] = ids[0]; out[2] = ids[1];
    const unsigned offsets[] = {0x2a8, 0x2b8, 0x4c0, 0x4c8};
    int32_t handle = -1;
    for (int i = 0; i < 4; i++) {
        uint64_t player = 0; uint8_t flags = 0;
        if (map_read(manager + offsets[i], &player, 8) && player &&
            map_read(player + 0x12, &flags, 1) && (flags & 8) &&
            map_read(player + 8, &handle, 4) && handle >= 0) break;
        handle = -1;
    }
    if (handle < 0) goto done;
    int32_t cached_id = -1;
    if (!cached_model || !map_read(cached_model + 8, &cached_id, 4) || cached_id != handle) {
        cached_model = 0;
        uint64_t buckets[32];
        if (!map_read(base + 0x22cbb20, buckets, sizeof buckets)) goto done;
        // Bounded across all buckets, including damaged/cyclic lists during scene teardown.
        int budget = 512;
        for (int i = 0; i < 32 && !cached_model && budget > 0; i++) {
            uint64_t current = buckets[i];
            while (current && budget-- > 0) {
                int32_t id;
                if (!map_read(current + 8, &id, 4)) break;
                if (id == handle) { cached_model = current; break; }
                if (!map_read(current + 0x2c8, &current, 8)) break;
            }
        }
    }
    if (!cached_model) goto done;
    uint64_t node = map_node(cached_model);
    float pos[3], q[4];
    if (!node || !map_read(node + 0xa0, pos, sizeof pos) || !map_read(node + 0xb0, q, sizeof q)) goto done;
    for (int i = 0; i < 3; i++) if (!isfinite(pos[i]) || fabsf(pos[i]) > 1e7f) goto done;
    float norm = 0;
    for (int i = 0; i < 4; i++) { if (!isfinite(q[i])) goto done; norm += q[i] * q[i]; }
    if (norm < .25f || norm > 4.f) goto done;
    uint64_t again_task, again_tag, again_manager;
    if (!map_read(base + 0x22c5468, &again_task, 8) || again_task != task ||
        !map_read(base + 0x22c5460, &again_tag, 8) || again_tag != tag ||
        !map_read(task + 0x48, &again_manager, 8) || again_manager != manager) goto done;
    out[0] = 1; out[3] = pos[0]; out[4] = pos[1]; out[5] = pos[2];
    out[6] = atan2f(2.f * (q[3] * q[1] + q[0] * q[2]), 1.f - 2.f * (q[1] * q[1] + q[2] * q[2]));
done:
    (*env)->SetFloatArrayRegion(env, result, 0, 10, out);
}
