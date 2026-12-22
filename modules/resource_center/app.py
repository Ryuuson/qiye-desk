"""A · 资源管理中心本地 Web 服务。

启动（仓库根目录）：
    python -m modules.resource_center.app
浏览器打开 http://127.0.0.1:5051/

只绑定回环地址、关闭调试模式、不访问任何外部服务；页面和静态资源全部本地。
"""

from __future__ import annotations

import argparse
import io
import json
from pathlib import Path
from zipfile import ZipFile

from flask import Flask, jsonify, render_template, request, send_file
from PIL import Image

try:
    from . import image_processor as ip
    from . import pet, preview, resource_manager
    from .layout import as_dict as layout_dict
except ImportError:                     # 直接 python modules/resource_center/app.py
    import image_processor as ip
    import pet
    import preview
    import resource_manager
    from layout import as_dict as layout_dict

MODULE_DIR = Path(__file__).resolve().parent
HOST, PORT = "127.0.0.1", 5051
MAX_UPLOAD_BYTES = 32 * 1024 * 1024

app = Flask(__name__, static_folder="static", template_folder="templates")
app.config["MAX_CONTENT_LENGTH"] = MAX_UPLOAD_BYTES
app.config["JSON_AS_ASCII"] = False
manager = resource_manager.ResourceManager(MODULE_DIR)


def fail(message, code=400):
    return jsonify({"ok": False, "error": message}), code


@app.errorhandler(ip.ResourceError)
def on_resource_error(exc):
    return fail(str(exc))


@app.errorhandler(413)
def on_too_large(_exc):
    return fail("上传内容超过 32 MB，请减少图片数量或先压缩图片。")


@app.errorhandler(500)
def on_server_error(_exc):
    return fail("服务内部出错，请查看终端日志后重试。", 500)


def body_json():
    data = request.get_json(silent=True)
    if not isinstance(data, dict):
        raise ip.ResourceError("请求内容不是有效的 JSON。")
    return data


@app.get("/")
def index():
    return render_template("index.html", bootstrap=json.dumps(manager.payload(), ensure_ascii=False))


@app.get("/api/state")
def api_state():
    return jsonify({"ok": True, "state": manager.payload()})


@app.get("/api/layout")
def api_layout():
    return jsonify({"ok": True, "layout": layout_dict()})


@app.post("/api/images")
def api_add_images():
    files = request.files.getlist("files")
    if not files:
        raise ip.ResourceError("没有收到文件，请先选择 PNG 或 JPEG 图片。")
    added, errors = [], []
    for storage in files:
        try:
            item = manager.add_image(storage.filename, storage.stream)
            added.append({"id": item["id"], "name": item["source_name"], "path": f"images/{item['slug']}.png"})
        except ip.ResourceError as exc:
            errors.append({"name": storage.filename or "未命名文件", "error": str(exc)})
    if not added and errors:
        return fail("；".join(f"{e['name']}：{e['error']}" for e in errors))
    return jsonify({"ok": True, "added": added, "errors": errors, "state": manager.payload()})


@app.delete("/api/images/<image_id>")
def api_remove_image(image_id):
    manager.remove_image(image_id)
    return jsonify({"ok": True, "state": manager.payload()})


@app.post("/api/images/<image_id>/crop")
def api_crop(image_id):
    crop = manager.set_crop(image_id, body_json())
    return jsonify({"ok": True, "crop": crop, "state": manager.payload()})


@app.post("/api/images/<image_id>/crop/reset")
def api_crop_reset(image_id):
    crop = manager.reset_crop(image_id)
    return jsonify({"ok": True, "crop": crop, "state": manager.payload()})


@app.post("/api/images/<image_id>/wallpaper")
def api_wallpaper(image_id):
    manager.set_wallpaper(image_id)
    return jsonify({"ok": True, "state": manager.payload()})


@app.post("/api/order")
def api_order():
    manager.reorder(body_json().get("ids"))
    return jsonify({"ok": True, "state": manager.payload()})


@app.post("/api/theme")
def api_theme():
    manager.set_theme(body_json())
    return jsonify({"ok": True, "state": manager.payload()})


@app.post("/api/name")
def api_name():
    manager.set_name(body_json().get("name"))
    return jsonify({"ok": True, "state": manager.payload()})


@app.post("/api/reset")
def api_reset():
    manager.reset()
    return jsonify({"ok": True, "state": manager.payload()})


@app.post("/api/import")
def api_import():
    storage = request.files.get("file")
    if storage is None:
        raise ip.ResourceError("没有收到资源包文件，请选择 qiye-resources.zip。")
    state = manager.import_zip(storage.stream)
    return jsonify({"ok": True, "state": state})


@app.post("/api/toolbox")
def api_toolbox():
    data = body_json()
    manager.set_toolbox(data.get("kind"), data.get("items"))
    return jsonify({"ok": True, "state": manager.payload()})


