"""Check NASM selection without a host assembler, downloads or DOS tools."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class NasmTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        scripts = self.root / "scripts"
        scripts.mkdir()
        self.fetch = scripts / "fetch-nasm.sh"
        shutil.copy(Path(__file__).resolve().parents[1] / "scripts/fetch-nasm.sh", self.fetch)
        self.local = self.root / "tools/nasm/bin/nasm"
        self.host = self.root / "bin/nasm"
        self.tool(self.host, "9.0")
        self.env = {"PATH": f"{self.host.parent}:{os.environ['PATH']}"}

    def tool(self, path, version):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(
            '#!/bin/sh\ntest "$1" = -v || exit 1\n'
            f'echo "NASM version {version} compiled on Dec 12 2026"\n'
        )
        path.chmod(0o755)

    def check(self, *args):
        return subprocess.run([self.fetch, *args], env=self.env, capture_output=True)

    def test_doctor_requires_local_pin_without_installing(self):
        self.assertNotEqual(self.check("--check").returncode, 0)
        self.assertFalse((self.root / "tools").exists())
        self.tool(self.local, "2.16.030")
        self.assertNotEqual(self.check("--check").returncode, 0)
        self.tool(self.local, "2.16.03")
        self.assertEqual(self.check("--check").returncode, 0)

    def test_override_is_shared_by_bootstrap_and_doctor(self):
        self.env["W32_NASM_"] = str(self.host)
        for args in ([], ["--check"]):
            self.assertEqual(self.check(*args).returncode, 0)
        self.assertFalse((self.root / "tools").exists())
        self.tool(self.local, "2.16.03")
        self.env["W32_NASM_"] = str(self.root / "missing")
        for args in ([], ["--check"]):
            self.assertNotEqual(self.check(*args).returncode, 0)


if __name__ == "__main__":
    unittest.main()
