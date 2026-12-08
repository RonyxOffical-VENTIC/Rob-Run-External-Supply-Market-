/* rr_sky.cpp - Real in-game SkySettings changer (replaces 2D overlay sky).
 *
 * Uses LocationScreenViewModel (BattleEntitiesUpdater + 0xE0) -> SkyController (+0x40)
 * -> SkySettings (+0x20) via kernel rr_read / rr_write. Saves a complete backup of
 * original SkySettings on first attach and restores it when disabled.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>

extern "C" {
#include "rr_mem.h"
#include "rr_unity.h"
#include "rr_game.h"
#include "menu_bridge.h"
#include "robrun_sdk_offsets.h"
}

namespace {

struct SkyColor { float r, g, b, a; };

/* Centralized SDK offsets mapped directly from robrun_sdk_offsets.h */
constexpr uint16_t OFF_BEU_LOC_VM          = RR_OFF_VIEWS_LOC_VM;
constexpr uint16_t OFF_LOCVM_SKYCTL        = RR_OFF_LOCVM_SKYCTL;
constexpr uint16_t OFF_SKYCTL_SETTINGS     = RR_OFF_SKYCTL_SETTINGS;

constexpr uint16_t OFF_SKY_COLOR           = RR_OFF_SKY_COLOR;
constexpr uint16_t OFF_SKY_LOWER_COLOR     = RR_OFF_SKY_LOWER;
constexpr uint16_t OFF_SUN_COLOR           = RR_OFF_SUN_COLOR;
constexpr uint16_t OFF_SUN_SCALE           = RR_OFF_SUN_SCALE;
constexpr uint16_t OFF_SUN_GLOW_SIZE       = RR_OFF_SUN_GLOW_SIZE;
constexpr uint16_t OFF_SUN_GLOW_INTENSITY  = RR_OFF_SUN_GLOW_INT;

constexpr uint16_t OFF_AMB_GROUND          = RR_OFF_AMB_GROUND;
constexpr uint16_t OFF_AMB_EQUATOR         = RR_OFF_AMB_EQUATOR;
constexpr uint16_t OFF_AMB_SKY             = RR_OFF_AMB_SKY;
constexpr uint16_t OFF_AMB_INTENSITY       = RR_OFF_AMB_INT;

constexpr uint16_t OFF_ENABLE_FOG          = RR_OFF_FOG_ENABLE;
constexpr uint16_t OFF_FOG_COLOR           = RR_OFF_FOG_COLOR;
constexpr uint16_t OFF_FOG_COLOR_OBJ       = RR_OFF_FOG_COLOR_OBJ;
constexpr uint16_t OFF_FOG_DENSITY1        = RR_OFF_FOG_DENS1;
constexpr uint16_t OFF_FOG_MAX_OPACITY1    = RR_OFF_FOG_MAXOP1;
constexpr uint16_t OFF_ENABLE_FOG2         = RR_OFF_FOG2_ENABLE;
constexpr uint16_t OFF_ENABLE_FAR_FOG      = RR_OFF_FAR_FOG_ENABLE;

struct SkyBackup {
    uint64_t settings_addr = 0;
    bool     valid = false;
    SkyColor sky_color{};
    SkyColor sky_lower{};
    SkyColor sun_color{};
    float    sun_scale = 1.0f;
    float    sun_glow_size = 1.0f;
    float    sun_glow_intensity = 1.0f;
    SkyColor amb_sky{};
    SkyColor amb_equator{};
    SkyColor amb_ground{};
    float    amb_intensity = 1.0f;
    uint8_t  enable_fog = 1;
    uint8_t  enable_fog2 = 0;
    uint8_t  enable_far_fog = 0;
    SkyColor fog_color{};
    SkyColor fog_color_obj{};
    float    fog_density1 = 0.0f;
    float    fog_max_opacity1 = 1.0f;
};

static SkyBackup g_bak;
static bool      g_applied = false;
static int       g_last_preset = -1;
static int       g_last_intensity = -1;
static int       g_last_nofog = -1;
static uint32_t  g_last_custom_rgb = 0;
static DWORD     g_last_tick = 0;

