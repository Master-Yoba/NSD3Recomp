import unittest

from campaign_qa import Frame, Pilot, gear_choice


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

    def test_wrong_class(self):
        self.assertEqual(self.ai.decide(frame('M 10 30 0', hero='Monk_Male'))[:2], (0j, -1))

    def test_checkpoint(self):
        self.assertEqual(self.ai.decide(frame('U 0 6 0', alive=0))[1], -1)
        self.assertEqual(self.ai.decide(frame('U 0 6 1', alive=0))[1], 3)


if __name__ == '__main__':
    unittest.main()
