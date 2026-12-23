import tempfile
import unittest
from pathlib import Path

from campaign_act1 import Chapter
from campaign_qa import Frame
from campaign_scout import Scout


def frame(*rows, tick=100, hp=100, level=5):
    return Frame('\n'.join([f'{tick} 7 10 10 0 {hp} 100 {level} 1 Barbarian', 'N 0 1 5.0 0 0', *rows]))


class ScoutTests(unittest.TestCase):
    def test_distant_goal_uses_the_route_planner(self):
        _, _, reason, mode, goal, *_ = Scout().decide(frame('M 300 200 0'))
        self.assertEqual((reason, mode, goal), ('approach marker', 3, 300+200j))

    def test_ignores_enemy_behind_a_wall(self):
        near = 'A 5 E 0 30 10 0 Zombie'
        self.assertIn('Zombie', Scout().decide(frame('L 5 22', near))[2])
        self.assertNotIn('Zombie', Scout().decide(frame('L 5 140', near))[2])
        self.assertNotIn('Zombie', Scout().decide(frame(near))[2])

    def test_gear_one_change_at_a_time(self):
        with tempfile.TemporaryDirectory() as folder:
            pilot = Scout(Path(folder))
            rows = ('B 1 4 1 0 1 0.400 -0.100 0.000 sword', 'B 2 3 1 0 1 0.100 0.000 0.000 belt',
                    'B 3 3 1 0 1 -0.100 0.000 0.000 rag')
            pilot.decide(frame(*rows))
            pilot.decide(frame(*rows, tick=200))
            lines = (Path(folder) / 'act').read_text().splitlines()
            self.assertEqual([l for l in lines if not l.startswith('skill')], ['equip 1'])
            pilot.decide(frame(rows[2], tick=1500))
            self.assertEqual((Path(folder) / 'act').read_text().splitlines()[-1], 'junk 3')

    def test_never_junks_what_cannot_be_marked(self):
        with tempfile.TemporaryDirectory() as folder:
            Scout(Path(folder)).decide(frame('B 3 3 0 0 0 0 0 0 quest_item'))
            self.assertNotIn('junk', (Path(folder) / 'act').read_text())

    def test_keeps_pressing_at_a_false_crypt_exit(self):
        pilot = Scout()
        world = ('W 100 trDun_Crypt_FalsePassage_01', 'Q 72221 37 1 0 0 0 x', 'A 5 G 0 11 10 0 g_Portal_ArchTall_Blue')
        presses = 0
        for tick in range(100, 4000, 100):
            f = frame(*world, tick=tick)
            presses += pilot.decide(f)[1] == 0 and not pilot.decide(frame(*world, tick=tick+50))[1] == 1
        self.assertGreater(presses, 4)

    def test_stays_out_of_side_dungeons(self):
        arch = 'A 5 G 0 60 10 0 g_Portal_ArchTall_Orange'
        pilot = Scout()
        pilot.chapter = Chapter()
        self.assertNotIn('Portal', pilot.decide(frame('W 100 trOUT_Town', 'Q 117779 10 1 0 0 0 x', arch))[2])
        inside = ('W 0 A1_Cave_Fields_ScavengerDen_Level01', 'Q 117779 10 1 0 0 0 x',
                  'A 5 G 0 30 10 8 g_Portal_Oval_Orange')
        pilot = Scout()
        pilot.chapter = Chapter()
        pilot.decide(frame(*inside))
        self.assertEqual(pilot.decide(frame(*inside, tick=200))[2], 'leave side cave')

    def test_reload_in_town_returns_to_the_field(self):
        f = Frame('100 7 2958 2796 0 100 100 5 1 Barbarian\nN 0 1 5.0 0 0\nW 100 trOUT_Town\n'
                  'Q 117779 10 1 0 0 0 x\nA 5 N 0 2948 2793 0 Cain')
        pilot = Scout()
        pilot.chapter = Chapter()
        pilot.decide(f)
        self.assertEqual((pilot.chapter.target, f.marker), (('Waypoint_Town',), 2982+2835j))

    def test_crater_is_remembered_only_for_its_own_quest(self):
        pilot = Scout()
        town, portal = 'W 100 trOUT_Town', 'A 5 G 0 60 10 0 g_Portal_Circle_Blue'
        pilot.decide(frame(town, 'Q 117779 10 1 0 0 0 x', portal))
        far = [frame(town, quest, tick=200) for quest in ('Q 117779 10 1 0 0 0 x', 'Q 72738 12 1 0 0 0 x')]
        for f in far:
            f.pos = 300+10j
            pilot.decide(f)
        self.assertEqual([any('Circle' in a.name for a in f.actors) for f in far], [True, False])

    def test_side_event_does_not_hide_the_next_quest(self):
        pilot = Scout()
        pilot.chapter = Chapter()
        f = frame('W 100 a1dun_Leor_Manor', 'Q 72546 16 2 0 0 0 x', 'Q 365269 2 2 0 0 0 x')
        pilot.decide(f)
        self.assertEqual((pilot.chapter.target, f.marker), (('A1C1DyingCaravanGuy',), 369+359j))

    def test_talks_to_tyrael_between_quests(self):
        pilot = Scout()
        pilot.chapter = Chapter()
        f = frame('W 100 a1dun_Labyrinth_01', 'Q 72801 13 2 0 0 0 x', 'A 5 N 1 14 10 0 Tyrael_Ritual')
        self.assertIn('Tyrael', pilot.decide(f)[2])

    def test_breaks_out_when_wedged(self):
        pilot = Scout()
        seen = {pilot.decide(frame('M 300 200 0', tick=tick))[2] for tick in range(100, 60000, 100)}
        self.assertTrue({'break out', 'town portal'} <= seen)

    def test_fights_who_is_close_before_a_town_portal(self):
        rows = 'W 0 trDun_Crypt_SkeletonKingCrown_02', 'Q 72221 54 1 0 0 0 x'
        foe = 'A 5 E 0 14 10 0 Skeleton_A'
        pilot = Scout()
        self.assertEqual(pilot.decide(frame(*rows, foe))[2], 'fight Skeleton_A')
        result = pilot.decide(frame(*rows, tick=5000))
        self.assertEqual(result[1:3], (14, 'town portal'))
        # One that cannot be killed does not keep us from asking for ever.
        pilot = Scout()
        self.assertIn(14, {pilot.decide(frame(*rows, foe, tick=tick))[1] for tick in range(100, 60000, 100)})

    def test_leaves_a_town_portal_time_to_open(self):
        pilot = Scout()
        done = [(tick, *pilot.decide(frame('M 300 200 0', tick=tick))[:2]) for tick in range(100, 400000, 100)]
        asked = [i for i, (tick, _, button) in enumerate(done) if button == 14 and done[i - 1][2] != 14]
        self.assertGreater(len(asked), 5)
        for i in asked[:-1]:
            self.assertEqual({d[1:] for d in done[i + 2:i + 199]}, {(0j, -1)})  # no step, no press

    def test_plain_client_keeps_the_first_pilot_behaviour(self):
        f = frame('M 300 200 0')
        f.nav = None
        self.assertEqual(Scout().decide(f)[3:6], (0, 0j, 0))


if __name__ == '__main__':
    unittest.main()
