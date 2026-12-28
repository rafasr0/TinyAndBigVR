"""Run the standalone stereo/controller check. Never prepare or start a game."""
from datetime import datetime
import argparse
import json
import os
import subprocess
import sys

import preferences
from build import ROOT, BUILD, BIN, build
from prepare import private_path, reservation


def launch(*, lab=None, size=1536, frames=80, shots=()):
    if not 512 <= size <= 2500:
        raise ValueError("Tamanho de imagem inválido.")
    if lab is not None and lab not in ('device','still','tracking','linear','loss'):
        raise ValueError("Cenário de teste desconhecido.")
    env = {k:v for k,v in os.environ.items() if not k.startswith('TINYVR_')}
    for name in ('check_xr.exe', 'TestarQuest.exe', 'openxr_loader.dll'):
        private_path(BUILD / name)
    pt_br = False
    if lab is None:
        language = preferences.read(ROOT / "local/preferences.json").get("language", "en")
        env["TINYVR_LANGUAGE"] = language
        pt_br = language == "pt-BR"
        # The customer's runtime is the only one used by the shortcut.
        result = subprocess.run([BUILD/'check_xr.exe'], cwd=BUILD, env=env,
                                stderr=subprocess.PIPE)
        if result.returncode:
            raise RuntimeError("Verifique a conexão do Quest e repita o teste." if pt_br
                               else "Check your Quest connection and try again.")
    parent = private_path(ROOT / 'evidence' / 'quest', directory=True)
    name = lab or 'headset'
    out = parent / (datetime.now().strftime('%Y%m%d-%H%M%S-%f-') + name)
    out.mkdir(parents=True, exist_ok=False)
    env['TINYVR_TEST_SIZE'] = str(size)
    if lab is not None:
        private_path(BUILD / 'TinyVRLab.dll')
        manifest = out / 'lab.json'
        manifest.write_text(json.dumps({'file_format_version':'1.0.0',
                            'runtime':{'library_path': str(BUILD/'TinyVRLab.dll')}}),encoding='utf8')
        env.update(XR_RUNTIME_JSON=str(manifest), TINYVR_LAB='1', TINYVR_OUT=str(out),
                   TINYVR_SCENE=lab, TINYVR_FRAMES=str(frames), TINYVR_SHOTS=','.join(map(str,shots)),
                   XR_API_LAYER_PATH=str(BIN/'api_layers'),
                   XR_ENABLE_API_LAYERS='XR_APILAYER_LUNARG_core_validation')
    elif pt_br:
        print('Aponte os controles e teste os gatilhos. B testa o foguete. X centraliza.\n'
              'Para sair, segure Y por 1,6 segundo ou pressione Esc no teclado.', flush=True)
    else:
        print("Point the controllers and try both triggers. B tests the rocket. X recenters.\n"
              "Hold Y for 1.6 seconds or press Esc on the keyboard to quit.", flush=True)
    print('Diagnóstico em' if pt_br else 'Diagnostic files in', out, flush=True)
    proc = subprocess.run([BUILD/'TestarQuest.exe'], cwd=out, env=env, timeout=90 if lab else 215,
                          stdout=subprocess.PIPE if lab else None, stderr=subprocess.STDOUT)
    if lab:
        console = proc.stdout.decode('utf8', errors='replace')
        (out/'validation.log').write_text(console, encoding='utf8')
        if 'VUID-CoreValidation-Initialize' not in console or 'VUID-CoreValidation-Destroy' not in console or \
           'VALID_ERROR' in console or 'VALID_WARNING' in console:
            print(console[-1500:])
            raise RuntimeError('Falha na validação OpenXR. Verifique validation.log.')
    path = out/'TinyVR.log'
    if not lab and path.is_file():
        # A binding suggestion is not proof of the active controller type.
        profiles = {}
        for line in path.read_text(encoding='utf8', errors='replace').splitlines():
            if line.startswith('Active profile '):
                _, _, hand, profile = line.split(maxsplit=3)
                profiles[hand] = profile.rsplit('/', 1)[-1]
        for hand, label in [('left', 'esquerdo'), ('right', 'direito')]:
            if hand in profiles:
                title = f"Perfil do controle {label}" if pt_br else f"{hand.capitalize()} controller profile"
                print(title, profiles[hand])
    if proc.returncode:
        if path.is_file():
            print(path.read_text(encoding='utf8',errors='replace')[-1250:])
        raise RuntimeError(f"Diagnóstico incompleto (código {proc.returncode})." if pt_br
                           else f"Controller check incomplete (code {proc.returncode}).")
    return out


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', action='store_true')
    parser.add_argument('--size', type=int, default=1536)
    args = parser.parse_args()
    try:
        with reservation():
            if args.build or not all((BUILD/f).is_file() for f in (
                    'TestarQuest.exe','check_xr.exe','openxr_loader.dll')):
                build()
            launch(size=args.size)
    except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as e:
        print(e, file=sys.stderr)
        sys.exit(1)
