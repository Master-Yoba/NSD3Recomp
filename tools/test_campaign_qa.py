import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

from campaign_qa import Frame, Pilot, gear_choice, run


def frame(*rows, tick=10000, hp=100, hero='Barbarian_Male', world=1, alive=1):
    return Frame('\n'.join([f'{tick} {world} 10 10 0 {hp} 100 1 {alive} {hero}', *rows]))


class TestCampaign(unittest.TestCase):
    def setUp(self):
        self.ai = Pilot()

    def test_survival(self):
        f = frame('U 0 6 0', 'A 10 E 0 15 10 0 Zombie', hp=30)
        self.assertEqual(self.ai.decide(f), (0j, 6, 'potion'))
        self.assertEqual(self.ai.decide(f), (5+0j, 0, 'fight Zombie'))

    def test_conversation(self):
        f = frame('U 1 6 0', 'M 99 99 0')
        self.assertEqual(self.ai.decide(f), (0j, 1, 'conversation'))
        self.assertEqual(self.ai.decide(f)[1], -1)

    def test_quest_actor(self):
        f = frame('Q 100 3 1 0 0 0 Quest', 'A 11 N 1 12 10 0 Guard', 'M 20 20 0')
        self.assertEqual(self.ai.decide(f), (0j, 0, 'use Guard'))

    def test_other_floor(self):
        f = frame('A 10 E 0 10 10 22 Zombie', 'M 20 20 0')
        self.assertEqual(self.ai.decide(f), (10+10j, -1, 'approach marker'))

    def test_recovery_and_transition(self):
        self.ai.decide(frame('M 30 10 0'))
        cmd = self.ai.decide(frame('M 30 10 0', 'R 4 18', 'R 0 0', tick=13000))
        self.assertEqual(cmd[2], 'unstick')
        self.assertAlmostEqual(cmd[0].imag, 6)
        cmd = self.ai.decide(frame('M 10 30 0', tick=13100, world=2))
        self.assertEqual(cmd, (20j, -1, 'approach marker'))

    def test_return_stone_channels_without_movement(self):
        f = frame('Q 72221 37 1 0 0 0 Smith', 'A 9 G 0 12 12 0 Dungeon_Stone_Portal')
        self.assertEqual(self.ai.decide(f)[:2], (0j, 0))
        f.tick += 3200
        self.assertEqual(self.ai.decide(f)[:2], (0j, -1))

    def test_crypt_exit_is_not_a_new_entrance(self):
        smith = 'Q 72221 37 1 0 0 0 Smith'
        self.ai.decide(frame(smith))
        f = frame(smith, 'A 1 G 0 2200 1803 0 g_Portal_ArchTall_Blue',
                  'A 2 G 0 2170 1790 0 g_Portal_ArchTall_Blue', world=2)
        f.pos = 2200+1800j
        self.assertEqual(self.ai.decide(f)[:2], (-30-10j, -1))
        self.assertEqual(self.ai.crypts, [f.pos])

    def test_search_avoids_entry_portal(self):
        f = frame('Q 72221 37 1 0 0 0 Smith',
                  'A 1 G 0 12 10 0 g_Portal_ArchTall_Blue', 'R 0 24')
        self.assertEqual(self.ai.decide(f), (21+0j, -1, 'search'))

    def test_comparison(self):
        self.assertEqual(gear_choice((1, 3, 0))[0], 0)
        self.assertEqual(gear_choice((-3, 0, 0))[0], 3)
        for scores in [None, (0, 0, 0), (2, -1, 1)]:
            self.assertEqual(gear_choice(scores)[0], 1)

    def test_shop(self):
        quest = 'Q 72061 6 1 0 0 0 SkeletonKing'
        self.ai.junk = 1
        f = frame(quest, 'I 56 60')
        self.assertEqual(self.ai.decide(f)[1], 14)
        self.assertEqual(self.ai.decide(f)[1], -1)
        town = frame(quest, 'A 40 N 0 2894 2780 24 A1_UniqueVendor_Miner_InTown_01', world=2)
        town.pos = 2895+2780j
        self.assertEqual(self.ai.decide(town)[1], 0)
        for button in (7, 5, 1):
            town.tick += 1500
            self.assertEqual(self.ai.decide(town)[1], button)
        self.assertEqual(self.ai.junk, 0)
        f.tick += 9000
        self.assertEqual(self.ai.decide(f)[2], 'resume campaign')

    def test_dont_sell_unmarked_gear(self):
        self.ai.decide(frame('Q 72061 6 1 0 0 0 SkeletonKing', 'I 60 60'))
        self.assertIsNone(self.ai.vendor)

    def test_escape_when_potion_unavailable(self):
        f = frame('R 0 24', 'R 8 9', 'A 8 E 0 5 10 0 Skeleton', hp=20)
        self.assertEqual(self.ai.decide(f)[0], 6+0j)

    def test_ignore_forge_shortcuts(self):
        f = frame('Q 72221 41 1 0 0 0 Blacksmith',
                  'A 1 N 0 2931 2846 24 PT_Blacksmith_RepairShortcut')
        f.pos, f.z = 2931+2846j, 24
        self.assertEqual(self.ai.decide(f)[2], 'approach marker')
        f = frame('Q 72221 41 1 0 0 0 Blacksmith',
                  'A 2 N 1 2935 2613 0 PT_Blacksmith_NonVendor')
        f.pos = 2936+2614j
        self.assertEqual(self.ai.decide(f)[2], 'use PT_Blacksmith_NonVendor')

    def test_return_to_haedrig_after_mira(self):
        f = frame('Q 72221 45 1 0 0 0 Blacksmith',
                  'A 2 N 0 11 11 0 PT_Blacksmith_NonVendor')
        self.assertEqual(self.ai.decide(f)[2], 'use PT_Blacksmith_NonVendor')

    def test_close_unexpected_menu(self):
        f = frame('M 25 25 0')
        self.ai.decide(f)
        f.tick += 7600
        self.assertEqual(self.ai.decide(f), (0j, 1, 'close menus'))

    def test_requires_death_and_quest_transition(self):
        with TemporaryDirectory() as tmp, patch('builtins.print'):
            folder = Path(tmp)
            for step, death, status in [(48, False, 1), (21, True, 1), (48, True, 0)]:
                (folder / 'observe').write_text(
                    '1234 1 10 10 0 600 600 10 1 Barbarian_Male\n'
                    f'Q 72061 {step} 1 0 0 0 SkeletonKing\n')
                if death:
                    (folder / 'kill').write_text('26270 100 200 200\n')
                with patch('campaign_qa.time.monotonic', side_effect=[0, 0, 2]):
                    self.assertEqual(run(folder, 1), status)

    def test_rack_reappears_across_wall(self):
        quest = 'Q 72061 6 1 0 0 0 King'
        def rack(ident, tick):
            return frame(quest, f'A {ident} G 0 34 35 0 trDun_ArmorRack', 'R 0 24', tick=tick)
        self.assertEqual(self.ai.decide(rack(1, 10000))[2], 'approach trDun_ArmorRack')
        self.assertEqual(self.ai.decide(rack(2, 15500))[2], 'search')
        close = rack(2, 17000)
        close.pos = 33+34j
        self.assertEqual(self.ai.decide(close)[2], 'use trDun_ArmorRack')

    def test_follow_opposite_branch_from_waypoint(self):
        quest = 'Q 72061 42 1 0 0 0 King'
        for waypoint, expected in [(465+580j, 56-1j), (580+450j, 1+89j)]:
            ai = Pilot()
            entry = frame(quest)
            entry.pos = 561+1009j
            ai.decide(entry)
            f = frame(quest, f'A 1 G 0 {waypoint.real} {waypoint.imag} 0 Waypoint')
            f.pos = waypoint
            self.assertEqual(ai.decide(f)[0], expected)
            f = frame(quest, tick=11000)
            f.pos = waypoint
            self.assertEqual(ai.decide(f)[0], expected)

    def test_escape_static_obstacle(self):
        f = frame(*(f'R {i} 24' for i in range(9)))
        headings = set()
        for _ in range(5):
            f.tick += 10000
            vector, button, reason = self.ai.frontier(f)
            self.assertEqual(reason, 'leave loop')
            headings.add(vector)
        self.assertGreater(len(headings), 2)

    def test_revisit_unexplored_door(self):
        f = frame('Q 72061 44 1 0 0 0 King')
        self.ai.decide(f)
        for i in range(1, 10):
            f.pos = 10 + 10*i + 10j
            self.ai.record(f)
        self.ai.passages.add((10+10j, 0))
        self.ai.sightings[1] = (-45+10j, 0)
        self.ai.revisit_passage(f)
        self.assertEqual(self.ai.retrace[-2:], [10+10j, -45+10j])
        self.assertEqual(self.ai.decide(f)[2], 'revisit passage')

    def test_weapon_check(self):
        self.ai.folder = Path('.')
        self.ai.inspect = lambda folder, weapon: 2
        f = frame('Q 72061 44 1 0 0 0 King')
        for button in (10, -1, 0, 15, 15, 0, 1, 1):
            self.assertEqual(self.ai.decide(f)[1], button)
            f.tick += 950
        self.assertNotEqual(self.ai.decide(f)[1], 10)

    def test_search_remaining_cemetery_corner(self):
        self.ai.crypts = [2055+1951j, 2234+1794j]
        self.ai.changed = 9000
        self.ai.patrol = 3
        f = frame('Q 72221 37 1 0 0 0 Smith')
        f.pos = 2090+1860j
        self.assertEqual(self.ai.decide(f)[0], -30-60j)

    def test_royal_crypts_detour(self):
        f = frame('Q 72061 66 1 0 0 0 King')
        f.pos = 1064+496j
        self.ai.decide(f)
        f.pos = 550+570j
        self.assertEqual(self.ai.decide(f)[0], -80j)
        f.pos = 550+490j
        self.assertEqual(self.ai.decide(f)[0], -42+0j)

    def test_dodge_only_when_trapped(self):
        with TemporaryDirectory() as tmp:
            self.ai.folder = Path(tmp)
            f = frame('M 90 10 0')
            self.ai.decide(f)
            f.tick += 18100
            self.assertEqual(self.ai.decide(f)[2], 'dodge RSDOWN')
            f.tick += 3100
            f.pos += 10
            self.ai.decide(f)
            self.assertEqual((Path(tmp) / 'buttons').read_text().strip(), 'RSDOWN@0.18')

    def test_escape_by_waypoint(self):
        quest = 'Q 72061 6 1 0 0 0 King'
        f = frame(quest)
        self.ai.decide(f)
        f.pos += 50
        f.tick += 600
        self.ai.decide(f)
        self.assertEqual(self.ai.breadcrumbs, [1])
        self.ai.roll_index = 5
        self.assertEqual(self.ai.decide(f)[1], 14)
        f.tick += 600
        self.assertEqual(self.ai.decide(f)[2], 'town portal')
        town = frame(quest, world=2, tick=f.tick+600)
        town.pos = 2986+2795j
        self.assertEqual(self.ai.decide(town)[2], 'recover via waypoint')
        self.assertEqual(self.ai.decide(town)[0], -4+40j)
        self.ai.decide(f)
        self.assertIsNone(self.ai.reenter)

    def test_cellar_furniture(self):
        f = frame('Q 72095 47 1 0 0 0 RescueCain')
        f.pos = 84+61j
        self.assertEqual(self.ai.decide(f)[0], -3+39j)
        f.pos = 83+96j
        self.assertEqual(self.ai.decide(f)[0], 26-9j)

    def test_prioritize_jondar_over_summons(self):
        f = frame('Q 72061 42 1 0 0 0 SkeletonKing',
                  'A 2 E 0 12 10 0 Skeleton_A',
                  'A 3 E 0 18 10 0 Adventurer_D_TemplarIntroUnique')
        self.assertEqual(self.ai.decide(f)[2], 'fight Adventurer_D_TemplarIntroUnique')

    def test_prioritize_king_over_minions(self):
        f = frame('Q 72061 21 1 0 0 0 SkeletonKing',
                  'A 2 E 0 12 10 0 Skeleton_A', 'A 3 E 0 18 10 0 SkeletonKing')
        self.assertEqual(self.ai.decide(f)[2], 'fight SkeletonKing')

    def test_wrong_class(self):
        self.assertEqual(self.ai.decide(frame('M 10 30 0', hero='Monk_Male'))[:2], (0j, -1))

    def test_checkpoint(self):
        self.assertEqual(self.ai.decide(frame('U 0 6 0', alive=0))[1], -1)
        self.assertEqual(self.ai.decide(frame('U 0 6 1', alive=0))[1], 3)


if __name__ == '__main__':
    unittest.main()
