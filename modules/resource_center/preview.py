"""A05 · 服务端首页预览渲染（480 x 320）。

和前端 CSS 预览共用 layout.py 的同一套坐标，输出 PNG 便于自测和留档。
布局对齐 firmware/QiyeHome/ExperimentUI.h::homePage() 与统一底栏：
顶栏 QIYE 字标、204×188 时钟卡、提醒卡、专注卡、四格底栏。
预览里的一切叠加（遮罩、时间、角色、卡片和底栏文字）都只画在这张预览图上，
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

    固件数字字体 qiye_watch 字号 58 但 line_height 只有 44，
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


def _clock_card(cover, palette):
    x, y, w, h, radius = layout.CLOCK_CARD
    card = Image.new("RGB", (w, h), layout.hex_to_rgb(palette["hero"]))
    if cover is not None:
        (cw, ch), (ox, oy) = layout.cover_rect(cover.size, (w, h))
        scaled = cover.resize((cw, ch), Image.LANCZOS).crop((ox, oy, ox + w, oy + h))
        card = Image.blend(card, scaled.convert("RGB"), layout.COVER_OPACITY)
    else:
        # 没有封面时画固件里的两个同心圆占位（AlbumView.h::clockBackground）。
        draw = ImageDraw.Draw(card)
        ring_color = layout.hex_to_rgb(palette["ring"])
        for rx, ry, size in ((79, -43, 165), (97, -25, 129)):
            draw.ellipse((rx, ry, rx + size - 1, ry + size - 1), outline=ring_color, width=1)
    tile = card.convert("RGBA")
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, w - 1, h - 1), radius, fill=255)
    tile.putalpha(mask)
    return tile, (x, y)


def _pet_placeholder(draw, origin, palette):
    """没有附加角色时只画一个轮廓，不冒充实际导出的奶蛙帧。"""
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


def _draw_pet(canvas, origin, pet):
    """把已附加角色的待机首帧按固件缩放 190/256 贴进时钟卡。"""
    pw = round(layout.PET_FRAME[0] * layout.PET_SCALE)
    ph = round(layout.PET_FRAME[1] * layout.PET_SCALE)
    image = pet.convert("RGBA").resize((pw, ph), Image.LANCZOS)
    canvas.paste(image, (origin[0] + layout.PET_OFFSET[0], origin[1] + layout.PET_OFFSET[1]), image)


def _clock_icon(draw, x, y, color):
    """专注卡左上角的小时钟环：ring(x,y,17) + 两段指针。"""
    size = layout.FOCUS_ICON[2]
    draw.ellipse((x, y, x + size - 1, y + size - 1), outline=color, width=1)
    draw.rounded_rectangle((x + 8, y + 3, x + 9, y + 8), radius=1, fill=color)
    draw.rounded_rectangle((x + 8, y + 8, x + 12, y + 9), radius=1, fill=color)


def _bell(draw, origin, color):
    x, y = origin
    draw.pieslice((x, y, x + 14, y + 14), 180, 360, fill=color)
    draw.rectangle((x, y + 7, x + 14, y + 12), fill=color)
    draw.rectangle((x - 2, y + 12, x + 16, y + 14), fill=color)
    draw.ellipse((x + 5, y + 15, x + 9, y + 19), fill=color)


def _arrow(draw, x, y, color):
    draw.line((x, y, x + 7, y + 7, x, y + 14), fill=color, width=2, joint="curve")


def _ghost_text(draw, box, label, size, color, align="center", bold=False):
    """Ghost 按钮没有底色和边框，只画文字（Date 右对齐贴按钮右边）。"""
    if not label:
        return
    x, y, w, h = box
    if align == "right":
        _text(draw, (x + w, y + h / 2), label, size, color, anchor="rm", bold=bold)
    else:
        _text(draw, (x + w / 2, y + h / 2), label, size, color, anchor="mm", bold=bold)


def _time(draw, origin, value, palette):
    """时间按 32 px 等宽步进逐字摆放，冒号单独用固定橙色，对齐 homePage()。"""
    ink = layout.hex_to_rgb(palette["heroInk"])
    colon = layout.hex_to_rgb(palette["colon"])
    x = origin[0] + layout.TIME_OFFSET[0]
    y = origin[1] + layout.TIME_OFFSET[1]
    if len(value) == 5 and value[2] == ":":
        step = layout.TIME_DIGIT_ADVANCE + layout.TIME_LETTER_SPACE
        for index, char in enumerate(value):
            if char == ":":
                continue
            _text(draw, (x + index * step, y), char, layout.TIME_FONT_SIZE, ink,
                  bold=True, line_height=layout.TIME_LINE_HEIGHT)
        _text(draw, (origin[0] + layout.TIME_COLON_X, y), ":", layout.TIME_FONT_SIZE, colon,
              bold=True, line_height=layout.TIME_LINE_HEIGHT)
    else:
        _text(draw, (x, y), value, layout.TIME_FONT_SIZE, ink,
              spacing=layout.TIME_LETTER_SPACE, bold=True, line_height=layout.TIME_LINE_HEIGHT)


def _dock_icon(draw, x, y, tab, color):
    """底栏 20 px 线性图标；坐标与 homePage() 后的 dockIcon() 一致。"""
    if tab == 0:
        ix, iy = x + layout.DOCK_ICON_X[0], y + layout.DOCK_ICON_Y
        draw.line([(ix + dx, iy + dy) for dx, dy in (
            (1, 9), (10, 1), (19, 9), (17, 8), (17, 18), (12, 18),
            (12, 12), (8, 12), (8, 18), (3, 18), (3, 8))],
            fill=color, width=2, joint="curve")
    elif tab == 1:
        ix, iy = x + layout.DOCK_ICON_X[1], y + layout.DOCK_ICON_Y
        for row in (3, 9, 15):
            draw.rounded_rectangle((ix, iy + row, ix + 2, iy + row + 2), radius=1, fill=color)
            draw.rounded_rectangle((ix + 6, iy + row, ix + 18, iy + row + 1), radius=1, fill=color)
    elif tab == 2:
        ix, iy = x + layout.DOCK_ICON_X[2], y + layout.DOCK_ICON_Y
        draw.rounded_rectangle((ix, iy + 2, ix + 19, iy + 15), radius=3, outline=color, width=2)
        draw.rounded_rectangle((ix + 9, iy + 15, ix + 10, iy + 18), radius=1, fill=color)
        draw.rounded_rectangle((ix + 5, iy + 19, ix + 14, iy + 20), radius=1, fill=color)
    else:
        ix, iy = x + layout.DOCK_ICON_X[3], y + layout.DOCK_ICON_Y
        draw.rounded_rectangle((ix + 6, iy, ix + 13, iy + 12), radius=4, outline=color, width=2)
        draw.line([(ix + dx, iy + dy) for dx, dy in (
            (4, 9), (4, 11), (6, 14), (9, 15), (11, 15), (14, 14), (16, 11), (16, 9))],
            fill=color, width=2, joint="curve")
        draw.rounded_rectangle((ix + 9, iy + 15, ix + 10, iy + 18), radius=1, fill=color)
        draw.rounded_rectangle((ix + 5, iy + 19, ix + 14, iy + 20), radius=1, fill=color)


def render_home(cover, theme, texts=None, pet=None, reminder=True):
    """cover 是 480 x 320 的壁纸图（PIL Image 或 None），theme 是三个主题色。

    pet 是已附加角色的待机首帧（RGBA PIL Image 或 None）；reminder=False 渲染
    voice-empty 的“暂无提醒”状态。
    """
    palette = layout.theme_palette(theme)
    say = dict(layout.PLACEHOLDER)
    if texts:
        say.update({k: v for k, v in texts.items() if k in say and isinstance(v, str)})
    canvas = Image.new("RGB", layout.CANVAS, layout.hex_to_rgb(palette["background"]))
    draw = ImageDraw.Draw(canvas)
    ink = layout.hex_to_rgb(palette["ink"])
    muted = layout.hex_to_rgb(palette["muted"])
    signal = layout.hex_to_rgb(palette["signal"])
    hero_ink = layout.hex_to_rgb(palette["heroInk"])
    paper = layout.hex_to_rgb(palette["paper"])
    line = layout.hex_to_rgb(palette["line"])
    industrial = layout.hex_to_rgb(palette["industrial"])

    # 顶栏
    bx, by, bw, bh, br = layout.BRAND_BAR
    draw.rounded_rectangle((bx, by, bx + bw - 1, by + bh - 1), radius=br, fill=industrial)
    _text(draw, (layout.BRAND_POS[0], layout.BRAND_POS[1]), say["brand"],
          layout.LABEL_FONT_SIZE, ink, bold=True)
    _ghost_text(draw, layout.TOOLBOX_BUTTON, say["toolbox"], layout.CN_FONT_SIZE, signal)
    _ghost_text(draw, layout.PC_BUTTON, say["pc"], layout.CN_FONT_SIZE, signal)
    _ghost_text(draw, layout.DATE_BUTTON, say["date"], layout.CN_FONT_SIZE, muted, align="right")

    # 时钟卡：深色底 + 封面居中铺满裁切 + 45% 不透明度
    tile, origin = _clock_card(cover, palette)
    canvas.paste(tile, origin, tile)
    draw = ImageDraw.Draw(canvas)
    _text(draw, (origin[0] + layout.CAPTION_OFFSET[0], origin[1] + layout.CAPTION_OFFSET[1]),
          say["caption"], layout.CN_FONT_SIZE, layout.hex_to_rgb(palette["heroMuted"]))
    _time(draw, origin, say["time"], palette)
    if pet is not None:
        _draw_pet(canvas, origin, pet)
    else:
        _pet_placeholder(draw, origin, palette)

    # 底部的待办入口，Ghost 按钮叠在时钟卡左下
    _ghost_text(draw, layout.TODO_BUTTON, say["todo"], layout.CN_FONT_SIZE, hero_ink)

    # 提醒卡
    rx, ry, rw, rh, radius = layout.REMINDER_CARD
    draw.rounded_rectangle((rx, ry, rx + rw - 1, ry + rh - 1), radius=radius,
                           fill=paper, outline=line, width=layout.CARD_BORDER)
    _bell(draw, (rx + layout.BELL_OFFSET[0], ry + layout.BELL_OFFSET[1]), signal)
    schedule = say["schedule"] if reminder else say["emptySchedule"]
    title = say["reminder"] if reminder else say["emptyReminder"]
    _text(draw, (rx + layout.SCHEDULE_OFFSET[0], ry + layout.SCHEDULE_OFFSET[1]),
          schedule, layout.CN_FONT_SIZE, signal)
    _text(draw, (rx + layout.REMINDER_TITLE_OFFSET[0], ry + layout.REMINDER_TITLE_OFFSET[1]),
          title, layout.LABEL_FONT_SIZE, ink, bold=True)
    _arrow(draw, rx + layout.ARROW_OFFSET[0], ry + layout.ARROW_OFFSET[1], muted)

    # 专注卡（未开始专注的默认状态）
    fx, fy, fw, fh, radius = layout.FOCUS_CARD
    draw.rounded_rectangle((fx, fy, fx + fw - 1, fy + fh - 1), radius=radius,
                           fill=paper, outline=line, width=layout.CARD_BORDER)
    _clock_icon(draw, fx + layout.FOCUS_ICON[0], fy + layout.FOCUS_ICON[1], signal)
    _text(draw, (fx + layout.DURATION_OFFSET[0], fy + layout.DURATION_OFFSET[1]),
          say["duration"], layout.CN_FONT_SIZE, muted)
    _text(draw, (fx + layout.FOCUS_TITLE_OFFSET[0], fy + layout.FOCUS_TITLE_OFFSET[1]),
          say["focus"], layout.LABEL_FONT_SIZE, ink, bold=True)
    sx, sy, sw, sh = layout.START_BUTTON
    draw.rounded_rectangle((sx, sy, sx + sw - 1, sy + sh - 1), radius=layout.BUTTON_RADIUS,
                           fill=layout.hex_to_rgb(palette["accent"]))
    _text(draw, (sx + sw / 2, sy + sh / 2), say["start"], layout.CN_FONT_SIZE,
          layout.hex_to_rgb(palette["onAccent"]), anchor="mm")

    # 底栏
    draw.rectangle((0, layout.DOCK_TOP, layout.CANVAS[0] - 1, layout.CANVAS[1] - 1), fill=paper)
    labels = say["dock"]
    for index, (dx, dy, dw, dh) in enumerate(layout.DOCK_BUTTONS):
        selected = index == layout.DOCK_SELECTED
        assistant = index == layout.DOCK_ASSISTANT
        if selected or assistant:
            fill = layout.hex_to_rgb(palette["surface"] if selected else palette["accent"])
            draw.rounded_rectangle((dx, dy, dx + dw - 1, dy + dh - 1), radius=layout.BUTTON_RADIUS, fill=fill)
        icon_color = industrial if (selected or assistant) else muted
        _dock_icon(draw, dx, dy, index, icon_color)
        label = labels[index] if isinstance(labels, list) and index < len(labels) else layout.DOCK_LABELS[index]
        color = ink if selected else layout.hex_to_rgb(palette["onAccent"]) if assistant else muted
        center = (dx + layout.DOCK_WIDTH // 2 + layout.DOCK_LABEL_OFFSET, dy + layout.DOCK_BUTTON_HEIGHT // 2)
        _text(draw, center, label,
              layout.LABEL_FONT_SIZE if (selected or assistant) else layout.CN_FONT_SIZE,
              color, bold=(selected or assistant), anchor="mm")
    return canvas


def render_from_file(cover_path, theme, texts=None, pet=None, reminder=True):
    if cover_path is None or not Path(cover_path).is_file():
        return render_home(None, theme, texts, pet=pet, reminder=reminder)
    with Image.open(cover_path) as img:
        return render_home(img.convert("RGB"), theme, texts, pet=pet, reminder=reminder)
