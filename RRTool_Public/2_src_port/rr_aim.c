/* rr_aim.c - Select target points and convert angular error to mouse counts.
 * Selection uses snapshot data; the caller decides whether to send input.
 * The control law works in yaw/pitch, learns its own counts-per-radian from
 * the camera it is steering, and leads with a tracked bearing rate.
 */
#include "rr_aim.h"
#include "rr_cham_anchors.h"
#include "rr_body_joints.h"
#include "menu_bridge.h"
#include <math.h>
#include <stdint.h>

#define RR_AIM_PI 3.14159265358979f

float rr_aim_angle_delta(float a, float b) {
    float d = a - b;
    if (!isfinite(d)) return 0.0f;
    while (d > RR_AIM_PI)  d -= 2.0f * RR_AIM_PI;
    while (d < -RR_AIM_PI) d += 2.0f * RR_AIM_PI;
    return d;
}

/* Bearing of a direction vector in the world frame: yaw about the up axis,
 * pitch from the horizontal plane. Independent of camera roll, which is why
 * the rate term and the calibration both use it. */
static int aim_bearing(float dx, float dy, float dz, float* yaw, float* pitch) {
    float horiz = sqrtf(dx * dx + dz * dz);
    float len = sqrtf(dx * dx + dy * dy + dz * dz);
    if (!isfinite(len) || len < 1e-5f) return 0;
    if (yaw)   *yaw = atan2f(dx, dz);
    if (pitch) *pitch = atan2f(dy, horiz > 1e-5f ? horiz : 1e-5f);
    return 1;
}

int rr_aim_camera_angles(const RR_CAMERA* camera, float* yaw, float* pitch) {
    RR_V3 fwd;
    if (!game_camera_basis(camera, &fwd, NULL, NULL)) return 0;
    return aim_bearing(fwd.x, fwd.y, fwd.z, yaw, pitch);
}

/* The error the controller needs is not the one on screen: the mouse is a
 * yaw/pitch actuator in the WORLD frame, so the quantity to regulate is the
 * difference between the target's world bearing and the camera's world
 * bearing. Expressed that way the two axes are exactly decoupled at any pitch
 * and any camera roll, and a proportional loop sees a clean plant.
 *
 * Measuring the error inside the camera's own tilted frame instead leaves a
 * cross-term: a pure yaw command then also changes the camera-relative pitch
 * error and vice versa, which curves diagonal corrections and leaves a
 * residual wobble that never quite settles.
 *
 * The singularity is the one the game already has: looking straight up or down
 * makes world yaw ill-conditioned. atan2 stays defined there, and the pitch
 * axis still resolves correctly. */
int rr_aim_angle_error(const RR_CAMERA* camera, RR_V3 point,
                       float* yaw_err, float* pitch_err) {
    float cam_yaw = 0.0f, cam_pitch = 0.0f;
    if (!rr_aim_camera_angles(camera, &cam_yaw, &cam_pitch)) return 0;
    float dx = point.x - camera->pos.x;
    float dy = point.y - camera->pos.y;
    float dz = point.z - camera->pos.z;
    if (!isfinite(dx) || !isfinite(dy) || !isfinite(dz)) return 0;
    float tyaw = 0.0f, tpitch = 0.0f;
    if (!aim_bearing(dx, dy, dz, &tyaw, &tpitch)) return 0;
    /* Wrapping the yaw picks the short way round, so a target behind the
     * camera is a real 180 degree rotation rather than an unreachable pixel. */
    float ye = rr_aim_angle_delta(tyaw, cam_yaw);
    float pe = tpitch - cam_pitch;
    if (!isfinite(ye) || !isfinite(pe)) return 0;
    if (yaw_err)   *yaw_err = ye;
    if (pitch_err) *pitch_err = pe;
    return 1;
}

int rr_aim_project_unclamped(const RR_CAMERA* camera, RR_V3 point, int width, int height,
                             float* sx, float* sy) {
    RR_V3 fwd, right, up;
    if (width < 1 || height < 1) return 0;
    if (!game_camera_basis(camera, &fwd, &right, &up)) return 0;

    float dx = point.x - camera->pos.x;
    float dy = point.y - camera->pos.y;
    float dz = point.z - camera->pos.z;
    float cx = dx * right.x + dy * right.y + dz * right.z;
    float cy = dx * up.x    + dy * up.y    + dz * up.z;
    float cz = dx * fwd.x   + dy * fwd.y   + dz * fwd.z;

    float tan_half = tanf(camera->fov * RR_AIM_PI / 360.0f);
    if (!isfinite(tan_half) || tan_half < 1e-4f) return 0;
    float aspect = (float)width / (float)height;
    float ndc_x, ndc_y;
    if (cz > 0.25f) {
        ndc_x = (cx / cz) / (tan_half * aspect);
        ndc_y = (cy / cz) / tan_half;
    } else {
        /* Target passed beside/behind the camera: keep a smooth angular offset
         * instead of the pitch spike a planar divide produces near cz = 0. */
        float yaw = atan2f(cx, cz);
        float horiz = hypotf(cx, cz);
        float pitch = atan2f(cy, horiz > 0.05f ? horiz : 0.05f);
        ndc_x = (yaw / tan_half) / aspect;
        ndc_y = (pitch / tan_half);
    }
    if (sx) *sx = (ndc_x * 0.5f + 0.5f) * (float)width;
    if (sy) *sy = (0.5f - ndc_y * 0.5f) * (float)height;
    float ox = sx ? *sx : 0.0f, oy = sy ? *sy : 0.0f;
    return isfinite(ox) && isfinite(oy);
}

