"""start.bat 必须是 Windows CRLF 换行，解压后双击才能正常启动。"""

import unittest

from modules.resource_center import resource_manager as rm


class StartBatTest(unittest.TestCase):
    def test_start_bat_uses_crlf(self):
        raw = (rm.MODULE_DIR / "start.bat").read_bytes()
        self.assertIn(b"\r\n", raw)
        # 不允许出现裸 LF（即不是 \r\n 一部分的 \n）
        bare_lf = raw.replace(b"\r\n", b"").count(b"\n")
        self.assertEqual(bare_lf, 0, "start.bat 含裸 LF，Windows 双击可能异常")

    def test_start_bat_has_no_bom(self):
        raw = (rm.MODULE_DIR / "start.bat").read_bytes()
        self.assertFalse(raw.startswith(b"\xef\xbb\xbf"), "BOM 会破坏首行 @echo off")


if __name__ == "__main__":
    unittest.main()
