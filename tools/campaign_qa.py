#!/usr/bin/env python3
"""Offline controller for the campaign QA client. No save access or game commands."""
import argparse
from collections import Counter
from dataclasses import dataclass
from math import cos, sin, pi
from pathlib import Path
import time


@dataclass
class Actor:
    ident: int
    kind: str
    quest: bool
    pos: complex
    z: float
    name: str


@dataclass
class Item:
    ident: int
    slot: int
    wear: bool
    unknown: bool
    junk: int  # 0 cannot be marked, 1 can be, 2 is
    damage: float
    toughness: float
    healing: float
    name: str


BARRED = 'Barricade', 'Breakable_Wall', 'Destructable'  # only blows open these, and the wide ones stop us well short


class Frame:
    def __init__(self, text):
        header, *lines = text.splitlines()
        tick, world, x, y, z, hp, maximum, level, alive, hero = header.split(maxsplit=9)
        self.tick, self.world = int(tick), int(world)
        self.pos, self.z = complex(float(x), float(y)), float(z)
        self.hp = float(hp) / max(1, float(maximum))
        self.most = float(maximum)  # falls as gear breaks
        self.boss = None  # what is left of one, of 1
        self.hero, self.level, self.alive = hero, int(level), bool(int(alive))
        self.act, self.zone, self.pins = None, "", []
        self.marker = None
        self.hold = False  # wait at the marker, however long it takes
        self.free = None
        self.actors, self.quests, self.rays = [], [], {}
        self.dialog, self.potion, self.revive = 0, -1, 0
        self.nav, self.walk, self.items = None, {}, []
        self.skills, self.fury, self.menu = [], 0, False
        self.area, self.areas, self.aims = '', [], []  # where we are, the map's suggestions, what the step waits for
        self.ways, self.news, self.afar = {}, {}, []  # where portals lead, signs over heads, markers in other worlds
        for line in lines:
            tag, *v = line.split()
            if tag == 'W':
                self.act, self.zone = int(v[0]), v[1]
            elif tag == 'V':
                self.area = v[0]
            elif tag == 'Y':
                self.areas.append(v[0])
            elif tag == 'T':
                self.aims.append((int(v[0]), int(v[1]), int(v[2]), v[3] == '1', ' '.join(v[4:])))
            elif tag == 'X':
                self.afar.append((int(v[0]), v[1]))
            elif tag == 'D':
                self.ways[int(v[0])] = v[1], v[2]
            elif tag == 'C':
                self.news[int(v[0])] = int(v[1]), v[2] == '1'
            elif tag == 'P':
                self.pins.append((int(v[0]), complex(float(v[1]),float(v[2]))))
            elif tag == 'Q':
                self.quests.append(tuple(map(int, v[:6])))
            elif tag == 'U':
                self.dialog, self.potion, self.revive = map(int, v)
            elif tag == 'A':
                self.actors.append(Actor(int(v[0]), v[1], bool(int(v[2])),
                                         complex(float(v[3]), float(v[4])), float(v[5]), ' '.join(v[6:])))
            elif tag == 'N':
                self.nav = int(v[0]), int(v[1]), float(v[2]), int(v[5]) if len(v) > 5 else 0
            elif tag == 'K':
                self.skills.append((int(v[1]), v[2] == '1', v[4]))
            elif tag == 'O':
                self.menu = v[0] == '1'
            elif tag == 'F':
                self.fury = float(v[0])
            elif tag == 'L':
                self.walk[int(v[0])] = float(v[1])
            elif tag == 'B':
                self.items.append(Item(int(v[0]), int(v[1]), v[2] == '1', v[3] == '1', int(v[4]),
                                       *map(float, v[5:8]), ' '.join(v[8:])))
            elif tag == 'I':
                self.free = int(v[1]) - int(v[0])
            elif tag == 'H':
                self.boss = float(v[1]) / max(1, float(v[2]))
            elif tag == 'M':
                self.marker = complex(float(v[0]), float(v[1]))
            elif tag == 'R':
                angle = int(v[0]) * pi / 8
                self.rays[complex(cos(angle), sin(angle))] = int(v[1])


def cell(p):
    return round(p.real / 8), round(p.imag / 8)


def gear_choice(scores):
    from campaign_hud import upgrade_score
    if scores and upgrade_score(scores):
        return 0, 'equip upgrade'
    if scores and max(scores) <= 0 and min(scores) < 0:
        return 3, 'mark inferior gear as junk'
    return 1, 'keep existing gear'


