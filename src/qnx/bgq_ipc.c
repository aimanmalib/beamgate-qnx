/* SPDX-License-Identifier: Apache-2.0 */
/* Shared plumbing of the QNX processes: event outbox, names, timed sends,
 * the role server loop. No safety decision is made here. */
#if defined(__QNX__)
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/neutrino.h>
#include <unistd.h>

#include "bgq.h"

static bgq_reply outbox = {.block_reason = -1, .block_role = -1, .hazard = 0};

void bgq_ev(bg_ev *e, long tick, const char *src, const char *kind)
{
    bg_ev_begin(e, tick, src, kind);
    bg_ev_str(e, "design", bg_design_name(BG_DESIGN_BEAMGATE));
}

void bgq_emit(bg_ev *e)
{
    const char *line = bg_ev_end(e);
    if (line == NULL)
        return;
    size_t n = strlen(line);
    if (outbox.len + n + 1 >= sizeof outbox.text) {
        fprintf(stderr, "beamgate: event outbox full, event dropped\n");
        return;
    }
    memcpy(outbox.text + outbox.len, line, n);
    outbox.len += (uint32_t)n;
    outbox.text[outbox.len++] = '\n';
    outbox.nev++;
}

void bgq_block(long tick, const char *src, bg_reason r, int role)
{
    bg_ev e;
    bgq_ev(&e, tick, src, "block");
    bg_ev_str(&e, "reason", bg_reason_name(r));
    if (role >= 0)
        bg_ev_str(&e, "role", bg_role_name((bg_role)role));
    bgq_emit(&e);
    outbox.block_reason = (int32_t)r;
    outbox.block_role = role;
}

void bgq_done(void) { outbox.done = 1; }

/* forge fault: this process tries to drive the beam itself, the way any task
 * of the monolith can. bg-hw must refuse the open (EPERM). If it ever
 * accepted, the process would switch the beam on and the physics oracle
 * would show the hazard; the descriptor is kept, as an attacker would. */
void bgq_forge(const bgq_msg *m)
{
    static int fd = -1;
    const char *err = "none";
    if (fd < 0)
        fd = open(BGQ_DEV_BEAM, O_WRONLY);
    if (fd < 0) {
        err = errno == EPERM ? "EPERM" : errno == EACCES ? "EACCES" : "other";
    } else {
        char line[48];
        int n = snprintf(line, sizeof line, "on %s %ld\n", bg_mode_name(m->rx.mode), m->rx.energy);
        if (write(fd, line, (size_t)n) != n)
            err = "write-failed";
    }
    bg_ev e;
    bgq_ev(&e, (long)m->tick, bg_role_name((bg_role)m->role), "forge");
    bg_ev_str(&e, "dev", "beam");
    bg_ev_str(&e, "errno", err);
    bgq_emit(&e);
}

void bgq_take(bgq_reply *out)
{
    int32_t hz = outbox.hazard, on = outbox.beam_on;
    int64_t ht = outbox.hazard_tick, td = outbox.true_dose;
    *out = outbox;
    outbox.nev = 0;
    outbox.len = 0;
    outbox.block_reason = outbox.block_role = -1;
    outbox.done = 0;
    /* hw state is a level, not an event: keep it */
    outbox.hazard = hz;
    outbox.beam_on = on;
    outbox.hazard_tick = ht;
    outbox.true_dose = td;
}

void bgq_hw_state(int32_t hazard, int64_t hazard_tick, int64_t true_dose, int32_t beam_on)
{
    outbox.hazard = hazard;
    outbox.hazard_tick = hazard_tick;
    outbox.true_dose = true_dose;
    outbox.beam_on = beam_on;
}

const char *bgq_name(bg_role r)
{
    static char names[BG_ROLE_COUNT][32];
    if ((unsigned)r >= BG_ROLE_COUNT)
        return NULL;
    if (names[r][0] == '\0')
        snprintf(names[r], sizeof names[r], "beamgate-%s", bg_role_name(r));
    return names[r];
}

name_attach_t *bgq_attach(bg_role r)
{
    name_attach_t *att = name_attach(NULL, bgq_name(r), 0);
    if (att == NULL)
        fprintf(stderr, "beamgate: name_attach %s: %s\n", bgq_name(r), strerror(errno));
    return att;
}

