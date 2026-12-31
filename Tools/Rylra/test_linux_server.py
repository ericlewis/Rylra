#!/usr/bin/env python3
"""Run the packaged Linux dedicated server twice and join from a local Shipping Mac client."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import time
import uuid

import host_camp
import local_linux_camp
from smoke_online import check_join, read_world, require
from smoke_shipping import read_float
from test_coop import port_number


def expect_refusal(stage, state, name, image, log):
    """Require an engine startup rejection, excluding Docker and port binding failures."""
    try:
        with local_linux_camp.running(stage, state, name, port_number(), image, log):
            raise AssertionError("A second writer or an invalid world reached readiness")
    except RuntimeError:
        output = log.read_text(errors="replace")
        require("Camp stopped during startup." in output and "Camp ready." not in output,
                f"Unexpected startup failure. Inspect {log}")


def check_recovery(stage, state, name, image, pair, solo, ready, report):
    # The test owns both generations and the solo save. Keep the unmodified
    # snapshots for inspection before simulating an interrupted final write.
    originals = {p: p.read_bytes() for p in pair}
    for path, data in originals.items():
        (report / ("original-" + path.name)).write_bytes(data)
    last, previous = sorted(pair, key=lambda p: read_world(p)[0], reverse=True)
    generation, identity, _ = read_world(previous)
    last.write_bytes(originals[last][:-1])
    with local_linux_camp.running(stage, state, name, port_number(), image, report / "fallback.log"):
        require(ready.is_file(), "Fallback world did not reach readiness")
    recovered, restored, data = read_world(last)
    require(restored == identity and recovered == generation + 1 and data.count(b"Inventory\0") == 1,
            "Failed to recover the last intact world and visitor")
    require(previous.read_bytes() == originals[previous], "The surviving snapshot changed during recovery")
    wrong_class = solo.read_bytes()
    require(b".OutlandsSaveGame\0" in wrong_class, "Expected an isolated solo save")
    for path in pair:
        path.write_bytes(wrong_class)
    expect_refusal(stage, state, name, image, report / "wrong-class.log")
    require(not ready.exists() and all(p.read_bytes() == wrong_class for p in pair), "Unreadable snapshots were overwritten")
    return {"recovered_from": generation, "saved": recovered, "kept_previous": True, "incompatible_pair_blocked": True}


def run(stage, app, image):
    server = host_camp.linux_executable(stage)
    client = host_camp.app_executable(app)
    require(client.name=="Rylra-Mac-Shipping", "Select the matching Rylra Shipping client")
    subprocess.run(["codesign","--verify","--deep","--strict",app],check=True)
    name = "qa-linux-" + uuid.uuid4().hex[:16]
    tag = "Rylra_Automation_" + name
    report = host_camp.ROOT / "Saved/Checks" / tag
    state = report / "server"
    state.mkdir(parents=True, mode=0o700)
    print("Report",report,flush=True)
    remote = state / "Saved/OnlineCamps"
    access = remote / (name+".access")
    ready = remote / (name+".ready")
    saves = host_camp.MAC_SAVED / "SaveGames"
    solo = saves / (tag+".sav")
    pair = [state / "Saved/SaveGames" / ("Rylra_Online_"+name+suffix+".sav") for suffix in ("","_B")]
    require(not solo.exists() and not solo.is_symlink(), "Test slot in use")
    port = port_number()
    guest = None
    history = []
    try:
        for iteration in (1,2):
            log = report / f"server-{iteration}.log"
            if iteration == 2:
                # Recreate the leftover readiness file from an interrupted host.
                # The original server has already stopped and this state is isolated.
                with ready.open("xb") as stale:
                    stale.write(marker)
                previous_write = ready.stat().st_mtime_ns
            with local_linux_camp.running(stage, state, name, port, image, log) as proc:
                generation, world, _ = max(read_world(p) for p in pair if p.exists())
                current = saves / ("Rylra_Visitor_"+world+".sav")
                if iteration==1:
                    require(not current.exists() and not current.is_symlink(), "Test visitor already exists")
                    guest = current
                    marker = ready.read_bytes()
                    initial = {p: p.read_bytes() for p in pair if p.exists()}
                    expect_refusal(stage, state, name, image, report / "duplicate.log")
                    require(ready.read_bytes() == marker and proc.poll() is None, "Competing writer displaced this host")
                    require(initial == {p: p.read_bytes() for p in pair if p.exists()}, "Duplicate startup changed the camp")
                else:
                    require(ready.stat().st_mtime_ns != previous_write, "Restart trusted a stale marker")
                    require(guest==current and current.exists() and generation==history[-1]["saved"],
                            "Cold restart failed to load the saved world and visitor")
                with local_linux_camp.local_invitation(state, name) as alias:
                    check_join(client,alias,tag,report,iteration,proc,guest,pair,generation)
                time.sleep(3)
                require(proc.poll() is None, "Linux server stopped when the Mac disconnected")
                before = max(read_world(p) for p in pair if p.exists())
                time.sleep(4)
            require(not ready.exists(), "Stale server readiness marker")
            saved, restored, data = max(read_world(p) for p in pair)
            require(saved>generation and world==restored and data.count(b"Inventory\0")==1, "Camp or pack changed identity")
            hour = read_float(data,"TimeOfDayHours")
            require(abs(hour-read_float(before[2],"TimeOfDayHours"))<.001, "Clock advanced while empty")
            require(not history or hour>history[-1]["hour"], "Clock failed to resume")
            history.append({"loaded":generation,"saved":saved,"hour":hour,"visitor_packs":1})
        recovery = check_recovery(stage, state, name, image, pair, solo, ready, report)
        digest = hashlib.sha256()
        with server.open("rb") as f:
            for block in iter(lambda: f.read(1024**2), b""):
                digest.update(block)
        tokens = [k.split(b".")[1] for k in access.read_bytes().splitlines()]
        for path in report.glob("*.log"):
            body=path.read_bytes().upper()
            require(not any(key in body for key in tokens),"A private key reached a server or client log")
        result = {"passed":True,"target":"RylraServer","platform":"Linux x86-64","bind":"Mac loopback",
                  "server_sha256":digest.hexdigest(),"clock_paused_while_empty":True,
                  "no_invite_keys_in_logs":True,"single_writer":True,"replaced_stale_marker":True,
                  "runs":history,"recovery":recovery}
        (report/"linux-server.json").write_text(json.dumps(result,indent=2)+"\n")
        print("Linux and Mac passed two launches, a cold restore, duplicate host refusal and save recovery.")
    finally:
        access.unlink(missing_ok=True)
        for path in (guest,solo):
            if path and path.is_file() and not path.is_symlink():
                path.rename(report/path.name)


if __name__=="__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage",type=Path,help="LinuxServer output from package_linux_server.sh")
    parser.add_argument("--app",type=Path,default=host_camp.DEFAULT_APP)
    parser.add_argument("--image",default=local_linux_camp.DEFAULT_IMAGE)
    args = parser.parse_args()
    os.umask(0o077)
    run(args.stage.resolve(),args.app.resolve(),args.image)
