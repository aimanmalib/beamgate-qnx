/* SPDX-License-Identifier: Apache-2.0 */
/* bg-launch: starts the beamgate processes, locks their abilities, watches
 * them and drives the simulation clock.
 *
 *   sudo -n bg-launch [-c CONFIG_DIR] FILE.scn
 *
 * Started as root (sudo) only because registering /dev/beamgate and the
 * channel names needs the `pathspace` ability. Before any child exists it
 * allows exactly that ability to non-root processes, denies and locks the
 * dangerous ones, and drops to the invoking user (SUDO_UID/SUDO_GID): every
 * child runs unprivileged and cannot raise its abilities again. Without root
 * it runs as is and says so. Events go to stdout as JSONL in simulation
 * ticks, one summary line per run goes to stderr (same format as bg-replay).
 * On exit it terminates only the processes it started. */
#if defined(__QNX__)
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/procmgr.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "launch.h"

volatile sig_atomic_t launch_stop;
static launch_t L; /* the scenario is large: keep it off the stack */

static void on_signal(int sig)
{
    (void)sig;
    launch_stop = 1;
}

static int lock_abilities(void)
{
    if (geteuid() != 0) {
        fprintf(stderr, "bg-launch: not root: children run with the caller's abilities\n");
        return 0;
    }
    const char *su = getenv("SUDO_UID"), *sg = getenv("SUDO_GID");
    long uid = su ? strtol(su, NULL, 10) : 0, gid = sg ? strtol(sg, NULL, 10) : 0;
    if (uid <= 0 || gid <= 0) {
        fprintf(stderr, "bg-launch: start with sudo from a normal user; children never run as root\n");
        return -1;
    }
    const unsigned keep = PROCMGR_ADN_NONROOT | PROCMGR_AOP_INHERIT_YES | PROCMGR_AOP_LOCK;
    int st = procmgr_ability(0, keep | PROCMGR_AOP_ALLOW | PROCMGR_AID_PATHSPACE,
                             keep | PROCMGR_AOP_DENY | PROCMGR_AID_SPAWN_SETUID,
                             keep | PROCMGR_AOP_DENY | PROCMGR_AID_SETUID,
                             keep | PROCMGR_AOP_DENY | PROCMGR_AID_MEM_PHYS,
                             keep | PROCMGR_AOP_DENY | PROCMGR_AID_IO,
                             keep | PROCMGR_AOP_DENY | PROCMGR_AID_INTERRUPT, PROCMGR_AID_EOL);
    if (st != EOK) {
        fprintf(stderr, "bg-launch: procmgr_ability: %s\n", strerror(st));
        return -1;
    }
    if (setgid((gid_t)gid) != 0 || setuid((uid_t)uid) != 0) {
        fprintf(stderr, "bg-launch: dropping to uid %ld: %s\n", uid, strerror(errno));
        return -1;
    }
    return 0;
}

static void naptime(void)
{
    struct timespec ts = {0, 10 * 1000 * 1000};
    nanosleep(&ts, NULL);
}

/* A role is up when its name (or, for hw, its device) answers. */
static int role_up(launch_t *Lp, bg_role r)
{
    if (r == BG_ROLE_HW) {
        if (Lp->hw_fd < 0)
            Lp->hw_fd = open(BGQ_DEV_STATUS, O_RDONLY);
        return Lp->hw_fd >= 0;
    }
    bgq_forget(r);
    return bgq_connect(r) >= 0;
}

int launch_spawn(launch_t *Lp, bg_role r, long from_tick)
{
    char exe[512], t[24], from[24], ipid[24];
    const char *name = r == BG_ROLE_DOSE_A || r == BG_ROLE_DOSE_B ? "dose" : bg_role_name(r);
    snprintf(exe, sizeof exe, "%s/bg-%s", Lp->bindir, name);
    snprintf(t, sizeof t, "%ld", Lp->cfg.send_timeout_usec);
    snprintf(from, sizeof from, "%ld", from_tick);
    snprintf(ipid, sizeof ipid, "%ld", (long)Lp->pid[BG_ROLE_INTERLOCK]);
    char *args[12] = {exe, "-T", t};
    int n = 3;
    switch (r) {
    case BG_ROLE_CONSOLE:
        args[n++] = "-s", args[n++] = (char *)Lp->scn_path, args[n++] = "-t", args[n++] = from;
        break;
    case BG_ROLE_INTERLOCK:
        args[n++] = "-c", args[n++] = (char *)Lp->confdir;
        break;
    case BG_ROLE_HW:
        args[n++] = "-c", args[n++] = (char *)Lp->confdir, args[n++] = "-i", args[n++] = ipid;
        break;
    case BG_ROLE_DOSE_A:
    case BG_ROLE_DOSE_B:
        args[n++] = "-r", args[n++] = (char *)bg_role_name(r);
        break;
    default:
        break;
    }
    args[n] = NULL;
    pid_t pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        execv(exe, args);
        fprintf(stderr, "bg-launch: exec %s: %s\n", exe, strerror(errno));
        _exit(127);
    }
    Lp->pid[r] = pid;
    for (int i = 0; i < 300 && !launch_stop; i++) {
        if (role_up(Lp, r))
            return 0;
        if (waitpid(pid, NULL, WNOHANG) == pid) {
            Lp->pid[r] = -1;
            break;
        }
        naptime();
    }
    fprintf(stderr, "bg-launch: %s did not come up\n", bg_role_name(r));
    return -1;
}

