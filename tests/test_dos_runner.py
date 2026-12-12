"""Exercise the platform runner with a simulated Flatpak and a real timeout."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

SCRIPTS = Path(__file__).resolve().parents[1] / "scripts"


class PlatformRunnerTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.bin = self.root / "bin"
        self.bin.mkdir()
        (self.bin / "PLATTEST.EXE").touch()
        scripts = self.root / "scripts"
        scripts.mkdir()
        self.runner = scripts / "run-platform-test.sh"
        shutil.copy(SCRIPTS / self.runner.name, scripts)
        for name in ("check-dos-result.py", "dos-test.sh", "dos-report.py"):
            shutil.copy(SCRIPTS / name, scripts)
        self.tool("flatpak", r"""
            if [ "$1" = info ]; then exit 0; fi
            cd "${2#--filesystem=}"
            printf 'START\r\n' > RUN.STA
            if [ "$MODE" != incomplete ]; then
                echo "${GUEST_STATUS}" >> RUN.STA
            fi
            if [ "$MODE" != missing ]; then
                printf '%s' "$REPORT" > BACKEND.OUT
            fi
            case "$MODE" in
                hang) exec sleep 10 ;;
                crash) exit 17 ;;
            esac
        """)

    def tool(self, name, body):
        path = self.bin / name
        path.write_text("#!/bin/sh\nset -eu\n" + body)
        path.chmod(0o755)

    def guest(self, mode="", report="RESULT OK\r\n", status="DONE", args=()):
        env = dict(os.environ, PATH=f"{self.bin}:{os.environ['PATH']}",
                   MODE=mode, REPORT=report, GUEST_STATUS=status)
        return subprocess.run([self.runner, *args], env=env, timeout=5,
                              capture_output=True, text=True)

    def report(self):
        return subprocess.run(
            ["make", "--no-print-directory", "-f", SCRIPTS.parent / "tests/tests.mk",
             f"ROOT={self.root}", "PYTHON=python3", "test-report"],
            capture_output=True, text=True, timeout=5,
        )

    def setup_zip_guest(self):
        self.runner = self.root / "scripts/run-zip-lfn-test.sh"
        shutil.copy(SCRIPTS / self.runner.name, self.runner)
        (self.bin / "ziplfn.exe").touch()
        self.tool("flatpak", r"""
            if [ "$1" = info ]; then exit 0; fi
            cd "${2#--filesystem=}"
            printf 'START\r\nDONE\r\n' > RUN.STA
            cp RUN.STA SHORT.STA
            printf 'RESULT OK\r\n' > LFNTEST.OUT
            cp -R SOURCE DEST/
            if [ "$MODE" = corrupt ]; then
                printf 'RESULT OK\r\n' > SFNTEST.OUT
                printf 'oops' > DEST/SOURCE/D00/DEEP/TEST.TXT
            fi
        """)

    def test_zip_copy_changed_despite_guest_success(self):
        self.setup_zip_guest()
        result = self.guest(mode="corrupt")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Recursive copy changed D00/DEEP/TEST.TXT", result.stderr)
        self.assertIn("test-zip-lfn [lfn] host failed", result.stderr)

    def test_second_zip_report_missing(self):
        self.setup_zip_guest()
        result = self.guest()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("SFNTEST.OUT", result.stderr)
        summary = self.report()
        self.assertNotEqual(summary.returncode, 0)
        self.assertIn("test-zip-lfn [short]", summary.stdout)
        folder = next((self.root / "build/test-reports").iterdir())
        rows = json.loads((folder / "summary.json").read_text())
        self.assertEqual([(r["mode"], r["status"]) for r in rows],
                         [("lfn", "PASS"), ("short", "FAIL")])
        failures = ET.parse(folder / "junit.xml").findall("testcase[failure]")
        self.assertEqual([case.get("name") for case in failures], ["short"])

    def test_host_failure_after_guest_pass(self):
        self.runner = self.root / "scripts/run-rescan-test.sh"
        shutil.copy(SCRIPTS / self.runner.name, self.runner)
        (self.bin / "RESCAN.EXE").touch()
        self.tool("flatpak", r"""
            if [ "$1" = info ]; then exit 0; fi
            cd "${2#--filesystem=}"
            touch READY
            printf 'START\r\nDONE\r\n' > RUN.STA
            printf 'RESULT OK\r\n' > RESCAN.OUT
            echo 'Drive re-scanned'
        """)
        self.assertNotEqual(self.guest().returncode, 0)
        summary = self.report()
        self.assertNotEqual(summary.returncode, 0)
        self.assertIn("test-rescan-dos [rescan]", summary.stdout)
        self.assertIn("host exit 1", summary.stdout)

    def test_success(self):
        result = self.guest()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, "RESULT OK\n")
        self.assertEqual(self.report().returncode, 0)

    def test_blocked_group_is_incomplete(self):
        # Exercise the real group recipe with a tiny submake and no compiler.
        self.tool("flatpak", "exit 1")
        tests = self.root / "tests"
        tests.mkdir()
        shutil.copy(SCRIPTS.parent / "tests/inventory.py", tests)
        (tests / "tests.mk").write_text(
            "test-host:\n\t@echo host-passed\n"
            "test-guest:\n\t@DOS_TEST_TARGET=$@ scripts/run-platform-test.sh\n"
        )
        (tests / "manifest.csv").write_text(
            "target,platform,groups,level,emulator,extras,timeout_s,reports\n"
            "test-host,linux,editor,unit,,,,\n"
            "test-guest,dos,editor,integration,dosbox-x,,45,BACKEND.OUT\n"
        )
        (self.root / "Makefile").write_text("include tests/tests.mk\n")
        result = subprocess.run(
            ["make", "-f", SCRIPTS.parent / "tests/tests.mk", f"ROOT={self.root}",
             "PYTHON=python3", "test-group", "GROUP=editor"], cwd=self.root,
            env=dict(os.environ, PATH=f"{self.bin}:{os.environ['PATH']}"),
            capture_output=True, text=True, timeout=5,
        )
        self.assertIn("host-passed", result.stdout)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("INCOMPLETE", result.stderr)
        self.assertIn("BLOCKED  test-guest", self.report().stdout)

    def test_missing_emulator_is_blocked(self):
        self.tool("flatpak", "exit 1")
        self.assertNotEqual(self.guest().returncode, 0)
        result = self.report()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("BLOCKED", result.stdout)

    def test_wrong_ftp_mode(self):
        self.runner = self.root / "scripts/ftp-mode.sh"
        self.runner.write_text("""#!/bin/sh
