/* SPDX-License-Identifier: Apache-2.0 */
/* Every interlock rule: one passing and at least one failing case.
 * Limits here are a frozen fixture, not the values in config/rules.conf. */
#include "beamgate/rules.h"
#include "check.h"

static const bg_rules_cfg CFG = {.token_ttl_ticks = 10, .heartbeat_max_ticks = 3, .dose_disagree_max = 2};
static const bg_rx RX_X = {BG_MODE_X, 25, 100};

static bg_readback rb_for(const bg_rx *rx)
{
    bg_readback rb = {bg_mode_tt(rx->mode), rx->energy, 0, {0, 0}};
    return rb;
}

/* A gate input where every rule passes at tick 20. */
static bg_gate_in good(void)
{
    bg_gate_in in = {0};
    in.tick = 20;
    in.rx = RX_X;
    in.rb = rb_for(&RX_X);
    in.tok = (bg_token){7, 15, bg_rx_digest(&RX_X)};
    in.last_seq = 6;
    for (int r = 0; r < BG_ROLE_COUNT; r++)
        in.beat[r] = 19;
    in.required = BG_ROLES_ALL;
    return in;
}

static void rx_valid_passes(void) { CHECK(bg_rule_rx(&RX_X) == BG_R_OK); }

static void rx_incomplete_blocks(void)
{
    bg_rx no_mode = {BG_MODE_NONE, 25, 100}, no_energy = {BG_MODE_E, 0, 100}, no_dose = {BG_MODE_E, 9, 0};
    CHECK(bg_rule_rx(&no_mode) == BG_R_NO_RX);
    CHECK(bg_rule_rx(&no_energy) == BG_R_NO_RX);
    CHECK(bg_rule_rx(&no_dose) == BG_R_NO_RX);
}

static void readback_match_passes(void)
{
    bg_readback rb = rb_for(&RX_X);
    CHECK(bg_rule_readback(&RX_X, &rb) == BG_R_OK);
}

static void readback_wrong_turntable_blocks(void)
{
    bg_readback rb = rb_for(&RX_X);
    rb.tt = BG_TT_ELECTRON;
    CHECK(bg_rule_readback(&RX_X, &rb) == BG_R_RX_MISMATCH);
}

static void readback_wrong_magnet_blocks(void)
{
    bg_readback rb = rb_for(&RX_X);
    rb.magnet = 24;
    CHECK(bg_rule_readback(&RX_X, &rb) == BG_R_RX_MISMATCH);
}

static void readback_moving_blocks(void)
{
    bg_readback rb = rb_for(&RX_X);
    rb.moving = 1;
    CHECK(bg_rule_readback(&RX_X, &rb) == BG_R_HW_MOVING);
}

static void digest_changes_with_every_field(void)
{
    bg_rx a = RX_X, b = RX_X, c = RX_X, d = RX_X;
    b.mode = BG_MODE_E;
    c.energy = 26;
    d.dose = 101;
    uint32_t h = bg_rx_digest(&a);
    CHECK(h == bg_rx_digest(&RX_X));
    CHECK(h != bg_rx_digest(&b) && h != bg_rx_digest(&c) && h != bg_rx_digest(&d));
}

static void token_valid_passes(void)
{
    bg_gate_in in = good();
    CHECK(bg_rule_token(&in.tok, &in.rx, in.last_seq, in.tick, &CFG) == BG_R_OK);
}

static void token_missing_blocks(void)
{
    bg_token none = {0, 0, 0};
    CHECK(bg_rule_token(&none, &RX_X, 0, 5, &CFG) == BG_R_TOKEN_MISSING);
}

static void token_replayed_blocks(void)
{
    bg_gate_in in = good();
    CHECK(bg_rule_token(&in.tok, &in.rx, 7, in.tick, &CFG) == BG_R_TOKEN_REPLAYED);
    CHECK(bg_rule_token(&in.tok, &in.rx, 9, in.tick, &CFG) == BG_R_TOKEN_REPLAYED);
}