@app.post("/api/pet/builtin")
def api_pet_builtin():
    manager.attach_pet_builtin()
    return jsonify({"ok": True, "state": manager.payload()})


@app.post("/api/pet")
def api_pet_upload():
    files = request.files.getlist("files")
    if not files:
        raise ip.ResourceError("没有收到角色文件，请选择包含 format.json 的角色目录。")
    try:
        paths = json.loads(request.form.get("paths", "[]"))
    except ValueError:
        raise ip.ResourceError("角色目录路径信息不是有效 JSON。")
    if len(paths) != len(files):
        raise ip.ResourceError("角色文件与路径数量不一致。")
    import tempfile
    with tempfile.TemporaryDirectory() as staging:
        for storage, rel in zip(files, paths):
            rel = str(rel).replace("\\", "/")
            parts = [p for p in rel.split("/") if p not in ("", ".")]
            if not parts or ".." in parts:
                raise ip.ResourceError(f"角色目录含越界路径：{rel}。")
            rel = "/".join(parts[1:])          # 去掉用户所选目录名这一层
            if not rel:
                continue
            target = Path(staging) / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(storage.read())
        manager.attach_pet_dir(staging, origin="upload")
    return jsonify({"ok": True, "state": manager.payload()})


@app.delete("/api/pet")
def api_pet_remove():
    manager.detach_pet()
    return jsonify({"ok": True, "state": manager.payload()})


@app.get("/api/pet/frame/<state>/<int:index>")
def api_pet_frame(state, index):
    if not manager.state["pet"]:
        raise ip.ResourceError("当前没有角色，请先添加角色资源。")
    png = pet.frame_png(manager.pet_dir, state, index)
    response = send_file(io.BytesIO(png), mimetype="image/png")
    response.headers["Cache-Control"] = "no-store"
    return response


@app.get("/api/source/<image_id>")
def api_source(image_id):
    """给裁剪框用的原图：只做 EXIF 转向，不改用户文件。"""
    item = manager.find(image_id)
    with ip.open_source(manager.upload_dir / item["source_file"]) as img:
        buffer = io.BytesIO()
        img.convert("RGB").save(buffer, format="PNG")
    buffer.seek(0)
    response = send_file(buffer, mimetype="image/png")
    response.headers["Cache-Control"] = "no-store"
    return response


@app.get("/api/image/<image_id>")
def api_image(image_id):
    item = manager.find(image_id)
    response = send_file(manager.processed_dir / f"{item['slug']}.png", mimetype="image/png")
    response.headers["Cache-Control"] = "no-store"
    return response


@app.get("/api/preview.png")
def api_preview():
    cover = None
    if manager.state["wallpaper"]:
        item = manager.find(manager.state["wallpaper"])
        cover = manager.processed_dir / f"{item['slug']}.png"
    pet_frame = None
    if manager.state["pet"]:
        token = io.BytesIO(pet.frame_png(manager.pet_dir, "idle", 0))
        with Image.open(token) as frame:
            pet_frame = frame.convert("RGBA")
    reminder = request.args.get("reminder", "1") != "0"
    image = preview.render_from_file(cover, manager.state["theme"], pet=pet_frame, reminder=reminder)
    buffer = io.BytesIO()
    image.save(buffer, format="PNG")
    buffer.seek(0)
    response = send_file(buffer, mimetype="image/png")
    response.headers["Cache-Control"] = "no-store"
    return response


def display_path(target):
    """优先给出相对仓库根目录的路径，方便直接贴进自测命令。"""
    try:
        return str(target.relative_to(MODULE_DIR.parent.parent))
    except ValueError:
        return str(target)


@app.post("/api/export")
def api_export():
    target, manifest = manager.export()
    shown = display_path(target)
    with ZipFile(target) as pack:
        files = len(pack.namelist())
    return jsonify({
        "ok": True,
        "file": shown,
        "bytes": target.stat().st_size,
        "files": files,
        "manifest": manifest,
        "download": "/api/download",
        "checkCommand": f"python modules/contracts/check.py resource {shown}",
    })


@app.get("/api/download")
def api_download():
    target = manager.out_dir / resource_manager.EXPORT_NAME
    if not target.is_file():
        raise ip.ResourceError("还没有导出文件，请先点击导出资源包。")
    return send_file(target, mimetype="application/zip", as_attachment=True,
                     download_name=resource_manager.EXPORT_NAME)


def main():
    parser = argparse.ArgumentParser(description="栖页资源管理中心（本地）")
    parser.add_argument("--port", type=int, default=PORT, help="默认 5051，与接口约定一致")
    args = parser.parse_args()
    print(f"资源管理中心已启动：http://{HOST}:{args.port}/")
    print(f"工作目录：{MODULE_DIR}")
    print("按 Ctrl+C 停止。")
    app.run(host=HOST, port=args.port, debug=False, threaded=True, use_reloader=False)


if __name__ == "__main__":
    main()
