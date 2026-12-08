/* rr_aim.h - Target-region selection and bounded mouse-steering math.
 *
 * Conventions, stated once:
 *   - World is Y-up, the same frame game_w2s projects from.
 *   - Yaw and pitch are radians, measured from the camera's own forward axis.
 *     Yaw grows to the camera's right, pitch grows upward.
 *   - Mouse counts follow the Windows convention: +x is right, +y is DOWN.
 *     A positive pitch error therefore produces a negative y count.
 *   - Every function here is a pure function of its arguments and the state
 *     struct passed in, so the controller runs without the game attached.
 */
#ifndef RR_AIM_H
#define RR_AIM_H
#include "rr_game.h"
/* Profile IDs 0..6 retain their saved-setting meanings. Each full-rig area
 * chooses among real joints; ties use renderer order.
 */
enum { RR_AIM_HEAD, RR_AIM_NECK, RR_AIM_CHEST, RR_AIM_PELVIS,
       RR_AIM_CLOSEST, RR_AIM_ARMS, RR_AIM_LEGS, RR_AIM_FACE,
       RR_AIM_HANDS, RR_AIM_FEET, RR_AIM_GROUP_COUNT };
int rr_aim_bone_in_group(int group, int bone);
int rr_aim_point(const RR_PLAYER* player, int group, const RR_CAMERA* camera,
                 int width, int height, RR_V3* out);
/* When choosing among points, prefer the closest one whose ray is clear. */
int rr_aim_visible_point(const RR_PLAYER* player, int group, const RR_CAMERA* camera,
                         int width, int height, RR_V3* out, int (*clear)(RR_V3, RR_V3));

/* ---------------------------------------------------------------------------
 * Angles
 *
 * The mouse is a yaw/pitch actuator in the world frame, so the controller is
 * driven on world bearing error, not on reprojected screen pixels and not on
 * the camera's own tilted frame.
 *
 * A planar projection error is proportional to the required rotation only near
 * the crosshair; off centre it grows with FOV. Measuring inside the camera
 * frame instead leaves a yaw/pitch cross-term that curves diagonal
 * corrections. World bearing error has neither problem: the axes are exactly
 * decoupled at any pitch and any roll, and no FOV or viewport size enters.
 * It is also exact for a target beside or behind the camera, which the planar
 * path cannot express at all.
 * ------------------------------------------------------------------------ */

/* Smallest signed difference a - b, wrapped into [-pi, pi]. */
float rr_aim_angle_delta(float a, float b);

/* Absolute camera bearing from its forward axis. 0 = camera unusable. */
int rr_aim_camera_angles(const RR_CAMERA* camera, float* yaw, float* pitch);

/* The yaw and pitch rotation the mouse must apply to put the crosshair on a
 * world point: the point's world bearing minus the camera's, yaw wrapped.
 * 0 = camera unusable or the point sits on the eye. */
int rr_aim_angle_error(const RR_CAMERA* camera, RR_V3 point,
                       float* yaw_err, float* pitch_err);

/* Planar projection without the on-screen clamp game_w2s applies. Used for
 * acquisition bookkeeping and the FOV ring, never for the control law. */
int rr_aim_project_unclamped(const RR_CAMERA* camera, RR_V3 point, int width, int height,
                             float* sx, float* sy);

/* ---------------------------------------------------------------------------
 * Target tracking
 *
 * Alpha-beta filter on the aim point under a constant-velocity model, in place
 * of differencing plus ad-hoc decay. Two coefficients set the noise/lag
 * tradeoff for position and velocity together, and the residual yields a
 * confidence, so the lead fades out when the estimate is bad instead of being
 * gated by a hard speed threshold.
 *
 * Units: metres, metres per second, milliseconds.
 * ------------------------------------------------------------------------ */
typedef struct {
    RR_V3    pos;          /* filtered position */
    RR_V3    vel;          /* filtered velocity, m/s */
    unsigned last_ms;
    int      primed;
    float    confidence;   /* 0..1; 0 until the filter has settled */
    float    residual;     /* last |observation - prediction|, metres */
} RR_AIM_TRACK;

