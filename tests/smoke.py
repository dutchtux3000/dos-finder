"""Opt-in Finder workflows. Each scenario boots a fresh, isolated DOS guest."""

import asyncio
import re
from pathlib import Path
import shutil
import sys
import wave
import zipfile

from PIL import Image, ImageChops

from editor_pilot import ROOT, ORIGINAL, Pilot, main, white

PAYLOAD = b"Finder\x00\x1a\xff\r\n" * 1024


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


class Workflow(Pilot):
    async def scenario(self):
        await self.desktop()
        await self.exercise()
        await self.quit()

    async def open_drive(self):
        await self.click(599, 45, double=True)
        return await self.frame("drive", lambda im: self.logged(b"document open C:/: result 0")
                                and white(im, (50, 82, 420, 92)))

    async def type_text(self, text):
        await self.call("input_type", text=text, cps=20)
        await asyncio.sleep(len(text) / 20 + 0.1)


class Folders(Workflow):
    async def exercise(self):
        await self.open_drive()
        for name, keys in (("alpha", ("leftctrl", "n")), ("bravo", ("f2",))):
            await self.press(*keys)
            await self.frame("prompt-" + name, lambda im: white(im, (150, 242, 500, 273)))
            await self.type_text(name)
            await self.press("enter")
            await self.frame(name, lambda im: (self.drive / name.upper()).is_dir()
                             and not white(im, (150, 242, 500, 273)))
        require(not (self.drive / "ALPHA").exists(), "rename left the old folder")
        await self.press("enter")
        await self.frame("inside", lambda im: self.logged(b"folder C:/bravo: 0 names")
                         and white(im, (80, 110, 440, 310)))
        await self.keys("w")
        await self.frame("parent", lambda im: self.logged(b"folder release C:/bravo:")
                         and white(im, (50, 82, 420, 92)))
        await self.press("leftshift", "delete")
        await self.frame("delete", lambda im: white(im, (170, 223, 480, 268)))
        await self.press("enter")
        await self.frame("deleted", lambda im: not (self.drive / "BRAVO").exists()
                         and not white(im, (170, 223, 480, 268)))
        await self.keys("w")

    def verify(self):
        require(self.logged(b"delete source C:/bravo"), "wrong deletion target")
        require(not any((self.drive / n).exists() for n in ("ALPHA", "BRAVO")),
                "folder survived rename or deletion")
        require(self.note.read_bytes() == ORIGINAL, "unrelated document changed")


class Transfer(Workflow):
    def prepare(self):
        self.note.write_bytes(PAYLOAD)
        self.source = self.drive / "AAA/NOTE.TXT"
        self.destination = self.drive / "AAA/TARGET/NOTE.TXT"
        self.destination.parent.mkdir(parents=True)

    async def exercise(self):
        await self.click(599, 235)
        await self.keys("c")
        await self.open_drive()
        await self.click(99, 115, double=True)
        await self.frame("source", lambda im: self.logged(b"document open C:/aaa:"))
        await self.keys("v")
        await self.frame("copied", lambda im: self.source.exists()
                         and self.source.read_bytes() == PAYLOAD
                         and white(im, (170, 104, 423, 116))
                         and not white(im, (191, 122, 216, 150)))
        require(self.note.read_bytes() == PAYLOAD, "copy changed original")
        await self.click(204, 135)
        await self.keys("x")
        await self.click(124, 135)
        await self.keys("o")
        await self.frame("destination", lambda im: self.logged(b"document open C:/aaa/target:"))
        await self.keys("v")
        await self.frame("moved", lambda im: self.destination.exists() and not self.source.exists()
                         and white(im, (180, 125, 413, 137)))
        self.verify()
        for i, path in enumerate((b"C:/aaa/target:", b"C:/aaa:", b"C:/:")):
            await self.keys("w")
            await self.frame(f"close-{i}", lambda im: self.logged(b"folder release " + path))

    def verify(self):
        require(self.note.read_bytes() == PAYLOAD, "original changed")
        require(self.destination.read_bytes() == PAYLOAD, "move corrupted data")
        require(not self.source.exists(), "move left a copy behind")


