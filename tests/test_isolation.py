"""Offline launcher regressions. No Steam client, game or headset required."""
from __future__ import annotations

import _winapi
from contextlib import redirect_stderr, redirect_stdout
from datetime import datetime, timedelta
from io import StringIO
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import prepare
import quest
import run
from run import steam_profiles


class SteamStatus(unittest.TestCase):
    def test_client_must_be_signed_in_and_match_the_recorded_pid(self):
        values = {"pid": 42, "ActiveUser": 1}
        with patch.object(run.winreg, "OpenKey"), patch.object(run.winreg, "QueryValueEx",
                side_effect=lambda key, name: (values[name], 4)), patch.object(run.subprocess, "check_output") as check:
            check.return_value = b'"Steam.exe","42","Console"'
            self.assertTrue(run.steam_ready())
            self.assertIn("PID eq 42", check.call_args.args[0])
            for stale in (b"", b'"steamwebhelper.exe","42"', b'No tasks'):
                check.return_value = stale
                self.assertFalse(run.steam_ready())
            check.reset_mock()
            values["ActiveUser"] = 0
            self.assertFalse(run.steam_ready())
            values.update(pid=0, ActiveUser=1)
            self.assertFalse(run.steam_ready())
            check.assert_not_called()

    def test_unavailable_client_stops_before_game_launch(self):
        with patch.object(run.winreg, "OpenKey", side_effect=FileNotFoundError):
            self.assertFalse(run.steam_ready())
        with patch.object(run.winreg, "OpenKey"), patch.object(run.winreg, "QueryValueEx", return_value=(42, 4)), \
                patch.object(run.subprocess, "check_output", side_effect=run.subprocess.TimeoutExpired("tasklist", 8)):
            self.assertFalse(run.steam_ready())


