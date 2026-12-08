/* rr_draw.c - Render ROB RUN snapshots with the gpu.cpp drawing interface.
 *
 * The frame includes player labels, boxes, radar, world markers, vehicle hulls
 * and a skinned reference body. Full-rig poses are filtered in world space
 * before projection. When a rig is unavailable, estimated body points keep
 * basic markers visible. rr_game.c supplies snapshots; this module draws them.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

#include "gpu.h"
#include "menu_bridge.h"
#include "rr_game.h"
#include "rr_draw.h"
#include "rr_cham_model.h"
#include "rr_body_joints.h"
#include "rr_vehicle_cham_model.h"

static RR_V3 get_smooth_vehicle_pos(const RR_PLAYER* p);

static RGBA slot_color(int i) {
    BR_Config* b = br_get();
    if (i < 0 || i >= BR_COLOR_COUNT) return RRGB(255, 255, 255);
    const unsigned char* c = b->color[i].rgb;
    return RARGB(255, c[0], c[1], c[2]);
}

#define RR_COL_ROBBER   RRGB(255, 58, 58)
#define RR_COL_POLICE   RRGB(28, 86, 220)
#define RR_COL_CIVILIAN RRGB(255, 255, 255)

static int has_substr_ci(const char* hay, const char* needle) {
    if (!hay || !needle || !*needle) return 0;
    size_t nlen = strlen(needle);
    for (const char* p = hay; *p; ++p) {
        if (_strnicmp(p, needle, nlen) == 0) return 1;
    }
    return 0;
}

/* Map replicated role names to marker colors for cops, robbers and civilians. */
static RGBA role_color(const char* role) {
    if (has_substr_ci(role, "cop") || has_substr_ci(role, "police")) return RR_COL_POLICE;
    if (has_substr_ci(role, "robber")) return RR_COL_ROBBER;
    return RR_COL_CIVILIAN;
}

static int friend_style(const RR_PLAYER* p, RGBA* out_col) {
    if (!p || p->local || p->is_loot || p->is_vehicle) return 0;
    int use_col = 0;
    unsigned char rgb[3] = {0};
    if (!br_friend_match_player(p, &use_col, rgb)) return 0;
    if (out_col) *out_col = use_col ? RRGB(rgb[0], rgb[1], rgb[2]) : 0;
    return 1;
}

static RGBA player_color(const RR_PLAYER* p) {
    RGBA fcol = 0;
    int is_fr = friend_style(p, &fcol);
    if (p->dead) return slot_color(4);
    if (is_fr && fcol) return fcol;
    const BR_Config* b = br_get();
    if (b && !(b->color[0].rgb[0] == 86 && b->color[0].rgb[1] == 168 && b->color[0].rgb[2] == 255)) {
        return slot_color(0);
    }
    if (p->relationships & RR_REL_CLAN) return RRGB(224, 142, 255);
    if (p->relationships & RR_REL_POLICE) return RR_COL_POLICE;
    RGBA color = role_color(p->role);
    return color ? color : slot_color(0);
}

static RGBA skeleton_color(const RR_PLAYER* p) {
    RGBA fcol = 0;
    if (friend_style(p, &fcol) && fcol) return fcol;
    return slot_color(5);
}

static void corner_box_lines(float l, float t, float r, float b, float cx, float cy) {
    r_line(l, t, l + cx, t);
    r_line(l, t, l, t + cy);
    r_line(r, t, r - cx, t);
    r_line(r, t, r, t + cy);
    r_line(l, b, l + cx, b);
    r_line(l, b, l, b - cy);
    r_line(r, b, r - cx, b);
    r_line(r, b, r, b - cy);
}

/* Total stroke added by the black pass, half of it visible on each side of the
 * coloured line. */
#define RR_OUTLINE_PAD 1.8f

/* The outline carries the element's own alpha, so a dimmed dead marker keeps a
 * dimmed border instead of gaining a solid black one. */
static RGBA outline_of(RGBA src) {
    return RARGB((int)((src >> 24) & 0xFFu), 0, 0, 0);
}

/* Stroke width for the skeleton and the head circle. Held in tenths of a pixel
 * so the menu can go below 1 px, which a whole-pixel setting cannot. */
static float skeleton_stroke(const BR_Config* b) {
    float w = (float)b->skel_line_w / 10.0f;
    if (!(w > 0.2f)) w = 0.2f;
    if (w > 4.0f) w = 4.0f;
    return w;
}

static void corner_box(float x, float y, float w, float h, RGBA col, float stroke) {
    float cx = w * 0.26f;
    float cy = h * 0.24f;
    if (cx < 3.5f) cx = 3.5f;
    if (cy < 3.5f) cy = 3.5f;
    gpu_pen(col, stroke);
    corner_box_lines(x, y, x + w, y + h, cx, cy);
}

/* Black pass first, coloured pass on top: the colour keeps its requested width
 * and the outline only grows outward. */
static void corner_box_outlined(float x, float y, float w, float h, RGBA col,
                                float stroke, int outline) {
    if (outline) corner_box(x, y, w, h, outline_of(col), stroke + RR_OUTLINE_PAD);
    corner_box(x, y, w, h, col, stroke);
}

typedef struct {
    uint64_t object, rig;
    int32_t id;
    uint32_t sampled_at;
    uint32_t last_used;
    int crouch, dead, inveh, full_rig;
    double snap_wall_ms, render_ms;
    RR_V3 root, snap_root, vel;
    RR_V3 diag_delta, diag_bone;
    int diag_have_delta, diag_have_bone;
    RR_V3 diag_shape[3], diag_shape_older[3];
    int diag_shape_count;
    RR_V3 anchors[RR_MAX_BONES + 2]; /* feet, head, then skeleton points */
    float skin[RR_CHAM_BONES][12];
} CHAM_VISUAL_POSE;
typedef struct {
    uint64_t object;
    int32_t id;
    uint32_t last_used;
    int crouch, dead, inveh, nbones;
    double snap_wall_ms, render_ms;
    RR_V3 snap_root, smooth_root, vel;
    RR_V3 pos, head;
    float bone[RR_MAX_BONES][3];
} FALLBACK_VISUAL_POSE;
static double draw_now_ms(void) {
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    return (freq.QuadPart > 0) ? ((double)now.QuadPart * 1000.0 / (double)freq.QuadPart)
                               : (double)GetTickCount64();
}
static void smooth_vel_update(RR_V3* vel, RR_V3 cur, RR_V3 prev, double dt_ms, float max_spd) {
    if (dt_ms < 5.0 || dt_ms > 250.0) {
        if (dt_ms > 250.0) *vel = (RR_V3){0, 0, 0};
        return;
    }
    float inv_s = 1000.0f / (float)dt_ms;
    float ivx = (cur.x - prev.x) * inv_s;
    float ivy = (cur.y - prev.y) * inv_s;
    float ivz = (cur.z - prev.z) * inv_s;
    float ispd2 = ivx * ivx + ivz * ivz;
    if (!isfinite(ispd2) || ispd2 > max_spd * max_spd || !isfinite(ivy) || fabsf(ivy) > max_spd) {
        *vel = (RR_V3){0, 0, 0};
        return;
    }
    float old2 = vel->x * vel->x + vel->z * vel->z;
    float dot = vel->x * ivx + vel->z * ivz;
    float keep = (old2 < 0.04f || dot < 0.0f) ? 0.22f : 0.56f;
    vel->x = vel->x * keep + ivx * (1.0f - keep);
    vel->y = vel->y * keep + ivy * (1.0f - keep);
    vel->z = vel->z * keep + ivz * (1.0f - keep);
}

/* Project a 3D vertical player segment (feet..head) into screen coordinates, clipping
 * against the camera near plane so close-quarters targets do not vanish completely. */
static int project_segment_clipped(const RR_CAMERA* cam, RR_V3 a, RR_V3 b, int vw, int vh,
                                   float* ax_out, float* ay_out, float* bx_out, float* by_out) {
    if (!cam || !cam->valid || vw < 1 || vh < 1) return 0;
    float fx = cam->fwd.x, fy = cam->fwd.y, fz = cam->fwd.z;
    float fl = sqrtf(fx * fx + fy * fy + fz * fz);
    if (!isfinite(fl) || fl < 1e-6f) return 0;
    fx /= fl; fy /= fl; fz /= fl;

    float rx = cam->right.x, ry = cam->right.y, rz = cam->right.z;
    float fr = rx * fx + ry * fy + rz * fz;
    rx -= fx * fr; ry -= fy * fr; rz -= fz * fr;
    float rl = sqrtf(rx * rx + ry * ry + rz * rz);
    if (!isfinite(rl) || rl < 1e-4f) {
        float ux = 0.0f, uy = 1.0f, uz = 0.0f;
        rx = uy * fz - uz * fy; ry = uz * fx - ux * fz; rz = ux * fy - uy * fx;
        rl = sqrtf(rx * rx + ry * ry + rz * rz);
        if (!isfinite(rl) || rl < 1e-4f) { rx = 1.0f; ry = 0.0f; rz = 0.0f; rl = 1.0f; }
    }
    rx /= rl; ry /= rl; rz /= rl;
    float vx = fy * rz - fz * ry;
    float vy = fz * rx - fx * rz;
    float vz = fx * ry - fy * rx;
    float vl = sqrtf(vx * vx + vy * vy + vz * vz);
    if (vl < 1e-4f) vl = 1.0f;
    vx /= vl; vy /= vl; vz /= vl;

    float da_x = a.x - cam->pos.x, da_y = a.y - cam->pos.y, da_z = a.z - cam->pos.z;
    float db_x = b.x - cam->pos.x, db_y = b.y - cam->pos.y, db_z = b.z - cam->pos.z;
    float cza = da_x * fx + da_y * fy + da_z * fz;
    float czb = db_x * fx + db_y * fy + db_z * fz;
    const float k_near = 0.08f;
    if (cza <= k_near && czb <= k_near) return 0;

    if (cza <= k_near && czb > k_near) {
        float t = (k_near - cza) / (czb - cza);
        da_x += (db_x - da_x) * t; da_y += (db_y - da_y) * t; da_z += (db_z - da_z) * t;
        cza = k_near;
    } else if (czb <= k_near && cza > k_near) {
        float t = (k_near - czb) / (cza - czb);
        db_x += (da_x - db_x) * t; db_y += (da_y - db_y) * t; db_z += (da_z - db_z) * t;
        czb = k_near;
    }

    float tan_half = tanf(cam->fov * 3.14159265f / 360.0f);
    if (!isfinite(tan_half) || tan_half < 1e-4f) return 0;
    float aspect = (float)vw / (float)vh;
    float cxa = da_x * rx + da_y * ry + da_z * rz;
    float cya = da_x * vx + da_y * vy + da_z * vz;
    float cxb = db_x * rx + db_y * ry + db_z * rz;
    float cyb = db_x * vx + db_y * vy + db_z * vz;

    *ax_out = (((cxa / cza) / (tan_half * aspect)) * 0.5f + 0.5f) * (float)vw;
    *ay_out = (0.5f - ((cya / cza) / tan_half) * 0.5f) * (float)vh;
    *bx_out = (((cxb / czb) / (tan_half * aspect)) * 0.5f + 0.5f) * (float)vw;
    *by_out = (0.5f - ((cyb / czb) / tan_half) * 0.5f) * (float)vh;
    return isfinite(*ax_out) && isfinite(*ay_out) && isfinite(*bx_out) && isfinite(*by_out);
}
static int g_cham_diag_enabled;
static RR_CHAM_DIAG g_cham_diag;
void cham_diag_enable(void) { memset(&g_cham_diag,0,sizeof(g_cham_diag)); g_cham_diag_enabled=1; }
RR_CHAM_DIAG cham_diag_results(void) { return g_cham_diag; }

