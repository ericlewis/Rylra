#!/usr/bin/env python3
"""Stage a local Apple silicon review copy. No Developer ID, network or distribution steps."""

import argparse
import hashlib
import json
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import zipfile


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "Binaries/Mac/Rylra-Mac-Shipping.app"
SHIPPING_STAGE = ROOT / "Saved/ShippingStage/Mac"
ENTITLEMENTS = ROOT / "Build/Mac/Resources/Sandbox.Server.entitlements"
PROJECT_VERSION = re.search(r"(?m)^ProjectVersion=(\S+)", (ROOT / "Config/DefaultGame.ini").read_text()).group(1)


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def capture(*cmd):
    return subprocess.check_output(cmd, stderr=subprocess.DEVNULL).decode().strip()


def signature(bundle):
    return plistlib.loads(subprocess.check_output(
        ["codesign", "--display", "--entitlements", "-", "--xml", bundle], stderr=subprocess.DEVNULL))


def uuid(binary):
    return capture("xcrun", "dwarfdump", "--uuid", binary).split()[1]


def digest(path):
    result = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(8 * 1024 * 1024), b""):
            result.update(chunk)
    return result.hexdigest()


def verify_cooked_content(bundle):
    # Xcode can stage a newly linked binary with the last Development cook.
    manifest = (SHIPPING_STAGE / "Manifest_UFSFiles_Mac.txt").read_text(encoding="utf-8-sig")
    paths = {line.partition("\t")[0] for line in manifest.splitlines()}
    for asset in ("Rylra/Maps/L_MeadowReach.umap", "Rylra/FieldUI/T_MeadowApproach.uasset"):
        require("Rylra/Content/" + asset in paths, f"Shipping cook is missing {asset}")
    staged = SHIPPING_STAGE / "Rylra/Content/Paks"
    bundled = bundle / "Contents/UE/Rylra/Content/Paks"
    names = sorted(p.name for p in staged.iterdir())
    require(names and names == sorted(p.name for p in bundled.iterdir()), "Shipping containers differ")
    hashes = {}
    for name in names:
        hashes[name] = digest(staged / name)
        require(digest(bundled / name) == hashes[name], f"Wrong cooked data for {name}")
    return hashes


def audit(bundle):
    contents = bundle / "Contents"
    info = plistlib.loads((contents / "Info.plist").read_bytes())
    exe = contents / "MacOS" / info["CFBundleExecutable"]
    require(exe.name == "Rylra-Mac-Shipping", "Expected Shipping target")
    require(uuid(exe) == uuid(ROOT / "Binaries/Mac" / exe.name), "Stale executable")
    require(info["CFBundleShortVersionString"] == PROJECT_VERSION, "Wrong Mac marketing version")
    require(info["CFBundleDisplayName"] == "Rylra" and info.get("NSLocalNetworkUsageDescription"),
            "Missing app name or local network usage description")
    require(not info.get("NSAppTransportSecurity", {}).get("NSAllowsArbitraryLoads"),
            "Remove the blanket App Transport Security exception")
    require(capture("lipo", "-archs", exe) == "arm64", "Expected Apple silicon executable")
    require(signature(bundle) == plistlib.loads(ENTITLEMENTS.read_bytes()), "Unexpected sandbox privileges")
    subprocess.run(["codesign", "--verify", "--deep", "--strict", "--verbose=1", bundle], check=True)
    root = contents / "UE"
    paks = root / "Rylra/Content/Paks"
    require((paks / "global.utoc").is_file() and (paks / "pakchunk0-Mac.ucas").is_file() and
            (paks / "pakchunk0-Mac.pak").is_file(), "Missing packaged world")
    require((root / "NOTICES.txt").is_file(), "Missing Unreal notices")
    relative = []
    dylibs = []
    size = 0
    for item in contents.rglob("*"):
        if item.is_symlink():
            require(item.resolve().is_relative_to(bundle.resolve()), "Link outside bundle")
        if not item.is_file():
            continue
        size += item.stat().st_size
        require(item.suffix.lower() not in {".sav", ".log", ".cpp", ".h", ".uasset", ".umap", ".p12", ".p8", ".key", ".py"},
                f"Unexpected private or uncooked file {item.name}")
        if item.suffix == ".dylib":
            dylibs.append(str(item.relative_to(contents)))
        relative.append(str(item.relative_to(contents)))
    return {"version": PROJECT_VERSION, "configuration": "Shipping", "arch": "arm64",
            "minimum_os_from_bundle": info.get("LSMinimumSystemVersion"), "bundle_id": info["CFBundleIdentifier"],
            "build": info["CFBundleVersion"], "uuid": uuid(exe), "entitlements": signature(bundle),
            "bytes": size, "files": len(relative), "packed_content": sorted(p.name for p in paks.iterdir()),
            "native_libraries": sorted(dylibs), "signature": "ad hoc, local review only",
            "notarized": False, "published": False}


