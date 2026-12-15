from pathlib import Path
import subprocess, os, sys

os.chdir(Path(__file__).resolve().parents[1])
zig = 'validation-tools/ziglang/zig.exe'
env = {**os.environ, 'ZIG_GLOBAL_CACHE_DIR':str(Path('zig-cache').resolve()), 'ZIG_LOCAL_CACHE_DIR':str(Path('zig-cache/local').resolve())}
lv = Path('user/libraries/lvgl')
project = Path('../QiyeHome')
incs = ['-I'+str(p) for p in (project, lv, lv.parent, Path('zig-cache'))]
out = Path('zig-cache')
def call(args):
    subprocess.run([zig]+args, env=env, check=True)

if 'lib' in sys.argv:
    sources = [str(p) for p in (lv/'src').rglob('*.c')]
    sources.extend(str(project/('qiye_'+name+'.c')) for name in ['digits','cn','meta','heading'])
    call(['build-lib','-O','ReleaseFast','-lc','-j4','-femit-bin=zig-cache/render.lib']+incs+sources)
    print('Compiled LVGL and Qiye font library')
if 'ui' in sys.argv:
    if sys.argv[-1]=='album':
        subprocess.run(['../../.venv/Scripts/python.exe','../sample_desk.py','--sim'],check=True)
    ui = (project/'ExperimentUI.h').read_text(encoding='utf-8')
    code = ui[ui.index('LV_FONT_DECLARE'):ui.index('static void applySpokenTask()')]
    (out/'screen.inc').write_text(code+'\n}\n', encoding='utf-8')
    call(['c++','-std=c++17','-O1','-o','zig-cache/render.exe',*incs,'zig-cache/host.cpp','../QiyeHome/DesktopArt.cpp','../QiyeHome/PetArt.cpp','zig-cache/render.lib'])
    if sys.argv[-1]=='voice':
        subprocess.run([sys.executable,'test-voice-agent.py'],check=True)
    elif sys.argv[-1] in ('fortune','motion','report','tools','week','ai','gap','diary','album','facts','rest','weather'):
        subprocess.run(['zig-cache/render.exe',sys.argv[-1]], check=True, timeout=15)
    else:
        subprocess.run(['zig-cache/render.exe'], check=True, timeout=15)
        subprocess.run(['zig-cache/render.exe','sd'], check=True, timeout=15)
