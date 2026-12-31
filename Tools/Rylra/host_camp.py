#!/usr/bin/env python3
"""Run one private Salt Reach server. Default to loopback. Never put an invite in argv."""

import argparse
from ipaddress import IPv4Address
import os
from pathlib import Path
import plistlib
import re
import secrets
import signal
import socket
import subprocess
import sys
import tempfile
import time


ROOT = Path(__file__).resolve().parents[2]
DEFAULT_APP = ROOT / "Saved/OnlineCamp/Builds/Rylra.app"
EDITOR = Path("/Users/Shared/Epic Games/UE_5.9/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor")
MAC_SAVED = Path.home() / "Library/Containers/local.rylra.saltreach/Data/Library/Application Support/Epic/Rylra/Saved"
MAP = "/Game/Rylra/Maps/L_MeadowReach"


def check_name(name):
    if not re.fullmatch(r"[a-z0-9-]{1,32}", name):
        raise ValueError("Use 1–32 lowercase letters, digits or hyphens for the camp name.")
    return name


def new_key():
    return secrets.token_hex(8).upper() + "." + secrets.token_hex(32).upper()


def provision(saved, name):
    """Create four independent access keys, preserving existing access across restarts."""
    path = saved / "OnlineCamps" / (check_name(name) + ".access")
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    if path.parent.is_symlink() or path.is_symlink():
        raise ValueError("Refusing symlinks in camp access storage.")
    if not path.exists():
        keys = [new_key() for _ in range(4)]
        with path.open("x") as output:
            os.fchmod(output.fileno(), 0o600)
            output.write("".join(key + "\n" for key in keys))
    if path.stat().st_mode & 0o077 or path.stat().st_uid != os.getuid():
        raise ValueError("Camp access must be owned by the current user with mode 0600.")
    keys = path.read_text().splitlines()
    if len(keys) != 4 or len({k[:16] for k in keys}) != 4 or not all(
            re.fullmatch(r"[A-F0-9]{16}\.[A-F0-9]{64}", k) for k in keys):
        raise ValueError("Invalid camp access file. Restore the original or reissue private access.")
    return keys


def rotate(saved, name, seat):
    folder = saved / "OnlineCamps"
    access = folder / (check_name(name) + ".access")
    if not access.is_file() or not 1 <= seat <= 4:
        raise ValueError("Choose an existing camp and one of its four invitation numbers.")
    if access.with_suffix(".ready").exists():
        raise ValueError("Save and stop this camp before replacing an invitation.")
    keys = provision(saved, name)
    keys[seat - 1] = new_key()
    with tempfile.NamedTemporaryFile(dir=folder, mode="w", delete=False) as temporary:
        temporary.write("".join(key + "\n" for key in keys))
        temporary.flush()
        os.fsync(temporary.fileno())
    os.replace(temporary.name, access)


def invitation(address, port, key):
    ip = IPv4Address(address)
    if int(ip) >> 24 == 0 or ip.is_link_local or ip.is_multicast or ip.is_reserved or not 0 < port <= 65535:
        raise ValueError("Use the server's reachable IPv4 address and a valid port.")
    return f"RY1-{ip}:{port}#{key}"


def app_executable(app):
    info = plistlib.loads((app / "Contents/Info.plist").read_bytes())
    name = info.get("CFBundleExecutable", "")
    if (info.get("CFBundleIdentifier") != "local.rylra.saltreach" or
            info.get("CFBundleShortVersionString") != "0.2.1" or
            name not in ("Rylra", "Rylra-Mac-Shipping")):
        raise ValueError("Select a Rylra 0.2.1 Mac app built with hosted camp support.")
    return app / "Contents/MacOS" / name


def linux_executable(stage):
    game = stage.resolve() / "Rylra"
    binary = game / "Binaries/Linux/RylraServer-Linux-Shipping"
    if not binary.is_file() or binary.is_symlink() or not os.access(binary, os.X_OK):
        raise ValueError(f"Missing executable Linux server at {binary}")
    with binary.open("rb") as stream:
        header = stream.read(20)
    if header[:7] != b"\x7fELF\x02\x01\x01" or header[18:20] != b"\x3e\x00" or header[16:18] not in (b"\x02\x00", b"\x03\x00"):
        raise ValueError("Expected a Linux x86-64 ELF executable.")
    paks = game / "Content/Paks"
    if not all(any(paks.glob(pattern)) for pattern in ("*.pak", "*.utoc", "*.ucas")):
        raise ValueError("This server is missing its cooked game data.")
    return binary


