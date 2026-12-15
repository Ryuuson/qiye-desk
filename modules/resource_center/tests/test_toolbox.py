"""A07 自测：餐饮与签文的编辑、排序、去重、长度校验与导出。"""

import tempfile
import unittest
from pathlib import Path

from modules.resource_center import image_processor as ip
from modules.resource_center import resource_manager as rm

try:
    from . import synthetic
except ImportError:
    import synthetic


class ToolboxTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.manager = rm.ResourceManager(Path(self.tmp.name))
        self.manager.add_image("横图.png", synthetic.png_bytes(synthetic.horizontal_photo()))

    def test_default_toolbox_is_empty(self):
        self.assertEqual(self.manager.state["toolbox"], {"meals": [], "slips": []})
        self.assertEqual(self.manager.manifest()["toolbox"], {"meals": [], "slips": []})

    def test_set_toolbox_strips_and_dedupes_preserving_order(self):
        self.manager.set_toolbox("meals", [" 食堂 ", "外卖", "食堂", "面馆"])
        self.assertEqual(self.manager.state["toolbox"]["meals"], ["食堂", "外卖", "面馆"])

    def test_reorder_by_sending_full_list(self):
        self.manager.set_toolbox("slips", ["甲", "乙", "丙"])
        self.manager.set_toolbox("slips", ["丙", "甲", "乙"])
        self.assertEqual(self.manager.state["toolbox"]["slips"], ["丙", "甲", "乙"])

    def test_empty_list_means_device_default(self):
        self.manager.set_toolbox("meals", ["食堂"])
        self.manager.set_toolbox("meals", [])
        self.assertEqual(self.manager.manifest()["toolbox"]["meals"], [])

    def test_overlong_item_rejected(self):
        with self.assertRaises(ip.ResourceError):
            self.manager.set_toolbox("meals", ["字" * 33])

    def test_blank_item_rejected(self):
        with self.assertRaises(ip.ResourceError):
            self.manager.set_toolbox("slips", ["   "])

    def test_unknown_kind_rejected(self):
        with self.assertRaises(ip.ResourceError):
            self.manager.set_toolbox("drinks", ["可乐"])

    def test_export_contains_toolbox_and_passes_check(self):
        import subprocess, sys
        from zipfile import ZipFile
        import json
        self.manager.set_toolbox("meals", ["食堂", "外卖"])
        self.manager.set_toolbox("slips", ["今日宜专注"])
        zip_path, manifest = self.manager.export()
        self.assertEqual(manifest["toolbox"], {"meals": ["食堂", "外卖"], "slips": ["今日宜专注"]})
        check = rm.MODULE_DIR.parent / "contracts" / "check.py"
        result = subprocess.run([sys.executable, str(check), "resource", str(zip_path)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