template<typename T>
static inline bool r_val(uint64_t addr, T* out) {
    T v{};
    if (!rr_read(addr, &v, sizeof(T))) return false;
    *out = v;
    return true;
}

template<typename T>
static inline void w_val(uint64_t addr, const T& v) {
    rr_write(addr, &v, sizeof(T));
}

static uint64_t find_sky_settings(void) {
    uint64_t beu = rr_game_views_updater();
    if (!u_is(beu, "BattleEntitiesUpdater")) return 0;
    uint64_t loc_vm = rr_u64(beu + OFF_BEU_LOC_VM);
    if (!PL(loc_vm)) return 0;
    uint64_t sky_ctl = rr_u64(loc_vm + OFF_LOCVM_SKYCTL);
    if (!PL(sky_ctl)) return 0;
    uint64_t settings = rr_u64(sky_ctl + OFF_SKYCTL_SETTINGS);
    return PL(settings) ? settings : 0;
}

static void save_backup(uint64_t s) {
    SkyBackup tmp;
    tmp.settings_addr = s;
    if (!r_val(s + OFF_SKY_COLOR, &tmp.sky_color) ||
        !r_val(s + OFF_SKY_LOWER_COLOR, &tmp.sky_lower) ||
        !r_val(s + OFF_SUN_COLOR, &tmp.sun_color) ||
        !r_val(s + OFF_SUN_SCALE, &tmp.sun_scale) ||
        !r_val(s + OFF_SUN_GLOW_SIZE, &tmp.sun_glow_size) ||
        !r_val(s + OFF_SUN_GLOW_INTENSITY, &tmp.sun_glow_intensity) ||
        !r_val(s + OFF_AMB_SKY, &tmp.amb_sky) ||
        !r_val(s + OFF_AMB_EQUATOR, &tmp.amb_equator) ||
        !r_val(s + OFF_AMB_GROUND, &tmp.amb_ground) ||
        !r_val(s + OFF_AMB_INTENSITY, &tmp.amb_intensity) ||
        !r_val(s + OFF_ENABLE_FOG, &tmp.enable_fog) ||
        !r_val(s + OFF_ENABLE_FOG2, &tmp.enable_fog2) ||
        !r_val(s + OFF_ENABLE_FAR_FOG, &tmp.enable_far_fog) ||
        !r_val(s + OFF_FOG_COLOR, &tmp.fog_color) ||
        !r_val(s + OFF_FOG_COLOR_OBJ, &tmp.fog_color_obj) ||
        !r_val(s + OFF_FOG_DENSITY1, &tmp.fog_density1) ||
        !r_val(s + OFF_FOG_MAX_OPACITY1, &tmp.fog_max_opacity1)) {
        g_bak.valid = false;
        return;
    }
    tmp.valid = true;
    g_bak = tmp;
}

static void restore_backup(void) {
    if (!g_bak.valid || !PL(g_bak.settings_addr)) return;
    uint64_t s = g_bak.settings_addr;
    w_val(s + OFF_SKY_COLOR,          g_bak.sky_color);
    w_val(s + OFF_SKY_LOWER_COLOR,    g_bak.sky_lower);
    w_val(s + OFF_SUN_COLOR,          g_bak.sun_color);
    w_val(s + OFF_SUN_SCALE,          g_bak.sun_scale);
    w_val(s + OFF_SUN_GLOW_SIZE,      g_bak.sun_glow_size);
    w_val(s + OFF_SUN_GLOW_INTENSITY, g_bak.sun_glow_intensity);
    w_val(s + OFF_AMB_SKY,            g_bak.amb_sky);
    w_val(s + OFF_AMB_EQUATOR,        g_bak.amb_equator);
    w_val(s + OFF_AMB_GROUND,         g_bak.amb_ground);
    w_val(s + OFF_AMB_INTENSITY,      g_bak.amb_intensity);
    w_val(s + OFF_ENABLE_FOG,         g_bak.enable_fog);
    w_val(s + OFF_ENABLE_FOG2,        g_bak.enable_fog2);
    w_val(s + OFF_ENABLE_FAR_FOG,     g_bak.enable_far_fog);
    w_val(s + OFF_FOG_COLOR,          g_bak.fog_color);
    w_val(s + OFF_FOG_COLOR_OBJ,      g_bak.fog_color_obj);
    w_val(s + OFF_FOG_DENSITY1,       g_bak.fog_density1);
    w_val(s + OFF_FOG_MAX_OPACITY1,   g_bak.fog_max_opacity1);
    g_applied = false;
}

