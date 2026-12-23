import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

from campaign_qa import TIMED_OUT, Frame, Pilot, campaign, gear_choice, real_time_left, run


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
        seen = []
        for _ in range(600):  # one minute: close what is open, ask, say yes, and stand still
            seen.append(self.ai.decide(f)[:2])
            f.tick += 100
        self.assertEqual({v for v, _ in seen}, {0j})
        self.assertEqual([b for _, b in seen if b >= 0], [1, 0, 0])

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

    def test_cross_after_door_disappears(self):
        quest = 'Q 72061 42 1 0 0 0 King'
        f = frame(quest, 'A 2 G 0 3 10 0 trDun_Cath_WoodDoor_A')
        self.assertEqual(self.ai.decide(f)[1], 0)
        f = frame(quest, tick=10500)
        self.assertEqual(self.ai.decide(f), (-33+0j, -1, 'cross opened door'))
        f.tick += 4500
        self.assertNotEqual(self.ai.decide(f)[2], 'cross opened door')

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


class TestCutoff(unittest.TestCase):
    def test_both_halves_share_the_real_time(self):
        with TemporaryDirectory() as d:
            folder = Path(d)
            with patch('campaign_qa.time.time', return_value=1000):
                self.assertEqual(real_time_left(folder, 40), 2400)
            with patch('campaign_qa.time.time', return_value=1900):
                self.assertEqual(real_time_left(folder, 40), 1500)

    def test_late_run_is_cancelled(self):
        with TemporaryDirectory() as d:
            (Path(d) / 'started').write_text('0')
            self.assertEqual(run(Path(d), 100, real_minutes=40), TIMED_OUT)
            (Path(d) / 'stop').touch()
            self.assertEqual(run(Path(d), 100, real_minutes=40), 1)


