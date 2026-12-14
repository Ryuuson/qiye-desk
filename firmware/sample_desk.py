"""Two synthetic landscape patterns for the LVGL simulator and RAM preview."""
import json
from pathlib import Path
import sys
from zipfile import ZipFile

from PIL import Image

from desk_pack import build

root = Path(__file__).resolve().parent
data = json.loads((root.parent/"modules/contracts/examples/manifest.json").read_text(encoding="utf-8"))
data["gallery"].insert(0,"images/other.png")
data["toolbox"] = {"meals":["香菇滑鸡饭"], "slips":["今天适合主动一点。先把你的想法写下来，再从一件小事开始。"]}
archive = root/"build/sample-desk.zip"
archive.parent.mkdir(exist_ok=True)
with ZipFile(archive, "w") as target:
    target.writestr("manifest.json",json.dumps(data))
    for i,name in enumerate(data["gallery"]):
        def pixel(x,y):
            if (x-351)**2+(y-121)**2 < 58**2:
                return (255,238,189)
            if y>230-((x-120)/32)**2:
                return (125,58,44) if i else (49,68,108)
            if y>183+((x-270)/32)**2:
                return (201,101,69) if i else (100,126,150)
            return (251,154+y//3,100+y//2) if i else (98+y//2,124+y//2,176+y//4)
        picture = Image.new("RGB",(480,320))
        picture.putdata([pixel(x,y) for y in range(320) for x in range(480)])
        with target.open(name,"w") as stream:
            picture.save(stream,"PNG")
if "--sim" in sys.argv:
    build(archive, root/".debug-tools/zig-cache/album-test.qyp")
else:
    print(archive)
