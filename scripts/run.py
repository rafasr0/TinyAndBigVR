"""Run the isolated Steam build through the installed OpenXR runtime or the test DLL."""
from __future__ import annotations

import argparse
from contextlib import contextmanager, nullcontext
from datetime import datetime
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import winreg

from build import ROOT, LOCAL, BUILD, BIN, build, sha, stale
from isolate import VR_SHA
import campaign
import preferences
from prepare import RUNTIME, APP, LEVELS, copy, prepare, private_path, reservation, write

SCENES = ('demo', 'still', 'cut', 'vertical', 'rope', 'rocket', 'loss', 'tracking', 'walk', 'turn', 'tug',
          'tour', 'fall', 'explore', 'reset', 'quit', 'menu', 'pointer', 'journey', 'film',
          'stages', 'ending', 'credits', 'lesson', 'language', 'comfort', 'comfort_pt', 'speed50',
          'speed75', 'speed100', 'teleport')


def steam_ready():
    # The game shows a blocking dialog if the Steam client is closed.
    # A stale registry entry alone does not prove a live client.
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam\ActiveProcess") as key:
            pid = int(winreg.QueryValueEx(key, "pid")[0])
            if pid <= 0 or not winreg.QueryValueEx(key, "ActiveUser")[0]:
                return False
        tasklist = Path(os.environ["SystemRoot"]) / "System32/tasklist.exe"
        output = subprocess.check_output(
            [tasklist, "/fi", f"PID eq {pid}", "/fo", "csv", "/nh"], timeout=8,
            creationflags=subprocess.CREATE_NO_WINDOW, stderr=subprocess.DEVNULL)
        return output.lower().startswith(b'"steam.exe"')
    except (KeyError, OSError, ValueError, subprocess.SubprocessError):
        return False


def steam_profiles():
    # glob() can silently turn an inaccessible profile into an empty result.
    # A new account may have no Tiny & Big directory yet, which is valid.
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as key:
            home = Path(winreg.QueryValueEx(key, "SteamPath")[0])
        if not home.is_absolute():
            raise ValueError("Pasta do cliente inválida.")
        saves = {}
        for user in (home / "userdata").iterdir():
            if not user.is_dir():
                continue
            try:
                entries = list((user / "205910/remote").iterdir())
            except FileNotFoundError:
                continue
            for file in entries:
                if file.suffix.lower() == ".save":
                    saves[file] = sha(file)
        return saves
    except (OSError, ValueError, TypeError) as exc:
        raise RuntimeError("Não foi possível conferir os saves da Steam. Confira se o cliente está aberto.") from exc


def options(lab, size):
    # The actual eye rectangles are selected by the runtime. This is the
    # enclosing square rendered by Scape, independent of the desktop mirror.
    defaults = f"""[display]
fullscreen = false
width = 1280
height = 640
vsync = false
[game]
application = TinyAndBigVRLab
loadingscreen.pressakey = false
dialog = false
sleep = false
[renderer]
targetWidth = {size}
targetHeight = {size}
fxaa = false
dof = false
"""
    write('assets/defaults.txt', 'retail = true\n[game]\nname = episode1\nlanguage = en\n'
          'preload = true\n[input]\ninvertMouse = false\n[physics]\nparallel = true\n' + defaults)
    if lab:
        defaults += "[audio]\nvolumeMusic = 0\nvolumeSound = 0\n"
    write('options.txt', defaults)


def lab_environment(args, out, env):
    manifest = private_path(BUILD / 'lab.json')
    data = {"file_format_version": "1.0.0", "runtime": {"library_path": str(BUILD / "TinyVRLab.dll")}}
    manifest.write_text(json.dumps(data), encoding="utf8")
    env.update(XR_RUNTIME_JSON=str(manifest), TINYVR_LAB="1", TINYVR_OUT=str(out),
               TINYVR_DIAGNOSTICS="1", TINYVR_SCENE=args.scene, TINYVR_FRAMES=str(args.frames),
               TINYVR_TEST_SIZE=str(args.size), TINYVR_SHOTS=args.shots,
               TINYVR_RECORD_STEP=str(args.record_step))
    if args.lab and args.scene in ("ending", "credits"):
        retro = args.scene == "ending" and args.level in campaign.RETRO
        env["TINYVR_TIMELINE_TEST"] = "retro" if retro else args.scene
    if args.validation:
        env.update(XR_API_LAYER_PATH=str(BIN / "api_layers"),
                   XR_ENABLE_API_LAYERS="XR_APILAYER_LUNARG_core_validation")


