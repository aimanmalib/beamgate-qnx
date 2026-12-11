/* SPDX-License-Identifier: Apache-2.0 */
/* bg-hw: the simulated machine as a QNX resource manager.
 *
 *   bg-hw -i INTERLOCK_PID [-c CONFIG_DIR] [-T SEND_TIMEOUT_USEC]
 *
 *   /dev/beamgate/status  read: one text line of machine state;
 *                         devctl READBACK: the bg_readback verify and the
 *                         interlock decide on; devctl CTL: bg-launch only
 *   /dev/beamgate/setup   write "<X|E> <energy>": position turntable + magnets
 *   /dev/beamgate/beam    write "on <X|E> <energy>" | "off" | "arm".
 *                         io_open refuses O_WRONLY with EPERM to every process
 *                         except the interlock (pid given by bg-launch).
 *
 * The physics (bg_hw_step) and the dead-man watchdog run in src/core/: the
 * watchdog is bg_rule_heartbeats() on the last tick the interlock wrote to
 * the beam, the same rule the host harness applies. When the interlock's
 * beam connection closes (the process died), the beam drops at once. */
#if defined(__QNX__)
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>
#include <sys/stat.h>
#include <unistd.h>

#include "bgq.h"

enum { DEV_STATUS = 0, DEV_SETUP, DEV_BEAM, DEV_COUNT };
static const char *const DEV_PATH[DEV_COUNT] = {BGQ_DEV_STATUS, BGQ_DEV_SETUP, BGQ_DEV_BEAM};

static struct {
    iofunc_attr_t attr[DEV_COUNT];
    bg_hw hw;
    bg_model_cfg mcfg;
    bg_rules_cfg rcfg;
    long tick;
    long il_beat[BG_ROLE_COUNT]; /* only the interlock slot is used */
    pid_t interlock, launch;
    int hung; /* stall fault: no heartbeat, no readback, no positioning */
    long timeout;
    bg_hazard seen;
} M;

static int dev_of(const iofunc_attr_t *a) { return (int)(a - M.attr); }

static void publish(void)
{
    bgq_hw_state((int32_t)M.hw.hazard, M.hw.hazard_tick, M.hw.true_dose, M.hw.beam_on);
}

static void beam_drop(bg_reason why)
{
    if (!M.hw.beam_on)
        return;
    bg_hw_beam(&M.hw, 0, BG_MODE_NONE, 0);
    bgq_block(M.tick, "hw", why, BG_ROLE_INTERLOCK);
    publish();
}

static int hw_open(resmgr_context_t *ctp, io_open_t *msg, RESMGR_HANDLE_T *handle, void *extra)
{
    int writer = ctp->info.pid == M.interlock ? BG_ROLE_INTERLOCK : -1;
    if (dev_of(handle) == DEV_BEAM && (msg->connect.ioflag & _IO_FLAG_WR) &&
        bg_rule_beam_writer(writer) != BG_R_OK) {
        bg_ev e;
        bgq_ev(&e, M.tick, "hw", "beam-open-denied");
        bg_ev_int(&e, "pid", (long)ctp->info.pid);
        bg_ev_str(&e, "errno", "EPERM");
        bgq_emit(&e);
        bgq_block(M.tick, "hw", BG_R_NOT_INTERLOCK, -1);
        return EPERM;
    }
    return iofunc_open_default(ctp, msg, handle, extra);
}

static int hw_close(resmgr_context_t *ctp, void *reserved, RESMGR_OCB_T *ocb)
{
    if (dev_of(ocb->attr) == DEV_BEAM && (ocb->ioflag & _IO_FLAG_WR))
        beam_drop(BG_R_HEARTBEAT); /* the interlock's connection is gone */
    return iofunc_close_ocb_default(ctp, reserved, ocb);
}

static int hw_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (st != EOK)
        return st;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE)
        return ENOSYS;
    static char line[192];
    int len = snprintf(line, sizeof line,
                       "tick=%ld turntable=%s magnet=%ld moving=%d beam=%s mode=%s dose_a=%ld "
                       "dose_b=%ld\n",
                       M.tick, bg_tt_name(M.hw.tt), M.hw.magnet, bg_hw_moving(&M.hw, M.tick),
                       M.hw.beam_on ? "on" : "off", bg_mode_name(M.hw.beam_mode), M.hw.dose[0],
                       M.hw.dose[1]);
    off_t off = ocb->offset;
    size_t n = off >= len ? 0 : (size_t)(len - off);
    if (n > _IO_READ_GET_NBYTES(msg))
        n = _IO_READ_GET_NBYTES(msg);
    ocb->offset += (off_t)n;
    MsgReply(ctp->rcvid, (long)n, line + (n ? off : 0), n);
    return _RESMGR_NOREPLY;
}

