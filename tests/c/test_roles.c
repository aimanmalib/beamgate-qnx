/* SPDX-License-Identifier: Apache-2.0 */
/* The shared role state machines (src/core/roles.c) and the supervision
 * config keys. Limits are a frozen fixture, not config/rules.conf.
 *   test_roles               run the cases
 *   test_roles conf FILE     load FILE as roles.conf, print "key value" lines */
#include <stdio.h>
#include <string.h>

#include "beamgate/roles.h"
#include "check.h"

static const bg_rules_cfg CFG = {.token_ttl_ticks = 10, .heartbeat_max_ticks = 3, .dose_disagree_max = 2};
static const bg_rx RX_X = {BG_MODE_X, 25, 100};

static bg_readback rb_for(const bg_rx *rx)
{
    bg_readback rb = {bg_mode_tt(rx->mode), rx->energy, 0, {0, 0}};
    return rb;
}

static void beat_all(bg_interlock *il, long tick)
{
    for (int r = 0; r < BG_ROLE_COUNT; r++)
        bg_interlock_beat(il, (bg_role)r, tick);
}

static void console_edits_send_rx_only(void)
{
    bg_console c;
    bg_console_init(&c);
    CHECK(bg_console_key(&c, BG_KEY_MODE, BG_MODE_X) == BG_CON_RX);
    CHECK(bg_console_key(&c, BG_KEY_ENERGY, 25) == BG_CON_RX);
    CHECK(bg_console_key(&c, BG_KEY_DOSE, 100) == BG_CON_RX);
    CHECK(c.rx.mode == BG_MODE_X && c.rx.energy == 25 && c.rx.dose == 100);
}

static void console_confirm_asks_verify_and_positions(void)
{
    bg_console c;
    bg_console_init(&c);
    c.tok = (bg_token){3, 1, 9};
    unsigned a = bg_console_key(&c, BG_KEY_CONFIRM, 0);
    CHECK(a == (BG_CON_RX | BG_CON_VERIFY | BG_CON_POSITION));
    CHECK(c.tok.seq == 0); /* an old token never covers new data entry */
    /* after confirm, an edit moves the machine but asks for no token */
    CHECK(bg_console_key(&c, BG_KEY_MODE, BG_MODE_E) == (BG_CON_RX | BG_CON_POSITION));
    CHECK(bg_console_key(&c, BG_KEY_DOSE, 50) == BG_CON_RX);
}

static void console_beam_and_stop(void)
{
    bg_console c;
    bg_console_init(&c);
    CHECK(bg_console_key(&c, BG_KEY_BEAM, 0) == BG_CON_RX && c.beam_req == 1);
    CHECK(bg_console_key(&c, BG_KEY_STOP, 0) == (BG_CON_RX | BG_CON_STOP));
}

static void verify_waits_for_matching_readback(void)
{
    bg_verify v;
    bg_token t;
    bg_verify_init(&v);
    bg_readback rb = rb_for(&RX_X);
    CHECK(bg_verify_tick(&v, &rb, 1, &t) == BG_R_COUNT); /* idle */
    bg_verify_request(&v, &RX_X);
    rb.moving = 1;
    CHECK(bg_verify_tick(&v, &rb, 2, &t) == BG_R_HW_MOVING && v.pending);
    rb.moving = 0;
    CHECK(bg_verify_tick(&v, &rb, 3, &t) == BG_R_OK && !v.pending);
    CHECK(t.seq == 1 && t.issued == 3 && t.digest == bg_rx_digest(&RX_X));
    CHECK(bg_verify_tick(&v, &rb, 4, &t) == BG_R_COUNT);
}

static void verify_exhausted_refuses_for_good(void)
{
    bg_verify v;
    bg_token t;
    bg_verify_init(&v);
    v.next_seq = 0; /* every number used */
    bg_readback rb = rb_for(&RX_X);
    bg_verify_request(&v, &RX_X);
    CHECK(bg_verify_tick(&v, &rb, 5, &t) == BG_R_SEQ_EXHAUSTED && !v.pending);
}

/* An interlock that has seen RX_X, fresh heartbeats and a matching readback at tick 10. */
static bg_interlock ready(bg_token *tok)
{
    bg_interlock il;
    bg_interlock_init(&il);
    bg_interlock_rx(&il, &RX_X);
    beat_all(&il, 10);
    *tok = (bg_token){1, 8, bg_rx_digest(&RX_X)};
    return il;
}

static void interlock_grants_once_per_token(void)
{
    bg_token tok;
    bg_interlock il = ready(&tok);
    bg_readback rb = rb_for(&RX_X);
    bg_verdict v;
    CHECK(bg_interlock_tick(&il, 10, &rb, NULL, &CFG, &v) == BG_IL_IDLE);
    CHECK(bg_interlock_tick(&il, 10, &rb, &tok, &CFG, &v) == BG_IL_BEAM_ON && il.beam_on);
    CHECK(bg_interlock_tick(&il, 10, &rb, &tok, &CFG, &v) == BG_IL_IDLE); /* already on */
    CHECK(bg_interlock_off(&il) == 1 && bg_interlock_off(&il) == 0);
    CHECK(bg_interlock_tick(&il, 10, &rb, &tok, &CFG, &v) == BG_IL_REFUSED);
    CHECK(v.reason == BG_R_TOKEN_REPLAYED);
}

static void interlock_refuses_stale_token(void)
{
    bg_token tok;
    bg_interlock il = ready(&tok);
    bg_rx edited = RX_X;
    edited.mode = BG_MODE_E;
    bg_interlock_rx(&il, &edited);
    bg_readback rb = rb_for(&edited);
    bg_verdict v;
    CHECK(bg_interlock_tick(&il, 10, &rb, &tok, &CFG, &v) == BG_IL_REFUSED);
    CHECK(v.reason == BG_R_TOKEN_STALE);
}

