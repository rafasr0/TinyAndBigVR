"""The stage catalog and small, checked adaptations to the owner's episode.

All transformations run in memory. prepare.write is the only writer and
only accepts destinations in the private working copy.
"""
from __future__ import annotations

from dataclasses import dataclass
import json
import re

from build import ROOT

BASE = "assets/levels/episode1/"
CUT = BASE + "cutscenes/"
NATIVE = 'assert(package.loadlib("bin64/TinyVRPad.dll", "tb_{}"))'
ENTRY = b'\n-- TinyAndBigVR\ndofile("tinyvr/level.lua")\n'


@dataclass(frozen=True)
class Area:
    title: str
    line1: str
    line2: str
    pt_br: tuple[str, str, str]
    tools: int = 7  # laser, rope, rocket


AREAS = {
    '01tutorial': Area("Tutorial", "Walk to the backpack.", "Press A to jump.",
                       ("Tutorial", "Ande até a mochila.", "A para pular."), 0),
    '01bcliff': Area("Cliff", "Cut the pale rock", "on your right.",
                     ("Penhasco", "Corte a pedra clara", "à sua direita.")),
    '02bridge': Area("Bridge", "Look past the bridge.", "Find a way across.",
                     ("Ponte", "Olhe além da ponte.", "Encontre a travessia.")),
    '04pyramid': Area("Pyramid", "Use the hook", "to move the rocks.",
                      ("Pirâmide", "Use o gancho para", "mover as pedras.")),
    '05inside': Area("Inside the Pyramid", "Explore the hall", "and open the passages.",
                     ("Interior", "Explore o salão", "e abra as passagens.")),
    '06endfight': Area("Final Showdown", "Watch the sky.", "Dodge the rocks.",
                       ("Confronto final", "Observe o céu.", "Desvie das pedras.")),
    'retro02': Area("First Jumps", "Walk and jump", "to reach the pants.",
                    ("Primeiros saltos", "Ande e pule até", "alcançar a cueca."), 0),
    'retro03': Area("Push", "Walk against", "the movable blocks.",
                    ("Empurrão", "Caminhe contra", "os blocos móveis."), 0),
    'retro04': Area("Grappling Hook", "Attach the hook.", "Pull your hand back.",
                    ("Gancho", "Prenda o gancho.", "Recue a mão."), 2),
    'retro05': Area("Crossing", "Drag the blocks", "with the hook.",
                    ("Travessia", "Arraste os blocos", "com o gancho."), 2),
    'retro07': Area("Laser", "Hold the trigger,", "move and release.",
                    ("Laser", "Segure o gatilho,", "mova a mão e solte."), 3),
    'retro08': Area("Cut and Pull", "Use the laser", "and hook together.",
                    ("Corte e puxe", "Combine o laser", "e o gancho."), 3),
    'retro09': Area("Rocket", "Tap B to attach.", "Hold B for thrust.",
                    ("Foguete", "B fixa o foguete.", "Segure B para ativar.")),
    '00introcutscene': Area("Opening", "The story begins", "in the desert.",
                            ("Abertura", "A história começa", "no deserto."), 0),
    '07outro': Area("Epilogue", "The story ends", "with the credits.",
                    ("Epílogo", "Desfecho da história", "e créditos."), 0),
}
LEVELS = tuple(AREAS)
CAMPAIGN, RETRO, FILMS = LEVELS[:6], LEVELS[6:13], LEVELS[13:]
INTRO, OUTRO = FILMS
TITLE = "01bcliff"


def number(key):
    return LEVELS.index(key) + 1


def stage(key):
    if key not in AREAS:
        raise ValueError("Fase desconhecida.")
    return "retro" if key in RETRO else key


INTROS = {
    '01tutorial': '01tutorial/tutStartnew02',
    '01bcliff': '01bcliff/l01bStart',
    '02bridge': '02bridge/l02_cut01_intro',
    '04pyramid': '04pyramid/l04_start',
    '05inside': '05inside/l05_start',
    '06endfight': '06endfight/l06_cut02',
    **{k: 'retrolevel/' + s for k, s in zip(RETRO, (
        'learnwalk', 'learnpush', 'retro04start', 'retro05start',
        'retro07usethelaser', 'retro08start', 'retro09start'), strict=True)}
}