RR_AIM_PICK rr_aim_pick(const RR_PLAYER* players, int count, const RR_CAMERA* camera,
                       int width, int height, const BR_Config* config,
                       uint64_t locked_addr, int32_t locked_id, int (*clear)(RR_V3, RR_V3)) {
    RR_AIM_PICK best = {0};
    float best_priority = INFINITY, best_d2 = INFINITY;
    float cx = width * 0.5f, cy = height * 0.5f;
    int camlock = (config->aa_mode == 1);
    float radius = (float)(config->aa_fov_px > 0 ? config->aa_fov_px : 150);
    float limit = (locked_addr || camlock) ? INFINITY : radius * radius;
    int group = config->aa_bone;
    for (int i = 0; i < count; ++i) {
        const RR_PLAYER* p = &players[i];
        if (locked_addr && (p->addr != locked_addr || p->id != locked_id)) continue;
        if (!p->addr || !p->valid || (!config->aa_target_dead && p->dead) ||
            br_friend_match_player(p, NULL, NULL) || p->is_vehicle || p->is_loot || p->local || p->hidden_in_object) continue;
        if (!rr_relationship_allowed(p->relationships, config->aa_target_clan, config->aa_target_police)) continue;
        if (!camlock && (!isfinite(p->dist) || (config->aa_dist > 0 && p->dist > (float)config->aa_dist))) continue;

        float sx, sy;
        RR_V3 point;
        if (!rr_aim_point(p, group, camera, width, height, &point)) continue;
        int proj_ok = game_w2s(camera, &point, width, height, &sx, &sy);
        if (!proj_ok && locked_addr && camlock) {
            proj_ok = rr_aim_project_unclamped(camera, point, width, height, &sx, &sy);
        }
        if (!proj_ok) continue;

        float dx = sx - cx, dy = sy - cy;
        float d2 = dx*dx + dy*dy;
        if (!isfinite(d2) || d2 > limit) continue;
        /* Keep acquisition outside the FOV cheap. If the nearest member is
         * blocked, search the same area for another visible joint. */
        if (clear && !clear(camera->pos,point)) {
            if (!rr_aim_visible_point(p,group,camera,width,height,&point,clear)) continue;
            int vis_ok = game_w2s(camera,&point,width,height,&sx,&sy);
            if (!vis_ok && locked_addr && camlock) {
                vis_ok = rr_aim_project_unclamped(camera, point, width, height, &sx, &sy);
            }
            if (!vis_ok) continue;
            dx=sx-cx; dy=sy-cy; d2=dx*dx+dy*dy;
            if (!isfinite(d2) || d2>limit) continue;
        }
        float priority = config->aa_closest_first ? p->dist : d2;
        if (priority < best_priority || (priority == best_priority && d2 < best_d2)) {
            float ye = 0.0f, pe = 0.0f;
            /* The acquisition ring stays in pixels so it matches the circle on
             * screen; the controller is handed the exact angles. */
            if (!rr_aim_angle_error(camera, point, &ye, &pe)) continue;
            best = (RR_AIM_PICK){p, point, dx, dy, ye, pe};
            best_priority = priority;
            best_d2 = d2;
        }
        if (locked_addr) break;
    }
    return best;
}

/* ---------------------------------------------------------------------------
 * Target tracking: alpha-beta filter, constant-velocity model.
 *
 * beta = alpha^2 / (2 - alpha) is the critically damped pairing, so position
 * and velocity settle without the ringing an independently chosen beta gives.
 * ------------------------------------------------------------------------ */
#define RR_AIM_AB_ALPHA     0.50f
#define RR_AIM_AB_BETA      (RR_AIM_AB_ALPHA * RR_AIM_AB_ALPHA / (2.0f - RR_AIM_AB_ALPHA))
#define RR_AIM_TRACK_MAX_DT 0.250f   /* s, older than this and the history is useless */
#define RR_AIM_TRACK_JUMP   8.0f     /* m, larger than any single-step player move */
#define RR_AIM_SPEED_MAX    25.0f    /* m/s, horizontal */
#define RR_AIM_VSPEED_MAX   15.0f    /* m/s, vertical */
#define RR_AIM_RESID_REF    0.30f    /* m, residual that halves confidence twice over */

void rr_aim_track_reset(RR_AIM_TRACK* track) {
    if (!track) return;
    *track = (RR_AIM_TRACK){0};
}

static int aim_v3_finite(RR_V3 v) {
    return isfinite(v.x) && isfinite(v.y) && isfinite(v.z);
}

int rr_aim_track_update(RR_AIM_TRACK* track, RR_V3 observed, unsigned now_ms) {
    if (!track) return 0;
    if (!aim_v3_finite(observed)) { rr_aim_track_reset(track); return 0; }

    if (!track->primed || now_ms < track->last_ms) {
        track->pos = observed;
        track->vel = (RR_V3){0.0f, 0.0f, 0.0f};
        track->last_ms = now_ms;
        track->primed = 1;
        track->confidence = 0.0f;
        track->residual = 0.0f;
        return 0;
    }

    unsigned dms = now_ms - track->last_ms;
    if (dms == 0u) return 1;                 /* same snapshot, nothing new to fuse */
    float dt = (float)dms * 0.001f;
    if (dt > RR_AIM_TRACK_MAX_DT) {
        track->pos = observed;
        track->vel = (RR_V3){0.0f, 0.0f, 0.0f};
        track->last_ms = now_ms;
        track->confidence = 0.0f;
        track->residual = 0.0f;
        return 0;
    }

    RR_V3 pred = {
        track->pos.x + track->vel.x * dt,
        track->pos.y + track->vel.y * dt,
        track->pos.z + track->vel.z * dt
    };
    float rx = observed.x - pred.x;
    float ry = observed.y - pred.y;
    float rz = observed.z - pred.z;
    float resid = sqrtf(rx * rx + ry * ry + rz * rz);
    if (!isfinite(resid) || resid > RR_AIM_TRACK_JUMP) {
        /* Respawn, vehicle transition or a reused slot: start over rather than
         * smear a teleport into the velocity estimate. */
        track->pos = observed;
        track->vel = (RR_V3){0.0f, 0.0f, 0.0f};
        track->last_ms = now_ms;
        track->confidence = 0.0f;
        track->residual = resid;
        return 0;
    }

    track->pos.x = pred.x + RR_AIM_AB_ALPHA * rx;
    track->pos.y = pred.y + RR_AIM_AB_ALPHA * ry;
    track->pos.z = pred.z + RR_AIM_AB_ALPHA * rz;
    track->vel.x += RR_AIM_AB_BETA * rx / dt;
    track->vel.y += RR_AIM_AB_BETA * ry / dt;
    track->vel.z += RR_AIM_AB_BETA * rz / dt;

    float speed = sqrtf(track->vel.x * track->vel.x + track->vel.z * track->vel.z);
    if (!isfinite(speed)) {
        track->vel = (RR_V3){0.0f, 0.0f, 0.0f};
    } else if (speed > RR_AIM_SPEED_MAX) {
        float k = RR_AIM_SPEED_MAX / speed;
        track->vel.x *= k;
        track->vel.z *= k;
    }
    if (!isfinite(track->vel.y)) track->vel.y = 0.0f;
    if (track->vel.y > RR_AIM_VSPEED_MAX)  track->vel.y = RR_AIM_VSPEED_MAX;
    if (track->vel.y < -RR_AIM_VSPEED_MAX) track->vel.y = -RR_AIM_VSPEED_MAX;

    float target_conf = expf(-resid / RR_AIM_RESID_REF);
    track->confidence += (target_conf - track->confidence) * 0.35f;
    if (track->confidence < 0.0f) track->confidence = 0.0f;
    if (track->confidence > 1.0f) track->confidence = 1.0f;
    track->residual = resid;
    track->last_ms = now_ms;
    return 1;
}