static void apply_sky(uint64_t s, const BR_Config* cfg) {
    float mult = (float)cfg->sky_intensity / 100.0f;
    if (mult < 0.1f) mult = 0.1f;
    if (mult > 3.0f) mult = 3.0f;

    switch (cfg->sky_preset) {
    case 1: /* Sunset */
        w_val(s + OFF_SKY_COLOR,          SkyColor{ 0.9f, 0.4f, 0.15f, 1.0f });
        w_val(s + OFF_SKY_LOWER_COLOR,    SkyColor{ 0.3f, 0.1f, 0.05f, 1.0f });
        w_val(s + OFF_SUN_COLOR,          SkyColor{ 1.0f, 0.6f, 0.2f, 1.0f });
        w_val(s + OFF_SUN_SCALE,          1.5f);
        w_val(s + OFF_SUN_GLOW_INTENSITY, 2.5f * mult);
        w_val(s + OFF_SUN_GLOW_SIZE,      3.0f);
        w_val(s + OFF_AMB_SKY,            SkyColor{ 0.6f, 0.3f, 0.15f, 1.0f });
        w_val(s + OFF_AMB_EQUATOR,        SkyColor{ 0.5f, 0.25f, 0.1f, 1.0f });
        w_val(s + OFF_AMB_GROUND,         SkyColor{ 0.2f, 0.1f, 0.05f, 1.0f });
        w_val(s + OFF_AMB_INTENSITY,      0.9f * mult);
        w_val(s + OFF_FOG_COLOR,          SkyColor{ 0.8f, 0.35f, 0.12f, 1.0f });
        w_val(s + OFF_FOG_COLOR_OBJ,      SkyColor{ 0.7f, 0.3f, 0.1f, 1.0f });
        w_val(s + OFF_FOG_DENSITY1,       0.003f);
        break;
    case 2: /* Blood Red */
        w_val(s + OFF_SKY_COLOR,          SkyColor{ 0.4f, 0.02f, 0.02f, 1.0f });
        w_val(s + OFF_SKY_LOWER_COLOR,    SkyColor{ 0.15f, 0.0f, 0.0f, 1.0f });
        w_val(s + OFF_SUN_COLOR,          SkyColor{ 1.0f, 0.1f, 0.05f, 1.0f });
        w_val(s + OFF_SUN_SCALE,          1.2f);
        w_val(s + OFF_SUN_GLOW_INTENSITY, 3.0f * mult);
        w_val(s + OFF_AMB_SKY,            SkyColor{ 0.3f, 0.02f, 0.02f, 1.0f });
        w_val(s + OFF_AMB_EQUATOR,        SkyColor{ 0.2f, 0.01f, 0.01f, 1.0f });
        w_val(s + OFF_AMB_GROUND,         SkyColor{ 0.1f, 0.0f, 0.0f, 1.0f });
        w_val(s + OFF_AMB_INTENSITY,      0.5f * mult);
        w_val(s + OFF_FOG_COLOR,          SkyColor{ 0.3f, 0.02f, 0.02f, 1.0f });
        w_val(s + OFF_FOG_COLOR_OBJ,      SkyColor{ 0.25f, 0.02f, 0.02f, 1.0f });
        w_val(s + OFF_FOG_DENSITY1,       0.005f);
        break;
    case 3: /* Neon / Cyberpunk */
        w_val(s + OFF_SKY_COLOR,          SkyColor{ 0.05f, 0.0f, 0.15f, 1.0f });
        w_val(s + OFF_SKY_LOWER_COLOR,    SkyColor{ 0.02f, 0.0f, 0.08f, 1.0f });
        w_val(s + OFF_SUN_COLOR,          SkyColor{ 0.8f, 0.0f, 1.0f, 1.0f });
        w_val(s + OFF_SUN_SCALE,          0.8f);
        w_val(s + OFF_SUN_GLOW_INTENSITY, 4.0f * mult);
        w_val(s + OFF_SUN_GLOW_SIZE,      5.0f);
        w_val(s + OFF_AMB_SKY,            SkyColor{ 0.1f, 0.0f, 0.2f, 1.0f });
        w_val(s + OFF_AMB_EQUATOR,        SkyColor{ 0.0f, 0.1f, 0.15f, 1.0f });
        w_val(s + OFF_AMB_GROUND,         SkyColor{ 0.05f, 0.0f, 0.1f, 1.0f });
        w_val(s + OFF_AMB_INTENSITY,      0.6f * mult);
        w_val(s + OFF_FOG_COLOR,          SkyColor{ 0.05f, 0.0f, 0.12f, 1.0f });
        w_val(s + OFF_FOG_COLOR_OBJ,      SkyColor{ 0.04f, 0.0f, 0.1f, 1.0f });
        w_val(s + OFF_FOG_DENSITY1,       0.006f);
        break;
    case 4: /* Bright Day */
        w_val(s + OFF_SKY_COLOR,          SkyColor{ 0.4f, 0.6f, 1.0f, 1.0f });
        w_val(s + OFF_SKY_LOWER_COLOR,    SkyColor{ 0.6f, 0.7f, 0.85f, 1.0f });
        w_val(s + OFF_SUN_COLOR,          SkyColor{ 1.0f, 0.95f, 0.85f, 1.0f });
        w_val(s + OFF_SUN_SCALE,          1.0f);
        w_val(s + OFF_SUN_GLOW_INTENSITY, 1.0f * mult);
        w_val(s + OFF_AMB_SKY,            SkyColor{ 0.5f, 0.6f, 0.8f, 1.0f });
        w_val(s + OFF_AMB_EQUATOR,        SkyColor{ 0.45f, 0.5f, 0.6f, 1.0f });
        w_val(s + OFF_AMB_GROUND,         SkyColor{ 0.3f, 0.3f, 0.35f, 1.0f });
        w_val(s + OFF_AMB_INTENSITY,      1.2f * mult);
        w_val(s + OFF_FOG_COLOR,          SkyColor{ 0.6f, 0.7f, 0.85f, 1.0f });
        w_val(s + OFF_FOG_COLOR_OBJ,      SkyColor{ 0.55f, 0.65f, 0.8f, 1.0f });
        w_val(s + OFF_FOG_DENSITY1,       0.001f);
        break;
    case 5: { /* Custom Sky Color (slot 13) */
        const unsigned char* c = cfg->color[13].rgb;
        float r = (float)c[0] / 255.0f;
        float g = (float)c[1] / 255.0f;
        float b = (float)c[2] / 255.0f;
        w_val(s + OFF_SKY_COLOR,          SkyColor{ r, g, b, 1.0f });
        w_val(s + OFF_SKY_LOWER_COLOR,    SkyColor{ r * 0.3f, g * 0.3f, b * 0.3f, 1.0f });
        w_val(s + OFF_SUN_COLOR,          SkyColor{ r, g, b, 1.0f });
        w_val(s + OFF_SUN_GLOW_INTENSITY, 1.5f * mult);
        w_val(s + OFF_AMB_SKY,            SkyColor{ r * 0.6f, g * 0.6f, b * 0.6f, 1.0f });
        w_val(s + OFF_AMB_EQUATOR,        SkyColor{ r * 0.3f, g * 0.3f, b * 0.3f, 1.0f });
        w_val(s + OFF_AMB_GROUND,         SkyColor{ r * 0.15f, g * 0.15f, b * 0.15f, 1.0f });
        w_val(s + OFF_AMB_INTENSITY,      0.85f * mult);
        w_val(s + OFF_FOG_COLOR,          SkyColor{ r * 0.3f, g * 0.3f, b * 0.3f, 1.0f });
        w_val(s + OFF_FOG_COLOR_OBJ,      SkyColor{ r * 0.3f, g * 0.3f, b * 0.3f, 1.0f });
        break;
    }
    default: /* 0: Midnight */
        w_val(s + OFF_SKY_COLOR,          SkyColor{ 0.01f, 0.01f, 0.04f, 1.0f });
        w_val(s + OFF_SKY_LOWER_COLOR,    SkyColor{ 0.005f, 0.005f, 0.02f, 1.0f });
        w_val(s + OFF_SUN_COLOR,          SkyColor{ 0.4f, 0.45f, 0.6f, 1.0f });
        w_val(s + OFF_SUN_SCALE,          0.3f);
        w_val(s + OFF_SUN_GLOW_INTENSITY, 0.1f * mult);
        w_val(s + OFF_AMB_SKY,            SkyColor{ 0.02f, 0.02f, 0.06f, 1.0f });
        w_val(s + OFF_AMB_EQUATOR,        SkyColor{ 0.015f, 0.015f, 0.04f, 1.0f });
        w_val(s + OFF_AMB_GROUND,         SkyColor{ 0.01f, 0.01f, 0.02f, 1.0f });
        w_val(s + OFF_AMB_INTENSITY,      0.15f * mult);
        w_val(s + OFF_FOG_COLOR,          SkyColor{ 0.01f, 0.01f, 0.03f, 1.0f });
        w_val(s + OFF_FOG_COLOR_OBJ,      SkyColor{ 0.01f, 0.01f, 0.03f, 1.0f });
        w_val(s + OFF_FOG_DENSITY1,       0.008f);
        break;
    }

    if (cfg->sky_no_fog) {
        w_val<uint8_t>(s + OFF_ENABLE_FOG, 0);
        w_val<uint8_t>(s + OFF_ENABLE_FAR_FOG, 0);
        w_val<uint8_t>(s + OFF_ENABLE_FOG2, 0);
        w_val<float>(s + OFF_FOG_DENSITY1, 0.0f);
        w_val<float>(s + OFF_FOG_MAX_OPACITY1, 0.0f);
    } else if (g_bak.valid) {
        w_val<uint8_t>(s + OFF_ENABLE_FOG, g_bak.enable_fog);
        w_val<uint8_t>(s + OFF_ENABLE_FAR_FOG, g_bak.enable_far_fog);
        w_val<uint8_t>(s + OFF_ENABLE_FOG2, g_bak.enable_fog2);
        w_val<float>(s + OFF_FOG_MAX_OPACITY1, g_bak.fog_max_opacity1);
    }
}

} /* namespace */