void rr_aim_track_reset(RR_AIM_TRACK* track);
/* Feed one observation. 0 = sample rejected and the filter restarted (first
 * sample, stale sample, or a jump too large for a player on foot). */
int  rr_aim_track_update(RR_AIM_TRACK* track, RR_V3 observed, unsigned now_ms);
/* Extrapolate the filtered position itself. 0 = no usable prediction, *out
 * untouched. */
int  rr_aim_track_predict(const RR_AIM_TRACK* track, float seconds, RR_V3* out);
/* Offset an arbitrary aim point by the tracked velocity, scaled by confidence
 * so an unsettled filter contributes nothing. The filter runs on the stable
 * character origin while the lead is applied to the chosen joint, which keeps
 * joint-selection jitter out of the velocity estimate. */
int  rr_aim_track_lead(const RR_AIM_TRACK* track, RR_V3 point, float seconds, RR_V3* out);

/* ---------------------------------------------------------------------------
 * Live mouse calibration
 *
 * aa_aim_cal is a static guess, wrong whenever game sensitivity, DPI or the
 * in-game FOV changes, and a wrong value either crawls or overshoots. The
 * controller knows the camera bearing every tick, so it measures what its own
 * counts actually did and corrects the scale per axis.
 *
 * aa_aim_cal stays the seed and the hard bound: the learned value never leaves
 * [seed/4, seed*4], so a bad sample stream cannot run away.
 * ------------------------------------------------------------------------ */
typedef struct {
    float cpr_x, cpr_y;        /* learned counts per radian, per axis */
    float seed;                /* counts per radian implied by aa_aim_cal */
    int   samples_x, samples_y;
    /* Sample opened on one tick, closed on the next. */
    float sent_x, sent_y;      /* counts commanded */
    float yaw_at, pitch_at;    /* camera bearing when they were commanded */
    int   pending;
} RR_AIM_CAL;

/* Idempotent. Re-seeds and drops the learned scale when aa_aim_cal changes. */
void rr_aim_cal_seed(RR_AIM_CAL* cal, int aa_aim_cal);
/* Close the pending sample against the bearing the game now reports. */
void rr_aim_cal_observe(RR_AIM_CAL* cal, float yaw_now, float pitch_now);
/* Open a sample for the counts about to be sent. */
void rr_aim_cal_arm(RR_AIM_CAL* cal, float yaw_now, float pitch_now, int mx, int my);

/* ---------------------------------------------------------------------------
 * Selection
 * ------------------------------------------------------------------------ */
struct BR_Config;
typedef struct {
    const RR_PLAYER* player;
    RR_V3 point;
    float dx, dy;              /* planar pixel offset, for the FOV ring and logs */
    float yaw_err, pitch_err;  /* radians, what the controller is driven on */
} RR_AIM_PICK;

/* A held lock restricts selection to the original player, even outside the acquisition ring. */
RR_AIM_PICK rr_aim_pick(const RR_PLAYER* players, int count, const RR_CAMERA* camera,
                       int width, int height, const struct BR_Config* config,
                       uint64_t locked_addr, int32_t locked_id, int (*clear)(RR_V3, RR_V3));

/* ---------------------------------------------------------------------------
 * Controller
 * ------------------------------------------------------------------------ */
typedef struct {
    float carry_x, carry_y;             /* sub-count remainder, never discarded */
    float rate_yaw, rate_pitch;         /* filtered target bearing rate, rad/s */
    float prev_yaw, prev_pitch;         /* previous absolute target bearing */
    int   primed;
    float last_cmd_yaw, last_cmd_pitch; /* radians commanded last tick, for logs */
    RR_AIM_CAL cal;
} RR_AIM_STEER;

typedef struct {
    float    yaw_err, pitch_err;   /* radians; pitch positive = target above */
    float    cam_yaw, cam_pitch;   /* absolute camera bearing, for calibration */
    RR_V3    cam_pos;              /* eye position, for the bearing rate */
    RR_V3    point;                /* aim point already corrected for lead */
    float    latency_s;            /* snapshot age plus expected input latency */
    int      smooth;               /* aa_smooth, 0..10 */
    int      cal;                  /* aa_aim_cal */
    unsigned elapsed_ms;           /* since the previous drive call */
    int      firing;
    int      camlock;
} RR_AIM_INPUT;