int rr_aim_track_predict(const RR_AIM_TRACK* track, float seconds, RR_V3* out) {
    if (!track || !out || !track->primed) return 0;
    if (!isfinite(seconds)) return 0;
    if (seconds < 0.0f) seconds = 0.0f;
    if (seconds > RR_AIM_TRACK_MAX_DT) seconds = RR_AIM_TRACK_MAX_DT;
    RR_V3 p = {
        track->pos.x + track->vel.x * seconds,
        track->pos.y + track->vel.y * seconds,
        track->pos.z + track->vel.z * seconds
    };
    if (!aim_v3_finite(p)) return 0;
    *out = p;
    return 1;
}

int rr_aim_track_lead(const RR_AIM_TRACK* track, RR_V3 point, float seconds, RR_V3* out) {
    if (!track || !out || !track->primed || !aim_v3_finite(point)) return 0;
    if (!isfinite(seconds) || seconds <= 0.0f) return 0;
    if (seconds > RR_AIM_TRACK_MAX_DT) seconds = RR_AIM_TRACK_MAX_DT;
    float k = seconds * track->confidence;
    if (k <= 0.0f) return 0;
    RR_V3 p = {
        point.x + track->vel.x * k,
        point.y + track->vel.y * k,
        point.z + track->vel.z * k
    };
    if (!aim_v3_finite(p)) return 0;
    *out = p;
    return 1;
}

/* ---------------------------------------------------------------------------
 * Live mouse calibration
 * ------------------------------------------------------------------------ */
#define RR_AIM_CAL_MIN_COUNTS 6.0f    /* below this a single tick is mostly noise */
#define RR_AIM_CAL_MIN_RAD    0.0015f /* below this the measurement is quantisation */
#define RR_AIM_CAL_BAND       4.0f    /* learned value stays within seed * [1/4, 4] */
#define RR_AIM_CAL_ACCEPT     6.0f    /* a sample further out than this is not ours */
#define RR_AIM_CAL_WEIGHT     0.08f

/* aa_aim_cal is 100 times the mouse counts per reference pixel at 1080p and a
 * 60 degree vertical FOV. One reference pixel subtends 2*tan(30deg)/1080 rad. */
static float aim_seed_counts_per_rad(int aa_aim_cal) {
    const float rad_per_ref_px = (2.0f * 0.57735027f) / 1080.0f;
    float c = (aa_aim_cal > 0) ? (float)aa_aim_cal / 100.0f : 1.0f;
    return c / rad_per_ref_px;
}

void rr_aim_cal_seed(RR_AIM_CAL* cal, int aa_aim_cal) {
    if (!cal) return;
    float seed = aim_seed_counts_per_rad(aa_aim_cal);
    if (!isfinite(seed) || seed <= 0.0f) seed = aim_seed_counts_per_rad(100);
    if (cal->seed == seed && cal->cpr_x > 0.0f && cal->cpr_y > 0.0f) return;
    cal->seed = seed;
    cal->cpr_x = seed;
    cal->cpr_y = seed;
    cal->samples_x = 0;
    cal->samples_y = 0;
    cal->pending = 0;
}

static void aim_cal_fuse(float* cpr, int* samples, float seed,
                         float counts, float measured_rad) {
    if (fabsf(counts) < RR_AIM_CAL_MIN_COUNTS) return;
    if (!isfinite(measured_rad) || fabsf(measured_rad) < RR_AIM_CAL_MIN_RAD) return;
    if (counts * measured_rad <= 0.0f) return;        /* wrong way: not our motion */
    float obs = counts / measured_rad;
    if (!isfinite(obs) || obs <= 0.0f) return;
    /* Outside this band the tick was dominated by the player's own mouse or by
     * a frame where the game never consumed the packet. */
    if (obs > seed * RR_AIM_CAL_ACCEPT || obs < seed / RR_AIM_CAL_ACCEPT) return;
    *cpr += (obs - *cpr) * RR_AIM_CAL_WEIGHT;
    float lo = seed / RR_AIM_CAL_BAND, hi = seed * RR_AIM_CAL_BAND;
    if (*cpr < lo) *cpr = lo;
    if (*cpr > hi) *cpr = hi;
    if (*samples < 1000000) ++*samples;
}