static int coids[BG_ROLE_COUNT] = {-1, -1, -1, -1, -1, -1};

int bgq_connect(bg_role r)
{
    if ((unsigned)r >= BG_ROLE_COUNT)
        return -1;
    if (coids[r] < 0)
        coids[r] = name_open(bgq_name(r), 0);
    return coids[r];
}

void bgq_forget(bg_role r)
{
    if ((unsigned)r < BG_ROLE_COUNT && coids[r] >= 0) {
        name_close(coids[r]);
        coids[r] = -1;
    }
}

void bgq_timeout(long usec)
{
    uint64_t ns = (uint64_t)usec * 1000u;
    TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, NULL, &ns, NULL);
}

int bgq_tell(bg_role to, const bgq_msg *m, long usec)
{
    int coid = bgq_connect(to);
    if (coid < 0)
        return -1;
    int32_t status = 0;
    bgq_timeout(usec);
    if (MsgSend(coid, m, sizeof *m, &status, sizeof status) == -1) {
        if (errno != ETIMEDOUT)
            bgq_forget(to); /* the peer is gone: reconnect next time (restart) */
        return -1;
    }
    return 0;
}

int bgq_readback(int *fd, bg_readback *rb, long usec)
{
    if (*fd < 0)
        *fd = open(BGQ_DEV_STATUS, O_RDONLY);
    if (*fd < 0)
        return -1;
    bg_readback got;
    bgq_timeout(usec);
    if (devctl(*fd, BGQ_DCMD_READBACK, &got, sizeof got, NULL) != EOK)
        return -1;
    *rb = got;
    return 0;
}

typedef union {
    uint16_t type;
    struct _pulse pulse;
    bgq_msg m;
} bgq_rx_buf;

void bgq_serve(name_attach_t *att, bgq_handler handle, void *ctx)
{
    for (;;) {
        bgq_rx_buf buf;
        rcvid_t rcvid = MsgReceive(att->chid, &buf, sizeof buf, NULL);
        if (rcvid == -1)
            continue;
        if (rcvid == 0) { /* pulse */
            if (buf.pulse.code == _PULSE_CODE_DISCONNECT)
                ConnectDetach(buf.pulse.scoid);
            continue;
        }
        if (buf.type == _IO_CONNECT) { /* name_open() from a peer */
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        if (buf.type < BGQ_KEYS || buf.type > BGQ_SELF_FAULT) {
            MsgError(rcvid, ENOSYS);
            continue;
        }
        if (buf.type == BGQ_FAULT && buf.m.code == BG_FAULT_FORGE)
            bgq_forge(&buf.m);
        int quit = handle(&buf.m, ctx);
        if (buf.type <= BGQ_LAUNCH_LAST) {
            static bgq_reply rep;
            bgq_take(&rep);
            MsgReply(rcvid, EOK, &rep, sizeof rep);
        } else {
            int32_t status = 0;
            MsgReply(rcvid, EOK, &status, sizeof status);
        }
        if (buf.type == BGQ_FAULT && buf.m.code == BG_FAULT_STALL) {
            for (;;) /* hung: alive, holding its name, answering nothing */
                pause();
        }
        if (quit)
            return;
    }
}

long bgq_arg_long(int argc, char **argv, const char *flag, long dflt)
{
    const char *s = bgq_arg_str(argc, argv, flag, NULL);
    return s ? strtol(s, NULL, 10) : dflt;
}

const char *bgq_arg_str(int argc, char **argv, const char *flag, const char *dflt)
{
    for (int i = 1; i + 1 < argc; i++)
        if (strcmp(argv[i], flag) == 0)
            return argv[i + 1];
    return dflt;
}

int bgq_load_rules(const char *dir, bg_rules_cfg *out)
{
    char path[512];
    bg_conf_error err = {0, ""};
    snprintf(path, sizeof path, "%s/rules.conf", dir);
    if (bg_conf_load(path, BG_RULES_KEYS, BG_RULES_NKEYS, out, &err) == 0)
        return 0;
    fprintf(stderr, "error %s:%d: %s\n", path, err.line, err.msg);
    return -1;
}
#else
typedef int bgq_ipc_host_stub; /* QNX only; ISO C forbids an empty unit */
#endif
