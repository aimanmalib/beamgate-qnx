/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_CONF_H
#define BEAMGATE_CONF_H

#include <stddef.h>

/* Values live in files (the .conf files in config/), code reads them. Format:
 *   # comment
 *   key = integer
 * Every key of the table must appear exactly once; unknown keys, duplicates,
 * non-integers and out-of-range values are errors that name the line. */

typedef struct {
    const char *key;
    size_t offset; /* offsetof(target struct, long field) */
    long min, max;
} bg_conf_key;

typedef struct {
    int line; /* 0 = whole file (missing key, I/O) */
    char msg[96];
} bg_conf_error;

int bg_conf_parse(const char *text, const bg_conf_key *keys, size_t nkeys, void *out,
                  bg_conf_error *err);
int bg_conf_load(const char *path, const bg_conf_key *keys, size_t nkeys, void *out,
                 bg_conf_error *err);

/* Reads a whole small text file into a heap buffer (NUL-terminated); caller frees.
 * Returns NULL on error or if larger than max_bytes. */
char *bg_read_text(const char *path, size_t max_bytes);

#endif
