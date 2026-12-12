"""Run with python3 tests/test_inventory.py from the repository root."""

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from inventory import FIELDS, group_targets, load_inventory, select


class InventoryTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.directory = Path(temporary.name)
        (self.directory / "tests.mk").write_text(
            ".PHONY: test-list test-one\ntest-list:\ntest-one: bin\n"
        )
        self.row = "test-one,linux,example,unit,,,,\n"

    def load(self, rows):
        (self.directory / "manifest.csv").write_text(",".join(FIELDS) + "\n" + rows)
        return load_inventory(self.directory)

    def test_listing_excludes_itself(self):
        self.assertEqual(list(self.load(self.row)), ["test-one"])

    def test_suite_selection(self):
        (self.directory / "tests.mk").write_text(
            "test-one: bin\ntest-two: bin\ntest-three: bin\n"
            "test-linux:\ntest-dos:\ntest-doctor:\ntest-all:\ntest-release:\n"
        )
        entries = self.load(self.row + "test-two,linux,example,integration,,,,\n"
                            "test-three,dos,example,integration,dosbox-x,,45,ONE.OUT\n")
        self.assertEqual(select(entries, "test"), ["test-one"])
        self.assertEqual(select(entries, "test-linux"), ["test-one", "test-two"])
        self.assertEqual(select(entries, "test-dos"), ["test-three"])

    def test_all_includes_every_target_once_in_manifest_order(self):
        entries = load_inventory()
        self.assertEqual(select(entries, "test-all"), list(entries))
        with self.assertRaisesRegex(ValueError, "no targets selected"):
            select({}, "test-all")

    def test_local_aggregate_commands(self):
        # Exercise the real suite recipes with tiny targets and a local release stub.
        source = Path(__file__).resolve().parent
        tests = self.directory / "tests"
        tests.mkdir()
        shutil.copy(source / "inventory.py", tests)
        (tests / "test_tools.py").write_text(
            "import os, unittest\n"
            "class Tools(unittest.TestCase):\n"
            "    def test_setup(self):\n"
            "        self.assertNotEqual(os.environ.get('FAIL'), 'tools')\n"
        )
        (tests / "manifest.csv").write_text(
            ",".join(FIELDS) + "\n" + self.row +
            "test-two,dos,two,pilot,dosbox-automation,,90,results.json\n"
        )
        (tests / "tests.mk").write_text(
            "test-one:\ntest-two:\n"
            "test-one test-two release:\n"
            "\t@echo $@ >> calls\n"
            '\t@test "$@" != "$(FAIL)"\n'
        )
        (self.directory / "Makefile").write_text(
            f"ROOT := $(CURDIR)\nPYTHON := python3\ninclude {source}/tests.mk\n"
            "include tests/tests.mk\n"
        )
        calls = self.directory / "calls"
        for goal, fail, expected in (
            ("test-all", "", ["test-one", "test-two"]),
            ("test-release", "", ["test-one", "test-two", "release"]),
            ("test-release", "tools", []),
            ("test-release", "test-one", ["test-one", "test-two"]),
            ("test-release", "release", ["test-one", "test-two", "release"]),
        ):
            with self.subTest(goal=goal, fail=fail):
                calls.write_text("")
                result = subprocess.run(
                    ["make", "-j2", goal, f"FAIL={fail}"], cwd=self.directory,
                    env={"PATH": os.environ["PATH"]}, capture_output=True, text=True)
                self.assertEqual(result.returncode == 0, not fail, result.stderr)
                self.assertEqual(calls.read_text().splitlines(), expected, result.stderr)

    def test_editor_group_covers_both_platforms(self):
        names = group_targets(load_inventory(), "editor")
        required = {"test-editor", "test-editor-view", "test-save", "test-save-dos",
                    "test-editor-app-dos", "test-app-memory", "test-app-memory-dos"}
        self.assertTrue(required.issubset(names))

    def test_groups_match_whole_names_and_deduplicate(self):
        entries = {"test-first": {"groups": "a ab"}, "test-second": {"groups": "b"},
                   "test-other": {"groups": "ab"}}
        self.assertEqual(group_targets(entries, "b a a"), ["test-first", "test-second"])
        self.assertEqual(group_targets(entries, "a ab"), ["test-first", "test-other"])

    def test_empty_or_partly_unknown_group_fails(self):
        entries = self.load(self.row)
        for groups in ("", "  ", "example unknown"):
            with self.subTest(groups=groups), self.assertRaises(ValueError):
                group_targets(entries, groups)

    def test_automation_is_opt_in(self):
        entries = load_inventory()
        for group in ("editor-pilot", "smoke", "workflows", "ui-regression"):
            name = "test-" + group
            self.assertEqual(group_targets(entries, group), [name])
            self.assertNotIn(name, group_targets(entries, "editor"))
            for suite in ("test", "test-linux", "test-dos"):
                self.assertNotIn(name, select(entries, suite))

    def test_pilot_cannot_join_ordinary_group(self):
        for level in ("pilot", "integration"):
            with self.subTest(level=level), self.assertRaisesRegex(ValueError, "opt-in"):
                self.load(f"test-one,dos,editor,{level},dosbox-automation,,90,results.json\n")

    def test_empty_suite_fails(self):
        with self.assertRaisesRegex(ValueError, "no targets selected"):
            select(self.load(self.row), "test-dos")

    def test_missing(self):
        with self.assertRaisesRegex(ValueError, "unregistered tests: test-one"):
            self.load("")

    def test_duplicate(self):
        with self.assertRaisesRegex(ValueError, "duplicate registration for test-one"):
            self.load(self.row * 2)

    def test_stale(self):
        with self.assertRaisesRegex(ValueError, "no test rule for test-old"):
            self.load(self.row.replace("test-one", "test-old"))

    def test_missing_emulator(self):
        with self.assertRaisesRegex(ValueError, "invalid DOS settings"):
            self.load("test-one,dos,example,integration,,,45,ONE.OUT\n")


if __name__ == "__main__":
    unittest.main()
