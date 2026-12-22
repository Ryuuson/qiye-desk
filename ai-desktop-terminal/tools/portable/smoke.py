"""Portable, offline import and loopback smoke check. No hardware access."""
import sys
import io
import os
import json
import time
import threading
import http.client
from pathlib import Path
from tempfile import TemporaryDirectory
import traceback

def test():
    import tkinter
    import psutil, serial, voice_agent, upload_pet, demo_scene, process_picker, gateway_server as gw
    from modules.context_engine.context_engine import ContextEngine
    from dashscope.audio.tts_v2 import AudioFormat, SpeechSynthesizer
    assert AudioFormat.PCM_16000HZ_MONO_16BIT
    assert ContextEngine(mode='live').fullscreen_tolerance >= 0
    assert gw.qiye_bridge.qiye_available(), gw.qiye_bridge.QIYE_IMPORT_ERROR
    assert gw.qiye_bridge.agent_actions.persona_prompt()
    with TemporaryDirectory() as tmp:
        os.environ['LOCALAPPDATA'] = tmp
        os.environ['DASHSCOPE_API_KEY'] = 'offline-test'
        os.environ['QIYE_VOICE_ID'] = 'offline-voice'
        root = tkinter.Tcl()
        assert root.eval('info patchlevel')
        with gw.ThreadingHTTPServer(('127.0.0.1',0),gw.GatewayHandler) as srv:
            th=threading.Thread(target=srv.serve_forever,daemon=True)
            th.start()
            try:
                c=http.client.HTTPConnection(*srv.server_address,timeout=6)
                c.request('GET','/health')
                h=json.loads(c.getresponse().read())
                assert h['provider']=='bailian' and h['tts']['naifrog_available']
                assert h['qiye_agent']['available']
                c.request('POST','/v1/chat',json.dumps(dict(text='我有哪些任务',tasks=dict(items=[],pending=0))).encode(),{'Content-Type':'application/json'})
                r=json.loads(c.getresponse().read())
                assert '待办' in r['answer']
            finally:
                srv.shutdown()
if __name__ == '__main__':
    try:
        test()
    except Exception:
        traceback.print_exc()
        raise SystemExit(4)
