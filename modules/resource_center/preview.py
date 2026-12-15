"""A05 · 服务端首页预览渲染（480 x 320）。

和前端 CSS 预览共用 layout.py 的同一套坐标，输出 PNG 便于自测和留档。
预览里的一切叠加（遮罩、时间、角色占位、卡片文字）都只画在这张预览图上，
导出的壁纸仍然是 image_processor 产出的纯图。
"""

from __future__ import annotations

import functools
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

try:
    from . import layout
except ImportError:
    import layout

FONT_CANDIDATES = [
    # Windows（开发约定里的目标平台）
    "C:/Windows/Fonts/msyh.ttc", "C:/Windows/Fonts/msyhbd.ttc",
    "C:/Windows/Fonts/simhei.ttf", "C:/Windows/Fonts/Deng.ttf",
    # macOS
    "/System/Library/Fonts/PingFang.ttc", "/System/Library/Fonts/Supplemental/Songti.ttc",
    # Linux
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc",
    "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
]


def _pick_face(path):
    """.ttc 里挑简体中文字面，挑不到就用第一个。"""
    if Path(path).suffix.lower() != ".ttc":
        return 0
    for index in range(10):
        try:
            name = ImageFont.truetype(path, 12, index=index).getname()[0]
        except (OSError, IndexError):
            break
        if "SC" in name or "ZenHei" in name or "YaHei" in name:
            return index
    return 0


@functools.lru_cache(maxsize=64)
def font(size, bold=False):
    for path in FONT_CANDIDATES:
        if not Path(path).exists():
            continue
        try:
            face = _pick_face(path)
            if bold and path.endswith("msyh.ttc") and Path("C:/Windows/Fonts/msyhbd.ttc").exists():
                path = "C:/Windows/Fonts/msyhbd.ttc"
            return ImageFont.truetype(path, size, index=face)
        except OSError:
            continue
    return ImageFont.load_default()


def _text(draw, xy, value, size, color, spacing=0, bold=False, anchor="la", line_height=None):
    """line_height 给定时按「行盒」定位：把字的实际墨迹垂直居中放进该高度的行盒。

    固件的数字字体 qiye_digits 字号 54 但 line_height 只有 41，
    直接按字号 ascent 落笔会比实机低一截，压到角色占位上。
    """
    used = font(size, bold)
    x, y = xy
    if line_height is not None:
        bbox = draw.textbbox((0, 0), value, font=used, anchor="la")
        ink_height = bbox[3] - bbox[1]
        y += max(0, (line_height - ink_height) // 2) - bbox[1]
    if spacing == 0:
        draw.text((x, y), value, font=used, fill=color, anchor=anchor)
        return
    for index, char in enumerate(value):
        draw.text((x, y), char, font=used, fill=color, anchor=anchor)
        x += draw.textlength(char, font=used) + (spacing if index < len(value) - 1 else 0)


def _rounded(size, radius, fill):
    tile = Image.new("RGBA", size, (0, 0, 0, 0))
    ImageDraw.Draw(tile).rounded_rectangle((0, 0, size[0] - 1, size[1] - 1), radius, fill=fill)
    return tile


def _clock_card(cover, palette):
    x, y, w, h, radius = layout.CLOCK_CARD
    card = Image.new("RGB", (w, h), layout.hex_to_rgb(palette["hero"]))
    if cover is not None:
        (cw, ch), (ox, oy) = layout.cover_rect(cover.size, (w, h))
        scaled = cover.resize((cw, ch), Image.LANCZOS).crop((ox, oy, ox + w, oy + h))
        card = Image.blend(card, scaled.convert("RGB"), layout.COVER_OPACITY)
    else:
        # 没有封面时画固件里的两个同心圆占位
        draw = ImageDraw.Draw(card)
        for radius_px, offset in ((79, -43), (97, -25)):
            cx, cy = w // 2 + offset, h // 2
            draw.ellipse((cx - radius_px, cy - radius_px, cx + radius_px, cy + radius_px),
                         outline=(0x34, 0x34, 0x34), width=2)
    tile = card.convert("RGBA")
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, w - 1, h - 1), radius, fill=255)
    tile.putalpha(mask)
    return tile, (x, y)


def _pet_placeholder(draw, origin, palette):
    """角色占位：只画一个轮廓，明确不是实机角色素材。"""
    px, py = layout.PET_OFFSET
    w = round(layout.PET_FRAME[0] * layout.PET_SCALE)
    h = round(layout.PET_FRAME[1] * layout.PET_SCALE)
    x, y = origin[0] + px, origin[1] + py
    body = layout.hex_to_rgb(palette["heroMuted"])
    draw.ellipse((x + w * 0.12, y + h * 0.28, x + w * 0.88, y + h), outline=body, width=2)
    draw.ellipse((x + w * 0.2, y, x + w * 0.42, y + h * 0.3), outline=body, width=2)
    draw.ellipse((x + w * 0.58, y, x + w * 0.8, y + h * 0.3), outline=body, width=2)
    draw.ellipse((x + w * 0.34, y + h * 0.5, x + w * 0.4, y + h * 0.56), fill=body)
    draw.ellipse((x + w * 0.6, y + h * 0.5, x + w * 0.66, y + h * 0.56), fill=body)
    _text(draw, (x + w / 2, y + h + 2), layout.PLACEHOLDER["pet"], 12, body, anchor="ma")


