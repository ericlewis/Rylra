"""Rebuild the Mac asset catalog from the Salt Reach vector mark."""
from pathlib import Path
import json
import subprocess

source = Path(__file__).resolve().with_name("meadow.svg")
catalog = source.parents[2] / "Build/Mac/Resources/Assets.xcassets"
icons = catalog / "AppIcon.appiconset"
icons.mkdir(parents=True, exist_ok=True)
info = {"author": "xcode", "version": 1}
images = []
for points in (16, 32, 128, 256, 512):
    size = f"{points}x{points}"
    for scale in (1, 2):
        path = icons / f"icon_{size}{'@2x' if scale == 2 else ''}.png"
        subprocess.run(["rsvg-convert", "--width", str(points * scale),
                        str(source), "--output", str(path)], check=True)
        images.append(dict(filename=path.name, idiom="mac", scale=f"{scale}x", size=size))
(catalog / "Contents.json").write_text(json.dumps(dict(info=info), indent=2) + "\n")
(icons / "Contents.json").write_text(json.dumps(dict(images=images, info=info), indent=2) + "\n")
