/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_QNX_BGQ_H
#define BEAMGATE_QNX_BGQ_H
#if defined(__QNX__)
/* The message protocol between the beamgate processes on QNX.
 *
 * bg-launch is the clock: once per simulation tick it walks the processes in
 * a fixed order with synchronous messages (MsgSend blocks until the role has
 * done its part), so a run on QNX is as deterministic as the host harness.
 * Each role answers with the JSONL events it produced since its last answer.
 * Role-to-role traffic (console -> interlock, verify -> console, every role
 * -> interlock heartbeats) uses the same messages with a short status reply.
 * bg-hw is a resource manager; launch talks to it with devctl(). */
#include <devctl.h>
#include <stdint.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>

#include "beamgate/events.h"
#include "beamgate/roles.h"

#define BGQ_DEV_STATUS "/dev/beamgate/status"
#define BGQ_DEV_SETUP "/dev/beamgate/setup"
#define BGQ_DEV_BEAM "/dev/beamgate/beam"

/* Message types start above the system I/O range so a name_attach channel can
 * tell them from _IO_CONNECT and friends. */
enum {
    /* from launch, answered with a bgq_reply */
    BGQ_KEYS = _IO_MAX + 1, /* console: apply this tick's keystrokes */
    BGQ_BEAT,               /* every role: send your heartbeat to the interlock */
    BGQ_WORK,               /* verify, interlock: do this tick's job */
    BGQ_REQUEST,            /* console: send a pending beam request */
    BGQ_FAULT,              /* code = bg_fault: corrupt latches, stall hangs, forge opens the beam */
    BGQ_DOWN,               /* interlock: role `role` died */
    BGQ_QUIT,               /* end of run */
    /* role to role, answered with an int32 status */
    BGQ_RX,         /* console -> interlock: prescription on screen */
    BGQ_VERIFY,     /* console -> verify: please verify rx */
    BGQ_TOKEN,      /* verify -> console: token for the confirmed rx */
    BGQ_BEAM_REQ,   /* console -> interlock: beam request with token */
    BGQ_STOP,       /* console -> interlock: operator stop */
    BGQ_HEARTBEAT,  /* role -> interlock */
    BGQ_SELF_FAULT, /* role -> interlock: my self-check failed */
    BGQ_LAUNCH_LAST = BGQ_QUIT
};

typedef struct {
    uint16_t type;
    uint16_t role; /* sender, or the role a DOWN/HEARTBEAT is about */
    int32_t code;  /* bg_fault for BGQ_FAULT */
    int64_t tick;
    bg_rx rx;
    bg_token tok;
} bgq_msg;

#define BGQ_TEXT 3072
typedef struct {
    int32_t nev;
    int32_t block_reason; /* last block among these events, -1 none */
    int32_t block_role;
    int32_t done;         /* treatment finished (full dose, beam off) */
    int32_t hazard;       /* hw: latched hazard */
    int32_t beam_on;      /* hw: beam state after this step */
    int64_t hazard_tick, true_dose;
    uint32_t len;
    char text[BGQ_TEXT];  /* nev JSONL lines, each ending in '\n' */
} bgq_reply;

/* devctl() on /dev/beamgate/status. READBACK is open to every reader; CTL
 * is accepted only from the process that started bg-hw (bg-launch). */
enum { BGQ_HW_BEGIN = 1, BGQ_HW_BEAT, BGQ_HW_STEP, BGQ_HW_STALL, BGQ_HW_FAULT, BGQ_HW_DOWN };
typedef struct {
    int32_t op;
    int32_t arg; /* channel for STALL, bg_fault for FAULT, role for DOWN */
    int64_t tick;
    bg_rx screen; /* STEP: what the operator typed, for the physics oracle */
    bgq_reply out;
} bgq_hwctl;

#define BGQ_DCMD_READBACK __DIOF(_DCMD_MISC, 0x42, bg_readback)
#define BGQ_DCMD_CTL __DIOTF(_DCMD_MISC, 0x43, bgq_hwctl)

/* Events this process produced since its last answer to launch. */
void bgq_ev(bg_ev *e, long tick, const char *src, const char *kind);
void bgq_emit(bg_ev *e);
void bgq_block(long tick, const char *src, bg_reason r, int role);
void bgq_done(void);
/* forge fault: try to open the beam for writing and report what happened. */
void bgq_forge(const bgq_msg *m);
void bgq_take(bgq_reply *out); /* copies the outbox into out and empties it */
/* hw only: physics state carried by every answer (a level, not an event). */
void bgq_hw_state(int32_t hazard, int64_t hazard_tick, int64_t true_dose, int32_t beam_on);

/* Names and connections. */
const char *bgq_name(bg_role r); /* "beamgate-<role>" */
name_attach_t *bgq_attach(bg_role r);
int bgq_connect(bg_role r); /* name_open, cached per role; -1 if not there */
void bgq_forget(bg_role r); /* drop a cached connection (peer died) */
/* Arms a kernel timeout for the next blocking send (MsgSend, devctl, write). */
void bgq_timeout(long usec);
/* Role-to-role message with timeout; 0 ok, -1 failed (errno set). */
int bgq_tell(bg_role to, const bgq_msg *m, long usec);
/* Opens a /dev/beamgate path, -1 on failure. Readback with timeout. */
int bgq_readback(int *fd, bg_readback *rb, long usec);

/* Role server loop: receives on att, handles system messages and pulses,
 * calls handle() for beamgate messages, then replies (outbox for launch
 * messages, status for the rest). Returns when handle() returns 1 (quit). A
 * stall fault makes the loop reply and then hang for good. */
typedef int (*bgq_handler)(const bgq_msg *m, void *ctx);
void bgq_serve(name_attach_t *att, bgq_handler handle, void *ctx);

/* Common argument: -c <config dir>, -T <send timeout usec>. */
long bgq_arg_long(int argc, char **argv, const char *flag, long dflt);
const char *bgq_arg_str(int argc, char **argv, const char *flag, const char *dflt);
int bgq_load_rules(const char *dir, bg_rules_cfg *out);

#endif
#endif