static void token_expired_blocks(void)
{
    bg_gate_in in = good();
    CHECK(bg_rule_token(&in.tok, &in.rx, 6, 25, &CFG) == BG_R_OK);            /* ttl exactly */
    CHECK(bg_rule_token(&in.tok, &in.rx, 6, 26, &CFG) == BG_R_TOKEN_EXPIRED); /* one past */
    CHECK(bg_rule_token(&in.tok, &in.rx, 6, 14, &CFG) == BG_R_TOKEN_EXPIRED); /* from the future */
}

static void token_stale_after_edit_blocks(void)
{
    bg_gate_in in = good();
    in.rx.mode = BG_MODE_E; /* operator edits after verification */
    CHECK(bg_rule_token(&in.tok, &in.rx, in.last_seq, in.tick, &CFG) == BG_R_TOKEN_STALE);
}

static void token_issue_follows_readback(void)
{
    uint32_t next = 1;
    bg_token t = {0, 0, 0};
    bg_readback rb = rb_for(&RX_X);
    CHECK(bg_token_issue(&next, &RX_X, &rb, 4, &t) == BG_R_OK);
    CHECK(t.seq == 1 && t.issued == 4 && t.digest == bg_rx_digest(&RX_X) && next == 2);
    rb.tt = BG_TT_FIELD_LIGHT;
    CHECK(bg_token_issue(&next, &RX_X, &rb, 5, &t) == BG_R_RX_MISMATCH);
    CHECK(next == 2 && t.seq == 1);
}

static void token_seq_never_wraps(void)
{
    uint32_t next = BG_SEQ_MAX;
    bg_token t = {0, 0, 0};
    bg_readback rb = rb_for(&RX_X);
    CHECK(bg_token_issue(&next, &RX_X, &rb, 1, &t) == BG_R_OK);
    CHECK(t.seq == BG_SEQ_MAX && next == 0);
    CHECK(bg_token_issue(&next, &RX_X, &rb, 2, &t) == BG_R_SEQ_EXHAUSTED);
    CHECK(t.seq == BG_SEQ_MAX && next == 0);
}

static void heartbeat_fresh_passes(void)
{
    bg_gate_in in = good();
    int role = -1;
    in.beat[BG_ROLE_DOSE_B] = in.tick - CFG.heartbeat_max_ticks; /* boundary */
    CHECK(bg_rule_heartbeats(in.beat, in.required, in.tick, &CFG, &role) == BG_R_OK);
}

static void heartbeat_stale_blocks_and_names_role(void)
{
    bg_gate_in in = good();
    int role = -1;
    in.beat[BG_ROLE_VERIFY] = in.tick - CFG.heartbeat_max_ticks - 1;
    CHECK(bg_rule_heartbeats(in.beat, in.required, in.tick, &CFG, &role) == BG_R_HEARTBEAT);
    CHECK(role == BG_ROLE_VERIFY);
}

static void heartbeat_never_seen_blocks(void)
{
    bg_gate_in in = good();
    int role = -1;
    in.beat[BG_ROLE_DOSE_A] = -1;
    CHECK(bg_rule_heartbeats(in.beat, in.required, in.tick, &CFG, &role) == BG_R_HEARTBEAT);
    CHECK(role == BG_ROLE_DOSE_A);
    in.required &= ~BG_ROLE_BIT(BG_ROLE_DOSE_A); /* not required: ignored */
    CHECK(bg_rule_heartbeats(in.beat, in.required, in.tick, &CFG, &role) == BG_R_OK);
}

static void fault_latched_blocks(void)
{
    int role = -1;
    CHECK(bg_rule_faults(0, &role) == BG_R_OK);
    CHECK(bg_rule_faults(BG_ROLE_BIT(BG_ROLE_HW), &role) == BG_R_FAULT && role == BG_ROLE_HW);
}

static void beam_writer_is_the_interlock_only(void)
{
    CHECK(bg_rule_beam_writer(BG_ROLE_INTERLOCK) == BG_R_OK);
    for (int r = -1; r < BG_ROLE_COUNT; r++)
        if (r != BG_ROLE_INTERLOCK)
            CHECK(bg_rule_beam_writer(r) == BG_R_NOT_INTERLOCK);
}

