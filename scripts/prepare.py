"""Materialise the mod in a separate folder, never under the Steam tree."""
from __future__ import annotations

from contextlib import contextmanager
import msvcrt
from pathlib import Path
import os
import shutil

from build import ROOT, LOCAL, BUILD, sha
from isolate import isolated_executable, VR_SHA

RUNTIME = LOCAL / "runtime"
APP = RUNTIME / "bin64/TinyBigVR.exe"
INTROS = {
    '01bcliff': 'l01bStart.lua',
    '02bridge': 'l02_cut01_intro.lua',
    '04pyramid': 'l04_start.lua',
}
LEVELS = tuple(INTROS)
ENTRY = b'\n-- TinyAndBigVR\ndofile("tinyvr/level.lua")\n'


def source_folder():
    raw = os.getenv("TINYVR_GAME")
    if raw:
        return Path(raw).resolve()
    dirs = [Path(r"D:\SteamLibrary"), Path(os.environ['ProgramFiles(x86)']) / 'Steam']
    for location in dirs:
        path = location / 'steamapps/common/TinyAndBig'
        if (path / 'bin64/tinyandbig.exe').is_file():
            return path.resolve()
    raise FileNotFoundError("Defina TINYVR_GAME com a pasta do jogo da Steam.")


def private_path(path, *, directory=False):
    # Refuse aliases even to another file *inside* the project, such as a
    # backup under local/state. Windows junctions need a resolved path check.
    if not path.is_relative_to(ROOT) or path.resolve() != path or path.is_symlink() or path.is_junction():
        raise RuntimeError(f"Destino redirecionado. Operação cancelada em {path}")
    if path.exists():
        if directory:
            if not path.is_dir():
                raise RuntimeError(f"Esperava uma pasta em {path}")
        elif not path.is_file() or path.stat().st_nlink != 1:
            raise RuntimeError(f"Destino compartilhado ou inválido em {path}")
    return path


@contextmanager
def reservation():
    # Use the same lock in the launcher and standalone preparation command.
    private_path(LOCAL, directory=True).mkdir(exist_ok=True)
    with private_path(LOCAL / "session.lock").open("a+b") as file:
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


def safe_dest(path):
    if not path.is_relative_to(RUNTIME):
        raise RuntimeError("Destino fora da cópia autorizada.")
    private_path(path)
    path.parent.mkdir(exist_ok=True, parents=True)
    return path


def copy(src, dest, static=False):
    dest = safe_dest(dest)
    if static and dest.exists() and src.stat().st_size == dest.stat().st_size and \
            src.stat().st_mtime_ns == dest.stat().st_mtime_ns:
        return
    shutil.copy2(src, dest)


def write(rel, data):
    path = safe_dest(RUNTIME / rel)
    path.write_bytes(data if isinstance(data, bytes) else data.encode("utf8"))


def stereo_letters(source: bytes) -> bytes:
    # Comic words in the stock third-person camera can spawn at the hand.
    # Scale the whole word about its origin before it reaches the eyes.
    # Using one depth per word avoids slicing through individual letters.
    body, end, tail = source.rpartition(b'}')
    if not end or tail.strip() or not all(field in body for field in (b'outPosition', b'modelViewProjectionMatrix')):
        raise ValueError("Efeito de texto incompatível com a versão do mod.")
    return body + b"""
  float4 vrOrigin = mul(modelViewProjectionMatrix, float4(0,0,0,1));
  float vrWeight = smoothstep(2.25, 6.5, vrOrigin.w);
  outPosition = lerp(vrOrigin, outPosition, vrWeight);
""" + end + tail


def prepare():
    src = source_folder()
    dest = RUNTIME.resolve()
    if dest != ROOT.resolve() / 'local/runtime' or dest.is_relative_to(src) or src.is_relative_to(dest):
        raise RuntimeError("A pasta local precisa ser independente da instalação.")
    image = isolated_executable((src / 'bin64/tinyandbig.exe').read_bytes())
    print("Preparando cópia da build 514136 em", dest, flush=True)
    for f in (src / 'assets').rglob('*'):
        if f.is_file() and not f.is_symlink() and f.resolve().is_relative_to(src):
            copy(f, RUNTIME / f.relative_to(src), True)
    for f in (src / 'bin64').glob('*.dll'):
        if f.is_file() and f.resolve().is_relative_to(src):
            copy(f, RUNTIME / 'bin64' / f.name, True)
    words = 'assets/shaders/blop_vp.cg'
    write(words, stereo_letters((src / words).read_bytes()))
    write('bin64/TinyBigVR.exe', image)
    # Steamworks development launches use the normal client and license.
    for p in ('steam_appid.txt', 'bin64/steam_appid.txt'):
        write(p, '205910')
    for stage in LEVELS:
        name = f'assets/levels/episode1/{stage}/{stage}.lua'
        write(name, (src / name).read_bytes() + ENTRY)
        # Keep environment, object and trigger setup from the owner's
        # files. Enter at the point where camera control normally returns.
        intro = f'assets/levels/episode1/cutscenes/{stage}/{INTROS[stage]}'
        if stage == '01bcliff':
            write(intro, (ROOT / 'lua/cliff_start.lua').read_bytes())
        else:
            data = (src / intro).read_bytes()
            prefix, split, _ = data.partition(b'scenario:slipIntoCutsceneCamera')
            if not split or b'scenario:startDark()' not in prefix:
                raise RuntimeError('Introdução incompatível em ' + stage)
            prefix = prefix.replace(b'scenario:freeze()', b'').replace(
                b'scenario:startDark()', b'scenario:startBright()').replace(
                b'scenario:setTinyCameraDistance(0)', b'')
            if stage == '02bridge':
                prefix += b'\nscenario:warp("tiny","navpoint05",true)\n'
            write(intro, prefix + (ROOT / 'lua/explore.lua').read_bytes())
    for name in ('level.lua', 'view.lua', 'pointers.lua'):
        copy(ROOT / 'lua' / name, RUNTIME / 'tinyvr' / name)
    for name in ('tools.lua', 'capture.lua'):
        copy(ROOT / 'lua' / name, RUNTIME / 'assets/scripts' / ('tinyvr_' + name))
    for name in ('TinyVRPad.dll', 'openxr_loader.dll'):
        copy(BUILD / name, RUNTIME / 'bin64' / name)
    if sha(APP) != VR_SHA:
        raise RuntimeError("A cópia do mod não passou na verificação.")
    print('Cópia pronta. Saves locais em', RUNTIME)


if __name__ == '__main__':
    with reservation():
        prepare()
