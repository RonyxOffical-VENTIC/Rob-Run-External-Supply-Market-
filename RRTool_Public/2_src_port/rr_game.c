/* rr_game.c - Discover live ROB RUN objects and build render snapshots.
 *
 * The preferred roster comes from the active world dictionary. Bounded
 * instance scans provide a fallback when anchors cannot be resolved. A
 * background worker refreshes the roster and world caches; the sampling path
 * copies published entries under a lock, then reads transforms and rigs.
 *
 * Managed field offsets come from the generated headers. Native transforms,
 * generic wrappers and camera layouts use separately checked assumptions.
 * All cached addresses must be validated after scene or process changes.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <stdlib.h>
#include <ctype.h>

#include "rr_mem.h"
#include "rr_unity.h"
#include "rr_chain.h"
#include "menu_bridge.h"
#include "rr_game.h"
#include "robrun_offsets.h"
#include "robrun_sdk_offsets.h"
#include "rr_cham_model.h"
#include "rr_body_joints.h"
#include "rr_rig_map.h"
#include "rr_pose_gate.h"
#include "rr_cham_coherence.h"
#include "rr_world_marker_select.h"
#include "rr_hiding.h"
#include "rr_find.h"

/* These fields are read as packed XYZ triples below. A new SDK layout must
 * fail compilation rather than silently keep using a twelve-byte read. */
#if RR_OFF_POS_Y != RR_OFF_POS_X + 4 || RR_OFF_POS_Z != RR_OFF_POS_X + 8 || \
    RR_OFF_INTERACT_POS_Y != RR_OFF_INTERACT_POS_X + 4 || \
    RR_OFF_INTERACT_POS_Z != RR_OFF_INTERACT_POS_X + 8
#error Position fields are no longer contiguous; update the position reader.
#endif

#define RUNTIME_FILE "robrun_runtime.txt"

/* Generic-wrapper offsets (measured, not in the metadata):
 *   PrimitiveData<T>.value +0x18, ReferenceData<T>.value +0x18,
 *   EnumItem.Name string +0x10. */
#define RR_OFF_PRIM_VALUE 0x18
#define RR_OFF_REF_VALUE  0x18
#define RR_OFF_DESC_NAME  0x10
#define TR_READ_LEN  (RR_OFF_CTM_ROLL + 4 - RR_OFF_CTM_X)   /* X..Roll = 24 B */
#define XF_THREADS 8
#define BATCH_MAX 64
static void xf_pool_init(void);
#define MAX_HITS 64
static uint32_t g_saved_pid = 0;
static uint64_t g_saved_world = 0;
static uint64_t g_k_world;
static uint64_t g_world;
static uint64_t g_battle = 0;
static uint64_t g_battle_model = 0;
static uint64_t g_global_model = 0;
static uint64_t g_views_updater = 0;
static uint64_t g_game = 0;
static uint64_t g_reveal_desc = 0;
#define MAX_REVEAL_DESCS 32
#define MAX_REVEAL_ORIG  512
typedef struct {
    uint64_t addr;
    float    orig;
} REVEAL_ORIG;
static SRWLOCK      g_reveal_cache_lock = SRWLOCK_INIT;
static SRWLOCK      g_reveal_apply_lock = SRWLOCK_INIT;
static uint64_t     g_k_reveal_desc = 0;
static uint64_t     g_reveal_descs[MAX_REVEAL_DESCS];
static int          g_nreveal_descs = 0;
static DWORD        g_reveal_last_heap_scan = 0;
static REVEAL_ORIG  g_reveal_orig[MAX_REVEAL_ORIG];
static int          g_nreveal_orig = 0;
static int          g_reveal_last_enabled = -1;
static int          g_reveal_last_applied_count = 0;
static DWORD        g_reveal_last_apply = 0;
static void reveal_reset_cache(int full_reset);
static void reveal_discover_worker(DWORD now);
#define MAX_PARTY_HP 16
typedef struct {
    int32_t  entity_id;
    uint64_t hp_val_addr;
    uint64_t armor_val_addr;
    uint64_t hide_val_addr;
    int32_t  hp;
    int32_t  armor;
    int32_t  hide_object_id;
    int64_t  public_id;
    uint64_t eos_hash;
    char     name[RR_NAME_MAX];
    char     clan_tag[32];
} PARTY_HP_ENTRY;
static PARTY_HP_ENTRY g_party_hp[MAX_PARTY_HP];
static int g_nparty_hp = 0;
static uint64_t g_party_hp_world = 0;

typedef struct {
    int      used;
    int32_t  entity_id;
    int64_t  public_id;
    uint64_t eos_hash;
    char     name[RR_NAME_MAX];
    char     clan_tag[32];
    DWORD    seen_at;
} ROSTER_ID_ENTRY;
static ROSTER_ID_ENTRY g_roster_ids[RR_MAX_PLAYERS];
static uint64_t g_roster_ids_world = 0;
static volatile LONG64 g_time_model;
static volatile LONG64 g_time_world;
static volatile LONG g_tick_period;
/* Number of markers corrected by tick extrapolation in the last snapshot.
 * A successful mesh pose overrides extrapolation, so zero is valid when rigs
 * provide every displayed position.
 */
static volatile LONG g_ex_count;
static int g_pose_clock_changed;
static int g_pose_diag_enabled;
static RR_POSE_DIAG g_pose_diag;
void game_pose_diag_enable(void) { memset(&g_pose_diag,0,sizeof(g_pose_diag)); g_pose_diag_enabled=1; }
RR_POSE_DIAG game_pose_diag_results(void) { return g_pose_diag; }
static uint64_t g_aim_updater = 0;
#define MAX_CANDS 16
static uint64_t g_hits[MAX_HITS];
static volatile LONG g_nhits;
static uint64_t g_cands[MAX_CANDS];
static int g_ncands;
static void collect_hits(const char* name);
static void collect_candidates(const char* name);
static void find_heap_regions(void);
static uint64_t resolve_class(const char* name);
static int  g_batch_state = 0;   /* 0 unknown, 1 batch works, -1 unsupported */

/* Reduced from 8: the SHM channel serialises all reads through a CriticalSection,
 * so extra threads only add spin-wait overhead and CPU pressure. 2 is enough. */
#define SCAN_THREADS 2

static uint64_t g_name_lo = 0x13800000000ULL, g_name_hi = 0x13A00000000ULL;
static uint64_t g_inst_lo = 0x13A00000000ULL, g_inst_hi = 0x13E00000000ULL;

static uint64_t g_module = 0;
static uint64_t g_cam_obj = 0;
static uint64_t g_k_cam = 0;
static uint64_t g_k_char = 0;
static float    g_fov = 60.0f;
static DWORD    g_last_scan = 0;
static uint64_t g_anchor = 0;       /* first character of the last scan    */
static char     g_status[256] = "idle";

typedef struct { float p[4], q[4], s[4]; } MESH_TRS;
typedef struct {
    uint64_t obj, tr, skel;
    RR_V3 hidden_pos;
    RR_V3 hidden_anchor;
    int hidden_in_object;
    uint64_t mesh_h;
    int      mesh_idx[5];
    uint64_t mesh_native[5];
    int      mesh_first, mesh_span;
    int      cham_idx[RR_CHAM_BONES];
    uint64_t cham_native[RR_CHAM_BONES];
    int      cham_ready;
    int      skel_only;
    DWORD    mesh_view_at;          /* last fully validated view mapping */
    int32_t  id;
    int64_t  public_id;
    uint64_t eos_hash;
    int      armor, crouch, local;
    int      cfg_max_health;
    int      inveh, vehicle_id;
    uint64_t inveh_id_addr;
    uint64_t dead_val_addr;
    uint64_t common_dead_val_addr;
    uint64_t knockout_val_addr;
    uint64_t stance_val_addr;
    uint64_t health_val_addr;
    uint64_t health_model;
    uint64_t hm_val_addr;
    uint64_t hm_dead_addr;
    float    dist;
    char     role[20];
    char     clan_tag[64];
    char     weapon[20];
    char     veh[20];
    char     name[RR_NAME_MAX];
} ENT_CACHE;
static void cache_cham_rig(ENT_CACHE* e, const ENT_CACHE* previous);

/* Per-character pose cache and its last use time. */
typedef struct {
    uint64_t obj;
    DWORD    t;
    int      ok;
    uint64_t cham_root;
    DWORD    cham_time;
    RR_V3    cham_origin;
    float    cham_skin[RR_CHAM_BONES][12];
    uint64_t mesh_h, mesh_head;
    DWORD    mesh_time;
    int      mesh_valid, mesh_cham_valid, mesh_cham_ready;
    int      mesh_nbones, mesh_full_rig, mesh_group[4];
    float    diag_quat[2][3][4];
    int      diag_quat_count;
    float    diag_rotation_history[3][8][4];
    int      diag_rotation_count;
    float    cham_yaw;
    unsigned cham_hold_since;
    int      cham_hold_pending;
    RR_V3    mesh_origin;
    float    mesh_bone[RR_MAX_BONES][3];
    RR_V3    mesh_feet, mesh_top;
    RR_POSE_GATE arm_gate[2];
    RR_POSE_GATE torso_gate;
    RR_POSE_GATE head_gate;
    MESH_TRS torso_trs[4];
    MESH_TRS head_trs[RR_RIG_L_ARM_0_JNT-RR_RIG_M_HEAD_1_JNT];
    MESH_TRS arm_trs[RR_RIG_R_ARMTWIST_JNT-RR_RIG_L_ARM_0_JNT+1];
    uint64_t state_world;
    int32_t  state_id;
    DWORD    dead_at, alive_pose_at;
    uint8_t  was_dead;
} MOTION;
#define MOTION_SLOTS 96
static MOTION g_motion[MOTION_SLOTS];

static int is_horizontal_spine(const RR_PLAYER* p) {
    if (!p->full_rig ||
        !isfinite(p->bone[RR_RIG_M_SPINE_1_JNT][0]) ||
        !isfinite(p->bone[RR_RIG_M_HEAD_1_JNT][0])) {
        return 0;
    }
    float sdx = p->bone[RR_RIG_M_HEAD_1_JNT][0] - p->bone[RR_RIG_M_SPINE_1_JNT][0];
    float sdy = fabsf(p->bone[RR_RIG_M_HEAD_1_JNT][1] - p->bone[RR_RIG_M_SPINE_1_JNT][1]);
    float sdz = p->bone[RR_RIG_M_HEAD_1_JNT][2] - p->bone[RR_RIG_M_SPINE_1_JNT][2];
    return (sdy < 0.36f && hypotf(sdx, sdz) > 0.46f);
}

/* Debounce brief dead-flag read gaps so Aimbot never flickers onto dead targets. */
static void update_player_dead_state(RR_PLAYER* p, MOTION* m, DWORD tnow, int live_mesh_ok) {
    DWORD ts = tnow ? tnow : 1u;
    float min_upright = (p->crouch == 1) ? 0.78f : 0.92f;
    int pose_upright = live_mesh_ok && !p->inveh && !p->hidden_in_object &&
        fabsf(p->head.y - p->pos.y) >= min_upright && !is_horizontal_spine(p);

    if (pose_upright) {
        if (!m->alive_pose_at) m->alive_pose_at = ts;
    } else {
        m->alive_pose_at = 0;
    }

    if (p->dead) {
        m->was_dead = 1;
        m->dead_at = ts;
    } else if (m->was_dead) {
        int clear_dead = (pose_upright && (ts - m->alive_pose_at >= 150u)) ||
            (ts - m->dead_at >= 1200u);
        if (clear_dead) m->was_dead = 0;
        else p->dead = 1;
    }
}

static MOTION* motion_slot(uint64_t obj) {
    int free_i = -1;
    for (int i = 0; i < MOTION_SLOTS; i++) {
        if (g_motion[i].ok && g_motion[i].obj == obj) return &g_motion[i];
        if (!g_motion[i].ok && free_i < 0) free_i = i;
    }
    if (free_i < 0) {
        free_i = 0;
        for (int i = 1; i < MOTION_SLOTS; i++)
            if (g_motion[i].t < g_motion[free_i].t) free_i = i;
    }
    memset(&g_motion[free_i], 0, sizeof(MOTION));
    g_motion[free_i].obj = obj;
    return &g_motion[free_i];
}

static ENT_CACHE g_cache[RR_MAX_PLAYERS];   /* published snapshot            */
static ENT_CACHE g_stage[RR_MAX_PLAYERS];   /* scan target                   */
#define RR_MAX_VEHICLES 128
#define RR_VEHICLE_POSE_DEPTH 8
typedef struct {
    uint64_t obj, klass, tr, marker_transform, marker_native, marker_h;
    uint64_t render_trs[RR_VEHICLE_POSE_DEPTH];
    int render_depth;
    uint64_t render_transform, render_native, render_hierarchy;
    int render_index;
    DWORD render_view_at;
    int32_t id; int kind, occupants, occupants_known, marker_idx;
    char name[RR_NAME_MAX];
    char role[20];
} VEH_CACHE;
static VEH_CACHE g_vehicles[RR_MAX_VEHICLES], g_vehicles_stage[RR_MAX_VEHICLES];
static int g_nvehicles;
static uint64_t g_vehicle_world;
static unsigned g_vehicle_generation;
#define RR_MAX_LOOT 192
typedef struct {
    int32_t id;
    int kind, rarity;
    RR_V3 pos;
    char name[RR_NAME_MAX];
    /* Addresses retained from the validated loot chain for later write
     * requests. Zero means unavailable. Revalidate before each write because
     * an object can move or be recycled after the cache is published.
     */
    uint64_t obj;        /* LootNodeModel / RandomLootObjectModel            */
    uint64_t pos_addr;   /* the Vector3 position inside its description      */
    uint64_t flag_addr;  /* the BoolData payload: taken (kind 1) / empty (2) */
    /* Retain the resolved description objects for diagnostics so a dump uses
     * the same chain that produced the displayed entry.
     */
    uint64_t desc;       /* LocationLootNodeDescription / RandomLootObject.. */
    uint64_t loot;       /* LootNodeLootDescription / LootObjectItemDesc..   */
    uint64_t inv;        /* InventoryItemDescription                         */
} LOOT_CACHE;
static LOOT_CACHE g_loot[2][RR_MAX_LOOT];
static int g_nloot[2];
static uint64_t g_loot_world[2];
static DWORD g_loot_stamp[2];
#define RR_MAX_WORLD_MARKERS 256
static LOOT_CACHE g_world_markers[RR_MAX_WORLD_MARKERS];
static int g_nworld_markers;
static uint64_t g_markers_world;
static DWORD g_markers_stamp;
static void cache_world_markers(void);
static int       g_ncache = 0;
static int       g_stage_n = 0;
static CRITICAL_SECTION g_cache_cs;
static int       g_cs_ready = 0;
static volatile LONG g_worker_started = 0;

typedef RR_HIDE_OBJECT HIDE_OBJECT;
static HIDE_OBJECT g_hide_objects[RR_MAX_HIDE_OBJECTS];
static RR_HIDE_SNAPSHOT g_hide_snapshot;
static int g_nhide_objects;
static uint64_t g_hide_world;
static DWORD g_hide_stamp;
static void cache_hide_objects(void);

/* Status. */

static void set_status(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_status, sizeof(g_status), fmt, ap);
    va_end(ap);
}

void game_status(char* out, size_t n) {
    if (!out || !n) return;
    LONG period = InterlockedCompareExchange(&g_tick_period, 0, 0);
    if (period > 0) snprintf(out, n, "%s tick=%ldms", g_status, period);
    else snprintf(out, n, "%s timing=unavailable", g_status);
}
int  game_instance_mode(void) { return 1; }
uint64_t game_world_addr(void) { return g_world; }
int  game_prim_offset(void) { return 0; }
int  game_dict_offset(void) { return 0x10; }
uint64_t game_lens_debug(void) { return g_aim_updater; }

/* Runtime file. */

static void runtime_save(void) {
    /* Do not replace a usable runtime cache with a failed discovery result;
     * otherwise the next launch can inherit invalid anchors and narrowed ranges.
     */
    FILE* f;
    if (!PL(g_world) || !PL(g_k_world)) return;

    f = fopen(RUNTIME_FILE, "w");
    if (!f) return;
    fprintf(f, "# written by RobRunESP; delete to force a rescan\n");
    fprintf(f, "class_camera=0x%llX\n", (unsigned long long)g_k_cam);
    fprintf(f, "class_char=0x%llX\n", (unsigned long long)g_k_char);
    fprintf(f, "class_world=0x%llX\n", (unsigned long long)g_k_world);
    fprintf(f, "pid=%u\n", (unsigned)g_rr_pid);
    fprintf(f, "world=0x%llX\n", (unsigned long long)g_world);
    fprintf(f, "camera=0x%llX\n", (unsigned long long)g_cam_obj);
    fprintf(f, "fov_x100=%d\n", (int)(g_fov * 100.0f));
    fprintf(f, "scan_name_lo=0x%llX\n", (unsigned long long)g_name_lo);
    fprintf(f, "scan_name_hi=0x%llX\n", (unsigned long long)g_name_hi);
    fprintf(f, "scan_inst_lo=0x%llX\n", (unsigned long long)g_inst_lo);
    fprintf(f, "scan_inst_hi=0x%llX\n", (unsigned long long)g_inst_hi);
    fclose(f);
}

static void runtime_load(void) {
    FILE* f = fopen(RUNTIME_FILE, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char* nl = strpbrk(line, "\r\n");
        if (nl) *nl = 0;
        if (!line[0] || line[0] == '#') continue;
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        const char* k = line;
        const char* v = eq + 1;
        if (!strcmp(k, "class_camera")) g_k_cam = strtoull(v, NULL, 0);
        else if (!strcmp(k, "class_char")) g_k_char = strtoull(v, NULL, 0);
        else if (!strcmp(k, "class_world")) g_k_world = strtoull(v, NULL, 0);
        else if (!strcmp(k, "pid")) g_saved_pid = (uint32_t)strtoul(v, NULL, 0);
        else if (!strcmp(k, "world")) g_saved_world = strtoull(v, NULL, 0);
        else if (!strcmp(k, "camera")) g_cam_obj = strtoull(v, NULL, 0);
        else if (!strcmp(k, "fov_x100")) { int _i = atoi(v); g_fov = (float)_i / 100.0f; }
        else if (!strcmp(k, "scan_name_lo")) g_name_lo = strtoull(v, NULL, 0);
        else if (!strcmp(k, "scan_name_hi")) g_name_hi = strtoull(v, NULL, 0);
        else if (!strcmp(k, "scan_inst_lo")) g_inst_lo = strtoull(v, NULL, 0);
        else if (!strcmp(k, "scan_inst_hi")) g_inst_hi = strtoull(v, NULL, 0);
    }
    fclose(f);
    if (g_fov < 20.0f || g_fov > 140.0f) g_fov = 60.0f;

    /* If the cached scan found no world, keep candidate classes but discard
     * the failed address-range narrowing so the next scan can search broadly.
     */
    if (!PL(g_k_world) && !PL(g_saved_world)) {
        g_k_world = 0;
        g_saved_world = 0;
        g_saved_pid = 0;
        g_name_lo = g_name_hi = 0;
        g_inst_lo = g_inst_hi = 0;
    }
}

/* Validation. */

static int class_named(uint64_t k, const char* want) {
    if (!PL(k)) return 0;
    char nm[128];
    if (!u_class_name(k, nm, sizeof(nm))) return 0;
    return !_stricmp(nm, want);
}

static int camera_validate(uint64_t c) {
    if (!PL(c)) return 0;
    uint64_t k = u_klass(c);
    if (!PL(k) || (k != g_k_cam && !class_named(k, "BattleCameraModel"))) return 0;
    RR_V3 fwd, pos;
    if (!rr_read(c + RR_OFF_CAM_FWD, &fwd, sizeof(fwd))) return 0;
    if (!rr_read(c + RR_OFF_CAM_POS, &pos, sizeof(pos))) return 0;
    float len = sqrtf(fwd.x * fwd.x + fwd.y * fwd.y + fwd.z * fwd.z);
    if (!(len > 0.9f && len < 1.1f)) return 0;
    if (!isfinite(pos.x) || !isfinite(pos.y) || !isfinite(pos.z)) return 0;
    return 1;
}

static uint64_t g_valid_cam_obj = 0;
static uint64_t g_valid_cam_world = 0;
static DWORD    g_valid_cam_at = 0;
static uint64_t g_cached_brain = 0;
static uint64_t g_cached_brain_aim = 0;
static uint64_t g_cached_brain_world = 0;
static DWORD    g_cached_brain_at = 0;
static RR_CAMERA g_snap_cam = {0};
static uint64_t  g_snap_cam_world = 0;
static void reset_world_scene_caches(void);

/* 1 = plausible, 0 = stale/invalid, -1 = local player unavailable. */
static int camera_near_local(uint64_t c) {
    if (!PL(c)) return 0;
    DWORD now = GetTickCount();
    if (c == g_valid_cam_obj && g_world == g_valid_cam_world && PL(g_world) &&
        now - g_valid_cam_at < 250) {
        return 1;
    }
    if (!camera_validate(c)) return 0;
    if (PL(g_views_updater) && PL(g_battle) && rr_u64(g_battle + RR_OFF_BATTLE_WORLD) == g_world) {
        uint64_t model = rr_u64(g_views_updater + RR_OFF_VIEWS_MODEL);
        if (PL(model) && rr_u64(model + RR_OFF_BATTLE_CAMERA) == c) {
            g_valid_cam_obj = c; g_valid_cam_world = g_world; g_valid_cam_at = now;
            return 1;
        }
    }
    if (PL(g_battle_model) && rr_u64(g_battle_model + RR_OFF_BATTLE_CAMERA) == c) {
        g_valid_cam_obj = c; g_valid_cam_world = g_world; g_valid_cam_at = now;
        return 1;
    }
    uint64_t local_tr = 0;
    int local_inveh = 0;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    for (int i = 0; i < g_ncache; ++i) {
        if (g_cache[i].local) {
            local_tr = g_cache[i].tr;
            local_inveh = g_cache[i].inveh;
            break;
        }
    }
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
    float lp[3], cp[3];
    if (!PL(local_tr) || !rr_read(local_tr + RR_OFF_CTM_X, lp, sizeof(lp))) return -1;
    if (!rr_read(c + RR_OFF_CAM_POS, cp, sizeof(cp))) return 0;
    float x = cp[0]-lp[0], y = cp[1]-lp[1], z = cp[2]-lp[2];
    float max_d = local_inveh ? 180.0f : 60.0f;
    if (x*x + y*y + z*z < max_d * max_d) {
        g_valid_cam_obj = c; g_valid_cam_world = g_world; g_valid_cam_at = now;
        return 1;
    }
    return 0;
}

/* Class discovery. */

static int ascii_at(uint64_t ptr, char* out, size_t n) {
    out[0] = 0;
    if (!PL(ptr)) return 0;
    static const size_t tries[] = { 96, 64, 32, 16, 8 };
    char tmp[96];
    int ok = 0;
    for (size_t t = 0; t < sizeof(tries) / sizeof(tries[0]); t++)
        if (rr_read(ptr, tmp, tries[t])) { ok = 1; break; }
    if (!ok) return 0;
    size_t i = 0;
    while (i + 1 < sizeof(tmp) && i + 1 < n && tmp[i]) {
        unsigned char c = (unsigned char)tmp[i];
        if (c < 32 || c > 126) return 0;
        out[i++] = tmp[i];
    }
    out[i] = 0;
    return i > 0;
}

/* UnityPlayer's GOM and native component layout are build-specific. Treat the
 * dump as a hint: bound every walk and verify all managed types and links. */
#define RR_UNITY_GOM_RVA 0x2230768u
typedef struct { uint64_t world, battle, camera, battle_model, global_model, game; } ENTRY_ROOTS;

static uint64_t entry_component(uint64_t object) {
    uint64_t array = rr_u64(object + 0x20);
    int count = rr_i32(object + 0x30);
    if (!PL(array) || count < 1 || count > 256) return 0;
    for (int i = 0; i < count; ++i) {
        uint64_t native = rr_u64(array + (uint64_t)i * 0x10 + 8);
        if (!PL(native)) continue;
        uint64_t handle = rr_u64(native + 0x18) & ~7ULL;
        uint64_t managed = PL(handle) ? rr_u64(handle) : 0;
        if (u_is(managed, "UnityEntry")) return managed;
        managed = rr_u64(native + 0x28);
        if (u_is(managed, "UnityEntry")) return managed;
    }
    return 0;
}

static int entry_roots(ENTRY_ROOTS* roots) {
    uint64_t module = 0; uint32_t size = 0;
    memset(roots, 0, sizeof(*roots));
    if (!rr_module("UnityPlayer.dll", &module, &size) ||
        size < RR_UNITY_GOM_RVA + 8) return 0;
    uint64_t gom = rr_u64(module + RR_UNITY_GOM_RVA);
    if (!PL(gom)) return 0;
    const unsigned lists[] = { 0x18, 0x28, 0x08 };
    DWORD started = GetTickCount();
    for (unsigned l = 0; l < sizeof(lists)/sizeof(lists[0]); ++l) {
        uint64_t node = rr_u64(gom + lists[l]);
        uint64_t end = rr_u64(gom + lists[l] - 8);
        for (int n = 0; PL(node) && node != end && n < 2048; ++n) {
            if ((n & 63) == 63 && GetTickCount() - started > 1200) return 0;
            uint64_t object = rr_u64(node + 0x10);
            char name[64];
            if (PL(object) && ascii_at(rr_u64(object + 0x50), name, sizeof(name)) &&
                !strcmp(name, "UnityEntry")) {
                uint64_t entry = entry_component(object);
                uint64_t game = PL(entry) ? rr_u64(entry + RR_OFF_ENTRY_GAME) : 0;
                uint64_t model = 0;
                if (u_is(game, "Game")) {
                    model = rr_u64(game + RR_OFF_GAME_MODEL);
                    if (!u_is(model, "GameModel")) {
                        uint64_t alt = rr_u64(game + 0xD8u);
                        if (u_is(alt, "GameModel")) model = alt;
                        else model = 0;
                    }
                }
                uint64_t battle_model = u_is(model, "GameModel") ? rr_u64(model + RR_OFF_GAME_BATTLE) : 0;
                if (!u_is(battle_model, "BattleModel")) return 0;
                uint64_t battle = rr_u64(battle_model + RR_OFF_BATTLE_ENTITIES);
                uint64_t world = u_is(battle, "BattleEntitiesModel") ? rr_u64(battle + RR_OFF_BATTLE_WORLD) : 0;
                if (!u_is(world, "WorldEntitiesModel")) return 0;
                roots->world = world;
                roots->battle = battle;
                roots->battle_model = battle_model;
                uint64_t gmodel = rr_u64(model + RR_OFF_GAME_GLOBAL_MODEL);
                if (u_is(gmodel, "GlobalModel")) roots->global_model = gmodel;
                uint64_t camera = rr_u64(battle_model + RR_OFF_BATTLE_CAMERA);
                if (camera_validate(camera)) roots->camera = camera;
                roots->game = game;
                return 1;
            }
            uint64_t next = rr_u64(node + 8);
            if (next == node) break;
            node = next;
        }
    }
    return 0;
}

int game_entry_probe(uint64_t* world, uint64_t* battle, uint64_t* camera) {
    ENTRY_ROOTS roots;
    int ok = entry_roots(&roots);
    if (world) *world = roots.world;
    if (battle) *battle = roots.battle;
    if (camera) *camera = roots.camera;
    return ok;
}

static int class_plausible(uint64_t k, const char* want) {
    /* Do not require an image or namespace string: valid global-namespace
     * classes may lack them. Check the class name here and validate discovered
     * instances separately.
     */
    if (!PL(k)) return 0;
    return class_named(k, want);
}

static int find_names(const char* name, uint64_t* out, int max) {
    size_t len = strlen(name);
    uint8_t pat[128];
    if (len + 2 > sizeof(pat) || max <= 0) return 0;
    pat[0] = 0;
    memcpy(pat + 1, name, len);
    pat[len + 1] = 0;
    size_t plen = len + 2;

    static uint8_t buf[0x10000];
    static uint8_t win[0x10000 + 128];
    size_t winlen = 0;
    int found = 0;
    for (uint64_t a = g_name_lo; a < g_name_hi; a += sizeof(buf)) {
        size_t n = (size_t)((g_name_hi - a) < sizeof(buf) ? (g_name_hi - a) : sizeof(buf));
        if (!rr_read(a, buf, n)) { winlen = 0; continue; }
        memcpy(win + winlen, buf, n);
        size_t total = winlen + n;
        uint64_t base = a - (uint64_t)winlen;
        for (size_t i = 0; i + plen <= total && found < max; i++)
            if (memcmp(win + i, pat, plen) == 0)
                out[found++] = base + i + 1;
        size_t k = (total < plen - 1) ? total : plen - 1;
        memmove(win, win + total - k, k);
        winlen = k;
    }
    return found;
}

static uint64_t find_class(const char* name) {
    uint64_t names[8];
    int n = find_names(name, names, 8);
    if (!n) return 0;
    static uint8_t buf[0x10000];
    for (int c = 0; c < n; c++) {
        uint64_t nameptr = names[c];
        for (uint64_t a = g_name_lo; a < g_name_hi; a += sizeof(buf)) {
            size_t sz = (size_t)((g_name_hi - a) < sizeof(buf) ? (g_name_hi - a) : sizeof(buf));
            if (!rr_read(a, buf, sz)) continue;
            for (size_t i = 0; i + 8 <= sz; i += 8) {
                uint64_t v;
                memcpy(&v, buf + i, 8);
                if (v != nameptr) continue;
                uint64_t k = a + i - 0x10;
                if (class_plausible(k, name)) return k;
            }
        }
    }
    return 0;
}

/* Character scan. */

/* Resolve only a live, explicitly referenced hiding object in this world.
 * Managed field offsets are generated from the supplied CppSDK; replication of this
 * state for other players still needs live verification. */
static int hidden_object_find(uint64_t character, HIDE_OBJECT* out) {
    uint64_t world = g_world;
    if (!PL(world) || rr_u64(world) != g_k_world) return 0;
    uint64_t state = rr_u64(character + RR_OFF_CHAR_STATE);
    if (!u_is(state, "BattleCharacterStateModel")) return 0;
    uint64_t hidden = rr_u64(state + RR_OFF_STATE_HIDDEN);
    if (!u_is(hidden, "CharacterHideObjectStateModel")) return 0;
    uint64_t data = rr_u64(hidden + RR_OFF_HIDDEN_ID_DATA);
    if (!u_is(data, "BattleEntityIdData") && !u_is(data, "IntData")) return 0;
    int32_t id = -1;
    if (!rr_read(data + RR_OFF_PRIM_VALUE, &id, sizeof(id)) || id < 0) return 0;
    uint64_t dict = rr_u64(world + RR_OFF_WEM_HIDE_OBJECTS), entries = 0;
    int n = 0, stride = 0;
    if (!u_dict(dict, &n, &entries, &stride) || n > 4096 || stride != 0x18) return 0;
    for (int i = 0; i < n; ++i) {
        uint8_t entry[0x18]; int32_t key,hash; uint64_t obj;
        if (!rr_read(entries + (uint64_t)i * 0x18, entry, sizeof(entry))) return 0;
        memcpy(&key, entry + 8, sizeof(key));
        memcpy(&hash,entry,4);if(hash<0)continue;
        memcpy(&obj, entry + 0x10, sizeof(obj));
        if (key != id || !u_is(obj, "HideObjectModel")) continue;
        return rr_hide_object_read(obj,id,out)&&world==g_world&&rr_u64(world)==g_k_world;
    }
    return 0;
}
static int hidden_object_position(uint64_t character,RR_V3* out) {
    HIDE_OBJECT object;if(!hidden_object_find(character,&object))return 0;
    *out=object.pos;return 1;
}

#define RR_OFF_NOREP_PRIM_VALUE 0x10u

/* Unwrap IntData/BoolData directly, via PrimitiveModel`1 (_data +0x10), or NoReplicationPrimitiveModel`1 (+0x10). */
static uint64_t resolve_prim_addr_ex(uint64_t obj, const char* const* data_classes, int nclasses) {
    if (!PL(obj)) return 0;
    if (u_is(obj, "NoReplicationPrimitiveModel`1")) return obj + RR_OFF_NOREP_PRIM_VALUE;
    for (int i = 0; i < nclasses; ++i) {
        if (u_is(obj, data_classes[i])) return obj + RR_OFF_PRIM_VALUE;
    }
    uint64_t inner = rr_u64(obj + 0x10);
    if (PL(inner)) {
        if (u_is(inner, "NoReplicationPrimitiveModel`1")) return inner + RR_OFF_NOREP_PRIM_VALUE;
        for (int i = 0; i < nclasses; ++i) {
            if (u_is(inner, data_classes[i])) return inner + RR_OFF_PRIM_VALUE;
        }
    }
    return 0;
}

/* Resolve any IPrimitiveData<int> / IPrimitiveModel<int> wrapper used in ROB RUN. */
static uint64_t resolve_int_val_addr(uint64_t obj) {
    static const char* const k_types[] = { "BattleEntityIdData", "IntData", "Int32Data", "PrimitiveData`1" };
    return resolve_prim_addr_ex(obj, k_types, (int)(sizeof(k_types) / sizeof(k_types[0])));
}

static uint64_t resolve_long_val_addr(uint64_t obj) {
    static const char* const k_types[] = { "PublicIdData", "LongData", "Int64Data", "PrimitiveData`1" };
    return resolve_prim_addr_ex(obj, k_types, (int)(sizeof(k_types) / sizeof(k_types[0])));
}

static int is_placeholder_player_name(const char* name) {
    return !name || !name[0] || strncmp(name, "Player #", 8) == 0;
}

static uint64_t hash_identity_str(const char* s) {
    if (!s || !s[0]) return 0;
    uint64_t hash = 14695981039346656037ULL;
    for (const unsigned char* p = (const unsigned char*)s; *p; ++p) {
        hash ^= *p;
        hash *= 1099511628211ULL;
    }
    return hash ? hash : 1;
}

static uint64_t resolve_bool_val_addr(uint64_t obj) {
    static const char* const k_types[] = { "BoolData", "PrimitiveData`1" };
    return resolve_prim_addr_ex(obj, k_types, (int)(sizeof(k_types) / sizeof(k_types[0])));
}

static uint64_t resolve_vec3_val_addr(uint64_t obj) {
    static const char* const k_types[] = { "Vector3Data", "PrimitiveData`1" };
    return resolve_prim_addr_ex(obj, k_types, (int)(sizeof(k_types) / sizeof(k_types[0])));
}

static uint64_t resolve_float_val_addr(uint64_t obj) {
    static const char* const k_types[] = { "FloatData", "SingleData", "PrimitiveData`1" };
    return resolve_prim_addr_ex(obj, k_types, (int)(sizeof(k_types) / sizeof(k_types[0])));
}

static uint64_t resolve_ref_val_addr(uint64_t obj) {
    static const char* const k_types[] = { "RefData`1", "PrimitiveData`1", "EnumData`1", "ReferenceData`1", "StringData", "NullablePrimitiveData`1" };
    uint64_t a = resolve_prim_addr_ex(obj, k_types, (int)(sizeof(k_types) / sizeof(k_types[0])));
    if (PL(a)) return a;
    if (PL(obj)) return obj + RR_OFF_PRIM_VALUE;
    return 0;
}

static uint64_t scan_ptr_for_health_model(uint64_t obj, uint32_t max_bytes, uint32_t* out_off) {
    if (!PL(obj) || max_bytes < 0x18 || max_bytes > 0x400) return 0;
    uint32_t want = max_bytes;
    uint64_t klass = u_klass(obj);
    uint32_t isz = 0;
    if (PL(klass) && rr_read(klass + U_CLASS_INST_SIZE, &isz, 4) && isz >= 0x18 && isz < want)
        want = (isz + 7u) & ~7u;
    uint64_t buf[0x400 / 8];
    while (want > 0x18 && !rr_read(obj, buf, want)) want -= 8;
    if (!rr_read(obj, buf, want)) return 0;
    for (uint32_t o = 0x10; o + 8 <= want; o += 8) {
        uint64_t v = buf[o >> 3];
        if (PL(v) && u_is(v, "HealthModel")) {
            if (out_off) *out_off = o;
            return v;
        }
    }
    return 0;
}

typedef struct {
    uint64_t world;
    int      status; /* 0=unprobed, 1=direct, 2=2-hop, 3=3-hop, -1=absent for remote-without-privm */
    uint32_t off1, off2, off3;
    int      probes;
} HM_LOCATOR;

/* Locate HealthModel on BattleCharacterModel or its PrivateModel once per world. */
static uint64_t resolve_health_model(uint64_t ch, int is_local) {
    if (!PL(ch)) return 0;

    /* Fast direct verified path: BattleCharacterModel.<PrivateModel> (0x10) -> .<Health> (0x1B0). */
    uint64_t privm = rr_u64(ch + RR_OFF_CHAR_PRIVATE);
    if (PL(privm) && u_is(privm, "BattleCharacterPrivateModel")) {
        uint64_t direct_hm = rr_u64(privm + RR_OFF_PRIVATE_MODEL_HEALTH);
        if (PL(direct_hm) && u_is(direct_hm, "HealthModel")) return direct_hm;
    }

    static HM_LOCATOR loc = {0};
    if (loc.world != g_world) {
        memset(&loc, 0, sizeof(loc));
        loc.world = g_world;
    }
    if (loc.status > 0) {
        uint64_t p = rr_u64(ch + loc.off1);
        if (loc.status >= 2) p = PL(p) ? rr_u64(p + loc.off2) : 0;
        if (loc.status >= 3) p = PL(p) ? rr_u64(p + loc.off3) : 0;
        if (PL(p) && u_is(p, "HealthModel")) return p;
    }
    /* Never let remote misses suppress local player or characters carrying a PrivateModel. */
    if (!is_local && !PL(privm) && loc.status < 0) return 0;

    uint32_t o1 = 0, o2 = 0, o3 = 0;
    uint64_t hm = scan_ptr_for_health_model(privm, 0x240, &o2);
    if (PL(hm)) {
        if (!is_local) { loc.status = 2; loc.off1 = RR_OFF_CHAR_PRIVATE; loc.off2 = o2; }
        return hm;
    }

    hm = scan_ptr_for_health_model(ch, 0x350, &o1);
    if (PL(hm)) {
        if (!is_local || loc.status == 0) { loc.status = 1; loc.off1 = o1; }
        return hm;
    }
    uint64_t state = rr_u64(ch + RR_OFF_CHAR_STATE);
    hm = scan_ptr_for_health_model(state, 0x80, &o2);
    if (PL(hm)) {
        if (!is_local) { loc.status = 2; loc.off1 = RR_OFF_CHAR_STATE; loc.off2 = o2; }
        return hm;
    }

    uint64_t data = rr_u64(ch + RR_OFF_CHAR_DATA);
    if (PL(data)) {
        uint64_t privd = rr_u64(data + RR_OFF_DATA_PRIVATE);
        hm = scan_ptr_for_health_model(privd, 0x100, &o3);
        if (PL(hm)) {
            if (!is_local) { loc.status = 3; loc.off1 = RR_OFF_CHAR_DATA; loc.off2 = RR_OFF_DATA_PRIVATE; loc.off3 = o3; }
            return hm;
        }
        uint64_t pub = rr_u64(data + RR_OFF_DATA_PUBLIC);
        hm = scan_ptr_for_health_model(pub, 0x100, &o3);
        if (PL(hm)) {
            if (!is_local) { loc.status = 3; loc.off1 = RR_OFF_CHAR_DATA; loc.off2 = RR_OFF_DATA_PUBLIC; loc.off3 = o3; }
            return hm;
        }
        uint64_t com = rr_u64(data + RR_OFF_DATA_COMMON);
        hm = scan_ptr_for_health_model(com, 0x240, &o3);
        if (PL(hm)) {
            if (!is_local) { loc.status = 3; loc.off1 = RR_OFF_CHAR_DATA; loc.off2 = RR_OFF_DATA_COMMON; loc.off3 = o3; }
            return hm;
        }
        hm = scan_ptr_for_health_model(data, 0x60, &o2);
        if (PL(hm)) {
            if (!is_local) { loc.status = 2; loc.off1 = RR_OFF_CHAR_DATA; loc.off2 = o2; }
            return hm;
        }
    }
    uint64_t pbm = rr_u64(ch + RR_OFF_CHAR_PBM);
    hm = scan_ptr_for_health_model(pbm, 0x80, &o2);
    if (PL(hm)) {
        if (!is_local) { loc.status = 2; loc.off1 = RR_OFF_CHAR_PBM; loc.off2 = o2; }
        return hm;
    }

    uint64_t pbm_data = PL(pbm) ? rr_u64(pbm + RR_OFF_PBM_DATA) : 0;
    hm = scan_ptr_for_health_model(pbm_data, 0x80, &o3);
    if (PL(hm)) {
        if (!is_local) { loc.status = 3; loc.off1 = RR_OFF_CHAR_PBM; loc.off2 = RR_OFF_PBM_DATA; loc.off3 = o3; }
        return hm;
    }

    if (!is_local && !PL(privm) && ++loc.probes >= 8) loc.status = -1;
    return 0;
}

static void record_battle_party_member_data(uint64_t bdata, PARTY_HP_ENTRY* out, int* count) {
    if (!PL(bdata) || !out || !count || !u_is(bdata, "BattlePartyMemberData")) return;
    uint64_t eid_addr = resolve_int_val_addr(rr_u64(bdata + RR_OFF_PARTY_DATA_ENTITY_ID));
    int32_t eid = -1;
    if (!PL(eid_addr) || !rr_read(eid_addr, &eid, sizeof(eid)) || eid <= 0) return;

    uint64_t hp_addr = resolve_int_val_addr(rr_u64(bdata + RR_OFF_PARTY_DATA_HEALTH));
    int32_t hp = -1;
    if (PL(hp_addr)) {
        int32_t v = -1;
        if (rr_read(hp_addr, &v, sizeof(v)) && v >= 0 && v <= 10000) hp = v;
    }
    uint64_t armor_addr = resolve_int_val_addr(rr_u64(bdata + RR_OFF_PARTY_DATA_ARMOR));
    int32_t ar = -1;
    if (PL(armor_addr)) {
        int32_t v = -1;
        if (rr_read(armor_addr, &v, sizeof(v)) && v >= 0 && v <= 10000) ar = v;
    }
    uint64_t hide_addr = resolve_int_val_addr(rr_u64(bdata + RR_OFF_PARTY_DATA_HIDE_ID));
    int32_t hid = -1;
    if (PL(hide_addr)) {
        int32_t v = -1;
        if (rr_read(hide_addr, &v, sizeof(v)) && v >= -1 && v < 10000000) hid = v;
    }
    if (!PL(hp_addr) && !PL(armor_addr) && !PL(hide_addr)) return;

    for (int i = 0; i < *count; ++i) {
        if (out[i].entity_id == eid) {
            if (!PL(out[i].hp_val_addr) && PL(hp_addr)) { out[i].hp_val_addr = hp_addr; out[i].hp = hp; }
            if (!PL(out[i].armor_val_addr) && PL(armor_addr)) { out[i].armor_val_addr = armor_addr; out[i].armor = ar; }
            if (!PL(out[i].hide_val_addr) && PL(hide_addr)) { out[i].hide_val_addr = hide_addr; out[i].hide_object_id = hid; }
            return;
        }
    }
    if (*count >= MAX_PARTY_HP) return;
    out[(*count)++] = (PARTY_HP_ENTRY){ eid, hp_addr, armor_addr, hide_addr, hp, ar, hid, 0, 0, {0}, {0} };
}

static void record_party_member_model(uint64_t pm, PARTY_HP_ENTRY* out, int* count) {
    if (!PL(pm) || !u_is(pm, "PartyMemberModel")) return;
    int prev = *count;
    uint64_t bdata = rr_u64(pm + RR_OFF_PARTY_MEMBER_BATTLE_DATA);
    if (PL(bdata)) record_battle_party_member_data(bdata, out, count);
    uint64_t info = rr_u64(pm + RR_OFF_PARTY_MEMBER_INFO);
    if (PL(info) && u_is(info, "PartyMemberBattleDataModel")) {
        uint64_t bdata2 = rr_u64(info + RR_OFF_PARTY_BATTLE_INFO_DATA);
        if (PL(bdata2) && bdata2 != bdata) record_battle_party_member_data(bdata2, out, count);
    }
    int32_t eid = -1;
    uint64_t eid_src = PL(bdata) ? bdata : 0;
    if (!PL(eid_src) && PL(info) && u_is(info, "PartyMemberBattleDataModel"))
        eid_src = rr_u64(info + RR_OFF_PARTY_BATTLE_INFO_DATA);
    if (PL(eid_src)) {
        uint64_t eid_addr = resolve_int_val_addr(rr_u64(eid_src + RR_OFF_PARTY_DATA_ENTITY_ID));
        if (PL(eid_addr)) rr_read(eid_addr, &eid, sizeof(eid));
    }
    uint64_t pdata = rr_u64(pm + 0x10u); /* PartyMemberModel._partyMemberData */
    if (eid > 0 && PL(pdata)) {
        char pname[RR_NAME_MAX] = {0}, pclan[32] = {0};
        int64_t ppid = 0;
        uint64_t pid_addr = resolve_long_val_addr(rr_u64(pdata + 0x20u)); /* PartyMemberData.PublicId */
        if (PL(pid_addr)) {
            int64_t v = 0;
            if (rr_read(pid_addr, &v, sizeof(v)) && v > 0) ppid = v;
        }
        uint64_t nick_addr = resolve_ref_val_addr(rr_u64(pdata + 0x28u)); /* PartyMemberData.Nickname */
        uint64_t nick_str = PL(nick_addr) ? rr_u64(nick_addr) : 0;
        if (PL(nick_str)) u_string(nick_str, pname, sizeof(pname));
        uint64_t clan_addr = resolve_ref_val_addr(rr_u64(pdata + 0x30u)); /* PartyMemberData.ClanTag */
        uint64_t clan_str = PL(clan_addr) ? rr_u64(clan_addr) : 0;
        if (PL(clan_str)) u_string(clan_str, pclan, sizeof(pclan));
        if (pname[0] || pclan[0] || ppid > 0) {
            for (int i = 0; i < *count; ++i) {
                if (out[i].entity_id != eid) continue;
                if (ppid > 0 && out[i].public_id <= 0) out[i].public_id = ppid;
                if (pname[0] && !out[i].name[0]) snprintf(out[i].name, sizeof(out[i].name), "%s", pname);
                if (pclan[0] && !out[i].clan_tag[0]) snprintf(out[i].clan_tag, sizeof(out[i].clan_tag), "%s", pclan);
            }
        }
    }
    (void)prev;
}

static void scan_party_member_dict(uint64_t dict, PARTY_HP_ENTRY* out, int* count) {
    int n = 0, stride = 0; uint64_t entries = 0;
    if (!u_dict(dict, &n, &entries, &stride) || n <= 0 || n > 64) return;
    int voff = u_dict_value_offset(dict, "PartyMemberModel", 16);
    int estride = 0x18;
    if (voff < 0) voff = 0x10;
    else if (voff >= 0x18) estride = voff + 8;
    for (int i = 0; i < n && *count < MAX_PARTY_HP; ++i) {
        uint64_t e = entries + (uint64_t)i * (uint64_t)estride;
        int32_t hcode = -1;
        if (!rr_read(e, &hcode, sizeof(hcode)) || hcode < 0) continue;
        uint64_t pm = rr_u64(e + (uint32_t)voff);
        if (PL(pm)) record_party_member_model(pm, out, count);
    }
}

static void cache_party_health(void) {
    uint64_t world = g_world;
    if (!PL(world)) return;

    PARTY_HP_ENTRY next[MAX_PARTY_HP];
    int next_n = 0;

    uint64_t gm = g_global_model;
    if (!u_is(gm, "GlobalModel") && PL(g_battle)) {
        uint64_t cand = rr_u64(g_battle + RR_OFF_BATTLE_ENTITIES_GLOBAL);
        if (u_is(cand, "GlobalModel")) gm = cand;
    }
    if (!u_is(gm, "GlobalModel") && PL(g_views_updater)) {
        uint64_t cand = rr_u64(g_views_updater + RR_OFF_VIEWS_GLOBAL);
        if (u_is(cand, "GlobalModel")) gm = cand;
    }
    if (u_is(gm, "GlobalModel")) {
        uint64_t party_model = rr_u64(gm + RR_OFF_GLOBAL_PARTY);
        if (u_is(party_model, "PartyModel")) {
            scan_party_member_dict(rr_u64(party_model + RR_OFF_PARTY_ACTUAL_MEMBERS), next, &next_n);
            scan_party_member_dict(rr_u64(party_model + RR_OFF_PARTY_SLOT_MEMBERS), next, &next_n);
        }
    }

    uint64_t bm = g_battle_model;
    if (!PL(bm) && PL(g_views_updater)) {
        uint64_t cand = rr_u64(g_views_updater + RR_OFF_VIEWS_MODEL);
        if (u_is(cand, "BattleModel")) bm = cand;
    }
    if (u_is(bm, "BattleModel")) {
        uint64_t dms = rr_u64(bm + RR_OFF_BATTLE_DATA_MODELS);
        uint64_t pmodel = PL(dms) ? rr_u64(dms + RR_OFF_DATA_MODELS_PARTY) : 0;
        uint64_t pdata = PL(pmodel) ? rr_u64(pmodel + RR_OFF_DATA_MODEL_DATA) : 0;
        if (u_is(pdata, "PlayerPartyData")) {
            uint64_t members = rr_u64(pdata + RR_OFF_PLAYER_PARTY_MEMBERS);
            uint64_t items_list = PL(members) ? rr_u64(members + RR_OFF_REF_MAP_ITEMS) : 0;
            uint64_t item_arr = 0;
            int mcnt = PL(items_list) ? u_list(items_list, &item_arr) : 0;
            for (int i = 0; i < mcnt && i < 64 && next_n < MAX_PARTY_HP; ++i) {
                uint64_t bdata = rr_u64(item_arr + (uint64_t)i * 8u);
                if (PL(bdata)) record_battle_party_member_data(bdata, next, &next_n);
            }
        }
    }

    if (world != g_world) return;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    if (next_n > 0) memcpy(g_party_hp, next, sizeof(PARTY_HP_ENTRY) * (size_t)next_n);
    g_nparty_hp = next_n;
    g_party_hp_world = world;
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
}

static void lookup_party_health(const PARTY_HP_ENTRY* party, int nparty, int32_t entity_id,
                                int32_t* out_hp, int32_t* out_armor) {
    if (out_hp) *out_hp = -1;
    if (out_armor) *out_armor = -1;
    if (!party || nparty <= 0 || entity_id <= 0) return;
    for (int i = 0; i < nparty; ++i) {
        if (party[i].entity_id != entity_id) continue;
        if (out_hp) {
            int32_t hp = party[i].hp;
            if (PL(party[i].hp_val_addr)) {
                int32_t v = -1;
                if (rr_read(party[i].hp_val_addr, &v, sizeof(v)) && v >= 0 && v <= 10000) hp = v;
            }
            *out_hp = hp;
        }
        if (out_armor) {
            int32_t ar = party[i].armor;
            if (PL(party[i].armor_val_addr)) {
                int32_t v = -1;
                if (rr_read(party[i].armor_val_addr, &v, sizeof(v)) && v >= 0 && v <= 10000) ar = v;
            }
            *out_armor = ar;
        }
        return;
    }
}

static int ci_has(const char* hay, const char* needle) {
    if (!hay || !needle || !needle[0]) return 0;
    for (const char* p = hay; *p; ++p) {
        const char* a = p;
        const char* b = needle;
        while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
            ++a; ++b;
        }
        if (!*b) return 1;
    }
    return 0;
}

typedef struct { uint64_t obj; int max_hp; } HP_MAX_SLOT;
static int track_max_health(uint64_t obj, int cur_hp, int known_max) {
    static HP_MAX_SLOT slots[RR_MAX_PLAYERS];
    static uint64_t hp_world = 0;
    static int next_evict = 0;
    if (hp_world != g_world) {
        memset(slots, 0, sizeof(slots));
        hp_world = g_world;
        next_evict = 0;
    }
    if (cur_hp < 0) return -1;
    int base_max = (known_max >= 10 && known_max <= 10000) ? known_max : 100;
    if (cur_hp > base_max) base_max = cur_hp;
    for (int i = 0; i < RR_MAX_PLAYERS; ++i) {
        if (slots[i].obj == obj) {
            if (base_max > slots[i].max_hp) slots[i].max_hp = base_max;
            if (slots[i].max_hp < 10) slots[i].max_hp = 100;
            return slots[i].max_hp;
        }
    }
    slots[next_evict] = (HP_MAX_SLOT){ obj, base_max };
    next_evict = (next_evict + 1) % RR_MAX_PLAYERS;
    return base_max;
}

static void fill_entry(ENT_CACHE* c, uint64_t p) {
    memset(c, 0, sizeof(*c));
    c->obj = p;
    c->armor = -1;
    c->crouch = -1;
    c->cfg_max_health = -1;
    c->vehicle_id = -1;
    c->local = PL(rr_u64(p + RR_OFF_CHAR_PBM));

    uint8_t head[0x60];
    if (!rr_read(p, head, sizeof(head))) { c->obj = 0; return; }
    /* Recheck the class pointer before using a cached object. Freed objects
     * can retain readable bytes until the allocator reuses their storage.
     */
    {
        uint64_t klass = 0;
        memcpy(&klass, head, 8);
        if (klass != g_k_char) { c->obj = 0; return; }
    }
    memcpy(&c->id, head + RR_OFF_CHAR_ID, 4);
    memcpy(&c->tr, head + RR_OFF_CHAR_TRANSFORM, 8);
    /* SkeletonModel is at +0x138, outside the 0x60-byte header read. */
    c->skel = rr_u64(p + RR_OFF_CHAR_SKELETON);
    {
        uint64_t nick_addr = resolve_ref_val_addr(rr_u64(p + RR_OFF_CHAR_NICKNAME));
        uint64_t nick_str = PL(nick_addr) ? rr_u64(nick_addr) : 0;
        if (PL(nick_str)) u_string(nick_str, c->name, sizeof(c->name));
    }
    if (!c->local || br_get()->show_self) {
        HIDE_OBJECT hidden;
        if(hidden_object_find(p,&hidden)) {
            c->hidden_in_object=1;c->hidden_pos=hidden.pos;c->hidden_anchor=hidden.anchor;
        }
    }
    if (!PL(c->tr) && !c->hidden_in_object) { c->obj = 0; return; }

    uint64_t data = rr_u64(p + RR_OFF_CHAR_DATA);
    if (PL(data)) {
        uint64_t common = rr_u64(data + RR_OFF_DATA_COMMON);
        uint64_t priv = rr_u64(data + RR_OFF_DATA_PRIVATE);
        uint64_t pub = rr_u64(data + RR_OFF_DATA_PUBLIC);
        if (PL(common)) {
            uint64_t ref = rr_u64(common + RR_OFF_COMMON_ROLE);
            uint64_t desc = PL(ref) ? rr_u64(ref + RR_OFF_REF_VALUE) : 0;
            uint64_t str = PL(desc) ? rr_u64(desc + RR_OFF_DESC_NAME) : 0;
            if (PL(str)) u_string(str, c->role, sizeof(c->role));
            c->role[sizeof(c->role) - 1] = 0;
            /* Require a replicated role to reject templates and unspawned objects
             * that would otherwise appear as stationary markers.
             */
            if (!c->role[0]) { c->obj = 0; return; }
            /* The item in hands is replicated for remote characters. */
            ref = rr_u64(common + RR_OFF_COMMON_ITEM_IN_HANDS);
            desc = PL(ref) ? rr_u64(ref + RR_OFF_REF_VALUE) : 0;
            str = PL(desc) ? rr_u64(desc + RR_OFF_DESC_NAME) : 0;
            if (PL(str)) u_string(str, c->weapon, sizeof(c->weapon));
            c->common_dead_val_addr = resolve_bool_val_addr(rr_u64(common + RR_OFF_COMMON_ISDEAD));
        }
        if (PL(pub)) {
            uint64_t bd = rr_u64(pub + RR_OFF_PUBLIC_ARMOR);
            if (PL(bd)) { uint8_t b = 0; if (rr_read(bd + RR_OFF_PRIM_VALUE, &b, 1)) c->armor = b; }
            if (!c->name[0]) {
                uint64_t nick_addr = resolve_ref_val_addr(rr_u64(pub + RR_OFF_PUBLIC_NICKNAME));
                uint64_t nick_str = PL(nick_addr) ? rr_u64(nick_addr) : 0;
                if (PL(nick_str)) u_string(nick_str, c->name, sizeof(c->name));
            }
        }
        if (u_is(priv, "BattleCharacterPrivateData")) {
            uint64_t hobj = rr_u64(priv + RR_OFF_PRIVATE_HEALTH);
            c->health_val_addr = resolve_int_val_addr(hobj);
        }
    }
    uint64_t cfg_obj = rr_u64(p + RR_OFF_CHAR_CONFIG);
    if (PL(cfg_obj) && u_is(cfg_obj, "BattleCharacterConfig")) {
        int32_t mhp = rr_i32(cfg_obj + RR_OFF_CHAR_CONFIG_MAX_HEALTH);
        if (mhp >= 10 && mhp <= 10000) c->cfg_max_health = mhp;
    }
    c->health_model = resolve_health_model(p, c->local != 0);
    if (PL(c->health_model)) {
        c->hm_val_addr = resolve_int_val_addr(rr_u64(c->health_model + RR_OFF_HEALTH_VALUE));
        c->hm_dead_addr = resolve_bool_val_addr(rr_u64(c->health_model + RR_OFF_HEALTH_DEAD));
    }
    c->dead_val_addr = resolve_bool_val_addr(rr_u64(p + RR_OFF_CHAR_ISDEAD));
    c->knockout_val_addr = 0;
    {
        uint64_t st = rr_u64(p + RR_OFF_CHAR_STATE);
        if (PL(st) && u_is(st, "BattleCharacterStateModel")) {
            uint64_t ko = rr_u64(st + 0x30);
            if (PL(ko) && u_is(ko, "KnockoutModel")) {
                c->knockout_val_addr = resolve_ref_val_addr(rr_u64(ko + 0x18));
            }
        }
    }
    c->stance_val_addr = 0;
    uint64_t wm = rr_u64(p + RR_OFF_CHAR_WEAPON);
    if (!c->weapon[0] && PL(wm)) {
        uint64_t eq = rr_u64(wm + RR_OFF_WEAPON_ITEM);
        uint64_t ref = PL(eq) ? rr_u64(eq + RR_OFF_WEAPON_ITEM) : 0;
        uint64_t desc = PL(ref) ? rr_u64(ref + RR_OFF_REF_VALUE) : 0;
        uint64_t str = PL(desc) ? rr_u64(desc + RR_OFF_DESC_NAME) : 0;
        if (PL(str)) u_string(str, c->weapon, sizeof(c->weapon));
        c->weapon[sizeof(c->weapon) - 1] = 0;
    }
    /* seated in a vehicle: InVehicleModel._entityId is -1 when on foot */
    uint64_t iv = rr_u64(p + RR_OFF_CHAR_INVEH);
    if (PL(iv)) {
        uint64_t eid = rr_u64(iv + RR_OFF_INVEH_ID);
        int v = -1;
        if (PL(eid)) {
            c->inveh_id_addr = eid + 0x18;
            if (!rr_read(eid + 0x18, &v, sizeof(v))) v = -1;
        }
        c->inveh = (v >= 0) ? 1 : 0;
        c->vehicle_id = v;
        if (c->inveh) {
            uint64_t vt = rr_u64(iv + RR_OFF_INVEH_TYPE);
            uint64_t d = PL(vt) ? rr_u64(vt + 0x18) : 0;
            uint64_t s = PL(d) ? rr_u64(d + 0x10) : 0;
            if (PL(s)) u_string(s, c->veh, sizeof(c->veh));
        }
    }
    uint64_t cr = rr_u64(p + RR_OFF_CHAR_CROUCH);
    if (PL(cr)) {
        uint64_t bd = rr_u64(cr + RR_OFF_CROUCH_BOOL);
        if (PL(bd)) { uint8_t b = 0; if (rr_read(bd + RR_OFF_PRIM_VALUE, &b, 1)) c->crouch = b; }
    }
}

typedef struct { uint64_t lo, hi; volatile LONG count; } SCAN_CTX;
static volatile LONG g_scan_idx;   /* shared across regions in one pass */

#define RR_MAX_REGIONS 32768
#define RR_MAX_HEAP 512
typedef struct { uint64_t base, size; } RR_HEAP;
typedef struct { uint64_t world, battle; int nregions; RR_HEAP regions[RR_MAX_REGIONS]; } BATTLE_SCAN;
static volatile LONG g_battle_scan_busy = 0;
void game_scene_debug(uint64_t* battle, uint64_t* updater, int* scanning) {
    if (battle) *battle=g_battle;
    if (updater) *updater=g_views_updater;
    if (scanning) *scanning=(int)InterlockedCompareExchange(&g_battle_scan_busy,0,0);
}
static char g_dbg[160] = "?";
static RR_HEAP g_regions[RR_MAX_REGIONS];
static int     g_nregions;
static RR_HEAP g_heap[RR_MAX_HEAP];
static int     g_nheap;
static RR_HEAP g_inst_regions[16];   /* regions that produced instances */
static int     g_ninst_regions;

static DWORD WINAPI char_scan_thread(LPVOID param) {
    SCAN_CTX* s = (SCAN_CTX*)param;
    static __declspec(thread) uint8_t buf[0x10000];
    for (uint64_t a = s->lo; a < s->hi; a += sizeof(buf)) {
        size_t n = (size_t)((s->hi - a) < sizeof(buf) ? (s->hi - a) : sizeof(buf));
        if (!rr_read(a, buf, n)) continue;
        for (size_t i = 0; i + 8 <= n; i += 8) {
            uint64_t v;
            memcpy(&v, buf + i, 8);
            if (v != g_k_char) continue;
            uint64_t p = a + i;
            if (!PL(rr_u64(p))) continue;
            LONG idx = InterlockedIncrement(&g_scan_idx) - 1;   /* shared across regions */
            if (idx < RR_MAX_PLAYERS) fill_entry(&g_stage[idx], p);
        }
    }
    return 0;
}

static int scan_window(uint64_t lo, uint64_t hi) {
    if (lo >= hi) return 0;
    LONG before = g_scan_idx;          /* the shared counter is the tally */
    SCAN_CTX s[SCAN_THREADS];
    HANDLE th[SCAN_THREADS];
    uint64_t span = (hi - lo) / SCAN_THREADS;
    if (span < 0x10000) span = 0x10000;
    for (int i = 0; i < SCAN_THREADS; i++) {
        s[i].lo = lo + span * (uint64_t)i;
        s[i].hi = (i == SCAN_THREADS - 1) ? hi : lo + span * (uint64_t)(i + 1);
        s[i].count = 0;
        th[i] = CreateThread(NULL, 0, char_scan_thread, &s[i], 0, NULL);
    }
    WaitForMultipleObjects(SCAN_THREADS, th, TRUE, INFINITE);
    for (int i = 0; i < SCAN_THREADS; i++) CloseHandle(th[i]);
    return (int)(g_scan_idx - before);
}

static int cache_from_world(void);
static uint64_t find_world_instance(void);
static uint64_t resolve_world_class(void);
static uint64_t resolve_camera_class(const char* name);
static DWORD WINAPI battle_scan_worker(LPVOID p);
static void cache_vehicles(void);
static void cache_loot(int kind);
static int views_updater_valid(uint64_t updater, uint64_t battle);

static int instance_scan(uint64_t lo, uint64_t hi) {
    if (!g_k_char) return 0;
    if (PL(g_world)) {
        int wc = cache_from_world();
        if (wc >= 0) return wc;
        if (wc == -2) {
            /* An incomplete read is not proof that the world was destroyed. */
            if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
            int count = g_ncache;
            if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
            return count;
        }
        /* A recycled world pointer must never turn into a heap-wide roster. */
        g_world = 0;
        reset_world_scene_caches();
        return 0;
    }
    if (g_k_world) return 0; /* wait for the current world's roster */
    /* Authoritative path: the game's own roster dictionary. Object scanning is
     * only the fallback - it also finds pre-allocated, not-spawned characters,
     * which show up as markers on people who are not in the world. */
    g_scan_idx = 0;
    memset(g_stage, 0, sizeof(g_stage));
    int total = 0;
    if (g_nregions > 0) {
        for (int i = 0; i < g_nregions; i++)
            total += scan_window(g_regions[i].base, g_regions[i].base + g_regions[i].size);
    } else {
        total = scan_window(lo, hi);
    }

    int limit = (total < RR_MAX_PLAYERS) ? total : RR_MAX_PLAYERS;
    int n = 0;
    for (int i = 0; i < limit; i++) {
        if (!g_stage[i].obj) continue;
        if (n != i) g_stage[n] = g_stage[i];
        n++;
    }
    g_stage_n = n;

    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    memcpy(g_cache, g_stage, sizeof(ENT_CACHE) * (size_t)n);
    g_ncache = n;
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);

    if (n) g_anchor = g_cache[0].obj;
    return n;
}

static uint64_t find_camera_scan(void);
static void cache_roster_identity(ENT_CACHE* stage, int count);
static void cache_mesh_views(ENT_CACHE* stage, int count);

static volatile LONG g_cam_stop = 0;
static HANDLE g_cam_thread = NULL;

void rr_game_stop(void) {
    InterlockedExchange(&g_cam_stop, 1);
    HANDLE h = (HANDLE)InterlockedExchangePointer((volatile PVOID*)&g_cam_thread, NULL);
    if (h) {
        WaitForSingleObject(h, 2000);
        CloseHandle(h);
    }
}

/* Refresh the roster on a worker thread so long scans do not block
 * position sampling.
 */
static DWORD WINAPI scan_worker(LPVOID p) {
    (void)p;
    /* Run below normal so the game's render and audio threads are not starved. */
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    /* High-resolution timer for precise 240Hz pacing (4ms per tick).
     * CREATE_WAITABLE_TIMER_HIGH_RESOLUTION avoids the 15ms Windows timer floor. */
    HANDLE g_pace_timer = CreateWaitableTimerExW(NULL, NULL,
        0x00000002 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
    if (!g_pace_timer)
        g_pace_timer = CreateWaitableTimerW(NULL, TRUE, NULL);
    DWORD last_full = GetTickCount();
    DWORD last_camera_scan = GetTickCount() - 5000;
    DWORD last_battle_scan = GetTickCount() - 30000;
    DWORD last_world_scan = GetTickCount() - 8000;
    DWORD last_loot_scan = GetTickCount() - 2000;
    DWORD last_markers_scan = GetTickCount() - 2000;
    DWORD last_hide_scan = GetTickCount() - 10000;
    DWORD last_entry_scan = GetTickCount() - 8000;
    DWORD last_entry_success = 0;
    DWORD entry_backoff_until = 0;
    DWORD last_world_class_scan = GetTickCount() - 4000;
    DWORD last_cam_class_scan = GetTickCount() - 5000;
    int entry_seen = 0;
    for (;;) {
        if (InterlockedCompareExchange(&g_cam_stop, 0, 0)) break;
        /* The live world dictionary is cheap to read. Refresh it promptly so
         * characters entering replication range don't wait four seconds to
         * appear; keep the slower interval only before initial discovery. */
        /* 60 Hz is enough for pose/roster refresh. The old 250 Hz fast path
         * spawned two threads and re-walked heap regions four times per frame. */
        {
            LONGLONG wait_100ns = (PL(g_world) && g_ncache > 0) ? -166666LL
                                : ((entry_seen && g_k_char) ? -4000000LL : -15000000LL);
            if (g_pace_timer) {
                LARGE_INTEGER due; due.QuadPart = wait_100ns;
                SetWaitableTimer(g_pace_timer, &due, 0, NULL, NULL, FALSE);
                WaitForSingleObject(g_pace_timer, 24);
            } else {
                Sleep((PL(g_world) && g_ncache > 0) ? 16 : ((entry_seen && g_k_char) ? 400 : 1500));
            }
        }
        DWORD now = GetTickCount();
        int full = (now - last_full >= 40000) || (g_ncache == 0 && now - last_full >= 4000);

        DWORD entry_iv = (!PL(g_world) || g_ncache == 0) ? 400 : 100;
        if (now >= entry_backoff_until && now - last_entry_scan >= entry_iv) {
            ENTRY_ROOTS roots;
            DWORD t_entry = now;
            last_entry_scan = now;
            if (entry_roots(&roots)) {
                entry_backoff_until = 0;
                last_entry_success = now;
                entry_seen = 1;
                if (roots.world != g_world) {
                    reset_world_scene_caches();
                    g_world = roots.world;
                    g_k_world = u_klass(roots.world);
                    last_battle_scan = now - 30000;
                    last_camera_scan = now - 5000;
                    full = 1;
                }
                InterlockedExchange64((volatile LONG64*)&g_battle, (LONG64)roots.battle);
                InterlockedExchange64((volatile LONG64*)&g_battle_model, (LONG64)roots.battle_model);
                if (PL(roots.global_model))
                    InterlockedExchange64((volatile LONG64*)&g_global_model, (LONG64)roots.global_model);
                if (PL(roots.game))
                    InterlockedExchange64((volatile LONG64*)&g_game, (LONG64)roots.game);
                if (roots.camera) g_cam_obj = roots.camera;
            } else {
                DWORD elapsed = GetTickCount() - t_entry;
                if (elapsed > 250) entry_backoff_until = GetTickCount() + 10000;
            }
        }

        /* Re-validate the classes after a scene change or early startup; cheap when they hold. */
        if (!g_k_char || !class_named(g_k_char, "BattleCharacterModel")) {
            g_k_char = 0;
            if (g_module) {
                uint64_t tk = rr_u64(g_module + RR_TI_BATTLECHARACTERMODEL);
                if (PL(tk) && class_named(tk, "BattleCharacterModel")) g_k_char = tk;
            }
            if (!g_k_char) {
                find_heap_regions();
                g_k_char = resolve_class("BattleCharacterModel");
            }
            full = 1;
        }
        if (!g_k_cam || !class_named(g_k_cam, "BattleCameraModel")) {
            g_k_cam = 0;
            if (g_module) {
                uint64_t tk = rr_u64(g_module + RR_TI_BATTLECAMERAMODEL);
                if (PL(tk) && class_named(tk, "BattleCameraModel")) g_k_cam = tk;
            }
            if (!g_k_cam && (PL(g_world) || g_ncache > 0) && now - last_cam_class_scan >= 5000) {
                last_cam_class_scan = now;
                if (!g_nregions) find_heap_regions();
                g_k_cam = resolve_camera_class("BattleCameraModel");
            }
        }
        if (!g_k_world || !class_named(g_k_world, "WorldEntitiesModel")) {
            g_k_world = 0;
            if (g_module) {
                uint64_t tk = rr_u64(g_module + RR_TI_WORLDENTITIESMODEL);
                if (PL(tk) && class_named(tk, "WorldEntitiesModel")) g_k_world = tk;
            }
            if (!g_k_world && now - last_world_class_scan >= 4000) {
                last_world_class_scan = now;
                find_heap_regions();
                g_k_world = resolve_world_class();
                if (g_k_world) full = 1;
            }
        }

        /* World objects are recycled during scene changes. Stop publishing the
         * old roster and locate the new one before reading characters again. */
        uint64_t world_class = 0;
        int world_invalid = !PL(g_world);
        if (!world_invalid && rr_read(g_world, &world_class, sizeof(world_class)))
            world_invalid = world_class != g_k_world;
        if (g_k_world && world_invalid) {
            uint64_t was = g_world;
            ENTRY_ROOTS roots;
            if (entry_roots(&roots) && roots.world != was) {
                last_entry_scan = now;
                last_entry_success = now;
                entry_seen = 1;
                reset_world_scene_caches();
                g_world = roots.world;
                g_k_world = u_klass(roots.world);
                InterlockedExchange64((volatile LONG64*)&g_battle, (LONG64)roots.battle);
                InterlockedExchange64((volatile LONG64*)&g_battle_model, (LONG64)roots.battle_model);
                if (PL(roots.global_model))
                    InterlockedExchange64((volatile LONG64*)&g_global_model, (LONG64)roots.global_model);
                if (PL(roots.game))
                    InterlockedExchange64((volatile LONG64*)&g_game, (LONG64)roots.game);
                if (roots.camera) g_cam_obj = roots.camera;
                last_battle_scan = now - 30000;
                last_camera_scan = now - 5000;
                last_full = GetTickCount();
                full = 1;
            } else {
                reset_world_scene_caches();
                g_world = 0;
                if (PL(was)) g_saved_world = was;
                last_battle_scan = now - 30000;
                last_camera_scan = now - 5000;
                if (now - last_world_scan >= 2000) {
                    last_world_scan = now;
                    find_heap_regions();
                    g_world = find_world_instance();
                    last_full = GetTickCount();
                }
                full = PL(g_world) ? 1 : 0;
            }
        }

        if (full) {
            last_full = now;
            find_heap_regions();                 /* VAD walk + all regions */
            instance_scan(0, 0);
        } else if (g_ninst_regions > 0) {
            /* Fast path: only the regions that held instances last time. */
            g_scan_idx = 0;
            memset(g_stage, 0, sizeof(g_stage));
            int total = 0;
            for (int i = 0; i < g_ninst_regions; i++)
                total += scan_window(g_inst_regions[i].base,
                                     g_inst_regions[i].base + g_inst_regions[i].size);
            int limit = (total < RR_MAX_PLAYERS) ? total : RR_MAX_PLAYERS;
            int n = 0;
            for (int i = 0; i < limit; i++) {
                if (!g_stage[i].obj) continue;
                if (n != i) g_stage[n] = g_stage[i];
                n++;
            }
            if (n > 0) {
                cache_roster_identity(g_stage, n);
                cache_mesh_views(g_stage, n);
            }
            if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
            memcpy(g_cache, g_stage, sizeof(ENT_CACHE) * (size_t)n);
            g_ncache = n;
            if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
        } else {
            if (now - last_full >= 1500) {
                last_full = now;
                find_heap_regions();
            }
            instance_scan(0, 0);
        }
        now = GetTickCount();
        if (PL(g_world) && (g_hide_world != g_world || now - last_hide_scan >= 200)) {
            last_hide_scan = now;
            cache_hide_objects();
            cache_party_health();
        }
        if (!g_ncache && g_k_world && now - last_world_scan >= 2000 &&
            (!entry_seen || now - last_entry_success >= 2500)) {
            last_world_scan = now;
            find_heap_regions();
            uint64_t current = find_world_instance();
            if (PL(current) && current != g_world) {
                reset_world_scene_caches();
                g_world = current;
                instance_scan(0, 0);
                last_battle_scan = GetTickCount() - 30000;
                last_camera_scan = GetTickCount() - 5000;
            }
        }
        int scan_vehicles = br_get()->vehicle_chams || br_get()->show_vehicle_markers;
#ifdef RR_PORT_DIAGNOSTICS
        scan_vehicles |= br_get()->show_vehicles;
#endif
        if (scan_vehicles) cache_vehicles();
        if ((br_get()->show_loot || br_get()->show_loot_nodes) && now - last_loot_scan >= 2000) {
            last_loot_scan = now;
            if (br_get()->show_loot) cache_loot(1);
            if (br_get()->show_loot_nodes) cache_loot(2);
        }

        if ((br_get()->show_containers || br_get()->show_doors || br_get()->show_dropped_loot || br_get()->show_vehicle_loot) && now - last_markers_scan >= 2000) {
            last_markers_scan = now;
            cache_world_markers();
        }

        if (br_get()->instant_loot) {
            reveal_discover_worker(now);
            rr_instant_loot_tick(1);
        }
        rr_sky_tick();
        {
            static volatile LONG s_cam_started = 0;
            if (!InterlockedCompareExchange(&g_cam_stop, 0, 0) &&
                InterlockedCompareExchange(&s_cam_started, 1, 0) == 0) {
                extern DWORD WINAPI rr_camera_tick_thread(LPVOID param);
                HANDLE cth = CreateThread(NULL, 0, rr_camera_tick_thread, NULL, 0, NULL);
                if (cth) g_cam_thread = cth;
                else InterlockedExchange(&s_cam_started, 0);
            }
        }

        /* Resolve the scene's slot table on the background worker, once per
         * world. Validate the world link whenever the cached object is used. */
        now = GetTickCount();
        if (PL(g_views_updater) && PL(g_battle) && !views_updater_valid(g_views_updater, g_battle)) {
            InterlockedExchange64((volatile LONG64*)&g_views_updater, 0);
            last_battle_scan = now - 30000;
        }
        if (PL(g_aim_updater) && (rr_u64(g_aim_updater + RR_OFF_AIM_BATTLE) != g_battle ||
            !class_named(rr_u64(g_aim_updater), "BattleAimTargetUpdater")))
            InterlockedExchange64((volatile LONG64*)&g_aim_updater, 0);
        if (PL(g_world) && (!PL(g_battle) || rr_u64(g_battle + RR_OFF_BATTLE_WORLD) != g_world ||
            !PL(g_views_updater) || !PL(g_aim_updater)) &&
            now - last_battle_scan >= 3000 &&
            InterlockedCompareExchange(&g_battle_scan_busy, 1, 0) == 0) {
            last_battle_scan = now;
            BATTLE_SCAN* scan = (BATTLE_SCAN*)malloc(sizeof(*scan));
            if (scan) {
                scan->world = g_world; scan->battle = g_battle; scan->nregions = g_nregions;
                memcpy(scan->regions, g_regions, sizeof(RR_HEAP) * (size_t)g_nregions);
                HANDLE thread = CreateThread(NULL, 0, battle_scan_worker, scan, 0, NULL);
                if (thread) CloseHandle(thread);
                else { free(scan); InterlockedExchange(&g_battle_scan_busy, 0); }
            } else InterlockedExchange(&g_battle_scan_busy, 0);
        }

        /* The active battle model owns the actual camera; a proximity scan can
         * otherwise select a dormant camera that happens to be nearby. */
        if (PL(g_views_updater) && PL(g_battle) &&
            views_updater_valid(g_views_updater, g_battle) && rr_u64(g_battle + RR_OFF_BATTLE_WORLD) == g_world) {
            uint64_t model = rr_u64(g_views_updater + RR_OFF_VIEWS_MODEL);
            uint64_t timing = rr_u64(model + 0x38);
            if (u_is(timing, "TimeModel")) {
                InterlockedExchange64(&g_time_model, (LONG64)timing);
                InterlockedExchange64(&g_time_world, (LONG64)g_world);
            }
            uint64_t scene_camera = rr_u64(model + RR_OFF_BATTLE_CAMERA);
            if (camera_validate(scene_camera)) g_cam_obj = scene_camera;
        } else if (PL(g_battle_model)) {
            uint64_t scene_camera = rr_u64(g_battle_model + RR_OFF_BATTLE_CAMERA);
            if (camera_validate(scene_camera)) g_cam_obj = scene_camera;
        }
        int camera_state = camera_near_local(g_cam_obj);
        now = GetTickCount();
        if (g_ncache && camera_state == 0 && now - last_camera_scan >= 5000) {
            last_camera_scan = now;
            find_heap_regions(); /* scene changes can allocate new regions */
            uint64_t found_cam = find_camera_scan();
            if (found_cam) g_cam_obj = found_cam;
            camera_state = camera_near_local(g_cam_obj);
            if (camera_state == 1) runtime_save();
        }
        char msg[96];
        snprintf(msg, sizeof(msg), "characters=%d camera=%s ex=%ld [%s]", g_ncache,
                 camera_state == 1 ? "model" : "local",
                 (long)InterlockedCompareExchange(&g_ex_count, 0, 0),
                 g_dbg);
        set_status("%s", msg);
    }
    if (g_pace_timer) CloseHandle(g_pace_timer);
    return 0;
}

DWORD WINAPI rr_camera_tick_thread(LPVOID param) {
    (void)param;
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    LARGE_INTEGER due;
    due.QuadPart = -30000LL; /* 3 ms (~333 Hz) */
    for (;;) {
        if (InterlockedCompareExchange(&g_cam_stop, 0, 0)) break;
        BR_Config* cfg = br_get();
        int active = cfg && (cfg->fov_changer_on || cfg->freecam_on);
        rr_fov_tick();
        rr_freecam_tick();
        if (InterlockedCompareExchange(&g_cam_stop, 0, 0)) break;
        if (!active) {
            Sleep(30);
            continue;
        }
        if (timer) {
            SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE);
            WaitForSingleObject(timer, 10);
        } else {
            Sleep(2);
        }
    }
    if (timer) CloseHandle(timer);
    return 0;
}

/* Camera scan. */

typedef struct { uint64_t lo, hi; volatile LONG found; uint64_t addr; } CAM_CTX;

static DWORD WINAPI cam_scan_thread(LPVOID param) {
    CAM_CTX* c = (CAM_CTX*)param;
    static __declspec(thread) uint8_t buf[0x10000];
    for (uint64_t a = c->lo; a < c->hi; a += sizeof(buf)) {
        if (InterlockedCompareExchange(&c->found, 0, 0)) return 0;
        size_t n = (size_t)((c->hi - a) < sizeof(buf) ? (c->hi - a) : sizeof(buf));
        if (!rr_read(a, buf, n)) continue;
        for (size_t i = 0; i + 8 <= n; i += 8) {
            uint64_t v;
            memcpy(&v, buf + i, 8);
            if (v != g_k_cam) continue;
            uint64_t p = a + i;
            if (camera_validate(p)) { c->addr = p; InterlockedExchange(&c->found, 1); return 0; }
        }
    }
    return 0;
}

static uint64_t find_camera_scan(void) {
    if (!g_k_cam) return 0;

    /* Use distance from the local player as a camera-selection heuristic to
     * reduce matches on dormant preview cameras.
     */
    float lp[3];
    int have_lp = 0;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    for (int i = 0; i < g_ncache; i++) {
        if (!g_cache[i].local) continue;
        if (rr_read(g_cache[i].tr + RR_OFF_CTM_X, lp, sizeof(lp))) have_lp = 1;
        break;
    }
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
    if (!have_lp) return 0;

    uint64_t best = 0;
    float best_d = 1e30f;
    const size_t buf_sz = 0x10000;
    uint8_t* buf = (uint8_t*)malloc(buf_sz);
    if (!buf) return 0;
    /* The live camera usually shares the active world's heap neighborhood.
     * Search it first; fall back to all regions when it is elsewhere. */
    for (int pass = 0; pass < 2; ++pass) {
      uint64_t radius = 512ULL << 20;
      uint64_t near_lo = g_world > radius ? g_world - radius : 0;
      uint64_t near_hi = g_world + radius;
      for (int r = 0; r < g_nregions; r++) {
        uint64_t lo = g_regions[r].base, hi = lo + g_regions[r].size;
        if (g_regions[r].size < 0x1000) continue;
        if (pass == 0 && PL(g_world)) {
            if (lo < near_lo) lo = near_lo;
            if (hi > near_hi) hi = near_hi;
            if (lo >= hi) continue;
        } else if (pass == 0) continue;
        for (uint64_t a = lo; a < hi; a += buf_sz) {
            size_t sz = (size_t)((hi - a) < buf_sz ? (hi - a) : buf_sz);
            if (!rr_read(a, buf, sz)) continue;
            for (size_t i = 0; i + 8 <= sz; i += 8) {
                uint64_t v;
                memcpy(&v, buf + i, 8);
                if (v != g_k_cam) continue;
                uint64_t c = a + i;
                if (!camera_validate(c)) continue;
                float cp[3];
                if (!rr_read(c + RR_OFF_CAM_POS, cp, sizeof(cp))) continue;
                float d;
                if (have_lp) {
                    float dx = cp[0] - lp[0], dy = cp[1] - lp[1], dz = cp[2] - lp[2];
                    d = sqrtf(dx * dx + dy * dy + dz * dz);
                } else {
                    d = 0.0f;              /* no local entity: first valid wins */
                }
                if (d < best_d) { best_d = d; best = c; }
            }
        }
      }
      if (best && best_d < 30.0f) break;
    }
    free(buf);
    if (best_d >= 30.0f) best = 0;
    if (best) snprintf(g_dbg, sizeof(g_dbg), "cam=%llX d=%.1f", (unsigned long long)best, best_d);
    return best;
}

/* World/dictionary. */
/* The authoritative roster is WorldEntitiesModel._battleCharacters (+0x18).
 * Scanning for character objects also finds the pre-allocated "not spawned"
 * set, which reads as markers on people who are not in the world. */

static int dict_looks_valid(uint64_t dict) {
    if (!PL(dict)) return 0;
    uint64_t k = u_klass(dict);
    if (!PL(k)) return 0;
    char nm[64];
    if (!u_class_name(k, nm, sizeof(nm))) return 0;
    return strstr(nm, "Dictionary") != NULL;
}

static int probe_world_class(uint64_t klass) {
    static uint8_t buf[0x10000];
    for (int r = 0; r < g_nregions; r++) {
        uint64_t lo = g_regions[r].base, hi = lo + g_regions[r].size;
        if (g_regions[r].size < 0x1000) continue;
        for (uint64_t a = lo; a < hi; a += sizeof(buf)) {
            size_t sz = (size_t)((hi - a) < sizeof(buf) ? (hi - a) : sizeof(buf));
            if (!rr_read(a, buf, sz)) continue;
            for (size_t i = 0; i + 8 <= sz; i += 8) {
                uint64_t v;
                memcpy(&v, buf + i, 8);
                if (v != klass) continue;
                if (dict_looks_valid(rr_u64(a + i + 0x18))) return 1;
            }
        }
    }
    return 0;
}

static int class_has_ns(uint64_t k, const char* want_ns) {
    if (!PL(k) || !want_ns) return 0;
    char ns[128];
    if (!ascii_at(rr_u64(k + U_CLASS_NS), ns, sizeof(ns))) return 0;
    return !strcmp(ns, want_ns);
}

static uint64_t resolve_world_class(void) {
    collect_hits("WorldEntitiesModel");
    if (!g_nhits) return 0;
    collect_candidates("WorldEntitiesModel");
    for (int i = 0; i < g_ncands; i++)
        if (probe_world_class(g_cands[i])) return g_cands[i];
    uint64_t ns_match = 0;
    int ns_count = 0;
    for (int i = 0; i < g_ncands; i++) {
        if (class_has_ns(g_cands[i], "Models.Models.WorldEntities")) {
            ns_match = g_cands[i];
            ++ns_count;
        }
    }
    return ns_count == 1 ? ns_match : 0;
}

/* Scan one address range for a world instance. Split out so the hinted pass
 * below reuses exactly the same validation rather than keeping a second copy. */
static uint64_t world_scan_range(uint64_t lo, uint64_t hi) {
    if (!g_k_world || hi <= lo) return 0;
    static __declspec(thread) uint8_t buf[0x10000];
    uint64_t best = 0;
    LONG best_n = -1;
    int best_local = 0;
    for (int r = 0; r < g_nregions; r++) {
        uint64_t rlo = g_regions[r].base, rhi = rlo + g_regions[r].size;
        if (g_regions[r].size < 0x1000) continue;
        if (rhi <= lo || rlo >= hi) continue;
        uint64_t a0 = (rlo > lo ? rlo : lo) & ~(uint64_t)7;
        uint64_t a1 = rhi < hi ? rhi : hi;
        for (uint64_t a = a0; a < a1; a += sizeof(buf)) {
            size_t sz = (size_t)((a1 - a) < sizeof(buf) ? (a1 - a) : sizeof(buf));
            if (!rr_read(a, buf, sz)) continue;
            for (size_t i = 0; i + 8 <= sz; i += 8) {
                uint64_t v;
                memcpy(&v, buf + i, 8);
                if (v != g_k_world) continue;
                uint64_t w = a + i;
                uint64_t dict = rr_u64(w + RR_OFF_WEM_BATTLE_CHARS);
                if (!dict_looks_valid(dict)) continue;
                int n = 0, stride = 0, live = 0, has_local = 0;
                uint64_t entries = 0;
                if (!u_dict(dict, &n, &entries, &stride) || n > 4096 || stride != 0x18) continue;
                for (int k = 0; k < n; ++k) {
                    uint64_t obj = rr_u64(entries + (uint64_t)k * stride + 0x10);
                    if (!PL(obj) || rr_u64(obj) != g_k_char) continue;
                    ++live;
                    if (PL(rr_u64(obj + RR_OFF_CHAR_PBM))) has_local = 1;
                }
                if (has_local > best_local || (has_local == best_local && live > best_n)) {
                    best_local = has_local; best_n = live; best = w;
                }
            }
        }
    }
    return best_local ? best : 0;
}

/* Choose a validated world candidate using its roster size.
 * Search near the previous address first because scene replacements may be
 * allocated nearby; fall back to committed regions if the local search fails.
 * This is a discovery heuristic, not proof that a candidate is active.
 */
static uint64_t find_world_instance(void) {
    if (!g_k_world) return 0;
    /* Only trust the saved address when it came from this same process: after
     * a game restart it is a stale pointer into a dead heap and the window
     * sweep would be wasted work. */
    uint64_t hint = PL(g_world) ? g_world
                                : (g_saved_pid == g_rr_pid ? g_saved_world : 0);
    if (PL(hint)) {
        const uint64_t window = 0x08000000ull;   /* 128 MB either side */
        uint64_t lo = hint > window ? hint - window : 0;
        uint64_t found = world_scan_range(lo, hint + window);
        if (found) return found;
    }
    uint64_t lo = ~(uint64_t)0, hi = 0;
    for (int r = 0; r < g_nregions; r++) {
        if (g_regions[r].size < 0x1000) continue;
        if (g_regions[r].base < lo) lo = g_regions[r].base;
        uint64_t end = g_regions[r].base + g_regions[r].size;
        if (end > hi) hi = end;
    }
    return hi > lo ? world_scan_range(lo, hi) : 0;
}

/* Fill the cache from the roster dictionary. */
/* Battle scene entities. */
/* BattleEntitiesModel is the scene-level container: it holds the entity map at
 * +0x50, a reference to the world entities model at +0x60 and the local player
 * at +0xD0. Reading that map avoids depending on which WorldEntitiesModel
 * instance happens to be current. */
static uint64_t g_k_battle = 0;

static int views_updater_valid(uint64_t updater, uint64_t battle) {
    if (!PL(updater) || !PL(battle) || rr_u64(updater + RR_OFF_VIEWS_BATTLE) != battle ||
        !class_named(rr_u64(updater), "BattleEntitiesUpdater")) return 0;
    uint64_t model=rr_u64(updater+RR_OFF_VIEWS_MODEL);
    if (!PL(model) || !class_named(rr_u64(model), "BattleModel") || rr_u64(model+RR_OFF_BATTLE_ENTITIES)!=battle) return 0;
    uint64_t aim=rr_u64(model+RR_OFF_BATTLE_AIM);
    return PL(aim) && class_named(rr_u64(aim), "AimTargetModel");
}

typedef struct { uint64_t needle, world, result; int updater; volatile LONG found; } SCENE_SEARCH;
typedef struct { SCENE_SEARCH* shared; uint64_t lo, hi; } SCENE_RANGE;
static DWORD WINAPI scene_search_thread(LPVOID arg) {
    SCENE_RANGE* range=(SCENE_RANGE*)arg; SCENE_SEARCH* q=range->shared;
    static __declspec(thread) uint8_t buf[0x10000];
    for (uint64_t a=range->lo; a<range->hi; a+=sizeof(buf)) {
        if (InterlockedCompareExchange(&q->found,0,0) || q->world!=g_world) break;
        size_t n=(size_t)((range->hi-a)<sizeof(buf)?range->hi-a:sizeof(buf));
        if (!rr_read(a,buf,n)) continue;
        for (size_t i=0;i+8<=n;i+=8) {
            uint64_t value; memcpy(&value,buf+i,8);
            uint64_t off=q->updater==2?RR_OFF_AIM_BATTLE:(q->updater?RR_OFF_VIEWS_BATTLE:RR_OFF_BATTLE_WORLD);
            if (value!=q->needle || a+i<off) continue;
            uint64_t obj=a+i-off;
            int valid=q->updater==2 ? (class_named(rr_u64(obj),"BattleAimTargetUpdater") &&
                                      class_named(rr_u64(rr_u64(obj+RR_OFF_AIM_BRAIN)),"CinemachineBrain"))
                : q->updater ? (views_updater_valid(obj,q->needle) && PL(rr_u64(obj+RR_OFF_VIEWS_CHARACTERS)))
                : (class_named(rr_u64(obj),"BattleEntitiesModel") && PL(rr_u64(obj+RR_OFF_BATTLE_SLOTS)));
            if (valid && q->world==g_world && InterlockedCompareExchange(&q->found,1,0)==0) { q->result=obj; return 0; }
        }
    }
    return 0;
}
static uint64_t scene_search(const BATTLE_SCAN* scan, uint64_t needle, int updater) {
    if (!PL(needle)) return 0;
    for (int pass=0;pass<2;++pass) for (int r=0;r<scan->nregions;++r) {
        uint64_t lo=scan->regions[r].base, hi=lo+scan->regions[r].size;
        uint64_t nearlo=needle>0x40000000ULL?needle-0x40000000ULL:0, nearhi=needle+0x40000000ULL;
        if (pass==0) { if (lo<nearlo) lo=nearlo; if (hi>nearhi) hi=nearhi; }
        else if (lo>=nearlo && hi<=nearhi) continue;
        if (hi<=lo || hi-lo<8) continue;
        SCENE_SEARCH q={0}; q.needle=needle; q.world=scan->world; q.updater=updater;
        if (hi-lo < 0x100000) {
            SCENE_RANGE one={&q,lo,hi}; scene_search_thread(&one);
            if (q.result) return q.result;
            if (scan->world!=g_world) return 0;
            continue;
        }
        SCENE_RANGE ranges[SCAN_THREADS]; HANDLE threads[SCAN_THREADS]={0};
        uint64_t words=(hi-lo)/8;
        for (int i=0;i<SCAN_THREADS;++i) {
            ranges[i].shared=&q; ranges[i].lo=lo+(words*(uint64_t)i/SCAN_THREADS)*8;
            ranges[i].hi=lo+(words*(uint64_t)(i+1)/SCAN_THREADS)*8;
            threads[i]=CreateThread(NULL,0,scene_search_thread,&ranges[i],0,NULL);
            if (!threads[i]) scene_search_thread(&ranges[i]);
        }
        for (int i=0;i<SCAN_THREADS;++i) if (threads[i]) { WaitForSingleObject(threads[i],INFINITE); CloseHandle(threads[i]); }
        if (q.result) return q.result;
        if (scan->world!=g_world) return 0;
    }
    return 0;
}
static uint64_t find_battle_for_world(const BATTLE_SCAN* scan) { return scene_search(scan,scan->world,0); }
static uint64_t find_views_updater(const BATTLE_SCAN* scan, uint64_t battle) { return scene_search(scan,battle,1); }

static DWORD WINAPI battle_scan_worker(LPVOID p) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    BATTLE_SCAN* scan = (BATTLE_SCAN*)p;
    uint64_t battle = scan->battle;
    if (!PL(battle) || rr_u64(battle + RR_OFF_BATTLE_WORLD) != scan->world)
        battle = find_battle_for_world(scan);
    if (battle && scan->world == g_world) {
        InterlockedExchange64((volatile LONG64*)&g_battle, (LONG64)battle);
        uint64_t updater = find_views_updater(scan, battle);
        if (updater && scan->world == g_world && battle == g_battle)
            InterlockedExchange64((volatile LONG64*)&g_views_updater, (LONG64)updater);
        uint64_t aim = scene_search(scan, battle, 2);
        if (aim && scan->world == g_world && battle == g_battle)
            InterlockedExchange64((volatile LONG64*)&g_aim_updater, (LONG64)aim);
    }
    free(scan);
    InterlockedExchange(&g_battle_scan_busy, 0);
    return 0;
}

static int roster_ids_conflict(int64_t a_pid, uint64_t a_eos, int64_t b_pid, uint64_t b_eos) {
    if (a_pid > 0 && b_pid > 0 && a_pid != b_pid) return 1;
    if (a_eos && b_eos && a_eos != b_eos) return 1;
    return 0;
}

static ROSTER_ID_ENTRY* roster_find_slot_unlocked(int32_t id, int64_t public_id, uint64_t eos_hash) {
    if (public_id > 0) {
        for (int i = 0; i < RR_MAX_PLAYERS; ++i) {
            if (g_roster_ids[i].used && g_roster_ids[i].public_id == public_id)
                return &g_roster_ids[i];
        }
    }
    if (eos_hash) {
        for (int i = 0; i < RR_MAX_PLAYERS; ++i) {
            if (g_roster_ids[i].used && g_roster_ids[i].eos_hash == eos_hash &&
                !roster_ids_conflict(g_roster_ids[i].public_id, g_roster_ids[i].eos_hash, public_id, eos_hash))
                return &g_roster_ids[i];
        }
    }
    if (id > 0) {
        for (int i = 0; i < RR_MAX_PLAYERS; ++i) {
            if (g_roster_ids[i].used && g_roster_ids[i].entity_id == id &&
                !roster_ids_conflict(g_roster_ids[i].public_id, g_roster_ids[i].eos_hash, public_id, eos_hash))
                return &g_roster_ids[i];
        }
    }
    return NULL;
}

static void roster_id_record(uint64_t world, int32_t id, int64_t public_id, uint64_t eos_hash,
                             const char* name, const char* clan_tag) {
    if (!PL(world)) return;
    if (id <= 0 && public_id <= 0 && !eos_hash) return;
    DWORD now = GetTickCount();
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    if (g_roster_ids_world != world) {
        memset(g_roster_ids, 0, sizeof(g_roster_ids));
        g_roster_ids_world = world;
    }
    ROSTER_ID_ENTRY* r = roster_find_slot_unlocked(id, public_id, eos_hash);
    if (!r) {
        ROSTER_ID_ENTRY* oldest = &g_roster_ids[0];
        for (int i = 0; i < RR_MAX_PLAYERS; ++i) {
            if (!g_roster_ids[i].used) { r = &g_roster_ids[i]; break; }
            if ((DWORD)(now - g_roster_ids[i].seen_at) > (DWORD)(now - oldest->seen_at))
                oldest = &g_roster_ids[i];
        }
        if (!r) r = oldest;
        memset(r, 0, sizeof(*r));
        r->used = 1;
    }
    if (id > 0) r->entity_id = id;
    if (public_id > 0) r->public_id = public_id;
    if (eos_hash) r->eos_hash = eos_hash;
    if (name && !is_placeholder_player_name(name))
        snprintf(r->name, sizeof(r->name), "%s", name);
    if (clan_tag && clan_tag[0])
        snprintf(r->clan_tag, sizeof(r->clan_tag), "%s", clan_tag);
    r->seen_at = now;
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
}

static void roster_id_apply_stage(ENT_CACHE* stage, int count, uint64_t world) {
    if (!stage || count <= 0 || !PL(world)) return;
    DWORD now = GetTickCount();
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    if (g_roster_ids_world != world) {
        memset(g_roster_ids, 0, sizeof(g_roster_ids));
        g_roster_ids_world = world;
    }
    for (int j = 0; j < count; ++j) {
        if (stage[j].local) continue;
        if (stage[j].id <= 0 && stage[j].public_id <= 0 && !stage[j].eos_hash) continue;
        ROSTER_ID_ENTRY* r = roster_find_slot_unlocked(stage[j].id, stage[j].public_id, stage[j].eos_hash);
        if (r) {
            if (stage[j].id > 0) r->entity_id = stage[j].id;
            if (r->public_id > 0 && stage[j].public_id <= 0) stage[j].public_id = r->public_id;
            else if (stage[j].public_id > 0 && r->public_id <= 0) r->public_id = stage[j].public_id;
            if (r->eos_hash && !stage[j].eos_hash) stage[j].eos_hash = r->eos_hash;
            else if (stage[j].eos_hash && !r->eos_hash) r->eos_hash = stage[j].eos_hash;

            if (!is_placeholder_player_name(stage[j].name)) {
                snprintf(r->name, sizeof(r->name), "%s", stage[j].name);
            } else if (!is_placeholder_player_name(r->name)) {
                snprintf(stage[j].name, sizeof(stage[j].name), "%s", r->name);
            }
            if (stage[j].clan_tag[0]) {
                snprintf(r->clan_tag, sizeof(r->clan_tag), "%s", stage[j].clan_tag);
            } else if (r->clan_tag[0]) {
                snprintf(stage[j].clan_tag, sizeof(stage[j].clan_tag), "%s", r->clan_tag);
            }
            r->seen_at = now;
        } else if (!is_placeholder_player_name(stage[j].name) || stage[j].public_id > 0 || stage[j].eos_hash) {
            ROSTER_ID_ENTRY* empty_or_old = &g_roster_ids[0];
            for (int i = 0; i < RR_MAX_PLAYERS; ++i) {
                if (!g_roster_ids[i].used) { empty_or_old = &g_roster_ids[i]; break; }
                if ((DWORD)(now - g_roster_ids[i].seen_at) > (DWORD)(now - empty_or_old->seen_at))
                    empty_or_old = &g_roster_ids[i];
            }
            memset(empty_or_old, 0, sizeof(*empty_or_old));
            empty_or_old->used = 1;
            empty_or_old->entity_id = stage[j].id;
            empty_or_old->public_id = stage[j].public_id;
            empty_or_old->eos_hash = stage[j].eos_hash;
            if (!is_placeholder_player_name(stage[j].name))
                snprintf(empty_or_old->name, sizeof(empty_or_old->name), "%s", stage[j].name);
            if (stage[j].clan_tag[0])
                snprintf(empty_or_old->clan_tag, sizeof(empty_or_old->clan_tag), "%s", stage[j].clan_tag);
            empty_or_old->seen_at = now;
        }
    }
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
}

static void apply_slot_identity(ENT_CACHE* stage, int count, uint64_t slot, uint64_t world) {
    if (!PL(slot)) return;
    uint64_t data = rr_u64(slot + RR_OFF_SLOT_DATA);
    uint64_t idref = PL(data) ? rr_u64(data + RR_OFF_SLOT_ENTITY_ID) : 0;
    uint64_t idaddr = resolve_int_val_addr(idref);
    if (!PL(idaddr) && PL(idref)) idaddr = idref + 0x18;
    int32_t id = -1;
    if (!PL(idaddr) || !rr_read(idaddr, &id, sizeof(id)) || id < 0) return;

    int64_t public_id = 0;
    if (PL(data)) {
        uint64_t pidref = rr_u64(data + RR_OFF_SLOT_PUBLIC_ID);
        uint64_t pidaddr = resolve_long_val_addr(pidref);
        if (!PL(pidaddr) && PL(pidref)) pidaddr = pidref + 0x18;
        int64_t pv = 0;
        if (PL(pidaddr) && rr_read(pidaddr, &pv, sizeof(pv)) && pv > 0) public_id = pv;
    }
    uint64_t eos_hash = 0;
    if (PL(data)) {
        uint64_t uref = rr_u64(data + RR_OFF_SLOT_USER_ID);
        uint64_t uaddr = resolve_ref_val_addr(uref);
        uint64_t ustr = PL(uaddr) ? rr_u64(uaddr) : 0;
        char uid_buf[128] = {0};
        if (PL(ustr) && u_string(ustr, uid_buf, sizeof(uid_buf)) > 0)
            eos_hash = hash_identity_str(uid_buf);
    }
    char slot_name[RR_NAME_MAX] = {0};
    {
        uint64_t str = rr_u64(slot + RR_OFF_SLOT_NICKNAME); /* BattleCharacterSlotModel.Nickname */
        if (PL(str)) u_string(str, slot_name, sizeof(slot_name));
    }
    char slot_clan[32] = {0};
    if (PL(data)) {
        uint64_t ref = rr_u64(data + RR_OFF_SLOT_CLAN_TAG); /* BattleCharacterSlotData.ClanTag */
        uint64_t ref_addr = resolve_ref_val_addr(ref);
        uint64_t str = PL(ref_addr) ? rr_u64(ref_addr) : (PL(ref) ? rr_u64(ref + RR_OFF_REF_VALUE) : 0);
        if (PL(str)) u_string(str, slot_clan, sizeof(slot_clan));
    }

    roster_id_record(world, id, public_id, eos_hash, slot_name, slot_clan);

    int j; for (j = 0; j < count && stage[j].id != id; ++j) {}
    if (j == count) return;
    if (public_id > 0 && stage[j].public_id <= 0) stage[j].public_id = public_id;
    if (eos_hash && !stage[j].eos_hash) stage[j].eos_hash = eos_hash;
    if (!is_placeholder_player_name(slot_name) && is_placeholder_player_name(stage[j].name)) {
        snprintf(stage[j].name, sizeof(stage[j].name), "%s", slot_name);
    }
    if (!stage[j].clan_tag[0] && slot_clan[0]) {
        snprintf(stage[j].clan_tag, sizeof(stage[j].clan_tag), "%s", slot_clan);
    }
}

static void scan_slots_dict_identity(ENT_CACHE* stage, int count, uint64_t dict, uint64_t world) {
    int n = 0, stride = 0; uint64_t entries = 0;
    if (!u_dict(dict, &n, &entries, &stride) || n > 4096 || stride != 0x18) return;
    uint64_t arr = rr_u64(dict + U_DICT_ENTRIES);
    uint64_t cap = 0;
    if (!PL(arr) || !rr_read(arr + U_ARR_LEN, &cap, sizeof(cap)) || cap < (uint64_t)n || cap > 8192) return;
    for (int i = 0; i < n; ++i) {
        uint8_t e[0x18];
        if (!rr_read(entries + (uint64_t)i * 0x18, e, sizeof(e))) continue;
        int32_t hcode = -1;
        uint64_t slot = 0;
        memcpy(&hcode, e, 4);
        memcpy(&slot, e + 0x10, 8);
        if (hcode < 0 || !PL(slot)) continue;
        apply_slot_identity(stage, count, slot, world);
    }
}

/* Match both entity IDs before using the roster identity. */
static void cache_roster_identity(ENT_CACHE* stage, int count) {
    uint64_t world = g_world;
    uint64_t battle = g_battle;
    if (PL(battle) && rr_u64(battle + RR_OFF_BATTLE_WORLD) == world) {
        uint64_t slots = rr_u64(battle + RR_OFF_BATTLE_SLOTS);
        if (PL(slots)) {
            scan_slots_dict_identity(stage, count, rr_u64(slots + 0x18u), world); /* ClientCharacterSlotsModel._slotByEntityId */
            scan_slots_dict_identity(stage, count, rr_u64(slots + 0x10u), world); /* ClientCharacterSlotsModel._slotByPublicId */
        }
    }
    uint64_t bm = g_battle_model;
    if (!PL(bm) && PL(g_views_updater)) {
        uint64_t cand = rr_u64(g_views_updater + RR_OFF_VIEWS_MODEL);
        if (u_is(cand, "BattleModel")) bm = cand;
    }
    if (PL(bm)) {
        uint64_t bslots = rr_u64(bm + RR_OFF_BATTLE_PLAYER_SLOTS);
        if (u_is(bslots, "BattleCharacterSlotsModel"))
            scan_slots_dict_identity(stage, count, rr_u64(bslots + RR_OFF_SLOTS_DICTIONARY), world);
    }
    if (g_nparty_hp > 0 && g_party_hp_world == world) {
        PARTY_HP_ENTRY party[MAX_PARTY_HP];
        int nparty = 0;
        if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
        nparty = g_nparty_hp;
        if (nparty > MAX_PARTY_HP) nparty = MAX_PARTY_HP;
        if (nparty > 0) memcpy(party, g_party_hp, sizeof(PARTY_HP_ENTRY) * (size_t)nparty);
        if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
        for (int k = 0; k < nparty; ++k) {
            if (party[k].entity_id > 0 || party[k].public_id > 0)
                roster_id_record(world, party[k].entity_id, party[k].public_id, party[k].eos_hash,
                                 party[k].name, party[k].clan_tag);
        }
        for (int j = 0; j < count; ++j) {
            if (stage[j].id <= 0) continue;
            for (int k = 0; k < nparty; ++k) {
                if (party[k].entity_id != stage[j].id) continue;
                if (party[k].public_id > 0 && stage[j].public_id <= 0)
                    stage[j].public_id = party[k].public_id;
                if (party[k].eos_hash && !stage[j].eos_hash)
                    stage[j].eos_hash = party[k].eos_hash;
                if (is_placeholder_player_name(stage[j].name) && !is_placeholder_player_name(party[k].name))
                    snprintf(stage[j].name, sizeof(stage[j].name), "%s", party[k].name);
                if (!stage[j].clan_tag[0] && party[k].clan_tag[0])
                    snprintf(stage[j].clan_tag, sizeof(stage[j].clan_tag), "%s", party[k].clan_tag);
                break;
            }
        }
    }
    roster_id_apply_stage(stage, count, world);
    for (int j = 0; j < count; ++j) {
        if (!stage[j].name[0] && !stage[j].local && stage[j].id > 0)
            snprintf(stage[j].name, sizeof(stage[j].name), "Player #%d", stage[j].id);
    }
}

/* Link each roster ID to its character view and the four animated transforms
 * explicitly exposed by the head and torso view components. */
static void cache_mesh_views(ENT_CACHE* stage, int count) {
    static ENT_CACHE previous[RR_MAX_PLAYERS];
    int previous_count=0;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    previous_count=g_ncache;
    if (previous_count>0) memcpy(previous,g_cache,(size_t)previous_count*sizeof(previous[0]));
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
    uint64_t updater = g_views_updater, battle = g_battle;
    if (!views_updater_valid(updater, battle) || rr_u64(battle + RR_OFF_BATTLE_WORLD) != g_world) goto retain;
    uint64_t dict = rr_u64(updater + RR_OFF_VIEWS_CHARACTERS), entries = 0;
    int n = 0, stride = 0;
    if (!u_dict(dict, &n, &entries, &stride) || n > 4096 || stride != 0x18) goto retain;
    for (int i = 0; i < n; ++i) {
        uint8_t e[0x18]; int32_t key; uint64_t view;
        if (!rr_read(entries + (uint64_t)i * 0x18, e, sizeof(e))) continue;
        memcpy(&key, e + 8, 4); memcpy(&view, e + 0x10, 8);
        if (!PL(view)) continue;
        int j; for (j = 0; j < count && stage[j].id != key; ++j) {}
        if (j == count || !class_named(rr_u64(view), "BattleCharacterEntityView")) continue;
        uint64_t anim = rr_u64(view + 0x28);
        uint64_t head = PL(anim) ? rr_u64(anim + 0x28) : 0;
        uint64_t torso = PL(anim) ? rr_u64(anim + 0x30) : 0;
        if (!PL(head) || !PL(torso)) continue;
        uint64_t transforms[5] = { rr_u64(head + 0x28), rr_u64(head + 0x20),
                                   rr_u64(torso + 0x30), rr_u64(torso + 0x28), rr_u64(torso + 0x20) };
        uint64_t hierarchy = 0, natives[5]; int indices[5]; int ok = 1;
        for (int k = 0; k < 5; ++k) {
            uint64_t native = PL(transforms[k]) ? rr_u64(transforms[k] + 0x10) : 0;
            uint64_t h = PL(native) ? rr_u64(native + 0x28) : 0;
            int idx = PL(native) ? rr_i32(native + 0x30) : -1;
            int capacity=PL(h)?rr_i32(h+0x10):0;
            uint64_t pointers=PL(h)?rr_u64(h+0x30):0;
            if (!PL(h) || (k && h != hierarchy) || capacity<1 || capacity>4096 || idx<0 || idx>=capacity ||
                !PL(pointers) || rr_u64(pointers+(uint64_t)idx*8)!=native) { ok = 0; break; }
            hierarchy = h; indices[k] = idx; natives[k]=native;
        }
        if (ok) {
            stage[j].mesh_h = hierarchy; memcpy(stage[j].mesh_idx, indices, sizeof(indices));
            memcpy(stage[j].mesh_native,natives,sizeof(natives));
            stage[j].mesh_view_at = GetTickCount();
            const BR_Config* bcfg = br_get();
            if ((bcfg->enabled || bcfg->aa_on || bcfg->trig_on) &&
                (!stage[j].local || bcfg->show_self || stage[j].inveh)) {
                const ENT_CACHE* old=NULL;
                for (int q=0;q<previous_count;++q)
                    if (previous[q].obj==stage[j].obj && previous[q].mesh_h==hierarchy && previous[q].cham_ready) { old=&previous[q]; break; }
                cache_cham_rig(&stage[j],old);
            }
        }
    }
retain:
    /* A partial dictionary/rig refresh should not make a rendered character
     * jump back to its 20 Hz network position. Retain only a recent mapping
     * for the same object and verify all native slots before reusing it. */
    for (int j=0; j<count; ++j) {
        if (stage[j].mesh_h && stage[j].cham_ready) continue;
        for (int q=0; q<previous_count; ++q) {
            const ENT_CACHE* old=&previous[q];
            if (old->obj!=stage[j].obj || old->id!=stage[j].id ||
                !old->mesh_view_at || GetTickCount()-old->mesh_view_at>1500 || !PL(old->mesh_h)) continue;
            if (stage[j].mesh_h && (stage[j].mesh_h!=old->mesh_h ||
                stage[j].mesh_native[0]!=old->mesh_native[0])) break;
            int capacity=rr_i32(old->mesh_h+0x10);
            uint64_t slots=rr_u64(old->mesh_h+0x30);
            if (capacity<1 || capacity>4096 || !PL(slots)) break;
            int valid=1;
            for (int k=0; k<5; ++k) {
                int idx=old->mesh_idx[k];
                if (idx<0 || idx>=capacity || !PL(old->mesh_native[k]) ||
                    rr_u64(slots+(uint64_t)idx*8)!=old->mesh_native[k]) { valid=0; break; }
            }
            if (!valid) break;
            if (!stage[j].mesh_h) {
                stage[j].mesh_h=old->mesh_h;
                memcpy(stage[j].mesh_idx,old->mesh_idx,sizeof(old->mesh_idx));
                memcpy(stage[j].mesh_native,old->mesh_native,sizeof(old->mesh_native));
                stage[j].mesh_view_at=old->mesh_view_at;
            }
            if (old->cham_ready) {
                /* The five torso anchors cannot validate the other 89 joints.
                 * Recheck the complete palette before retaining a full rig. */
                ENT_CACHE validated=*old;
                validated.cham_ready=0;
                cache_cham_rig(&validated,old);
                if (validated.cham_ready) {
                    memcpy(stage[j].cham_idx,validated.cham_idx,sizeof(validated.cham_idx));
                    memcpy(stage[j].cham_native,validated.cham_native,sizeof(validated.cham_native));
                    stage[j].mesh_first=validated.mesh_first; stage[j].mesh_span=validated.mesh_span;
                    stage[j].skel_only=validated.skel_only;
                    stage[j].cham_ready=1;
                }
            }
            break;
        }
    }
}

static int probe_battle_class(uint64_t klass) {
    static uint8_t buf[0x10000];
    for (int r = 0; r < g_nregions; r++) {
        uint64_t lo = g_regions[r].base, hi = lo + g_regions[r].size;
        if (g_regions[r].size < 0x1000) continue;
        for (uint64_t a = lo; a < hi; a += sizeof(buf)) {
            size_t sz = (size_t)((hi - a) < sizeof(buf) ? (hi - a) : sizeof(buf));
            if (!rr_read(a, buf, sz)) continue;
            for (size_t i = 0; i + 8 <= sz; i += 8) {
                uint64_t v;
                memcpy(&v, buf + i, 8);
                if (v != klass) continue;
                uint64_t obj = a + i;
                if (dict_looks_valid(rr_u64(obj + RR_OFF_BATTLE_MODELS))) return 1;
                uint64_t w = rr_u64(obj + RR_OFF_BATTLE_WORLD);
                if (PL(w) && dict_looks_valid(rr_u64(w + RR_OFF_WEM_BATTLE_CHARS))) return 1;
            }
        }
    }
    return 0;
}

static uint64_t resolve_battle_class(void) {
    collect_hits("BattleEntitiesModel");
    if (!g_nhits) return 0;
    collect_candidates("BattleEntitiesModel");
    for (int i = 0; i < g_ncands; i++)
        if (probe_battle_class(g_cands[i])) return g_cands[i];
    return 0;
}

static uint64_t find_battle_instance(void) {
    if (!g_k_battle) return 0;
    uint64_t best = 0;
    LONG best_n = -1;
    static uint8_t buf[0x10000];
    for (int r = 0; r < g_nregions; r++) {
        uint64_t lo = g_regions[r].base, hi = lo + g_regions[r].size;
        if (g_regions[r].size < 0x1000) continue;
        for (uint64_t a = lo; a < hi; a += sizeof(buf)) {
            size_t sz = (size_t)((hi - a) < sizeof(buf) ? (hi - a) : sizeof(buf));
            if (!rr_read(a, buf, sz)) continue;
            for (size_t i = 0; i + 8 <= sz; i += 8) {
                uint64_t v;
                memcpy(&v, buf + i, 8);
                if (v != g_k_battle) continue;
                uint64_t b = a + i;
                uint64_t dict = rr_u64(b + RR_OFF_BATTLE_MODELS);
                if (!dict_looks_valid(dict)) continue;
                LONG n = rr_i32(dict + 0x20);
                if (n > best_n) { best_n = n; best = b; }
            }
        }
    }
    return best;
}

/* Fill from BattleEntitiesModel._models (+0x50). */
static int cache_from_battle(void) {
    if (!PL(g_battle)) return 0;
    uint64_t dict = rr_u64(g_battle + RR_OFF_BATTLE_MODELS);
    int n = 0, stride = 0;
    uint64_t entries = 0;
    if (!u_dict(dict, &n, &entries, &stride)) return 0;
    if (n <= 0 || n > 4096 || stride < 0x18) return 0;

    static uint8_t buf[0x10000];
    size_t bytes = (size_t)n * (size_t)stride;
    if (bytes > sizeof(buf)) bytes = sizeof(buf);
    int per = (int)(bytes / (size_t)stride);
    if (per <= 0) return 0;
    if (!rr_read(entries, buf, bytes)) return 0;

    int count = 0;
    for (int i = 0; i < per && count < RR_MAX_PLAYERS; i++) {
        uint64_t obj = 0;
        memcpy(&obj, buf + (size_t)i * (size_t)stride + 0x10, 8);
        if (!PL(obj)) continue;
        if (rr_u64(obj) != g_k_char) continue;      /* only characters */
        ENT_CACHE tmp;
        fill_entry(&tmp, obj);
        if (!tmp.obj) continue;
        g_stage[count++] = tmp;
    }
    if (count == 0) return 0;

    cache_roster_identity(g_stage, count);
    cache_mesh_views(g_stage, count);
    cache_party_health();
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    memcpy(g_cache, g_stage, sizeof(ENT_CACHE) * (size_t)count);
    g_ncache = count;
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
    g_anchor = g_cache[0].obj;
    return count;
}

static int cache_from_world(void) {
    if (!PL(g_world) || !g_k_world) return -1;
    uint64_t klass = 0, dict = 0;
    if (!rr_read(g_world, &klass, sizeof(klass))) return -2;
    if (klass != g_k_world) return -1;
    if (!rr_read(g_world + RR_OFF_WEM_BATTLE_CHARS, &dict, sizeof(dict))) return -2;
    /* The game can tear down a world without recycling its class word. A
     * successfully read null roster is not a transient read failure. */
    if (!PL(dict)) return -1;
    uint64_t dict_class = 0;
    if (!rr_read(dict, &dict_class, sizeof(dict_class))) return -2;
    if (!PL(dict_class)) return -1;
    char dict_name[64];
    if (!u_class_name(dict_class, dict_name, sizeof(dict_name))) return -2;
    if (!strstr(dict_name, "Dictionary")) return -1;
    int used = 0;
    if (!rr_read(dict + U_DICT_COUNT, &used, sizeof(used)) || used < 0 || used > 4096) return -2;
    if (used == 0) {
        if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
        g_ncache = 0;
        if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
        return 0;
    }
    int n = 0, stride = 0;
    uint64_t entries = 0;
    if (!u_dict(dict, &n, &entries, &stride)) return -2;
    if (n <= 0 || n > 4096 || stride < 0x18) return -2;

    static uint8_t buf[0x10000];
    size_t bytes = (size_t)n * (size_t)stride;
    if (bytes > sizeof(buf)) bytes = sizeof(buf);
    int per = (int)(bytes / (size_t)stride);
    if (per <= 0) return -2;
    if (!rr_read(entries, buf, bytes)) return -2;

    int count = 0;
    for (int i = 0; i < per && count < RR_MAX_PLAYERS; i++) {
        uint64_t obj = 0;
        memcpy(&obj, buf + (size_t)i * (size_t)stride + 0x10, 8);
        if (!PL(obj)) continue;
        ENT_CACHE tmp;
        fill_entry(&tmp, obj);
        if (!tmp.obj) continue;
        g_stage[count++] = tmp;
    }

    cache_roster_identity(g_stage, count);
    cache_mesh_views(g_stage, count);
    cache_party_health();
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    memcpy(g_cache, g_stage, sizeof(ENT_CACHE) * (size_t)count);
    g_ncache = count;
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
    if (count) g_anchor = g_cache[0].obj;
    return count;
}

/* Read world collections independently. Each position is validated against its
 * managed type so a stale world cannot turn arbitrary memory into a marker. */
static void cache_world_markers(void) {
    static const struct { unsigned dict_off, pos_off; int kind; const char *klass, *name; } sources[] = {
        {RR_OFF_WEM_CONTAINERS, RR_OFF_CONTAINER_POS, 3, "ContainerModel", "Container"},
        {RR_OFF_WEM_DOORS, RR_OFF_DOOR_POS, 4, "DoorModel", "Door"},
        {RR_OFF_WEM_DROPPED_LOOT, RR_OFF_DROPPED_LOOT_POS, 5, "LootModel", "Dropped loot"},
        {RR_OFF_WEM_VEHICLE_LOOT, RR_OFF_VEHICLE_LOOT_POS, 6, "VehicleLootModel", "Vehicle loot"}
    };
    LOOT_CACHE staged[RR_MAX_WORLD_MARKERS];
    float distance2[RR_MAX_WORLD_MARKERS]; RR_V3 origin = {0, 0, 0};
    int total = 0; uint64_t world = g_world;
    if (!PL(world) || rr_u64(world) != g_k_world) return;
    uint64_t camera = g_cam_obj;
    int have_origin = camera_validate(camera) && rr_read(camera + RR_OFF_CAM_POS, &origin, sizeof origin) &&
        isfinite(origin.x) && isfinite(origin.y) && isfinite(origin.z);
    for (int s = 0; s < 4; ++s) {
        BR_Config* cfg = br_get();
        int enabled = s == 0 ? cfg->show_containers : s == 1 ? cfg->show_doors : s == 2 ? cfg->show_dropped_loot : cfg->show_vehicle_loot;
        if (!enabled) continue;
        uint64_t dict = rr_u64(world + sources[s].dict_off), entries = 0;
        int n = 0, stride = 0;
        if (!u_dict(dict, &n, &entries, &stride) || n < 0 || n > 4096 || stride != 0x18) continue;
        int category_start = total;
        for (int i = 0; i < n; ++i) {
            uint8_t row[0x18]; uint64_t obj; int32_t id;
            if (!rr_read(entries + (uint64_t)i * 0x18, row, sizeof row)) break;
            memcpy(&id, row + 8, 4); memcpy(&obj, row + 0x10, 8);
            if (!u_is(obj, sources[s].klass)) continue;
            uint64_t pos = rr_u64(obj + sources[s].pos_off);
            unsigned position_offset;
            if (u_is(pos, "PositionModel")) position_offset = RR_OFF_POS_X;
            else if (u_is(pos, "InteractPositionModel")) position_offset = RR_OFF_INTERACT_POS_X;
            else continue;
            RR_V3 v;
            if (!rr_read(pos + position_offset, &v, sizeof v) || !isfinite(v.x) || !isfinite(v.y) || !isfinite(v.z) ||
                fabsf(v.x) > 500000 || fabsf(v.y) > 500000 || fabsf(v.z) > 500000) continue;
            float dx = v.x - origin.x, dy = v.y - origin.y, dz = v.z - origin.z;
            float score = dx * dx + dy * dy + dz * dz;
            int at = rr_world_marker_reserve(distance2, category_start, &total,
                                             RR_MAX_WORLD_MARKERS / 4, score, have_origin);
            if (at < 0) continue;
            LOOT_CACHE* m = &staged[at]; memset(m, 0, sizeof *m);
            m->id = id; m->kind = sources[s].kind; m->pos = v; m->obj = obj;
            snprintf(m->name, sizeof m->name, "%s", sources[s].name);
            if (sources[s].kind == 4) {
                uint64_t state = rr_u64(obj + RR_OFF_DOOR_STATE);
                uint64_t data = u_is(state, "DoorStateModel") ? rr_u64(state + RR_OFF_DOOR_STATE_DATA) : 0;
                uint64_t value = u_is(data, "ReferenceData`1") ? rr_u64(data + RR_OFF_PRIM_VALUE) : 0;
                char name[24] = {0};
                if (u_is(value, "DoorStateDescription") && u_string(rr_u64(value + 0x10), name, sizeof name))
                    snprintf(m->name, sizeof m->name, "Door: %s", name);
            }
        }
    }
    if (world != g_world || rr_u64(world) != g_k_world) return;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    memcpy(g_world_markers, staged, sizeof(staged[0]) * (size_t)total);
    g_nworld_markers = total; g_markers_world = world; g_markers_stamp = GetTickCount();
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
}

/* World membership defines hiding-object coverage. Cosmetic type delegates
 * and compiler-generated closure names must not exclude boxes or toilets. */
static void cache_hide_objects(void) {
    uint64_t world = g_world;
    static RR_HIDE_SNAPSHOT staged;
    if (!PL(world) || rr_u64(world) != g_k_world) return;
    uint64_t bm = g_battle_model;
    if (!u_is(bm, "BattleModel") && PL(g_views_updater)) {
        uint64_t cand = rr_u64(g_views_updater + RR_OFF_VIEWS_MODEL);
        if (u_is(cand, "BattleModel")) bm = cand;
    }
    /* Keep the last valid world snapshot if a transient dictionary read fails. */
    if (!rr_hide_read(bm, world, &staged)) return;
    if (world != g_world || rr_u64(world) != g_k_world) return;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    g_hide_snapshot = staged;
    memcpy(g_hide_objects, staged.objects, sizeof(staged.objects[0]) * (size_t)staged.nobjects);
    g_nhide_objects = staged.nobjects;
    g_hide_world = world;
    g_hide_stamp = GetTickCount();
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
}

static uint64_t loot_delegate_value(uint64_t func, int direct_offset, const char* closure) {
    if (!u_is(func,"Func`1")) return 0;
    uint64_t target=rr_u64(func+0x20);
    if (closure && u_is(target,closure)) return rr_u64(target+(uint64_t)direct_offset);
    if (!u_is(target,"<>c__DisplayClass5_0`1")) return 0;
    uint64_t en=rr_u64(target+0x10); int index=rr_i32(target+0x18);
    if (!u_is(en,"Enum`1")) return 0;
    uint64_t list=rr_u64(en+0x10);
    if (!u_is(list,"List`1")) return 0;
    int count=rr_i32(list+0x18); uint64_t array=rr_u64(list+0x10);
    if (!PL(array) || count<0 || count>100000 || index<0 || index>=count ||
        rr_u64(array+0x18)<(uint64_t)count) return 0;
    return rr_u64(array+0x20+(uint64_t)index*8);
}

/* Runs on the discovery worker. A slot is published only after its world,
 * state, description, position and item have all been validated. */
/* Track rejection reasons per loot kind. An invalid chain must remain
 * distinguishable from a successfully read empty/taken flag.
 */
enum {
    LST_SEEN = 0,   /* dictionary entries                                  */
    LST_CLASS,      /* obj is not the expected node class                  */
    LST_DESC,       /* description class wrong, or its key does not match  */
    LST_POS,        /* position unreadable or not finite                   */
    LST_EMPTY,      /* node is already empty/taken - the normal skip        */
    LST_FLAG,       /* the empty/taken flag itself is unreadable            */
    LST_LOOT,       /* loot description class wrong                        */
    LST_INV,        /* item description class wrong                        */
    LST_RARITY,     /* rarity outside 1..6                                 */
    LST_NAME,       /* item name unreadable                                */
    LST_N
};
static int g_loot_stat[2][LST_N];

static void cache_loot(int kind) {
    uint64_t world=g_world;
    int st[LST_N];
    if (!PL(world) || rr_u64(world)!=g_k_world) return;
    LOOT_CACHE staged[RR_MAX_LOOT];
    int total=0;
    uint64_t dict=rr_u64(world+(kind==1?0xA0:0xB0)), entries=0;
    int used=0,n=0,stride=0;
    memset(st,0,sizeof st);
    if (!rr_ok() || (dict && (!PL(dict) || !rr_read(dict+U_DICT_COUNT,&used,4) || used<0 || used>4096))) return;
    if (used && (!u_dict(dict,&n,&entries,&stride) || n!=used || stride!=0x18)) return;
    for (int i=0;i<n && total<RR_MAX_LOOT;++i) {
        uint8_t entry[0x18]; int32_t key; uint64_t obj;
        if (!rr_read(entries+(uint64_t)i*0x18,entry,sizeof(entry))) break;
        st[LST_SEEN]++;
        memcpy(&key,entry+8,4); memcpy(&obj,entry+0x10,8);
        if (!u_is(obj,kind==1?"RandomLootObjectModel":"LootNodeModel")) { st[LST_CLASS]++; continue; }
        uint64_t desc=rr_u64(obj+(kind==1?0x20:0x10)), inventory=0, lootobj=0;
        if (!u_is(desc,kind==1?"RandomLootObjectDescription":"LocationLootNodeDescription") ||
            rr_i32(desc+0x20)!=key) { st[LST_DESC]++; continue; }
        RR_V3 pos;
        uint64_t pos_addr = desc + (kind==1?0x24:0x38);
        if (!rr_read(pos_addr,&pos,sizeof(pos)) ||
            !isfinite(pos.x) || !isfinite(pos.y) || !isfinite(pos.z) ||
            fabsf(pos.x)>500000 || fabsf(pos.y)>500000 || fabsf(pos.z)>500000) { st[LST_POS]++; continue; }
        uint64_t flag_addr = 0;
        if (kind==1) {
            uint64_t state=rr_u64(obj+0x10),ref=rr_u64(obj+0x18); uint8_t taken=255;
            if (!u_is(state,"BoolData") || !rr_read(state+0x18,&taken,1)) { st[LST_FLAG]++; continue; }
            if (taken!=0) { st[LST_EMPTY]++; continue; }
            if (!u_is(ref,"ReferenceData`1")) { st[LST_FLAG]++; continue; }
            flag_addr = state + 0x18;
            uint64_t item=rr_u64(ref+0x18);
            if (!u_is(item,"LootObjectItemDescription")) { st[LST_LOOT]++; continue; }
            lootobj=item;
            inventory=loot_delegate_value(rr_u64(item+0x20),0,NULL);
        } else {
            uint64_t emptyflag=rr_u64(obj+0x30),data=PL(emptyflag)?rr_u64(emptyflag+0x10):0;
            uint8_t value=255;
            if (!u_is(emptyflag,"PrimitiveModel`1") || !u_is(data,"BoolData") ||
                !rr_read(data+0x18,&value,1)) { st[LST_FLAG]++; continue; }
            if (value!=0) { st[LST_EMPTY]++; continue; }
            flag_addr = data + 0x18;
            uint64_t loot=loot_delegate_value(rr_u64(desc+0x30),0x18,"<>c__DisplayClass46_0");
            if (!u_is(loot,"LootNodeLootDescription")) { st[LST_LOOT]++; continue; }
            lootobj=loot;
            inventory=loot_delegate_value(rr_u64(loot+0x30),0x10,"<>c__DisplayClass3_0");
        }
        if (!u_is(inventory,"InventoryItemDescription")) { st[LST_INV]++; continue; }
        int rarity=rr_i32(inventory+0x30);
        if (!rr_ok() || rarity<0 || rarity>6) { st[LST_RARITY]++; continue; }
        LOOT_CACHE *l=&staged[total]; memset(l,0,sizeof(*l));
        if (!u_string(rr_u64(inventory+0x10),l->name,sizeof(l->name))) { st[LST_NAME]++; continue; }
        l->id=key; l->kind=kind; l->rarity=rarity; l->pos=pos;
        l->obj=obj; l->pos_addr=pos_addr; l->flag_addr=flag_addr;
        l->desc=desc; l->loot=lootobj; l->inv=inventory;
        ++total;
    }
    if (world!=g_world || rr_u64(world)!=g_k_world) return;
    int slot=kind-1;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    memcpy(g_loot[slot],staged,sizeof(LOOT_CACHE)*(size_t)total);
    g_nloot[slot]=total; g_loot_world[slot]=world; g_loot_stamp[slot]=GetTickCount();
    memcpy(g_loot_stat[slot],st,sizeof st);
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
}

/* Loot vacuum. */

/* Writes to loot state, from the addresses cache_loot already validated.
 *
 *   mode 0 "move"  - write the local player's position over each loot
 *                    position, so proximity pickup sees the item there
 *   mode 1 "taken" - set the taken (loose loot) / empty (node) flag
 *
 * apply == 0 resolves and counts only: that is how to see what would be
 * touched before anything changes.
 *
 * Every entry is re-validated immediately before its write - the model still
 * has the expected class name, and its flag is still 0 - so a cache entry that
 * aged out is skipped instead of writing through a stale address. Writes are
 * capped per call for the same reason.
 *
 * Not re-entrant: one caller at a time (the diagnostic mode or the overlay's
 * worker), which is why the staging buffer below can be static.
 */
int rr_loot_vacuum(int mode, int apply, RR_V3* local_pos_out,
                   int* out_ok, int* out_skipped) {
    static LOOT_CACHE items[RR_MAX_LOOT];
    RR_V3 local_pos;
    int have_local = 0, ok = 0, skipped = 0;
    enum { MAX_WRITES = 64 };

    if (out_ok) *out_ok = 0;
    if (out_skipped) *out_skipped = 0;
    memset(&local_pos, 0, sizeof(local_pos));
    if (local_pos_out) memset(local_pos_out, 0, sizeof(*local_pos_out));
    if (!g_cs_ready) return 0;

    /* The local player's transform is the destination for mode 0. */
    for (int i = 0; i < g_ncache; ++i) {
        RR_V3 p;

        if (!g_cache[i].local || !PL(g_cache[i].tr)) continue;
        if (!rr_read(g_cache[i].tr + RR_OFF_CTM_X, &p, sizeof(p))) continue;
        if (!isfinite(p.x) || !isfinite(p.y) || !isfinite(p.z)) continue;
        local_pos = p;
        have_local = 1;
        break;
    }
    if (local_pos_out && have_local) memcpy(local_pos_out, &local_pos, sizeof(local_pos));
    if (mode == 0 && !have_local) return 0;

    for (int kind = 0; kind < 2; ++kind) {
        const char* want = kind == 1 ? "RandomLootObjectModel" : "LootNodeModel";
        int n;

        /* Copy under the lock; the writes below are IOCTLs and must not hold it. */
        EnterCriticalSection(&g_cache_cs);
        n = g_nloot[kind];
        if (n > RR_MAX_LOOT) n = RR_MAX_LOOT;
        memcpy(items, g_loot[kind], sizeof(LOOT_CACHE) * (size_t)n);
        LeaveCriticalSection(&g_cache_cs);

        for (int i = 0; i < n; ++i) {
            const LOOT_CACHE* e = &items[i];
            uint8_t flag = 1;

            if (!PL(e->obj) || !PL(e->flag_addr) || !u_is(e->obj, want)) { skipped++; continue; }
            if (!rr_read(e->flag_addr, &flag, 1) || flag != 0) { skipped++; continue; }

            if (!apply) { ok++; continue; }
            if (ok >= MAX_WRITES) { skipped++; continue; }

            if (mode == 1) {
                uint8_t one = 1;
                if (rr_write(e->flag_addr, &one, 1)) ok++; else skipped++;
            } else {
                if (rr_write(e->pos_addr, &local_pos, sizeof(local_pos))) ok++; else skipped++;
            }
        }
    }

    if (out_ok) *out_ok = ok;
    if (out_skipped) *out_skipped = skipped;
    return ok + skipped;
}

/* Clear addresses and caches tied to the previous process before discovery
 * in a new attachment. Heap addresses from the old process are not reusable
 * even if its replacement has the same executable name.
 */
void game_reattach_reset(void) {
    reset_world_scene_caches();
    reveal_reset_cache(1);
    g_world = 0;
    g_k_world = 0;
    g_k_char = 0;
    g_k_cam = 0;
    g_k_battle = 0;
    g_saved_pid = 0;
    g_saved_world = 0;
    g_nregions = 0;
    g_nheap = 0;
}

/* Address of the local player's BattleCharacterModel, 0 when the roster is not
 * published yet. Read-only view of the cache under the same lock the scan
 * worker uses. */
uint64_t rr_game_module(void) { return g_module; }
uint64_t rr_game_obj(void) { return g_game; }
uint64_t rr_game_views_updater(void) { return g_views_updater; }
uint64_t rr_game_battle(void) { return g_battle; }
uint64_t rr_game_world(void) { return g_world; }
uint64_t rr_game_aim_updater(void) { return g_aim_updater; }
uint64_t rr_game_battle_model(void) { return g_battle_model; }

static uint64_t find_updater_in_tree_ex(uint64_t obj, const char* want, int depth, uint64_t* vis, int* nvis) {
    if (!PL(obj) || depth > 10 || *nvis >= 256) return 0;
    for (int i = 0; i < *nvis; ++i) if (vis[i] == obj) return 0;
    vis[(*nvis)++] = obj;
    if (u_is(obj, want)) return obj;

    uint64_t klass = u_klass(obj);
    char nm[96] = {0};
    if (!PL(klass) || !u_class_name(klass, nm, sizeof(nm))) return 0;

    if (strcmp(nm, "CompositeUpdater") == 0) {
        uint64_t list = rr_u64(obj + 0x10);
        uint64_t items = PL(list) ? rr_u64(list + 0x10) : 0;
        int32_t sz = PL(list) ? rr_i32(list + 0x18) : 0;
        if (PL(items) && sz > 0 && sz <= 128) {
            for (int32_t i = 0; i < sz; ++i) {
                uint64_t child = rr_u64(items + 0x20 + (uint64_t)i * 8);
                uint64_t hit = find_updater_in_tree_ex(child, want, depth + 1, vis, nvis);
                if (hit) return hit;
            }
        }
        return 0;
    }
    if (strncmp(nm, "List`1", 6) == 0) {
        uint64_t items = rr_u64(obj + 0x10);
        int32_t sz = rr_i32(obj + 0x18);
        if (PL(items) && sz > 0 && sz <= 128) {
            for (int32_t i = 0; i < sz; ++i) {
                uint64_t child = rr_u64(items + 0x20 + (uint64_t)i * 8);
                uint64_t hit = find_updater_in_tree_ex(child, want, depth + 1, vis, nvis);
                if (hit) return hit;
            }
        }
        return 0;
    }
    if (strstr(nm, "[]") != NULL) {
        int32_t sz = rr_i32(obj + 0x18);
        if (sz > 0 && sz <= 128) {
            for (int32_t i = 0; i < sz; ++i) {
                uint64_t child = rr_u64(obj + 0x20 + (uint64_t)i * 8);
                uint64_t hit = find_updater_in_tree_ex(child, want, depth + 1, vis, nvis);
                if (hit) return hit;
            }
        }
        return 0;
    }

    uint32_t isz = 0;
    if (!rr_read(klass + U_CLASS_INST_SIZE, &isz, 4) || isz < 0x18 || isz > 0x200) isz = 0x110;
    for (uint16_t off = 0x10; off + 8 <= isz && off <= 0x100; off += 8) {
        uint64_t fld = rr_u64(obj + off);
        if (!PL(fld)) continue;
        if (u_is(fld, want)) return fld;
        uint64_t fk = u_klass(fld);
        char fnm[96] = {0};
        if (!PL(fk) || !u_class_name(fk, fnm, sizeof(fnm))) continue;
        if (strstr(fnm, "Updater") != NULL || strncmp(fnm, "List`1", 6) == 0 || strstr(fnm, "[]") != NULL) {
            uint64_t hit = find_updater_in_tree_ex(fld, want, depth + 1, vis, nvis);
            if (hit) return hit;
        }
    }
    return 0;
}

static uint64_t find_updater_in_tree(uint64_t obj, const char* want, int depth) {
    uint64_t vis[256];
    int nvis = 0;
    return find_updater_in_tree_ex(obj, want, depth, vis, &nvis);
}

static uint64_t find_battle_screen_view_ex(uint64_t* out_player_updater) {
    if (out_player_updater) *out_player_updater = 0;
    uint64_t beu = g_views_updater;
    if (!PL(beu) || !u_is(beu, "BattleEntitiesUpdater")) return 0;

    int32_t eid = rr_game_local_eid();
    if (eid >= 0) {
        uint64_t dict = rr_u64(beu + RR_OFF_VIEWS_ENTITY_UPDATERS);
        uint64_t entries = PL(dict) ? rr_u64(dict + 0x18) : 0;
        int32_t cap = PL(entries) ? rr_i32(entries + 0x18) : 0;
        if (cap > 0 && cap <= 512) {
            for (int32_t i = 0; i < cap; ++i) {
                uint64_t row = entries + 0x20 + (uint64_t)i * 0x18;
                if (rr_i32(row) < 0) continue;
                int32_t k = rr_i32(row + 0x08);
                if (k != eid) continue;
                uint64_t val = rr_u64(row + 0x10);
                if (!PL(val)) break;
                if (u_is(val, "PlayerSexEntityViewUpdater")) {
                    if (out_player_updater) *out_player_updater = val;
                    uint64_t bsv = rr_u64(val + RR_OFF_PEVU_BSV);
                    if (PL(bsv) && u_is(bsv, "BattleScreenView")) return bsv;
                } else if (u_is(val, "PlayerEntityViewUpdater")) {
                    if (out_player_updater) *out_player_updater = val;
                    /* Scan common offsets on PlayerEntityViewUpdater for BattleScreenView */
                    for (uint16_t off = 0x10; off <= 0x100; off += 8) {
                        uint64_t cand = rr_u64(val + off);
                        if (PL(cand) && u_is(cand, "BattleScreenView")) return cand;
                    }
                }
                break;
            }
        }
    }
    return 0;
}

static uint64_t find_battle_screen_view(void) {
    return find_battle_screen_view_ex(NULL);
}

void rr_fov_tick(void) {
    static uint64_t s_world = 0;
    static uint64_t s_beu = 0;
    static uint64_t s_bsv = 0;
    static uint64_t s_vcams[8] = {0};
    static uint64_t s_vcam_klass = 0;
    static float    s_orig_fov[8] = {0};
    static uint64_t s_sprint_shake = 0;
    static uint64_t s_ss_klass = 0;
    static float    s_orig_sprint_max = 0.0f;
    static float    s_orig_sprint_min = 0.0f;
    static int      s_applied = 0;
    static DWORD    s_last_scan = 0;
    static DWORD    s_last_ss_scan = 0;
    static uint64_t s_ss_cam = 0;

    static const uint16_t k_vcam_offs[8] = {
        RR_OFF_BSV_ARMED_CAM, 0xE0, 0xE8, RR_OFF_BSV_SPRINT_CAM, 0xF8, 0x100, 0x108, 0x110
    };

    BR_Config* cfg = br_get();
    if (!cfg) return;

    if (!PL(g_world) || !PL(g_views_updater) || g_world != s_world || g_views_updater != s_beu) {
        s_world = g_world;
        s_beu = g_views_updater;
        s_bsv = 0;
        s_sprint_shake = 0;
        s_ss_cam = 0;
        s_applied = 0;
        memset(s_vcams, 0, sizeof(s_vcams));
        memset(s_orig_fov, 0, sizeof(s_orig_fov));
        if (!PL(g_world) || !PL(g_views_updater)) return;
    }

    if (!cfg->fov_changer_on && !s_applied) return;

    DWORD now = GetTickCount();
    if (!PL(s_bsv) || now - s_last_scan > 2000) {
        s_last_scan = now;
        uint64_t p_upd = 0;
        uint64_t bsv = (PL(s_bsv) && u_is(s_bsv, "BattleScreenView")) ? s_bsv : find_battle_screen_view_ex(&p_upd);
        if (bsv != s_bsv) {
            s_bsv = bsv;
            s_applied = 0;
            s_sprint_shake = 0;
            s_ss_cam = 0;
            s_last_ss_scan = 0;
            memset(s_vcams, 0, sizeof(s_vcams));
            memset(s_orig_fov, 0, sizeof(s_orig_fov));
            if (PL(bsv)) {
                for (int i = 0; i < 8; ++i) {
                    uint64_t vc = rr_u64(bsv + k_vcam_offs[i]);
                    if (PL(vc) && u_is(vc, "CinemachineVirtualCamera")) {
                        if (!s_vcam_klass) s_vcam_klass = rr_u64(vc);
                        s_vcams[i] = vc;
                        float f = rr_f32(vc + RR_OFF_VCAM_LENS);
                        s_orig_fov[i] = (f >= 25.0f && f <= 140.0f) ? f : 60.0f;
                    }
                }
            }
        }
    }
    if (PL(s_bsv) && !PL(s_sprint_shake) && (now - s_last_ss_scan >= 800)) {
        s_last_ss_scan = now;
        uint64_t p_upd = 0;
        find_battle_screen_view_ex(&p_upd);
        if (PL(p_upd)) {
            uint64_t ss = 0;
            if (u_is(p_upd, "PlayerSexEntityViewUpdater")) {
                ss = find_updater_in_tree(rr_u64(p_upd + RR_OFF_PEVU_UPDATER), "SprintCameraShakeUpdater", 0);
            }
            if (!PL(ss)) {
                ss = find_updater_in_tree(p_upd, "SprintCameraShakeUpdater", 0);
            }
            if (PL(ss)) {
                if (!s_ss_klass) s_ss_klass = rr_u64(ss);
                s_sprint_shake = ss;
                s_orig_sprint_max = rr_f32(ss + RR_OFF_SPRINT_SHAKE_MAX_FOV);
                s_orig_sprint_min = rr_f32(ss + RR_OFF_SPRINT_SHAKE_MIN_FOV);
                uint64_t sc = rr_u64(ss + 0x18);
                if (PL(sc) && u_is(sc, "CinemachineVirtualCamera")) s_ss_cam = sc;
            }
        }
    }
    if (!PL(s_bsv)) return;

    if (!cfg->fov_changer_on) {
        if (s_applied) {
            for (int i = 0; i < 8; ++i) {
                if (PL(s_vcams[i]) && (!s_vcam_klass || rr_u64(s_vcams[i]) == s_vcam_klass)) {
                    rr_write(s_vcams[i] + RR_OFF_VCAM_LENS, &s_orig_fov[i], sizeof(float));
                }
            }
            if (PL(s_sprint_shake) && (!s_ss_klass || rr_u64(s_sprint_shake) == s_ss_klass)) {
                rr_write(s_sprint_shake + RR_OFF_SPRINT_SHAKE_MAX_FOV, &s_orig_sprint_max, sizeof(float));
                rr_write(s_sprint_shake + RR_OFF_SPRINT_SHAKE_MIN_FOV, &s_orig_sprint_min, sizeof(float));
            }
            s_applied = 0;
        }
        return;
    }

    float target = (float)cfg->fov_value;
    if (target < 50.0f) target = 50.0f;
    if (target > 140.0f) target = 140.0f;
    for (int i = 0; i < 8; ++i) {
        if (!PL(s_vcams[i])) continue;
        if (s_vcam_klass && rr_u64(s_vcams[i]) != s_vcam_klass) { s_vcams[i] = 0; continue; }
        rr_write(s_vcams[i] + RR_OFF_VCAM_LENS, &target, sizeof(float));
        /* Also mirror CinemachineVirtualCamera.m_State.Lens.FieldOfView (0x108 + 0x0)
         * so intermediate Cinemachine blends during sprint transitions never dip FOV. */
        float st_fov = rr_f32(s_vcams[i] + 0x108);
        if (st_fov >= 20.0f && st_fov <= 150.0f) {
            rr_write(s_vcams[i] + 0x108, &target, sizeof(float));
        }
    }
    if (PL(s_sprint_shake)) {
        if (s_ss_klass && rr_u64(s_sprint_shake) != s_ss_klass) {
            s_sprint_shake = 0;
            s_ss_cam = 0;
        } else {
            rr_write(s_sprint_shake + RR_OFF_SPRINT_SHAKE_MAX_FOV, &target, sizeof(float));
            rr_write(s_sprint_shake + RR_OFF_SPRINT_SHAKE_MIN_FOV, &target, sizeof(float));
            if (PL(s_ss_cam) && (!s_vcam_klass || rr_u64(s_ss_cam) == s_vcam_klass)) {
                rr_write(s_ss_cam + RR_OFF_VCAM_LENS, &target, sizeof(float));
                float st_fov = rr_f32(s_ss_cam + 0x108);
                if (st_fov >= 20.0f && st_fov <= 150.0f) {
                    rr_write(s_ss_cam + 0x108, &target, sizeof(float));
                }
            }
        }
    }
    s_applied = 1;
}

static int resolve_vcam_transform(uint64_t vcam, uint64_t* out_h, uint64_t* out_matrices, uint64_t* out_parents, int32_t* out_idx) {
    if (!PL(vcam)) return 0;
    uint64_t native_comp = rr_u64(vcam + 0x10);
    if (!PL(native_comp)) return 0;
    static const uint16_t k_go_offs[4] = { 0x30, 0x28, 0x20, 0x38 };
    for (int g = 0; g < 4; ++g) {
        uint64_t native_go = rr_u64(native_comp + k_go_offs[g]);
        if (!PL(native_go)) continue;
        uint64_t comp_arr  = rr_u64(native_go + 0x20);
        int32_t  comp_cnt  = rr_i32(native_go + 0x30);
        if (!PL(comp_arr) || comp_cnt < 1 || comp_cnt > 128) continue;
        uint64_t native_tr = rr_u64(comp_arr + 0x08);
        uint64_t h         = PL(native_tr) ? rr_u64(native_tr + 0x28) : 0;
        int32_t  idx       = PL(native_tr) ? rr_i32(native_tr + 0x30) : -1;
        int32_t  cap       = PL(h)         ? rr_i32(h + 0x10) : 0;
        uint64_t matrices  = PL(h)         ? rr_u64(h + 0x18) : 0;
        uint64_t parents   = PL(h)         ? rr_u64(h + 0x20) : 0;
        uint64_t pointers  = PL(h)         ? rr_u64(h + 0x30) : 0;
        if (!PL(matrices) || !PL(parents) || !PL(pointers) || cap <= 0 || cap > 4096 || idx < 0 || idx >= cap) continue;
        if (rr_u64(pointers + (uint64_t)idx * 8) != native_tr) continue;
        *out_h = h;
        *out_matrices = matrices;
        *out_parents = parents;
        *out_idx = idx;
        return 1;
    }
    return 0;
}

static void quat_mul(const float a[4], const float b[4], float out[4]) {
    out[0] = a[3]*b[0] + a[0]*b[3] + a[1]*b[2] - a[2]*b[1];
    out[1] = a[3]*b[1] - a[0]*b[2] + a[1]*b[3] + a[2]*b[0];
    out[2] = a[3]*b[2] + a[0]*b[1] - a[1]*b[0] + a[2]*b[3];
    out[3] = a[3]*b[3] - a[0]*b[0] - a[1]*b[1] - a[2]*b[2];
}

static RR_V3 quat_rot_v3(const float q[4], RR_V3 v) {
    float tx = 2.0f * (q[1] * v.z - q[2] * v.y);
    float ty = 2.0f * (q[2] * v.x - q[0] * v.z);
    float tz = 2.0f * (q[0] * v.y - q[1] * v.x);
    RR_V3 r;
    r.x = v.x + q[3] * tx + (q[1] * tz - q[2] * ty);
    r.y = v.y + q[3] * ty + (q[2] * tx - q[0] * tz);
    r.z = v.z + q[3] * tz + (q[0] * ty - q[1] * tx);
    return r;
}

static void compute_parent_world_pose(uint64_t matrices, uint64_t parents, int32_t idx, RR_V3* out_pos, float out_rot[4]) {
    int32_t chain[32];
    int n = 0;
    int32_t p = rr_i32(parents + (uint64_t)idx * 4);
    while (p >= 0 && p < 4096 && n < 32) {
        chain[n++] = p;
        p = rr_i32(parents + (uint64_t)p * 4);
    }
    RR_V3 wpos = {0, 0, 0};
    float wrot[4] = {0, 0, 0, 1};
    for (int i = n - 1; i >= 0; --i) {
        uint8_t trs[0x30];
        if (!rr_read(matrices + (uint64_t)chain[i] * 0x30, trs, sizeof(trs))) break;
        RR_V3 lp; float lq[4];
        memcpy(&lp, trs + 0x00, sizeof(lp));
        memcpy(lq,  trs + 0x10, sizeof(lq));
        RR_V3 rp = quat_rot_v3(wrot, lp);
        wpos.x += rp.x; wpos.y += rp.y; wpos.z += rp.z;
        float nr[4];
        quat_mul(wrot, lq, nr);
        memcpy(wrot, nr, sizeof(wrot));
    }
    *out_pos = wpos;
    memcpy(out_rot, wrot, sizeof(wrot));
}

static void euler_to_quat(float pitch_deg, float yaw_deg, float q_out[4]) {
    const float d2r = 0.017453292519943295f * 0.5f;
    float p = pitch_deg * d2r;
    float y = yaw_deg * d2r;
    float sp = sinf(p), cp = cosf(p);
    float sy = sinf(y), cy = cosf(y);
    /* Unity Y-X-Z intrinsic (pitch around X, yaw around Y, roll=0) */
    q_out[0] = sp * cy;  /* x */
    q_out[1] = cp * sy;  /* y */
    q_out[2] = -sp * sy; /* z */
    q_out[3] = cp * cy;  /* w */
}

static volatile LONG g_fc_mdx = 0;
static volatile LONG g_fc_mdy = 0;

void rr_freecam_add_mouse(long dx, long dy) {
    if (dx) InterlockedExchangeAdd(&g_fc_mdx, dx);
    if (dy) InterlockedExchangeAdd(&g_fc_mdy, dy);
}

void rr_freecam_tick(void) {
    static uint64_t s_world = 0;
    static uint64_t s_beu = 0;
    static uint64_t s_bsv = 0;
    static uint64_t s_vcam = 0;
    static uint64_t s_vcam_klass = 0;
    static uint64_t s_sprint_vcam = 0;
    static uint64_t s_h = 0;
    static uint64_t s_matrices = 0;
    static uint64_t s_parents = 0;
    static int32_t  s_tr_idx = -1;
    static uint64_t s_sh = 0, s_smatrices = 0, s_sparents = 0;
    static int32_t  s_str_idx = -1;
    static uint64_t s_orig_follow = 0;
    static uint64_t s_orig_lookat = 0;
    static uint64_t s_orig_sfollow = 0;
    static uint64_t s_orig_slookat = 0;
    static int32_t  s_orig_sprint_prio = 0;
    static RR_V3    s_orig_pos = {0};
    static float    s_orig_rot[4] = {0, 0, 0, 1};
    static RR_V3    s_orig_spos = {0};
    static float    s_orig_srot[4] = {0, 0, 0, 1};
    static int      s_have_orig = 0;
    static int      s_have_sorig = 0;
    static int      s_active = 0;
    static RR_V3    s_wpos = {0};
    static float    s_yaw = 0.0f;
    static float    s_pitch = 0.0f;
    static LARGE_INTEGER s_qpc_prev = {0};
    static double   s_qpc_inv_freq = 0.0;
    static DWORD    s_last_scan = 0;
    static DWORD    s_last_parent = 0;
    static RR_V3    s_ppos = {0};
    static float    s_prot[4] = {0, 0, 0, 1};
    static RR_V3    s_sppos = {0};
    static float    s_sprot[4] = {0, 0, 0, 1};
    static float    s_orig_yaw_in = 0.0f, s_orig_pitch_in = 0.0f, s_orig_roll_in = 0.0f;
    static float    s_orig_qrot_in[4] = {0, 0, 0, 1};
    static int      s_have_rot_in = 0;

    BR_Config* cfg = br_get();
    if (!cfg) return;

    if (s_qpc_inv_freq == 0.0) {
        LARGE_INTEGER freq;
        QueryPerformanceFrequency(&freq);
        s_qpc_inv_freq = freq.QuadPart > 0 ? (1.0 / (double)freq.QuadPart) : 0.0;
    }

    LONG raw_dx = InterlockedExchange(&g_fc_mdx, 0);
    LONG raw_dy = InterlockedExchange(&g_fc_mdy, 0);

    if (!PL(g_world) || !PL(g_views_updater) || g_world != s_world || g_views_updater != s_beu) {
        s_world = g_world;
        s_beu = g_views_updater;
        s_bsv = 0; s_vcam = 0; s_sprint_vcam = 0;
        s_h = 0; s_matrices = 0; s_parents = 0; s_tr_idx = -1;
        s_sh = 0; s_smatrices = 0; s_sparents = 0; s_str_idx = -1;
        s_have_orig = 0; s_have_sorig = 0; s_active = 0;
        s_qpc_prev.QuadPart = 0;
        if (!PL(g_world) || !PL(g_views_updater)) return;
    }

    if (!cfg->freecam_on && !s_active) {
        s_qpc_prev.QuadPart = 0;
        return;
    }

    DWORD now = GetTickCount();
    if (!PL(s_vcam) || !PL(s_matrices) || now - s_last_scan > 2000) {
        s_last_scan = now;
        uint64_t bsv = (PL(s_bsv) && u_is(s_bsv, "BattleScreenView")) ? s_bsv : find_battle_screen_view();
        uint64_t vc  = PL(bsv) ? rr_u64(bsv + RR_OFF_BSV_ARMED_CAM) : 0; /* ArmedCharacterCamera */
        uint64_t svc = PL(bsv) ? rr_u64(bsv + RR_OFF_BSV_SPRINT_CAM) : 0; /* SprintCamera */
        if (vc != s_vcam || !PL(s_matrices)) {
            s_bsv = bsv;
            s_vcam = (PL(vc) && u_is(vc, "CinemachineVirtualCamera")) ? vc : 0;
            s_sprint_vcam = (PL(svc) && u_is(svc, "CinemachineVirtualCamera")) ? svc : 0;
            s_h = 0; s_matrices = 0; s_parents = 0; s_tr_idx = -1;
            s_sh = 0; s_smatrices = 0; s_sparents = 0; s_str_idx = -1;
            s_have_orig = 0; s_have_sorig = 0; s_active = 0;
            if (PL(s_vcam)) {
                resolve_vcam_transform(s_vcam, &s_h, &s_matrices, &s_parents, &s_tr_idx);
            }
            if (PL(s_sprint_vcam)) {
                resolve_vcam_transform(s_sprint_vcam, &s_sh, &s_smatrices, &s_sparents, &s_str_idx);
            }
        } else if (svc != s_sprint_vcam || (PL(s_sprint_vcam) && !PL(s_smatrices))) {
            s_sprint_vcam = (PL(svc) && u_is(svc, "CinemachineVirtualCamera")) ? svc : 0;
            s_sh = 0; s_smatrices = 0; s_sparents = 0; s_str_idx = -1;
            s_have_sorig = 0;
            if (PL(s_sprint_vcam)) {
                resolve_vcam_transform(s_sprint_vcam, &s_sh, &s_smatrices, &s_sparents, &s_str_idx);
            }
        }
    }

    if (!PL(s_vcam) || !PL(s_matrices) || !PL(s_parents) || s_tr_idx < 0) {
        s_have_orig = 0; s_have_sorig = 0; s_active = 0; return;
    }
    if (!s_vcam_klass) s_vcam_klass = rr_u64(s_vcam);
    if (s_vcam_klass && rr_u64(s_vcam) != s_vcam_klass) {
        s_vcam = 0; s_matrices = 0; s_have_orig = 0; s_have_sorig = 0; s_active = 0; return;
    }

    uint64_t tr_base = s_matrices + (uint64_t)s_tr_idx * 0x30;
    int have_sprint_tr = (PL(s_sprint_vcam) && PL(s_smatrices) && PL(s_sparents) && s_str_idx >= 0);
    uint64_t str_base = have_sprint_tr ? (s_smatrices + (uint64_t)s_str_idx * 0x30) : 0;

    uint64_t bm = g_battle_model;
    if (!PL(bm) && PL(g_views_updater)) {
        uint64_t cand = rr_u64(g_views_updater + RR_OFF_VIEWS_MODEL);
        if (u_is(cand, "BattleModel")) bm = cand;
    }

    if (!cfg->freecam_on) {
        if (s_active && s_have_orig) {
            rr_write(s_vcam + RR_OFF_VCAM_FOLLOW, &s_orig_follow, sizeof(uint64_t));
            rr_write(s_vcam + RR_OFF_VCAM_LOOKAT, &s_orig_lookat, sizeof(uint64_t));
            rr_write(tr_base + 0x00, &s_orig_pos, sizeof(s_orig_pos));
            rr_write(tr_base + 0x10, s_orig_rot, sizeof(s_orig_rot));
            if (PL(s_sprint_vcam)) {
                if (s_have_sorig) {
                    rr_write(s_sprint_vcam + RR_OFF_VCAM_FOLLOW, &s_orig_sfollow, sizeof(uint64_t));
                    rr_write(s_sprint_vcam + RR_OFF_VCAM_LOOKAT, &s_orig_slookat, sizeof(uint64_t));
                    if (have_sprint_tr) {
                        rr_write(str_base + 0x00, &s_orig_spos, sizeof(s_orig_spos));
                        rr_write(str_base + 0x10, s_orig_srot, sizeof(s_orig_srot));
                    }
                }
                if (!cfg->fov_changer_on) {
                    rr_write(s_sprint_vcam + 0x3C, &s_orig_sprint_prio, sizeof(int32_t));
                }
            }
            s_active = 0;
            s_have_orig = 0;
            s_have_sorig = 0;
            s_have_rot_in = 0;
        }
        s_qpc_prev.QuadPart = 0;
        return;
    }

    if (!s_active) {
        s_have_rot_in = 0;
        if (PL(bm)) {
            uint64_t rot_in = rr_u64(bm + RR_OFF_BATTLE_ROT_IN); /* BattleModel.PlayerRotationInput */
            if (PL(rot_in) &&
                rr_read(rot_in + RR_OFF_ROT_IN_YAW, &s_orig_yaw_in, sizeof(float)) &&
                rr_read(rot_in + RR_OFF_ROT_IN_PITCH, &s_orig_pitch_in, sizeof(float)) &&
                rr_read(rot_in + RR_OFF_ROT_IN_ROLL, &s_orig_roll_in, sizeof(float)) &&
                rr_read(rot_in + RR_OFF_ROT_IN_QROT, s_orig_qrot_in, sizeof(s_orig_qrot_in))) {
                s_have_rot_in = 1;
            }
        }
        s_orig_follow = rr_u64(s_vcam + RR_OFF_VCAM_FOLLOW);
        s_orig_lookat = rr_u64(s_vcam + RR_OFF_VCAM_LOOKAT);
        if (PL(s_sprint_vcam)) {
            s_orig_sprint_prio = rr_i32(s_sprint_vcam + 0x3C);
            s_orig_sfollow = rr_u64(s_sprint_vcam + RR_OFF_VCAM_FOLLOW);
            s_orig_slookat = rr_u64(s_sprint_vcam + RR_OFF_VCAM_LOOKAT);
            if (have_sprint_tr) {
                rr_read(str_base + 0x00, &s_orig_spos, sizeof(s_orig_spos));
                rr_read(str_base + 0x10, s_orig_srot, sizeof(s_orig_srot));
                s_have_sorig = 1;
            }
        }
        rr_read(tr_base + 0x00, &s_orig_pos, sizeof(s_orig_pos));
        rr_read(tr_base + 0x10, s_orig_rot, sizeof(s_orig_rot));
        s_have_orig = 1;

        compute_parent_world_pose(s_matrices, s_parents, s_tr_idx, &s_ppos, s_prot);
        if (have_sprint_tr) {
            compute_parent_world_pose(s_smatrices, s_sparents, s_str_idx, &s_sppos, s_sprot);
        }
        s_last_parent = now;

        RR_V3 rp = quat_rot_v3(s_prot, s_orig_pos);
        s_wpos.x = s_ppos.x + rp.x; s_wpos.y = s_ppos.y + rp.y; s_wpos.z = s_ppos.z + rp.z;
        s_yaw = 0.0f; s_pitch = 0.0f;

        if (PL(g_cam_obj)) {
            RR_V3 cpos = {0}, cfwd = {0};
            if (rr_read(g_cam_obj + 0x10, &cpos, sizeof(cpos)) &&
                (fabsf(cpos.x) > 0.01f || fabsf(cpos.y) > 0.01f || fabsf(cpos.z) > 0.01f)) {
                s_wpos = cpos;
            }
            if (rr_read(g_cam_obj + 0x3C, &cfwd, sizeof(cfwd))) {
                float len2 = cfwd.x * cfwd.x + cfwd.y * cfwd.y + cfwd.z * cfwd.z;
                if (len2 > 0.1f) {
                    const float r2d = 57.2957795f;
                    s_yaw = atan2f(cfwd.x, cfwd.z) * r2d;
                    float horiz = sqrtf(cfwd.x * cfwd.x + cfwd.z * cfwd.z);
                    s_pitch = -atan2f(cfwd.y, horiz) * r2d;
                }
            }
        }
        uint64_t zero_ptr = 0;
        rr_write(s_vcam + RR_OFF_VCAM_FOLLOW, &zero_ptr, sizeof(uint64_t));
        rr_write(s_vcam + RR_OFF_VCAM_LOOKAT, &zero_ptr, sizeof(uint64_t));
        if (PL(s_sprint_vcam)) {
            rr_write(s_sprint_vcam + RR_OFF_VCAM_FOLLOW, &zero_ptr, sizeof(uint64_t));
            rr_write(s_sprint_vcam + RR_OFF_VCAM_LOOKAT, &zero_ptr, sizeof(uint64_t));
            int32_t low_prio = rr_i32(s_vcam + 0x3C) - 10;
            rr_write(s_sprint_vcam + 0x3C, &low_prio, sizeof(int32_t));
        }
        s_active = 1;
        QueryPerformanceCounter(&s_qpc_prev);
    }

    LARGE_INTEGER qnow;
    QueryPerformanceCounter(&qnow);
    float dt = (s_qpc_prev.QuadPart > 0 && qnow.QuadPart > s_qpc_prev.QuadPart)
        ? (float)((double)(qnow.QuadPart - s_qpc_prev.QuadPart) * s_qpc_inv_freq)
        : 0.0f;
    if (dt > 0.05f) dt = 0.05f;
    s_qpc_prev = qnow;

    if (PL(bm)) {
        /* Freeze in-game character movement and look while freecam is active. */
        float zero_v4[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        uint8_t zero_b = 0;
        uint64_t move_in = rr_u64(bm + RR_OFF_BATTLE_MOVE_IN); /* BattleModel.PlayerMovementInput */
        if (PL(move_in)) rr_write(move_in + 0x10, zero_v4, 8);
        uint64_t bat_in = rr_u64(bm + RR_OFF_BATTLE_INPUT); /* BattleModel.BattleInputModel */
        if (PL(bat_in)) {
            rr_write(bat_in + 0x10, zero_v4, 16); /* _moveDirection + _lookDirection */
            rr_write(bat_in + RR_OFF_BATTLE_IN_JUMP, &zero_b, 1);  /* IsJump */
        }
        if (s_have_rot_in) {
            uint64_t rot_in = rr_u64(bm + RR_OFF_BATTLE_ROT_IN); /* BattleModel.PlayerRotationInput */
            if (PL(rot_in)) {
                rr_write(rot_in + RR_OFF_ROT_IN_YAW, &s_orig_yaw_in, sizeof(float));
                rr_write(rot_in + RR_OFF_ROT_IN_PITCH, &s_orig_pitch_in, sizeof(float));
                rr_write(rot_in + RR_OFF_ROT_IN_ROLL, &s_orig_roll_in, sizeof(float));
                rr_write(rot_in + RR_OFF_ROT_IN_QROT, s_orig_qrot_in, sizeof(s_orig_qrot_in));
                rr_write(rot_in + RR_OFF_ROT_IN_LOOK, zero_v4, 8); /* Look */
            }
        }
    }

    if (!cfg->menu_open && dt > 0.0f) {
        /* Rotate camera with mouse + I/K (pitch) and J/L (yaw) */
        const float mouse_sens = 0.15f;
        s_yaw   += (float)raw_dx * mouse_sens;
        s_pitch += (float)raw_dy * mouse_sens;

        float rot_spd = 90.0f * dt;
        if (GetAsyncKeyState('J') & 0x8000) s_yaw   -= rot_spd;
        if (GetAsyncKeyState('L') & 0x8000) s_yaw   += rot_spd;
        if (GetAsyncKeyState('I') & 0x8000) s_pitch -= rot_spd;
        if (GetAsyncKeyState('K') & 0x8000) s_pitch += rot_spd;
        if (s_pitch >  89.0f) s_pitch =  89.0f;
        if (s_pitch < -89.0f) s_pitch = -89.0f;

        float spd = (float)(cfg->freecam_speed > 0 ? cfg->freecam_speed : 20);
        if (GetAsyncKeyState(VK_SHIFT) & 0x8000) spd *= 2.5f;
        float step = spd * dt;

        const float d2r = 0.017453292519943295f;
        float yr = s_yaw * d2r, pr = s_pitch * d2r;
        float cp = cosf(pr);
        RR_V3 fwd   = { sinf(yr) * cp, -sinf(pr), cosf(yr) * cp };
        RR_V3 right = { cosf(yr), 0.0f, -sinf(yr) };

        float mf = 0.0f, mr = 0.0f, mu = 0.0f;
        if (GetAsyncKeyState('W') & 0x8000 || GetAsyncKeyState(VK_UP) & 0x8000)    mf += step;
        if (GetAsyncKeyState('S') & 0x8000 || GetAsyncKeyState(VK_DOWN) & 0x8000)  mf -= step;
        if (GetAsyncKeyState('D') & 0x8000 || GetAsyncKeyState(VK_RIGHT) & 0x8000) mr += step;
        if (GetAsyncKeyState('A') & 0x8000 || GetAsyncKeyState(VK_LEFT) & 0x8000)  mr -= step;
        if (GetAsyncKeyState(VK_SPACE) & 0x8000 || GetAsyncKeyState('E') & 0x8000 || GetAsyncKeyState(VK_PRIOR) & 0x8000) mu += step;
        if (GetAsyncKeyState(VK_CONTROL) & 0x8000 || GetAsyncKeyState('Q') & 0x8000 || GetAsyncKeyState(VK_NEXT) & 0x8000) mu -= step;

        s_wpos.x += fwd.x * mf + right.x * mr;
        s_wpos.y += fwd.y * mf + mu;
        s_wpos.z += fwd.z * mf + right.z * mr;
    }

    if (now - s_last_parent > 500) {
        s_last_parent = now;
        uint64_t zero_ptr = 0;
        rr_write(s_vcam + RR_OFF_VCAM_FOLLOW, &zero_ptr, sizeof(uint64_t));
        rr_write(s_vcam + RR_OFF_VCAM_LOOKAT, &zero_ptr, sizeof(uint64_t));
        compute_parent_world_pose(s_matrices, s_parents, s_tr_idx, &s_ppos, s_prot);
        if (PL(s_sprint_vcam)) {
            rr_write(s_sprint_vcam + RR_OFF_VCAM_FOLLOW, &zero_ptr, sizeof(uint64_t));
            rr_write(s_sprint_vcam + RR_OFF_VCAM_LOOKAT, &zero_ptr, sizeof(uint64_t));
            int32_t low_prio = rr_i32(s_vcam + 0x3C) - 10;
            rr_write(s_sprint_vcam + 0x3C, &low_prio, sizeof(int32_t));
            if (have_sprint_tr) {
                compute_parent_world_pose(s_smatrices, s_sparents, s_str_idx, &s_sppos, s_sprot);
            }
        }
    }

    /* Convert desired world pose into ArmedCharacterCamera's local space using cached parent */
    float prot_inv[4] = { -s_prot[0], -s_prot[1], -s_prot[2], s_prot[3] };
    RR_V3 delta = { s_wpos.x - s_ppos.x, s_wpos.y - s_ppos.y, s_wpos.z - s_ppos.z };
    RR_V3 lpos = quat_rot_v3(prot_inv, delta);

    float wq[4], lq[4];
    euler_to_quat(s_pitch, s_yaw, wq);
    quat_mul(prot_inv, wq, lq);

    rr_write(tr_base + 0x00, &lpos, sizeof(lpos));
    rr_write(tr_base + 0x10, lq, sizeof(lq));

    if (have_sprint_tr) {
        float sprot_inv[4] = { -s_sprot[0], -s_sprot[1], -s_sprot[2], s_sprot[3] };
        RR_V3 sdelta = { s_wpos.x - s_sppos.x, s_wpos.y - s_sppos.y, s_wpos.z - s_sppos.z };
        RR_V3 slpos = quat_rot_v3(sprot_inv, sdelta);
        float slq[4];
        quat_mul(sprot_inv, wq, slq);
        rr_write(str_base + 0x00, &slpos, sizeof(slpos));
        rr_write(str_base + 0x10, slq, sizeof(slq));
    }
}

/* =========================================================================
 * Weapon spread, fire state and No Spread
 *
 * Everything here reads the local character only, verifies the owning class
 * before touching a field, and reports what it could not resolve instead of
 * substituting a plausible number.
 * ========================================================================= */

/* Resolve BattleCharacterPrivateModel for the local character. 0 = not ours
 * or not reachable this frame; the private model only exists for the local
 * player, which is what keeps every write below off other characters. */
static uint64_t local_private_model(uint64_t* out_char) {
    uint64_t ch = rr_local_player();
    if (!PL(ch) || !u_is(ch, "BattleCharacterModel")) return 0;
    uint64_t priv = rr_u64(ch + RR_OFF_CHAR_PRIVATE);
    if (!PL(priv) || !u_is(priv, "BattleCharacterPrivateModel")) return 0;
    if (out_char) *out_char = ch;
    return priv;
}

static uint64_t local_spread_args(uint64_t* out_char) {
    uint64_t priv = local_private_model(out_char);
    if (!priv) return 0;
    uint64_t sa = rr_u64(priv + RR_OFF_PRIV_SPREAD_ARGS);
    if (!PL(sa) || !u_is(sa, "WeaponSpreadArgsModel")) return 0;
    return sa;
}

int rr_weapon_state(RR_WEAPON_STATE* out) {
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    out->spread_min = -1.0f;
    out->spread_max = -1.0f;

    uint64_t ch = 0;
    uint64_t priv = local_private_model(&ch);
    if (!priv) return 0;
    out->have_private = 1;

    uint64_t sa = rr_u64(priv + RR_OFF_PRIV_SPREAD_ARGS);
    if (PL(sa) && u_is(sa, "WeaponSpreadArgsModel")) {
        uint8_t has = 0;
        float sv = 0.0f;
        if (rr_read(sa + RR_OFF_SPREAD_HAS, &has, 1) &&
            rr_read(sa + RR_OFF_SPREAD_VALUE, &sv, sizeof(sv)) && isfinite(sv)) {
            out->have_spread = 1;
            out->has_spread = has ? 1 : 0;
            out->spread = sv;
        }
        uint64_t st = rr_u64(sa + RR_OFF_SPREAD_STATE);
        if (PL(st) && u_is(st, "WeaponStateSpread")) {
            float mn = 0.0f, mx = 0.0f;
            if (rr_read(st + RR_OFF_STATE_SPREAD_MIN, &mn, sizeof(mn)) &&
                rr_read(st + RR_OFF_STATE_SPREAD_MAX, &mx, sizeof(mx)) &&
                isfinite(mn) && isfinite(mx) && mx >= mn && mn >= 0.0f) {
                out->spread_min = mn;
                out->spread_max = mx;
            }
        }
    }

    uint64_t fire = rr_u64(ch + RR_OFF_CHAR_FIRE);
    if (PL(fire) && u_is(fire, "FireModel")) {
        uint64_t slot = resolve_bool_val_addr(rr_u64(fire + RR_OFF_FIRE_IS_FIRING));
        uint8_t f = 0;
        if (PL(slot) && rr_read(slot, &f, 1)) {
            out->have_fire = 1;
            out->firing = f ? 1 : 0;
        }
    }

    uint64_t reload = rr_u64(ch + RR_OFF_CHAR_WEAPON_RELOAD);
    if (PL(reload) && u_is(reload, "WeaponReloadModel")) {
        /* _state holds a WeaponReloadStateDescription pointer. The idle
         * description's identity is not known from the dump, so this reports
         * only whether a reload end timestamp is pending, which is unambiguous. */
        uint64_t ts_slot = resolve_long_val_addr(rr_u64(reload + RR_OFF_RELOAD_END_TS));
        int64_t end_ts = 0;
        if (PL(ts_slot) && rr_read(ts_slot, &end_ts, sizeof(end_ts))) {
            out->have_reload = 1;
            out->reload_end_ts = end_ts;
        }
    }

    uint64_t aiming = rr_u64(priv + RR_OFF_PRIV_AIMING);
    if (PL(aiming) && u_is(aiming, "AimingModel")) {
        uint64_t slot = resolve_bool_val_addr(rr_u64(aiming + RR_OFF_AIMING_VALUE));
        uint8_t a = 0;
        if (PL(slot) && rr_read(slot, &a, 1)) {
            out->have_aiming = 1;
            out->aiming = a ? 1 : 0;
        }
    }

    out->valid = 1;
    return 1;
}

float rr_weapon_spread_fraction(const RR_WEAPON_STATE* st) {
    /* Spread units are the game's own and are not known to be radians, so the
     * only honest reading is where the current value sits inside the weapon's
     * own Min..Max band for the current stance: 0 = fully settled, 1 = bloomed
     * out. A caller that wants a real cone angle has to calibrate the unit
     * first; see the note in robrun_sdk_offsets.h. */
    if (!st || !st->have_spread) return -1.0f;
    if (!(st->spread_max > st->spread_min) || st->spread_min < 0.0f) return -1.0f;
    float f = (st->spread - st->spread_min) / (st->spread_max - st->spread_min);
    if (!isfinite(f)) return -1.0f;
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return f;
}

int rr_no_spread_tick(int enable) {
    static int s_active = 0;
    static uint8_t s_prev_has = 1;

    uint64_t ch = 0;
    uint64_t sa = local_spread_args(&ch);
    if (!sa) {
        /* Nothing resolved: drop the held state so the next engage re-reads
         * the original HasSpread instead of restoring a stale one. */
        s_active = 0;
        s_prev_has = 1;
        return 0;
    }

    if (!enable) {
        if (s_active) {
            uint8_t restore = s_prev_has ? 1 : 0;
            rr_write(sa + RR_OFF_SPREAD_HAS, &restore, 1);
            s_active = 0;
            s_prev_has = 1;
        }
        return 0;
    }

    if (!s_active) {
        uint8_t has = 1;
        if (rr_read(sa + RR_OFF_SPREAD_HAS, &has, 1)) s_prev_has = has;
        s_active = 1;
    }

    /* The spread value is recomputed from ShotInc and TickDec every weapon
     * tick, so this is held every pass rather than written once. HasSpread is
     * cleared as well: the shot path can skip the offset entirely when the
     * weapon reports no spread, which is cheaper than relying on the offsets
     * being zero at the moment the shot is built. */
    uint8_t zero_b = 0;
    float zero_f = 0.0f;
    float zero3[3] = {0.0f, 0.0f, 0.0f};
    int ok = 0;
    ok |= rr_write(sa + RR_OFF_SPREAD_HAS, &zero_b, 1);
    ok |= rr_write(sa + RR_OFF_SPREAD_VALUE, &zero_f, sizeof(zero_f));
    ok |= rr_write(sa + RR_OFF_SPREAD_SHOT_OFF_X, &zero_f, sizeof(zero_f));
    ok |= rr_write(sa + RR_OFF_SPREAD_SHOT_OFF_Y, &zero_f, sizeof(zero_f));

    /* Keep the weapon's own spread primitive in step, otherwise anything that
     * reads it instead of the args model still sees the bloomed value. */
    uint64_t priv = rr_u64(ch + RR_OFF_CHAR_PRIVATE);
    if (PL(priv) && u_is(priv, "BattleCharacterPrivateModel")) {
        uint64_t slot = resolve_float_val_addr(rr_u64(priv + RR_OFF_PRIV_WEAPON_SPREAD));
        if (PL(slot)) rr_write(slot, &zero_f, sizeof(zero_f));
    }

    /* The crosshair bloom is a separate client-side model. Zeroing it is
     * cosmetic, but a crosshair that still blooms while the shots do not is
     * actively misleading about where the gun is pointing. */
    uint64_t pent = 0;
    if (PL(g_battle_model) && u_is(g_battle_model, "BattleModel")) {
        uint64_t bem = rr_u64(g_battle_model + RR_OFF_BATTLE_ENTITIES);
        if (PL(bem)) pent = rr_u64(bem + RR_OFF_BATTLE_LOCAL_PLAYER);
    }
    if (PL(pent)) {
        uint64_t client = rr_u64(pent + RR_OFF_PLAYER_ENTITY_CLIENT);
        if (PL(client) && u_is(client, "PlayerClientModel")) {
            uint64_t fake = rr_u64(client + RR_OFF_CLIENT_FAKE_SPREAD);
            if (PL(fake) && u_is(fake, "PlayerFakeSpreadModel"))
                rr_write(fake + RR_OFF_FAKE_SPREAD_VALUE, zero3, sizeof(zero3));
        }
    }
    return ok ? 1 : 0;
}

/* =========================================================================
 * Snapshot plausibility
 *
 * A skeleton is only drawable while its joints still describe a person. When
 * the reader stalls, the painted joints keep their old world positions while
 * the camera moves on, and the projection turns them into the screen-filling
 * cage that shows up over whatever happens to be in front of the player.
 * Checking the span catches that frame even when the staleness gate misses it.
 * ========================================================================= */
#define RR_GEOM_MAX_JOINT_RADIUS 3.0f   /* m from the character origin */
#define RR_GEOM_MAX_SPAN         4.5f   /* m across the whole skeleton */

int rr_player_geometry_sane(const RR_PLAYER* p) {
    if (!p) return 0;
    if (!isfinite(p->pos.x) || !isfinite(p->pos.y) || !isfinite(p->pos.z)) return 0;
    if (fabsf(p->pos.x) > 500000.0f || fabsf(p->pos.y) > 500000.0f ||
        fabsf(p->pos.z) > 500000.0f) return 0;
    int n = p->nbones;
    if (n <= 0) return 1;                       /* no skeleton to disbelieve */
    if (n > RR_MAX_BONES) return 0;

    float lo[3] = { 1e30f, 1e30f, 1e30f };
    float hi[3] = { -1e30f, -1e30f, -1e30f };
    int seen = 0;
    for (int i = 0; i < n; ++i) {
        float x = p->bone[i][0], y = p->bone[i][1], z = p->bone[i][2];
        if (!isfinite(x) || !isfinite(y) || !isfinite(z)) continue;
        float dx = x - p->pos.x, dy = y - p->pos.y, dz = z - p->pos.z;
        if (dx * dx + dy * dy + dz * dz > RR_GEOM_MAX_JOINT_RADIUS * RR_GEOM_MAX_JOINT_RADIUS)
            return 0;
        if (x < lo[0]) lo[0] = x;
        if (y < lo[1]) lo[1] = y;
        if (z < lo[2]) lo[2] = z;
        if (x > hi[0]) hi[0] = x;
        if (y > hi[1]) hi[1] = y;
        if (z > hi[2]) hi[2] = z;
        ++seen;
    }
    if (!seen) return 1;
    for (int a = 0; a < 3; ++a) {
        float span = hi[a] - lo[a];
        if (!isfinite(span) || span > RR_GEOM_MAX_SPAN) return 0;
    }
    return 1;
}

int32_t rr_game_local_eid(void) {
    int32_t id = -1; int i;
    if (!g_cs_ready) return -1;
    EnterCriticalSection(&g_cache_cs);
    for (i = 0; i < g_ncache; ++i)
        if (g_cache[i].local) { id = g_cache[i].id; break; }
    LeaveCriticalSection(&g_cache_cs);
    return id;
}

uint64_t rr_local_player(void) {
    uint64_t obj = 0;
    int i;
    if (!g_cs_ready) return 0;
    EnterCriticalSection(&g_cache_cs);
    for (i = 0; i < g_ncache; ++i)
        if (g_cache[i].local) { obj = g_cache[i].obj; break; }
    LeaveCriticalSection(&g_cache_cs);
    return obj;
}

int rr_loot_snapshot(RR_LOOT_ENT* out, int max) {    int total = 0, slot;
    if (!out || max <= 0 || !g_cs_ready) return 0;
    for (slot = 0; slot < 2 && total < max; ++slot) {
        int i, n;
        EnterCriticalSection(&g_cache_cs);
        n = g_nloot[slot];
        if (n > RR_MAX_LOOT) n = RR_MAX_LOOT;
        for (i = 0; i < n && total < max; ++i) {
            const LOOT_CACHE* s = &g_loot[slot][i];
            RR_LOOT_ENT* d = &out[total++];
            memset(d, 0, sizeof(*d));
            d->obj = s->obj; d->desc = s->desc;
            d->loot = s->loot; d->inv = s->inv;
            d->pos_addr = s->pos_addr; d->flag_addr = s->flag_addr;
            d->id = s->id; d->kind = s->kind; d->rarity = s->rarity; d->pos = s->pos;
            strncpy(d->name, s->name, sizeof(d->name) - 1);
        }
        LeaveCriticalSection(&g_cache_cs);
    }
    return total;
}

int rr_loot_refresh(RR_LOOT_DEBUG* dbg) {
    uint64_t dict;
    int used;

    if (dbg) {
        memset(dbg, 0, sizeof(*dbg));
        dbg->world = g_world;
        dbg->entries_nodes = -1;
        dbg->entries_loose = -1;
    }
    if (!PL(g_world)) return 0;

    dict = rr_u64(g_world + RR_OFF_WEM_LOOT_NODES);   /* nodes */
    if (dbg) dbg->dict_nodes = dict;
    if (PL(dict)) {
        used = -1;
        if (rr_read(dict + U_DICT_COUNT, &used, 4) && dbg) dbg->entries_nodes = used;
    }
    dict = rr_u64(g_world + RR_OFF_WEM_RANDOM_LOOT);  /* loose loot */
    if (dbg) dbg->dict_loose = dict;
    if (PL(dict)) {
        used = -1;
        if (rr_read(dict + U_DICT_COUNT, &used, 4) && dbg) dbg->entries_loose = used;
    }

    /* Both kinds, because the caller does not know which one it wants and each
     * one writes only its own slot. */
    cache_loot(1);
    cache_loot(2);

    if (dbg) {
        int s;
        for (s = 0; s < 2; ++s) {
            int seen = g_loot_stat[s][LST_SEEN];
            int emp = g_loot_stat[s][LST_EMPTY];
            int bad = seen - g_nloot[s] - emp;
            if (bad < 0) bad = 0;
            if (s == 0) { dbg->loose_seen = seen; dbg->loose_empty = emp; dbg->loose_bad = bad; }
            else        { dbg->nodes_seen = seen; dbg->nodes_empty = emp; dbg->nodes_bad = bad; }
        }
        dbg->cached = g_nloot[0] + g_nloot[1];
    }
    return g_nloot[0] + g_nloot[1];
}

/* Count a vehicle's seat flags only if every entry can be read and validated.
 * A failed read is unknown, not evidence that the vehicle is empty. */
static int vehicle_seat_count(uint64_t seats, int* occupied) {
    if (!PL(seats) || !class_named(rr_u64(seats), "VehicleSeatsModel")) return 0;
    uint64_t map=rr_u64(seats+RR_OFF_SEATS_DATA);
    if (!PL(map) || !class_named(rr_u64(map), "ReferenceMapData`2")) return 0;
    uint64_t list=rr_u64(map+0x18);
    if (!PL(list) || !class_named(rr_u64(list), "List`1")) return 0;
    int n=-1; uint64_t array=rr_u64(list+0x10), length=0;
    if (!rr_read(list+0x18,&n,4) || n<1 || n>32 || !PL(array) ||
        !rr_read(array+0x18,&length,8) || length<(uint64_t)n || length>256) return 0;
    uint64_t items[32];
    if (!rr_read(array+0x20,items,(size_t)n*sizeof(items[0]))) return 0;
    int count=0;
    for (int i=0;i<n;++i) {
        uint64_t seat=items[i];
        if (!PL(seat) || !class_named(rr_u64(seat),"VehicleSeatData")) return 0;
        uint64_t flag=rr_u64(seat+RR_OFF_SEAT_OCCUPIED);
        uint8_t value=255;
        if (!PL(flag) || !class_named(rr_u64(flag),"BoolData") ||
            !rr_read(flag+0x18,&value,1) || value>1) return 0;
        if (value) {
            uint64_t iddata=rr_u64(seat+RR_OFF_SEAT_ENTITY_ID); int32_t id=-1;
            if (!PL(iddata) || !rr_read(iddata+0x18,&id,4) || id<0) return 0;
            ++count;
        }
    }
    *occupied=count; return 1;
}

static void cache_vehicle_render_root(VEH_CACHE* vehicle, uint64_t transform) {
    if (!u_is(transform, "Transform")) return;
    uint64_t native = rr_u64(transform + 0x10);
    uint64_t hierarchy = PL(native) ? rr_u64(native + 0x28) : 0;
    int index = PL(native) ? rr_i32(native + 0x30) : -1;
    int capacity = PL(hierarchy) ? rr_i32(hierarchy + 0x10) : 0;
    if (capacity <= 0 || capacity > 65536 || index < 0 || index >= capacity) return;
    uint64_t arrays[4];
    if (!rr_read(hierarchy + 0x18, arrays, sizeof(arrays)) || !PL(arrays[0]) ||
        !PL(arrays[1]) || !PL(arrays[3]) || rr_u64(arrays[3] + (uint64_t)index * 8) != native) return;
    int depth = 0;
    while (index >= 0 && index < capacity && depth < RR_VEHICLE_POSE_DEPTH) {
        vehicle->render_trs[depth++] = arrays[0] + (uint64_t)index * sizeof(MESH_TRS);
        if (!rr_read(arrays[1] + (uint64_t)index * sizeof(index), &index, sizeof(index))) return;
    }
    if (index == -1) {
        vehicle->render_depth = depth;
        vehicle->render_transform = transform;
        vehicle->render_native = native;
        vehicle->render_hierarchy = hierarchy;
        vehicle->render_index = rr_i32(native + 0x30);
        vehicle->render_view_at = GetTickCount();
    }
}

/* Match model IDs to the vehicle roots used by the rendered scene. */
static void cache_vehicle_views(VEH_CACHE* vehicles, int count) {
    uint64_t updater=g_views_updater, battle=g_battle;
    if (!views_updater_valid(updater,battle) || rr_u64(battle+RR_OFF_BATTLE_WORLD)!=g_world) return;
    for (int kind=0;kind<2;++kind) {
        uint64_t dict=rr_u64(updater+(kind?RR_OFF_VIEWS_HELICOPTERS:RR_OFF_VIEWS_CARS)), entries=0;
        int n=0,stride=0;
        if (!u_dict(dict,&n,&entries,&stride) || n>4096 || stride!=0x18) continue;
        for (int i=0;i<n;++i) {
            uint8_t entry[0x18]; int32_t id; uint64_t view;
            if (!rr_read(entries+(uint64_t)i*0x18,entry,sizeof(entry))) break;
            memcpy(&id,entry+8,4); memcpy(&view,entry+0x10,8);
            if (!PL(view)) continue;
            int j; for (j=0;j<count;++j) if (vehicles[j].kind==kind && vehicles[j].id==id) break;
            if (j==count || !class_named(rr_u64(view),kind?"HelicopterEntityView":"CarEntityView")) continue;
            if (br_get()->vehicle_chams)
                cache_vehicle_render_root(&vehicles[j], rr_u64(view + (kind ? 0x30 : 0x28)));
#ifdef RR_PORT_DIAGNOSTICS
            if (!br_get()->show_vehicles) continue;
            uint64_t ve=rr_u64(view+0x20);
            if (!PL(ve) || !class_named(rr_u64(ve),"VehicleEntityView")) continue;
            uint64_t marker=rr_u64(ve+0x58);
            if (!PL(marker) || !class_named(rr_u64(marker),"VehicleMarkerRootView")) continue;
            uint64_t tr=rr_u64(marker+0x20);
            if (!PL(tr) || !class_named(rr_u64(tr),"Transform")) continue;
            uint64_t native=rr_u64(tr+0x10), h=PL(native)?rr_u64(native+0x28):0;
            int idx=PL(native)?rr_i32(native+0x30):-1;
            int capacity=PL(h)?rr_i32(h+0x10):0;
            uint64_t pointers=PL(h)?rr_u64(h+0x30):0;
            if (capacity<1 || capacity>2048 || idx<0 || idx>=capacity || !PL(pointers) ||
                rr_u64(pointers+(uint64_t)idx*8)!=native) continue;
            vehicles[j].marker_transform=tr; vehicles[j].marker_native=native;
            vehicles[j].marker_h=h; vehicles[j].marker_idx=idx;
#endif
        }
    }
}

/* Authoritative world dictionaries contain only currently replicated cars and
 * helicopters. Validate both dictionary key and object ID before publishing. */
static void vehicle_owner_role(uint64_t object, int kind, char* role, size_t capacity) {
    if (!capacity) return;
    role[0] = 0;
    uint64_t model = rr_u64(object + (kind ? RR_OFF_HELI_OWNER_ROLE : RR_OFF_CAR_OWNER_ROLE));
    if (!u_is(model, "PrimitiveModel`1")) return;
    uint64_t data = rr_u64(model + 0x10);
    if (!u_is(data, "ReferenceData`1")) return;
    uint64_t description = rr_u64(data + RR_OFF_REF_VALUE);
    if (!u_is(description, "PlayerRoleDescription")) return;
    if (!u_string(rr_u64(description + RR_OFF_DESC_NAME), role, capacity)) role[0] = 0;
}

static void cache_vehicles(void) {
    uint64_t world = g_world, klass = 0;
    if (!PL(world) || !rr_read(world, &klass, 8) || klass != g_k_world) return;
    int count = 0;
    for (int kind = 0; kind < 2; ++kind) {
        int begin = count, failed = 0;
        uint64_t dict = rr_u64(world + (kind ? RR_OFF_WEM_HELICOPTERS : RR_OFF_WEM_CARS));
        int used = 0;
        if (!rr_ok() || (dict && (!PL(dict) || !rr_read(dict + U_DICT_COUNT, &used, 4) || used < 0 || used > 4096))) failed = 1;
        int n = 0, stride = 0; uint64_t entries = 0;
        if (!failed && used && (!u_dict(dict, &n, &entries, &stride) || stride != 0x18 || n != used)) failed = 1;
        for (int i = 0; !failed && i < n && count < RR_MAX_VEHICLES; ++i) {
            uint8_t entry[0x18], head[(RR_OFF_CAR_ID > RR_OFF_HELI_ID ? RR_OFF_CAR_ID : RR_OFF_HELI_ID) + 4];
            int32_t key, id; uint64_t obj, k;
            if (!rr_read(entries + (uint64_t)i * 0x18, entry, sizeof(entry))) { failed = 1; break; }
            memcpy(&key, entry + 8, 4); memcpy(&obj, entry + 0x10, 8);
            if (!PL(obj) || !rr_read(obj, head, sizeof(head))) continue;
            memcpy(&k, head, 8); memcpy(&id, head + (kind ? RR_OFF_HELI_ID : RR_OFF_CAR_ID), 4);
            if (id != key || !class_named(k, kind ? "HelicopterModel" : "CarModel")) continue;
            uint64_t tr = rr_u64(obj + (kind ? RR_OFF_HELI_TRANSFORM : RR_OFF_CAR_TRANSFORM));
            if (!PL(tr)) continue;
            VEH_CACHE* v = &g_vehicles_stage[count];
            memset(v, 0, sizeof(*v));
            v->obj = obj; v->klass = k; v->tr = tr; v->id = id; v->kind = kind;
            vehicle_owner_role(obj, kind, v->role, sizeof(v->role));
            int want_seats = br_get()->show_vehicle_markers && br_get()->show_vehicle_occupants;
#ifdef RR_PORT_DIAGNOSTICS
            want_seats |= br_get()->show_vehicles;
#endif
            if (want_seats) {
                uint64_t seats=rr_u64(obj+(kind?RR_OFF_HELI_SEATS:RR_OFF_CAR_SEATS));
                v->occupants_known=vehicle_seat_count(seats,&v->occupants);
            }
            uint64_t desc = rr_u64(obj + (kind ? RR_OFF_HELI_DESC : RR_OFF_CAR_DESC));
            uint64_t name = PL(desc) ? rr_u64(desc + 0x10) : 0;
            if (PL(name)) u_string(name, v->name, sizeof(v->name));
            if (!v->name[0]) snprintf(v->name, sizeof(v->name), "%s", kind ? "HELICOPTER" : "CAR");
            ++count;
        }
        if (failed) {
            count = begin;
            if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
            for (int i = 0; g_vehicle_world == world && i < g_nvehicles && count < RR_MAX_VEHICLES; ++i)
                if (g_vehicles[i].kind == kind) {
                    g_vehicles_stage[count] = g_vehicles[i];
                    g_vehicles_stage[count].occupants_known=0;
                    g_vehicles_stage[count++].occupants=0;
                }
            if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
        }
    }
    if (world != g_world) return;
    for (int i = 0; i < count; ++i) g_vehicles_stage[i].render_depth = 0;
    cache_vehicle_views(g_vehicles_stage,count);
    if (world != g_world) return;
    static VEH_CACHE previous_vehicles[RR_MAX_VEHICLES];
    int previous_count=0;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    if (g_vehicle_world == world) {
        previous_count=g_nvehicles;
        if (previous_count>0) memcpy(previous_vehicles,g_vehicles,
                                     (size_t)previous_count*sizeof(previous_vehicles[0]));
    }
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
    /* Keep a recently validated render root through an incomplete view-table
     * refresh. The model, transform, hierarchy and native slot must still
     * match; sampling validates the TRS chain again before it is drawn. */
    for (int i=0; i<count; ++i) {
        VEH_CACHE* v=&g_vehicles_stage[i];
        if (v->render_depth) continue;
        for (int j=0; j<previous_count; ++j) {
            const VEH_CACHE* old=&previous_vehicles[j];
            if (old->obj!=v->obj || old->id!=v->id || old->kind!=v->kind ||
                !old->render_depth || !old->render_view_at ||
                GetTickCount()-old->render_view_at>1500) continue;
            uint64_t h=old->render_hierarchy, native=old->render_native;
            int capacity=PL(h)?rr_i32(h+0x10):0;
            uint64_t slots=PL(h)?rr_u64(h+0x30):0;
            if (old->render_index<0 || old->render_index>=capacity || capacity>65536 ||
                !PL(slots) || rr_u64(old->render_transform+0x10)!=native ||
                rr_u64(native+0x28)!=h || rr_i32(native+0x30)!=old->render_index ||
                rr_u64(slots+(uint64_t)old->render_index*8)!=native) break;
            memcpy(v->render_trs,old->render_trs,sizeof(v->render_trs));
            v->render_depth=old->render_depth;
            v->render_transform=old->render_transform; v->render_native=native;
            v->render_hierarchy=h; v->render_index=old->render_index;
            v->render_view_at=old->render_view_at;
            break;
        }
    }
    if (world != g_world) return;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    memcpy(g_vehicles, g_vehicles_stage, sizeof(VEH_CACHE) * (size_t)count);
    g_nvehicles = count;
    g_vehicle_world = world;
    ++g_vehicle_generation;
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
}

static void cam_basis_from_quat(RR_Q4 q, RR_V3* right, RR_V3* up, RR_V3* fwd) {
    float n2 = q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w;
    if (!isfinite(n2) || n2 < 1e-8f) return;
    float inv = 1.0f / sqrtf(n2);
    float x = q.x * inv, y = q.y * inv, z = q.z * inv, w = q.w * inv;
    right->x = 1.0f - 2.0f * (y*y + z*z);
    right->y = 2.0f * (x*y + z*w);
    right->z = 2.0f * (x*z - y*w);
    up->x    = 2.0f * (x*y - z*w);
    up->y    = 1.0f - 2.0f * (x*x + z*z);
    up->z    = 2.0f * (y*z + x*w);
    fwd->x   = 2.0f * (x*z + y*w);
    fwd->y   = 2.0f * (y*z - x*w);
    fwd->z   = 1.0f - 2.0f * (x*x + y*y);
}

static RR_Q4 rr_quat_mul(RR_Q4 a, RR_Q4 b) {
    RR_Q4 r;
    r.x = a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y;
    r.y = a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x;
    r.z = a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w;
    r.w = a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z;
    float n2 = r.x*r.x + r.y*r.y + r.z*r.z + r.w*r.w;
    if (isfinite(n2) && n2 > 1e-8f) {
        float inv = 1.0f / sqrtf(n2);
        r.x *= inv; r.y *= inv; r.z *= inv; r.w *= inv;
    }
    return r;
}

static RR_V3 rr_quat_rot(RR_Q4 q, RR_V3 v) {
    float qx = q.x, qy = q.y, qz = q.z, qw = q.w;
    float tx = 2.0f * (qy*v.z - qz*v.y);
    float ty = 2.0f * (qz*v.x - qx*v.z);
    float tz = 2.0f * (qx*v.y - qy*v.x);
    RR_V3 out;
    out.x = v.x + qw*tx + (qy*tz - qz*ty);
    out.y = v.y + qw*ty + (qz*tx - qx*tz);
    out.z = v.z + qw*tz + (qx*ty - qy*tx);
    return out;
}

#define MAINCAM_CHAIN_MAX 16
typedef struct {
    uint64_t brain, world, tr_native, hierarchy, trs_base, native_slot_addr;
    uint32_t pid;
    int index, capacity, depth;
    int chain[MAINCAM_CHAIN_MAX];
} MAINCAM_TR;
static MAINCAM_TR g_maincam_tr = {0};
static SRWLOCK g_maincam_lock = SRWLOCK_INIT;

static void reset_world_scene_caches(void) {
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    g_ncache = 0;
    g_nvehicles = 0;
    g_nloot[0] = g_nloot[1] = 0;
    g_nworld_markers = 0; g_markers_world = 0; g_markers_stamp = 0;
    g_nhide_objects = 0;
    memset(&g_hide_snapshot, 0, sizeof(g_hide_snapshot));
    g_hide_world = 0;
    g_hide_stamp = 0;
    g_loot_world[0] = g_loot_world[1] = 0;
    g_loot_stamp[0] = g_loot_stamp[1] = 0;
    g_vehicle_world = 0;
    g_vehicle_generation++;
    memset(&g_snap_cam, 0, sizeof(g_snap_cam));
    g_snap_cam_world = 0;
    g_nparty_hp = 0;
    g_party_hp_world = 0;
    memset(g_roster_ids, 0, sizeof(g_roster_ids));
    g_roster_ids_world = 0;
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
    InterlockedExchange64((volatile LONG64*)&g_views_updater, 0);
    InterlockedExchange64((volatile LONG64*)&g_aim_updater, 0);
    InterlockedExchange64((volatile LONG64*)&g_battle, 0);
    InterlockedExchange64((volatile LONG64*)&g_battle_model, 0);
    InterlockedExchange64((volatile LONG64*)&g_global_model, 0);
    InterlockedExchange64((volatile LONG64*)&g_game, 0);
    reveal_reset_cache(0);
    InterlockedExchange64(&g_time_model, 0);
    InterlockedExchange64(&g_time_world, 0);
    g_cam_obj = 0;
    g_valid_cam_obj = 0;
    g_valid_cam_world = 0;
    g_valid_cam_at = 0;
    g_cached_brain = 0;
    g_cached_brain_aim = 0;
    g_cached_brain_world = 0;
    g_cached_brain_at = 0;
    g_ninst_regions = 0;
    AcquireSRWLockExclusive(&g_maincam_lock);
    memset(&g_maincam_tr, 0, sizeof(g_maincam_tr));
    ReleaseSRWLockExclusive(&g_maincam_lock);
}

static int resolve_maincam_tr(uint64_t brain, uint64_t world, MAINCAM_TR* out) {
    if (!out || !PL(brain) || !PL(world) || !g_rr_pid) return 0;

    AcquireSRWLockShared(&g_maincam_lock);
    MAINCAM_TR cached = g_maincam_tr;
    ReleaseSRWLockShared(&g_maincam_lock);

    if (cached.pid == g_rr_pid && cached.brain == brain && cached.world == world &&
        PL(cached.trs_base) && PL(cached.native_slot_addr)) {
        if (rr_u64(cached.native_slot_addr) == cached.tr_native) {
            *out = cached;
            return 1;
        }
    }

    uint64_t native_brain = rr_u64(brain + 0x10);
    if (!PL(native_brain)) return 0;
    uint64_t go = rr_u64(native_brain + 0x30);
    if (!PL(go)) return 0;
    uint64_t comp_arr = rr_u64(go + 0x20);
    int comp_cnt = rr_i32(go + 0x30);
    if (!PL(comp_arr) || comp_cnt < 1 || comp_cnt > 64) return 0;
    uint64_t tr_native = rr_u64(comp_arr + 8);
    if (!PL(tr_native)) return 0;
    uint64_t h = rr_u64(tr_native + 0x28);
    int idx = rr_i32(tr_native + 0x30);
    int cap = PL(h) ? rr_i32(h + 0x10) : 0;
    if (cap <= 0 || cap > 65536 || idx < 0 || idx >= cap) return 0;
    uint64_t arrays[4];
    if (!rr_read(h + 0x18, arrays, sizeof(arrays)) || !PL(arrays[0]) ||
        !PL(arrays[1]) || !PL(arrays[3])) return 0;
    uint64_t native_slot = arrays[3] + (uint64_t)idx * 8;
    if (rr_u64(native_slot) != tr_native) return 0;

    MAINCAM_TR m = {0};
    m.brain = brain;
    m.world = world;
    m.pid = g_rr_pid;
    m.tr_native = tr_native;
    m.hierarchy = h;
    m.trs_base = arrays[0];
    m.native_slot_addr = native_slot;
    m.index = idx;
    m.capacity = cap;
    int cur = idx;
    while (cur >= 0 && cur < cap && m.depth < MAINCAM_CHAIN_MAX) {
        m.chain[m.depth++] = cur;
        int parent = -1;
        if (!rr_read(arrays[1] + (uint64_t)cur * sizeof(int), &parent, sizeof(parent))) return 0;
        if (parent == cur) return 0;
        cur = parent;
    }
    if (cur != -1 || m.depth <= 0) return 0;

    AcquireSRWLockExclusive(&g_maincam_lock);
    g_maincam_tr = m;
    ReleaseSRWLockExclusive(&g_maincam_lock);
    *out = m;
    return 1;
}

static int read_maincam_transform(uint64_t brain, uint64_t world, RR_V3 model_pos,
                                  int has_model_pos, RR_CAMERA* out) {
    MAINCAM_TR m;
    if (!out || !resolve_maincam_tr(brain, world, &m)) return 0;
    MESH_TRS trs_list[MAINCAM_CHAIN_MAX];
    int depth = m.depth;
    if (depth <= 0 || depth > MAINCAM_CHAIN_MAX) return 0;
    if (depth == 1) {
        if (!rr_read(m.trs_base + (uint64_t)m.chain[0] * sizeof(MESH_TRS),
                     &trs_list[0], sizeof(MESH_TRS))) return 0;
    } else {
        RR_RD_REQ reqs[MAINCAM_CHAIN_MAX];
        for (int i = 0; i < depth; ++i) {
            reqs[i].addr = m.trs_base + (uint64_t)m.chain[i] * sizeof(MESH_TRS);
            reqs[i].size = sizeof(MESH_TRS);
            reqs[i].dst = &trs_list[i];
        }
        if (!rr_read_batch(reqs, depth)) {
            for (int i = 0; i < depth; ++i) {
                if (!rr_read(reqs[i].addr, reqs[i].dst, reqs[i].size)) return 0;
            }
        }
    }

    int root = depth - 1;
    MESH_TRS* rt = &trs_list[root];
    float n2 = rt->q[0]*rt->q[0] + rt->q[1]*rt->q[1] + rt->q[2]*rt->q[2] + rt->q[3]*rt->q[3];
    if (!isfinite(n2) || n2 < 0.70f || n2 > 1.35f) return 0;
    if (!isfinite(rt->p[0]) || !isfinite(rt->p[1]) || !isfinite(rt->p[2])) return 0;
    float inv_r = 1.0f / sqrtf(n2);
    RR_V3 wpos = { rt->p[0], rt->p[1], rt->p[2] };
    RR_Q4 wrot = { rt->q[0]*inv_r, rt->q[1]*inv_r, rt->q[2]*inv_r, rt->q[3]*inv_r };
    RR_V3 wscl = { rt->s[0], rt->s[1], rt->s[2] };
    for (int i = root - 1; i >= 0; --i) {
        MESH_TRS* ch = &trs_list[i];
        float cn2 = ch->q[0]*ch->q[0] + ch->q[1]*ch->q[1] + ch->q[2]*ch->q[2] + ch->q[3]*ch->q[3];
        if (!isfinite(cn2) || cn2 < 0.70f || cn2 > 1.35f) return 0;
        if (!isfinite(ch->p[0]) || !isfinite(ch->p[1]) || !isfinite(ch->p[2])) return 0;
        float inv_c = 1.0f / sqrtf(cn2);
        RR_V3 sp = { wscl.x * ch->p[0], wscl.y * ch->p[1], wscl.z * ch->p[2] };
        RR_V3 rp = rr_quat_rot(wrot, sp);
        wpos.x += rp.x; wpos.y += rp.y; wpos.z += rp.z;
        RR_Q4 cq = { ch->q[0]*inv_c, ch->q[1]*inv_c, ch->q[2]*inv_c, ch->q[3]*inv_c };
        wrot = rr_quat_mul(wrot, cq);
        wscl.x *= ch->s[0]; wscl.y *= ch->s[1]; wscl.z *= ch->s[2];
    }
    if (fabsf(wpos.x) > 500000.0f || fabsf(wpos.y) > 500000.0f || fabsf(wpos.z) > 500000.0f) return 0;
    if (has_model_pos) {
        float dx = wpos.x - model_pos.x, dy = wpos.y - model_pos.y, dz = wpos.z - model_pos.z;
        if (!isfinite(dx) || !isfinite(dy) || !isfinite(dz) || (dx*dx + dy*dy + dz*dz) > 10000.0f) {
            AcquireSRWLockExclusive(&g_maincam_lock);
            memset(&g_maincam_tr, 0, sizeof(g_maincam_tr));
            ReleaseSRWLockExclusive(&g_maincam_lock);
            return 0;
        }
    }
    out->pos = wpos;
    out->rot = wrot;
    cam_basis_from_quat(wrot, &out->right, &out->up, &out->fwd);
    float fov = 0.0f;
    if (rr_read(brain + RR_OFF_BRAIN_CAM_STATE, &fov, sizeof(fov)) && isfinite(fov) && fov > 10.0f && fov < 170.0f)
        out->fov = fov;
    return 1;
}

static int orthonormalize_camera_basis(RR_CAMERA* cam) {
    float fx = cam->fwd.x, fy = cam->fwd.y, fz = cam->fwd.z;
    float fl2 = fx * fx + fy * fy + fz * fz;
    if (!isfinite(fl2) || fl2 < 0.64f || fl2 > 1.44f) return 0;
    float inv_fl = 1.0f / sqrtf(fl2);
    fx *= inv_fl; fy *= inv_fl; fz *= inv_fl;
    cam->fwd.x = fx; cam->fwd.y = fy; cam->fwd.z = fz;

    /* Preserve true camera roll from right/up vectors whenever valid; only
     * fall back to world-up reconstruction when vectors are corrupt/degenerate. */
    float rx = cam->right.x, ry = cam->right.y, rz = cam->right.z;
    float rl2 = rx * rx + ry * ry + rz * rz;
    float fr = rx * fx + ry * fy + rz * fz;
    if (isfinite(rl2) && rl2 > 0.64f && rl2 < 1.44f && fabsf(fr) < 0.15f) {
        rx -= fx * fr; ry -= fy * fr; rz -= fz * fr;
        float rrl2 = rx * rx + ry * ry + rz * rz;
        if (isfinite(rrl2) && rrl2 > 0.25f) {
            float inv_rl = 1.0f / sqrtf(rrl2);
            rx *= inv_rl; ry *= inv_rl; rz *= inv_rl;
            float ux = fy * rz - fz * ry;
            float uy = fz * rx - fx * rz;
            float uz = fx * ry - fy * rx;
            float ul2 = ux * ux + uy * uy + uz * uz;
            if (isfinite(ul2) && ul2 > 0.25f) {
                float inv_ul = 1.0f / sqrtf(ul2);
                cam->right.x = rx; cam->right.y = ry; cam->right.z = rz;
                cam->up.x = ux * inv_ul; cam->up.y = uy * inv_ul; cam->up.z = uz * inv_ul;
                return 1;
            }
        }
    }

    float ux = cam->up.x, uy = cam->up.y, uz = cam->up.z;
    float ul2 = ux * ux + uy * uy + uz * uz;
    float fu = fx * ux + fy * uy + fz * uz;
    if (!isfinite(ul2) || ul2 < 0.64f || ul2 > 1.44f || fabsf(fu) > 0.15f) {
        ux = 0.0f; uy = 1.0f; uz = 0.0f;
    }
    /* right = normalize(cross(up_ref, fwd)) */
    rx = uy * fz - uz * fy;
    ry = uz * fx - ux * fz;
    rz = ux * fy - uy * fx;
    rl2 = rx * rx + ry * ry + rz * rz;
    if (!isfinite(rl2) || rl2 < 1e-6f) {
        rx = fz; ry = 0.0f; rz = -fx;
        rl2 = rx * rx + rz * rz;
        if (rl2 < 1e-6f) { rx = 1.0f; ry = 0.0f; rz = 0.0f; rl2 = 1.0f; }
    }
    float inv_rl = 1.0f / sqrtf(rl2);
    rx *= inv_rl; ry *= inv_rl; rz *= inv_rl;

    /* up = normalize(cross(fwd, right)) */
    ux = fy * rz - fz * ry;
    uy = fz * rx - fx * rz;
    uz = fx * ry - fy * rx;
    float inv_ul = 1.0f / sqrtf(ux * ux + uy * uy + uz * uz);
    ux *= inv_ul; uy *= inv_ul; uz *= inv_ul;

    cam->right.x = rx; cam->right.y = ry; cam->right.z = rz;
    cam->up.x = ux; cam->up.y = uy; cam->up.z = uz;
    return 1;
}

static int read_coherent_camera_buf(uint64_t model, RR_CAMERA* out) {
    uint8_t buf[0x50];
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (!rr_read(model + RR_OFF_CAM_POS, buf, sizeof(buf))) return 0;
        memcpy(&out->pos, buf, sizeof(RR_V3));
        memcpy(&out->rot, buf + (RR_OFF_CAM_ROT - RR_OFF_CAM_POS), sizeof(RR_Q4));
        memcpy(&out->fwd, buf + (RR_OFF_CAM_FWD - RR_OFF_CAM_POS), sizeof(RR_V3));
        memcpy(&out->right, buf + (RR_OFF_CAM_RIGHT - RR_OFF_CAM_POS), sizeof(RR_V3));
        memcpy(&out->up, buf + (RR_OFF_CAM_UP - RR_OFF_CAM_POS), sizeof(RR_V3));
        if (!isfinite(out->pos.x) || !isfinite(out->pos.y) || !isfinite(out->pos.z)) return 0;
        float fl = out->fwd.x*out->fwd.x + out->fwd.y*out->fwd.y + out->fwd.z*out->fwd.z;
        float rl = out->right.x*out->right.x + out->right.y*out->right.y + out->right.z*out->right.z;
        float ul = out->up.x*out->up.x + out->up.y*out->up.y + out->up.z*out->up.z;
        if (!isfinite(fl) || fl < 0.81f || fl > 1.21f) return 0;
        float fr = out->fwd.x*out->right.x + out->fwd.y*out->right.y + out->fwd.z*out->right.z;
        float fu = out->fwd.x*out->up.x + out->fwd.y*out->up.y + out->fwd.z*out->up.z;
        float ru = out->right.x*out->up.x + out->right.y*out->up.y + out->right.z*out->up.z;
        int coherent = (isfinite(rl) && rl > 0.81f && rl < 1.21f &&
                        isfinite(ul) && ul > 0.81f && ul < 1.21f &&
                        fabsf(fr) < 0.002f && fabsf(fu) < 0.002f && fabsf(ru) < 0.002f);
        if (coherent) {
            float ql2 = out->rot.x*out->rot.x + out->rot.y*out->rot.y + out->rot.z*out->rot.z + out->rot.w*out->rot.w;
            if (isfinite(ql2) && ql2 > 0.98f && ql2 < 1.02f && fabsf(out->rot.w) < 0.9999f) {
                float qfx = 2.0f * (out->rot.x * out->rot.z + out->rot.w * out->rot.y);
                float qfy = 2.0f * (out->rot.y * out->rot.z - out->rot.w * out->rot.x);
                float qfz = 1.0f - 2.0f * (out->rot.x * out->rot.x + out->rot.y * out->rot.y);
                float qdot = qfx * out->fwd.x + qfy * out->fwd.y + qfz * out->fwd.z;
                if (qdot > 0.90f && qdot < 0.9999f) coherent = 0;
            }
        }
        if (coherent || attempt == 2) break;
    }
    return orthonormalize_camera_basis(out);
}

/* Refresh the displayed pose and live lens FOV just before painting or ticking. */
int game_refresh_render_camera(RR_CAMERA* cam) {
    uint64_t model = g_cam_obj, world = g_world;
    if (!cam || !cam->valid || cam->model_source != model || !PL(model) || !PL(world)) return 0;
    RR_CAMERA next = *cam;
    AcquireSRWLockShared(&g_maincam_lock);
    uint64_t brain = (g_cached_brain_world == world) ? g_cached_brain : 0;
    ReleaseSRWLockShared(&g_maincam_lock);
    int got_live = 0;
    if (PL(brain)) {
        RR_V3 model_pos = {0};
        int has_mpos = rr_read(model + RR_OFF_CAM_POS, &model_pos, sizeof(model_pos)) &&
                       isfinite(model_pos.x) && isfinite(model_pos.y) && isfinite(model_pos.z);
        if (read_maincam_transform(brain, world, model_pos, has_mpos, &next)) {
            got_live = 1;
        }
    }
    if (!got_live) {
        if (!read_coherent_camera_buf(model, &next)) return 0;
    }

    float dx = next.pos.x - cam->pos.x, dy = next.pos.y - cam->pos.y, dz = next.pos.z - cam->pos.z;
    if (dx * dx + dy * dy + dz * dz > 900.0f || model != g_cam_obj || world != g_world) return 0;
    if (!got_live && PL(brain)) {
        float fov = 0.0f;
        if (rr_read(brain + RR_OFF_BRAIN_CAM_STATE, &fov, sizeof(fov)) && isfinite(fov) && fov > 10.0f && fov < 170.0f)
            next.fov = fov;
    }
    *cam = next;
    return 1;
}

/* Init. */

/* VAD discovery. */
/* Rebuild the region list from the target process before discovery.
 * Committed regions can be freed or reused during a session, so saved ranges
 * are search hints rather than proof that an address remains readable.
 */


static int list_regions(RR_HEAP* out, int max, uint64_t min_bytes) {
    uint64_t a = 0x10000ULL, hi = 0x00007FFFFFFF0000ULL;
    int n = 0;
    int fails = 0;
    while (a < hi && n < max) {
        RR_REGION r;
        if (!rr_query_region(a, &r)) {
            if (++fails >= 64) break;
            a += 0x10000;
            continue;
        }
        fails = 0;
        if (r.size == 0) break;
        if (r.state == 0x1000 && r.size >= min_bytes && (r.protect & 0xEE)) {
            out[n].base = r.base;
            out[n].size = r.size;
            n++;
        }
        uint64_t next = r.base + r.size;
        if (next <= a) break;
        a = next;
    }
    return n;
}

static void find_heap_regions(void) {
    g_nregions = list_regions(g_regions, RR_MAX_REGIONS, 1ULL << 12);
    g_nheap = 0;
    for (int k = 0; k < g_nregions && g_nheap < RR_MAX_HEAP; k++)
        g_heap[g_nheap++] = g_regions[k];
}

/* Parallel pattern scan inside one region (metadata strings). */
typedef struct {
    uint64_t lo, hi;
    const uint8_t* pat;
    int plen;
    volatile LONG found;
    uint64_t addr;
} PAT_CTX;

static DWORD WINAPI pat_thread(LPVOID p) {
    PAT_CTX* c = (PAT_CTX*)p;
    static __declspec(thread) uint8_t buf[0x10000 + 128];
    for (uint64_t a = c->lo; a < c->hi; a += 0x10000) {
        if (InterlockedCompareExchange(&c->found, 0, 0)) return 0;
        size_t n = (size_t)((c->hi - a) < 0x10000 ? (c->hi - a) : 0x10000);
        if (!rr_read(a, buf, n)) continue;
        for (size_t i = 0; i + (size_t)c->plen <= n; i++) {
            if (memcmp(buf + i, c->pat, (size_t)c->plen) != 0) continue;
            c->addr = a + i;
            InterlockedExchange(&c->found, 1);
            return 0;
        }
    }
    return 0;
}

static uint64_t scan_pattern(uint64_t base, uint64_t size, const uint8_t* pat, int plen) {
    if (size < (uint64_t)plen) return 0;
    PAT_CTX c[SCAN_THREADS];
    HANDLE th[SCAN_THREADS];
    uint64_t span = size / SCAN_THREADS;
    if (span < 0x10000) span = 0x10000;
    for (int i = 0; i < SCAN_THREADS; i++) {
        c[i].lo = base + span * (uint64_t)i;
        c[i].hi = (i == SCAN_THREADS - 1) ? base + size : base + span * (uint64_t)(i + 1);
        c[i].pat = pat;
        c[i].plen = plen;
        c[i].found = 0;
        c[i].addr = 0;
        th[i] = CreateThread(NULL, 0, pat_thread, &c[i], 0, NULL);
    }
    WaitForMultipleObjects(SCAN_THREADS, th, TRUE, INFINITE);
    uint64_t hit = 0;
    for (int i = 0; i < SCAN_THREADS; i++) { CloseHandle(th[i]); if (c[i].found) hit = c[i].addr; }
    return hit;
}

/* Resolve an Il2CppClass without any cached address: scan the committed
 * regions for the class name string, then look for the class struct that
 * points at it. */
/* Class resolution. */
/* Resolve a class in three stages: collect name strings, collect candidate
 * class structures that reference them, then seek a plausible live instance.
 * These checks reduce false matches in metadata that repeats the same name.
 */

#define MAX_HITS 64
#define MAX_CANDS 16

static uint64_t g_hits[MAX_HITS];
static volatile LONG g_nhits;
static uint64_t g_cands[MAX_CANDS];
static int g_ncands;

/* Collect every occurrence of the name inside one region (parallel). */
typedef struct {
    uint64_t lo, hi;
    const uint8_t* pat;
    int plen;
} HIT_CTX;

static DWORD WINAPI hit_thread(LPVOID p) {
    HIT_CTX* c = (HIT_CTX*)p;
    static __declspec(thread) uint8_t buf[0x10000 + 128];
    for (uint64_t a = c->lo; a < c->hi; a += 0x10000) {
        size_t n = (size_t)((c->hi - a) < 0x10000 ? (c->hi - a) : 0x10000);
        if (!rr_read(a, buf, n)) continue;
        for (size_t i = 0; i + (size_t)c->plen <= n; i++) {
            if (memcmp(buf + i, c->pat, (size_t)c->plen) != 0) continue;
            LONG k = InterlockedIncrement(&g_nhits) - 1;
            if (k < MAX_HITS) g_hits[k] = a + i;
        }
    }
    return 0;
}

static void collect_hits(const char* name) {
    uint8_t pat[96];
    size_t len = strlen(name);
    if (len >= sizeof(pat)) return;
    memcpy(pat, name, len);
    g_nhits = 0;
    for (int r = 0; r < g_nregions; r++) {
        if (g_regions[r].size < (1ULL << 20)) continue;
        HIT_CTX c[SCAN_THREADS];
        HANDLE th[SCAN_THREADS];
        uint64_t span = g_regions[r].size / SCAN_THREADS;
        if (span < 0x10000) span = 0x10000;
        for (int i = 0; i < SCAN_THREADS; i++) {
            c[i].lo = g_regions[r].base + span * (uint64_t)i;
            c[i].hi = (i == SCAN_THREADS - 1) ? g_regions[r].base + g_regions[r].size
                                              : g_regions[r].base + span * (uint64_t)(i + 1);
            c[i].pat = pat;
            c[i].plen = (int)len;
            th[i] = CreateThread(NULL, 0, hit_thread, &c[i], 0, NULL);
        }
        WaitForMultipleObjects(SCAN_THREADS, th, TRUE, INFINITE);
        for (int i = 0; i < SCAN_THREADS; i++) CloseHandle(th[i]);
        if (g_nhits >= MAX_HITS) break;
    }
}

static int is_hit(uint64_t v) {
    LONG n = g_nhits < MAX_HITS ? g_nhits : MAX_HITS;
    for (LONG i = 0; i < n; i++) if (g_hits[i] == v) return 1;
    return 0;
}

static void add_cand(uint64_t k) {
    for (int i = 0; i < g_ncands; i++) if (g_cands[i] == k) return;
    if (g_ncands < MAX_CANDS) g_cands[g_ncands++] = k;
}

static void collect_candidates_range(const char* name, uint64_t range_lo, uint64_t range_hi) {
    static uint8_t buf[0x10000];
    for (int r = 0; r < g_nregions && g_ncands < MAX_CANDS; r++) {
        uint64_t lo = g_regions[r].base, hi = lo + g_regions[r].size;
        if (g_regions[r].size < 0x1000) continue;
        if (range_hi > range_lo) {
            if (hi <= range_lo || lo >= range_hi) continue;
            if (lo < range_lo) lo = range_lo;
            if (hi > range_hi) hi = range_hi;
        }
        for (uint64_t a = lo; a < hi; a += sizeof(buf)) {
            size_t sz = (size_t)((hi - a) < sizeof(buf) ? (hi - a) : sizeof(buf));
            if (!rr_read(a, buf, sz)) continue;
            for (size_t i = 0; i + 8 <= sz; i += 8) {
                uint64_t v;
                memcpy(&v, buf + i, 8);
                if (!is_hit(v)) continue;
                uint64_t k = a + i - 0x10;
                if (class_named(k, name)) add_cand(k);
            }
        }
    }
}

/* One pass over the committed regions: any qword matching a name occurrence is
 * a potential Il2CppClass.name pointer. */
static void collect_candidates(const char* name) {
    g_ncands = 0;
    uint64_t hint = PL(g_k_char) ? g_k_char : (PL(g_k_world) ? g_k_world : g_k_cam);
    if (PL(hint)) {
        const uint64_t win = 128ULL << 20;
        uint64_t lo = hint > win ? hint - win : 0;
        collect_candidates_range(name, lo, hint + win);
        if (g_ncands > 0) return;
    }
    collect_candidates_range(name, 0, 0);
}

/* Accept candidates with a matching class word, a readable transform
 * pointer and finite coordinates. These are plausibility checks.
 */
static int probe_class(uint64_t klass) {
    static uint8_t buf[0x10000];
    for (int r = 0; r < g_nregions; r++) {
        uint64_t lo = g_regions[r].base, hi = lo + g_regions[r].size;
        if (g_regions[r].size < 0x1000) continue;
        for (uint64_t a = lo; a < hi; a += sizeof(buf)) {
            size_t sz = (size_t)((hi - a) < sizeof(buf) ? (hi - a) : sizeof(buf));
            if (!rr_read(a, buf, sz)) continue;
            for (size_t i = 0; i + 8 <= sz; i += 8) {
                uint64_t v;
                memcpy(&v, buf + i, 8);
                if (v != klass) continue;
                uint64_t obj = a + i;
                uint64_t tr = rr_u64(obj + RR_OFF_CHAR_TRANSFORM);
                if (!PL(tr)) continue;
                float f[6];
                if (!rr_read(tr + RR_OFF_CTM_X, f, sizeof(f))) continue;
                if (!isfinite(f[0]) || !isfinite(f[1]) || !isfinite(f[2])) continue;
                if (fabsf(f[0]) > 500000.0f || fabsf(f[1]) > 500000.0f || fabsf(f[2]) > 500000.0f) continue;
                return 1;
            }
        }
    }
    return 0;
}

/* Camera classes cannot be validated with the character probe: their fields are
 * floats, not a transform pointer. Probe with camera_validate instead. */
static int probe_camera_class(uint64_t klass) {
    static uint8_t buf[0x10000];
    for (int r = 0; r < g_nregions; r++) {
        uint64_t lo = g_regions[r].base, hi = lo + g_regions[r].size;
        if (g_regions[r].size < 0x1000) continue;
        for (uint64_t a = lo; a < hi; a += sizeof(buf)) {
            size_t sz = (size_t)((hi - a) < sizeof(buf) ? (hi - a) : sizeof(buf));
            if (!rr_read(a, buf, sz)) continue;
            for (size_t i = 0; i + 8 <= sz; i += 8) {
                uint64_t v;
                memcpy(&v, buf + i, 8);
                if (v != klass) continue;
                if (camera_validate(a + i)) return 1;
            }
        }
    }
    return 0;
}

static uint64_t resolve_camera_class(const char* name) {
    collect_hits(name);
    if (!g_nhits) return 0;
    collect_candidates(name);
    for (int i = 0; i < g_ncands; i++)
        if (probe_camera_class(g_cands[i])) return g_cands[i];
    uint64_t ns_match = 0;
    int ns_count = 0;
    for (int i = 0; i < g_ncands; i++) {
        if (class_has_ns(g_cands[i], "Game.Battle.Entities.Player.Camera")) {
            ns_match = g_cands[i];
            ++ns_count;
        }
    }
    return ns_count == 1 ? ns_match : 0;
}

static uint64_t resolve_class(const char* name) {
    collect_hits(name);
    snprintf(g_dbg, sizeof(g_dbg), "hits=%ld", (long)(g_nhits < MAX_HITS ? g_nhits : MAX_HITS));
    if (!g_nhits) return 0;
    collect_candidates(name);
    snprintf(g_dbg, sizeof(g_dbg), "hits=%ld cands=%d",
             (long)(g_nhits < MAX_HITS ? g_nhits : MAX_HITS), g_ncands);
    for (int i = 0; i < g_ncands; i++) {
        if (probe_class(g_cands[i])) {
            snprintf(g_dbg, sizeof(g_dbg), "hits=%ld cands=%d accepted=%llX",
                     (long)(g_nhits < MAX_HITS ? g_nhits : MAX_HITS), g_ncands,
                     (unsigned long long)g_cands[i]);
            return g_cands[i];
        }
    }
    if (!strcmp(name, "BattleCharacterModel")) {
        uint64_t ns_match = 0;
        int ns_count = 0;
        for (int i = 0; i < g_ncands; i++) {
            if (class_has_ns(g_cands[i], "Models.Models.BattleCharacter")) {
                ns_match = g_cands[i];
                ++ns_count;
            }
        }
        if (ns_count == 1) {
            snprintf(g_dbg, sizeof(g_dbg), "hits=%ld cands=%d ns=%llX",
                     (long)(g_nhits < MAX_HITS ? g_nhits : MAX_HITS), g_ncands,
                     (unsigned long long)ns_match);
            return ns_match;
        }
    }
    return 0;
}

/* Transform pool. */
typedef struct {
    const ENT_CACHE* src;
    const uint16_t*  idx;
    int              count;
    int              need;
    float           (*dst)[6];
    uint8_t*         ok;
    volatile LONG    next;
    volatile LONG    done;
    volatile LONG    run;
} XF_JOB;

static XF_JOB   g_xf;
static HANDLE   g_xf_sem;
static HANDLE   g_xf_done;
static int      g_xf_started;

static DWORD WINAPI xf_thread(LPVOID p) {
    (void)p;
    for (;;) {
        WaitForSingleObject(g_xf_sem, INFINITE);
        if (!InterlockedCompareExchange(&g_xf.run, 0, 0)) return 0;
        for (;;) {
            LONG k = InterlockedIncrement(&g_xf.next) - 1;
            if (k >= g_xf.count) break;
            int i = g_xf.idx ? g_xf.idx[k] : (int)k;
            if (i >= RR_MAX_PLAYERS) continue;
            g_xf.ok[i] = rr_read(g_xf.src[i].tr + RR_OFF_CTM_X, g_xf.dst[i], TR_READ_LEN) ? 1 : 0;
        }
        if (InterlockedIncrement(&g_xf.done) == g_xf.need) SetEvent(g_xf_done);
    }
    return 0;
}

static void xf_pool_init(void) {
    if (g_xf_started) return;
    g_xf_sem = CreateSemaphore(NULL, 0, XF_THREADS * 4, NULL);
    g_xf_done = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (!g_xf_sem || !g_xf_done) return;
    for (int i = 0; i < XF_THREADS; i++)
        CreateThread(NULL, 0, xf_thread, NULL, 0, NULL);
    g_xf_started = 1;
}

static int xf_read_idx(const ENT_CACHE* src, const uint16_t* idx, int count,
                       float (*dst)[6], uint8_t* ok) {
    if (count <= 0) return 0;

    /* Prefer the batch IOCTL when supported. Retry it periodically after a
     * failure so a transient transport error does not permanently select the
     * thread-pool fallback.
     */
    static unsigned batch_retries;
    if (g_batch_state < 0 && (++batch_retries % 128u) == 0u) g_batch_state = 0;
    if (g_batch_state >= 0 && count <= BATCH_MAX) {
        static RR_RD_REQ reqs[BATCH_MAX];
        for (int k = 0; k < count; k++) {
            int i = idx[k];
            reqs[k].addr = src[i].tr + RR_OFF_CTM_X;
            reqs[k].size = TR_READ_LEN;
            reqs[k].dst = dst[i];
        }
        int r = rr_read_batch(reqs, count);
        if (r == -1) {
            g_batch_state = -1;
        } else {
            int good = 0;
            for (int k = 0; k < count; k++) {
                int i = idx[k];
                const float* f = dst[i];
                ok[i] = (f[0] != 0.0f || f[1] != 0.0f || f[2] != 0.0f ||
                         f[3] != 0.0f || f[4] != 0.0f || f[5] != 0.0f) ? 1 : 0;
                good += ok[i];
            }
            return good;
        }
    }

    for (int k = 0; k < count; k++) {
        int i = idx ? idx[k] : k;
        if (i < RR_MAX_PLAYERS) {
            ok[i] = rr_read(src[i].tr + RR_OFF_CTM_X, dst[i], TR_READ_LEN) ? 1 : 0;
        }
    }
    return count;
}

static int xf_read(const ENT_CACHE* src, int n, float (*dst)[6], uint8_t* ok) {
    static uint16_t all[RR_MAX_PLAYERS];
    int c = n < RR_MAX_PLAYERS ? n : RR_MAX_PLAYERS;
    for (int i = 0; i < c; i++) all[i] = (uint16_t)i;
    return xf_read_idx(src, all, c, dst, ok);
}

/* Skeleton. */
typedef struct { uint64_t cfg; int count, stride, loff, length, group[4]; int ok; } SKELCFG;
static SKELCFG g_skelcfg;

static int skel_config(uint64_t cfg) {
    if (g_skelcfg.ok && g_skelcfg.cfg == cfg) return 1;
    memset(&g_skelcfg, 0, sizeof(g_skelcfg));
    int count = rr_i32(cfg + 0x10);
    int stride = rr_i32(cfg + 0x14);
    int loff = rr_i32(cfg + 0x18);
    int length = rr_i32(cfg + 0x20);
    int group[4] = { rr_i32(cfg + 0x48), rr_i32(cfg + 0x44), rr_i32(cfg + 0x40), rr_i32(cfg + 0x38) };
    if (count < 2 || count > RR_MAX_BONES || stride < 9 || stride > 16 || loff < 0 || loff + 3 >= stride || length < 0 || length >= stride) return 0;
    for (int i = 0; i < 4; ++i) if (group[i] < 0 || group[i] >= count) return 0;
    g_skelcfg.cfg = cfg;
    g_skelcfg.count = count;
    g_skelcfg.stride = stride;
    g_skelcfg.loff = loff;
    g_skelcfg.length = length;
    memcpy(g_skelcfg.group, group, sizeof(group));
    g_skelcfg.ok = 1;
    return 1;
}

static int build_bones(uint64_t skel, float yaw, float px, float py, float pz,
                       float out[RR_MAX_BONES][3]) {
    if (!PL(skel)) return 0;
    uint64_t cfg = rr_u64(skel + 0x10);
    uint64_t arr = rr_u64(skel + 0x18);
    if (!PL(cfg) || !PL(arr)) return 0;
    if (!skel_config(cfg)) return 0;
    int count = g_skelcfg.count, stride = g_skelcfg.stride, loff = g_skelcfg.loff;

    float bd[512];
    int need = count * stride;
    if (need <= 0 || need > (int)(sizeof(bd) / sizeof(bd[0]))) return 0;
    if (!rr_read(arr + 0x20, bd, (size_t)need * 4)) return 0;

    float q[4] = { 0, 0, 0, 1 };
    float p[3] = { 0, 0, 0 };
    float s = sinf(yaw), c = cosf(yaw);
    for (int i = 0; i < count; i++) {
        const float* b = bd + (size_t)i * (size_t)stride;
        float lx = b[loff+0], ly = b[loff+1], lz = b[loff+2], lw = b[loff+3];
        float len = b[g_skelcfg.length];
        float qlen = lx*lx + ly*ly + lz*lz + lw*lw;
        if (!isfinite(qlen) || qlen < 0.25f || qlen > 2.25f || !isfinite(len) || len < 0 || len > 3.0f) return 0;
        float ax=q[0], ay=q[1], az=q[2], aw=q[3];
        q[0] = aw*lx + ax*lw + ay*lz - az*ly;
        q[1] = aw*ly - ax*lz + ay*lw + az*lx;
        q[2] = aw*lz + ax*ly - ay*lx + az*lw;
        q[3] = aw*lw - ax*lx - ay*ly - az*lz;

        float vx = 0, vy = 0, vz = len;
        float cx = q[1]*vz - q[2]*vy;
        float cy = q[2]*vx - q[0]*vz;
        float cz = q[0]*vy - q[1]*vx;
        float dx = vx + 2*(q[3]*cx + q[1]*cz - q[2]*cy);
        float dy = vy + 2*(q[3]*cy + q[2]*cx - q[0]*cz);
        float dz = vz + 2*(q[3]*cz + q[0]*cy - q[1]*cx);
        if (i > 0) { p[0] += dx; p[1] += dy; p[2] += dz; }

        float wx = p[0], wy = p[2], wz = p[1];
        out[i][0] = px + wx * c + wz * s;
        out[i][1] = py + wy;
        out[i][2] = pz - wx * s + wz * c;
        if (!isfinite(out[i][0]) || !isfinite(out[i][1]) || !isfinite(out[i][2]) ||
            fabsf(out[i][0] - px) > 4 || fabsf(out[i][1] - py) > 4 || fabsf(out[i][2] - pz) > 4) return 0;
    }
    return count;
}

/* Unity 6 native TransformAccess: a 48-byte local TRS array and a parent
 * index array. Both are read in two bounded snapshots per character. */
static int mesh_point(const MESH_TRS* trs, const int* parents, int count, int index, RR_V3* out) {
    if (index < 0 || index >= count) return 0;
    RR_V3 v = { trs[index].p[0], trs[index].p[1], trs[index].p[2] };
    int parent = parents[index], steps = 0;
    while (parent >= 0 && parent < count && steps++ < 128) {
        const MESH_TRS* m = &trs[parent];
        float x=v.x*m->s[0], y=v.y*m->s[1], z=v.z*m->s[2];
        float qx=m->q[0], qy=m->q[1], qz=m->q[2], qw=m->q[3];
        float tx=2*(qy*z-qz*y), ty=2*(qz*x-qx*z), tz=2*(qx*y-qy*x);
        v.x=m->p[0]+x+qw*tx+(qy*tz-qz*ty);
        v.y=m->p[1]+y+qw*ty+(qz*tx-qx*tz);
        v.z=m->p[2]+z+qw*tz+(qx*ty-qy*tx);
        parent = parents[parent];
    }
    if (parent != -1 || !isfinite(v.x) || !isfinite(v.y) || !isfinite(v.z)) return 0;
    *out = v; return 1;
}

static int read_mesh_array(uint64_t address, void* dst, size_t size) {
    for (size_t off=0;off<size;) {
        size_t part=size-off; if (part>0x10000) part=0x10000;
        if (!rr_read(address+off,(uint8_t*)dst+off,part)) return 0;
        off+=part;
    }
    return 1;
}

static void diag_native_names(FILE* f, uint64_t native) {
    for (unsigned off=0;off<0x100;off+=8) {
        uint64_t p=rr_u64(native+off); char name[128];
        if (!PL(p)) continue;
        if (ascii_at(rr_u64(p+0x50),name,sizeof(name)))
            fprintf(f,"  offset=%X possible_gameobject_name=%s\n",off,name);
        if (ascii_at(p,name,sizeof(name)) && (strstr(name,"jnt") || strstr(name,"arm")))
            fprintf(f,"  offset=%X possible_name=%s\n",off,name);
    }
}

static void diag_validate_bone_names(const int* map, const uint64_t* slots) {
    if (!g_pose_diag_enabled) return;
    for (int b=0;b<RR_CHAM_BONES;++b) {
        if(map[b]<0)continue;
        uint64_t native=slots[map[b]], object=PL(native)?rr_u64(native+0x20):0;
        char name[128];
        if (!PL(object) || !ascii_at(rr_u64(object+0x50),name,sizeof(name))) continue;
        ++g_pose_diag.named_joints;
        if (strcmp(name,rr_cham_bones[b].name)) {
            ++g_pose_diag.mismatched_joints; ++g_pose_diag.mismatch_by_bone[b];
            FILE* f=fopen("rig-name-mismatches.log","a");
            if (f) { fprintf(f,"bone=%d expected=%s actual=%s\n",b,rr_cham_bones[b].name,name); fclose(f); }
        }
    }
}

/* Bound the hot-path reads to the mapped joints and their ancestors. */
static void cache_mesh_span(ENT_CACHE* e, const int* parents, int count) {
    int first = count, last = -1;
    for (int i = 0; i < 5 + RR_CHAM_BONES; ++i) {
        int index = i < 5 ? e->mesh_idx[i] : e->cham_idx[i - 5];
        int depth = 0;
        while (index >= 0 && index < count && depth++ < 128) {
            if (index < first) first = index;
            if (index > last) last = index;
            index = parents[index];
        }
        if (index != -1) return;
    }
    e->mesh_first = first;
    e->mesh_span = last - first + 1;
}

/* Bind the complete renderer palette by exact native joint names within the
 * anchored spine subtree. Facial joints and attachment placeholders cannot
 * safely be disambiguated from similar rest translations alone. */
static int native_joint_belongs(uint64_t native, uint64_t hierarchy, int index) {
    uint8_t fields[12]; uint64_t owner; int slot;
    if (!PL(native) || !rr_read(native+0x28,fields,sizeof(fields))) return 0;
    memcpy(&owner,fields,8); memcpy(&slot,fields+8,4);
    return owner==hierarchy && slot==index;
}

static int is_skeleton_core_joint(int b) {
    switch (b) {
    case RR_RIG_M_SPINE_1_JNT:
    case RR_RIG_M_SPINE_2_JNT:
    case RR_RIG_M_SPINE_3_JNT:
    case RR_RIG_M_NECK_JNT:
    case RR_RIG_M_HEAD_1_JNT:
    case RR_RIG_L_ARM_1_JNT:
    case RR_RIG_L_ARM_2_JNT:
    case RR_RIG_L_ARM_3_JNT:
    case RR_RIG_R_ARM_1_JNT:
    case RR_RIG_R_ARM_2_JNT:
    case RR_RIG_R_ARM_3_JNT:
    case RR_RIG_L_LEG_1_JNT:
    case RR_RIG_L_LEG_2_JNT:
    case RR_RIG_L_LEG_3_JNT:
    case RR_RIG_R_LEG_1_JNT:
    case RR_RIG_R_LEG_2_JNT:
    case RR_RIG_R_LEG_3_JNT:
        return 1;
    default:
        return 0;
    }
}

static int is_skeleton_joint(int b) {
    return is_skeleton_core_joint(b) || b == RR_RIG_M_HEAD_2_JNT ||
           b == RR_RIG_L_ARM_0_JNT || b == RR_RIG_R_ARM_0_JNT;
}

static int rig_skeleton_valid(const int* map, const int* parents, int count) {
    for (int b = 0; b < RR_CHAM_BONES; ++b) {
        if (!is_skeleton_core_joint(b)) continue;
        int index = map[b];
        if (index < 0 || index >= count) return 0;
        for (int other = 0; other < b; ++other)
            if (map[other] == index) return 0;
        if (!rr_rig_parent_valid(b, map, parents, count)) return 0;
    }
    return 1;
}

static void cache_cham_rig(ENT_CACHE* e, const ENT_CACHE* previous) {
    uint64_t h=e->mesh_h, matrices=rr_u64(h+0x18), parent_addr=rr_u64(h+0x20), pointer_addr=rr_u64(h+0x30);
    int count=rr_i32(h+0x10);
    if (count<1 || count>4096 || !PL(matrices) || !PL(parent_addr) || !PL(pointer_addr)) return;
    int* parents = (int*)malloc((size_t)count * sizeof(int));
    uint64_t* slots = (uint64_t*)malloc((size_t)count * sizeof(uint64_t));
    if (!parents || !slots) { free(parents); free(slots); return; }
    int map[RR_CHAM_BONES];
    if (!read_mesh_array(pointer_addr,slots,(size_t)count*sizeof(slots[0])) ||
        !read_mesh_array(parent_addr,parents,(size_t)count*sizeof(parents[0]))) {
        free(parents); free(slots); return;
    }
    int spine2=e->mesh_idx[3];
    if (spine2<0 || spine2>=count) { free(parents); free(slots); return; }
    map[0]=parents[spine2]; map[1]=spine2; map[2]=e->mesh_idx[2]; map[3]=e->mesh_idx[1]; map[4]=e->mesh_idx[0];
    for (int b=0;b<5;++b) {
        if (map[b]<0 || map[b]>=count || !PL(slots[map[b]]) ||
            (b>0 && parents[map[b]]!=map[b-1])) { free(parents); free(slots); return; }
    }
    if (previous && previous->cham_ready && previous->mesh_native[0]==e->mesh_native[0]) {
        int valid=1,complete=1;
        for (int b=0;b<5;++b) if (previous->cham_idx[b]!=map[b]) valid=0;
        for (int b=0;b<RR_CHAM_BONES;++b) {
            int idx=previous->cham_idx[b];
            if (idx<0) {
                if (previous->skel_only && !is_skeleton_core_joint(b)) continue;
                if (!rr_cham_bones[b].required) { complete=0; continue; }
                valid=0; break;
            }
            if (idx>=count || !PL(previous->cham_native[b]) || slots[idx]!=previous->cham_native[b] ||
                !native_joint_belongs(slots[idx],h,idx)) { valid=0; break; }
        }
        int prev_ok = valid && (previous->skel_only
            ? rig_skeleton_valid(previous->cham_idx, parents, count)
            : (complete && rr_rig_mapping_valid(previous->cham_idx, parents, count)));
        if (prev_ok) {
            memcpy(e->cham_idx,previous->cham_idx,sizeof(e->cham_idx));
            memcpy(e->cham_native,previous->cham_native,sizeof(e->cham_native));
            cache_mesh_span(e, parents, count);
            e->skel_only=previous->skel_only;
            e->cham_ready=1;
            free(parents); free(slots); return;
        }
    }
    for (int b=5;b<RR_CHAM_BONES;++b) map[b]=-1;
    for (int i=0;i<count;++i) {
        if (!PL(slots[i]) || !rr_rig_descendant(parents,count,i,map[0]) || !native_joint_belongs(slots[i],h,i)) continue;
        uint64_t object=rr_u64(slots[i]+0x20);
        char name[128];
        if (!PL(object) || !ascii_at(rr_u64(object+0x50),name,sizeof(name))) continue;
        for (int b=0;b<RR_CHAM_BONES;++b) {
            if (strcmp(name,rr_cham_bones[b].name)) continue;
            if(map[b]==-2)break;
            if (map[b]>=0 && map[b]!=i) {
                if (g_pose_diag_enabled) { ++g_pose_diag.mapping_ambiguous; ++g_pose_diag.ambiguous_by_bone[b]; }
                if (is_skeleton_core_joint(b)) { free(parents); free(slots); return; }
                map[b]=-2;break;
            }
            map[b]=i;
            if (g_pose_diag_enabled) ++g_pose_diag.mapping_joints;
            break;
        }
    }
    for(int b=0;b<RR_CHAM_BONES;++b)if(map[b]<0)map[b]=-1;
    rr_rig_prune_optional(map,parents,count);
    int full_ok = rr_rig_mapping_valid(map,parents,count);
    int skel_ok = !full_ok && rig_skeleton_valid(map,parents,count);
    if (!full_ok && !skel_ok) {
        if (g_pose_diag_enabled) {
            static uint64_t recorded_root;
            if (recorded_root!=e->mesh_native[0]) {
                recorded_root=e->mesh_native[0];
                FILE* f=fopen("rig-mapping-missing.log","w");
                if (f) {
                    for (int b=0;b<RR_CHAM_BONES;++b)
                        if (map[b]<0) fprintf(f,"missing %d %s\n",b,rr_cham_bones[b].name);
                    fprintf(f,"head native name candidates:\n");
                    diag_native_names(f,e->mesh_native[0]);
                    fclose(f);
                }
            }
        }
        free(parents); free(slots); return;
    }
    if (skel_ok) {
        for (int b = 0; b < RR_CHAM_BONES; ++b) {
            if (!is_skeleton_joint(b) || (map[b] >= 0 && !rr_rig_parent_valid(b, map, parents, count)))
                map[b] = -1;
        }
    }
    diag_validate_bone_names(map,slots);
    for (int b=0;b<RR_CHAM_BONES;++b) { e->cham_idx[b]=map[b]; e->cham_native[b]=map[b]>=0?slots[map[b]]:0; }
    cache_mesh_span(e, parents, count);
    e->skel_only = skel_ok ? 1 : 0;
    e->cham_ready=1;
    free(parents); free(slots);
}

static void cham_matrix_multiply(const float a[12], const float b[12], float out[12]) {
    for (int r=0;r<3;++r) {
        for (int c=0;c<3;++c)
            out[r*4+c]=a[r*4]*b[c]+a[r*4+1]*b[4+c]+a[r*4+2]*b[8+c];
        out[r*4+3]=a[r*4]*b[3]+a[r*4+1]*b[7]+a[r*4+2]*b[11]+a[r*4+3];
    }
}

static int cham_local_matrix(const MESH_TRS* t, float m[12]) {
    float x=t->q[0],y=t->q[1],z=t->q[2],w=t->q[3], sx=t->s[0],sy=t->s[1],sz=t->s[2];
    float norm=x*x+y*y+z*z+w*w;
    if (!isfinite(norm) || norm<0.25f || norm>2.25f || !isfinite(sx) || !isfinite(sy) || !isfinite(sz) ||
        !isfinite(t->p[0]) || !isfinite(t->p[1]) || !isfinite(t->p[2])) return 0;
    m[0]=(1-2*(y*y+z*z))*sx; m[1]=2*(x*y-z*w)*sy; m[2]=2*(x*z+y*w)*sz; m[3]=t->p[0];
    m[4]=2*(x*y+z*w)*sx; m[5]=(1-2*(x*x+z*z))*sy; m[6]=2*(y*z-x*w)*sz; m[7]=t->p[1];
    m[8]=2*(x*z-y*w)*sx; m[9]=2*(y*z+x*w)*sy; m[10]=(1-2*(x*x+y*y))*sz; m[11]=t->p[2];
    return 1;
}

static int vehicle_cham_matrix(const MESH_TRS* chain, int depth, float matrix[12]) {
    if (depth < 1 || depth > RR_VEHICLE_POSE_DEPTH) return 0;
    for (int i = depth - 1; i >= 0; --i) {
        MESH_TRS trs = chain[i];
        float norm = 0.0f;
        for (int axis = 0; axis < 4; ++axis) norm += trs.q[axis] * trs.q[axis];
        if (!(norm >= 0.9f && norm <= 1.1f)) return 0;
        float inverse_norm = 1.0f / sqrtf(norm);
        for (int axis = 0; axis < 4; ++axis) trs.q[axis] *= inverse_norm;
        float local[12];
        if (!cham_local_matrix(&trs, local)) return 0;
        if (i == depth - 1) memcpy(matrix, local, sizeof(local));
        else {
            float combined[12];
            cham_matrix_multiply(matrix, local, combined);
            memcpy(matrix, combined, sizeof(combined));
        }
    }
    return fabsf(matrix[3]) <= 500000.0f && fabsf(matrix[7]) <= 500000.0f &&
           fabsf(matrix[11]) <= 500000.0f;
}

typedef struct { int valid; float matrix[12]; } VEH_CHAM_POSE;
typedef struct {
    uint64_t world, object, links[RR_VEHICLE_POSE_DEPTH];
    int id, depth;
    DWORD valid_at;
} VEH_CHAM_KEY;

static void read_vehicle_pose_batch(RR_RD_REQ* requests, int count) {
    if (g_batch_state >= 0 && rr_read_batch(requests, count) >= 0) {
        g_batch_state = 1;
        return;
    }
    if (g_batch_state == 0) g_batch_state = -1;
    for (int i = 0; i < count; ++i) {
        MESH_TRS* trs = requests[i].dst;
        if (!rr_read(requests[i].addr, trs, sizeof(*trs))) trs->q[3] = NAN;
    }
}

static const VEH_CHAM_POSE* sample_vehicle_poses(const VEH_CACHE* vehicles, int count,
                                                 unsigned generation, DWORD now) {
    static VEH_CHAM_POSE poses[RR_MAX_VEHICLES];
    static MESH_TRS chains[RR_MAX_VEHICLES][RR_VEHICLE_POSE_DEPTH];
    static VEH_CHAM_KEY keys[RR_MAX_VEHICLES];
    static unsigned last_generation;
    static DWORD last_sample;
    if (!g_pose_clock_changed && last_generation == generation &&
        now - last_sample < (g_batch_state < 0 ? 8u : 4u)) return poses;
    last_generation = generation;
    last_sample = now;

    RR_RD_REQ requests[BATCH_MAX];
    int requested = 0;
    for (int i = 0; i < count; ++i) {
        for (int link = 0; link < vehicles[i].render_depth; ++link) {
            MESH_TRS* trs = &chains[i][link];
            trs->q[3] = NAN;
            requests[requested++] = (RR_RD_REQ){ vehicles[i].render_trs[link], sizeof(*trs), trs };
            if (requested == BATCH_MAX) {
                read_vehicle_pose_batch(requests, requested);
                requested = 0;
            }
        }
    }
    if (requested) read_vehicle_pose_batch(requests, requested);
    for (int i = 0; i < count; ++i) {
        const VEH_CACHE* vehicle = &vehicles[i];
        VEH_CHAM_KEY* key = &keys[i];
        int same_pose = key->world == g_world && key->object == vehicle->obj && key->id == vehicle->id &&
            key->depth == vehicle->render_depth && vehicle->render_depth > 0 &&
            memcmp(key->links, vehicle->render_trs, vehicle->render_depth * sizeof(key->links[0])) == 0;
        float matrix[12];
        if (vehicle_cham_matrix(chains[i], vehicle->render_depth, matrix)) {
            DWORD elapsed = now - key->valid_at;
            if (same_pose && poses[i].valid && elapsed > 0 && elapsed < 100) {
                float dx=matrix[3]-poses[i].matrix[3], dy=matrix[7]-poses[i].matrix[7];
                float dz=matrix[11]-poses[i].matrix[11];
                if (dx*dx+dy*dy+dz*dz < 4.0f) {
                    float blend=(float)elapsed/((float)elapsed+3.0f);
                    for (int c=0;c<12;++c)
                        matrix[c]=poses[i].matrix[c]+(matrix[c]-poses[i].matrix[c])*blend;
                }
            }
            memcpy(poses[i].matrix, matrix, sizeof(matrix));
            poses[i].valid = 1;
            key->world = g_world;
            key->object = vehicle->obj;
            key->id = vehicle->id;
            key->depth = vehicle->render_depth;
            memcpy(key->links, vehicle->render_trs, key->depth * sizeof(key->links[0]));
            key->valid_at = now;
        } else if (!same_pose || now - key->valid_at > 80) {
            poses[i].valid = 0;
        }
    }
    return poses;
}

static int cham_world_matrix(int index, int count, const MESH_TRS* trs, const int* parents,
                             float world[][12], uint8_t* ready) {
    int path[128], length=0, i=index;
    while (i>=0 && i<count && !ready[i]) {
        if (length>=128) return 0;
        for (int k=0;k<length;++k) if (path[k]==i) return 0;
        path[length++]=i; i=parents[i];
    }
    if (i!=-1 && (i<0 || i>=count)) return 0;
    while (length) {
        int node=path[--length], parent=parents[node]; float local[12];
        if (!cham_local_matrix(&trs[node],local)) return 0;
        if (parent<0) memcpy(world[node],local,sizeof(local));
        else { if (!ready[parent]) return 0; cham_matrix_multiply(world[parent],local,world[node]); }
        ready[node]=1;
    }
    return 1;
}

static int build_cham_skin(const ENT_CACHE* e, RR_PLAYER* p, const MESH_TRS* trs,
                            const int* parents, const uint64_t* slots, int first, int count,
                            RR_V3 root_pos, int need_skin) {
    if (!e->cham_ready || count <= 0 || count > 4096) return 0;
    float world_stack[1024][12]; uint8_t ready_stack[1024];
    float (*world)[12] = world_stack;
    uint8_t* ready = ready_stack;
    if (count > 1024) {
        world = (float(*)[12])malloc((size_t)count * sizeof(float[12]));
        ready = (uint8_t*)calloc((size_t)count, 1);
        if (!world || !ready) { free(world); free(ready); return 0; }
    } else {
        memset(ready_stack, 0, (size_t)count);
    }

    int want_skin = need_skin && !e->skel_only;
    int skin_ok = want_skin;
    for (int b=0;b<RR_CHAM_BONES;++b) {
        for(int k=0;k<3;++k)p->bone[b][k]=NAN;
        if (need_skin) for(int k=0;k<12;++k)p->cham_skin[b][k]=NAN;
        if (!want_skin && !is_skeleton_joint(b)) continue;
        if (want_skin && !rr_rig_is_body_joint(b) && !is_skeleton_joint(b)) {
            /* Keep computing non-body skin matrices only when chams need full mesh. */
        }
        int idx=e->cham_idx[b]-first;
        if (idx<0 || idx>=count || !PL(e->cham_native[b]) || slots[idx]!=e->cham_native[b] ||
            !cham_world_matrix(idx,count,trs,parents,world,ready)) {
            if (is_skeleton_core_joint(b)) { if (count > 1024) { free(world); free(ready); } return 0; }
            if (want_skin && rr_cham_bones[b].required) skin_ok = 0;
            continue;
        }
        float dx=world[idx][3]-root_pos.x, dy=world[idx][7]-root_pos.y, dz=world[idx][11]-root_pos.z;
        if (!isfinite(dx) || !isfinite(dy) || !isfinite(dz) || dx*dx+dy*dy+dz*dz>36.0f) {
            if (is_skeleton_core_joint(b)) { if (count > 1024) { free(world); free(ready); } return 0; }
            if (want_skin && rr_cham_bones[b].required) skin_ok = 0;
            continue;
        }
        if (skin_ok) {
            float skin[12]; int valid=1;
            cham_matrix_multiply(world[idx],rr_cham_bones[b].bind,skin);
            for (int component=0;component<12;++component)
                if (!isfinite(skin[component])) valid=0;
            if (!valid) {
                if (rr_cham_bones[b].required) skin_ok = 0;
                else continue;
            } else {
                memcpy(p->cham_skin[b],skin,sizeof(skin));
            }
        }
        p->bone[b][0]=world[idx][3];
        p->bone[b][1]=world[idx][7];
        p->bone[b][2]=world[idx][11];
    }
    if (count > 1024) { free(world); free(ready); }
    p->nbones=RR_CHAM_BONES; p->full_rig=1;
    p->bone_group[0]=RR_RIG_M_HEAD_1_JNT; p->bone_group[1]=RR_RIG_M_NECK_JNT;
    p->bone_group[2]=RR_RIG_M_SPINE_3_JNT; p->bone_group[3]=RR_RIG_M_SPINE_1_JNT;
    p->cham_valid=skin_ok ? 1 : 0; return 1;
}

static void reuse_cham_pose(const ENT_CACHE* e, const MOTION* m, RR_PLAYER* p,
                            RR_V3 origin, DWORD now) {
    if (!m->mesh_cham_valid || now - m->cham_time >= 100 ||
        (e->mesh_h && (m->mesh_h != e->mesh_h || m->mesh_head != e->mesh_native[0])) ||
        (e->cham_ready && m->cham_root != e->cham_native[0])) return;
    float dx = origin.x - m->cham_origin.x;
    float dy = origin.y - m->cham_origin.y;
    float dz = origin.z - m->cham_origin.z;
    float max_d2 = p->inveh ? 36.0f : 0.25f;
    if (dx*dx + dy*dy + dz*dz >= max_d2) return;
    memcpy(p->cham_skin, m->cham_skin, sizeof(p->cham_skin));
    if (!p->inveh && (dx != 0.0f || dy != 0.0f || dz != 0.0f)) {
        for (int b = 0; b < RR_CHAM_BONES; ++b) {
            if (!isfinite(p->cham_skin[b][3])) continue;
            p->cham_skin[b][3]  += dx;
            p->cham_skin[b][7]  += dy;
            p->cham_skin[b][11] += dz;
        }
    }
    p->cham_sample_at = m->cham_time;
    p->cham_rig = m->cham_root;
    p->cham_valid = 1;
}

static void apply_cached_mesh_pose(const MOTION* m, RR_PLAYER* p, RR_V3 origin) {
    memcpy(p->bone, m->mesh_bone, sizeof(m->mesh_bone));
    p->nbones = m->mesh_nbones; p->mesh_bones = 1; p->full_rig = m->mesh_full_rig;
    memcpy(p->bone_group, m->mesh_group, sizeof(p->bone_group));
    float dx = origin.x - m->mesh_origin.x;
    float dy = origin.y - m->mesh_origin.y;
    float dz = origin.z - m->mesh_origin.z;
    if (!p->inveh && (dx != 0.0f || dy != 0.0f || dz != 0.0f)) {
        for (int k = 0; k < p->nbones && k < RR_MAX_BONES; ++k) {
            if (!isfinite(p->bone[k][0])) continue;
            p->bone[k][0] += dx;
            p->bone[k][1] += dy;
            p->bone[k][2] += dz;
        }
        p->pos  = (RR_V3){ m->mesh_feet.x + dx, m->mesh_feet.y + dy, m->mesh_feet.z + dz };
        p->head = (RR_V3){ m->mesh_top.x + dx,  m->mesh_top.y + dy,  m->mesh_top.z + dz };
    } else {
        p->pos = m->mesh_feet; p->head = m->mesh_top;
    }
}

/* A single failed mesh read must not jump the box and skeleton back to the
 * replicated transform while the previous rendered pose is still valid. */
static int reuse_mesh_pose(const ENT_CACHE* e, const MOTION* m, RR_PLAYER* p,
                           RR_V3 origin, DWORD now) {
    DWORD max_age = (!p->inveh && br_get()->aa_on) ? 50u : 100u;
    if (!m->mesh_valid || m->mesh_nbones<1 || m->mesh_nbones>RR_MAX_BONES ||
        now - m->mesh_time >= max_age || !PL(e->mesh_h) ||
        m->mesh_h != e->mesh_h || m->mesh_head != e->mesh_native[0] ||
        m->mesh_cham_ready != e->cham_ready ||
        (e->cham_ready && m->cham_root != e->cham_native[0])) return 0;
    float dx = origin.x - m->mesh_origin.x, dy = origin.y - m->mesh_origin.y;
    float dz = origin.z - m->mesh_origin.z;
    float max_d2 = p->inveh ? 36.0f : 0.25f;
    if (dx*dx + dy*dy + dz*dz >= max_d2) return 0;
    apply_cached_mesh_pose(m, p, origin);
    return 1;
}

static float diag_quat_similarity(const float a[4],const float b[4]) {
    float dot=0, aa=0, bb=0;
    for (int i=0;i<4;++i) { dot+=a[i]*b[i]; aa+=a[i]*a[i]; bb+=b[i]*b[i]; }
    if (!isfinite(dot) || aa<0.25f || bb<0.25f) return 0;
    return fabsf(dot)/sqrtf(aa*bb);
}

/* Diagnostic only: compare local bone rotations, before bind matrices or
 * smoothing. Also compare two immediate reads of the same native slots. */
static void diagnose_local_rotations(const ENT_CACHE* e, MOTION* motion,
                                     const MESH_TRS* trs, int first, int count,
                                     uint64_t matrices) {
    if (!g_pose_diag_enabled || !motion || !e->cham_ready) return;
    const int bone[3]={RR_RIG_M_NECK_JNT,RR_RIG_L_ARM_1_JNT,RR_RIG_R_ARM_1_JNT};
    float q[3][4]; RR_RD_REQ reads[3]; MESH_TRS again[3];
    for (int i=0;i<3;++i) {
        int index=e->cham_idx[bone[i]]-first;
        if (index<0 || index>=count) return;
        memcpy(q[i],trs[index].q,sizeof(q[i]));
        reads[i]=(RR_RD_REQ){matrices+(uint64_t)e->cham_idx[bone[i]]*sizeof(MESH_TRS),sizeof(MESH_TRS),&again[i]};
    }
    ++g_pose_diag.quat_samples;
    const float rest_arm[4]={.0322450772f,-.0249513127f,.499164045f,.865547776f};
    int both_rest=diag_quat_similarity(q[1],rest_arm)>.9990f && diag_quat_similarity(q[2],rest_arm)>.9990f;
    if (both_rest) ++g_pose_diag.both_arms_rest;
    if (motion->diag_quat_count>=2 &&
        diag_quat_similarity(motion->diag_quat[0][1],rest_arm)>.9990f &&
        diag_quat_similarity(motion->diag_quat[0][2],rest_arm)>.9990f &&
        !both_rest && diag_quat_similarity(q[1],motion->diag_quat[1][1])>.9962f &&
        diag_quat_similarity(q[2],motion->diag_quat[1][2])>.9962f)
        ++g_pose_diag.rest_reversions;
    if (motion->diag_quat_count>=2) for (int i=0;i<3;++i) {
        if (diag_quat_similarity(q[i],motion->diag_quat[0][i]) < .9763f &&
            diag_quat_similarity(q[i],motion->diag_quat[1][i]) > .9962f) {
            if (i==0) ++g_pose_diag.neck_reversals;
            else if (i==1) ++g_pose_diag.left_reversals;
            else ++g_pose_diag.right_reversals;
        }
    }
    for (int axis=0;axis<3;++axis) {
        int available=motion->diag_rotation_count;
        for (int length=1;length<=6 && length<available;++length) {
            if (diag_quat_similarity(q[axis],motion->diag_rotation_history[axis][length])<.9962f) continue;
            int apart=1;
            for (int j=0;j<length;++j)
                if (diag_quat_similarity(q[axis],motion->diag_rotation_history[axis][j])>=.9763f) { apart=0; break; }
            if (apart) { ++g_pose_diag.rotation_run_return[length-1]; break; }
        }
        for (int j=7;j>0;--j)
            memcpy(motion->diag_rotation_history[axis][j],motion->diag_rotation_history[axis][j-1],sizeof(q[axis]));
        memcpy(motion->diag_rotation_history[axis][0],q[axis],sizeof(q[axis]));
    }
    if (motion->diag_rotation_count<8) ++motion->diag_rotation_count;
    memcpy(motion->diag_quat[1],motion->diag_quat[0],sizeof(motion->diag_quat[0]));
    memcpy(motion->diag_quat[0],q,sizeof(q));
    if (motion->diag_quat_count<2) ++motion->diag_quat_count;
    if ((g_pose_diag.quat_samples & 7u)==0 && rr_read_batch(reads,3)==3) {
        ++g_pose_diag.pair_samples;
        for (int i=0;i<3;++i) if (diag_quat_similarity(q[i],again[i].q)<.9763f) {
            ++g_pose_diag.pair_changes; break;
        }
    }
}


static void filter_arm_branches(const ENT_CACHE* e,MOTION* motion,MESH_TRS* trs,int first,int count,
                                DWORD now) {
    if(!motion || !e->cham_ready)return;
    const BR_Config* cfg = br_get();
    int live_combat = (cfg && (cfg->aa_on || cfg->trig_on));
    int reset=!motion->mesh_valid || motion->mesh_h!=e->mesh_h || motion->mesh_head!=e->mesh_native[0] ||
              motion->cham_root!=e->cham_native[0] || now-motion->mesh_time>=100 || live_combat;
    const int chain_parents[4]={-1,0,1,2};
    MESH_TRS torso[4];float torso_q[4][4];int valid_torso=1;
    for(int b=0;b<4;++b) {
        int index=e->cham_idx[b]-first;
        if(index<0 || index>=count){valid_torso=0;break;}
        torso[b]=trs[index];memcpy(torso_q[b],torso[b].q,sizeof(torso_q[b]));
    }
    RR_V3 torso_tip;
    if(valid_torso && mesh_point(torso,chain_parents,4,3,&torso_tip)) {
        int hold=live_combat ? 0 : rr_pose_gate_hold(&motion->torso_gate,torso_q,4,&torso_tip.x,now,reset);
        for(int b=0;b<4;++b) {
            if(hold)trs[e->cham_idx[b]-first]=motion->torso_trs[b];
            else motion->torso_trs[b]=torso[b];
        }
    }
    /* Head rotation is outside the spine/neck chain. Hold its facial subtree
       with it, so the face never mixes a transient head with accepted bones. */
    int head_index=e->cham_idx[RR_RIG_M_HEAD_1_JNT]-first;
    if(head_index>=0 && head_index<count) {
        float head_q[4][4]={0};memcpy(head_q[0],trs[head_index].q,sizeof(head_q[0]));
        int hold=live_combat ? 0 : rr_pose_gate_hold(&motion->head_gate,head_q,1,trs[head_index].p,now,reset);
        for(int b=RR_RIG_M_HEAD_1_JNT;b<RR_RIG_L_ARM_0_JNT;++b) {
            int index=e->cham_idx[b]-first,saved=b-RR_RIG_M_HEAD_1_JNT;
            if(index<0 || index>=count)continue;
            if(hold)trs[index]=motion->head_trs[saved];
            else motion->head_trs[saved]=trs[index];
        }
    }
    const int starts[2]={RR_RIG_L_ARM_0_JNT,RR_RIG_R_ARM_0_JNT};
    const int ends[2]={RR_RIG_L_ARMTWIST_JNT,RR_RIG_R_ARMTWIST_JNT};
    for(int side=0;side<2;++side) {
        float q[4][4];MESH_TRS branch[4];int valid=1;
        for(int j=0;j<4;++j) {
            int index=e->cham_idx[starts[side]+j]-first;
            if(index<0 || index>=count) {valid=0;break;}
            memcpy(q[j],trs[index].q,sizeof(q[j]));
            branch[j]=trs[index];
        }
        if(!valid)continue;
        RR_V3 tip;
        if(!mesh_point(branch,chain_parents,4,3,&tip))continue;
        int hold=rr_pose_gate_hold(&motion->arm_gate[side],q,4,&tip.x,now,reset);
        for(int b=starts[side];b<=ends[side];++b) {
            int index=e->cham_idx[b]-first, saved=b-RR_RIG_L_ARM_0_JNT;
            if(index<0 || index>=count)continue;
            if(hold) trs[index]=motion->arm_trs[saved];
            else motion->arm_trs[saved]=trs[index];
        }
        if(hold && g_pose_diag_enabled)++g_pose_diag.arm_branch_holds[side];
    }
}

static int build_mesh_bones(const ENT_CACHE* e, RR_PLAYER* p, DWORD now) {
    static int mesh_batch_state;
    if (!PL(e->mesh_h)) return 0;
    const BR_Config* cfg = br_get();
    int use_cache=(cfg->enabled || cfg->aa_on) && !p->local;
    MOTION* motion=use_cache ? motion_slot(e->obj) : NULL;
    RR_V3 origin=p->pos;
    if (motion && (motion->mesh_h!=e->mesh_h || motion->mesh_head!=e->mesh_native[0])) {
        motion->mesh_valid=0;
        motion->mesh_cham_valid=0;
        motion->diag_quat_count=0;
        motion->diag_rotation_count=0;
        motion->cham_hold_pending=0;
    }
    if (motion && e->cham_ready && motion->cham_root!=e->cham_native[0]) {
        motion->mesh_cham_valid=0;
        motion->diag_quat_count=0;
        motion->diag_rotation_count=0;
        motion->cham_hold_pending=0;
    }
    /* +0x10 is the allocated array size; +0x38 is a free-list index and can
     * be smaller than a valid index or -1. Verify each slot's native pointer. */
    uint8_t header[0x28]; int count=0; uint64_t matrices=0,parents=0,pointers=0;
    if (!rr_read(e->mesh_h+0x10,header,sizeof(header))) return 0;
    memcpy(&count,header,4); memcpy(&matrices,header+8,8);
    memcpy(&parents,header+0x10,8); memcpy(&pointers,header+0x20,8);
    if (count <= 0 || count > 4096 || !PL(matrices) || !PL(parents) || !PL(pointers)) return 0;
    int first = e->mesh_span > 0 ? e->mesh_first : 0;
    if (e->mesh_span > 0) {
        if (first < 0 || first >= count || e->mesh_span > count - first) return 0;
        count = e->mesh_span;
    }
    MESH_TRS trs_stack[1024]; int hier_stack[1024]; uint64_t slots_stack[1024]; RR_V3 pt[5];
    MESH_TRS* trs = trs_stack;
    int* hierarchy = hier_stack;
    uint64_t* slots = slots_stack;
    if (count > 1024) {
        trs = (MESH_TRS*)malloc((size_t)count * sizeof(MESH_TRS));
        hierarchy = (int*)malloc((size_t)count * sizeof(int));
        slots = (uint64_t*)malloc((size_t)count * sizeof(uint64_t));
        if (!trs || !hierarchy || !slots) { free(trs); free(hierarchy); free(slots); return 0; }
    }
    RR_RD_REQ reads[] = {
        {matrices + (uint64_t)first * sizeof(trs[0]), (size_t)count * sizeof(trs[0]), trs},
        {parents + (uint64_t)first * sizeof(hierarchy[0]), (size_t)count * sizeof(hierarchy[0]), hierarchy},
        {pointers + (uint64_t)first * sizeof(slots[0]), (size_t)count * sizeof(slots[0]), slots},
    };
    int copied = -1;
    if (mesh_batch_state >= 0 && reads[0].size + reads[1].size + reads[2].size <= 0xF000) {
        copied = rr_read_batch(reads, (int)_countof(reads));
        if (copied >= 0 && copied != _countof(reads)) {
            if (count > 1024) { free(trs); free(hierarchy); free(slots); }
            return 0;
        }
        if (copied >= 0) mesh_batch_state = 1;
        else if (!mesh_batch_state) mesh_batch_state = -1;
    }
    if (copied < 0) for (size_t i = 0; i < _countof(reads); ++i) {
        if (!read_mesh_array(reads[i].addr, reads[i].dst, reads[i].size)) {
            if (count > 1024) { free(trs); free(hierarchy); free(slots); }
            return 0;
        }
    }
    for (int i = 0; i < count; ++i) {
        int parent = hierarchy[i];
        if (parent != -1) hierarchy[i] = parent >= first && parent < first + count ? parent - first : -2;
    }
    diagnose_local_rotations(e,motion,trs,first,count,matrices);
#ifdef RR_CAPTURE_LOCAL
    RR_CAPTURE_LOCAL(e,trs,first,count,now);
#endif
    /* Always track live Unity TransformAccess joints directly without freezing arms or rejecting rapid pose updates. */
    (void)filter_arm_branches;
    float max_root_xz = p->inveh ? 35.0f : 6.0f;
    float max_root_y  = p->inveh ? 12.0f : 4.0f;
    for (int i = 4; i >= 0; --i) {
        int index = e->mesh_idx[i] - first;
        if (index < 0 || index >= count || !PL(e->mesh_native[i]) || slots[index] != e->mesh_native[i]) {
            if (count > 1024) { free(trs); free(hierarchy); free(slots); }
            return 0;
        }
        if (!mesh_point(trs, hierarchy, count, index, &pt[i])) {
            if (count > 1024) { free(trs); free(hierarchy); free(slots); }
            return 0;
        }
        if (i == 4) {
            if (fabsf(pt[4].x-p->pos.x)>max_root_xz || fabsf(pt[4].y-p->pos.y)>max_root_y || fabsf(pt[4].z-p->pos.z)>max_root_xz) {
                if (count > 1024) { free(trs); free(hierarchy); free(slots); }
                return 0;
            }
        } else {
            if (fabsf(pt[i].x-pt[4].x)>2.5f || fabsf(pt[i].y-pt[4].y)>3.0f || fabsf(pt[i].z-pt[4].z)>2.5f) {
                if (count > 1024) { free(trs); free(hierarchy); free(slots); }
                return 0;
            }
        }
    }
    RR_V3 chain[7] = { pt[4], pt[4], pt[3], pt[2], pt[1], pt[0], pt[0] };
    chain[1].y += p->crouch == 1 ? 0.48f : (p->inveh ? 0.55f : 0.88f); /* pelvis estimate */
    chain[6].y += 0.10f; /* top of head estimate */
    for (int i = 0; i < 7; ++i) {
        p->bone[i][0]=chain[i].x; p->bone[i][1]=chain[i].y; p->bone[i][2]=chain[i].z;
    }
    p->nbones=7;
    p->full_rig=0;
    p->bone_group[0]=5; p->bone_group[1]=4; p->bone_group[2]=3; p->bone_group[3]=1;
    p->mesh_bones=1;
    int need_full_joints = cfg->cham_on || cfg->show_skeleton || cfg->show_head || cfg->aa_on || cfg->trig_on;
    if (e->cham_ready && need_full_joints &&
        !build_cham_skin(e, p, trs, hierarchy, slots, first, count, pt[4], cfg->cham_on ? 1 : 0)) {
        p->cham_valid=0; p->full_rig=0;
    }
    if (count > 1024) { free(trs); free(hierarchy); free(slots); }
    if (p->cham_valid) p->cham_sample_at=now;
    int has_head2 = p->full_rig && isfinite(p->bone[RR_RIG_M_HEAD_2_JNT][0]);
    int top_bone = has_head2 ? RR_RIG_M_HEAD_2_JNT : RR_RIG_M_HEAD_1_JNT;
    float head_offset = has_head2 ? 0.0f : 0.24f;
    RR_V3 top = p->full_rig ? (RR_V3){p->bone[top_bone][0], p->bone[top_bone][1] + head_offset, p->bone[top_bone][2]} : chain[6];
    if (motion) {
        if (p->cham_valid) {
            p->cham_sample_at = now;
            motion->cham_root = e->cham_native[0];
            motion->cham_time = now;
            motion->cham_origin = origin;
            motion->cham_yaw = p->rot_yaw;
            motion->mesh_cham_valid = 1;
            memcpy(motion->cham_skin,p->cham_skin,sizeof(motion->cham_skin));
        }
        motion->mesh_h=e->mesh_h; motion->mesh_head=e->mesh_native[0];
        motion->mesh_time=now; motion->mesh_origin=origin; motion->mesh_cham_ready=e->cham_ready;
        motion->mesh_nbones=p->nbones; motion->mesh_full_rig=p->full_rig;
        memcpy(motion->mesh_group,p->bone_group,sizeof(motion->mesh_group));
        motion->mesh_feet=pt[4]; motion->mesh_top=top;
        memcpy(motion->mesh_bone,p->bone,sizeof(motion->mesh_bone));
        motion->mesh_valid=1;
    }
    p->pos=pt[4]; p->head=top;
    return 1;
}

#ifdef RR_PORT_DIAGNOSTICS
static int vehicle_marker_position(const VEH_CACHE* v, const RR_V3* model, RR_V3* out) {
    if (!PL(v->marker_transform) || !PL(v->marker_native) || !PL(v->marker_h) ||
        rr_u64(v->marker_transform+0x10)!=v->marker_native) return 0;
    uint8_t native_fields[12], header[0x28]; uint64_t h=0, matrices=0,parents=0,pointers=0;
    int capacity=0,idx=-1;
    if (!rr_read(v->marker_native+0x28,native_fields,sizeof(native_fields))) return 0;
    memcpy(&h,native_fields,8); memcpy(&idx,native_fields+8,4);
    if (h!=v->marker_h || !rr_read(h+0x10,header,sizeof(header))) return 0;
    memcpy(&capacity,header,4); memcpy(&matrices,header+8,8);
    memcpy(&parents,header+0x10,8); memcpy(&pointers,header+0x20,8);
    if (capacity<1 || capacity>2048 || idx!=v->marker_idx || idx<0 || idx>=capacity ||
        !PL(matrices) || !PL(parents) || !PL(pointers) || rr_u64(pointers+(uint64_t)idx*8)!=v->marker_native) return 0;
    MESH_TRS trs[2048]; int hierarchy[2048]; RR_V3 pos;
    if (!read_mesh_array(matrices,trs,(size_t)capacity*sizeof(trs[0])) ||
        !read_mesh_array(parents,hierarchy,(size_t)capacity*sizeof(hierarchy[0])) ||
        !mesh_point(trs,hierarchy,capacity,idx,&pos)) return 0;
    float x=pos.x-model->x,y=pos.y-model->y,z=pos.z-model->z;
    if (x*x+y*y+z*z>225.0f) return 0;
    *out=pos; return 1;
}

/* Camera. */
#endif
static int read_camera_from_local(RR_CAMERA* cam) {
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    int count = g_ncache;
    static ENT_CACHE loc[RR_MAX_PLAYERS];
    memcpy(loc, g_cache, sizeof(ENT_CACHE) * (size_t)count);
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
    for (int i = 0; i < count; i++) {
        if (!loc[i].local) continue;
        float pos[3] = { 0, 0, 0 }, look[3] = { 0, 0, 0 };
        if (!rr_read(loc[i].tr + RR_OFF_CTM_X, pos, sizeof(pos))) return 0;
        uint64_t lm = rr_u64(loc[i].obj + RR_OFF_LOOK_MODEL);
        if (!PL(lm)) return 0;
        if (!rr_read(lm + 0x10, look, sizeof(look))) return 0;
        float len = sqrtf(look[0]*look[0] + look[1]*look[1] + look[2]*look[2]);
        if (len < 0.5f) return 0;
        look[0] /= len; look[1] /= len; look[2] /= len;
        /* Eye position, no lateral offset: the 2.5 m third-person pull-back made
         * the projection drift as the look direction changed. */
        cam->pos.x = pos[0];
        cam->pos.y = pos[1] + 1.60f;
        cam->pos.z = pos[2];
        cam->fwd.x = look[0]; cam->fwd.y = look[1]; cam->fwd.z = look[2];
        cam->rot.w = 1.0f;
        cam->fov = g_fov;
        cam->valid = 1;
        return 1;
    }
    return 0;
}

static int read_camera(RR_CAMERA* cam) {
    memset(cam, 0, sizeof(*cam));
    /* The real camera is third-person and sits on the player: use it whenever it
     * is near them. The local-eye fallback is first-person, which offsets every
     * marker, so it is only used when no plausible camera exists. */
    if (camera_near_local(g_cam_obj) == 1) {
        if (read_coherent_camera_buf(g_cam_obj, cam)) {
            cam->fov = g_fov;
            /* CinemachineBrain.CurrentCameraState.Lens.FieldOfView is the
             * blended vertical FOV, including aiming and camera transitions. */
            uint64_t aim = g_aim_updater, world = g_world;
            DWORD now = GetTickCount();
            uint64_t brain = 0;
            if (PL(g_cached_brain) && g_cached_brain_aim == aim &&
                g_cached_brain_world == world && now - g_cached_brain_at < 500) {
                brain = g_cached_brain;
            } else if (PL(aim) && PL(g_battle) && rr_u64(g_battle+RR_OFF_BATTLE_WORLD)==world &&
                       rr_u64(aim+RR_OFF_AIM_BATTLE)==g_battle && class_named(rr_u64(aim),"BattleAimTargetUpdater")) {
                uint64_t b = rr_u64(aim+RR_OFF_AIM_BRAIN);
                if (PL(b) && class_named(rr_u64(b),"CinemachineBrain")) {
                    brain = b;
                    AcquireSRWLockExclusive(&g_maincam_lock);
                    g_cached_brain = b;
                    g_cached_brain_aim = aim;
                    g_cached_brain_world = world;
                    g_cached_brain_at = now;
                    ReleaseSRWLockExclusive(&g_maincam_lock);
                }
            }
            if (PL(brain)) {
                RR_CAMERA tr_cam = *cam;
                if (read_maincam_transform(brain, world, cam->pos, 1, &tr_cam)) {
                    *cam = tr_cam;
                } else {
                    float fov = 0; RR_V3 raw;
                    if (rr_read(brain + RR_OFF_BRAIN_CAM_STATE, &fov, sizeof(fov)) &&
                        rr_read(brain + RR_OFF_BRAIN_CAM_STATE + RR_OFF_CAMSTATE_RAW_POS, &raw, sizeof(raw)) &&
                        isfinite(fov) && fov>10.0f && fov<170.0f &&
                        isfinite(raw.x) && isfinite(raw.y) && isfinite(raw.z)) {
                        float dx=raw.x-cam->pos.x, dy=raw.y-cam->pos.y, dz=raw.z-cam->pos.z;
                        if (dx*dx+dy*dy+dz*dz < 10000.0f) cam->fov=fov;
                    } else {
                        AcquireSRWLockExclusive(&g_maincam_lock);
                        g_cached_brain = 0;
                        ReleaseSRWLockExclusive(&g_maincam_lock);
                    }
                }
            }
            cam->valid = 1;
            cam->model_source = g_cam_obj;

            return 1;
        }
    }
    return read_camera_from_local(cam);
}

/* Init. */
/* Diagnostic-only bootstrap: identify the character class from the live
 * UnityEntry roster instead of doing a full class discovery scan. */
int game_pose_diag_init(uint64_t world_hint) {
    ENTRY_ROOTS roots;
    if (!entry_roots(&roots)) {
        memset(&roots,0,sizeof(roots));
        if (!u_is(world_hint,"WorldEntitiesModel")) return 0;
        roots.world=world_hint;
    }
    uint64_t entries=0; int n=0, stride=0;
    uint64_t dict=rr_u64(roots.world + RR_OFF_WEM_BATTLE_CHARS);
    if (!u_dict(dict,&n,&entries,&stride) || stride!=0x18 || n<1 || n>4096) return 0;
    for (int i=0;i<n;++i) {
        uint64_t obj=rr_u64(entries+(uint64_t)i*stride+0x10);
        if (u_is(obj,"BattleCharacterModel")) { g_k_char=u_klass(obj); break; }
    }
    if (!g_k_char) return 0;
    g_world=roots.world; g_k_world=u_klass(roots.world); g_battle=roots.battle;g_battle_model=roots.battle_model;
    g_cam_obj=roots.camera; g_k_cam=roots.camera?u_klass(roots.camera):0;
    if (!g_cs_ready) { InitializeCriticalSection(&g_cache_cs); g_cs_ready=1; }
    xf_pool_init();
    find_heap_regions();
    instance_scan(g_inst_lo,g_inst_hi);
    if (InterlockedCompareExchange(&g_worker_started,1,0)==0) {
        HANDLE worker=CreateThread(NULL,0,scan_worker,NULL,0,NULL);
        if (worker) CloseHandle(worker); else InterlockedExchange(&g_worker_started,0);
    }
    return 1;
}
static void diag_step(const char* msg) {
    char p[MAX_PATH];
    GetModuleFileNameA(NULL, p, MAX_PATH);
    char* s = strrchr(p, '\\');
    if (s) *(s + 1) = 0;
    strncat(p, "diag.log", MAX_PATH - strlen(p) - 1);
    FILE* f = fopen(p, "a");
    if (f) {
        fprintf(f, "%lu %s\n", (unsigned long)GetTickCount(), msg);
        fclose(f);
    }
}

int game_init(void) {
    diag_step("game_init: start");
    uint32_t size = 0;
    if (!rr_module("GameAssembly.dll", &g_module, &size)) {
        diag_step("game_init: GameAssembly.dll not found");
        set_status("GameAssembly.dll not found");
        return 0;
    }
    diag_step("game_init: module ok, runtime_load");
    runtime_load();
    chain_load("robrun_chain.txt");

    if (!g_cs_ready) { InitializeCriticalSection(&g_cache_cs); g_cs_ready = 1; }
    xf_pool_init();

    diag_step("game_init: resolve BattleCharacterModel");
    if (!g_k_char || !class_named(g_k_char, "BattleCharacterModel"))
        g_k_char = 0;
    if (!g_k_char && g_module) {
        uint64_t tk = rr_u64(g_module + RR_TI_BATTLECHARACTERMODEL);
        if (tk == 0) {
            diag_step("game_init: IL2CPP not initialized yet");
            set_status("waiting for game init...");
            return 0;
        }
        if (PL(tk) && class_named(tk, "BattleCharacterModel")) g_k_char = tk;
    }
    if (!g_k_char) {
        find_heap_regions();
        g_k_char = resolve_class("BattleCharacterModel");
    }
    if (!g_k_char) { diag_step("game_init: BattleCharacterModel not found"); set_status("BattleCharacterModel class not found [%s]", g_dbg); return 0; }
    diag_step("game_init: resolve BattleCameraModel");
    if (!g_k_cam || !class_named(g_k_cam, "BattleCameraModel")) g_k_cam = 0;
    if (!g_k_cam && g_module) {
        uint64_t tk = rr_u64(g_module + RR_TI_BATTLECAMERAMODEL);
        if (PL(tk) && class_named(tk, "BattleCameraModel")) g_k_cam = tk;
    }

    /* Try direct UnityEntry -> Game -> GameModel -> BattleModel -> WorldEntitiesModel first (fast path). */
    diag_step("game_init: entry_roots");
    ENTRY_ROOTS roots;
    if (entry_roots(&roots)) {
        g_world = roots.world;
        g_k_world = u_klass(roots.world);
        g_battle = roots.battle;
        g_battle_model = roots.battle_model;
        if (PL(roots.global_model))
            InterlockedExchange64((volatile LONG64*)&g_global_model, (LONG64)roots.global_model);
        if (PL(roots.game))
            InterlockedExchange64((volatile LONG64*)&g_game, (LONG64)roots.game);
        if (roots.camera) g_cam_obj = roots.camera;
    }
    if (!g_k_cam) {
        if (!g_nregions) find_heap_regions();
        g_k_cam = resolve_camera_class("BattleCameraModel");
    }
    diag_step("game_init: resolve_world_class");
    if (g_k_world && !class_named(g_k_world, "WorldEntitiesModel")) g_k_world = 0;
    if (!g_k_world && g_module) {
        uint64_t tk = rr_u64(g_module + RR_TI_WORLDENTITIESMODEL);
        if (PL(tk) && class_named(tk, "WorldEntitiesModel")) g_k_world = tk;
    }
    if (!g_k_world) {
        if (!g_nregions) find_heap_regions();
        g_k_world = resolve_world_class();
    }
    if (g_k_world && !PL(g_world) && g_saved_pid == g_rr_pid &&
        PL(g_saved_world) && rr_u64(g_saved_world) == g_k_world)
        g_world = g_saved_world;
    diag_step("game_init: instance_scan");
    int n = instance_scan(g_inst_lo, g_inst_hi);
    g_last_scan = GetTickCount();
    diag_step("game_init: find_camera_scan");
    if (n > 0 && (!g_cam_obj || !camera_validate(g_cam_obj))) {
        if (!g_nregions) find_heap_regions();
        g_cam_obj = find_camera_scan();
    }
    runtime_save();

    if (InterlockedCompareExchange(&g_worker_started, 1, 0) == 0) {
        HANDLE worker = CreateThread(NULL, 0, scan_worker, NULL, 0, NULL);
        if (worker) CloseHandle(worker);
        else InterlockedExchange(&g_worker_started, 0);
    }
    set_status("instance scan: %d characters, camera=%s", n,
               camera_near_local(g_cam_obj) == 1 ? "model" : "local");
    diag_step("game_init: done");
    return n > 0;
}

int game_discovery_active(void) { return InterlockedCompareExchange(&g_worker_started, 0, 0) != 0; }

#ifdef RR_PORT_DIAGNOSTICS
int game_is_aiming(void) {
    uint64_t local = 0, world = g_world;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    for (int i = 0; i < g_ncache; ++i) if (g_cache[i].local) { local = g_cache[i].obj; break; }
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
    if (!PL(world) || !PL(local) || rr_u64(world) != g_k_world || rr_u64(local) != g_k_char) return 0;
    uint64_t priv = rr_u64(local + 0x10);
    if (!PL(priv) || !class_named(rr_u64(priv), "BattleCharacterPrivateModel")) return 0;
    uint64_t aiming = rr_u64(priv + RR_OFF_PRIVATE_MODEL_AIMING);
    if (!PL(aiming) || !class_named(rr_u64(aiming), "AimingModel")) return 0;
    uint64_t data = rr_u64(aiming + 0x10);
    if (!PL(data) || !class_named(rr_u64(data), "BoolData")) return 0;
    uint8_t value = 0;
    return rr_read(data + 0x18, &value, 1) && value == 1 && world == g_world;
}

int game_shot_event(void) {
    static __declspec(thread) uint64_t cached_world, cached_local, cached_event;
    static __declspec(thread) DWORD validated_at;
    uint64_t local=0, world=g_world;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    for (int i=0;i<g_ncache;++i) if (g_cache[i].local) { local=g_cache[i].obj; break; }
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);
    if (!PL(world) || !PL(local)) { cached_event=0; return -1; }
    DWORD now=GetTickCount();
    if (!PL(cached_event) || cached_world!=world || cached_local!=local || now-validated_at>=100) {
        cached_event=0;
        if (rr_u64(world)!=g_k_world || rr_u64(local)!=g_k_char) return -1;
        uint64_t priv=rr_u64(local+RR_OFF_CHAR_PRIVATE);
        if (!PL(priv) || !class_named(rr_u64(priv),"BattleCharacterPrivateModel")) return -1;
        uint64_t event=rr_u64(priv+RR_OFF_PBM_EVENT);
        if (!PL(event) || !class_named(rr_u64(event),"EventModel") || world!=g_world) return -1;
        cached_world=world; cached_local=local; cached_event=event; validated_at=now;
    }
    uint8_t invoked=0;
    if (!rr_read(cached_event+0x10,&invoked,1) || invoked>1 || world!=g_world) { cached_event=0; return -1; }
    return invoked ? 1 : 0;
}


#endif
/* Extrapolate the replicated position between observed updates.
 * The sampled build used roughly 50 ms network ticks. Estimate velocity from
 * position changes, then lead by elapsed time within a bounded window. This
 * is an estimate: stops and direction changes can temporarily be predicted
 * incorrectly. A successfully sampled live rig overrides this fallback.
 */
typedef struct { uint64_t key; RR_V3 raw, vel; DWORD changed; } EX_SLOT;
static EX_SLOT g_ex[RR_MAX_PLAYERS];

static EX_SLOT* find_ex_slot(uint64_t obj, DWORD now) {
    int free_idx = -1, oldest_idx = 0;
    DWORD oldest_age = 0;
    for (int k = 0; k < RR_MAX_PLAYERS; ++k) {
        if (g_ex[k].key == obj) return &g_ex[k];
        if (g_ex[k].key == 0 && free_idx < 0) free_idx = k;
        DWORD age = now - g_ex[k].changed;
        if (k == 0 || age >= oldest_age) {
            oldest_age = age;
            oldest_idx = k;
        }
    }
    return &g_ex[(free_idx >= 0) ? free_idx : oldest_idx];
}

/* Persist hide state across brief reads and >60s durations while clearing on
 * world switches, slot disconnects/identity swaps, respawns outside, or another
 * player occupying the hide object. */
typedef struct {
    int used, id, near_object, seen;
    int object_id, voice_candidate, voice_latched;
    int32_t voice_object_id;
    int64_t public_id;
    uint64_t identity;
    DWORD last_seen, last_near;
    RR_V3 last_pos;
    RR_V3 object_pos;
    RR_V3 object_anchor;
    unsigned relationships;
    char name[RR_NAME_MAX], clan_tag[32], role[20], weapon[20];
} HIDE_GUESS;
static HIDE_GUESS g_hide_guesses[RR_MAX_PLAYERS];
static uint64_t g_guess_world;

static void reset_hide_guesses_for_world(uint64_t world) {
    if (!world || g_guess_world != world) {
        memset(g_hide_guesses, 0, sizeof(g_hide_guesses));
        g_guess_world = world;
    }
}

static const RR_HIDE_SLOT* find_hide_slot(const RR_HIDE_SLOT* slots, int nslots, int id) {
    if (!slots || nslots <= 0 || id <= 0) return NULL;
    for (int s = 0; s < nslots; ++s) {
        if (slots[s].id == id) return &slots[s];
    }
    return NULL;
}

static const HIDE_OBJECT* find_hide_object_by_id(const HIDE_OBJECT* objects, int nobjects, int id) {
    if (!objects || nobjects <= 0 || id < 0) return NULL;
    for (int o = 0; o < nobjects; ++o) {
        if (objects[o].id == id) return &objects[o];
    }
    return NULL;
}

static HIDE_GUESS* find_or_alloc_hide_guess(int id, int create, DWORD now) {
    HIDE_GUESS* empty_slot = NULL;
    HIDE_GUESS* dormant_slot = NULL;
    HIDE_GUESS* oldest_slot = NULL;
    for (int j = 0; j < RR_MAX_PLAYERS; ++j) {
        HIDE_GUESS* g = &g_hide_guesses[j];
        if (g->used && g->id == id) return g;
        if (!create) continue;
        if (!g->used) {
            if (!empty_slot) empty_slot = g;
            continue;
        }
        int active = g->seen || g->voice_latched || g->near_object;
        if (!active && (!dormant_slot || (DWORD)(now - g->last_seen) > (DWORD)(now - dormant_slot->last_seen))) {
            dormant_slot = g;
        }
        if (!oldest_slot || (DWORD)(now - g->last_seen) > (DWORD)(now - oldest_slot->last_seen)) {
            oldest_slot = g;
        }
    }
    if (!create) return NULL;
    HIDE_GUESS* slot = empty_slot ? empty_slot : (dormant_slot ? dormant_slot : oldest_slot);
    if (!slot) return NULL;
    memset(slot, 0, sizeof(*slot));
    slot->used = 1;
    slot->id = id;
    slot->voice_object_id = -1;
    slot->last_seen = now;
    return slot;
}

static RR_PLAYER* find_player_entry(RR_PLAYER* out, int count, int id) {
    for (int i = 0; i < count; ++i) {
        if (out[i].valid && !out[i].is_vehicle && !out[i].is_loot && out[i].id == id)
            return &out[i];
    }
    return NULL;
}

static float hide_object_min_d2(const HIDE_OBJECT* obj, RR_V3 ppos, float* out_dy) {
    float dx0 = ppos.x - obj->pos.x, dz0 = ppos.z - obj->pos.z;
    float dy0 = fabsf(ppos.y - obj->pos.y);
    float d2 = dx0 * dx0 + dz0 * dz0;
    float dy = dy0;
    if (obj->has_interaction) {
        float dx1 = ppos.x - obj->anchor.x, dz1 = ppos.z - obj->anchor.z;
        float dy1 = fabsf(ppos.y - obj->anchor.y);
        float d2_1 = dx1 * dx1 + dz1 * dz1;
        if (d2_1 < d2) {
            d2 = d2_1;
            dy = dy1;
        }
    }
    if (out_dy) *out_dy = dy;
    return d2;
}

static RR_PLAYER* init_hidden_player(RR_PLAYER* out, int* count, int max, int id,
                                     const HIDE_GUESS* history, const RR_HIDE_SLOT* slot,
                                     const char* local_clan) {
    RR_PLAYER* p = find_player_entry(out, *count, id);
    if (p) return p;
    if (*count >= max) return NULL;
    p = &out[(*count)++];
    memset(p, 0, sizeof(*p));
    p->id = id;
    p->health = -1;
    p->max_health = -1;
    p->armor = -1;
    p->crouch = -1;
    if (history) {
        p->public_id = history->public_id;
        p->eos_hash = history->identity;
        p->relationships = history->relationships;
        snprintf(p->role, sizeof(p->role), "%s", history->role);
        snprintf(p->weapon, sizeof(p->weapon), "%s", history->weapon);
        snprintf(p->name, sizeof(p->name), "%s", history->name);
    }
    if (slot) {
        if (slot->public_id > 0 && p->public_id <= 0) p->public_id = slot->public_id;
        if (slot->identity && !p->eos_hash) p->eos_hash = slot->identity;
        if (is_placeholder_player_name(p->name) && !is_placeholder_player_name(slot->name))
            snprintf(p->name, sizeof(p->name), "%s", slot->name);
        if (local_clan && local_clan[0] && slot->clan_tag[0] && strcmp(local_clan, slot->clan_tag) == 0)
            p->relationships |= RR_REL_CLAN;
    } else if (history && local_clan && local_clan[0] && history->clan_tag[0] && strcmp(local_clan, history->clan_tag) == 0) {
        p->relationships |= RR_REL_CLAN;
    }
    return p;
}

static void update_hide_guesses(const RR_PLAYER* out, int raw_count, uint64_t world,
                                const HIDE_OBJECT* objects, int nobjects, DWORD now) {
    reset_hide_guesses_for_world(world);
    if (!world) return;
    int have_local = 0;
    for (int i = 0; i < raw_count; ++i) {
        if (out[i].valid && out[i].local == RR_LOCAL_CONFIRMED) { have_local = 1; break; }
    }
    if (!have_local) return;
    for (int j = 0; j < RR_MAX_PLAYERS; ++j) g_hide_guesses[j].seen = 0;

    for (int i = 0; i < raw_count; ++i) {
        const RR_PLAYER* p = &out[i];
        if (!p->valid || p->local || p->is_loot || p->is_vehicle || p->id <= 0) continue;
        HIDE_GUESS* slot = find_or_alloc_hide_guess(p->id, 1, now);
        if (!slot) continue;
        slot->seen = 1;
        slot->last_seen = now;
        slot->last_pos = p->pos;
        slot->relationships = p->relationships;
        if (p->public_id > 0) slot->public_id = p->public_id;
        if (p->eos_hash) slot->identity = p->eos_hash;
        if (!is_placeholder_player_name(p->name) || !slot->name[0])
            snprintf(slot->name, sizeof(slot->name), "%s", p->name);
        snprintf(slot->role, sizeof(slot->role), "%s", p->role);
        snprintf(slot->weapon, sizeof(slot->weapon), "%s", p->weapon);

        if (p->dead || p->inveh) {
            slot->near_object = 0;
            slot->voice_candidate = 0;
            slot->voice_latched = 0;
            slot->voice_object_id = -1;
            continue;
        }
        if (p->hidden_in_object) {
            /* Keep guess state intact while the live character is still inside
             * the closet so streaming out does not lose tracking. */
            slot->near_object = 1;
            slot->last_near = now;
            float best = 4.0f;
            for (int j = 0; j < nobjects; ++j) {
                float dy = 0.0f;
                float d2 = hide_object_min_d2(&objects[j], p->pos, &dy);
                if (dy <= 3.0f && d2 <= best) {
                    best = d2;
                    slot->object_id = objects[j].id;
                    slot->object_pos = objects[j].pos;
                    slot->object_anchor = objects[j].anchor;
                }
            }
            continue;
        }

        /* Player is visibly outside on foot: clear any prior voice latch. */
        slot->voice_candidate = 0;
        slot->voice_latched = 0;
        slot->voice_object_id = -1;

        float closest = 10.5625f; /* 3.25m XZ */
        int found = 0;
        const HIDE_OBJECT* best_obj = NULL;
        for (int j = 0; j < nobjects; ++j) {
            float dy = 0.0f;
            float d2 = hide_object_min_d2(&objects[j], p->pos, &dy);
            if (dy <= 3.0f && d2 <= closest) {
                closest = d2;
                best_obj = &objects[j];
                found = 1;
            }
        }
        if (found && best_obj) {
            slot->near_object = 1;
            slot->last_near = now;
            slot->object_id = best_obj->id;
            slot->object_pos = best_obj->pos;
            slot->object_anchor = best_obj->anchor;
        } else if (slot->near_object) {
            HIDE_OBJECT cur_obj_proxy = {0};
            cur_obj_proxy.pos = slot->object_pos;
            cur_obj_proxy.anchor = slot->object_anchor;
            cur_obj_proxy.has_interaction = 1;
            float dy = 0.0f;
            float away_d2 = hide_object_min_d2(&cur_obj_proxy, p->pos, &dy);
            if ((DWORD)(now - slot->last_near) > 3000u || away_d2 > 30.25f || dy > 4.0f) {
                slot->near_object = 0;
            }
        }
    }
}

/* Slot membership survives streamed-out character models. Account identity
 * prevents a recycled slot from inheriting the previous player's guess. */
static int apply_hide_signals(RR_PLAYER* out, int count, int max, uint64_t world,
                              const RR_HIDE_SLOT* slots, int nslots, int slots_known,
                              const HIDE_OBJECT* objects, int nobjects,
                              const PARTY_HP_ENTRY* party, int nparty,
                              const char* local_clan, DWORD now) {
    reset_hide_guesses_for_world(world);
    if (!world) return count;
    int local_id = -1;
    for (int i = 0; i < count; ++i) {
        if (out[i].valid && out[i].local == RR_LOCAL_CONFIRMED) { local_id = out[i].id; break; }
    }
    if (slots_known) {
        for (int j = 0; j < RR_MAX_PLAYERS; ++j) {
            HIDE_GUESS* g = &g_hide_guesses[j];
            if (!g->used) continue;
            const RR_HIDE_SLOT* slot = find_hide_slot(slots, nslots, g->id);
            if (!slot || (g->identity && slot->identity && g->identity != slot->identity)) {
                memset(g, 0, sizeof(*g));
                continue;
            }
            if (slot->public_id > 0) g->public_id = slot->public_id;
            if (slot->identity) g->identity = slot->identity;
            if (!is_placeholder_player_name(slot->name) && is_placeholder_player_name(g->name)) snprintf(g->name, sizeof(g->name), "%s", slot->name);
            if (slot->clan_tag[0]) snprintf(g->clan_tag, sizeof(g->clan_tag), "%s", slot->clan_tag);
            /* VoiceChatBattlePlayerHideObjectIdUpdater sends -1 on silence / PTT
             * release while the player is still hidden. Keep voice_latched intact
             * until respawn outside, slot removal, or closet occupant takeover. */
        }
    }
    if (local_id < 0) return count;

    if (slots_known) {
        for (int s = 0; s < nslots; ++s) {
            const RR_HIDE_SLOT* slot = &slots[s];
            if (slot->id <= 0 || slot->id == local_id || !slot->voice_known || slot->voice_hide_id < 0) continue;
            const HIDE_OBJECT* object = find_hide_object_by_id(objects, nobjects, slot->voice_hide_id);
            if (!object) continue;
            int confirmed = object->occupant_known && object->occupant == slot->id;
            if (object->occupant_known && object->occupant >= 0 && !confirmed) continue;

            RR_PLAYER* p = find_player_entry(out, count, slot->id);
            if (p && !p->hidden_in_object && !confirmed) continue;

            HIDE_GUESS* history = find_or_alloc_hide_guess(slot->id, 1, now);
            if (history) {
                if (slot->public_id > 0) history->public_id = slot->public_id;
                if (slot->identity) history->identity = slot->identity;
                if (slot->name[0] && (!is_placeholder_player_name(slot->name) || !history->name[0]))
                    snprintf(history->name, sizeof(history->name), "%s", slot->name);
                if (slot->clan_tag[0]) snprintf(history->clan_tag, sizeof(history->clan_tag), "%s", slot->clan_tag);
                history->voice_candidate = 1;
                history->voice_latched = 1;
                history->voice_object_id = object->id;
                history->object_id = object->id;
                history->object_pos = object->pos;
                history->object_anchor = object->anchor;
                history->near_object = 1;
                history->last_near = now;
                if (p && p->hidden_in_object) history->relationships = p->relationships;
            }
            if (!p) p = init_hidden_player(out, &count, max, slot->id, history, slot, local_clan);
            if (!p) continue;
            p->valid = 1;
            p->hidden_in_object = confirmed ? 1 : (p->hidden_in_object == 1 ? 1 : 2);
            p->pos = object->pos;
            p->head = object->anchor;
            p->cham_valid = 0; p->nbones = 0; p->mesh_bones = 0; p->full_rig = 0;
        }
    }

    for (int o = 0; o < nobjects; ++o) {
        const HIDE_OBJECT* object = &objects[o];
        if (!object->occupant_known || object->occupant <= 0 || object->occupant == local_id) continue;
        const RR_HIDE_SLOT* slot = slots_known ? find_hide_slot(slots, nslots, object->occupant) : NULL;
        HIDE_GUESS* history = find_or_alloc_hide_guess(object->occupant, 1, now);
        if (history) {
            if (slot && slot->public_id > 0) history->public_id = slot->public_id;
            if (slot && slot->identity) history->identity = slot->identity;
            if (slot && slot->name[0] && (!is_placeholder_player_name(slot->name) || !history->name[0]))
                snprintf(history->name, sizeof(history->name), "%s", slot->name);
            if (slot && slot->clan_tag[0]) snprintf(history->clan_tag, sizeof(history->clan_tag), "%s", slot->clan_tag);
            history->object_id = object->id;
            history->object_pos = object->pos;
            history->object_anchor = object->anchor;
            history->near_object = 1;
            history->last_near = now;
        }
        RR_PLAYER* p = find_player_entry(out, count, object->occupant);
        if (!p) {
            int in_party = 0;
            for (int k = 0; k < nparty; ++k) {
                if (party[k].entity_id == object->occupant) { in_party = 1; break; }
            }
            if (slots_known && !slot && !in_party) continue;
            p = init_hidden_player(out, &count, max, object->occupant, history, slot, local_clan);
            if (!p) continue;
        }
        p->valid = 1;
        p->hidden_in_object = 1;
        p->pos = object->pos;
        p->head = object->anchor;
        p->cham_valid = 0; p->nbones = 0; p->mesh_bones = 0; p->full_rig = 0;
    }

    for (int k = 0; k < nparty; ++k) {
        int32_t pid = party[k].entity_id;
        int32_t hid = party[k].hide_object_id;
        if (pid <= 0 || pid == local_id || hid < 0) continue;
        const HIDE_OBJECT* object = find_hide_object_by_id(objects, nobjects, hid);
        if (!object) continue;
        if (object->occupant_known && object->occupant >= 0 && object->occupant != pid) continue;
        const RR_HIDE_SLOT* slot = slots_known ? find_hide_slot(slots, nslots, pid) : NULL;
        HIDE_GUESS* history = find_or_alloc_hide_guess(pid, 1, now);
        if (history) {
            if (slot && slot->public_id > 0) history->public_id = slot->public_id;
            if (slot && slot->identity) history->identity = slot->identity;
            if (slot && slot->name[0] && (!is_placeholder_player_name(slot->name) || !history->name[0]))
                snprintf(history->name, sizeof(history->name), "%s", slot->name);
            if (slot && slot->clan_tag[0]) snprintf(history->clan_tag, sizeof(history->clan_tag), "%s", slot->clan_tag);
            history->object_id = object->id;
            history->object_pos = object->pos;
            history->object_anchor = object->anchor;
            history->near_object = 1;
            history->last_near = now;
        }
        RR_PLAYER* p = find_player_entry(out, count, pid);
        if (!p) {
            p = init_hidden_player(out, &count, max, pid, history, slot, local_clan);
            if (!p) continue;
        }
        p->valid = 1;
        p->hidden_in_object = 1;
        p->pos = object->pos;
        p->head = object->anchor;
        p->cham_valid = 0; p->nbones = 0; p->mesh_bones = 0; p->full_rig = 0;
    }

    /* Emit persistent proximity-vanish & voice-latched hiding players without
     * any 60-second time limit. */
    for (int j = 0; j < RR_MAX_PLAYERS; ++j) {
        HIDE_GUESS* g = &g_hide_guesses[j];
        if (!g->used || g->seen || g->id <= 0 || g->id == local_id) continue;
        if (find_player_entry(out, count, g->id)) continue;

        int want_emit = 0;
        int emit_obj_id = g->object_id;
        RR_V3 emit_pos = g->object_pos;
        RR_V3 emit_anchor = g->object_anchor;

        if (g->voice_latched && g->voice_object_id >= 0) {
            want_emit = 1;
            emit_obj_id = g->voice_object_id;
        } else if (g->near_object &&
                   (DWORD)(now - g->last_seen) >= 500u &&
                   (DWORD)(g->last_seen - g->last_near) <= 3000u) {
            want_emit = 1;
        }
        if (!want_emit) continue;

        if (nobjects > 0) {
            const HIDE_OBJECT* object = find_hide_object_by_id(objects, nobjects, emit_obj_id);
            if (!object) continue;
            if (object->occupant_known && object->occupant >= 0 && object->occupant != g->id) {
                memset(g, 0, sizeof(*g));
                continue;
            }
            emit_pos = object->pos;
            emit_anchor = object->anchor;
            g->object_pos = object->pos;
            g->object_anchor = object->anchor;
        }

        const RR_HIDE_SLOT* slot = slots_known ? find_hide_slot(slots, nslots, g->id) : NULL;
        RR_PLAYER* p = init_hidden_player(out, &count, max, g->id, g, slot, local_clan);
        if (!p) break;
        p->valid = 1;
        p->hidden_in_object = 2;
        p->pos = emit_pos;
        p->head = emit_anchor;
    }
    return count;
}

static int snapshot_read(RR_PLAYER* out, int max, RR_CAMERA* cam) {
    if (!out || max <= 0) return 0;
    BR_Config* cfg = br_get();
    LONG ex_n = 0;   /* markers led past the simulated tick this pass */

    /* Published snapshot: copied under the lock so the scan worker can swap in
     * a new roster without the read thread ever seeing a half-written entry. */
    static ENT_CACHE snap[RR_MAX_PLAYERS];
    static VEH_CACHE vsnap[RR_MAX_VEHICLES];
    static LOOT_CACHE lsnap[2 * RR_MAX_LOOT + RR_MAX_WORLD_MARKERS];
    static HIDE_OBJECT hide_snap[RR_MAX_HIDE_OBJECTS];
    static RR_HIDE_SLOT hide_slots[RR_MAX_PLAYERS];
    static ROSTER_ID_ENTRY roster_snap[RR_MAX_PLAYERS];
    int nroster = 0;
    PARTY_HP_ENTRY party[MAX_PARTY_HP];
    int nparty = 0;
    int nl = 0;
    if (g_cs_ready) EnterCriticalSection(&g_cache_cs);
    int n = g_ncache < max ? g_ncache : max;
    if (n > 0) memcpy(snap, g_cache, sizeof(ENT_CACHE) * (size_t)n);
    if (g_roster_ids_world == g_world) {
        for (int i = 0; i < RR_MAX_PLAYERS; ++i) {
            if (g_roster_ids[i].used) roster_snap[nroster++] = g_roster_ids[i];
        }
    }
    if (g_party_hp_world == g_world && g_nparty_hp > 0) {
        nparty = (g_nparty_hp < MAX_PARTY_HP) ? g_nparty_hp : MAX_PARTY_HP;
        memcpy(party, g_party_hp, sizeof(PARTY_HP_ENTRY) * (size_t)nparty);
    }
    uint64_t vehicle_world = g_world;
    unsigned vehicle_generation = g_vehicle_generation;
    int want_vehicles = cfg->vehicle_chams || cfg->show_vehicle_markers;
#ifdef RR_PORT_DIAGNOSTICS
    want_vehicles |= cfg->show_vehicles;
#endif
    int nv = want_vehicles && g_vehicle_world == vehicle_world ? g_nvehicles : 0;
    if (nv > 0) memcpy(vsnap, g_vehicles, sizeof(VEH_CACHE) * (size_t)nv);
    uint64_t loot_world = g_world;
    DWORD now = GetTickCount();
    int same_hide_world = (g_hide_world == g_world);
    DWORD hide_age = now - g_hide_stamp;
    int nhide = same_hide_world ? g_nhide_objects : 0;
    if (nhide < 0) nhide = 0;
    if (nhide > RR_MAX_HIDE_OBJECTS) nhide = RR_MAX_HIDE_OBJECTS;
    if (nhide > 0) memcpy(hide_snap, g_hide_objects, sizeof(hide_snap[0]) * (size_t)nhide);
    int hide_slots_known = same_hide_world && hide_age < 10000u && g_hide_snapshot.slots_known;
    int nhide_slots = hide_slots_known ? g_hide_snapshot.nslots : 0;
    if (nhide_slots < 0) nhide_slots = 0;
    if (nhide_slots > RR_MAX_PLAYERS) nhide_slots = RR_MAX_PLAYERS;
    if (nhide_slots > 0) memcpy(hide_slots, g_hide_snapshot.slots, sizeof(hide_slots[0]) * (size_t)nhide_slots);
    const int loot_enabled[] = { cfg->show_loot, cfg->show_loot_nodes };
    for (int slot = 0; slot < 2; ++slot) {
        if (!loot_enabled[slot] || g_loot_world[slot] != loot_world || now - g_loot_stamp[slot] >= 5000) continue;
        int count = g_nloot[slot];
        memcpy(lsnap + nl, g_loot[slot], sizeof(LOOT_CACHE) * (size_t)count);
        nl += count;
    }
    if (g_markers_world == loot_world && now - g_markers_stamp < 5000) {
        memcpy(lsnap + nl, g_world_markers, sizeof(LOOT_CACHE) * (size_t)g_nworld_markers);
        nl += g_nworld_markers;
    }
    if (g_cs_ready) LeaveCriticalSection(&g_cache_cs);

    RR_CAMERA camv = {0};
    if (g_snap_cam_world == g_world && g_snap_cam.valid) {
        camv = g_snap_cam;
    } else {
        read_camera(&camv);
    }

    DWORD tnow = GetTickCount();
    DWORD pose_now = timeGetTime();

    const ENT_CACHE* local = NULL;
    for (int i = 0; i < n; ++i) {
        if (snap[i].local) { local = &snap[i]; break; }
    }
    int local_is_police = local && strcmp(local->role, "cop") == 0;
    const char* local_clan = local ? local->clan_tag : "";

    int written = 0;
    for (int i = 0; i < n && written < max; i++) {
        float f[6] = {0};
        if (snap[i].hidden_in_object) {
            f[0] = snap[i].hidden_pos.x; f[1] = snap[i].hidden_pos.y; f[2] = snap[i].hidden_pos.z;
        } else if (!rr_read(snap[i].tr + RR_OFF_CTM_X, f, TR_READ_LEN)) continue;
        if (!isfinite(f[0]) || !isfinite(f[1]) || !isfinite(f[2])) continue;
        if (fabsf(f[0]) > 500000.0f || fabsf(f[1]) > 500000.0f || fabsf(f[2]) > 500000.0f) continue;

        /* velocity from the previous sample, smoothed; resets on teleports */
        MOTION* m = motion_slot(snap[i].obj);
        if (m->state_world != g_world || m->state_id != snap[i].id) {
            m->state_world = g_world;
            m->state_id = snap[i].id;
            m->was_dead = 0;
            m->dead_at = 0;
            m->alive_pose_at = 0;
        }
        m->t = tnow;
        m->ok = 1;
        RR_V3 sampled_pos = { f[0], f[1], f[2] };

        RR_PLAYER* p = &out[written];
        memset(p, 0, sizeof(*p));
        p->addr = snap[i].obj;
        p->id = snap[i].id;
        p->public_id = snap[i].public_id;
        p->eos_hash = snap[i].eos_hash;
        if (snap[i].cham_ready) p->cham_rig = snap[i].cham_native[0];
        p->health = -1;
        p->max_health = -1;
        p->dead = 0;
        if (PL(snap[i].dead_val_addr)) {
            uint8_t dv = 0;
            if (rr_read(snap[i].dead_val_addr, &dv, 1) && dv <= 1)
                p->dead = (dv == 1) ? 1 : 0;
        } else {
            uint64_t dead_addr = resolve_bool_val_addr(rr_u64(snap[i].obj + RR_OFF_CHAR_ISDEAD));
            uint8_t dv = 0;
            if (PL(dead_addr) && rr_read(dead_addr, &dv, 1) && dv <= 1)
                p->dead = (dv == 1) ? 1 : 0;
        }
        if (!p->dead) {
            uint64_t cdead_addr = snap[i].common_dead_val_addr;
            if (!PL(cdead_addr)) {
                uint64_t data = rr_u64(snap[i].obj + RR_OFF_CHAR_DATA);
                uint64_t common = PL(data) ? rr_u64(data + RR_OFF_DATA_COMMON) : 0;
                if (PL(common)) cdead_addr = resolve_bool_val_addr(rr_u64(common + RR_OFF_COMMON_ISDEAD));
            }
            uint8_t dv = 0;
            if (PL(cdead_addr) && rr_read(cdead_addr, &dv, 1) && dv == 1)
                p->dead = 1;
        }
        int32_t party_hp = -1, party_armor = -1;
        if ((cfg->show_health || cfg->show_healthbar || cfg->show_armor) && snap[i].id > 0) {
            lookup_party_health(party, nparty, snap[i].id,
                                (cfg->show_health || cfg->show_healthbar) ? &party_hp : NULL,
                                cfg->show_armor ? &party_armor : NULL);
        }
        uint64_t hm = PL(snap[i].health_model) ? snap[i].health_model
                                               : resolve_health_model(snap[i].obj, snap[i].local != 0);
        uint64_t hm_val = snap[i].hm_val_addr;
        uint64_t hm_dead_addr = snap[i].hm_dead_addr;
        int32_t hm_max = -1;
        if (PL(hm)) {
            int32_t raw_max = rr_i32(hm + RR_OFF_HEALTH_MAX);
            if (raw_max >= 10 && raw_max <= 10000) hm_max = raw_max;
            if (!PL(hm_dead_addr)) hm_dead_addr = resolve_bool_val_addr(rr_u64(hm + RR_OFF_HEALTH_DEAD));
            if (!p->dead && PL(hm_dead_addr)) {
                uint8_t dv = 0;
                if (rr_read(hm_dead_addr, &dv, 1) && dv == 1) p->dead = 1;
            }
        }
        p->knocked = 0;
        int32_t cfg_max = (snap[i].cfg_max_health >= 10 && snap[i].cfg_max_health <= 10000)
                          ? snap[i].cfg_max_health : -1;
        int32_t known_max = (hm_max > 0) ? hm_max : cfg_max;
        if (cfg->show_health || cfg->show_healthbar) {
            int32_t priv_hp = -1, hm_hp = -1;
            if (PL(hm)) {
                if (!PL(hm_val)) hm_val = resolve_int_val_addr(rr_u64(hm + RR_OFF_HEALTH_VALUE));
                int32_t v = -1;
                if (PL(hm_val) && rr_read(hm_val, &v, sizeof v) && v >= 0 && v <= 10000) hm_hp = v;
            }
            if (PL(snap[i].health_val_addr)) {
                int32_t v = -1;
                if (rr_read(snap[i].health_val_addr, &v, sizeof v) && v >= 0 && v <= 10000) priv_hp = v;
            } else {
                uint64_t data = rr_u64(snap[i].obj + RR_OFF_CHAR_DATA);
                uint64_t private_data = PL(data) ? rr_u64(data + RR_OFF_DATA_PRIVATE) : 0;
                if (u_is(private_data, "BattleCharacterPrivateData")) {
                    uint64_t hobj = rr_u64(private_data + RR_OFF_PRIVATE_HEALTH);
                    uint64_t haddr = resolve_int_val_addr(hobj);
                    int32_t v = -1;
                    if (PL(haddr) && rr_read(haddr, &v, sizeof v) && v >= 0 && v <= 10000) priv_hp = v;
                }
            }
            int ref_max = (known_max > 0) ? known_max : 100;
            int32_t value = hm_hp;
            if (value < 0 || (hm_hp >= ref_max && priv_hp >= 0 && priv_hp < ref_max))
                value = priv_hp;
            if (value < 0 || (party_hp >= 0 && value >= ref_max && party_hp < ref_max))
                value = party_hp;
            if (value < 0 && p->dead)
                value = 0;
            if (value >= 0) {
                p->health = value;
                p->max_health = track_max_health(snap[i].obj, value, known_max);
            }
        }
        p->armor = snap[i].armor;
        if (party_armor >= 0)
            p->armor = (party_armor > 0) ? 1 : 0;
        p->crouch = snap[i].crouch;
        p->local = snap[i].local;
        p->hidden_in_object = snap[i].hidden_in_object;
        if (!p->local) {
            if (local_clan[0] && strcmp(local_clan, snap[i].clan_tag) == 0)
                p->relationships |= RR_REL_CLAN;
            if (local_is_police && strcmp(snap[i].role, "cop") == 0)
                p->relationships |= RR_REL_POLICE;
        }
        p->inveh = snap[i].inveh;
        p->vehicle_id = snap[i].vehicle_id;
        if (PL(snap[i].inveh_id_addr)) {
            int live_vid = -1;
            if (rr_read(snap[i].inveh_id_addr, &live_vid, sizeof(live_vid)) && live_vid >= -1 && live_vid < 1000000) {
                p->inveh = (live_vid >= 0) ? 1 : 0;
                p->vehicle_id = live_vid;
            }
        }
        snprintf(p->veh, sizeof(p->veh), "%s", snap[i].veh);
        snprintf(p->role, sizeof(p->role), "%s", snap[i].role);
        snprintf(p->weapon, sizeof(p->weapon), "%s", snap[i].weapon);
        snprintf(p->name, sizeof(p->name), "%s", snap[i].name);
        if (!p->local && (p->id > 0 || p->public_id > 0 || p->eos_hash)) {
            if (is_placeholder_player_name(p->name) || p->public_id <= 0 || !p->eos_hash) {
                for (int k = 0; k < nparty; ++k) {
                    if (party[k].entity_id != p->id) continue;
                    if (party[k].public_id > 0 && p->public_id <= 0) p->public_id = party[k].public_id;
                    if (party[k].eos_hash && !p->eos_hash) p->eos_hash = party[k].eos_hash;
                    if (is_placeholder_player_name(p->name) && !is_placeholder_player_name(party[k].name))
                        snprintf(p->name, sizeof(p->name), "%s", party[k].name);
                    break;
                }
            }
            for (int k = 0; k < nroster; ++k) {
                const ROSTER_ID_ENTRY* r = &roster_snap[k];
                int match = (p->public_id > 0 && r->public_id == p->public_id) ||
                            (p->eos_hash && r->eos_hash == p->eos_hash &&
                             !roster_ids_conflict(p->public_id, p->eos_hash, r->public_id, r->eos_hash)) ||
                            (p->id > 0 && r->entity_id == p->id &&
                             !roster_ids_conflict(p->public_id, p->eos_hash, r->public_id, r->eos_hash));
                if (!match) continue;
                if (r->public_id > 0 && p->public_id <= 0) p->public_id = r->public_id;
                if (r->eos_hash && !p->eos_hash) p->eos_hash = r->eos_hash;
                if (is_placeholder_player_name(p->name) && !is_placeholder_player_name(r->name))
                    snprintf(p->name, sizeof(p->name), "%s", r->name);
                break;
            }
            if (!p->name[0] && p->id > 0)
                snprintf(p->name, sizeof(p->name), "Player #%d", p->id);
        }
        p->pos.x = f[0]; p->pos.y = f[1]; p->pos.z = f[2];
        p->rot_yaw = f[4];
        p->head = p->pos;
        p->head.y += (snap[i].crouch == 1) ? 1.05f : (p->inveh ? 1.25f : 1.75f);
        if(p->hidden_in_object)p->head=snap[i].hidden_anchor;

        int need_rig = 1;
        if (!p->local && camv.valid) {
            float cdx = p->pos.x - camv.pos.x;
            float cdy = p->pos.y - camv.pos.y;
            float cdz = p->pos.z - camv.pos.z;
            float dist2 = cdx * cdx + cdy * cdy + cdz * cdz;
            float cz = cdx * camv.fwd.x + cdy * camv.fwd.y + cdz * camv.fwd.z;
            /* Skip heavy hierarchy/bone reads for remote players well behind
             * the camera or beyond max_distance (radar only needs pos.x/z). */
            float dist = sqrtf(dist2);
            if (dist > 6.0f && cz < -(0.45f * dist + 6.0f)) need_rig = 0;
            else if (cfg->fps_boost_on) {
                float boost_cap = cfg->show_skeleton
                    ? ((cfg->fps_boost_level >= 2) ? 160.0f : 220.0f)
                    : ((cfg->fps_boost_level >= 2) ? 95.0f : 140.0f);
                if (cfg->skel_distance > 0) {
                    float sd = (float)cfg->skel_distance / 100.0f;
                    if (sd < boost_cap) boost_cap = sd;
                }
                if (dist2 > boost_cap * boost_cap) need_rig = 0;
            } else if (cfg->max_distance > 0 && !cfg->aa_on) {
                float max_d = (float)cfg->max_distance / 100.0f + 15.0f;
                if (dist2 > max_d * max_d) need_rig = 0;
            }
        }

        int mesh_ok = 0, live_mesh_ok = 0;
        if (need_rig && !p->hidden_in_object && (cfg->enabled || cfg->aa_on || cfg->trig_on) && snap[i].mesh_h) {
            /* A malformed or recycled rig must not suppress every ESP marker. */
            if (g_pose_diag_enabled && !p->local) ++g_pose_diag.attempts;
            __try { mesh_ok=build_mesh_bones(&snap[i],p,pose_now); }
            __except (EXCEPTION_EXECUTE_HANDLER) { mesh_ok=0; p->cham_valid=0; }
            if (g_pose_diag_enabled && !p->local) { if (mesh_ok) ++g_pose_diag.success; else ++g_pose_diag.failed; }
            live_mesh_ok = mesh_ok;
        }
        else if (need_rig && g_pose_diag_enabled && !p->local && !p->hidden_in_object && !snap[i].mesh_h) ++g_pose_diag.missing_rig;
        if (need_rig && !mesh_ok && !p->hidden_in_object && !p->local &&
            (cfg->enabled || cfg->aa_on || cfg->trig_on)) {
            mesh_ok = reuse_mesh_pose(&snap[i], m, p, p->pos, pose_now);
            if (g_pose_diag_enabled && mesh_ok) ++g_pose_diag.reused_mesh;
        }
        if (need_rig && !mesh_ok && !p->hidden_in_object && (cfg->show_skeleton || cfg->aa_on) && snap[i].skel && !p->inveh) {
            int nb = build_bones(snap[i].skel, f[4], p->pos.x, p->pos.y, p->pos.z, p->bone);
            p->nbones = (nb > 0 && nb <= RR_MAX_BONES) ? nb : 0;
            if (p->nbones) memcpy(p->bone_group, g_skelcfg.group, sizeof(p->bone_group));
        }
        if (mesh_ok && !p->full_rig) {
            p->pos.x=p->bone[0][0]; p->pos.y=p->bone[0][1]; p->pos.z=p->bone[0][2];
            p->head.x=p->bone[6][0]; p->head.y=p->bone[6][1]; p->head.z=p->bone[6][2];
        }
        /* Only extrapolate replicated transform for entities without live TransformAccess bones,
         * so validated live rigs never get shifted away from the rendered model. */
        if (!mesh_ok && !p->hidden_in_object) {
            EX_SLOT* s = find_ex_slot(snap[i].obj, pose_now);
            if (s->key != snap[i].obj) {
                s->key = snap[i].obj;
                s->raw = p->pos;
                s->vel = (RR_V3){0.0f, 0.0f, 0.0f};
                s->changed = pose_now;
            } else {
                if (p->pos.x != s->raw.x || p->pos.y != s->raw.y || p->pos.z != s->raw.z) {
                    DWORD dt = pose_now - s->changed;
                    if (dt >= 8 && dt <= 250) {
                        float ivx = (p->pos.x - s->raw.x) * 1000.0f / (float)dt;
                        float ivy = (p->pos.y - s->raw.y) * 1000.0f / (float)dt;
                        float ivz = (p->pos.z - s->raw.z) * 1000.0f / (float)dt;
                        float old_spd2 = s->vel.x * s->vel.x + s->vel.z * s->vel.z;
                        float dot = s->vel.x * ivx + s->vel.z * ivz;
                        float keep = (old_spd2 < 0.04f || dot < 0.0f) ? 0.20f : 0.56f;
                        s->vel.x = s->vel.x * keep + ivx * (1.0f - keep);
                        s->vel.y = s->vel.y * keep + ivy * (1.0f - keep);
                        s->vel.z = s->vel.z * keep + ivz * (1.0f - keep);
                    } else {
                        s->vel = (RR_V3){0.0f, 0.0f, 0.0f};
                    }
                    s->raw = p->pos;
                    s->changed = pose_now;
                }
                DWORD lead = pose_now - s->changed;
                float speed = sqrtf(s->vel.x * s->vel.x + s->vel.z * s->vel.z);
                float max_speed = p->inveh ? 55.0f : 22.0f;
                if (lead >= 4 && lead <= 65 && speed >= 0.3f && speed <= max_speed) {
                    float lead_s = (float)lead * 0.001f;
                    p->pos.x += s->vel.x * lead_s;
                    p->pos.y += s->vel.y * lead_s;
                    p->pos.z += s->vel.z * lead_s;
                    p->head = p->pos;
                    p->head.y += (snap[i].crouch == 1) ? 1.05f : (p->inveh ? 1.25f : 1.75f);
                    ++ex_n;
                }
            }
        }
        update_player_dead_state(p, m, tnow, live_mesh_ok);
        /* Retain the last rendered cham pose through a brief read gap when chams are enabled. */
        if (need_rig && !p->hidden_in_object && cfg->cham_on && !p->local && !p->cham_valid) {
            reuse_cham_pose(&snap[i], m, p, p->pos, pose_now);
            if (g_pose_diag_enabled && p->cham_valid) ++g_pose_diag.reused_cham;
        }
        p->valid = 1;
        written++;
    }

    for (int i = 0; i < nparty; ++i) {
        if (PL(party[i].hide_val_addr)) {
            int32_t hv = -1;
            if (rr_read(party[i].hide_val_addr, &hv, sizeof(hv)) && hv >= -1 && hv < 1000000) {
                party[i].hide_object_id = hv;
            }
        }
    }
    int raw_count = written;
    update_hide_guesses(out, raw_count, vehicle_world, hide_snap, nhide, tnow);
    written = apply_hide_signals(out, raw_count, max, vehicle_world,
                                 hide_slots, nhide_slots, hide_slots_known,
                                 hide_snap, nhide, party, nparty, local_clan, tnow);
    for (int i = 0; i < written; ++i) {
        if (out[i].hidden_in_object) {
            float dx = out[i].pos.x - camv.pos.x, dy = out[i].pos.y - camv.pos.y, dz = out[i].pos.z - camv.pos.z;
            out[i].dist = sqrtf(dx * dx + dy * dy + dz * dz);
        }
    }

    const VEH_CHAM_POSE* poses = cfg->vehicle_chams && nv > 0 && vehicle_world == g_world
        ? sample_vehicle_poses(vsnap, nv, vehicle_generation, GetTickCount()) : NULL;
    for (int i = 0; i < nv && written < max && vehicle_world == g_world; ++i) {
        const VEH_CACHE* vehicle = &vsnap[i];
        RR_V3 pos;
        int cham_ok = poses && poses[i].valid;
        if (cham_ok) pos = (RR_V3){poses[i].matrix[3], poses[i].matrix[7], poses[i].matrix[11]};
        int marker_ok = 0;
#ifdef RR_PORT_DIAGNOSTICS
        if (!cham_ok && cfg->show_vehicles) {
            uint8_t head[0x18]; uint64_t klass; int32_t id;
            if (!rr_read(vehicle->obj, head, sizeof(head))) continue;
            memcpy(&klass, head, 8); memcpy(&id, head + 0x10, 4);
            if (klass != vehicle->klass || id != vehicle->id) continue;
            if (!rr_read(vehicle->tr + 0x38, &pos, sizeof(pos)) ||
                !(fabsf(pos.x) <= 500000 && fabsf(pos.y) <= 500000 && fabsf(pos.z) <= 500000)) continue;
            RR_V3 rendered;
            marker_ok = vehicle_marker_position(vehicle, &pos, &rendered);
            if (marker_ok) pos = rendered;
        } else
#endif
        if (!cham_ok && cfg->show_vehicle_markers) {
            uint8_t head[0x18]; uint64_t klass; int32_t id;
            if (!rr_read(vehicle->obj, head, sizeof head)) continue;
            memcpy(&klass, head, 8); memcpy(&id, head + 0x10, 4);
            if (klass != vehicle->klass || id != vehicle->id ||
                !rr_read(vehicle->tr + 0x38, &pos, sizeof pos) ||
                !isfinite(pos.x) || !isfinite(pos.y) || !isfinite(pos.z) ||
                fabsf(pos.x) > 500000 || fabsf(pos.y) > 500000 || fabsf(pos.z) > 500000) continue;
        } else if (!cham_ok) continue;
        RR_PLAYER* p = &out[written++];
        memset(p, 0, sizeof(*p));
        p->valid = 1; p->is_vehicle = vehicle->kind + 1; p->id = vehicle->id; p->addr = vehicle->obj;
        p->pos = p->head = pos;
        p->occupants=vehicle->occupants; p->occupants_known=vehicle->occupants_known; p->vehicle_rendered=marker_ok;
        p->vehicle_cham_valid = cham_ok;
        if (cham_ok) memcpy(p->vehicle_pose, poses[i].matrix, sizeof(p->vehicle_pose));
        snprintf(p->name, sizeof(p->name), "%s", vehicle->name);
        snprintf(p->role, sizeof(p->role), "%s", vehicle->role);
    }

#ifdef RR_PORT_DIAGNOSTICS
    /* Occupancy is partial: only characters present in the current roster can
     * be counted. An absent count does not imply the vehicle is empty. */
    for (int i = 0; i < written; ++i) if (out[i].is_vehicle && !out[i].occupants_known)
        for (int j = 0; j < written; ++j)
            if (!out[j].is_vehicle && !out[j].is_loot && out[j].inveh && out[j].vehicle_id == out[i].id)
                ++out[i].occupants;

#endif
    if (loot_world == g_world) for (int i = 0; i < nl && written < max; ++i) {
        const LOOT_CACHE* loot = &lsnap[i];
        RR_PLAYER* p = &out[written++];
        memset(p, 0, sizeof(*p));
        p->valid = 1;
        p->is_loot = loot->kind;
        p->loot_rarity = loot->rarity;
        p->id = loot->id;
        p->pos = p->head = loot->pos;
        snprintf(p->name, sizeof(p->name), "%s", loot->name);
    }
    InterlockedExchange(&g_ex_count, ex_n);
    /* Sample the camera after entity reads so turning the view does not wait
     * behind the whole player/skeleton update. */
    int cam_ok = read_camera(&camv);
    if (cam_ok) {
        g_snap_cam = camv;
        g_snap_cam_world = g_world;
    }
    if (cam) *cam = camv;
    if (cam_ok) for (int i = 0; i < written; ++i) {
        float dx = out[i].pos.x - camv.pos.x, dy = out[i].pos.y - camv.pos.y, dz = out[i].pos.z - camv.pos.z;
        out[i].dist = sqrtf(dx * dx + dy * dy + dz * dz);
    }

    int have_local = 0;
    for (int i = 0; i < written; i++) if (out[i].local) have_local = 1;
    if (!have_local) {
        int best = -1; float best_d = 1e30f;
        for (int i = 0; i < written; i++)
            if (!out[i].is_vehicle && !out[i].is_loot && out[i].dist > 0.0f && out[i].dist < best_d) { best_d = out[i].dist; best = i; }
        if (best >= 0 && best_d < 10.0f) out[best].local = RR_LOCAL_ESTIMATED;
    }
    return written;
}
typedef struct {
    uint64_t world, model;
    int period;
    int64_t server, simulated, player;
} FRAME_CLOCK;

static int read_frame_clock(FRAME_CLOCK* clock) {
    memset(clock, 0, sizeof(*clock));
    uint64_t world = (uint64_t)InterlockedCompareExchange64(&g_time_world, 0, 0);
    uint64_t model = (uint64_t)InterlockedCompareExchange64(&g_time_model, 0, 0);
    if (!world || world != g_world || !u_is(model, "TimeModel")) return 0;
    unsigned char fields[0x68];
    if (!rr_read(model + 0x10, fields, sizeof(fields))) return 0;
    uint64_t simulated, player;
    memcpy(&clock->period, fields + (RR_OFF_TIME_PERIOD - 0x10u), 4);
    memcpy(&simulated, fields + (RR_OFF_TIME_SIMULATED - 0x10u), 8);
    memcpy(&player, fields + (RR_OFF_TIME_PLAYER - 0x10u), 8);
    memcpy(&clock->server, fields + (RR_OFF_TIME_SERVER_TS - 0x10u), 8);
    if (clock->period < 1 || clock->period > 1000 ||
        !u_is(simulated, "SetNow") || !u_is(player, "SetNow") ||
        !rr_read(simulated + 0x10, &clock->simulated, 8) ||
        !rr_read(player + 0x10, &clock->player, 8) || world != g_world) return 0;
    clock->world = world;
    clock->model = model;
    InterlockedExchange(&g_tick_period, clock->period);
    return 1;
}

static int frame_clock_changed(const FRAME_CLOCK* a, const FRAME_CLOCK* b) {
    return a->world != b->world || a->model != b->model || a->period != b->period ||
           a->server != b->server || a->simulated != b->simulated || a->player != b->player;
}

int game_snapshot(RR_PLAYER* out, int max, RR_CAMERA* cam) {
    static FRAME_CLOCK previous;
    FRAME_CLOCK before, after;
    int have_clock = read_frame_clock(&before);
    g_pose_clock_changed = have_clock && frame_clock_changed(&before, &previous);
    int count = snapshot_read(out, max, cam);
    if (have_clock && read_frame_clock(&after)) {
        if (frame_clock_changed(&before, &after) && cam) {
            read_camera(cam);
        }
        previous = after;
    } else {
        memset(&previous, 0, sizeof(previous));
        InterlockedExchange(&g_tick_period, 0);
    }
    g_pose_clock_changed = 0;
    return count;
}

/* Project. */

static int w2s_extract_basis(const RR_CAMERA* cam, float* fx_out, float* fy_out, float* fz_out,
                             float* rx_out, float* ry_out, float* rz_out,
                             float* ux_out, float* uy_out, float* uz_out) {
    float fx = cam->fwd.x, fy = cam->fwd.y, fz = cam->fwd.z;
    float fl = sqrtf(fx * fx + fy * fy + fz * fz);
    if (!isfinite(fl) || fl < 1e-6f) return 0;
    fx /= fl; fy /= fl; fz /= fl;

    float rx = cam->right.x, ry = cam->right.y, rz = cam->right.z;
    float rl2 = rx * rx + ry * ry + rz * rz;
    float fr = rx * fx + ry * fy + rz * fz;
    int used_right = 0;
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;
    if (isfinite(rl2) && rl2 > 0.25f && rl2 < 2.25f && fabsf(fr) < 0.15f) {
        rx -= fx * fr; ry -= fy * fr; rz -= fz * fr;
        float rrl = sqrtf(rx * rx + ry * ry + rz * rz);
        if (isfinite(rrl) && rrl > 1e-4f) {
            rx /= rrl; ry /= rrl; rz /= rrl;
            vx = fy * rz - fz * ry;
            vy = fz * rx - fx * rz;
            vz = fx * ry - fy * rx;
            float vl = sqrtf(vx * vx + vy * vy + vz * vz);
            if (isfinite(vl) && vl > 1e-4f) {
                vx /= vl; vy /= vl; vz /= vl;
                used_right = 1;
            }
        }
    }
    if (!used_right) {
        float ux = cam->up.x, uy = cam->up.y, uz = cam->up.z;
        float ul2 = ux * ux + uy * uy + uz * uz;
        float fu = fx * ux + fy * uy + fz * uz;
        if (!isfinite(ul2) || ul2 < 0.25f || ul2 > 2.25f || fabsf(fu) > 0.15f) {
            ux = 0.0f; uy = 1.0f; uz = 0.0f;
        }
        rx = uy * fz - uz * fy;
        ry = uz * fx - ux * fz;
        rz = ux * fy - uy * fx;
        float rl = sqrtf(rx * rx + ry * ry + rz * rz);
        if (!isfinite(rl) || rl < 1e-4f) {
            rx = fz; ry = 0.0f; rz = -fx;
            rl = sqrtf(rx * rx + rz * rz);
            if (rl < 1e-4f) { rx = 1.0f; ry = 0.0f; rz = 0.0f; rl = 1.0f; }
        }
        rx /= rl; ry /= rl; rz /= rl;
        vx = fy * rz - fz * ry;
        vy = fz * rx - fx * rz;
        vz = fx * ry - fy * rx;
        float vl = sqrtf(vx * vx + vy * vy + vz * vz);
        if (vl < 1e-4f) vl = 1.0f;
        vx /= vl; vy /= vl; vz /= vl;
    }
    *fx_out = fx; *fy_out = fy; *fz_out = fz;
    *rx_out = rx; *ry_out = ry; *rz_out = rz;
    *ux_out = vx; *uy_out = vy; *uz_out = vz;
    return 1;
}

int game_camera_basis(const RR_CAMERA* cam, RR_V3* fwd, RR_V3* right, RR_V3* up) {
    if (!cam || !cam->valid) return 0;
    float fx, fy, fz, rx, ry, rz, ux, uy, uz;
    if (!w2s_extract_basis(cam, &fx, &fy, &fz, &rx, &ry, &rz, &ux, &uy, &uz)) return 0;
    if (fwd)   *fwd   = (RR_V3){ fx, fy, fz };
    if (right) *right = (RR_V3){ rx, ry, rz };
    if (up)    *up    = (RR_V3){ ux, uy, uz };
    return 1;
}

int game_w2s(const RR_CAMERA* cam, const RR_V3* world, int w, int h,
             float* sx, float* sy) {
    if (!cam || !cam->valid || !world) return 0;

    float fx, fy, fz, rx, ry, rz, vx, vy, vz;
    if (!w2s_extract_basis(cam, &fx, &fy, &fz, &rx, &ry, &rz, &vx, &vy, &vz)) return 0;

    float dx = world->x - cam->pos.x;
    float dy = world->y - cam->pos.y;
    float dz = world->z - cam->pos.z;
    float cx = dx * rx + dy * ry + dz * rz;
    float cy = dx * vx + dy * vy + dz * vz;
    float cz = dx * fx + dy * fy + dz * fz;

    if (cz <= 0.05f) return 0;

    float aspect = (h > 0) ? (float)w / (float)h : 1.7778f;
    float tan_half = tanf(cam->fov * 3.14159265f / 360.0f);
    float ndc_x = (cx / cz) / (tan_half * aspect);
    float ndc_y = (cy / cz) / tan_half;

    if (sx) *sx = (ndc_x * 0.5f + 0.5f) * (float)w;
    if (sy) *sy = (0.5f - ndc_y * 0.5f) * (float)h;
    return (ndc_x > -1.2f && ndc_x < 1.2f && ndc_y > -1.2f && ndc_y < 1.2f) ? 1 : 0;
}

/* Normalize the camera and compute the lens once per mesh projection
 * batch instead of repeating square roots and tanf for every vertex.
 */
void game_w2s_many(const RR_CAMERA* cam, const RR_V3* world, int count, int w, int h, float* xy) {
    if (!world || !xy || count<=0) return;
    for (int i=0;i<count;++i) xy[i*2]=xy[i*2+1]=NAN;
    if (!cam || !cam->valid || w<=0 || h<=0) return;
    float fx, fy, fz, rx, ry, rz, ux, uy, uz;
    if (!w2s_extract_basis(cam, &fx, &fy, &fz, &rx, &ry, &rz, &ux, &uy, &uz)) return;
    float t=tanf(cam->fov*3.14159265f/360.0f);
    if (!isfinite(t) || fabsf(t)<1e-6f) return;
    float px=(float)h*0.5f/t,py=px;
    for (int i=0;i<count;++i) {
        float dx=world[i].x-cam->pos.x,dy=world[i].y-cam->pos.y,dz=world[i].z-cam->pos.z;
        float depth=dx*fx+dy*fy+dz*fz;
        if (!isfinite(depth) || depth<=0.05f) continue;
        float x=(dx*rx+dy*ry+dz*rz)/depth, y=(dx*ux+dy*uy+dz*uz)/depth;
        if (isfinite(x) && isfinite(y)) { xy[2*i]=w*0.5f+x*px; xy[2*i+1]=h*0.5f-y*py; }
    }
}

/* =========================================================================
 * Instant Loot Reveal / Fast Search
 * ========================================================================= */

#define REVEAL_CLASS_NAME     "InventoryRevealViewDescriptions"
#define REVEAL_CLASS_NAME_LEN 31u
#define MAX_REVEAL_KLASSES    8

static void reveal_reset_cache(int full_reset) {
    InterlockedExchange64((volatile LONG64*)&g_reveal_desc, 0);
    AcquireSRWLockExclusive(&g_reveal_cache_lock);
    g_nreveal_descs = 0;
    memset(g_reveal_descs, 0, sizeof(g_reveal_descs));
    g_reveal_last_heap_scan = 0;
    if (full_reset) {
        g_k_reveal_desc = 0;
    }
    ReleaseSRWLockExclusive(&g_reveal_cache_lock);

    AcquireSRWLockExclusive(&g_reveal_apply_lock);
    g_reveal_last_applied_count = 0;
    g_reveal_last_apply = 0;
    if (full_reset) {
        g_nreveal_orig = 0;
        memset(g_reveal_orig, 0, sizeof(g_reveal_orig));
        g_reveal_last_enabled = -1;
    }
    ReleaseSRWLockExclusive(&g_reveal_apply_lock);
}

static void reveal_cache_add(uint64_t obj) {
    if (!PL(obj) || !u_is(obj, REVEAL_CLASS_NAME)) return;
    uint64_t klass = u_klass(obj);
    AcquireSRWLockExclusive(&g_reveal_cache_lock);
    if (PL(klass) && !PL(g_k_reveal_desc)) {
        g_k_reveal_desc = klass;
    }
    int exists = 0;
    for (int i = 0; i < g_nreveal_descs; ++i) {
        if (g_reveal_descs[i] == obj) { exists = 1; break; }
    }
    if (!exists && g_nreveal_descs < MAX_REVEAL_DESCS) {
        g_reveal_descs[g_nreveal_descs++] = obj;
    }
    ReleaseSRWLockExclusive(&g_reveal_cache_lock);
    InterlockedExchange64((volatile LONG64*)&g_reveal_desc, (LONG64)obj);
}

static void reveal_cache_prune(void) {
    uint64_t snap[MAX_REVEAL_DESCS];
    int n = 0;
    AcquireSRWLockShared(&g_reveal_cache_lock);
    n = g_nreveal_descs;
    if (n > MAX_REVEAL_DESCS) n = MAX_REVEAL_DESCS;
    if (n > 0) memcpy(snap, g_reveal_descs, (size_t)n * sizeof(uint64_t));
    ReleaseSRWLockShared(&g_reveal_cache_lock);
    if (n <= 0) return;

    uint64_t kept[MAX_REVEAL_DESCS];
    int nkept = 0;
    for (int i = 0; i < n; ++i) {
        if (PL(snap[i]) && u_is(snap[i], REVEAL_CLASS_NAME)) {
            kept[nkept++] = snap[i];
        }
    }
    if (nkept == n) return;

    AcquireSRWLockExclusive(&g_reveal_cache_lock);
    /* Merge newly added entries that might have arrived concurrently */
    for (int i = 0; i < g_nreveal_descs; ++i) {
        uint64_t cur = g_reveal_descs[i];
        int was_in_snap = 0;
        for (int j = 0; j < n; ++j) {
            if (snap[j] == cur) { was_in_snap = 1; break; }
        }
        if (!was_in_snap && PL(cur) && u_is(cur, REVEAL_CLASS_NAME) && nkept < MAX_REVEAL_DESCS) {
            kept[nkept++] = cur;
        }
    }
    g_nreveal_descs = nkept;
    if (nkept > 0) memcpy(g_reveal_descs, kept, (size_t)nkept * sizeof(uint64_t));
    ReleaseSRWLockExclusive(&g_reveal_cache_lock);
    InterlockedExchange64((volatile LONG64*)&g_reveal_desc, nkept > 0 ? (LONG64)kept[0] : 0);
}

static uint64_t scan_obj_ptr_for_class(uint64_t obj, uint32_t max_off, const char* cls_name) {
    uint8_t buf[0x800];
    if (!PL(obj) || max_off < 0x18u) return 0;
    if (max_off > sizeof(buf)) max_off = sizeof(buf);
    if (!rr_read(obj, buf, max_off)) return 0;
    for (uint32_t off = 0x10u; off + 8u <= max_off; off += 8u) {
        uint64_t p = 0;
        memcpy(&p, buf + off, sizeof(p));
        if (PL(p) && u_is(p, cls_name)) return p;
    }
    return 0;
}

static uint64_t resolve_reveal_via_game(void) {
    uint64_t game = (uint64_t)InterlockedCompareExchange64((volatile LONG64*)&g_game, 0, 0);
    if (!PL(game)) return 0;

    uint64_t view_container = rr_u64(game + RR_OFF_GAME_VIEW_CONTAINER);
    if (!PL(view_container) || !u_is(view_container, "ViewContainer")) {
        view_container = scan_obj_ptr_for_class(game, 0x180u, "ViewContainer");
    }
    if (!PL(view_container)) return 0;

    uint64_t battle_screen = rr_u64(view_container + RR_OFF_VC_BATTLE_SCREEN);
    if (!PL(battle_screen) || !u_is(battle_screen, "BattleScreenContent")) {
        battle_screen = rr_u64(view_container + RR_OFF_VC_BATTLE_SCREEN_ALT);
    }
    if (!PL(battle_screen) || !u_is(battle_screen, "BattleScreenContent")) {
        battle_screen = scan_obj_ptr_for_class(view_container, 0x240u, "BattleScreenContent");
    }
    if (!PL(battle_screen)) return 0;

    uint64_t desc = rr_u64(battle_screen + RR_OFF_BSC_REVEAL_DESCRIPTIONS);
    if (!PL(desc) || !u_is(desc, REVEAL_CLASS_NAME)) {
        desc = scan_obj_ptr_for_class(battle_screen, 0x800u, REVEAL_CLASS_NAME);
    }
    if (PL(desc) && u_is(desc, REVEAL_CLASS_NAME)) {
        reveal_cache_add(desc);
        return desc;
    }
    return 0;
}

static int reveal_obj_plausible(uint64_t obj) {
    if (!PL(obj) || !u_is(obj, REVEAL_CLASS_NAME)) return 0;
    float t = 0.0f;
    if (!rr_read(obj + RR_OFF_REVEAL_TIME_TO_ONE_BORDER, &t, sizeof(t))) return 0;
    if (!isfinite(t) || t < 0.0f || t > 120.0f) return 0;

    uint64_t list_obj = rr_u64(obj + RR_OFF_REVEAL_LIST);
    uint64_t arr_data = 0;
    if (PL(list_obj) && (u_list(list_obj, &arr_data) > 0 || u_array(list_obj, &arr_data) > 0)) {
        return 1;
    }
    uint64_t dict_obj = rr_u64(obj + RR_OFF_REVEAL_DICT);
    int dcnt = 0;
    uint64_t dent = 0;
    if (PL(dict_obj) && u_dict(dict_obj, &dcnt, &dent, NULL) > 0) {
        return 1;
    }
    return (t > 0.00001f && t <= 60.0f) ? 1 : 0;
}

typedef struct { uint64_t lo, hi; } REVEAL_SLICE;

typedef struct {
    const REVEAL_SLICE* slices;
    int                 nslices;
    volatile LONG       next_slice;
    int                 mode; /* 0 = name hits, 1 = classes, 2 = instances */
    uint64_t            hits[MAX_HITS];
    volatile LONG       nhits;
    uint64_t            klasses[MAX_REVEAL_KLASSES];
    volatile LONG       nklasses;
    uint64_t            objs[MAX_REVEAL_DESCS];
    volatile LONG       nobjs;
    SRWLOCK             lock;
} REVEAL_SCAN_CTX;

static DWORD WINAPI reveal_scan_thread(LPVOID param) {
    REVEAL_SCAN_CTX* ctx = (REVEAL_SCAN_CTX*)param;
    static __declspec(thread) uint8_t buf[0x10000];
    const size_t step = (ctx->mode == 0) ? 0xFF80u : sizeof(buf);

    for (;;) {
        LONG idx = InterlockedIncrement(&ctx->next_slice) - 1;
        if (idx >= ctx->nslices) break;
        uint64_t lo = ctx->slices[idx].lo;
        uint64_t hi = ctx->slices[idx].hi;

        for (uint64_t a = lo; a < hi; a += step) {
            size_t n = (size_t)((hi - a) < sizeof(buf) ? (hi - a) : sizeof(buf));
            if (!rr_read(a, buf, n)) continue;

            if (ctx->mode == 0) {
                const size_t plen = REVEAL_CLASS_NAME_LEN + 1u;
                const uint8_t* p = buf;
                const uint8_t* end = buf + (n >= plen ? n - plen + 1u : 0);
                while (p < end) {
                    const uint8_t* hit = (const uint8_t*)memchr(p, (uint8_t)REVEAL_CLASS_NAME[0], (size_t)(end - p));
                    if (!hit) break;
                    if (memcmp(hit, REVEAL_CLASS_NAME, plen) == 0) {
                        uint64_t addr = a + (size_t)(hit - buf);
                        AcquireSRWLockExclusive(&ctx->lock);
                        int dup = 0;
                        for (LONG j = 0; j < ctx->nhits; ++j) {
                            if (ctx->hits[j] == addr) { dup = 1; break; }
                        }
                        if (!dup && ctx->nhits < MAX_HITS) {
                            ctx->hits[ctx->nhits++] = addr;
                        }
                        ReleaseSRWLockExclusive(&ctx->lock);
                    }
                    p = hit + 1;
                }
            } else if (ctx->mode == 1) {
                LONG nh = ctx->nhits;
                for (size_t i = 0; i + 8 <= n; i += 8) {
                    uint64_t v = 0;
                    memcpy(&v, buf + i, sizeof(v));
                    int match = 0;
                    for (LONG h = 0; h < nh; ++h) {
                        if (ctx->hits[h] == v) { match = 1; break; }
                    }
                    if (!match || a + i < U_CLASS_NAME) continue;
                    uint64_t k = a + i - U_CLASS_NAME;
                    if (!class_named(k, REVEAL_CLASS_NAME)) continue;
                    AcquireSRWLockExclusive(&ctx->lock);
                    int dup = 0;
                    for (LONG j = 0; j < ctx->nklasses; ++j) {
                        if (ctx->klasses[j] == k) { dup = 1; break; }
                    }
                    if (!dup && ctx->nklasses < MAX_REVEAL_KLASSES) {
                        ctx->klasses[ctx->nklasses++] = k;
                    }
                    ReleaseSRWLockExclusive(&ctx->lock);
                }
            } else {
                LONG nk = ctx->nklasses;
                for (size_t i = 0; i + 8 <= n; i += 8) {
                    uint64_t v = 0;
                    memcpy(&v, buf + i, sizeof(v));
                    int match = 0;
                    for (LONG m = 0; m < nk; ++m) {
                        if (ctx->klasses[m] == v) { match = 1; break; }
                    }
                    if (!match) continue;
                    uint64_t obj = a + i;
                    if (!reveal_obj_plausible(obj)) continue;
                    AcquireSRWLockExclusive(&ctx->lock);
                    int dup = 0;
                    for (LONG j = 0; j < ctx->nobjs; ++j) {
                        if (ctx->objs[j] == obj) { dup = 1; break; }
                    }
                    if (!dup && ctx->nobjs < MAX_REVEAL_DESCS) {
                        ctx->objs[ctx->nobjs++] = obj;
                    }
                    ReleaseSRWLockExclusive(&ctx->lock);
                }
            }
        }
    }
    return 0;
}

static int reveal_run_scan_pass(REVEAL_SCAN_CTX* ctx, uint64_t min_region_bytes) {
    const uint64_t max_slice = (2ULL << 20);
    int cap = 0;
    for (int r = 0; r < g_nregions; ++r) {
        if (g_regions[r].size < min_region_bytes) continue;
        uint64_t chunks = (g_regions[r].size + max_slice - 1u) / max_slice;
        cap += (chunks > 1024u) ? 1024 : (int)chunks;
    }
    if (cap <= 0) return 0;

    REVEAL_SLICE* slices = (REVEAL_SLICE*)malloc((size_t)cap * sizeof(REVEAL_SLICE));
    if (!slices) return 0;

    int nslices = 0;
    for (int r = 0; r < g_nregions && nslices < cap; ++r) {
        if (g_regions[r].size < min_region_bytes) continue;
        uint64_t lo = g_regions[r].base;
        uint64_t hi = lo + g_regions[r].size;
        uint64_t step = max_slice;
        if ((hi - lo) / step > 1024u) {
            step = ((hi - lo + 1023u) / 1024u + 0xFFFull) & ~0xFFFull;
        }
        for (uint64_t a = lo; a < hi && nslices < cap; a += step) {
            slices[nslices].lo = a;
            slices[nslices].hi = (a + step < hi) ? (a + step) : hi;
            nslices++;
        }
    }

    ctx->slices = slices;
    ctx->nslices = nslices;
    ctx->next_slice = 0;

    HANDLE th[SCAN_THREADS];
    int nthreads = 0;
    for (int i = 0; i < SCAN_THREADS; ++i) {
        th[nthreads] = CreateThread(NULL, 0, reveal_scan_thread, ctx, 0, NULL);
        if (th[nthreads]) nthreads++;
    }
    if (nthreads > 0) {
        WaitForMultipleObjects((DWORD)nthreads, th, TRUE, INFINITE);
        for (int i = 0; i < nthreads; ++i) CloseHandle(th[i]);
    } else {
        reveal_scan_thread(ctx);
    }

    free(slices);
    return 1;
}

static void resolve_reveal_via_heap(void) {
    if (!g_rr_pid) return;
    find_heap_regions();
    if (g_nregions <= 0) return;

    REVEAL_SCAN_CTX ctx;
    memset(&ctx, 0, sizeof(ctx));
    InitializeSRWLock(&ctx.lock);

    AcquireSRWLockShared(&g_reveal_cache_lock);
    uint64_t known_k = g_k_reveal_desc;
    ReleaseSRWLockShared(&g_reveal_cache_lock);

    if (PL(known_k) && class_named(known_k, REVEAL_CLASS_NAME)) {
        ctx.klasses[0] = known_k;
        ctx.nklasses = 1;
    } else {
        ctx.mode = 0;
        reveal_run_scan_pass(&ctx, 1ULL << 20);
        if (ctx.nhits == 0) {
            reveal_run_scan_pass(&ctx, 0x1000ULL);
        }
        if (ctx.nhits == 0) return;

        ctx.mode = 1;
        reveal_run_scan_pass(&ctx, 0x1000ULL);
        if (ctx.nklasses == 0) return;
    }

    ctx.mode = 2;
    reveal_run_scan_pass(&ctx, 0x1000ULL);

    for (LONG i = 0; i < ctx.nobjs; ++i) {
        reveal_cache_add(ctx.objs[i]);
    }
}

static void reveal_discover_worker(DWORD now) {
    if (!g_rr_pid || !PL(g_world) || !PL(g_battle)) return;
    reveal_cache_prune();
    resolve_reveal_via_game();

    AcquireSRWLockShared(&g_reveal_cache_lock);
    int have = g_nreveal_descs;
    DWORD last_heap = g_reveal_last_heap_scan;
    ReleaseSRWLockShared(&g_reveal_cache_lock);

    if (have == 0 && (last_heap == 0 || now - last_heap >= 8000u)) {
        AcquireSRWLockExclusive(&g_reveal_cache_lock);
        g_reveal_last_heap_scan = now;
        ReleaseSRWLockExclusive(&g_reveal_cache_lock);
        resolve_reveal_via_heap();
    }
}

static void reveal_record_orig(uint64_t addr, float val) {
    for (int i = 0; i < g_nreveal_orig; ++i) {
        if (g_reveal_orig[i].addr == addr) return;
    }
    if (g_nreveal_orig < MAX_REVEAL_ORIG) {
        g_reveal_orig[g_nreveal_orig].addr = addr;
        g_reveal_orig[g_nreveal_orig].orig = val;
        g_nreveal_orig++;
    }
}

static float reveal_lookup_orig(uint64_t addr, float fallback) {
    for (int i = 0; i < g_nreveal_orig; ++i) {
        if (g_reveal_orig[i].addr == addr && g_reveal_orig[i].orig > 0.0005f) {
            return g_reveal_orig[i].orig;
        }
    }
    return fallback;
}

static void patch_reveal_float(uint64_t addr, int enabled, float fallback_restore) {
    const float instant_val = 0.0001f;
    float cur = 0.0f;
    if (!rr_read(addr, &cur, sizeof(cur)) || !isfinite(cur)) return;

    if (enabled) {
        if (cur > 0.0005f && cur < 120.0f) {
            reveal_record_orig(addr, cur);
            rr_write(addr, &instant_val, sizeof(float));
        } else if (cur <= 0.0f || cur > instant_val * 1.5f) {
            rr_write(addr, &instant_val, sizeof(float));
        }
    } else {
        float restore = reveal_lookup_orig(addr, fallback_restore);
        if (fabsf(cur - restore) > 0.0001f) {
            rr_write(addr, &restore, sizeof(float));
        }
    }
}

static void patch_reveal_view_entry(uint64_t item_desc, int enabled) {
    if (!PL(item_desc)) return;

    uint64_t icon_settings = rr_u64(item_desc + RR_OFF_REVEAL_DESC_ICON);
    if (PL(icon_settings) && PL(u_klass(icon_settings))) {
        patch_reveal_float(icon_settings + RR_OFF_ICON_REVEAL_DURATION, enabled, 0.3f);
    }

    uint64_t shine_settings = rr_u64(item_desc + RR_OFF_REVEAL_DESC_SHINE);
    if (PL(shine_settings) && PL(u_klass(shine_settings))) {
        patch_reveal_float(shine_settings + RR_OFF_SHINE_REVEAL_DURATION, enabled, 0.3f);
    }
}

static void patch_reveal_descriptions_obj(uint64_t desc, int enabled) {
    if (!PL(desc) || !u_is(desc, REVEAL_CLASS_NAME)) return;

    /* 1. Patch TimeToOneCellBorder */
    patch_reveal_float(desc + RR_OFF_REVEAL_TIME_TO_ONE_BORDER, enabled, 0.15f);

    /* 2. Patch all RevealViewDescription entries in _list (List<T> or T[]) */
    uint64_t list_obj = rr_u64(desc + RR_OFF_REVEAL_LIST);
    if (PL(list_obj)) {
        uint64_t arr_data = 0;
        int count = u_list(list_obj, &arr_data);
        if (count <= 0) count = u_array(list_obj, &arr_data);
        for (int i = 0; i < count && i < 512; ++i) {
            uint64_t item_desc = rr_u64(arr_data + (uint64_t)i * 8u);
            patch_reveal_view_entry(item_desc, enabled);
        }
    }

    /* 3. Patch all RevealViewDescription entries in _dictionary as well */
    uint64_t dict_obj = rr_u64(desc + RR_OFF_REVEAL_DICT);
    if (PL(dict_obj)) {
        int dcount = 0, stride_hint = 0;
        uint64_t entries = 0;
        if (u_dict(dict_obj, &dcount, &entries, &stride_hint) && dcount > 0 && dcount <= 1024 && PL(entries)) {
            static const int strides[] = { 0x18, 0x20, 0x10, 0x28 };
            int found_stride = 0, found_voff = -1;
            int probe_n = dcount < 16 ? dcount : 16;
            for (int s = 0; s < (int)(sizeof(strides) / sizeof(strides[0])) && found_voff < 0; ++s) {
                int st = strides[s];
                for (int vo = 8; vo + 8 <= st; vo += 8) {
                    for (int i = 0; i < probe_n; ++i) {
                        uint64_t e = entries + (uint64_t)i * (uint64_t)st;
                        int32_t hash = rr_i32(e);
                        if (hash < 0) continue;
                        uint64_t val = rr_u64(e + (uint64_t)vo);
                        if (PL(val) && u_is(val, "RevealViewDescription")) {
                            found_stride = st;
                            found_voff = vo;
                            break;
                        }
                    }
                    if (found_voff >= 0) break;
                }
            }
            if (found_voff >= 0) {
                for (int i = 0; i < dcount && i < 512; ++i) {
                    uint64_t e = entries + (uint64_t)i * (uint64_t)found_stride;
                    int32_t hash = rr_i32(e);
                    if (hash < 0) continue;
                    uint64_t item_desc = rr_u64(e + (uint64_t)found_voff);
                    patch_reveal_view_entry(item_desc, enabled);
                }
            }
        }
    }
}

void rr_instant_loot_tick(int enabled) {
    if (!g_rr_pid) return;
    enabled = enabled ? 1 : 0;

    if (enabled == g_reveal_last_enabled) {
        if (!TryAcquireSRWLockExclusive(&g_reveal_apply_lock)) return;
    } else {
        AcquireSRWLockExclusive(&g_reveal_apply_lock);
    }

    uint64_t descs[MAX_REVEAL_DESCS];
    int count = 0;
    AcquireSRWLockShared(&g_reveal_cache_lock);
    count = g_nreveal_descs;
    if (count > MAX_REVEAL_DESCS) count = MAX_REVEAL_DESCS;
    if (count > 0) memcpy(descs, g_reveal_descs, (size_t)count * sizeof(uint64_t));
    ReleaseSRWLockShared(&g_reveal_cache_lock);

    if (count == 0 && PL(g_game)) {
        uint64_t d = resolve_reveal_via_game();
        if (PL(d)) {
            descs[0] = d;
            count = 1;
        }
    }

    DWORD now = GetTickCount();
    int state_changed = (enabled != g_reveal_last_enabled);
    int newly_found = (enabled && count > 0 && g_reveal_last_applied_count == 0);
    if (!state_changed && !newly_found && now - g_reveal_last_apply < 350u) {
        ReleaseSRWLockExclusive(&g_reveal_apply_lock);
        return;
    }
    g_reveal_last_apply = now;

    if (enabled) {
        int patched = 0;
        for (int i = 0; i < count; ++i) {
            if (PL(descs[i]) && u_is(descs[i], REVEAL_CLASS_NAME)) {
                patch_reveal_descriptions_obj(descs[i], 1);
                patched++;
            }
        }
        g_reveal_last_applied_count = patched;
        if (patched > 0) g_reveal_last_enabled = 1;
    } else if (g_reveal_last_enabled != 0) {
        for (int i = 0; i < count; ++i) {
            if (PL(descs[i]) && u_is(descs[i], REVEAL_CLASS_NAME)) {
                patch_reveal_descriptions_obj(descs[i], 0);
            }
        }
        for (int i = 0; i < g_nreveal_orig; ++i) {
            float cur = 0.0f;
            if (rr_read(g_reveal_orig[i].addr, &cur, sizeof(cur)) && isfinite(cur) && cur < 0.0005f) {
                rr_write(g_reveal_orig[i].addr, &g_reveal_orig[i].orig, sizeof(float));
            }
        }
        g_reveal_last_applied_count = 0;
        g_reveal_last_enabled = 0;
    }

    ReleaseSRWLockExclusive(&g_reveal_apply_lock);
}

int game_selftest_hiding(void) {
    static RR_PLAYER out[8];
    HIDE_OBJECT objs[2];
    RR_HIDE_SLOT slots[4];
    PARTY_HP_ENTRY party[1];
    int fail = 0;
    uint64_t world = 0x12345678ULL;
    const char* local_clan = "MyClan";

    reset_hide_guesses_for_world(0);
    memset(objs, 0, sizeof(objs));
    objs[0].id = 10;
    objs[0].pos = (RR_V3){ 10.0f, 0.0f, 10.0f };
    objs[0].anchor = (RR_V3){ 11.0f, 1.5f, 10.0f };
    objs[0].has_interaction = 1;
    objs[0].occupant_known = 1;
    objs[0].occupant = -1;

    objs[1].id = 20;
    objs[1].pos = (RR_V3){ 30.0f, 0.0f, 30.0f };
    objs[1].anchor = (RR_V3){ 31.0f, 1.5f, 30.0f };
    objs[1].has_interaction = 1;
    objs[1].occupant_known = 0;
    objs[1].occupant = -1;

    memset(slots, 0, sizeof(slots));
    slots[0].id = 1;
    slots[0].identity = 0x1111ULL;
    snprintf(slots[0].name, sizeof(slots[0].name), "Local");

    slots[1].id = 2;
    slots[1].identity = 0x2222ULL;
    slots[1].voice_known = 1;
    slots[1].voice_hide_id = -1;
    snprintf(slots[1].name, sizeof(slots[1].name), "Hider");
    snprintf(slots[1].clan_tag, sizeof(slots[1].clan_tag), "MyClan");

    /* 1. Proximity vanish persists well past 60 seconds (e.g. 600 seconds) */
    memset(out, 0, sizeof(out));
    out[0].valid = 1; out[0].local = RR_LOCAL_CONFIRMED; out[0].id = 1;
    out[1].valid = 1; out[1].id = 2; out[1].pos = (RR_V3){ 12.2f, 0.0f, 10.0f };
    out[1].relationships = RR_REL_CLAN;
    snprintf(out[1].name, sizeof(out[1].name), "Hider");
    update_hide_guesses(out, 2, world, objs, 2, 1000u);
    int n = apply_hide_signals(out, 2, 8, world, slots, 2, 1, objs, 2, NULL, 0, local_clan, 1000u);
    if (n != 2 || out[1].hidden_in_object != 0) fail |= 0x01;

    memset(out, 0, sizeof(out));
    out[0].valid = 1; out[0].local = RR_LOCAL_CONFIRMED; out[0].id = 1;
    update_hide_guesses(out, 1, world, objs, 2, 1700u);
    n = apply_hide_signals(out, 1, 8, world, slots, 2, 1, objs, 2, NULL, 0, local_clan, 1700u);
    if (n != 2 || out[1].id != 2 || out[1].hidden_in_object != 2 || out[1].pos.x != 10.0f) fail |= 0x02;

    memset(out, 0, sizeof(out));
    out[0].valid = 1; out[0].local = RR_LOCAL_CONFIRMED; out[0].id = 1;
    update_hide_guesses(out, 1, world, objs, 2, 601000u);
    n = apply_hide_signals(out, 1, 8, world, slots, 2, 1, objs, 2, NULL, 0, local_clan, 601000u);
    if (n != 2 || out[1].id != 2 || out[1].hidden_in_object != 2) fail |= 0x04;

    /* 2. Survives transient empty objects / unreadable slots */
    memset(out, 0, sizeof(out));
    out[0].valid = 1; out[0].local = RR_LOCAL_CONFIRMED; out[0].id = 1;
    update_hide_guesses(out, 1, world, NULL, 0, 602000u);
    n = apply_hide_signals(out, 1, 8, world, NULL, 0, 0, NULL, 0, NULL, 0, local_clan, 602000u);
    if (n != 2 || out[1].id != 2 || out[1].hidden_in_object != 2) fail |= 0x08;

    /* 3. Reappearing outside clears guess cleanly */
    memset(out, 0, sizeof(out));
    out[0].valid = 1; out[0].local = RR_LOCAL_CONFIRMED; out[0].id = 1;
    out[1].valid = 1; out[1].id = 2; out[1].pos = (RR_V3){ 50.0f, 0.0f, 50.0f };
    update_hide_guesses(out, 2, world, objs, 2, 603000u);
    n = apply_hide_signals(out, 2, 8, world, slots, 2, 1, objs, 2, NULL, 0, local_clan, 603000u);
    if (n != 2 || out[1].hidden_in_object != 0) fail |= 0x10;

    memset(out, 0, sizeof(out));
    out[0].valid = 1; out[0].local = RR_LOCAL_CONFIRMED; out[0].id = 1;
    update_hide_guesses(out, 1, world, objs, 2, 604000u);
    n = apply_hide_signals(out, 1, 8, world, slots, 2, 1, objs, 2, NULL, 0, local_clan, 604000u);
    if (n != 1) fail |= 0x20;

    /* 4. Voice +id -> -1 latch for previously unseen remote player */
    slots[2].id = 3;
    slots[2].identity = 0x3333ULL;
    slots[2].voice_known = 1;
    slots[2].voice_hide_id = 20;
    snprintf(slots[2].name, sizeof(slots[2].name), "VoiceHider");
    snprintf(slots[2].clan_tag, sizeof(slots[2].clan_tag), "MyClan");
    memset(out, 0, sizeof(out));
    out[0].valid = 1; out[0].local = RR_LOCAL_CONFIRMED; out[0].id = 1;
    update_hide_guesses(out, 1, world, objs, 2, 700000u);
    n = apply_hide_signals(out, 1, 8, world, slots, 3, 1, objs, 2, NULL, 0, local_clan, 700000u);
    if (n != 2 || out[1].id != 3 || out[1].hidden_in_object != 2 || out[1].pos.x != 30.0f ||
        (out[1].relationships & RR_REL_CLAN) == 0) fail |= 0x40;

    slots[2].voice_hide_id = -1;
    memset(out, 0, sizeof(out));
    out[0].valid = 1; out[0].local = RR_LOCAL_CONFIRMED; out[0].id = 1;
    update_hide_guesses(out, 1, world, objs, 2, 850000u);
    n = apply_hide_signals(out, 1, 8, world, slots, 3, 1, objs, 2, NULL, 0, local_clan, 850000u);
    if (n != 2 || out[1].id != 3 || out[1].hidden_in_object != 2 || out[1].pos.x != 30.0f) fail |= 0x80;

    /* 5. Disconnect / slot identity change purges guess */
    slots[2].identity = 0x4444ULL;
    memset(out, 0, sizeof(out));
    out[0].valid = 1; out[0].local = RR_LOCAL_CONFIRMED; out[0].id = 1;
    update_hide_guesses(out, 1, world, objs, 2, 851000u);
    n = apply_hide_signals(out, 1, 8, world, slots, 3, 1, objs, 2, NULL, 0, local_clan, 851000u);
    if (n != 1) fail |= 0x100;

    /* 6. Direct HideObjectModel._entityId occupant & BattlePartyMemberData */
    slots[2].id = 4;
    slots[2].identity = 0x5555ULL;
    slots[2].voice_known = 1;
    slots[2].voice_hide_id = -1;
    snprintf(slots[2].name, sizeof(slots[2].name), "OccHider");
    objs[0].occupant_known = 1;
    objs[0].occupant = 4;
    memset(party, 0, sizeof(party));
    party[0].entity_id = 5;
    party[0].hide_object_id = 20;
    slots[3].id = 5;
    slots[3].identity = 0x6666ULL;
    snprintf(slots[3].name, sizeof(slots[3].name), "PartyHider");

    memset(out, 0, sizeof(out));
    out[0].valid = 1; out[0].local = RR_LOCAL_CONFIRMED; out[0].id = 1;
    update_hide_guesses(out, 1, world, objs, 2, 852000u);
    n = apply_hide_signals(out, 1, 8, world, slots, 4, 1, objs, 2, party, 1, local_clan, 852000u);
    if (n != 3 || out[1].id != 4 || out[1].hidden_in_object != 1 || out[1].pos.x != 10.0f ||
        out[2].id != 5 || out[2].hidden_in_object != 1 || out[2].pos.x != 30.0f) fail |= 0x200;

    reset_hide_guesses_for_world(0);
    return fail;
}