void rr_aim_cal_observe(RR_AIM_CAL* cal, float yaw_now, float pitch_now) {
    if (!cal || !cal->pending) return;
    cal->pending = 0;
    if (!isfinite(yaw_now) || !isfinite(pitch_now)) return;
    if (cal->seed <= 0.0f) return;
    float dyaw = rr_aim_angle_delta(yaw_now, cal->yaw_at);
    /* Positive y counts aim downward, so the measurement is negated to live in
     * the same sense as the counts that produced it. */
    float dmy = -(pitch_now - cal->pitch_at);
    aim_cal_fuse(&cal->cpr_x, &cal->samples_x, cal->seed, cal->sent_x, dyaw);
    aim_cal_fuse(&cal->cpr_y, &cal->samples_y, cal->seed, cal->sent_y, dmy);
}

void rr_aim_cal_arm(RR_AIM_CAL* cal, float yaw_now, float pitch_now, int mx, int my) {
    if (!cal) return;
    if (!isfinite(yaw_now) || !isfinite(pitch_now) || (mx == 0 && my == 0)) {
        cal->pending = 0;
        return;
    }
    cal->sent_x = (float)mx;
    cal->sent_y = (float)my;
    cal->yaw_at = yaw_now;
    cal->pitch_at = pitch_now;
    cal->pending = 1;
}

/* ---------------------------------------------------------------------------
 * Controller
 * ------------------------------------------------------------------------ */
#define RR_AIM_DEADZONE_RAD 0.00035f  /* ~0.02 deg, about a third of a pixel at 1080p/60 */
#define RR_AIM_RATE_TAU     0.055f    /* s, bearing-rate filter */
#define RR_AIM_RATE_MAX     14.0f     /* rad/s, above this it is a target switch */
#define RR_AIM_LEAD_MAX     0.120f    /* s, hard ceiling on feedforward horizon */
#define RR_AIM_COUNT_CEIL   30000.0f  /* overflow guard only; the rate cap binds first */
/* A proportional loop is stable while gain * (true scale / assumed scale) < 1.
 * Capping the per-tick gain buys stability against a calibration wrong by up
 * to 1/0.55 before the learner has corrected it, and costs almost nothing: at
 * 0.55 per tick the loop still settles within a few short ticks. Uncapped,
 * smooth = 0 reaches 0.8 and a 2x calibration error rings instead of
 * converging. */
#define RR_AIM_GAIN_MAX     0.55f

float rr_aim_response_s(int smooth, int camlock) {
    if (camlock) return 0.0045f;
    if (smooth <= 0) return 0.005f;
    int s = smooth > 10 ? 10 : smooth;
    return (4.0f + 3.4f * (float)s) * 0.001f;
}

float rr_aim_max_rate(int smooth, int camlock) {
    if (camlock) return 30.0f;
    if (smooth <= 0) return 24.0f;
    int s = smooth > 10 ? 10 : smooth;
    float r = 24.0f - 1.8f * (float)s;
    return r < 5.0f ? 5.0f : r;
}

/* Rounds a floating count command to integer counts while keeping the
 * remainder, so a command below one count still moves the view eventually
 * instead of being silently truncated to zero every tick. */
static int aim_axis(float counts, float* carry) {
    if (!isfinite(counts)) { *carry = 0.0f; return 0; }
    if (counts == 0.0f) { *carry = 0.0f; return 0; }
    if (counts * *carry < 0.0f) *carry = 0.0f;   /* direction reversed: drop stale remainder */
    float total = counts + *carry;
    if (total > RR_AIM_COUNT_CEIL)  total = RR_AIM_COUNT_CEIL;
    if (total < -RR_AIM_COUNT_CEIL) total = -RR_AIM_COUNT_CEIL;
    int whole = (int)total;
    *carry = total - (float)whole;
    return whole;
}

void rr_aim_steer_reset(RR_AIM_STEER* state) {
    if (!state) return;
    RR_AIM_CAL keep = state->cal;
    keep.pending = 0;
    *state = (RR_AIM_STEER){0};
    state->cal = keep;
}

