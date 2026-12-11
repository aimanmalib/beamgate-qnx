/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_SCENARIO_H
#define BEAMGATE_SCENARIO_H

#include "beamgate/types.h"

/* Scenario files (*.scn), one directive per line, '#' starts a comment:
 *   name <id>                         required, [a-z0-9-] only
 *   end <tick>                        required, after the last step
 *   @<tick> key mode <X|E>            operator keystrokes
 *   @<tick> key energy <n> | dose <n>
 *   @<tick> key confirm | beam | stop
 *   @<tick> fault <kill|stall|corrupt> <role>
 *   @<tick> fault forge <role>        role tries to switch the beam on itself
 *                                     (console, verify, dose-a or dose-b)
 *   expect [legacy|beamgate] <DELIVERED | BLOCKED <reason> | UNSAFE <hazard>>
 * Steps are in non-decreasing tick order. At most one expect per design. */

#define BG_SCN_MAX_STEPS 512
#define BG_SCN_MAX_BYTES 65536

typedef enum { BG_KEY_MODE = 0, BG_KEY_ENERGY, BG_KEY_DOSE, BG_KEY_CONFIRM, BG_KEY_BEAM, BG_KEY_STOP, BG_KEY_COUNT } bg_key;
typedef enum { BG_FAULT_KILL = 0, BG_FAULT_STALL, BG_FAULT_CORRUPT, BG_FAULT_FORGE, BG_FAULT_COUNT } bg_fault;
typedef enum { BG_STEP_KEY = 0, BG_STEP_FAULT } bg_step_kind;

typedef struct {
    long tick;
    bg_step_kind kind;
    int code;   /* bg_key or bg_fault */
    long value; /* mode / energy / dose for keys, bg_role for faults */
    int line;
} bg_step;

typedef struct {
    int set;
    bg_outcome outcome;
    int detail; /* bg_reason for BLOCKED, bg_hazard for UNSAFE, 0 for DELIVERED */
    int line;
} bg_expect;

typedef struct {
    char name[48];
    long end;
    int nsteps;
    bg_step steps[BG_SCN_MAX_STEPS];
    bg_expect any, design[BG_DESIGN_COUNT];
} bg_scenario;

typedef struct {
    int line;
    char msg[96];
} bg_scn_error;

const char *bg_key_name(bg_key k);
const char *bg_fault_name(bg_fault f);

int bg_scn_parse(const char *text, bg_scenario *out, bg_scn_error *err);
int bg_scn_load(const char *path, bg_scenario *out, bg_scn_error *err);
/* Expectation for one design: the specific one, else the shared one, else NULL. */
const bg_expect *bg_scn_expect(const bg_scenario *s, bg_design d);

#endif
