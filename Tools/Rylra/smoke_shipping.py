#!/usr/bin/env python3
"""Boot a real Mac Shipping app twice and verify clock and survival continuity."""

import argparse
import ipaddress
import json
from pathlib import Path
import plistlib
import struct
import subprocess
import time
import uuid

ROOT = Path(__file__).resolve().parents[2]


def read_float(data, key):
    # This reads the tagged float representation from this project's UE 5.9 saves.
    tag = key.encode() + b"\0" + struct.pack("<i", 14) + b"FloatProperty\0" + struct.pack("<iiB", 0, 4, 0)
    if data.count(tag) != 1:
        raise RuntimeError(f"Missing or ambiguous save property {key}")
    return struct.unpack_from("<f", data, data.index(tag) + len(tag))[0]


def sample_sockets(pid):
    # Only query our own review process. Record counts, never addresses or payloads.
    result = subprocess.run(["/usr/sbin/lsof", "-nP", "-a", "-p", str(pid), "-i", "-Fn"],
                            text=True, capture_output=True, timeout=8)
    if result.returncode not in (0, 1) or (result.returncode and result.stderr):
        return None
    names = [line[1:] for line in result.stdout.splitlines() if line.startswith("n")]
    peers = [name.split("->", 1)[1].split()[0].rsplit(":", 1)[0].strip("[]") for name in names if "->" in name]
    external = 0
    for name in peers:
        try:
            addr = ipaddress.ip_address(name)
            external += int(not addr.is_loopback)
        except ValueError:
            return None
    return len(names), external


def loaded_libraries(app, pid):
    """Verify the running app isn't finding its packaged libraries in the local UE installation."""
    bundled = {p.name for p in app.rglob("*.dylib")}
    files = subprocess.check_output(["/usr/sbin/lsof", "-nP", "-a", "-p", str(pid), "-d", "txt", "-Fn"],
                                    text=True, timeout=10)
    loaded = set()
    for entry in files.splitlines():
        if not entry.startswith("n/") or not entry.endswith(".dylib"):
            continue
        path = Path(entry[1:]).resolve()
        if path.name in bundled:
            if not path.is_relative_to(app):
                raise RuntimeError(f"Loaded {path.name} outside the Shipping bundle")
            loaded.add(path.name)
    if not loaded:
        raise RuntimeError("Could not verify any packaged libraries in the running game")
    return sorted(loaded)


def run(app):
    info = plistlib.loads((app / "Contents/Info.plist").read_bytes())
    exe = app / "Contents/MacOS" / info["CFBundleExecutable"]
    if exe.name != "Rylra-Mac-Shipping" or info["CFBundleIdentifier"] != "local.rylra.saltreach":
        raise ValueError("Expected Rylra Mac Shipping")
    subprocess.run(["codesign", "--verify", "--strict", "--deep", app], check=True)
    slot = "Rylra_Automation_Shipping_" + uuid.uuid4().hex
    report = ROOT / "Saved/Checks" / slot
    report.mkdir(parents=True)
    saved = (Path.home() / "Library/Containers/local.rylra.saltreach/Data/Library/Application Support/Epic/Rylra/Saved/SaveGames"
             / (slot + ".sav"))
    if saved.exists():
        raise RuntimeError("Expected a new test slot")
    print("Report", report, flush=True)
    build_id = subprocess.check_output(["xcrun", "dwarfdump", "--uuid", exe], text=True).split()[1]
    evidence = {"target": exe.name, "version": info["CFBundleShortVersionString"], "uuid": build_id, "passes": []}
    for name in ("fresh", "reload"):
        start = time.monotonic()
        previous = saved.stat().st_mtime_ns if saved.exists() else 0
        command = [str(exe), "-unattended", "-NoSplash", "-NoWrite", "-windowed", "-ResX=1280", "-ResY=800",
                   "-NoAudioOutput", "-NoTrace", "-NoFileInfo", "-MULTIHOME=127.0.0.1",
                   "-OutlandsSaveSlot=" + slot]
        with (report / (name+".log")).open("wb") as output:
            game = subprocess.Popen(command, cwd=ROOT, stdout=output, stderr=subprocess.STDOUT)
        print(name, game.pid, flush=True)
        samples = []
        last_sample = 0.0
        try:
            while game.poll() is None and time.monotonic()-start < 240:
                if time.monotonic()-last_sample > 3.0:
                    last_sample = time.monotonic()
                    sample = sample_sockets(game.pid)
                    if sample is not None:
                        samples.append(sample)
                if saved.exists() and saved.stat().st_mtime_ns > previous and saved.stat().st_size > 2048:
                    break
                time.sleep(1)
            else:
                raise RuntimeError("Shipping app exited early or did not autosave")
            time.sleep(5)
            if game.poll() is not None:
                raise RuntimeError("Shipping app exited unexpectedly")
            libraries = loaded_libraries(app, game.pid)
        finally:
            # UE's Mac termination handler requests a regular engine shutdown.
            if game.poll() is None:
                game.terminate()
                try:
                    game.wait(timeout=90)
                except subprocess.TimeoutExpired:
                    game.kill()
                    game.wait()
        if game.returncode != 0:
            raise RuntimeError(f"Unexpected game exit {game.returncode}")
        data = saved.read_bytes()
        if not data.startswith(b"GVAS") or b"L_MeadowReach" not in data or b"OutlandsSaveGame" not in data:
            raise RuntimeError("Wrong world or unexpected save type")
        result = {"run": name, "exit": game.returncode, "elapsed": round(time.monotonic()-start, 1),
                  "hour": read_float(data, "TimeOfDayHours"), "food": read_float(data, "Food"),
                  "water": read_float(data, "Water"), "bytes": len(data),
                  "loaded_bundle_libraries": libraries,
                  "socket_samples": len(samples), "peak_ip_sockets": max((s[0] for s in samples), default=None),
                  "peak_non_loopback_peer_sockets": max((s[1] for s in samples), default=None)}
        evidence["passes"].append(result)
        print(result, flush=True)
    first, second = evidence["passes"]
    if not (second["hour"] > first["hour"] and second["food"] < first["food"] and second["water"] < first["water"]):
        raise RuntimeError("Second session did not continue the first day's clock and vitals")
    evidence["passed"] = True
    (report/"shipping.json").write_text(json.dumps(evidence, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    run(parser.parse_args().app.resolve())
