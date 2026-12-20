import unittest

from campaign_act2 import Desert
from campaign_qa import Frame


def frame(*rows, at=(10, 10), zone='caOUT_Town', tick=100, sweeps=0):
    x, y = at
    return Frame('\n'.join([f'{tick} 7 {x} {y} 0 100 100 20 1 Barbarian', f'N 0 1 5.0 0 0 {sweeps}', f'W 100 {zone}', *rows]))


class DesertTests(unittest.TestCase):
    def test_portal_to_the_place_the_step_names(self):
        rows = ('V A2_caOut_Oasis', 'Q 78266 4 1 0 0 0 ZoltunKulleHead', 'T 78266 6 0 0 a2dun_Zolt_Head_Random01',
                'D 5 a2dun_Zolt_Head_Random01 A2_dun_Zolt_Head', 'D 6 elsewhere A2_elsewhere',
                'A 6 G 0 25 10 0 g_Portal_Circle_Blue', 'A 5 G 0 50 10 0 g_portal_Ladder_Blue')
        self.assertEqual(Desert().decide(frame(*rows))[2], 'approach g_Portal_Ladder_Blue')
        reason = Desert().decide(frame(*rows, at=(42, 10)))[2]
        self.assertEqual(reason, 'use door g_Portal_Ladder_Blue')

    def test_meets_adria_before_the_palace_gate(self):
        quest = ('V A2_caOut_CT_RefugeeCamp_Gates', 'Q 57339 10 1 0 0 0 Belial', 'T 57339 6 0 0 a2dun_Cald_Uprising')
        pilot = Desert()
        f = frame(*quest, at=(3561, 1420))
        pilot.decide(f)
        self.assertEqual(f.marker, 3558+1612j)
        pilot.decide(frame(*quest, at=(3558, 1610), tick=2000))
        f = frame(*quest, at=(3561, 1420), tick=4000)
        pilot.decide(f)
        self.assertLess(f.marker.imag, 1420)

    def test_opens_a_shut_door_on_the_way_to_the_portal(self):
        rows = ('V a2dun_Aqd_Oasis_Level00', 'Q 57335 60 1 0 0 0 ZoltunKulleBlood', 'T 57335 13 0 0 KillThief',
                'D 5 a2dun_Aqd_Oasis_Level01 a2dun_Aqd_Oasis_Level01', 'A 5 G 0 170 138 0 g_Portal_Square_Blue',
                'A 6 G 0 168 256 0 caOut_Oasis_aqd_door_Jeweler', 'L 6 6')
        result = Desert().decide(frame(*rows, at=(168, 262), zone='a2dun_Aqd_Oasis_Level00'))
        self.assertIn('caOut_Oasis_aqd_door_Jeweler', result[2])

    def test_passes_a_landmark_something_stands_on(self):
        quest = ('V A2_caOUT_StingingWinds_FallenCamp01', 'Q 93396 58 1 0 0 0 KhamsinGate', 'T 93396 7 0 0 Khamsin')
        pilot = Desert()
        f = frame(*quest, at=(1909, 825))
        pilot.decide(f)
        self.assertEqual(f.marker, 1786+620j)
        f = Frame('\n'.join(['2000 7 1771 615 0 100 100 20 1 Barbarian', 'N 3 1 0.0 0 0 0', 'W 100 caOUT_Town', *quest]))
        pilot.decide(f)
        self.assertEqual(f.marker, 1463+350j)

    def test_leaves_a_cave_the_step_has_no_use_for(self):
        rows = ('Q 57335 24 1 0 0 0 ZoltunKulleBlood', 'T 57335 1 0 0 -', 'T 57335 1 0 0 -')
        wrong = frame('V A2_trDun_Boneyard_Spider_Cave_01', *rows, zone='a2trDun_Boneyard_Spider_Cave_01')
        self.assertEqual(Desert().decide(wrong)[2], 'town portal')
        right = frame('V A2_dun_Cave_BloodVial_01', *rows, zone='a2Dun_Cave_BloodVial_01')
        self.assertNotEqual(Desert().decide(right)[2], 'town portal')

    def test_opens_the_cage_that_keeps_the_enemies_away(self):
        rows = ('V A2_caOUT_StingingWinds_PreAlcarnus', 'Q 74128 54 1 0 0 0 Alcarnus',
                'T 74128 6 0 0 caOut_Cellar_Alcarnus_Main', 'A 5 G 1 1270 1290 0 caOut_Cage', 'L 5 12',
                'A 6 E 0 1262 1290 0 TriuneCultist_D')
        self.assertEqual(Desert().decide(frame(*rows, at=(1283, 1291)))[2], 'use machine caOut_Cage')

    def test_strikes_a_ballista_from_the_edge_of_its_base(self):
        rows = ('V A3_Battlefield_B', 'Q 101756 1 1 2 1 0 DestroyBallistas', 'T 101756 2 2 0 A3_Battlefield_Demonic_Ballista',
                'A 5 E 0 3294.93 411.19 0 A3_Battlefield_Demonic_Ballista', 'L 5 14.2')
        def at(x, y, *more):
            f = frame(*rows, *more, at=(x, y), zone='A3_Battlefields_02')
            f.act = 200
            return Desert().decide(f)
        result = at(3315.7, 406.2)
        self.assertEqual(result[1:3], (0, 'fight A3_Battlefield_Demonic_Ballista'))
        self.assertIn('approach', at(3340, 411)[2])
        self.assertIn('creepMob', at(3315.7, 406.2, 'A 6 E 0 3318 408 0 creepMob_A', 'L 6 3')[2])

    def test_strikes_the_siegebreaker_that_pins_us_in_a_corner(self):
        rows = ('V A3_Battlefield_C', 'Q 101750 10 1 0 0 0 KillSiegebreaker', 'T 101750 13 0 0 SiegebreakerDead',
                'A 5 E 0 533.02 348.81 0 SiegebreakerDemon')
        for more in (), ('L 5 14.2',):
            f = frame(*rows, *more, at=(540.1, 339), zone='A3_Battlefields_03')
            f.act = 200
            self.assertEqual(Desert().decide(f)[1:3], (0, 'fight SiegebreakerDemon'))

    def test_smashes_a_wide_barricade_once_it_stops_us(self):
        rows = ('V A2_caOUT_StingingWinds_PreAlcarnus', 'Q 74128 54 1 0 0 0 Alcarnus',
                'T 74128 6 0 0 caOut_Cellar_Alcarnus_Main', 'A 5 E 0 1018 1528 0 caOut_StingingWinds_Barricade_A')
        pilot = Desert()
        self.assertNotIn('Barricade', pilot.decide(frame(*rows, at=(1031, 1534)))[2])
        self.assertIn('fight caOut', pilot.decide(frame(*rows, at=(1031, 1534), tick=1000))[2])

    def test_goes_home_when_the_city_gate_is_across_the_desert(self):
        rows = ('V A2_caOut_Oasis', 'Q 57339 10 1 0 0 0 Belial', 'T 57339 6 0 0 a2dun_Cald_Uprising')
        self.assertEqual(Desert().decide(frame(*rows, at=(3500, 4000)))[2], 'town portal')

    def test_a_door_that_moved_is_crossed_off(self):
        quest = ('Q 80322 91 1 0 0 0 CanyonBridge', 'T 80322 12 0 0 CellarEast')
        pilot = Desert()
        f = frame(*quest, at=(2340, 1700))
        pilot.decide(f)
        self.assertEqual(f.marker, 2357+1715j)
        f = frame(*quest, at=(2357, 1714), tick=2000)
        pilot.decide(f)
        self.assertNotEqual(f.marker, 2357+1715j)

    def test_hits_belial_from_the_edge(self):
        rows = ('Q 57339 29 1 0 0 0 Belial', 'T 57339 13 0 0 BelialDead', 'A 9 E 0 772 785 0 Belial')
        result = Desert().decide(frame(*rows, at=(790, 790), zone='A2_Belial_Room_01'))
        self.assertEqual(result[2], 'fight Belial')


if __name__ == '__main__':
    unittest.main()
