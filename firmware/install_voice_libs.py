"""Install pinned Arduino voice dependencies into this project's existing sketchbook."""
from io import BytesIO
from pathlib import Path
from shutil import copyfileobj
from urllib.request import urlopen
from zipfile import ZipFile

libraries = Path(__file__).resolve().parent / ".debug-tools/user/libraries"
packages = [
    ("coloz/xiaozhi-arduino", "23526e5e02f432ef92a3b3fc95dad5b51288ecac",
     {"Xiaozhi": "", "EspressifOpus": "extras/arduino-libraries/EspressifOpus/"}),
    ("bblanchon/ArduinoJson", "v7.4.2", {"ArduinoJson": ""}),
    ("gilmaimon/ArduinoWebsockets", "0.5.4", {"ArduinoWebsockets": ""}),
]

for repo, revision, components in packages:
    with urlopen(f"https://codeload.github.com/{repo}/zip/{revision}", timeout=90) as response:
        archive = ZipFile(BytesIO(response.read()))
    root = archive.namelist()[0]
    for name, subdir in components.items():
        prefix = root + subdir
        for entry in archive.infolist():
            if entry.is_dir() or not entry.filename.startswith(prefix):
                continue
            rel = entry.filename[len(prefix):]
            if not (rel.startswith(("src/", "LICENSE")) or rel == "library.properties"):
                continue
            target = libraries / name / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            with archive.open(entry) as source, target.open("wb") as out:
                copyfileobj(source, out)
        print(f"{name} <- {repo}@{revision}")