class Archive(Workflow):
    def prepare(self):
        self.note.unlink()
        self.archive = self.note.with_suffix(".ZIP")
        with zipfile.ZipFile(self.archive, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("TEXT.TXT", PAYLOAD)
        self.before = self.archive.read_bytes()

    async def exercise(self):
        await self.click(599, 235, double=True)
        await self.frame("browse", lambda im: self.logged(b"document open C:/DESKTOP/note.zip:"))
        await self.keys("a")
        await self.keys("c")
        await self.keys("w")
        await self.frame("closed", lambda im: self.logged(b"folder release C:/DESKTOP/note.zip"))
        await self.keys("v")
        await self.frame("extract", lambda im: self.logged(b"zip copy: 1 sources, error 0")
                         and not white(im, (140, 50, 180, 59)))

    def verify(self):
        require((self.note.parent / "TEXT.TXT").read_bytes() == PAYLOAD, "wrong ZIP bytes")
        require(self.archive.read_bytes() == self.before, "source archive modified")


class Settings(Workflow):
    async def exercise(self):
        await self.click(12, 10)
        await self.click(48, 122)
        await self.frame("settings", lambda im: white(im, (315, 229, 480, 253)))
        await self.click(335, 190)
        await self.click(350, 409)
        await self.frame("applied", lambda im: white(im, (10, 130, 300, 240)))
        await self.quit("first-")
        self.verify()
        (self.drive / "EXIT.TXT").unlink()
        await self.type_text("pilot")
        await self.press("enter")
        await self.frame("restarted", lambda im: white(im, (10, 130, 300, 240))
                         and not white(im, (588, 220, 612, 249)))

    def verify(self):
        require("pattern=1" in (self.drive / "FINDER.INI").read_text().splitlines(),
                "desktop pattern was not persisted")


class Window(Workflow):
    async def exercise(self):
        original = await self.open_drive()
        title = original.crop((48, 45, 190, 58)).tobytes()
        grow = original.crop((430, 307, 442, 320)).tobytes()
        await self.click(208, 52, drag=(258, 92))
        await self.frame("moved", lambda im: im.crop((98, 85, 240, 98)).tobytes() == title)
        await self.click(480, 348, drag=(530, 388))
        await self.click(585, 395)
        resized = await self.frame("resized", lambda im:
                                   im.crop((530, 387, 542, 400)).tobytes() == grow)
        require(resized.crop((480, 347, 492, 360)).tobytes() != grow, "stale grow box")
        await self.keys("w")

    def verify(self):
        original = Image.open(self.folder / "drive.png")
        resized = Image.open(self.folder / "resized.png")
        require(original.crop((430, 307, 442, 320)) == resized.crop((530, 387, 542, 400)),
                "wrong final window size")
        require(self.logged(b"folder release C:/:"), "drive window never closed")


class Picture(Workflow):
    def prepare(self):
        self.note.unlink()
        self.image = self.note.with_suffix(".BMP")
        Image.new("RGB", (140, 90), "red").save(self.image)
        self.before = self.image.read_bytes()
        with (self.drive / "FINDER.INI").open("ab") as prefs:
            prefs.write(b"bpp=8\r\n")

    async def exercise(self):
        await self.click(599, 235, double=True)
        await self.frame("picture", lambda im: self.logged(b"App PICTURE.APP open: result 0")
                         and im.crop((81, 80, 221, 170)).getcolors() == [(12600, (255, 0, 0))])
        await self.keys("w")
        await self.frame("closed", lambda im: self.logged(b"App PICTURE.APP unload:"))

    def verify(self):
        require(self.image.read_bytes() == self.before, "viewing changed BMP bytes")
        require(self.logged(b"Load module C:/MODULES/PIC/STB.DXE:"), "missing picture decoder")


class Sound(Workflow):
    def prepare(self):
        self.note.unlink()
        with wave.open(str(self.note.with_suffix(".WAV")), "wb") as stream:
            stream.setparams((1, 1, 11025, 0, "NONE", ""))
            stream.writeframes(b"\x80" * (30 * 11025))

    async def exercise(self):
        await self.click(599, 235, double=True)
        playing = await self.frame("play", lambda im: self.logged(b"App SOUND.APP open: result 0")
                                   and white(im, (280, 253, 380, 272)))
        status = (226, 256, 277, 270)
        await self.press("space")
        paused = await self.frame("pause", lambda im: self.logged(b"sound pause C:/")
                                  and im.crop(status) != playing.crop(status))
        await self.press("space")
        await self.frame("resume", lambda im: self.logged(b"sound resume C:/")
                         and im.crop(status) == playing.crop(status))
        await self.keys("s")
        await self.frame("stop", lambda im: self.logged(b"sound stop C:/")
                         and im.crop(status) not in (playing.crop(status), paused.crop(status)))
        await self.keys("w")

    def verify(self):
        require(self.logged(b"App SOUND.APP unload:") and self.logged(b"sound SB16 summary:"),
                "sound device or application not released")


class Installer(Pilot):
    program = "INSTALL.EXE"

    def prepare(self):
        shutil.copyfile(ROOT / "bin/INSTALL.EXE", self.drive / "INSTALL.EXE")
        self.files = [Path(name) for name in ("FINDER.EXE", "FINDUI.EXE", "CWSDPMI.EXE", "HELP.ZIP")]
        for tree in ("APPS", "MODULES"):
            self.files.extend(p.relative_to(self.drive) for p in (self.drive / tree).rglob("*")
                              if p.is_file())

    async def scenario(self):
        await self.frame("license", lambda im: white(im, (140, 350, 460, 364))
                         and not white(im, (124, 119, 227, 131)))
        await self.press("enter")
        await self.frame("location", lambda im: white(im, (140, 205, 460, 230))
                         and not white(im, (225, 112, 290, 129)))
        await self.press("enter")
        await self.frame("installed", lambda im: all((self.drive / "FINDER" / f).exists()
                         for f in self.files) and white(im, (380, 185, 500, 273)))
        await self.press("enter")
        await self.prompt()

    def verify(self):
        for name in self.files:
            require((self.drive / name).read_bytes() == (self.drive / "FINDER" / name).read_bytes(),
                    f"installed file differs: {name}")


class Desktop(Workflow):
    def __init__(self, folder, size):
        super().__init__(folder)
        self.size = size

    def prepare(self):
        w, h = self.size
        (self.drive / "FINDER.INI").write_bytes(
            f"firsthelp=1\r\nwidth={w}\r\nheight={h}\r\nbpp=8\r\n".encode("ascii"))

    async def exercise(self):
        pass

    def verify(self):
        w, h = self.size
        im = Image.open(self.folder / "01-desktop.png").convert("RGB")
        reference = ROOT / f"tests/fixtures/desktop-{w}x{h}.png"
        shutil.copyfile(reference, self.folder / "expected.png")
        expected = Image.open(reference).convert("RGB")
        require(im.size == expected.size == self.size, "wrong desktop resolution")
        diff = ImageChops.difference(im, expected)
        # Exclude just the changing clock in the menu bar.
        diff.paste((0, 0, 0), (w - 48, 3, w - 6, 16))
        diff.save(self.folder / "difference.png")
        require(diff.getbbox() is None, f"desktop mismatch at {diff.getbbox()}")


class Lifetime(Workflow):
    cycles = 10

    async def exercise(self):
        log = self.drive / "FINDER.LOG"
        for i in range(1, self.cycles + 1):
            await self.click(599, 235, double=True)
            await self.frame(f"open-{i}", lambda im:
                             log.read_bytes().count(b"App EDITOR.APP open: result 0") == i
                             and white(im, (80, 90, 430, 290)))
            await self.keys("w")
            await self.frame(f"close-{i}", lambda im:
                             log.read_bytes().count(b"App EDITOR.APP unload:") == i
                             and not white(im, (80, 90, 430, 290)))

    def verify(self):
        log = (self.drive / "FINDER.LOG").read_bytes()
        released = re.findall(rb"App EDITOR\.APP unload: (\d+) direct bytes released", log)
        require(len(released) == self.cycles and len(set(released)) == 1
                and int(released[0]) > 0, f"inconsistent memory releases: {released}")
        require(self.note.read_bytes() == ORIGINAL, "editor changed document")


CASES = {
    "test-ui-regression": {
        **{f"{w}x{h}": lambda folder, size=(w, h): Desktop(folder, size)
           for w, h in ((640, 480), (800, 600), (1024, 768))},
        "lifetime": Lifetime,
    },
    "test-smoke": {"folders": Folders, "transfer": Transfer, "editor": Pilot},
    "test-workflows": {"zip": Archive, "settings": Settings, "window": Window,
                       "picture": Picture, "sound": Sound, "installer": Installer},
}

if __name__ == "__main__":
    target = sys.argv.pop(1)
    sys.exit(asyncio.run(main(target, CASES[target])))
