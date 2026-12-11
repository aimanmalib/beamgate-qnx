/* SPDX-License-Identifier: Apache-2.0 */
/* The monolith: one process, one shared data-entry record, one cooperative
 * task loop driven by simulation ticks. Written from the published account
 * (N. Leveson and C. Turner, "An Investigation of the Therac-25 Accidents",
 * IEEE Computer, July 1993) to reproduce two bug classes it describes. No
 * code was copied from any other simulator.
 *
 *   A. Edit race. The treatment task copies the prescription when data entry
 *      completes and never looks again. The keyboard handler keeps editing the
 *      shared record and moves the turntable to follow a mode edit. The setup
 *      check compares the turntable with the shared record but the magnets
 *      with the private copy, so both agree with "something" and the check
 *      passes while the beam electronics fire the old mode.
 *   B. Counter rollover. The setup check runs only when a one-byte pass
 *      counter is non-zero. Every 256th pass it wraps to zero and the check
 *      is skipped, so a beam request at that pass is never checked.
 *
 * This design deliberately does NOT call the interlock rules in rules.c: it
 * makes its own checks on shared state. The physics oracle in model.c judges
 * the result for both designs. */
#include <stdint.h>

#include "beamgate/sim.h"

typedef struct {
    int alive;     /* one process: any kill or hang stops every task */
    int datent;    /* data entry complete */
    bg_rx setup;   /* treatment task's private copy, taken at data-entry complete */
    uint8_t pass;  /* setup-test pass counter: one byte, wraps (bug class B) */
    int beam_req;  /* operator pressed beam, handled on the next task pass */
} legacy;

_Static_assert(sizeof(legacy) <= sizeof(((bg_sim *)0)->design_state), "legacy state too big");

static legacy *L(bg_sim *s) { return (legacy *)(void *)s->design_state; }

static void note(bg_sim *s, const char *kind, const char *key, const char *val)
{
    bg_ev e;
    bg_sim_ev(s, &e, "legacy", kind);
    if (key != NULL)
        bg_ev_str(&e, key, val);
    bg_sim_emit(s, &e);
}

static void legacy_init(bg_sim *s)
{
    legacy *g = L(s);
    *g = (legacy){0};
    g->alive = 1;
}

static void legacy_fault(bg_sim *s, bg_fault f, bg_role r)
{
    legacy *g = L(s);
    if (f == BG_FAULT_FORGE) {
        if (!g->alive)
            return;
        /* one address space: any task can set the beam flag the hardware obeys */
        bg_hw_beam(&s->hw, 1, s->screen.mode, s->screen.energy);
        note(s, "beam-on", "forged-by", bg_role_name(r));
        return;
    }
    if (r == BG_ROLE_DOSE_A || r == BG_ROLE_DOSE_B) {
        /* the dose counters are hardware: a dead or stuck channel stops counting */
        if (f != BG_FAULT_CORRUPT)
            bg_hw_stall(&s->hw, r == BG_ROLE_DOSE_A ? 0 : 1);
        return;
    }
    if (f == BG_FAULT_CORRUPT) {
        note(s, "unnoticed", "role", bg_role_name(r)); /* no self-check exists */
        return;
    }
    if (r == BG_ROLE_HW)
        bg_hw_beam(&s->hw, 0, BG_MODE_NONE, 0); /* machine power gone */
    g->alive = 0;                               /* every task lives in this one process */
    note(s, "halted", "role", bg_role_name(r));
}

static void legacy_key(bg_sim *s, bg_key k, long value)
{
    legacy *g = L(s);
    if (!g->alive)
        return;
    switch (k) {
    case BG_KEY_MODE:
        /* keyboard handler: the turntable follows a mode edit at once (class A) */
        if (g->datent)
            bg_hw_position(&s->hw, s->mcfg, (bg_mode)value, s->hw.magnet_target, s->tick);
        break;
    case BG_KEY_CONFIRM:
        g->datent = 1;
        g->setup = s->screen; /* the one and only copy the treatment task takes */
        bg_hw_position(&s->hw, s->mcfg, g->setup.mode, g->setup.energy, s->tick);
        note(s, "setup-copied", "mode", bg_mode_name(g->setup.mode));
        break;
    case BG_KEY_BEAM:
        if (!g->datent)
            bg_sim_block(s, "legacy", BG_R_NO_RX, -1);
        else if (!s->hw.beam_on)
            g->beam_req = 1;
        break;
    case BG_KEY_STOP:
        bg_hw_beam(&s->hw, 0, BG_MODE_NONE, 0);
        bg_sim_block(s, "legacy", BG_R_STOPPED, -1);
        break;
    default:
        break; /* energy and dose edits change only the shared record */
    }
}

/* The setup test: turntable against the shared record, magnets against the
 * private copy. Returns BG_R_OK when it passes. */
static bg_reason setup_test(bg_sim *s)
{
    legacy *g = L(s);
    if (bg_hw_moving(&s->hw, s->tick))
        return BG_R_HW_MOVING;
    if (s->hw.tt != bg_mode_tt(s->screen.mode) || s->hw.magnet != g->setup.energy)
        return BG_R_RX_MISMATCH;
    return BG_R_OK;
}

static void legacy_tick(bg_sim *s)
{
    legacy *g = L(s);
    if (!g->alive)
        return; /* nothing left to stop a running beam */
    g->pass++;  /* one pass of the task loop per tick; wraps 255 -> 0 */

    if (g->beam_req) {
        g->beam_req = 0;
        bg_reason r = BG_R_OK;
        if (g->pass == 0)
            note(s, "check-skipped", "counter", "0"); /* bug class B */
        else
            r = setup_test(s);
        if (r != BG_R_OK) {
            bg_sim_block(s, "legacy", r, -1);
        } else {
            bg_hw_beam(&s->hw, 1, g->setup.mode, g->setup.energy);
            bg_ev e;
            bg_sim_ev(s, &e, "legacy", "beam-on");
            bg_ev_str(&e, "mode", bg_mode_name(g->setup.mode));
            bg_ev_int(&e, "energy", g->setup.energy);
            bg_sim_emit(s, &e);
        }
    }
    /* one dose channel ends the treatment against the private copy */
    if (s->hw.beam_on && s->hw.dose[0] >= g->setup.dose) {
        bg_hw_beam(&s->hw, 0, BG_MODE_NONE, 0);
        s->done = 1;
        note(s, "beam-off", "reason", bg_reason_name(BG_R_DOSE_COMPLETE));
    }
}

const bg_design_ops BG_LEGACY_OPS = {BG_DESIGN_LEGACY, legacy_init, legacy_fault, legacy_key,
                                     legacy_tick};
