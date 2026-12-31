#!/usr/bin/env python3
"""Check documentation against Git so ignored local media cannot hide broken links."""

from html.parser import HTMLParser
import json
from pathlib import Path
import posixpath
import re
import subprocess
from urllib.parse import unquote, urlsplit


ROOT = Path(__file__).resolve().parents[2]


class PageLinks(HTMLParser):
    def __init__(self):
        super().__init__()
        self.targets = []

    def handle_starttag(self, tag, attrs):
        for key, value in attrs:
            if key in ("src", "href", "poster") and value:
                self.targets.append(value)


def main():
    paths = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT).decode().split("\0")
    tracked = {p for p in paths if p and (ROOT / p).is_file()}
    directories = {str(folder) for name in tracked for folder in Path(name).parents}
    missing = []
    checked = 0
    for name in sorted(tracked):
        page = Path(name)
        if page.suffix not in (".md", ".html", ".svg"):
            continue
        text = (ROOT / name).read_text()
        if page.suffix == ".md":
            links = re.findall(r"\]\(([^)\n]+)\)", text)
        else:
            doc = PageLinks()
            doc.feed(text)
            links = doc.targets + re.findall(r"""url\(["']?([^"')]+)""", text)
        if name == "Docs/Proof/Replay.html":
            script = (ROOT / page.parent / "checkpoints.js").read_text()
            route = json.loads(script.split("=", 1)[1].strip().removesuffix(";"))
            links.extend(f"Frames/{point['frame']:05d}.jpg" for point in route["stops"])
        for link in links:
            target = urlsplit(link)
            if target.scheme or target.netloc or not target.path:
                continue
            path = posixpath.normpath(posixpath.join(page.parent.as_posix(), unquote(target.path)))
            checked += 1
            if path not in tracked and path not in directories:
                missing.append(f"{name} → {path}")
    if missing:
        raise SystemExit("Missing from the checkout\n" + "\n".join(missing))
    print(f"Verified {checked} local references including all replay frames.")


if __name__ == "__main__":
    main()
