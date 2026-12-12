"""Store one result per DOS mode and summarize the latest Make invocation."""

import json
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / "build" / "test-reports"


def record(run, target, mode, profile, directory, start, code, phase, end):
    folder = ROOT / str(int(run))
    folder.mkdir(parents=True, exist_ok=True)
    status = "PASS" if code == "0" else "FAIL"
    if code == "running":
        status = "RUNNING"
    elif code == "124":
        status = "TIMEOUT"
    elif code != "0" and phase == "setup":
        status = "BLOCKED"
    row = dict(target=target, mode=mode, profile=profile, artifacts=directory,
               started_ns=int(start), duration_ms=(int(end) - int(start)) // 1000000,
               status=status, exit_code=None if code == "running" else int(code), phase=phase)
    path = folder / f"{Path(directory).name}-{int(start)}.json"
    temp = path.with_suffix(".tmp")
    temp.write_text(json.dumps(row) + "\n")
    temp.replace(path)


def summarize():
    folder = max((p for p in ROOT.glob("*") if p.name.isdigit()),
                 key=lambda p: int(p.name), default=None)
    if not folder:
        sys.exit("No DOS results yet. Run make test-dos or a native DOS target.")
    rows = [json.loads(p.read_text()) for p in folder.glob("*.json") if p.name != "summary.json"]
    rows.sort(key=lambda row: row["started_ns"])
    if not rows:
        sys.exit("No completed DOS modes yet.")
    failed = sum(row["status"] != "PASS" for row in rows)
    suite = ET.Element("testsuite", name="DOS", tests=str(len(rows)), failures=str(failed))
    for row in rows:
        seconds = f'{row["duration_ms"] / 1000:.3f}'
        print(f'{row["status"]:8} {row["target"]} [{row["mode"]}] {seconds}s')
        case = ET.SubElement(suite, "testcase", classname=row["target"],
                             name=row["mode"], time=seconds)
        if row["status"] != "PASS":
            detail = f'{row["phase"]} exit {row["exit_code"]}, see {row["artifacts"]}'
            if row["status"] == "RUNNING":
                detail = f'No final status yet, see {row["artifacts"]}'
            print("  " + detail)
            ET.SubElement(case, "failure", type=row["status"], message=detail)
        ET.SubElement(case, "system-out").text = row["artifacts"]
    (folder / "summary.json").write_text(json.dumps(rows, indent=2) + "\n")
    ET.ElementTree(suite).write(folder / "junit.xml", encoding="utf-8", xml_declaration=True)
    print(f"{len(rows)} DOS modes, {failed} unsuccessful. Reports in {folder}")
    return int(bool(failed))


if __name__ == "__main__":
    if len(sys.argv) == 1:
        sys.exit(summarize())
    record(*sys.argv[1:])
