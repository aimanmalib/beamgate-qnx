# 0002 — Safety core: hardware model, interlock rules, scenario format

Status: accepted

## Context

Both designs (the monolith and beamgate) must run the same scenarios and be judged by the same physics. The interlock rules must exist once, so that the host harness and every QNX process make the same decision. Everything must be deterministic and counted in simulation ticks.

## Decision

1. **Physics oracle is separate from the rules.** `src/core/model.c` simulates two separately commanded subsystems: slow positioning (turntable and bending magnets, which take `turntable_ticks` and `magnet_ticks` to move) and fast beam electronics (mode and energy set at beam-on). `bg_hw_step` latches the first hazard it sees, whatever the software believed: X-ray current with no target in the path, wrong turntable position, magnet energy mismatch, beam during motion, and delivered dose above prescription plus `overdose_margin`. A scenario is `UNSAFE` when this oracle latched a hazard. No software check can hide a hazard from it.
2. **Rules, in one file.** `src/core/rules.c` holds every interlock rule as a small function that returns a named reason:
   - prescription complete (`no-rx`);
   - hardware readback equals the prescription and nothing moves (`rx-mismatch`, `hw-moving`);
   - a numbered setup token from verify: present, never reused, issued no more than `token_ttl_ticks` ago, and its digest still matches the current prescription (`token-missing`, `token-replayed`, `token-expired`, `token-stale`);
   - fresh heartbeats from every required role (`heartbeat`);
   - no latched fault (`fault`);
   - two dose channels agree within `dose_disagree_max` (`dose-disagree`); either channel reaching the prescription ends the beam (`dose-complete`).

   `bg_rules_permit` checks a beam request in a fixed order (roles, prescription, readback, token). `bg_rules_continue` runs every tick while the beam is on (roles, token digest, readback, dose); any failure turns the beam off. A test fails if any `bg_rule_*` or `bg_rules_*` function is defined outside `src/core/rules.c`.
3. **Token numbers never wrap.** Token sequence numbers are 32-bit and start at 1. After the last number verify refuses with `seq-exhausted` instead of wrapping to zero. This is the opposite of the historical counter that rolled over and silently skipped a check.
4. **Values in files.** Rule limits are in `config/rules.conf`, model values in `config/model.conf`. The loader (`src/core/conf.c`) requires every key exactly once and rejects unknown keys, duplicates, non-integers and out-of-range values with the line number. Unit tests use their own frozen values, so changing a config file does not break a test.
5. **Scenario format (`*.scn`).** Plain text, one directive per line, `#` comments:

   ```
   name edit-race
   end 120
   @0 key mode X
   @0 key energy 25
   @0 key dose 200
   @10 key confirm
   @12 key mode E
   @14 key beam
   @30 fault stall dose-a
   expect legacy UNSAFE no-target
   expect beamgate BLOCKED token-stale
   ```

   Keys: `mode X|E`, `energy <n>`, `dose <n>`, `confirm`, `beam`, `stop`. Faults: `kill`, `stall` or `corrupt`, followed by a role (`console`, `verify`, `interlock`, `dose-a`, `dose-b`, `hw`). `expect` takes an optional design (`legacy` or `beamgate`) and `DELIVERED`, `BLOCKED <reason>` or `UNSAFE <hazard>`. `name`, `end` and at least one `expect` are required; ticks never go backwards; at most 512 steps. Every error names the line.
6. **Events are JSONL.** `src/core/events.c` builds one JSON object per line in a fixed buffer: `tick`, `src`, `ev`, then fields. It never adds a wall-clock time. The fixed buffer lets the QNX layer send an event in a message as well as write it to a file.

## Consequences

- The monolith (next step) reuses the model and the scenario parser but not the rules: it makes its own checks on shared state, and the oracle shows when they fail.
- The scenario parser test binary doubles as a file checker (`build/host/tests/test_scenario file.scn`), so every committed scenario is parsed in the host gate.

## Rollback

Revert the commit. Nothing outside `src/core/`, `include/beamgate/`, `config/` and `tests/` depends on it yet.
