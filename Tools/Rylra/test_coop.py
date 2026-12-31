#!/usr/bin/env python3
"""Run real Rylra processes on loopback. All player and world saves are disposable."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import socket
import struct
import subprocess
import time
import uuid


ROOT = Path(__file__).resolve().parents[2]
EDITOR = Path("/Users/Shared/Epic Games/UE_5.9/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor")
TAG = "Rylra_Automation_" + uuid.uuid4().hex
REPORT = ROOT / "Saved" / "Checks" / TAG
RESULT = {"slot": TAG, "runs": [], "passed": False}
ACTIVE = []


def saved_folder(options):
    return (Path.home() / "Library/Containers/local.rylra.saltreach/Data/Library/Application Support/Epic/Rylra/Saved"
            if options.app else ROOT / "Saved")


def port_number():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def launch_command(options, slot, port, level=None):
    if options.app:
        contents = options.app.resolve() / "Contents"
        name = plistlib.loads((contents / "Info.plist").read_bytes())["CFBundleExecutable"]
        if not name.isalnum():
            raise ValueError("Expected a Development bundle.")
        command = [str(contents / "MacOS" / name)]
    else:
        command = [str(EDITOR), str(ROOT / "Rylra.uproject")]
    if level:
        command.append(level)
    if not options.app:
        command.append("-game")
    return command + [
        "-OutlandsSaveSlot=" + slot, "-port=" + str(port), "-MULTIHOME=127.0.0.1",
        "-unattended", "-nop4", "-nosplash", "-NoLiveCoding", "-NoTrace", "-NoFileInfo", "-Multiprocess",
        "-NoSteam", "-NoEOS", "-nosound", "-NoVoice", "-NoUDPTransport", "-NoMessaging", "-NoRemoteSession",
        "-stdout", "-FullStdOutLogOutput", "-ExecCmds=t.MaxFPS 30",
        "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False",
        "-ini:Engine:[/Script/RemoteSession.RemoteSessionSettings]:bAutoHostWithGame=False",
    ]


class Game:
    def __init__(self, options, scenario, invite=None):
        self.scenario = scenario
        self.log = REPORT / (scenario + ".log")
        self.host = invite is None
        slot = TAG + ("_" + scenario if options.crew else "_host" if self.host else "_visitor")
        self.captures = saved_folder(options) / "Checks" / slot if options.render else None
        command = launch_command(options, slot, port_number())
        command += ["-gauntlet=RylraCoopTestController", "-gauntlet.tickrate=0.1", "-RylraScenario=" + scenario]
        if options.render:
            command += ["-windowed", "-ResX=1280", "-ResY=800", "-sm6", "-RylraCapture"]
        else:
            command += ["-nullrhi"]
        if invite:
            command += ["-RylraTestInvite=" + invite]
        if not options.app:
            command += ["-abslog=" + str(REPORT / (scenario + "-engine.log"))]
        print("Starting", scenario, flush=True)
        with self.log.open("wb") as output:
            self.proc = subprocess.Popen(command, cwd=ROOT, stdout=output, stderr=subprocess.STDOUT)
        ACTIVE.append(self)

    def output(self):
        return self.log.read_text(errors="replace")

    def wait_for(self, pattern, timeout=300):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            log = self.output()
            match = re.search(pattern, log)
            if match:
                return match
            if self.proc.poll() is not None or "[coop-test] FAIL" in log or "Fatal error:" in log or "=== Critical error:" in log:
                break
            time.sleep(.5)
        raise RuntimeError(f"Missing {pattern} in {self.log}")

    def finish(self):
        self.wait_for(r"\[coop-test\] PASS ")
        result = self.proc.wait(timeout=90)
        log = self.output()
        problems = [line[:250] for line in log.splitlines() if re.search(
            r"\]Log\w+: Error:|Fatal error:|Ensure condition failed|Unhandled Exception|\[coop-test\] FAIL|LogNet(?:Serialization|PackageMap)?: Warning:|"
            r"SpawnActor failed because of collision.*B_Hero_|No owning connection|missing usage flag|"
            r"Invalid material \[|Failed to compile Material|Critical error:", line)]
        if self.scenario == "Reject":
            # Unreal treats the intended server refusal as an error. Require the
            # specific refusal and the in-game return-to-solo check together.
            expected = [p for p in problems if "LogNet:" in p and "PendingConnectionFailure" in p
                        and "invitation has expired or is incorrect" in p]
            if not expected:
                raise RuntimeError("The wrong-code test did not reach the host")
            problems = [p for p in problems if p not in expected]
        if self.scenario == "Duplicate":
            # A saved player can have only one live connection. The game test
            # also requires its specific notice after returning to solo.
            refusal = "FailureType = FailureReceived, ErrorString = This player has already joined."
            expected = [p for p in problems if "LogNet: Error:" in p and refusal in p]
            if len(expected) != 1 or "PASS Duplicate step=1 Duplicate pass refused with visible reason" not in log:
                raise RuntimeError("Duplicate visitor did not receive the server refusal")
            # UE 5.9 can report the ensuing disconnect in the same driver and
            # frame. Keep unrelated network errors, including any later loss.
            close = expected[0].replace(refusal, "FailureType = ConnectionLost, ErrorString = Your connection to the host has been lost.")
            warning = expected[0].partition("LogNet:")[0] + "LogNet: Warning: Network Failure: GameNetDriver[FailureReceived]: This player has already joined."
            problems = [p for p in problems if p not in (expected[0], warning, close)]
        steps = re.findall(r"\[coop-test\] (?!INVITE)(.*)", log)
        report = {"role": self.scenario, "exit": result, "checks": steps, "problems": problems[:10]}
        if self.captures:
            images = sorted(self.captures.glob(self.scenario + "-*.png"))
            if not images:
                raise RuntimeError(f"No rendered frames at {self.captures}")
            for source in images:
                shutil.copyfile(source, REPORT / source.name)
            report["captures"] = [p.name for p in images]
        RESULT["runs"].append(report)
        if result != 0 or problems:
            raise RuntimeError(f"Runtime failure in {self.log} {problems[:3]}")
        print(self.scenario, "passed", len(steps), "checks", flush=True)


def substitute_last_generation(options, host):
    # Use only our freshly generated host files. Preserve the original for inspection.
    save_root = saved_folder(options) / "SaveGames"
    solo = save_root / (TAG + "_host.sav")
    generations = [save_root / (TAG + "_host_Friends" + suffix + ".sav") for suffix in ("", "_B")]
    if not all(p.is_file() and not p.is_symlink() for p in [*generations, solo]):
        raise RuntimeError("Both automation generations and the test solo file must exist")
    if any(b"RylraCoopSave" not in p.read_bytes() for p in generations):
        raise RuntimeError("Unexpected save class in automation world")
    last = max(generations, key=lambda p: p.stat().st_mtime_ns)
    archive = last.with_suffix(".saved")
    if archive.exists() or "PASS Host " not in host.output():
        raise RuntimeError("Expected a completed host test on a new world")
    last.rename(archive)
    shutil.copyfile(solo, last)
    RESULT["recovery_fixture"] = "Replaced the newest test generation with an incompatible solo save"


def check_blocked_writes(options):
    # Both new camp slots contain a valid solo save, never the player's own data.
    folder = saved_folder(options) / "SaveGames"
    solo = (folder / (TAG + "_host.sav")).read_bytes()
    if b"OutlandsSaveGame" not in solo:
        raise RuntimeError("Missing solo fixture")
    slot = TAG + "_incompatible"
    pair = [folder / (slot + "_Friends" + suffix + ".sav") for suffix in ("", "_B")]
    for target in pair:
        with target.open("xb") as stream:
            stream.write(solo)
    port = port_number()
    cmd = launch_command(options, slot, port, "/Game/Rylra/Maps/L_MeadowReach?listen")
    cmd += ["-nullrhi", "-seconds=14"]
    log = REPORT / "incompatible.log"
    with log.open("wb") as stream:
        game = subprocess.run(cmd, cwd=ROOT, stdout=stream, stderr=subprocess.STDOUT, timeout=150)
    text = log.read_text(errors="replace")
    expected = hashlib.sha256(solo).digest()
    checks = {"exit": game.returncode, "listen_only_on_loopback": f"bind address: 127.0.0.1:{port}" in text,
              "writes_blocked": f"Both generations of {slot}_Friends are unreadable. Writes blocked." in text,
              "hashes_preserved": all(hashlib.sha256(p.read_bytes()).digest() == expected for p in pair),
              "no_empty_world_save": "[Outlands save] Saved " not in text,
              "no_crash": not any(x in text for x in ("Critical error", "Fatal error:", "Ensure condition failed"))}
    checks["pass"] = game.returncode == 0 and all(v for k, v in checks.items() if k != "exit")
    (REPORT / "preservation.json").write_text(json.dumps(checks, indent=2) + "\n")
    if not checks["pass"]:
        raise RuntimeError(f"Incompatible camp recovery failed in {log}")
    print("Both incompatible generations remained unchanged", flush=True)


def read_crew_snapshot(data):
    """Read just the UE 5.9 tagged inventory maps written by this test fixture."""
    def name(value):
        raw = value.encode("ascii") + b"\0"
        return struct.pack("<i", len(raw)) + raw

    def stacks(prop):
        header = (name(prop) + name("MapProperty") + struct.pack("<i", 2) +
                  name("NameProperty") + struct.pack("<i", 0) + name("IntProperty") + struct.pack("<i", 0))
        for match in re.finditer(re.escape(header), data):
            length, flags, removed, count = struct.unpack_from("<iBii", data, match.end())
            pos = match.end() + 13
            if flags or removed or not 0 < count < 64:
                raise RuntimeError("Unexpected stack format")
            items = {}
            for _ in range(count):
                size = struct.unpack_from("<i", data, pos)[0]
                pos += 4
                if not 1 < size <= 256 or data[pos + size - 1] != 0:
                    raise RuntimeError("Unexpected item name")
                item = data[pos:pos + size - 1].decode("ascii")
                pos += size
                value = struct.unpack_from("<i", data, pos)[0]
                pos += 4
                if item in items or value < 0:
                    raise RuntimeError("Duplicate or negative stack in crew save")
                items[item] = value
            if pos != match.end() + 5 + length:
                raise RuntimeError("Unexpected inventory length")
            yield {item: value for item, value in items.items() if value}

    tag = name("Generation") + name("Int64Property") + struct.pack("<iiB", 0, 8, 0)
    modules = json.loads((ROOT / "Rylra.uproject").read_text())["Modules"]
    runtime, = [item["Name"] for item in modules if item["Type"] == "Runtime"]
    save_class = f"/Script/{runtime}.RylraCoopSave".encode("ascii")
    if not data.startswith(b"GVAS") or save_class not in data or data.count(tag) != 1:
        raise RuntimeError("Wrong crew save type")
    generation = struct.unpack_from("<q", data, data.index(tag) + len(tag))[0]
    packs, crates = list(stacks("Inventory")), list(stacks("Items"))
    if (len(packs) != 4 or sorted(pack.get("Timber", 0) for pack in packs) != [0, 0, 0, 1]
            or sum(pack.get("Dressing", 0) for pack in packs) != 1 or crates != [{"Dressing": 3}]
            or any(pack.get("Ration") != 1 or pack.get("Water") != 1 for pack in packs)):
        raise RuntimeError("Items duplicated or lost across the four saved packs and storage")
    return {"generation": generation, "sha256": hashlib.sha256(data).hexdigest(),
            "positive_pack_stacks": packs, "positive_crate_stacks": crates}


def check_crew_saves(options):
    snapshots = []
    for suffix in ("", "_B"):
        path = saved_folder(options) / "SaveGames" / (TAG + "_HostCrew_Friends" + suffix + ".sav")
        if not path.is_file() or path.is_symlink():
            raise RuntimeError("Missing disposable camp generation")
        snapshots.append(read_crew_snapshot(path.read_bytes()))
    if abs(snapshots[0]["generation"] - snapshots[1]["generation"]) != 1:
        raise RuntimeError("Expected two consecutive camp generations")
    result = {"format": "Rylra co-op v3 in UE 5.9 tagged saves", "verified": True, "snapshots": snapshots}
    (REPORT / "pack-conservation.json").write_text(json.dumps(result, indent=2) + "\n")
    print("Verified four saved packs and shared storage in both generations", flush=True)


def copy_previous_lan(options):
    source = options.migrate_from
    match = re.fullmatch(r"(Rylra_Automation_[0-9a-fA-F]{32})_host_Friends\.sav", source.name)
    if not match or source.is_symlink():
        raise ValueError("Select the host snapshot of an isolated two-player test")
    prefix = match[1]
    folder = source.parent
    visitor, = folder.glob(prefix + "_visitor_Rylra_Visitor_*.sav")
    saves = saved_folder(options) / "SaveGames"
    saves.mkdir(parents=True, exist_ok=True)
    originals = {}
    for suffix, kind in (("_host_Friends.sav", b"RylraCoopSave"), ("_host_Friends_B.sav", b"RylraCoopSave"),
                         ("_host.sav", b"OutlandsSaveGame"), ("_visitor.sav", b"OutlandsSaveGame"),
                         (visitor.name.removeprefix(prefix), b"RylraGuestPass")):
        src = folder / (prefix + suffix)
        if not src.is_file() or src.is_symlink():
            raise ValueError("Missing test save")
        data = src.read_bytes()
        if not data.startswith(b"GVAS") or b"." + kind + b"\0" not in data or b"/Script/SaltGame." in data:
            raise ValueError("Expected a complete previous LAN fixture")
        originals[src] = hashlib.sha256(data).digest()
        with (saves / (TAG + suffix)).open("xb") as output:
            output.write(data)
    return originals


def run(options):
    REPORT.mkdir(parents=True)
    print("Report", REPORT, flush=True)
    RESULT["target"] = str(options.app or EDITOR)
    RESULT["rendered"] = options.render
    try:
        if options.crew:
            host = Game(options, "HostCrew")
            invite = host.wait_for(r"\[coop-test\] INVITE (127\.0\.0\.1:\d+#[0-9a-fA-F]{12})").group(1)
            wrong = invite[:-1] + ("1" if invite[-1] == "0" else "0")
            Game(options, "Reject", wrong).finish()
            first = Game(options, "Claim0", invite)
            first.wait_for(r"\[coop-test\] Claim0 1 First visitor admitted")
            host.wait_for(r"\[coop-test\] HostCrew 2 Guest spawned clear of the stationary host")
            # Copy only the pass belonging to this disposable visitor. The
            # rejected process has its own solo slot and cannot touch Claim0's.
            folder = saved_folder(options) / "SaveGames"
            passes = list(folder.glob(TAG + "_Claim0_Rylra_Visitor_*.sav"))
            if len(passes) != 1 or passes[0].is_symlink():
                raise RuntimeError("Missing test visitor pass")
            duplicate = folder / passes[0].name.replace("_Claim0_", "_Duplicate_", 1)
            with duplicate.open("xb") as out:
                out.write(passes[0].read_bytes())
            Game(options, "Duplicate", invite).finish()
            guests = [first, Game(options, "Claim1", invite), Game(options, "Claim2", invite)]
            host.finish()
            for guest in guests:
                guest.finish()
            check_crew_saves(options)
            RESULT["passed"] = True
            return
        previous = ""
        originals = copy_previous_lan(options) if options.migrate_from else {}
        sessions = [("HostReload", ["Restore"])]
        if not originals:
            sessions.insert(0, ("Host", ["Build", "Rejoin"]))
        for host_role, guests in sessions:
            host = Game(options, host_role)
            invite = host.wait_for(r"\[coop-test\] INVITE (127\.0\.0\.1:\d+#[0-9a-fA-F]{12})").group(1)
            if invite.split("#")[1] == previous:
                raise RuntimeError("Invitation reused on restart")
            previous = invite.split("#")[1]
            for role in guests:
                if role == "Rejoin":
                    host.wait_for("READY FOR REJOIN")
                guest = Game(options, role, invite)
                guest.finish()
            host.finish()
            if originals:
                if host.output().count("Imported previous RylraCoopSave") != 2 or "Imported previous RylraGuestPass" not in guest.output():
                    raise RuntimeError("Old world or visitor pass was not migrated")
                if not all(hashlib.sha256(p.read_bytes()).digest() == h for p, h in originals.items()):
                    raise RuntimeError("Original LAN fixture changed")
                RESULT["original_files_unchanged"] = len(originals)
            if options.recovery and host_role == "Host":
                substitute_last_generation(options, host)
        if options.recovery:
            check_blocked_writes(options)
        RESULT["passed"] = True
    finally:
        for game in reversed(ACTIVE):
            if game.proc.poll() is None:
                game.proc.terminate()
                try:
                    game.proc.wait(timeout=12)
                except subprocess.TimeoutExpired:
                    game.proc.kill()
                    game.proc.wait()
        if options.migrate_from:
            for path in (saved_folder(options) / "SaveGames").glob(TAG + "_*.sav"):
                if path.is_file() and not path.is_symlink():
                    path.rename(REPORT / path.name)
        (REPORT / "coop.json").write_text(json.dumps(RESULT, indent=2) + "\n")


if __name__ == "__main__":
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--app", type=Path, help="Development .app to run in place of UnrealEditor -game")
    parser.add_argument("--recovery", action="store_true", help="Check fallback and protection of two incompatible saves")
    parser.add_argument("--migrate-from", type=Path, help="Reopen copies of an earlier test's host and visitor files")
    parser.add_argument("--crew", action="store_true", help="Test bad invite, duplicate key, three guests and host exit")
    parser.add_argument("--render", action="store_true", help="Run with Metal instead of headless")
    args = parser.parse_args()
    if args.migrate_from and (args.crew or args.recovery):
        parser.error("Use a previous two-player fixture separately from the crew and recovery tests.")
    if args.crew and (args.render or args.recovery):
        parser.error("Use --crew on its own. Capture and recovery use the two-player route.")
    run(args)
