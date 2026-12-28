"""Build x64 binaries with LLVM-MinGW. No registry, PATH or system changes."""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
LOCAL = ROOT / "local"
DEPS = LOCAL / "deps"
BUILD = LOCAL / "build"
LUA = DEPS / "lua-5.1.5/src"
SDK = DEPS / "openxr"
BIN = SDK / "x64/bin"
SRC = ROOT / "src"
LUA_URL = "https://www.lua.org/ftp/lua-5.1.5.tar.gz"
XR_URL = ("https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/download/"
          "release-1.1.65/openxr_loader_windows-1.1.65.zip")
LUA_SHA = "2640fc56a795f29d28ef15e13c34a47e223960b0240e8cb0a82d9b0738695333"
XR_SHA = "859d7de35b7a968112db770b09ed8bddeed3cb16fd8ae070643a857676bea6fd"


def sha(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def fetch(name, url, digest):
    path = DEPS / name
    if not path.exists():
        print("Baixando dependência local", name, flush=True)
        tmp = path.with_suffix(".download")
        with urllib.request.urlopen(url, timeout=90) as source, tmp.open("wb") as dest:
            shutil.copyfileobj(source, dest)
        if sha(tmp) != digest:
            raise RuntimeError("Hash inesperado no download de " + name)
        tmp.replace(path)
    if sha(path) != digest:
        raise RuntimeError("Arquivo de dependência alterado: " + str(path))
    return path


def dependencies():
    if not all(shutil.which(name) for name in ('clang', 'clang++', 'llvm-ar')):
        raise RuntimeError("LLVM-MinGW x64 não foi encontrado no PATH.")
    DEPS.mkdir(parents=True, exist_ok=True)
    BUILD.mkdir(parents=True, exist_ok=True)
    lua = fetch("lua-5.1.5.tar.gz", LUA_URL, LUA_SHA)
    xr = fetch("release.zip", XR_URL, XR_SHA)
    if not (LUA / "lua.h").is_file():
        with tarfile.open(lua) as ar:
            ar.extractall(DEPS, filter="data")
    with zipfile.ZipFile(xr) as ar:
        for name in ar.namelist():
            if name.startswith(("include/openxr/", "share/doc/openxr/", "x64/bin/api_layers/")) or name in (
                    'x64/bin/openxr_loader.dll', 'x64/lib/openxr_loader.lib'):
                if not (SDK / name).is_file() and not name.endswith('/'):
                    ar.extract(name, SDK)


def invoke(*args):
    subprocess.run([str(arg) for arg in args], cwd=BUILD, check=True)


def stale(out, sources):
    return not out.exists() or any(x.stat().st_mtime_ns > out.stat().st_mtime_ns for x in sources)


def compile_lua():
    # Only primitive stack access is used on Lua states owned by the engine.
    names = "lapi lcode ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstate lstring ltable ltm lundump lvm lzio".split()
    sources = [LUA / (name + ".c") for name in names]
    objects = [BUILD / (name + ".o") for name in names]
    lib = BUILD / 'lua51.a'
    if stale(lib, sources + list(LUA.glob("*.h"))):
        invoke('clang', '-O2', '-ffunction-sections', '-fdata-sections', '-c', *sources)
        invoke('llvm-ar', 'rcs', lib, *objects)
    return lib


def test_teleport(lib):
    # Reuse the pinned Lua sources. Only the lab needs a standalone interpreter.
    names = "lua lauxlib lbaselib ldblib liolib lmathlib loslib lstrlib ltablib loadlib linit".split()
    sources = [LUA / (name + ".c") for name in names]
    runner = BUILD / "test_lua.exe"
    if stale(runner, [*sources, lib, Path(__file__)]):
        invoke("clang", "-O2", "-Wno-empty-body", *sources, lib, "-o", runner)
    invoke(runner, ROOT / "tests/teleport.lua", ROOT / "lua/teleport.lua")


def compile_cpp(source):
    path = BUILD / (source.stem + ".obj")
    if stale(path, [source, Path(__file__), *SRC.glob("*.hpp"), *source.parent.glob("*.hpp")]):
        invoke('clang++', '-c', '-std=c++20', '-O2', '-fno-strict-aliasing',
               '-ffunction-sections', '-fdata-sections', '-Wall', '-Wextra',
               '-Wno-missing-field-initializers', '-I' + str(LUA),
               '-I' + str(SDK / 'include'), '-I' + str(SRC), source, '-o', path)
    return path


def link(name, sources, libs):
    out = BUILD / name
    with cf.ThreadPoolExecutor(max_workers=4) as executor:
        objects = list(executor.map(compile_cpp, sources))
    if stale(out, objects + [x for x in libs if isinstance(x, Path)]):
        args = ['-shared'] if name.endswith('.dll') else []
        invoke('clang++', '-static', '-Wl,--gc-sections', *args, *objects, *libs, '-o', out)
    return out


def build(lab=False):
    dependencies()
    xr_lib = SDK / 'x64/lib/openxr_loader.lib'
    lib = compile_lua()
    common = ['-ld3d11', '-ldxgi', '-ldxguid', '-lopengl32', '-lgdi32', '-luser32']
    link('TinyVRPad.dll', sorted(SRC.glob("*.cpp")), [SRC/'pad.def', lib, xr_lib, *common])
    link('check_xr.exe', [ROOT / 'scripts/check_xr.cpp'], [xr_lib, *common])
    link('TestarQuest.exe', [ROOT / 'scripts/quest.cpp', SRC / 'actions.cpp', SRC / 'headset.cpp',
                              SRC / 'transfer.cpp', SRC / 'visual.cpp'], [xr_lib, *common])
    shutil.copyfile(BIN / 'openxr_loader.dll', BUILD / 'openxr_loader.dll')
    if lab:
        link('TinyVRLab.dll', [ROOT/'tests/runtime.cpp'], common)
        link('math_tests.exe', [ROOT/'tests/math_tests.cpp'], [])
        link('gestures.exe', [ROOT/'tests/gestures.cpp'], [])
        link('panel_tests.exe', [ROOT/'tests/panel_tests.cpp'], [])
        invoke(BUILD / 'panel_tests.exe')
        invoke(BUILD / 'math_tests.exe')
        invoke(BUILD / 'gestures.exe')
        test_teleport(lib)
    print("Compilação concluída em", BUILD)


if __name__ == "__main__":
    opts = argparse.ArgumentParser()
    opts.add_argument("--lab", action="store_true")
    build(opts.parse_args().lab)
