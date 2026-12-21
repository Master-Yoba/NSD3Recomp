import unittest

from campaign_act2 import Desert
import campaign_act4  # noqa: F401  the town of Act IV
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

    def test_leaves_the_act_four_town_by_the_portal_back(self):
        rows = ('V A4_Dun_Keep_Hub', 'Q 113910 38 1 0 0 0 Heaven_RestorationOfHope', 'T 113910 6 0 0 a4dun_Garden_of_Hope_01',
                'A 7 G 0 379.46 411.6 0 hearthPortal', 'A 8 G 0 402.5 414.3 0 Waypoint')
        for at, reason in ((340, 440), 'return to portal'), ((380, 412), 'take return portal'):
            f = frame(*rows, at=at, zone='a4dun_heaven_hub_keep')
            f.act = 300
            self.assertEqual(Desert().decide(f)[2], reason)

    def test_leaves_the_act_four_town_by_the_waypoint_after_a_reload(self):
        rows = ('V A4_Dun_Keep_Hub', 'Y A4_dun_Garden_of_Hope_01', 'Q 113910 13 1 0 0 0 Heaven_RestorationOfHope',
                'T 113910 3 0 0 a4dunSpire_Interactives_Hope_Bound', 'A 8 G 0 402.5 414.3 0 Waypoint')
        for at, reason in ((395, 414), 'approach Waypoint'), ((401, 414), 'use Waypoint'):
            f = frame(*rows, at=at, zone='a4dun_heaven_hub_keep')
            f.act = 300
            self.assertEqual(Desert().decide(f)[2], reason)

    def test_takes_the_portal_to_the_library_where_auriel_is_bound(self):
        rows = ('V A4_dun_Garden_of_Hope_01', 'Y A4_dun_Garden_of_Hope_01', 'Q 113910 13 1 0 0 0 Heaven_RestorationOfHope',
                'T 113910 3 0 0 a4dunSpire_Interactives_Hope_Bound', 'D 5 a4Dun_LibraryOfFate A4_dun_LibraryOfFate',
                'A 5 G 0 994 261 0 Boss_Portal_Despair')
        f = frame(*rows, at=(990, 265), zone='a4dun_Garden_of_Hope_01')
        f.act = 300
        self.assertEqual(Desert().decide(f)[2], 'use door Boss_Portal_Despair')

    def test_steps_into_the_hell_rift_to_close_it(self):
        rows = ('V A4_dun_Garden_of_Hope_01', 'Y A4_dun_Garden_of_Hope_01', 'Q 113910 44 1 0 0 0 Heaven_RestorationOfHope',
                'T 113910 13 0 0 HellPortalClosed', 'D 5 a4dun_Hell_Portal_01 A4_dun_Hell_Portal_01',
                'A 5 G 0 292 1150 0 a4_Heaven_Gardens_HellPortal')
        f = frame(*rows, at=(300, 1155), zone='a4dun_Garden_of_Hope_01')
        f.act = 300
        self.assertEqual(Desert().decide(f)[2], 'use door a4_Heaven_Gardens_HellPortal')

    def test_goes_on_into_spire_level_two_after_izual(self):
        rows = ('V a4dun_spire_exterior', 'Y a4dun_spire_exterior', 'Q 114901 7 1 0 0 0 Heaven_CorruptedArch',
                'T 114901 13 0 0 ImperiusEventFinished', 'D 5 a4dun_Spire_Level_02 A4_dun_Spire_02',
                'D 6 a4dun_Spire_Level_01 A4_dun_Spire_01', 'A 5 G 0 61 585 0 g_Portal_Spire', 'A 6 G 0 585 59 0 a4dun_spire_Elevator_Portal')
        f = frame(*rows, at=(66, 588), zone='a4dun_spire_exterior')
        f.act = 300
        self.assertEqual(Desert().decide(f)[2], 'use door g_Portal_Spire')

    def test_climbs_the_spire_again_after_a_reload(self):
        rows = ('V A4_dun_Garden3_SpireEntrance', 'Y a4dun_spire_exterior', 'Y A4_dun_Garden3_SpireEntrance',
                'Q 114901 7 1 0 0 0 Heaven_CorruptedArch', 'T 114901 13 0 0 ImperiusEventFinished',
                'D 5 a4dun_Spire_Level_00 A4_dun_Spire_00', 'D 6 a4dun_Garden_of_Hope_Random A4_dun_Garden_of_Hope_02',
                'A 5 G 0 365 368 0 g_Portal_Spire', 'A 6 G 0 300 300 0 g_Portal_Garden')
        f = frame(*rows, at=(368, 370), zone='a4dun_Garden3_SpireEntrance', sweeps=5)
        f.act = 300
        self.assertEqual(Desert().decide(f)[2], 'use door g_Portal_Spire')

    def test_walks_past_the_gardens_growths_but_breaks_the_rift_one(self):
        rows = ('V A4_dun_Garden_of_Hope_01', 'Y A4_dun_Garden_of_Hope_01', 'Q 113910 42 1 0 0 0 Heaven_RestorationOfHope',
                'T 113910 13 0 0 HellPortalActivated')
        for name, reason in (('a4dun_Garden_Corruption_Monster', None), ('a4dun_Garden_Corruption_HellRift_Monster', 'fight ')):
            f = frame(*rows, f'A 5 E 0 628 867 0 {name}', 'L 5 25', at=(631, 887), zone='a4dun_Garden_of_Hope_01')
            f.act = 300
            got = Desert().decide(f)[2]
            if reason:
                self.assertEqual(got, reason + name)
            else:
                self.assertNotIn(name, got)

    def test_goes_for_the_rift_guard_not_its_pillar(self):
        rows = ('V A4_dun_Hell_Portal_01', 'Q 113910 44 1 0 0 0 Heaven_RestorationOfHope', 'T 113910 13 0 0 HellPortalClosed',
                'A 5 E 0 669 822 0 a4dun_Garden_Hellportal_Pillar', 'L 5 28', 'A 6 E 0 640 870 0 MalletDemon_A_Unique_01', 'L 6 40')
        f = frame(*rows, at=(680, 845), zone='a4dun_Hell_Portal_01', sweeps=3)
        f.act = 300
        self.assertIn('MalletDemon_A_Unique_01', Desert().decide(f)[2])

    def test_goes_back_to_the_pillar_when_the_rift_guard_is_out_of_sight(self):
        rows = ('V A4_dun_Hell_Portal_01', 'Q 113910 44 1 0 0 0 Heaven_RestorationOfHope', 'T 113910 13 0 0 HellPortalClosed')
        pilot = Desert()
        f = frame(*rows, 'A 5 E 0 696 733 0 a4dun_Garden_Hellportal_Pillar', 'L 5 28', at=(720, 760), zone='a4dun_Hell_Portal_01', sweeps=3)
        f.act = 300
        pilot.decide(f)
        f = frame(*rows, at=(1020, 700), zone='a4dun_Hell_Portal_01', sweeps=3, tick=3000)
        f.act = 300
        pilot.decide(f)
        self.assertEqual(f.marker, 696+733j)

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
