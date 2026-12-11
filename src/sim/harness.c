/* SPDX-License-Identifier: Apache-2.0 */
/* beamgate on the host: every role in one process, talking through plain
 * structs instead of QNX messages. Each role keeps only its own state, and
 * every safety decision is a call into src/core/rules.c (bg_token_issue,
 * bg_rules_permit, bg_rules_continue, bg_rule_heartbeats). On QNX the same
 * roles are separate processes (src/qnx/); this harness lets the host tests
 * check the design on exactly the same scenarios as the monolith. */
#include "beamgate/sim.h"

typedef struct {
    int alive[BG_ROLE_COUNT];
    int hung[BG_ROLE_COUNT]; /* alive but doing nothing, not even a heartbeat */
    /* console */
    bg_rx con_rx;
    bg_token con_tok;
    int confirmed, beam_req;
    /* verify */
    bg_rx ver_rx;
    uint32_t next_seq;
    int ver_pending;
    /* interlock: everything it knows arrives as a message */
    bg_gate_in gate;
    bg_token active;
    int beam_on;
    /* hw: last readback it published */
    bg_readback rb;
} harness;

_Static_assert(sizeof(harness) <= sizeof(((bg_sim *)0)->design_state), "harness state too big");

static harness *H(bg_sim *s) { return (harness *)(void *)s->design_state; }
static int works(const harness *h, bg_role r) { return h->alive[r] && !h->hung[r]; }

static void hb_init(bg_sim *s)
{
    harness *h = H(s);
    *h = (harness){0};
    for (int r = 0; r < BG_ROLE_COUNT; r++) {
        h->alive[r] = 1;
        h->gate.beat[r] = -1;
    }
    h->gate.required = BG_ROLES_ALL;
    h->next_seq = 1;
}

static void beam_off(bg_sim *s, bg_reason why, int role)
{
    harness *h = H(s);
    if (!h->beam_on)
        return;
    h->beam_on = 0;
    bg_hw_beam(&s->hw, 0, BG_MODE_NONE, 0);
    if (why == BG_R_DOSE_COMPLETE) {
        s->done = 1;
        bg_ev e;
        bg_sim_ev(s, &e, "interlock", "beam-off");
        bg_ev_str(&e, "reason", bg_reason_name(why));
        bg_sim_emit(s, &e);
    } else {
        bg_sim_block(s, "interlock", why, role);
    }
}

static void hb_fault(bg_sim *s, bg_fault f, bg_role r)
{
    harness *h = H(s);
    int dose = r == BG_ROLE_DOSE_A || r == BG_ROLE_DOSE_B;
    if (f == BG_FAULT_CORRUPT) {
        h->gate.faults |= BG_ROLE_BIT(r); /* the role's own self-check latches a fault */
        return;
    }
    if (dose)
        bg_hw_stall(&s->hw, r == BG_ROLE_DOSE_A ? 0 : 1);
    if (f == BG_FAULT_STALL && dose)
        return; /* silent: the channel stops counting but keeps beating */
    if (f == BG_FAULT_KILL)
        h->alive[r] = 0;
    else
        h->hung[r] = 1;
    /* the beam enable needs a live interlock and a powered machine */
    if (f == BG_FAULT_KILL && (r == BG_ROLE_INTERLOCK || r == BG_ROLE_HW))
        beam_off(s, BG_R_HEARTBEAT, (int)r);
}

static void position(bg_sim *s)
{
    harness *h = H(s);
    if (works(h, BG_ROLE_HW))
        bg_hw_position(&s->hw, s->mcfg, h->con_rx.mode, h->con_rx.energy, s->tick);
}

