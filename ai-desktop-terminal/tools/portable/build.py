"""Build the self-contained Windows x64 control center from the project venv, without local state or credentials."""
from pathlib import Path
from shutil import copy2, copytree, ignore_patterns, rmtree
import os
import subprocess
import sys
import zipfile
from PIL import Image

here = Path(__file__).resolve().parent
terminal = here.parents[1]
root = terminal.parent
build_root = terminal / 'build'
kit = build_root / 'windows-x64'
stage = kit / '栖页控制中心'
runtime = stage / 'runtime'
base = Path(sys.base_prefix)
libs = Path(sys.prefix) / 'Lib/site-packages'
assert sys.version_info[:2] == (3, 10) and sys.maxsize > 2**32

if stage.exists():
    rmtree(stage)
runtime.mkdir(parents=True)
ignored = ignore_patterns('__pycache__', '*.pyc', '.env', '.env.*', '.git', '*.log', '*.key')


def files(src, dest, names):
    dest.mkdir(parents=True, exist_ok=True)
    for name in names.split():
        copy2(src / name, dest / name)


files(base, runtime, 'python.exe python3.dll python310.dll vcruntime140.dll vcruntime140_1.dll LICENSE.txt')
copytree(base / 'DLLs', runtime / 'DLLs', ignore=ignore_patterns('_test*', '*.ico', '*.pdb'))
copytree(base / 'tcl', runtime / 'tcl', ignore=ignored)
with zipfile.ZipFile(runtime / 'python310.zip', 'w', zipfile.ZIP_DEFLATED) as z:
    for path in (base / 'Lib').rglob('*.py'):
        rel = path.relative_to(base / 'Lib')
        if rel.parts[0] not in ('site-packages', 'test', 'idlelib', 'ensurepip', 'venv', 'turtledemo', 'lib2to3'):
            z.write(path, rel.as_posix())

packages = runtime / 'packages'
packages.mkdir()
for path in libs.iterdir():
    if path.name.split('-')[0].lower() in {'pip', 'setuptools', 'pystray', 'pillow', 'flask', 'werkzeug'}:
        continue
    if path.is_dir() and path.name not in ('__pycache__', '_distutils_hack', 'PIL'):
        copytree(path, packages / path.name, ignore=ignored)
    elif path.name in ('typing_extensions.py', 'six.py') or path.suffix == '.pyd':
        copy2(path, packages / path.name)
(runtime / 'python310._pth').write_text(
    'python310.zip\nDLLs\npackages\n..\n../ai-desktop-terminal/gateway\n../firmware\n',
    encoding='ascii',
)
files(terminal / 'gateway', stage / 'ai-desktop-terminal/gateway', 'gateway_server.py qiye_bridge.py bailian.py')
files(terminal / 'docs', stage / 'ai-desktop-terminal/docs', 'dual-demo.html')
files(
    root / 'firmware',
    stage / 'firmware',
    'agent_actions.py qiye_agent.py pc_companion.py voice_agent.py voice_reply.ps1 cosyvoice_tts.py upload_pet.py process_picker.py demo_scene.py',
)
files(root / 'modules/persona', stage / 'modules/persona', 'system_prompt_lite.md reply_style_zh.md')
files(root / 'modules/context_engine', stage / 'modules/context_engine', '__init__.py context_engine.py sampler.py mapping.json')
files(terminal, stage, 'NOTICE.md')
copy2(root / 'firmware/assets/pet/naifrog/LICENSE', stage / 'Naifrog-LICENSE.txt')
files(here, stage, '使用说明.txt smoke.py usb42.py task_usb.py gateway42.py 同步反射屏语音网关.cmd')

sprite = build_root / 'naifrog.png'
with Image.open(root / 'firmware/assets/pet/naifrog/spritesheet.webp') as image:
    image.save(sprite)

compiler = Path(os.environ['WINDIR']) / 'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
subprocess.run(
    [
        str(compiler), '/nologo', '/target:winexe', '/platform:x64', '/optimize+', '/codepage:65001',
        '/r:System.Security.dll', '/r:System.Web.Extensions.dll',
        '/out:' + str(stage / '栖页控制中心.exe'),
        '/resource:' + str(sprite) + ',naifrog.png',
        str(here / 'Center.cs'), str(here / 'Dashboard.cs'),
    ],
    check=True,
)
print(stage)
