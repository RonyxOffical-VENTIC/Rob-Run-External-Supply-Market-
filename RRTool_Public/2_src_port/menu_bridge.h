/* menu_bridge.h - Shared integer settings, limits, colors and menu telemetry.
 * BR_SETTINGS is the schema used for declarations, defaults and validation.
 */
#ifndef MENU_BRIDGE_H
#define MENU_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BR_MAGIC 0x57444D31u
#define BR_VERSION 27u
#define BR_COLOR_COUNT 16
#define BR_MAX_FRIENDS 64
#define BR_FRIEND_NAME_MAX 40

/* Shared schema for the WebView, defaults and on-disk settings.
 * Each entry is a field, default, minimum and maximum. */
#define BR_SETTINGS(X) \
    X(enabled, 1, 0, 1) \
    X(show_box, 1, 0, 1) \
    X(show_skeleton, 1, 0, 1) \
    X(show_name, 1, 0, 1) \
    X(show_role, 1, 0, 1) \
    X(show_armor, 1, 0, 1) \
    X(show_distance, 1, 0, 1) \
    X(show_weapon, 1, 0, 1) \
    X(show_weapon_icon, 0, 0, 1) \
    X(show_head, 1, 0, 1) \
    X(show_self, 0, 0, 1) \
    X(show_clan, 1, 0, 1) \
    X(show_police, 1, 0, 1) \
    X(cham_on, 0, 0, 1) \
    X(max_distance, 30000, 0, 200000) \
    X(skel_distance, 15000, 0, 200000) \
    X(line_w, 2, 1, 4) \
    X(skel_line_w, 10, 2, 40) \
    X(esp_outline, 1, 0, 1) \
    X(radar_on, 1, 0, 1) \
    X(radar_range, 150, 25, 500) \
    X(aa_on, 0, 0, 1) \
    X(aa_mode, 0, 0, 1) \
    X(aa_show_fov, 1, 0, 1) \
    X(aa_fov_px, 250, 30, 600) \
    X(aa_key, 0x05, 1, 254) \
    X(aa_smooth, 2, 0, 10) \
    X(aa_aim_cal, 100, 10, 2000) \
    X(aa_dist, 0, 0, 1000) \
    X(aa_target_clan, 0, 0, 1) \
    X(aa_target_police, 0, 0, 1) \
    X(aa_target_dead, 0, 0, 1) \
    X(aa_bone, 1, 0, 9) \
    X(aa_los_on, 0, 0, 1) \
    X(aa_closest_first, 1, 0, 1) \
    X(show_loot, 0, 0, 1) \
    X(show_loot_nodes, 0, 0, 1) \
    X(loot_tier_none, 1, 0, 1) \
    X(loot_tier_common, 1, 0, 1) \
    X(loot_tier_uncommon, 1, 0, 1) \
    X(loot_tier_rare, 1, 0, 1) \
    X(loot_tier_epic, 1, 0, 1) \
    X(loot_tier_legendary, 1, 0, 1) \
    X(loot_tier_exotic, 1, 0, 1) \
    X(vehicle_chams, 0, 0, 1) \
    X(show_containers, 0, 0, 1) \
    X(show_doors, 0, 0, 1) \
    X(show_dropped_loot, 0, 0, 1) \
    X(show_vehicle_loot, 0, 0, 1) \
    X(radar_world, 0, 0, 1) \
    X(show_crouch, 0, 0, 1) \
    X(show_health, 0, 0, 1) \
    X(show_healthbar, 0, 0, 1) \
    X(esp_pos_name, 0, 0, 3) \
    X(esp_pos_role, 0, 0, 3) \
    X(esp_pos_dist, 1, 0, 3) \
    X(esp_pos_weap, 1, 0, 3) \
    X(esp_pos_hp, 1, 0, 3) \
    X(esp_pos_armor, 3, 0, 3) \
    X(esp_pos_crouch, 1, 0, 3) \
    X(esp_pos_hpbar, 2, 0, 3) \
    X(esp_ord_name, 1, 0, 7) \
    X(esp_ord_role, 0, 0, 7) \
    X(esp_ord_dist, 0, 0, 7) \
    X(esp_ord_weap, 1, 0, 7) \
    X(esp_ord_hp, 2, 0, 7) \
    X(esp_ord_armor, 0, 0, 7) \
    X(esp_ord_crouch, 3, 0, 7) \
    X(show_vehicle_markers, 0, 0, 1) \
    X(show_vehicle_occupants, 0, 0, 1) \
    X(rcs_on, 0, 0, 1) \
    X(rcs_ads_only, 1, 0, 1) \
    X(rcs_pitch, 65, 0, 100) \
    X(rcs_yaw, 35, 0, 100) \
    X(rcs_smooth, 5, 1, 10) \
    X(rcs_delay_ms, 25, 0, 200) \
    X(norecoil_on, 0, 0, 1) \
    X(norecoil_strength, 100, 10, 200) \
    X(fov_changer_on, 0, 0, 1) \
    X(fov_value, 90, 50, 140) \
    X(freecam_on, 0, 0, 1) \
    X(freecam_speed, 20, 5, 80) \
    X(sky_changer_on, 0, 0, 1) \
    X(sky_preset, 0, 0, 5) \
    X(sky_intensity, 100, 10, 300) \
    X(sky_no_fog, 0, 0, 1) \
    X(fov_arrows_on, 0, 0, 1) \
    X(fov_arrows_range, 150, 25, 500) \
    X(fov_arrows_radius, 140, 60, 400) \
    X(fov_arrows_size, 115, 60, 220) \
    X(fov_arrows_weapons, 0, 0, 1) \
    X(trig_on, 0, 0, 1) \
    X(trig_always_on, 0, 0, 1) \
    X(trig_key, 0x06, 1, 254) \
    X(trig_delay_ms, 15, 0, 200) \
    X(trig_burst_ms, 55, 20, 250) \
    X(trig_max_dist, 150, 0, 500) \
    X(trig_los_on, 1, 0, 1) \
    X(trig_hitbox_pad, 0, -40, 60) \
    X(trig_spread_gate, 35, 0, 100) \
    X(trig_reload_hold, 1, 0, 1) \
    X(no_spread_on, 0, 0, 1) \
    X(model_changer_on, 0, 0, 1) \
    X(model_body_idx, -1, -1, 511) \
    X(model_head_idx, -1, -1, 511) \
    X(model_mask_idx, -1, -1, 511) \
    X(model_bag_idx, -1, -1, 511) \
    X(model_hair_idx, -1, -1, 511) \
    X(fps_boost_on, 0, 0, 1) \
    X(fps_boost_level, 1, 1, 2) \
    X(show_fps, 0, 0, 1) \
    X(instant_loot, 1, 0, 1) \
    X(streamproof, 0, 0, 1) \
    X(nv_overlay_hook, 1, 0, 1) \
    X(crosshair_on, 0, 0, 1) \
    X(crosshair_style, 0, 0, 5) \
    X(crosshair_size, 14, 4, 60) \
    X(crosshair_thick, 2, 1, 5) \
    X(crosshair_gap, 4, 0, 20) \
    X(crosshair_outline, 1, 0, 1) \
    X(crosshair_spin, 1, 0, 1) \
    X(crosshair_spin_speed, 320, 45, 720) \
    X(kb_menu, 0xA1, 1, 254) \
    X(kb_quit, 0x23, 0, 254) \
    X(kb_esp, 0, 0, 254) \
    X(kb_freecam, 0, 0, 254) \
    X(kb_fov_changer, 0, 0, 254) \
    X(kb_sky_changer, 0, 0, 254) \
    X(kb_chams, 0, 0, 254) \
    X(kb_crosshair, 0, 0, 254) \
    X(kb_trig, 0, 0, 254) \
    X(kb_rcs, 0, 0, 254) \
    X(kb_instant_loot, 0, 0, 254) \
    X(kb_streamproof, 0, 0, 254)