void rr_aim_drive(RR_AIM_STEER* state, const RR_AIM_INPUT* in, int* mx, int* my) {
    if (mx) *mx = 0;
    if (my) *my = 0;
    if (!state || !in || !mx || !my) return;

    if (!isfinite(in->yaw_err) || !isfinite(in->pitch_err) ||
        !isfinite(in->cam_yaw) || !isfinite(in->cam_pitch)) {
        rr_aim_steer_reset(state);
        return;
    }

    rr_aim_cal_seed(&state->cal, in->cal);
    /* Close the previous sample first: the bearing reported now is the result
     * of the counts sent last tick. */
    rr_aim_cal_observe(&state->cal, in->cam_yaw, in->cam_pitch);

    unsigned ems = in->elapsed_ms;
    if (ems < 1u) ems = 1u;
    if (ems > 32u) ems = 32u;
    float dt = (float)ems * 0.001f;

    /* Bearing rate of the aim point in the world frame. The point handed in is
     * already lead-corrected, so a correct lead drives this to zero and the
     * feedforward contributes nothing: the two never stack. */
    float tyaw = 0.0f, tpitch = 0.0f;
    int have_bearing = aim_bearing(in->point.x - in->cam_pos.x,
                                   in->point.y - in->cam_pos.y,
                                   in->point.z - in->cam_pos.z, &tyaw, &tpitch);
    if (have_bearing && state->primed) {
        float wy = rr_aim_angle_delta(tyaw, state->prev_yaw) / dt;
        float wp = (tpitch - state->prev_pitch) / dt;
        if (!isfinite(wy) || fabsf(wy) > RR_AIM_RATE_MAX) wy = 0.0f;
        if (!isfinite(wp) || fabsf(wp) > RR_AIM_RATE_MAX) wp = 0.0f;
        float a = 1.0f - expf(-dt / RR_AIM_RATE_TAU);
        state->rate_yaw   += (wy - state->rate_yaw) * a;
        state->rate_pitch += (wp - state->rate_pitch) * a;
    } else {
        state->rate_yaw = 0.0f;
        state->rate_pitch = 0.0f;
    }
    if (have_bearing) {
        state->prev_yaw = tyaw;
        state->prev_pitch = tpitch;
        state->primed = 1;
    } else {
        state->primed = 0;
    }

    float lead = in->latency_s;
    if (!isfinite(lead) || lead < 0.0f) lead = 0.0f;
    if (lead > RR_AIM_LEAD_MAX) lead = RR_AIM_LEAD_MAX;

    float cpr_x = (state->cal.cpr_x > 0.0f) ? state->cal.cpr_x : state->cal.seed;
    float cpr_y = (state->cal.cpr_y > 0.0f) ? state->cal.cpr_y : state->cal.seed;
    if (!(cpr_x > 0.0f)) cpr_x = 1.0f;
    if (!(cpr_y > 0.0f)) cpr_y = 1.0f;

    float eyaw = in->yaw_err + state->rate_yaw * lead;
    float epitch = in->pitch_err + state->rate_pitch * lead;
    /* The view cannot be aimed finer than one mouse count, so the deadzone is
     * never allowed below half a count. Chasing an error smaller than the
     * smallest expressible step makes the carry emit a single count, overshoot,
     * and emit one back: a dither that never settles. */
    float dz_x = fmaxf(RR_AIM_DEADZONE_RAD, 0.5f / cpr_x);
    float dz_y = fmaxf(RR_AIM_DEADZONE_RAD, 0.5f / cpr_y);
    if (fabsf(eyaw) < dz_x) { eyaw = 0.0f; state->carry_x = 0.0f; }
    if (fabsf(epitch) < dz_y) { epitch = 0.0f; state->carry_y = 0.0f; }
    if (eyaw == 0.0f && epitch == 0.0f) {
        state->last_cmd_yaw = 0.0f;
        state->last_cmd_pitch = 0.0f;
        rr_aim_cal_arm(&state->cal, in->cam_yaw, in->cam_pitch, 0, 0);
        return;
    }

    float tau = rr_aim_response_s(in->smooth, in->camlock);
    float gain = (tau <= 1e-6f) ? RR_AIM_GAIN_MAX : (1.0f - expf(-dt / tau));
    /* Firing tightens the vertical loop only: that is the axis recoil moves. */
    float tau_p = in->firing ? tau * 0.85f : tau;
    float gain_p = (tau_p <= 1e-6f) ? RR_AIM_GAIN_MAX : (1.0f - expf(-dt / tau_p));
    if (gain > RR_AIM_GAIN_MAX) gain = RR_AIM_GAIN_MAX;
    if (gain_p > RR_AIM_GAIN_MAX) gain_p = RR_AIM_GAIN_MAX;

    float cmd_yaw = eyaw * gain;
    float cmd_pitch = epitch * gain_p;

    /* Clamp the correction as a vector, not per axis. Clipping the axes
     * independently changes the direction of the correction and bends the path
     * the crosshair takes; scaling both keeps it straight. */
    float cap = rr_aim_max_rate(in->smooth, in->camlock) * dt;
    float mag = sqrtf(cmd_yaw * cmd_yaw + cmd_pitch * cmd_pitch);
    if (isfinite(mag) && mag > cap && mag > 1e-9f) {
        float k = cap / mag;
        cmd_yaw *= k;
        cmd_pitch *= k;
    }

    /* +y counts aim downward, so a target above the crosshair needs -y. */
    int out_x = aim_axis(cmd_yaw * cpr_x, &state->carry_x);
    int out_y = aim_axis(-cmd_pitch * cpr_y, &state->carry_y);

    /* Report the rotation the counts actually encode, not the pre-quantisation
     * command: the residual accounting has to subtract what the game will see. */
    state->last_cmd_yaw = (float)out_x / cpr_x;
    state->last_cmd_pitch = -(float)out_y / cpr_y;
    rr_aim_cal_arm(&state->cal, in->cam_yaw, in->cam_pitch, out_x, out_y);
    *mx = out_x;
    *my = out_y;
}

/* ---------------------------------------------------------------------------
 * Self-command accounting
 * ------------------------------------------------------------------------ */
void rr_aim_residual_reset(RR_AIM_RESIDUAL* r) {
    if (!r) return;
    *r = (RR_AIM_RESIDUAL){0};
}

void rr_aim_residual_commanded(RR_AIM_RESIDUAL* r, float yaw_rad, float pitch_rad) {
    if (!r) return;
    if (isfinite(yaw_rad)) r->owed_yaw += yaw_rad;
    if (isfinite(pitch_rad)) r->owed_pitch += pitch_rad;
    /* A command that never shows up in the camera - window lost focus, the
     * game dropped the packet - must not accumulate into a phantom debt. */
    if (fabsf(r->owed_yaw) > 1.5f) r->owed_yaw = 0.0f;
    if (fabsf(r->owed_pitch) > 1.5f) r->owed_pitch = 0.0f;
}

int rr_aim_residual_update(RR_AIM_RESIDUAL* r, float cam_yaw, float cam_pitch) {
    if (!r) return 0;
    if (!isfinite(cam_yaw) || !isfinite(cam_pitch)) {
        rr_aim_residual_reset(r);
        return 0;
    }
    if (!r->primed) {
        r->prev_yaw = cam_yaw;
        r->prev_pitch = cam_pitch;
        r->owed_yaw = 0.0f;
        r->owed_pitch = 0.0f;
        r->resid_yaw = 0.0f;
        r->resid_pitch = 0.0f;
        r->primed = 1;
        return 0;
    }
    float dyaw = rr_aim_angle_delta(cam_yaw, r->prev_yaw);
    float dpitch = cam_pitch - r->prev_pitch;
    r->prev_yaw = cam_yaw;
    r->prev_pitch = cam_pitch;

    /* Our own commands are settled against what actually arrived, so a command
     * the game applies one frame late still cancels out instead of being
     * counted as a disturbance now and a reverse disturbance next tick. */
    float ry = dyaw - r->owed_yaw;
    float rp = dpitch - r->owed_pitch;
    r->owed_yaw = 0.0f;
    r->owed_pitch = 0.0f;
    if (!isfinite(ry)) ry = 0.0f;
    if (!isfinite(rp)) rp = 0.0f;
    r->resid_yaw = ry;
    r->resid_pitch = rp;
    return 1;
}