static const CHAM_VISUAL_POSE* cham_visual_pose(const RR_PLAYER* p) {
    static CHAM_VISUAL_POSE poses[RR_MAX_PLAYERS];
    static uint32_t serial;
    ++serial;
    CHAM_VISUAL_POSE* previous = &poses[0];
    for (int i = 0; i < RR_MAX_PLAYERS; ++i) {
        CHAM_VISUAL_POSE* candidate = &poses[i];
        if (candidate->object == p->addr && candidate->id == p->id && candidate->rig == p->cham_rig) {
            previous = candidate;
            break;
        }
        if (serial - candidate->last_used > serial - previous->last_used) previous = candidate;
    }
    previous->last_used = serial;
    int same = previous->object == p->addr && previous->id == p->id && previous->rig == p->cham_rig &&
               previous->crouch == p->crouch && previous->dead == p->dead &&
               previous->inveh == p->inveh && previous->full_rig == p->full_rig;
    uint32_t elapsed = p->cham_sample_at - previous->sampled_at;
    double now_ms = draw_now_ms();
    double render_dt = (previous->render_ms > 0.0) ? (now_ms - previous->render_ms) : 0.0;
    if (same && elapsed == 0 && previous->render_ms > 0.0 && render_dt < 0.25) {
        if (g_cham_diag_enabled) ++g_cham_diag.repeated;
        return previous;
    }

    const float* first_bone = p->cham_skin[0];
    /* A skin matrix includes the inverse bind transform. Its translation
       moves as the torso rotates, even when the character root is stationary. */
    RR_V3 root = p->mesh_bones ? p->pos :
        (RR_V3){first_bone[3], first_bone[7], first_bone[11]};
    float snap_dx = root.x - previous->snap_root.x;
    float snap_dy = root.y - previous->snap_root.y;
    float snap_dz = root.z - previous->snap_root.z;
    float max_jump2 = p->inveh ? 9.0f : 2.25f;
    float max_spd = p->inveh ? 55.0f : 24.0f;
    int reset = !same || previous->sampled_at == 0 ||
                (elapsed > 0 && elapsed >= 220) ||
                snap_dx * snap_dx + snap_dy * snap_dy + snap_dz * snap_dz > max_jump2 ||
                (now_ms - previous->snap_wall_ms) > 250.0;
    if (g_cham_diag_enabled && elapsed > 0) {
        ++g_cham_diag.fresh;
        int identity = previous->object == p->addr && previous->id == p->id && previous->rig == p->cham_rig;
        if (!identity) ++g_cham_diag.initial;
        else {
            float dx = root.x - previous->root.x;
            float dy = root.y - previous->root.y;
            float dz = root.z - previous->root.z;
            if (!same) ++g_cham_diag.state;
            if (elapsed >= 100) ++g_cham_diag.gap;
            if (dx*dx+dy*dy+dz*dz > 0.64f) ++g_cham_diag.jump;
            if (elapsed > g_cham_diag.max_gap_ms) g_cham_diag.max_gap_ms=elapsed;
            float jump=sqrtf(dx*dx+dy*dy+dz*dz);
            if (jump > g_cham_diag.max_jump_m) g_cham_diag.max_jump_m=jump;
            RR_V3 bone={p->cham_skin[RR_RIG_M_HEAD_1_JNT][3]-root.x,p->cham_skin[RR_RIG_M_HEAD_1_JNT][7]-root.y,p->cham_skin[RR_RIG_M_HEAD_1_JNT][11]-root.z};
            if (same && elapsed>0 && elapsed<100) {
                if (jump>.01f) {
                    ++g_cham_diag.moving_samples;
                    float prev_len=sqrtf(previous->diag_delta.x*previous->diag_delta.x + previous->diag_delta.y*previous->diag_delta.y + previous->diag_delta.z*previous->diag_delta.z);
                    float dot=dx*previous->diag_delta.x+dy*previous->diag_delta.y+dz*previous->diag_delta.z;
                    if (previous->diag_have_delta && prev_len>.01f && dot<-.5f*jump*prev_len) ++g_cham_diag.reversals;
                }
                if (previous->diag_have_bone) {
                    float bx=bone.x-previous->diag_bone.x, by=bone.y-previous->diag_bone.y, bz=bone.z-previous->diag_bone.z;
                    float delta=sqrtf(bx*bx+by*by+bz*bz);
                    if (delta>.15f) ++g_cham_diag.bone_jumps;
                    if (delta>g_cham_diag.max_bone_delta_m) g_cham_diag.max_bone_delta_m=delta;
                }
                const int indices[3]={RR_RIG_M_HEAD_1_JNT,RR_RIG_L_ARM_2_JNT,RR_RIG_R_ARM_2_JNT};
                for (int q=0;q<3;++q) {
                    const float* mat=p->cham_skin[indices[q]];
                    RR_V3 now_shape={mat[3]-root.x,mat[7]-root.y,mat[11]-root.z};
                    RR_V3 last=previous->diag_shape[q], older=previous->diag_shape_older[q];
                    float dx1=now_shape.x-last.x,dy1=now_shape.y-last.y,dz1=now_shape.z-last.z;
                    float dx2=now_shape.x-older.x,dy2=now_shape.y-older.y,dz2=now_shape.z-older.z;
                    if (previous->diag_shape_count>=2 && dx1*dx1+dy1*dy1+dz1*dz1>.0225f && dx2*dx2+dy2*dy2+dz2*dz2<.0064f) {
                        if (q==0) ++g_cham_diag.head_spikes;
                        else if (q==1) ++g_cham_diag.left_spikes;
                        else ++g_cham_diag.right_spikes;
                    }
                    previous->diag_shape_older[q]=last;
                    previous->diag_shape[q]=now_shape;
                }
                if (previous->diag_shape_count<2) ++previous->diag_shape_count;
            } else {
                previous->diag_shape_count=0;
            }
            previous->diag_delta=(RR_V3){dx,dy,dz}; previous->diag_have_delta=same && elapsed>0 && elapsed<100;
            previous->diag_bone=bone; previous->diag_have_bone=1;
        }
        if (!identity) { previous->diag_have_delta=0; previous->diag_have_bone=0; previous->diag_shape_count=0; }
    }
    /* Present the exact live TransformAccess pose directly so chams, boxes, and skeletons never lag behind or overshoot the player model. */
    previous->snap_root = root;
    previous->vel = (RR_V3){0, 0, 0};
    previous->snap_wall_ms = now_ms;
    previous->render_ms = now_ms;
    memcpy(previous->skin, p->cham_skin, sizeof(previous->skin));
    previous->anchors[0] = p->pos;
    previous->anchors[1] = p->head;
    for (int i = 0; i < RR_MAX_BONES; ++i) {
        memcpy(&previous->anchors[i + 2], p->bone[i], sizeof(RR_V3));
    }
    previous->object = p->addr;
    previous->id = p->id;
    previous->rig = p->cham_rig;
    previous->sampled_at = p->cham_sample_at;
    previous->crouch = p->crouch;
    previous->dead = p->dead;
    previous->inveh = p->inveh;
    previous->full_rig = p->full_rig;
    previous->root = root;
    return previous;
}
static const FALLBACK_VISUAL_POSE* fallback_visual_pose(const RR_PLAYER* p) {
    static FALLBACK_VISUAL_POSE fposes[RR_MAX_PLAYERS];
    static uint32_t fserial;
    ++fserial;
    FALLBACK_VISUAL_POSE* slot = &fposes[0];
    for (int i = 0; i < RR_MAX_PLAYERS; ++i) {
        FALLBACK_VISUAL_POSE* c = &fposes[i];
        if (c->object == p->addr && c->id == p->id) { slot = c; break; }
        if (fserial - c->last_used > fserial - slot->last_used) slot = c;
    }
    slot->last_used = fserial;
    double now_ms = draw_now_ms();
    int nb = (p->nbones > 0 && p->nbones <= RR_MAX_BONES) ? p->nbones : 0;
    int same = slot->object == p->addr && slot->id == p->id &&
               slot->crouch == p->crouch && slot->dead == p->dead &&
               slot->inveh == p->inveh && slot->nbones == nb;
    float dx = p->pos.x - slot->snap_root.x;
    float dy = p->pos.y - slot->snap_root.y;
    float dz = p->pos.z - slot->snap_root.z;
    float max_jump2 = p->is_vehicle ? 36.0f : (p->inveh ? 9.0f : 1.0f);
    int reset = p->mesh_bones || !same || slot->render_ms <= 0.0 ||
                (now_ms - slot->snap_wall_ms) > 280.0 ||
                dx * dx + dy * dy + dz * dz > max_jump2;
    if (reset) {
        slot->object = p->addr; slot->id = p->id;
        slot->crouch = p->crouch; slot->dead = p->dead;
        slot->inveh = p->inveh; slot->nbones = nb;
        slot->snap_root = p->pos; slot->smooth_root = p->pos;
        slot->vel = (RR_V3){0, 0, 0};
        slot->snap_wall_ms = now_ms; slot->render_ms = now_ms;
        slot->pos = p->pos; slot->head = p->head;
        if (nb > 0) memcpy(slot->bone, p->bone, (size_t)nb * sizeof(float[3]));
        return slot;
    }
    double snap_dt = now_ms - slot->snap_wall_ms;
    if (dx * dx + dy * dy + dz * dz > 1e-6f && snap_dt >= 5.0) {
        slot->snap_root = p->pos;
        slot->snap_wall_ms = now_ms;
    }
    double rdt = now_ms - slot->render_ms;
    float dt_ms = (float)(rdt > 0.25 ? (rdt < 40.0 ? rdt : 40.0) : 4.0);
    slot->render_ms = now_ms;
    /* Crisp short-tau blend avoids trailing boxes/names behind moving targets. */
    float blend = p->inveh ? 1.0f : (1.0f - expf(-dt_ms / 5.0f));
    slot->pos.x += (p->pos.x - slot->pos.x) * blend;
    slot->pos.y += (p->pos.y - slot->pos.y) * blend;
    slot->pos.z += (p->pos.z - slot->pos.z) * blend;
    slot->head.x += (p->head.x - slot->head.x) * blend;
    slot->head.y += (p->head.y - slot->head.y) * blend;
    slot->head.z += (p->head.z - slot->head.z) * blend;
    for (int k = 0; k < nb; ++k) {
        if (!isfinite(p->bone[k][0]) || !isfinite(slot->bone[k][0])) {
            slot->bone[k][0] = p->bone[k][0];
            slot->bone[k][1] = p->bone[k][1];
            slot->bone[k][2] = p->bone[k][2];
            continue;
        }
        slot->bone[k][0] += (p->bone[k][0] - slot->bone[k][0]) * blend;
        slot->bone[k][1] += (p->bone[k][1] - slot->bone[k][1]) * blend;
        slot->bone[k][2] += (p->bone[k][2] - slot->bone[k][2]) * blend;
    }
    return slot;
}
void cham_diag_sample(const RR_PLAYER* player) {
    if (player && player->valid && !player->local && !player->is_vehicle && !player->is_loot &&
        player->cham_valid && player->cham_rig && player->cham_sample_at) (void)cham_visual_pose(player);
}

/* Render the offline shared game mesh, skinned to this character's live rig.
 * Clean, smooth, non-faceted modern cham with luminous halo outline. */
