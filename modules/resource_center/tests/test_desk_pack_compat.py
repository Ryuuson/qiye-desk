"""适配性自测：用整合端已有的 firmware/desk_pack.py 消费本模块导出的 ZIP。

验证链：资源中心 ZIP → desk_pack.build() → desk.qyp（板端 DeskPack.h 的格式）
- 头部 32 字节：QYP1 + count/cover/meals/slips + 三个主题色
- 体积公式与 DeskPack.h::valid() 一致：32 + (meals+slips)*129 + count*307200
- RGB565 解码回读，与导出 PNG 逐像素比对（允许 565 量化误差）

整合端工具缺失时跳过，不影响第一轮基本自测。
"""

import importlib.util
import struct
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile

from PIL import Image

from modules.resource_center import resource_manager as rm

try:
    from . import synthetic
except ImportError:
    import synthetic

DESK_PACK = rm.MODULE_DIR.parent.parent / "firmware" / "desk_pack.py"
PHOTO_BYTES = 480 * 320 * 2
TEXT_BYTES = 129


def load_desk_pack():
    spec = importlib.util.spec_from_file_location("desk_pack", DESK_PACK)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


@unittest.skipUnless(DESK_PACK.is_file(), "整合端 desk_pack.py 不在仓库中")
class DeskPackCompatTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.manager = rm.ResourceManager(Path(self.tmp.name))
        self.first = self.manager.add_image("竖图.png", synthetic.png_bytes(synthetic.vertical_photo()))
        self.second = self.manager.add_image("横图.png", synthetic.png_bytes(synthetic.horizontal_photo()))
        self.manager.set_wallpaper(self.second["id"])
        self.manager.set_theme({"accent": "#C2410C"})
        self.zip_path, self.manifest = self.manager.export()
        self.desk_pack = load_desk_pack()

    def test_build_produces_valid_qyp_header(self):
        target = Path(self.tmp.name) / "desk.qyp"
        self.desk_pack.build(self.zip_path, target)
        data = target.read_bytes()
        magic, count, cover, meals, slips, bg, fg, ac = struct.unpack("<4s7I", data[:32])
        self.assertEqual(magic, b"QYP1")
        self.assertEqual(count, 2)
        self.assertEqual(cover, 1)                     # 第二张为壁纸
        self.assertEqual((meals, slips), (0, 0))       # 最小包工具箱为空
        self.assertEqual((bg, fg, ac), (0xF6F4F0, 0x242424, 0xC2410C))
        # 与 firmware/QiyeHome/DeskPack.h::valid() 同一条体积公式
        self.assertEqual(len(data), 32 + (meals + slips) * TEXT_BYTES + count * PHOTO_BYTES)
        self.assertLess(cover, count)

    def test_rgb565_roundtrip_matches_exported_png(self):
        target = Path(self.tmp.name) / "desk.qyp"
        self.desk_pack.build(self.zip_path, target)
        data = target.read_bytes()
        with ZipFile(self.zip_path) as pack:
            for index, name in enumerate(self.manifest["gallery"]):
                offset = 32 + index * PHOTO_BYTES
                blob = data[offset:offset + PHOTO_BYTES]
                decoded = Image.frombytes("RGB", (480, 320), blob, "raw", "BGR;16")
                with Image.open(pack.open(name)) as source:
                    src = source.convert("RGB")
                max_err = max(abs(a - b) for a, b in zip(decoded.tobytes(), src.tobytes()))
                # RGB565 量化误差上界：R/B 各 7，G 各 3
                self.assertLessEqual(max_err, 7)

    def test_broken_zip_is_rejected_by_integrator_tool(self):
        broken = Path(self.tmp.name) / "缺图.zip"
        with ZipFile(self.zip_path) as good, ZipFile(broken, "w") as bad:
            names = good.namelist()
            for name in names[:-1]:                    # 丢掉最后一张图
                bad.writestr(name, good.read(name))
        # check.resource 对缺图可能抛 KeyError（zip 内无此条目）或 ValueError（文件集不一致）
        with self.assertRaises((ValueError, KeyError)):
            self.desk_pack.build(broken, Path(self.tmp.name) / "不应生成.qyp")
        self.assertFalse((Path(self.tmp.name) / "不应生成.qyp").exists())


if __name__ == "__main__":
    unittest.main()
