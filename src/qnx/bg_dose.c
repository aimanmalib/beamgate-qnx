/* SPDX-License-Identifier: Apache-2.0 */
/* bg-dose: one dosimeter channel monitor, one QNX process per channel.
 *
 *   bg-dose -r dose-a|dose-b [-T SEND_TIMEOUT_USEC]
 *
 * The channel's count lives in the machine (bg-hw) and reaches the
 * interlock in the readback; this process is the channel's electronics: it
 * proves it is alive with a heartbeat and reports its own self-check fault.
 * A dead or silent channel is caught by the rules in src/core/ (heartbeat,
 * dose-disagree), never here. */
#if defined(__QNX__)
#include <stdio.h>
#include <string.h>

#include "bgq.h"

typedef struct {
    bg_role role;
    long timeout;
} dose_ctx;

static int handle(const bgq_msg *m, void *ctx)
{
    const dose_ctx *d = ctx;
    bgq_msg out = {.role = (uint16_t)d->role, .tick = m->tick};
    switch (m->type) {
    case BGQ_BEAT:
        out.type = BGQ_HEARTBEAT;
        bgq_tell(BG_ROLE_INTERLOCK, &out, d->timeout);
        break;
    case BGQ_FAULT:
        if (m->code == BG_FAULT_CORRUPT) {
            out.type = BGQ_SELF_FAULT;
            bgq_tell(BG_ROLE_INTERLOCK, &out, d->timeout);
        }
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
    static dose_ctx d;
    int r = bg_role_parse(bgq_arg_str(argc, argv, "-r", ""));
    if (r != BG_ROLE_DOSE_A && r != BG_ROLE_DOSE_B) {
        fprintf(stderr, "usage: bg-dose -r dose-a|dose-b [-T usec]\n");
        return 2;
    }
    d.role = (bg_role)r;
    d.timeout = bgq_arg_long(argc, argv, "-T", 50000);
    name_attach_t *att = bgq_attach(d.role);
    if (att == NULL)
        return 1;
    bgq_serve(att, handle, &d);
    name_detach(att, 0);
    return 0;
}
#else
typedef int bg_dose_host_stub; /* QNX only; ISO C forbids an empty unit */
#endif