static int mesh_highlight(const RR_PLAYER* p, const RR_CAMERA* cam, int vw, int vh, RGBA color) {
    if (!p->cham_valid) return 0;
    const float (*skin)[12] = p->cham_skin;
    if (p->cham_rig && p->cham_sample_at) skin = cham_visual_pose(p)->skin;
    static float points[RR_CHAM_VERTICES * 2];
    static float halo_pts[RR_CHAM_VERTICES * 2];
    static RR_V3 positions[RR_CHAM_VERTICES];

    for (int i = 0; i < RR_CHAM_VERTICES; ++i) {
        const RR_CHAM_VERTEX* v = &rr_cham_vertices[i];
        RR_V3 world = {0, 0, 0};
        float total = 0.0f;
        for (int k = 0; k < 4; ++k) {
            float w = v->weight[k];
            int bone = v->bone[k];
            if (w <= 0.0001f || bone >= RR_CHAM_BONES) continue;
            const float* m = skin[bone];
            world.x += w * (m[0] * v->p[0] + m[1] * v->p[1] + m[2] * v->p[2] + m[3]);
            world.y += w * (m[4] * v->p[0] + m[5] * v->p[1] + m[6] * v->p[2] + m[7]);
            world.z += w * (m[8] * v->p[0] + m[9] * v->p[1] + m[10] * v->p[2] + m[11]);
            total += w;
        }
        positions[i].x = positions[i].y = positions[i].z = NAN;
        if (total < 0.50f || !isfinite(world.x) || !isfinite(world.y) || !isfinite(world.z)) continue;
        float inv_w = 1.0f / total;
        world.x *= inv_w;
        world.y *= inv_w;
        world.z *= inv_w;
        float dx = world.x - p->pos.x, dy = world.y - p->pos.y, dz = world.z - p->pos.z;
        if (dx * dx + dy * dy + dz * dz > 36.0f) continue;
        positions[i] = world;
    }
    game_w2s_many(cam, positions, RR_CHAM_VERTICES, vw, vh, points);

    static unsigned short cham_idx[RR_CHAM_TRIANGLES * 3];
    int n_tris = 0;
    for (int t = 0; t < RR_CHAM_TRIANGLES; ++t) {
        int ia = rr_cham_triangles[t * 3];
        int ib = rr_cham_triangles[t * 3 + 1];
        int ic = rr_cham_triangles[t * 3 + 2];
        if (ia >= RR_CHAM_VERTICES || ib >= RR_CHAM_VERTICES || ic >= RR_CHAM_VERTICES) continue;

        float ax = points[ia * 2],     ay = points[ia * 2 + 1];
        float bx = points[ib * 2],     by = points[ib * 2 + 1];
        float cx = points[ic * 2],     cy = points[ic * 2 + 1];
        if (!isfinite(ax) || !isfinite(ay) || !isfinite(bx) || !isfinite(by) || !isfinite(cx) || !isfinite(cy)) continue;

        /* Backface culling: in screen space (Y down), front-facing triangles have cross < 0.
         * Culling backfaces eliminates inside-out geometry, teeth, and interior clothing flicker,
         * resulting in a clean, solid, professional 3D cham silhouette. */
        float cross = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
        if (cross >= 0.0f) continue;

        cham_idx[n_tris * 3]     = (unsigned short)ia;
        cham_idx[n_tris * 3 + 1] = (unsigned short)ib;
        cham_idx[n_tris * 3 + 2] = (unsigned short)ic;
        ++n_tris;
    }
    if (n_tris <= 0) return 0;

    float cr = (float)((color >> 16) & 0xFF);
    float cg = (float)((color >> 8) & 0xFF);
    float cb = (float)(color & 0xFF);

    /* Pass 1: Luminous 4-direction halo glow around character silhouette */
    static const float offsets[4][2] = { {-1.2f, 0.0f}, {1.2f, 0.0f}, {0.0f, -1.2f}, {0.0f, 1.2f} };
    int hr = (int)fminf(255.0f, cr + (255.0f - cr) * 0.45f);
    int hg = (int)fminf(255.0f, cg + (255.0f - cg) * 0.45f);
    int hb = (int)fminf(255.0f, cb + (255.0f - cb) * 0.45f);
    RGBA halo_col = RARGB(45, hr, hg, hb);
    for (int k = 0; k < 4; ++k) {
        float dx = offsets[k][0], dy = offsets[k][1];
        for (int i = 0; i < RR_CHAM_VERTICES; ++i) {
            halo_pts[i * 2]     = points[i * 2] + dx;
            halo_pts[i * 2 + 1] = points[i * 2 + 1] + dy;
        }
        r_fill_triangles(halo_pts, RR_CHAM_VERTICES, cham_idx, n_tris, halo_col);
    }

    /* Pass 2: Clean, smooth, unified crystalline body */
    RGBA body_col = RARGB(185, (int)cr, (int)cg, (int)cb);
    int drawn = r_fill_triangles(points, RR_CHAM_VERTICES, cham_idx, n_tris, body_col);

    return drawn > 0;
}

/* Clean 16-limb anatomical skeleton (no facial, finger, or toe noise, no bulky glow/border). */
static void draw_full_skeleton(const RR_PLAYER* p, const RR_CAMERA* cam, int vw, int vh,
                               RGBA skel_col, float line_w, int outline) {
    static const int k_skel_joints[17] = {
        RR_RIG_M_SPINE_1_JNT,  /*  0 pelvis */
        RR_RIG_M_SPINE_2_JNT,  /*  1 mid spine */
        RR_RIG_M_SPINE_3_JNT,  /*  2 chest */
        RR_RIG_M_NECK_JNT,     /*  3 neck base */
        RR_RIG_M_HEAD_1_JNT,   /*  4 head base */
        RR_RIG_L_ARM_1_JNT,    /*  5 L shoulder */
        RR_RIG_L_ARM_2_JNT,    /*  6 L elbow */
        RR_RIG_L_ARM_3_JNT,    /*  7 L wrist */
        RR_RIG_R_ARM_1_JNT,    /*  8 R shoulder */
        RR_RIG_R_ARM_2_JNT,    /*  9 R elbow */
        RR_RIG_R_ARM_3_JNT,    /* 10 R wrist */
        RR_RIG_L_LEG_1_JNT,    /* 11 L hip */
        RR_RIG_L_LEG_2_JNT,    /* 12 L knee */
        RR_RIG_L_LEG_3_JNT,    /* 13 L ankle */
        RR_RIG_R_LEG_1_JNT,    /* 14 R hip */
        RR_RIG_R_LEG_2_JNT,    /* 15 R knee */
        RR_RIG_R_LEG_3_JNT     /* 16 R ankle */
    };
    static const unsigned char k_skel_edges[16][2] = {
        { 3,  4}, { 2,  3}, { 1,  2}, { 0,  1},
        { 3,  5}, { 5,  6}, { 6,  7},
        { 3,  8}, { 8,  9}, { 9, 10},
        { 0, 11}, {11, 12}, {12, 13},
        { 0, 14}, {14, 15}, {15, 16}
    };

    RR_V3 world[17];
    float xy[17 * 2];
    for (int i = 0; i < 17; ++i) {
        const float* src = p->bone[k_skel_joints[i]];
        world[i] = (RR_V3){ src[0], src[1], src[2] };
    }
    game_w2s_many(cam, world, 17, vw, vh, xy);

    /* One projection, two passes: black and wider first, then the colour at
     * its requested width. */
    for (int pass = (outline ? 0 : 1); pass < 2; ++pass) {
        gpu_pen(pass ? skel_col : outline_of(skel_col),
                pass ? line_w  : line_w + RR_OUTLINE_PAD);
        for (int e = 0; e < 16; ++e) {
            int a = k_skel_edges[e][0], b = k_skel_edges[e][1];
            float ax = xy[a * 2], ay = xy[a * 2 + 1];
            float bx = xy[b * 2], by = xy[b * 2 + 1];
            if (isfinite(ax) && isfinite(ay) && isfinite(bx) && isfinite(by)) r_line(ax, ay, bx, by);
        }
    }
}

static void draw_humanoid_fallback(const RR_PLAYER* p, const RR_CAMERA* cam, int vw, int vh,
                                   float bx, float by, float bw, float bh,
                                   float fx, float hx, RGBA skel_col, float skel_w, int outline) {
    float cx = (isfinite(fx) && isfinite(hx)) ? (fx + hx) * 0.5f : (bx + bw * 0.5f);
    float top_y = by, bot_y = by + bh;
    float head_x = isfinite(hx) ? hx : cx;
    float head_y = top_y + bh * 0.08f;
    float neck_x = head_x + (cx - head_x) * 0.25f;
    float neck_y = top_y + bh * 0.18f;
    float pelv_x = isfinite(fx) ? (fx + cx) * 0.5f : cx;
    float pelv_y = top_y + bh * (p->crouch == 1 || p->inveh ? 0.58f : 0.50f);

    if (p->mesh_bones && p->nbones >= 6) {
        float px, py;
        if (game_w2s(cam, (const RR_V3*)p->bone[1], vw, vh, &px, &py) && isfinite(px) && isfinite(py)) {
            pelv_x = px; pelv_y = py;
        }
        if (game_w2s(cam, (const RR_V3*)p->bone[4], vw, vh, &px, &py) && isfinite(px) && isfinite(py)) {
            neck_x = px; neck_y = py;
        }
        if (game_w2s(cam, (const RR_V3*)p->bone[5], vw, vh, &px, &py) && isfinite(px) && isfinite(py)) {
            head_x = px; head_y = py;
        }
    }

    float torso_h = fabsf(pelv_y - neck_y);
    if (torso_h < 2.0f) torso_h = bh * 0.32f;
    float sw = fmaxf(bw * 0.38f, torso_h * 0.44f);
    float hw = sw * 0.58f;
    float sh_y = neck_y + torso_h * 0.14f;
    float elb_y = sh_y + torso_h * 0.54f;
    float hand_y = pelv_y + torso_h * 0.18f;
    float knee_y = pelv_y + (bot_y - pelv_y) * 0.52f;

    for (int pass = (outline ? 0 : 1); pass < 2; ++pass) {
        gpu_pen(pass ? skel_col : outline_of(skel_col),
                pass ? skel_w  : skel_w + RR_OUTLINE_PAD);
        r_line(head_x, head_y, neck_x, neck_y);
        r_line(neck_x, neck_y, pelv_x, pelv_y);
        /* Shoulders and arms */
        r_line(neck_x - sw, sh_y, neck_x + sw, sh_y);
        r_line(neck_x - sw, sh_y, neck_x - sw * 1.12f, elb_y);
        r_line(neck_x - sw * 1.12f, elb_y, neck_x - sw * 0.92f, hand_y);
        r_line(neck_x + sw, sh_y, neck_x + sw * 1.12f, elb_y);
        r_line(neck_x + sw * 1.12f, elb_y, neck_x + sw * 0.92f, hand_y);
        /* Hips and legs */
        r_line(pelv_x - hw, pelv_y, pelv_x + hw, pelv_y);
        r_line(pelv_x - hw, pelv_y, pelv_x - hw * 1.15f, knee_y);
        r_line(pelv_x - hw * 1.15f, knee_y, pelv_x - hw * 1.05f, bot_y);
        r_line(pelv_x + hw, pelv_y, pelv_x + hw * 1.15f, knee_y);
        r_line(pelv_x + hw * 1.15f, knee_y, pelv_x + hw * 1.05f, bot_y);
    }
}

/* Fully rounded pill as one anti-aliased polygon, so translucent fills never overlap. */
static void r_fill_pill(float x, float y, float w, float h, RGBA fill) {
    enum { SEG = 14 };
    float xy[(SEG + 1) * 4];
    float r = h * 0.5f;
    int n = 0;
    if (w < h) w = h;
    for (int i = 0; i <= SEG; ++i) {
        float a = -1.5707963f + 3.1415927f * (float)i / (float)SEG;
        xy[n++] = x + w - r + cosf(a) * r;
        xy[n++] = y + r + sinf(a) * r;
    }
    for (int i = 0; i <= SEG; ++i) {
        float a = 1.5707963f + 3.1415927f * (float)i / (float)SEG;
        xy[n++] = x + r + cosf(a) * r;
        xy[n++] = y + r + sinf(a) * r;
    }
    r_fill_polygon(xy, n / 2, fill, 0, 0.0f);
}

void draw_overlay_notifies(int vw, int vh, const BR_OverlayNotify* items, int count) {
    if (vw < 64 || vh < 64 || !items || count <= 0) return;

    float sc = (float)vh / 1080.0f;
    if (sc < 0.72f) sc = 0.72f;
    if (sc > 1.85f) sc = 1.85f;

    float y_cur = 18.0f * sc;
    for (int i = 0; i < count; ++i) {
        const BR_OverlayNotify* it = &items[i];
        int dur = it->duration_ms > 400 ? it->duration_ms : 2200;
        int el = it->elapsed_ms;
        if (!it->text[0] || el < 0 || el >= dur) continue;

        float alpha = 1.0f;
        float slide = 0.0f;
        int fade_in = 180;
        int fade_out = 320;
        if (el < fade_in) {
            float t = (float)el / (float)fade_in;
            float inv = 1.0f - t;
            float ease = 1.0f - inv * inv * inv;
            alpha = ease;
            slide = (1.0f - ease) * (-18.0f * sc);
        } else if (el > dur - fade_out) {
            float t = (float)(dur - el) / (float)fade_out;
            if (t < 0.0f) t = 0.0f;
            alpha = t * t;
            slide = (1.0f - t) * (-10.0f * sc);
        }
        if (alpha <= 0.01f) continue;

        float fsz = (i == 0 && dur >= 3500 ? 14.0f : 13.0f) * sc;
        gpu_font(fsz);
        float tw = r_text_width(it->text);
        float th = r_text_height();
        float pad_x = 22.0f * sc;
        float pad_y = 9.5f * sc;
        float bw = tw + pad_x * 2.0f;
        float bh = th + pad_y * 2.0f;
        float min_w = (dur >= 3500 ? 210.0f : 165.0f) * sc;
        float min_h = (dur >= 3500 ? 40.0f : 34.0f) * sc;
        if (bw < min_w) bw = min_w;
        if (bh < min_h) bh = min_h;
        if (bw > (float)vw - 24.0f) {
            bw = (float)vw - 24.0f;
            fsz *= 0.86f;
            gpu_font(fsz);
            th = r_text_height();
        }

        float bx = ((float)vw - bw) * 0.5f;
        float by = y_cur + slide;
        unsigned a_fill = (unsigned)(235.0f * alpha);
        unsigned a_txt  = (unsigned)(255.0f * alpha);

        /* Black pill, white text; the state (kind) is carried by the text only. */
        r_fill_pill(bx, by, bw, bh, RARGB(a_fill, 0, 0, 0));
        r_text(bx + bw * 0.5f, by + (bh - th) * 0.5f, it->text,
               RARGB(a_txt, 255, 255, 255), RT_CENTER);
        y_cur += (bh + 6.0f * sc) * alpha;
    }
}

