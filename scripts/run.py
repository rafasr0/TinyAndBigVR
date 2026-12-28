"""Run the isolated Steam build through the installed OpenXR runtime or the test DLL."""
from __future__ import annotations

import argparse
from contextlib import contextmanager, nullcontext
import msvcrt
from datetime import datetime
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import winreg

from build import ROOT, LOCAL, BUILD, BIN, build, sha
from isolate import VR_SHA
from prepare import RUNTIME, APP, LEVELS, copy, prepare, write

SCENES = ('demo', 'still', 'cut', 'vertical', 'rope', 'rocket', 'loss', 'tracking', 'walk', 'turn', 'tug', 'tour', 'fall', 'explore', 'reset', 'quit')


@contextmanager
def reservation():
    # Preparation rewrites the files of the practice copy. Serialize
    # launches even if two shortcuts are opened at the same time.
    LOCAL.mkdir(exist_ok=True)
    with (LOCAL / "session.lock").open("a+b") as file:
        if not file.tell():
            file.write(b"0")
            file.flush()
        file.seek(0)
        try:
            msvcrt.locking(file.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError as exc:
            raise RuntimeError("Já existe uma sessão usando a cópia do mod.") from exc
        try:
            yield
        finally:
            file.seek(0)
            msvcrt.locking(file.fileno(), msvcrt.LK_UNLCK, 1)


def steam_profiles():
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as key:
        home = Path(winreg.QueryValueEx(key, "SteamPath")[0])
    return {f: sha(f) for f in (home / "userdata").glob("*/205910/remote/*.save")}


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
    manifest = BUILD / 'lab.json'
    data = {"file_format_version": "1.0.0", "runtime": {"library_path": str(BUILD / "TinyVRLab.dll")}}
    manifest.write_text(json.dumps(data), encoding="utf8")
    env.update(XR_RUNTIME_JSON=str(manifest), TINYVR_LAB="1", TINYVR_OUT=str(out),
               TINYVR_DIAGNOSTICS="1", TINYVR_SCENE=args.scene, TINYVR_FRAMES=str(args.frames),
               TINYVR_TEST_SIZE=str(args.size), TINYVR_SHOTS=args.shots,
               TINYVR_RECORD_STEP=str(args.record_step))
    if args.validation:
        env.update(XR_API_LAYER_PATH=str(BIN / "api_layers"),
                   XR_ENABLE_API_LAYERS="XR_APILAYER_LUNARG_core_validation")
    print("Simulação local com o jogo real. Saída em", out, flush=True)


def run(args):
    lab = args.lab or args.preview
    env = dict(os.environ)
    for k in ("TINYVR_LAB", "TINYVR_DIAGNOSTICS", "TINYVR_OUT"):
        env.pop(k, None)
    if args.build or not (BUILD / 'check_xr.exe').is_file() or (lab and not (BUILD / 'TinyVRLab.dll').is_file()):
        build(lab)
    if lab:
        out = ROOT / 'evidence' / (datetime.now().strftime("%Y%m%d-%H%M%S-%f-") + args.scene)
        out.mkdir(parents=True)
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
    prepare()
    if lab:
        copy(ROOT / 'tests/diagnostics.lua', RUNTIME / 'tinyvr/diagnostics.lua')
    options(lab, args.size)
    before = steam_profiles()
    if sha(APP) != VR_SHA:
        raise RuntimeError("Cópia inesperada. Inicialização cancelada.")
    if lab:
        state = LOCAL / "profile"
        state.mkdir(exist_ok=True)
        env.update(APPDATA=str(state), LOCALAPPDATA=str(state))
    startup = subprocess.STARTUPINFO()
    if args.lab:
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = 0
    cmd = [str(APP), '--level=' + args.level, '--dialog=false', '--sleep=false']
    write("TinyVR.log", "")
    write("logfile.txt", "")
    print("Carregando a área de teste...", flush=True)
    with (RUNTIME / "console.log").open('wb') as stdout:
        with subprocess.Popen(cmd, env=env, cwd=RUNTIME, stdout=stdout, stderr=subprocess.STDOUT,
                              startupinfo=startup) as process:
            try:
                result = process.wait(timeout=args.timeout if lab else None)
            except (subprocess.TimeoutExpired, KeyboardInterrupt):
                if process.poll() is None:
                    process.terminate()
                process.wait()
                print("Sessão interrompida.", flush=True)
                result = 30
    path = RUNTIME / "TinyVR.log"
    status = path.read_text(encoding='utf8', errors='replace')
    log = (RUNTIME / 'logfile.txt').read_text(encoding='latin1')
    if lab:
        shutil.copyfile(path, out / "TinyVR.log")
    if before != steam_profiles():
        raise RuntimeError("Houve alteração nos saves da Steam durante a sessão.")
    isolated = "[persistence] Steam Cloud disabled" in log
    if '[steamcomponent] Stored stats to Steam' in log or '[steamcomponent] Stored achievement to Steam' in log:
        raise RuntimeError('O jogo registrou uma atualização do perfil externo. Confira o log da cópia.')
    if lab:
        print("Saves Steam inalterados. Cópia com save local confirmado =", isolated)
    if not isolated or 'ERROR' in status or 'failed=1' in status or 'stereo=' not in status:
        result = result or 21
    if lab:
        if args.validation:
            console = (RUNTIME / "console.log").read_text(encoding='utf8', errors='replace')
            records = [x for x in console.splitlines() if 'VUID-' in x]
            (out / 'validation.log').write_text('\n'.join(records), encoding='utf8')
            if not any('VUID-CoreValidation-Initialize' in x for x in records) or any(
                    'VALID_ERROR' in x or 'VALID_WARNING' in x for x in records):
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
    if result:
        print("Falha ao executar o mod.", hex(result & 0xffffffff))
        print(status[-1700:])
        print("Detalhes em", path, "e", RUNTIME / "logfile.txt")
    return result


def parse():
    parser = argparse.ArgumentParser()
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--lab", action="store_true", help="simular sem abrir a janela")
    group.add_argument("--preview", action="store_true", help="demonstração local no monitor")
    parser.add_argument("--build", action="store_true", help="recompilar o código alterado")
    parser.add_argument("--check", action="store_true", help="somente identificar o runtime OpenXR")
    parser.add_argument("--level", choices=LEVELS, default=LEVELS[0])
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
    if args.size is None:
        args.size = 768 if args.lab or args.preview else 2048
    if not 256 <= args.size <= 3072 or not 3 <= args.frames <= 20000:
        parser.error('Use um tamanho de 256 a 3072 e de 3 a 20000 quadros.')
    return args


if __name__ == '__main__':
    try:
        args = parse()
        with nullcontext() if args.check else reservation():
            sys.exit(run(args))
    except (RuntimeError, OSError, ValueError, subprocess.CalledProcessError) as exc:
        print("Erro ao iniciar o TinyAndBigVR.", exc, file=sys.stderr)
        sys.exit(1)