def _bell(draw, origin, color):
    x, y = origin
    draw.pieslice((x, y, x + 14, y + 14), 180, 360, fill=color)
    draw.rectangle((x, y + 7, x + 14, y + 12), fill=color)
    draw.rectangle((x - 2, y + 12, x + 16, y + 14), fill=color)
    draw.ellipse((x + 5, y + 15, x + 9, y + 19), fill=color)


def _ghost_button(draw, box, label, palette, text_color=None, align="center"):
    x, y, w, h = box
    draw.rounded_rectangle((x, y, x + w - 1, y + h - 1), layout.BUTTON_RADIUS,
                           fill=layout.hex_to_rgb(palette["surface"]))
    color = layout.hex_to_rgb(text_color or palette["ink"])
    if align == "right":
        _text(draw, (x + w, y + h / 2), label, layout.CN_FONT_SIZE, color, anchor="rm")
    else:
        _text(draw, (x + w / 2, y + h / 2), label, layout.CN_FONT_SIZE, color, anchor="mm")


def render_home(cover, theme, texts=None):
    """cover 是 480 x 320 的壁纸图（PIL Image 或 None），theme 是三个主题色。"""
    palette = layout.theme_palette(theme)
    say = dict(layout.PLACEHOLDER)
    if texts:
        say.update({k: v for k, v in texts.items() if k in say and isinstance(v, str)})
    canvas = Image.new("RGB", layout.CANVAS, layout.hex_to_rgb(palette["background"]))
    draw = ImageDraw.Draw(canvas)
    ink = layout.hex_to_rgb(palette["ink"])
    muted = layout.hex_to_rgb(palette["muted"])
    signal = layout.hex_to_rgb(palette["signal"])

    # 顶栏
    _text(draw, layout.TITLE_POS, say["title"], 22, ink, bold=True)
    _ghost_button(draw, layout.TOOLBOX_BUTTON, say["toolbox"], palette, palette["signal"])
    _ghost_button(draw, layout.PC_BUTTON, say["pc"], palette, palette["signal"])
    _ghost_button(draw, layout.DATE_BUTTON, say["date"], palette, palette["muted"], align="right")

    # 时钟卡：深色底 + 封面居中铺满裁切 + 45% 不透明度
    tile, origin = _clock_card(cover, palette)
    canvas.paste(tile, origin, tile)
    draw = ImageDraw.Draw(canvas)
    _text(draw, (origin[0] + layout.CAPTION_OFFSET[0], origin[1] + layout.CAPTION_OFFSET[1]),
          say["caption"], layout.CN_FONT_SIZE, layout.hex_to_rgb(palette["heroMuted"]))
    _text(draw, (origin[0] + layout.TIME_OFFSET[0], origin[1] + layout.TIME_OFFSET[1]),
          say["time"], layout.TIME_FONT_SIZE, layout.hex_to_rgb(palette["heroInk"]),
          spacing=layout.TIME_LETTER_SPACE, line_height=layout.TIME_LINE_HEIGHT)
    _pet_placeholder(draw, origin, palette)

    # 提醒卡
    rx, ry, rw, rh, radius = layout.REMINDER_CARD
    canvas.paste(_rounded((rw, rh), radius, layout.hex_to_rgb(palette["paper"])), (rx, ry),
                 _rounded((rw, rh), radius, layout.hex_to_rgb(palette["paper"])))
    draw = ImageDraw.Draw(canvas)
    _bell(draw, (rx + layout.BELL_OFFSET[0], ry + layout.BELL_OFFSET[1]), signal)
    _text(draw, (rx + layout.SCHEDULE_OFFSET[0], ry + layout.SCHEDULE_OFFSET[1]),
          say["schedule"], layout.CN_FONT_SIZE, signal)
    _text(draw, (rx + layout.REMINDER_TITLE_OFFSET[0], ry + layout.REMINDER_TITLE_OFFSET[1]),
          say["reminder"], layout.CN_FONT_SIZE, ink, bold=True)
    ax, ay = rx + layout.ARROW_OFFSET[0], ry + layout.ARROW_OFFSET[1]
    draw.line((ax, ay, ax + 7, ay + 7, ax, ay + 14), fill=muted, width=2)

    # 专注卡
    fx, fy, fw, fh, radius = layout.FOCUS_CARD
    tile = _rounded((fw, fh), radius, layout.hex_to_rgb(palette["paper"]))
    canvas.paste(tile, (fx, fy), tile)
    draw = ImageDraw.Draw(canvas)
    _text(draw, (fx + layout.DURATION_OFFSET[0], fy + layout.DURATION_OFFSET[1]),
          say["duration"], layout.CN_FONT_SIZE, muted)
    _text(draw, (fx + layout.FOCUS_TITLE_OFFSET[0], fy + layout.FOCUS_TITLE_OFFSET[1]),
          say["focus"], layout.CN_FONT_SIZE, ink, bold=True)
    sx, sy, sw, sh = layout.START_BUTTON
    draw.rounded_rectangle((sx, sy, sx + sw - 1, sy + sh - 1), sh // 2,
                           fill=layout.hex_to_rgb(palette["accent"]))
    _text(draw, (sx + sw / 2, sy + sh / 2), say["start"], layout.CN_FONT_SIZE,
          layout.hex_to_rgb(palette["onAccent"]), anchor="mm")

    # 底部待办入口
    _ghost_button(draw, layout.TODO_BUTTON, say["todo"], palette, palette["ink"])
    return canvas


def render_from_file(cover_path, theme, texts=None):
    if cover_path is None or not Path(cover_path).is_file():
        return render_home(None, theme, texts)
    with Image.open(cover_path) as img:
        return render_home(img.convert("RGB"), theme, texts)
