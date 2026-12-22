"""A02 · 图片处理：EXIF 方向、3∶2 裁剪、480 x 320 RGB PNG。

约定（modules/resource_center/AGENTS.md）：
- 原图只读。本模块只读取上传副本，所有产物写进模块自己的 out/。
- 用 Pillow 完成转向、裁剪和转换，不自己写像素算法。
- 所有面向用户的错误都是中文，直接显示在页面上。
"""

from __future__ import annotations

import io
from pathlib import Path

from PIL import Image, ImageOps, UnidentifiedImageError

try:                                    # python -m modules.resource_center.app
    from .layout import hex_to_rgb
except ImportError:                     # 直接以脚本方式运行 app.py 时
    from layout import hex_to_rgb

TARGET_SIZE = (480, 320)
ASPECT = 3 / 2                      # 横屏 3∶2
MIN_CROP = (3, 2)                   # 裁剪框最小像素，保证还能缩到 480 x 320
MIN_SOURCE = (6, 4)
MAX_PIXELS = 40_000_000             # 超过 4000 万像素先让用户缩小，避免本机内存被打满
SUPPORTED_FORMATS = {"PNG", "JPEG"}
SUPPORTED_SUFFIXES = {".png", ".jpg", ".jpeg"}


class ResourceError(ValueError):
    """带中文提示的业务错误，app.py 直接转成 400 响应。"""


def _describe_format(img):
    return img.format or "未知格式"


def open_source(data):
    """读取 PNG/JPEG，尊重 EXIF 方向，返回可直接裁剪的图像。

    data 可以是路径、bytes 或文件对象。返回的图像已经过 exif_transpose，
    因此后续裁剪坐标都基于「用户看到的方向」，竖拍照片不会躺倒。
    """
    if isinstance(data, (str, Path)):
        stream = open(data, "rb")
        close = True
    elif isinstance(data, bytes):
        stream, close = io.BytesIO(data), False
    else:
        stream, close = data, False
    try:
        try:
            img = Image.open(stream)
            img.load()
        except UnidentifiedImageError:
            raise ResourceError("无法识别这个文件，只支持 PNG 或 JPEG 图片。")
        except (OSError, ValueError, SyntaxError) as exc:
            raise ResourceError(f"图片文件已损坏或读取失败：{exc}")
        if img.format not in SUPPORTED_FORMATS:
            raise ResourceError(
                f"只支持 PNG 或 JPEG 图片，当前文件是 {_describe_format(img)}。"
            )
        width, height = img.size
        if width * height > MAX_PIXELS:
            raise ResourceError(
                f"图片像素过大（{width} × {height}，超过 4000 万），请先缩小后再导入。"
            )
        if width < MIN_SOURCE[0] or height < MIN_SOURCE[1]:
            raise ResourceError(
                f"图片尺寸太小（{width} × {height}），至少需要 {MIN_SOURCE[0]} × {MIN_SOURCE[1]} 像素。"
            )
        # exif_transpose 会按 EXIF Orientation 真正旋转像素，并清掉方向标记
        img = ImageOps.exif_transpose(img)
        if img.mode not in ("RGB", "RGBA"):
            img = img.convert("RGBA" if "A" in img.getbands() or "transparency" in img.info else "RGB")
        return img
    finally:
        if close:
            stream.close()


def default_crop(size):
    """默认裁剪框：在原图里取最大的居中 3∶2 矩形。"""
    width, height = size
    if width / height >= ASPECT:
        crop_h = height
        crop_w = int(round(crop_h * ASPECT))
        if crop_w > width:
            crop_w, crop_h = width, int(round(width / ASPECT))
    else:
        crop_w = width
        crop_h = int(round(crop_w / ASPECT))
        if crop_h > height:
            crop_h, crop_w = height, int(round(height * ASPECT))
    crop_w = max(MIN_CROP[0], min(crop_w, width))
    crop_h = max(MIN_CROP[1], min(crop_h, height))
    return {
        "x": (width - crop_w) // 2,
        "y": (height - crop_h) // 2,
        "w": crop_w,
        "h": crop_h,
    }


def clamp_crop(crop, size):
    """校验并修正用户拖出来的裁剪框：保持 3∶2、不越界、不小于最小尺寸。

    前端传像素坐标。这里以宽度为准反算高度，避免浮点误差让比例漂移，
    这也是导出图和预览图始终一致的前提。
    """
    width, height = size
    try:
        x = int(round(float(crop.get("x", 0))))
        y = int(round(float(crop.get("y", 0))))
        w = int(round(float(crop.get("w", width))))
    except (TypeError, ValueError):
        raise ResourceError("裁剪框参数不是有效数字，请重新拖动裁剪框。")
    if w <= 0:
        raise ResourceError("裁剪框宽度必须大于 0。")

    max_w = width
    max_h = height
    # 3∶2 的框在原图里能取到的最大宽度
    max_w = min(max_w, int(max_h * ASPECT))
    w = max(MIN_CROP[0], min(w, max_w))
    h = int(round(w / ASPECT))
    if h > max_h:
        h = max_h
        w = int(round(h * ASPECT))
    if w < MIN_CROP[0] or h < MIN_CROP[1]:
        raise ResourceError(
            f"图片太小，放不下 3∶2 的裁剪框，至少需要 {MIN_SOURCE[0]} × {MIN_SOURCE[1]} 像素。"
        )
    x = max(0, min(x, width - w))
    y = max(0, min(y, height - h))
    return {"x": x, "y": y, "w": w, "h": h}


def crop_box(crop):
    return (crop["x"], crop["y"], crop["x"] + crop["w"], crop["y"] + crop["h"])


def render_wallpaper(source, crop, background):
    """裁剪 → 等比缩到 480 x 320 → 透明区域填主题背景 → RGB。

    导出的是纯图：这里不画任何遮罩、文字或角色，首页的叠加只发生在预览层。
    """
    if isinstance(background, str):
        bg = hex_to_rgb(background)
    else:
        bg = tuple(background)
    box = crop_box(clamp_crop(crop, source.size))
    region = source.crop(box)
    region = region.resize(TARGET_SIZE, Image.LANCZOS)
    if region.mode == "RGBA":
        base = Image.new("RGB", TARGET_SIZE, bg)
        base.paste(region, (0, 0), region.split()[3])
        region = base
    elif region.mode != "RGB":
        region = region.convert("RGB")
    return region


def to_png_bytes(img):
    buffer = io.BytesIO()
    img.save(buffer, format="PNG", optimize=True)
    return buffer.getvalue()


def save_wallpaper(img, path):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    img.save(path, format="PNG", optimize=True)
    return path


def probe(path):
    """给自测用：返回 (format, size, mode)，不修改文件。"""
    with Image.open(path) as img:
        return img.format, img.size, img.mode
