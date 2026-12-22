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


def fingerprint(path):
    crc = 0
    with path.open("rb") as src:
        for block in iter(lambda: src.read(65536), b""):
            crc = zlib.crc32(block, crc)
    return f"{crc:08x}"


FONT_FILE = Path(__file__).resolve().parent / "assets/fonts/qiye_cn.qfont"


def install_font(link, path=FONT_FILE):
    from upload_pet import reply, send

    path = Path(path)
    if not path.is_file():
        raise SystemExit(f"找不到中文字库文件：{path}")
    data = path.read_bytes()
    if len(data) < 96 or data[:4] != b"QYF1":
        raise SystemExit("中文字库文件格式无效，请重新生成 assets/fonts/qiye_cn.qfont")
    errors = {
        "ERR COMMAND": "设备固件不支持字库安装，请先更新固件。",
        "ERR SD_NOT_MOUNTED": "TF 卡未挂载，请关机检查卡片后重试。",
        "ERR FONT_SIZE": "字库文件大小不被设备接受。",
        "ERR STAGE": "无法在 TF 卡创建字库临时文件，请检查剩余空间。",
        "ERR PSRAM": "设备 PSRAM 不足，无法接收字库。",
        "ERR FONT_PART": "字库分块校验失败，请重试。",
        "ERR FONT_INCOMPLETE": "字库传输不完整，请重试。",
        "ERR FONT_CRC": "字库整体校验失败，请重试。",
        "ERR FONT_BACKUP": "无法备份旧字库，请检查 TF 卡空间。",
        "ERR FONT_RENAME": "无法启用新字库，请检查 TF 卡。",
        "ERR FONT_LOAD": "设备无法加载新字库，已保留原字库并继续使用内置兜底。",
    }

    def explain(error):
        text = str(error)
        for code, message in errors.items():
            if code in text:
                return message
        return text

    size = len(data)
    print(f"准备安装中文字库：{size / 1024:.0f} KB → TF 卡 /qiye/fonts/qiye_cn.qfont", flush=True)
    try:
        details = send(link, f"FONT|{size}|{zlib.crc32(data):08x}", "READY")
        block, chunk = map(int, details.split("|"))
        for offset in range(0, size, chunk):
            part = data[offset:offset + chunk]
            link.write(f"@PET|FPART|{offset}|{len(part)}|{zlib.crc32(part):08x}\n".encode("ascii"))
            for pos in range(0, len(part), block):
                if int(reply(link, "NEXT")) != pos:
                    raise SystemExit("字库分块位置不一致，停止传输")
                link.write(part[pos:pos + block])
            end = offset + len(part)
            if int(reply(link, "OK")) != end:
                raise SystemExit("字库接收长度不一致，停止传输")
            print(f"\r已传输中文字库 {end * 100 // size}%", end="", flush=True)
        result = send(link, "FONTUSE", "FONT")
    except SystemExit as exc:
        raise SystemExit(explain(exc)) from None
    loaded, actual = map(int, result.split("|"))
    if not loaded:
        raise SystemExit("设备未能启用新字库，已保留原字库。")
    print(f"\n中文字库已安装并生效（{actual / 1024:.0f} KB），重启后仍会从 TF 卡加载。")


def report(link, command="PACK", expected=None, installed=False):
    from upload_pet import send

    try:
        details = send(link, command, "PACK")
    except SystemExit as exc:
        if str(exc).endswith("ERR NO_PREVIOUS"):
            raise SystemExit("TF 卡上没有可切换的上一版桌面。") from None
        if str(exc).endswith("ERR COMMAND"):
            raise SystemExit("请先更新固件，再切换上一版桌面。") from None
        raise
    count, cover, meals, slips, preview = map(int, details.split("|"))
    if count:
        mode = "临时预览" if preview else "TF 卡"
        print(f"{mode} · {count} 张图片 · 第 {cover+1} 张封面 · {meals} 项餐饮 · {slips} 条签文")
    else:
        print("设备使用内置桌面与工具箱。")
    try:
        digest, previous = send(link, "DIGEST", "DIGEST").split("|")
    except SystemExit as exc:
        if not str(exc).endswith("ERR COMMAND"):
            raise
        print("旧固件不支持核对桌面内容和切换上一版。")
        return
    print("可切回上一版桌面。" if previous == "1" else "尚无上一版桌面。")
    if installed and not count:
        raise SystemExit("设备未加载刚发送的桌面，请检查 TF 卡。")
    if count:
        print(f"当前桌面编号 {digest.upper()}")
        if expected is not None:
            if digest == expected:
                print("桌面内容与所选 ZIP 一致（不含角色）。")
            elif installed:
                raise SystemExit("设备桌面与发送的内容不一致，请检查 TF 卡。")
            else:
                print("当前桌面与所选 ZIP 不同。")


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
    action.add_argument("--rollback", action="store_true", help="交换 TF 卡当前桌面与上一版，不更改角色")
    action.add_argument("--status", action="store_true", help="查看设备已加载的桌面资源")
    action.add_argument("--write-fonts", action="store_true", help="通过 USB 安装中文字库到 TF 卡 /qiye/fonts/")
    parser.add_argument("--pet", action="store_true", help="同时导出角色到目标文件旁的 pet 目录")
    args = parser.parse_args()
    if args.write_fonts:
        from upload_pet import project_board
        with project_board() as link:
            link.reset_input_buffer()
            install_font(link)
        return
    if args.status or args.revert or args.rollback:
        from upload_pet import project_board
        expected = None
        if args.status and args.bundle:
            with tempfile.TemporaryDirectory() as temp:
                target = Path(temp) / "desk.qyp"
                build(args.bundle, target)
                expected = fingerprint(target)
        with project_board() as link:
            report(link, "ROLLBACK" if args.rollback else "REVERT" if args.revert else "PACK", expected)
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
            report(link, expected=fingerprint(args.output), installed=True)


if __name__ == "__main__":
    main()