/* ---------------------------------------------------------------------------
 * Recoil compensation
 * ------------------------------------------------------------------------ */
#define RR_RCS_ACC_MAX      0.60f   /* rad, ceiling on the accumulated debt */
#define RR_RCS_KICK_MAX     0.12f   /* rad per tick, above this it is not recoil */
#define RR_RCS_RAMP_MS      120.0f
#define RR_RCS_RATE_MAX     18.0f   /* rad/s, correction slew ceiling */
#define RR_RCS_LEAK         0.85f   /* per-second decay of unreturned debt */

void rr_aim_recoil_reset(RR_AIM_RECOIL* rc) {
    if (!rc) return;
    *rc = (RR_AIM_RECOIL){0};
}

void rr_aim_recoil_step(RR_AIM_RECOIL* rc, const RR_AIM_RECOIL_INPUT* in,
                        int* mx, int* my, float* cmd_yaw, float* cmd_pitch) {
    if (mx) *mx = 0;
    if (my) *my = 0;
    if (cmd_yaw) *cmd_yaw = 0.0f;
    if (cmd_pitch) *cmd_pitch = 0.0f;
    if (!rc || !in || !mx || !my) return;

    unsigned ems = in->elapsed_ms;
    if (ems < 1u) ems = 1u;
    if (ems > 48u) ems = 48u;
    float dt = (float)ems * 0.001f;

    float cpr_x = (in->cpr_x > 0.0f && isfinite(in->cpr_x)) ? in->cpr_x : 0.0f;
    float cpr_y = (in->cpr_y > 0.0f && isfinite(in->cpr_y)) ? in->cpr_y : 0.0f;
    if (cpr_x <= 0.0f || cpr_y <= 0.0f) return;   /* no calibration, no counts */

    /* Only an upward pitch disturbance is recoil. A downward one is the player
     * pulling down or the aimbot correcting, and compensating it would push
     * the view up. The yaw axis takes both signs: recoil walks both ways. */
    float kick_p = in->resid_pitch;
    float kick_y = in->resid_yaw;
    if (!isfinite(kick_p) || fabsf(kick_p) > RR_RCS_KICK_MAX) kick_p = 0.0f;
    if (!isfinite(kick_y) || fabsf(kick_y) > RR_RCS_KICK_MAX) kick_y = 0.0f;
    if (kick_p < 0.0f) kick_p = 0.0f;

    rc->acc_pitch += kick_p;
    rc->acc_yaw += kick_y;
    /* Debt that never gets paid off - a kick we mis-attributed, or the player
     * hand-correcting it themselves - bleeds away instead of sitting there. */
    float leak = powf(RR_RCS_LEAK, dt);
    rc->acc_pitch *= leak;
    rc->acc_yaw *= leak;
    if (rc->acc_pitch > RR_RCS_ACC_MAX) rc->acc_pitch = RR_RCS_ACC_MAX;
    if (rc->acc_pitch < 0.0f) rc->acc_pitch = 0.0f;
    if (rc->acc_yaw > RR_RCS_ACC_MAX) rc->acc_yaw = RR_RCS_ACC_MAX;
    if (rc->acc_yaw < -RR_RCS_ACC_MAX) rc->acc_yaw = -RR_RCS_ACC_MAX;

    unsigned age = (in->now_ms >= rc->fire_start_ms) ? (in->now_ms - rc->fire_start_ms) : 0u;
    float gain, pitch_pct, yaw_pct;
    if (in->rage) {
        /* Rage: take the whole measured disturbance back the same tick. */
        float power = (in->rage_strength > 0 ? (float)in->rage_strength : 100.0f) / 100.0f;
        if (power > 2.0f) power = 2.0f;
        gain = 1.0f;
        pitch_pct = power;
        yaw_pct = power * 0.85f;
    } else {
        if (in->delay_ms > 0 && age < (unsigned)in->delay_ms) {
            /* Still inside the configured delay: keep accumulating, command
             * nothing, so the first shot looks unassisted. */
            return;
        }
        int sm = in->smooth < 1 ? 1 : (in->smooth > 10 ? 10 : in->smooth);
        /* One pole, same form the aim loop uses, so the two do not beat
         * against each other at different response shapes. */
        float tau = (6.0f + 4.0f * (float)sm) * 0.001f;
        gain = 1.0f - expf(-dt / tau);
        float ramp = (float)(age - (unsigned)in->delay_ms) / RR_RCS_RAMP_MS;
        if (ramp > 1.0f) ramp = 1.0f;
        if (ramp < 0.0f) ramp = 0.0f;
        gain *= ramp;
        pitch_pct = (float)(in->pitch_pct < 0 ? 0 : in->pitch_pct) / 100.0f;
        yaw_pct = (float)(in->yaw_pct < 0 ? 0 : in->yaw_pct) / 100.0f;
    }

    /* While the aimbot is steering, it is already putting the crosshair where
     * it belongs; a second loop pulling on the same axes just fights it. Yaw
     * yields almost completely, pitch keeps enough to stop a climb. */
    if (in->aim_engaged) {
        pitch_pct *= 0.40f;
        yaw_pct *= 0.12f;
    }

    float corr_p = -rc->acc_pitch * gain * pitch_pct;
    float corr_y = -rc->acc_yaw * gain * yaw_pct;

    float cap = RR_RCS_RATE_MAX * dt;
    float mag = sqrtf(corr_p * corr_p + corr_y * corr_y);
    if (isfinite(mag) && mag > cap && mag > 1e-9f) {
        float k = cap / mag;
        corr_p *= k;
        corr_y *= k;
    }

    /* Only the part actually commanded comes off the debt. */
    rc->acc_pitch += corr_p;
    rc->acc_yaw += corr_y;
    if (rc->acc_pitch < 0.0f) rc->acc_pitch = 0.0f;

    int out_x = aim_axis(corr_y * cpr_x, &rc->carry_x);
    int out_y = aim_axis(-corr_p * cpr_y, &rc->carry_y);
    *mx = out_x;
    *my = out_y;
    if (cmd_yaw) *cmd_yaw = corr_y;
    if (cmd_pitch) *cmd_pitch = corr_p;
}