@contextmanager
def simulation_save():
    """Separate the engine's one local save slot from a player's VR session.

    Called only while holding reservation(). On Windows rename refuses an
    existing destination, keeping both files intact in case of a conflict.
    Never move or write anything in the Steam installation or userdata.
    """
    slot = private_path(RUNTIME / "default.save")
    parked = private_path(LOCAL / "practice.pending")
    simulation = private_path(LOCAL / "profile/simulation.save")
    original = slot.exists()
    if original:
        slot.rename(parked)
    else:
        # No practice file to mark an interrupted first run. Reserve the
        # empty slot explicitly so a test save cannot be mistaken for one.
        empty = private_path(LOCAL / "simulation.pending")
        empty.touch(exist_ok=False)
        marker = empty.stat()
    try:
        if simulation.exists():
            simulation.rename(slot)
        try:
            yield
        finally:
            if private_path(slot).exists():
                slot.rename(private_path(simulation))
    finally:
        if original:
            private_path(parked).rename(private_path(slot))
        elif not private_path(slot).exists():
            current = private_path(empty).stat()
            if current.st_ino == marker.st_ino and current.st_size == 0 and current.st_mtime_ns == marker.st_mtime_ns:
                empty.unlink()


def play(args, lab, env):
    startup = subprocess.STARTUPINFO()
    if args.lab:
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = 0
    cmd = [str(APP), '--level=' + campaign.stage(args.level), '--dialog=false', '--sleep=false']
    with private_path(RUNTIME / "console.log").open('wb') as stdout:
        with subprocess.Popen(cmd, env=env, cwd=RUNTIME, stdout=stdout, stderr=subprocess.STDOUT,
                              startupinfo=startup) as process:
            try:
                if args.lab:
                    # A fatal Lua exception can leave a modal support prompt
                    # behind after Scape has shut down. Never accept that
                    # prompt or leave an unattended lab run waiting on it.
                    for _ in range(max(0, args.timeout-1)):
                        try:
                            return process.wait(timeout=1)
                        except subprocess.TimeoutExpired:
                            with (RUNTIME / "logfile.txt").open("rb") as log:
                                log.seek(max(0, log.seek(0, 2)-32768))
                                tail = log.read()
                            if b'KERNEL_ERROR' in tail or b'[main:54:error]' in tail:
                                print("O motor encerrou com erro. Consulte logfile.txt.", flush=True)
                                raise
                return process.wait(timeout=1 if args.lab else args.timeout if lab else None)
            except (subprocess.TimeoutExpired, KeyboardInterrupt):
                if process.poll() is None:
                    process.terminate()
                process.wait()
                print("Sessão interrompida." if env.get("TINYVR_LANGUAGE") == "pt-BR" else "Session interrupted.", flush=True)
                return 30


def native_update(lab):
    # Updated Lua can require new entry points from TinyVRPad. Rebuild old
    # binaries on source upgrades before copying the scripts into the game.
    source = ROOT / "src"
    common = [*source.glob("*.hpp"), *(ROOT / "scripts").glob("build.py")]
    if stale(BUILD / "TinyVRPad.dll", [*common, *source.glob("*.cpp"), *source.glob("*.def")]):
        return True
    tests = ROOT / "tests"
    return lab and stale(BUILD / "TinyVRLab.dll", [*common, *tests.glob("*.hpp"), *tests.glob("runtime.cpp")])


