/* SPDX-License-Identifier: Apache-2.0 */
/* bg-interlock: the only process that may switch the beam on, one QNX process.
 *
 *   bg-interlock [-c CONFIG_DIR] [-T SEND_TIMEOUT_USEC]
 *
 * Everything it knows arrives as a message: the prescription and beam
 * requests from the console, heartbeats and self-check faults from every
 * role, death notices from bg-launch. Each tick (BGQ_WORK) it reads the
 * machine readback and calls bg_interlock_tick() -> bg_rules_permit() /
 * bg_rules_continue() in src/core/. The beam itself is a write to
 * /dev/beamgate/beam, which bg-hw opens for writing to this process only.
 * While the beam is on, every tick re-arms it ("arm"): a silent interlock
 * lets the machine's dead-man switch drop the beam. */
#if defined(__QNX__)
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "bgq.h"

typedef struct {
    bg_interlock il;
    bg_rules_cfg cfg;
    bg_readback rb;
    bg_token req;
    int has_req;
    int status_fd, beam_fd;
    long timeout;
} interlock_ctx;

static void beam_write(interlock_ctx *x, const char *cmd)
{
    if (x->beam_fd < 0)
        x->beam_fd = open(BGQ_DEV_BEAM, O_WRONLY);
    if (x->beam_fd < 0) {
        fprintf(stderr, "bg-interlock: open %s: %s\n", BGQ_DEV_BEAM, strerror(errno));
        return;
    }
    size_t n = strlen(cmd);
    bgq_timeout(x->timeout);
    if (write(x->beam_fd, cmd, n) != (ssize_t)n)
        fprintf(stderr, "bg-interlock: write beam: %s\n", strerror(errno));
}

static void beam_off_event(long tick, bg_reason why, int role)
{
    if (why == BG_R_DOSE_COMPLETE) {
        bg_ev e;
        bgq_ev(&e, tick, "interlock", "beam-off");
        bg_ev_str(&e, "reason", bg_reason_name(why));
        bgq_emit(&e);
        bgq_done();
    } else {
        bgq_block(tick, "interlock", why, role);
    }
}

static void work(interlock_ctx *x, long tick)
{
    bgq_readback(&x->status_fd, &x->rb, x->timeout);
    bg_verdict v;
    bg_il_act act = bg_interlock_tick(&x->il, tick, &x->rb, x->has_req ? &x->req : NULL, &x->cfg, &v);
    x->has_req = 0;
    switch (act) {
    case BG_IL_REFUSED:
        bgq_block(tick, "interlock", v.reason, v.role);
        break;
    case BG_IL_BEAM_ON: {
        const bg_rx *rx = &x->il.gate.rx;
        char cmd[48];
        snprintf(cmd, sizeof cmd, "on %s %ld\n", bg_mode_name(rx->mode), rx->energy);
        beam_write(x, cmd);
        bg_ev e;
        bgq_ev(&e, tick, "interlock", "beam-on");
        bg_ev_str(&e, "mode", bg_mode_name(rx->mode));
        bg_ev_int(&e, "energy", rx->energy);
        bg_ev_int(&e, "token", (long)x->il.active.seq);
        bgq_emit(&e);
        break;
    }
    case BG_IL_BEAM_OFF:
        beam_write(x, "off\n");
        beam_off_event(tick, v.reason, v.role);
        break;
    default:
        if (x->il.beam_on)
            beam_write(x, "arm\n");
        break;
    }
}

static int handle(const bgq_msg *m, void *ctx)
{
    interlock_ctx *x = ctx;
    long tick = (long)m->tick;
    switch (m->type) {
    case BGQ_RX:
        bg_interlock_rx(&x->il, &m->rx);
        break;
    case BGQ_BEAM_REQ:
        x->req = m->tok;
        x->has_req = 1;
        break;
    case BGQ_STOP:
        if (bg_interlock_off(&x->il)) {
            beam_write(x, "off\n");
            bgq_block(tick, "interlock", BG_R_STOPPED, -1);
        }
        break;
    case BGQ_HEARTBEAT:
        bg_interlock_beat(&x->il, (bg_role)m->role, tick);
        break;
    case BGQ_SELF_FAULT:
        bg_interlock_fault(&x->il, (bg_role)m->role);
        break;
    case BGQ_DOWN: /* from bg-launch: a role died */
        bg_interlock_down(&x->il, (bg_role)m->role);
        break;
    case BGQ_BEAT:
        bg_interlock_beat(&x->il, BG_ROLE_INTERLOCK, tick);
        break;
    case BGQ_WORK:
        work(x, tick);
        break;
    case BGQ_FAULT:
        if (m->code == BG_FAULT_CORRUPT)
            bg_interlock_fault(&x->il, BG_ROLE_INTERLOCK);
        break;
    case BGQ_QUIT:
        return 1;
    default:
        break;
    }
    return 0;
}

int main(int argc, char **argv)
{
    static interlock_ctx x;
    x.status_fd = x.beam_fd = -1;
    x.timeout = bgq_arg_long(argc, argv, "-T", 50000);
    if (bgq_load_rules(bgq_arg_str(argc, argv, "-c", "config"), &x.cfg) != 0)
        return 2;
    bg_interlock_init(&x.il);
    name_attach_t *att = bgq_attach(BG_ROLE_INTERLOCK);
    if (att == NULL)
        return 1;
    bgq_serve(att, handle, &x);
    if (x.beam_fd >= 0)
        close(x.beam_fd);
    name_detach(att, 0);
    return 0;
}
#else
typedef int bg_interlock_host_stub; /* QNX only; ISO C forbids an empty unit */
#endif