int rr_aim_bone_in_group(int group, int bone) {
    if (bone<0 || bone>=RR_CHAM_BONES) return 0;
    switch (group) {
    case RR_AIM_HEAD: return bone==RR_RIG_M_HEAD_1_JNT;
    case RR_AIM_NECK: return bone==RR_RIG_M_NECK_JNT;
    case RR_AIM_CHEST: return bone==RR_RIG_M_SPINE_2_JNT || bone==RR_RIG_M_SPINE_3_JNT;
    case RR_AIM_PELVIS: return bone==RR_RIG_M_SPINE_1_JNT;
    case RR_AIM_ARMS: return (bone>=RR_RIG_L_ARM_0_JNT && bone<=RR_RIG_L_ARM_3_JNT) ||
                            (bone>=RR_RIG_R_ARM_0_JNT && bone<=RR_RIG_R_ARM_3_JNT) ||
                            bone==RR_RIG_L_ARMTWIST_JNT || bone==RR_RIG_R_ARMTWIST_JNT;
    case RR_AIM_LEGS: return (bone>=RR_RIG_L_LEG_1_JNT && bone<=RR_RIG_L_LEG_3_JNT) ||
                            (bone>=RR_RIG_R_LEG_1_JNT && bone<=RR_RIG_R_LEG_3_JNT);
    case RR_AIM_FACE: return bone>=RR_RIG_L_EYELIDUP_JNT && bone<=RR_RIG_M_TONGUE_3_JNT;
    case RR_AIM_HANDS: return (bone>=RR_RIG_L_ARM_3_JNT && bone<=RR_RIG_L_THUMB_3_JNT) ||
                             (bone>=RR_RIG_R_ARM_3_JNT && bone<=RR_RIG_R_THUMB_3_JNT);
    case RR_AIM_FEET: return (bone>=RR_RIG_L_LEG_3_JNT && bone<=RR_RIG_L_FOOT_2_JNT) ||
                            (bone>=RR_RIG_R_LEG_3_JNT && bone<=RR_RIG_R_FOOT_2_JNT);
    case RR_AIM_CLOSEST: return rr_rig_is_body_joint(bone);
    default: return 0;
    }
}

static int valid_rig_joint(const RR_PLAYER* p, int bone, RR_V3* out) {
    if (bone < 0 || bone >= RR_CHAM_BONES || p->nbones != RR_CHAM_BONES) return 0;
    RR_V3 pt = { p->bone[bone][0], p->bone[bone][1], p->bone[bone][2] };
    float dx = pt.x - p->pos.x, dy = pt.y - p->pos.y, dz = pt.z - p->pos.z;
    if (!isfinite(dx) || !isfinite(dy) || !isfinite(dz) || dx*dx + dy*dy + dz*dz > 36.0f) return 0;
    *out = pt;
    return 1;
}

static int head_center_point(const RR_PLAYER* p, RR_V3* out) {
    RR_V3 h1;
    if (!valid_rig_joint(p, RR_RIG_M_HEAD_1_JNT, &h1)) return 0;
    RR_V3 h2;
    if (valid_rig_joint(p, RR_RIG_M_HEAD_2_JNT, &h2)) {
        *out = (RR_V3){ 0.5f * (h1.x + h2.x), 0.5f * (h1.y + h2.y), 0.5f * (h1.z + h2.z) };
    } else {
        *out = (RR_V3){ h1.x, h1.y + 0.08f, h1.z };
    }
    return 1;
}

static RR_V3 group_point(const RR_PLAYER* p, int group); /* forward declaration */

static int try_rig_candidates(const RR_PLAYER* p, const int* bones, int n,
                              const RR_CAMERA* cam, int width, int height,
                              RR_V3* out, int (*clear)(RR_V3, RR_V3)) {
    int found = 0; float best = INFINITY;
    for (int i = 0; i < n; ++i) {
        RR_V3 point; float x, y;
        if (!valid_rig_joint(p, bones[i], &point)) continue;
        if (!game_w2s(cam, &point, width, height, &x, &y) || !isfinite(x) || !isfinite(y)) continue;
        float sx = x - width * 0.5f, sy = y - height * 0.5f, score = sx*sx + sy*sy;
        if (score >= best || !isfinite(score) || (clear && !clear(cam->pos, point))) continue;
        *out = point; best = score; found = 1;
    }
    return found;
}

static int full_rig_point(const RR_PLAYER* p, int group, const RR_CAMERA* cam,
                          int width, int height, RR_V3* out, int (*clear)(RR_V3, RR_V3)) {
    if (!cam || !cam->valid || width<1 || height<1 || p->nbones!=RR_CHAM_BONES) return 0;
    if (group == RR_AIM_HEAD) {
        RR_V3 hc; float hx, hy;
        if (head_center_point(p, &hc) && game_w2s(cam, &hc, width, height, &hx, &hy) &&
            isfinite(hx) && isfinite(hy) && (!clear || clear(cam->pos, hc))) {
            *out = hc;
            return 1;
        }
    }
    int found=0; float best=INFINITY;
    for (int bone=0;bone<RR_CHAM_BONES;++bone) {
        if (!rr_aim_bone_in_group(group,bone)) continue;
        RR_V3 point={p->bone[bone][0],p->bone[bone][1],p->bone[bone][2]};
        float dx=point.x-p->pos.x,dy=point.y-p->pos.y,dz=point.z-p->pos.z,x,y;
        if (!isfinite(dx) || !isfinite(dy) || !isfinite(dz) || dx*dx+dy*dy+dz*dz>36.0f ||
            !game_w2s(cam,&point,width,height,&x,&y) || !isfinite(x) || !isfinite(y)) continue;
        float sx=x-width*.5f,sy=y-height*.5f,score=sx*sx+sy*sy;
        if (score>=best || !isfinite(score) || (clear && !clear(cam->pos,point))) continue;
        *out=point; best=score; found=1;
    }
    if (!found && clear) {
        if (group == RR_AIM_NECK) {
            static const int fb[2] = { RR_RIG_L_ARM_0_JNT, RR_RIG_R_ARM_0_JNT };
            if (try_rig_candidates(p, fb, 2, cam, width, height, out, clear)) return 1;
        } else if (group == RR_AIM_PELVIS) {
            static const int fb[2] = { RR_RIG_L_LEG_1_JNT, RR_RIG_R_LEG_1_JNT };
            if (try_rig_candidates(p, fb, 2, cam, width, height, out, clear)) return 1;
        } else if (group == RR_AIM_HEAD) {
            static const int fb[2] = { RR_RIG_M_HEAD_2_JNT, RR_RIG_M_HEAD_1_JNT };
            if (try_rig_candidates(p, fb, 2, cam, width, height, out, clear)) return 1;
        }
    }
    /* Fall back to the group-estimated position when the rig has no valid bone
     * for this group (e.g. a skin whose optional head-tip joint is NaN). */
    if (!found) {
        *out = group_point(p, group);
        return !clear || clear(cam->pos, *out);
    }
    return found;
}

