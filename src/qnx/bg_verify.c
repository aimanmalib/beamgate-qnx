/* SPDX-License-Identifier: Apache-2.0 */
/* bg-verify: compares the confirmed prescription with the machine readback
 * and issues numbered setup tokens, one QNX process.
 *
 *   bg-verify [-T SEND_TIMEOUT_USEC]
 *
 * The readback comes from devctl() on /dev/beamgate/status; the decision is
 * bg_verify_tick() -> bg_token_issue() in src/core/. */
#if defined(__QNX__)
#include <stdio.h>

#include "bgq.h"

typedef struct {
    bg_verify ver;
    bg_readback rb; /* last readback; kept when the machine does not answer */
    int status_fd;
    long timeout;
} verify_ctx;

static void work(verify_ctx *v, long tick)
{
    bgq_readback(&v->status_fd, &v->rb, v->timeout);
    bg_token t;
    bg_reason r = bg_verify_tick(&v->ver, &v->rb, tick, &t);
    if (r == BG_R_SEQ_EXHAUSTED) {
        bgq_block(tick, "verify", r, -1);
    } else if (r == BG_R_OK) {
        bgq_msg m = {.type = BGQ_TOKEN, .role = BG_ROLE_VERIFY, .tick = tick, .tok = t};
        bgq_tell(BG_ROLE_CONSOLE, &m, v->timeout);
        bg_ev e;
        bgq_ev(&e, tick, "verify", "token");
        bg_ev_int(&e, "seq", (long)t.seq);
        bg_ev_str(&e, "mode", bg_mode_name(v->ver.rx.mode));
        bg_ev_int(&e, "energy", v->ver.rx.energy);
        bgq_emit(&e);
    }
}

static int handle(const bgq_msg *m, void *ctx)
{
    verify_ctx *v = ctx;
    bgq_msg out = {.role = BG_ROLE_VERIFY, .tick = m->tick};
    switch (m->type) {
    case BGQ_VERIFY:
        bg_verify_request(&v->ver, &m->rx);
        break;
    case BGQ_WORK:
        work(v, (long)m->tick);
        break;
    case BGQ_BEAT:
        out.type = BGQ_HEARTBEAT;
        bgq_tell(BG_ROLE_INTERLOCK, &out, v->timeout);
        break;
    case BGQ_FAULT:
        if (m->code == BG_FAULT_CORRUPT) {
            out.type = BGQ_SELF_FAULT;
            bgq_tell(BG_ROLE_INTERLOCK, &out, v->timeout);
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
    static verify_ctx v;
    v.status_fd = -1;
    v.timeout = bgq_arg_long(argc, argv, "-T", 50000);
    /* A fresh verify numbers its tokens from 1 again; the interlock refuses
     * every number it has already seen (token-replayed), so a restart never
     * reopens an old token. */
    bg_verify_init(&v.ver);
    name_attach_t *att = bgq_attach(BG_ROLE_VERIFY);
    if (att == NULL)
        return 1;
    bgq_serve(att, handle, &v);
    name_detach(att, 0);
    return 0;
}
#else
typedef int bg_verify_host_stub; /* QNX only; ISO C forbids an empty unit */
#endif
