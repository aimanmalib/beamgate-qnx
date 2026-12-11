/* SPDX-License-Identifier: Apache-2.0 */
/* The clock of a QNX run. A timer pulse (timer_create, period from
 * config/roles.conf) paces the simulation ticks; within one tick bg-launch
 * walks the roles with synchronous messages in the order of the host
 * harness (src/sim/harness.c):
 *   machine tick -> faults + keys -> heartbeats -> verify -> beam request
 *   -> interlock -> machine step (dead-man watchdog, physics oracle)
 * A role that does not answer within send_timeout_usec is skipped for that
 * tick; its heartbeat stops, which the interlock's rules catch. A role that
 * dies is reported to the interlock (or, for the interlock itself, to the
 * machine) and restarted only if config/roles.conf says so. */
#if defined(__QNX__)
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/wait.h>
#include <time.h>

#include "launch.h"

#define PULSE_TICK (_PULSE_CODE_MINAVAIL + 1)

static void out_ev(launch_t *L, bg_ev *e)
{
    const char *line = bg_ev_end(e);
    if (line != NULL)
        printf("%s\n", line);
    (void)L;
}

static void collect(launch_t *L, const bgq_reply *rep, int from_hw)
{
    size_t n = rep->len < sizeof rep->text ? rep->len : sizeof rep->text;
    fwrite(rep->text, 1, n, stdout);
    if (rep->block_reason >= 0) {
        L->last = (bg_reason)rep->block_reason;
        L->last_role = rep->block_role;
    }
    if (rep->done)
        L->done = 1;
    if (from_hw) {
        L->hazard = rep->hazard;
        L->hazard_tick = (long)rep->hazard_tick;
        L->true_dose = (long)rep->true_dose;
        L->beam_on = rep->beam_on;
    }
}

static void send_role(launch_t *L, bg_role r, uint16_t type, int32_t code, int subject)
{
    if (L->pid[r] <= 0)
        return;
    int coid = bgq_connect(r);
    if (coid < 0)
        return;
    bgq_msg m = {.type = type, .role = (uint16_t)(subject >= 0 ? subject : (int)r), .code = code,
                 .tick = L->tick, .rx = L->screen};
    static bgq_reply rep;
    bgq_timeout(L->cfg.send_timeout_usec);
    if (MsgSend(coid, &m, sizeof m, &rep, sizeof rep) == -1) {
        if (errno != ETIMEDOUT)
            bgq_forget(r);
        return;
    }
    collect(L, &rep, 0);
}

static void hw_ctl(launch_t *L, int32_t op, int32_t arg)
{
    if (L->pid[BG_ROLE_HW] <= 0 || L->hw_fd < 0)
        return;
    static bgq_hwctl c;
    memset(&c, 0, sizeof c);
    c.op = op;
    c.arg = arg;
    c.tick = L->tick;
    c.screen = L->screen;
    bgq_timeout(L->cfg.send_timeout_usec);
    if (devctl(L->hw_fd, BGQ_DCMD_CTL, &c, sizeof c, NULL) == EOK)
        collect(L, &c.out, 1);
}

void launch_role_died(launch_t *L, bg_role r)
{
    if (r == BG_ROLE_HW) {
        if (L->beam_on) { /* no machine, no beam: the power is gone */
            bg_ev e;
            bgq_ev(&e, L->tick, "launch", "block");
            bg_ev_str(&e, "reason", bg_reason_name(BG_R_HEARTBEAT));
            bg_ev_str(&e, "role", bg_role_name(r));
            out_ev(L, &e);
            L->last = BG_R_HEARTBEAT;
            L->last_role = (int)r;
        }
        L->beam_on = 0;
        return;
    }
    if (r == BG_ROLE_INTERLOCK)
        hw_ctl(L, BGQ_HW_DOWN, (int32_t)r);
    else
        send_role(L, BG_ROLE_INTERLOCK, BGQ_DOWN, 0, (int)r);
    if (bg_launch_restarts(&L->cfg, r) && L->restarts[r] < L->cfg.restart_limit) {
        L->restarts[r]++;
        int ok = launch_spawn(L, r, L->tick) == 0;
        bg_ev e;
        bgq_ev(&e, L->tick, "launch", "restart");
        bg_ev_str(&e, "role", bg_role_name(r));
        bg_ev_str(&e, "result", ok ? "up" : "failed");
        out_ev(L, &e);
    }
}