static int parse_setting(const char *s, bg_mode *mode, long *energy)
{
    char m[8];
    if (sscanf(s, "%7s %ld", m, energy) != 2)
        return -1;
    int v = bg_mode_parse(m);
    if (v != BG_MODE_X && v != BG_MODE_E)
        return -1;
    *mode = (bg_mode)v;
    return 0;
}

static int command(int dev, const char *s)
{
    bg_mode mode;
    long energy;
    if (dev == DEV_SETUP) {
        if (M.hung)
            return EAGAIN;
        if (parse_setting(s, &mode, &energy) != 0)
            return EINVAL;
        bg_hw_position(&M.hw, &M.mcfg, mode, energy, M.tick);
        return EOK;
    }
    /* DEV_BEAM: only the interlock holds it open for writing */
    M.il_beat[BG_ROLE_INTERLOCK] = M.tick;
    if (strncmp(s, "on ", 3) == 0 && parse_setting(s + 3, &mode, &energy) == 0)
        bg_hw_beam(&M.hw, 1, mode, energy);
    else if (strncmp(s, "off", 3) == 0)
        bg_hw_beam(&M.hw, 0, BG_MODE_NONE, 0);
    else if (strncmp(s, "arm", 3) != 0)
        return EINVAL;
    publish();
    return EOK;
}

static int hw_write(resmgr_context_t *ctp, io_write_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (st != EOK)
        return st;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE)
        return ENOSYS;
    int dev = dev_of(ocb->attr);
    if (dev == DEV_STATUS)
        return EBADF;
    size_t n = _IO_WRITE_GET_NBYTES(msg);
    char buf[64];
    size_t k = n < sizeof buf - 1 ? n : sizeof buf - 1;
    ssize_t got = resmgr_msgread(ctp, buf, k, sizeof msg->i);
    if (got < 0)
        return errno;
    buf[got] = '\0';
    st = command(dev, buf);
    if (st != EOK)
        return st;
    _IO_SET_WRITE_NBYTES(ctp, n);
    return EOK;
}

static void heartbeat(long tick)
{
    if (M.hung)
        return;
    bgq_msg m = {.type = BGQ_HEARTBEAT, .role = BG_ROLE_HW, .tick = tick};
    bgq_tell(BG_ROLE_INTERLOCK, &m, M.timeout);
}

static void step(long tick, const bg_rx *screen)
{
    int role = -1;
    /* dead-man: a silent interlock cannot keep the beam on */
    if (M.hw.beam_on && bg_rule_heartbeats(M.il_beat, BG_ROLE_BIT(BG_ROLE_INTERLOCK), tick, &M.rcfg,
                                           &role) != BG_R_OK)
        beam_drop(BG_R_HEARTBEAT);
    if (bg_hw_step(&M.hw, &M.mcfg, screen, tick) != M.seen) {
        M.seen = M.hw.hazard;
        bg_ev e;
        bgq_ev(&e, tick, "physics", "hazard");
        bg_ev_str(&e, "hazard", bg_hazard_name(M.hw.hazard));
        bg_ev_str(&e, "beam_mode", bg_mode_name(M.hw.beam_mode));
        bg_ev_str(&e, "turntable", bg_tt_name(M.hw.tt));
        bg_ev_int(&e, "magnet", M.hw.magnet);
        bg_ev_int(&e, "true_dose", M.hw.true_dose);
        bgq_emit(&e);
    }
    publish();
}

