/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <string.h>

#include "beamgate/events.h"

static void put(bg_ev *e, const char *s, size_t n)
{
    if (e->bad || e->len + n >= sizeof e->buf) {
        e->bad = 1;
        return;
    }
    memcpy(e->buf + e->len, s, n);
    e->len += n;
    e->buf[e->len] = '\0';
}

static void puts_raw(bg_ev *e, const char *s) { put(e, s, strlen(s)); }

/* JSON string with escapes for quote, backslash and control characters. */
static void put_json(bg_ev *e, const char *s)
{
    put(e, "\"", 1);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        char esc[8];
        if (*p == '"' || *p == '\\') {
            esc[0] = '\\';
            esc[1] = (char)*p;
            put(e, esc, 2);
        } else if (*p < 0x20) {
            snprintf(esc, sizeof esc, "\\u%04x", *p);
            puts_raw(e, esc);
        } else {
            put(e, (const char *)p, 1);
        }
    }
    put(e, "\"", 1);
}

static void field(bg_ev *e, const char *key)
{
    put(e, ",", 1);
    put_json(e, key);
    put(e, ":", 1);
}

void bg_ev_begin(bg_ev *e, long tick, const char *src, const char *kind)
{
    char num[32];
    e->len = 0;
    e->bad = 0;
    e->buf[0] = '\0';
    snprintf(num, sizeof num, "{\"tick\":%ld", tick);
    puts_raw(e, num);
    bg_ev_str(e, "src", src);
    bg_ev_str(e, "ev", kind);
}

void bg_ev_str(bg_ev *e, const char *key, const char *val)
{
    field(e, key);
    put_json(e, val);
}

void bg_ev_int(bg_ev *e, const char *key, long val)
{
    char num[32];
    field(e, key);
    snprintf(num, sizeof num, "%ld", val);
    puts_raw(e, num);
}

const char *bg_ev_end(bg_ev *e)
{
    put(e, "}", 1);
    return e->bad ? NULL : e->buf;
}
