/* SPDX-License-Identifier: Apache-2.0 */
/* Config loader and JSONL event builder. With "conf <rules> <model>" arguments it
 * loads the two repository config files and prints their values instead. */
#include <string.h>

#include "beamgate/conf.h"
#include "beamgate/events.h"
#include "beamgate/model.h"
#include "beamgate/rules.h"
#include "check.h"

static bg_rules_cfg R;

static int conf(const char *text, bg_conf_error *err)
{
    return bg_conf_parse(text, BG_RULES_KEYS, BG_RULES_NKEYS, &R, err);
}

static int conf_rejects(const char *text, int line, const char *want)
{
    bg_conf_error err = {0, ""};
    if (conf(text, &err) == 0)
        return 0;
    if (err.line != line || strstr(err.msg, want) == NULL) {
        printf("  got line %d '%s', want line %d '%s'\n", err.line, err.msg, line, want);
        return 0;
    }
    return 1;
}

#define OK3 "token_ttl_ticks = 40\nheartbeat_max_ticks=5\n  dose_disagree_max = 0 # none\n"

static void conf_reads_every_key(void)
{
    bg_conf_error err = {0, ""};
    CHECK(conf("# limits\n\n" OK3, &err) == 0);
    CHECK(R.token_ttl_ticks == 40 && R.heartbeat_max_ticks == 5 && R.dose_disagree_max == 0);
}

static void conf_rejects_with_line(void)
{
    CHECK(conf_rejects(OK3 "token_ttl_ticks = 4\n", 4, "duplicate key"));
    CHECK(conf_rejects(OK3 "speed = 4\n", 4, "unknown key"));
    CHECK(conf_rejects("token_ttl_ticks = 4x\n", 1, "not an integer"));
    CHECK(conf_rejects("token_ttl_ticks =\n", 1, "not an integer"));
    CHECK(conf_rejects("token_ttl_ticks = 0\n", 1, "out of range"));
    CHECK(conf_rejects("token_ttl_ticks 4\n", 1, "key = value"));
    CHECK(conf_rejects("token_ttl_ticks = 4\nheartbeat_max_ticks = 5\n", 0, "missing key: dose_disagree_max"));
}

static void events_are_one_json_line(void)
{
    bg_ev e;
    bg_ev_begin(&e, 42, "interlock", "BLOCKED");
    bg_ev_str(&e, "reason", "token-stale");
    bg_ev_int(&e, "seq", 7);
    const char *line = bg_ev_end(&e);
    CHECK(line && strcmp(line, "{\"tick\":42,\"src\":\"interlock\",\"ev\":\"BLOCKED\","
                               "\"reason\":\"token-stale\",\"seq\":7}") == 0);
}

static void events_escape_strings(void)
{
    bg_ev e;
    bg_ev_begin(&e, 0, "con\"sole", "KEY");
    bg_ev_str(&e, "text", "a\\b\nc");
    const char *line = bg_ev_end(&e);
    CHECK(line && strstr(line, "\"con\\\"sole\"") && strstr(line, "\"a\\\\b\\u000ac\""));
    CHECK(strchr(line, '\n') == NULL);
}

static void events_overflow_is_reported(void)
{
    char big[BG_EV_MAX];
    memset(big, 'x', sizeof big - 1);
    big[sizeof big - 1] = '\0';
    bg_ev e;
    bg_ev_begin(&e, 1, "hw", "STATUS");
    bg_ev_str(&e, "blob", big);
    CHECK(bg_ev_end(&e) == NULL);
    bg_ev_begin(&e, 1, "hw", "STATUS"); /* reusable after reset */
    CHECK(bg_ev_end(&e) != NULL);
}

static int print_repo_conf(const char *rules, const char *model)
{
    bg_model_cfg m;
    bg_conf_error err = {0, ""};
    if (bg_conf_load(rules, BG_RULES_KEYS, BG_RULES_NKEYS, &R, &err) < 0 ||
        bg_conf_load(model, BG_MODEL_KEYS, BG_MODEL_NKEYS, &m, &err) < 0) {
        printf("error line %d: %s\n", err.line, err.msg);
        return 1;
    }
    for (size_t i = 0; i < BG_RULES_NKEYS; i++)
        printf("%s %ld\n", BG_RULES_KEYS[i].key, *(long *)(void *)((char *)&R + BG_RULES_KEYS[i].offset));
    for (size_t i = 0; i < BG_MODEL_NKEYS; i++)
        printf("%s %ld\n", BG_MODEL_KEYS[i].key, *(long *)(void *)((char *)&m + BG_MODEL_KEYS[i].offset));
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 4 && strcmp(argv[1], "conf") == 0)
        return print_repo_conf(argv[2], argv[3]);
    RUN(conf_reads_every_key);
    RUN(conf_rejects_with_line);
    RUN(events_are_one_json_line);
    RUN(events_escape_strings);
    RUN(events_overflow_is_reported);
    return DONE();
}
