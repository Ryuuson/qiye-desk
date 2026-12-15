"""A06 · 角色（奶蛙）目录的校验、通道转换与只读复制。

设备格式见 INTERFACE.md「角色兼容」与 firmware/QiyeHome/PetPlayer.h：
    width=96 height=104 format=BGRA8888 bytesPerFrame=39936
    frameMilliseconds=250 maxFramesPerState=60
    states 顺序 idle/task/focus/listening/thinking/speaking
    每组 1..60 帧，从 00.rgba 连续编号；扩展名虽为 rgba，字节顺序实为 B,G,R,A。

源目录只读：校验通过后仅把三份说明文件与规定帧复制到模块自己的 out/pet/。
"""

from __future__ import annotations

import json
import shutil
from pathlib import Path

from PIL import Image

try:
    from . import image_processor as ip
except ImportError:
    import image_processor as ip

STATES = ("idle", "task", "focus", "listening", "thinking", "speaking")
WIDTH, HEIGHT = 96, 104
BYTES_PER_FRAME = WIDTH * HEIGHT * 4          # 39936
FRAME_MILLISECONDS = 250
MAX_FRAMES_PER_STATE = 60
DOCS = ("format.json", "LICENSE.txt", "SOURCE.txt")
EXPECTED_FORMAT = {
    "width": WIDTH, "height": HEIGHT, "format": "BGRA8888",
    "bytesPerFrame": BYTES_PER_FRAME, "frameMilliseconds": FRAME_MILLISECONDS,
    "maxFramesPerState": MAX_FRAMES_PER_STATE, "states": list(STATES),
}


def decode_frame(raw, width=WIDTH, height=HEIGHT):
    """把一帧 BGRA8888 原始字节转成 RGBA 图像，供网页预览。导出时不走这里，保留原字节。"""
    if len(raw) != width * height * 4:
        raise ip.ResourceError(
            f"角色帧字节数应为 {width * height * 4}，实际 {len(raw)}，文件可能损坏。"
        )
    data = bytearray(raw)
    data[0::4] = raw[2::4]      # R <- 原第 3 字节
    data[2::4] = raw[0::4]      # B <- 原第 1 字节
    return Image.frombytes("RGBA", (width, height), bytes(data))


def _read_format(root):
    path = root / "format.json"
    if not path.is_file():
        raise ip.ResourceError("角色目录缺少 format.json。")
    try:
        fmt = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        raise ip.ResourceError("format.json 不是有效的 JSON。")
    for key, expected in EXPECTED_FORMAT.items():
        if fmt.get(key) != expected:
            raise ip.ResourceError(
                f"format.json 的 {key} 应为 {expected}，实际 {fmt.get(key)!r}，与设备格式不一致。"
            )
    return fmt


def validate_dir(root):
    """校验角色目录，返回 {format, counts, files}。任何不合法都抛中文错误，不做部分接受。"""
    root = Path(root)
    if not root.is_dir():
        raise ip.ResourceError("所选路径不是一个角色目录。")
    fmt = _read_format(root)
    for doc in DOCS:
        if not (root / doc).is_file():
            raise ip.ResourceError(f"角色目录缺少 {doc}。")
    counts, files = {}, list(DOCS)
    for state in STATES:
        folder = root / state
        if not folder.is_dir():
            raise ip.ResourceError(f"缺少动作分组 {state}。")
        frames = sorted(p.name for p in folder.iterdir() if p.is_file())
        n = len(frames)
        if not 1 <= n <= MAX_FRAMES_PER_STATE:
            raise ip.ResourceError(f"{state} 的帧数应为 1..{MAX_FRAMES_PER_STATE}，实际 {n}。")
        for i in range(n):
            name = f"{i:02d}.rgba"
            if name not in frames:
                raise ip.ResourceError(f"{state} 的帧编号不连续，缺少 {name}。")
            path = folder / name
            if path.stat().st_size != BYTES_PER_FRAME:
                raise ip.ResourceError(f"{state}/{name} 字节数应为 {BYTES_PER_FRAME}。")
            files.append(f"{state}/{name}")
        extra = set(frames) - {f"{i:02d}.rgba" for i in range(n)}
        if extra:
            raise ip.ResourceError(f"{state} 含未声明文件：{', '.join(sorted(extra))}。")
        counts[state] = n
    return {"format": fmt, "counts": counts, "files": files}


def copy_into(src, dest):
    """只复制校验通过的三份说明与规定帧到 dest（模块工作目录），源目录保持不变。"""
    info = validate_dir(src)
    src, dest = Path(src), Path(dest)
    if dest.exists():
        shutil.rmtree(dest)
    dest.mkdir(parents=True)
    for rel in info["files"]:
        target = dest / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src / rel, target)
    return info


def frame_png(dest, state, index):
    """读取工作目录里某帧并转成 PNG bytes，供 /api/pet/frame 预览。"""
    if state not in STATES:
        raise ip.ResourceError(f"不认识的动作分组：{state}。")
    path = Path(dest) / state / f"{index:02d}.rgba"
    if not path.is_file():
        raise ip.ResourceError(f"找不到帧 {state}/{index:02d}.rgba。")
    img = decode_frame(path.read_bytes())
    import io
    buffer = io.BytesIO()
    img.save(buffer, format="PNG")
    return buffer.getvalue()
