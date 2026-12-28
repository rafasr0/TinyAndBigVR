"""Contracts for the local data adapter. No game launch or Steam required."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import prepare
import campaign


class Catalog(unittest.TestCase):
    def test_every_choice_has_a_unique_level_and_tool_set(self):
        self.assertEqual(len(campaign.LEVELS), len(set(campaign.LEVELS)))
        self.assertEqual(len(campaign.CAMPAIGN), 6)
        self.assertEqual(len(campaign.RETRO), 7)
        self.assertEqual(len(campaign.FILMS), 2)
        self.assertEqual([campaign.AREAS[k].tools for k in campaign.RETRO], [0, 0, 2, 2, 3, 3, 7])
        self.assertEqual(campaign.CAMPAIGN[0], '01tutorial')
        self.assertEqual(campaign.CAMPAIGN[-1], '06endfight')
        for key in campaign.LEVELS:
            self.assertEqual(campaign.LEVELS[campaign.number(key) - 1], key)
            self.assertEqual(campaign.stage(key), 'retro' if key in campaign.RETRO else key)
        with self.assertRaises(ValueError):
            campaign.stage('../../foreign')
        with self.assertRaises(ValueError):
            campaign.number('retro06')

    def test_guard_unexpected_endings(self):
        with self.assertRaises(ValueError):
            campaign.ending(b'-- scenario:loadLevel("01tutorial", "")\n')
        with self.assertRaises(ValueError):
            campaign.ending(b'scenario:loadLevel("unknown", "")\n')
        ambiguous = b'scenario:changeRetroLevel("retro03")\n' * 2
        with self.assertRaises(ValueError):
            campaign.ending(ambiguous)


class InstalledFiles(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            src = prepare.source_folder()
        except FileNotFoundError:
            raise unittest.SkipTest('Sem os dados locais da edição Steam')
        cls.root = src
        cls.mods = dict(campaign.files(src))

    def test_entry_points_and_no_key_prompt(self):
        for key in campaign.LEVELS:
            level = self.mods[campaign.BASE + f'{key}/{key}.lua']
            self.assertEqual(level.count(b'dofile("tinyvr/level.lua")'), 1)
            self.assertNotIn(b'pressakey = true', level)
        episode = self.mods[campaign.BASE + 'episode1.lua']
        self.assertIn(b'tinyvr_route', episode)
        self.assertNotIn(b'pressakey = true', episode)
        self.assertIn(b'TINYVR_RETRO', episode)
        self.assertNotIn(b'mix(color, mask.rgb, mask.a)', self.mods['assets/shaders/vignette_retro_fp.cg'])

    def test_events_and_original_timing_retained(self):
        for rel, dest in campaign.EXITS.items():
            name = campaign.CUT + rel + '.lua'
            mod = self.mods[name]
            self.assertEqual(mod.count(b'createScriptAction("behaviors.tinyvr_route"'), 1, rel)
            self.assertIn(f'ue, {campaign.number(dest) if dest else 0})'.encode(), mod)
            self.assertEqual(mod.count(b'scenario.time'), (self.root / name).read_bytes().count(b'scenario.time'))
        self.assertEqual(len(campaign.EXITS), 17)
        self.assertEqual(campaign.EXITS['retrolevel/retro06end'], 'retro07')
        self.assertEqual(campaign.EXITS['07outro/l07_cut'], None)

    def quick(self, key):
        name = campaign.CUT + campaign.INTROS[key] + '.lua'
        data = self.mods[name]
        original = (self.root / name).read_bytes()
        self.assertTrue(data.endswith(original))
        return data[:-len(original)]

    def test_quick_entries_preserve_mechanics(self):
        for key in campaign.CAMPAIGN + campaign.RETRO:
            with self.subTest(key=key):
                short = self.quick(key)
                self.assertNotIn(b'slipIntoCutsceneCamera', short)
                self.assertIn(b'slipBackFromCamera', short)
                self.assertIn(b'tb_story', short)
        pyramid = self.quick('04pyramid')
        for i in (1, 2, 3, 7, 8, 9):
            self.assertIn(f'"pCylinder{i}", true'.encode(), pyramid)
        self.assertIn(b'"navpoint05"', self.quick('02bridge'))
        self.assertGreater(self.quick('01tutorial').count(b'enableTrigger'), 16)
        inside = self.quick('05inside')
        self.assertNotIn(b', visible)', inside)
        self.assertNotIn(b'PowerEffekt', inside)
        self.assertEqual(inside.count(b'moveEntityRelative'), 18)
        for token in (b'BigNavPoint02', b'navPoint02', b'fallingstones', b'magicparticle6', b'topPlatte58'):
            self.assertIn(token, inside)
        fight = self.quick('06endfight')
        for token in (b'navPoint01', b'l6b01_start', b'bigjumptoportal', b'save()',
                      b'SoundSystem.SLOT_AMBIENT', b'sounds.ambient.endfight'):
            self.assertIn(token, fight)

    def test_other_sequences_remain_native(self):
        for k in ('05inside/l05_slide01', '06endfight/l06_cut04stampfer',
                  '02bridge/l02_midfight01', '01tutorial/tut02', '04pyramid/l04_cut03A'):
            self.assertNotIn(campaign.CUT + k + '.lua', self.mods)
        for k in ('tut03', 'tutBattery', 'tutRocketStone'):
            name = campaign.CUT + '01tutorial/' + k + '.lua'
            self.assertIn((self.root / name).read_bytes(), self.mods[name])
            self.assertIn(b'tb_pick', self.mods[name])


if __name__ == '__main__':
    unittest.main()