class TestActOne(unittest.TestCase):
    def setUp(self):
        from campaign_act1 import Chapter
        self.ai = Pilot()
        self.ai.chapter = Chapter()

    def test_beacon_exit_only_after_collection(self):
        zone = 'W 0 trdun_Cave_Nephalem_01'
        exit = 'A 1 G 0 20 10 4 g_Portal_Square_Orange'
        before = frame(zone, exit, 'Q 72738 12 1 0 1 0')
        self.assertNotEqual(self.ai.decide(before)[1], 0)
        after = frame(zone, exit, 'Q 72738 14 1 0 0 0')
        self.assertEqual(self.ai.decide(after)[1], 0)

    def test_ignore_inn_when_seeking_cain(self):
        f = frame('W 0 trOUT_Town', 'Q 73236 69 1 0 0 0',
                  'A 1 G 0 2993 2782 0 g_Portal_Rectangle_Orange_IconDoor')
        f.pos = 2993+2783j
        self.assertEqual(self.ai.decide(f)[2], 'approach marker')

    def test_town_sale_does_not_take_portal(self):
        self.ai.junk = 3
        f = frame('W 0 trOUT_Town', 'I 40 60')
        f.pos = 2950+2790j
        self.assertEqual(self.ai.decide(f)[2], 'approach merchant')
        self.assertIsNone(self.ai.return_entry)

    def test_armor_tradeoffs(self):
        from campaign_hud import upgrade_score
        self.assertGreater(upgrade_score((1, 2, -1)), 0)
        self.assertEqual(upgrade_score((3, -3, -1)), 0)
        self.assertEqual(upgrade_score((-1, 2, 1)), 0)

    def test_inventory_marks_with_stick_click(self):
        from campaign_armor import Triage
        review = Triage(0)
        review.queue = [('check','legs',(403,514)),(1,'close inventory',750)]
        f = frame()
        with patch('campaign_armor.capture',return_value=[2]):
            review.advance(self.ai, f)
        self.assertEqual([b for b,_,_ in review.queue], [0,15,15,5,1,1])

    def test_secondary_moves_from_slam_to_rend(self):
        from campaign_armor import Training
        review = Training(0)
        review.queue = [('check','Rend',((),1))]
        with patch('campaign_armor.capture',return_value=2):
            review.advance(self.ai, frame())
        self.assertEqual([b for b,_,_ in review.queue],[0,12,0,0,1,1])

    def test_highlands_switchbacks(self):
        f = frame('Q 72546 10 1 0 0 0', 'W 0 trOUT_Town')
        f.pos = 1810+4070j
        f.z = 29
        self.ai.chapter.plan(self.ai, f)
        self.assertEqual(f.marker,1800+3910j)
        f.z = 40
        self.ai.chapter.plan(self.ai, f)
        self.assertEqual(f.marker,1740+4140j)

    def test_halls_avoid_entry(self):
        f = frame('Q 72801 21 1 0 0 0','W 0 trDun_Leoric_Level01',
                  'A 1 G 0 12 10 0 g_Portal_Arch_Orange',
                  'A 2 G 0 68 10 0 g_Portal_Arch_Orange')
        self.assertEqual(self.ai.decide(f)[0], 58+0j)

    def test_probe_follows_connected_corridor(self):
        f = frame()
        for x in (10, 30, 50):
            f.pos = complex(x, 10)
            self.ai.record(f)
        self.ai.chapter.probe(self.ai, f, 10+42j)
        self.assertEqual(self.ai.retrace, [30+10j, 10+10j, 10+42j])

    def test_probe_skips_visited_and_disconnected_rooms(self):
        f = frame()
        for target in (f.pos+10, f.pos+90):
            self.ai.chapter.probe(self.ai, f, target)
            self.assertFalse(self.ai.retrace)

    def test_jail_door_before_highlands_portal(self):
        f = frame('Q 72801 65 1 0 0 0','W 0 trDun_Leoric_Level02',
                  'A 1 G 0 15 10 0 a1dun_Leor_Jail_Door_A',
                  'A 2 G 0 44 10 0 g_Portal_ArchTall_Orange')
        self.ai.entry = 300+200j
        self.assertEqual(self.ai.chapter.priority(self.ai, f, f.actors[0], 5), -125)
        self.assertLess(self.ai.chapter.priority(self.ai, f, f.actors[0], 5),
                        self.ai.chapter.priority(self.ai, f, f.actors[1], 34))

    def test_remember_prisoner_until_counter_changes(self):
        zone = 'W 0 trDun_Jail_Level01'
        f = frame(zone,'Q 72801 17 1 4 0 0','A 1 G 1 323 400.5 0 Ghost_Jail_Prisoner')
        f.pos = 354+361j
        self.ai.chapter.plan(self.ai, f)
        self.assertTrue(self.ai.chapter.cell_detour)
        self.assertNotEqual(f.marker, f.actors[0].pos)
        after = frame(zone,'Q 72801 17 1 5 0 0')
        after.pos = 323+396j
        self.ai.chapter.plan(self.ai, after)
        self.assertFalse(self.ai.chapter.cells)

    def test_goes_the_planned_way_to_the_corner_cell(self):
        # Steering for it by hand turned the hero round, step by step, where the way on is another one.
        for x in (312, 314):
            f = frame('W 0 trDun_Jail_Level01', 'Q 72801 17 1 3 0 0', 'N 3 1 137 321.2 401.2 0',
                      'A 1 G 1 322.5 401 0 Ghost_Jail_Prisoner', 'L 1 137')
            f.pos = x+361j
            self.ai.chapter.plan(self.ai, f)
            self.assertFalse(self.ai.chapter.cell_detour)
            self.assertIsNone(f.marker)

    def test_caravan_confirmation_requires_final_step_and_proximity(self):
        for step, x, expected in ((1, 12, 1), (8, 40, 1), (8, 12, 0)):
            f = frame('W 0 trOUT_Town', 'U 1 6 0', f'Q 136656 {step} 1 0 0 0',
                      f'A 1 N 1 {x} 10 0 Hub_CaravanLeader', tick=step*1000+x)
            self.assertEqual(self.ai.decide(f)[1], expected)

    def test_butcher_well_approach_avoids_running_into_boss(self):
        f = frame('W 0 trDun_ButchersLair_02', 'Q 72801 7 1 0 0 0',
                  'A 1 E 0 160 85 0 Butcher', hp=43)
        f.pos = 170+85j
        direction, _, reason = self.ai.chapter.plan(self.ai, f)
        self.assertEqual(reason, 'approach healing well')
        self.assertEqual(direction.real, 0)
        self.assertLess(direction.imag, 0)

    def test_boss_gear_scrolled_selection(self):
        from campaign_armor import BossGear
        for row, expected in ((None,[1]), (2,[13,0]), (3,[0])):
            review = BossGear(0)
            review.queue = [('read','more',None)]
            with patch('campaign_armor.capture', return_value=row):
                review.advance(self.ai, frame())
            self.assertEqual([b for b,_,_ in review.queue], expected)

    def test_repair_all_only_on_repair_tab(self):
        from campaign_armor import BossGear
        for confirmed in (True, False):
            review = BossGear(0)
            review.queue = [('read','repair',None), (1,'exit',500)]
            with patch('campaign_armor.capture', return_value=confirmed):
                review.advance(self.ai, frame())
            self.assertEqual(review.queue[0][0], 2 if confirmed else 1)

    def test_act_change_requires_boss_record(self):
        with TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder/'observe').write_text('11 2 10 10 0 100 100 12 1 Barbarian_Male\nW 100 town')
            self.assertEqual(run(folder, 1, True), 1)
            (folder/'butcher').write_text('1 2 3 4')
            self.assertEqual(run(folder, 1, True), 1)
            (folder/'butcher').write_text('26021 2 4 4')
            self.assertEqual(run(folder, 1, True), 0)

    def test_all_five_acts_in_order_until_one_fails(self):
        acts = ['act_one', 'act_two', 'act_three', 'act_four', 'act_five']
        for bad, code in ((None, 0), ('act_three', 3)):
            seen = []

            def play(folder, seconds, real_minutes, **stage):
                seen.extend(stage)
                return 3 if bad in stage else 0
            self.assertEqual(campaign(None, 100, 5, play), code)
            self.assertEqual(seen, acts[:3] if bad else acts)
        seen = []
        campaign(None, 100, 5, play, first=2)  # and from a later act
        self.assertEqual(seen, acts[1:3])


if __name__ == '__main__':
    unittest.main()