void launch_kill(launch_t *Lp, bg_role r)
{
    if (Lp->pid[r] <= 0)
        return;
    kill(Lp->pid[r], SIGKILL);
    waitpid(Lp->pid[r], NULL, 0);
    Lp->pid[r] = -1;
    bgq_forget(r);
}

int launch_role_of(const launch_t *Lp, pid_t pid)
{
    for (int r = 0; r < BG_ROLE_COUNT; r++)
        if (Lp->pid[r] == pid)
            return r;
    return -1;
}

/* End of run: ask the roles to quit, then terminate whatever is left of
 * the processes this launch started (and nothing else). */
static void shutdown_all(launch_t *Lp)
{
    static const bg_role order[] = {BG_ROLE_CONSOLE, BG_ROLE_VERIFY, BG_ROLE_DOSE_A,
                                    BG_ROLE_DOSE_B, BG_ROLE_INTERLOCK};
    for (size_t i = 0; i < sizeof order / sizeof order[0]; i++) {
        bg_role r = order[i];
        int coid = Lp->pid[r] > 0 ? bgq_connect(r) : -1;
        if (coid < 0)
            continue;
        bgq_msg m = {.type = BGQ_QUIT, .tick = Lp->tick};
        static bgq_reply rep;
        bgq_timeout(Lp->cfg.send_timeout_usec);
        MsgSend(coid, &m, sizeof m, &rep, sizeof rep);
    }
    if (Lp->hw_fd >= 0)
        close(Lp->hw_fd);
    for (int r = 0; r < BG_ROLE_COUNT; r++) {
        if (Lp->pid[r] <= 0)
            continue;
        int reaped = 0;
        for (int i = 0; i < 50 && !reaped; i++) {
            reaped = waitpid(Lp->pid[r], NULL, WNOHANG) == Lp->pid[r];
            if (!reaped)
                naptime();
            if (i == 0 && !reaped)
                kill(Lp->pid[r], SIGTERM); /* hung roles and the machine do not quit by message */
        }
        if (!reaped)
            launch_kill(Lp, (bg_role)r);
        Lp->pid[r] = -1;
    }
}

static int load(launch_t *Lp, int argc, char **argv)
{
    Lp->confdir = bgq_arg_str(argc, argv, "-c", "config");
    Lp->scn_path = argc > 1 ? argv[argc - 1] : NULL;
    static char self[512];
    snprintf(self, sizeof self, "%s", argv[0]);
    Lp->bindir = dirname(self);
    char path[512];
    bg_conf_error err = {0, ""};
    snprintf(path, sizeof path, "%s/roles.conf", Lp->confdir);
    if (bg_conf_load(path, BG_LAUNCH_KEYS, BG_LAUNCH_NKEYS, &Lp->cfg, &err) != 0) {
        fprintf(stderr, "error %s:%d: %s\n", path, err.line, err.msg);
        return -1;
    }
    bg_scn_error se = {0, ""};
    if (Lp->scn_path == NULL || bg_scn_load(Lp->scn_path, &Lp->scn, &se) != 0) {
        fprintf(stderr, "error %s:%d: %s\n", Lp->scn_path ? Lp->scn_path : "(no scenario)", se.line,
                se.msg);
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    for (int r = 0; r < BG_ROLE_COUNT; r++)
        L.pid[r] = -1;
    L.hw_fd = -1;
    if (argc < 2 || load(&L, argc, argv) != 0) {
        fprintf(stderr, "usage: sudo -n bg-launch [-c CONFIG_DIR] FILE.scn\n");
        return 2;
    }
    if (lock_abilities() != 0)
        return 2;
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    /* interlock first: bg-hw is told its pid, the only writer of the beam */
    static const bg_role order[] = {BG_ROLE_INTERLOCK, BG_ROLE_HW,     BG_ROLE_VERIFY,
                                    BG_ROLE_DOSE_A,    BG_ROLE_DOSE_B, BG_ROLE_CONSOLE};
    int rc = 0;
    for (size_t i = 0; i < sizeof order / sizeof order[0] && rc == 0; i++)
        if (launch_spawn(&L, order[i], 0) != 0)
            rc = 2;
    if (rc == 0)
        rc = launch_run(&L);
    shutdown_all(&L);
    return rc;
}
#else
typedef int bg_launch_host_stub; /* QNX only; ISO C forbids an empty unit */
#endif
