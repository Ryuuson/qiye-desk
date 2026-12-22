"""A03 / A04 / 最小包导出自测，包含公共 check.py 的真实验收。"""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile

from PIL import Image

from modules.resource_center import image_processor as ip
from modules.resource_center import resource_manager as rm

try:
    from . import synthetic
except ImportError:
    import synthetic

CHECK_PY = rm.MODULE_DIR.parent / "contracts" / "check.py"


class ResourceManagerTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.manager = rm.ResourceManager(Path(self.tmp.name))
        self.first = self.manager.add_image("竖图.png", synthetic.png_bytes(synthetic.vertical_photo()))
        self.second = self.manager.add_image("横图.png", synthetic.png_bytes(synthetic.horizontal_photo()))

    def test_first_image_becomes_wallpaper(self):
        self.assertEqual(self.manager.state["wallpaper"], self.first["id"])
        self.assertEqual(self.manager.wallpaper_path(), f"images/{self.first['slug']}.png")

    def test_set_wallpaper_and_reorder(self):
        self.manager.set_wallpaper(self.second["id"])
        self.assertEqual(self.manager.wallpaper_path(), f"images/{self.second['slug']}.png")
        self.manager.reorder([self.second["id"], self.first["id"]])
        self.assertEqual(self.manager.gallery_paths()[0], f"images/{self.second['slug']}.png")

    def test_remove_wallpaper_falls_back_to_first_remaining(self):
        self.manager.set_wallpaper(self.second["id"])
        self.manager.remove_image(self.second["id"])
        self.assertEqual(self.manager.state["wallpaper"], self.first["id"])

    def test_remove_all_then_export_asks_for_images(self):
        self.manager.remove_image(self.first["id"])
        self.manager.remove_image(self.second["id"])
        with self.assertRaises(ip.ResourceError) as ctx:
            self.manager.export()
        self.assertIn("请先添加", str(ctx.exception))

    def test_chinese_filename_gets_safe_slug(self):
        self.assertRegex(self.first["slug"], r"^[a-z0-9_-]{1,48}$")

    def test_theme_background_change_rerenders_transparent_png(self):
        logo = self.manager.add_image("透明.png", synthetic.png_bytes(synthetic.transparent_logo()))
        path = self.manager.processed_dir / f"{logo['slug']}.png"
        with Image.open(path) as img:
            before = img.getpixel((0, 0))
        self.manager.set_theme({"background": "#101820"})
        with Image.open(path) as img:
            after = img.getpixel((0, 0))
        self.assertNotEqual(before, after)
        self.assertEqual(after, (0x10, 0x18, 0x20))

    def test_invalid_theme_message_is_chinese(self):
        with self.assertRaises(ip.ResourceError) as ctx:
            self.manager.set_theme({"accent": "橙色"})
        self.assertIn("#RRGGBB", str(ctx.exception))

    def test_minimal_manifest_fields(self):
        manifest = self.manager.manifest()
        self.assertEqual(manifest["version"], "1.0")
        self.assertIsNone(manifest["pet"])
        self.assertEqual(manifest["toolbox"], {"meals": [], "slips": []})
        self.assertEqual(len(manifest["gallery"]), 2)

    def test_zip_contains_exactly_manifest_and_gallery(self):
        target, manifest = self.manager.export()
        with ZipFile(target) as pack:
            names = sorted(entry.filename for entry in pack.infolist() if not entry.is_dir())
            self.assertEqual(names, sorted(["manifest.json", *manifest["gallery"]]))
            self.assertEqual(json.loads(pack.read("manifest.json").decode("utf-8")), manifest)
            for path in manifest["gallery"]:
                with pack.open(path) as stream, Image.open(stream) as img:
                    self.assertEqual((img.format, img.size, img.mode), ("PNG", (480, 320), "RGB"))

    def test_public_check_py_passes(self):
        """直接跑整合人的验收命令，第一轮必须看到 PASS resource。"""
        target, _ = self.manager.export()
        result = subprocess.run([sys.executable, str(CHECK_PY), "resource", str(target)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("PASS resource", result.stdout)

    def test_missing_image_is_rejected_before_export(self):
        (self.manager.processed_dir / f"{self.first['slug']}.png").unlink()
        with self.assertRaises(ip.ResourceError) as ctx:
            self.manager.export()
        self.assertIn("缺少导出图片", str(ctx.exception))

    def test_reload_keeps_order_theme_and_wallpaper(self):
        self.manager.set_wallpaper(self.second["id"])
        self.manager.set_theme({"accent": "#123456"})
        self.manager.reorder([self.second["id"], self.first["id"]])
        again = rm.ResourceManager(Path(self.tmp.name))
        self.assertEqual(again.state["theme"]["accent"], "#123456")
        self.assertEqual(again.state["wallpaper"], self.second["id"])
        self.assertEqual(again.gallery_paths()[0], f"images/{self.second['slug']}.png")


if __name__ == "__main__":
    unittest.main()
