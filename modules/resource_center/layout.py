"""首页预览的唯一坐标来源。

数值取自 modules/resource_center/INTERFACE.md 的 A05 预览坐标表，
并与 firmware/QiyeHome/ExperimentUI.h::homePage()、AlbumView.h::clockBackground()
的实际绘制参数对齐。服务端 Pillow 预览与浏览器 CSS 预览共用这一份常量，
避免两处各写一套坐标导致预览和实机不一致。

坐标一律以 480 x 320 画布左上角为原点，单位像素。
卡片内部元素用相对卡片的偏移，和固件里 text(card, ...) 的写法一致。
"""

CANVAS = (480, 320)

# 三张卡片：左上角 x, y, 宽, 高, 圆角
CLOCK_CARD = (16, 58, 204, 188, 16)
REMINDER_CARD = (232, 58, 232, 88, 16)
FOCUS_CARD = (232, 158, 232, 88, 16)

# 封面在时钟卡内的二次裁切。固件 lv_image_set_scale(cover, 152)，
# LVGL 以 256 为 1:1，因此缩放系数 152/256；不透明度 lv_obj_set_style_image_opa(cover, 115)。
COVER_SCALE = 152 / 256
COVER_OPACITY = 115 / 255

# 角色占位：固件 lv_obj_set_pos(companion, 115, 93) + lv_image_set_scale(companion, 190)
PET_OFFSET = (115, 93)
PET_SCALE = 190 / 256
PET_FRAME = (96, 104)

# 时钟卡内文字
CAPTION_OFFSET = (14, 16)
TIME_OFFSET = (14, 50)
TIME_FONT_SIZE = 54          # firmware/QiyeHome/qiye_digits.c: Size 54 px
TIME_LINE_HEIGHT = 41        # 同上文件 .line_height = 41：数字子集字体的行盒比字号矮
TIME_LETTER_SPACE = -2       # lv_obj_set_style_text_letter_space(timeText, -2)
CN_FONT_SIZE = 18            # firmware/QiyeHome/qiye_cn.c: Size 18 px

# 时钟卡固定深色底，不随主题 background 变化（固件 hero 常量）
HERO = "#181818"
HERO_INK = "#FFFFFF"
HERO_MUTED = "#CDCDCD"

# 顶栏与底部按钮（画布绝对坐标）
TITLE_POS = (16, 14)
TOOLBOX_BUTTON = (98, 7, 92, 44)
PC_BUTTON = (194, 7, 110, 44)
DATE_BUTTON = (308, 7, 156, 44)
TODO_BUTTON = (24, 188, 105, 44)
BUTTON_RADIUS = 12

# 提醒卡内部
BELL_OFFSET = (14, 17)
SCHEDULE_OFFSET = (40, 14)
REMINDER_TITLE_OFFSET = (14, 48)
ARROW_OFFSET = (205, 37)

# 专注卡内部；开始按钮在固件里用画布绝对坐标 button(..., 374, 180, 78, 44)
DURATION_OFFSET = (14, 16)
FOCUS_TITLE_OFFSET = (14, 47)
START_BUTTON = (374, 180, 78, 44)

# 主题派生色：固件 render() 里 lv_color_mix(ink, bg, weight)，
# weight 越大越偏向前景色 ink。
MUTED_WEIGHT = 184
SURFACE_WEIGHT = 35
LINE_WEIGHT = 54
PAPER_DARK_WEIGHT = 16
PAPER_BRIGHTNESS_LIMIT = 135

# 占位文案，仅用于预览，不写入清单，也不烘焙进导出的 PNG
PLACEHOLDER = {
    "title": "桌面",
    "toolbox": "工具箱",
    "pc": "等你确认",
    "date": "12 月 15 日 · 周二",
    "caption": "北京时间",
    "time": "14:25",
    "todo": "待办 3 项",
    "schedule": "12/15 17:30",
    "reminder": "提交实验报告",
    "duration": "25 分钟",
    "focus": "整理设计草图",
    "start": "开始",
    "pet": "角色",
}


