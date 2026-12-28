"""End-to-end OpenXR checks on the PC GPU, without launching Steam or the game."""
from math import tan
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
from build import build
from quest import launch
from run import reservation
from verify import Bitmap, check_pixels, require


def ruler(image, side):
    # Independent projection of the marks, spaced 10 cm apart in the room.
    left, right = (-.89, .76) if side == 'L' else (-.76, .89)
    l, r, t, b = map(tan, (left, right, .84, -.79))
    depth = 2.594
    offset = .032 if side == 'L' else -.032
    x = int(image.w * (offset/depth - l) / (r-l))
    def row(y):
        return int(image.h * (t - (y-1.60)/depth) / (t-b))
    def pale(y):
        return any(red > 200 and green > 190 and blue > 150
                   for xx in range(x-1, x+2) for yy in range(y-2, y+3)
                   for red,green,blue in [image.rgb(xx,yy)])
    for i in (0,1,2,3,4,6,7,8,9,10):
        y = .96 + .10*i
        require(pale(row(y)), f'Missing scale mark {side} {i}')
        if i not in (4,10):
            require(not pale(row(y+.05)), f'Unexpected scale mark {side} {i}')
    return row(.96) - row(1.96)


def check_gamma(srgb, linear):
    # Compare real pixel readbacks from RGBA-sRGB and BGRA-linear swapchains.
    a, b = Bitmap(srgb), Bitmap(linear)
    require((a.w, a.h) == (b.w, b.h), 'Mismatched image size')
    def to_linear(code):
        x = code / 255
        return round(255 * (x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4))
    table = [to_linear(i) for i in range(256)]
    midtones, mismatch = 0, 0
    for y in range(5, a.h, 9):
        for x in range(3, a.w, 9):
            for s, v in zip(a.rgb(x, y), b.rgb(x, y)):
                if 48 < s < 206:
                    midtones += 1
                    mismatch += abs(table[s] - v) > 2
    require(midtones > 2000 and mismatch < .005 * midtones,
            f'Incorrect UNORM colour or channel order ({mismatch}/{midtones})')


def case(name, frames, shots):
    folder = launch(lab=name, size=960, frames=frames, shots=shots)
    log = (folder/'TinyVR.log').read_text(encoding='utf8')
    runtime = (folder/'runtime.log').read_text()
    expected = frames - (6 if name == 'loss' else 0)
    require('TinyVRLab - SIMULADO' in log, 'A real runtime was selected during a test')
    require(f'end frames={frames} stereo={expected} errors=0 ' in runtime, 'Stereo count / runtime')
    require('ERROR' not in log and 'failed=0' in log, 'Incomplete diagnostic')
    for n in shots:
        for side in 'LR':
            require((folder/f'eye-{n:04d}-{side}.bmp').is_file(), f'Missing capture {n} {side}')
    require(('Bindings /interaction_profiles/meta/touch_controller_plus 0' in log) == (name == 'device'),
            'Touch Plus extension mismatch')
    require('Bindings /interaction_profiles/oculus/touch_controller 0' in log, 'Missing Touch profile')
    if name in ('still', 'tracking'):
        check_pixels(folder, name == 'tracking')
    if name == 'device':
        require(re.findall(r'LOCAL frame=(\d+) known=(\d+)', log) == [('14','0'),('21','1')],
                'Reference change applied too early or to the wrong space')
        require('tools=111' in log and 'pulses=3 ' in runtime, 'Missing tools / feedback')
        pulses = re.findall(r'pulse frame=(\d+) hand=(\d+) duration=(\d+)', runtime)
        require([(int(n), int(h)) for n, h, _ in pulses] == [(29,0),(42,1),(56,1)] and
                all(44000000 <= int(ns) <= 46000000 for _,_,ns in pulses), 'Wrong hand or haptic duration')
        for i in range(2):
            require(f'input hand={i} target={-.67 if not i else .67:.3f},1.520,-2.560' in log,
                    'Simulated aim did not reach the target centre')
        require('timeout eye=0 frame=5' in runtime and 'retry eye=0 frame=5' in runtime,
                'Swapchain wait retry was not exercised')
        for hand in ('left','right'):
            require(f'Active profile {hand} /interaction_profiles/meta/touch_controller_plus' in log,
                    f'Touch Plus profile not active on {hand}')
        for side in 'LR':
            span = ruler(Bitmap(folder/f'eye-0019-{side}.bmp'), side)
            print('  1 m ruler', side, span, 'px')
            before, after, moved = [(folder/f'eye-{n:04d}-{side}.bmp').read_bytes() for n in (19, 22, 79)]
            require(len(before) == len(after) == len(moved), 'Frame size changed')
            # Floating-point composition may perturb a few antialiased edges.
            def difference(a, b):
                return sum(abs(x-y) > 12 for x,y in zip(a[54::13], b[54::13])) * 13 / (len(a)-54)
            require(difference(before, after) < .002, f'Discontinuity at LOCAL change, {side}')
            require(difference(after, moved) > .09, 'Head motion missing')
    if name == 'loss':
        require('pulses=1 ' in runtime, 'Controller repeated a command after tracking loss')
    print('PASS', name, expected, 'stereo', folder.name, flush=True)
    return folder


def main():
    with reservation():
        build(lab=True)
        srgb = case('still', 16, [9])
        linear = case('linear', 16, [9])
        for side in 'LR':
            check_gamma(srgb/f'eye-0009-{side}.bmp', linear/f'eye-0009-{side}.bmp')
        print('PASS sRGB and linear, both eyes')
        case('tracking', 90, [9,25,42,62,78])
        case('loss', 118, [10,25,50,62,73])
        case('device', 80, [19,22,34,47,59,79])


if __name__ == '__main__':
    main()
