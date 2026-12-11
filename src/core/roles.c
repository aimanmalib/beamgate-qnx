/* SPDX-License-Identifier: Apache-2.0 */
/* Role state machines shared by the host harness and the QNX processes.
 * No rule lives here: every decision is bg_token_issue, bg_rules_permit or
 * bg_rules_continue from rules.c. */
#include "beamgate/roles.h"

void bg_console_init(bg_console *c) { *c = (bg_console){0}; }

unsigned bg_console_key(bg_console *c, bg_key k, long value)
{
    unsigned act = BG_CON_RX; /* the console sends every edit to the interlock */
    switch (k) {
    case BG_KEY_MODE:
        c->rx.mode = (bg_mode)value;
        break;
    case BG_KEY_ENERGY:
        c->rx.energy = value;
        break;
    case BG_KEY_DOSE:
        c->rx.dose = value;
        break;
    case BG_KEY_CONFIRM:
        c->confirmed = 1;
        c->tok = (bg_token){0}; /* an old token never covers new data entry */
        act |= BG_CON_VERIFY;
        break;
    case BG_KEY_BEAM:
        c->beam_req = 1;
        break;
    case BG_KEY_STOP:
        act |= BG_CON_STOP;
        break;
    default:
        break;
    }
    /* the machine follows the screen once data entry is confirmed */
    if (c->confirmed && (k == BG_KEY_MODE || k == BG_KEY_ENERGY || k == BG_KEY_CONFIRM))
        act |= BG_CON_POSITION;
    return act;
}

void bg_verify_init(bg_verify *v)
{
    *v = (bg_verify){0};
    v->next_seq = 1;
}

void bg_verify_request(bg_verify *v, const bg_rx *rx)
{
    v->rx = *rx;
    v->pending = 1;
}

bg_reason bg_verify_tick(bg_verify *v, const bg_readback *rb, long tick, bg_token *tok)
{
    if (!v->pending)
        return BG_R_COUNT;
    bg_reason r = bg_token_issue(&v->next_seq, &v->rx, rb, tick, tok);
    if (r == BG_R_OK || r == BG_R_SEQ_EXHAUSTED)
        v->pending = 0;
    return r;
}

void bg_interlock_init(bg_interlock *il)
{
    *il = (bg_interlock){0};
    for (int r = 0; r < BG_ROLE_COUNT; r++)
        il->gate.beat[r] = -1;
    il->gate.required = BG_ROLES_ALL;
}

void bg_interlock_beat(bg_interlock *il, bg_role r, long tick)
{
    if ((unsigned)r < BG_ROLE_COUNT && tick > il->gate.beat[r])
        il->gate.beat[r] = tick;
}

void bg_interlock_rx(bg_interlock *il, const bg_rx *rx) { il->gate.rx = *rx; }

void bg_interlock_fault(bg_interlock *il, bg_role r)
{
    if ((unsigned)r < BG_ROLE_COUNT)
        il->gate.faults |= BG_ROLE_BIT(r);
}

void bg_interlock_down(bg_interlock *il, bg_role r)
{
    if ((unsigned)r < BG_ROLE_COUNT)
        il->gate.beat[r] = -1;
}

bg_il_act bg_interlock_tick(bg_interlock *il, long tick, const bg_readback *rb, const bg_token *req,
                            const bg_rules_cfg *cfg, bg_verdict *v)
{
    il->gate.tick = tick;
    il->gate.rb = *rb;
    *v = (bg_verdict){BG_R_OK, -1};
    if (req != NULL) {
        if (il->beam_on)
            return BG_IL_IDLE;
        il->gate.tok = *req;
        *v = bg_rules_permit(&il->gate, cfg);
        if (v->reason != BG_R_OK)
            return BG_IL_REFUSED;
        il->gate.last_seq = req->seq; /* a token is good for one beam */
        il->active = *req;
        il->beam_on = 1;
        return BG_IL_BEAM_ON;
    }
    if (!il->beam_on)
        return BG_IL_IDLE;
    il->gate.tok = il->active;
    *v = bg_rules_continue(&il->gate, cfg);
    if (v->reason == BG_R_OK)
        return BG_IL_IDLE;
    il->beam_on = 0;
    return BG_IL_BEAM_OFF;
}

int bg_interlock_off(bg_interlock *il)
{
    int was = il->beam_on;
    il->beam_on = 0;
    return was;
}

#define K(f, lo, hi) {#f, offsetof(bg_launch_cfg, f), lo, hi}
const bg_conf_key BG_LAUNCH_KEYS[] = {
    K(tick_period_usec, 1000, 10000000), K(send_timeout_usec, 1000, 10000000),
    K(restart_console, 0, 1),            K(restart_verify, 0, 1),
    K(restart_dose_a, 0, 1),             K(restart_dose_b, 0, 1),
    K(restart_limit, 0, 100),
};
#undef K
const size_t BG_LAUNCH_NKEYS = sizeof BG_LAUNCH_KEYS / sizeof BG_LAUNCH_KEYS[0];

int bg_launch_restarts(const bg_launch_cfg *cfg, bg_role r)
{
    switch (r) {
    case BG_ROLE_CONSOLE:
        return cfg->restart_console != 0;
    case BG_ROLE_VERIFY:
        return cfg->restart_verify != 0;
    case BG_ROLE_DOSE_A:
        return cfg->restart_dose_a != 0;
    case BG_ROLE_DOSE_B:
        return cfg->restart_dose_b != 0;
    default:
        return 0; /* losing the interlock or the machine is the safe state */
    }
}
