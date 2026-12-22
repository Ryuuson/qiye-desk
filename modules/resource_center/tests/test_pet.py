"""A06 自测：角色目录校验、BGRA 通道转换、随包导出、无角色流程。"""

import json
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile

from modules.resource_center import image_processor as ip
from modules.resource_center import pet
from modules.resource_center import resource_manager as rm

try:
    from . import synthetic
except ImportError:
    import synthetic

BUILTIN = rm.MODULE_DIR.parent.parent / "firmware" / "assets" / "pet" / "naifrog" / "TF卡资源" / "qiye" / "pet"


class PetDecodeTest(unittest.TestCase):
    def test_bgra_channels_are_swapped_for_preview(self):
        raw = synthetic.pet_frame_bytes(b=10, g=20, r=30, a=255)
        img = pet.decode_frame(raw, 96, 104)
        self.assertEqual(img.mode, "RGBA")
        self.assertEqual(img.size, (96, 104))
        self.assertEqual(img.getpixel((0, 0)), (30, 20, 10, 255))

    def test_wrong_frame_length_rejected(self):
        with self.assertRaises(ip.ResourceError):
            pet.decode_frame(b"\x00" * 100, 96, 104)


class PetAttachTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.manager = rm.ResourceManager(Path(self.tmp.name))
        self.manager.add_image("横图.png", synthetic.png_bytes(synthetic.horizontal_photo()))
        self.pet_src = synthetic.make_pet_dir(Path(self.tmp.name) / "pet_src")

    def test_attach_sets_manifest_pet_and_export_contains_frames(self):
        self.manager.attach_pet_dir(self.pet_src)
        self.assertEqual(self.manager.manifest()["pet"], "qiye/pet")
        zip_path, manifest = self.manager.export()
        with ZipFile(zip_path) as pack:
            names = set(pack.namelist())
            for doc in ("format.json", "LICENSE.txt", "SOURCE.txt"):
                self.assertIn(f"qiye/pet/{doc}", names)
            for state in synthetic.PET_STATES:
                for i in range(2):
                    name = f"qiye/pet/{state}/{i:02d}.rgba"
                    self.assertIn(name, names)
                    self.assertEqual(len(pack.read(name)), 39936)
            # 导出字节与源一致（原样保留）
            self.assertEqual(pack.read("qiye/pet/idle/00.rgba"),
                             (self.pet_src / "idle" / "00.rgba").read_bytes())

    def test_export_with_pet_passes_public_check(self):
        import subprocess, sys
        self.manager.attach_pet_dir(self.pet_src)
        zip_path, _ = self.manager.export()
        check = rm.MODULE_DIR.parent / "contracts" / "check.py"
        result = subprocess.run([sys.executable, str(check), "resource", str(zip_path)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("PASS resource", result.stdout)

    def test_detach_returns_to_null_pet(self):
        self.manager.attach_pet_dir(self.pet_src)
        self.manager.detach_pet()
        self.assertIsNone(self.manager.manifest()["pet"])
        zip_path, _ = self.manager.export()
        with ZipFile(zip_path) as pack:
            self.assertFalse(any(n.startswith("qiye/pet/") for n in pack.namelist()))

    def test_source_dir_is_not_modified(self):
        before = {p.relative_to(self.pet_src): p.read_bytes()
                  for p in self.pet_src.rglob("*") if p.is_file()}
        self.manager.attach_pet_dir(self.pet_src)
        after = {p.relative_to(self.pet_src): p.read_bytes()
                 for p in self.pet_src.rglob("*") if p.is_file()}
        self.assertEqual(before, after)

    def test_invalid_pet_dir_rejected_and_state_unchanged(self):
        bad = Path(self.tmp.name) / "bad_pet"
        synthetic.make_pet_dir(bad)
        (bad / "idle" / "00.rgba").unlink()          # 首帧缺失 → 编号不连续
        with self.assertRaises(ip.ResourceError):
            self.manager.attach_pet_dir(bad)
        self.assertIsNone(self.manager.state["pet"])

    def test_wrong_format_constant_rejected(self):
        bad = Path(self.tmp.name) / "bad_fmt"
        synthetic.make_pet_dir(bad)
        fmt = json.loads((bad / "format.json").read_text(encoding="utf-8"))
        fmt["bytesPerFrame"] = 100
        (bad / "format.json").write_text(json.dumps(fmt), encoding="utf-8")
        with self.assertRaises(ip.ResourceError):
            self.manager.attach_pet_dir(bad)

    @unittest.skipUnless(BUILTIN.is_dir(), "仓库未带奶蛙素材")
    def test_builtin_naifrog_attaches(self):
        self.manager.attach_pet_builtin()
        info = self.manager.state["pet"]
        self.assertEqual(info["counts"]["idle"], 16)
        zip_path, _ = self.manager.export()
        with ZipFile(zip_path) as pack:
            self.assertIn("qiye/pet/idle/15.rgba", pack.namelist())


if __name__ == "__main__":
    unittest.main()
