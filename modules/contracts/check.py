"""Check QIYE handoffs locally. No connection to a board or online service."""
import argparse
import io
import json
from pathlib import Path
import sys
from zipfile import BadZipFile, ZipFile

from jsonschema import Draft202012Validator
from PIL import Image

HERE = Path(__file__).resolve().parent
EXAMPLES = HERE / "examples"


def schema(name):
    spec = json.loads((HERE / f"{name}.schema.json").read_text(encoding="utf-8"))
    Draft202012Validator.check_schema(spec)
    return Draft202012Validator(spec)


def check_row(validator, row, where):
    error = next(validator.iter_errors(row), None)
    if error:
        raise ValueError(f"{where} {error.json_path}: {error.message}")


def context(lines, expected=None):
    validator = schema("context")
    count = 0
    for count, line in enumerate(lines, 1):
        row = json.loads(line)
        check_row(validator, row, f"line {count}")
        if expected is not None and (count > len(expected) or row != expected[count-1]):
            raise ValueError(f"line {count}: replay differs from examples/context.jsonl")
    if not count or (expected is not None and len(expected) != count):
        raise ValueError(f"unexpected row count: {count}")
    print(f"PASS context: {count} rows")


def resource(file):
    with ZipFile(file) as pack:
        names = [entry.filename for entry in pack.infolist() if not entry.is_dir()]
        manifest = json.loads(pack.read("manifest.json").decode("utf-8"))
        check_row(schema("resource"), manifest, "manifest.json")
        if manifest["wallpaper"] not in manifest["gallery"]:
            raise ValueError("wallpaper must be in gallery")
        files = {"manifest.json", *manifest["gallery"]}
        for path in manifest["gallery"]:
            with pack.open(path) as stream, Image.open(stream) as img:
                if img.format != "PNG" or img.size != (480, 320) or img.mode != "RGB":
                    raise ValueError(f"{path}: expected 480x320 RGB PNG")
                img.load()
        if manifest["pet"]:
            root = "qiye/pet/"
            for name in ("format.json", "LICENSE.txt", "SOURCE.txt"):
                files.add(root + name)
            fmt = json.loads(pack.read(root + "format.json"))
            states = ["idle", "task", "focus", "listening", "thinking", "speaking"]
            if (fmt["width"], fmt["height"], fmt["format"], fmt["frameMilliseconds"],
                    fmt["states"], fmt["bytesPerFrame"], fmt["maxFramesPerState"]) != (
                    96, 104, "BGRA8888", 250, states, 39936, 60):
                raise ValueError("pet format differs from PetPlayer")
            for state in states:
                prefix = f"{root}{state}/"
                n = sum(name.startswith(prefix) for name in names)
                if not 1 <= n <= 60:
                    raise ValueError(f"{state}: expected 1..60 frames")
                for i in range(n):
                    path = f"{prefix}{i:02}.rgba"
                    if pack.getinfo(path).file_size != 39936:
                        raise ValueError(f"{path}: expected 39936 bytes")
                    files.add(path)
        if sorted(names) != sorted(files):
            raise ValueError("missing, duplicate or unexpected files in package")
        print(f"PASS resource: {len(names)} files")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("kind", choices=("examples", "resource", "context", "replay"))
    cli.add_argument("path", nargs="?", type=Path)
    args = cli.parse_args()
    if args.kind == "examples":
        demo = io.BytesIO()
        with ZipFile(demo, "w") as pack:
            pack.write(EXAMPLES / "manifest.json", "manifest.json")
            pack.write(HERE.parents[1] / "firmware/ai-wait.png", "images/demo.png")
        resource(demo)
        context((EXAMPLES / "context.jsonl").read_text(encoding="utf-8").splitlines())
    elif args.kind == "resource":
        if not args.path:
            cli.error("resource requires a zip path")
        resource(args.path)
    else:
        expected = None
        if args.kind == "replay":
            expected = [json.loads(line) for line in
                        (EXAMPLES / "context.jsonl").read_text(encoding="utf-8").splitlines()]
        if args.path:
            with args.path.open(encoding="utf-8-sig") as stream:
                context(stream, expected)
        else:
            context(sys.stdin, expected)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, KeyError, OSError, BadZipFile) as exc:
        sys.exit(f"FAIL: {exc}")
