/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_SIM_H
#define BEAMGATE_SIM_H

#include <stddef.h>
#include <stdio.h>

#include "beamgate/events.h"
#include "beamgate/model.h"
#include "beamgate/rules.h"
#include "beamgate/scenario.h"
#include "beamgate/types.h"

/* Deterministic scenario player. One scenario, one design, one simulated
 * machine. Each tick: injected faults, then operator keys, then the design's
 * own tasks, then the physics oracle (bg_hw_step). Everything is counted in
 * simulation ticks; events go out as JSONL. */

typedef struct bg_sim bg_sim;

/* What a design must provide. Each design keeps its own state in sim->design_state. */
typedef struct {
    bg_design id;
    void (*init)(bg_sim *s);
    void (*fault)(bg_sim *s, bg_fault f, bg_role r);
    void (*key)(bg_sim *s, bg_key k, long value);
    void (*tick)(bg_sim *s);
} bg_design_ops;

struct bg_sim {
    const bg_model_cfg *mcfg;
    const bg_rules_cfg *rcfg;
    const bg_scenario *scn;
    const bg_design_ops *ops;
    FILE *out; /* JSONL events; NULL = silent */
    long tick;
    bg_hw hw;
    bg_rx screen;   /* what the operator has typed: the prescription the oracle judges */
    int done;       /* treatment finished: full dose, beam off */
    bg_reason last; /* last refusal or stop reason */
    int last_role;  /* role named with `last`, -1 = none */
    _Alignas(max_align_t) unsigned char design_state[512];
};

typedef struct {
    bg_outcome outcome;
    int detail; /* bg_reason for BLOCKED, bg_hazard for UNSAFE, 0 for DELIVERED */
    int role;   /* role named with a heartbeat/fault block, else -1 */
    long tick;  /* hazard tick for UNSAFE, last tick otherwise */
    long true_dose;
} bg_result;

extern const bg_design_ops BG_LEGACY_OPS;
extern const bg_design_ops BG_BEAMGATE_OPS;
const bg_design_ops *bg_design_ops_for(bg_design d);

/* Plays the whole scenario. Returns the outcome; writes events to `out`. */
bg_result bg_sim_run(const bg_scenario *scn, bg_design d, const bg_model_cfg *mcfg,
                     const bg_rules_cfg *rcfg, FILE *out);

/* 1 when the result satisfies the scenario's expectation for d (or none is set). */
int bg_sim_expect_met(const bg_scenario *scn, bg_design d, const bg_result *r);

/* Helpers for the designs. */
void bg_sim_ev(bg_sim *s, bg_ev *e, const char *src, const char *kind); /* begins an event */
void bg_sim_emit(bg_sim *s, bg_ev *e);                                   /* writes it */
void bg_sim_block(bg_sim *s, const char *src, bg_reason r, int role);

#endif