# The shipped fifth challenge actually points at retro06end. Both
# references are present in the episode. Keep their original destinations.
EXITS = {
    '00introcutscene/introcutscene': '01tutorial',
    '01tutorial/tutBig02': '01bcliff',
    '01bcliff/l01bEnd': '02bridge',
    '02bridge/l02_cut04_big2': '04pyramid',
    '04pyramid/l04_end03': '05inside',
    '05inside/l05_enable03': '06endfight',
    '06endfight/l06_end': OUTRO,
    '06endfight/l06_end02': OUTRO,
    '07outro/l07_cut': None,
    'retrolevel/retro02end': 'retro03',
    'retrolevel/retro03end': 'retro04',
    'retrolevel/retro04end': 'retro05',
    'retrolevel/retro05end': 'retro07',
    'retrolevel/retro06end': 'retro07',
    'retrolevel/retro07end': 'retro08',
    'retrolevel/retro08end': 'retro09',
    'retrolevel/retro09end': INTRO,
}
ROUTE = re.compile(rb'(?m)^[ \t]*scenario:(?:loadLevel|changeRetroLevel)\("(\w+)"(?:,\s*"")?\)')


def ending(source):
    # These files describe a timeline. Changing stage as the file is read
    # would discard queued movements, unlocks and the end of the dialogue.
    found = ROUTE.findall(source)
    if len(found) != 1:
        raise ValueError("Saída de fase ambígua.")
    key = found[0].decode('ascii')
    target = 0 if key == '00intro' else number(key)
    action = f'require "utility.scenarios"\ncreateScriptAction("behaviors.tinyvr_route", true, {target})'
    return ROUTE.sub(action.encode('ascii'), source)


def require_once(src, old, new):
    if src.count(old) != 1:
        raise ValueError(f'Incompatibilidade no episódio. Esperava uma ocorrência de {old!r}.')
    return src.replace(old, new)


def calls(data, *names):
    """Keep only column-zero calls. Nested helper bodies use local parameters."""
    starts = tuple(n.encode('ascii') + b'(' for n in names)
    return b''.join(line.strip() + b'\n' for line in data.splitlines()
                    if line.startswith(starts))


def short_intro(key, source):
    # Keep the full stock intro as an option. The fast path is for direct
    # stage selection and for retrying the puzzles from their entry points.
    prologue = ('if ' + NATIVE.format("story") + '() == 0 then\n'
                'local level=StageManager.instance():getActiveLevel()\n'
                'local scenario=level.scenario\nrequire "utility.scenarios"\n'
                'scenario:startBright()\n').encode('ascii')
    if key == '01bcliff':
        body = (ROOT / 'lua/cliff_start.lua').read_bytes()
    elif key == '01tutorial':
        body = calls(source, 'scenario:enableTrigger') + b'scenario:showEntity("titel", false)\n'
    elif key in RETRO:
        body = calls(source, 'scenario:playTapeMusic', 'scenario:createHelpingArrow')
    elif key in ('02bridge', '04pyramid'):
        prefix, split, _ = source.partition(b'scenario:slipIntoCutsceneCamera')
        if not split or b'scenario:startDark()' not in prefix:
            raise ValueError('Introdução incompatível em ' + key)
        body = prefix.replace(b'scenario:freeze()', b'').replace(
            b'scenario:startDark()', b'').replace(b'scenario:setTinyCameraDistance(0)', b'')
        if key == '02bridge':
            body += calls(source, 'scenario:warp')
        else:
            body += b''.join(row + b'\n' for row in calls(source, 'scenario:showEntity').splitlines()
                             if b'"pCylinder' in row and b', true)' in row)
    elif key == '05inside':
        # Let the platform and its walls move together before revealing
        # the batteries. Execute the mechanical actions exactly once.
        # The helper functions above the first camera refer to a local
        # "visible" argument. None of their bodies are entry actions.
        _, camera, timeline = source.partition(b'scenario:slipIntoCutsceneCamera(')
        if not camera or b'function makeVis' in timeline:
            raise ValueError("Limite da abertura do salão incompatível.")
        before, split, after = timeline.partition(b'scenario:warp("big", "BigNavPoint02"')
        if not split:
            raise ValueError("Preparação do trono incompatível.")
        after = split + after
        body = b'scenario:freeze()\ncreateScriptAction("scripts.scenario.fallingstones",true,78)\n'
        body += calls(before, 'scenario:showEntity', 'scenario:moveEntityRelative').replace(
            b', 4.0, false)', b', 0.25, false)')
        body += b'scenario.time=scenario.time+0.35\n'
        body += calls(after, 'scenario:warp', 'scenario:rotateActor', 'scenario:showEntity',
                      'createScriptAction', 'scenario:playTapeMusic')
        body += b'createScriptAction("scripts.scenario.fallingstones",true,200)\n'
        body += b'scenario:follow("",0)\n'
    elif key == '06endfight':
        # Keep the typed ambient slot and its sound ID, as well as volume.
        ambient = re.search(rb'local scriptAction = scape\.logic\.ScriptAction\(\).*?'
                            rb'scenario:callScript\("scripts.scenario.switchambient", scriptAction, true\)',
                            source, re.S)
        if not ambient or b'SoundSystem.SLOT_AMBIENT' not in ambient[0]:
            raise ValueError("Áudio do confronto incompatível.")
        body = ambient[0] + b'\n' + calls(source, 'scenario:setSkyLayerAlpha', 'scenario:warp')
        body += b'''scenario:showEntity("titel",false)
createScriptAction("scripts.scenario.bigjumptoportal",true,1)
scenario:rotateActor("tiny",90,true)
scenario:actorLookAt("tiny","")
scenario:setTinyCameraRotation(90)
createScriptAction("behaviors.l6b01_start",true)
'''
        body += b''.join(row + b'\n' for row in calls(source, 'scenario:playMusic').splitlines()
                         if b'tape_17' in row)
    else:
        raise ValueError("Sem entrada rápida para " + key)
    if key != '01bcliff':
        body += b'\n' + (ROOT / 'lua/explore.lua').read_bytes()
    if key in ('05inside', '06endfight'):
        body += b'\nscenario:save()\n'
    return prologue + body + b'\nreturn\nend\n' + source


