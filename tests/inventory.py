"""List Finder tests without building or running them."""

import argparse
import csv
import os
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
FIELDS = "target platform groups level emulator extras timeout_s reports".split()


def load_inventory(directory=HERE):
    # Individual tests use literal test-* rules. Exclude suite and utility commands.
    rules = (directory / "tests.mk").read_text(encoding="utf-8")
    targets = set(re.findall(r"^(test-[\w-]+)\s*:", rules, re.MULTILINE))
    targets.difference_update({"test-list", "test-doctor", "test-report", "test-linux",
                               "test-dos", "test-group", "test-all", "test-release"})
    entries = {}
    with (directory / "manifest.csv").open(encoding="utf-8", newline="") as stream:
        reader = csv.DictReader(stream)
        if reader.fieldnames != FIELDS:
            raise ValueError("unexpected manifest.csv header")
        for row in reader:
            name = row["target"]
            if None in row or None in row.values() or not name or not row["groups"].split():
                raise ValueError(f"invalid manifest.csv row {reader.line_num}")
            if name in entries:
                raise ValueError(f"duplicate registration for {name}")
            if name not in targets:
                raise ValueError(f"no test rule for {name}")
            if row["level"] == "pilot" or row["emulator"] == "dosbox-automation":
                if (row["level"] != "pilot" or row["platform"] != "dos"
                        or row["emulator"] != "dosbox-automation" or row["groups"] != name[5:]):
                    raise ValueError(f"pilot {name} requires its own opt-in group")
            elif row["level"] not in ("unit", "integration"):
                raise ValueError(f"invalid level for {name}")
            if row["platform"] == "dos":
                if (row["emulator"] not in ("dosbox-x", "staging", "dosbox-automation")
                        or not row["timeout_s"].isdigit() or int(row["timeout_s"]) < 1
                        or not row["reports"]):
                    raise ValueError(f"invalid DOS settings for {name}")
            elif row["platform"] != "linux" or any(
                row[key] for key in ("emulator", "timeout_s", "reports")
            ):
                raise ValueError(f"invalid platform settings for {name}")
            entries[name] = row
    missing = targets.difference(entries)
    if missing:
        raise ValueError("unregistered tests: " + ", ".join(sorted(missing)))
    return entries


def group_targets(entries, groups):
    requested = set(groups.split())
    known = {group for row in entries.values() for group in row["groups"].split()}
    unknown = requested - known
    if not requested or unknown:
        reason = "unknown group " + ", ".join(sorted(unknown)) if unknown else "missing GROUP"
        raise ValueError(f"{reason}. Use GROUP= followed by one of: {', '.join(sorted(known))}")
    return [name for name, row in entries.items() if requested.intersection(row["groups"].split())]


def select(entries, suite):
    if suite == "test-all":
        names = list(entries)
    else:
        platform = "dos" if suite == "test-dos" else "linux"
        names = [name for name, row in entries.items()
                 if row["platform"] == platform and row["level"] != "pilot"
                 and (suite != "test" or row["level"] == "unit")]
    if not names:
        raise ValueError(f"no targets selected for {suite}")
    return names


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("suite", nargs="?", choices=("test", "test-linux", "test-dos",
                                                    "test-all", "test-group"))
    args = parser.parse_args()
    try:
        entries = load_inventory()
        groups = os.environ.get("GROUP", "")
        if args.suite == "test-group" or (not args.suite and groups):
            names = group_targets(entries, groups)
            if args.suite:
                print(" ".join(names))
                return
            entries = {name: entries[name] for name in names}
        if args.suite:
            print(" ".join(select(entries, args.suite)))
            return
    except (OSError, ValueError, csv.Error) as error:
        raise SystemExit(f"inventory: {error}") from error

    for platform, label in (("linux", "Linux (host GCC)"), ("dos", "DOS (DJGPP, pilots opt-in)")):
        rows = [r for r in entries.values() if r["platform"] == platform]
        print(f"{label} — {len(rows)} targets")
        print(f"{'Target':<23} {'Level':<12} {'Groups':<24} Emulator / extras")
        for row in sorted(rows, key=lambda r: r["target"]):
            needs = " ".join(filter(None, (row["emulator"], row["extras"])))
            print(f"{row['target']:<23} {row['level']:<12} {row['groups']:<24} {needs or '-'}")
        print()
    print(f"{len(entries)} targets. Run one with make <target>.")


if __name__ == "__main__":
    main()
