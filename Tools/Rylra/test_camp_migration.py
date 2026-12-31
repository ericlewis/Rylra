#!/usr/bin/env python3
"""Reopen isolated co-op fixtures captured by a previous build through the normal game flow."""
import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

import local_linux_camp
from smoke_online import read_world
from test_online import ROOT, Trial, require


def install_fixture(trial, folder):
    require(re.fullmatch("Rylra_Automation_qa-[a-f0-9]{16}", folder.name), "Select an isolated online test report")
    require(json.loads((folder / "online.json").read_text())["passed"], "Only use passing test fixtures")
    modules = json.loads((ROOT / "Rylra.uproject").read_text())["Modules"]
    module, = [m["Name"] for m in modules if m["Type"] == "Runtime"]
    current = ("/Script/" + module + ".").encode()
    saves = trial.saved / "SaveGames"
    saves.mkdir(parents=True, exist_ok=True)
    trial.pair[0].parent.mkdir(parents=True, exist_ok=True)
    original, passes = {}, {}

    def copy(src, dst, kind):
        require(src.parent == folder and src.is_file() and not src.is_symlink(), "Missing original fixture")
        body = src.read_bytes()
        require(body.startswith(b"GVAS") and kind in body and current not in body, "Expected an older save of the correct type")
        original[src] = hashlib.sha256(body).digest()
        with dst.open("xb") as f:
            f.write(body)
        if kind == b".RylraGuestPass\0":
            passes[dst] = original[src]

    old_id = folder.name.removeprefix("Rylra_Automation_")
    for suffix, target in zip(("", "_B"), trial.pair):
        copy(folder / ("Rylra_Online_" + old_id + suffix + ".sav"), target, b".RylraCoopSave\0")
    generation, world, _ = max(read_world(p) for p in trial.pair)
    require(all(read_world(p)[1] == world for p in trial.pair), "Mixed fixtures")
    for i in range(4 if trial.args.crew else 2):
        previous = folder.name + "_" + str(i)
        active = trial.slot + "_" + str(i)
        copy(folder / (previous + ".sav"), saves / (active + ".sav"), b".OutlandsSaveGame\0")
        suffix = "_Rylra_Visitor_" + world + ".sav"
        copy(folder / (previous + suffix), saves / (active + suffix), b".RylraGuestPass\0")
    return current, generation, world, original, passes


@contextmanager
def open_camp(trial, label, state):
    if trial.args.linux_server:
        log = trial.report / (label + ".log")
        with local_linux_camp.running(trial.args.linux_server, state, trial.id, trial.port, trial.args.image, log) as proc:
            def sample(condition):
                container = proc.args[proc.args.index("--name") + 1]
                ready = state / "Saved/OnlineCamps" / (trial.id + ".ready")
                pid = int(ready.read_text().split(":")[0])
                status = subprocess.check_output(["docker", "exec", container, "cat", f"/proc/{pid}/status"], text=True)
                fields = dict(re.findall(r"^(VmRSS|VmHWM):\s+(\d+) kB", status, re.MULTILINE))
                trial.results["samples"].append(dict(state=condition, rss_MiB=round(int(fields["VmRSS"])/1024, 1),
                                                     high_water_MiB=round(int(fields["VmHWM"])/1024, 1)))
            sample("empty")
            yield sample
    else:
        host = trial.server(False, label)
        if label == "migration-server":
            require(host.log().count("Imported previous RylraCoopSave") == 2, "Both snapshots must use the migration reader")
        yield lambda condition: trial.sample(host, condition)
        host.finish(server=True)


def run_migration(trial, folder):
    state = trial.report / "server"
    if trial.args.linux_server:
        trial.results["host"] = "Linux x86-64 Shipping dedicated server"
        trial.pair = [state / "Saved/SaveGames" / p.name for p in trial.pair]
    current, generation, world, original, passes = install_fixture(trial, folder)
    key_copy = state / "Saved/OnlineCamps" / (trial.id + ".access")
    if trial.args.linux_server:
        key_copy.parent.mkdir(mode=0o700, parents=True)
        shutil.copy2(trial.private / key_copy.name, key_copy)
    try:
        with open_camp(trial, "migration-server", state) as sample:
            for index, role in enumerate(("OnlineReturn", "OnlineReturnPeer")):
                peer = trial.launch(role, index, render=trial.args.render and not index)
                trial.finish_client(peer)
                require("Imported previous RylraGuestPass" in peer.log() and "Imported previous OutlandsSaveGame" in peer.log(),
                        "The client did not restore both its old key and solo world")
                upgraded = (trial.saved / "SaveGames" / (peer.slot + ".sav")).read_bytes()
                require(current + b"OutlandsSaveGame" in upgraded, "Solo save was not upgraded")
            if trial.args.extend:
                trial.finish_client(trial.launch("OnlineAddWall", render=trial.args.render))
                trial.finish_client(trial.launch("OnlineCollect", 1))
                sample("after_construction")
        latest, restored, _ = max(read_world(p) for p in trial.pair)
        require(restored == world and latest > generation, "World identity or generation changed unexpectedly")
        require(all(current + b"RylraCoopSave" in p.read_bytes() for p in trial.pair), "Camp generations were not upgraded")
        if trial.args.extend:
            if trial.args.linux_server:
                # Rotate only the test server's copy while it is stopped. The
                # returning builder must retain the same visitor pass and kit.
                trial.replace_builder_invitation(state / "Saved")
            with open_camp(trial, "restarted-server", state) as sample:
                trial.finish_client(trial.launch("OnlineWallReturn", render=trial.args.render))
                trial.finish_client(trial.launch("OnlineWallPeer", 1))
                if trial.args.linux_server:
                    trial.check_admission()
                if trial.args.crew:
                    trial.check_crew(lambda: sample("four_visitors"))
            final, restored, _ = max(read_world(p) for p in trial.pair)
            require(restored == world and final > latest, "Cold restart failed to advance the original world")
            trial.results.update(restarted_generation=final, building_count=3, timber={"builder":38,"peer":2,"crate":1})
        for path, digest in {**original, **passes}.items():
            require(hashlib.sha256(path.read_bytes()).digest() == digest, "Original fixture or visitor key changed")
        trial.results.update(passed=True, previous_generation=generation, migrated_generation=latest,
                             original_files_unchanged=len(original), same_world=True, solo_slots=len(passes),
                             returning_players=len(passes), crew_limit_checked=trial.args.crew)
    finally:
        key_copy.unlink(missing_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("--app", type=Path, help="Development Mac client. Defaults to the editor.")
    parser.add_argument("--render", action="store_true")
    parser.add_argument("--extend", action="store_true", help="Build a wall, exchange timber and restart")
    parser.add_argument("--crew", action="store_true", help="Also restore all four original players and refuse a fifth")
    parser.add_argument("--linux-server", type=Path, help="Use the packaged Linux dedicated server")
    parser.add_argument("--image", default=local_linux_camp.DEFAULT_IMAGE)
    parser.set_defaults(emulate=False, admission=False)
    options = parser.parse_args()
    options.extend = options.extend or options.crew or bool(options.linux_server)
    os.umask(0o077)
    check = Trial(options)
    try:
        run_migration(check, options.fixture.resolve())
    finally:
        check.cleanup()