def catalog():
    rows = []
    for key, area in AREAS.items():
        kind = 1 if key in CAMPAIGN else 2 if key in RETRO else 3
        fields = (key, area.title, area.line1, area.line2, area.tools, kind, *area.pt_br)
        rows.append("  {" + ",".join(json.dumps(v, ensure_ascii=False) for v in fields) + "}")
    return ("return {\n" + ",\n".join(rows) + "\n}\n").encode('utf8')


def edits(src):
    def read(rel):
        return (src / rel).read_bytes()

    episode = BASE + 'episode1.lua'
    data = require_once(read(episode), b'\n  behaviors = {',
                        b'\n  behaviors = {\n    tinyvr_route = makeScriptedEvent "tinyvr_route.lua",'
                        b'\n    tinyvr_credit = makeScriptedEvent "tinyvr_credit.lua",'
                        b'\n    tinyvr_talk = makeScriptedEvent "tinyvr_talk.lua",')
    data = require_once(data, b'retro.nextLevel = "retro02"',
                        b'retro.nextLevel = os.getenv("TINYVR_RETRO") or "retro02"')
    yield episode, data.replace(b'pressakey = true', b'pressakey = false')
    yield 'tinyvr/catalog.lua', catalog()
    for key in LEVELS:
        name = BASE + f'{key}/{key}.lua'
        yield name, read(name).replace(b'pressakey = true', b'pressakey = false') + ENTRY
    for key, rel in INTROS.items():
        name = CUT + rel + '.lua'
        yield name, short_intro(key, read(name))
    for rel, dest in EXITS.items():
        name = CUT + rel + '.lua'
        source = read(name)
        if ROUTE.findall(source) != [(dest or '00intro').encode('ascii')]:
            raise ValueError('Saída inesperada em ' + name)
        yield name, ending(source)
    # The tutorial picks up the tool body before it gets the laser battery.
    for event, mask in (('tut03', 2), ('tutBattery', 1), ('tutRocketStone', 4)):
        name = CUT + '01tutorial/' + event + '.lua'
        yield name, read(name) + ('\n' + NATIVE.format("pick") + f'({mask})\n').encode('ascii')
    shader = 'assets/shaders/vignette_retro_fp.cg'
    yield shader, require_once(read(shader), b'mix(color, mask.rgb, mask.a)', b'color')


# The installed calls fit on one line. Match the entire argument list, even
# when a quoted phrase itself has parentheses, and leave comments untouched.
SPEECH = re.compile(rb'(?m)^[ \t]*scenario:communicate(\([^\r\n]*?\))(?=[ \t]*(?:--[^\r\n]*)?\r?$)')
CREDITS = re.compile(rb'(?m)^[ \t]*scenario:showQuadOverlay\("(?:textures\.credits\.page(\d\d))?"\)')


def files(src):
    """Preserve the original timeline, adding VR callbacks at its cues."""
    changes = dict(edits(src))
    for path in (src / CUT).rglob("*.lua"):
        if path.is_symlink() or not path.resolve().is_relative_to(src):
            continue
        name = path.relative_to(src).as_posix()
        source = changes.get(name)
        if source is None:
            source = path.read_bytes()
        if SPEECH.search(source):
            changes[name] = SPEECH.sub(rb'dofile("tinyvr/say.lua")\1\n\g<0>', source)
    outro = CUT + "07outro/l07_cut.lua"

    def credit(match):
        number = int(match[1] or b'0')
        action = f'createScriptAction("behaviors.tinyvr_credit", true, {number})'
        return match[0] + b'\n' + action.encode('ascii')

    changes[outro] = b'require "utility.scenarios"\n' + CREDITS.sub(credit, changes[outro])
    return changes.items()
