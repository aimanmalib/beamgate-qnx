# beamgate-qnx

**Educational simulation — not a medical device.** Nothing here is fit for clinical use, and nothing here claims compliance with any standard.

beamgate-qnx is a radiation-therapy machine interlock simulator for QNX 8.0. It runs the same operator scenarios on two software designs:

- **monolith**: one process, shared state. I wrote it from the published accident report to reproduce two historical bug classes (an operator edit racing the setup check, and a counter overflow that skips the check).
- **beamgate**: separate QNX processes that talk by message passing. Only the interlock process may switch the beam on, through a resource manager at `/dev/beamgate`. Any dead process or silent heartbeat means beam off.

An "AI adversary" generates new operator sequences to try to cause an unsafe dose on both designs.

## Status

Work in progress. The build skeleton and host tests exist; the safety core, the monolith, the QNX processes and the adversary land in later commits.

## Build and test on a Linux host

```sh
make host                      # portable core with gcc, C11, warnings as errors
bash scripts/gerbang-ujian.sh  # host quality gate (unit tests)
```

The QNX process layer (`src/qnx/`) is built natively on a QNX 8.0 target with `make qnx`. Host builds compile it to an empty unit.

## Design rules

- C11 for target code. `src/core/` is portable POSIX, counts simulation ticks and never reads a wall clock.
- Each safety rule lives once, in `src/core/`. The QNX layer calls it.
- Values that change (restart policy, rule limits, UI text) live in `config/` and `ui/strings.json`, not in code.
- No timing numbers are published for QNX. Results are counts of scenario outcomes in simulation ticks.

Decisions are recorded in [`docs/decisions/`](docs/decisions/).

## Reference

N. G. Leveson and C. S. Turner, "An Investigation of the Therac-25 Accidents", *IEEE Computer*, 26(7), 1993. Cited as background only; no code in this repository comes from any other simulator.

## License

Apache-2.0. See [LICENSE](LICENSE) and [NOTICE](NOTICE).
