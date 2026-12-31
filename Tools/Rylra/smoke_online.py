#!/usr/bin/env python3
"""Start a Shipping camp twice and join it through the local launcher path using disposable saves."""

import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import time
import uuid

import host_camp
from smoke_shipping import read_float
from test_coop import port_number


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def read_world(path):
    data = path.read_bytes()
    require(b"RylraCoopSave" in data, "Unexpected save type")
    field = data.index(b"Generation\0", data.index(b"SettlementId\0"))
    identity = "".join("%08X" % part for part in struct.unpack_from("<4I", data, field-20))
    gen = b"Generation\0" + struct.pack("<i", 14) + b"Int64Property\0" + struct.pack("<iiB", 0, 8, 0)
    number = struct.unpack_from("<q", data, data.index(gen)+len(gen))[0]
    return number, identity, data


def stop(process):
    if process.poll() is None:
        process.terminate()
    require(process.wait(timeout=90) == 0, "Unexpected game exit")


def refuse_start(app, name, report, label):
    with (report / (label + ".log")).open("xb") as log:
        candidate = subprocess.Popen(host_camp.server_command(name, port_number(), app=app), cwd=host_camp.ROOT,
                                     stdout=log, stderr=log)
        try:
            require(candidate.wait(timeout=45) >= 0, f"Server crashed during {label}")
        finally:
            if candidate.poll() is None:
                stop(candidate)


def exercise_recovery(app, name, report, pair, solo, ready):
    # All three files are from this run. Substitute a valid UE file of the wrong
    # save class, so the recovery test never has to open a player's actual world.
    original = {path: path.read_bytes() for path in pair}
    for path in pair:
        (report / ("original-" + path.name)).write_bytes(original[path])
    last = max(pair, key=read_world)
    previous = next(p for p in pair if p != last)
    generation, identity, _ = read_world(previous)
    last.write_bytes(solo.read_bytes())
    port = port_number()
    with (report / "recovery.log").open("xb") as output:
        server = subprocess.Popen(host_camp.server_command(name, port, app=app), cwd=host_camp.ROOT,
                                  stdout=output, stderr=output)
        try:
            host_camp.wait_ready(server, ready, port)
        finally:
            stop(server)
    new, restored, data = read_world(last)
    require(new==generation+1 and restored==identity and data.count(b"Inventory\0")==1,
            "The previous complete generation did not recover the world and visitor")
    require(previous.read_bytes()==original[previous], "The only good generation was overwritten")
    for p in pair:
        p.write_bytes(solo.read_bytes())
    refuse_start(app, name, report, "incompatible")
    require(not ready.exists() and all(p.read_bytes()==solo.read_bytes() for p in pair), "Incompatible files were replaced")
    print("Recovered the previous generation. Two incompatible files blocked startup and remained unchanged.", flush=True)
    return {"fallback_loaded":generation, "fallback_saved":new, "kept_last_good":True, "blocked_incompatible_pair":True}


def check_join(executable, name, tag, report, iteration, host, guest, pair, generation):
    """Run the Mac game, then require the authoritative save to include the visitor."""
    solo = host_camp.MAC_SAVED / "SaveGames" / (tag + ".sav")
    command = [str(executable), "-RylraLocalCamp=" + name, "-MULTIHOME=127.0.0.1",
               "-OutlandsSaveSlot=" + tag, "-NoAudioOutput", "-NoWrite", "-NoTrace",
               "-nullrhi", "-unattended", "-NoSplash", "-NoUDPTransport", "-NoMessaging"]
    with (report / f"client-{iteration}.log").open("xb") as log:
        client = subprocess.Popen(command, cwd=host_camp.ROOT, stdout=log, stderr=log)
    try:
        deadline = time.monotonic() + 120
        while time.monotonic() < deadline:
            require(client.poll() is None and host.poll() is None, "Server or local player exited early")
            if guest.exists() and solo.exists():
                try:
                    number, _, data = max(read_world(p) for p in pair if p.exists())
                except (OSError, ValueError, RuntimeError, struct.error):
                    time.sleep(.25)
                    continue
                if number>generation and data.count(b"Inventory\0")==1:
                    break
            time.sleep(.5)
        else:
            raise RuntimeError("Local player never appeared in the server's saved crew")
        print("Player joined and server saved one pack", flush=True)
    finally:
        stop(client)