extern "C" void rr_sky_tick(void) {
    DWORD now = GetTickCount();
    if (now - g_last_tick < 200) return;
    g_last_tick = now;

    BR_Config* cfg = br_get();
    if (!cfg) return;

    uint64_t settings = find_sky_settings();
    if (!settings) {
        g_bak.valid = false;
        g_applied = false;
        return;
    }

    if (!g_bak.valid || g_bak.settings_addr != settings) {
        save_backup(settings);
        g_applied = false;
        g_last_preset = -1;
    }

    if (!cfg->sky_changer_on) {
        if (g_applied) restore_backup();
        return;
    }

    uint32_t crgb = ((uint32_t)cfg->color[13].rgb[0] << 16) |
                    ((uint32_t)cfg->color[13].rgb[1] << 8)  |
                    (uint32_t)cfg->color[13].rgb[2];

    if (!g_applied || g_last_preset != cfg->sky_preset ||
        g_last_intensity != cfg->sky_intensity ||
        g_last_nofog != cfg->sky_no_fog ||
        (cfg->sky_preset == 5 && g_last_custom_rgb != crgb)) {
        apply_sky(settings, cfg);
        g_applied = true;
        g_last_preset = cfg->sky_preset;
        g_last_intensity = cfg->sky_intensity;
        g_last_nofog = cfg->sky_no_fog;
        g_last_custom_rgb = crgb;
    }
}
