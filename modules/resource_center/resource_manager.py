"""A · 工作副本与最小资源包导出。

第一轮（#1）只负责导出 v1.0 最小包：pet 为 null，toolbox 两表为空。
第二轮（#2）的 ZIP 导入、角色和工具箱在此基础上继续加，字段沿用 v1.0。

目录约定：
    out/uploads/    用户上传文件的只读副本，字节原样保留
    out/processed/  裁剪转换后的 480 x 320 RGB PNG，随裁剪框和主题背景重算
    out/work/       project.json 工作副本，重启后还能接着改
    out/qiye-resources.zip  交接给整合端的资源包
"""

from __future__ import annotations

import io
import json
import re
import shutil
import threading
import uuid
from pathlib import Path
from zipfile import ZIP_DEFLATED, BadZipFile, ZipFile

from PIL import Image

try:
    from . import image_processor as ip
    from . import pet
    from .layout import as_dict as layout_dict, theme_palette
except ImportError:
    import image_processor as ip
    import pet
    from layout import as_dict as layout_dict, theme_palette

MODULE_DIR = Path(__file__).resolve().parent
SCHEMA_PATH = MODULE_DIR.parent / "contracts" / "resource.schema.json"
EXAMPLE_MANIFEST = MODULE_DIR.parent / "contracts" / "examples" / "manifest.json"

COLOR_RE = re.compile(r"^#[0-9a-fA-F]{6}$")
SLUG_RE = re.compile(r"^[a-z0-9_-]{1,48}$")
EXPORT_NAME = "qiye-resources.zip"
DEFAULT_THEME = {"background": "#F6F4F0", "foreground": "#242424", "accent": "#E86C28"}
DEFAULT_NAME = "栖页资源包"
BUILTIN_PET = MODULE_DIR.parent.parent / "firmware" / "assets" / "pet" / "naifrog" / "TF卡资源" / "qiye" / "pet"
TOOLBOX_LABELS = {"meals": "餐饮选项", "slips": "签文"}


def _default_state():
    return {
        "name": DEFAULT_NAME,
        "theme": _load_default_theme(),
        "images": [],
        "wallpaper": None,
        "toolbox": {"meals": [], "slips": []},
        "pet": None,
    }


def _load_default_theme():
    try:
        example = json.loads(EXAMPLE_MANIFEST.read_text(encoding="utf-8"))
        theme = example.get("theme")
        if isinstance(theme, dict) and all(k in theme for k in DEFAULT_THEME):
            return {k: theme[k].upper() for k in DEFAULT_THEME}
    except (OSError, ValueError):
        pass
    return dict(DEFAULT_THEME)


def normalize_color(value, label):
    if not isinstance(value, str) or not COLOR_RE.match(value.strip()):
        raise ip.ResourceError(f"{label}格式应为 #RRGGBB 六位十六进制，例如 #E86C28。")
    return value.strip().upper()


def normalize_theme(theme):
    if not isinstance(theme, dict):
        raise ip.ResourceError("主题需要包含背景、前景、强调三个颜色。")
    labels = {"background": "背景色", "foreground": "前景色", "accent": "强调色"}
    result = {}
    for key, label in labels.items():
        if key not in theme:
            raise ip.ResourceError(f"缺少{label}。")
        result[key] = normalize_color(theme[key], label)
    return result


def make_slug(stem, taken):
    """清单只允许小写字母、数字、下划线和短横线，中文文件名要转成安全主名。"""
    base = re.sub(r"[^a-z0-9_-]+", "-", (stem or "").lower()).strip("-")
    base = re.sub(r"-{2,}", "-", base)[:40] or "photo"
    slug, index = base, 1
    while slug in taken or not SLUG_RE.match(slug):
        index += 1
        suffix = f"-{index}"
        slug = base[:48 - len(suffix)] + suffix
    return slug


