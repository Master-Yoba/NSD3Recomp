import unittest

from campaign_act2 import Desert
import campaign_act3  # noqa: F401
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

    def test_keeps_to_one_way_out_when_it_goes_out_of_sight(self):
        head = ('V somewhere', 'Q 57335 999 1 0 0 0 ZoltunKulleBlood', 'D 5 one A2_one', 'D 6 two A2_two')
        near, far = ('A 5 G 0 50 10 0 g_Portal_Circle_Orange', 'L 5 300'), ('A 6 G 0 10 60 0 g_Portal_Circle_Blue', 'L 6 900')
        pilot, zone = Desert(), 'a2dun_somewhere'
        pilot.decide(frame(*head, zone=zone))
        self.assertEqual(pilot.decide(frame(*head, *near, *far, zone=zone, tick=200, sweeps=1))[2], 'approach g_Portal_Circle_Orange')
        f = frame(*head, *far, zone=zone, tick=300, sweeps=1)
        self.assertNotIn('Blue', pilot.decide(f)[2])
        self.assertEqual(f.marker, 50+10j)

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
        # Nor past one, when everywhere else has been searched: it may be in the only way on.
        for name, sweeps, reason in (('a4dun_Garden_Corruption_Monster', 0, None), ('a4dun_Garden_Corruption_Monster', 1, 'fight '),
                                     ('a4dun_Garden_Corruption_HellRift_Monster', 0, 'fight ')):
            f = frame(*rows, f'A 5 E 0 628 867 0 {name}', 'L 5 25', at=(631, 887), zone='a4dun_Garden_of_Hope_01', sweeps=sweeps)
            f.act = 300
            got = Desert().decide(f)[2]
            if reason:
                self.assertEqual(got, reason + name)
            else:
                self.assertNotIn(name, got)

    def test_climbs_the_spire_instead_of_going_back_to_the_gardens(self):
        rows = ('V A4_dun_Garden3_SpireEntrance', 'Y a4dun_spire_exterior', 'Q 114901 24 1 0 0 0 Heaven_CorruptedArch', 'T 114901 7 0 0 Izual_Center_Trigger',
                'D 5 a4dun_Spire_Level_00 A4_dun_Spire_00', 'A 5 G 0 365 368 0 g_Portal_ArchTall_Orange',
                'D 6 a4dun_Garden_of_Hope_Random A4_dun_Garden_of_Hope_02', 'A 6 G 0 420 480 0 g_Portal_HeavenTeal')
        f = frame(*rows, at=(400, 465), zone='a4dun_Garden3_SpireEntrance')
        f.act = 300
        self.assertEqual(Desert().decide(f)[2], 'approach g_Portal_ArchTall_Orange')

    def test_goes_for_the_rift_guard_not_its_pillar(self):
        rows = ('V A4_dun_Hell_Portal_01', 'Q 113910 44 1 0 0 0 Heaven_RestorationOfHope', 'T 113910 13 0 0 HellPortalClosed',
                'A 5 E 0 669 822 0 a4dun_Garden_Hellportal_Pillar', 'L 5 28', 'A 6 E 0 640 870 0 MalletDemon_A_Unique_01', 'L 6 40')
        f = frame(*rows, at=(680, 845), zone='a4dun_Hell_Portal_01', sweeps=3)
        f.act = 300
        self.assertIn('MalletDemon_A_Unique_01', Desert().decide(f)[2])
        f = frame(*rows[:-2], at=(680, 840), zone='a4dun_Hell_Portal_01', sweeps=3)  # and once he is dead, for the pillar
        f.act = 300
        self.assertEqual(Desert().decide(f)[2], 'fight a4dun_Garden_Hellportal_Pillar')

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

    def test_leaves_a_stone_portal_alone_while_it_carries_the_hero_off(self):
        rows = ('V A2_dun_Zolt_Blood02_Level01_Part1', 'Q 57335 24 1 0 0 0 ZoltunKulleBlood', 'T 57335 1 0 0 -', 'T 57335 1 1 0 -',
                'T 57335 3 0 0 a2dun_Zolt_Blood_Container', 'T 57335 3 0 0 a2dun_Zolt_Blood_Container_02',
                'D 5 caOUT_Town A2_caOUT_Boneyard_01', 'A 5 G 0 480 290 0 Dungeon_Stone_Portal')
        pilot, pressed, held = Desert(), [], -1
        for tick in range(20000, 140000, 100):
            _, button, reason, *_ = pilot.decide(frame(*rows, at=(480, 295), zone='a2dun_Zolt_Blood02', tick=tick))
            self.assertEqual(reason, 'use door Dungeon_Stone_Portal')
            if button >= 0 and held != button:
                pressed.append((tick, button))
            held = button
        # Close what is open, ask, say yes, and nothing for the 46000 it took in the game at 8x. Then once more.
        self.assertEqual([b for _, b in pressed], [1, 0, 0, 1, 0, 0])
        self.assertGreater(pressed[3][0] - pressed[2][0], 50000)

    def test_walks_to_where_the_smith_works_when_he_is_out_of_sight(self):
        def at(x, y, tick, *rows):
            return pilot.decide(frame('V A2_caOut_CT_RefugeeCamp_Hub', *rows, at=(x, y), zone='caOUT_RefugeeCamp', tick=tick))
        pilot = Desert()
        pilot.dead = True
        at(313, 278, 20000)
        self.assertEqual(at(313, 278, 27000)[2], 'look for smith')
        self.assertEqual(at(290, 245, 29000, 'A 5 N 0 272 204 0 PT_Blacksmith')[2], 'approach smith')
        self.assertEqual(at(272, 222, 31000)[2], 'no smith')  # and no second try
        self.assertFalse(pilot.dead)

    def test_comes_back_by_portal_only_from_a_shop_trip_that_began_outside(self):
        for outside in (True, False):
            pilot = Desert()
            pilot.vendor, pilot.now = 'outbound', 20000
            if outside:
                self.assertEqual(pilot.sell(frame(zone='caOUT_Town', tick=20000))[2], 'town portal')
            pilot.sell(frame(zone='caOUT_RefugeeCamp', tick=26000, at=(313, 278)))
            self.assertEqual((pilot.vendor, pilot.back), ('shop', outside))

    def test_goes_home_from_the_crater_once_azmodan_is_dead(self):
        rows = ('Q 101758 46 1 0 0 0 Azmodan', 'T 101758 6 0 0 a3Dun_Keep_Hub_Inn', 'T 101758 6 0 0 a3dun_Hub_Adria_Tower')
        for zone, home in (('a3Dun_Crater_Level_02', True), ('a3dun_Hub_Adria_Tower', False), ('a3Dun_Keep_Hub_Inn', False)):
            f = frame('V somewhere', *rows, at=(900, 700), zone=zone, tick=20000)
            f.act = 200
            self.assertEqual(Desert().decide(f)[2] == 'town portal', home, zone)

    def test_stays_with_the_catapult_through_a_long_wait(self):
        pilot = Desert()
        rows = 'V A3_dun_rmpt_Level02', 'Q 154436 6 1 0 0 0 Event_Ramparts_Catapult_Defend', *(f'R {i} 24' for i in range(16))
        for tick in range(1000, 90000, 200):
            at = 3193 + tick // 400 % 3 * 3, 3292 + tick // 600 % 4 * 3  # never quite still
            reason = pilot.decide(frame(*rows, at=at, zone='a3Dun_rmpt_Level02', tick=tick))[2]
            self.assertIn(reason, ('explore', 'approach marker'), tick)

    def test_an_open_side_event_does_not_call_back_to_an_old_fight(self):
        event = 'Q 368124 1 1 0 2 0 Event'
        pilot = Desert()
        fight = 'V A3_Bridge_01', 'Q 101756 18 1 0 0 0 Machines', 'T 101756 2 0 0 Captain', event
        pilot.decide(frame(*fight, 'A 9 E 0 2996 778 0 Captain', 'L 9 5', at=(2994, 778), zone='A3_Battlefields_02', tick=20000))
        f = frame(*fight, at=(2994, 778), zone='A3_Battlefields_02', tick=21000)
        f.alive = False
        pilot.decide(f)
        pilot.dead = False  # mended
        after = ('V A3_Battlefield_C', 'Q 101750 17 1 0 0 0 Siegebreaker', 'T 101750 6 0 0 a3Dun_Crater_Level_01', event,
                 'D 5 A3_Battlefields_02 A3_Bridge_01', 'D 6 a3Dun_Crater_Level_01 A3_Dun_Crater_Level_01',
                 'A 5 G 0 529 358 0 g_Portal_Ladder_Short_Orange', 'A 6 G 0 281 358 0 g_Portal_Rectangle_Orange', 'L 5 160', 'L 6 260')
        reason = pilot.decide(frame(*after, at=(487, 200), zone='A3_Battlefields_03', tick=40000))[2]
        self.assertEqual(reason, 'approach g_Portal_Rectangle_Orange')

    def test_goes_back_to_a_boss_without_a_health_bar(self):
        # First by what was seen in the fight alone (no hint for this step), then by the hint after a reload.
        for quest, fought in ((99999, True), (74128, False)):
            rows = (f'Q {quest} 26 1 0 0 0 Maghda', f'T {quest} 2 0 0 Maghda')
            pilot = Desert()
            lair = 'V A2_caOut_Cellar_Alcarnus_Main', *rows
            if fought:
                pilot.decide(frame(*lair, 'A 9 E 0 220 220 0 Maghda', 'L 9 20', at=(213, 208), zone='caOut_Cellar_Alcarnus_Main', tick=20000))
                f = frame(*lair, at=(213, 208), zone='caOut_Cellar_Alcarnus_Main', tick=21000)
                f.alive = False
                pilot.decide(f)
                self.assertEqual(pilot.fell[0], 'caOut_Cellar_Alcarnus_Main')
                pilot.dead = False  # mended
            out = 'V A2_caOUT_StingingWinds_Alcarnus_Tier2', 'Y A2_caOUT_StingingWinds_PreAlcarnus', *rows
            door = 'D 5 caOut_Cellar_Alcarnus_Main A2_caOut_Cellar_Alcarnus_Main', 'A 5 G 0 886 1205 0 Boss_Portal_Maghda', 'L 5 40'
            self.assertIn('Boss_Portal_Maghda', pilot.decide(frame(*out, *door, at=(900, 1240), zone='caOUT_Town', tick=40000))[2])

    def test_takes_the_portal_tyrael_opened_not_a_side_gate(self):
        rows = ('Y x1_Westm_Hub', 'Q 263851 15 1 0 0 0 x1_ToHeaven', 'T 263851 13 0 0 ReaperHeavenAttack')
        def at(zone, area, x, y, *more, pilot=None, tick=20000):
            f = frame('V ' + area, *rows, *more, at=(x, y), zone=zone, tick=tick)
            f.act = 400
            return (pilot or Desert()).decide(f)
        portal = 'D 5 x1_Heaven_Pandemonium_Portal x1_Heaven_Pandemonium_Portal', 'A 5 G 0 374 755 0 x1_Heaven_PandemoniumPortal', 'L 5 60'
        side = 'D 6 x1_westm_ScoundrelEvent x1_westm_ScoundrelEvent', 'A 6 G 0 440 750 0 x1_WestmHub_ScoundrelEventPortal', 'L 6 10'
        town = 'X1_Westmarch_Hub', 'x1_Westm_Hub'
        pilot = Desert()
        self.assertIn('PandemoniumPortal', at(*town, 430, 750, *portal, *side, pilot=pilot)[2])
        result = at(*town, 450, 790, *side, pilot=pilot, tick=24000)  # out of sight, but we know where it is
        self.assertEqual(result[2], 'approach marker')
        self.assertLess(abs(result[4] - (374+755j)), 1)
        self.assertEqual(at('x1_westm_ScoundrelEvent', 'x1_westm_ScoundrelEvent', 600, 300)[2], 'town portal')
        self.assertNotEqual(at('x1_Heaven_Pandemonium_Portal', 'x1_Heaven_Pandemonium_Portal', 580, 580)[2], 'town portal')

    def test_does_something_else_where_no_town_portal_opens(self):
        rows = ('V A2_dun_Cave_BloodVial_02', 'Y A2_caOUT_Boneyard_01', 'Q 57337 25 1 0 0 0 BlackSoulstone', 'T 57337 6 0 0 a2Dun_Zolt_Lobby')
        pilot, x, reasons = Desert(), 866, {}
        for tick in range(20000, 150000, 200):
            reasons[tick] = pilot.decide(frame(*rows, at=(x, 470), zone='a2Dun_Cave_BloodVial_02', tick=tick))[2]
            x += 2 * (reasons[tick] == 'search')
        self.assertEqual(reasons[20000], 'town portal')
        first = next(t for t in reasons if reasons[t] == 'search')
        self.assertLess(first, 90000)
        again = next(t for t in reasons if t > first and reasons[t] == 'town portal')
        self.assertGreaterEqual(again - first, 40000)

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

    def fortress(self, pilot, *rows, at, sweeps=0, nav='0 1 5.0', tick=100):
        x, y = at
        f = Frame('\n'.join([f'{tick} 7 {x} {y} 20 100 100 45 1 Barbarian', f'N {nav} 0 0 {sweeps}',
                             'W 400 x1_fortress_level_01', 'V x1_fortress_level_01', 'Y x1_fortress_level_02_Intro',
                             'Q 273408 36 1 0 0 0 x1_Fortress_KillMalthael', 'T 273408 7 0 0 FindSoulGrinder', *rows]))
        return pilot.decide(f)[2]

    def test_crosses_the_fortress_by_its_death_gates(self):
        ram = 'D 5 X1_Pand_BatteringRam X1_Pand_BatteringRam', 'A 5 G 0 1170 1170 20 g_Portal_Square_Blue'
        first, second = 'A 50 G 0 810 915 20 x1_Fortress_Portal_Switch', 'A 51 G 0 700 915 20 x1_Fortress_Portal_Switch'
        third = 'A 52 G 0 640 800 20 x1_Fortress_Portal_Switch'
        d = Desert()
        # Passed while still searching: the search comes first.
        self.assertNotIn('Switch', self.fortress(d, *ram, first, 'L 50 40', at=(850, 915)))
        # Searched, and the gate long out of sight: back to it, not out by the ram's portal.
        self.assertEqual(self.fortress(d, *ram, at=(880, 920), sweeps=1), 'approach x1_Fortress_Portal_Switch')
        self.fortress(d, *ram, at=(845, 920), sweeps=1, tick=4000)
        self.assertEqual(self.fortress(d, *ram, first, 'L 50 1', at=(811, 915), sweeps=1, tick=5000), 'use x1_Fortress_Portal_Switch')
        # On the next island: search it, then take the other gate rather than the one we came by.
        self.assertNotIn('Switch', self.fortress(d, *ram, second, 'L 51 3', at=(702, 915), sweeps=1, tick=7000))
        self.fortress(d, *ram, third, 'L 52 20', at=(665, 890), sweeps=1, tick=8000)
        again = second.replace('A 51', 'A 61')  # the same gate, numbered anew
        self.fortress(d, *ram, again, 'L 61 4', at=(690, 910), sweeps=2, tick=9000)
        self.assertEqual(d.chapter.gate[0][1], 640+800j)

    def test_counts_a_crossing_between_gates_close_together(self):
        here, there = 'A 50 G 0 579 884 20 x1_Fortress_Portal_Switch', 'A 51 G 0 579 919 20 x1_Fortress_Portal_Switch'
        d = Desert()
        self.fortress(d, here, 'L 50 9', at=(588, 884))
        self.assertIn('use', self.fortress(d, here, 'L 50 1', at=(580, 884), sweeps=1, tick=1000))
        self.assertNotIn('Switch', self.fortress(d, there, 'L 51 1', at=(580, 918), sweeps=1, tick=1400))
        self.assertEqual(set(d.chapter.used.values()), {1})
        self.assertEqual(len(d.chapter.used), 2)

    def test_counts_the_gate_it_came_out_by_once_that_is_listed(self):
        here, there = 'A 50 G 0 1052 802 20 x1_Fortress_Portal_Switch', 'A 51 G 0 1105 822 20 x1_Fortress_Portal_Switch'
        on = 'A 52 G 0 1049 611 20 x1_Fortress_Portal_Switch'
        d = Desert()
        self.fortress(d, here, 'L 50 9', at=(1046, 809))
        self.assertIn('use', self.fortress(d, here, 'L 50 1', at=(1051, 804), sweeps=1, tick=1000))
        self.fortress(d, at=(1106, 829), sweeps=1, tick=1300)  # nothing is listed in the first moment
        self.fortress(d, there, 'L 51 7', at=(1106, 829), sweeps=1, tick=30000)
        self.fortress(d, there, 'L 51 9', at=(1107, 830), sweeps=1, tick=30300)
        self.assertEqual(d.chapter.used, {(d.chapter.last[0], 1052+802j): 1, (d.chapter.last[0], 1105+822j): 1})
        for i, y in enumerate(range(800, 620, -30)):
            self.fortress(d, at=(1120, y), sweeps=1, tick=31000 + 1000 * i)
        self.fortress(d, on, 'L 52 174', at=(1090, 657), sweeps=1, tick=38000)
        for i, y in enumerate(range(687, 790, 30)):
            self.fortress(d, at=(1110, y), sweeps=1, tick=39000 + 1000 * i)
        # Searched, and nearer the gate we came by: on by the other.
        self.fortress(d, at=(1140, 785), sweeps=2, tick=50000)
        self.assertEqual(d.chapter.gate[0][1], 1049+611j)
        self.fortress(d, at=(1130, 760), sweeps=2, tick=130000)  # a long walk is no reason to give up
        self.fortress(d, at=(1130, 759), sweeps=2, tick=130300)
        self.assertEqual(d.chapter.gate[0][1], 1049+611j)

    def test_takes_a_gate_when_the_portal_is_on_another_island(self):
        down = 'D 9 x1_fortress_level_02_Intro x1_fortress_level_02_Intro', 'A 9 G 0 740 915 20 g_Portal_Square_Blue'
        gate = 'A 50 G 0 810 915 20 x1_Fortress_Portal_Switch', 'L 50 5'
        d = Desert()
        self.assertEqual(self.fortress(d, *down, *gate, at=(840, 915)), 'approach g_Portal_Square_Blue')
        self.fortress(d, *down, *gate, at=(815, 915), nav='3 1 0.0', tick=2000)
        self.assertEqual(self.fortress(d, *down, *gate, at=(815, 915), tick=2500), 'search')
        self.assertIn('Switch', self.fortress(d, *down, *gate, at=(815, 915), sweeps=1, tick=3000))
        self.assertEqual(self.fortress(Desert(), *down, at=(757, 915)), 'use door g_Portal_Square_Blue')
        # Too far off to walk up to: the search of the island says so.
        d, down = Desert(), [r.replace('740 915', '740 300') for r in down]
        self.assertIn('Portal_Square', self.fortress(d, *down, *gate, at=(840, 915), nav='3 3 200.0'))
        self.assertIn('Switch', self.fortress(d, *down, *gate, at=(815, 915), nav='3 3 200.0', sweeps=1, tick=2000))

    def test_knows_the_way_down_the_fortress_by_its_first_room(self):
        down = 'D 9 x1_fortress_level_02 x1_fortress_level_02', 'A 9 G 0 808 1514 20 g_Portal_Square_Blue', 'L 9 60'
        ram = 'D 5 X1_Pand_BatteringRam X1_Pand_BatteringRam', 'A 5 G 0 1410 1170 20 g_Portal_Square_Blue'
        d = Desert()
        self.fortress(d, *down, *ram, at=(874, 1492))
        self.assertEqual(d.chapter.doors, {9})

    def test_goes_through_the_hall_to_malthael(self):
        quest = 'Q 273408 3 1 0 0 0 x1_Fortress_KillMalthael', 'T 273408 6 0 0 X1_Malthael_Boss_Arena', 'Y x1_fortress_level_02_Intro'
        hall = 'D 9 X1_fortress_malthael_entrance X1_fortress_malthael_entrance', 'A 9 G 0 1097 368 0 g_Portal_ArchTall_Blue', 'L 9 90'
        back = 'D 5 x1_fortress_level_01 x1_fortress_level_01', 'A 5 G 0 1110 480 0 g_Portal_ArchTall_Blue_IconBlue', 'L 5 20'
        d = Desert()
        f = frame('V x1_fortress_level_02_islands', *quest, *hall, *back, at=(1106, 460), zone='x1_fortress_level_02')
        f.act = 400
        d.decide(f)
        self.assertEqual(d.chapter.doors, {9})

    def test_runs_for_a_healing_well_in_a_boss_fight(self):
        rows = ('V X1_Malthael_Boss_Arena', 'Q 273408 8 1 0 0 0 x1_Fortress_KillMalthael', 'T 273408 13 0 0 MalthaelDead',
                'A 5 E 0 97 96 0 x1_Malthael_Boss', 'L 5 9', 'H 5 600 1000', 'A 6 G 0 77 162 0 HealthWell_Global', 'L 6 73')
        d = Desert()
        def at(hp, *spot, tick):
            f = frame(*rows, at=spot, zone='X1_Malthael_Boss_Arena', tick=tick)
            f.act, f.hp = 400, hp
            return d.decide(f)
        self.assertIn('Malthael', at(.8, 104, 103, tick=100)[2])
        self.assertEqual(at(.3, 104, 103, tick=2000)[2:5], ('approach healing well', 3, 77+162j))
        self.assertEqual(at(.6, 78, 158, tick=4000)[1:3], (0, 'approach healing well'))
        self.assertIn('Malthael', at(.95, 104, 103, tick=6000)[2])
        rows = rows[:-2]  # too far off to be listed, but seen before
        self.assertEqual(at(.3, 150, 90, tick=9000)[2:5], ('approach healing well', 3, 77+162j))

    def test_smashes_the_timeless_prison_for_its_rune(self):
        rows = ('V X1_Pand_Ext_2_Battlefields', 'Y X1_PandExt_RamOverlookAtGate', 'Q 273790 43 1 1 0 0 X1_PandExt_ExteriorFull',
                'T 273790 13 1 0 PowerStoneCollected', 'A 5 E 0 540 540 0 X1_PandExt_TimeTrap')
        d = Desert()
        def at(*spot, tick):
            f = frame(*rows, at=spot, zone='X1_Pand_Ext_2_Battlefields', tick=tick)
            f.act = 400
            return d.decide(f)
        at(480, 540, tick=100)
        self.assertEqual(at(500, 540, tick=300)[2], 'approach X1_PandExt_TimeTrap')
        self.assertEqual(at(528, 527, tick=900)[1:3], (0, 'fight X1_PandExt_TimeTrap'))

    def test_goes_back_to_the_boss_who_beat_us(self):
        quest = 'Q 257120 14 1 0 0 0 x1_Adria', 'T 257120 13 0 0 AdriaDead', 'Y x1_Catacombs_Level02'
        door = 'D 9 x1_Adria_Boss_Arena_02 x1_Adria_Boss_Arena', 'A 9 G 0 608 437 0 x1_Boss_Portal_Adria', 'L 9 60'
        def catacombs(d):
            f = frame('V x1_Catacombs_Level02', *quest, *door, at=(611, 490), zone='x1_Catacombs_Level02', tick=9000)
            f.act = 400
            d.decide(f)
            return d.chapter.doors
        self.assertEqual(catacombs(Desert()), set())
        d = Desert()
        for alive in (True, False):
            f = frame('V x1_Adria_Boss_Arena', *quest, 'A 5 E 0 300 303 0 x1_Adria_Boss', 'L 5 9', 'H 5 300 1000', at=(292, 303), zone='x1_Adria_Boss_Arena_02')
            f.act, f.alive = 400, alive
            d.decide(f)
        d.dead = False  # mended
        self.assertEqual(catacombs(d), {9})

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