class Isolation(unittest.TestCase):
    def setUp(self):
        scratch = ROOT / "local/review-isolation"
        self.assertEqual(scratch.resolve(), scratch)
        scratch.mkdir(exist_ok=True, parents=True)
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory(dir=scratch)))
        local = self.root / "local"
        build, runtime = local / "build", local / "runtime"
        build.mkdir(parents=True)
        runtime.mkdir()
        for module in (run, prepare):
            self.enterContext(patch.multiple(module, ROOT=self.root, LOCAL=local, BUILD=build,
                                             RUNTIME=runtime, APP=runtime / "bin64/TinyBigVR.exe"))
        self.enterContext(redirect_stdout(StringIO()))
        self.enterContext(patch.object(run, "copy"))
        self.enterContext(patch.object(run, "sha", return_value=run.VR_SHA))
        self.profiles = self.enterContext(patch.object(run, "steam_profiles", return_value={}))
        self.steam = self.enterContext(patch.object(run, "steam_ready", return_value=True))
        self.prepare = self.enterContext(patch.object(run, "prepare"))
        self.build = self.enterContext(patch.object(run, "build", side_effect=self.compile))
        self.compile(True)
        self.probe = self.enterContext(patch.object(run.subprocess, "run"))
        self.probe.return_value.returncode = 0
        self.launch = self.enterContext(patch.object(run.subprocess, "Popen"))
        # Unlike the game, two mocked sessions can finish in the same
        # Windows clock tick. Give each launch a distinct capture path.
        clock = self.enterContext(patch.object(run, "datetime"))
        clock.now.side_effect = lambda: datetime(2026, 1, 1) + timedelta(seconds=self.launch.call_count)
        self.game = self.launch.return_value.__enter__.return_value
        self.game.wait.side_effect = self.finish
        self.log = "[persistence] Steam Cloud disabled"
        self.status = "stereo=1 failed=0"
        self.validation = "VUID-CoreValidation-Initialize\nVUID-CoreValidation-Destroy\n"

    def compile(self, lab):
        for name in ("check_xr.exe", "openxr_loader.dll", "TinyVRPad.dll"):
            (run.BUILD / name).touch()
        if lab:
            (run.BUILD / "TinyVRLab.dll").touch()

    def finish(self, **kwargs):
        run.write("logfile.txt", self.log)
        run.write("TinyVR.log", self.status)
        opts = self.launch.call_args.kwargs
        opts["stdout"].write(self.validation.encode())
        if opts["env"].get("TINYVR_LAB"):
            folder = Path(opts["env"]["TINYVR_OUT"])
            (folder / "runtime.log").write_text("end frames=28 stereo=28 errors=0 pulses=0\n")
        return 0

    def play(self, *flags):
        with patch.object(sys, "argv", ["run.py", "--scene", "still", "--frames", "28", *flags]):
            return run.run(run.parse())

    def test_menu_persists_only_real_sessions(self):
        prefs = run.LOCAL / "preferences.json"
        self.status += ("\nplaying=02bridge index=3 frame=14\npreference scale=0.75"
                        "\npreference height=0.40\npreference turn=45\npreference story=1\n")
        self.assertEqual(self.play("--menu"), 0)
        saved = prefs.read_bytes()
        self.assertEqual(json.loads(saved), {"last":"02bridge", "scale":.75, "height":.40, "turn":45, "story":1})
        self.status = "stereo=1 failed=0\nplaying=06endfight index=6 frame=82\npreference scale=0.55\n"
        with patch.dict(os.environ, TINYVR_LAST="8", TINYVR_SCALE="1", TINYVR_TIMELINE_TEST="ending"):
            for mode in ("--lab", "--preview"):
                self.assertEqual(self.play(mode, "--menu"), 0)
                env = self.launch.call_args.kwargs["env"]
                for key in ("TINYVR_LAST", "TINYVR_SCALE", "TINYVR_TURN", "TINYVR_STORY", "TINYVR_TIMELINE_TEST"):
                    self.assertNotIn(key, env)
        self.assertEqual(saved, prefs.read_bytes())
        self.status = "stereo=1 failed=0"
        self.assertEqual(self.play("--menu", "--height", "0.28"), 0)
        env = self.launch.call_args.kwargs["env"]
        self.assertEqual([env.get("TINYVR_" + k) for k in ("LAST","TURN","SCALE","HEIGHT","STORY")],
                         ["3","45","0.75","0.28","1"])
        self.assertEqual(self.play("--level", "01bcliff"), 0)
        self.assertNotIn("TINYVR_STORY", self.launch.call_args.kwargs["env"])
        self.assertEqual(saved, prefs.read_bytes())

    def test_language_is_opt_in_and_persists_across_launch_modes(self):
        prefs = run.LOCAL / "preferences.json"
        with patch.dict(os.environ, TINYVR_LANGUAGE="pt-BR"):
            self.status = "stereo=1 failed=0\npreference language=pt-BR\n"
            self.assertEqual(self.play("--menu"), 0)
            self.assertIsNone(self.launch.call_args.kwargs["env"].get("TINYVR_LANGUAGE"))
            self.assertEqual(json.loads(prefs.read_bytes()), {"language": "pt-BR"})
            self.status = "stereo=1 failed=0\npreference language=en\n"
            for mode in ("--lab", "--preview"):
                self.assertEqual(self.play(mode, "--menu"), 0)
                self.assertIsNone(self.launch.call_args.kwargs["env"].get("TINYVR_LANGUAGE"))
            self.status = "stereo=1 failed=0\npreference language=es\n"
            self.assertEqual(self.play(), 0)
            self.assertEqual(self.launch.call_args.kwargs["env"]["TINYVR_LANGUAGE"], "pt-BR")
            self.status = "stereo=1 failed=0\npreference language=pt-BR\npreference language=en\n"
            self.assertEqual(self.play("--menu"), 0)
            self.assertEqual(self.launch.call_args.kwargs["env"]["TINYVR_LANGUAGE"], "pt-BR")
            self.assertEqual(json.loads(prefs.read_bytes()), {"language": "en"})
            self.status = "stereo=1 failed=0\n"
            self.assertEqual(self.play("--menu"), 0)
            self.assertEqual(self.launch.call_args.kwargs["env"]["TINYVR_LANGUAGE"], "en")

    def test_comfort_preferences_across_menu_direct_levels_and_simulation(self):
        path = run.LOCAL / "preferences.json"
        keys = ("TINYVR_SPEED", "TINYVR_VIGNETTE", "TINYVR_HAND_RELATIVE", "TINYVR_TELEPORT")
        with patch.dict(os.environ, {key: "1" for key in keys}):
            self.status = ("stereo=1 failed=0\npreference speed=75\npreference vignette=2\n"
                           "preference hand_relative=1\npreference teleport=1\npreference language=pt-BR\n")
            self.assertEqual(self.play("--menu"), 0)
            env = self.launch.call_args.kwargs["env"]
            self.assertEqual([env.get(k) for k in keys], [None] * len(keys))
            saved = path.read_bytes()
            self.assertEqual(json.loads(saved), {"speed": 75, "vignette": 2, "hand_relative": 1, "teleport": 1, "language": "pt-BR"})
            self.status = ("stereo=1 failed=0\npreference speed=100\npreference vignette=0\n"
                           "preference hand_relative=0\npreference teleport=0\n")
            for mode in ("--lab", "--preview"):
                self.assertEqual(self.play(mode, "--menu"), 0)
                env = self.launch.call_args.kwargs["env"]
                self.assertEqual([env.get(k) for k in keys], [None] * len(keys))
                self.assertEqual(path.read_bytes(), saved)
            self.assertEqual(self.play("--level", "01bcliff"), 0)
            env = self.launch.call_args.kwargs["env"]
            self.assertEqual([env.get(k) for k in keys], ["75", "2", "1", "1"])
            self.assertEqual(json.loads(path.read_bytes()), {
                "speed": 100, "vignette": 0, "hand_relative": 0, "teleport": 0, "language": "pt-BR"})
            path.write_text('{"speed":0,"vignette":4,"hand_relative":true,"teleport":"1"}', encoding="utf8")
            self.status = "stereo=1 failed=0\n"
            self.assertEqual(self.play("--menu"), 0)
            env = self.launch.call_args.kwargs["env"]
            self.assertEqual([env.get(k) for k in keys], [None] * len(keys))

    def test_invalid_preferences_and_failed_run(self):
        prefs = run.LOCAL / "preferences.json"
        for data in (b'{', b'[]', b'{"last":"07outro","scale":1e8,"height":null,"story":true,"turn":"3","language":"pt"}'):
            prefs.write_bytes(data)
            self.status = "stereo=1 failed=1\nplaying=02bridge index=3 frame=14\npreference height=0.4\n"
            self.assertNotEqual(self.play("--menu"), 0)
            self.assertEqual(prefs.read_bytes(), data)
            env = self.launch.call_args.kwargs["env"]
            for key in ("TINYVR_SCALE", "TINYVR_HEIGHT", "TINYVR_TURN", "TINYVR_STORY", "TINYVR_LAST", "TINYVR_LANGUAGE"):
                self.assertNotIn(key, env)

    def test_forced_endings_only_available_in_lab(self):
        with redirect_stderr(StringIO()):
            for scene in ("ending", "credits"):
                for flags in ((), ("--preview",)):
                    with self.assertRaises(SystemExit):
                        self.play(*flags, "--scene", scene)
        self.launch.assert_not_called()
        self.assertEqual(self.play("--lab", "--scene", "ending", "--level", "retro02"), 0)
        self.assertEqual(self.launch.call_args.kwargs["env"]["TINYVR_TIMELINE_TEST"], "retro")
        with patch.dict(os.environ, TINYVR_TIMELINE_TEST="ending", TINYVR_DIAGNOSTICS="1"):
            self.assertEqual(self.play("--menu"), 0)
            env = self.launch.call_args.kwargs["env"]
            self.assertNotIn("TINYVR_TIMELINE_TEST", env)
            self.assertNotIn("TINYVR_DIAGNOSTICS", env)

    def test_shared_preferences_file_is_not_touched(self):
        external = self.root / "unchanged.json"
        external.write_text("{}", encoding="utf8")
        (run.LOCAL / "preferences.json").hardlink_to(external)
        with self.assertRaises(RuntimeError):
            self.play("--menu")
        self.launch.assert_not_called()
        self.assertEqual(external.read_bytes(), b"{}")

    def test_exclusive_lock(self):
        with run.reservation(), self.assertRaises(RuntimeError):
            with run.reservation():
                self.fail("Second session acquired a live lock")
        with run.reservation():
            pass

    def test_preparation_refuses_game_inside_or_around_the_copy(self):
        for source in (run.LOCAL, run.RUNTIME, run.RUNTIME / "game"):
            with self.subTest(source=source), patch.object(prepare, "source_folder", return_value=source):
                with self.assertRaisesRegex(RuntimeError, "independente"):
                    prepare.prepare()
                self.assertFalse(list(run.RUNTIME.iterdir()))

    def test_shared_installation_file_untouched(self):
        installed = self.root / "installed.lua"
        installed.write_bytes(b"original")
        (run.RUNTIME / "level.lua").hardlink_to(installed)
        with self.assertRaises(RuntimeError):
            prepare.write("level.lua", b"practice")
        self.assertEqual(installed.read_bytes(), b"original")

    def expect_shared_file_refused(self, target):
        external = self.root / target.name
        external.write_bytes(b"" if target.suffix == ".lock" else b"original")
        before = external.read_bytes()
        target.hardlink_to(external)
        with self.assertRaises(RuntimeError):
            with run.reservation():
                self.play("--lab")
        self.launch.assert_not_called()
        self.assertEqual(external.read_bytes(), before)

    def test_shared_local_save(self):
        self.expect_shared_file_refused(run.RUNTIME / "default.save")

    def test_shared_console(self):
        self.expect_shared_file_refused(run.RUNTIME / "console.log")

    def test_shared_manifest(self):
        self.expect_shared_file_refused(run.BUILD / "lab.json")

    def test_shared_lock(self):
        self.expect_shared_file_refused(run.LOCAL / "session.lock")

    def expect_redirect_refused(self, path):
        external = self.root / ("shared-" + path.name)
        external.mkdir()
        _winapi.CreateJunction(str(external), str(path))
        try:
            with self.assertRaises(RuntimeError):
                self.play("--lab")
            self.launch.assert_not_called()
            self.assertFalse(list(external.iterdir()))
        finally:
            path.rmdir()

    def test_redirected_evidence(self):
        self.expect_redirect_refused(run.ROOT / "evidence")

    def test_redirected_profile(self):
        self.expect_redirect_refused(run.LOCAL / "profile")

    def test_no_runtime_no_game(self):
        self.probe.return_value.returncode = 2
        self.assertEqual(self.play(), 2)
        self.prepare.assert_not_called()
        self.launch.assert_not_called()
        self.profiles.assert_not_called()

    def test_missing_steam_never_opens_the_game(self):
        self.steam.return_value = False
        for mode in (("--menu",), ("--lab",), ("--preview",)):
            with redirect_stderr(StringIO()) as message:
                self.assertEqual(self.play(*mode), 7)
            self.assertIn("Open Steam", message.getvalue())
        self.assertEqual(self.play("--check"), 0)
        self.assertEqual(self.steam.call_count, 3)
        self.prepare.assert_not_called()
        self.launch.assert_not_called()
        self.profiles.assert_not_called()
        self.assertFalse((run.LOCAL / "practice.pending").exists())
        self.assertFalse((run.LOCAL / "simulation.pending").exists())

    def test_probe_creates_no_game_session_or_capture(self):
        self.assertEqual(self.play("--lab", "--check"), 0)
        self.prepare.assert_not_called()
        self.launch.assert_not_called()
        self.profiles.assert_not_called()
        self.assertFalse((self.root / "evidence").exists())

    def test_standalone_rejects_simulated_headset_label(self):
        with self.assertRaises(ValueError):
            quest.launch(lab="headset")
        self.probe.assert_not_called()
        self.launch.assert_not_called()

    def test_standalone_no_runtime_no_game_or_profile(self):
        self.probe.return_value.returncode = 2
        with patch.multiple(quest, ROOT=self.root, BUILD=run.BUILD):
            with self.assertRaisesRegex(RuntimeError, "Quest connection"):
                quest.launch()
            self.assertEqual(self.probe.call_args.kwargs["env"]["TINYVR_LANGUAGE"], "en")
            settings = run.LOCAL / "preferences.json"
            data = b'{"language":"pt-BR","scale":0.75,"last":"01tutorial"}'
            settings.write_bytes(data)
            with self.assertRaisesRegex(RuntimeError, "conexão do Quest"):
                quest.launch()
            env = self.probe.call_args.kwargs["env"]
            self.assertEqual(env["TINYVR_LANGUAGE"], "pt-BR")
            self.assertNotIn("TINYVR_SCALE", env)
            self.assertNotIn("TINYVR_LAST", env)
            self.assertEqual(settings.read_bytes(), data)
        self.assertEqual(self.probe.call_count, 2)
        self.prepare.assert_not_called()
        self.launch.assert_not_called()
        self.profiles.assert_not_called()
        self.assertFalse((self.root / "evidence").exists())

    def test_updated_native_controls_are_rebuilt_before_loading_lua(self):
        source = run.ROOT / 'src'
        source.mkdir()
        (source / 'pad.def').write_text('tb_teleport\ntb_landing\n')
        os.utime(run.BUILD / 'TinyVRPad.dll', (1000000000, 1000000000))
        self.assertEqual(self.play("--check"), 0)
        self.build.assert_not_called()
        self.assertEqual(self.play("--menu"), 0)
        self.build.assert_called_once_with(False)
        self.build.reset_mock()
        self.assertEqual(self.play("--menu"), 0)
        self.build.assert_not_called()
        scenarios = run.ROOT / 'tests'
        scenarios.mkdir()
        (scenarios / 'panel_input.hpp').touch()
        os.utime(run.BUILD / 'TinyVRLab.dll', (1000000000, 1000000000))
        self.assertEqual(self.play("--lab"), 0)
        self.build.assert_called_once_with(True)

    def test_missing_component_rebuilt(self):
        for name in ("openxr_loader.dll", "TinyVRPad.dll"):
            with self.subTest(name=name):
                (run.BUILD / name).unlink()
                self.build.reset_mock()
                self.assertEqual(self.play(), 0)
                self.build.assert_called_once_with(False)

    def test_bad_practice_image_never_launched(self):
        run.sha.return_value = "other image"
        with self.assertRaises(RuntimeError):
            self.play()
        self.launch.assert_not_called()

    def test_missing_local_persistence_fails(self):
        self.log = ""
        self.assertNotEqual(self.play(), 0)

    def inventory(self):
        with patch.object(run.winreg, "OpenKey"), \
             patch.object(run.winreg, "QueryValueEx", return_value=(str(self.root), 1)):
            return steam_profiles()

    def test_unavailable_inventory_is_not_an_empty_inventory(self):
        with self.assertRaisesRegex(RuntimeError, "saves da Steam"):
            self.inventory()

    def test_profile_without_game_data_and_separate_accounts(self):
        data = self.root / "userdata"
        (data / "111").mkdir(parents=True)
        self.assertEqual(self.inventory(), {})
        paths = [data / name / "remote" for name in ("111/205910", "222/205910", "111/789")]
        for folder in paths:
            folder.mkdir(parents=True)
            (folder / "default.save").touch()
            (folder / "notes.txt").touch()
        self.assertEqual(set(self.inventory()), {paths[0] / "default.save", paths[1] / "default.save"})

    def test_profile_check_even_when_wait_fails(self):
        self.game.wait.side_effect = OSError("wait")
        self.profiles.side_effect = [{"test": "before"}, {"test": "after"}]
        with self.assertRaisesRegex(RuntimeError, "saves da Steam"):
            self.play()
        self.assertEqual(self.profiles.call_count, 2)

    def test_timeout_stops_the_child_and_checks_profiles(self):
        self.game.poll.return_value = None
        self.game.wait.side_effect = [run.subprocess.TimeoutExpired("practice", 1), 0]
        self.assertEqual(self.play("--lab", "--timeout", "1"), 30)
        self.game.terminate.assert_called_once_with()
        self.assertEqual(self.game.wait.call_count, 2)
        self.assertEqual(self.profiles.call_count, 2)

    def test_fatal_lab_message_has_no_unattended_prompt(self):
        def fatal(**kwargs):
            if kwargs:
                run.write("logfile.txt", self.log + "\n[kernel] Kernel switch to State: KERNEL_ERROR")
                raise run.subprocess.TimeoutExpired("practice", 1)
            return 0
        self.game.poll.return_value = None
        self.game.wait.side_effect = fatal
        self.assertEqual(self.play("--lab"), 30)
        self.game.terminate.assert_called_once_with()
        self.assertEqual(self.game.wait.call_count, 2)
        self.assertEqual(self.profiles.call_count, 2)

    def test_stats_checked_before_optional_capture_copy(self):
        for record in ("Stored stats to Steam", "Stored achievement to Steam"):
            with self.subTest(record=record):
                self.log = "[steamcomponent] " + record
                with patch.object(run.shutil, "copyfile", side_effect=OSError("disk")):
                    with self.assertRaisesRegex(RuntimeError, "perfil externo"):
                        self.play("--lab")

    def test_validation_catches_messages_without_vuid(self):
        self.validation += "[VALID_WARNING|UNASSIGNED] warning\n"
        self.assertNotEqual(self.play("--lab", "--validation"), 0)

    def test_incomplete_validation_fails(self):
        self.validation = "VUID-CoreValidation-Initialize\n"
        self.assertNotEqual(self.play("--lab", "--validation"), 0)

    def test_lab_preserves_practice_profile_and_retains_its_own_progress(self):
        practice = run.RUNTIME / "default.save"
        practice.write_bytes(b"user")
        previous = []
        def during(**kwargs):
            previous.append(practice.read_bytes() if practice.exists() else None)
            practice.write_bytes(b"test")
            return self.finish(**kwargs)
        self.game.wait.side_effect = during
        for mode in ("--lab", "--preview"):
            self.assertEqual(self.play(mode), 0)
            self.assertEqual(practice.read_bytes(), b"user")
        self.assertEqual(previous, [None, b"test"])
        self.assertEqual(self.play(), 0)
        self.assertEqual(previous[-1], b"user")

    def test_lab_restores_practice_save_if_child_fails(self):
        practice = run.RUNTIME / "default.save"
        practice.write_bytes(b"user")
        def interrupted(**kwargs):
            practice.write_bytes(b"sim")
            raise OSError("interrupted")
        self.game.wait.side_effect = interrupted
        with self.assertRaisesRegex(OSError, "interrupted"):
            self.play("--lab")
        self.assertEqual(practice.read_bytes(), b"user")
        self.assertEqual(self.profiles.call_count, 2)

    def test_fresh_lab_leaves_no_practice_save(self):
        practice = run.RUNTIME / "default.save"
        def during(**kwargs):
            practice.write_bytes(b"sim")
            return self.finish(**kwargs)
        self.game.wait.side_effect = during
        self.assertEqual(self.play("--lab"), 0)
        self.assertFalse(practice.exists())
        self.assertFalse((run.LOCAL / "simulation.pending").exists())

    def test_interrupted_first_simulation_cannot_become_a_player_save(self):
        slot = run.RUNTIME / "default.save"
        simulation = run.LOCAL / "profile/simulation.save"
        def conflict(**kwargs):
            slot.write_bytes(b"new simulation")
            simulation.write_bytes(b"unexpected file")
            return self.finish(**kwargs)
        self.game.wait.side_effect = conflict
        with self.assertRaises(FileExistsError):
            self.play("--lab")
        self.assertEqual(slot.read_bytes(), b"new simulation")
        self.assertEqual(simulation.read_bytes(), b"unexpected file")
        self.launch.reset_mock()
        with self.assertRaisesRegex(RuntimeError, "sessão interrompida"):
            self.play()
        self.launch.assert_not_called()

    def test_empty_slot_marker_guard(self):
        marker = run.LOCAL / "simulation.pending"
        marker.touch()
        for mode in ([], ["--lab"], ["--preview"]):
            with self.assertRaisesRegex(RuntimeError, "sessão interrompida"):
                self.play(*mode)
            self.assertTrue(marker.is_file())
        self.launch.assert_not_called()

    def test_saved_practice_copy_never_overwritten(self):
        parked = run.LOCAL / "practice.pending"
        parked.write_bytes(b"pending recovery")
        for mode in ([], ["--lab"], ["--preview"]):
            with self.assertRaisesRegex(RuntimeError, "sessão interrompida"):
                self.play(*mode)
            self.assertEqual(parked.read_bytes(), b"pending recovery")
        self.launch.assert_not_called()

    def test_shared_lab_save_refused(self):
        (run.LOCAL / 'profile').mkdir()
        self.expect_shared_file_refused(run.LOCAL / 'profile' / 'simulation.save')

    def test_lab_success_and_monitoring(self):
        self.assertEqual(self.play("--lab", "--validation"), 0)
        self.assertEqual(self.profiles.call_count, 2)
        self.assertEqual(self.launch.call_args.kwargs["cwd"], run.RUNTIME)
        self.assertEqual(self.launch.call_args.kwargs["env"]["APPDATA"], str(run.LOCAL / "profile"))


if __name__ == "__main__":
    unittest.main()