def server_command(name, port, bind="127.0.0.1", app=None, *, linux_server=None, state_dir=None):
    if not 0 < port <= 65535:
        raise ValueError("Invalid port.")
    if linux_server:
        if app or not state_dir:
            raise ValueError("A Linux server requires its own state directory.")
        if state_dir.resolve().is_relative_to(linux_server.resolve()):
            raise ValueError("Choose a data folder outside the server package.")
        # Invoke the real process so the readiness PID and shutdown signal match.
        command = [str(linux_executable(linux_server)), MAP, f"-UserDir={state_dir.resolve()}/"]
    elif app:
        command = [str(app_executable(app.resolve()))]
    else:
        command = [str(EDITOR), str(ROOT / "Rylra.uproject"), MAP, "-server"]
    return command + [
        "-RylraHosted=" + check_name(name), "-port=" + str(port), "-MULTIHOME=" + str(IPv4Address(bind)),
        "-nullrhi", "-unattended", "-NoWrite", "-NoSplash", "-NoAudioOutput", "-NoSound", "-NoVoice",
        "-NoSteam", "-NoEOS", "-NoP4", "-NoLiveCoding", "-NoTrace", "-NoTraceServer", "-NoFileInfo",
        "-NoUDPTransport", "-NoMessaging", "-NoRemoteSession", "-DisablePlugins=RemoteSession",
        "-Multiprocess", "-NoCrashReports",
        "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False",
    ]


def wait_ready(process, ready, port, timeout=180, *, previous_write=None):
    until = time.monotonic() + timeout
    while time.monotonic() < until:
        if process.poll() is not None:
            raise RuntimeError("Camp stopped during startup. Check its access file, saves and running copies.")
        try:
            with ready.open("rb") as marker:
                if (os.fstat(marker.fileno()).st_mtime_ns != previous_write and
                        marker.read() == f"{process.pid}:{port}".encode("ascii")):
                    return
        except FileNotFoundError:
            pass
        time.sleep(.25)
    raise RuntimeError("The camp did not confirm a loaded world on the requested port.")


def request_stop(signum, frame):
    raise KeyboardInterrupt


def stop_game(host):
    # TERM crashed this Mac editor during shutdown. HUP reaches Unreal's
    # graceful shutdown handler and saves on the game thread.
    if Path(host.args[0]) == EDITOR:
        host.send_signal(signal.SIGHUP)
    else:
        host.terminate()


def play_client(host, app, name):
    while True:
        print("Opening Rylra. After quitting the game you can press Return here to rejoin.", flush=True)
        subprocess.run(["/usr/bin/open", "-n", "-W", str(app.resolve()), "--args",
                        "-RylraLocalCamp=" + name, "-MULTIHOME=127.0.0.1", "-NoTraceServer",
                        "-NoUDPTransport", "-NoMessaging", "-NoRemoteSession"], check=True)
        if host.poll() is not None:
            raise RuntimeError(f"The server exited with status {host.returncode}.")
        if input("Return to play again, or Q to save and stop: ").strip().lower() == "q":
            return


