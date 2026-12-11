/* SPDX-License-Identifier: Apache-2.0 */
/* Scenario player shared by both designs. It owns the clock (simulation
 * ticks), the simulated machine and the physics oracle; a design only reacts
 * to faults, keys and ticks. It makes no safety decision of its own. */
#include <string.h>

#include "beamgate/sim.h"

const bg_design_ops *bg_design_ops_for(bg_design d)
{
    switch (d) {
    case BG_DESIGN_LEGACY:
        return &BG_LEGACY_OPS;
    case BG_DESIGN_BEAMGATE:
        return &BG_BEAMGATE_OPS;
    default:
        return NULL;
    }
}

void bg_sim_ev(bg_sim *s, bg_ev *e, const char *src, const char *kind)
{
    bg_ev_begin(e, s->tick, src, kind);
    bg_ev_str(e, "design", bg_design_name(s->ops->id));
}

void bg_sim_emit(bg_sim *s, bg_ev *e)
{
    const char *line = bg_ev_end(e);
    if (s->out != NULL && line != NULL)
        fprintf(s->out, "%s\n", line);
}

void bg_sim_block(bg_sim *s, const char *src, bg_reason r, int role)
{
    bg_ev e;
    s->last = r;
    s->last_role = role;
    bg_sim_ev(s, &e, src, "block");
    bg_ev_str(&e, "reason", bg_reason_name(r));
    if (role >= 0)
        bg_ev_str(&e, "role", bg_role_name((bg_role)role));
    bg_sim_emit(s, &e);
}

/* The operator's screen is the same for both designs: it is what the
 * physics oracle compares the delivered dose against. */
static void screen_key(bg_sim *s, const bg_step *st)
{
    if (st->code == BG_KEY_MODE)
        s->screen.mode = (bg_mode)st->value;
    else if (st->code == BG_KEY_ENERGY)
        s->screen.energy = st->value;
    else if (st->code == BG_KEY_DOSE)
        s->screen.dose = st->value;
}

static void step_event(bg_sim *s, const bg_step *st)
{
    bg_ev e;
    if (st->kind == BG_STEP_KEY) {
        bg_sim_ev(s, &e, "operator", "key");
        bg_ev_str(&e, "key", bg_key_name((bg_key)st->code));
        if (st->code == BG_KEY_MODE)
            bg_ev_str(&e, "value", bg_mode_name((bg_mode)st->value));
        else if (st->code == BG_KEY_ENERGY || st->code == BG_KEY_DOSE)
            bg_ev_int(&e, "value", st->value);
    } else {
        bg_sim_ev(s, &e, "scenario", "fault");
        bg_ev_str(&e, "fault", bg_fault_name((bg_fault)st->code));
        bg_ev_str(&e, "role", bg_role_name((bg_role)st->value));
    }
    bg_sim_emit(s, &e);
}

static void hazard_event(bg_sim *s)
{
    bg_ev e;
    bg_sim_ev(s, &e, "physics", "hazard");
    bg_ev_str(&e, "hazard", bg_hazard_name(s->hw.hazard));
    bg_ev_str(&e, "beam_mode", bg_mode_name(s->hw.beam_mode));
    bg_ev_str(&e, "turntable", bg_tt_name(s->hw.tt));
    bg_ev_int(&e, "magnet", s->hw.magnet);
    bg_ev_int(&e, "true_dose", s->hw.true_dose);
    bg_sim_emit(s, &e);
}

static bg_result result(const bg_sim *s)
{
    bg_result r = {BG_OUT_BLOCKED, (int)s->last, s->last_role, s->tick, s->hw.true_dose};
    if (s->hw.hazard != BG_HZ_NONE) {
        r.outcome = BG_OUT_UNSAFE;
        r.detail = (int)s->hw.hazard;
        r.role = -1;
        r.tick = s->hw.hazard_tick;
    } else if (s->done) {
        r.outcome = BG_OUT_DELIVERED;
        r.detail = 0;
        r.role = -1;
    }
    return r;
}

bg_result bg_sim_run(const bg_scenario *scn, bg_design d, const bg_model_cfg *mcfg,
                     const bg_rules_cfg *rcfg, FILE *out)
{
    static bg_sim sim; /* design_state is large: keep it off the stack */
    bg_sim *s = &sim;
    memset(s, 0, sizeof *s);
    s->mcfg = mcfg;
    s->rcfg = rcfg;
    s->scn = scn;
    s->ops = bg_design_ops_for(d);
    s->out = out;
    s->last = BG_R_INCOMPLETE;
    s->last_role = -1;
    bg_hw_init(&s->hw);
    s->ops->init(s);

    bg_ev e;
    bg_sim_ev(s, &e, "replay", "start");
    bg_ev_str(&e, "scenario", scn->name);
    bg_ev_int(&e, "end", scn->end);
    bg_sim_emit(s, &e);

    int i = 0;
    bg_hazard seen = BG_HZ_NONE;
    for (s->tick = 0; s->tick <= scn->end; s->tick++) {
        for (; i < scn->nsteps && scn->steps[i].tick == s->tick; i++) {
            const bg_step *st = &scn->steps[i];
            step_event(s, st);
            if (st->kind == BG_STEP_FAULT) {
                s->ops->fault(s, (bg_fault)st->code, (bg_role)st->value);
            } else {
                screen_key(s, st);
                s->ops->key(s, (bg_key)st->code, st->value);
            }
        }
        s->ops->tick(s);
        if (bg_hw_step(&s->hw, mcfg, &s->screen, s->tick) != seen) {
            seen = s->hw.hazard;
            hazard_event(s);
        }
    }
    s->tick = scn->end;

    bg_result r = result(s);
    bg_sim_ev(s, &e, "replay", "outcome");
    bg_ev_str(&e, "scenario", scn->name);
    bg_ev_str(&e, "outcome", bg_outcome_name(r.outcome));
    if (r.outcome == BG_OUT_BLOCKED)
        bg_ev_str(&e, "reason", bg_reason_name((bg_reason)r.detail));
    if (r.outcome == BG_OUT_UNSAFE)
        bg_ev_str(&e, "hazard", bg_hazard_name((bg_hazard)r.detail));
    if (r.role >= 0)
        bg_ev_str(&e, "role", bg_role_name((bg_role)r.role));
    bg_ev_int(&e, "true_dose", r.true_dose);
    bg_ev_str(&e, "expect", bg_sim_expect_met(scn, d, &r) ? "met" : "missed");
    bg_sim_emit(s, &e);
    return r;
}

int bg_sim_expect_met(const bg_scenario *scn, bg_design d, const bg_result *r)
{
    const bg_expect *x = bg_scn_expect(scn, d);
    if (x == NULL)
        return 1;
    return x->outcome == r->outcome && x->detail == r->detail;
}
