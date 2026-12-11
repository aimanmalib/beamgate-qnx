/* SPDX-License-Identifier: Apache-2.0 */
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beamgate/conf.h"

#define BG_CONF_MAX_KEYS 32
#define BG_CONF_MAX_BYTES 16384

static int fail(bg_conf_error *err, int line, const char *msg, const char *arg)
{
    if (err) {
        err->line = line;
        snprintf(err->msg, sizeof err->msg, "%s%s%s", msg, arg ? ": " : "", arg ? arg : "");
    }
    return -1;
}

static char *trim(char *s)
{
    while (isspace((unsigned char)*s))
        s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = '\0';
    return s;
}

int bg_conf_parse(const char *text, const bg_conf_key *keys, size_t nkeys, void *out,
                  bg_conf_error *err)
{
    unsigned char seen[BG_CONF_MAX_KEYS] = {0};
    char line[256];
    int lineno = 0;
    const char *p = text;

    if (text == NULL || keys == NULL || out == NULL || nkeys > BG_CONF_MAX_KEYS)
        return fail(err, 0, "bad arguments", NULL);
    while (*p) {
        size_t n = strcspn(p, "\n");
        lineno++;
        if (n >= sizeof line)
            return fail(err, lineno, "line too long", NULL);
        memcpy(line, p, n);
        line[n] = '\0';
        p += n + (p[n] == '\n');

        char *hash = strchr(line, '#');
        if (hash)
            *hash = '\0';
        char *s = trim(line);
        if (*s == '\0')
            continue;
        char *eq = strchr(s, '=');
        if (eq == NULL)
            return fail(err, lineno, "expected key = value", NULL);
        *eq = '\0';
        char *k = trim(s), *v = trim(eq + 1);

        size_t i = 0;
        while (i < nkeys && strcmp(keys[i].key, k) != 0)
            i++;
        if (i == nkeys)
            return fail(err, lineno, "unknown key", k);
        if (seen[i])
            return fail(err, lineno, "duplicate key", k);
        char *end = NULL;
        errno = 0;
        long val = strtol(v, &end, 10);
        if (*v == '\0' || *end != '\0' || errno != 0)
            return fail(err, lineno, "not an integer", k);
        if (val < keys[i].min || val > keys[i].max)
            return fail(err, lineno, "out of range", k);
        *(long *)(void *)((char *)out + keys[i].offset) = val;
        seen[i] = 1;
    }
    for (size_t i = 0; i < nkeys; i++)
        if (!seen[i])
            return fail(err, 0, "missing key", keys[i].key);
    return 0;
}

char *bg_read_text(const char *path, size_t max_bytes)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    char *buf = malloc(max_bytes + 1);
    size_t n = buf ? fread(buf, 1, max_bytes + 1, f) : 0;
    int bad = buf == NULL || ferror(f) || n > max_bytes;
    fclose(f);
    if (bad) {
        free(buf);
        return NULL;
    }
    buf[n] = '\0';
    return buf;
}

int bg_conf_load(const char *path, const bg_conf_key *keys, size_t nkeys, void *out,
                 bg_conf_error *err)
{
    char *text = bg_read_text(path, BG_CONF_MAX_BYTES);
    if (text == NULL)
        return fail(err, 0, "cannot read", path);
    int rc = bg_conf_parse(text, keys, nkeys, out, err);
    free(text);
    return rc;
}
