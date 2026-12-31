"""Stage public text files beside the signed app without changing the signature."""

import csv
import hashlib
import json
from pathlib import Path
import plistlib
import subprocess


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
ENGINE = Path("/Users/Shared/Epic Games/UE_5.9/Engine")
DIST = ROOT / "Saved/Distribution"
PAYLOAD = DIST / "Rylra-0.1.0-mac-arm64"
ORT = {
    "LICENSE": "2f07c72751aed99790b8a4869cf2311df85a860b22ded05fa22803587a48922c",
    "ThirdPartyNotices.txt": "0e07b95f3a8d6230037707c5c4a2b554d12c4cb67369669ac255635528ffcee2",
}


def place(path, data):
    if path.is_symlink() or (path.exists() and path.read_bytes() != data):
        raise RuntimeError(f"Unexpected existing file: {path}")
    if not path.exists():
        with path.open("xb") as stream:
            stream.write(data)


def notice_text(path):
    data = path.read_bytes()
    if data.startswith((b"\xff\xfe", b"\xfe\xff")):
        return data.decode("utf-16")
    try:
        return data.decode("utf-8-sig")
    except UnicodeDecodeError:
        return data.decode("cp1252")


def notices():
    sources = {}
    with (ROOT / "Docs/Release/ThirdParty.csv").open() as stream:
        for row in csv.DictReader(stream):
            meta = row["Unreal metadata"]
            ref = row["Local reference"]
            # Use Microsoft's exact 1.24.3 distribution notices in place of
            # UE's 1.24.1 ONNX metadata. DirectML is a Windows backend.
            if not ref or "/Editor/" in meta or "/ThirdParty/Onnxruntime/" in meta or "DirectML" in meta:
                continue
            prefix, relative = ref.split("/", 1)
            base = {"Engine": ENGINE, "Rylra": ROOT}[prefix]
            src = (base / relative).resolve(strict=True)
            if not src.is_relative_to(base) or "Licenses" not in src.parts:
                raise ValueError(ref)
            sources[src.name] = src
    for filename in (
        "AndroidOpenSourceProject_License.txt", "AtomicQueue_License.txt", "Xatlas_License.txt",
        "mimalloc_License.txt", "nanoflann_v1.4.2.LICENSE.txt", "nanoflann_v1.5.5.LICENSE.txt",
    ):
        sources[filename] = ENGINE / "Source/ThirdParty/Licenses" / filename
    sections = []
    for label, path in sorted(sources.items(), key=lambda entry: entry[0].casefold()):
        text = notice_text(path)
        if not text.strip() or "\0" in text or str(Path.home()) in text:
            raise ValueError(label)
        sections.append("=" * 76 + "\n" + label + "\n" + "=" * 76 + "\n\n" + text)
    return "\n\n".join(sections).encode("utf-8"), list(sorted(sources))


def main():
    app = PAYLOAD / "Rylra.app"
    info = plistlib.loads((app / "Contents/Info.plist").read_bytes())
    if (info["CFBundleIdentifier"], info["CFBundleShortVersionString"], info["CFBundleVersion"]) != (
        "local.rylra.saltreach", "0.1.0", "61469031.0.35"
    ):
        raise RuntimeError("Review the player notes for this build")
    ort_path, = app.rglob("libonnxruntime.1.24.dylib")
    deps = subprocess.check_output(["otool", "-arch", "arm64", "-L", ort_path], text=True)
    if "@rpath/libonnxruntime.1.24.3.dylib" not in deps:
        raise RuntimeError("Recheck the ONNX Runtime version")
    dest = PAYLOAD / "Notices"
    dest.mkdir(exist_ok=True)
    (DIST / "Notices").mkdir(exist_ok=True)
    (DIST / "Checks").mkdir(exist_ok=True)
    for name, expected in ORT.items():
        target = "ONNX-Runtime-1.24.3-" + name
        source = DIST / "Notices" / target
        if not source.exists():
            url = "https://raw.githubusercontent.com/microsoft/onnxruntime/v1.24.3/" + name
            place(source, subprocess.check_output(["curl", "-fsS", "--max-time", "60", url]))
        data = source.read_bytes()
        if hashlib.sha256(data).hexdigest() != expected:
            raise RuntimeError("Unexpected Microsoft notice contents")
        place(dest / (target if target.endswith(".txt") else target + ".txt"), data)
    compiled, names = notices()
    place(dest / "Third-party notices.txt", compiled)
    published = json.loads((ROOT / "Saved/PlaytestHistory/Pre-0.2.1/Docs/Release/MacDistribution.json").read_text())["files"]
    for name in ("Start Here.txt", "Credits.txt", "Privacy.txt", "Playtest Terms.txt"):
        # This tool is pinned to the original release. Do not replace a
        # released file with a later template or silently accept changes.
        item = PAYLOAD / name
        data = (item if item.is_file() else HERE / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != published[name]["sha256"]:
            raise RuntimeError(f"Restore the archived player file for this release: {name}")
        place(item, data)
    (DIST / "Checks/notice-files.json").write_text(json.dumps(names, indent=2) + "\n")
    print("Staged", len(names), "component notices and both upstream ONNX files.")


if __name__ == "__main__":
    main()
