# SPDX-License-Identifier: Apache-2.0
"""The QNX process layer (src/qnx/), checked on the host.

It only builds natively on a QNX 8.0 target. Here we check its shape: every
file reduces to nothing outside QNX, the QNX mechanisms the design relies on
are really used, no safety rule is re-implemented, the processes read
config/roles.conf, and the C compiles against a minimal declaration shim
(tests/qnx_shim/: our C mistakes only, not agreement with the real API)."""
import pathlib
import re
import shutil
import subprocess
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
QNX = ROOT / "src/qnx"
SOURCES = sorted(QNX.glob("*.c"))
PROCS = {"launch", "hw", "interlock", "verify", "console", "dose"}


def text(path):
    return path.read_text(encoding="utf-8")


def layer():
    """All of src/qnx/ without comments: checks look at code, not prose."""
    src = "".join(text(p) for p in sorted(QNX.glob("*.[ch]")))
    return re.sub(r"/\*.*?\*/", " ", src, flags=re.S)


def run(*cmd):
    return subprocess.run([str(c) for c in cmd], cwd=ROOT, capture_output=True, text=True, check=False)


class Shape(unittest.TestCase):
    def test_one_file_per_process(self):
        mains = {p.stem[3:] for p in SOURCES if p.stem.startswith("bg_")}
        self.assertEqual(mains, PROCS)
        for p in SOURCES:
            if p.stem.startswith("bg_"):
                self.assertRegex(text(p), r"\nint main\(int argc, char \*\*argv\)\n", p.name)

    def test_every_file_is_qnx_only(self):
        for p in SOURCES:
            src = text(p)
            self.assertTrue(src.startswith("/* SPDX-License-Identifier: Apache-2.0 */"), p.name)
            self.assertIn("#if defined(__QNX__)", src, p.name)
            self.assertRegex(src, r"#else\ntypedef int \w+_host_stub;", p.name)
        for p in sorted(QNX.glob("*.h")):
            self.assertIn("#if defined(__QNX__)", text(p), p.name)

    def test_files_stay_small(self):
        for p in sorted((ROOT / "src").rglob("*.[ch]")) + sorted((ROOT / "include").rglob("*.h")):
            self.assertLessEqual(len(text(p).splitlines()), 400, p)

    def test_make_qnx_builds_the_processes(self):
        res = run("make", "-n", "qnx", "QNX_CC=cc")
        self.assertEqual(res.returncode, 0, res.stderr)
        for name in PROCS:
            self.assertIn(f"-o build/qnx/bg-{name}\n", res.stdout, name)
        self.assertIn("-D_QNX_SOURCE", res.stdout)


class QnxMechanisms(unittest.TestCase):
    """The design claims these; the code must use them."""

    def test_message_passing_and_resource_manager(self):
        src = layer()
        for call in ("resmgr_attach(", "name_attach(", "name_open(", "MsgSend(", "MsgReceive(",
                     "MsgReply(", "devctl(", "TimerTimeout(", "timer_create(", "MsgReceivePulse(",
                     "procmgr_ability(", "PROCMGR_AID_PATHSPACE", "PROCMGR_AOP_LOCK", "setuid("):
            self.assertIn(call, src, call)

    def test_beam_open_refused_to_all_but_interlock(self):
        hw = text(QNX / "bg_hw.c")
        m = re.search(r"static int hw_open\(.*?\n}\n", hw, re.S)
        self.assertIsNotNone(m)
        body = m.group(0)
        for need in ("DEV_BEAM", "_IO_FLAG_WR", "ctp->info.pid == M.interlock ? BG_ROLE_INTERLOCK : -1",
                     "bg_rule_beam_writer(writer) != BG_R_OK", "BG_R_NOT_INTERLOCK", "return EPERM;",
                     "iofunc_open_default("):
            self.assertIn(need, body, need)
        # launch-only control and the dead-man on the interlock's connection
        self.assertIn("ctp->info.pid != M.launch", hw)
        close = re.search(r"static int hw_close\(.*?\n}\n", hw, re.S)
        self.assertIsNotNone(close)
        self.assertIn("DEV_BEAM", close.group(0))
        self.assertIn("beam_drop(BG_R_HEARTBEAT)", close.group(0))

    def test_supervisor_kills_only_its_own_children(self):
        launch = text(QNX / "bg_launch.c") + text(QNX / "launch_run.c")
        for m in re.finditer(r"\bkill\(([^,]+),", launch):
            self.assertRegex(m.group(1), r"^Lp->pid\[r\]$", m.group(0))
        self.assertNotRegex(launch, r"\b(slay|system|popen)\(")


class SingleRuleSource(unittest.TestCase):
    def test_decisions_only_through_core(self):
        src = layer()
        for call in ("bg_console_key(", "bg_verify_tick(", "bg_interlock_tick(", "bg_rule_heartbeats(",
                     "bg_hw_step(", "bg_hw_position(", "bg_hw_beam("):
            self.assertIn(call, src, call)
        self.assertIsNone(re.search(r"^\w[\w ]* \*?bg_rules?_\w+\(", src, re.M))  # no rule defined here
        self.assertIsNone(re.search(r"\.(tt|magnet|digest|seq|dose)\s*[!=<>]=", src))
        self.assertNotIn("bg_rules_permit(", src)  # only through bg_interlock_tick

    def test_no_wall_clock_in_events(self):
        src = layer()
        self.assertIsNone(re.search(r"\b(clock_gettime|gettimeofday|time)\(", src))
        for key in re.findall(r'bg_ev_\w+\(&e, "(\w+)"', src):
            self.assertNotRegex(key, r"time|clock|usec|nsec|ms$", key)


class RolesConfig(unittest.TestCase):
    def test_roles_conf_loads(self):
        res = run(ROOT / "build/host/tests/test_roles", "conf", "config/roles.conf")
        self.assertEqual(res.returncode, 0, res.stdout)
        values = dict(line.split() for line in res.stdout.splitlines())
        self.assertEqual(set(values), {
            "tick_period_usec", "send_timeout_usec", "restart_console", "restart_verify",
            "restart_dose_a", "restart_dose_b", "restart_limit"})
        for key in ("restart_console", "restart_verify", "restart_dose_a", "restart_dose_b"):
            self.assertIn(values[key], {"0", "1"}, key)

    def test_launch_reads_it(self):
        launch = text(QNX / "bg_launch.c")
        self.assertIn('"%s/roles.conf"', launch)
        self.assertIn("BG_LAUNCH_KEYS", launch)
        self.assertIn("bg_launch_restarts(", text(QNX / "launch_run.c"))

    def test_role_machines_unit_cases(self):
        res = run(ROOT / "build/host/tests/test_roles")
        self.assertEqual(res.returncode, 0, res.stdout)
        self.assertRegex(res.stdout, r"cases (1[3-9]|[2-9]\d) failed 0")


@unittest.skipIf(shutil.which("gcc") is None, "needs gcc")
class SyntaxAgainstShim(unittest.TestCase):
    def test_layer_compiles(self):
        for p in SOURCES:
            res = run("gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wpedantic", "-D__QNX__",
                      "-D_GNU_SOURCE", "-Iinclude", "-Itests/qnx_shim", "-fsyntax-only", p)
            self.assertEqual(res.returncode, 0, p.name + "\n" + res.stderr[-1500:])


if __name__ == "__main__":
    unittest.main()
