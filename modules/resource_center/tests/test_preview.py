"""A05 自测：预览尺寸、时钟卡二次裁切、主题派生色规则。"""

import unittest

from PIL import Image

from modules.resource_center import layout, preview

try:
    from . import synthetic
except ImportError:
    import synthetic

THEME = {"background": "#F6F4F0", "foreground": "#242424", "accent": "#E86C28"}


class PreviewTest(unittest.TestCase):
    def test_canvas_is_480x320_rgb(self):
        img = preview.render_home(synthetic.horizontal_photo().resize((480, 320)), THEME)
        self.assertEqual(img.size, (480, 320))
        self.assertEqual(img.mode, "RGB")

    def test_render_without_cover_still_works(self):
        img = preview.render_home(None, THEME)
        self.assertEqual(img.size, (480, 320))

    def test_cover_fills_clock_card_without_stretch(self):
        card = layout.CLOCK_CARD[2:4]
        (w, h), (ox, oy) = layout.cover_rect((480, 320), card)
        self.assertGreaterEqual(w, card[0])
        self.assertGreaterEqual(h, card[1])
        self.assertAlmostEqual(w / h, 480 / 320, places=2)   # 等比，不拉伸
        self.assertEqual((ox, oy), ((w - card[0]) // 2, (h - card[1]) // 2))

    def test_device_scale_matches_firmware_constant(self):
        self.assertAlmostEqual(layout.COVER_SCALE, 152 / 256, places=6)
        self.assertAlmostEqual(layout.COVER_OPACITY, 115 / 255, places=6)

    def test_palette_follows_firmware_rules(self):
        palette = layout.theme_palette(THEME)
        self.assertEqual(palette["paper"], "#FFFFFF")        # 亮背景 → 白卡
        self.assertEqual(palette["hero"], "#242422")         # 时钟卡固定深色
        self.assertEqual(palette["signal"], "#E86C28")
        self.assertEqual(palette["industrial"], "#E85D04")
        self.assertEqual(palette["colon"], "#FF8745")
        dark = layout.theme_palette({"background": "#101010", "foreground": "#F5F5F5", "accent": "#FFB389"})
        self.assertNotEqual(dark["paper"], "#FFFFFF")        # 暗背景 → 混合色卡

    def test_mix_and_brightness_match_lvgl(self):
        self.assertEqual(layout.mix("#000000", "#FFFFFF", 255), "#000000")
        self.assertEqual(layout.mix("#000000", "#FFFFFF", 0), "#FFFFFF")
        self.assertEqual(layout.brightness("#FFFFFF"), 255)
        self.assertEqual(layout.brightness("#000000"), 0)

    def test_time_does_not_collide_with_pet_placeholder(self):
        """数字行盒按固件 line_height=44 定位，不能压到 (115,93) 的角色占位。"""
        img = preview.render_home(None, THEME)
        card = img.crop((layout.CLOCK_CARD[0], layout.CLOCK_CARD[1],
                         layout.CLOCK_CARD[0] + layout.CLOCK_CARD[2],
                         layout.CLOCK_CARD[1] + layout.CLOCK_CARD[3]))
        # 待办按钮文字也是白色，位于 y=130 以下；这里只看时间与角色占位所在的区域。
        white = [(x, y) for y in range(0, 120) for x in range(card.width)
                 if card.getpixel((x, y)) == (255, 255, 255)]
        self.assertTrue(white)
        bottom = max(y for _, y in white)
        self.assertLess(bottom, layout.PET_OFFSET[1])
        self.assertGreaterEqual(min(x for x, _ in white), layout.TIME_OFFSET[0])

    def test_placeholder_text_is_not_hardcoded_elsewhere(self):
        self.assertEqual(layout.PLACEHOLDER["caption"], "北京时间")
        self.assertEqual(layout.CLOCK_CARD[:4], (16, 58, 204, 188))
        self.assertEqual(layout.CLOCK_CARD[4], 20)
        self.assertEqual(layout.REMINDER_CARD[:4], (232, 58, 232, 88))
        self.assertEqual(layout.REMINDER_CARD[4], 18)
        self.assertEqual(layout.FOCUS_CARD[:4], (232, 158, 232, 88))
        self.assertEqual(layout.FOCUS_CARD[4], 18)
        self.assertEqual(layout.PLACEHOLDER["brand"], "QIYE")
        self.assertEqual(layout.PLACEHOLDER["dock"], ["桌面", "任务", "工作台", "助手"])
        self.assertEqual(len(layout.DOCK_BUTTONS), 4)

    def test_attached_pet_is_drawn_in_clock_card(self):
        """已添加角色时，时钟卡用待机首帧覆盖占位轮廓。"""
        pet = Image.new("RGBA", layout.PET_FRAME, (232, 108, 40, 255))
        img = preview.render_home(None, THEME, pet=pet)
        px = img.getpixel((layout.CLOCK_CARD[0] + layout.PET_OFFSET[0] + 35,
                           layout.CLOCK_CARD[1] + layout.PET_OFFSET[1] + 38))
        self.assertEqual(px, (232, 108, 40))

    def test_empty_reminder_state_matches_voice_empty(self):
        """无提醒时渲染“暂无提醒 / 添加定时任务”，和 voice-empty 对齐。"""
        img = preview.render_home(None, THEME, reminder=False)
        self.assertEqual(img.size, (480, 320))
        self.assertNotEqual(img.tobytes(), preview.render_home(None, THEME, reminder=True).tobytes())


if __name__ == "__main__":
    unittest.main()
