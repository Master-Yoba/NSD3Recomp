"""Faster campaign pilot: routes from the game's walkable floor, gear and skills from its data.

The base Pilot still decides what matters (quest steps, fights, doors, portals). This class
removes what cannot be walked to, sends distant goals to the route planner in the client,
and replaces the screenshot reviews with the game's own item comparison.
"""
import cmath
from dataclasses import replace

from campaign_qa import BARRED, Pilot

# Best first; the client uses the first one the hero has learned. "@11" asks for the rune
# that comes at level 11. After the Icy Veins levelling build: Rend for the damage, Ground
# Stomp to gather, Leap and then Sprint to travel, Ruthless from level 10.
SKILLS = (
    (0, 'Barbarian_Frenzy Barbarian_Cleave@9 Barbarian_Bash'),
    (1, 'Barbarian_Rend@11 Barbarian_HammerOfTheAncients'),
    (2, 'Barbarian_GroundStomp@18'),
    (3, 'Barbarian_Overpower Barbarian_Leap'),
    (4, 'Barbarian_Sprint Barbarian_Leap'),
    (5, 'Barbarian_BattleRage Barbarian_WarCry Barbarian_Leap'),
)
BOSSES = ('SkeletonKing', 'Butcher', 'Unique', 'Warden', 'Blacksmith', 'Summon', 'Queen', 'Cultist', 'Boss')
PASSIVES = ((0, 'Barbarian_Passive_Ruthless'),)
STAGES = ('Intro', 'King_', 'Butcher', 'Tyrael', 'CainsHouse',
          'BossFight', 'Belial', 'Alcarnus_Main', 'Adria_Level')  # scenes and boss rooms, where waiting is right
ANY = 1e9  # no particular height
LOCAL = ('fight', 'use ', 'enter', 'overpower', 'evade', 'unstick', 'detour', 'collect', 'browse')


def worth(item):
    """Value of wearing an item, from its share of damage, toughness and recovery."""
    return 2 * item.damage + item.toughness + .15 * item.healing