void draw_inject_notify(int vw, int vh, int elapsed_ms) {
    BR_OverlayNotify one = { "Menu successfuly Injectet :)", elapsed_ms, 4000, 1 };
    draw_overlay_notifies(vw, vh, &one, 1);
}

/* Build short labels without variadic formatting in the draw loop. */
static void fmt_num(char* out, size_t n, unsigned v, const char* suffix) {
    char tmp[16];
    int k = 0;
    size_t o = 0;
    if (!n) return;
    do { tmp[k++] = (char)('0' + (v % 10u)); v /= 10u; } while (v && k < 15);
    while (k > 0 && o + 1 < n) out[o++] = tmp[--k];
    while (suffix && *suffix && o + 1 < n) out[o++] = *suffix++;
    out[o] = 0;
}
static void fmt_copy(char* out, size_t n, const char* a, const char* b) {
    size_t o = 0;
    if (!n) return;
    if (a) while (*a && o + 1 < n) out[o++] = *a++;
    if (b) while (*b && o + 1 < n) out[o++] = *b++;
    out[o] = 0;
}

static int world_marker_visible(const RR_PLAYER* p, const BR_Config* b) {
    return ((p->is_loot == 1 && b->show_loot) || (p->is_loot == 2 && b->show_loot_nodes))
               ? br_loot_rarity_visible(b, p->loot_rarity)
               : (p->is_loot == 3 && b->show_containers) ||
           (p->is_loot == 4 && b->show_doors) ||
           (p->is_loot == 5 && b->show_dropped_loot) ||
           (p->is_loot == 6 && b->show_vehicle_loot);
}

static void draw_radar(const RR_PLAYER* arr, int n, const RR_CAMERA* cam,
                       int vw, int vh, const BR_Config* b) {
    const RR_PLAYER* local = NULL;
    for (int i = 0; i < n; ++i) {
        if (arr[i].valid && arr[i].local) {
            local = &arr[i];
            if (arr[i].local == RR_LOCAL_CONFIRMED) break;
        }
    }
    float diam = fminf((float)vh * (204.0f / 1080.0f), (float)vw * 0.24f);
    if (diam < 90.0f || b->radar_range <= 0) return;
    float rad = diam * 0.5f;
    float cx = (float)vh * (142.0f / 1080.0f);
    float cy = (float)vh * (138.0f / 1080.0f);
    if (cx - rad < 14.0f) cx = rad + 14.0f;
    if (cy - rad < 14.0f) cy = rad + 14.0f;

    RR_V3 ref_pos = local ? local->pos : cam->pos;
    float fx = cam->fwd.x, fz = cam->fwd.z;
    float length = hypotf(fx, fz);
    if (!(length > 0.01f) || !isfinite(length)) {
        float yaw = local ? local->rot_yaw : 0.0f;
        fx = sinf(yaw);
        fz = cosf(yaw);
    } else {
        fx /= length;
        fz /= length;
    }
    float range = (float)b->radar_range;
    float plot_r = rad - 8.0f;

    /* Modern circular tactical radar backdrop & rings */
    r_fill_ellipse(cx, cy, rad + 2.0f, rad + 2.0f, RARGB(110, 5, 8, 15));
    r_fill_ellipse(cx, cy, rad, rad, RARGB(175, 11, 15, 25));
    r_ellipse(cx, cy, rad * 0.5f, rad * 0.5f, RARGB(65, 148, 163, 184), 1.0f);
    r_line_c(cx - rad + 4.0f, cy, cx + rad - 4.0f, cy, RARGB(55, 148, 163, 184), 1.0f);
    r_line_c(cx, cy - rad + 4.0f, cx, cy + rad - 4.0f, RARGB(55, 148, 163, 184), 1.0f);

    /* Camera FOV cone wedge */
    float fov_deg = (cam && cam->fov >= 30.0f && cam->fov <= 140.0f) ? cam->fov : 70.0f;
    float half_ang = (fov_deg * 0.5f) * (3.14159265f / 180.0f);
    float sin_a = sinf(half_ang), cos_a = cosf(half_ang);
    float lx = cx - sin_a * plot_r, ly = cy - cos_a * plot_r;
    float rx = cx + sin_a * plot_r, ry = cy - cos_a * plot_r;
    float cone_xy[6] = { cx, cy, lx, ly, rx, ry };
    unsigned short cone_idx[3] = { 0, 1, 2 };
    r_fill_triangles(cone_xy, 3, cone_idx, 1, RARGB(28, 99, 102, 241));
    gpu_mesh_flush();
    r_line_c(cx, cy, lx, ly, RARGB(115, 129, 140, 248), 1.0f);
    r_line_c(cx, cy, rx, ry, RARGB(115, 129, 140, 248), 1.0f);

    /* Outer ring & North compass badge */
    r_ellipse(cx, cy, rad, rad, RARGB(215, 99, 102, 241), 1.5f);
    /* World North (0, 1) in radar space: lateral = -fx, forward = fz */
    float nx = cx - fx * (rad - 8.0f);
    float ny = cy - fz * (rad - 8.0f);
    gpu_font(11.0f);
    r_text(nx, ny - 5.0f, "N", RRGB(129, 140, 248), RT_CENTER | RT_OUTLINE);

    for (int i = 0; i < n; ++i) {
        const RR_PLAYER* p = &arr[i];
        if (!p->valid || p->local) continue;
        if (p->is_vehicle && (!b->radar_world || !b->show_vehicle_markers)) continue;
        if (p->is_loot) {
            if (!b->radar_world || !world_marker_visible(p, b)) continue;
        } else if (!p->is_vehicle && !rr_relationship_allowed(p->relationships, b->show_clan, b->show_police)) continue;

        RR_V3 ppos = p->pos;
        if (p->is_vehicle) {
            ppos = get_smooth_vehicle_pos(p);
        }
        float dx = ppos.x - ref_pos.x, dz = ppos.z - ref_pos.z;
        float lateral = dx * fz - dz * fx;
        float forward = dx * fx + dz * fz;
        float dist2d = hypotf(lateral, forward);
        if (dist2d > range || !isfinite(dist2d)) continue;

        float scale = plot_r / range;
        float x = cx + lateral * scale;
        float y = cy - forward * scale;

        if (p->is_vehicle) {
            int is_heli = (p->is_vehicle == 2);
            RGBA rcol = is_heli ? RRGB(205, 135, 255) : RRGB(60, 220, 255);
            r_fill_ellipse(x, y, 3.8f, 3.8f, RARGB(220, 10, 12, 18));
            r_fill_ellipse(x, y, 2.7f, 2.7f, rcol);
            continue;
        }
        if (p->is_loot) {
            RGBA color = p->is_loot == 1 ? RRGB(235, 235, 235) :
                         p->is_loot == 2 ? RRGB(201, 155, 255) :
                         p->is_loot == 3 ? RRGB(255, 190, 92) :
                         p->is_loot == 4 ? RRGB(200, 200, 200) :
                         p->is_loot == 5 ? RRGB(111, 232, 145) : RRGB(105, 178, 255);
            r_fill_ellipse(x, y, 2.2f, 2.2f, color);
            continue;
        }
        RGBA color = player_color(p);
        if (p->dead) {
            r_ellipse(x, y, 3.2f, 3.2f, color, 1.2f);
        } else {
            r_fill_ellipse(x, y, 4.8f, 4.8f, RARGB(220, 8, 10, 18));
            r_fill_ellipse(x, y, 3.4f, 3.4f, color);
            r_fill_ellipse(x, y, 1.3f, 1.3f, RRGB(255, 255, 255));
        }
    }

    /* Center self indicator */
    r_fill_ellipse(cx, cy, 4.2f, 4.2f, RARGB(230, 10, 14, 24));
    r_fill_ellipse(cx, cy, 2.8f, 2.8f, RRGB(56, 189, 248));
}

static RGBA player_job_color(const RR_PLAYER* p, const BR_Config* b) {
    RGBA fcol = 0;
    if (friend_style(p, &fcol) && fcol) return fcol;
    if (b && !(b->color[15].rgb[0] == 255 && b->color[15].rgb[1] == 255 && b->color[15].rgb[2] == 255)) {
        return slot_color(15);
    }
    if (p->relationships == (RR_REL_CLAN | RR_REL_POLICE)) return RRGB(218, 132, 255);
    if (p->relationships & RR_REL_CLAN) return RRGB(218, 132, 255);
    if ((p->relationships & RR_REL_POLICE) || has_substr_ci(p->role, "cop") || has_substr_ci(p->role, "police"))
        return RR_COL_POLICE;
    RGBA rc = role_color(p->role);
    return rc ? rc : RR_COL_CIVILIAN;
}

static void draw_fov_arrows(const RR_PLAYER* arr, int n, const RR_CAMERA* cam,
                            int vw, int vh, const BR_Config* b) {
    if (!b->fov_arrows_on || !cam || !cam->valid) return;
    const RR_PLAYER* local = NULL;
    for (int i = 0; i < n; ++i) {
        if (arr[i].valid && arr[i].local) {
            local = &arr[i];
            if (arr[i].local == RR_LOCAL_CONFIRMED) break;
        }
    }
    RR_V3 ref_pos = local ? local->pos : cam->pos;
    float fx = cam->fwd.x, fz = cam->fwd.z;
    float flen = hypotf(fx, fz);
    if (!(flen > 0.01f) || !isfinite(flen)) return;
    fx /= flen;
    fz /= flen;

    float max_range = (float)(b->fov_arrows_range > 0 ? b->fov_arrows_range : 150);
    float sz_scale = (b->fov_arrows_size >= 60 && b->fov_arrows_size <= 220) ? ((float)b->fov_arrows_size / 100.0f) : 1.15f;
    float ring_r = (float)(b->fov_arrows_radius >= 40 ? b->fov_arrows_radius : 140);
    if (b->aa_on && b->aa_show_fov && b->aa_fov_px > 20) {
        ring_r = (float)b->aa_fov_px + 6.0f;
    }
    if (ring_r > fminf((float)vw, (float)vh) * 0.44f)
        ring_r = fminf((float)vw, (float)vh) * 0.44f;

    float scx = (float)vw * 0.5f;
    float scy = (float)vh * 0.5f;

    /* Track placed arrow angles to spread overlapping arrows cleanly */
    float used_ang[64];
    int n_used = 0;

    for (int i = 0; i < n; ++i) {
        const RR_PLAYER* p = &arr[i];
        if (!p->valid || p->local || p->is_loot || p->is_vehicle || p->dead) continue;
        if (!rr_relationship_allowed(p->relationships, b->show_clan, b->show_police)) continue;

        float dx = p->pos.x - ref_pos.x;
        float dy = p->pos.y - ref_pos.y;
        float dz = p->pos.z - ref_pos.z;
        float dist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (!isfinite(dist) || dist < 1.0f || dist > max_range) continue;

        /* Skip players already inside the central FOV zone */
        float sx = 0.0f, sy = 0.0f;
        if (game_w2s(cam, &p->head, vw, vh, &sx, &sy)) {
            float cdx = sx - scx, cdy = sy - scy;
            if (cdx * cdx + cdy * cdy < (ring_r * 0.72f) * (ring_r * 0.72f)) continue;
        }

        float lateral = dx * fz - dz * fx;
        float forward = dx * fx + dz * fz;
        float ang = atan2f(lateral, forward);

        /* Nudge overlapping angles gently so stacked arrows stay readable */
        for (int pass = 0; pass < 4; ++pass) {
            int clash = 0;
            for (int u = 0; u < n_used; ++u) {
                float diff = ang - used_ang[u];
                while (diff > 3.14159265f) diff -= 6.2831853f;
                while (diff < -3.14159265f) diff += 6.2831853f;
                if (fabsf(diff) < 0.14f) {
                    ang += (diff >= 0.0f ? 0.14f : -0.14f);
                    clash = 1;
                    break;
                }
            }
            if (!clash) break;
        }
        if (n_used < 64) used_ang[n_used++] = ang;

        float dir_x = sinf(ang);
        float dir_y = -cosf(ang);
        float perp_x = -dir_y;
        float perp_y = dir_x;

        float prox = 1.0f - fminf(1.0f, dist / max_range);
        float len = (17.0f + prox * 5.0f) * sz_scale;
        float half_w = (9.0f + prox * 3.0f) * sz_scale;

        /* Sleek 4-point chevron sitting outside the ring, pointing outward */
        float base_r  = ring_r;
        float tip_r   = ring_r + len;
        float notch_r = ring_r + len * 0.30f;

        float tip_x   = scx + dir_x * tip_r;
        float tip_y   = scy + dir_y * tip_r;
        float wing_cx = scx + dir_x * base_r;
        float wing_cy = scy + dir_y * base_r;
        float notch_x = scx + dir_x * notch_r;
        float notch_y = scy + dir_y * notch_r;
        float l_x = wing_cx + perp_x * half_w;
        float l_y = wing_cy + perp_y * half_w;
        float r_x = wing_cx - perp_x * half_w;
        float r_y = wing_cy - perp_y * half_w;

        RGBA col = player_job_color(p, b);
        int alpha = (int)(195.0f + prox * 55.0f);
        if (alpha > 250) alpha = 250;
        RGBA fill_col   = (col & 0x00FFFFFFu) | ((uint32_t)alpha << 24);
        RGBA stroke_col = (col & 0x00FFFFFFu) | 0xFF000000u;

        /* Subtle dark drop-shadow behind chevron for contrast */
        float sh_poly[8] = { tip_x, tip_y + 1.2f, l_x, l_y + 1.2f, notch_x, notch_y + 1.2f, r_x, r_y + 1.2f };
        r_fill_polygon(sh_poly, 4, RARGB(120, 0, 0, 0), 0, 0.0f);

        /* Smooth anti-aliased Direct2D chevron in full job color */
        float poly[8] = { tip_x, tip_y, l_x, l_y, notch_x, notch_y, r_x, r_y };
        r_fill_polygon(poly, 4, fill_col, stroke_col, 1.3f);

        /* Distance readout right outside the chevron */
        char dbuf[20];
        fmt_num(dbuf, sizeof(dbuf), (unsigned)(dist + 0.5f), "m");
        float txt_r = tip_r + 9.0f * sz_scale;
        float tx = scx + dir_x * txt_r;
        float ty = scy + dir_y * txt_r - 5.0f;
        gpu_font(9.5f * fminf(1.25f, fmaxf(0.85f, sz_scale * 0.9f)));
        r_text(tx, ty, dbuf, stroke_col, RT_CENTER | RT_OUTLINE);

        /* Optional equipped weapon icon placed cleanly outside past distance */
        if (b->fov_arrows_weapons && p->weapon[0]) {
            float ic_r = txt_r + 13.0f * sz_scale;
            float ix = scx + dir_x * ic_r;
            float iy = scy + dir_y * ic_r - 6.0f * sz_scale;
            r_weapon_icon(p->weapon, ix, iy, 24.0f * sz_scale, 12.0f * sz_scale, RT_CENTER, 0.95f);
        }
    }
}