def hex_to_rgb(value):
    """#RRGGBB -> (r, g, b)。调用方保证格式已校验。"""
    value = value.lstrip("#")
    return tuple(int(value[i:i + 2], 16) for i in (0, 2, 4))


def rgb_to_hex(rgb):
    return "#{:02X}{:02X}{:02X}".format(*(max(0, min(255, int(c))) for c in rgb))


def mix(ink, bg, weight):
    """对齐 lv_color_mix(c1=ink, c2=bg, weight)：ink * weight + bg * (255 - weight)。"""
    ink_rgb, bg_rgb = hex_to_rgb(ink), hex_to_rgb(bg)
    return rgb_to_hex(tuple(
        (a * weight + b * (255 - weight) + 127) // 255
        for a, b in zip(ink_rgb, bg_rgb)
    ))


def brightness(value):
    """对齐 lv_color_brightness：(r * 77 + g * 151 + b * 28) >> 8。"""
    r, g, b = hex_to_rgb(value)
    return (r * 77 + g * 151 + b * 28) >> 8


def theme_palette(theme):
    """由三个主题色推出预览需要的全部颜色，规则与固件 render() 一致。"""
    bg = theme["background"]
    ink = theme["foreground"]
    return {
        "background": bg,
        "ink": ink,
        "signal": theme["accent"],
        "muted": mix(ink, bg, MUTED_WEIGHT),
        "surface": mix(ink, bg, SURFACE_WEIGHT),
        "line": mix(ink, bg, LINE_WEIGHT),
        "paper": mix(ink, bg, PAPER_DARK_WEIGHT) if brightness(bg) < PAPER_BRIGHTNESS_LIMIT else "#FFFFFF",
        "hero": HERO,
        "heroInk": HERO_INK,
        "heroMuted": HERO_MUTED,
        "accent": ink,
        "onAccent": bg,
    }


def cover_rect(source_size, card_size):
    """封面在时钟卡内的等比铺满 + 居中裁切。

    返回 (缩放后宽高, 裁切左上角)。优先采用固件的固定缩放系数 152/256；
    只有该系数不足以铺满卡片时才退回标准的 cover 比例，保证任何情况下都不留黑边。
    """
    sw, sh = source_size
    cw, ch = card_size
    scale = max(COVER_SCALE, cw / sw, ch / sh)
    width, height = max(cw, round(sw * scale)), max(ch, round(sh * scale))
    return (width, height), ((width - cw) // 2, (height - ch) // 2)


def as_dict():
    """交给前端的坐标表，前端不再另写一份数字。"""
    return {
        "canvas": list(CANVAS),
        "clockCard": list(CLOCK_CARD),
        "reminderCard": list(REMINDER_CARD),
        "focusCard": list(FOCUS_CARD),
        "coverScale": COVER_SCALE,
        "coverOpacity": COVER_OPACITY,
        "petOffset": list(PET_OFFSET),
        "petScale": PET_SCALE,
        "petFrame": list(PET_FRAME),
        "captionOffset": list(CAPTION_OFFSET),
        "timeOffset": list(TIME_OFFSET),
        "timeFontSize": TIME_FONT_SIZE,
        "timeLineHeight": TIME_LINE_HEIGHT,
        "timeLetterSpace": TIME_LETTER_SPACE,
        "cnFontSize": CN_FONT_SIZE,
        "titlePos": list(TITLE_POS),
        "toolboxButton": list(TOOLBOX_BUTTON),
        "pcButton": list(PC_BUTTON),
        "dateButton": list(DATE_BUTTON),
        "todoButton": list(TODO_BUTTON),
        "buttonRadius": BUTTON_RADIUS,
        "bellOffset": list(BELL_OFFSET),
        "scheduleOffset": list(SCHEDULE_OFFSET),
        "reminderTitleOffset": list(REMINDER_TITLE_OFFSET),
        "arrowOffset": list(ARROW_OFFSET),
        "durationOffset": list(DURATION_OFFSET),
        "focusTitleOffset": list(FOCUS_TITLE_OFFSET),
        "startButton": list(START_BUTTON),
        "placeholder": dict(PLACEHOLDER),
    }
