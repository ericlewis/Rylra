#!/usr/bin/env python3
"""Exercise the real game over encrypted loopback. All slots and invite keys are disposable."""

import argparse
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import time
import uuid

import host_camp
from test_coop import launch_command, port_number, saved_folder


ROOT = host_camp.ROOT
FAILURES = re.compile(r"Fatal error:|Critical error:|Ensure condition failed|\[coop-test\] FAIL|"
                      r"LogNet(?:Serialization|PackageMap)?: Warning:|\]Log\w+: Error:|"
                      r"No owning connection|Unhandled Exception")
REFUSALS = {
    "OnlineRejectPlain": "Encryption token missing",
    "OnlineRejectToken": "InvalidToken",
    "OnlineRejectKey": "Secure camp handshake timed out.",
    "OnlineFull": "The crew is full.",
}
EMULATION = {"PktLagMin": 35, "PktLagMax": 55, "PktLoss": 1}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


class Process:
    def __init__(self, trial, role, args):
        self.trial = trial
        self.role = role
        self.path = trial.report / (role + ".log")
        self.started = time.monotonic()
        print("Launching", role, flush=True)
        if trial.args.emulate:
            args.extend(f"-{name}={value}" for name, value in EMULATION.items())
        args.extend(["-stdout", "-FullStdOutLogOutput", "-abslog=" + str(trial.report / (role + "-engine.log"))])
        with self.path.open("xb") as output:
            self.proc = subprocess.Popen(args, cwd=ROOT, stdout=output, stderr=subprocess.STDOUT)
        trial.processes.append(self)

    def log(self):
        return self.path.read_text(errors="replace")

    def wait_for(self, pattern, timeout=210):
        until = time.monotonic() + timeout
        while time.monotonic() < until:
            text = self.log()
            if re.search(pattern, text):
                return
            if self.proc.poll() is not None or any(s in text for s in ("Critical error:", "Fatal error:", "[coop-test] FAIL")):
                break
            time.sleep(.35)
        raise RuntimeError(f"{self.role} did not reach {pattern}. Inspect {self.path}")

    def stop(self):
        if self.proc.poll() is None:
            host_camp.stop_game(self.proc)
            try:
                self.proc.wait(timeout=60)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()
                raise RuntimeError(f"{self.role} did not stop cleanly")

    def finish(self, server=False, refused=False):
        if server:
            require(self.proc.poll() is None, f"{self.role} exited early")
            self.stop()
        else:
            self.wait_for(r"\[coop-test\] PASS ")
            self.proc.wait(timeout=90)
        text = self.log()
        require(self.proc.returncode == 0, f"{self.role} exited with {self.proc.returncode}")
        allowed = []
        if refused:
            reason = REFUSALS[self.role]
            require(reason in text and "New guest ready" not in text, f"Wrong refusal cause in {self.path}")
            allowed.extend(["PendingNetDriver[PendingConnectionFailure]: " + reason,
                            "FailureType = PendingConnectionFailure, ErrorString = " + reason])
            if self.role=="OnlineRejectKey":
                allowed.append("LogDTLSHandler: Error: DoHandshake:  Handshaking failed")
                def timestamp(marker):
                    prefix = next(line.split("]")[0] for line in text.splitlines() if marker in line)
                    return datetime.strptime(prefix, "[%Y.%m.%d-%H.%M.%S:%f")
                elapsed = (timestamp(reason)-timestamp("[coop-test] OnlineRejectKey 0 ")).total_seconds()
                require(11.5 <= elapsed <= 18, f"Unexpected handshake deadline: {elapsed} s")
                self.trial.results["failed_handshake_seconds"] = elapsed
        if server and self.role=="restarted-server":
            if self.trial.args.admission:
                allowed.extend(["No EncryptionToken specified, disconnecting.", "encryption failure [InvalidToken]",
                                "LogDTLSHandler: Error: DoHandshake:  Handshaking failed",
                                "UNetConnection::Tick: Connection TIMED OUT. Closing connection."])
            if self.trial.args.crew:
                allowed.append("The crew is full.")
        errors = [line for line in text.splitlines() if FAILURES.search(line) and not any(s in line for s in allowed)]
        require(not errors, f"Engine failure in {self.path}")
        if not refused:
            require("Handshaking completed" in text, f"Missing DTLS handshake in {self.path}")
        if self.trial.args.emulate:
            for name, value in EMULATION.items():
                require(f"{name} set to {value}" in text, f"Unconfirmed {name} in {self.path}")
        checks = re.findall(r"\[coop-test\] (.+)", text)
        self.trial.results["processes"].append(dict(role=self.role, exit=self.proc.returncode,
            elapsed_s=round(time.monotonic()-self.started, 1), checks=checks))
        print(self.role, "complete", flush=True)