typedef struct {
    uint64_t addr;
    int32_t  id;
    RR_V3    raw_pos;
    RR_V3    smooth_pos;
    RR_V3    vel;
    double   sample_time_ms;
    double   render_time_ms;
    uint32_t last_frame;
} VEH_SMOOTH_ENTRY;

static uint32_t s_esp_frame_seq = 1;

static RR_V3 get_smooth_vehicle_pos(const RR_PLAYER* p) {
    static VEH_SMOOTH_ENTRY slots[128];
    static int num_slots = 0;
    if (!p) return (RR_V3){0, 0, 0};

    double now = draw_now_ms();
    VEH_SMOOTH_ENTRY* slot = NULL;
    for (int i = 0; i < num_slots; ++i) {
        if (slots[i].addr == p->addr && slots[i].id == p->id) {
            slot = &slots[i];
            break;
        }
    }

    if (!slot) {
        if (num_slots < 128) {
            slot = &slots[num_slots++];
        } else {
            slot = &slots[0];
            for (int i = 1; i < 128; ++i) {
                if (slots[i].render_time_ms < slot->render_time_ms) slot = &slots[i];
            }
        }
        slot->addr = p->addr;
        slot->id = p->id;
        slot->raw_pos = p->pos;
        slot->smooth_pos = p->pos;
        slot->vel = (RR_V3){0, 0, 0};
        slot->sample_time_ms = now;
        slot->render_time_ms = now;
        slot->last_frame = s_esp_frame_seq;
        return p->pos;
    }

    /* If already computed for this exact render frame, return cached smooth position */
    if (slot->last_frame == s_esp_frame_seq) {
        return slot->smooth_pos;
    }
    slot->last_frame = s_esp_frame_seq;

    float dx = p->pos.x - slot->raw_pos.x;
    float dy = p->pos.y - slot->raw_pos.y;
    float dz = p->pos.z - slot->raw_pos.z;
    float d2 = dx * dx + dy * dy + dz * dz;

    /* Teleport or stale data (> 60m jump or > 500ms inactive): snap directly */
    if (d2 > 3600.0f || (now - slot->sample_time_ms) > 500.0) {
        slot->raw_pos = p->pos;
        slot->smooth_pos = p->pos;
        slot->vel = (RR_V3){0, 0, 0};
        slot->sample_time_ms = now;
        slot->render_time_ms = now;
        return p->pos;
    }

    /* New position sample arrived from memory reader */
    if (d2 > 0.0001f) {
        double dt_sample = (now - slot->sample_time_ms) * 0.001; /* seconds */
        if (dt_sample >= 0.003 && dt_sample <= 0.20) {
            float inv = 1.0f / (float)dt_sample;
            RR_V3 inst_vel = { dx * inv, dy * inv, dz * inv };
            float spd = hypotf(inst_vel.x, inst_vel.z);
            if (spd <= 110.0f) { /* up to 400 km/h */
                float alpha = 0.50f;
                slot->vel.x = slot->vel.x * (1.0f - alpha) + inst_vel.x * alpha;
                slot->vel.y = slot->vel.y * (1.0f - alpha) + inst_vel.y * alpha;
                slot->vel.z = slot->vel.z * (1.0f - alpha) + inst_vel.z * alpha;
            }
        }
        slot->raw_pos = p->pos;
        slot->sample_time_ms = now;
    }

    /* Advance render step */
    double dt_render = (now - slot->render_time_ms) * 0.001;
    if (dt_render < 0.0005) dt_render = 0.0005;
    if (dt_render > 0.05) dt_render = 0.05;
    slot->render_time_ms = now;

    /* Extrapolate along velocity up to 70ms */
    double age_s = (now - slot->sample_time_ms) * 0.001;
    if (age_s > 0.070) age_s = 0.070;

    RR_V3 target = {
        slot->raw_pos.x + slot->vel.x * (float)age_s,
        slot->raw_pos.y + slot->vel.y * (float)age_s * 0.4f,
        slot->raw_pos.z + slot->vel.z * (float)age_s
    };

    /* Smooth continuous exponential convergence: tau = 24ms -> ultra smooth, zero jiggle */
    float factor = 1.0f - expf(-(float)dt_render / 0.024f);
    slot->smooth_pos.x += (target.x - slot->smooth_pos.x) * factor;
    slot->smooth_pos.y += (target.y - slot->smooth_pos.y) * factor;
    slot->smooth_pos.z += (target.z - slot->smooth_pos.z) * factor;

    return slot->smooth_pos;
}

static const RR_VEHICLE_MESH* vehicle_mesh(const RR_PLAYER* p) {
    char key[RR_NAME_MAX];
    size_t length = 0;
    for (const unsigned char* c = (const unsigned char*)p->name; *c && length < sizeof(key) - 1; ++c) {
        if (isalnum(*c)) key[length++] = (char)tolower(*c);
    }
    key[length] = '\0';
    for (size_t i = 0; i < sizeof(rr_vehicle_meshes) / sizeof(rr_vehicle_meshes[0]); ++i) {
        const RR_VEHICLE_MESH* mesh = &rr_vehicle_meshes[i];
        if (strstr(key, mesh->name)) return mesh;
    }
    return NULL;
}

static void draw_vehicle_cham(const RR_PLAYER* p, const RR_CAMERA* cam, int vw, int vh) {
    const RR_VEHICLE_MESH* mesh = vehicle_mesh(p);
    if (!mesh || mesh->vertices <= 0 || mesh->faces <= 0) return;

    RR_V3 positions[RR_VEHICLE_MESH_MAX_VERTICES];
    float projected[2 * RR_VEHICLE_MESH_MAX_VERTICES];
    float pose[12];
    memcpy(pose, p->vehicle_pose, sizeof(pose));

    RR_V3 smooth_pos = get_smooth_vehicle_pos(p);
    pose[3]  += (smooth_pos.x - p->pos.x);
    pose[7]  += (smooth_pos.y - p->pos.y);
    pose[11] += (smooth_pos.z - p->pos.z);

    for (int i = 0; i < mesh->vertices; ++i) {
        const short* v = mesh->positions + 3 * i;
        float x = v[0] * 0.001f, y = v[1] * 0.001f, z = v[2] * 0.001f;
        positions[i] = (RR_V3){
            pose[0] * x + pose[1] * y + pose[2] * z + pose[3],
            pose[4] * x + pose[5] * y + pose[6] * z + pose[7],
            pose[8] * x + pose[9] * y + pose[10] * z + pose[11]
        };
    }
    game_w2s_many(cam, positions, mesh->vertices, vw, vh, projected);

    float left = INFINITY, top = INFINITY, right = -INFINITY, bottom = -INFINITY;
    for (int i = 0; i < mesh->vertices; ++i) {
        float x = projected[2 * i], y = projected[2 * i + 1];
        if (!isfinite(x) || !isfinite(y)) continue;
        left = fminf(left, x); right = fmaxf(right, x);
        top = fminf(top, y); bottom = fmaxf(bottom, y);
    }
    if (right < 0 || bottom < 0 || left > vw || top > vh || right - left < 2.0f || bottom - top < 2.0f) return;

    int is_heli = (p->is_vehicle == 2);
    int is_occupied = (p->occupants_known && p->occupants > 0);

    /* Cyberpunk Holographic Styling:
     * 1. Crystal translucent glass body
     * 2. Crisp luminous neon wireframe contour lines
     */
    RGBA body_col;
    RGBA wire_col;

    if (is_occupied) {
        /* Vibrant Gold / Flame alert when someone is in the vehicle */
        body_col = RARGB(70, 255, 165, 30);
        wire_col = RARGB(220, 255, 215, 75);
    } else if (is_heli) {
        /* Radiant Neon Amethyst for helicopters */
        body_col = RARGB(65, 160, 70, 255);
        wire_col = RARGB(220, 215, 135, 255);
    } else {
        /* Electric Ice Cyan for cars */
        body_col = RARGB(60, 0, 195, 255);
        wire_col = RARGB(220, 80, 235, 255);
    }

    /* Pass 1: Translucent glass hull */
    r_fill_triangles(projected, mesh->vertices, mesh->triangles, mesh->faces, body_col);

    /* Pass 2: Glowing holographic wireframe edges */
    for (int f = 0; f < mesh->faces; ++f) {
        int i0 = mesh->triangles[f * 3];
        int i1 = mesh->triangles[f * 3 + 1];
        int i2 = mesh->triangles[f * 3 + 2];
        if (i0 >= mesh->vertices || i1 >= mesh->vertices || i2 >= mesh->vertices) continue;

        const int pairs[3][2] = { {i0, i1}, {i1, i2}, {i2, i0} };
        for (int e = 0; e < 3; ++e) {
            int a = pairs[e][0], b = pairs[e][1];
            if (a < b) { /* Draw each edge once */
                float x0 = projected[2 * a], y0 = projected[2 * a + 1];
                float x1 = projected[2 * b], y1 = projected[2 * b + 1];
                if (isfinite(x0) && isfinite(y0) && isfinite(x1) && isfinite(y1)) {
                    if ((x0 >= -50 && x0 <= vw + 50 && y0 >= -50 && y0 <= vh + 50) ||
                        (x1 >= -50 && x1 <= vw + 50 && y1 >= -50 && y1 <= vh + 50)) {
                        r_line_c(x0, y0, x1, y1, wire_col, 1.15f);
                    }
                }
            }
        }
    }
}

static void draw_loot(const RR_PLAYER* p, const RR_CAMERA* cam, int vw, int vh) {
    static const char* const rarity_names[] = { "", "Common", "Uncommon", "Rare", "Epic", "Legendary", "Exotic" };
    static const RGBA rarity_colors[] = {
        RRGB(230, 230, 230), RRGB(230, 230, 230), RRGB(111, 232, 145), RRGB(105, 178, 255),
        RRGB(211, 155, 255), RRGB(255, 190, 92), RRGB(255, 113, 149)
    };
    float x, y;
    if (!game_w2s(cam, &p->pos, vw, vh, &x, &y)) return;
    int rarity = p->loot_rarity >= 1 && p->loot_rarity <= 6 ? p->loot_rarity : 0;
    const char* name = p->name[0] ? p->name : "Loot";
    const char* prefix = p->is_loot == 2 ? "Node: " : "";
    char label[RR_NAME_MAX + 48];
    snprintf(label, sizeof(label), "%s%s%s%s (%.0f m)", prefix, name,
             rarity ? " / " : "", rarity_names[rarity], p->dist);
    RGBA color = rarity_colors[rarity];
    if (p->is_loot == 2) r_ellipse(x, y, 4.0f, 4.0f, color, 1.5f);
    else r_fill_ellipse(x, y, 4.0f, 4.0f, color);
    gpu_font((p->dist < 40.0f) ? 12.0f : 10.5f);
    r_text(x, y + 6.0f, label, color, RT_CENTER | RT_OUTLINE);
}

