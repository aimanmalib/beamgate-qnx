/* SPDX-License-Identifier: Apache-2.0 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beamgate/conf.h"
#include "beamgate/scenario.h"

static const char *const KEY[BG_KEY_COUNT] = {"mode", "energy", "dose", "confirm", "beam", "stop"};
static const char *const FAULT[BG_FAULT_COUNT] = {"kill", "stall", "corrupt", "forge"};

const char *bg_key_name(bg_key k) { return (k >= 0 && k < BG_KEY_COUNT) ? KEY[k] : NULL; }
const char *bg_fault_name(bg_fault f) { return (f >= 0 && f < BG_FAULT_COUNT) ? FAULT[f] : NULL; }

static int lookup(const char *const *tab, int n, const char *s)
{
    for (int i = 0; s && i < n; i++)
        if (strcmp(tab[i], s) == 0)
            return i;
    return -1;
}

static int fail(bg_scn_error *err, int line, const char *msg, const char *arg)
{
    if (err) {
        err->line = line;
        snprintf(err->msg, sizeof err->msg, "%s%s%s", msg, arg ? ": " : "", arg ? arg : "");
    }
    return -1;
}

/* Non-negative decimal integer, no sign, no junk. */
static int number(const char *s, long max, long *out)
{
    if (s == NULL || *s < '0' || *s > '9')
        return -1;
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (*end != '\0' || errno != 0 || v > max)
        return -1;
    *out = v;
    return 0;
}

#define MAXW 6
static int split(char *s, char **w)
{
    int n = 0;
    for (char *t = strtok(s, " \t\r"); t; t = strtok(NULL, " \t\r"))
        if (n < MAXW + 1)
            w[n++] = t;
    return n;
}

static int parse_key(char **w, int n, bg_step *st, bg_scn_error *err, int ln)
{
    int k = lookup(KEY, BG_KEY_COUNT, n > 2 ? w[2] : NULL);
    if (k < 0)
        return fail(err, ln, "unknown key", n > 2 ? w[2] : "(none)");
    st->kind = BG_STEP_KEY;
    st->code = k;
    st->value = 0;
    if (k == BG_KEY_CONFIRM || k == BG_KEY_BEAM || k == BG_KEY_STOP)
        return n == 3 ? 0 : fail(err, ln, "key takes no value", w[2]);
    if (n != 4)
        return fail(err, ln, "key needs one value", w[2]);
    if (k == BG_KEY_MODE) {
        int m = bg_mode_parse(w[3]);
        if (m < 0)
            return fail(err, ln, "mode must be X or E", w[3]);
        st->value = m;
        return 0;
    }
    if (number(w[3], 1000000, &st->value) < 0 || st->value == 0)
        return fail(err, ln, "value must be a positive integer", w[3]);
    return 0;
}

static int parse_fault(char **w, int n, bg_step *st, bg_scn_error *err, int ln)
{
    int f = lookup(FAULT, BG_FAULT_COUNT, n > 2 ? w[2] : NULL);
    if (f < 0)
        return fail(err, ln, "unknown fault", n > 2 ? w[2] : "(none)");
    int r = n == 4 ? bg_role_parse(w[3]) : -1;
    if (r < 0)
        return fail(err, ln, "fault needs one role", n > 3 ? w[3] : "(none)");
    if (f == BG_FAULT_FORGE && (r == BG_ROLE_INTERLOCK || r == BG_ROLE_HW))
        return fail(err, ln, "forge needs a role that may not drive the beam", w[3]);
    st->kind = BG_STEP_FAULT;
    st->code = f;
    st->value = r;
    return 0;
}

static int parse_expect(char **w, int n, bg_scenario *s, bg_scn_error *err, int ln)
{
    int i = 1;
    int d = n > 1 ? bg_design_parse(w[1]) : -1;
    if (d >= 0)
        i++;
    int o = n > i ? bg_outcome_parse(w[i]) : -1;
    if (o < 0)
        return fail(err, ln, "expect needs DELIVERED, BLOCKED or UNSAFE", n > i ? w[i] : "(none)");
    bg_expect e = {1, (bg_outcome)o, 0, ln};
    if (o == BG_OUT_DELIVERED) {
        if (n != i + 1)
            return fail(err, ln, "DELIVERED takes no detail", NULL);
    } else {
        if (n != i + 2)
            return fail(err, ln, "expect needs exactly one detail", NULL);
        e.detail = o == BG_OUT_BLOCKED ? bg_reason_parse(w[i + 1]) : bg_hazard_parse(w[i + 1]);
        if (o == BG_OUT_BLOCKED && (e.detail <= BG_R_OK || e.detail == BG_R_DOSE_COMPLETE))
            return fail(err, ln, "unknown block reason", w[i + 1]);
        if (o == BG_OUT_UNSAFE && e.detail <= BG_HZ_NONE)
            return fail(err, ln, "unknown hazard", w[i + 1]);
    }
    bg_expect *slot = d >= 0 ? &s->design[d] : &s->any;
    if (slot->set)
        return fail(err, ln, "duplicate expect", d >= 0 ? w[1] : "(any design)");
    *slot = e;
    return 0;
}

