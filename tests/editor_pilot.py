"""Opt-in DOSBox Automation editor pilot. See docs/TESTING-DRILLDOWN.md."""

import argparse
import asyncio
import base64
import io
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
ORIGINAL = b"sample\r\n"
EDIT = "pilot "
EXPECTED = EDIT.encode("ascii") + ORIGINAL
TITLE = (222, 44, 304, 60)


def stage(folder, program):
    drive = folder / "c"
    desktop = drive / "DESKTOP"
    desktop.mkdir(parents=True)
    for name in ("FINDER.EXE", "FINDUI.EXE", "CWSDPMI.EXE", "HELP.ZIP"):
        shutil.copyfile(ROOT / "bin" / name, drive / name)
    for name in ("APPS", "MODULES"):
        shutil.copytree(ROOT / "bin" / name, drive / name)
    (desktop / "NOTE.TXT").write_bytes(ORIGINAL)
    (drive / "FINDER.INI").write_bytes(b"firsthelp=1\r\nwidth=640\r\nheight=480\r\n")
    (drive / "PILOT.BAT").write_bytes(
        b"@echo off\r\n" + program.encode("ascii") + b"\r\nif errorlevel 1 goto failed\r\n"
        b"echo DONE>EXIT.TXT\r\ngoto end\r\n:failed\r\necho FAIL>EXIT.TXT\r\n:end\r\n"
    )
    config = folder / "config/dosbox-automation"
    config.mkdir(parents=True)
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    # The mount allowlist is honored only in the primary configuration.
    (config / "dosbox-automation.conf").write_text(f"""[sdl]
output=texture
[dosbox]
memsize=32
startup_verbosity=quiet
[cpu]
cpu_cycles=max
cpu_cycles_protected=max
[webserver]
webserver_enabled=true
webserver_bind_address=127.0.0.1
webserver_port={port}
webserver_token_file=true
webserver_tool_token=prompt
mount_allowed_bases={drive}
[autoexec]
mount c "{drive}"
c:
call PILOT.BAT
""")
    return dict(PATH=os.environ["PATH"], HOME=str(folder), XDG_CONFIG_HOME=str(config.parent),
                SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
                DOSBOX_API_URL=f"http://127.0.0.1:{port}",
                DOSBOX_TOKEN_FILE=str(config / "webserver/api_token"))


def white(image, box):
    return image.crop(box).convert("L").getextrema() == (255, 255)