static void hb_key(bg_sim *s, bg_key k, long value)
{
    harness *h = H(s);
    if (!works(h, BG_ROLE_CONSOLE))
        return;
    switch (k) {
    case BG_KEY_MODE:
        h->con_rx.mode = (bg_mode)value;
        break;
    case BG_KEY_ENERGY:
        h->con_rx.energy = value;
        break;
    case BG_KEY_DOSE:
        h->con_rx.dose = value;
        break;
    case BG_KEY_CONFIRM:
        h->confirmed = 1;
        h->con_tok = (bg_token){0};
        if (works(h, BG_ROLE_VERIFY)) {
            h->ver_rx = h->con_rx;
            h->ver_pending = 1;
        }
        break;
    case BG_KEY_BEAM:
        h->beam_req = 1;
        break;
    case BG_KEY_STOP:
        beam_off(s, BG_R_STOPPED, -1);
        break;
    default:
        break;
    }
    h->gate.rx = h->con_rx; /* the console sends every edit to the interlock */
    if (h->confirmed && (k == BG_KEY_MODE || k == BG_KEY_ENERGY || k == BG_KEY_CONFIRM))
        position(s); /* the machine follows the screen once data entry is confirmed */
}

static void verify_tick(bg_sim *s)
{
    harness *h = H(s);
    if (!h->ver_pending || !works(h, BG_ROLE_VERIFY))
        return;
    bg_token t;
    bg_reason r = bg_token_issue(&h->next_seq, &h->ver_rx, &h->rb, s->tick, &t);
    if (r == BG_R_SEQ_EXHAUSTED) {
        h->ver_pending = 0;
        bg_sim_block(s, "verify", r, -1);
    } else if (r == BG_R_OK) {
        h->ver_pending = 0;
        h->con_tok = t; /* reply to the console */
        bg_ev e;
        bg_sim_ev(s, &e, "verify", "token");
        bg_ev_int(&e, "seq", (long)t.seq);
        bg_ev_str(&e, "mode", bg_mode_name(h->ver_rx.mode));
        bg_ev_int(&e, "energy", h->ver_rx.energy);
        bg_sim_emit(s, &e);
    } /* else: the machine is still moving or does not match yet; try next tick */
}

static void interlock_tick(bg_sim *s)
{
    harness *h = H(s);
    h->gate.tick = s->tick;
    h->gate.rb = h->rb;
    if (h->beam_req) {
        h->beam_req = 0;
        if (h->beam_on)
            return;
        h->gate.tok = h->con_tok;
        bg_verdict v = bg_rules_permit(&h->gate, s->rcfg);
        if (v.reason != BG_R_OK) {
            bg_sim_block(s, "interlock", v.reason, v.role);
            return;
        }
        h->gate.last_seq = h->gate.tok.seq; /* a token is good for one beam */
        h->active = h->gate.tok;
        h->beam_on = 1;
        bg_hw_beam(&s->hw, 1, h->gate.rx.mode, h->gate.rx.energy);
        bg_ev e;
        bg_sim_ev(s, &e, "interlock", "beam-on");
        bg_ev_str(&e, "mode", bg_mode_name(h->gate.rx.mode));
        bg_ev_int(&e, "energy", h->gate.rx.energy);
        bg_ev_int(&e, "token", (long)h->active.seq);
        bg_sim_emit(s, &e);
    } else if (h->beam_on) {
        h->gate.tok = h->active;
        bg_verdict v = bg_rules_continue(&h->gate, s->rcfg);
        if (v.reason != BG_R_OK)
            beam_off(s, v.reason, v.role);
    }
}

static void hb_tick(bg_sim *s)
{
    harness *h = H(s);
    for (int r = 0; r < BG_ROLE_COUNT; r++)
        if (works(h, (bg_role)r))
            h->gate.beat[r] = s->tick;
    if (works(h, BG_ROLE_HW))
        bg_hw_readback(&s->hw, s->tick, &h->rb);
    verify_tick(s);
    if (works(h, BG_ROLE_INTERLOCK))
        interlock_tick(s);
    /* hw watchdog: a silent interlock cannot keep the beam on */
    int role = -1;
    if (h->beam_on && works(h, BG_ROLE_HW) &&
        bg_rule_heartbeats(h->gate.beat, BG_ROLE_BIT(BG_ROLE_INTERLOCK), s->tick, s->rcfg,
                           &role) != BG_R_OK)
        beam_off(s, BG_R_HEARTBEAT, role);
}

const bg_design_ops BG_BEAMGATE_OPS = {BG_DESIGN_BEAMGATE, hb_init, hb_fault, hb_key, hb_tick};
