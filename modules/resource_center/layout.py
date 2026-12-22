"""首页预览的唯一坐标来源。

数值取自 modules/resource_center/INTERFACE.md 的 A05 预览坐标表，
并与 firmware/QiyeHome/ExperimentUI.h::homePage()、AlbumView.h::clockBackground()
和统一底栏的实际绘制参数对齐。服务端 Pillow 预览与浏览器 CSS 预览共用这一份常量，
避免两处各写一套坐标导致预览和实机不一致。

坐标一律以 480 x 320 画布左上角为原点，单位像素。
卡片内部元素用相对卡片的偏移，和固件里 text(card, ...) 的写法一致。
"""

CANVAS = (480, 320)

# 顶栏：IndustrialOrange 竖条 + QIYE 字标 + 工具箱 / 电脑状态 / 日期
BRAND_BAR = (17, 17, 6, 23, 3)          # x, y, w, h, 圆角
BRAND_POS = (31, 15, 65)                # QIYE 标签，qiye_label 20 px
TOOLBOX_BUTTON = (98, 7, 92, 44)        # Ghost，透明底，文字用 signal
PC_BUTTON = (194, 7, 110, 44)           # Ghost；仅在电脑在线且上报状态时显示
DATE_BUTTON = (308, 7, 156, 44)         # Ghost，右对齐，文字用 muted

# 三张卡片：左上角 x, y, 宽, 高, 圆角
CLOCK_CARD = (16, 58, 204, 188, 20)
REMINDER_CARD = (232, 58, 232, 88, 18)
FOCUS_CARD = (232, 158, 232, 88, 18)
CARD_BORDER = 1                          # 提醒卡、专注卡 1 px line 描边

# 封面在时钟卡内的二次裁切。固件 lv_image_set_scale(cover, 152)，
# LVGL 以 256 为 1:1，因此缩放系数 152/256；不透明度 lv_obj_set_style_image_opa(cover, 115)。
COVER_SCALE = 152 / 256
COVER_OPACITY = 115 / 255

# 角色占位：固件 lv_obj_set_pos(companion, 115, 93) + lv_image_set_scale(companion, 190)
PET_OFFSET = (115, 93)
PET_SCALE = 190 / 256
PET_FRAME = (96, 104)

# 时钟卡内文字（ExperimentUI.h: caption 14,16；time 14,48；watch 字号 58 / 行盒 44）
CAPTION_OFFSET = (14, 16)
TIME_OFFSET = (14, 48)
TIME_FONT_SIZE = 58
TIME_LINE_HEIGHT = 44
TIME_LETTER_SPACE = -2
TIME_DIGIT_ADVANCE = 32                  # 数字等宽步进；冒号在 14 + 2*(32-2) = 74
TIME_COLON_X = 14 + 2 * (TIME_DIGIT_ADVANCE + TIME_LETTER_SPACE)

CN_FONT_SIZE = 18                        # qiye_cn 18 px
LABEL_FONT_SIZE = 20                     # qiye_label 20 px：QIYE、卡片标题、选中底栏/助手
META_FONT_SIZE = 14                      # qiye_meta 14 px

# 时钟卡固定深色底；主题只覆盖首页背景、前景和强调色，hero 不随主题变化。
HERO = "#242422"
HERO_INK = "#FFFFFF"
HERO_MUTED = "#CDCDCD"
HERO_RING = "#343434"

# 固件固定强调色：顶栏竖条 / 冒号 / 底栏图标 / 助手图标
INDUSTRIAL_ORANGE = "#E85D04"
COLON_ORANGE = "#FF8745"

# 提醒卡内部
BELL_OFFSET = (14, 17)
SCHEDULE_OFFSET = (40, 14)
REMINDER_TITLE_OFFSET = (14, 45)
ARROW_OFFSET = (205, 37)

# 专注卡内部（未开始专注的默认状态）
FOCUS_ICON = (14, 16, 17)                # 时钟环 x, y, 直径
DURATION_OFFSET = (36, 14)
FOCUS_TITLE_OFFSET = (14, 44)
START_BUTTON = (374, 180, 78, 44)

# 底部待办入口（Ghost，白色文字，压在时钟卡左下）
TODO_BUTTON = (24, 188, 105, 44)
BUTTON_RADIUS = 16                       # Primary / SelectedTab 圆角