static void interlock_stops_when_role_reported_down(void)
{
    bg_token tok;
    bg_interlock il = ready(&tok);
    bg_readback rb = rb_for(&RX_X);
    bg_verdict v;
    CHECK(bg_interlock_tick(&il, 10, &rb, &tok, &CFG, &v) == BG_IL_BEAM_ON);
    bg_interlock_down(&il, BG_ROLE_VERIFY);
    CHECK(bg_interlock_tick(&il, 10, &rb, NULL, &CFG, &v) == BG_IL_BEAM_OFF);
    CHECK(v.reason == BG_R_HEARTBEAT && v.role == BG_ROLE_VERIFY && !il.beam_on);
}

static void interlock_stops_on_latched_fault(void)
{
    bg_token tok;
    bg_interlock il = ready(&tok);
    bg_readback rb = rb_for(&RX_X);
    bg_verdict v;
    bg_interlock_fault(&il, BG_ROLE_DOSE_B);
    CHECK(bg_interlock_tick(&il, 10, &rb, &tok, &CFG, &v) == BG_IL_REFUSED);
    CHECK(v.reason == BG_R_FAULT && v.role == BG_ROLE_DOSE_B);
}

static void interlock_ends_on_full_dose(void)
{
    bg_token tok;
    bg_interlock il = ready(&tok);
    bg_readback rb = rb_for(&RX_X);
    bg_verdict v;
    CHECK(bg_interlock_tick(&il, 10, &rb, &tok, &CFG, &v) == BG_IL_BEAM_ON);
    rb.dose[0] = rb.dose[1] = RX_X.dose;
    CHECK(bg_interlock_tick(&il, 10, &rb, NULL, &CFG, &v) == BG_IL_BEAM_OFF);
    CHECK(v.reason == BG_R_DOSE_COMPLETE);
}

static void beat_ignores_bad_role_and_old_tick(void)
{
    bg_interlock il;
    bg_interlock_init(&il);
    bg_interlock_beat(&il, BG_ROLE_HW, 7);
    bg_interlock_beat(&il, BG_ROLE_HW, 5);
    bg_interlock_beat(&il, (bg_role)BG_ROLE_COUNT, 9);
    bg_interlock_fault(&il, (bg_role)BG_ROLE_COUNT);
    CHECK(il.gate.beat[BG_ROLE_HW] == 7 && il.gate.faults == 0);
}

static void launch_restart_policy(void)
{
    bg_launch_cfg c = {0};
    c.restart_console = 1;
    c.restart_dose_b = 1;
    CHECK(bg_launch_restarts(&c, BG_ROLE_CONSOLE) && bg_launch_restarts(&c, BG_ROLE_DOSE_B));
    CHECK(!bg_launch_restarts(&c, BG_ROLE_VERIFY) && !bg_launch_restarts(&c, BG_ROLE_DOSE_A));
    CHECK(!bg_launch_restarts(&c, BG_ROLE_INTERLOCK) && !bg_launch_restarts(&c, BG_ROLE_HW));
}

static void launch_conf_rejects_bad_values(void)
{
    bg_launch_cfg c;
    bg_conf_error err;
    const char *good = "tick_period_usec = 1000\nsend_timeout_usec = 1000\nrestart_console = 1\n"
                       "restart_verify = 0\nrestart_dose_a = 0\nrestart_dose_b = 0\nrestart_limit = 2\n";
    CHECK(bg_conf_parse(good, BG_LAUNCH_KEYS, BG_LAUNCH_NKEYS, &c, &err) == 0);
    CHECK(c.restart_console == 1 && c.restart_limit == 2);
    char bad[512];
    snprintf(bad, sizeof bad, "%s", good);
    memcpy(strstr(bad, "restart_console = 1"), "restart_console = 2", 19);
    CHECK(bg_conf_parse(bad, BG_LAUNCH_KEYS, BG_LAUNCH_NKEYS, &c, &err) != 0 && err.line == 3);
    CHECK(bg_conf_parse("restart_hw = 1\n", BG_LAUNCH_KEYS, BG_LAUNCH_NKEYS, &c, &err) != 0);
}

static int dump_conf(const char *path)
{
    bg_launch_cfg c;
    bg_conf_error err = {0, ""};
    if (bg_conf_load(path, BG_LAUNCH_KEYS, BG_LAUNCH_NKEYS, &c, &err) != 0) {
        printf("error %s:%d: %s\n", path, err.line, err.msg);
        return 1;
    }
    for (size_t i = 0; i < BG_LAUNCH_NKEYS; i++)
        printf("%s %ld\n", BG_LAUNCH_KEYS[i].key,
               *(const long *)(const void *)((const char *)&c + BG_LAUNCH_KEYS[i].offset));
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "conf") == 0)
        return dump_conf(argv[2]);
    RUN(console_edits_send_rx_only);
    RUN(console_confirm_asks_verify_and_positions);
    RUN(console_beam_and_stop);
    RUN(verify_waits_for_matching_readback);
    RUN(verify_exhausted_refuses_for_good);
    RUN(interlock_grants_once_per_token);
    RUN(interlock_refuses_stale_token);
    RUN(interlock_stops_when_role_reported_down);
    RUN(interlock_stops_on_latched_fault);
    RUN(interlock_ends_on_full_dose);
    RUN(beat_ignores_bad_role_and_old_tick);
    RUN(launch_restart_policy);
    RUN(launch_conf_rejects_bad_values);
    return DONE();
}
