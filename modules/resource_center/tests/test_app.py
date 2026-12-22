"""Web 接口自测：上传、裁剪、主题、导出、下载与失败分支。"""

import io
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile

from PIL import Image

from modules.resource_center import app as web
from modules.resource_center import resource_manager as rm

try:
    from . import synthetic
except ImportError:
    import synthetic


class AppTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        web.manager = rm.ResourceManager(Path(self.tmp.name))
        web.app.config["TESTING"] = True
        self.client = web.app.test_client()

    def upload(self, name, payload):
        return self.client.post("/api/images", data={"files": (io.BytesIO(payload), name)},
                                content_type="multipart/form-data")

    def add_two(self):
        self.upload("竖图.png", synthetic.png_bytes(synthetic.vertical_photo()))
        response = self.upload("横图.png", synthetic.png_bytes(synthetic.horizontal_photo()))
        return response.get_json()["state"]

    def test_index_serves_bootstrap_state(self):
        response = self.client.get("/")
        self.assertEqual(response.status_code, 200)
        self.assertIn("资源管理中心", response.get_data(as_text=True))

    def test_upload_two_images(self):
        state = self.add_two()
        self.assertEqual(len(state["images"]), 2)
        self.assertEqual(state["images"][0]["width"], 900)
        self.assertTrue(state["images"][0]["isWallpaper"])

    def test_upload_unsupported_format_returns_chinese_error(self):
        response = self.upload("动图.gif", synthetic.gif_bytes())
        self.assertEqual(response.status_code, 400)
        self.assertIn("只支持 PNG 或 JPEG", response.get_json()["error"])

    def test_crop_endpoint_clamps_and_updates(self):
        state = self.add_two()
        image_id = state["images"][0]["id"]
        response = self.client.post(f"/api/images/{image_id}/crop", json={"x": -20, "y": 100, "w": 600})
        self.assertEqual(response.status_code, 200)
        crop = response.get_json()["crop"]
        self.assertEqual(crop["x"], 0)
        self.assertEqual((crop["w"], crop["h"]), (600, 400))

    def test_theme_rejects_bad_color(self):
        response = self.client.post("/api/theme", json={"accent": "orange"})
        self.assertEqual(response.status_code, 400)
        self.assertIn("#RRGGBB", response.get_json()["error"])

    def test_theme_accepts_valid_color(self):
        response = self.client.post("/api/theme", json={"accent": "#123456"})
        self.assertEqual(response.status_code, 200)
        self.assertEqual(response.get_json()["state"]["theme"]["accent"], "#123456")

    def test_remove_wallpaper_falls_back(self):
        state = self.add_two()
        first = state["images"][0]["id"]
        response = self.client.delete(f"/api/images/{first}")
        self.assertEqual(response.status_code, 200)
        remaining = response.get_json()["state"]
        self.assertEqual(len(remaining["images"]), 1)
        self.assertTrue(remaining["images"][0]["isWallpaper"])

    def test_export_without_images_asks_to_add(self):
        response = self.client.post("/api/export")
        self.assertEqual(response.status_code, 400)
        self.assertIn("请先添加", response.get_json()["error"])

    def test_export_then_download_zip(self):
        self.add_two()
        response = self.client.post("/api/export")
        self.assertEqual(response.status_code, 200)
        info = response.get_json()
        self.assertEqual(info["files"], 3)
        self.assertIsNone(info["manifest"]["pet"])
        with self.client.get("/api/download") as download:
            self.assertEqual(download.status_code, 200)
            with ZipFile(io.BytesIO(download.data)) as pack:
                self.assertIn("manifest.json", pack.namelist())

    def test_preview_png_is_480x320(self):
        self.add_two()
        with self.client.get("/api/preview.png") as response:
            self.assertEqual(response.status_code, 200)
            with Image.open(io.BytesIO(response.data)) as img:
                self.assertEqual(img.size, (480, 320))

    def test_source_endpoint_applies_exif(self):
        self.upload("exif.jpg", synthetic.exif_jpeg(6, (400, 800)))
        state = self.client.get("/api/state").get_json()["state"]
        with self.client.get(state["images"][0]["sourceUrl"]) as response:
            with Image.open(io.BytesIO(response.data)) as img:
                self.assertEqual(img.size, (800, 400))

    def test_unknown_image_id_returns_chinese_error(self):
        response = self.client.post("/api/images/nope/wallpaper")
        self.assertEqual(response.status_code, 400)
        self.assertIn("找不到这张图片", response.get_json()["error"])

    def test_toolbox_endpoint(self):
        self.add_two()
        response = self.client.post("/api/toolbox", json={"kind": "meals", "items": ["食堂", "外卖", "食堂"]})
        self.assertEqual(response.status_code, 200)
        self.assertEqual(response.get_json()["state"]["toolbox"]["meals"], ["食堂", "外卖"])

    def test_import_roundtrip_via_api(self):
        self.add_two()
        export = self.client.post("/api/export").get_json()
        with self.client.get("/api/download") as download:
            zip_bytes = download.data
        self.client.post("/api/reset")
        response = self.client.post("/api/import", data={"file": (io.BytesIO(zip_bytes), "qiye-resources.zip")},
                                    content_type="multipart/form-data")
        self.assertEqual(response.status_code, 200)
        state = response.get_json()["state"]
        self.assertEqual(len(state["images"]), 2)
        self.assertEqual(state["theme"], export["manifest"]["theme"])

    def test_import_bad_zip_keeps_state(self):
        self.add_two()
        before = self.client.get("/api/state").get_json()["state"]
        response = self.client.post("/api/import", data={"file": (io.BytesIO(b"not a zip"), "x.zip")},
                                    content_type="multipart/form-data")
        self.assertEqual(response.status_code, 400)
        after = self.client.get("/api/state").get_json()["state"]
        self.assertEqual(len(after["images"]), len(before["images"]))

    def test_pet_builtin_and_frame_endpoint(self):
        self.add_two()
        response = self.client.post("/api/pet/builtin")
        if response.status_code == 400:
            self.skipTest("仓库未带奶蛙素材")
        self.assertEqual(response.status_code, 200)
        self.assertIsNotNone(response.get_json()["state"]["pet"])
        frame = self.client.get("/api/pet/frame/idle/0")
        self.assertEqual(frame.status_code, 200)
        with Image.open(io.BytesIO(frame.data)) as img:
            self.assertEqual(img.size, (96, 104))
        export = self.client.post("/api/export").get_json()
        self.assertEqual(export["manifest"]["pet"], "qiye/pet")
        with self.client.get("/api/download") as download:
            with ZipFile(io.BytesIO(download.data)) as pack:
                self.assertEqual(export["files"], len(pack.namelist()))
                self.assertIn("qiye/pet/idle/00.rgba", pack.namelist())
        self.client.delete("/api/pet")
        self.assertIsNone(self.client.get("/api/state").get_json()["state"]["pet"])

    def test_export_file_count_matches_zip_with_pet(self):
        self.add_two()
        response = self.client.post("/api/pet/builtin")
        if response.status_code == 400:
            self.skipTest("仓库未带奶蛙素材")
        export = self.client.post("/api/export").get_json()
        with self.client.get("/api/download") as download:
            with ZipFile(io.BytesIO(download.data)) as pack:
                names = pack.namelist()
        self.assertEqual(export["files"], len(names))
        self.assertEqual(len(names), 1 + 2 + 3 + 16 + 8 + 12 + 12 + 10 + 8)

    def test_preview_with_pet_and_empty_reminder(self):
        self.add_two()
        response = self.client.post("/api/pet/builtin")
        if response.status_code == 400:
            self.skipTest("仓库未带奶蛙素材")
        with self.client.get("/api/preview.png?reminder=0") as preview:
            self.assertEqual(preview.status_code, 200)
            with Image.open(io.BytesIO(preview.data)) as img:
                self.assertEqual(img.size, (480, 320))


if __name__ == "__main__":
    unittest.main()
