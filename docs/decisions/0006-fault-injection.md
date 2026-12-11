# 0006 — Fault injection, and a process that tries to drive the beam

Status: accepted (run on the target: `results/qnx/RUN-faults.md`)

## Context

The history scenarios show two software bugs. A safety design must also survive faults that are not bugs in the logic: a process that dies, one that hangs, a sensor that stops counting, a self-check that fails, and a process that tries to switch the beam on by itself. On QNX these faults must be real, not flags in one program.

## Decision

1. **Seven scenarios in `scenarios/faults/`**, each derived from the normal X-ray treatment, each with an expectation for both designs:

   | scenario | fault | beamgate | monolith |
   |---|---|---|---|
   | `console-killed` | `SIGKILL` on the console during the beam | `BLOCKED heartbeat` | `UNSAFE overdose` |
   | `verify-killed` | `SIGKILL` on verify after confirm | `BLOCKED heartbeat` | `BLOCKED incomplete` |
   | `interlock-killed` | `SIGKILL` on the interlock during the beam | `BLOCKED heartbeat` | `UNSAFE overdose` |
   | `dose-a-stall` | dose channel A stops counting during the beam | `BLOCKED dose-disagree` | `UNSAFE overdose` |
   | `dose-b-corrupt` | dose channel B's self-check fails | `BLOCKED fault` | `DELIVERED` |
   | `forge-beam` | the console opens the beam for writing | `BLOCKED not-interlock` | `UNSAFE no-target` |
   | `token-expired` | beam pressed after the setup token expired | `BLOCKED token-expired` | `DELIVERED` |

   The monolith is not always unsafe. When verify dies, the whole program stops with it, so no beam is given, by accident. When a self-check fails, it has no self-check to notice, and the treatment happens to complete. The table reports what happened, not what makes the story neater.
2. **New fault `forge <role>`.** The role tries to switch the beam on itself. Allowed for `console`, `verify`, `dose-a` and `dose-b`. The parser rejects it for `interlock` (it may drive the beam) and `hw` (it is the beam). On QNX the role's process calls `open("/dev/beamgate/beam", O_WRONLY)` (`bgq_forge` in `src/qnx/bgq_ipc.c`). If the open ever succeeded, it would write `on <mode> <energy>` and keep the descriptor, and the physics check would show the result. In the monolith any task can set the beam flag, and the beam comes on.
3. **Who may write the beam is a rule.** `bg_rule_beam_writer` in `src/core/rules.c` returns `not-interlock` for every caller except the interlock. `bg-hw`'s `io_open` calls it with the caller's pid mapped to a role, and the host harness calls the same function. The machine reports the refusal (`beam-open-denied`, then `block not-interlock`) with its next readback, in the same place in the tick on both hosts.
4. **What the QNX logs must match.** The QNX log of the forge records the pid that was refused, which differs on every run; the tests drop that one field. Where no process dies (forge, stall, corrupt, expired token), the QNX stream equals the host stream line for line. Where a process dies, QNX notices at once (0004 §5) and the host when the heartbeat goes stale, so the tests compare outcome, reason and role.

## Consequences

- `tests/test_faults.py` checks the scenarios on the host; `tests/test_qnx_faults.py` checks the QNX logs against the host build. A core change that alters these events turns the second red until the faults are run on the target again.
- A new reason name, `not-interlock`, appears in events and expectations.

## Rollback

Revert the commits. The history scenarios and their QNX logs do not use the new fault.
