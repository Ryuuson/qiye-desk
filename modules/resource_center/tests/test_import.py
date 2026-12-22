"""A08 自测：ZIP 重新导入、往返一致、无效包保留旧工作副本。"""

import io
import json
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile

from modules.resource_center import image_processor as ip
from modules.resource_center import resource_manager as rm

try:
    from . import synthetic
except ImportError:
    import synthetic


class ImportTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.manager = rm.ResourceManager(Path(self.tmp.name))
        self.first = self.manager.add_image("竖图.png", synthetic.png_bytes(synthetic.vertical_photo()))
        self.second = self.manager.add_image("横图.png", synthetic.png_bytes(synthetic.horizontal_photo()))
        self.manager.set_wallpaper(self.second["id"])
        self.manager.set_theme({"accent": "#C2410C", "background": "#101820"})
        self.manager.set_name("往返测试")
        self.zip_path, self.manifest = self.manager.export()

    def fresh(self):
        sub = tempfile.TemporaryDirectory(dir=self.tmp.name)
        self.addCleanup(sub.cleanup)
        return rm.ResourceManager(Path(sub.name))

    def test_roundtrip_preserves_order_wallpaper_theme_name(self):
        target = self.fresh()
        target.import_zip(self.zip_path.read_bytes())
        self.assertEqual(target.state["name"], "往返测试")
        self.assertEqual(target.state["theme"], self.manager.state["theme"])
        self.assertEqual(target.gallery_paths(), self.manager.gallery_paths())
        self.assertEqual(target.wallpaper_path(), self.manager.wallpaper_path())

    def test_reexport_after_import_is_identical(self):
        target = self.fresh()
        target.import_zip(self.zip_path.read_bytes())
        again_path, again_manifest = target.export()
        self.assertEqual(again_manifest, self.manifest)
        with ZipFile(self.zip_path) as a, ZipFile(again_path) as b:
            for name in a.namelist():
                self.assertEqual(a.read(name), b.read(name), name)

    def test_imported_images_can_be_recropped_and_reexported(self):
        target = self.fresh()
        target.import_zip(self.zip_path.read_bytes())
        item = target.state["images"][0]
        self.assertEqual((item["width"], item["height"]), (480, 320))
        target.set_crop(item["id"], {"x": 0, "y": 0, "w": 240})
        _, manifest = target.export()
        self.assertEqual(manifest["gallery"][0], f"images/{item['slug']}.png")

    def test_import_keeps_toolbox_and_pet(self):
        self.manager.set_toolbox("meals", ["食堂", "外卖"])
        self.manager.set_toolbox("slips", ["今日宜专注"])
        pet_src = synthetic.make_pet_dir(Path(self.tmp.name) / "pet_src")
        self.manager.attach_pet_dir(pet_src)
        zip_path, manifest = self.manager.export()
        target = self.fresh()
        target.import_zip(zip_path.read_bytes())
        self.assertEqual(target.state["toolbox"], {"meals": ["食堂", "外卖"], "slips": ["今日宜专注"]})
        self.assertIsNotNone(target.state["pet"])
        _, again = target.export()
        self.assertEqual(again["pet"], "qiye/pet")

    def _assert_import_rejected_keeping_state(self, bad_bytes):
        before = json.dumps(self.manager.payload(), ensure_ascii=False, sort_keys=True)
        with self.assertRaises(ip.ResourceError):
            self.manager.import_zip(bad_bytes)
        after = json.dumps(self.manager.payload(), ensure_ascii=False, sort_keys=True)
        self.assertEqual(before, after, "无效包不应改动工作副本")

    def test_missing_image_rejected(self):
        buf = io.BytesIO()
        with ZipFile(self.zip_path) as good, ZipFile(buf, "w") as bad:
            for name in good.namelist()[:-1]:
                bad.writestr(name, good.read(name))
        self._assert_import_rejected_keeping_state(buf.getvalue())

    def test_undeclared_file_rejected(self):
        buf = io.BytesIO()
        with ZipFile(self.zip_path) as good, ZipFile(buf, "w") as bad:
            for name in good.namelist():
                bad.writestr(name, good.read(name))
            bad.writestr("images/extra.png", good.read(good.namelist()[1]))
        self._assert_import_rejected_keeping_state(buf.getvalue())

    def test_duplicate_name_rejected(self):
        import warnings
        buf = io.BytesIO()
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)   # 故意构造重复名，忽略 zipfile 提示
            with ZipFile(self.zip_path) as good, ZipFile(buf, "w") as bad:
                for name in good.namelist():
                    bad.writestr(name, good.read(name))
                bad.writestr(good.namelist()[1], good.read(good.namelist()[1]))
        self._assert_import_rejected_keeping_state(buf.getvalue())

    def test_traversal_path_rejected(self):
        buf = io.BytesIO()
        with ZipFile(buf, "w") as bad:
            bad.writestr("manifest.json", json.dumps(self.manifest))
            bad.writestr("../evil.png", b"x")
        self._assert_import_rejected_keeping_state(buf.getvalue())

    def test_wrong_image_size_rejected(self):
        from PIL import Image
        small = io.BytesIO()
        Image.new("RGB", (100, 100), (1, 2, 3)).save(small, format="PNG")
        buf = io.BytesIO()
        with ZipFile(self.zip_path) as good, ZipFile(buf, "w") as bad:
            bad.writestr("manifest.json", good.read("manifest.json"))
            bad.writestr(good.namelist()[1], small.getvalue())
            bad.writestr(good.namelist()[2], good.read(good.namelist()[2]))
        self._assert_import_rejected_keeping_state(buf.getvalue())

    def test_not_a_zip_rejected(self):
        self._assert_import_rejected_keeping_state(b"this is not a zip")

    def test_bad_manifest_schema_rejected(self):
        buf = io.BytesIO()
        bad_manifest = dict(self.manifest, version="2.0")
        with ZipFile(buf, "w") as bad:
            bad.writestr("manifest.json", json.dumps(bad_manifest))
        self._assert_import_rejected_keeping_state(buf.getvalue())


if __name__ == "__main__":
    unittest.main()
