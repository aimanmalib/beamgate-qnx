/* SPDX-License-Identifier: Apache-2.0 */
/* bg-console: the operator's keyboard and screen, one QNX process.
 *
 *   bg-console -s FILE.scn [-t FROM_TICK] [-T SEND_TIMEOUT_USEC]
 *
 * Plays the keystrokes of a scenario when bg-launch says a tick has come
 * (BGQ_KEYS). What a key means is bg_console_key() from src/core/roles.c;
 * this file only carries the result: edits to the interlock, confirm to
 * verify, positioning to the machine through /dev/beamgate/setup. */
#if defined(__QNX__)
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "bgq.h"

typedef struct {
    bg_scenario scn;
    int next; /* next scenario step */
    bg_console con;
    int setup_fd;
    long timeout;
} console_ctx;

static console_ctx C; /* the scenario is large: keep it off the stack */

static void tell(bg_role to, uint16_t type, long tick)
{
    bgq_msg m = {.type = type, .role = BG_ROLE_CONSOLE, .tick = tick, .rx = C.con.rx, .tok = C.con.tok};
    bgq_tell(to, &m, C.timeout);
}

static void position(void)
{
    if (C.setup_fd < 0)
        C.setup_fd = open(BGQ_DEV_SETUP, O_WRONLY);
    if (C.setup_fd < 0)
        return;
    char line[32];
    int n = snprintf(line, sizeof line, "%s %ld\n", bg_mode_name(C.con.rx.mode), C.con.rx.energy);
    bgq_timeout(C.timeout);
    if (write(C.setup_fd, line, (size_t)n) != n && errno != ETIMEDOUT) {
        close(C.setup_fd); /* the machine went away: reopen next time */
        C.setup_fd = -1;
    }
}

static void keys(long tick)
{
    for (; C.next < C.scn.nsteps && C.scn.steps[C.next].tick <= tick; C.next++) {
        const bg_step *st = &C.scn.steps[C.next];
        if (st->kind != BG_STEP_KEY || st->tick < tick)
            continue; /* faults belong to bg-launch; earlier ticks were before this process */
        unsigned act = bg_console_key(&C.con, (bg_key)st->code, st->value);
        if (act & BG_CON_VERIFY)
            tell(BG_ROLE_VERIFY, BGQ_VERIFY, tick);
        if (act & BG_CON_STOP)
            tell(BG_ROLE_INTERLOCK, BGQ_STOP, tick);
        if (act & BG_CON_RX)
            tell(BG_ROLE_INTERLOCK, BGQ_RX, tick);
        if (act & BG_CON_POSITION)
            position();
    }
}

static int handle(const bgq_msg *m, void *ctx)
{
    (void)ctx;
    switch (m->type) {
    case BGQ_KEYS:
        keys((long)m->tick);
        break;
    case BGQ_BEAT:
        tell(BG_ROLE_INTERLOCK, BGQ_HEARTBEAT, (long)m->tick);
        break;
    case BGQ_REQUEST:
        if (C.con.beam_req) {
            C.con.beam_req = 0;
            tell(BG_ROLE_INTERLOCK, BGQ_BEAM_REQ, (long)m->tick);
        }
        break;
    case BGQ_TOKEN:
        C.con.tok = m->tok; /* verify's answer to our confirm */
        break;
    case BGQ_FAULT:
        if (m->code == BG_FAULT_CORRUPT)
            tell(BG_ROLE_INTERLOCK, BGQ_SELF_FAULT, (long)m->tick);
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
    const char *path = bgq_arg_str(argc, argv, "-s", NULL);
    long from = bgq_arg_long(argc, argv, "-t", 0);
    C.timeout = bgq_arg_long(argc, argv, "-T", 50000);
    C.setup_fd = -1;
    bg_scn_error err = {0, ""};
    if (path == NULL || bg_scn_load(path, &C.scn, &err) != 0) {
        fprintf(stderr, "bg-console: scenario %s:%d: %s\n", path ? path : "(none, use -s)", err.line,
                err.msg);
        return 2;
    }
    while (C.next < C.scn.nsteps && C.scn.steps[C.next].tick < from)
        C.next++; /* a restarted console starts with an empty screen */
    bg_console_init(&C.con);
    name_attach_t *att = bgq_attach(BG_ROLE_CONSOLE);
    if (att == NULL)
        return 1;
    bgq_serve(att, handle, NULL);
    name_detach(att, 0);
    return 0;
}
#else
typedef int bg_console_host_stub; /* QNX only; ISO C forbids an empty unit */
#endif