static void draw_world_atmosphere(const RR_CAMERA* cam, int vw, int vh, const BR_Config* b) {
    (void)cam; (void)vw; (void)vh; (void)b;
}

static void xhair_segment(float x1, float y1, float x2, float y2, RGBA col, float thick, int outline) {
    if (outline) {
        r_line_c(x1, y1, x2, y2, (col & 0x00FFFFFFu) | (55u << 24), thick + 2.8f);
        r_line_c(x1, y1, x2, y2, RARGB(215, 6, 8, 14), thick + 1.6f);
    }
    r_line_c(x1, y1, x2, y2, col, thick);
}

static void xhair_rot_pt(float cx, float cy, float cos_a, float sin_a, float* x, float* y) {
    float dx = *x - cx;
    float dy = *y - cy;
    *x = cx + dx * cos_a - dy * sin_a;
    *y = cy + dx * sin_a + dy * cos_a;
}

static void xhair_seg_rot(float cx, float cy, float cos_a, float sin_a,
                          float x1, float y1, float x2, float y2,
                          RGBA col, float thick, int outline) {
    xhair_rot_pt(cx, cy, cos_a, sin_a, &x1, &y1);
    xhair_rot_pt(cx, cy, cos_a, sin_a, &x2, &y2);
    xhair_segment(x1, y1, x2, y2, col, thick, outline);
}

