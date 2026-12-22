"""自制合成素材，供自测和演示使用。

全部由代码生成，不含任何个人照片或第三方素材，可安全提交。
"""

from __future__ import annotations

import io

from PIL import Image, ImageDraw


def _paint(size, top, bottom, label):
    img = Image.new("RGB", size)
    draw = ImageDraw.Draw(img)
    w, h = size
    for y in range(h):
        t = y / max(1, h - 1)
        draw.line((0, y, w, y), fill=tuple(round(a + (b - a) * t) for a, b in zip(top, bottom)))
    draw.ellipse((w * 0.62, h * 0.12, w * 0.86, h * 0.36), fill=(255, 244, 214))
    draw.polygon([(0, h), (w * 0.34, h * 0.52), (w * 0.62, h)], fill=(58, 74, 66))
    draw.polygon([(w * 0.4, h), (w * 0.72, h * 0.6), (w, h)], fill=(38, 52, 46))
    draw.rectangle((w * 0.06, h * 0.06, w * 0.06 + 120, h * 0.06 + 34), fill=(232, 108, 40))
    draw.text((w * 0.06 + 8, h * 0.06 + 8), label, fill=(255, 255, 255))
    return img


def vertical_photo():
    """竖图 900 x 1600，用来验证 3∶2 裁剪要丢掉上下。"""
    return _paint((900, 1600), (126, 168, 214), (246, 226, 196), "VERTICAL")


def horizontal_photo():
    """横图 1600 x 900，用来验证相册保留完整横图。"""
    return _paint((1600, 900), (246, 214, 176), (120, 150, 190), "HORIZONTAL")


def transparent_logo():
    """带透明区域的 PNG，用来验证透明处填主题背景。"""
    img = Image.new("RGBA", (800, 600), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    draw.ellipse((120, 80, 680, 520), fill=(232, 108, 40, 255))
    draw.ellipse((260, 200, 540, 420), fill=(255, 255, 255, 255))
    return img


def exif_jpeg(orientation=6, size=(400, 800)):
    """写入 EXIF Orientation 的 JPEG。orientation=6 时显示方向应旋转 90°。"""
    img = _paint(size, (180, 200, 230), (250, 230, 200), "EXIF")
    exif = Image.Exif()
    exif[274] = orientation
    buffer = io.BytesIO()
    img.save(buffer, format="JPEG", quality=90, exif=exif)
    return buffer.getvalue()


def gif_bytes():
    buffer = io.BytesIO()
    Image.new("P", (40, 40), 3).save(buffer, format="GIF")
    return buffer.getvalue()


def png_bytes(img):
    buffer = io.BytesIO()
    img.save(buffer, format="PNG")
    return buffer.getvalue()


PET_STATES = ("idle", "task", "focus", "listening", "thinking", "speaking")
PET_FORMAT = {
    "width": 96, "height": 104, "format": "BGRA8888",
    "bytesPerFrame": 39936, "frameMilliseconds": 250, "maxFramesPerState": 60,
    "states": list(PET_STATES),
}


def pet_frame_bytes(b=10, g=20, r=30, a=255):
    """一帧 96x104 BGRA8888，字节顺序蓝绿红透明度，用于验证通道转换。"""
    return bytes([b, g, r, a]) * (96 * 104)


def make_pet_dir(root, frames_per_state=2):
    """在 root 下生成一个合法的合成角色目录，返回 root。"""
    import json
    from pathlib import Path
    root = Path(root)
    root.mkdir(parents=True, exist_ok=True)
    (root / "format.json").write_text(json.dumps(PET_FORMAT, ensure_ascii=False, indent=2), encoding="utf-8")
    (root / "LICENSE.txt").write_text("合成测试素材，仅供自测，无第三方权利。", encoding="utf-8")
    (root / "SOURCE.txt").write_text("由 modules/resource_center/tests/synthetic.py 生成。", encoding="utf-8")
    for state in PET_STATES:
        folder = root / state
        folder.mkdir(exist_ok=True)
        for i in range(frames_per_state):
            (folder / f"{i:02d}.rgba").write_bytes(pet_frame_bytes())
    return root
