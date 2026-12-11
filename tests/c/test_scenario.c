/* SPDX-License-Identifier: Apache-2.0 */
/* Scenario parser. With file arguments it checks each file instead:
 *   test_scenario a.scn b.scn   -> "ok <file> <name> steps N" or "error <file>:<line>: <msg>" */
#include <string.h>

#include "beamgate/scenario.h"
#include "check.h"

static bg_scenario S; /* large: keep off the stack */

static const char *GOOD = "# edit during the setup window\n"
                          "name edit-race\n"
                          "end 120\n"
                          "@0 key mode X\n"
                          "@0 key energy 25   # MeV\n"
                          "@0 key dose 200\n"
                          "@10 key confirm\n"
                          "@12 key mode E\n"
                          "@14 key beam\n"
                          "@30 fault stall dose-a\n"
                          "expect legacy UNSAFE no-target\n"
                          "expect beamgate BLOCKED token-stale\n";

static int parse(const char *text, bg_scn_error *err) { return bg_scn_parse(text, &S, err); }

/* Parse must fail on the given line with a message containing `want`. */
static int rejects(const char *text, int line, const char *want)
{
    bg_scn_error err = {0, ""};
    if (parse(text, &err) == 0) {
        printf("  accepted: %s\n", text);
        return 0;
    }
    if (err.line != line || strstr(err.msg, want) == NULL) {
        printf("  got line %d '%s', want line %d '%s'\n", err.line, err.msg, line, want);
        return 0;
    }
    return 1;
}

#define HEAD "name t\nend 50\n"

static void parses_full_scenario(void)
{
    bg_scn_error err = {0, ""};
    CHECK(parse(GOOD, &err) == 0);
    CHECK(strcmp(S.name, "edit-race") == 0 && S.end == 120 && S.nsteps == 7);
    CHECK(S.steps[0].kind == BG_STEP_KEY && S.steps[0].code == BG_KEY_MODE && S.steps[0].value == BG_MODE_X);
    CHECK(S.steps[1].value == 25 && S.steps[1].line == 5);
    CHECK(S.steps[3].code == BG_KEY_CONFIRM && S.steps[3].tick == 10);
    CHECK(S.steps[6].kind == BG_STEP_FAULT && S.steps[6].code == BG_FAULT_STALL && S.steps[6].value == BG_ROLE_DOSE_A);
    const bg_expect *l = bg_scn_expect(&S, BG_DESIGN_LEGACY), *b = bg_scn_expect(&S, BG_DESIGN_BEAMGATE);
    CHECK(l && l->outcome == BG_OUT_UNSAFE && l->detail == BG_HZ_NO_TARGET);
    CHECK(b && b->outcome == BG_OUT_BLOCKED && b->detail == BG_R_TOKEN_STALE && b->line == 12);
}

static void shared_expect_applies_to_both(void)
{
    bg_scn_error err = {0, ""};
    CHECK(parse(HEAD "@1 key beam\nexpect DELIVERED\n", &err) == 0);
    CHECK(bg_scn_expect(&S, BG_DESIGN_LEGACY) == &S.any && bg_scn_expect(&S, BG_DESIGN_BEAMGATE) == &S.any);
    CHECK(parse(HEAD "expect DELIVERED\nexpect beamgate BLOCKED heartbeat\n", &err) == 0);
    CHECK(bg_scn_expect(&S, BG_DESIGN_BEAMGATE)->outcome == BG_OUT_BLOCKED);
    CHECK(bg_scn_expect(&S, BG_DESIGN_LEGACY)->outcome == BG_OUT_DELIVERED);
}

static void rejects_bad_steps_with_line(void)
{
    CHECK(rejects(HEAD "@1 key mode Q\nexpect DELIVERED\n", 3, "mode must be X or E"));
    CHECK(rejects(HEAD "@1 key energy -4\nexpect DELIVERED\n", 3, "positive integer"));
    CHECK(rejects(HEAD "@1 key dose 0\nexpect DELIVERED\n", 3, "positive integer"));
    CHECK(rejects(HEAD "@1 key beam now\nexpect DELIVERED\n", 3, "no value"));
    CHECK(rejects(HEAD "@1 key warp 9\nexpect DELIVERED\n", 3, "unknown key"));
    CHECK(rejects(HEAD "@x key beam\nexpect DELIVERED\n", 3, "bad tick"));
    CHECK(rejects(HEAD "@9 key beam\n@8 key stop\nexpect DELIVERED\n", 4, "backwards"));
    CHECK(rejects(HEAD "@1 poke beam\nexpect DELIVERED\n", 3, "key or fault"));
    CHECK(rejects(HEAD "beam\nexpect DELIVERED\n", 3, "unknown directive"));
}

