#!/usr/bin/env python3
"""Load a private copy of a 15-minute coastal save twice in the Mac editor."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import time
import uuid

import host_camp
from smoke_shipping import read_float
from test_coop import launch_command, port_number
from test_online import FAILURES, ROOT, require


def fingerprint(path):
    return hashlib.sha256(path.read_bytes()).digest()


def run(options):
    source = options.fixture
    require(source.is_file() and not source.is_symlink(), "Choose a regular save file")
    original = source.read_bytes()
    require(original.startswith(b"GVAS") and b".OutlandsSaveGame\0" in original and
            b"L_CoastalSurvival\0" in original and b"/Script/SaltGame." not in original,
            "Expected a previous coastal world")
    slot = "Rylra_Automation_Coast_" + uuid.uuid4().hex[:16]
    report = ROOT / "Saved/Checks" / slot
    report.mkdir(mode=0o700, parents=True)
    print("Report", report, flush=True)
    saved = ROOT / "Saved/SaveGames" / (slot + ".sav")
    saved.parent.mkdir(parents=True, exist_ok=True)
    with saved.open("xb") as file:
        file.write(original)
    digest = hashlib.sha256(original).digest()
    runs = []
    try:
        for n in (1, 2):
            before = saved.read_bytes()
            hour = read_float(before, "TimeOfDayHours")
            remaining = read_float(before, "RemainingRunSeconds")
            require(remaining > 60 and abs((hour-8)*60+remaining-900) < 1, "Expected the earlier coastal day length")
            log = report / f"coast-{n}.log"
            args = launch_command(options, slot, port_number(), "/Game/Outlands/Maps/L_CoastalSurvival")
            args += ["-nullrhi", "-NoCrashReports", "-NoTraceServer", "-NoWrite", "-DisablePlugins=RemoteSession",
                     "-abslog=" + str(report / f"engine-{n}.log")]
            with log.open("xb") as output:
                proc = subprocess.Popen(args, cwd=ROOT, stdout=output, stderr=output)
            try:
                # A cold editor under build load can spend several minutes
                # loading modules before it even starts reading the map.
                until = time.monotonic() + 900
                match = None
                while time.monotonic() < until:
                    text = log.read_text(errors="replace")
                    match = re.search(r"\[Outlands save\] Restored " + slot + r": (\d+) buildings", text)
                    if match or proc.poll() is not None or FAILURES.search(text):
                        break
                    time.sleep(.5)
                require(match, "Failed to restore the original map")
                time.sleep(3)
            finally:
                if proc.poll() is None:
                    host_camp.stop_game(proc)
                try:
                    proc.wait(timeout=180)
                except subprocess.TimeoutExpired:
                    # Never move the disposable slot while its writer is alive.
                    proc.kill()
                    proc.wait()
                    raise
            text = log.read_text(errors="replace")
            require(proc.returncode == 0 and not FAILURES.search(text), "Editor failed during save or exit")
            imported = "Imported previous OutlandsSaveGame" in text
            require(imported == (n == 1), "Expected only the first load to require migration")
            after = saved.read_bytes()
            require(after != before and b"/Script/SaltGame.OutlandsSaveGame\0" in after, "Missing upgraded save")
            elapsed = remaining - read_float(after, "RemainingRunSeconds")
            advanced = (read_float(after, "TimeOfDayHours") - hour) * 60
            require(0 < elapsed < 60 and abs(advanced - elapsed) < 1, "Clock jumped on reload")
            require(fingerprint(source) == digest, "Original save changed during the test")
            runs.append(dict(loaded=True, imported=imported, buildings=int(match[1]), saved=True,
                             elapsed_seconds=round(elapsed, 2), clock_delta_minutes=round(advanced, 2), exit=proc.returncode))
            print("Pass", n, runs[-1], flush=True)
        require(runs[0]["buildings"] == runs[1]["buildings"], "Lost construction on reload")
        result = dict(passed=True, map="L_CoastalSurvival", original_unchanged=True, runs=runs)
        (report / "coast.json").write_text(json.dumps(result, indent=2) + "\n")
    finally:
        if saved.exists():
            saved.rename(report / saved.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", type=Path)
    parser.set_defaults(app=None)
    os.umask(0o077)
    run(parser.parse_args())
