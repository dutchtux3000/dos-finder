"""Stage DOS-safe bundle resources or package the validated manifest and image."""
import configparser
from pathlib import Path
import re
import shutil
import sys
import zipfile


DOS_NAME = re.compile(r"[A-Za-z0-9_$~!#%&'()@^`{}-]{1,8}(?:\.[A-Za-z0-9_$~!#%&'()@^`{}-]{1,3})?")


def bundle_files(root, files):
    if not DOS_NAME.fullmatch(root.name) or root.suffix.upper() != ".APP":
        raise ValueError(f"{root.name} must be an 8.3 .APP directory")
    manifest = root / "MANIFEST.INI"
    parser = configparser.ConfigParser(interpolation=None)
    with manifest.open(encoding="ascii") as source:
        parser.read_file(source)
    if not parser.get("App", "Name", fallback="").strip():
        raise ValueError(f"{manifest} needs [App] Name")
    seen = {"MAIN.APP", "MANIFEST.INI"}
    for file in files:
        path = Path(file)
        if path.is_absolute() or not path.parts or any(
            not DOS_NAME.fullmatch(part) for part in path.parts
        ):
            raise ValueError(f"{file} must be a relative 8.3 resource path")
        name = path.as_posix().upper()
        if name in seen:
            raise ValueError(f"duplicate bundle file {file}")
        seen.add(name)
        yield path


def main():
    mode, bundle, *args = sys.argv[1:]
    root = Path(bundle)
    output = Path(args.pop(0)) if mode == "package" else None
    files = list(bundle_files(root, args))
    if mode == "stage":
        for path in files:
            dest = root / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, dest)
    else:
        output.parent.mkdir(parents=True, exist_ok=True)
        temp = output.with_suffix(".TMP")
        try:
            with zipfile.ZipFile(temp, "w", zipfile.ZIP_DEFLATED) as archive:
                for path in (Path("MANIFEST.INI"), Path("MAIN.APP"), *files):
                    archive.write(root / path, f"{root.name.upper()}/{path.as_posix().upper()}")
            temp.replace(output)
        finally:
            temp.unlink(missing_ok=True)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, configparser.Error) as error:
        sys.exit(f"Finder app package: {error}")