def archive_bundle(bundle):
    out = bundle.with_name(f"Rylra-{PROJECT_VERSION}-mac-arm64-local.zip")
    require(not out.exists(), f"Archive already exists at {out}")
    # Asset archives are already compressed. Zip64 is needed for the main IoStore container.
    files = sorted(p for p in bundle.rglob("*") if p.is_file())
    required = sum(p.stat().st_size for p in files) + 2 * 1024**3
    require(shutil.disk_usage(bundle.parent).free > required, "Insufficient free space for local zip")
    with zipfile.ZipFile(out, "x", allowZip64=True) as archive:
        for item in files:
            require(not item.is_symlink(), "Use ditto for symlinks")
            method = zipfile.ZIP_STORED if item.suffix in {".ucas", ".pak"} else zipfile.ZIP_DEFLATED
            archive.write(item, str(item.relative_to(bundle.parent)), compress_type=method, compresslevel=5)
    with zipfile.ZipFile(out) as archive:
        require(archive.testzip() is None and len(archive.infolist()) == len(files), "Archive integrity failed")
        executable = archive.getinfo("Rylra.app/Contents/MacOS/Rylra-Mac-Shipping")
        require(executable.external_attr >> 16 & 0o111, "Executable flag missing")
    out.with_suffix(".zip.sha256").write_text(f"{digest(out)}  {out.name}\n")
    print(out)


def main(args):
    require(SOURCE.is_dir(), "Package Rylra Mac Shipping first")
    binary_time = (ROOT / "Binaries/Mac/Rylra-Mac-Shipping").stat().st_mtime_ns
    modules = json.loads((ROOT / "Rylra.uproject").read_text())["Modules"]
    runtime = [ROOT / "Source" / module["Name"] for module in modules if module["Type"] == "Runtime"]
    require(runtime and all(folder.is_dir() for folder in runtime), "Missing runtime module sources")
    newer = [p.name for folder in runtime for p in folder.rglob("*") if p.is_file()
             and p.suffix in (".h", ".cpp", ".cs") and p.stat().st_mtime_ns > binary_time]
    require(not newer, f"Rebuild Shipping before staging. Newer sources include {newer[:4]}")
    # Work exclusively in a new folder. Leave both the Xcode product and the user's app intact.
    require(re.fullmatch(r"[A-Za-z0-9_-]+", args.label), "Choose a short alphanumeric label")
    stage = ROOT / "Saved/Playtest" / (PROJECT_VERSION + "-" + args.label)
    stage.mkdir(parents=True)
    bundle = stage / "Rylra.app"
    expected = plistlib.loads(ENTITLEMENTS.read_bytes())
    current = signature(SOURCE)
    require(all(current.get(k) == v for k, v in expected.items()), "Rebuild with shipping server entitlements")
    require(not set(current) - set(expected) - {"com.apple.security.get-task-allow"}, "Review additional entitlements")
    subprocess.run(["cp", "-cR", SOURCE, bundle], check=True)
    subprocess.run(["codesign", "--force", "--sign", "-", "--timestamp=none", "--entitlements", ENTITLEMENTS, bundle], check=True)
    report = audit(bundle)
    hashes = verify_cooked_content(bundle)
    (stage / "ShippingPaks.json").write_text(json.dumps(hashes, indent=2) + "\n")
    (stage / "verification.json").write_text(json.dumps(report, indent=2) + "\n")
    print(bundle)
    if args.archive:
        archive_bundle(bundle)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("label", help="New local candidate label, such as rc1")
    parser.add_argument("--archive", action="store_true", help="Create and test a local review ZIP")
    main(parser.parse_args())
