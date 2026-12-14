"""Build the TF card's desk.qyp from the resource center v1 ZIP, without changing the ZIP."""
import argparse
from array import array
import json
from pathlib import Path
import struct
import sys
import tempfile
import zlib
from zipfile import ZipFile

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from modules.contracts.check import resource


def rgb565(image):
    rgb = iter(image.tobytes())
    pixels = array("H", ((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)
                        for r, g, b in zip(rgb, rgb, rgb)))
    if sys.byteorder != "little":
        pixels.byteswap()
    return pixels.tobytes()


def build(bundle, destination):
    resource(bundle)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(bundle) as archive:
        manifest = json.loads(archive.read("manifest.json"))
        gallery = manifest["gallery"]
        theme = manifest["theme"]
        meals = manifest["toolbox"]["meals"]
        slips = manifest["toolbox"]["slips"]
        colors = [int(theme[key][1:], 16) for key in ("background", "foreground", "accent")]
        with destination.open("wb") as out:
            out.write(struct.pack("<4s7I", b"QYP1", len(gallery), gallery.index(manifest["wallpaper"]),
                                  len(meals), len(slips), *colors))
            for entry in meals + slips:
                out.write(struct.pack("129s", " ".join(entry.split()).encode("utf-8")))
            for name in gallery:
                with archive.open(name) as stream, Image.open(stream) as image:
                    out.write(rgb565(image))
        print(f"{manifest['name']} · {len(gallery)} 张图片 · {len(meals)} 项餐饮 · {len(slips)} 条签文")
        print(destination)
        if manifest["pet"]:
            print("包中另有角色，默认保留原角色。使用 --pet 可导出至独立目录。")


def transfer(link, path, preview):
    from upload_pet import reply, send

    size = path.stat().st_size
    block, chunk = map(int, send(link, f"DESK|{size}|{int(preview)}", "READY").split("|"))
    with path.open("rb") as src:
        for offset in range(0, size, chunk):
            data = src.read(chunk)
            link.write(f"@PET|PART|{offset}|{len(data)}|{zlib.crc32(data):08x}\n".encode("ascii"))
            for pos in range(0, len(data), block):
                if int(reply(link, "NEXT")) != pos:
                    raise SystemExit("分块位置不一致，停止传输")
                link.write(data[pos:pos + block])
            end = offset + len(data)
            if int(reply(link, "OK")) != end:
                raise SystemExit("接收长度不一致，停止传输")
            print(f"\r已传输并校验 {end * 100 // size}%", end="", flush=True)
    previous = send(link, "USE", "APPLIED")
    print("\n本次预览只在内存中生效。" if preview else "\n已在 TF 卡启用新资源。")
    if previous != "-":
        print("原资源备份", previous)


def report(link, revert=False):
    from upload_pet import send

    count, cover, meals, slips, preview = map(int, send(link, "REVERT" if revert else "PACK", "PACK").split("|"))
    if count:
        mode = "临时预览" if preview else "TF 卡"
        print(f"{mode} · {count} 张图片 · 第 {cover+1} 张封面 · {meals} 项餐饮 · {slips} 条签文")
    else:
        print("设备使用内置桌面与工具箱。")


def export_pet(bundle, folder):
    # The shared resource checker has already verified all the archive names.
    with ZipFile(bundle) as archive:
        if not json.loads(archive.read("manifest.json"))["pet"]:
            raise SystemExit("该资源包没有角色，已保留原角色。")
        if folder.exists():
            raise SystemExit(f"{folder} 已存在，导出时请用 --output 指定新目录下的 desk.qyp。")
        folder.mkdir()
        for name in archive.namelist():
            if name.startswith("qiye/pet/") and not name.endswith("/"):
                dest = folder / name.removeprefix("qiye/pet/")
                dest.parent.mkdir(exist_ok=True)
                dest.write_bytes(archive.read(name))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", nargs="?", type=Path)
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parent / "build/TF/qiye/desk.qyp")
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--preview", action="store_true", help="通过 USB 在内存中预览小资源包，重启恢复")
    action.add_argument("--write", action="store_true", help="通过 USB 将桌面包安装到项目板 TF 卡并备份原包")
    action.add_argument("--write-pet", action="store_true", help="仅安装 ZIP 中的角色，备份设备上的原角色")
    action.add_argument("--revert", action="store_true", help="退出临时预览，重新读取卡上资源")
    action.add_argument("--status", action="store_true", help="查看设备已加载的桌面资源")
    parser.add_argument("--pet", action="store_true", help="同时导出角色到目标文件旁的 pet 目录")
    args = parser.parse_args()
    if args.status or args.revert:
        from upload_pet import project_board
        with project_board() as link:
            report(link, args.revert)
        return
    if not args.bundle:
        parser.error("请选择资源中心导出的 ZIP 文件")
    if args.write_pet:
        from upload_pet import package, project_board, status, upload
        resource(args.bundle)
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp) / "pet"
            export_pet(args.bundle, folder)
            counts, files = package(folder)
            with project_board() as link:
                status(link)
                upload(link, counts, files)
        return
    if args.bundle.resolve() == args.output.resolve():
        parser.error("请使用独立的输出文件")
    build(args.bundle, args.output)
    if args.pet:
        folder = args.output.parent / "pet"
        export_pet(args.bundle, folder)
        print(folder)
    if args.preview or args.write:
        from upload_pet import project_board
        with project_board() as link:
            transfer(link, args.output, args.preview)
            report(link)


if __name__ == "__main__":
    main()