typedef struct BR_Config {
    unsigned int magic, version;
#define BR_DECLARE(field, initial, minimum, maximum) int field;
    BR_SETTINGS(BR_DECLARE)
#undef BR_DECLARE
    struct { unsigned char rgb[3]; } color[BR_COLOR_COUNT];

    int menu_open;
    int telem_targets;
    int telem_game_pid;
    int telem_cham_n;
    int telem_los_state; /* 0 off, 1 loading/stale, 2 ready */

#ifdef RR_PORT_DIAGNOSTICS
    int show_vehicles;
#endif
} BR_Config;

/* Unrecognized values use the same no-rarity bucket as the loot renderer. */
static int br_loot_rarity_visible(const BR_Config* config, int rarity) {
    switch (rarity) {
        case 1: return config->loot_tier_common;
        case 2: return config->loot_tier_uncommon;
        case 3: return config->loot_tier_rare;
        case 4: return config->loot_tier_epic;
        case 5: return config->loot_tier_legendary;
        case 6: return config->loot_tier_exotic;
        default: return config->loot_tier_none;
    }
}

BR_Config* br_get(void);
int br_config_set(BR_Config* config, const char* key, int value);
int br_config_get(const BR_Config* config, const char* key, int* out_is_bool);
int br_config_save(void);
int br_config_load(void);

void br_notify_push(const char* text, int kind); /* kind: 0=info, 1=enabled, 2=disabled */

int br_start_menu(void);
void br_stop_menu(void);
void br_set_menu_visible(int visible);
void br_request_toggle(void);
void br_request_unload(void);
int  br_menu_ready(void);
void br_set_game_state(void* game_hwnd, int game_active);
void br_set_standalone_menu(int standalone);

typedef struct RR_PLAYER RR_PLAYER;

typedef struct BR_Friend {
    char name[BR_FRIEND_NAME_MAX];
    char alias[BR_FRIEND_NAME_MAX];
    int64_t public_id;
    uint64_t eos_hash;
    int32_t entity_id;
    int use_color;
    unsigned char rgb[3];
} BR_Friend;

typedef struct BR_PlayerSummary {
    char name[BR_FRIEND_NAME_MAX];
    char role[20];
    float dist;
    int32_t id;
    int64_t public_id;
    uint64_t eos_hash;
    int dead;
    int relationships;
    int is_friend;
    int use_color;
    unsigned char rgb[3];
} BR_PlayerSummary;

int  br_friend_find(const char* name, int* out_use_color, unsigned char out_rgb[3]);
int  br_friend_match_identity(const char* name, int32_t id, int64_t public_id, uint64_t eos_hash,
                              int* out_use_color, unsigned char out_rgb[3]);
int  br_friend_match_player(const RR_PLAYER* player, int* out_use_color, unsigned char out_rgb[3]);
int  br_friend_upsert(const char* name, int use_color, const unsigned char rgb[3]);
int  br_friend_upsert_ex(const char* name, int32_t entity_id, int64_t public_id, uint64_t eos_hash,
                         int use_color, const unsigned char rgb[3]);
int  br_friend_remove(const char* name);
int  br_friend_remove_ex(const char* name, int32_t entity_id, int64_t public_id, uint64_t eos_hash);
void br_friend_clear(void);
int  br_friends_snapshot(BR_Friend* out, int max);
unsigned int br_friends_gen(void);
int  br_live_players(BR_PlayerSummary* out, int max);

#ifdef __cplusplus
}
#endif
#endif
