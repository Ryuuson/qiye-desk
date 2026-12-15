"""Feed the desktop plan through the embedded USB parser and LVGL touch simulator."""
from pathlib import Path
from unittest.mock import patch
import os
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parent
os.chdir(root)
sys.path.insert(0, str(root.parent))
import voice_agent as voice
from test_agent import response

with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, LOCALAPPDATA=tmp):
    db = voice.pc.database()
    voice.pc.receive_summary(db, b"@QM3|21000|1|1|10|0|0|0|3|0|0|0|0|0|0|0|0\n")
    with patch("agent_actions.urlopen", return_value=response(
            dict(name="add_task", title="交报告", delay_minutes=10),
            dict(name="start_focus", minutes=25))):
        packet, speech = voice.build_reply(voice.Session(), voice.Model("demo"), "00000001",
                                          "十分钟后提醒我交报告，再开始二十五分钟专注", db)
    db.close()
    wire = b"".join(voice.frames("00000001", packet))
    subprocess.run(["zig-cache/render.exe", "voice"], input=wire, check=True, timeout=15)
    print("PASS voice preview, screen confirmation, reminder and focus")
