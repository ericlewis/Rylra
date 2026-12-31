#!/usr/bin/env python3
"""Index the Mac Shipping target's Unreal third-party metadata for human review."""

import argparse
import csv
from pathlib import Path
import re
import subprocess


ROOT = Path(__file__).resolve().parents[2]
ENGINE = Path("/Users/Shared/Epic Games/UE_5.9/Engine")
LICENSES = ENGINE / "Source/ThirdParty/Licenses"


def relative(path):
    for root, label in [(ENGINE, "Engine"), (ROOT, "Rylra")]:
        if path.is_relative_to(root):
            return str(label / path.relative_to(root))
    return path.name


def resolve_notice(path, metadata):
    # UE 5.9 includes XML, CSV-quoted XML and a handful of malformed records.
    # Keep missing or ambiguous matches explicit in the review sheet.
    match = re.search(r"<LicenseFolder>([^<]+)</LicenseFolder>", metadata, re.I)
    if match:
        value = match.group(1).strip().replace("\\", "/").lstrip("/").removeprefix("UE4/")
        for prefix, root in [("Engine/", ENGINE), ("Salt/", ROOT), ("Rylra/", ROOT)]:
            if value.startswith(prefix):
                candidate = (root / value[len(prefix):]).resolve()
                if candidate.is_relative_to(root) and candidate.is_file():
                    return "Referenced file", relative(candidate)
    # For example, oneTBB.tps points at the directory containing oneTBB_LICENSE.txt.
    stem = path.stem.casefold()
    matches = sorted(f for f in LICENSES.iterdir() if f.is_file() and
                     (f.stem.casefold() == stem or f.name.casefold() == stem + "_license.txt"))
    if len(matches) == 1:
        return "Filename match", relative(matches[0])
    return "Review", ""


def collect(log):
    seen = set()
    for line in log.splitlines():
        if not line.startswith("/") or ".tps" not in line:
            continue
        target, _, source = line.partition(" (redirect from ")
        path = Path(target)
        if not path.is_file() and source:
            path = Path(source.removesuffix(")"))
        if path in seen:
            continue
        seen.add(path)
        if not path.is_file():
            yield path.name, "Missing metadata", "", ""
            continue
        raw = path.read_text(encoding="utf-8-sig", errors="replace")
        match, local = resolve_notice(path, raw)
        link = re.search(r"<Eula>(https?://[^\s<>]+)</Eula>", raw, re.I)
        yield relative(path), match, local, link.group(1).replace("&amp;", "&") if link else ""


def main(args):
    if args.log:
        log = args.log.read_text(errors="replace")
    else:
        log = subprocess.check_output([str(ENGINE / "Build/BatchFiles/RunUAT.sh"),
            "ListThirdPartySoftware", f"-project={ROOT/'Rylra.uproject'}", "-noP4", "-unattended",
            "-utf8output", "-Target=Rylra Mac Shipping -Architecture=arm64"], cwd=ROOT, text=True)
    rows = sorted(collect(log))
    if "BUILD SUCCESSFUL" not in log or not rows:
        raise RuntimeError("Third-party inventory did not complete")
    with args.out.open("w", encoding="utf-8", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(["Unreal metadata", "License evidence", "Local reference", "Publisher URL in metadata"])
        writer.writerows(rows)
    print(len(rows), "metadata records,", sum(bool(row[2]) for row in rows), "local references")
    print("The search includes examples and editor assets. Reconcile with staged files before distributing.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--log", type=Path, help="Existing ListThirdPartySoftware output for this target")
    parser.add_argument("--out", type=Path, default=ROOT / "Docs/Release/ThirdParty.csv")
    main(parser.parse_args())