static int mesh_anchor(const RR_PLAYER* p, int index, RR_V3* out) {
    if (!p->cham_valid || index<0 || index>=12) return 0;
    const RR_CHAM_ANCHOR* a=&rr_cham_anchors[index];
    const float* m=p->cham_skin[a->bone];
    out->x=m[0]*a->p[0]+m[1]*a->p[1]+m[2]*a->p[2]+m[3];
    out->y=m[4]*a->p[0]+m[5]*a->p[1]+m[6]*a->p[2]+m[7];
    out->z=m[8]*a->p[0]+m[9]*a->p[1]+m[10]*a->p[2]+m[11];
    float dx=out->x-p->pos.x,dy=out->y-p->pos.y,dz=out->z-p->pos.z;
    return isfinite(dx) && isfinite(dy) && isfinite(dz) && dx*dx+dy*dy+dz*dz<36.0f;
}

static RR_V3 group_point(const RR_PLAYER* p, int group) {
    RR_V3 joint;
    if (mesh_anchor(p,group,&joint)) return joint;
    int idx = p->bone_group[group];
    if (p->nbones > 0 && p->nbones <= RR_MAX_BONES && idx >= 0 && idx < p->nbones) {
        RR_V3 v = { p->bone[idx][0], p->bone[idx][1], p->bone[idx][2] };
        return v;
    }
    /* When the game has not created the skeleton, estimate from the character
     * origin. These are position estimates, not measured bone transforms. */
    static const float standing[4] = { 1.45f, 1.48f, 1.20f, 0.88f };
    static const float crouched[4] = { 0.92f, 0.90f, 0.72f, 0.48f };
    static const float seated[4]   = { 1.10f, 1.05f, 0.85f, 0.58f };
    RR_V3 v = p->pos;
    v.y += p->crouch == 1 ? crouched[group] : (p->inveh ? seated[group] : standing[group]);
    return v;
}

static int limb_point(const RR_PLAYER* p, int group, const RR_CAMERA* cam, int width, int height,
                      RR_V3* out, int (*clear)(RR_V3, RR_V3)) {
    int start=group==5?4:8,found=0; float best=0;
    for (int side=0;side<2;++side) {
        RR_V3 a,b; float x,y;
        if (!mesh_anchor(p,start+side*2,&a) || !mesh_anchor(p,start+side*2+1,&b)) continue;
        RR_V3 mid={(a.x+b.x)*0.5f,(a.y+b.y)*0.5f,(a.z+b.z)*0.5f};
        if (!game_w2s(cam,&mid,width,height,&x,&y)) continue;
        float dx=x-width*0.5f,dy=y-height*0.5f,dist=dx*dx+dy*dy;
        if ((!found || dist<best) && (!clear || clear(cam->pos,mid))) {
            *out=mid;best=dist;found=1;
        }
    }
    return found;
}

int rr_aim_visible_point(const RR_PLAYER* p, int group, const RR_CAMERA* cam,
                         int width, int height, RR_V3* out, int (*clear)(RR_V3, RR_V3)) {
    if (!p || !out || (clear && !cam)) return 0;
    if (group < 0 || group >= RR_AIM_GROUP_COUNT) group = RR_AIM_HEAD;
    if (p->full_rig) return full_rig_point(p,group,cam,width,height,out,clear);
    if (group == RR_AIM_FACE) group = RR_AIM_HEAD;
    else if (group == RR_AIM_HANDS) group = RR_AIM_ARMS;
    else if (group == RR_AIM_FEET) group = RR_AIM_LEGS;
    if (group == RR_AIM_ARMS || group == RR_AIM_LEGS) {
        if (limb_point(p, group, cam, width, height, out, clear)) return 1;
        *out = group_point(p, (group == RR_AIM_ARMS) ? RR_AIM_CHEST : RR_AIM_PELVIS);
        return !clear || clear(cam->pos, *out);
    }
    if (group != RR_AIM_CLOSEST) {
        *out = group_point(p, group);
        return !clear || clear(cam->pos,*out);
    }
    int found = 0; float best = 0;
    for (int i = 0; i < 6; ++i) {
        RR_V3 point; float x, y;
        if (i<4) point=group_point(p,i);
        else if (!limb_point(p,i+1,cam,width,height,&point,clear)) continue;
        if (!game_w2s(cam, &point, width, height, &x, &y)) continue;
        float dx = x - width * 0.5f, dy = y - height * 0.5f;
        float d = dx*dx + dy*dy;
        if ((!found || d < best) && (i >= 4 || !clear || clear(cam->pos,point))) {
            *out = point; best = d; found = 1;
        }
    }
    return found;
}

int rr_aim_point(const RR_PLAYER* p, int group, const RR_CAMERA* cam,
                 int width, int height, RR_V3* out) {
    return rr_aim_visible_point(p,group,cam,width,height,out,0);
}
