"""Campaign/menu integration with simulated OpenXR input and the installed game.

The ending fixtures fire existing exit events instead of solving puzzles.
No simulated input or timeline changes are loaded by the headset launcher.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import math
from pathlib import Path
import re
import subprocess
import sys

from verify import Bitmap, ROOT, build, parse_state, require, reservation, sha, source_folder, STOCK_SHA
import campaign


@dataclass(frozen=True)
class Case:
    scene: str
    frames: int
    size: int
    shots: tuple[int, ...]
    start: str = "--menu"

    def arguments(self):
        return [*self.start.split(), "--scene", self.scene, "--frames", str(self.frames),
                "--size", str(self.size), "--shots", ",".join(map(str, self.shots))]


CASES = {
    "menu": Case("menu", 420, 1408, (5, 13, 27, 54, 74, 89, 107, 130, 161, 194, 226, 264, 272, 283, 310, 345, 403)),
    "language": Case("language", 355, 1536, (5, 29, 48, 73, 92, 111, 132, 167, 186, 206, 217, 234,
                                            257, 277, 296, 324)),
    "comfort": Case("comfort", 450, 1200, (5, 40, 58, 71, 84, 101, 115, 132, 163, 190, 200, 207,
                                            226, 287, 321, 368, 410, 449), "--level 01tutorial"),
    "comfort_pt": Case("comfort_pt", 460, 1280, (40, 68, 86, 97, 114, 134, 155, 181, 227, 252,
                                                  296, 315, 342, 387, 415, 450), "--level 01bcliff"),
    "teleport": Case("teleport", 453, 1248, (5, 38, 59, 86, 114, 156, 184, 208, 217, 228, 265, 287,
                                              315, 340, 370, 377, 418, 450), "--level 01bcliff"),
    **{f"speed{value}": Case(f"speed{value}", 430, 800, (130, 198, 270, 420), "--level 01tutorial")
       for value in (50, 75, 100)},
    "pointer": Case("pointer", 530, 920, (4, 14, 23, 43, 48, 62, 121, 169, 218, 342, 380, 441, 478, 521)),
    "journey": Case("journey", 410, 1280, (12, 17, 28, 116, 132, 158, 189, 222, 291, 350, 400)),
    "film": Case("film", 620, 1300, (20, 110, 155, 220, 266, 328, 375, 425, 485, 530, 570, 602),
                 "--level 01tutorial --story"),
    "lesson": Case("lesson", 500, 936, (25, 110, 160, 190, 239, 290, 372, 465), "--level 01tutorial"),
    "stages": Case("stages", 2640, 896, tuple(n*176 + f for n in range(15) for f in (35, 100, 130, 170)),
                   "--level 01bcliff"),
    "campaign": Case("ending", 4700, 704, (60, 280, 560, 750, 1100, 1560, 2010, 2430, 2800, 3320, 3770, 4600),
                     "--level 01tutorial"),
    "retro": Case("ending", 1540, 704, (40, 110, 310, 560, 760, 920, 1100, 1360, 1510),
                  "--level retro02"),
    "story": Case("ending", 18800, 704, (12, 85, 420, 910, 1600, 2600, 3200, 4590, 5290, 6250, 7280,
                                        8240, 9540, 10320, 11110, 11940, 13400, 15150, 16360, 18780),
                  "--menu --story"),
    "credits": Case("credits", 6500, 768, (90, 210, 411, 1050, 1480, 1880, 2200, 2660, 3340, 3690, 3900,
                                          *range(4130, 6470, 125), 6490), "--level 07outro"),
}


def image(folder, frame, side="L"):
    return Bitmap(folder / f"eye-{frame:04d}-{side}.bmp")


def ordered(text, *parts):
    start = 0
    for part in parts:
        offset = text.find(part, start)
        require(offset >= start, f"Missing or out of order: {part}")
        start = offset + len(part)


def bright(eye, left, top, right, bottom):
    return sum(min(eye.rgb(x, y)) > 170
               for y in range(int(eye.h*top), int(eye.h*bottom), 2)
               for x in range(int(eye.w*left), int(eye.w*right), 2))


def screen_bounds(eye):
    y = eye.h // 2
    background = eye.rgb(0, y)
    points = [x for x in range(eye.w) if eye.rgb(x, y) != background]
    require(points, "Missing movie screen")
    return points[0] / eye.w, points[-1] / eye.w


def check_arc(folder, side, frame, expected):
    eye = image(folder, frame, side)
    if expected in ("blocked", "feet"):
        top, bottom = (.90, 1) if expected == "feet" else (.45, .76)
        pixels = (eye.rgb(x, y) for x in range(int(.25*eye.w), int(.75*eye.w), 3)
                  for y in range(int(top*eye.h), int(bottom*eye.h), 3))
        count = sum(r > 215 and 60 < g < 115 and 52 < b < 105 for r, g, b in pixels)
    else:
        # Exclude the blue trim on the right tool when the arc disappears.
        pixels = (eye.rgb(x, y) for x in range(int(.34*eye.w), int(.62*eye.w), 3)
                  for y in range(int(.53*eye.h), int(.90*eye.h), 3))
        count = sum(r < 100 and g > 205 and b > 195 for r, g, b in pixels)
    require(count < 15 if expected == "hidden" else count > 45,
            f"Expected {expected} teleport path at {frame} in eye {side}")


def check_teleport(folder, text, state):
    ordered(text, "menu page=11 ", "preference teleport=1", "Scape resume 01bcliff")
    require(re.findall(r"^teleport frame=(\d+) accepted=(\d)", text, re.M) ==
            [('217', '1'), ('297', '0'), ('377', '1')] and text.count("Scape teleport landed") == 2,
            "Teleport did not require a valid confirmation")
    require(all(action == "idle" for i, (action, *_) in state.items() if i >= 120),
            "Teleport leaked into a jump or walk")
    for start, end in ((120, 200), (220, 360), (380, 440)):
        require(all(math.dist(state[start][2], state[i][2]) < .05 for i in range(start, end+1, 20)),
                "Moved while aiming, cancelling or rejecting a landing")
    for start, end in ((200, 220), (360, 380)):
        require(.65 < math.dist(state[start][2], state[end][2]) < 5.35, "Missing or excessive teleport")

    for side in "LR":
        def patch(frame, left, top, right, bottom):
            eye = image(folder, frame, side)
            return [eye.rgb(x, y) for x in range(int(eye.w*left), int(eye.w*right), 3)
                    for y in range(int(eye.h*top), int(eye.h*bottom), 3)]

        for frame in (156, 184, 208, 370):
            check_arc(folder, side, frame, "hidden" if frame == 184 else "clear")
        check_arc(folder, side, 287, "blocked")
        for frame in (208, 217, 265, 370, 377, 418):
            area = patch(frame, .26, .30, .68, .65)
            value = sum(map(sum, area)) / (3*len(area))
            require(5 < value < 45 if frame in (217, 377) else value > 70,
                    f"Teleport blink {frame} in eye {side}")


def check_motion(folder, text, name):
    state = parse_state(text)
    samples = {int(i): (int(ms), float(shade), float(amount)) for i, ms, shade, amount in re.findall(
        r"Scape motion frame=(\d+) ms=(\d+) shade=([\d.]+) stick=([\d.]+)", text)}
    require(" tool=" not in text and "state=dead" not in text.lower() and "teleport trace failed" not in text
            and len(samples) >= 40, "Motion session")
    if name == "comfort_pt":
        for side in "LR":
            check_arc(folder, side, 227, "clear")
            check_arc(folder, side, 252, "feet")
        ordered(text, "preference language=pt-BR", "menu page=11 ", "preference vignette=1",
                "preference speed=75", "preference hand_relative=1", "preference teleport=1",
                "Scape resume 01bcliff", "Scape pause 01bcliff", "preference turn=30",
                "preference scale=0.64", "preference height=0.35", "preference teleport=0",
                "preference vignette=0", "preference speed=100", "preference hand_relative=0",
                "preference story=0", "menu page=11 ", "lang=pt-BR", "Scape resume 01bcliff")
        require(text.count("preference language=") == 1 and "teleport frame=" not in text,
                "Reset changed the language, or cancelled teleport triggered")
        require(all(shade == 0 and amount == (1 if 390 <= i < 425 else 0)
                    for i, (_, shade, amount) in samples.items()), "Walk or vignette not restored")
        require(math.dist(state[220][2], state[380][2]) < .05 and
                math.dist(state[380][2], state[440][2]) > 1, "Walk after restoring defaults")
        return
    if name != "comfort":
        require(all(shade == 0 for _, shade, _ in samples.values()), "Vignette enabled without input")
    if name == "teleport":
        require(all(amount == 0 for _, _, amount in samples.values()), "Walking during teleport")
        check_teleport(folder, text, state)
        return

    cap = .75 if name == "comfort" else int(name[5:])/100
    require(all(abs(amount - (cap if 200 <= i < 305 else 0)) < .001
                for i, (_, _, amount) in samples.items()), "Wrong stick limit")
    start, end = (state[i][2] for i in (200, 300))
    elapsed = (samples[300][0] - samples[200][0])/1000
    lower, upper = {1: (5.5, 11), .75: (2.1, 4.5), .5: (.5, 2.1)}[cap]
    require(elapsed > 0 and lower < math.dist(start, end)/elapsed < upper, "Unexpected character speed")
    dx, dz = end[0] - start[0], end[2] - start[2]
    if name != "comfort":
        require(dz > 3*abs(dx), "Head-relative movement changed")
        return
    ordered(text, "preference vignette=1", "preference vignette=2", "preference vignette=3",
            "preference speed=75", "preference hand_relative=1", "Scape resume 01tutorial")
    require(-dx > 3*abs(dz), "Walk did not follow the left hand")
    require(all(samples[i][1] == 0 for i in range(150, 201, 10)), "Leaning triggered a vignette")
    require(0 < samples[210][1] < 1 == samples[240][1] and 0 < samples[320][1] < 1
            and samples[400][1] == 0, "Motion vignette timing")
    for side in "LR":
        for frame in (163, 190, 287, 410):
            eye = image(folder, frame, side)
            corners = sum(sum(eye.rgb(int(eye.w*x), int(eye.h*y))) for x in (.07, .93)
                          for y in (.06, .94))/12
            require(corners < 20 if frame == 287 else corners > 60, f"Vignette {frame} in eye {side}")
            # Sand is strongly tinted. Measure luminance rather than counting white pixels.
            center = [sum(eye.rgb(x, y))/3 for x in range(int(.4*eye.w), int(.6*eye.w), 5)
                      for y in range(int(.45*eye.h), int(.62*eye.h), 5)]
            require(sum(center)/len(center) > 100, f"Occluded center in eye {side}")


def check_film(folder, text):
    ordered(text, 'cinema=1', 'manual=1', 'Scape pause 01tutorial', 'Scape resume 01tutorial')
    require("advance frame" not in text and "cinema=0" not in text, "Unrequested dismissal")
    ordered(text, "cinema centered frame=459", "Scape pause 01tutorial",
            "preference language=pt-BR", "Scape resume 01tutorial")
    require(text.count("speech frame=") == 1, "Replayed dialogue after a language switch")
    lefts = []
    for side in "LR":
        def bounds(f):
            return screen_bounds(image(folder, f, side))
        initial, lean, back = bounds(20), bounds(155), bounds(220)
        lefts.append(initial[0])
        require(.68 < initial[1]-initial[0] < .73, "Movie plane has the wrong width")
        for x, y, z in zip(initial, lean, back):
            require(.021 < x-y < .030 and abs(x-z) < .002, "Movie plane moved with viewer")
        # Re-centering after a second lateral move should fix a new plane.
        ordered(text, "cinema centered frame=375", "cinema centered frame=459")
        require(abs(bounds(375)[0]-initial[0]) < .002 and .021 < bounds(425)[0]-initial[0] < .030
                and abs(bounds(485)[0]-initial[0]) < .002, "Manual movie recenter failed")
        for f in (220, 266, 485):
            n = bright(image(folder, f, side), .17, .70, .85, .78)
            require(n < 10 if f == 266 else n > 80, f"Caption visibility at {side} {f}")
        # Below the screen, only the Continue button should have changed.
        before, after = image(folder, 485, side), image(folder, 602, side)
        def differences(left, right):
            return sum(before.rgb(x,y) != after.rgb(x,y)
                       for x in range(int(before.w*left), int(before.w*right))
                       for y in range(int(before.h*.70), int(before.h*.78)))
        require(differences(.23, .65) == 0 and differences(.67, .83) > 60,
                f"Caption or Continue button mismatch after language switch {side}")
    require(.008 < lefts[0]-lefts[1] < .015, "Missing movie parallax")


def check_stages(folder, text):
    names = (campaign.TITLE, *campaign.LEVELS)
    require(re.findall(r'Scape area=(\w+) ', text) == list(names), "Area order or missing renderer")
    actual = [(int(i), int(m)) for i, m in re.findall(r'stage index=(\d+) frame=\d+ tools=(\d+)', text)]
    require(actual == [(campaign.number(k), campaign.AREAS[k].tools) for k in names], "Tool loadout")
    require(re.findall(r'playing=(\w+) ', text) == list(names[:-2]), "Failed to enter first person")
    require(text.count("Scape change ") == 15 and text.count("Scape pause ") == 15, "Menu route count")
    require("checkpoint requested" not in text and " tool=" not in text, "Leaked selection trigger")
    landings = re.findall(r"Scape landing samples (\w+) valid=(\d+)", text)
    require([k for k, _ in landings] == list(campaign.LEVELS[:-2]), "Missing teleport samples")
    require("teleport trace failed" not in text and "teleport landed" not in text, "Spawn geometry probe")
    for level, count in landings:
        require(1 <= int(count) <= 12, f"No supported landing at {level}")
    for n, key in enumerate(campaign.LEVELS[:-2]):
        pair = [image(folder, 176*n + 130, side) for side in "LR"]
        # A single duplicated buffer can pass the frame count check.
        a, b = pair
        diff = sum(a.rgb(x,y) != b.rgb(x,y) for x in range(0,a.w,12) for y in range(0,a.h,12))
        require(diff > 120, f"No visible binocular difference in {key}")


def check_route(text, areas, goal):
    for key, dest in zip(areas, (*areas[1:], goal), strict=True):
        ordered(text, f"playing={key} ", "Scape Testing end ",
                f"end stage={campaign.number(key)} next={campaign.number(dest)} ",
                f"Scape change {key} -> {dest}", f"Scape area={dest} ")
    require("advance frame=" in text, "No A input during movies")
    require("state=DEAD" not in text, "Unexpected death in a scripted segment")


def verify(folder, name):
    case = CASES[name]
    text = (folder / 'TinyVR.log').read_text(encoding="utf8")
    log = (folder / 'runtime.log').read_text()
    core = (folder / 'validation.log').read_text(encoding="utf8")
    require("ERROR" not in text and "failed=0" in text and log.startswith(f"start {case.scene} "),
            "Wrong or interrupted session")
    summary = re.search(r"end frames=(\d+) stereo=(\d+) errors=0 ", log)
    require(summary and int(summary[1]) >= case.frames and summary[1] == summary[2], "Missed XR frames")
    require(f"stopped completed={summary[1]} failed=0" in text, "Missed game frames")
    require(text.count("OpenXR shutdown") == 1 and core.count("VUID-CoreValidation-Initialize") == 1
            and core.count("VUID-CoreValidation-Destroy") == 1
            and not re.search("VALID_(WARNING|ERROR)", core), "Unexpected OpenXR session or validation message")
    if name == "menu":
        ordered(text, "Scape pause 01bcliff", "menu page=6 choice=0 frame=18 hand=1",
                "menu page=7 choice=0 frame=43 hand=0", "menu page=6 ", "menu page=1 ",
                "menu page=8 ", "snap=45 scale=0.75 height=0.40 story=1",
                "menu page=9 ", "menu page=1 ", "menu page=5 ", "menu page=4 ", "Scape change 01bcliff -> retro09",
                "stage index=13 frame=275 tools=7 title=0 story=1", "Scape pause retro09", "Scape resume retro09")
        ordered(text, "preference turn=45", "preference scale=0.75", "preference height=0.40", "preference story=1")
        require(" tool=" not in text, "Menu input leaked into a tool")
        for side in "LR":
            require(bright(image(folder, 13, side), .23, .33, .78, .70) > 3000, "Missing menu artwork")
    elif name == "language":
        ordered(text, "menu page=1 ", "lang=en", "menu page=8 ", "menu page=10 choice=0 ",
                "preference language=pt-BR", "menu page=8 ", "menu page=1 ", "menu page=3 ",
                "playing=01tutorial ", "lang=pt-BR", "Scape pause 01tutorial",
                "menu page=8 ", "menu page=10 choice=1 ", "preference language=en",
                "menu page=8 ", "menu page=2 ", "lang=en", "Scape resume 01tutorial")
        require(text.count("preference ") == 2, "Unexpected change to VR preferences")
        require(" tool=" not in text and "checkpoint requested" not in text, "Leaked language input")
        for side in "LR":
            # Compare only opaque panel areas, even when switching from the
            # title backdrop to the tutorial. The first and last labels
            # should be identical, as should the two Portuguese labels.
            en, br, paused, back = (image(folder, frame, side) for frame in (48, 73, 234, 257))
            for top, bottom, right in ((.354, .396, .48), (.68, .708, .58)):
                def region(eye):
                    return [eye.rgb(x,y) for x in range(int(eye.w*.27), int(eye.w*right), 2)
                            for y in range(int(eye.h*top), int(eye.h*bottom), 2)]
                first, second = region(en), region(br)
                require(sum(a != b for a, b in zip(first, second)) > 150 and
                        first == region(back) and second == region(paused),
                        f"Language texture did not refresh in eye {side}")
    elif name in ("teleport", "comfort", "comfort_pt") or name.startswith("speed"):
        check_motion(folder, text, name)
    elif name == "pointer":
        ordered(text, "Scape change 01bcliff -> 02bridge", "Scape pause 02bridge",
                "checkpoint requested frame=136", "Scape resume 02bridge",
                "Scape change 02bridge -> 02bridge", "Scape pause 02bridge", "Scape resume 02bridge")
        state = parse_state(text)
        start, walked, restored = (state[i][2] for i in (60, 120, 340))
        require(math.dist(start, walked) > 1 and math.dist(start, restored) < .35, "Checkpoint position")
        require(text.count("checkpoint requested") == 1, "Repeated checkpoint")
    elif name == "journey":
        ordered(text, "Scape change 01bcliff -> 00introcutscene", "cinema=1", "Scape pause 00introcutscene",
                "Scape change 00introcutscene -> 01tutorial", "stage index=1 frame=148 tools=0 title=0 story=1",
                "cinema=1", "Scape pause 01tutorial", "Scape resume 01tutorial")
        require("manual=1" in text, "Missing tutorial subtitle")
    elif name == "film":
        check_film(folder, text)
    elif name == "lesson":
        ordered(text, "playing=01tutorial ", "Scape backpack available ", "Scape backpack collected ")
        require("speech frame=" in text and "state=DEAD" not in text, "No tutorial dialog after walking")
        state = parse_state(text)
        require(math.dist(state[1][2], state[240][2]) > 12, "Missed backpack approach")
    elif name == "stages":
        check_stages(folder, text)
    elif name == "campaign":
        check_route(text, campaign.CAMPAIGN, campaign.OUTRO)
    elif name == "retro":
        check_route(text, campaign.RETRO, campaign.INTRO)
        ordered(text, "end stage=14 next=1 ", "playing=01tutorial ")
        require("Testing end tutbig02" not in text, "Exit trigger crossed campaign boundary")
    elif name == "story":
        ordered(text, "Scape pause 01bcliff", "Scape change 01bcliff -> 00introcutscene",
                "end stage=14 next=1 ", "Scape change 00introcutscene -> 01tutorial")
        check_route(text, campaign.CAMPAIGN, campaign.OUTRO)
        for key in campaign.CAMPAIGN:
            index = campaign.number(key)
            start = re.search(fr"stage index={index} frame=\d+ tools=\d+ title=0 story=1", text)
            require(start, f"Missing story entry to {key}")
            ordered(text[start.end():], "cinema=1 ", "cinema=0 ", f"playing={key} ")
        ordered(text, "Scape Testing end l06_end01 ", "Scape Testing end l06_end02 ", "end stage=6 next=15 ",
                "Scape area=07outro ", "Scape credits 18 ", "end stage=15 next=0 ",
                "Scape change 07outro -> 01bcliff", "title=1", "Scape pause 01bcliff")
        require(text.count("Scape credits ") == 18 and text.count("Scape change ") == 9,
                "Missing credits, or an accidental new game")
        require(bright(image(folder, 18780), .23, .33, .78, .70) > 800, "No final menu")
    elif name == "credits":
        pages = re.findall(r"Scape credits (\d+) 1024x1024", text)
        require(list(map(int, pages)) == list(range(1,19)), "Credits incomplete or out of order")
        ordered(text, "Scape credits 18 ", "end stage=15 next=0 ", "Scape change 07outro -> 01bcliff",
                "title=1", "Scape pause 01bcliff")
        require(text.count("speech frame=") == 59, "Missing an epilogue cue")
        for side in "LR":
            hits = sum(bright(image(folder, f, side), .32, .365, .68, .49) > 100
                       for f in (2200, 2660, 3340, 3690, 3900))
            require(hits >= 2, "Missing credits on cinema screen")
    else:
        raise AssertionError(name)
    print("PASS", name, folder.name, "pairs", summary[1], flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--case", choices=CASES, action="append")
    parser.add_argument("--evidence", type=Path, help="Check one existing case without launching the game")
    args = parser.parse_args()
    if args.evidence:
        if len(args.case or []) != 1:
            parser.error("--evidence requires exactly one --case")
        verify(args.evidence, args.case[0])
        return
    stock = source_folder() / "bin64/tinyandbig.exe"
    require(sha(stock) == STOCK_SHA, "Incompatible game version")
    with reservation():
        build(lab=True)
    base = ROOT / "evidence"
    for name in args.case or CASES:
        case = CASES[name]
        print("Testing", name, flush=True)
        previous = set(base.glob("*-" + case.scene))
        subprocess.run([sys.executable, "-B", str(ROOT / "scripts/run.py"),
                        "--lab", "--validation", "--timeout", "420" if name == "story" else "230", *case.arguments()],
                       cwd=ROOT, check=True)
        result = set(base.glob("*-" + case.scene)) - previous
        require(len(result) == 1, "Ambiguous lab output")
        verify(result.pop(), name)
        require(sha(stock) == STOCK_SHA, "The installed game changed")


if __name__ == "__main__":
    main()
