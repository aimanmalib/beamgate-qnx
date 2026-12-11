/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_EVENTS_H
#define BEAMGATE_EVENTS_H

#include <stddef.h>

/* One JSON object per line (JSONL). Every event carries the simulation tick,
 * the source role or design, and an event kind; never a wall-clock time.
 * The builder writes into a fixed buffer so the QNX layer can send the line
 * in a message as well as write it to a file. Overflow marks the event bad. */

#define BG_EV_MAX 512

typedef struct {
    char buf[BG_EV_MAX];
    size_t len;
    int bad;
} bg_ev;

void bg_ev_begin(bg_ev *e, long tick, const char *src, const char *kind);
void bg_ev_str(bg_ev *e, const char *key, const char *val);
void bg_ev_int(bg_ev *e, const char *key, long val);
/* Closes the object. Returns the line (no newline) or NULL if it overflowed. */
const char *bg_ev_end(bg_ev *e);

#endif