def run_server(command, saved, name, port, play=None):
    # A replacement container can reuse both the PID and port of a crashed
    # server. Only the engine holding the world lock may replace its marker.
    ready = saved / "OnlineCamps" / (name + ".ready")
    try:
        previous_write = ready.stat().st_mtime_ns
    except FileNotFoundError:
        previous_write = None
    # Keep the host separate from the terminal's interrupt and the playable app.
    host = subprocess.Popen(command, cwd=Path(command[0]).parent if sys.platform == "linux" else ROOT,
                            start_new_session=True)
    signal.signal(signal.SIGTERM, request_stop)
    signal.signal(signal.SIGHUP, request_stop)
    started = stopped = False
    try:
        wait_ready(host, ready, port, previous_write=previous_write)
        started = True
        print("Camp ready. Keep this window open. Press Control-C to save and stop.", flush=True)
        if not play:
            return host.wait()
        play_client(host, play, name)
    except (KeyboardInterrupt, EOFError):
        print()
    finally:
        if host.poll() is None:
            print("Saving and closing the camp…", flush=True)
            stop_game(host)
            host.wait(timeout=90)
            stopped = True
    # UnixPlatformCrashContext exits with 128 + signal after normal teardown.
    # Never hide a signal kill, an unexpected exit or a stale readiness marker.
    if started and stopped and sys.platform == "linux" and host.returncode == 128 + signal.SIGTERM and not ready.exists():
        return 0
    return host.returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("start", "invite", "rotate"))
    parser.add_argument("--camp", default="meadow")
    parser.add_argument("--port", type=int, default=7777)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--app", type=Path, default=DEFAULT_APP)
    group.add_argument("--editor", action="store_true", help="Use the UE 5.9 editor server and project saves")
    group.add_argument("--linux-server", type=Path, metavar="STAGE", help="Root of the staged LinuxServer package")
    parser.add_argument("--state-dir", type=Path, help="Linux data root, defaults to ~/.local/share/Rylra")
    parser.add_argument("--play", action="store_true", help="Start a local camp and open a separate playable Mac client")
    parser.add_argument("--bind", default="127.0.0.1", help="Server interface, defaults to this computer only")
    parser.add_argument("--address", default="127.0.0.1", help="Reachable IPv4 address for the invitation")
    parser.add_argument("--seat", type=int, choices=range(1, 5), help="Invitation number. Defaults to 1 for invite.")
    parser.add_argument("--output", type=Path, help="Write the invitation to a new private file instead of the Mac clipboard")
    args = parser.parse_args()
    os.umask(0o077)
    if args.play and (args.action != "start" or args.editor or args.linux_server or args.bind != "127.0.0.1"):
        parser.error("--play requires a packaged app and a loopback host")
    if args.linux_server:
        if sys.platform != "linux" or os.geteuid()==0:
            parser.error("Run the dedicated server as a non-root Linux user.")
        args.state_dir = (args.state_dir or Path.home() / ".local/share/Rylra").resolve()
        saved = args.state_dir / "Saved"
        if args.action=="invite" and not args.output:
            parser.error("On Linux, choose a new private invitation file with --output.")
    else:
        if args.state_dir:
            parser.error("--state-dir is for the Linux server.")
        if not args.editor:
            app_executable(args.app)
        saved = ROOT / "Saved" if args.editor else MAC_SAVED
    if args.action == "rotate":
        if not args.seat:
            parser.error("Choose which invitation to invalidate with --seat 1, 2, 3 or 4.")
        rotate(saved, args.camp, args.seat)
        print(f"Invitation {args.seat} replaced. Use invite with the same number to share the new one.")
        return
    if args.action == "invite":
        if not (saved / "OnlineCamps" / (check_name(args.camp) + ".access")).is_file():
            raise ValueError("Start this camp once to create its invitation keys.")
        key = provision(saved, args.camp)[(args.seat or 1) - 1]
        value = invitation(args.address, args.port, key)
        if args.output:
            with args.output.open("x") as stream:
                stream.write(value + "\n")
            print("Private invitation saved. Share only with the intended player.")
        else:
            subprocess.run(["/usr/bin/pbcopy"], input=value.encode("ascii"), check=True)
            print("Private invitation copied. Choose Escape → Play with friends → Paste invitation → Join camp.")
        return

    command = server_command(args.camp, args.port, args.bind, None if args.editor or args.linux_server else args.app,
                             linux_server=args.linux_server, state_dir=args.state_dir)
    if not IPv4Address(args.bind).is_loopback and (args.editor or "Shipping" not in Path(command[0]).name):
        raise ValueError("Only a packaged Shipping server may bind beyond loopback.")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as check:
        check.bind((args.bind, args.port))
    if args.linux_server:
        # Unreal's per-user Unix world lock lives here, even with a custom UserDir.
        (Path.home()/".config/Epic").mkdir(mode=0o700,parents=True,exist_ok=True)
    provision(saved, args.camp)
    print(f"Starting {args.camp} on {args.bind}:{args.port} (UDP). Keep this process running.", flush=True)
    return run_server(command, saved, args.camp, args.port, args.app if args.play else None)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as exc:
        sys.exit(str(exc))
