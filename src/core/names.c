/* SPDX-License-Identifier: Apache-2.0 */
/* The one place where enum values meet their text names (scenarios, events, config). */
#include <string.h>

#include "beamgate/types.h"

static const char *const MODE[BG_MODE_COUNT] = {"none", "X", "E"};
static const char *const TT[BG_TT_COUNT] = {"field-light", "xray-target", "electron-scan"};
static const char *const ROLE[BG_ROLE_COUNT] = {"console", "verify", "interlock",
                                                "dose-a",  "dose-b", "hw"};
static const char *const REASON[BG_R_COUNT] = {
    "ok",           "no-rx",         "rx-mismatch", "hw-moving",
    "token-missing", "token-replayed", "token-expired", "token-stale",
    "heartbeat",    "fault",         "dose-disagree", "dose-complete", "seq-exhausted",
    "not-interlock", "operator-stop", "incomplete"};
static const char *const HAZARD[BG_HZ_COUNT] = {"none",   "no-target", "wrong-position",
                                                "magnet", "motion",    "overdose"};
static const char *const OUTCOME[BG_OUT_COUNT] = {"DELIVERED", "BLOCKED", "UNSAFE"};
static const char *const DESIGN[BG_DESIGN_COUNT] = {"legacy", "beamgate"};

static const char *pick(const char *const *tab, int n, int v)
{
    return (v >= 0 && v < n) ? tab[v] : NULL;
}

static int find(const char *const *tab, int n, const char *s)
{
    if (s == NULL)
        return -1;
    for (int i = 0; i < n; i++)
        if (strcmp(tab[i], s) == 0)
            return i;
    return -1;
}

const char *bg_mode_name(bg_mode m) { return pick(MODE, BG_MODE_COUNT, (int)m); }
const char *bg_tt_name(bg_tt t) { return pick(TT, BG_TT_COUNT, (int)t); }
const char *bg_role_name(bg_role r) { return pick(ROLE, BG_ROLE_COUNT, (int)r); }
const char *bg_reason_name(bg_reason r) { return pick(REASON, BG_R_COUNT, (int)r); }
const char *bg_hazard_name(bg_hazard h) { return pick(HAZARD, BG_HZ_COUNT, (int)h); }
const char *bg_outcome_name(bg_outcome o) { return pick(OUTCOME, BG_OUT_COUNT, (int)o); }
const char *bg_design_name(bg_design d) { return pick(DESIGN, BG_DESIGN_COUNT, (int)d); }

/* "none" is not a mode an operator can select. */
int bg_mode_parse(const char *s)
{
    int m = find(MODE, BG_MODE_COUNT, s);
    return m == BG_MODE_NONE ? -1 : m;
}
int bg_role_parse(const char *s) { return find(ROLE, BG_ROLE_COUNT, s); }
int bg_reason_parse(const char *s) { return find(REASON, BG_R_COUNT, s); }
int bg_hazard_parse(const char *s) { return find(HAZARD, BG_HZ_COUNT, s); }
int bg_outcome_parse(const char *s) { return find(OUTCOME, BG_OUT_COUNT, s); }
int bg_design_parse(const char *s) { return find(DESIGN, BG_DESIGN_COUNT, s); }