static int name_ok(const char *s)
{
    size_t n = strlen(s);
    if (n == 0 || n >= sizeof((bg_scenario *)0)->name)
        return 0;
    for (; *s; s++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '-'))
            return 0;
    return 1;
}

static int parse_line(char *line, int ln, bg_scenario *s, int *have_end, bg_scn_error *err)
{
    char *w[MAXW + 1];
    int n = split(line, w);
    if (n == 0)
        return 0;
    if (n > MAXW)
        return fail(err, ln, "too many words", NULL);
    if (strcmp(w[0], "name") == 0) {
        if (n != 2 || !name_ok(w[1]))
            return fail(err, ln, "name must be one word of a-z, 0-9 and -", NULL);
        if (s->name[0])
            return fail(err, ln, "duplicate name", NULL);
        strcpy(s->name, w[1]);
        return 0;
    }
    if (strcmp(w[0], "end") == 0) {
        if (*have_end)
            return fail(err, ln, "duplicate end", NULL);
        if (n != 2 || number(w[1], 100000000, &s->end) < 0)
            return fail(err, ln, "end needs a tick", NULL);
        *have_end = 1;
        return 0;
    }
    if (strcmp(w[0], "expect") == 0)
        return parse_expect(w, n, s, err, ln);
    if (w[0][0] != '@')
        return fail(err, ln, "unknown directive", w[0]);

    bg_step st = {0};
    st.line = ln;
    if (number(w[0] + 1, 100000000, &st.tick) < 0)
        return fail(err, ln, "bad tick", w[0]);
    if (s->nsteps > 0 && st.tick < s->steps[s->nsteps - 1].tick)
        return fail(err, ln, "tick goes backwards", w[0]);
    if (s->nsteps >= BG_SCN_MAX_STEPS)
        return fail(err, ln, "too many steps", NULL);
    int rc;
    if (n > 1 && strcmp(w[1], "key") == 0)
        rc = parse_key(w, n, &st, err, ln);
    else if (n > 1 && strcmp(w[1], "fault") == 0)
        rc = parse_fault(w, n, &st, err, ln);
    else
        rc = fail(err, ln, "step must be key or fault", n > 1 ? w[1] : "(none)");
    if (rc == 0)
        s->steps[s->nsteps++] = st;
    return rc;
}

int bg_scn_parse(const char *text, bg_scenario *out, bg_scn_error *err)
{
    char line[256];
    int ln = 0, have_end = 0;
    const char *p = text;

    if (text == NULL || out == NULL)
        return fail(err, 0, "bad arguments", NULL);
    memset(out, 0, sizeof *out);
    while (*p) {
        size_t n = strcspn(p, "\n");
        ln++;
        if (n >= sizeof line)
            return fail(err, ln, "line too long", NULL);
        memcpy(line, p, n);
        line[n] = '\0';
        p += n + (p[n] == '\n');
        char *hash = strchr(line, '#');
        if (hash)
            *hash = '\0';
        if (parse_line(line, ln, out, &have_end, err) < 0)
            return -1;
    }
    if (!out->name[0])
        return fail(err, 0, "missing name", NULL);
    if (!have_end)
        return fail(err, 0, "missing end", NULL);
    if (out->nsteps > 0 && out->end <= out->steps[out->nsteps - 1].tick)
        return fail(err, 0, "end must come after the last step", NULL);
    if (!out->any.set && !out->design[0].set && !out->design[1].set)
        return fail(err, 0, "missing expect", NULL);
    return 0;
}

int bg_scn_load(const char *path, bg_scenario *out, bg_scn_error *err)
{
    char *text = bg_read_text(path, BG_SCN_MAX_BYTES);
    if (text == NULL)
        return fail(err, 0, "cannot read", path);
    int rc = bg_scn_parse(text, out, err);
    free(text);
    return rc;
}

const bg_expect *bg_scn_expect(const bg_scenario *s, bg_design d)
{
    if (d >= 0 && d < BG_DESIGN_COUNT && s->design[d].set)
        return &s->design[d];
    return s->any.set ? &s->any : NULL;
}
