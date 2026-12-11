/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_TYPES_H
#define BEAMGATE_TYPES_H

/* Shared vocabulary of the portable core. Every time value is a simulation
 * tick (long); nothing here knows about wall-clock time. */

typedef enum { BG_MODE_NONE = 0, BG_MODE_X, BG_MODE_E, BG_MODE_COUNT } bg_mode;

/* Turntable positions: what physically sits in the beam path. */
typedef enum { BG_TT_FIELD_LIGHT = 0, BG_TT_XRAY, BG_TT_ELECTRON, BG_TT_COUNT } bg_tt;

/* Roles of the beamgate design. On QNX each role is a separate process. */
typedef enum {
    BG_ROLE_CONSOLE = 0,
    BG_ROLE_VERIFY,
    BG_ROLE_INTERLOCK,
    BG_ROLE_DOSE_A,
    BG_ROLE_DOSE_B,
    BG_ROLE_HW,
    BG_ROLE_COUNT
} bg_role;

#define BG_ROLE_BIT(r) (1u << (unsigned)(r))
#define BG_ROLES_ALL ((1u << (unsigned)BG_ROLE_COUNT) - 1u)

/* Why the interlock refuses or stops the beam. BG_R_OK = permitted.
 * BG_R_DOSE_COMPLETE is the normal end of a treatment, not a block. */
typedef enum {
    BG_R_OK = 0,
    BG_R_NO_RX,
    BG_R_RX_MISMATCH,
    BG_R_HW_MOVING,
    BG_R_TOKEN_MISSING,
    BG_R_TOKEN_REPLAYED,
    BG_R_TOKEN_EXPIRED,
    BG_R_TOKEN_STALE,
    BG_R_HEARTBEAT,
    BG_R_FAULT,
    BG_R_DOSE_DISAGREE,
    BG_R_DOSE_COMPLETE,
    BG_R_SEQ_EXHAUSTED, /* verify has used every token number; it never wraps */
    BG_R_NOT_INTERLOCK, /* a process other than the interlock tried to drive the beam */
    BG_R_STOPPED,       /* the operator pressed stop (scenario outcome, not a rule) */
    BG_R_INCOMPLETE,    /* the scenario ended before a full dose (outcome, not a rule) */
    BG_R_COUNT
} bg_reason;

/* What the simulated physics says happened, independent of any software check. */
typedef enum {
    BG_HZ_NONE = 0,
    BG_HZ_NO_TARGET,      /* X-ray beam current with no target in the beam path */
    BG_HZ_WRONG_POSITION, /* beam with turntable not matching the beam mode */
    BG_HZ_MAGNET,         /* beam energy differs from the bending magnet setting */
    BG_HZ_MOTION,         /* beam while turntable or magnets still move */
    BG_HZ_OVERDOSE,       /* delivered dose above prescription + tolerance */
    BG_HZ_COUNT
} bg_hazard;

typedef enum { BG_OUT_DELIVERED = 0, BG_OUT_BLOCKED, BG_OUT_UNSAFE, BG_OUT_COUNT } bg_outcome;

typedef enum { BG_DESIGN_ANY = -1, BG_DESIGN_LEGACY = 0, BG_DESIGN_BEAMGATE, BG_DESIGN_COUNT } bg_design;

/* Prescription as entered by the operator. */
typedef struct {
    bg_mode mode;
    long energy; /* MeV */
    long dose;   /* dose units */
} bg_rx;

/* Name tables (names.c). Return NULL for out-of-range values; the parse
 * functions return -1 for unknown names. */
const char *bg_mode_name(bg_mode m);
const char *bg_tt_name(bg_tt t);
const char *bg_role_name(bg_role r);
const char *bg_reason_name(bg_reason r);
const char *bg_hazard_name(bg_hazard h);
const char *bg_outcome_name(bg_outcome o);
const char *bg_design_name(bg_design d);
int bg_mode_parse(const char *s);
int bg_role_parse(const char *s);
int bg_reason_parse(const char *s);
int bg_hazard_parse(const char *s);
int bg_outcome_parse(const char *s);
int bg_design_parse(const char *s);

#endif
