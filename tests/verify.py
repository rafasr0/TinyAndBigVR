"""Integration checks with the installed game and a test-only OpenXR session.

No image assets are expected in the repository. The test projects a known
point on the laser in a second implementation, then checks the pixels actually
read back by the runtime from the D3D11 textures.
"""
from __future__ import annotations

import argparse
from hashlib import sha256
import math
from math import cos, sin, tan
from pathlib import Path
import re
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
from build import build, sha
from isolate import isolated_executable, STOCK_SHA, VR_SHA
from prepare import source_folder
from run import reservation


def require(ok, message):
    if not ok:
        raise AssertionError(message)


def test_image_guard(stock):
    require(sha(stock) == STOCK_SHA, "Incompatible source build")
    source = stock.read_bytes()
    result = isolated_executable(source)
    require(result != source and len(result) == len(source), "Invalid local image")
    require(sha256(result).hexdigest() == VR_SHA, "Unexpected practice executable")
    require(b'TinyVRPad.dll\0' in result and b'XINPUT1_3.dll\0' not in result, "Input module")
    for wrong in (b"", source[:-1], result):
        try:
            isolated_executable(wrong)
        except ValueError:
            continue
        raise AssertionError("An incompatible executable was accepted")


class Bitmap:
    def __init__(self, path):
        self.data = path.read_bytes()
        self.w, neg = struct.unpack_from('<ii', self.data, 18)
        self.h = -neg
        self.stride = (self.w * 3 + 3) & ~3
        require(self.data[:2] == b'BM' and self.h > 0 and
                len(self.data) == 54 + self.h * self.stride, 'Expected a top-down BMP')

    def rgb(self, x, y):
        offset = 54 + self.stride * y + x * 3
        b, g, r = self.data[offset:offset + 3]
        return r, g, b

    def cyan(self, x, y, radius=2):
        count = 0
        for yy in range(max(0, y - radius), min(self.h, y + radius + 1)):
            for xx in range(max(0, x - radius), min(self.w, x + radius + 1)):
                r, g, b = self.rgb(xx, yy)
                count += r < 110 and g > 146 and b > 150
        return count


def project_laser(view, sign, frame, asymmetric):
    # Center of the illuminated strip on top of the right tool. These
    # dimensions are in metres and are independent of the game unit scale.
    s, c = sin(.504), cos(.504)
    a, b = sin(.028), cos(.028)
    x = .27 - .024*s*b - .0984*s*a
    y = -.28 - .024*a + .0984*b
    z = -.42 + .024*c*b + .0984*c*a
    k = max(0., min(1., (frame-10.)/64.))
    k = sin(math.pi*k*k*(3.-2.*k)) if asymmetric else 0.
    x, y, z = x-.145*k, y-.068*k, z+.09*k
    # Inverse rotation Y, X, Z in the local tracking space.
    angle = .21*k
    x, z = x*cos(angle)+z*sin(angle), z*cos(angle)-x*sin(angle)
    angle = -.125*k
    y, z = y*cos(angle)-z*sin(angle), y*sin(angle)+z*cos(angle)
    angle = -.09*k
    x, y = x*cos(angle)-y*sin(angle), x*sin(angle)+y*cos(angle)
    x -= .032*sign
    angles = (-.82, .82, .82, -.82)
    if asymmetric:
        angles = (-.89, .76, .84, -.79) if sign == -1 else (-.76, .89, .84, -.79)
    l, r, t, b = map(tan, angles)
    return int(view.w * (-x / z - l) / (r - l)), int(view.h * (t + y / z) / (t - b))


def check_pixels(folder, tracking):
    for frame in ([9, 25, 62, 78] if tracking else [9]):
        points = []
        for side, sign in [('L', -1), ('R', 1)]:
            eye = Bitmap(folder / f'eye-{frame:04d}-{side}.bmp')
            x, y = project_laser(eye, sign, frame, tracking)
            require(eye.cyan(x, y, 3) >= 6, f'Incorrect eye projection at {side} {frame} ({x},{y})')
            points.append((x, y))
        require(points[0][0] > points[1][0] and abs(points[0][1] - points[1][1]) <= 1, "IPD or orientation")
        print("  eye marker", frame, *points)


def check_line(folder, vertical):
    for side in "LR":
        image = Bitmap(folder / f'eye-0135-{side}.bmp')
        # Test both sides of the origin, well away from the pointer ring.
        # The surface position varies slightly with the startup physics.
        cx, cy = int(image.w*.757), int(image.h*.489)
        for d in (-1, 1):
            x = cx if vertical else cx + int(d*image.w*.027)
            y = cy + int(d*image.h*.024) if vertical else cy
            require(image.cyan(x, y, int(image.w*.009)) >= 7, f'Missing half of cut preview {d} {side}')


def parse_state(text):
    result = {}
    for s in re.finditer(r"Scape frame=(\d+) stereo=(\d+) state=(\w+) count=(\d+) pos=([\d,.-]+) rock=([^\r\n]*)", text):
        i, completed, action, n, player, rocks = s.groups()
        def vector(field):
            return tuple(map(float, field.split(",")))
        values = [vector(x.split(':')[1]) for x in rocks.split('/') if ':' in x]
        result[int(i)] = (action, int(n), vector(player), values)
    return result


