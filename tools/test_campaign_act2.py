import unittest

from campaign_act2 import Desert
import campaign_act4  # noqa: F401  the town of Act IV
import campaign_act5  # noqa: F401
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

    def test_takes_the_portal_to_gideons_court_for_the_death_orbs(self):
        rows = ('V X1_WESTM_ZONE_01_A', 'Y X1_WESTM_ZONE_01', 'Q 284683 62 1 0 0 0 X1_WestmHub_Survivor_Rescue',
                'T 284683 7 0 0 Event_DeathOrbB_Proximity_Start', 'D 5 X1_WestM_DeathOrb_GideonsCourt X1_WestM_DeathOrb_GideonsCourt',
                'D 6 X1_Westm_Cellar_Ruffians X1_Westm_Cellar_Ruffians',
                'A 5 G 0 1089 660 0 g_Portal_ArchTall_Blue', 'A 6 G 0 1060 650 0 g_Portal_RandomWestm')
        f = frame(*rows, at=(1085, 655), zone='X1_WESTM_ZONE_01')
        f.act = 400
        self.assertEqual(Desert().decide(f)[2], 'use door g_Portal_ArchTall_Blue')

    def test_goes_from_the_town_to_the_streets_for_the_death_orbs(self):
        rows = ('V x1_Westm_Hub', 'Y x1_Westm_Hub', 'Q 284683 62 1 0 0 0 X1_WestmHub_Survivor_Rescue',
                'T 284683 7 0 0 Event_DeathOrbB_Proximity_Start', 'D 5 X1_WESTM_ZONE_01 X1_WESTM_ZONE_01',
                'D 6 X1_Westmarch_Cath_Int X1_Westmarch_Cath_Int', 'D 7 X1_WestmHub_ScoundrelEvent X1_WestmHub_ScoundrelEvent',
                'A 5 G 0 558 632 0 g_Portal_ArchTall_Orange', 'A 6 G 0 500 700 0 g_Portal_Cathedral',
                'A 7 G 0 520 760 0 x1_WestmHub_ScoundrelEventPortal')
        f = frame(*rows, at=(516, 764), zone='X1_Westmarch_Hub')
        f.act = 400
        self.assertIn('g_Portal_ArchTall_Orange', Desert().decide(f)[2])

    def test_goes_on_from_the_graveyard_to_kerwins_row_for_the_next_orb(self):
        rows = ('V X1_Westm_Graveyard_DeathOrb', 'Y X1_Westm_Graveyard_DeathOrb', 'Q 284683 55 1 0 0 0 X1_WestmHub_Survivor_Rescue',
                'T 284683 7 0 0 Event_DeathOrbC_Proximity_Start',
                'D 5 X1_WestM_DeathOrb_GideonsCourt X1_WestM_DeathOrb_GideonsCourt', 'D 6 X1_WestM_DeathOrb_KerwinsRow X1_WestM_DeathOrb_KerwinsRow',
                'A 5 G 0 512 680 0 g_Portal_ArchTall_Blue', 'A 6 G 0 1140 210 0 g_Portal_ArchTall_Blue')
        f = frame(*rows, at=(1100, 300), zone='x1_westm_Graveyard_DeathOrb')
        f.act = 400
        self.assertEqual(Desert().decide(f)[4], 1140+210j)

    def test_goes_back_to_kerwins_row_for_the_last_orb(self):
        rows = ('V X1_Westm_Graveyard_DeathOrb', 'Y X1_Westm_Graveyard_DeathOrb', 'Q 284683 34 1 0 0 0 X1_WestmHub_Survivor_Rescue',
                'T 284683 13 0 0 Quest_DeathOrb_C_LastOrbKilled',
                'D 5 X1_WestM_DeathOrb_GideonsCourt X1_WestM_DeathOrb_GideonsCourt', 'D 6 X1_WestM_DeathOrb_KerwinsRow X1_WestM_DeathOrb_KerwinsRow',
                'A 5 G 0 1352 800 0 g_Portal_ArchTall_Blue', 'A 6 G 0 681 406 0 g_Portal_ArchTall_Blue')
        f = frame(*rows, at=(590, 579), zone='x1_westm_Graveyard_DeathOrb')
        f.act = 400
        self.assertEqual(Desert().decide(f)[4], 681+406j)

    def test_opens_the_westmarch_gate_in_front_of_the_court_portal(self):
        rows = ('V X1_WESTM_ZONE_01', 'Y X1_WESTM_ZONE_01', 'Q 284683 55 1 0 0 0 X1_WestmHub_Survivor_Rescue',
                'T 284683 7 0 0 Event_DeathOrbC_Proximity_Start', 'D 5 X1_WestM_DeathOrb_GideonsCourt X1_WestM_DeathOrb_GideonsCourt',
                'A 5 G 0 368.6 1140.1 10.2 g_Portal_ArchTall_Blue', 'L 5 123.6',
                'A 6 G 0 489.2 1140.4 0 X1_Westm_Door_Giant_Lowering_Wolf', 'L 6 152.5')
        f = frame(*rows, at=(494, 1138), zone='X1_WESTM_ZONE_01')
        f.act = 400
        self.assertIn('X1_Westm_Door_Giant_Lowering_Wolf', Desert().decide(f)[2])

    def test_opens_a_giant_gate_down_the_street_while_searching(self):
        rows = ('V X1_WESTM_ZONE_01', 'Y X1_WESTM_ZONE_01', 'Q 284683 55 1 0 0 0 X1_WestmHub_Survivor_Rescue',
                'T 284683 7 0 0 Event_DeathOrbC_Proximity_Start',
                'A 6 G 0 1180 450 0 X1_Westm_Door_Giant_Lowering_Wolf', 'L 6 50')
        f = frame(*rows, at=(1130, 470), zone='X1_WESTM_ZONE_01')
        f.act = 400
        self.assertIn('X1_Westm_Door_Giant_Lowering_Wolf', Desert().decide(f)[2])

    def test_goes_home_by_portal_after_the_last_orb(self):
        rows = ('V X1_Westm_Graveyard_DeathOrb', 'Y x1_Westm_Hub', 'Q 284683 42 1 0 0 0 X1_WestmHub_Survivor_Rescue',
                'T 284683 6 0 0 X1_Westmarch_Hub', 'D 5 X1_WestM_DeathOrb_GideonsCourt X1_WestM_DeathOrb_GideonsCourt',
                'A 5 G 0 800 405 0 g_Portal_ArchTall_Blue')
        f = frame(*rows, at=(240, 382), zone='x1_westm_Graveyard_DeathOrb')
        f.act = 400
        self.assertIn('portal', Desert().decide(f)[2].lower())

    def test_does_not_portal_again_once_home_in_westmarch(self):
        rows = ('V x1_Westm_Hub', 'Y x1_Westm_Hub', 'Q 284683 42 1 0 0 0 X1_WestmHub_Survivor_Rescue',
                'T 284683 6 0 0 X1_Westmarch_Hub', 'A 5 G 0 545 753 0 hearthPortal')
        f = frame(*rows, at=(545, 760), zone='X1_Westmarch_Hub')
        f.act = 400
        self.assertNotIn('portal', Desert().decide(f)[2].lower())

    def test_hits_urzael_from_where_his_size_stops_the_hero(self):
        rows = ('V x1_Urzael_Arena', 'Q 285098 12 1 0 0 0 X1_Westm_KillUrzael', 'T 285098 13 0 0 UrzaelDead',
                'A 5 E 0 402 340 0 x1_Urzael_Boss')
        f = frame(*rows, at=(388, 331), zone='x1_Urzael_Arena')
        f.act = 400
        self.assertEqual(Desert().decide(f)[2], 'fight x1_Urzael_Boss')

    def test_goes_back_from_the_town_to_urzael(self):
        rows = ('V x1_Westm_Hub', 'Y X1_WESTM_ZONE_03', 'Q 285098 12 1 0 0 0 X1_Westm_KillUrzael', 'T 285098 13 0 0 UrzaelDead',
                'D 5 X1_WESTM_ZONE_03 X1_WESTM_ZONE_03', 'A 5 G 0 520 1000 0 g_Portal_ArchTall_Orange',
                'D 6 X1_WESTM_ZONE_01 X1_WESTM_ZONE_01', 'A 6 G 0 558 632 0 g_Portal_ArchTall_Orange')
        f = frame(*rows, at=(542, 723), zone='X1_Westmarch_Hub')
        f.act = 400
        self.assertEqual(Desert().decide(f)[4], 520+1000j)

    def test_sells_to_the_westmarch_innkeeper_not_the_smith(self):
        rows = ('V x1_Westm_Hub', 'Q 285098 12 1 0 0 0 X1_Westm_KillUrzael',
                'A 5 N 0 542 716 0 PT_Blacksmith', 'A 6 N 0 542 777 0 X1_A5_UniqueVendor_InnKeeper')
        f = frame(*rows, at=(545, 745), zone='X1_Westmarch_Hub')
        f.act = 400
        d = Desert()
        d.decide(f)
        d.vendor = 'shop'
        self.assertEqual(d.sell(f)[0], 542+777j - f.pos)

    def test_mends_the_gear_at_the_smith_after_selling(self):
        rows = ('V x1_Westm_Hub', 'Q 285098 12 1 0 0 0 X1_Westm_KillUrzael', 'A 5 N 0 542 716 0 PT_Blacksmith')
        d = Desert()
        presses = []
        d.vendor, d.back, d.sale_at = 'sold', False, 0
        for tick in range(1000, 60000, 6500):
            f = frame(*rows, at=(541, 719), zone='X1_Westmarch_Hub')
            f.act, f.tick = 400, tick
            d.chapter.camp = 'X1_Westmarch_Hub'
            vector, button, reason = d.sell(f)
            if button >= 0:
                presses.append(button)
        # close the shop, then: talk, the anvil, right three tabs to Repair, Repair All, close
        self.assertEqual(presses, [1, 0, 2, 7, 7, 7, 2, 1])
        self.assertIsNone(d.vendor)

    def test_opens_the_anvil_with_its_own_button_not_a_skill(self):
        rows = ('V x1_Westm_Hub', 'Q 285098 12 1 0 0 0 X1_Westm_KillUrzael', 'A 5 N 0 542 716 0 PT_Blacksmith',
                'K 0 3 1 0 Barbarian_Rend', 'K 1 9 1 0 Barbarian_HammerOfTheAncients', 'F 60 6', 'N 0 0 0 0 0 0')
        d = Desert()
        f = frame(*rows, at=(541, 719), zone='X1_Westmarch_Hub')
        f.act, f.tick = 400, 50000
        d.chapter.camp = 'X1_Westmarch_Hub'
        d.vendor, d.back, d.sale_at = 'anvil', False, 0
        self.assertEqual(d.think(f)[1], 2)

    def test_gives_up_the_portal_in_a_boss_arena_and_does_not_retry_there(self):
        rows = ('V x1_Urzael_Arena', 'Q 285098 12 1 0 0 0 X1_Westm_KillUrzael')
        d = Desert()
        d.dead, d.vendor, d.back, d.sale_at = True, 'outbound', True, 0
        for tick in (100000, 120000, 150000):
            f = frame(*rows, at=(470, 394), zone='x1_Urzael_Arena')
            f.act, f.tick = 400, tick
            d.chapter.camp, d.now = 'X1_Westmarch_Hub', tick
            reason = d.sell(f)[2]
        self.assertEqual((reason, d.vendor), ('no portal here', None))
        f = frame(*rows, at=(470, 394), zone='x1_Urzael_Arena')
        f.act, f.tick = 400, 160000
        d.decide(f)
        self.assertIsNone(d.vendor)
        f = frame(*rows, at=(470, 394), zone='x1_Urzael_Arena')
        f.act, f.tick = 400, 400000
        d.decide(f)
        self.assertEqual(d.vendor, 'outbound')  # a fight may have broken the cast off: later, try again

    def test_stands_still_while_a_legendary_is_identified(self):
        rows = ('V X1_WESTM_ZONE_03', 'Q 285098 12 1 0 0 0 X1_Westm_KillUrzael',
                'B 77 6 1 1 0 0.000 0.000 0.000 Belt_norm_unique_01', 'N 3 3 40 0 0 0')
        d = Desert()
        for tick in (10000, 11000):
            f = frame(*rows, at=(595, 318), zone='X1_WESTM_ZONE_03')
            f.act, f.tick = 400, tick
            result = d.think(f)
        self.assertEqual(result[:3], (0j, -1, 'identify'))

    def test_talks_to_malthael_from_where_his_size_stops_the_hero(self):
        rows = ('V x1_Urzael_Arena', 'Q 285098 14 1 0 0 0 X1_Westm_KillUrzael', 'T 285098 0 0 0 X1_WestmarchBoss_Malthael',
                'C 2223374524 1 0', 'A 2223374524 N 1 331.84 348.13 0.00 x1_Malthael_NPC')
        f = frame(*rows, at=(338, 356), zone='x1_Urzael_Arena')
        f.act, f.tick = 400, 50000
        self.assertEqual(Desert().decide(f)[2], 'use x1_Malthael_NPC')

    def test_goes_back_into_urzaels_arena_to_talk_to_malthael(self):
        rows = ('V X1_WESTM_ZONE_03', 'Y X1_WESTM_ZONE_03', 'Q 285098 14 1 0 0 0 X1_Westm_KillUrzael',
                'T 285098 0 0 0 X1_WestmarchBoss_Malthael',
                'D 7 x1_Urzael_Arena x1_Urzael_Arena', 'A 7 G 0 593 312 0 x1_Urzael_BossPortal',
                'D 8 X1_WestM_Alley_Rats X1_WestM_Alley_Rats', 'A 8 G 0 500 700 0 g_Portal_ArchTall_Orange')
        f = frame(*rows, at=(520, 650), zone='X1_WESTM_ZONE_03')
        f.act = 400
        self.assertEqual(Desert().decide(f)[4], 593+312j)

    def test_goes_on_down_the_catacombs_not_back_up_the_ladder(self):
        rows = ('V x1_Catacombs_Level01', 'Y x1_Bog_01_Part2', 'Y x1_Bog_01', 'Q 257120 108 1 0 0 0 x1_Adria', 'T 257120 6 0 0 x1_Catacombs_Level02',
                'D 9 x1_Bog_01 x1_Bog_01_Part2', 'A 9 G 0 610 378 0 g_Portal_Ladder_VeryShort_Blue')
        f = frame(*rows, at=(610, 387), zone='x1_Catacombs_Level01')
        f.act = 400
        self.assertNotIn('Ladder', Desert().decide(f)[2])

    def test_leaves_an_enemy_it_cannot_hurt_and_goes_on(self):
        rows = ('V x1_Catacombs_Level01', 'Q 257120 108 1 0 0 0 x1_Adria', 'T 257120 6 0 0 x1_Catacombs_Level02',
                'A 460587056 E 0 346.20 869.33 0.17 x1_Monstrosity_ScorpionBug_A', 'L 460587056 16.3')  # behind a wall
        d = Desert()
        for i, tick in enumerate(range(1000, 90000, 2000)):
            f = frame(*rows, at=(346 + 8 * (i % 2), 878), zone='x1_Catacombs_Level01')  # in, swing, step back
            f.act, f.tick, f.z = 400, tick, .17
            reason = d.think(f)[2]
        self.assertNotIn('ScorpionBug', reason)

    def test_keeps_at_a_boss_however_long_it_takes(self):
        rows = ('V x1_Urzael_Arena', 'Q 285098 12 1 0 0 0 X1_Westm_KillUrzael', 'A 9 E 0 340 350 0 x1_Urzael_Boss', 'N 3 3 40 0 0 0')
        d = Desert()
        for i, tick in enumerate(range(1000, 90000, 2000)):
            f = frame(*rows, at=(346 + 2 * (i % 2), 356), zone='x1_Urzael_Arena')
            f.act, f.tick = 400, tick
            reason = d.think(f)[2]
        self.assertIn('Urzael', reason)

    def test_goes_home_to_tyrael_after_adria(self):
        rows = ('V x1_Adria_Boss_Arena_02', 'Y x1_Westm_Hub', 'Q 257120 115 1 0 0 0 x1_Adria',
                'T 257120 0 0 0 X1_WestmHub_TyraelAfterBossDeath')
        f = frame(*rows, at=(299, 299), zone='x1_Adria_Boss_Arena_02')
        f.act = 400
        self.assertIn('portal', Desert().decide(f)[2].lower())

    def test_goes_back_down_to_lorath_in_adrias_arena(self):
        rows = ('V x1_Bog_01', 'Y x1_Catacombs_Level02', 'Q 257120 78 1 0 0 0 x1_Adria', 'T 257120 0 0 0 x1_Catacombs_AdriaDead',
                'D 5 x1_Catacombs_Level01 x1_Catacombs_Level01', 'A 5 G 0 1373 899 0 x1_Bog_CatacombsPortal_Correct',
                'D 6 x1_Catacombs_FakeEntrance_04 x1_Catacombs_FakeEntrance_04', 'A 6 G 0 700 500 0 x1_Bog_CatacombsPortal_Fake')
        f = frame(*rows, at=(646, 495), zone='x1_Bog_01')
        f.act = 400
        self.assertEqual(Desert().decide(f)[4], 1373+899j)

    def test_goes_out_to_the_battlefields_for_the_siege_runes(self):
        rows = ('V X1_PandExt_RamOverlookAtGate', 'Y X1_PandExt_RamOverlookAtGate', 'Q 273790 43 1 0 0 0 X1_PandExt_ExteriorFull',
                'T 273790 13 0 0 PowerStoneCollected',
                'D 5 X1_Pand_Ext_2_Battlefields X1_Pand_Ext_2_Battlefields', 'A 5 G 0 452 56 0 x1_Heaven_PandemoniumPortal',
                'D 6 x1_Heaven_Pandemonium_Portal x1_Heaven_Pandemonium_Portal', 'A 6 G 0 470 160 0 g_Portal_TownPortal_Gold')
        f = frame(*rows, at=(432, 138), zone='X1_Pand_Ext_GateOverlook')
        f.act = 400
        self.assertEqual(Desert().decide(f)[4], 452+56j)

    def test_takes_the_pandemonium_portal_from_westmarch(self):
        rows = ('V x1_Westm_Hub', 'Y x1_Westm_Hub', 'Q 273790 35 1 0 0 0 X1_PandExt_ExteriorFull', 'T 273790 6 0 0 X1_Pand_Ext_GateOverlook',
                'D 5 x1_Heaven_Pandemonium_Portal x1_Heaven_Pandemonium_Portal', 'A 5 G 0 374 755 0 x1_Heaven_PandemoniumPortal',
                'D 6 x1_Bog_AdriaRitual x1_Bog_AdriaRitual', 'A 6 G 0 436 906 0 g_Portal_ArchTall_Orange')
        f = frame(*rows, at=(430, 869), zone='X1_Westmarch_Hub')
        f.act = 400
        self.assertEqual(Desert().decide(f)[4], 374+755j)

    def test_looks_for_the_ram_out_on_the_battlefields(self):
        rows = ('V X1_Pand_Ext_2_Battlefields', 'Y X1_PandExt_RamOverlookAtGate', 'Q 273790 45 1 0 0 0 X1_PandExt_ExteriorFull',
                'T 273790 7 0 0 Trigger - Start PreRam Fight',
                'D 5 X1_Pand_Ext_GateOverlook X1_PandExt_RamOverlookAtGate', 'A 5 G 0 239 367 0 x1_Heaven_PandemoniumPortal',
                'D 6 X1_Pand_Ext_Cellar_B X1_Pand_Ext_Cellar_B', 'A 6 G 0 300 380 0 g_Portal_ArchTall_Blue')
        f = frame(*rows, at=(290, 390), zone='X1_Pand_Ext_2_Battlefields')
        f.act = 400
        self.assertNotIn('PandemoniumPortal', Desert().decide(f)[2])  # the ram is out here, whatever the map says
        rows = ('V X1_Pand_Ext_2_Battlefields', 'Y X1_PandExt_RamOverlookAtGate', 'Q 273790 45 1 0 0 0 X1_PandExt_ExteriorFull',
                'T 273790 7 0 0 Trigger - Start PreRam Fight',
                'D 7 X1_Pand_Ext_BatteringRam_Entrance_A X1_Pand_Ext_BatteringRam_Entrance_A', 'A 7 G 0 158 780 0 x1_Heaven_PandemoniumPortal',
                'D 6 X1_Pand_Ext_Cellar_A X1_Pand_Ext_Cellar_A', 'A 6 G 0 200 760 0 g_Portal_ArchTall_Blue')
        f = frame(*rows, at=(190, 770), zone='X1_Pand_Ext_2_Battlefields')
        f.act = 400
        self.assertEqual(Desert().decide(f)[4], 158+780j)
        rows = ('V X1_PandExt_RamOverlookAtGate', 'Y X1_PandExt_RamOverlookAtGate', 'Q 273790 45 1 0 0 0 X1_PandExt_ExteriorFull',
                'T 273790 7 0 0 Trigger - Start PreRam Fight',
                'D 5 X1_Pand_Ext_2_Battlefields X1_Pand_Ext_2_Battlefields', 'A 5 G 0 452 56 0 x1_Heaven_PandemoniumPortal')
        f = frame(*rows, at=(432, 138), zone='X1_Pand_Ext_GateOverlook')
        f.act = 400
        self.assertEqual(Desert().decide(f)[4], 452+56j)
        rows = ('V x1_Westm_Hub', 'Y X1_PandExt_RamOverlookAtGate', 'Q 273790 45 1 0 0 0 X1_PandExt_ExteriorFull',
                'T 273790 7 0 0 Trigger - Start PreRam Fight',
                'D 5 x1_Heaven_Pandemonium_Portal x1_Heaven_Pandemonium_Portal', 'A 5 G 0 374 755 0 x1_Heaven_PandemoniumPortal',
                'D 6 x1_Bog_AdriaRitual x1_Bog_AdriaRitual', 'A 6 G 0 436 906 0 g_Portal_ArchTall_Orange')
        f = frame(*rows, at=(430, 869), zone='X1_Westmarch_Hub')
        f.act = 400
        self.assertEqual(Desert().decide(f)[4], 374+755j)

    def test_takes_the_waypoint_to_pandemonium_when_its_portal_is_gone(self):
        rows = ('V x1_Westm_Hub', 'Y X1_PandExt_RamOverlookAtGate', 'Q 273790 45 1 0 0 0 X1_PandExt_ExteriorFull',
                'T 273790 7 0 0 Trigger - Start PreRam Fight', 'A 7 G 0 557.55 765.34 2.70 Waypoint',
                'D 6 x1_westm_ScoundrelEvent x1_westm_ScoundrelEvent', 'A 6 G 0 588 800 0 x1_WestmHub_ScoundrelEventPortal')
        f = frame(*rows, at=(520, 764), zone='X1_Westmarch_Hub')
        f.act = 400
        self.assertLess(abs(Desert().decide(f)[0] - (38+1j)), 1)  # to where the waypoint is
        f = frame(*rows, at=(556, 765), zone='X1_Westmarch_Hub')
        f.act = 400
        self.assertEqual(Desert().decide(f)[2], 'use Waypoint')

    def test_goes_to_town_to_mend_after_a_death(self):
        rows = ('V X1_WESTM_ZONE_03', 'Q 285098 12 1 0 0 0 X1_Westm_KillUrzael')
        d = Desert()
        f = frame(*rows, at=(595, 318), zone='X1_WESTM_ZONE_03')
        f.act, f.alive = 400, False
        d.decide(f)
        f = frame(*rows, at=(595, 318), zone='X1_WESTM_ZONE_03')
        f.act = 400
        d.decide(f)
        self.assertEqual((d.vendor, d.back), ('outbound', True))

    def test_talks_to_the_mystic_when_the_quest_wants_her(self):
        rows = ('V X1_WestM_DeathOrb_GideonsCourt', 'Q 284683 30 1 0 0 0 X1_WestmHub_Survivor_Rescue',
                'T 284683 0 0 0 X1_Westm_Orb_MysticIntro', 'C 5 1 0', 'A 5 N 1 385.6 289.3 0 PT_Mystic_NoVendor_NonGlobalFollower')
        f = frame(*rows, at=(370, 280), zone='X1_WestM_DeathOrb_GideonsCourt')
        f.act = 400
        self.assertIn('PT_Mystic_NoVendor_NonGlobalFollower', Desert().decide(f)[2])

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
