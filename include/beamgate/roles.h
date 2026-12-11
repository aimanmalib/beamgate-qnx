/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_ROLES_H
#define BEAMGATE_ROLES_H

#include <stddef.h>

#include "beamgate/conf.h"
#include "beamgate/model.h"
#include "beamgate/rules.h"
#include "beamgate/scenario.h"
#include "beamgate/types.h"

/* The roles of the beamgate design as small state machines. Each role keeps
 * only its own state and learns everything else from messages. The host
 * harness (src/sim/harness.c) and the QNX processes (src/qnx/) run these same
 * functions, so the two differ only in how messages travel. Every safety
 * decision is a call into rules.c. */

/* console: the operator's keyboard and screen. */
typedef struct {
    bg_rx rx;      /* what the operator typed */
    bg_token tok;  /* last token verify sent back */
    int confirmed; /* data entry confirmed at least once */
    int beam_req;  /* beam key pressed, request not yet sent */
} bg_console;

/* What bg_console_key asks the transport to do after a key. */
#define BG_CON_RX 1u       /* send rx to the interlock (every key) */
#define BG_CON_VERIFY 2u   /* send rx to verify for a new token */
#define BG_CON_POSITION 4u /* command the machine to position for rx */
#define BG_CON_STOP 8u     /* ask the interlock to stop the beam */

void bg_console_init(bg_console *c);
unsigned bg_console_key(bg_console *c, bg_key k, long value);

/* verify: compares the prescription with the hardware readback, issues tokens. */
typedef struct {
    bg_rx rx;
    uint32_t next_seq;
    int pending; /* a request waits for a matching readback */
} bg_verify;

void bg_verify_init(bg_verify *v);
void bg_verify_request(bg_verify *v, const bg_rx *rx);
/* BG_R_OK: *tok is new, send it to the console. BG_R_SEQ_EXHAUSTED: refused
 * for good, log a block. BG_R_COUNT: nothing to do this tick. Any other
 * reason: the machine does not match yet, the request stays pending. */
bg_reason bg_verify_tick(bg_verify *v, const bg_readback *rb, long tick, bg_token *tok);

/* interlock: the only role that may switch the beam on. */
typedef struct {
    bg_gate_in gate;
    bg_token active; /* token the running beam was granted with */
    int beam_on;
} bg_interlock;

typedef enum {
    BG_IL_IDLE = 0, /* nothing changed */
    BG_IL_BEAM_ON,  /* request granted: switch the beam on with gate.rx */
    BG_IL_REFUSED,  /* request refused: v holds the reason */
    BG_IL_BEAM_OFF  /* a rule failed while on: switch the beam off, v holds the reason */
} bg_il_act;

void bg_interlock_init(bg_interlock *il);
void bg_interlock_beat(bg_interlock *il, bg_role r, long tick);
void bg_interlock_rx(bg_interlock *il, const bg_rx *rx);
void bg_interlock_fault(bg_interlock *il, bg_role r);
/* A supervisor reports that role r died: its heartbeat counts as never seen. */
void bg_interlock_down(bg_interlock *il, bg_role r);
/* One interlock tick. req = token presented with a beam request, or NULL. */
bg_il_act bg_interlock_tick(bg_interlock *il, long tick, const bg_readback *rb, const bg_token *req,
                            const bg_rules_cfg *cfg, bg_verdict *v);
/* The beam was switched off from outside (stop key, dead machine). Returns 1 if it was on. */
int bg_interlock_off(bg_interlock *il);

/* Process supervision on QNX (config/roles.conf). Times are wall-clock
 * microseconds: they pace the simulation and bound a blocked message; no
 * safety rule reads them. A role that is not restarted stays down, and with
 * it the beam. */
typedef struct {
    long tick_period_usec;  /* pause between two simulation ticks */
    long send_timeout_usec; /* a role that does not answer within this is skipped this tick */
    long restart_console, restart_verify, restart_dose_a, restart_dose_b; /* 1 = restart, 0 = stay down */
    long restart_limit;     /* restarts per role and run */
} bg_launch_cfg;

extern const bg_conf_key BG_LAUNCH_KEYS[];
extern const size_t BG_LAUNCH_NKEYS;
/* 1 when the role is restarted after it dies (interlock and hw never are). */
int bg_launch_restarts(const bg_launch_cfg *cfg, bg_role r);

#endif