class Pilot:
    def __init__(self, folder=None):
        self.folder = folder
        if folder:
            from campaign_hud import inspect_loot
            self.inspect = inspect_loot
        self.chapter = None
        self.shopped = False
        self.checked_weapon = 0
        self.inventory = []
        self.inventory_at = 0
        self.stalls = Counter()
        self.last_zone = None
        self.stationary = None
        self.roll_anchor = None
        self.roll_index = 0
        self.reenter = None
        self.traps = []
        self.idle_since = 0
        self.menu_until = 0
        self.zone_time = 0
        self.bypass_until = 0
        self.cain_portal = None
        self.ignore_doors = 0
        self.doors = {}
        self.crossing = None
        self.sightings = {}
        self.passages = set()
        self.probed = set()
        self.retrace = []
        self.retry_at = 0
        self.containers = {}
        self.stash = None
        self.offers = []
        self.waypoints = {}
        self.pending = 0
        self.compare_at = 0
        self.skips = 0
        self.leaving_by_stone = 0, -10000, 0  # first and last tick at it, presses made
        self.fought = {}  # enemy -> when we began on it, when we last swung
        self.choice = None
        self.junk = 0
        self.vendor = None
        self.sale_at = 0
        self.return_entry = None
        self.visits = Counter()
        self.trail = []
        self.turn = 0
        self.nodes = []
        self.route = []
        self.scanned = set()
        self.search_origin = 0j
        self.escape_attempt = 0
        self.search_since = self.escape_until = 0
        self.breadcrumbs = []
        self.failed = Counter()
        self.leg = None
        self.equipping = None
        self.drop = None

        self.crypts = []
        self.patrol = 0
        self.changed = 0
        self.crypt_exit = False
        self.entry = None
        self.flee = 0
        self.dead_since = None
        self.world = self.progress = None
        self.last_press = {}
        self.avoid = {}
        self.detour_until = self.last_move = self.last_visit = 0
        self.anchor = self.direction = 0j

    def pulse(self, action, pad, delay):
        if self.now - self.last_press.get(action, -10000) < delay:
            return -1
        self.last_press[action] = self.now
        return pad

    def stone(self, f):
        """The button that leaves by a stone portal we stand at. It asks first, then the hero stands for about 6 seconds.

        Those seconds are real ones however fast the game's clock runs, and any press breaks them off.
        """
        start, last, done = self.leaving_by_stone
        if f.tick - last > 3000 or f.tick - start > 65000:
            start, done = f.tick, 0
        self.idle_since = f.tick  # closing menus would say no
        steps = (0, 1), (5000, 0), (11000, 0)  # close whatever is open, ask, say yes
        button = -1
        if done < len(steps) and f.tick - start >= steps[done][0]:
            button = steps[done][1]
            done += 1
        self.leaving_by_stone = start, f.tick, done
        return button

    def follow(self, f, key, points):
        # Ordered landmarks on the fixed outdoor roads. Don't turn around
        # after a fight, even if knockback puts us across a junction again.
        index = self.waypoints.get(key, 0)
        for i in range(index, len(points)):
            # Or as near as the floor lets us, when something stands on the landmark.
            if abs(f.pos-points[i]) < (30 if f.nav and f.nav[1] == 1 and f.nav[2] < 3 else 14):
                index = i+1
        self.waypoints[key] = index
        return points[index] if index<len(points) else None

    def explore(self, frame, toward):
        def score(ray):
            point = frame.pos + ray * min(16, frame.rays[ray])
            alignment = (ray * toward.conjugate()).real / max(1, abs(toward))
            repulsion = sum(max(0, 24-abs(point-old)) for old in self.trail[-90:])
            return (min(18, frame.rays[ray]) + alignment * 6 - repulsion * .7 +
                    (ray * self.direction.conjugate()).real * 3 - 6 * self.visits[cell(point)])
        return max((r for r, d in frame.rays.items() if d >= 6), key=score, default=0j) * 6

    def record(self, f):
        current = min(range(len(self.nodes)), key=lambda i: abs(self.nodes[i][0]-f.pos)
                      + .45*abs(self.nodes[i][1]-f.z), default=None)
        if current is None or abs(self.nodes[current][0]-f.pos)+.45*abs(self.nodes[current][1]-f.z) > 7:
            current = len(self.nodes)
            self.nodes.append((f.pos, f.z, set(), set()))
        here, z, links, options = self.nodes[current]
        if self.breadcrumbs:
            previous = self.breadcrumbs[-1]
            if previous != current and abs(here-self.nodes[previous][0]) < 32:
                links.add(previous)
                self.nodes[previous][2].add(current)
        self.breadcrumbs[:] = [current]
        if current not in self.scanned:
            self.scanned.add(current)
            options.update(here+r*min(d,21) for r,d in f.rays.items() if d >= 12)
        return current

    def revisit_passage(self, f):
        # A monster seen through an open door can be the only evidence of
        # a corridor which the terrain probes failed to enter.
        from collections import deque
        current = self.record(f)
        candidates = []
        for p, z in self.passages:
            for target, height in self.sightings.values():
                if abs(target-p) > 73 or abs(z-height) > 8:
                    continue
                gap = min(abs(q-target) for q,h,_,_ in self.nodes)
                if gap > 32:
                    candidates.append((gap, p, z, target))
                # Cathedral hallways often continue on the same axis into
                # the next tile. Probe that far opening once if we turned
                # back just before it. Use only previously visited floors.
                delta = target - p
                if abs(delta) > 52 and p not in self.probed:
                    axis = max((1, -1, 1j, -1j), key=lambda r: (delta*r.conjugate()).real)
                    edge = p + axis*240
                    near = [(abs(q-edge), q) for q,h,_,_ in self.nodes if abs(h-z)<8]
                    if near and 12 < min(d for d,q in near) < 40 and not any(
                            abs(q-edge-axis*45) < 38 for q,h,_,_ in self.nodes):
                        candidates.append((30, edge, z, edge + axis*55))
        if not candidates:
            return
        _, door, z, target = max(candidates, key=lambda item: item[0])
        known = {p for p,z in self.passages}
        queue = deque([(current, [])])
        seen = {current}
        while queue:
            i, path = queue.popleft()
            q, h, neighbors, _ = self.nodes[i]
            if abs(q-door) < (40 if door not in known else 18) and abs(h-z) < 8:
                if door not in known:
                    self.probed.add(door - (target-door)/55*240)
                self.leg_since = f.tick
                self.retrace = path + [door, target]
                self.route.clear()
                self.leg = None
                return
            for j in sorted(neighbors):
                if j not in seen:
                    seen.add(j)
                    queue.append((j, path+[self.nodes[j][0]]))

    def frontier(self, f):
        # Connect adjacent positions actually traversed. A ray is a candidate,
        # never a connection between two rooms at different heights.
        from collections import deque
        if f.tick < self.escape_until:
            return self.direction*6, -1, 'leave loop'
        if abs(f.pos-self.search_origin) > 22:
            self.search_origin, self.search_since = f.pos, f.tick
            self.escape_attempt = 0
        if f.tick-self.search_since > 9500 and f.rays:
            # A staircase can create nearby nodes on opposite sides of a turn.
            # Walk through the bottleneck before planning another route.
            def clearance(r):
                return f.rays[r] - sum(self.visits[cell(f.pos+r*d)] for d in range(12, 65, 8))
            self.direction = max(f.rays, key=clearance)
            if self.escape_attempt:
                # Static rays can miss furniture. Sweep different headings
                # until we actually move away from the obstruction.
                angle = self.escape_attempt * 2.4
                heading = complex(cos(angle), sin(angle))
                self.direction = max(f.rays, key=lambda r:
                    min(12, f.rays[r]) + 10 * (r * heading.conjugate()).real)
            self.escape_attempt += 1
            for p,z,_,options in self.nodes:
                if abs(p-f.pos) < 65:
                    options.clear()
            self.escape_until = f.tick+2200
            self.search_since = f.tick
            self.leg = None
            self.route.clear()
            return self.direction*6, -1, 'leave loop'
        if self.leg and abs(self.leg-f.pos) > 4 and f.tick < self.turn:
            return self.leg-f.pos, -1, 'search'
        if self.leg and 6 < abs(self.leg-f.pos) < 32:
            self.failed[cell(self.leg)] += 1
            self.route.clear()
        current = self.record(f)
        while self.route and abs(self.route[0]-f.pos) < 6:
            self.route.pop(0)
        if self.route and abs(self.route[0]-f.pos) < 34:
            self.leg = self.route.pop(0)
            self.turn = f.tick + 1600
            return self.leg-f.pos, -1, 'backtrack'
        self.route.clear()
        queue = deque([(current, [])])
        seen = {current}
        self.leg = None
        while queue:
            index, path = queue.popleft()
            origin, height, neighbors, choices = self.nodes[index]
            choices.difference_update([p for p in choices if self.failed[cell(p)] or
                any(abs(p-q)<13 and abs(height-h)<20 for q,h,_,_ in self.nodes)])
            if choices:
                if not path:
                    self.leg = max(choices, key=lambda p: abs(p-f.pos)+
                                   .45*((p-f.pos)*self.direction.conjugate()).real)
                    choices.remove(self.leg)
                else:
                    self.leg = self.nodes[path[0]][0]
                    self.route = [self.nodes[k][0] for k in path[1:]]
                break
            for k in sorted(neighbors):
                if k not in seen and self.failed[cell(self.nodes[k][0])] < 2:
                    seen.add(k)
                    queue.append((k, path+[k]))
        if self.leg is None or abs(self.leg-f.pos) < 3:
            self.leg = f.pos + self.explore(f, 0j)*2
        v = self.leg-f.pos
        self.direction = v/max(1,abs(v))
        self.turn = f.tick + 1450
        return v, -1, 'search'

    def decide(self, f):
        self.now = f.tick
        if 'barbarian' not in f.hero.lower():
            return 0j, -1, 'unexpected hero'
        progress = (f.world, tuple(f.quests))
        if self.progress != progress:
            if self.world != f.world:
                self.visits.clear()
                self.trail.clear()
                self.nodes.clear()
                self.route.clear()
                self.scanned.clear()
                self.search_since = f.tick
                self.escape_until = 0
                self.breadcrumbs.clear()
                self.failed.clear()
                self.leg = None
                self.stash = None
                self.doors.clear()
                self.crossing = None
                self.sightings.clear()
                self.passages.clear()
                self.probed.clear()
                self.retrace.clear()
                self.retry_at = f.tick + 90000
                self.containers.clear()
                self.world = f.world
                self.entry = f.pos
            self.last_zone = f.pos
            self.zone_time = f.tick
            self.bypass_until = 0
            self.progress = progress
            self.avoid.clear()
            self.detour_until = 0
            self.anchor, self.last_move = f.pos, f.tick
        if not f.alive:
            if self.dead_since is None:
                self.dead_since = f.tick
            ready = f.revive or f.tick - self.dead_since > 8000
            return 0j, self.pulse('revive', 3, 2200) if ready else -1, 'dead'
        if self.dead_since and self.trail:
            self.resume(f, self.trail)
        self.dead_since = None
        if (self.chapter and f.zone in ('trOUT_Town', 'caOUT_RefugeeCamp') and
                any(q[:3] in ((136656,8,1), (57339,14,1)) for q in f.quests) and
                any(a.name=='Hub_CaravanLeader' and abs(a.pos-f.pos)<9 for a in f.actors)):
            self.idle_since = f.tick
            return 0j, self.pulse('travel',0,700), 'accept caravan travel'
        if f.dialog:
            self.idle_since = f.tick
            return 0j, self.pulse('dialog', 1, 400), 'conversation'
        if self.inventory:
            if f.tick < self.inventory_at:
                return 0j, -1, 'wait for inventory'
            button, label = self.inventory.pop(0)
            if button is None:
                row = self.inspect(self.folder, weapon=True)
                if row is not None:
                    self.inventory = ([(0, 'select main hand')] + [(15, 'next weapon')] * row +
                                      [(0, 'equip weapon upgrade'), (1, 'leave weapons'),
                                       (1, 'close inventory')])
                    button, label = -1, 'weapon comparison'
                else:
                    self.inventory = [(1, 'close inventory')]
                    button, label = -1, 'no weapon upgrade'
            self.inventory_at = f.tick + 500
            self.idle_since = f.tick
            return 0j, button, label
        # Detect actual displacement independently of menu and steering retries.
        # A short right-stick dodge can escape a chair that traps walking.
        if (self.roll_anchor is None or abs(self.roll_anchor-f.pos) > 5
                or self.vendor or any(a.kind == 'E' for a in f.actors)):
            self.roll_anchor, self.roll_at = f.pos, f.tick + 18000
            self.roll_index = 0
        if self.folder and f.tick >= self.roll_at:
            commands = ('RSDOWN', 'RSRIGHT', 'RSUP', 'RSLEFT')
            stick = commands[self.roll_index % len(commands)]
            self.roll_index += 1
            self.roll_at = f.tick + 3000
            with (self.folder / 'buttons').open('a') as out:
                print(stick + '@0.18', file=out)
            return 0j, -1, 'dodge ' + stick
        # Context interactions may open an adjacent banner or artisan UI.
        # A motionless hero for several seconds is a cue to cancel and retry.
        if not self.stationary or abs(f.pos-self.stationary)>2:
            self.stationary, self.idle_since = f.pos, f.tick
        if not self.vendor and f.tick-self.idle_since > 7500 and not any(
                a.kind == 'E' and abs(a.pos-f.pos)<12 for a in f.actors):
            self.menu_until = f.tick + 1600
            self.idle_since = f.tick
            self.pending = 0
            self.equipping = self.choice = None
        if f.tick < self.menu_until and not self.vendor:
            return 0j,self.pulse('close menus',1,420),'close menus'
        if f.hp < .48 and f.potion >= 0 and self.pulse('potion', f.potion, 2000) >= 0:
            return 0j, f.potion, 'potion'
        if abs(f.pos - self.anchor) > 2:
            self.anchor, self.last_move = f.pos, f.tick
        if f.hp < .36 and f.rays:
            threats = [a.pos for a in f.actors if a.kind == 'E' and abs(a.pos-f.pos) < 24]
            if threats and f.tick-self.last_move < 1300:
                if f.tick >= self.flee:
                    def safety(ray):
                        distance = min(20, f.rays[ray])
                        clearance = min(abs(f.pos+distance*ray-p) for p in threats)
                        return distance + clearance + 5*(ray*self.direction.conjugate()).real
                    self.direction = max(f.rays, key=safety)
                    self.flee = f.tick + 450
                return 6*self.direction, -1, 'evade until healed'
        if f.tick - self.last_visit > 500:
            self.visits[cell(f.pos)] += 1
            if not self.trail or abs(self.trail[-1] - f.pos) > 5:
                self.trail.append(f.pos)
            self.last_visit = f.tick
            self.record(f)

        step = next((q[1] for q in f.quests if q[0] == 87700 and q[2] == 1), None)
        cain = next((q[1] for q in f.quests if q[0] == 72095 and q[2] == 1), None)
        smith = next((q[1] for q in f.quests if q[0] == 72221 and q[2] == 1), None)
        king = next((q[1] for q in f.quests if q[0] == 72061 and q[2] == 1), None)
        if self.reenter is not None and king == 6:
            if f.world == self.reenter and not self.vendor:
                self.reenter = None
            elif not self.vendor:
                king = 30 if f.pos.real > 2500 else 28 if f.pos.real > 1000 else 3
        if self.chapter and any(q[0]==136656 for q in f.quests):
            self.checked_weapon = self.chapter.reviewed = f.level
            self.chapter.trained = True
        if (self.folder and (king in (6, 44, 66) or self.chapter) and f.level > self.checked_weapon
                and not self.pending and not self.vendor and f.hp > .8
                and not any(a.kind == 'E' for a in f.actors)):
            self.checked_weapon = f.level
            self.inventory = [(None, 'inspect weapons')]
            self.inventory_at = f.tick + 900
            return 0j, 10, 'check main hand'
        if king == 19:
            f.marker = 255+300j if f.pos.imag>315 else 340+263j
        if king == 21:
            f.marker = 340+307j
        if king == 58:
            x, y = f.pos.real, f.pos.imag
            f.marker = 340+424j if y>435 else 255+425j if x>270 and y>405 else 255+300j
        if king == 66 and abs(self.entry - (1064+496j)) < 40:
            # The Royal Crypts have a fixed central aisle. Regain it after
            # fights in the side rooms and follow it past the broken door.
            x, y = f.pos.real, f.pos.imag
            if x > 1010 and y < 560:
                f.marker = 1060+580j
            elif x < 368:
                f.marker = 337+493j
            elif 480 < x < 575:
                # Rubble blocks the direct approach. Take the gated side hall.
                if x > 529:
                    f.marker = 550+490j if y < 547 or abs(x-550)<7 else 550+560j
                    if y < 497:
                        f.marker = 508+490j
                elif y < 551:
                    f.marker = 508+490j if x > 514 and y < 500 else 508+553j
                else:
                    f.marker = 494+575j if y < 568 else 457+575j
            elif abs(y-578) > 19:
                f.marker = complex(x, 578)
            else:
                f.marker = 334+577j
        if king == 16:
            f.marker = 343+484j
        if king == 30 and self.folder and not self.shopped and not self.vendor and self.reenter is None:
            self.shopped = True
            self.vendor = 'shop'
            self.offers = [-.84-1.16j, 1.6-.3j]  # chest, belt
        fighting_butcher = (f.zone == 'trDun_ButchersLair_02'
                            and any(q[:3] == (72801, 7, 1) for q in f.quests))
        full = self.junk and f.free is not None and f.free <= 4 and not fighting_butcher
        if (king in (6, 44, 66) or self.chapter) and not self.vendor and (full or (king == 6 and self.roll_index >= 5)):
            if self.roll_index >= 5:
                self.traps.append((f.world, f.pos))
                self.reenter = f.world
            self.vendor = 'outbound'
            self.return_entry = None if abs(f.pos-(2950+2790j)) < 220 else self.entry
            self.saved_search = (self.nodes, self.scanned, self.trail, self.visits)
            self.nodes, self.scanned, self.trail, self.visits = [], set(), [], Counter()
            self.breadcrumbs.clear()
        if self.vendor and not any(a.kind == 'E' and abs(a.pos-f.pos)<32 for a in f.actors):
            return self.sell(f)
        if king in (6,44) or cain == 11:
            for a in f.actors:
                if a.kind == 'E':
                    self.sightings.setdefault(a.ident, (a.pos, a.z))
                if 'WoodDoor' in a.name:
                    self.passages.add((a.pos, a.z))
            if f.tick >= self.retry_at and not self.retrace:
                self.retry_at = f.tick + 90000
                self.revisit_passage(f)
            for a in f.actors:
                if a.kind == 'G' and 'WoodDoor' in a.name and f.tick > self.ignore_doors:
                    self.doors[a.pos] = (a.z, f.tick)
            self.doors = {p:v for p,v in self.doors.items()
                          if f.tick-v[1] < 120000 and abs(p-f.pos)>12}
            if not f.marker and self.doors and f.tick > self.ignore_doors:
                f.marker = min(self.doors, key=lambda p:abs(p-f.pos)+abs(self.doors[p][0]-f.z))
        if king == 44 and self.stash and ('hire' not in self.last_press or f.tick-self.last_press['hire']>2000 and f.tick-self.idle_since>1700):
            return 0j, self.pulse('hire',0,1500),'recruit templar'
        if king == 44 and self.stash and self.entry.imag > f.pos.imag + 265 and f.pos.real < self.entry.real-330 and f.z < -15:
            x,y=(f.pos-self.entry).real,(f.pos-self.entry).imag
            if f.z < -40:
                f.marker = self.entry-410-410j
            elif x < -445 and y < -353:
                f.marker = self.entry-469-340j
            elif x < -425:
                f.marker = self.entry-411-350j
            else:
                f.marker = self.entry-410-410j
        if king == 42:
            # The two branches beyond the stash can swap. Only the waypoint
            # itself identifies the dead end. Release steering after the fork.
            origin = self.stash - 152 + 415j if self.stash else self.entry
            for a in f.actors:
                if a.name == 'Waypoint':
                    self.waypoints['cathedral fork'] = a.pos
            waypoint = self.waypoints.get('cathedral fork')
            started = self.last_press.setdefault('fork', f.tick)
            if waypoint is not None and f.tick - started < 150000:
                if waypoint.real < origin.real - 60:
                    route = [origin-40-430j, origin-40-475j, origin+19-475j,
                             origin+19-580j, origin+19-662j, origin-70-668j, origin-126-668j]
                else:
                    route = [origin+20-470j, origin-40-463j, origin-42-425j,
                             origin-143-430j, origin-252-430j]
                f.marker = self.follow(f, 'leave waypoint', route) or f.marker
            elif waypoint is None and self.stash and f.tick - started < 65000:
                f.marker = self.follow(f, 'past stash', [
                    origin+30-429j, origin+21-477j, origin+20-580j, origin+20-660j,
                    origin-70-668j, origin-126-668j]) or f.marker
        if king == 40:
            self.stash = next((a.pos for a in f.actors if a.name == 'TemplarIntro_Stash'), self.stash)
            f.marker = self.stash or self.entry+152-415j
        if king == 40 and f.z > -7:
            # In the prison room the upper gallery leads to the far hallway.
            local = f.pos-self.entry
            if local.imag > -340:
                if local.imag > -245:
                    f.marker = self.entry + (90 if local.real > 20 else -50) - 267j
                else:
                    f.marker = self.entry + 20 - (275j if abs(local.real-20)>12 else 375j)
        if king in (30, 28, 3):
            f.marker = 2982+2835j if f.pos.real > 2500 else 1426+2850j if f.pos.real > 1000 else (115+229j if abs(f.pos.imag-229)>13 and f.pos.real > 70 else 8+229j)
        seek_cain = any(q[0] == 72221 and q[2] == 2 for q in f.quests) and not any(
            q[2] == 1 or q[0] == 72061 for q in f.quests)
        if seek_cain:
            f.marker = 3020+2805j if f.pos.imag<2775 else 2947+2793j
        if smith == 54 and f.pos.real < 2000:
            return 0j, self.pulse('town portal', 14, 7500), 'town portal'
        if smith in (59, 61):
            x, y = f.pos.real, f.pos.imag
            f.marker = (400+580j if x>370 and abs(y-580)>10 else
                        325+580j if x>335 else 255+580j)
        if smith == 43 and f.pos.real > 2000:
            f.marker = 2791+2621j
        if smith in (43, 51) and f.pos.real < 300:
            x,y=f.pos.real,f.pos.imag
            f.marker = 140+150j if x > 148 or y>160 else 54+144j
        cemetery = smith == 37 and f.pos.real > 1750 and f.pos.imag > 1550
        if smith == 37 and not cemetery and any(a.name=='Dungeon_Stone_Portal' and abs(a.pos-f.pos)<8 for a in f.actors):
            self.crypt_exit = True
            return 0j,self.stone(f),'return from dead end'
        if cemetery and self.crypt_exit and all(abs(f.pos-p)>16 for p in self.crypts):
            self.crypts.append(f.pos)
            self.crypt_exit = False
        if smith == 37 and not cemetery:
            self.crypt_exit = True
        if cemetery:
            patrol = [2170+1827j, 2165+1940j, 2070+1940j, 2090+1860j,
                      2060+1800j, 2030+1760j, 2120+1800j, 2170+1827j, 2234+1794j]
            if f.tick - self.changed > 10000 or abs(f.pos-patrol[self.patrol]) < 9:
                if self.changed:
                    self.patrol = (self.patrol+1) % len(patrol)
                self.changed = f.tick
            f.marker = patrol[self.patrol]
            if self.patrol == 1 and f.pos.imag < 1911:
                f.marker = 2140+1880j if f.pos.real > 2150 else 2140+1940j
        if smith == 25:
            x,y=f.pos.real,f.pos.imag
            if abs(f.pos-(2870+2503j)) < 10 and any('Portal_Ladder' in a.name for a in f.actors):
                return 0j,self.pulse('bridge',0,700),'cross bridge'
            if y>2450:
                f.marker = 2867+2420j
            elif x < 2400:
                f.marker = (2360+1770j if x<2350 and y<1810 else 2360+1930j) if y<1850 else 2130+1870j
            elif y>2220:
                f.marker = 2820+2180j
        if smith == 45:
            f.marker = 178+150j if f.pos.imag < 125 and f.pos.real > 140 else 61+139j
        if smith == 35:
            x,y=f.pos.real,f.pos.imag
            if x < 350:
                f.marker = 178+149j if x<166 else 180+55j
            else:
                f.marker = 2905+2604j if x<2895 and y>2580 else 2869+2535j
        if smith == 54:
            f.marker = 2936+2843j
        if smith == 41:
            x,y=f.pos.real,f.pos.imag
            if y > 2775:
                f.marker = 2950+2808j if x<2940 else 3023+2810j if x<3017 else 3021+2740j
            else:
                f.marker = 3000+2710j if x>3005 else 2940+2610j
        if cain == 7:
            f.marker = (92+144j if f.pos.imag < 138 else 69+141j) if f.pos.real < 200 else 2982+2835j
        if cain == 28:
            f.marker = 1980+2788j if f.pos.real > 1995 else 1942+2792j
        if cain == 49 and f.pos.real > 1900:
            f.marker = 1950+2790j if f.pos.real > 1955 else 1890+2790j
        if cain == 49 and f.pos.real <= 1900:
            f.marker = 1800+2790j if f.pos.real > 1830 else 1780+2940j
        if cain in (51, 43):
            f.marker = 70+103j if f.pos.real < 300 else 1771+2917j
        if cain == 47:
            if f.pos.real < 300:
                f.marker = self.follow(f, 'leave cellar', [81+100j, 109+87j, 140+73j]) or 161+50j
            else:
                f.marker = self.follow(f, 'cathedral', [1745+2929j,1665+2919j,1644+2832j,
                    1661+2776j,1612+2724j,1556+2711j]) or 1503+2722j
        if cain == 11:
            self.cain_portal = next((a.pos for a in f.actors if 'Boss_Portal_CainIntro' in a.name), self.cain_portal)
            if self.cain_portal and f.z > -40 and abs(self.cain_portal-f.pos)<160:
                p = self.cain_portal
                f.marker = self.follow(f,'library',[p-70-30j,p-70-100j,p+47-80j,p+51-50j,p+40+20j])
        if cain == 15:
            f.marker = 165+232j if f.z > 15 and f.pos.real > 172 else 119+215j
        if cain == 17:
            f.marker = 121+164j
        if cain == 19:
            f.marker = 90+231j if f.z < -3 else 71+158j
        if cain in (19,32) and f.pos.real > 1000:
            f.marker = 2945+2800j if f.pos.real > 2600 else (1660+2720j if f.pos.real > 1620 and f.pos.imag > 2740 else 1510+2720j if f.pos.real > 1530 else (1470+2780j if f.pos.real>1485 else 1479+2850j))
        if cain == 23:
            f.marker = 1426+2716j
        if cain == 39:
            f.marker = 1776+2929j if f.pos.real > 1778 or f.pos.imag > 2932 else 1730+2929j
        if step == 66:
            f.marker = complex(2843, 2946)
        inn = f.pos.real < 225
        if step == 42 and not inn:
            f.marker = complex(2840, 2932) if f.pos.imag > 2934 else complex(2994, 2782)
        if step in (42, 66) and f.pos.real > 2900 and f.pos.imag > 2900:
            f.marker = 3000+2975j if f.pos.real > 3005 else 2890+2970j
        if step == 50:
            f.marker = 72+123j if inn else (((2950+2808j if f.pos.imag > 2820 else 2890+2808j) if f.pos.real > 2910 else 2850+2840j) if f.pos.real > 2860 else 2841+2934j)

        if step == 60:
            f.marker = 2778+2914j
        if step == 27 and f.pos.real > 2380 and f.pos.imag > 2800:
            f.marker = 2470+2878j if f.pos.real > 2490 else 2350+2804j
        if step == 27 and f.pos.imag > 2590 and f.pos.real < 2150:
            f.marker = 2020+2770j if f.pos.imag < 2760 else None
        if step == 55:
            if f.pos.real < 2600:
                f.marker = 1977+2788j
            elif f.pos.real > 2910:
                f.marker = 2950+2808j if f.pos.imag > 2820 else 2890+2808j
            elif f.pos.real > 2860:
                f.marker = 2850+2840j
            else:
                f.marker = 2841+2934j
        if not f.quests and f.level == 1 and f.pos.real>2750 and not f.marker:
            f.marker = self.follow(f, 'road', [3066+2920j, 3015+2970j, 2904+2968j, 2844+2940j])
        if step == 27:
            f.marker = self.follow(f, 'queen', [
                2729+2878j, 2652+2857j, 2575+2889j, 2490+2880j, 2398+2836j,
                2361+2786j, 2374+2724j, 2401+2667j, 2318+2626j, 2296+2546j,
                2354+2533j, 2317+2455j, 2260+2423j, 2130+2441j, 2071+2494j,
                2019+2515j, 2006+2584j, 1990+2645j, 1989+2690j, 2021+2755j])
        if smith == 25 and f.pos.imag < 2450:
            f.marker = self.follow(f, 'hollow', [
                2870+2384j, 2854+2316j, 2821+2231j, 2805+2169j, 2801+2092j,
                2774+2016j, 2711+1953j, 2685+1904j, 2641+1870j, 2609+1930j,
                2552+1912j, 2497+1923j, 2437+1863j, 2384+1833j, 2351+1877j, 2250+1866j])
        arena = step == 50 and 225 < f.pos.real < 600
        if arena:
            f.marker = 359+451j

        if self.chapter:
            command = self.chapter.plan(self, f)
            if command:
                return command

        def loot_slot(a):
            name = a.name.lower()
            if 'Mace_norm' in a.name and cain == 47:
                return 'weapon'
            if name.startswith(('twohanded', 'sword_norm_', 'mightyweapon_1h_norm_', 'axe_norm_', 'mace_norm_', 'dagger_norm_', 'spear_norm_')):
                return 'upgrade'
            if '_norm_' in name:
                return next((slot for slot in ('pants', 'chest', 'glove', 'boot', 'helm',
                             'belt', 'bracer', 'shoulder', 'shield') if name.startswith(slot)), None)

        def container(a):
            return a.kind == 'G' and (
                a.name.startswith('LootType3_') or 'ArmorRack' in a.name or
                'WeaponRack' in a.name or a.name.lower().endswith(('_chest', '_chest_01')))

        def priority(a):
            if arena and 'Portal' in a.name:
                return -90
            d = abs(a.pos - f.pos)
            if cain == 23 and 'Portal' in a.name and d < 27:
                return -100
            if f.tick < self.ignore_doors and 'WoodDoor' in a.name:
                return 999
            if self.avoid.get(a.ident, 0) > f.tick or abs(a.z - f.z) > 9:
                return 999
            if self.chapter:
                score = self.chapter.priority(self, f, a, d)
                if score is not None:
                    return score
            if king == 42 and a.kind == 'E' and a.name == 'Adventurer_D_TemplarIntroUnique':
                return d - 155
            if king == 21 and a.kind == 'E' and a.name == 'SkeletonKing':
                return d-155
            if king == 21 and a.kind != 'E' and 'Globe' not in a.name:
                return 999
            if king == 40 and a.name == 'TemplarIntro_Stash':
                return d - 95
            if king == 37 and a.kind == 'E' and 'Cultist' in a.name:
                return d-165
            if a.kind == 'E' and ('Summoner' in a.name or 'SummoningMachine' in a.name) and d < 55 and f.hp > .4:
                return d - 158
            if a.kind == 'E' and 'ZombieFemale' in a.name and d < 20:
                return d - 120
            if a.kind == 'E' and d < 17:
                return d - 100
            if step == 42 and ('Leah' in a.name or (not inn and 'IconDoor' in a.name and abs(a.pos - (2994+2782j)) < 10)):
                return d - 90
            if step == 55 and ('Waypoint_OldTristram' in a.name or 'CaptainRumfoord' in a.name):
                return d - 90
            if step == 50 and ('CaptainRumfoord' in a.name or
                               (inn and 'IconDoor' in a.name and a.pos.imag > 100)):
                return d - 90
            if cemetery and 'Portal_ArchTall' in a.name and all(abs(p-a.pos)>15 for p in self.crypts):
                # At the fenced entrance the opening is to the west.
                if abs(a.pos-(2176+1940j)) < 8 and f.pos.imag < 1910 and f.pos.real > 2160:
                    return 999
                return d-95
            if smith == 37 and not cemetery and 'Portal' in a.name and abs(a.pos-self.entry)>35:
                return d-85
            if smith == 43 and ('Portal_Square_Orange' in a.name or 'CellarDoor_Breakable' in a.name):
                return d - 95
            if smith == 35 and a.name == 'trOut_NewTristram_Gate_Town_NW':
                return d-95
            if smith == 35 and f.pos.real < 350 and 'Portal' in a.name:
                return d-100
            if smith == 45 and a.name == 'PT_Blacksmith_NonVendor':
                return d-100
            if smith in (41, 54) and a.kind == 'N':
                expected = 'PT_Blacksmith_NonVendor' if smith == 41 else 'PT_Blacksmith'
                return d-90 if a.name == expected else 999
            if step in (42, 50) or 'PVP' in a.name:
                return 999
            if d < 40 and container(a):
                # Replication may assign a new ID to the same rack across a wall.
                # Limit optional detours, but still use it if we reach its room.
                started = self.containers.get(a.pos)
                if started is not None and f.tick - started > (9000 if d < 9 else 5000):
                    return 999
                return d - 42
            if d < 29 and loot_slot(a) and not any(
                    w == f.world and abs(p-a.pos) < 24 for w,p in self.traps):
                return d - 45
            if 'PowerGlobe' in a.name and 1.5 < d < 14:
                return d - 70
            if 'HealthGlobe' in a.name and f.hp < .75 and d < 20:
                return d - 105
            if step == 27 and 'ZombieFemale' in a.name and a.kind == 'E':
                return d - 80
            if cain in (41, 43, 51) and f.pos.real > 1000 and 'Portal' in a.name and 'Cellar' in a.name:
                return d - 90
            if cain == 47 and f.pos.real < 300:
                if 'Mace_norm' in a.name:
                    return d - 200
                if 'Portal' in a.name:
                    return d - 90
                return 999
            if cain == 23 and 'Portal' in a.name:
                return d - 90
            if cain in (19,32) and f.pos.real > 1000:
                if ('Waypoint' in a.name and f.pos.real < 2600) or 'Leah' in a.name:
                    return d - 95
                return 999
            if cain == 19:
                return d - 90 if 'Portal' in a.name else 999
            if cain == 7:
                if ('IconDoor' in a.name and f.pos.real < 200 and f.pos.imag >= 138) or a.name == 'Waypoint_Town':
                    return d - 95
                return 999
            if (cain == 11 or smith == 37 or king in (6, 40, 42, 44, 66)) and a.kind == 'G' and ('Barricade' in a.name or 'Door' in a.name) and d < 65:
                return d - 30
            if cain == 11 and 'Boss_Portal_CainIntro' in a.name:
                return d - 90
            if king in (30, 28, 3):
                if f.pos.real < 1000:
                    return d-95 if 'Sealed_Door' in a.name or ('Portal' in a.name and a.pos.real < 30) else 999
                return d-95 if a.name == 'Waypoint_Town' or 'Portal_ArchTall' in a.name else 999
            if king == 16 and a.name == 'Boss_Portal_SkeletonKing':
                return d - 100
            if king in (6, 44, 66) and 'Portal' in a.name and abs(a.pos-self.entry) > 40:
                return d-90
            if seek_cain:
                return d-85 if a.name == 'Cain' else 999
            if 'Shortcut' in a.name:
                return 999
            if a.quest:
                return d - 65
            if a.kind == 'E' and d < (60 if step in (60, 66) else 32):
                return d - 20
            if a.kind == 'G' and d < 10 and 'Portal' not in a.name and ('door' in a.name.lower() or 'gate' in a.name.lower()):
                return d
            return 999

        actor = min(f.actors, key=priority, default=None)
        if actor and priority(actor) == 999:
            actor = None
        if actor and container(actor):
            self.containers.setdefault(actor.pos, f.tick)
        goal = actor.pos if actor else f.marker
        delta = goal - f.pos if goal is not None else 0j
        # A target across a wall can interrupt exploration every frame.
        # Spend a bounded interval searching for an alternate approach.
        if abs(f.pos-self.last_zone)>32:
            self.last_zone, self.zone_time = f.pos, f.tick
        if f.hold and f.marker is not None and abs(f.marker-f.pos) < 15:
            self.zone_time = f.tick  # we are to stand here
        if f.tick-self.zone_time>22000 and not (actor and actor.kind=='E' and abs(delta)<10):
            self.zone_time = f.tick
            self.bypass_until = f.tick + 6500
            self.route.clear()
            self.leg = None
        if f.tick<self.bypass_until and not (actor and actor.kind=='E' and abs(delta)<15):
            return self.frontier(f)
        if actor and 'WoodDoor' in actor.name and self.visits[cell(f.pos)] >= 4 and abs(delta)>25:
            self.ignore_doors = f.tick+5700
            self.route.clear()
            self.leg = None
            # Follow the wall to a corner instead of pushing across it.
            if abs(delta.imag)>abs(delta.real):
                tangent = 1 if delta.real<0 else -1
                normal = 1j if delta.imag>0 else -1j
            else:
                tangent = 1j if delta.imag<0 else -1j
                normal = 1 if delta.real>0 else -1
            self.route = [f.pos+tangent*i for i in (18,36,54,72)]
            self.route += [self.route[-1]+normal*i for i in (18,36)]
            self.search_since = f.tick
            return self.frontier(f)
        if actor and 'PowerGlobe' in actor.name:
            return delta, -1, 'collect globe'
        if actor and cain == 23 and 'Portal' in actor.name and abs(delta) < 27:
            return 0j, self.pulse('enter', 0, 800), 'enter cathedral'
        if actor and (actor.kind == 'E' or 'Breakable' in actor.name or 'Barricade' in actor.name) and abs(delta) < (
                17 if actor.kind == 'G' or any(n in actor.name for n in BARRED) else 10):
            self.last_move = f.tick
            attack = 0
            if f.level >= 4 and abs(delta) < 8 and (
                    f.tick - self.last_press.get('stomp', -20000) < 300 or self.pulse('stomp', 3, 12500) == 3):
                attack = 3
            elif f.level >= 2 and abs(delta) < 8 and (
                    f.tick - self.last_press.get('hammer', -10000) < 420 or self.pulse('hammer', 9, 2600) == 9):
                attack = 9
            # One that never dies is out of reach (behind bars, under the floor): leave it for now.
            first, last = self.fought.get(actor.ident, (f.tick, f.tick))
            first = f.tick if f.tick - last > 12000 else first  # stepping back between swings is still the one fight
            self.fought[actor.ident] = first, f.tick
            if f.tick - first > 60000 and not actor.quest and not any(n in actor.name for n in ('Boss', 'Unique', *WIDE_NAMES)):
                self.avoid[actor.ident] = f.tick + 200000
            return delta if abs(delta) > 3 else 0j, attack, 'fight ' + actor.name
        if self.drop and f.tick - self.drop[1] < 1200 and not any(a.ident == self.drop[0] for a in f.actors):
            self.drop = None
            self.pending = 1
            self.compare_at = f.tick + 450
            return 0j, -1, 'loot received'
        if self.pending and self.folder:
            if f.tick < self.compare_at:
                return 0j, -1, 'wait for loot'
            if self.choice is not None:
                action, reason = self.choice
                self.choice = None
                self.pending -= 1
                self.equipping = None
                self.compare_at = f.tick+850
                if action == 3:
                    self.junk += 1
                return 0j, action, reason
            if not self.equipping:
                self.equipping = f.tick
                self.compare_at = f.tick+550
                return 0j, 13, 'inspect recent loot'
            scores = self.inspect(self.folder)
            if scores is None and self.skips < 5:
                self.skips += 1
                self.equipping = None
                return 0j,-1,'skip non-gear'
            self.skips = 0
            self.choice = gear_choice(scores)
            return 0j, -1, f'comparison {scores}'
        # Opening a door removes its actor. Keep walking through it instead
        # of immediately replanning back into the room we just searched.
        if self.crossing:
            door, beyond, until = self.crossing
            if f.tick >= until or abs(f.pos-beyond) < 6:
                self.crossing = None
            elif actor is None and not any(a.pos == door for a in f.actors):
                return beyond-f.pos, -1, 'cross opened door'
        if self.retrace and (actor is None or 'WoodDoor' in actor.name):
            while self.retrace and abs(self.retrace[0]-f.pos) < 6:
                self.retrace.pop(0)
                self.leg_since = f.tick
            if self.retrace:
                distance = self.retrace[0] - f.pos
                if (abs(distance) < 42 or len(self.retrace) == 1) and f.tick - self.leg_since < 4000:
                    return distance, -1, 'revisit passage'
                self.retrace.clear()
        if self.chapter and actor is None and goal is None:
            return self.frontier(f)
        if smith == 37 and not cemetery and actor is None and abs(self.entry-(158+69j)) < 15:
            target = 158+149j if f.pos.imag < 139 and f.pos.real > 125 else 6+149j
            return target-f.pos, -1, 'cross second crypt'
        if smith == 37 and not cemetery and actor is None:
            return self.frontier(f)
        if king in (6, 40, 42, 44, 66) and actor is None and not goal:
            return self.frontier(f)
        if cain == 11 and actor is None and not goal:
            x,y=f.pos.real,f.pos.imag
            if f.z < -42 and any('Boss_Portal_CainIntro' in a.name for a in f.actors):
                return self.cain_portal-f.pos, -1, 'approach passage'
            return self.frontier(f)
        if f.tick < self.detour_until:
            return self.direction * 6, -1, 'detour'
        if f.tick - self.last_move > 2300:
            if actor:
                self.avoid[actor.ident] = f.tick + 6000
            if goal in self.doors:
                self.ignore_doors = f.tick+12000
                self.leg = None
                self.route.clear()
                self.last_move = f.tick
                return 0j,0,'clear obstruction'
            # The static mesh omits dynamic props. Vary the escape heading.
            self.direction = self.explore(f, -delta) / 6
            stuck = (f.world, cell(f.pos))
            self.stalls[stuck] += 1
            if self.stalls[stuck] > 1 and f.rays:
                phase = self.stalls[stuck]*2.4
                heading = complex(cos(phase), sin(phase))
                self.direction = max(f.rays, key=lambda r: min(16, f.rays[r]) +
                                     11*(r*heading.conjugate()).real)
            if not abs(delta):
                phase = (f.tick // 1000) % 8 * pi / 4
                self.direction = complex(cos(phase), sin(phase))
            self.detour_until = f.tick + 850 + 250*(self.stalls[stuck]%4)
            self.last_move = f.tick
            return self.direction * 6, -1, 'unstick'
        if actor and abs(delta) < (3 if 'Waypoint' in actor.name else REACH.get(actor.name, 9 if actor.kind == 'G' else 6)):
            if 'WoodDoor' in actor.name and abs(delta) > 2:
                normal = max((1,-1,1j,-1j), key=lambda r: (r*delta.conjugate()).real)
                self.crossing = actor.pos, actor.pos + normal*26, f.tick + 4200
            if loot_slot(actor):
                self.drop = actor.ident, f.tick
            return delta if abs(delta) > 3 else 0j, self.pulse('use', 0, 550), 'use ' + actor.name
        if abs(delta) >= 3:
            return delta, -1, 'approach ' + (actor.name if actor else 'marker')
        if step == 66:
            return 0j, -1, 'defend gate'
        if smith == 25:
            delta = -1-1j
        if step == 27:
            delta = -.6 - 1j
        if f.tick >= self.turn:
            self.direction = self.explore(f, delta) / 6
            self.turn = f.tick + 520
        return self.direction * 6, -1, 'explore'



    def sell(self, f):
        town = abs(f.pos - (2950+2790j)) < 220
        if self.vendor == 'outbound':
            if not town:
                return 0j, self.pulse('vendor portal',14,7500), 'town portal'
            if self.reenter is not None:
                self.vendor = None
                self.return_entry = None
                return 0j, -1, 'recover via waypoint'
            self.vendor = 'shop'
        if self.vendor == 'shop':
            # Go around the inn before approaching the stall.
            if f.pos.imag < 2765 and f.pos.real > 2930:
                target = 3006+2712j if f.pos.real < 2997 and f.pos.imag < 2730 else 3018+2795j
                return target-f.pos, -1, 'round inn'
            if f.pos.real > 2950 and f.pos.imag < 2796:
                return 2935+2810j-f.pos, -1, 'cross town square'
            merchant = next((a for a in f.actors if 'Vendor_Miner_InTown' in a.name), None)
            target = merchant.pos if merchant else 2894+2780j
            if abs(target-f.pos) > 5:
                return target-f.pos, -1, 'approach merchant'
            self.sale_at = f.tick
            self.vendor = 'trade'
            return 0j, 0, 'talk to merchant'
        if self.vendor == 'trade' and self.offers and f.tick-self.sale_at>1300:
            self.vendor = 'browse'
            self.sale_at = f.tick
        if self.vendor == 'browse':
            if f.tick-self.sale_at < 600:
                return self.offers[0], -1, 'browse armor'
            self.offers.pop(0)
            self.vendor = 'select' if self.inspect(self.folder, shop=True) else 'next'
            return 0j,-1,'check price list'
        if self.vendor == 'select':
            self.vendor = 'buy'
            self.sale_at = f.tick
            return 0j,0,'select armor'
        if self.vendor == 'buy' and f.tick-self.sale_at > 750:
            self.vendor = 'back'
            self.sale_at = f.tick
            return 0j,0,'buy armor upgrade'
        if self.vendor == 'back' and f.tick-self.sale_at > 800:
            self.vendor = 'next'
            self.sale_at = f.tick
            return 0j,1,'back to category'
        if self.vendor == 'next' and f.tick-self.sale_at > 650:
            self.vendor = 'browse' if self.offers else 'trade'
            self.sale_at = f.tick
            return 0j,-1,'browse next'
        if self.vendor == 'trade' and f.tick-self.sale_at>1300:
            self.vendor = 'sell'
            self.sale_at = f.tick
            return 0j, 7, 'switch to sell'
        if self.vendor == 'sell' and f.tick-self.sale_at>900:
            self.vendor = 'sold'
            self.sale_at = f.tick
            return 0j, 5, 'sell marked junk'
        if self.vendor == 'sold' and f.tick-self.sale_at>900:
            self.vendor = 'return' if self.return_entry is not None else None
            self.junk = 0
            self.sale_at = f.tick
            return 0j, 1, 'close shop'
        if self.vendor == 'return' and f.tick-self.sale_at>900:
            if not town:
                self.entry = self.return_entry
                self.return_entry = None
                self.nodes, self.scanned, self.trail, self.visits = self.saved_search
                self.breadcrumbs.clear()
                self.vendor = None
                return 0j,-1,'resume campaign'
            portal = next((a for a in f.actors if a.name == 'hearthPortal'), None)
            target = portal.pos if portal else 2986+2795j
            if portal and abs(target-f.pos)<7:
                return 0j, self.pulse('return',0,850), 'take return portal'
            return target-f.pos, -1, 'return to portal'
        return 0j, -1, 'trade'

    def resume(self, f, trail):
        # Follow the walked path back from the checkpoint, dropping loops.
        self.route.clear()
        self.leg = None
        for p in trail:
            if abs(p-f.pos) < 25:
                self.route.clear()
            for i,old in enumerate(self.route):
                if abs(old-p)<13:
                    del self.route[i+1:]
                    break
            self.route.append(p)


TIMED_OUT = 3  # exit status


def real_time_left(folder, minutes):
    """Seconds until the whole run, both halves of it, has used its real time."""
    started = folder / 'started'
    if not started.exists():
        started.write_text(f'{time.time()}\n')
    return float(started.read_text()) + minutes * 60 - time.time()


WIDE_NAMES = ()  # the acts' big ones, which take long by right
REACH = {'x1_Malthael_NPC': 13}  # a figure this big keeps the hero about 10 off


def run(folder, seconds, act_one=False, fast=True, real_minutes=0, act_two=False, act_three=False, act_four=False, act_five=False):
    if fast:
        from campaign_scout import Scout
        pilot = Scout(folder)
    else:
        pilot = Pilot(folder)
    if act_one:
        from campaign_act1 import Chapter
        pilot.chapter = Chapter()
    if act_two or act_three or act_four or act_five:
        from campaign_act2 import Desert
        import campaign_act3  # adds what it knows to the same pilot
        import campaign_act4
        import campaign_act5
        pilot = Desert(folder)
    last = report = 0
    previous = None
    reason = 'nothing seen yet'
    f = None
    left = real_time_left(folder, real_minutes) if real_minutes else seconds
    end = time.monotonic() + min(seconds, left)
    while time.monotonic() < end and not (folder / 'stop').exists():
        time.sleep(.004)
        try:
            f = Frame((folder / 'observe').read_text())
        except FileNotFoundError:
            continue
        if f.tick == last:
            continue
        last = f.tick
        if act_one and f.act == 100:
            if not (folder / 'butcher').exists():
                return 1
            record = (folder / 'butcher').read_text().split()
            if len(record) != 4 or not all(v.isdecimal() for v in record) or record[2] != record[3]:
                print('Missing direct Butcher kill credit', record, flush=True)
                return 1
            print('Act II reached', f.zone, f.level, record, flush=True)
            return 0
        if act_two and f.act == 200:
            print('Act III reached', f.zone, f.level, flush=True)
            return 0
        if act_three and f.act == 300:
            print('Act IV reached', f.zone, f.level, flush=True)
            return 0
        if act_four and any(q[0] == 114901 and (q[2] == 2 or q[1] in (17, 5)) for q in f.quests):
            print('Act IV done', f.zone, f.level, flush=True)
            return 0
        if act_five and any(q[0] == 273408 and (q[2] == 2 or q[1] in (21, 7)) for q in f.quests):
            print('Act V done', f.zone, f.level, flush=True)
            return 0
        if act_four and f.act is not None and f.act >= 0 and f.act != 300:
            print('Left Act IV', f.act, f.zone, f.level, f.quests, flush=True)
            return 0
        if not act_one and not act_two and not act_three and not act_four and not act_five and (folder / 'kill').exists():
            record = (folder / 'kill').read_text().split()
            if any(q[:3] == (72061, 48, 1) for q in f.quests):
                print('Skeleton King death confirmed', record, f.level, f.quests, flush=True)
                return 0
            continue
        vector, button, reason, *route = pilot.decide(f)
        extra = ''
        if route:
            mode, goal, roll, height = route
            extra = f' {mode} {goal.real:.2f} {goal.imag:.2f} {roll} {height:.1f}'
        temp = folder / 'pad.tmp'
        temp.write_text(f'{last} {f.world} {vector.real:.3f} {vector.imag:.3f} {button}{extra}\n')
        temp.replace(folder / 'pad')
        if previous != reason or last - report >= 2000:
            print(last, f.world, f.level, round(f.hp, 2), round(f.pos.real), round(f.pos.imag), f.quests, reason, *(f.nav or ()), *(('boss', round(f.boss, 3)) if f.boss is not None else ()), flush=True)
            previous, report = reason, last
    if left < seconds and not (folder / 'stop').exists():
        active = [q[:2] for q in f.quests if q[2] == 1] if f else []
        print(f'CANCELLED after {real_minutes:g} real minutes: quests {active}, doing {reason}', flush=True)
        return TIMED_OUT
    return 1


STAGES = {}, {'act_one': True}, {'act_two': True}, {'act_three': True}, {'act_four': True}, {'act_five': True}


def campaign(folder, seconds, real_minutes=0, play=run, first=1):
    """One hero from level 1, or the start of a later act, to Malthael. The first of Act I's halves has no name of its own."""
    end = time.monotonic() + seconds
    for stage in STAGES[first if first > 1 else 0:]:
        print('BEGIN', *(stage or ['skeleton_king']), flush=True)
        code = play(folder, max(0, end - time.monotonic()), real_minutes=real_minutes, **stage)
        if code:
            return code
    return 0


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--seconds', type=int, default=10800)
    parser.add_argument('--act-one', action='store_true')
    parser.add_argument('--act-two', action='store_true')
    parser.add_argument('--act-three', action='store_true')
    parser.add_argument('--act-four', action='store_true', help='runs until Diablo is dead or the act changes')
    parser.add_argument('--act-five', action='store_true', help='runs until Malthael is dead')
    parser.add_argument('--campaign', type=int, nargs='?', const=1, choices=range(1, 6), metavar='ACT',
                        help='all five acts in one go, from level 1 or from the act given')
    parser.add_argument('--classic', action='store_true', help='the first pilot, for comparison')
    parser.add_argument('--real-minutes', type=float, default=0,
                        help='give up once the whole run, both halves, has taken this long')
    args = parser.parse_args()
    if args.campaign:
        raise SystemExit(campaign(args.folder, args.seconds, args.real_minutes, first=args.campaign))
    raise SystemExit(run(args.folder, args.seconds, args.act_one, not args.classic, args.real_minutes,
                         args.act_two, args.act_three, args.act_four, args.act_five))