def run(args):
    lab = args.lab or args.preview
    env = dict(os.environ)
    for k in ("TINYVR_LAB", "TINYVR_DIAGNOSTICS", "TINYVR_OUT", "TINYVR_RETRO", "TINYVR_MENU",
              "TINYVR_TIMELINE_TEST", "TINYVR_LANGUAGE", "TINYVR_LAST",
              *("TINYVR_" + key.upper() for key in preferences.CHOICES)):
        env.pop(k, None)
    settings_path = LOCAL / "preferences.json"
    if not lab:
        saved = preferences.load(settings_path, env, args.menu)
    pt_br = env.get("TINYVR_LANGUAGE") == "pt-BR"
    if args.level in campaign.RETRO:
        env["TINYVR_RETRO"] = args.level
    if args.menu:
        env["TINYVR_MENU"] = "1"
    if args.story:
        env["TINYVR_STORY"] = "1"
    required = ['check_xr.exe', 'openxr_loader.dll']
    if not args.check:
        required.append('TinyVRPad.dll')
    if lab:
        required.append('TinyVRLab.dll')
    binaries = [private_path(BUILD / name) for name in required]
    if args.build or not all(path.is_file() for path in binaries) or (not args.check and native_update(lab)):
        private_path(LOCAL / 'deps', directory=True)
        build(lab)
    if lab:
        out = ROOT / 'evidence' / (datetime.now().strftime("%Y%m%d-%H%M%S-%f-") + args.scene)
        lab_environment(args, out, env)
    if args.scale is not None:
        env['TINYVR_SCALE'] = str(args.scale)
    if args.height is not None:
        env['TINYVR_HEIGHT'] = str(args.height)
    if args.turn is not None:
        env['TINYVR_TURN'] = str(args.turn)
    # Leave the system's runtime, settings and registry alone. A user
    # session cannot silently fall back to our test runtime.
    probe = subprocess.run([BUILD / 'check_xr.exe'], env=env, cwd=BUILD,
                           stderr=None if lab else subprocess.PIPE)
    if probe.returncode or args.check:
        return probe.returncode
    if not steam_ready():
        print("Abra a Steam, entre na sua conta e tente de novo." if pt_br
              else "Open Steam, sign in and try again.", file=sys.stderr)
        return 7
    # The engine writes this file itself, outside of prepare.write().
    private_path(RUNTIME / 'default.save')
    for marker in ('practice.pending', 'simulation.pending'):
        if private_path(LOCAL / marker).exists():
            raise RuntimeError(f'Sinal de sessão interrompida em local/{marker}. '
                               'Consulte docs/validacao.md antes de iniciar.')
    if lab:
        state = private_path(LOCAL / "profile", directory=True)
        private_path(out, directory=True).mkdir(parents=True)
        print("Simulação local com o jogo real. Saída em", out, flush=True)
    prepare(pt_br=pt_br)
    if lab:
        copy(ROOT / 'tests/diagnostics.lua', RUNTIME / 'tinyvr/diagnostics.lua')
    options(lab, args.size)
    if sha(APP) != VR_SHA:
        raise RuntimeError("Cópia inesperada. Inicialização cancelada.")
    if lab:
        state.mkdir(exist_ok=True)
        env.update(APPDATA=str(state), LOCALAPPDATA=str(state))
    write("TinyVR.log", "")
    write("logfile.txt", "")
    if args.menu:
        label = "Menu VR" if pt_br else "VR Menu"
    else:
        area = campaign.AREAS[args.level]
        label = area.pt_br[0] if pt_br else area.title
    print("Carregando" if pt_br else "Loading", label, flush=True)
    before = steam_profiles()
    try:
        with simulation_save() if lab else nullcontext():
            result = play(args, lab, env)
    finally:
        # A launch error, missing renderer log or full capture drive must
        # never prevent the save and external profile checks.
        if before != steam_profiles():
            raise RuntimeError("Houve alteração nos saves da Steam durante a sessão.")
        log = (RUNTIME / 'logfile.txt').read_text(encoding='latin1')
        if '[steamcomponent] Stored stats to Steam' in log or '[steamcomponent] Stored achievement to Steam' in log:
            raise RuntimeError('O jogo registrou uma atualização do perfil externo. Confira o log da cópia.')
    path = RUNTIME / "TinyVR.log"
    status = path.read_text(encoding='utf8', errors='replace')
    if lab:
        shutil.copyfile(path, out / "TinyVR.log")
    isolated = "[persistence] Steam Cloud disabled" in log
    if lab:
        print("Saves Steam inalterados. Cópia com save local confirmado =", isolated)
    if not isolated or 'ERROR' in status or 'failed=1' in status or 'stereo=' not in status:
        result = result or 21
    if lab:
        if args.validation:
            console = (RUNTIME / "console.log").read_text(encoding='utf8', errors='replace')
            records = [x for x in console.splitlines()
                       if 'VUID-' in x or 'VALID_ERROR' in x or 'VALID_WARNING' in x]
            (out / 'validation.log').write_text('\n'.join(records), encoding='utf8')
            if ('VUID-CoreValidation-Initialize' not in console or 'VUID-CoreValidation-Destroy' not in console
                    or 'VALID_ERROR' in console or 'VALID_WARNING' in console):
                print('Confira a validação em', out / 'validation.log')
                result = result or 23
        runtime = out / "runtime.log"
        lines = runtime.read_text().splitlines() if runtime.is_file() else []
        expected = args.frames - (max(0, min(48, args.frames) - 42) if args.scene == 'loss' else 0)
        if lines:
            print(lines[-1])
        if args.scene == 'quit':
            if 'held exit received' not in lines or "errors=0" not in lines[-1]:
                result = result or 22
        elif not lines or f"end frames={args.frames} stereo={expected} errors=0 " not in lines[-1]:
            result = result or 22
    if not lab and not result:
        try:
            preferences.save(settings_path, saved, status)
        except OSError as exc:
            print("Falha ao gravar as preferências de VR." if pt_br else "Could not save VR preferences.", exc)
    if result:
        print("Falha ao executar o mod." if pt_br else "The mod could not run.", hex(result & 0xffffffff))
        print(status[-1700:])
        print("Detalhes em" if pt_br else "See", path, "e" if pt_br else "and", RUNTIME / "logfile.txt")
    return result