class Pilot:
    size = (640, 480)
    program = "FINDER.EXE /log"

    def __init__(self, folder):
        self.folder = folder
        self.drive = folder / "c"
        self.note = self.drive / "DESKTOP/NOTE.TXT"
        self.phase = "startup"

    def logged(self, text):
        log = self.drive / "FINDER.LOG"
        return log.exists() and text in log.read_bytes()

    async def call(self, tool, **params):
        # DOSBox can still be releasing a modifier after the UI changes.
        # Retry only an explicit refusal, never an ambiguous input failure.
        for attempt in range(6):
            reply = await self.session.call_tool(tool, params)
            block = reply.content[0]
            if not reply.is_error:
                break
            if (tool not in ("input_sequence", "input_type") or attempt == 5
                    or block.text != "409: Replay already in progress"):
                raise RuntimeError(f"MCP {tool} failed: {block.text}")
            await asyncio.sleep(0.1)
        if block.type == "image":
            return base64.b64decode(block.data)
        return json.loads(block.text)

    async def frame(self, name, ready):
        self.phase = name
        async with asyncio.timeout(15):
            while True:
                data = await self.call("screen_capture")
                image = Image.open(io.BytesIO(data)).convert("RGB")
                (self.folder / f"{name}.png").write_bytes(data)
                if image.size == self.size and ready(image):
                    return image
                await asyncio.sleep(0.1)

    async def keys(self, letter):
        await self.press("leftctrl", letter)

    async def press(self, *keys):
        events = [dict(key="KBD_" + key, pressed=down, delay_ms=55)
                  for down in (True, False) for key in (keys if down else reversed(keys))]
        await self.call("input_sequence", events=events)
        await asyncio.sleep(len(events) * 0.055 + 0.08)

    async def click(self, x, y, double=False, drag=None):
        old_x, old_y = self.pointer
        events = [dict(type="mouse_move", x_rel=x-old_x, y_rel=y-old_y)]
        for _ in range(2 if double else 1):
            events.append(dict(type="mouse_button", button="left", pressed=True, delay_ms=65))
            if drag:
                events.append(dict(type="mouse_move", x_rel=drag[0]-x, y_rel=drag[1]-y,
                                   delay_ms=100))
            events.append(dict(type="mouse_button", button="left", pressed=False, delay_ms=65))
        await self.call("input_sequence", events=events)
        self.pointer = drag or (x, y)
        await asyncio.sleep(sum(e.get("delay_ms", 0) for e in events) / 1000 + 0.08)

    async def desktop(self, name="01-desktop"):
        self.pointer = (self.size[0] // 2, self.size[1] // 2)
        return await self.frame(name, lambda im: self.logged(b"menus (")
                                and white(im, (350, 2, 420, 15)))

    async def editor(self):
        await self.click(599, 235, double=True)
        opened = await self.frame("02-open", lambda im: self.logged(b"App EDITOR.APP open: result 0")
                                  and white(im, (80, 90, 430, 290)))
        title = opened.crop(TITLE).tobytes()
        # The original text must move by all six 8-pixel cells, including the
        # trailing space. Exclude the first cell where the caret can blink.
        original = opened.crop((54, 64, 92, 76)).tobytes()
        offset = 8 * len(EDIT)
        await self.call("input_type", text=EDIT, cps=15)
        await self.frame("03-edited", lambda im: im.crop(TITLE).tobytes() != title
                         and im.crop((54 + offset, 64, 92 + offset, 76)).tobytes() == original)
        await self.keys("s")
        await self.frame("04-saved", lambda im: self.note.exists()
                         and self.note.read_bytes() == EXPECTED and im.crop(TITLE).tobytes() == title)
        await self.keys("w")
        await self.frame("05-closed", lambda im: self.logged(b"App EDITOR.APP unload:")
                         and not white(im, (80, 90, 430, 290)))

    async def quit(self, prefix=""):
        await self.keys("q")
        x, y = self.size[0] // 2, self.size[1] // 2
        await self.frame(prefix + "06-quit", lambda im: white(im, (x-150, y-17, x-20, y+28))
                         and not white(im, (x-210, y-69, x+210, y-65)))
        await self.press("enter")
        await self.prompt(prefix)

    async def prompt(self, prefix=""):
        self.phase = prefix + "07-dos"
        async with asyncio.timeout(15):
            while not (self.drive / "EXIT.TXT").exists():
                await asyncio.sleep(0.1)
            if (self.drive / "EXIT.TXT").read_bytes().strip() != b"DONE":
                raise RuntimeError("launcher returned an error")
            while True:
                screen = await self.call("screen_text")
                if screen["is_text_mode"] and screen["text"].rstrip().endswith("C:\\>"):
                    break
                await asyncio.sleep(0.1)
        (self.folder / self.phase).with_suffix(".png").write_bytes(await self.call("screen_capture"))

    def prepare(self):
        pass

    async def scenario(self):
        await self.desktop()
        await self.editor()
        await self.quit()

    def verify(self):
        if self.note.read_bytes() != EXPECTED:
            raise RuntimeError("saved bytes failed final verification")

    async def run(self, emulator, bridge):
        env = stage(self.folder, self.program)
        self.prepare()
        token = Path(env["DOSBOX_TOKEN_FILE"])
        with (self.folder / "emulator.log").open("w") as log:
            process = subprocess.Popen([emulator, "--nolocalconf"], env=env, cwd=self.folder,
                                       stdout=log, stderr=subprocess.STDOUT)
        try:
            async with asyncio.timeout(10):
                while not token.exists():
                    if process.poll() is not None:
                        raise RuntimeError("emulator exited before API startup")
                    await asyncio.sleep(0.05)
            params = StdioServerParameters(command=str(bridge), env=env, cwd=self.folder)
            async with stdio_client(params) as pair, ClientSession(*pair) as session:
                self.session = session
                await session.initialize()
                await self.scenario()
                if self.program.startswith("FINDER") and not self.logged(b"launcher UI exit result=0 error=0"):
                    raise RuntimeError("missing successful UI exit")
                self.phase = "verify"
                self.verify()
                self.phase = "shutdown"
                await self.call("dosbox_shutdown")
            if process.wait(timeout=5) != 0:
                raise RuntimeError("emulator shutdown failed")
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
            token.unlink(missing_ok=True)


async def main(target="test-editor-pilot", scenarios=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--emulator", type=Path, required=True)
    parser.add_argument("--runs", type=int, default=10)
    args = parser.parse_args()
    bridge = Path(sys.executable).parent / "dosbox-mcp"
    if args.runs < 1 or not args.emulator.is_file() or not bridge.is_file():
        parser.error("provide a positive run count, emulator and venv with dosbox-mcp")
    folder = Path(tempfile.mkdtemp(prefix=target[5:] + "-", dir=ROOT / "build"))
    print(folder, flush=True)
    results = []
    run_id = os.environ.get("DOS_TEST_RUN", str(time.time_ns()))
    cases = scenarios or {f"run-{i:02d}": Pilot for i in range(1, args.runs + 1)}
    for index, (name, factory) in enumerate(cases.items(), 1):
        pilot = factory(folder / name)
        started = time.time_ns()
        report = [sys.executable, ROOT / "scripts/dos-report.py", run_id,
                  target, pilot.folder.name, "dosbox-automation",
                  pilot.folder, str(started)]
        subprocess.run([*report, "running", pilot.phase, str(started)], check=True)
        result = dict(run=index, scenario=name, status="PASS")
        code = "0"
        try:
            async with asyncio.timeout(90):
                await pilot.run(args.emulator.resolve(), bridge)
        except Exception as error:
            while isinstance(error, ExceptionGroup):
                error = error.exceptions[0]
            code = "124" if isinstance(error, TimeoutError) else "1"
            result.update(status="TIMEOUT" if code == "124" else "FAIL",
                          phase=pilot.phase, error=type(error).__name__, message=str(error))
        ended = time.time_ns()
        subprocess.run([*report, code, pilot.phase, str(ended)], check=True)
        result["seconds"] = round((ended - started) / 1e9, 3)
        results.append(result)
        print(result, flush=True)
        (folder / "results.json").write_text(json.dumps(results, indent=2) + "\n")
    return int(any(row["status"] != "PASS" for row in results))


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
