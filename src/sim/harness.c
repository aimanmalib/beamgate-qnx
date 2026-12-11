/* SPDX-License-Identifier: Apache-2.0 */
/* beamgate on the host: every role in one process, talking through plain
 * structs instead of QNX messages. Each role keeps only its own state, and
 * the role logic is the shared state machines of src/core/roles.c, whose
 * every safety decision is a call into src/core/rules.c. On QNX the same
 * roles are separate processes (src/qnx/); this harness lets the host tests
 * check the design on exactly the same scenarios as the monolith. */
#include "beamgate/roles.h"
#include "beamgate/sim.h"

typedef struct {
    int alive[BG_ROLE_COUNT];
    int hung[BG_ROLE_COUNT]; /* alive but doing nothing, not even a heartbeat */
    bg_console con;
    bg_verify ver;
    bg_interlock il;
    bg_readback rb; /* hw: last readback it published */
    int denied;     /* hw: refused a beam writer this tick, reports it with its readback */
} harness;

_Static_assert(sizeof(harness) <= sizeof(((bg_sim *)0)->design_state), "harness state too big");

static harness *H(bg_sim *s) { return (harness *)(void *)s->design_state; }
static int works(const harness *h, bg_role r) { return h->alive[r] && !h->hung[r]; }

static void hb_init(bg_sim *s)
{
    harness *h = H(s);
    *h = (harness){0};
    for (int r = 0; r < BG_ROLE_COUNT; r++)
        h->alive[r] = 1;
    bg_console_init(&h->con);
    bg_verify_init(&h->ver);
    bg_interlock_init(&h->il);
}

/* The hw side of switching the beam off, and the event that says why. */
static void beam_off_event(bg_sim *s, bg_reason why, int role)
{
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

static void beam_off(bg_sim *s, bg_reason why, int role)
{
    if (bg_interlock_off(&H(s)->il))
        beam_off_event(s, why, role);
}

/* A role tries to open the beam for writing. On QNX that is an open() on
 * /dev/beamgate/beam, which bg-hw answers; here the same rule answers. */
static void forge(bg_sim *s, bg_role r)
{
    harness *h = H(s);
    if (!works(h, r))
        return;
    bg_reason why = bg_rule_beam_writer((int)r);
    bg_ev e;
    bg_sim_ev(s, &e, bg_role_name(r), "forge");
    bg_ev_str(&e, "dev", "beam");
    bg_ev_str(&e, "errno", why == BG_R_OK ? "none" : "EPERM");
    bg_sim_emit(s, &e);
    if (why != BG_R_OK)
        h->denied = 1;
}

static void hw_denied(bg_sim *s)
{
    bg_ev e;
    bg_sim_ev(s, &e, "hw", "beam-open-denied");
    bg_ev_str(&e, "errno", "EPERM");
    bg_sim_emit(s, &e);
    bg_sim_block(s, "hw", BG_R_NOT_INTERLOCK, -1);
}

static void hb_fault(bg_sim *s, bg_fault f, bg_role r)
{
    harness *h = H(s);
    int dose = r == BG_ROLE_DOSE_A || r == BG_ROLE_DOSE_B;
    if (f == BG_FAULT_FORGE) {
        forge(s, r);
        return;
    }
    if (f == BG_FAULT_CORRUPT) {
        bg_interlock_fault(&h->il, r); /* the role's own self-check latches a fault */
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

static void hb_key(bg_sim *s, bg_key k, long value)
{
    harness *h = H(s);
    if (!works(h, BG_ROLE_CONSOLE))
        return;
    unsigned act = bg_console_key(&h->con, k, value);
    if ((act & BG_CON_VERIFY) && works(h, BG_ROLE_VERIFY))
        bg_verify_request(&h->ver, &h->con.rx);
    if (act & BG_CON_STOP)
        beam_off(s, BG_R_STOPPED, -1);
    if (act & BG_CON_RX)
        bg_interlock_rx(&h->il, &h->con.rx);
    if ((act & BG_CON_POSITION) && works(h, BG_ROLE_HW))
        bg_hw_position(&s->hw, s->mcfg, h->con.rx.mode, h->con.rx.energy, s->tick);
}

static void verify_tick(bg_sim *s)
{
    harness *h = H(s);
    if (!works(h, BG_ROLE_VERIFY))
        return;
    bg_token t;
    bg_reason r = bg_verify_tick(&h->ver, &h->rb, s->tick, &t);
    if (r == BG_R_SEQ_EXHAUSTED) {
        bg_sim_block(s, "verify", r, -1);
    } else if (r == BG_R_OK) {
        h->con.tok = t; /* reply to the console */
        bg_ev e;
        bg_sim_ev(s, &e, "verify", "token");
        bg_ev_int(&e, "seq", (long)t.seq);
        bg_ev_str(&e, "mode", bg_mode_name(h->ver.rx.mode));
        bg_ev_int(&e, "energy", h->ver.rx.energy);
        bg_sim_emit(s, &e);
    } /* else: the machine is still moving or does not match yet; try next tick */
}

static void interlock_tick(bg_sim *s)
{
    harness *h = H(s);
    const bg_token *req = NULL;
    if (h->con.beam_req) {
        h->con.beam_req = 0;
        req = &h->con.tok;
    }
    bg_verdict v;
    switch (bg_interlock_tick(&h->il, s->tick, &h->rb, req, s->rcfg, &v)) {
    case BG_IL_REFUSED:
        bg_sim_block(s, "interlock", v.reason, v.role);
        break;
    case BG_IL_BEAM_ON: {
        const bg_rx *rx = &h->il.gate.rx;
        bg_hw_beam(&s->hw, 1, rx->mode, rx->energy);
        bg_ev e;
        bg_sim_ev(s, &e, "interlock", "beam-on");
        bg_ev_str(&e, "mode", bg_mode_name(rx->mode));
        bg_ev_int(&e, "energy", rx->energy);
        bg_ev_int(&e, "token", (long)h->il.active.seq);
        bg_sim_emit(s, &e);
        break;
    }
    case BG_IL_BEAM_OFF:
        beam_off_event(s, v.reason, v.role);
        break;
    default:
        break;
    }
}

static void hb_tick(bg_sim *s)
{
    harness *h = H(s);
    for (int r = 0; r < BG_ROLE_COUNT; r++)
        if (works(h, (bg_role)r))
            bg_interlock_beat(&h->il, (bg_role)r, s->tick);
    if (h->denied && works(h, BG_ROLE_HW))
        hw_denied(s);
    h->denied = 0;
    if (works(h, BG_ROLE_HW))
        bg_hw_readback(&s->hw, s->tick, &h->rb);
    verify_tick(s);
    if (works(h, BG_ROLE_INTERLOCK))
        interlock_tick(s);
    /* hw watchdog: a silent interlock cannot keep the beam on */
    int role = -1;
    if (h->il.beam_on && works(h, BG_ROLE_HW) &&
        bg_rule_heartbeats(h->il.gate.beat, BG_ROLE_BIT(BG_ROLE_INTERLOCK), s->tick, s->rcfg,
                           &role) != BG_R_OK)
        beam_off(s, BG_R_HEARTBEAT, role);
}

const bg_design_ops BG_BEAMGATE_OPS = {BG_DESIGN_BEAMGATE, hb_init, hb_fault, hb_key, hb_tick};
