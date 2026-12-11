/* SPDX-License-Identifier: Apache-2.0 */
#ifndef BEAMGATE_TEST_CHECK_H
#define BEAMGATE_TEST_CHECK_H

/* Tiny test harness: each CASE prints "ok <name>" or "FAIL <name>: <expr>".
 * main() returns the number of failures; the last line is "cases N failed M". */
#include <stdio.h>

static int bg_t_cases, bg_t_failed, bg_t_cur_bad;
static const char *bg_t_name;

#define CHECK(expr)                                                                        \
    do {                                                                                   \
        if (!(expr)) {                                                                     \
            printf("FAIL %s: %s (line %d)\n", bg_t_name, #expr, __LINE__);                 \
            bg_t_cur_bad = 1;                                                              \
        }                                                                                  \
    } while (0)

#define RUN(fn)                                                                            \
    do {                                                                                   \
        bg_t_name = #fn;                                                                   \
        bg_t_cur_bad = 0;                                                                  \
        fn();                                                                              \
        bg_t_cases++;                                                                      \
        if (bg_t_cur_bad)                                                                  \
            bg_t_failed++;                                                                 \
        else                                                                               \
            printf("ok %s\n", #fn);                                                        \
    } while (0)

#define DONE()                                                                             \
    (printf("cases %d failed %d\n", bg_t_cases, bg_t_failed), bg_t_failed ? 1 : 0)

#endif
