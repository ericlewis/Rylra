#!/usr/bin/env python3
"""Play against a persistent Linux server on this Mac's loopback interface."""

import argparse
from contextlib import contextmanager, ExitStack
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import time
import uuid

import host_camp


DEFAULT_STAGE = host_camp.ROOT / "Saved/LinuxCamp/Builds/LinuxServer"
DEFAULT_STATE = Path.home() / "Library/Application Support/Rylra/LinuxCamp"
DEFAULT_IMAGE = "rylra-ue-build:5.9"


def verify_local_engine():
    configured = os.environ.get("DOCKER_HOST", "")
    if configured and not configured.startswith("unix:///"):
        raise RuntimeError("Use the local Docker engine on this Mac.")
    endpoint = subprocess.check_output(
        ["docker", "context", "inspect", "--format", "{{.Endpoints.docker.Host}}"], text=True).strip()
    if not endpoint.startswith("unix:///"):
        raise RuntimeError("Choose a local Docker context on this Mac.")


def command(stage, state, name, port, image, container):
    host_camp.check_name(name)
    if not 0 < port <= 65535 or image.startswith("-"):
        raise ValueError("Choose a valid UDP port and local image.")
    if state.resolve().is_relative_to(stage.resolve()):
        raise ValueError("Choose a data folder outside the server package.")
    return [
        "docker", "run", "--rm", "--name", container, "--pull=never", "--platform=linux/amd64",
        "--cap-drop=ALL", "--security-opt=no-new-privileges", "--user=1000:1000",
        "-p", f"127.0.0.1:{port}:{port}/udp", "-e", "HOME=/state/home",
        "-v", f"{stage.resolve()}:/server:ro", "-v", f"{state.resolve()}:/state",
        "-v", f"{Path(host_camp.__file__).resolve()}:/project/Tools/Rylra/host_camp.py:ro",
        image, "python3", "-Bu", "/project/Tools/Rylra/host_camp.py", "start",
        "--linux-server", "/server", "--state-dir", "/state", "--camp", name,
        "--bind", "0.0.0.0", "--port", str(port),
    ]


def wait_server(process, ready, port, container, log):
    deadline = time.monotonic() + 240
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"Linux server stopped during startup. See {log}")
        if ready.is_file() and "Camp ready." in log.read_text(errors="replace"):
            stamp = re.fullmatch(r"([1-9][0-9]*):([0-9]+)", ready.read_text())
            if not stamp or int(stamp[2]) != port:
                raise RuntimeError("The camp did not confirm the requested port.")
            pid = stamp[1]
            cmdline = subprocess.check_output(["docker", "exec", container, "cat", f"/proc/{pid}/cmdline"]).split(b"\0")
            if b"/server/Rylra/Binaries/Linux/RylraServer-Linux-Shipping" not in cmdline:
                raise RuntimeError("Unexpected process behind the readiness marker.")
            endpoints = json.loads(subprocess.check_output(
                ["docker", "inspect", "--format", "{{json .NetworkSettings.Ports}}", container]))
            if endpoints != {f"{port}/udp": [{"HostIp": "127.0.0.1", "HostPort": str(port)}]}:
                raise RuntimeError("Expected a single loopback-only UDP port.")
            return
        time.sleep(.5)
    raise RuntimeError(f"The Linux camp did not report readiness. See {log}")


@contextmanager
def running(stage, state, name, port, image, log):
    host_camp.linux_executable(stage)
    verify_local_engine()
    container = "rylra-" + uuid.uuid4().hex[:16]
    args = command(stage, state, name, port, image, container)
    state.mkdir(mode=0o700, parents=True, exist_ok=True)
    if state.is_symlink() or state.stat().st_uid != os.getuid() or state.stat().st_mode & 0o077:
        raise ValueError("Choose a private data folder owned by your account with mode 0700.")
    ready = state / "Saved/OnlineCamps" / (name + ".ready")
    with log.open("xb") as output:
        proc = subprocess.Popen(args, stdout=output, stderr=output, start_new_session=True)
    try:
        wait_server(proc, ready, port, container, log)
        yield proc
    finally:
        if proc.poll() is None:
            subprocess.run(["docker", "stop", "--time", "90", container], check=True, stdout=subprocess.DEVNULL)
        result = proc.wait(timeout=120)
    if result or ready.exists():
        raise RuntimeError(f"Server did not confirm a clean shutdown. See {log}")


@contextmanager
def local_invitation(state, camp):
    """Give the Mac one temporary key without touching the Mac-hosted camp."""
    remote = state / "Saved/OnlineCamps"
    local = host_camp.MAC_SAVED / "OnlineCamps"
    local.mkdir(parents=True, mode=0o700, exist_ok=True)
    alias = "linux-" + uuid.uuid4().hex[:16]
    with ExitStack() as cleanup:
        for suffix in (".access", ".ready"):
            path = local / (alias + suffix)
            data = (remote / (camp + suffix)).read_bytes()
            if suffix == ".access":
                data = data.splitlines()[0] + b"\n"
            with path.open("xb") as f:
                cleanup.callback(path.unlink, missing_ok=True)
                os.fchmod(f.fileno(), 0o600)
                f.write(data)
        yield alias


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--camp", default="meadow", type=host_camp.check_name)
    parser.add_argument("--port", type=int, default=7777)
    parser.add_argument("--stage", type=Path, default=DEFAULT_STAGE)
    parser.add_argument("--state-dir", type=Path, default=DEFAULT_STATE)
    parser.add_argument("--app", type=Path, default=host_camp.DEFAULT_APP)
    parser.add_argument("--image", default=DEFAULT_IMAGE)
    args = parser.parse_args()
    if sys.platform != "darwin" or host_camp.app_executable(args.app).name != "Rylra-Mac-Shipping":
        parser.error("Select a matching Mac Shipping build.")
    os.umask(0o077)
    signal.signal(signal.SIGTERM, host_camp.request_stop)
    signal.signal(signal.SIGHUP, host_camp.request_stop)
    logs = host_camp.ROOT / "Saved/LinuxCamp/Logs"
    logs.mkdir(parents=True, exist_ok=True)
    log = logs / ("camp-" + uuid.uuid4().hex[:16] + ".log")
    print(f"Starting {args.camp} on this Mac. Keep this window open while you play.", flush=True)
    with running(args.stage, args.state_dir, args.camp, args.port, args.image, log) as host:
        try:
            with local_invitation(args.state_dir, args.camp) as alias:
                host_camp.play_client(host, args.app, alias)
        except (KeyboardInterrupt, EOFError):
            print()
        print("Saving and closing the Linux camp…", flush=True)
    print(f"Camp stopped. World files are in {args.state_dir / 'Saved/SaveGames'}.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as exc:
        sys.exit(str(exc))
