#!/usr/bin/env python3
"""Verify local Unreal content against this source revision without opening the editor."""

import hashlib
from pathlib import Path
import re
import sys


ROOT = Path(__file__).resolve().parents[2]


def verify(root, manifest):
    total = failures = 0
    files = set()
    for line in manifest.read_text(encoding="utf-8").splitlines():
        expected, separator, relative = line.partition("  ")
        path = root / relative
        if (not separator or not re.fullmatch("[a-f0-9]{64}", expected) or
                relative in files or not relative or "\\" in relative or
                Path(relative).is_absolute() or ".." in Path(relative).parts):
            raise ValueError(f"Invalid manifest entry on line {len(files)+1}")
        files.add(relative)
        try:
            if not path.is_file() or path.is_symlink() or not path.resolve().is_relative_to(root):
                raise ValueError("missing or outside the project")
            digest = hashlib.sha256()
            with path.open("rb") as stream:
                for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                    digest.update(chunk)
                    total += len(chunk)
            if digest.hexdigest() != expected:
                raise ValueError("checksum mismatch")
        except (OSError, ValueError) as exc:
            failures += 1
            if failures <= 10:
                print(f"{relative} ({exc})", file=sys.stderr)
    if not files:
        raise ValueError("The asset manifest is empty")
    if failures:
        print(f"{failures:,} of {len(files):,} assets missing or different", file=sys.stderr)
        return False
    print(f"Verified {len(files):,} files ({total:,} bytes)")
    return True


if __name__ == "__main__":
    sys.exit(0 if verify(ROOT, ROOT / "UnrealAssets.sha256") else 1)