static int control(bgq_hwctl *c)
{
    long tick = (long)c->tick;
    switch (c->op) {
    case BGQ_HW_BEGIN:
        M.tick = tick;
        break;
    case BGQ_HW_BEAT:
        heartbeat(tick);
        break;
    case BGQ_HW_STEP:
        step(tick, &c->screen);
        break;
    case BGQ_HW_STALL:
        bg_hw_stall(&M.hw, c->arg);
        break;
    case BGQ_HW_FAULT:
        if (c->arg == BG_FAULT_STALL) {
            M.hung = 1; /* the controller hangs; the simulated physics goes on */
        } else {
            bgq_msg m = {.type = BGQ_SELF_FAULT, .role = BG_ROLE_HW, .tick = tick};
            bgq_tell(BG_ROLE_INTERLOCK, &m, M.timeout);
        }
        break;
    case BGQ_HW_DOWN: /* bg-launch: the interlock died */
        beam_drop(BG_R_HEARTBEAT);
        break;
    default:
        return EINVAL;
    }
    bgq_take(&c->out);
    return EOK;
}

static int hw_devctl(resmgr_context_t *ctp, io_devctl_t *msg, RESMGR_OCB_T *ocb)
{
    int st = iofunc_devctl_default(ctp, msg, ocb);
    if (st != _RESMGR_DEFAULT)
        return st;
    void *data = _DEVCTL_DATA(msg->i);
    size_t nbytes = 0;
    switch (msg->i.dcmd) {
    case BGQ_DCMD_READBACK:
        if (M.hung)
            return EAGAIN;
        bg_hw_readback(&M.hw, M.tick, (bg_readback *)data);
        nbytes = sizeof(bg_readback);
        break;
    case BGQ_DCMD_CTL:
        if (ctp->info.pid != M.launch)
            return EPERM;
        if (msg->i.nbytes < sizeof(bgq_hwctl))
            return EINVAL;
        st = control((bgq_hwctl *)data);
        if (st != EOK)
            return st;
        nbytes = sizeof(bgq_hwctl);
        break;
    default:
        return ENOTTY;
    }
    memset(&msg->o, 0, sizeof msg->o);
    msg->o.nbytes = (uint32_t)nbytes;
    return _RESMGR_PTR(ctp, &msg->o, sizeof msg->o + nbytes);
}

int main(int argc, char **argv)
{
    const char *dir = bgq_arg_str(argc, argv, "-c", "config");
    char path[512];
    bg_conf_error err = {0, ""};
    snprintf(path, sizeof path, "%s/model.conf", dir);
    if (bg_conf_load(path, BG_MODEL_KEYS, BG_MODEL_NKEYS, &M.mcfg, &err) != 0) {
        fprintf(stderr, "error %s:%d: %s\n", path, err.line, err.msg);
        return 2;
    }
    if (bgq_load_rules(dir, &M.rcfg) != 0)
        return 2;
    M.interlock = (pid_t)bgq_arg_long(argc, argv, "-i", 0);
    M.launch = getppid();
    M.timeout = bgq_arg_long(argc, argv, "-T", 50000);
    if (M.interlock <= 0) {
        fprintf(stderr, "usage: bg-hw -i INTERLOCK_PID [-c DIR] [-T usec]\n");
        return 2;
    }
    bg_hw_init(&M.hw);
    for (int r = 0; r < BG_ROLE_COUNT; r++)
        M.il_beat[r] = -1;

    dispatch_t *dpp = dispatch_create();
    if (dpp == NULL)
        return 1;
    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = sizeof(io_devctl_t) + sizeof(bgq_hwctl);
    static resmgr_connect_funcs_t cf;
    static resmgr_io_funcs_t iof;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &cf, _RESMGR_IO_NFUNCS, &iof);
    cf.open = hw_open;
    iof.read = hw_read;
    iof.write = hw_write;
    iof.devctl = hw_devctl;
    iof.close_ocb = hw_close;
    for (int d = 0; d < DEV_COUNT; d++) {
        /* 0666: every process may open; the beam's writer is checked in hw_open */
        iofunc_attr_init(&M.attr[d], S_IFCHR | 0666, NULL, NULL);
        if (resmgr_attach(dpp, &rattr, DEV_PATH[d], _FTYPE_ANY, 0, &cf, &iof, &M.attr[d]) == -1) {
            fprintf(stderr, "bg-hw: resmgr_attach %s: %s\n", DEV_PATH[d], strerror(errno));
            return 1;
        }
    }
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        dispatch_context_t *got = dispatch_block(ctp);
        if (got == NULL)
            continue;
        ctp = got;
        dispatch_handler(ctp);
    }
}
#else
typedef int bg_hw_host_stub; /* QNX only; ISO C forbids an empty unit */
#endif