static float xhair_spin_angle(int enabled, int speed_dps) {
    static LARGE_INTEGER s_freq = {0}, s_prev = {0};
    static double s_rad = 0.0;
    if (!enabled) {
        s_prev.QuadPart = 0;
        return 0.0f;
    }
    if (!s_freq.QuadPart) QueryPerformanceFrequency(&s_freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (s_prev.QuadPart > 0 && s_freq.QuadPart > 0) {
        double dt = (double)(now.QuadPart - s_prev.QuadPart) / (double)s_freq.QuadPart;
        if (dt > 0.0 && dt < 0.25) {
            const double kDegToRad = 0.017453292519943295;
            const double kTwoPi = 6.283185307179586;
            double dps = (speed_dps >= 45 && speed_dps <= 720) ? (double)speed_dps : 320.0;
            /* Positive angle advances screen points clockwise (+x right, +y down). */
            s_rad = fmod(s_rad + dt * dps * kDegToRad, kTwoPi);
            if (s_rad < 0.0) s_rad += kTwoPi;
        }
    }
    s_prev = now;
    return (float)s_rad;
}

static void draw_custom_crosshair(int vw, int vh, const BR_Config* b) {
    if (!b->crosshair_on) return;
    float cx = (float)vw * 0.5f;
    float cy = (float)vh * 0.5f;
    float sz = (float)(b->crosshair_size >= 4 ? (b->crosshair_size <= 60 ? b->crosshair_size : 60) : 14);
    float th = (float)(b->crosshair_thick >= 1 ? (b->crosshair_thick <= 5 ? b->crosshair_thick : 5) : 2);
    float gap = (float)(b->crosshair_gap >= 0 ? (b->crosshair_gap <= 20 ? b->crosshair_gap : 20) : 4);
    int outl = b->crosshair_outline != 0;
    float ang = xhair_spin_angle(b->crosshair_spin != 0, b->crosshair_spin_speed);
    float cos_a = cosf(ang), sin_a = sinf(ang);
    RGBA col = slot_color(12);

    switch (b->crosshair_style) {
    case 0: {
        /* Style 0: Hexagram / Star of David (razor-sharp mitered equilateral triangles) */
        const float kCos30 = 0.8660254f;
        /* Upward equilateral triangle */
        float a0x = cx,               a0y = cy - sz;
        float a1x = cx + sz * kCos30, a1y = cy + sz * 0.5f;
        float a2x = cx - sz * kCos30, a2y = cy + sz * 0.5f;
        /* Downward equilateral triangle */
        float b0x = cx,               b0y = cy + sz;
        float b1x = cx + sz * kCos30, b1y = cy - sz * 0.5f;
        float b2x = cx - sz * kCos30, b2y = cy - sz * 0.5f;

        if (ang != 0.0f) {
            xhair_rot_pt(cx, cy, cos_a, sin_a, &a0x, &a0y);
            xhair_rot_pt(cx, cy, cos_a, sin_a, &a1x, &a1y);
            xhair_rot_pt(cx, cy, cos_a, sin_a, &a2x, &a2y);
            xhair_rot_pt(cx, cy, cos_a, sin_a, &b0x, &b0y);
            xhair_rot_pt(cx, cy, cos_a, sin_a, &b1x, &b1y);
            xhair_rot_pt(cx, cy, cos_a, sin_a, &b2x, &b2y);
        }

        if (outl) {
            RGBA glow = (col & 0x00FFFFFFu) | (60u << 24);
            r_closed_triangle(a0x, a0y, a1x, a1y, a2x, a2y, glow, th + 2.8f);
            r_closed_triangle(b0x, b0y, b1x, b1y, b2x, b2y, glow, th + 2.8f);

            RGBA halo = RARGB(215, 6, 8, 14);
            r_closed_triangle(a0x, a0y, a1x, a1y, a2x, a2y, halo, th + 1.6f);
            r_closed_triangle(b0x, b0y, b1x, b1y, b2x, b2y, halo, th + 1.6f);
        }
        r_closed_triangle(a0x, a0y, a1x, a1y, a2x, a2y, col, th);
        r_closed_triangle(b0x, b0y, b1x, b1y, b2x, b2y, col, th);
        break;
    }
    case 1: /* Style 1: Classic Crosshair with Gap */
        xhair_seg_rot(cx, cy, cos_a, sin_a, cx - gap - sz, cy, cx - gap, cy, col, th, outl);
        xhair_seg_rot(cx, cy, cos_a, sin_a, cx + gap, cy, cx + gap + sz, cy, col, th, outl);
        xhair_seg_rot(cx, cy, cos_a, sin_a, cx, cy - gap - sz, cx, cy - gap, col, th, outl);
        xhair_seg_rot(cx, cy, cos_a, sin_a, cx, cy + gap, cx, cy + gap + sz, col, th, outl);
        break;
    case 2: /* Style 2: Pro T-Crosshair */
        xhair_seg_rot(cx, cy, cos_a, sin_a, cx - gap - sz, cy, cx - gap, cy, col, th, outl);
        xhair_seg_rot(cx, cy, cos_a, sin_a, cx + gap, cy, cx + gap + sz, cy, col, th, outl);
        xhair_seg_rot(cx, cy, cos_a, sin_a, cx, cy + gap, cx, cy + gap + sz, col, th, outl);
        break;
    case 3: /* Style 3: Circle + Center Dot */
        if (outl) {
            r_ellipse(cx, cy, sz, sz, (col & 0x00FFFFFFu) | (55u << 24), th + 2.6f);
            r_ellipse(cx, cy, sz, sz, RARGB(215, 6, 8, 14), th + 1.5f);
        }
        r_ellipse(cx, cy, sz, sz, col, th);
        if (outl) r_fill_ellipse(cx, cy, th + 1.2f, th + 1.2f, RARGB(215, 6, 8, 14));
        r_fill_ellipse(cx, cy, th + 0.3f, th + 0.3f, col);
        break;
    case 4: /* Style 4: Precision Center Dot */
        if (outl) {
            r_fill_ellipse(cx, cy, th + 3.2f, th + 3.2f, (col & 0x00FFFFFFu) | (60u << 24));
            r_fill_ellipse(cx, cy, th + 2.0f, th + 2.0f, RARGB(225, 6, 8, 14));
        }
        r_fill_ellipse(cx, cy, th + 0.8f, th + 0.8f, col);
        break;
    case 5: /* Style 5: Tactical Diamond */
        xhair_seg_rot(cx, cy, cos_a, sin_a, cx, cy - sz, cx + sz, cy, col, th, outl);
        xhair_seg_rot(cx, cy, cos_a, sin_a, cx + sz, cy, cx, cy + sz, col, th, outl);
        xhair_seg_rot(cx, cy, cos_a, sin_a, cx, cy + sz, cx - sz, cy, col, th, outl);
        xhair_seg_rot(cx, cy, cos_a, sin_a, cx - sz, cy, cx, cy - sz, col, th, outl);
        if (outl) r_fill_ellipse(cx, cy, 2.2f, 2.2f, RARGB(215, 6, 8, 14));
        r_fill_ellipse(cx, cy, 1.4f, 1.4f, col);
        break;
    }
}

static float clamp01f(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

static RGBA health_bar_color(const BR_Config* b, float frac, int dead) {
    const unsigned char* uc = b->color[10].rgb;
    RGBA c;
    if (!(uc[0] == 255 && uc[1] == 255 && uc[2] == 255)) {
        c = RRGB(uc[0], uc[1], uc[2]);
    } else if (frac >= 0.65f) {
        float t = clamp01f((frac - 0.65f) / 0.35f);
        int r = (int)(245.0f + (76.0f - 245.0f) * t);
        int g = (int)(205.0f + (235.0f - 205.0f) * t);
        int bl = (int)(52.0f + (130.0f - 52.0f) * t);
        c = RRGB(r, g, bl);
    } else if (frac >= 0.30f) {
        float t = clamp01f((frac - 0.30f) / 0.35f);
        int r = (int)(255.0f + (245.0f - 255.0f) * t);
        int g = (int)(132.0f + (205.0f - 132.0f) * t);
        int bl = (int)(48.0f + (52.0f - 48.0f) * t);
        c = RRGB(r, g, bl);
    } else {
        float t = clamp01f(frac / 0.30f);
        int r = 255;
        int g = (int)(54.0f + (132.0f - 54.0f) * t);
        int bl = (int)(74.0f + (48.0f - 74.0f) * t);
        c = RRGB(r, g, bl);
    }
    if (dead) {
        int a = 255 * 60 / 100;
        c = (c & 0x00FFFFFFu) | ((uint32_t)a << 24);
    }
    return c;
}

typedef struct {
    int zone;
    int ord;
    int id;
    float font_sz;
    RGBA col;
    char text[RR_NAME_MAX + 16];
} ESP_TAG;

static void draw_player_healthbar(const BR_Config* b, const RR_PLAYER* p,
                                  float bx, float by, float bw, float bh, float line_w,
                                  float* pad_top, float* pad_bot, float* pad_left, float* pad_right) {
    if (!b->show_healthbar || bh < 10.0f) return;
    /* Do not draw a fabricated bar when live HP cannot be read. */
    if (p->health < 0 && !p->dead) return;
    int max_hp = (p->max_health > 0) ? p->max_health : ((p->health > 100) ? p->health : 100);
    float hp_frac = p->dead ? 0.0f : clamp01f((float)p->health / (float)max_hp);
    RGBA hp_col = health_bar_color(b, hp_frac, p->dead);
    float bar_t = (line_w >= 3.0f) ? 3.5f : 2.5f;
    float gap = 5.0f;
    int side = b->esp_pos_hpbar;
    if (side == 0 || side == 1) {
        float bw_bar = (bw < 16.0f) ? 16.0f : bw;
        float bx_bar = bx + bw * 0.5f - bw_bar * 0.5f;
        float bar_y = (side == 0) ? (by - gap - bar_t) : (by + bh + gap);
        r_fill(bx_bar - 1.0f, bar_y - 1.0f, bw_bar + 2.0f, bar_t + 2.0f, RARGB(205, 6, 8, 12));
        r_fill(bx_bar, bar_y, bw_bar, bar_t, RARGB(175, 28, 30, 38));
        if (hp_frac > 0.0f) {
            float fw = bw_bar * hp_frac;
            if (fw < 2.0f) fw = 2.0f;
            r_fill(bx_bar, bar_y, fw, bar_t, hp_col);
        }
        if (side == 0) *pad_top += bar_t + gap + 3.0f;
        else *pad_bot += bar_t + gap + 3.0f;
    } else {
        float bar_x = (side == 3) ? (bx + bw + gap) : (bx - gap - bar_t);
        r_fill(bar_x - 1.0f, by - 1.0f, bar_t + 2.0f, bh + 2.0f, RARGB(205, 6, 8, 12));
        r_fill(bar_x, by, bar_t, bh, RARGB(175, 28, 30, 38));
        if (hp_frac > 0.0f) {
            float fh = bh * hp_frac;
            if (fh < 2.0f) fh = 2.0f;
            r_fill(bar_x, by + (bh - fh), bar_t, fh, hp_col);
        }
        if (side == 3) *pad_right += bar_t + gap + 3.0f;
        else *pad_left += bar_t + gap + 3.0f;
    }
}

void draw_esp(const RR_PLAYER* arr, int n, const RR_CAMERA* cam, int vw, int vh) {
    ++s_esp_frame_seq;
    BR_Config* b = br_get();
    b->telem_cham_n=0;
    if (!b->enabled) return;
    /* The screen-space FOV circle does not depend on a player or camera. */
    if (!arr || !cam || !cam->valid || n < 0) n = 0;

    float line_w = (float)(b->line_w < 1 ? 1 : (b->line_w > 4 ? 4 : b->line_w));
    if (vw < 16 || vh < 16) return;
    if (n>RR_MAX_PLAYERS) n=RR_MAX_PLAYERS;

    int in_game = 0;
    for (int i = 0; i < n; ++i) {
        if (arr[i].valid && !arr[i].is_loot && !arr[i].is_vehicle) {
            in_game = 1;
            break;
        }
    }
    if (!in_game || !cam || !cam->valid) {
        b->telem_targets = 0;
        if (b->aa_on && b->aa_mode == 0 && b->aa_show_fov) {
            int r = b->aa_fov_px;
            if (r < 10) r = 10;
            if (r > 1200) r = 1200;
            r_ellipse((float)vw * 0.5f, (float)vh * 0.5f, (float)r, (float)r, slot_color(14), 1.0f);
        }
        if (b->crosshair_on) draw_custom_crosshair(vw, vh, b);
        if (b->show_fps) {
            static DWORD fps_t0 = 0; static int fps_frames = 0; static int fps_val = 60;
            DWORD now = GetTickCount(); if (!fps_t0) fps_t0 = now;
            ++fps_frames;
            if (now - fps_t0 >= 500) { fps_val = (int)((fps_frames * 1000u) / (now - fps_t0)); fps_frames = 0; fps_t0 = now; }
            char fbuf[64];
            snprintf(fbuf, sizeof(fbuf), "SUPPLY  |  %d FPS%s", fps_val, b->fps_boost_on ? " (BOOST)" : "");
            gpu_font(11.0f);
            float tw = r_text_width(fbuf) + 20.0f, px = (float)vw - tw - 16.0f;
            r_fill(px, 14.0f, tw, 20.0f, RARGB(195, 11, 15, 25));
            r_line_c(px, 14.0f, px + tw, 14.0f, RARGB(210, 129, 140, 248), 1.5f);
            r_text(px + tw * 0.5f, 17.5f, fbuf, RRGB(226, 232, 240), RT_CENTER);
        }
        return;
    }

    draw_world_atmosphere(cam, vw, vh, b);

    if ((b->cham_on || b->vehicle_chams) && n>0) {
        /* Always put vehicles behind player chams, regardless of roster order. */
        if (b->vehicle_chams) for (int i=0;i<n;++i) {
            const RR_PLAYER* p=&arr[i];
            if (!p->valid || !p->is_vehicle || !p->vehicle_cham_valid ||
                (b->max_distance>0 && p->dist>(float)b->max_distance/100.0f)) continue;
            draw_vehicle_cham(p, cam, vw, vh);
        }
        gpu_mesh_flush();
        for (int i=0;i<n;++i) {
            const RR_PLAYER* p=&arr[i];
            if (!p->valid || (p->local && !b->show_self) || p->is_loot ||
                (b->max_distance>0 && p->dist>(float)b->max_distance/100.0f)) continue;
            if (p->is_vehicle) continue;
            if (!b->cham_on || !p->cham_valid) continue;
            if (!rr_relationship_allowed(p->relationships, b->show_clan, b->show_police)) continue;
            /* Robust forward-plane culling: only cull if target is behind camera plane.
             * Prevents disappearing/flickering at close quarters when head or feet exceed screen boundaries. */
            float c_dx = p->pos.x - cam->pos.x;
            float c_dy = (p->pos.y + 0.9f) - cam->pos.y;
            float c_dz = p->pos.z - cam->pos.z;
            if (c_dx * cam->fwd.x + c_dy * cam->fwd.y + c_dz * cam->fwd.z <= 0.15f) continue;
            if (mesh_highlight(p,cam,vw,vh,player_color(p))) {
                ++b->telem_cham_n;
            }
        }
        gpu_mesh_flush();
    }

    if (b->show_self) {
        const RR_PLAYER* self = NULL;
        for (int i = 0; i < n; ++i) if (arr[i].valid && arr[i].local) { self = &arr[i]; break; }
        gpu_font(11.0f);
        r_text(12.0f, 12.0f, !self ? "SELF: unavailable" :
               self->hidden_in_object ? "SELF: hiding object detected" : "SELF: no hiding object detected",
               RRGB(227, 215, 252), RT_LEFT | RT_OUTLINE);
    }
    int drawn = 0;
    for (int i = 0; i < n; i++) {
        /* Apply the player drawing budget while walking the mixed snapshot. */
        if (drawn >= RR_MAX_PLAYERS) continue;
        const RR_PLAYER* p = &arr[i];
        if (!p->valid || (p->local && !b->show_self)) continue;
        if (!rr_relationship_allowed(p->relationships, b->show_clan, b->show_police)) continue;
        /* Menu settings are stored in centimetres; positions use metres. */
        if (b->max_distance > 0 && p->dist > (float)b->max_distance / 100.0f) continue;

        if (p->is_loot) {
            int visible = (p->is_loot == 1 && b->show_loot) ||
                          (p->is_loot == 2 && b->show_loot_nodes) ||
                          world_marker_visible(p, b);
            if (visible && (p->is_loot > 2 || br_loot_rarity_visible(b, p->loot_rarity)))
                draw_loot(p, cam, vw, vh);
            continue;
        }
        if (p->is_vehicle) {
            if (b->show_vehicle_markers) {
                float x, y;
                RR_V3 vpos = get_smooth_vehicle_pos(p);
                if (game_w2s(cam, &vpos, vw, vh, &x, &y)) {
                    char label[RR_NAME_MAX + 32];
                    const char* name = p->name[0] ? p->name : (p->is_vehicle == 2 ? "Helicopter" : "Car");
                    if (b->show_vehicle_occupants && p->occupants_known)
                        snprintf(label, sizeof label, "%s [%d] (%.0f m)", name, p->occupants, p->dist);
                    else snprintf(label, sizeof label, "%s (%.0f m)", name, p->dist);

                    int is_heli = (p->is_vehicle == 2);
                    int is_occ = (p->occupants_known && p->occupants > 0);
                    RGBA dot_col = is_occ ? RRGB(255, 185, 50) : (is_heli ? RRGB(205, 135, 255) : RRGB(60, 220, 255));

                    /* Crisp futuristic vehicle marker */
                    r_fill_ellipse(x, y, 4.2f, 4.2f, RARGB(220, 10, 14, 24));
                    r_fill_ellipse(x, y, 3.0f, 3.0f, dot_col);
                    r_fill_ellipse(x, y, 1.2f, 1.2f, RRGB(255, 255, 255));

                    gpu_font((p->dist < 50.0f) ? 12.0f : 10.5f);
                    r_text(x, y + 6.0f, label, dot_col, RT_CENTER | RT_OUTLINE);
                }
            }
            continue;
        }

        RR_PLAYER visual;
        if (p->cham_valid && p->cham_rig && p->cham_sample_at && (!p->inveh || p->full_rig)) {
            const CHAM_VISUAL_POSE* pose = cham_visual_pose(p);
            visual = *p;
            visual.pos = pose->anchors[0];
            visual.head = pose->anchors[1];
            memcpy(visual.bone, &pose->anchors[2], sizeof(visual.bone));
            p = &visual;
        } else {
            const FALLBACK_VISUAL_POSE* fpose = fallback_visual_pose(p);
            visual = *p;
            visual.pos = fpose->pos;
            visual.head = fpose->head;
            if (fpose->nbones > 0) memcpy(visual.bone, fpose->bone, (size_t)fpose->nbones * sizeof(float[3]));
            p = &visual;
        }

        float fx = NAN, fy = NAN, hx = NAN, hy = NAN;
        /* Without a usable rig, estimate a seated body at 1.25 m. */
        RR_V3 top = p->head;
        if (p->full_rig && !isfinite(p->bone[RR_RIG_M_HEAD_2_JNT][0]) && isfinite(p->bone[RR_RIG_M_HEAD_1_JNT][1])) {
            top.x = p->bone[RR_RIG_M_HEAD_1_JNT][0];
            top.y = p->bone[RR_RIG_M_HEAD_1_JNT][1] + 0.24f;
            top.z = p->bone[RR_RIG_M_HEAD_1_JNT][2];
        }
        /* Use the resolved head joint for seated players when available; the
         * fixed-height fallback can place the marker above the vehicle roof.
         */
        if (p->inveh && !p->mesh_bones) { top.x = p->pos.x; top.y = p->pos.y + 1.25f; top.z = p->pos.z; }
        if (!project_segment_clipped(cam, p->pos, top, vw, vh, &fx, &fy, &hx, &hy)) continue;

        float bh = fabsf(fy - hy);
        if (bh < 4.0f) bh = 4.0f;
        if (p->inveh && bh > 420.0f) bh = 420.0f;
        float aspect = p->inveh ? (p->mesh_bones ? 0.62f : 0.85f) : 0.52f;
        float lean = fabsf(hx - fx);
        if (p->inveh && lean > bh * 0.45f) lean = bh * 0.45f;
        float bw = bh * aspect + lean;
        if (bh > (float)vh * 4.0f || bw > (float)vw * 4.0f) continue;
        float bx = (fx + hx) * 0.5f - bw * 0.5f;
        float by = fminf(hy, fy);
        if (bx + bw < -96.0f || bx > (float)vw + 96.0f || by + bh < -96.0f || by > (float)vh + 96.0f) continue;

        RGBA col = player_color(p);
        RGBA skel_col = skeleton_color(p);
        if (p->dead) {
            /* dead: dim, but still visible */
            int a = 255 * 60 / 100;
            col = (col & 0x00FFFFFFu) | ((uint32_t)a << 24);
            skel_col = (skel_col & 0x00FFFFFFu) | ((uint32_t)a << 24);
        }


        int outline = b->esp_outline ? 1 : 0;
        if (b->show_box || p->hidden_in_object) {
            corner_box_outlined(bx, by, bw, bh, col, line_w, outline);
        }
        float pad_top = 3.0f, pad_bot = 3.0f, pad_left = 4.0f, pad_right = 4.0f;
        draw_player_healthbar(b, p, bx, by, bw, bh, line_w, &pad_top, &pad_bot, &pad_left, &pad_right);
        float skel_w = skeleton_stroke(b);
        if (b->show_head) {
            RR_V3 hpos = { top.x, top.y - 0.11f, top.z };
            if (p->full_rig && p->nbones == RR_CHAM_BONES && isfinite(p->bone[RR_RIG_M_HEAD_1_JNT][0])) {
                if (isfinite(p->bone[RR_RIG_M_HEAD_2_JNT][0])) {
                    hpos.x = 0.5f * (p->bone[RR_RIG_M_HEAD_1_JNT][0] + p->bone[RR_RIG_M_HEAD_2_JNT][0]);
                    hpos.y = 0.5f * (p->bone[RR_RIG_M_HEAD_1_JNT][1] + p->bone[RR_RIG_M_HEAD_2_JNT][1]);
                    hpos.z = 0.5f * (p->bone[RR_RIG_M_HEAD_1_JNT][2] + p->bone[RR_RIG_M_HEAD_2_JNT][2]);
                } else {
                    hpos.x = p->bone[RR_RIG_M_HEAD_1_JNT][0];
                    hpos.y = p->bone[RR_RIG_M_HEAD_1_JNT][1] + 0.09f;
                    hpos.z = p->bone[RR_RIG_M_HEAD_1_JNT][2];
                }
            }
            float hdx = hx, hdy = hy;
            if (game_w2s(cam, &hpos, vw, vh, &hdx, &hdy) && isfinite(hdx) && isfinite(hdy)) {
                float r = bw * 0.105f;
                RR_V3 hcrown = { hpos.x, hpos.y + 0.11f, hpos.z };
                float cdx = hdx, cdy = hdy;
                if (game_w2s(cam, &hcrown, vw, vh, &cdx, &cdy) && isfinite(cdy)) {
                    float pr = fabsf(cdy - hdy);
                    if (pr > 0.5f) r = pr;
                }
                if (r < 2.5f) r = 2.5f;
                if (r > 16.0f) r = 16.0f;
                float head_w = skel_w < 1.4f ? skel_w : 1.4f;
                if (outline)
                    r_ellipse(hdx, hdy, r, r, outline_of(skel_col), head_w + RR_OUTLINE_PAD);
                r_ellipse(hdx, hdy, r, r, skel_col, head_w);
            }
        }
        if (b->show_skeleton && (!p->inveh || p->full_rig || p->mesh_bones) && !p->hidden_in_object &&
            (b->skel_distance <= 0 || p->dist <= (float)b->skel_distance / 100.0f)) {
            if (p->full_rig && p->nbones == RR_CHAM_BONES) {
                draw_full_skeleton(p, cam, vw, vh, skel_col, skel_w, outline);
            } else {
                draw_humanoid_fallback(p, cam, vw, vh, bx, by, bw, bh, fx, hx, skel_col, skel_w, outline);
            }
        }
        int near_player = (p->dist < 160.0f);
        int txt_flags = (b->fps_boost_on && b->fps_boost_level >= 2 && p->dist > 75.0f)
                            ? RT_CENTER
                            : (RT_CENTER | RT_OUTLINE);

        /* Resolve player name and job/role completely independently, with zero pill/border. */
        const char* job_lbl = "CIVILIAN";
        RGBA job_col = RR_COL_CIVILIAN;
        if (p->relationships == (RR_REL_CLAN | RR_REL_POLICE)) {
            job_lbl = "CLAN·COP";
            job_col = RRGB(218, 132, 255);
        } else if (p->relationships & RR_REL_CLAN) {
            job_lbl = "CLAN";
            job_col = RRGB(218, 132, 255);
        } else if ((p->relationships & RR_REL_POLICE) || has_substr_ci(p->role, "cop") || has_substr_ci(p->role, "police")) {
            job_lbl = "COP";
            job_col = RR_COL_POLICE;
        } else if (has_substr_ci(p->role, "robber")) {
            job_lbl = "ROBBER";
            job_col = RR_COL_ROBBER;
        }

        RGBA fcol = 0;
        int is_fr = (!p->local && !p->is_loot && !p->is_vehicle) ? friend_style(p, &fcol) : 0;
        char name_lbl[RR_NAME_MAX + 16];
        if (p->local) fmt_copy(name_lbl, sizeof(name_lbl), "YOU", 0);
        else if (is_fr && p->name[0]) snprintf(name_lbl, sizeof(name_lbl), "[Friend] %s", p->name);
        else if (is_fr) fmt_copy(name_lbl, sizeof(name_lbl), "[Friend]", 0);
        else if (p->name[0]) fmt_copy(name_lbl, sizeof(name_lbl), p->name, 0);
        else name_lbl[0] = 0;

        int custom_name_col = !(b->color[6].rgb[0] == 255 && b->color[6].rgb[1] == 255 && b->color[6].rgb[2] == 255);
        int custom_role_col = !(b->color[15].rgb[0] == 255 && b->color[15].rgb[1] == 255 && b->color[15].rgb[2] == 255);
        RGBA name_col = (is_fr && fcol) ? fcol : (custom_name_col ? slot_color(6) : job_col);
        RGBA role_col = (is_fr && fcol) ? fcol : (custom_role_col ? slot_color(15) : job_col);

        int outline_flag = (txt_flags & RT_OUTLINE);
        int near_role_vis = near_player || !(b->show_name && name_lbl[0]);
        ESP_TAG tags[8];
        int ntags = 0;

        if (b->show_name && name_lbl[0]) {
            ESP_TAG* t = &tags[ntags++];
            t->zone = b->esp_pos_name; t->ord = b->esp_ord_name; t->id = 0;
            t->font_sz = near_player ? 12.5f : 11.5f; t->col = name_col;
            fmt_copy(t->text, sizeof(t->text), name_lbl, 0);
        }
        if (b->show_role && near_role_vis) {
            ESP_TAG* t = &tags[ntags++];
            t->zone = b->esp_pos_role; t->ord = b->esp_ord_role; t->id = 1;
            t->font_sz = 11.5f; t->col = role_col;
            fmt_copy(t->text, sizeof(t->text), job_lbl, 0);
        }
        if (b->show_distance) {
            ESP_TAG* t = &tags[ntags++];
            t->zone = b->esp_pos_dist; t->ord = b->esp_ord_dist; t->id = 2;
            t->font_sz = 12.0f; t->col = slot_color(8);
            fmt_num(t->text, sizeof(t->text), (unsigned)(p->dist + 0.5f), " m");
        }
        if (b->show_weapon_icon && p->weapon[0] && ntags < 8) {
            ESP_TAG* t = &tags[ntags++];
            t->zone = b->esp_pos_weap; t->ord = b->esp_ord_weap; t->id = 3;
            t->font_sz = 22.0f; t->col = slot_color(7);
            fmt_copy(t->text, sizeof(t->text), p->weapon, 0);
        }
        if (b->show_weapon && p->weapon[0] && ntags < 8) {
            ESP_TAG* t = &tags[ntags++];
            t->zone = b->esp_pos_weap; t->ord = b->esp_ord_weap; t->id = 3;
            t->font_sz = 11.0f; t->col = slot_color(7);
            const char* pretty = r_weapon_display_name(p->weapon);
            if (pretty && pretty[0]) {
                fmt_copy(t->text, sizeof(t->text), pretty, 0);
            } else {
                size_t k = 0;
                for (const char* s = p->weapon; *s && k < sizeof(t->text) - 1; s++) {
                    if (*s == '_') break;
                    t->text[k++] = (char)toupper((unsigned char)*s);
                }
                t->text[k] = 0;
            }
        }
        if (b->show_health && (p->health >= 0 || p->dead)) {
            int max_hp = (p->max_health > 0) ? p->max_health : ((p->health > 100) ? p->health : 100);
            float hfrac = p->dead ? 0.0f : clamp01f((float)p->health / (float)max_hp);
            ESP_TAG* t = &tags[ntags++];
            t->zone = b->esp_pos_hp; t->ord = b->esp_ord_hp; t->id = 4;
            t->font_sz = 11.0f; t->col = health_bar_color(b, hfrac, p->dead);
            snprintf(t->text, sizeof(t->text), "HP: %d", p->dead ? 0 : p->health);
        }
        if (b->show_armor && p->armor == 1) {
            ESP_TAG* t = &tags[ntags++];
            t->zone = b->esp_pos_armor; t->ord = b->esp_ord_armor; t->id = 5;
            t->font_sz = 10.5f; t->col = slot_color(9);
            fmt_copy(t->text, sizeof(t->text), "ARMOR", 0);
        }
        if (b->show_crouch && p->crouch == 1) {
            ESP_TAG* t = &tags[ntags++];
            t->zone = b->esp_pos_crouch; t->ord = b->esp_ord_crouch; t->id = 6;
            t->font_sz = 10.5f; t->col = (is_fr && fcol) ? fcol : name_col;
            fmt_copy(t->text, sizeof(t->text), "CROUCHING", 0);
        }

        for (int a = 0; a < ntags - 1; ++a) {
            for (int c = a + 1; c < ntags; ++c) {
                if (tags[c].zone < tags[a].zone ||
                    (tags[c].zone == tags[a].zone &&
                     (tags[c].ord < tags[a].ord || (tags[c].ord == tags[a].ord && tags[c].id < tags[a].id)))) {
                    ESP_TAG tmp = tags[a]; tags[a] = tags[c]; tags[c] = tmp;
                }
            }
        }

        float box_cx = bx + bw * 0.5f;
        float top_h = 0.0f;
        for (int k = 0; k < ntags; ++k) if (tags[k].zone == 0) top_h += tags[k].font_sz + 3.0f;
        float y_top = by - pad_top - top_h;
        float y_bot = by + bh + pad_bot;
        float y_left = by;
        float y_right = by;

        for (int k = 0; k < ntags; ++k) {
            const ESP_TAG* t = &tags[k];
            if (t->id == 3 && t->font_sz >= 20.0f) {
                float iw = 44.0f, ih = 22.0f;
                int drawn_ic = 0;
                if (t->zone == 0) {
                    drawn_ic = r_weapon_icon(t->text, box_cx, y_top, iw, ih, RT_CENTER, 1.0f);
                    if (drawn_ic) y_top += ih + 3.0f;
                } else if (t->zone == 1) {
                    drawn_ic = r_weapon_icon(t->text, box_cx, y_bot, iw, ih, RT_CENTER, 1.0f);
                    if (drawn_ic) y_bot += ih + 3.0f;
                } else if (t->zone == 2) {
                    drawn_ic = r_weapon_icon(t->text, bx - pad_left, y_left, iw, ih, RT_RIGHT, 1.0f);
                    if (drawn_ic) y_left += ih + 3.0f;
                } else {
                    drawn_ic = r_weapon_icon(t->text, bx + bw + pad_right, y_right, iw, ih, RT_LEFT, 1.0f);
                    if (drawn_ic) y_right += ih + 3.0f;
                }
                continue;
            }
            gpu_font(t->font_sz);
            if (t->zone == 0) {
                r_text(box_cx, y_top, t->text, t->col, RT_CENTER | outline_flag);
                y_top += t->font_sz + 3.0f;
            } else if (t->zone == 1) {
                r_text(box_cx, y_bot, t->text, t->col, RT_CENTER | outline_flag);
                y_bot += t->font_sz + 3.0f;
            } else if (t->zone == 2) {
                r_text(bx - pad_left, y_left, t->text, t->col, RT_RIGHT | outline_flag);
                y_left += t->font_sz + 3.0f;
            } else {
                r_text(bx + bw + pad_right, y_right, t->text, t->col, RT_LEFT | outline_flag);
                y_right += t->font_sz + 3.0f;
            }
        }

        float alert_y = by - pad_top - top_h - 14.0f;
        if (p->hidden_in_object) {
            gpu_font(11.5f);
            r_text(box_cx, alert_y, p->hidden_in_object == 2 ? "POSSIBLY HIDING" : "HIDING", col, txt_flags);
            alert_y -= 14.0f;
        }
        if (p->inveh) {
            char vbuf[32];
            if (p->veh[0]) fmt_copy(vbuf, sizeof(vbuf), "IN ", p->veh);
            else fmt_copy(vbuf, sizeof(vbuf), "IN VEHICLE", 0);
            gpu_font(11.5f);
            r_text(box_cx, alert_y, vbuf, RRGB(255, 214, 110), txt_flags);
            alert_y -= 14.0f;
        }
        if (p->dead) {
            gpu_font(11.5f);
            r_text(box_cx, by + bh * 0.5f, "DOWN", slot_color(5), txt_flags);
        }
        drawn++;
    }

    /* Aim-assist FOV circle: same circle that defines the capture zone (hidden in Camlock mode). */
    if (b->aa_on && b->aa_mode == 0 && b->aa_show_fov) {
        int r = b->aa_fov_px;
        if (r < 10) r = 10;
        if (r > 1200) r = 1200;
        r_ellipse((float)vw * 0.5f, (float)vh * 0.5f, (float)r, (float)r,
                  slot_color(14), 1.0f);
    }
    if (b->crosshair_on) draw_custom_crosshair(vw, vh, b);
    if (b->fov_arrows_on) draw_fov_arrows(arr, n, cam, vw, vh, b);
    if (b->radar_on) draw_radar(arr, n, cam, vw, vh, b);

    if (b->show_fps) {
        static DWORD fps_t0 = 0;
        static int fps_frames = 0;
        static int fps_val = 144;
        DWORD now = GetTickCount();
        if (!fps_t0) fps_t0 = now;
        ++fps_frames;
        if (now - fps_t0 >= 500) {
            fps_val = (int)((fps_frames * 1000u) / (now - fps_t0));
            fps_frames = 0;
            fps_t0 = now;
        }
        char fbuf[64];
        snprintf(fbuf, sizeof(fbuf), "SUPPLY  |  %d FPS%s", fps_val, b->fps_boost_on ? " (BOOST)" : "");
        gpu_font(11.0f);
        float tw = r_text_width(fbuf) + 20.0f;
        float px = (float)vw - tw - 16.0f;
        r_fill(px, 14.0f, tw, 20.0f, RARGB(195, 11, 15, 25));
        r_line_c(px, 14.0f, px + tw, 14.0f, RARGB(210, 129, 140, 248), 1.5f);
        r_text(px + tw * 0.5f, 17.5f, fbuf, RRGB(226, 232, 240), RT_CENTER);
    }

    b->telem_targets = drawn;
}