static void fault(launch_t *L, bg_fault f, bg_role r)
{
    int dose = r == BG_ROLE_DOSE_A || r == BG_ROLE_DOSE_B;
    if (f == BG_FAULT_FORGE) { /* the role itself tries to open the beam */
        send_role(L, r, BGQ_FAULT, f, -1);
        return;
    }
    if (f == BG_FAULT_CORRUPT) { /* the role's own self-check fires */
        if (r == BG_ROLE_HW)
            hw_ctl(L, BGQ_HW_FAULT, f);
        else
            send_role(L, r, BGQ_FAULT, f, -1);
        return;
    }
    if (dose) /* the channel's electronics stop counting */
        hw_ctl(L, BGQ_HW_STALL, r == BG_ROLE_DOSE_A ? 0 : 1);
    if (f == BG_FAULT_STALL) {
        if (r == BG_ROLE_HW)
            hw_ctl(L, BGQ_HW_FAULT, f);
        else if (!dose) /* a silent dose channel keeps beating */
            send_role(L, r, BGQ_FAULT, f, -1);
        return;
    }
    launch_kill(L, r); /* a real SIGKILL on a real process */
    launch_role_died(L, r);
}

/* Children that died without being told to. */
static void reap(launch_t *L)
{
    pid_t pid;
    while ((pid = waitpid(-1, NULL, WNOHANG)) > 0) {
        int r = launch_role_of(L, pid);
        if (r < 0)
            continue;
        L->pid[r] = -1;
        bgq_forget((bg_role)r);
        bg_ev e;
        bgq_ev(&e, L->tick, "launch", "died");
        bg_ev_str(&e, "role", bg_role_name((bg_role)r));
        out_ev(L, &e);
        launch_role_died(L, (bg_role)r);
    }
}

static void step_event(launch_t *L, const bg_step *st)
{
    bg_ev e;
    if (st->kind == BG_STEP_KEY) {
        bgq_ev(&e, L->tick, "operator", "key");
        bg_ev_str(&e, "key", bg_key_name((bg_key)st->code));
        if (st->code == BG_KEY_MODE)
            bg_ev_str(&e, "value", bg_mode_name((bg_mode)st->value));
        else if (st->code == BG_KEY_ENERGY || st->code == BG_KEY_DOSE)
            bg_ev_int(&e, "value", st->value);
    } else {
        bgq_ev(&e, L->tick, "scenario", "fault");
        bg_ev_str(&e, "fault", bg_fault_name((bg_fault)st->code));
        bg_ev_str(&e, "role", bg_role_name((bg_role)st->value));
    }
    out_ev(L, &e);
}

static void one_tick(launch_t *L, int *next)
{
    static const bg_role beaters[] = {BG_ROLE_CONSOLE, BG_ROLE_VERIFY, BG_ROLE_INTERLOCK,
                                      BG_ROLE_DOSE_A, BG_ROLE_DOSE_B};
    reap(L);
    hw_ctl(L, BGQ_HW_BEGIN, 0);
    for (; *next < L->scn.nsteps && L->scn.steps[*next].tick == L->tick; (*next)++) {
        const bg_step *st = &L->scn.steps[*next];
        step_event(L, st);
        if (st->kind == BG_STEP_FAULT) {
            fault(L, (bg_fault)st->code, (bg_role)st->value);
        } else if (st->code == BG_KEY_MODE) {
            L->screen.mode = (bg_mode)st->value;
        } else if (st->code == BG_KEY_ENERGY) {
            L->screen.energy = st->value;
        } else if (st->code == BG_KEY_DOSE) {
            L->screen.dose = st->value;
        }
    }
    send_role(L, BG_ROLE_CONSOLE, BGQ_KEYS, 0, -1);
    for (size_t i = 0; i < sizeof beaters / sizeof beaters[0]; i++)
        send_role(L, beaters[i], BGQ_BEAT, 0, -1);
    hw_ctl(L, BGQ_HW_BEAT, 0);
    send_role(L, BG_ROLE_VERIFY, BGQ_WORK, 0, -1);
    send_role(L, BG_ROLE_CONSOLE, BGQ_REQUEST, 0, -1);
    send_role(L, BG_ROLE_INTERLOCK, BGQ_WORK, 0, -1);
    hw_ctl(L, BGQ_HW_STEP, 0);
    fflush(stdout);
}

