"""Check the packaged Mac playtest and compare a fetched itch.io build with it."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import stat
import subprocess
import zipfile

from prepare_download import PAYLOAD, ROOT


def require(condition, description):
    if not condition:
        raise RuntimeError(description)


def output(*command):
    return subprocess.check_output(command, stderr=subprocess.STDOUT, text=True).strip()


def stream_hash(source):
    result = hashlib.sha256()
    for data in iter(lambda: source.read(8 * 1024 * 1024), b""):
        result.update(data)
    return result.hexdigest()


def sha256(path):
    with path.open("rb") as source:
        return stream_hash(source)


def verify_zip(path, files):
    """Check the browser archive against the verified Butler tree without extracting 8 GB."""
    folders = {p.as_posix() + "/" for name in files for p in Path(name).parents if p.parts}
    with zipfile.ZipFile(path) as archive:
        names = archive.namelist()
        require(len(set(names)) == len(names), "Duplicate ZIP entries")
        require(set(names) - folders == set(files), "Unexpected ZIP contents")
        for entry in archive.infolist():
            name = entry.filename
            mode = entry.external_attr >> 16
            if entry.is_dir():
                require(stat.S_IFMT(mode) in (0, stat.S_IFDIR) and not entry.file_size, f"Invalid folder: {name}")
                continue
            expected = files[name]
            require(stat.S_IFMT(mode) in (0, stat.S_IFREG), f"Unexpected ZIP file type: {name}")
            require(entry.file_size == expected["bytes"], f"Wrong ZIP file size: {name}")
            require(bool(mode & 0o111) == expected["executable"], f"Wrong ZIP executable flag: {name}")
            with archive.open(entry) as source:
                require(stream_hash(source) == expected["sha256"], f"Wrong ZIP file hash: {name}")
    print(f"Verified {len(files)} browser ZIP files, their CRCs, hashes and executable flags.")
    print(f"{sha256(path)}  {path.name}")


def manifest(directory):
    paths = {}
    for path in sorted(directory.rglob("*")):
        name = path.relative_to(directory).as_posix()
        require(not path.is_symlink(), f"Unexpected link in download: {name}")
        if path.is_dir():
            continue
        require(path.is_file(), f"Unexpected file type: {name}")
        paths[name] = {"bytes": path.stat().st_size, "sha256": sha256(path),
                       "executable": bool(path.stat().st_mode & 0o111)}
    return paths


def verify(directory):
    app = directory / "Rylra.app"
    require({p.name for p in directory.iterdir()} == {
        "Rylra.app", "Start Here.txt", "Playtest Terms.txt", "Privacy.txt", "Credits.txt", "Notices"
    }, "Unexpected top-level files in the playtest")
    contents = app / "Contents"
    info = plistlib.loads((contents / "Info.plist").read_bytes())
    reviewed = json.loads((ROOT / "Docs/Release/MacCandidate.json").read_text())
    for key, reference in (("CFBundleIdentifier", "bundle_id"), ("CFBundleVersion", "build"),
                           ("CFBundleShortVersionString", "version")):
        require(info[key] == reviewed[reference], f"Wrong {key}")
    # Audit the published release against its immutable receipt, even after
    # the current target and credit templates have changed.
    published = json.loads((ROOT / "Saved/PlaytestHistory/Pre-0.2.1/Docs/Release/MacDistribution.json").read_text())["files"]
    executable, = [Path(name).name for name in published if name.startswith("Rylra.app/Contents/MacOS/")
                   and name.endswith("-Mac-Shipping")]
    binary = contents / "MacOS" / executable
    require(info["CFBundleExecutable"] == executable and os.access(binary, os.X_OK), "Invalid Shipping executable")
    require(output("lipo", "-archs", binary) == "arm64", "Expected Apple silicon")
    require(output("xcrun", "dwarfdump", "--uuid", binary).split()[1] == reviewed["uuid"], "Wrong executable")
    require(info.get("NSLocalNetworkUsageDescription") and
            not info.get("NSAppTransportSecurity", {}).get("NSAllowsArbitraryLoads"), "Network settings changed")
    unexpected = [p.name for p in app.rglob("*") if p.suffix.lower() == ".dsym"]
    require(not unexpected, "Debug symbols found in the app")
    permissions = subprocess.check_output(["codesign", "-d", "--entitlements", "-", "--xml", app],
                                          stderr=subprocess.DEVNULL)
    require(plistlib.loads(permissions) == reviewed["entitlements"], "Unexpected Mac entitlements")
    libs = sorted(contents.rglob("*.dylib"))
    require([p.relative_to(contents).as_posix() for p in libs] == reviewed["native_libraries"],
            "Native library list has changed")
    output("codesign", "--verify", "--strict", "--deep", "--all-architectures", app)
    for item in [app, *libs]:
        output("codesign", "--verify", "--strict", "--all-architectures", item)
        detail = output("codesign", "-dvvv", item)
        for token in ("Authority=Developer ID Application:", "TeamIdentifier=F9PGNEMEHU", "Timestamp=", "(runtime)"):
            require(token in detail, f"Missing {token} for {item.name}")
    output("xcrun", "stapler", "validate", app)
    assessment = output("spctl", "--assess", "--type", "execute", "--verbose=4", app)
    require("Notarized Developer ID" in assessment, "Gatekeeper did not confirm notarization")
    output("syspolicy_check", "distribution", app)
    hashes = manifest(directory)
    roles = ("Start Here.txt", "Credits.txt", "Playtest Terms.txt", "Privacy.txt")
    for name in roles:
        require(hashes[name]["sha256"] == published[name]["sha256"], f"Unexpected {name}")
    prefix = "Rylra.app/Contents/UE/Rylra/Content/Paks/"
    data = {k.removeprefix(prefix): v["sha256"] for k, v in hashes.items() if k.startswith(prefix)}
    require(data == json.loads((ROOT / "Docs/Release/ShippingPaks.json").read_text()), "Wrong cooked content")
    for name in hashes:
        require(Path(name).suffix.lower() not in {".sav", ".log", ".uasset", ".umap", ".cpp", ".h", ".py",
                                                 ".p8", ".p12", ".key", ".uproject"},
                f"Unexpected file in download: {name}")
    print(f"Verified {len(hashes)} files, {len(libs)} libraries and {len(data)} cooked containers.")
    print("Stapled ticket, Developer ID, Gatekeeper and distribution checks passed.")
    return {"version": reviewed["version"], "build": reviewed["build"], "uuid": reviewed["uuid"],
            "notarized": True, "gatekeeper": "Notarized Developer ID", "files": hashes}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, nargs="?", default=PAYLOAD)
    parser.add_argument("--compare", type=Path, help="Require an exact match with an earlier manifest")
    parser.add_argument("--zip", type=Path, help="Also compare the browser ZIP with the verified Butler directory")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    result = verify(args.directory.resolve())
    if args.compare:
        expected = json.loads(args.compare.read_text())
        diff = [k for k in set(result["files"]) | set(expected["files"])
                if expected["files"].get(k) != result["files"].get(k)]
        require(not diff and result == expected, f"Changed files in the download: {sorted(diff)}")
        print("All files and executable flags match the selected manifest.")
    if args.zip:
        verify_zip(args.zip, result["files"])
    if args.out:
        with args.out.open("x") as dest:
            json.dump(result, dest, indent=2)
            dest.write("\n")


if __name__ == "__main__":
    main()