/* Clear the control state but keep the learned calibration, which belongs to
 * the mouse and the game settings, not to the current target. */
void rr_aim_steer_reset(RR_AIM_STEER* state);

/* One control step: bearing-rate feedforward plus a single-pole proportional
 * term on angular error, clamped as a vector so the correction keeps its
 * direction, converted to counts through the per-axis calibration, with the
 * sub-count remainder carried. */
void rr_aim_drive(RR_AIM_STEER* state, const RR_AIM_INPUT* in, int* mx, int* my);

/* ---------------------------------------------------------------------------
 * Self-command accounting
 *
 * Recoil compensation that differentiates the camera attributes every rotation
 * to the gun, including the rotations this tool just commanded itself. That is
 * why the old compensator fought the aimbot and fought the player's own flicks.
 *
 * Everything this tool sends is known exactly, and so is the counts-per-radian
 * that converts it, so the expected rotation can be subtracted and what is
 * left is the disturbance: recoil, plus whatever the player's own hand did.
 * The player's hand cannot be separated from here - that needs raw input
 * capture - but removing our own contribution is what stops the loop from
 * chasing itself.
 * ------------------------------------------------------------------------ */
typedef struct {
    float prev_yaw, prev_pitch;      /* camera bearing at the last observation */
    float owed_yaw, owed_pitch;      /* rotation we commanded, not yet observed */
    float resid_yaw, resid_pitch;    /* last unexplained rotation, radians */
    int   primed;
} RR_AIM_RESIDUAL;

void rr_aim_residual_reset(RR_AIM_RESIDUAL* r);
/* Record a rotation this tool just commanded, in radians. */
void rr_aim_residual_commanded(RR_AIM_RESIDUAL* r, float yaw_rad, float pitch_rad);
/* Fold in the bearing the game now reports and leave the unexplained part in
 * resid_*. 0 = first observation, nothing meaningful yet. */
int  rr_aim_residual_update(RR_AIM_RESIDUAL* r, float cam_yaw, float cam_pitch);

/* ---------------------------------------------------------------------------
 * Recoil compensation
 *
 * One controller for both modes. It regulates the accumulated disturbance
 * rather than the per-tick kick, so a steady climb is removed instead of only
 * its derivative, and it works in radians against the learned calibration, so
 * the same settings behave the same at any sensitivity or FOV.
 * ------------------------------------------------------------------------ */
typedef struct {
    float acc_yaw, acc_pitch;   /* accumulated uncompensated disturbance, rad */
    float carry_x, carry_y;
    unsigned fire_start_ms;
    int   firing;
} RR_AIM_RECOIL;

typedef struct {
    float    resid_yaw, resid_pitch; /* this tick's disturbance, radians */
    float    cpr_x, cpr_y;           /* learned counts per radian, per axis */
    unsigned now_ms;
    unsigned elapsed_ms;
    int      pitch_pct, yaw_pct;     /* rcs_pitch / rcs_yaw, 0..100 */
    int      smooth;                 /* rcs_smooth, 1..10 */
    int      delay_ms;               /* rcs_delay_ms */
    int      rage;                   /* norecoil_on: no delay, no ramp, full gain */
    int      rage_strength;          /* norecoil_strength, percent */
    int      aim_engaged;            /* the aimbot is steering; yield the axes */
} RR_AIM_RECOIL_INPUT;

void rr_aim_recoil_reset(RR_AIM_RECOIL* rc);
/* Call once per tick while firing. Commands the counts that cancel the
 * accumulated disturbance, and reports the radians it commanded so the caller
 * can hand them back to the residual accounting. */
void rr_aim_recoil_step(RR_AIM_RECOIL* rc, const RR_AIM_RECOIL_INPUT* in,
                        int* mx, int* my, float* cmd_yaw, float* cmd_pitch);

/* Response time constant and peak slew rate for a given smooth setting.
 * Exposed so the lead time and the diagnostics agree with the controller
 * instead of restating its constants. */
float rr_aim_response_s(int smooth, int camlock);
float rr_aim_max_rate(int smooth, int camlock);
#endif