set -eu
ROOT=$(dirname "$0")/..
. "$ROOT/scripts/dos-test.sh"
dos_begin test-ftp-dos offline staging 45 ftp
dos_batch RUN 'FTPTEST offline > RESULT.TXT' RESULT.TXT
dos_launch offline 'call RUN.BAT'
dos_wait
dos_check RUN RESULT.TXT 'OFFLINE OK'
""")
        self.runner.chmod(0o755)
        self.tool("flatpak", r"""
            if [ "$1" = info ]; then exit 0; fi
            cd "${2#--filesystem=}"
            printf 'START\r\nDONE\r\n' > RUN.STA
            printf 'FTPS OK\r\n' > RESULT.TXT
        """)
        result = self.guest()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("OFFLINE OK", result.stderr)
        self.assertIn("test-ftp-dos [offline]", self.report().stdout)

    def test_timeout_after_success(self):
        # Strip the production timeout options before applying the short limit.
        self.tool("timeout", f'shift 3\nexec {shutil.which("timeout")} 0.3 "$@"')
        result = self.guest("hang")
        self.assertEqual(result.returncode, 124)
        self.assertIn("timed out", result.stderr)
        self.assertIn("TIMEOUT", self.report().stdout)
        self.assertEqual(next(self.root.glob("build/*/BACKEND.OUT")).read_bytes(),
                         b"RESULT OK\r\n")

    def test_emulator_failure_after_success(self):
        self.assertEqual(self.guest("crash").returncode, 17)

    def test_guest_error_overrides_success(self):
        result = self.guest(status="FAIL")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("ERRORLEVEL", result.stderr)

    def test_missing_evidence(self):
        for mode in ("missing", "incomplete"):
            with self.subTest(mode=mode):
                self.assertNotEqual(self.guest(mode).returncode, 0)

    def test_invalid_reports(self):
        for report in ("", "FAIL check\nRESULT OK\n", "RESULT FAIL\n", "RESULT OK", "RESULT OK\npartial\n",
                       "RESULT FAIL\nRESULT OK\n", "RESULT OK\nRESULT OK\n"):
            with self.subTest(report=report):
                self.assertNotEqual(self.guest(report=report).returncode, 0)

    def test_staged_report(self):
        stale = self.root / "backend.out"
        stale.write_text("RESULT OK\n")
        result = self.guest(args=("PLATTEST.EXE", "BACKEND.OUT", "", stale))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("stale report", result.stderr)


if __name__ == "__main__":
    unittest.main()
