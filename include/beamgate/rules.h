/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_RULES_H
#define BEAMGATE_RULES_H

#include <stddef.h>
#include <stdint.h>

#include "beamgate/conf.h"
#include "beamgate/model.h"
#include "beamgate/types.h"

/* The interlock rules. This file is the only place they exist: the host
 * harness and every QNX process call these functions. Limits come from
 * config/rules.conf. */

typedef struct {
    long token_ttl_ticks;     /* a setup token is valid this many ticks after issue */
    long heartbeat_max_ticks; /* a role is dead if silent longer than this */
    long dose_disagree_max;   /* largest allowed gap between dose channels */
} bg_rules_cfg;

extern const bg_conf_key BG_RULES_KEYS[];
extern const size_t BG_RULES_NKEYS;

/* Setup token, issued by verify after the readback matched the prescription.
 * seq is numbered from 1 and never wraps: at BG_SEQ_MAX verify stops issuing. */
#define BG_SEQ_MAX UINT32_MAX
typedef struct {
    uint32_t seq; /* 0 = no token */
    long issued;  /* tick */
    uint32_t digest;
} bg_token;

typedef struct {
    bg_reason reason;
    int role; /* role at fault for heartbeat/fault reasons, else -1 */
} bg_verdict;

/* Everything the interlock knows at one tick. */
typedef struct {
    long tick;
    bg_rx rx;              /* prescription as the console last sent it */
    bg_readback rb;        /* hardware readback */
    bg_token tok;          /* token presented with the beam request */
    uint32_t last_seq;     /* highest token seq already used */
    long beat[BG_ROLE_COUNT]; /* last heartbeat tick per role, -1 = never */
    unsigned required;     /* roles whose heartbeat is required (bitmask) */
    unsigned faults;       /* roles with a latched fault (bitmask) */
} bg_gate_in;

uint32_t bg_rx_digest(const bg_rx *rx);

/* Verify: issue a token when the readback matches rx. Returns BG_R_OK and
 * fills *out, or the refusal reason (no-rx, hw-moving, rx-mismatch, or
 * seq-exhausted). Start *next_seq at 1; it becomes 0 after BG_SEQ_MAX. */
bg_reason bg_token_issue(uint32_t *next_seq, const bg_rx *rx, const bg_readback *rb, long tick,
                         bg_token *out);

/* Single rules, each pass/fail. */
bg_reason bg_rule_rx(const bg_rx *rx);
bg_reason bg_rule_readback(const bg_rx *rx, const bg_readback *rb);
bg_reason bg_rule_token(const bg_token *tok, const bg_rx *rx, uint32_t last_seq, long tick,
                        const bg_rules_cfg *cfg);
bg_reason bg_rule_heartbeats(const long beat[BG_ROLE_COUNT], unsigned required, long tick,
                             const bg_rules_cfg *cfg, int *role);
bg_reason bg_rule_faults(unsigned faults, int *role);
bg_reason bg_rule_dose(const bg_rx *rx, const long dose[2], const bg_rules_cfg *cfg);
/* Who may open the beam for writing: the interlock only (role -1 = unknown process). */
bg_reason bg_rule_beam_writer(int role);

/* Beam-on request: every rule, fixed order, first failure wins. */
bg_verdict bg_rules_permit(const bg_gate_in *in, const bg_rules_cfg *cfg);
/* Every tick while the beam is on: one failure turns the beam off. */
bg_verdict bg_rules_continue(const bg_gate_in *in, const bg_rules_cfg *cfg);

#endif