def run(app, recovery):
    root, saved = host_camp.ROOT, host_camp.MAC_SAVED
    executable = host_camp.app_executable(app)
    require(executable.name.endswith("-Mac-Shipping"), "Select a Shipping build")
    subprocess.run(["codesign", "--verify", "--strict", "--deep", app], check=True)
    name = "smoke-" + uuid.uuid4().hex[:16]
    tag = "Rylra_Automation_" + name
    report = root / "Saved/Checks" / tag
    report.mkdir(mode=0o700, parents=True, exist_ok=False)
    print("Report", report, flush=True)
    access = saved / "OnlineCamps" / (name + ".access")
    ready = access.with_suffix(".ready")
    saves = saved / "SaveGames"
    pair = [saves / ("Rylra_Online_" + name + suffix + ".sav") for suffix in ("", "_B")]
    solo = saves / (tag + ".sav")
    owned = [*pair, solo]
    require(not any(p.exists() for p in [*owned, access, ready]), "Test files already exist")
    host_camp.provision(saved, name)
    runs = []
    evidence = {"runs":runs, "uuid":subprocess.check_output(
        ["xcrun","dwarfdump","--uuid",executable], text=True).split()[1]}
    port = port_number()
    try:
        for iteration in (1, 2):
            with (report / f"host-{iteration}.log").open("xb") as log:
                host = subprocess.Popen(host_camp.server_command(name, port, app=app), cwd=root, stdout=log, stderr=log)
            try:
                host_camp.wait_ready(host, ready, port)
                generation, identity, _ = max(read_world(p) for p in pair if p.exists())
                guest = saves / ("Rylra_Visitor_" + identity + ".sav")
                if iteration == 1:
                    require(not guest.exists(), "Unexpected existing visitor")
                    owned.append(guest)
                    if recovery:
                        marker = ready.read_bytes()
                        refuse_start(app, name, report, "duplicate")
                        require(host.poll() is None and ready.read_bytes()==marker and not pair[1].exists(),
                                "Concurrent server acquired the same save")
                        evidence["single_writer"] = True
                        print("Concurrent server refused on a second port", flush=True)
                else:
                    require(guest == owned[-1] and guest.is_file(), "Camp or guest identity changed")
                print(f"Host ready, generation {generation}", flush=True)
                sockets = subprocess.check_output(["/usr/sbin/lsof", "-nP", "-a", "-p", str(host.pid), "-i", "-Fn"], text=True)
                endpoints = {line[1:] for line in sockets.splitlines() if line.startswith("n")}
                require(endpoints == {f"127.0.0.1:{port}"}, "Expected a single loopback listener")
                time.sleep(4)
                rss, cpu = subprocess.check_output(["ps", "-p", str(host.pid), "-o", "rss=,%cpu="], text=True).split()
                check_join(executable, name, tag, report, iteration, host, guest, pair, generation)
                time.sleep(3)
                require(host.poll() is None, "Server stopped when the player left")
                before = max(read_world(p) for p in pair)
                time.sleep(4)
            finally:
                stop(host)
            require(not ready.exists(), "Stale readiness file after shutdown")
            number, restored, data = max(read_world(p) for p in pair)
            require(restored == identity and number>generation and data.count(b"Inventory\0")==1, "Lost or duplicated player")
            require(b"RylraGuestPass" in guest.read_bytes() and b"OutlandsSaveGame" in solo.read_bytes(), "Bad save isolation")
            hour = read_float(data, "TimeOfDayHours")
            require(abs(hour-read_float(before[2], "TimeOfDayHours"))<.001, "Time advanced in an empty camp")
            if runs:
                require(hour>runs[-1]["hour"], "Camp clock did not resume on rejoin")
            result = dict(launch=iteration, loaded=generation, saved=number, hour=hour, guest_packs=1,
                          solo_separate=True, survived_quit=True, empty_clock_paused=True, loopback_only=True,
                          idle_rss_MiB=round(int(rss)/1024,1), cpu_sample_percent=float(cpu))
            runs.append(result)
            print(result, flush=True)
        if recovery:
            evidence["recovery"] = exercise_recovery(app, name, report, pair, solo, ready)
        evidence["passed"] = True
        (report / "shipping-online.json").write_text(json.dumps(evidence, indent=2)+"\n")
    finally:
        if access.is_file():
            access.unlink()
        for path in owned:
            if path.is_file() and not path.is_symlink():
                path.rename(report / path.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path, nargs="?", default=host_camp.DEFAULT_APP)
    parser.add_argument("--recovery", action="store_true", help="Also check the writer lock and alternating-save recovery")
    os.umask(0o077)
    options = parser.parse_args()
    run(options.app.resolve(), options.recovery)