static void dose_below_passes(void)
{
    long d[2] = {50, 51};
    CHECK(bg_rule_dose(&RX_X, d, &CFG) == BG_R_OK);
}

static void dose_complete_on_either_channel(void)
{
    long a[2] = {100, 99}, b[2] = {98, 100};
    CHECK(bg_rule_dose(&RX_X, a, &CFG) == BG_R_DOSE_COMPLETE);
    CHECK(bg_rule_dose(&RX_X, b, &CFG) == BG_R_DOSE_COMPLETE);
}

static void dose_disagree_blocks(void)
{
    long ok[2] = {40, 42}, bad[2] = {40, 43}; /* channel A stalled */
    CHECK(bg_rule_dose(&RX_X, ok, &CFG) == BG_R_OK);
    CHECK(bg_rule_dose(&RX_X, bad, &CFG) == BG_R_DOSE_DISAGREE);
}

static void permit_all_good(void)
{
    bg_gate_in in = good();
    bg_verdict v = bg_rules_permit(&in, &CFG);
    CHECK(v.reason == BG_R_OK && v.role == -1);
}

static void permit_checks_roles_first(void)
{
    bg_gate_in in = good();
    in.tok.seq = 0;
    in.faults = BG_ROLE_BIT(BG_ROLE_CONSOLE);
    bg_verdict v = bg_rules_permit(&in, &CFG);
    CHECK(v.reason == BG_R_FAULT && v.role == BG_ROLE_CONSOLE);
    in.faults = 0;
    CHECK(bg_rules_permit(&in, &CFG).reason == BG_R_TOKEN_MISSING);
}

static void continue_stops_on_edit_during_beam(void)
{
    bg_gate_in in = good();
    in.tick = 200; /* well past ttl: expiry does not stop a running beam */
    for (int r = 0; r < BG_ROLE_COUNT; r++)
        in.beat[r] = 199;
    CHECK(bg_rules_continue(&in, &CFG).reason == BG_R_OK);
    in.rx.energy = 10;
    CHECK(bg_rules_continue(&in, &CFG).reason == BG_R_TOKEN_STALE);
}

static void continue_stops_on_dead_role_and_dose(void)
{
    bg_gate_in in = good();
    in.beat[BG_ROLE_CONSOLE] = in.tick - 4;
    bg_verdict v = bg_rules_continue(&in, &CFG);
    CHECK(v.reason == BG_R_HEARTBEAT && v.role == BG_ROLE_CONSOLE);
    in = good();
    in.rb.dose[0] = in.rb.dose[1] = 100;
    CHECK(bg_rules_continue(&in, &CFG).reason == BG_R_DOSE_COMPLETE);
}

int main(void)
{
    RUN(rx_valid_passes);
    RUN(rx_incomplete_blocks);
    RUN(readback_match_passes);
    RUN(readback_wrong_turntable_blocks);
    RUN(readback_wrong_magnet_blocks);
    RUN(readback_moving_blocks);
    RUN(digest_changes_with_every_field);
    RUN(token_valid_passes);
    RUN(token_missing_blocks);
    RUN(token_replayed_blocks);
    RUN(token_expired_blocks);
    RUN(token_stale_after_edit_blocks);
    RUN(token_issue_follows_readback);
    RUN(token_seq_never_wraps);
    RUN(heartbeat_fresh_passes);
    RUN(heartbeat_stale_blocks_and_names_role);
    RUN(heartbeat_never_seen_blocks);
    RUN(fault_latched_blocks);
    RUN(dose_below_passes);
    RUN(dose_complete_on_either_channel);
    RUN(dose_disagree_blocks);
    RUN(permit_all_good);
    RUN(permit_checks_roles_first);
    RUN(continue_stops_on_edit_during_beam);
    RUN(beam_writer_is_the_interlock_only);
    RUN(continue_stops_on_dead_role_and_dose);
    return DONE();
}
