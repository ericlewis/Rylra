#!/usr/bin/env python3
"""Bundle a staged Linux server and its private launcher for transfer."""

import argparse
import gzip
import hashlib
import io
import os
from pathlib import Path
import re
import sys
import tarfile
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from host_camp import ROOT, linux_executable


def digest(stream):
    h = hashlib.sha256()
    for block in iter(lambda: stream.read(1024 * 1024), b""):
        h.update(block)
    return h.hexdigest()


def source(data):
    return io.BytesIO(data) if isinstance(data, bytes) else data.open("rb")


def staged_files(stage):
    """Match the two Unreal staging manifests and their IoStore sidecars."""
    linux_executable(stage)
    loose = "Manifest_NonUFSFiles_Linux.txt"
    cooked = "Manifest_UFSFiles_Linux.txt"

    def entries(manifest):
        return {line.partition("\t")[0] for line in (stage / manifest).read_text(encoding="utf-8-sig").splitlines() if line}

    paks = {name for name in entries(cooked) if name.startswith("Rylra/Content/Paks/") and name.endswith(".pak")}
    expected = entries(loose) | paks | {loose, cooked}
    for stem in {"Rylra/Content/Paks/global", *(name[:-4] for name in paks)}:
        expected.update((stem + ".utoc", stem + ".ucas"))
    files = {}
    for p in stage.rglob("*"):
        name = p.relative_to(stage).as_posix()
        if p.is_symlink() or not p.resolve().is_relative_to(stage):
            raise ValueError(f"Unexpected link in the stage: {name}")
        if p.is_dir() or p.name == ".DS_Store":
            continue
        if (not p.is_file() or name not in expected or "Saved" in p.relative_to(stage).parts or
                p.suffix.lower() in {".access", ".ready", ".invite", ".sav", ".log", ".key", ".pem", ".p12"} or
                any(c in name for c in "\r\n\\")):
            raise ValueError(f"Unexpected file in the stage: {name}")
        files[name] = p
    if expected != files.keys():
        raise ValueError(f"Missing staged files: {sorted(expected - files.keys())}")
    return files


def archive(stage, output):
    settings = (ROOT / "Config/DefaultGame.ini").read_text()
    match = re.search(r"(?m)^ProjectVersion=(\d+\.\d+\.\d+)$", settings)
    if not match:
        raise ValueError("Missing project version in DefaultGame.ini")
    version = match[1]
    prefix = f"Rylra-{version}-server"
    dest = output / (prefix + "-linux-x86_64.tar.gz")
    checksum = dest.with_name(dest.name + ".sha256")
    if dest.exists() or checksum.exists():
        raise FileExistsError("Choose a new output folder to preserve the previous transfer copy.")
    if output.is_relative_to(stage):
        raise ValueError("Keep transfer copies outside the staged game.")
    files = {"LinuxServer/" + name: p for name, p in staged_files(stage).items()}
    files["Tools/Rylra/host_camp.py"] = HERE.parent / "host_camp.py"
    files["START-HERE.txt"] = (HERE / "START-HERE.txt").read_bytes().replace(b"@VERSION@", version.encode())
    hashes = {}
    for name, file in files.items():
        with source(file) as stream:
            hashes[name] = digest(stream)
    files["SHA256SUMS"] = "".join(f"{hashes[n]}  {n}\n" for n in sorted(hashes)).encode()
    hashes["SHA256SUMS"] = hashlib.sha256(files["SHA256SUMS"]).hexdigest()
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as scratch:
        tmp = Path(scratch) / dest.name
        with tmp.open("xb") as raw, gzip.GzipFile(filename="", mode="wb", fileobj=raw, mtime=0, compresslevel=1) as compressed:
            with tarfile.open(fileobj=compressed, mode="w|", bufsize=1048576) as tar:
                for name, file in sorted(files.items()):
                    info = tarfile.TarInfo(prefix + "/" + name)
                    info.mode = 0o755 if isinstance(file, Path) and os.access(file, os.X_OK) else 0o644
                    info.size = file.stat().st_size if isinstance(file, Path) else len(file)
                    with source(file) as stream:
                        tar.addfile(info, stream)
        pending = {prefix + "/" + n: h for n, h in hashes.items()}
        with gzip.open(tmp) as compressed, tarfile.open(fileobj=compressed, mode="r|", bufsize=1048576) as tar:
            for item in tar:
                if not item.isfile() or digest(tar.extractfile(item)) != pending.pop(item.name, None):
                    raise ValueError(f"Failed to verify {item.name}")
            while compressed.read(1048576):
                pass  # Read through the gzip trailer to check the stream.
        if pending:
            raise ValueError(f"Archive omitted {len(pending)} files")
        with tmp.open("rb") as stream:
            sha = digest(stream)
        os.link(tmp, dest)
        with checksum.open("x") as out:
            out.write(f"{sha}  {dest.name}\n")
    print(f"Verified {len(files)} files in {dest}")
    print(sha)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path, help="Staged LinuxServer directory")
    parser.add_argument("--output", type=Path, help="Defaults to the directory containing LinuxServer")
    args = parser.parse_args()
    os.umask(0o077)
    try:
        archive(args.stage.resolve(), (args.output or args.stage.parent).resolve())
    except (OSError, ValueError, tarfile.TarError) as exc:
        sys.exit(str(exc))
