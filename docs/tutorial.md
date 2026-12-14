# Codelab: add an interlock rule and prove it

**Educational simulation, not a medical device.** The rule you add here is a teaching example. It is not clinical advice.

In this codelab you add one new safety rule to beamgate: **a prescription may not ask for more dose than a configured limit.** You then write a scenario that proves the rule fires, and run it on both designs, first on your Linux machine and then on a QNX 8.0 target.

You will touch the one rulebook in `src/core/`. Because the QNX processes and the host harness both call that rulebook, you do not write any QNX-specific code. That is the point of the design.

What you need: a Linux machine with gcc, GNU make and Python 3. For the last step, a QNX 8.0 target reachable over SSH (see [Build and run it](../README.md#build-and-run-it)).

Every code block below is a real patch. `tests/test_tutorial.py` copies the repository, applies these blocks in order, builds, runs every C test and plays the new scenario, on every host test run. If this page drifts from the code, the host gate fails.

## 1. Put the limit in config, not in code

Values that may change live in `config/`. Add the limit to `config/rules.conf`:

```diff
diff --git a/config/rules.conf b/config/rules.conf
--- a/config/rules.conf
+++ b/config/rules.conf
@@ -10,3 +10,6 @@ heartbeat_max_ticks = 5
 
 # Largest gap allowed between the two dose channels before the beam stops.
 dose_disagree_max = 6
+
+# Largest dose a prescription may ask for. A larger one is refused before any beam.
+rx_dose_max = 400
```

The loader refuses a config file with a missing or unknown key, so the code must learn the new key next.

## 2. Declare the limit and the rule

`include/beamgate/rules.h` holds the rule limits struct and the rule functions. Add a field and a function:

```diff
diff --git a/include/beamgate/rules.h b/include/beamgate/rules.h
--- a/include/beamgate/rules.h
+++ b/include/beamgate/rules.h
@@ -17,6 +17,7 @@ typedef struct {
     long token_ttl_ticks;     /* a setup token is valid this many ticks after issue */
     long heartbeat_max_ticks; /* a role is dead if silent longer than this */
     long dose_disagree_max;   /* largest allowed gap between dose channels */
+    long rx_dose_max;         /* largest dose a prescription may ask for */
 } bg_rules_cfg;
 
 extern const bg_conf_key BG_RULES_KEYS[];
@@ -64,6 +65,7 @@ bg_reason bg_rule_token(const bg_token *tok, const bg_rx *rx, uint32_t last_seq,
 bg_reason bg_rule_heartbeats(const long beat[BG_ROLE_COUNT], unsigned required, long tick,
                              const bg_rules_cfg *cfg, int *role);
 bg_reason bg_rule_faults(unsigned faults, int *role);
+bg_reason bg_rule_rx_limit(const bg_rx *rx, const bg_rules_cfg *cfg);
 bg_reason bg_rule_dose(const bg_rx *rx, const long dose[2], const bg_rules_cfg *cfg);
 /* Who may open the beam for writing: the interlock only (role -1 = unknown process). */
 bg_reason bg_rule_beam_writer(int role);
```

Every rule answers with a reason. Add one to the list in `include/beamgate/types.h`:

```diff
diff --git a/include/beamgate/types.h b/include/beamgate/types.h
--- a/include/beamgate/types.h
+++ b/include/beamgate/types.h
@@ -41,6 +41,7 @@ typedef enum {
     BG_R_DOSE_COMPLETE,
     BG_R_SEQ_EXHAUSTED, /* verify has used every token number; it never wraps */
     BG_R_NOT_INTERLOCK, /* a process other than the interlock tried to drive the beam */
+    BG_R_RX_LIMIT,      /* the prescription asks for more dose than the configured limit */
     BG_R_STOPPED,       /* the operator pressed stop (scenario outcome, not a rule) */
     BG_R_INCOMPLETE,    /* the scenario ended before a full dose (outcome, not a rule) */
     BG_R_COUNT
```

Reasons appear in event logs by name. Add the name at the same position in `src/core/names.c`:

```diff
diff --git a/src/core/names.c b/src/core/names.c
--- a/src/core/names.c
+++ b/src/core/names.c
@@ -12,7 +12,7 @@ static const char *const REASON[BG_R_COUNT] = {
     "ok",           "no-rx",         "rx-mismatch", "hw-moving",
     "token-missing", "token-replayed", "token-expired", "token-stale",
     "heartbeat",    "fault",         "dose-disagree", "dose-complete", "seq-exhausted",
-    "not-interlock", "operator-stop", "incomplete"};
+    "not-interlock", "rx-limit", "operator-stop", "incomplete"};
 static const char *const HAZARD[BG_HZ_COUNT] = {"none",   "no-target", "wrong-position",
                                                 "magnet", "motion",    "overdose"};
 static const char *const OUTCOME[BG_OUT_COUNT] = {"DELIVERED", "BLOCKED", "UNSAFE"};
```

## 3. Write the rule

In `src/core/rules.c`, register the config key with its allowed range, write the rule, and call it from `bg_rules_permit`, the check the interlock runs before it opens the beam. It runs right after the check that a prescription is complete, so a bad dose is refused before anything else is looked at.

```diff
diff --git a/src/core/rules.c b/src/core/rules.c
--- a/src/core/rules.c
+++ b/src/core/rules.c
@@ -6,6 +6,7 @@ const bg_conf_key BG_RULES_KEYS[] = {
     K(token_ttl_ticks, 1, 1000000),
     K(heartbeat_max_ticks, 1, 1000000),
     K(dose_disagree_max, 0, 1000000),
+    K(rx_dose_max, 1, 1000000),
 };
 #undef K
 const size_t BG_RULES_NKEYS = sizeof BG_RULES_KEYS / sizeof BG_RULES_KEYS[0];
@@ -32,6 +33,11 @@ bg_reason bg_rule_rx(const bg_rx *rx)
     return (rx->energy > 0 && rx->dose > 0) ? BG_R_OK : BG_R_NO_RX;
 }
 
+bg_reason bg_rule_rx_limit(const bg_rx *rx, const bg_rules_cfg *cfg)
+{
+    return rx->dose <= cfg->rx_dose_max ? BG_R_OK : BG_R_RX_LIMIT;
+}
+
 bg_reason bg_rule_readback(const bg_rx *rx, const bg_readback *rb)
 {
     if (rb->moving)
@@ -129,6 +135,8 @@ bg_verdict bg_rules_permit(const bg_gate_in *in, const bg_rules_cfg *cfg)
     bg_verdict v = roles_ok(in, cfg);
     if (v.reason == BG_R_OK)
         v.reason = bg_rule_rx(&in->rx);
+    if (v.reason == BG_R_OK)
+        v.reason = bg_rule_rx_limit(&in->rx, cfg);
     if (v.reason == BG_R_OK)
         v.reason = bg_rule_readback(&in->rx, &in->rb);
     if (v.reason == BG_R_OK)
```

That is the whole rule. `bg-interlock` on QNX and the host harness both call `bg_rules_permit`, so both now enforce it.

## 4. Test the rule, and let the tests find what you missed

Add a unit test with one passing and one failing case, plus the full permit check, to `tests/c/test_rules.c`:

```diff
diff --git a/tests/c/test_rules.c b/tests/c/test_rules.c
--- a/tests/c/test_rules.c
+++ b/tests/c/test_rules.c
@@ -4,7 +4,8 @@
 #include "beamgate/rules.h"
 #include "check.h"
 
-static const bg_rules_cfg CFG = {.token_ttl_ticks = 10, .heartbeat_max_ticks = 3, .dose_disagree_max = 2};
+static const bg_rules_cfg CFG = {.token_ttl_ticks = 10, .heartbeat_max_ticks = 3, .dose_disagree_max = 2,
+                                   .rx_dose_max = 400};
 static const bg_rx RX_X = {BG_MODE_X, 25, 100};
 
 static bg_readback rb_for(const bg_rx *rx)
@@ -176,6 +177,18 @@ static void beam_writer_is_the_interlock_only(void)
             CHECK(bg_rule_beam_writer(r) == BG_R_NOT_INTERLOCK);
 }
 
+static void rx_limit_blocks_a_dose_above_the_limit(void)
+{
+    bg_rx rx = RX_X;
+    rx.dose = 400;
+    CHECK(bg_rule_rx_limit(&rx, &CFG) == BG_R_OK);
+    rx.dose = 401;
+    CHECK(bg_rule_rx_limit(&rx, &CFG) == BG_R_RX_LIMIT);
+    bg_gate_in in = good();
+    in.rx.dose = 401;
+    CHECK(bg_rules_permit(&in, &CFG).reason == BG_R_RX_LIMIT);
+}
+
 static void dose_below_passes(void)
 {
     long d[2] = {50, 51};
@@ -263,6 +276,7 @@ int main(void)
     RUN(permit_checks_roles_first);
     RUN(continue_stops_on_edit_during_beam);
     RUN(beam_writer_is_the_interlock_only);
+    RUN(rx_limit_blocks_a_dose_above_the_limit);
     RUN(continue_stops_on_dead_role_and_dose);
     return DONE();
 }
```

The test fixtures set every limit by name, so give them the new one too. In `tests/c/test_roles.c`:

```diff
diff --git a/tests/c/test_roles.c b/tests/c/test_roles.c
--- a/tests/c/test_roles.c
+++ b/tests/c/test_roles.c
@@ -9,7 +9,8 @@
 #include "beamgate/roles.h"
 #include "check.h"
 
-static const bg_rules_cfg CFG = {.token_ttl_ticks = 10, .heartbeat_max_ticks = 3, .dose_disagree_max = 2};
+static const bg_rules_cfg CFG = {.token_ttl_ticks = 10, .heartbeat_max_ticks = 3, .dose_disagree_max = 2,
+                                   .rx_dose_max = 400};
 static const bg_rx RX_X = {BG_MODE_X, 25, 100};
 
 static bg_readback rb_for(const bg_rx *rx)
```

Now run the host gate:

```sh
bash scripts/gerbang-ujian.sh
```

It fails, on purpose. Two tests keep a list of every config key, and they notice the new one. This is the reason they exist: a key added in one place and forgotten in another is a classic way to ship a check that never runs. Fix the loader test in `tests/c/test_conf_events.c` (the new key adds a line, so the expected error line numbers move by one):

```diff
diff --git a/tests/c/test_conf_events.c b/tests/c/test_conf_events.c
--- a/tests/c/test_conf_events.c
+++ b/tests/c/test_conf_events.c
@@ -28,7 +28,8 @@ static int conf_rejects(const char *text, int line, const char *want)
     return 1;
 }
 
-#define OK3 "token_ttl_ticks = 40\nheartbeat_max_ticks=5\n  dose_disagree_max = 0 # none\n"
+#define OK3 "token_ttl_ticks = 40\nheartbeat_max_ticks=5\n  dose_disagree_max = 0 # none\n" \
+            "rx_dose_max = 400\n"
 
 static void conf_reads_every_key(void)
 {
@@ -39,8 +40,8 @@ static void conf_reads_every_key(void)
 
 static void conf_rejects_with_line(void)
 {
-    CHECK(conf_rejects(OK3 "token_ttl_ticks = 4\n", 4, "duplicate key"));
-    CHECK(conf_rejects(OK3 "speed = 4\n", 4, "unknown key"));
+    CHECK(conf_rejects(OK3 "token_ttl_ticks = 4\n", 5, "duplicate key"));
+    CHECK(conf_rejects(OK3 "speed = 4\n", 5, "unknown key"));
     CHECK(conf_rejects("token_ttl_ticks = 4x\n", 1, "not an integer"));
     CHECK(conf_rejects("token_ttl_ticks =\n", 1, "not an integer"));
     CHECK(conf_rejects("token_ttl_ticks = 0\n", 1, "out of range"));
```

And the repository config test in `tests/test_core.py`:

```diff
diff --git a/tests/test_core.py b/tests/test_core.py
--- a/tests/test_core.py
+++ b/tests/test_core.py
@@ -95,7 +95,7 @@ class RepoConfig(unittest.TestCase):
         self.assertEqual(res.returncode, 0, res.stdout)
         values = dict(line.split() for line in res.stdout.splitlines())
         self.assertEqual(set(values), {
-            "token_ttl_ticks", "heartbeat_max_ticks", "dose_disagree_max",
+            "token_ttl_ticks", "heartbeat_max_ticks", "dose_disagree_max", "rx_dose_max",
             "turntable_ticks", "magnet_ticks", "dose_rate_x", "dose_rate_e",
             "dose_rate_no_target", "overdose_margin"})
         for key, val in values.items():
```

Run `bash scripts/gerbang-ujian.sh` again. It passes.

## 5. Prove it with a scenario

A scenario is the evidence. In this one the operator types a dose of 900 by mistake. Create `scenarios/tutorial/dose-limit.scn`:

```diff
diff --git a/scenarios/tutorial/dose-limit.scn b/scenarios/tutorial/dose-limit.scn
new file mode 100644
--- /dev/null
+++ b/scenarios/tutorial/dose-limit.scn
@@ -0,0 +1,13 @@
+# SPDX-License-Identifier: Apache-2.0
+# Tutorial rule: a prescription above rx_dose_max (config/rules.conf) is refused.
+# The operator types a dose of 900 by mistake. The monolith has no such rule and
+# delivers it exactly as typed; beamgate refuses it before any beam.
+name dose-limit
+end 400
+@0 key mode X
+@0 key energy 25
+@0 key dose 900
+@1 key confirm
+@12 key beam
+expect legacy DELIVERED
+expect beamgate BLOCKED rx-limit
```

The two `expect` lines are the claim. The monolith has no such rule and delivers exactly what was typed. beamgate refuses before any beam. Play it on both designs:

```sh
make host
build/host/bin/bg-replay --quiet scenarios/tutorial/dose-limit.scn
```

```text
dose-limit legacy DELIVERED expect met
dose-limit beamgate BLOCKED rx-limit expect met
```

If an expectation is not met, `bg-replay` says `expect missed` and exits non-zero. Drop `--quiet` to see every event as a JSON line, counted in simulation ticks.

Notice what the physics check says about the monolith: nothing. It delivered the dose it was asked for, so nothing was "unsafe" by its measure. A wrong prescription is a different kind of failure from a race or a wrapped counter, and only a rule like this one catches it.

## 6. Run it on QNX 8.0

Commit your change, then send the committed tree to the target, build it natively and run the scenario with the six beamgate processes:

```sh
git commit -am "rule: prescription dose limit"
scripts/qnx-sync.sh
scripts/qnx-build.sh
scripts/qnx-run.sh --tag tutorial scenarios/tutorial/dose-limit.scn
```

The logs land in `results/qnx/tutorial-dose-limit-*.jsonl`, each starting with the target's `uname -a` and the commit that was run. In the beamgate log, `bg-interlock` refuses the beam request with `rx-limit`, and no other process could have switched the beam on, because the resource manager behind `/dev/beamgate/beam` refuses any other writer.

I ran exactly these steps on the QNX 8.0 target. My logs are committed: [`results/qnx/RUN-tutorial.md`](../results/qnx/RUN-tutorial.md) and `results/qnx/tutorial-dose-limit-{beamgate,legacy}.jsonl`. The commit in their header is my local commit of this patch on top of `93c5eda`; it was not pushed, because the rule is the exercise. At tick 12 the operator presses beam and `bg-interlock` answers `rx-limit`. The monolith built on the same target delivers the dose of 900.

## 7. Watch it

The replay dashboard plays any run log. The dashboard already has words for `rx-limit` in `ui/strings.json`, in English and Bahasa Melayu. Start it with `bash scripts/ui-serve.sh` and open the address it prints.

## Where to go next

- Make the limit depend on the mode: a separate limit for X-ray and electron treatments. You need two keys, and the rule reads `rx->mode`.
- Add the same rule to `bg_rules_continue` and write a scenario that edits the dose while the beam is on. Which rule fires first today, and why?
- Run the seeded adversary (`python3 tools/adversary.py fuzz --seed 2 --count 64`) against your build and read `results/adversary/REPORT.md`.
