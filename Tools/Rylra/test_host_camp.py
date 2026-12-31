"""Unit tests for the private camp launcher. No game process or network access."""

from pathlib import Path
import json
import plistlib
import signal
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

import host_camp as camp
import local_linux_camp as local
import test_online


class CampLauncherTests(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        self.saved = Path(workspace.name)
        self.name = "meadow"
        self.access = self.saved / "OnlineCamps/meadow.access"

    def test_private_access_persists(self):
        first = camp.provision(self.saved, self.name)
        self.assertEqual(len(set(first)), 4)
        self.assertEqual(self.access.stat().st_mode & 0o777, 0o600)
        self.assertEqual(first, camp.provision(self.saved, self.name))
        self.assertRegex(camp.invitation("127.0.0.1", 7777, first[0]),
                         r"^RY1-127\.0\.0\.1:7777#[A-F0-9]{16}\.[A-F0-9]{64}$")

    def test_replace_one_invitation_offline(self):
        original = camp.provision(self.saved, self.name)
        stamp = self.access.with_suffix(".ready")
        stamp.touch()
        with self.assertRaises(ValueError):
            camp.rotate(self.saved, self.name, 2)
        stamp.unlink()
        camp.rotate(self.saved, self.name, 2)
        current = camp.provision(self.saved, self.name)
        self.assertEqual([i for i, pair in enumerate(zip(original, current)) if pair[0]!=pair[1]], [1])

    def test_bad_or_shared_keys_fail_closed(self):
        keys = camp.provision(self.saved, self.name)
        for invalid in ("", "x"*80, (keys[0]+"\n")*4):
            self.access.write_text(invalid)
            with self.assertRaises(ValueError):
                camp.provision(self.saved, self.name)
            self.assertEqual(self.access.read_text(), invalid)
        self.access.write_text("\n".join(keys))
        self.access.chmod(0o644)
        with self.assertRaises(ValueError):
            camp.provision(self.saved, self.name)

    def test_no_path_or_travel_options(self):
        for name in ("", "../other", "a b", "a"*33, "camp?listen", "A/../B"):
            with self.assertRaises(ValueError):
                camp.provision(self.saved, name)
        for address, port in (("127.0.0.1?listen",7777), ("127.0.0.1",65536), ("0.0.0.0",7777),
                              ("224.0.0.1",7777), ("169.254.1.1",7777), ("127.0.0.1",0)):
            with self.assertRaises(ValueError):
                camp.invitation(address, port, camp.new_key())

    def test_loopback_and_no_secrets_in_command(self):
        keys = camp.provision(self.saved, self.name)
        command = camp.server_command(self.name, 7777)
        for flag in ("-server", "-nullrhi", "-RylraHosted=meadow", "-MULTIHOME=127.0.0.1"):
            self.assertIn(flag, command)
        for key in keys:
            self.assertNotIn(key, " ".join(command))

    def test_wrong_build_is_refused(self):
        info = self.saved / "Contents/Info.plist"
        info.parent.mkdir()
        info.write_bytes(plistlib.dumps(dict(CFBundleIdentifier="local.rylra.saltreach",
                                             CFBundleShortVersionString="0.1.0", CFBundleExecutable="Rylra")))
        with self.assertRaises(ValueError):
            camp.app_executable(self.saved)

    def test_linux_command_keeps_state_outside_the_stage(self):
        stage = self.saved / "LinuxServer"
        data = self.saved / "persistent"
        binary = stage / "Rylra/Binaries/Linux/RylraServer-Linux-Shipping"
        with unittest.mock.patch.object(camp, "linux_executable", return_value=binary):
            command = camp.server_command(self.name, 7777, linux_server=stage, state_dir=data)
        self.assertEqual(command[:3], [str(binary), camp.MAP, f"-UserDir={data.resolve()}/"])
        self.assertIn("-MULTIHOME=127.0.0.1", command)
        self.assertIn("-RylraHosted=meadow", command)
        self.assertNotIn("-game", command)
        self.assertNotIn("-play", command)
        self.assertFalse(any(".access" in arg or "#" in arg for arg in command))

    def test_linux_rejects_an_incomplete_package_and_wrong_architecture(self):
        server = self.saved / "Rylra/Binaries/Linux/RylraServer-Linux-Shipping"
        with self.assertRaisesRegex(ValueError, "Missing executable"):
            camp.linux_executable(self.saved)
        server.parent.mkdir(parents=True)
        server.write_bytes(b"not an executable")
        server.chmod(0o700)
        with self.assertRaisesRegex(ValueError, "x86-64"):
            camp.linux_executable(self.saved)
        # Header-level negative tests only. Neither file is launched.
        header = b"\x7fELF\x02\x01\x01" + bytes(9) + b"\x03\x00"
        server.write_bytes(header + b"\xb7\x00")
        with self.assertRaisesRegex(ValueError, "x86-64"):
            camp.linux_executable(self.saved)
        server.write_bytes(header + b"\x3e\x00")
        with self.assertRaisesRegex(ValueError, "cooked game data"):
            camp.linux_executable(self.saved)

    def test_readiness_belongs_to_requested_process_and_port(self):
        owner = Mock(pid=23)
        owner.poll.return_value = None
        marker = self.saved / "camp.ready"
        marker.write_text("23:7777")
        camp.wait_ready(owner, marker, 7777)
        owner.poll.return_value = 0
        with self.assertRaises(RuntimeError):
            camp.wait_ready(owner, marker, 7777)
        owner.poll.return_value = None
        for stale in ("22:7777", "23:7778"):
            marker.write_text(stale)
            with self.assertRaises(RuntimeError):
                camp.wait_ready(owner, marker, 7777, timeout=.01)

    def test_restart_waits_for_a_new_marker_even_when_pid_and_port_repeat(self):
        marker = self.access.with_suffix(".ready")
        marker.parent.mkdir()
        marker.write_text("7:7777")
        proc = Mock(pid=7)
        proc.poll.side_effect = [None, 1, 1]
        with patch.object(camp.subprocess, "Popen", return_value=proc), patch.object(camp.signal, "signal"), \
                patch.object(camp.time, "sleep"), self.assertRaisesRegex(RuntimeError, "stopped during startup"):
            camp.run_server(["/server/RylraServer-Linux-Shipping"], self.saved, self.name, 7777)
        self.assertEqual(marker.read_text(), "7:7777")

    def test_linux_only_publishes_udp_to_loopback(self):
        stage, state = self.saved / "LinuxServer", self.saved / "data"
        args = local.command(stage, state, self.name, 7777, "local-build", "launch")
        self.assertIn("--pull=never", args)
        self.assertIn("--user=1000:1000", args)
        self.assertEqual(args[args.index("-p") + 1], "127.0.0.1:7777:7777/udp")
        self.assertIn(str(stage.resolve()) + ":/server:ro", args)
        self.assertNotIn("--privileged", args)
        self.assertFalse(any("#" in a or ".access" in a for a in args))
        with self.assertRaises(ValueError):
            local.command(stage, stage / "state", self.name, 7777, "local-build", "launch")
        with patch.dict("os.environ", DOCKER_HOST="tcp://remote:2375"), self.assertRaises(RuntimeError):
            local.verify_local_engine()

    def test_linux_local_join_only_borrows_one_invitation(self):
        state = self.saved / "linux"
        keys = camp.provision(state / "Saved", self.name)
        remote = state / "Saved/OnlineCamps"
        (remote / "meadow.ready").write_text("123:7777")
        original = camp.provision(self.saved, self.name)
        with patch.object(camp, "MAC_SAVED", self.saved):
            with self.assertRaises(KeyboardInterrupt), local.local_invitation(state, self.name) as alias:
                access = self.access.with_name(alias + ".access")
                self.assertEqual(access.read_text().splitlines(), keys[:1])
                self.assertEqual(access.stat().st_mode & 0o777, 0o600)
                self.assertEqual(access.with_suffix(".ready").read_text(), "123:7777")
                raise KeyboardInterrupt()
        self.assertFalse(access.exists())
        self.assertFalse(access.with_suffix(".ready").exists())
        self.assertEqual(original, camp.provision(self.saved, self.name))
        self.assertEqual(keys, camp.provision(state / "Saved", self.name))

    def test_failed_visitor_shutdown_still_stops_host_and_retires_test_access(self):
        with patch.object(test_online, "ROOT", self.saved), patch.object(test_online, "port_number", return_value=7777), \
                patch.object(test_online, "saved_folder", return_value=self.saved):
            trial = test_online.Trial(SimpleNamespace(app=None, emulate=False))
        host, guest = Mock(role="host"), Mock(role="guest")
        host.proc.poll.return_value = 0
        guest.proc.poll.return_value = -9
        guest.stop.side_effect = RuntimeError("did not stop cleanly")
        trial.processes = [host, guest]
        trial.results["passed"] = True
        access = trial.private / (trial.id + ".access")
        invite = trial.private / (trial.slot + "_0.invite")
        marker = access.with_suffix(".ready")
        invite.touch()
        marker.write_text("7:7777")
        self.assertTrue(access.is_file())
        with self.assertRaisesRegex(RuntimeError, "guest: did not stop cleanly"):
            trial.cleanup()
        host.stop.assert_called_once()
        self.assertFalse(access.exists())
        self.assertFalse(invite.exists())
        self.assertFalse(marker.exists())
        self.assertFalse(json.loads((trial.report / "online.json").read_text())["passed"])

    def test_graceful_shutdown_signal_depends_on_executable(self):
        editor = Mock(args=[str(camp.EDITOR)])
        camp.stop_game(editor)
        editor.send_signal.assert_called_once_with(signal.SIGHUP)
        server = Mock(args=["/server/RylraServer-Linux-Shipping"])
        camp.stop_game(server)
        server.terminate.assert_called_once_with()

    def test_only_requested_clean_linux_shutdown_normalizes_the_exit_status(self):
        ready = self.access.with_suffix(".ready")
        ready.parent.mkdir()
        for code, stale, expected in ((143, False, 0), (143, True, 143), (-15, False, -15), (1, False, 1)):
            with self.subTest(code=code, stale=stale):
                if stale:
                    ready.touch()
                proc = Mock(args=["/server/RylraServer-Linux-Shipping"], returncode=code)
                proc.poll.return_value = None
                with patch.object(camp.sys, "platform", "linux"), patch.object(camp, "wait_ready"), \
                        patch.object(camp.subprocess, "Popen", return_value=proc), patch.object(camp.signal, "signal"), \
                        patch.object(camp, "play_client", side_effect=KeyboardInterrupt):
                    self.assertEqual(camp.run_server(proc.args, self.saved, self.name, 7777, play=True), expected)
                ready.unlink(missing_ok=True)


if __name__ == "__main__":
    unittest.main()