def verify(folder, case):
    text = (folder / 'TinyVR.log').read_text(encoding='utf8')
    log = (folder / 'runtime.log').read_text()
    require('failed=0' in text and 'errors=0' in log and 'ERROR' not in text, "Runtime interrupted")
    state = parse_state(text)
    actions = {x[0] for x in state.values()}
    _, initial, start, rocks = state[1]
    _, count, end, final = state[max(state)]
    if case in ('still', 'tracking'):
        check_pixels(folder, case == 'tracking')
        if case == 'tracking':
            require('format 91' in text, "Expected BGRA swapchain")
    elif case in ('cut', 'vertical'):
        require({'AIM', 'CUT'} <= actions, "Laser did not fire")
        require(count > initial and len(rocks) == 1 and len(final) == 2, "Missing stone halves")
        dy = abs(final[0][1] - final[1][1])
        require(dy < .6 if case == 'vertical' else dy > 1., "Wrong cut axis")
        check_line(folder, case == 'vertical')
    elif case in ('rope', 'tug'):
        require('ROPE' in actions and 'rope=' in text and ' target=' in text, "No rope attached")
        require(final[0][2] < rocks[0][2] - (.05 if case == 'rope' else .55), "No pull")
        if case == 'tug':
            require(math.dist(start, end) < .08, "The virtual body moved during a physical pull")
        else:
            require(start[2]-end[2] > 1., "Expected stick pull")
    elif case == 'rocket':
        require('ROCKET' in actions and text.count('tool=3 ') == 2 and final, "Missing second ignition")
        require(final[0][0] < rocks[0][0] - 1., "No rocket thrust")
        # The native onomatopoeia can appear directly against the headset,
        # blocking the tool with a solid black glyph. Check both views.
        for side in "LR":
            image = Bitmap(folder / f'eye-0216-{side}.bmp')
            samples = [max(image.rgb(x, y)) for x in range(0, image.w, 8) for y in range(0, image.h, 8)]
            require(sum(v < 9 for v in samples) < .025*len(samples), f"Rocket view obstructed at {side}")
    elif case == 'walk':
        require(end[2] > start[2]+1 and end[0] < start[0]-.5, "Incorrect locomotion")
        require(max(x[2][1] for x in state.values()) > start[1]+.65, "No jump")
    elif case == 'turn':
        yaw = math.degrees(math.atan2(start[0]-end[0], end[2]-start[2]))
        require(abs(yaw-30.) < 3., f'Wrong snap direction {yaw:.1f}')
    elif case in ('bridge', 'pyramid'):
        require('area=' + AREAS[case] in text and math.dist(start, end) > 1., "Area not playable")
        require(max(x[2][1] for x in state.values()) > end[1]+.65, "No jump in additional area")
    elif case == 'fall':
        require('DEAD' in actions and state[max(state)][0] == 'idle', "Missing respawn")
        require(math.dist(start, end) < .35, "Camera stranded after respawn")
    elif case == 'reset':
        require(text.count("checkpoint requested") == 1 and math.dist(start, end) < .35 and
                math.dist(start, state[120][2]) > 1., "Checkpoint reset did not return the player")
    elif case == 'quit':
        require('held exit received' in log, "Controller exit did not close the session")
    elif case == 'loss':
        require(text.count('tool=1 ') == 1 and 'frame=23 tool=0 ' in text, "Unintended repeat after tracking loss")
        require('end frames=118 stereo=112 errors=0 ' in log and 'CUT' not in actions, 'Tracking loss')
    else:
        raise ValueError(case)
    print('PASS', case, folder.name, f'objects={initial}->{count}')


AREAS = {"bridge": "02bridge", "pyramid": "04pyramid"}
CASES = {
    "still": (28, "9"),
    "tracking": (90, "9,25,42,62,78"),
    "loss": (118, "10,25,50,62,73"),
    "cut": (294, "9,135,186,275"),
    "vertical": (294, "9,135,186,275"),
    "rope": (405, "9,157,283,385"),
    "tug": (345, "9,157,250"),
    "rocket": (380, "9,216,356"),
    "walk": (260, "9,174,240"),
    "turn": (179, "9,120"),
    "reset": (390, "9,120,360"),
    "fall": (720, "9,200,690"),
    "bridge": (242, "11,174,230"),
    "pyramid": (242, "11,174,230"),
    "quit": (320, "9,60"),
}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--case', action='append', choices=CASES)
    parser.add_argument('--size', type=int, default=1152)
    args = parser.parse_args()
    stock = source_folder() / 'bin64/tinyandbig.exe'
    test_image_guard(stock)
    with reservation():
        build(lab=True)
    for case in (args.case or CASES):
        frames, shots = CASES[case]
        print('Testing', case, flush=True)
        folder = ROOT / 'evidence'
        scene = 'walk' if case in AREAS else case
        before = set(folder.glob('*-' + scene))
        command = [sys.executable, str(ROOT / 'scripts/run.py'), '--lab', '--validation',
                   '--scene', scene, '--level', AREAS.get(case, '01bcliff'),
                   '--size', str(args.size), '--frames', str(frames),
                   '--shots', shots, '--timeout', '60']
        proc = subprocess.run(command, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if proc.returncode:
            print(proc.stdout.decode(errors="replace"))
            raise RuntimeError("The game did not finish the test")
        after = set(folder.glob('*-' + scene)) - before
        require(len(after) == 1, "Missing test output")
        verify(after.pop(), case)
        require(sha(stock) == STOCK_SHA, "The installed game changed")
    print('Integration tests passed.')


if __name__ == '__main__':
    main()
