# Contributing

beamgate-qnx is an educational simulation, not a medical device. Contributions that keep it a clear teaching tool are welcome.

1. Run `bash scripts/gerbang-ujian.sh` before you open a pull request. It must pass.
2. Every safety rule lives once, in `src/core/rules.c`. Do not copy a rule into `src/qnx/`.
3. A new rule comes with a scenario that proves it, on both designs. [`docs/tutorial.md`](docs/tutorial.md) shows the full path.
4. Values that may change go in `config/` or `ui/strings.json`, not in code. Dashboard text needs English and Bahasa Melayu.
5. Do not publish timing, latency or jitter figures for QNX. Results are counts of scenario outcomes.
6. New source files start with `SPDX-License-Identifier: Apache-2.0`. By contributing you agree your work is licensed under Apache-2.0.