# 底栏：四等分按钮 + 20 px 线性图标
DOCK_TOP = 262
DOCK_HEIGHT = 58
DOCK_Y = 268
DOCK_BUTTON_HEIGHT = 46
DOCK_X0 = 10
DOCK_STEP = 116
DOCK_WIDTH = 112
DOCK_LABELS = ("桌面", "任务", "工作台", "助手")
DOCK_ICON_X = (21, 21, 14, 21)
DOCK_ICON_Y = 13
DOCK_LABEL_OFFSET = 12                   # lv_obj_align(label, CENTER, 12, 0)
DOCK_LABEL_WIDTH = 66
DOCK_SELECTED = 0
DOCK_ASSISTANT = 3
DOCK_BUTTONS = tuple((DOCK_X0 + i * DOCK_STEP, DOCK_Y, DOCK_WIDTH, DOCK_BUTTON_HEIGHT) for i in range(4))

# 主题派生色：固件 render() 里 lv_color_mix(ink, bg, weight)，
# weight 越大越偏向前景色 ink。
MUTED_WEIGHT = 184
SURFACE_WEIGHT = 35
LINE_WEIGHT = 54
PAPER_DARK_WEIGHT = 16
PAPER_BRIGHTNESS_LIMIT = 135

# 占位文案，仅用于预览，不写入清单，也不烘焙进导出的 PNG
PLACEHOLDER = {
    "brand": "QIYE",
    "toolbox": "工具箱",
    "pc": "",                            # 电脑在线状态；留空时和离线渲染一致，不显示
    "date": "12 月 13 日 · 周日",
    "caption": "北京时间",
    "time": "14:20",
    "todo": "待办 3 项",
    "schedule": "10 分钟后",
    "reminder": "提交实验报告",
    "emptySchedule": "暂无提醒",
    "emptyReminder": "添加定时任务",
    "duration": "25 分钟",
    "focus": "整理设计草图",
    "start": "开始",
    "dock": list(DOCK_LABELS),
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
        "ring": HERO_RING,
        "industrial": INDUSTRIAL_ORANGE,
        "colon": COLON_ORANGE,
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
        "brandBar": list(BRAND_BAR),
        "brandPos": list(BRAND_POS),
        "toolboxButton": list(TOOLBOX_BUTTON),
        "pcButton": list(PC_BUTTON),
        "dateButton": list(DATE_BUTTON),
        "clockCard": list(CLOCK_CARD),
        "reminderCard": list(REMINDER_CARD),
        "focusCard": list(FOCUS_CARD),
        "cardBorder": CARD_BORDER,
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
        "timeDigitAdvance": TIME_DIGIT_ADVANCE,
        "timeColonX": TIME_COLON_X,
        "cnFontSize": CN_FONT_SIZE,
        "labelFontSize": LABEL_FONT_SIZE,
        "metaFontSize": META_FONT_SIZE,
        "bellOffset": list(BELL_OFFSET),
        "scheduleOffset": list(SCHEDULE_OFFSET),
        "reminderTitleOffset": list(REMINDER_TITLE_OFFSET),
        "arrowOffset": list(ARROW_OFFSET),
        "focusIcon": list(FOCUS_ICON),
        "durationOffset": list(DURATION_OFFSET),
        "focusTitleOffset": list(FOCUS_TITLE_OFFSET),
        "startButton": list(START_BUTTON),
        "todoButton": list(TODO_BUTTON),
        "buttonRadius": BUTTON_RADIUS,
        "dockTop": DOCK_TOP,
        "dockHeight": DOCK_HEIGHT,
        "dockY": DOCK_Y,
        "dockButtonHeight": DOCK_BUTTON_HEIGHT,
        "dockButtons": [list(rect) for rect in DOCK_BUTTONS],
        "dockLabels": list(DOCK_LABELS),
        "dockIconX": list(DOCK_ICON_X),
        "dockIconY": DOCK_ICON_Y,
        "dockLabelOffset": DOCK_LABEL_OFFSET,
        "dockLabelWidth": DOCK_LABEL_WIDTH,
        "dockSelected": DOCK_SELECTED,
        "dockAssistant": DOCK_ASSISTANT,
        "placeholder": dict(PLACEHOLDER),
    }