class Scout(Pilot):
    def __init__(self, folder=None):
        super().__init__()  # without a folder the base never opens menus to review gear
        self.out = folder
        self.gear_at = self.skill_level = self.rolled = self.held = 0
        self.place = None
        self.moved = 0
        self.cast_at = {}
        self.exits = {}
        self.menus = self.map_until = 0
        self.holding = self.pressed = (-1, 0)
        self.explore_now = False
        self.casting = None  # when, where and how fit we asked for a town portal
        self.wanted = -1  # when a town portal was last wanted
        self.guard = None  # who stands in its way
        self.brawl = -10**9, -10**9  # since when, and last, we fought them for it

    def pulse(self, action, pad, delay):
        if pad == 14:
            self.wanted = self.now
            if self.guard:
                return -1
        return super().pulse(action, pad, delay)

    def foe(self, f):
        """Who is close enough to break off a town portal, unless fighting them has not helped."""
        first, last = self.brawl
        if not f.alive or f.tick - last < 60000 and f.tick - first > 40000:
            return None
        near = [a for a in f.actors if a.kind == 'E' and abs(a.pos - f.pos) < 25 and not any(n in a.name for n in BARRED)
                and (f.nav is None or self.reachable(f, a))]
        return min(near, key=lambda a: abs(a.pos - f.pos), default=None)

    def record(self, f):
        return 0  # the planner remembers the floor

    def revisit_passage(self, f):
        pass

    def frontier(self, f):
        self.explore_now = True
        return self.direction or 1 + 0j, -1, 'search'

    def send(self, line):
        if self.out:
            with (self.out / 'act').open('a') as out:
                print(line, file=out)

    def outfit(self, f):
        """One request at a time, so each comparison is against what is worn now."""
        self.junk = sum(i.junk == 2 for i in f.items)
        if f.level != self.skill_level:
            if not self.skill_level or f.tick >= self.gear_at:
                self.skill_level = f.level
                for slot, names in SKILLS:
                    self.send(f'skill {slot} {names}')
                for slot, name in PASSIVES:
                    if f.level >= 10:
                        self.send(f'passive {slot} {name}')
        if f.tick < self.gear_at or not f.alive:
            return
        self.gear_at = f.tick + 700
        quiet = not any(a.kind == 'E' and abs(a.pos - f.pos) < 25 for a in f.actors)
        unknown = next((i for i in f.items if i.unknown and i.wear), None)
        if unknown and quiet:
            self.gear_at = f.tick + 5000
            self.reading = f.tick + 3500  # identifying takes a moment, and walking breaks it off
            return self.send(f'identify {unknown.ident}')
        known = [i for i in f.items if not i.unknown and i.junk != 2]
        best = max((i for i in known if i.wear), key=worth, default=None)
        if best and worth(best) > .02:
            return self.send(f'equip {best.ident}')
        for i in known:
            if i.junk:
                self.send(f'junk {i.ident}')

    def wants_map(self, f):
        return any(a.name.startswith('Waypoint') and abs(a.pos - f.pos) < 10 for a in f.actors)

    def cast(self, f, vector, button, reason, left):
        """Use each skill as soon as it is ready, where the base pilot kept fixed timers."""
        enemies = [a for a in f.actors if a.kind == 'E' and abs(a.z - f.z) < 8]
        near = [a for a in enemies if abs(a.pos - f.pos) < 11]
        ready = {name.partition('_')[2]: pad for pad, ok, name in f.skills if ok}
        def use(name, every):
            if name in ready and f.tick - self.cast_at.get(name, -10**9) > every:
                self.cast_at[name] = f.tick
                self.holding = ready[name], f.tick + 130
                return True
        if f.tick < self.holding[1]:
            return self.holding[0]
        if reason.startswith('fight') and near or button in (2, 3, 9):
            tough = any('Butcher' in a.name or 'SkeletonKing' in a.name or 'Unique' in a.name or 'Boss' in a.name for a in near)
            if (use('GroundStomp', 1500) or use('Overpower', 1500) or use('Leap', 1500)
                    or f.fury >= 20 and use('BattleRage', 60000)
                    or f.fury >= 20 and (len(near) > 1 or tough or f.fury >= 60) and use('Rend', 3200)
                    or f.fury >= 20 and use('HammerOfTheAncients', 900)):
                return self.holding[0]
            return 0
        walking = button < 0 and abs(vector) > 6 and not reason.startswith(LOCAL)
        if walking and f.hp > .4:
            if f.fury >= 20 and use('Sprint', 2900):
                return self.holding[0]
        return button

    def reachable(self, f, a):
        if a.name.startswith(('PT_Mystic', 'PT_Jeweler')) and not a.quest:
            return False  # they have something to say, but no quest of ours needs it (in Act V one does)
        d = abs(a.pos - f.pos)
        if any(n in a.name for n in ('WoodDoor', 'Barricade')):
            return d < 16
        if a.kind == 'N' or a.quest or 'Portal' in a.name or 'Boss' in a.name:
            return True
        if d < (6 if a.kind == 'E' else 11) and abs(a.z - f.z) < 9:
            return True
        walk = f.walk.get(a.ident)
        if a.kind == 'E' and d > 20 and not f.nav[3] and not any(n in a.name for n in BOSSES) and f.zone != 'trOUT_Town' and not any(q[0] == 87700 and q[2] == 1 for q in f.quests):
            return False  # not worth a detour; those nearby still are
        return walk is not None and walk < 1.8 * d + 16

    def decide(self, f):
        # A town portal opens after 5500 ticks of standing still, or twice that when the computer cannot keep up
        # with the clock. A step aside, or any press, starts it over, and those come around often enough to stop
        # every single try.
        if self.casting:
            since, world, hp = self.casting
            if f.tick - since < 20000 and f.world == world and f.alive and not f.dialog and f.hp >= hp and not self.foe(f):
                return 0j, 14 if f.tick < since + 140 else -1, 'town portal', 0, 0j, 0, ANY
            self.casting = None
        result = self.steer(f)
        if result[1] == 14:
            self.casting = f.tick, f.world, f.hp
        return result

    def steer(self, f):
        if f.nav is None:
            return (*super().decide(f), 0, 0j, 0, ANY)
        vector, button, *rest = self.think(f)
        # Hold a press for a few frames, or a quick game clock can miss it.
        if button < 0 and f.tick < self.pressed[1]:
            button = self.pressed[0]
        elif button >= 0 and button != self.pressed[0] or f.tick >= self.pressed[1]:
            self.pressed = button, f.tick + 140
        return vector, button, *rest

    def think(self, f):
        self.now = f.tick
        self.outfit(f)
        if f.tick < getattr(self, 'reading', 0) and f.alive and not any(a.kind == 'E' and abs(a.pos - f.pos) < 25 for a in f.actors):
            return 0j, -1, 'identify', 0, 0j, 0, ANY
        f.actors = [a for a in f.actors if self.reachable(f, a)]
        # An exit seen from a balcony or in the middle of a fight is still there later.
        outside = f.zone == 'trOUT_Town'
        if outside:
            # The crater is found from a distance. It still has to be walked to.
            f.quests = [(q[0], 10, *q[2:]) if q[:3] == (117779, 3, 1) else q for q in f.quests]
        # Outdoors that is only the crater. The caves further on look the same.
        crater = any(q[0] == 117779 and q[2] == 1 for q in f.quests)
        kinds = ('g_Portal_Circle' if crater else ()) if outside else ('g_Portal', 'Boss_Portal')
        here = self.exits.setdefault(f.world, {})
        here.update({a.ident: replace(a) for a in f.actors if a.name.startswith(kinds)})
        shown = {a.ident for a in f.actors}
        if crater or not outside:
            f.actors += [replace(a) for i, a in here.items() if i not in shown and abs(a.pos - f.pos) > 55]
        # The base pilot only looks on its own floor. Show it what there is a way to.
        height = {id(a): a.z for a in f.actors}
        for a in f.actors:
            if a.kind != 'N' and ('Portal' in a.name or f.walk.get(a.ident, 10**6) < 1.8 * abs(a.pos - f.pos) + 150):
                a.z = f.z
        self.pending = 0
        self.drop = None
        self.checked_weapon = 99
        if self.chapter:
            self.chapter.reviewed = 99
            self.chapter.trained = self.chapter.serviced = True
        # A reloaded checkpoint asks for the cellar again as its own step.
        f.quests = [(q[0], 43, *q[2:]) if q[:2] == (72095, 45) else q for q in f.quests]
        if f.zone == 'trOUT_Town' and (f.pos.imag > 2050 or f.pos.real > 2300):
            # Likewise the cemetery is reached by the same road as before.
            f.quests = [(q[0], 25, *q[2:]) if q[:3] == (72221, 37, 1) else q for q in f.quests]
        if not any(a.name.startswith('Waypoint') and abs(a.pos - f.pos) < 10 for a in f.actors):
            self.map_until = f.tick + 9000  # at a waypoint the open screen is its map
        if f.zone == 'trOUT_Town':
            # Back outside after a death or a reload: walk to the Cathedral again.
            f.quests = [(q[0], 30 if f.pos.real > 2500 else 28, *q[2:])
                        if q[0] == 72061 and q[1] in (3, 6, 37, 40, 42, 44, 66) and q[2] == 1 else q for q in f.quests]
        if f.menu and not self.vendor and not f.dialog and not (f.tick < self.map_until and self.wants_map(f)):
            # A shop or a tutorial that a conversation opened.
            self.menus += 1
            if self.menus % 4 == 2:
                self.send('close')
            return 0j, 0 if self.menus % 40 > 36 else 1 if self.menus % 10 < 3 else -1, 'close menu', 0, 0j, 0, ANY
        self.menus = 0
        # Two of the three crypts are dead ends, and their names say so. The quest moves on as
        # soon as the hero is in the crater, so any other cave is a side dungeon. Walk straight out.
        wrong = not outside and any(q[:3] == (117779, 10, 1) for q in f.quests)
        if ('FalsePassage' in f.zone or wrong) and (door := next((a for a in f.actors if 'Portal' in a.name and abs(a.pos - self.entry) < 40), None) if self.world == f.world else None):
            self.crypt_exit = 'FalsePassage' in f.zone
            near = abs(door.pos - f.pos) < 9
            return door.pos - f.pos, self.pulse('leave', 0, 550) if near else -1, 'leave side cave' if wrong else 'leave false crypt', 0 if near else 3, door.pos, 0, ANY
        self.explore_now = False
        self.guard = self.foe(f)
        vector, button, reason = super().decide(f)
        if self.guard and self.wanted == f.tick:
            first, last = self.brawl
            self.brawl = first if f.tick - last < 60000 else f.tick, f.tick
            vector = self.guard.pos - f.pos
            button, reason = (-1, 'approach ') if abs(vector) > 9 else (self.pulse('brawl', 0, 300), 'fight ')
            reason += self.guard.name
        mode, goal, roll, level = 0, 0j, 0, ANY
        for a in f.actors:
            if height[id(a)] != a.z and reason.split(maxsplit=1)[-1] == a.name and (
                    abs(a.pos - f.pos - vector) < 1 or abs(a.pos - f.pos) < 9):
                level = height[id(a)]
                if abs(level - f.z) > 9 and not reason.startswith('approach'):
                    vector, button, reason = a.pos - f.pos or 1 + 0j, -1, 'go down to ' + a.name
                    mode, goal = 3, a.pos
                break
        if mode:
            pass
        elif self.explore_now or reason in ('search', 'explore', 'leave loop', 'backtrack'):
            mode = 2
        elif abs(vector) > 7 and not reason.startswith(LOCAL):
            mode, goal = 3, f.pos + vector
        # Roll out of furniture, and towards the healing wells in a boss fight.
        if self.place is None or abs(self.place - f.pos) > 4 or f.dialog or reason.startswith('fight'):
            self.place, self.held = f.pos, f.tick
        if not vector and reason != 'town portal':
            self.held += f.tick - self.moved  # standing still on purpose
        self.moved = f.tick
        if (f.tick - self.held > 3500 or reason == 'approach healing well') and f.tick - self.rolled > 1500:
            self.rolled = f.tick
        if f.tick - self.rolled < 150 and abs(vector) > .01:
            roll = 1
        wedged = f.tick - self.held - 8000
        if wedged > 0 and wedged % 40000 < 30000 and f.alive and not f.dialog and not any(n in f.zone for n in STAGES):
            # A leap can land behind a fence. Try every way out in turn, with a leap when there is one.
            if wedged % 40000 > 15000 and f.tick >= (getattr(self, 'barred', 0) or 0) and not any(a.kind == 'E' and abs(a.pos - f.pos) < 25 for a in f.actors):
                return 0j, self.pulse('way out', 14, 7500), 'town portal', 0, 0j, 0, ANY
            leap = next((pad for pad, ok, name in f.skills if ok and name.endswith('Leap')), -1)
            if leap >= 0 and f.tick >= self.holding[1] + 400:
                self.holding = leap, f.tick + 130
            return (30 * cmath.exp(2.4j * (wedged // 1600)), self.holding[0] if f.tick < self.holding[1] else -1,
                    'break out', 0, 0j, roll, ANY)
        if f.skills and not f.dialog and f.alive and not self.vendor:  # in a shop the face buttons work its menus
            button = self.cast(f, vector, button, reason, f.nav[2])
        return vector, button, reason, mode, goal, roll, level