static bg_result outcome(const launch_t *L)
{
    bg_result r = {BG_OUT_BLOCKED, (int)L->last, L->last_role, L->tick, L->true_dose};
    if (L->hazard != BG_HZ_NONE) {
        r.outcome = BG_OUT_UNSAFE;
        r.detail = L->hazard;
        r.role = -1;
        r.tick = L->hazard_tick;
    } else if (L->done) {
        r.outcome = BG_OUT_DELIVERED;
        r.detail = 0;
        r.role = -1;
    }
    return r;
}

static void finish(launch_t *L, const bg_result *r)
{
    const bg_design d = BG_DESIGN_BEAMGATE;
    bg_ev e;
    bgq_ev(&e, L->tick, "replay", "outcome");
    bg_ev_str(&e, "scenario", L->scn.name);
    bg_ev_str(&e, "outcome", bg_outcome_name(r->outcome));
    if (r->outcome == BG_OUT_BLOCKED)
        bg_ev_str(&e, "reason", bg_reason_name((bg_reason)r->detail));
    if (r->outcome == BG_OUT_UNSAFE)
        bg_ev_str(&e, "hazard", bg_hazard_name((bg_hazard)r->detail));
    if (r->role >= 0)
        bg_ev_str(&e, "role", bg_role_name((bg_role)r->role));
    bg_ev_int(&e, "true_dose", r->true_dose);
    bg_ev_str(&e, "expect", bg_sim_expect_met(&L->scn, d, r) ? "met" : "missed");
    out_ev(L, &e);
    fflush(stdout);
    const char *detail = r->outcome == BG_OUT_BLOCKED  ? bg_reason_name((bg_reason)r->detail)
                         : r->outcome == BG_OUT_UNSAFE ? bg_hazard_name((bg_hazard)r->detail)
                                                       : NULL;
    const char *expect = bg_scn_expect(&L->scn, d) == NULL ? "none"
                         : bg_sim_expect_met(&L->scn, d, r) ? "met"
                                                            : "missed";
    fprintf(stderr, "%s %s %s%s%s expect %s\n", L->scn.name, bg_design_name(d),
            bg_outcome_name(r->outcome), detail ? " " : "", detail ? detail : "", expect);
}

int launch_run(launch_t *L)
{
    L->last = BG_R_INCOMPLETE;
    L->last_role = -1;
    int chid = ChannelCreate(0);
    int coid = chid < 0 ? -1 : ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, SIGEV_PULSE_PRIO_INHERIT, PULSE_TICK, 0);
    timer_t tid;
    if (coid < 0 || timer_create(CLOCK_MONOTONIC, &ev, &tid) != 0) {
        fprintf(stderr, "bg-launch: tick timer: %s\n", strerror(errno));
        return 2;
    }
    long p = L->cfg.tick_period_usec;
    struct itimerspec its = {{p / 1000000, (p % 1000000) * 1000}, {p / 1000000, (p % 1000000) * 1000}};
    timer_settime(tid, 0, &its, NULL);

    bg_ev e;
    bgq_ev(&e, 0, "replay", "start");
    bg_ev_str(&e, "scenario", L->scn.name);
    bg_ev_int(&e, "end", L->scn.end);
    bg_ev_str(&e, "host", "qnx");
    out_ev(L, &e);

    int next = 0;
    for (L->tick = 0; L->tick <= L->scn.end && !launch_stop; L->tick++) {
        struct _pulse pulse;
        if (MsgReceivePulse(chid, &pulse, sizeof pulse, NULL) == -1) {
            L->tick--; /* interrupted: wait again (or stop) */
            continue;
        }
        one_tick(L, &next);
    }
    timer_delete(tid);
    if (launch_stop) {
        fprintf(stderr, "bg-launch: stopped before the end of the scenario\n");
        return 2;
    }
    L->tick = L->scn.end;
    bg_result r = outcome(L);
    finish(L, &r);
    return bg_sim_expect_met(&L->scn, BG_DESIGN_BEAMGATE, &r) ? 0 : 1;
}
#else
typedef int launch_run_host_stub; /* QNX only; ISO C forbids an empty unit */
#endif
