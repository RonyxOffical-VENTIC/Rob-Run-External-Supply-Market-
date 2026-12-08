#ifndef RR_BYPASS_H
#define RR_BYPASS_H

/* ------------------------------------------------------------------
 * Build-dependent values. Every line carries kind / build / source /
 * verification tier. Nothing here is a "typical" or "common" value.
 *
 * [rva 0x819B120 | build robrun_live_latest | robrun_all_offsets.txt line 959 | from dump, NOT verified live]
 * [field +0x10 bool HasAntiCheat | build robrun_live_latest | dump.cs line 464709 | from dump, NOT verified live]
 * [pe_preferred_base 0x180000000 | build robrun_live_latest | offsets/robrun_offsets.json | from dump]
 *
 * Gate: if the module base cannot be read or the TypeInfo scan finds no
 * instance, the tool prints one line and exits with code 1. No other
 * feature is disabled by that failure.
 * ------------------------------------------------------------------ */

#include <stdint.h>

#define RR_TI_EOS_GLOBAL_MODEL 0x819B120ULL
#define RR_OFF_HAS_ANTICHEAT   0x10u

/* Scan bounds. Not game-dependent: these only cap the walk. */
#define RR_MAX_REGIONS   8192u
#define RR_SCAN_LIMIT    0x80000000ULL

#define RR_MODE_PATCH    0
#define RR_MODE_SCAN     1

typedef struct _RR_RESULT {
    int     patched;
    int     candidates;
    int     regions;
    uint64_t module_base;
} RR_RESULT;

int rr_bypass_run(int mode, RR_RESULT* out);

#endif /* RR_BYPASS_H */
