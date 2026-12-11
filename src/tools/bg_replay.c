/* SPDX-License-Identifier: Apache-2.0 */
/* bg-replay: play scenario files on the monolith, on beamgate, or both.
 *
 *   bg-replay [--design legacy|beamgate|both] [--config DIR] [--quiet] FILE.scn...
 *
 * Events go to stdout as JSONL (simulation ticks only). One summary line per
 * scenario and design goes to stderr:
 *   <scenario> <design> <OUTCOME> [<reason|hazard>] expect met|missed|none
 * Exit status: 0 every expectation met, 1 at least one missed, 2 usage,
 * scenario or config error. Portable C: the same binary runs on the host and
 * on the QNX target. */
#include <stdio.h>
#include <string.h>

#include "beamgate/conf.h"
#include "beamgate/sim.h"

static bg_scenario scn; /* large: keep off the stack */

static int usage(void)
{
    fprintf(stderr, "usage: bg-replay [--design legacy|beamgate|both] [--config DIR] [--quiet] "
                    "FILE.scn...\n");
    return 2;
}

static int load_conf(const char *dir, const char *file, const bg_conf_key *keys, size_t n,
                     void *out)
{
    char path[512];
    bg_conf_error err = {0, ""};
    snprintf(path, sizeof path, "%s/%s", dir, file);
    if (bg_conf_load(path, keys, n, out, &err) == 0)
        return 0;
    fprintf(stderr, "error %s:%d: %s\n", path, err.line, err.msg);
    return -1;
}

static void summary(const bg_scenario *s, bg_design d, const bg_result *r)
{
    const char *detail = r->outcome == BG_OUT_BLOCKED  ? bg_reason_name((bg_reason)r->detail)
                         : r->outcome == BG_OUT_UNSAFE ? bg_hazard_name((bg_hazard)r->detail)
                                                       : NULL;
    const char *expect = bg_scn_expect(s, d) == NULL ? "none"
                         : bg_sim_expect_met(s, d, r) ? "met"
                                                      : "missed";
    fprintf(stderr, "%s %s %s%s%s expect %s\n", s->name, bg_design_name(d),
            bg_outcome_name(r->outcome), detail ? " " : "", detail ? detail : "", expect);
}

int main(int argc, char **argv)
{
    const char *dir = "config";
    int first = -1, last = -1, quiet = 0, i = 1;
    for (; i < argc && strncmp(argv[i], "--", 2) == 0; i++) {
        if (strcmp(argv[i], "--quiet") == 0) {
            quiet = 1;
        } else if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            dir = argv[++i];
        } else if (strcmp(argv[i], "--design") == 0 && i + 1 < argc) {
            const char *d = argv[++i];
            if (strcmp(d, "both") == 0) {
                first = BG_DESIGN_LEGACY;
                last = BG_DESIGN_BEAMGATE;
            } else if ((first = last = bg_design_parse(d)) < 0) {
                return usage();
            }
        } else {
            return usage();
        }
    }
    if (i >= argc)
        return usage();
    if (first < 0) {
        first = BG_DESIGN_LEGACY;
        last = BG_DESIGN_BEAMGATE;
    }

    bg_model_cfg mcfg;
    bg_rules_cfg rcfg;
    if (load_conf(dir, "model.conf", BG_MODEL_KEYS, BG_MODEL_NKEYS, &mcfg) != 0 ||
        load_conf(dir, "rules.conf", BG_RULES_KEYS, BG_RULES_NKEYS, &rcfg) != 0)
        return 2;

    int missed = 0;
    for (; i < argc; i++) {
        bg_scn_error err = {0, ""};
        if (bg_scn_load(argv[i], &scn, &err) != 0) {
            fprintf(stderr, "error %s:%d: %s\n", argv[i], err.line, err.msg);
            return 2;
        }
        for (int d = first; d <= last; d++) {
            bg_result r = bg_sim_run(&scn, (bg_design)d, &mcfg, &rcfg, quiet ? NULL : stdout);
            summary(&scn, (bg_design)d, &r);
            missed += !bg_sim_expect_met(&scn, (bg_design)d, &r);
        }
    }
    return missed ? 1 : 0;
}