class ResourceManager:
    """单个工作副本。Flask 多线程访问，所有写操作走同一把锁。"""

    def __init__(self, module_dir=None):
        self.module_dir = Path(module_dir) if module_dir else MODULE_DIR
        self.out_dir = self.module_dir / "out"
        self.upload_dir = self.out_dir / "uploads"
        self.processed_dir = self.out_dir / "processed"
        self.work_dir = self.out_dir / "work"
        self.pet_dir = self.out_dir / "pet"
        for folder in (self.upload_dir, self.processed_dir, self.work_dir):
            folder.mkdir(parents=True, exist_ok=True)
        self.project_file = self.work_dir / "project.json"
        self.lock = threading.RLock()
        self.state = _default_state()
        self._load()

    # ---------- 工作副本读写 ----------

    def _load(self):
        if not self.project_file.exists():
            return
        try:
            saved = json.loads(self.project_file.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return
        images = []
        for item in saved.get("images", []):
            source = self.upload_dir / item.get("source_file", "")
            if not source.is_file():
                continue
            try:
                with ip.open_source(source) as img:
                    size = img.size
                item["width"], item["height"] = size
                item["crop"] = ip.clamp_crop(item.get("crop", {}), size)
            except ip.ResourceError:
                continue
            images.append(item)
        self.state = {
            "name": saved.get("name") or DEFAULT_NAME,
            "theme": normalize_theme(saved.get("theme", {})) if saved.get("theme") else _load_default_theme(),
            "images": images,
            "wallpaper": saved.get("wallpaper"),
            "toolbox": self._normalize_toolbox(saved.get("toolbox", {})),
            "pet": None,
        }
        if self.state["wallpaper"] not in {item["id"] for item in images}:
            self.state["wallpaper"] = images[0]["id"] if images else None
        if saved.get("pet") and self.pet_dir.is_dir():
            try:
                info = pet.validate_dir(self.pet_dir)
                self.state["pet"] = {"origin": saved["pet"].get("origin", "import"),
                                     "counts": info["counts"], "format": info["format"]}
            except ip.ResourceError:
                self.state["pet"] = None
        self._render_all()
        self._save()

    def _save(self):
        tmp = self.project_file.with_suffix(".tmp")
        tmp.write_text(json.dumps(self.state, ensure_ascii=False, indent=2), encoding="utf-8")
        tmp.replace(self.project_file)

    # ---------- 图片 ----------

    def _find(self, image_id):
        for item in self.state["images"]:
            if item["id"] == image_id:
                return item
        raise ip.ResourceError("找不到这张图片，可能已经被移除。")

    def find(self, image_id):
        """对外查询入口，找不到时抛中文错误。"""
        return self._find(image_id)

    def _render(self, item):
        source = self.upload_dir / item["source_file"]
        with ip.open_source(source) as img:
            item["width"], item["height"] = img.size
            item["crop"] = ip.clamp_crop(item["crop"], img.size)
            item["has_alpha"] = img.mode == "RGBA"
            wallpaper = ip.render_wallpaper(img, item["crop"], self.state["theme"]["background"])
        ip.save_wallpaper(wallpaper, self.processed_dir / f"{item['slug']}.png")

    def _render_all(self):
        for item in self.state["images"]:
            self._render(item)

    def add_image(self, filename, data):
        with self.lock:
            raw = data.read() if hasattr(data, "read") else data
            if not raw:
                raise ip.ResourceError("上传的文件是空的，请重新选择图片。")
            with ip.open_source(raw) as img:
                size = img.size
                crop = ip.default_crop(size)
            image_id = uuid.uuid4().hex[:12]
            suffix = Path(filename or "").suffix.lower()
            if suffix not in ip.SUPPORTED_SUFFIXES:
                suffix = ".png" if img.format == "PNG" else ".jpg"
            source_file = f"{image_id}{suffix}"
            (self.upload_dir / source_file).write_bytes(raw)   # 只读副本，字节原样
            taken = {item["slug"] for item in self.state["images"]}
            item = {
                "id": image_id,
                "slug": make_slug(Path(filename or "").stem, taken),
                "source_name": filename or source_file,
                "source_file": source_file,
                "width": size[0],
                "height": size[1],
                "crop": crop,
            }
            self.state["images"].append(item)
            self._render(item)
            if self.state["wallpaper"] is None:
                self.state["wallpaper"] = image_id
            self._save()
            return item

    def remove_image(self, image_id):
        with self.lock:
            item = self._find(image_id)
            self.state["images"].remove(item)
            for path in (self.upload_dir / item["source_file"], self.processed_dir / f"{item['slug']}.png"):
                path.unlink(missing_ok=True)
            if self.state["wallpaper"] == image_id:
                # 移除当前壁纸时选用剩余第一张
                self.state["wallpaper"] = self.state["images"][0]["id"] if self.state["images"] else None
            self._save()

    def reorder(self, ids):
        with self.lock:
            current = {item["id"]: item for item in self.state["images"]}
            if not isinstance(ids, list) or set(ids) != set(current) or len(ids) != len(current):
                raise ip.ResourceError("排序列表和当前图片不一致，请刷新页面后重试。")
            self.state["images"] = [current[i] for i in ids]
            self._save()

    def set_wallpaper(self, image_id):
        with self.lock:
            self._find(image_id)
            self.state["wallpaper"] = image_id
            self._save()

    def set_crop(self, image_id, crop):
        with self.lock:
            item = self._find(image_id)
            item["crop"] = ip.clamp_crop(crop, (item["width"], item["height"]))
            self._render(item)
            self._save()
            return item["crop"]

    def reset_crop(self, image_id):
        with self.lock:
            item = self._find(image_id)
            item["crop"] = ip.default_crop((item["width"], item["height"]))
            self._render(item)
            self._save()
            return item["crop"]

    # ---------- 主题与包名 ----------

    def set_theme(self, theme):
        with self.lock:
            merged = dict(self.state["theme"])
            for key, value in theme.items():
                if key not in merged:
                    raise ip.ResourceError(f"不认识的主题字段：{key}。")
                merged[key] = normalize_color(value, {"background": "背景色", "foreground": "前景色", "accent": "强调色"}[key])
            background_changed = merged["background"] != self.state["theme"]["background"]
            self.state["theme"] = merged
            if background_changed:
                # 透明区域填的是主题背景，背景一变就要重算所有导出图
                self._render_all()
            self._save()

    def set_name(self, name):
        with self.lock:
            if not isinstance(name, str) or not 1 <= len(name.strip()) <= 32:
                raise ip.ResourceError("包名长度需要在 1 到 32 个字符之间。")
            self.state["name"] = name.strip()
            self._save()

    # ---------- A07 工具箱 ----------

    def _normalize_toolbox(self, toolbox):
        result = {}
        for kind in TOOLBOX_LABELS:
            items = toolbox.get(kind, []) if isinstance(toolbox, dict) else []
            if not isinstance(items, list):
                raise ip.ResourceError(f"{TOOLBOX_LABELS[kind]}应为列表。")
            seen, cleaned = set(), []
            for raw in items:
                if not isinstance(raw, str):
                    raise ip.ResourceError(f"{TOOLBOX_LABELS[kind]}的每一项都应是文字。")
                value = raw.strip()
                if not 1 <= len(value) <= 32:
                    raise ip.ResourceError(f"{TOOLBOX_LABELS[kind]}每项长度需在 1 到 32 个字符之间。")
                if value not in seen:
                    seen.add(value)
                    cleaned.append(value)
            result[kind] = cleaned
        return result

    def set_toolbox(self, kind, items):
        with self.lock:
            if kind not in TOOLBOX_LABELS:
                raise ip.ResourceError(f"不认识的工具箱类别：{kind}。")
            normalized = self._normalize_toolbox({kind: items})
            self.state["toolbox"][kind] = normalized[kind]
            self._save()

    # ---------- A06 角色 ----------

    def attach_pet_dir(self, src, origin="upload"):
        with self.lock:
            info = pet.copy_into(src, self.pet_dir)      # 校验通过才复制，源目录只读
            self.state["pet"] = {"origin": origin, "counts": info["counts"], "format": info["format"]}
            self._save()

    def attach_pet_builtin(self):
        if not BUILTIN_PET.is_dir():
            raise ip.ResourceError("仓库里没有内置奶蛙素材（firmware/assets/pet/naifrog/…）。")
        self.attach_pet_dir(BUILTIN_PET, origin="builtin")

    def detach_pet(self):
        with self.lock:
            shutil.rmtree(self.pet_dir, ignore_errors=True)
            self.state["pet"] = None
            self._save()

    def reset(self):
        with self.lock:
            for folder in (self.upload_dir, self.processed_dir, self.pet_dir):
                shutil.rmtree(folder, ignore_errors=True)
            for folder in (self.upload_dir, self.processed_dir):
                folder.mkdir(parents=True, exist_ok=True)
            self.state = _default_state()
            self._save()

    # ---------- 清单与导出 ----------

    def gallery_paths(self):
        return [f"images/{item['slug']}.png" for item in self.state["images"]]

    def wallpaper_path(self):
        for item in self.state["images"]:
            if item["id"] == self.state["wallpaper"]:
                return f"images/{item['slug']}.png"
        return None

    def manifest(self):
        if not self.state["images"]:
            raise ip.ResourceError("还没有图片，请先添加至少一张图片再导出。")
        gallery = self.gallery_paths()
        wallpaper = self.wallpaper_path() or gallery[0]
        return {
            "version": "1.0",
            "name": self.state["name"],
            "theme": dict(self.state["theme"]),
            "wallpaper": wallpaper,
            "gallery": gallery,
            "pet": "qiye/pet" if self.state["pet"] else None,
            "toolbox": {k: list(v) for k, v in self.state["toolbox"].items()},
        }

    def validate(self, manifest):
        """导出前自查，口径与 modules/contracts/check.py 保持一致。"""
        from jsonschema import Draft202012Validator

        spec = json.loads(SCHEMA_PATH.read_text(encoding="utf-8"))
        Draft202012Validator.check_schema(spec)
        error = next(Draft202012Validator(spec).iter_errors(manifest), None)
        if error:
            raise ip.ResourceError(f"清单不符合 v1.0 接口：{error.json_path} {error.message}")
        if manifest["wallpaper"] not in manifest["gallery"]:
            raise ip.ResourceError("壁纸必须是相册里的一张图片。")
        if len(set(manifest["gallery"])) != len(manifest["gallery"]):
            raise ip.ResourceError("相册里出现了重复的图片路径。")
        for item, path in zip(self.state["images"], manifest["gallery"]):
            file = self.processed_dir / f"{item['slug']}.png"
            if not file.is_file():
                raise ip.ResourceError(f"缺少导出图片：{path}")
            with Image.open(file) as img:
                if img.format != "PNG" or img.size != ip.TARGET_SIZE or img.mode != "RGB":
                    raise ip.ResourceError(
                        f"{path} 应为 480 × 320 的 RGB PNG，当前是 {img.size[0]} × {img.size[1]} {img.mode}。"
                    )
                img.load()
        if manifest["pet"]:
            if not self.pet_dir.is_dir():
                raise ip.ResourceError("清单声明了角色，但工作目录里没有角色资源。")
            info = pet.validate_dir(self.pet_dir)
            for state, count in info["counts"].items():
                for i in range(count):
                    if (self.pet_dir / state / f"{i:02d}.rgba").stat().st_size != pet.BYTES_PER_FRAME:
                        raise ip.ResourceError(f"角色帧 {state}/{i:02d}.rgba 字节数不正确。")
        for kind, items in manifest["toolbox"].items():
            if len(set(items)) != len(items):
                raise ip.ResourceError(f"{TOOLBOX_LABELS[kind]}存在重复项。")

    def export(self, dest=None):
        with self.lock:
            manifest = self.manifest()
            self.validate(manifest)
            target = Path(dest) if dest else self.out_dir / EXPORT_NAME
            target.parent.mkdir(parents=True, exist_ok=True)
            tmp = target.with_suffix(".zip.tmp")
            with ZipFile(tmp, "w", ZIP_DEFLATED) as pack:
                # 包根直接放清单，不能多套一层目录
                pack.writestr("manifest.json", json.dumps(manifest, ensure_ascii=False, indent=2) + "\n")
                for item, path in zip(self.state["images"], manifest["gallery"]):
                    pack.write(self.processed_dir / f"{item['slug']}.png", path)
                if manifest["pet"]:
                    for rel in pet.validate_dir(self.pet_dir)["files"]:
                        pack.write(self.pet_dir / rel, f"qiye/pet/{rel}")
            tmp.replace(target)
            return target, manifest

    # ---------- A08 导入 ----------

    def import_zip(self, data):
        """按清单安全导入 v1.0 资源包。全部校验通过后才替换工作副本，无效包保留旧内容。"""
        with self.lock:
            raw = data.read() if hasattr(data, "read") else data
            try:
                pack = ZipFile(io.BytesIO(raw))
            except BadZipFile:
                raise ip.ResourceError("这不是有效的 ZIP 资源包。")
            with pack:
                names = [e.filename for e in pack.infolist() if not e.is_dir()]
                if len(set(names)) != len(names):
                    raise ip.ResourceError("资源包里有重复文件名，已拒绝导入。")
                for name in names:
                    if name.startswith("/") or "\\" in name or ".." in name.split("/"):
                        raise ip.ResourceError(f"资源包含越界路径：{name}，已拒绝导入。")
                if "manifest.json" not in names:
                    raise ip.ResourceError("资源包缺少根目录的 manifest.json。")
                try:
                    manifest = json.loads(pack.read("manifest.json").decode("utf-8"))
                except (ValueError, UnicodeDecodeError):
                    raise ip.ResourceError("manifest.json 不是有效的 UTF-8 JSON。")
                self._schema_check(manifest)
                gallery = manifest["gallery"]
                if manifest["wallpaper"] not in gallery:
                    raise ip.ResourceError("清单的 wallpaper 不在 gallery 中。")

                pet_info, pet_expected, temp_pet = None, set(), None
                if manifest["pet"]:
                    temp_pet = Path(self.work_dir) / "pet_import_tmp"
                    shutil.rmtree(temp_pet, ignore_errors=True)
                    for name in names:
                        if name.startswith("qiye/pet/"):
                            target = temp_pet / name[len("qiye/pet/"):]
                            target.parent.mkdir(parents=True, exist_ok=True)
                            target.write_bytes(pack.read(name))
                    pet_info = pet.validate_dir(temp_pet)
                    pet_expected = {f"qiye/pet/{rel}" for rel in pet_info["files"]}

                expected = {"manifest.json", *gallery} | pet_expected
                if set(names) != expected:
                    missing = expected - set(names)
                    extra = set(names) - expected
                    detail = "、".join(sorted(missing)) if missing else "、".join(sorted(extra))
                    raise ip.ResourceError(f"资源包文件与清单不一致（缺失或多余）：{detail}。")

                staged = []
                for path in gallery:
                    blob = pack.read(path)
                    try:
                        img = Image.open(io.BytesIO(blob))
                        img.load()
                    except Exception:
                        raise ip.ResourceError(f"{path} 不是可读取的图片。")
                    if img.format != "PNG" or img.size != ip.TARGET_SIZE or img.mode != "RGB":
                        raise ip.ResourceError(
                            f"{path} 应为 480 × 320 的 RGB PNG，当前 {img.size[0]} × {img.size[1]} {img.mode}。"
                        )
                    staged.append((path, blob))

                theme = normalize_theme(manifest["theme"])
                toolbox = self._normalize_toolbox(manifest["toolbox"])
                name = manifest["name"]

            # ---- 校验全部通过，开始替换工作副本 ----
            for folder in (self.upload_dir, self.processed_dir, self.pet_dir):
                shutil.rmtree(folder, ignore_errors=True)
            for folder in (self.upload_dir, self.processed_dir):
                folder.mkdir(parents=True, exist_ok=True)
            images, wallpaper_id = [], None
            for path, blob in staged:
                slug = Path(path).stem
                image_id = uuid.uuid4().hex[:12]
                (self.upload_dir / f"{image_id}.png").write_bytes(blob)
                (self.processed_dir / f"{slug}.png").write_bytes(blob)
                images.append({
                    "id": image_id, "slug": slug, "source_name": Path(path).name,
                    "source_file": f"{image_id}.png", "width": 480, "height": 320,
                    "crop": {"x": 0, "y": 0, "w": 480, "h": 320}, "has_alpha": False,
                })
                if path == manifest["wallpaper"]:
                    wallpaper_id = image_id
            self.state = {
                "name": name, "theme": theme, "images": images,
                "wallpaper": wallpaper_id or images[0]["id"],
                "toolbox": toolbox, "pet": None,
            }
            if pet_info is not None:
                shutil.copytree(temp_pet, self.pet_dir)
                self.state["pet"] = {"origin": "import", "counts": pet_info["counts"], "format": pet_info["format"]}
                shutil.rmtree(temp_pet, ignore_errors=True)
            self._save()
            return self.payload()

    def _schema_check(self, manifest):
        from jsonschema import Draft202012Validator
        spec = json.loads(SCHEMA_PATH.read_text(encoding="utf-8"))
        Draft202012Validator.check_schema(spec)
        error = next(Draft202012Validator(spec).iter_errors(manifest), None)
        if error:
            raise ip.ResourceError(f"清单不符合 v1.0 接口：{error.json_path} {error.message}")

    # ---------- 前端数据 ----------

    def payload(self):
        with self.lock:
            images = []
            for index, item in enumerate(self.state["images"]):
                images.append({
                    "id": item["id"],
                    "slug": item["slug"],
                    "name": item["source_name"],
                    "path": f"images/{item['slug']}.png",
                    "width": item["width"],
                    "height": item["height"],
                    "crop": item["crop"],
                    "hasAlpha": item.get("has_alpha", False),
                    "isWallpaper": item["id"] == self.state["wallpaper"],
                    "order": index,
                    "sourceUrl": f"/api/source/{item['id']}",
                    "imageUrl": f"/api/image/{item['id']}",
                })
            pet = self.state["pet"]
            pet_payload = None
            if pet:
                pet_payload = {
                    "origin": pet["origin"],
                    "counts": pet["counts"],
                    "states": list(pet["counts"].keys()),
                    "frameMilliseconds": pet["format"]["frameMilliseconds"],
                    "width": pet["format"]["width"],
                    "height": pet["format"]["height"],
                    "frameUrl": "/api/pet/frame",
                    "license": (self.pet_dir / "LICENSE.txt").read_text(encoding="utf-8", errors="replace").strip(),
                    "source": (self.pet_dir / "SOURCE.txt").read_text(encoding="utf-8", errors="replace").strip(),
                }
            return {
                "name": self.state["name"],
                "theme": dict(self.state["theme"]),
                "palette": theme_palette(self.state["theme"]),
                "images": images,
                "wallpaper": self.state["wallpaper"],
                "toolbox": {k: list(v) for k, v in self.state["toolbox"].items()},
                "pet": pet_payload,
                "layout": layout_dict(),
                "exportName": EXPORT_NAME,
                "manifestReady": bool(images),
            }