class Trial:
    def __init__(self, options):
        if options.app:
            require(host_camp.app_executable(options.app).name == "Rylra",
                    "Use the Development package for Gauntlet or smoke_online.py for Shipping.")
        self.args = options
        self.id = "qa-" + uuid.uuid4().hex[:16]
        self.slot = "Rylra_Automation_" + self.id
        self.saved = saved_folder(options)
        self.private = self.saved / "OnlineCamps"
        self.report = ROOT / "Saved/Checks" / self.slot
        self.report.mkdir(parents=True, exist_ok=False)
        print("Report", self.report, flush=True)
        self.port = port_number()
        self.processes = []
        self.results = {"host": "packaged game" if options.app else "editor dedicated server",
                        "transport": "DTLS", "network": "loopback", "processes": [], "samples": [], "passed": False}
        if options.app:
            self.results["uuid"] = subprocess.check_output(
                ["xcrun", "dwarfdump", "--uuid", host_camp.app_executable(options.app)], text=True).split()[1]
        if options.emulate:
            self.results["outbound_emulation_each_endpoint"] = EMULATION
        self.keys = host_camp.provision(self.saved, self.id)
        self.secrets = [key.split(".")[1] for key in self.keys]
        self.pair = [self.saved / "SaveGames" / ("Rylra_Online_" + self.id + suffix + ".sav") for suffix in ("", "_B")]
        require(not any(p.exists() for p in self.pair), "Test world already exists")

    def server(self, seed, role="restarted-server"):
        args = host_camp.server_command(self.id, self.port, app=self.args.app)
        if seed:
            args += ["-gauntlet=RylraCoopTestController", "-gauntlet.tickrate=0.1", "-RylraScenario=OnlineSeed",
                     "-OutlandsSaveSlot=" + self.slot]
        server = Process(self, "seed-server" if seed else role, args)
        server.wait_for(r"\[Rylra coop\] Host ready, generation [0-9]+, [0-9]+ visitors")
        require(f"bind address: 127.0.0.1:{self.port}" in server.log(), "Server did not bind the requested loopback address")
        if seed:
            server.wait_for("Saved Rylra_Online_" + self.id)
        else:
            require("Restored Rylra_Online_" + self.id in server.log(), "Server did not load a camp before admission")
        self.sample(server, "empty")
        return server

    def sample(self, server, state):
        readings = subprocess.check_output(["ps", "-p", str(server.proc.pid), "-o", "rss=,%cpu="], text=True).split()
        self.results["samples"].append(dict(state=state, rss_MiB=round(int(readings[0])/1024, 1), cpu_percent=float(readings[1])))

    def launch(self, role, index=0, render=False):
        slot = self.slot + "_" + str(index)
        key = self.keys[index % 4]
        if role == "OnlineRejectToken":
            key = self.retired
        elif role == "OnlineRejectKey":
            key = key.split(".")[0] + "." + host_camp.new_key().split(".")[1]
        self.secrets.append(key.split(".")[1])
        invite = host_camp.invitation("127.0.0.1", self.port, key)
        if role == "OnlineRejectPlain":
            invite = f"127.0.0.1:{self.port}#0123456789AB"
        path = self.private / (slot + ".invite")
        with path.open("x") as f:
            f.write(invite)
        args = launch_command(self.args, slot, port_number())
        args += ["-gauntlet=RylraCoopTestController", "-gauntlet.tickrate=0.1", "-RylraScenario=" + role,
                 "-DisablePlugins=RemoteSession", "-NoTraceServer", "-NoCrashReports"]
        if render:
            args += ["-windowed", "-ResX=1440", "-ResY=900", "-sm6", "-RylraCapture"]
        else:
            args.append("-nullrhi")
        client = Process(self, role, args)
        client.invite_file = path
        client.slot = slot
        return client

    def finish_client(self, client):
        reject = client.role.startswith("OnlineReject") or client.role=="OnlineFull"
        client.finish(refused=reject)
        client.invite_file.unlink()
        snapshots = self.saved / "Checks" / client.slot
        for image in snapshots.glob(client.role + "-*.png"):
            require(not image.is_symlink() and not (self.report / image.name).exists(), "Unexpected capture")
            shutil.move(image, self.report / image.name)
        if snapshots.is_dir() and not snapshots.is_symlink() and not any(snapshots.iterdir()):
            snapshots.rmdir()

    def replace_builder_invitation(self, saved):
        previous = self.keys
        self.retired = previous[0]
        host_camp.rotate(saved, self.id, 1)
        self.keys = host_camp.provision(saved, self.id)
        require(self.keys[0] != self.retired and self.keys[1:] == previous[1:], "Unexpected key rotation")
        self.secrets.append(self.keys[0].split(".")[1])

    def check_admission(self):
        for role in ("OnlineRejectPlain", "OnlineRejectToken", "OnlineRejectKey"):
            self.finish_client(self.launch(role, 6))
        self.results["reissued_invite_restored_kit_and_retired_invite_refused"] = True

    def run(self):
        server = self.server(True)
        self.finish_client(self.launch("OnlineBuild", render=self.args.render))
        server.wait_for("2 buildings, 0 inventory kinds")
        self.sample(server, "builder_left")
        self.finish_client(self.launch("OnlineVisit", 1))
        server.finish(server=True)
        require(all(p.exists() and b"RylraCoopSave" in p.read_bytes() for p in self.pair), "Missing camp generations")
        self.results["save_hashes"] = [hashlib.sha256(p.read_bytes()).hexdigest() for p in self.pair]
        if self.args.admission:
            # The same visitor must recover their saved pack with a replacement invite.
            self.replace_builder_invitation(self.saved)
        again = self.server(False)
        self.finish_client(self.launch("OnlineReturn", render=self.args.render))
        self.finish_client(self.launch("OnlineReturnPeer", 1))
        if self.args.admission:
            self.check_admission()
        if self.args.crew:
            self.check_crew(lambda: self.sample(again, "four_visitors"))
        again.finish(server=True)
        self.results["passed"] = True

    def check_crew(self, sample):
        # Stagger AppKit startup but let the four maps load in parallel. The
        # first player has a limited time to wait for the other three.
        crew = []
        for i in range(4):
            client = self.launch("OnlineCrew" + str(i), i)
            crew.append(client)
            client.wait_for("LogInit: Object subsystem initialized")
        for client in crew:
            client.wait_for("All four remote survivors visible")
        sample()
        self.finish_client(self.launch("OnlineFull", 4))
        for client in crew:
            (self.private / (client.slot + ".leave")).touch(exist_ok=False)
        for client in crew:
            self.finish_client(client)

    def cleanup(self):
        failures = []
        for process in reversed(self.processes):
            try:
                process.stop()
            except (OSError, RuntimeError, subprocess.SubprocessError) as exc:
                self.results["passed"] = False
                failures.append(f"{process.role}: {exc}")
        if any(p.proc.poll() is None for p in self.processes):
            raise RuntimeError("A test process is still using its isolated camp. Preserved the test files.")
        for file in [self.private / (self.id + ".access"), self.private / (self.id + ".ready"),
                     *self.private.glob(self.slot + "_*.invite"),
                     *self.private.glob(self.slot + "_*.leave")]:
            if file.is_file() and not file.is_symlink():
                file.unlink()
        for path in self.pair + list((self.saved / "SaveGames").glob(self.slot + "*.sav")):
            if path.is_file() and not path.is_symlink():
                path.rename(self.report / path.name)
        for log in self.report.rglob("*.log"):
            data = log.read_text(errors="replace").upper()
            if any(secret in data for secret in self.secrets):
                self.results["passed"] = False
                raise RuntimeError(f"An invitation secret reached {log.name}")
        self.results["no_invite_keys_in_logs"] = True
        (self.report / "online.json").write_text(json.dumps(self.results, indent=2)+"\n")
        if failures:
            raise RuntimeError("Test shutdown failed. " + ", ".join(failures))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--app", type=Path, help="Test the packaged Development game instead of the editor")
    parser.add_argument("--render", action="store_true", help="Join through the in-game menu and capture gameplay")
    parser.add_argument("--admission", action="store_true", help="Also reject plain, unknown and incorrect keys")
    parser.add_argument("--crew", action="store_true", help="Check four simultaneous visitors and a refused fifth")
    parser.add_argument("--emulate", action="store_true", help="Add 35–55 ms delay and 1%% loss to each endpoint's outgoing packets")
    options = parser.parse_args()
    os.umask(0o077)
    trial = Trial(options)
    try:
        trial.run()
    finally:
        trial.cleanup()
