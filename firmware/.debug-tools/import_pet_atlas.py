"""将用户提供的 Petdex 标准图集打包为栖页 TF 资源，保留固件内置图。"""

import argparse
from base64 import b64encode
from io import BytesIO
import json
from pathlib import Path
from zipfile import ZipFile

from PIL import Image


FORMAT = Path(__file__).resolve().parents[1] / "TF卡资源/qiye/pet/format.json"
# 标准图集前九行的有效帧数。行尾是空白占位，不参与播放。
ROWS = {
    "idle": (0, 6), "running-right": (1, 8), "running-left": (2, 8),
    "waving": (3, 4), "jumping": (4, 5), "failed": (5, 8),
    "waiting": (6, 6), "running": (7, 6), "review": (8, 6),
}
POSES = {
    "idle": "idle", "task": "running", "focus": "review",
    "listening": "waiting", "thinking": "review", "speaking": "waving",
}

# 奶蛙专用动作编排。按 250 ms 一帧选取原图各行，重复帧用于停顿。
NAIFROG = {
    "idle": [("idle", [0, 0, 1, 1, 2, 3, 4, 4, 5, 5, 0, 0, 0, 0, 0, 0])],
    "task": [("running", [0, 1, 2, 2, 3, 4, 5, 5])],
    "focus": [("review", [1, 2, 2, 2, 2, 2, 2, 2, 3, 3, 1, 1])],
    "listening": [("waiting", [0, 1, 1, 1, 4, 4, 3, 3, 4, 1, 1, 5])],
    "thinking": [("running", [0, 0]), ("review", [1, 1, 3, 3, 3, 1, 1, 0])],
    "speaking": [("waving", [0, 1, 2, 3]), ("waiting", [0, 2, 2, 5])],
}


def read_atlas(source):
    if source.suffix.lower() == ".zip":
        with ZipFile(source) as archive:
            sheets = [p for p in archive.namelist() if Path(p).name.lower() in
                      {"spritesheet.webp", "spritesheet.png", "sprite.webp", "sprite.png"}]
            if len(sheets) != 1:
                raise ValueError("请从压缩包中选一张精灵图直接导入")
            source = BytesIO(archive.read(sheets[0]))
    with Image.open(source) as image:
        if image.size not in {(1536, 1872), (1536, 2288)}:
            raise ValueError(f"需要 8×9 或 8×11 的标准图集，实际为 {image.size}")
        return image.convert("RGBA")


def standard_clips(stills):
    clips = {}
    for index, (state, action) in enumerate(POSES.items()):
        row, count = ROWS[action]
        columns = range(count)
        if stills is not None:
            column = stills[index]
            if column not in columns:
                raise ValueError(f"{state} 的帧号范围为 0 到 {count - 1}")
            columns = [column]
        clips[state] = [(action, columns)]
    return clips


def build_preview(pet, clips):
    # 从设备帧回读，保留实际像素、透明度和帧序。重复停顿共用同一格。
    tiles = {}
    timeline = {}
    for state in clips:
        timeline[state] = []
        for path in sorted((pet / state).glob("*.rgba")):
            data = path.read_bytes()
            timeline[state].append(tiles.setdefault(data, len(tiles)))
    pixels = Image.frombytes("RGBA", (96, 104 * len(tiles)), b"".join(tiles), "raw", "BGRA")
    png = BytesIO()
    pixels.save(png, format="PNG")
    template = Path(__file__).with_name("naifrog_preview.html").read_text(encoding="utf-8")
    html = template.replace("__TIMELINE__", json.dumps(timeline)).replace(
        "__PIXELS__", b64encode(png.getvalue()).decode("ascii")
    )
    (pet.parents[2] / "动态预览.html").write_text(html, encoding="utf-8")


def export_card(source, output, stills=None, naifrog=False):
    atlas = read_atlas(source)
    pet = output / "qiye/pet"
    clips = NAIFROG if naifrog else standard_clips(stills)
    pet.mkdir(parents=True, exist_ok=naifrog)
    frames = {}
    for state, parts in clips.items():
        cells = [(ROWS[action][0], col) for action, columns in parts for col in columns]
        directory = pet / state
        directory.mkdir(exist_ok=True)
        # 连续的多余旧帧会在固件中被接着播放。
        if (directory / f"{len(cells):02d}.rgba").exists():
            raise ValueError(f"{directory} 有超出新序列的旧帧，请使用空输出目录")
        for number, cell in enumerate(cells):
            if cell not in frames:
                x, y = cell[1] * 192, cell[0] * 208
                frame = atlas.crop((x, y, x + 192, y + 208)).resize(
                    (96, 104), Image.Resampling.LANCZOS
                )
                frames[cell] = frame.tobytes("raw", "BGRA")
            (directory / f"{number:02d}.rgba").write_bytes(frames[cell])
    (pet / "format.json").write_bytes(FORMAT.read_bytes())
    if naifrog:
        build_preview(pet, clips)
    print(f"已导出 {len(POSES)} 种状态至 {pet}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="本地 WebP、PNG 或单个宠物 ZIP")
    parser.add_argument("output", type=Path, help="TF 资源根目录")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--naifrog", action="store_true", help="更新奶蛙的六组动作并生成动态预览")
    mode.add_argument("--stills", nargs=6, type=int,
                        help="各取一张静态图，依次填写待机、任务、专注、聆听、思考、回答的帧号，从 0 开始")
    args = parser.parse_args()
    export_card(args.source, args.output, args.stills, args.naifrog)
