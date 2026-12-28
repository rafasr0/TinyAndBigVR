"""Local VR menu settings. The launcher calls these only for headset sessions."""
from __future__ import annotations

import json
from pathlib import Path
import re
import tempfile

import campaign
from prepare import private_path


CHOICES = {
    "turn": (15, 30, 45, 60, 90),
    "scale": (.45, .55, .64, .75, .85, 1.),
    "height": (.20, .25, .30, .35, .40, .45, .50),
    "story": (0, 1),
    "vignette": (0, 1, 2, 3),
    "speed": (50, 75, 100),
    "hand_relative": (0, 1),
    "teleport": (0, 1),
}
PLAYABLE = campaign.CAMPAIGN + campaign.RETRO


def sanitize(data):
    valid = {}
    if isinstance(data, dict):
        if data.get("language") in ("en", "pt-BR"):
            valid["language"] = data["language"]
        if data.get("last") in PLAYABLE:
            valid["last"] = data["last"]
        for key, options in CHOICES.items():
            value = data.get(key)
            if type(value) in (int, float) and value in options:
                valid[key] = options[options.index(value)]
    return valid


def read(path):
    if not private_path(path).exists():
        return {}
    try:
        return sanitize(json.loads(path.read_text(encoding="utf8")))
    except (ValueError, OSError, RecursionError):
        print("Could not read VR settings. Using defaults.")
        return {}


def load(path, env, menu):
    saved = read(path)
    for key, value in saved.items():
        if key in ("story", "last") and not menu:
            continue
        if key == "last":
            value = campaign.number(value)
        env["TINYVR_" + key.upper()] = str(value)
    return saved


def save(path, previous, status):
    # Only an explicit settings click changes a comfort value. Starting a
    # campaign or passing command line arguments should not set a new default.
    data = previous.copy()
    for key in re.findall(r"(?m)^playing=(\w+) ", status):
        if key in PLAYABLE:
            data["last"] = key
    for key, value in re.findall(r"(?m)^preference (\w+)=(\d+(?:\.\d+)?)$", status):
        data.update(sanitize({key: float(value)}))
    for code in re.findall(r"(?m)^preference language=(en|pt-BR)$", status):
        data["language"] = code
    if data == previous:
        return
    private_path(path)
    with tempfile.NamedTemporaryFile(dir=path.parent, mode="w", encoding="utf8", delete=False) as tmp:
        json.dump(data, tmp, indent=2)
        tmp.write("\n")
    private_path(Path(tmp.name)).replace(path)
