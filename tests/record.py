"""Record local, real game output from the simulated headset to a silent MP4."""
from __future__ import annotations

import argparse
from datetime import datetime
from pathlib import Path
import shutil
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[1]

# Number of 90 Hz poses and additional stereo frames retained for inspection.
CLIPS = [
    ("02bridge", "explore", 405, (1, 43, 115, 187, 229, 268, 340, 403)),
    ("01bcliff", "tour", 1440, (1, 127, 268, 373, 445, 460, 529, 652, 736, 838, 919, 1003, 1123, 1192, 1345)),
    ("04pyramid", "explore", 405, (1, 43, 115, 187, 229, 268, 340, 403)),
]


def record(size, menu=False):
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg or not shutil.which("ffprobe"):
        raise RuntimeError("Esta gravação requer FFmpeg e ffprobe.")
    dest = ROOT / "evidence"
    dest.mkdir(exist_ok=True)
    prefix = "Menu-VR-" if menu else "TinyAndBigVR-"
    movie = dest / (prefix + datetime.now().strftime("%Y%m%d-%H%M%S") + ".mp4")
    pictures, temporary = [], []
    clips = CLIPS
    if menu:
        from verify_campaign import CASES, verify
        clips = []
        for name in ("teleport", "comfort", "language", "menu", "stages"):
            case = CASES[name]
            level = None if case.start == "--menu" else case.start.removeprefix("--level ")
            clips.append((level, name, case.frames, case.shots))
    repeats = {"language": 3, "menu": 3, "teleport": 2, "comfort": 2}
    for level, scene, frames, shots in clips:
        # The pyramid skybox is populated after its first render pass.
        # Retain frame 1 in the diagnostics, start the video on frame 4.
        warmup = 3 if level == "04pyramid" else 0
        before = set(dest.glob("*-" + scene))
        start = ["--level", level] if level else ["--menu"]
        args = [sys.executable, "-B", str(ROOT / 'scripts/run.py'), "--lab", "--validation",
                *start, "--scene", scene, "--frames", str(frames + warmup), "--size", str(size),
                "--record-step", "3", "--shots", ",".join(map(str, shots)), "--timeout", "230"]
        subprocess.run(args, cwd=ROOT, check=True)
        created = set(dest.glob("*-" + scene)) - before
        if len(created) != 1:
            raise RuntimeError("Pasta de gravação ambígua.")
        folder = created.pop()
        if menu:
            verify(folder, scene)
        for i in range(1 + warmup, frames + warmup + 1, 3):
            path = folder / f"eye-{i:04d}-L.bmp"
            if path.resolve() != path or path.stat().st_size < 54 + size * size * 3:
                raise RuntimeError(f"Imagem ausente ou inesperada em {path}")
            # Give the controls and menu labels time to be read.
            pictures.extend([path] * repeats.get(scene, 1))
            if i not in shots:
                temporary.append((path, path.stat()))
    print("Codificando", len(pictures), "quadros em", movie, flush=True)
    encode = [ffmpeg, "-v", "error", "-n", "-f", "image2pipe", "-framerate", "30",
              # The asymmetric projection case uses a taller render target.
              "-vcodec", "bmp", "-i", "pipe:0", "-vf", f"crop={size}:{size}",
              "-an", "-c:v", "libx264", "-threads", "8",
              "-preset", "fast", "-crf", "15", "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(movie)]
    with subprocess.Popen(encode, stdin=subprocess.PIPE) as proc:
        for path in pictures:
            with path.open("rb") as f:
                shutil.copyfileobj(f, proc.stdin, 1024 * 1024)
        proc.stdin.close()
        if proc.wait():
            raise RuntimeError("Falha na codificação.")
    frames = subprocess.check_output(["ffprobe", "-v", "error", "-select_streams", "v:0",
                                      "-show_entries", "stream=nb_frames", "-of", "csv=p=0", str(movie)])
    if int(frames) != len(pictures):
        raise RuntimeError("A gravação não contém todos os quadros.")
    # Only intermediate single-eye video frames produced in this invocation.
    # Keep the requested stereo images and all session logs.
    for path, previous in temporary:
        if path.resolve() == path and path.parent.parent == dest:
            now = path.stat()
            if now.st_ino == previous.st_ino and now.st_mtime_ns == previous.st_mtime_ns and now.st_nlink == 1:
                path.unlink()
    print(movie)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--size", type=int, default=1440, choices=[960, 1152, 1280, 1440, 1536, 2048])
    parser.add_argument("--menu", action="store_true", help="painel, fases e cenas com validação")
    options = parser.parse_args()
    record(options.size, options.menu)