static void rejects_bad_faults(void)
{
    CHECK(rejects(HEAD "@1 fault melt hw\nexpect DELIVERED\n", 3, "unknown fault"));
    CHECK(rejects(HEAD "@1 fault kill janitor\nexpect DELIVERED\n", 3, "one role"));
    CHECK(rejects(HEAD "@1 fault kill\nexpect DELIVERED\n", 3, "one role"));
    CHECK(rejects(HEAD "@1 fault forge interlock\nexpect DELIVERED\n", 3, "may not drive the beam"));
    CHECK(rejects(HEAD "@1 fault forge hw\nexpect DELIVERED\n", 3, "may not drive the beam"));
}

static void parses_forge(void)
{
    static bg_scenario s;
    bg_scn_error err = {0, ""};
    CHECK(bg_scn_parse(HEAD "@1 fault forge dose-b\nexpect DELIVERED\n", &s, &err) == 0);
    CHECK(s.nsteps == 1 && s.steps[0].code == BG_FAULT_FORGE && s.steps[0].value == BG_ROLE_DOSE_B);
    CHECK(strcmp(bg_fault_name(BG_FAULT_FORGE), "forge") == 0);
}

static void rejects_bad_expect(void)
{
    CHECK(rejects(HEAD "expect MAYBE\n", 3, "DELIVERED, BLOCKED or UNSAFE"));
    CHECK(rejects(HEAD "expect BLOCKED\n", 3, "one detail"));
    CHECK(rejects(HEAD "expect BLOCKED ok\n", 3, "unknown block reason"));
    CHECK(rejects(HEAD "expect BLOCKED dose-complete\n", 3, "unknown block reason"));
    CHECK(rejects(HEAD "expect UNSAFE none\n", 3, "unknown hazard"));
    CHECK(rejects(HEAD "expect DELIVERED fine\n", 3, "no detail"));
    CHECK(rejects(HEAD "expect legacy DELIVERED\nexpect legacy UNSAFE motion\n", 4, "duplicate expect"));
}

static void rejects_bad_header(void)
{
    CHECK(rejects("end 5\nexpect DELIVERED\n", 0, "missing name"));
    CHECK(rejects("name t\nexpect DELIVERED\n", 0, "missing end"));
    CHECK(rejects(HEAD "@1 key beam\n", 0, "missing expect"));
    CHECK(rejects("name t\nend 5\n@5 key beam\nexpect DELIVERED\n", 0, "after the last step"));
    CHECK(rejects("name Bad_Name\n", 1, "name must be"));
    CHECK(rejects(HEAD "name again\n", 3, "duplicate name"));
    CHECK(rejects(HEAD "end 9\n", 3, "duplicate end"));
}

static void step_limit_is_enforced(void)
{
    static char big[BG_SCN_MAX_BYTES];
    size_t n = (size_t)snprintf(big, sizeof big, "name big\nend 999999\nexpect DELIVERED\n");
    for (int i = 0; i <= BG_SCN_MAX_STEPS; i++)
        n += (size_t)snprintf(big + n, sizeof big - n, "@%d key stop\n", i);
    CHECK(rejects(big, 3 + BG_SCN_MAX_STEPS + 1, "too many steps"));
}

static int check_files(int argc, char **argv)
{
    int bad = 0;
    for (int i = 1; i < argc; i++) {
        bg_scn_error err = {0, ""};
        if (bg_scn_load(argv[i], &S, &err) == 0) {
            printf("ok %s %s steps %d\n", argv[i], S.name, S.nsteps);
        } else {
            printf("error %s:%d: %s\n", argv[i], err.line, err.msg);
            bad = 1;
        }
    }
    return bad;
}

int main(int argc, char **argv)
{
    if (argc > 1)
        return check_files(argc, argv);
    RUN(parses_full_scenario);
    RUN(shared_expect_applies_to_both);
    RUN(rejects_bad_steps_with_line);
    RUN(rejects_bad_faults);
    RUN(parses_forge);
    RUN(rejects_bad_expect);
    RUN(rejects_bad_header);
    RUN(step_limit_is_enforced);
    return DONE();
}
