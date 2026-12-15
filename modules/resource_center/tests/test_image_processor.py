"""A02 自测：EXIF 方向、3∶2 裁剪、480 x 320 RGB、透明填色、中文报错。"""

import unittest

from PIL import Image

from modules.resource_center import image_processor as ip

try:
    from . import synthetic
except ImportError:
    import synthetic


class ImageProcessorTest(unittest.TestCase):
    def test_exif_orientation_is_applied(self):
        raw = synthetic.exif_jpeg(orientation=6, size=(400, 800))
        with ip.open_source(raw) as img:
            self.assertEqual(img.size, (800, 400))   # 存储 400x800，显示方向应为 800x400

    def test_default_crop_is_centered_3_2(self):
        crop = ip.default_crop((900, 1600))
        self.assertEqual(crop, {"x": 0, "y": 500, "w": 900, "h": 600})
        self.assertAlmostEqual(crop["w"] / crop["h"], 1.5, places=3)
        wide = ip.default_crop((1600, 900))
        self.assertEqual(wide, {"x": 125, "y": 0, "w": 1350, "h": 900})

    def test_clamp_crop_keeps_ratio_and_stays_inside(self):
        crop = ip.clamp_crop({"x": -80, "y": 99999, "w": 99999}, (900, 1600))
        self.assertLessEqual(crop["x"] + crop["w"], 900)
        self.assertLessEqual(crop["y"] + crop["h"], 1600)
        self.assertGreaterEqual(crop["x"], 0)
        self.assertAlmostEqual(crop["w"] / crop["h"], 1.5, places=2)

    def test_render_is_480x320_rgb(self):
        source = synthetic.vertical_photo()
        out = ip.render_wallpaper(source, ip.default_crop(source.size), "#F6F4F0")
        self.assertEqual(out.size, (480, 320))
        self.assertEqual(out.mode, "RGB")

    def test_transparent_area_uses_theme_background(self):
        logo = synthetic.transparent_logo()
        out = ip.render_wallpaper(logo, ip.default_crop(logo.size), "#123456")
        self.assertEqual(out.getpixel((0, 0)), (0x12, 0x34, 0x56))
        other = ip.render_wallpaper(logo, ip.default_crop(logo.size), "#F6F4F0")
        self.assertEqual(other.getpixel((0, 0)), (0xF6, 0xF4, 0xF0))

    def test_wallpaper_has_no_overlay(self):
        """导出图必须等于纯裁剪缩放结果，不能烘焙遮罩或文字。"""
        source = synthetic.horizontal_photo()
        crop = ip.default_crop(source.size)
        pure = source.crop(ip.crop_box(crop)).resize((480, 320), Image.LANCZOS).convert("RGB")
        out = ip.render_wallpaper(source, crop, "#F6F4F0")
        self.assertEqual(out.tobytes(), pure.tobytes())

    def test_unsupported_format_message_is_chinese(self):
        with self.assertRaises(ip.ResourceError) as ctx:
            ip.open_source(synthetic.gif_bytes())
        self.assertIn("只支持 PNG 或 JPEG", str(ctx.exception))

    def test_broken_file_message_is_chinese(self):
        with self.assertRaises(ip.ResourceError) as ctx:
            ip.open_source(b"\x89PNG\r\n\x1a\nnot-a-real-png")
        self.assertTrue(any(word in str(ctx.exception) for word in ("损坏", "无法识别")))

    def test_tiny_image_message_is_chinese(self):
        from io import BytesIO
        buffer = BytesIO()
        Image.new("RGB", (4, 3), (10, 20, 30)).save(buffer, format="PNG")
        with self.assertRaises(ip.ResourceError) as ctx:
            ip.open_source(buffer.getvalue())
        self.assertIn("尺寸太小", str(ctx.exception))


if __name__ == "__main__":
    unittest.main()