def parse():
    parser = argparse.ArgumentParser()
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--lab", action="store_true", help="simular sem abrir a janela")
    group.add_argument("--preview", action="store_true", help="demonstração local no monitor")
    parser.add_argument("--build", action="store_true", help="recompilar o código alterado")
    parser.add_argument("--check", action="store_true", help="somente identificar o runtime OpenXR")
    start = parser.add_mutually_exclusive_group()
    start.add_argument("--level", choices=LEVELS, default=campaign.TITLE)
    start.add_argument("--menu", action="store_true", help="abrir o menu em VR")
    parser.add_argument("--story", action="store_true", help="manter as aberturas originais no telão")
    parser.add_argument("--scene", choices=SCENES, default='demo')
    parser.add_argument("--validation", action="store_true")
    parser.add_argument("--size", type=int)
    parser.add_argument("--scale", type=float)
    parser.add_argument("--height", type=float)
    parser.add_argument("--turn", type=float)
    parser.add_argument("--frames", type=int, default=890)
    parser.add_argument("--record-step", type=int, default=0, help="gravar o olho esquerdo a cada N quadros")
    parser.add_argument("--shots", default="1,42,111,180,307,393")
    parser.add_argument("--timeout", type=int, default=45)
    args = parser.parse_args()
    if args.scene in ("ending", "credits") and not args.lab:
        parser.error('Os testes de progressão acelerada exigem --lab.')
    if args.size is None:
        args.size = 768 if args.lab or args.preview else 2048
    if not 256 <= args.size <= 3072 or not 3 <= args.frames <= 20000:
        parser.error('Use um tamanho de 256 a 3072 e de 3 a 20000 quadros.')
    return args


if __name__ == '__main__':
    try:
        args = parse()
        with nullcontext() if args.check and not (args.build or args.lab or args.preview) else reservation():
            sys.exit(run(args))
    except (RuntimeError, OSError, ValueError, subprocess.CalledProcessError) as exc:
        print("Erro ao iniciar o TinyAndBigVR.", exc, file=sys.stderr)
        sys.exit(1)
