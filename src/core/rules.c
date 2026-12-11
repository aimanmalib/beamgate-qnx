/* SPDX-License-Identifier: Apache-2.0 */
#include "beamgate/rules.h"

#define K(f, lo, hi) {#f, offsetof(bg_rules_cfg, f), lo, hi}
const bg_conf_key BG_RULES_KEYS[] = {
    K(token_ttl_ticks, 1, 1000000),
    K(heartbeat_max_ticks, 1, 1000000),
    K(dose_disagree_max, 0, 1000000),
};
#undef K
const size_t BG_RULES_NKEYS = sizeof BG_RULES_KEYS / sizeof BG_RULES_KEYS[0];

/* FNV-1a over the prescription fields: any edit changes the digest. */
uint32_t bg_rx_digest(const bg_rx *rx)
{
    long v[3] = {(long)rx->mode, rx->energy, rx->dose};
    uint32_t h = 2166136261u;
    for (int i = 0; i < 3; i++) {
        unsigned long u = (unsigned long)v[i];
        for (unsigned b = 0; b < sizeof u; b++) {
            h ^= (uint32_t)((u >> (8 * b)) & 0xffu);
            h *= 16777619u;
        }
    }
    return h;
}

bg_reason bg_rule_rx(const bg_rx *rx)
{
    if (rx->mode != BG_MODE_X && rx->mode != BG_MODE_E)
        return BG_R_NO_RX;
    return (rx->energy > 0 && rx->dose > 0) ? BG_R_OK : BG_R_NO_RX;
}

bg_reason bg_rule_readback(const bg_rx *rx, const bg_readback *rb)
{
    if (rb->moving)
        return BG_R_HW_MOVING;
    if (rb->tt != bg_mode_tt(rx->mode) || rb->magnet != rx->energy)
        return BG_R_RX_MISMATCH;
    return BG_R_OK;
}

bg_reason bg_token_issue(uint32_t *next_seq, const bg_rx *rx, const bg_readback *rb, long tick,
                         bg_token *out)
{
    bg_reason r = bg_rule_rx(rx);
    if (r == BG_R_OK)
        r = bg_rule_readback(rx, rb);
    if (r != BG_R_OK)
        return r;
    if (*next_seq == 0) /* sequence exhausted (or never started): refuse, never wrap */
        return BG_R_SEQ_EXHAUSTED;
    out->seq = *next_seq;
    out->issued = tick;
    out->digest = bg_rx_digest(rx);
    *next_seq = *next_seq == BG_SEQ_MAX ? 0 : *next_seq + 1;
    return BG_R_OK;
}

bg_reason bg_rule_token(const bg_token *tok, const bg_rx *rx, uint32_t last_seq, long tick,
                        const bg_rules_cfg *cfg)
{
    if (tok->seq == 0)
        return BG_R_TOKEN_MISSING;
    if (tok->seq <= last_seq)
        return BG_R_TOKEN_REPLAYED;
    if (tick < tok->issued || tick - tok->issued > cfg->token_ttl_ticks)
        return BG_R_TOKEN_EXPIRED;
    if (tok->digest != bg_rx_digest(rx))
        return BG_R_TOKEN_STALE;
    return BG_R_OK;
}

bg_reason bg_rule_heartbeats(const long beat[BG_ROLE_COUNT], unsigned required, long tick,
                             const bg_rules_cfg *cfg, int *role)
{
    for (int r = 0; r < BG_ROLE_COUNT; r++) {
        if (!(required & BG_ROLE_BIT(r)))
            continue;
        if (beat[r] < 0 || tick - beat[r] > cfg->heartbeat_max_ticks) {
            if (role)
                *role = r;
            return BG_R_HEARTBEAT;
        }
    }
    return BG_R_OK;
}

bg_reason bg_rule_faults(unsigned faults, int *role)
{
    for (int r = 0; r < BG_ROLE_COUNT; r++) {
        if (faults & BG_ROLE_BIT(r)) {
            if (role)
                *role = r;
            return BG_R_FAULT;
        }
    }
    return BG_R_OK;
}

bg_reason bg_rule_dose(const bg_rx *rx, const long dose[2], const bg_rules_cfg *cfg)
{
    long gap = dose[0] > dose[1] ? dose[0] - dose[1] : dose[1] - dose[0];
    if (gap > cfg->dose_disagree_max)
        return BG_R_DOSE_DISAGREE;
    if (dose[0] >= rx->dose || dose[1] >= rx->dose)
        return BG_R_DOSE_COMPLETE;
    return BG_R_OK;
}

bg_reason bg_rule_beam_writer(int role)
{
    return role == BG_ROLE_INTERLOCK ? BG_R_OK : BG_R_NOT_INTERLOCK;
}

/* Shared head of both checks: a dead or faulted role means no beam. */
static bg_verdict roles_ok(const bg_gate_in *in, const bg_rules_cfg *cfg)
{
    bg_verdict v = {BG_R_OK, -1};
    v.reason = bg_rule_faults(in->faults, &v.role);
    if (v.reason == BG_R_OK)
        v.reason = bg_rule_heartbeats(in->beat, in->required, in->tick, cfg, &v.role);
    return v;
}

bg_verdict bg_rules_permit(const bg_gate_in *in, const bg_rules_cfg *cfg)
{
    bg_verdict v = roles_ok(in, cfg);
    if (v.reason == BG_R_OK)
        v.reason = bg_rule_rx(&in->rx);
    if (v.reason == BG_R_OK)
        v.reason = bg_rule_readback(&in->rx, &in->rb);
    if (v.reason == BG_R_OK)
        v.reason = bg_rule_token(&in->tok, &in->rx, in->last_seq, in->tick, cfg);
    return v;
}

bg_verdict bg_rules_continue(const bg_gate_in *in, const bg_rules_cfg *cfg)
{
    bg_verdict v = roles_ok(in, cfg);
    if (v.reason == BG_R_OK && in->tok.digest != bg_rx_digest(&in->rx))
        v.reason = BG_R_TOKEN_STALE; /* prescription edited while the beam is on */
    if (v.reason == BG_R_OK)
        v.reason = bg_rule_readback(&in->rx, &in->rb);
    if (v.reason == BG_R_OK)
        v.reason = bg_rule_dose(&in->rx, in->rb.dose, cfg);
    return v;
}
