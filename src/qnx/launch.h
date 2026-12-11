/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_QNX_LAUNCH_H
#define BEAMGATE_QNX_LAUNCH_H
#if defined(__QNX__)
#include <signal.h>
#include <sys/types.h>

#include "beamgate/sim.h"
#include "bgq.h"

/* bg-launch state: the supervisor (bg_launch.c) and the clock (launch_run.c). */
typedef struct {
    bg_launch_cfg cfg;
    const char *bindir, *confdir, *scn_path;
    bg_scenario scn;
    pid_t pid[BG_ROLE_COUNT]; /* -1 = down */
    int restarts[BG_ROLE_COUNT];
    int hw_fd; /* /dev/beamgate/status, for devctl CTL */
    long tick;
    bg_rx screen; /* what the operator typed: the physics oracle's reference */
    /* outcome, gathered from the roles' answers */
    bg_reason last;
    int last_role, done, hazard, beam_on;
    long hazard_tick, true_dose;
} launch_t;

extern volatile sig_atomic_t launch_stop; /* SIGINT/SIGTERM: end the run, clean up */

/* bg_launch.c */
int launch_spawn(launch_t *L, bg_role r, long from_tick); /* 0 when the role is up */
void launch_kill(launch_t *L, bg_role r);                 /* SIGKILL one child and reap it */
int launch_role_of(const launch_t *L, pid_t pid);

/* launch_run.c: plays the scenario; returns 0 expectation met, 1 missed. */
int launch_run(launch_t *L);
void launch_role_died(launch_t *L, bg_role r);

#endif
#endif
