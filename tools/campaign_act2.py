"""Act II: follows what the game says the current step waits for, instead of fixed routes.

The client lists the step's targets (a person, a monster, a lever, a world to enter), the
quest markers and where every portal leads. Only what those leave open is written down here.
"""
import campaign_qa
from campaign_qa import BARRED
from campaign_scout import ANY, Scout

TALK, OWN, KILL, USE, AREA, SCENE, WORLD, PLACE, GROUP = 0, 1, 2, 3, 4, 5, 6, 7, 11


# What the game does not say about a step. follow: the person to stay with. doors: portals that
# count as the target, by a part of the place's name, each with the aim that ends it and where
# it usually is, or all the places it has been.
# at: places to walk to in turn. meet: where somebody waits who then comes along. use: a thing
# the quest wants pressed. smash: where a barricade has to go. round: go around the places again until it is done. home: the camp is next. leave: portal out of a cave that is done with.
# walk: there is no waypoint. stay: the place not to leave once searched.
# kill: who must die for the step, when its objective does not say. post: what he guards and goes back to.
# Where the cave mouths of the Boneyard are. Which cave is behind which changes from game to game.
CAVES = (882+3932j, 589+3942j, 361+3920j, 191+3660j, 841+3680j, 1069+3702j, 1259+3942j)
JEWELER = {'A2_dun_Aqd_Special_01': (None, 2791+4155j), 'Aqd_Oasis_Level00': (None, 0)}
HINTS = {
    (80322, 102): {'at': [2722+1575j]},  # she keeps up with us
    (80322, 91): {'doors': {'CellarEast': ('CellarEast', (2357+1715j, 2028+1703j, 1910+1543j)),
                            'CellarWest': ('CellarWest', (2288+969j, 2454+1042j))}},
    (80322, 58): {'at': [2178+1080j]},
    (80322, 117): {'at': [2178+1080j]},
    (93396, 76): {'at': [2160+1065j, 1990+1065j, 1800+1060j]},
    (93396, 58): {'at': [1909+825j, 1786+620j, 1463+350j, 1447+322j]},
    (93396, 46): {'at': [1326+402j]},
    (93396, 74): {'doors': {'Khamsin_Mine': (None, 1291+421j)}},
    (93396, 48): {'at': [1326+402j, 1320+600j]},
    (93396, 4): {'at': [1306+312j, 1353+426j]},
    (74128, 54): {'doors': {'Alcarnus_Main': (None, 886+1205j)}},
    (57335, 34): {'doors': {'a2dun_Aqd_Special_01': (None, 2791+4155j)}},
    (74128, 26): {'stay': 'Alcarnus_Main', 'doors': {'Alcarnus_Main': (None, 886+1205j)}},  # back to Maghda if she beat us
    (74128, 5): {'at': [1300+920j, 1356+1292j]},
    (78264, 21): {'home': True},
    (78266, 2): {'doors': {'A2_Swr_FCauseWay_01': (None, 3568+1625j)}},
    (78266, 4): {'doors': {'a2dun_Zolt_Head': (None, (3472+4367j, 3188+4202j, 2982+4262j, 3908+4167j))}},
    (78266, 31): {'doors': {'A2_Swr_FCauseWay_01': (None, 3568+1625j), 'Swr-to-Oasis': (None, 0), 'caOut_Oasis': (None, 0)}},
    (57335, 40): {'doors': {'Aqd_Special_A': ('WaterPuzzle_Left', 0), 'Aqd_Control_A': ('WaterPuzzle_Left', 0),
                            'Aqd_Special_B': ('WaterPuzzle_Right', 0), 'Aqd_Control_B': ('WaterPuzzle_Right', 0)}},
    **dict.fromkeys(((57335, n) for n in (52, 54, 56, 58)), {'doors': JEWELER}),
    **dict.fromkeys(((57335, n) for n in (60, 62, 64)), {'doors': {**JEWELER, 'Aqd_Oasis_Level01': (None, 0)}}),
    (57335, 44): {'doors': {'Aqd_Oasis_Level01': (None, 0), 'caOut_Oasis_Exit': (None, 0)}},
    (57335, 24): {'doors': {'BloodVial': (0, CAVES), 'Zolt_Blood': (1, CAVES)}},
    (121792, 21): {'walk': True, 'stay': 'caOUT_Town', 'at': [3556+1600j]},  # wait for the refugees
    (121792, 34): {'walk': True, 'doors': {'caOUT_Town': (None, 0)}, 'at': [3568+1625j]},
    # Leah opens the palace gate, but only follows once the hero has come to Adria at the sewers.
    (57339, 10): {'walk': True, 'leave': True, 'doors': {'caOUT_Town': (None, 0)}, 'meet': 3558+1612j, 'at': [3561+1415j, 3561+1345j]},
    (57339, 12): {'walk': True, 'stay': 'Uprising', 'doors': {'caOUT_Town': (None, 0), 'a2dun_Cald_Uprising': (None, 3565+1331j), 'Belial': (None, 0)}},
    (57339, 13): {'use': 'Belial_BSS_soul'},
    (57337, 25): {'leave': True, 'doors': {'a2Dun_Zolt_Lobby': (None, 273+3360j)}},
    (57337, 41): {'doors': {'Zolt_Lobby': (None, 0), 'ShadowRealm': (None, 0)}},
    (57337, 3): {'doors': {'Zolt_Lobby': (None, 0)}},
    (57337, 35): {'doors': {'Zolt_Level01': ('ShadowMachineNW', 0), 'Zolt_Level02': ('ShadowMachineSE', 0)}},
    (78266, 26): {'home': True},
    (57337, 33): {'home': True},
    (57339, 27): {'home': True},
    (57331, 38): {'at': [3561+1415j, 3561+1330j]},
}

BREEDERS = {'MistressofPain': 'a3dun_Crater_ST_Level04B'}  # and where they are

# Enemies so wide that we are stopped well short of their middle, and from how far to strike them.
# The Siegebreaker can pin us in a corner from 12.
WIDE = {'Ballista': 24, 'Trebuchet': 24, 'SiegebreakerDemon': 14, 'Corruption_HellRift_Monster': 24,
        'Garden_Corruption_Monster': 24, 'Hellportal_Pillar': 24}
campaign_qa.WIDE_NAMES = WIDE  # these take long by right: never set aside as out of reach


# Two kinds can wait: the growths in the Gardens of Hope only cost a long walk, until everywhere else has been
# searched, for one can fill the only way on. The pillar in a hell rift keeps us from the rift's guard beside it,
# but the rift stays open while either stands.


def wide(f, a):
    return a.kind == 'E' and any(n in a.name and abs(a.pos - f.pos) < reach for n, reach in WIDE.items())


# Doors that are always in the same place. zone: {where it leads: where it is}
PLACES = {}

# Per act: the camp, its name on the map, the open land around it, and in the camp the waypoint,
# the pedlar and where the portal back opens.
LAND = {100: ('caOUT_RefugeeCamp', 'A2_caOut_CT_RefugeeCamp_Hub', 'caOUT_Town', 325+291j, 286+276j, 310+273j)}

SMITHS = {100: 270+225j, 200: 323+415j, 300: 323+415j, 400: 536+712j}  # about where each camp's works


def region(area):
    """The desert is one world in pieces that only portals and waypoints join."""
    return 'oasis' if 'Oasis' in area or 'Boneyard' in area else 'west'


GATE = 'x1_Fortress_Portal_Switch'


class Guide:
    """The part of the pilot that knows the quest. Same two calls as the Act I chapter."""
    def __init__(self):
        self.stage, self.started = None, 0
        self.names, self.worlds = set(), set()
        self.visited = {}
        self.chosen = None  # world, door, place and until when: the way out we settled on
        self.signs = set()
        self.shopped = 0
        self.seen = {}
        self.smash = 0
        self.names = set()
        self.places = {zone: dict(ways) for zone, ways in PLACES.items()}  # zone: {where a door leads: where it is}
        self.empty = set()
        self.ways = {}  # every door seen, since the client forgets the far ones
        self.posts = {}  # zone: where the one we must kill keeps going back to
        self.last = None  # where we were
        # The Death Gates of the island we are on, and how often each was gone through. By place: the game numbers
        # them anew each time we come near.
        self.gates, self.used = set(), {}
        self.gate = None  # the one we are going for, and since when
        self.pressed = -10**9  # when we last pressed one
        self.across = {}  # doors that are on another island
        self.landed = None  # where we came out of a gate, and the one we went in by

    camp, hub, out, post, pedlar, back = LAND[100]

    def islands(self, f):
        """The fortress is islands that only its Death Gates join. A gate is listed only from close by, so remember
        those there is a way to. Called before the far ones are left out."""
        # Some gates are only 35 apart: right after one was pressed, a smaller leap is a crossing too.
        leap = 12 if f.tick - self.pressed < 4000 else 40
        if self.last and (self.last[0] != f.world or abs(f.pos - self.last[1]) > leap):  # on another island
            self.pressed = -10**9
            self.landed = None
            if self.gate and self.last[0] == f.world:
                self.used[self.gate[0]] = self.used.get(self.gate[0], 0) + 1
                self.landed = f.pos, self.gate[0]
            self.gates, self.gate, self.across = set(), None, {}
            self.swept = f.nav[3] if f.nav else 0
        self.last = f.world, f.pos
        if self.landed:  # the gate we came out by counts too, but it can take seconds to be listed
            at, gone = self.landed
            out = next(((f.world, a.pos) for a in f.actors if a.name == GATE and abs(a.pos - at) < 15 and (f.world, a.pos) != gone), None)
            if out:
                self.used[out] = self.used.get(out, 0) + 1
                self.landed = None
        self.gates |= {(f.world, a.pos) for a in f.actors if a.name == GATE and a.ident in f.walk}

    def cross(self, ai, f):
        """The way on once this island is searched: the gate gone through least, or of those the one by the door we want."""
        if not self.gates or not f.nav or f.nav[3] <= self.swept or not ai.fit(f):
            return None
        to = next(iter(self.across.values()), f.pos)
        i = min(self.gates, key=lambda i: (self.used.get(i, 0), abs(i[1] - to)))
        if not self.gate or self.gate[0] != i:
            self.gate = i, f.tick
            print('GATE', f.tick, f'{f.pos:.0f}', 'to', f'{i[1]:.0f}', {f'{g[1]:.0f}': self.used.get(g, 0) for g in self.gates}, flush=True)
        elif f.tick - self.gate[1] > 240000:  # the walk across a big island takes 80000
            self.used[i] = self.used.get(i, 0) + 1  # it does not work: try another
        to = i[1] - f.pos
        if abs(to) < 5:
            self.pressed = f.tick
            return 0j, ai.pulse('gate', 0, 1500), 'use ' + GATE
        return to, -1, 'approach ' + GATE

    def plan(self, ai, f):
        steps = tuple(q[:2] for q in f.quests if q[2] == 1)
        if self.stage != (f.zone, steps):
            if not self.stage or self.stage[0] != f.zone:
                self.visited[f.zone] = self.visited.get(f.zone, 0) + 1
            self.stage, self.started = (f.zone, steps), f.tick
            self.swept = f.nav[3] if f.nav else 0
            print('STAGE', f.tick, f'{f.pos:.0f}', round(f.z), f.zone, f.area, steps, f.aims, f.areas, f.afar, flush=True)
        if f.area and f.area not in self.seen:
            self.seen[f.area] = f.pos
            print('AREA', f.tick, f.zone, f.area, f'{f.pos:.0f}', flush=True)
        for i, way in f.ways.items():
            if i not in self.ways:
                a = next((a for a in f.actors if a.ident == i), None)
                if a:
                    known = self.places.setdefault(f.zone, {})
                    if way not in known:
                        print('WAY', f.tick, f.zone, way, a.name, f'{a.pos:.0f}', flush=True)
                    known[way] = a.pos
        self.ways.update(f.ways)
        hint = next((HINTS[q] for q in steps if q in HINTS), {})
        self.smash = hint.get('smash', 0)
        route = hint.get('at')  # in the open land, or by the place it is for
        route = route.get(f.zone) if isinstance(route, dict) else f.zone == self.out and route
        left = [a for a in f.aims if not a[3]]
        self.names = {a[4] for a in left if a[1] in (KILL, USE)}
        if 'use' in hint:
            self.names.add(hint['use'])
        self.names |= set(hint.get('kill', ()))
        self.worlds = {a[4] for a in left if a[1] == WORLD} | {w for _, w in f.afar}
        home = hint.get('home')  # or the places besides the camp to stay in
        if home and f.zone != self.camp and not (home is not True and any(p in f.zone for p in home)):
            self.worlds.add(self.camp)
        if ai.fell and ai.fell[0] != f.zone and set(ai.fell[1]) & set(steps):
            self.worlds.add(ai.fell[0])  # back to the boss who beat us: the step only says to kill him
        self.areas = {a[4] for a in left if a[1] == AREA}
        here = False
        if f.act != 100 and f.areas and f.areas[0] != self.hub and not hint.get('doors'):  # indoors the map's suggestion is where to be, through one door or another
            place = f.areas[0].removesuffix('_Intro')  # the first room, on the map only: its doors name the whole
            here = f.area in (f.areas[0], place)
            if not here:
                self.areas |= {f.areas[0], place}
        self.people = {i for i, (icon, ours) in f.news.items() if icon == 1 or icon > 0 and (ours or not steps)}
        for a in f.actors:
            sign = a.name, f.news.get(a.ident)
            if sign[1] and sign not in self.signs:
                self.signs.add(sign)
                print('SIGN', f.tick, *sign, f'{a.pos:.0f}', flush=True)
        self.people -= {a.ident for a in f.actors if a.name.startswith(('PT_', 'PVP_')) and not a.quest}  # Act V's Mystic is ours
        self.doors = {i for i, (w, a) in self.ways.items() if w in self.worlds or a in self.areas}
        open_aims = {a[4] for a in f.aims if not any(b[4] == a[4] and (b[3] or b[2]) for b in f.aims)}
        def over(aim):  # by its name, or by its number for the items to be brought
            return aim is not None and (aim not in open_aims if isinstance(aim, str) else f.aims[aim][2] > 0 or f.aims[aim][3])
        wanted = {place: at for place, (aim, at) in hint.get('doors', {}).items() if not over(aim)}
        finished = [place for place, (aim, at) in hint.get('doors', {}).items() if over(aim)]
        if any(p in f.zone for p in finished) and not any(p in f.zone or p in f.area for p in wanted if p not in finished[0]):
            self.doors |= {i for i, w in self.ways.items() if w[0] == self.out}
            self.worlds.add(self.out)
        for place in list(wanted):
            if place in f.zone or place in f.area:  # they come in the order of the journey
                wanted = dict(list(wanted.items())[list(wanted).index(place) + 1:])
        for place in wanted:
            found = {i for i, w in self.ways.items() if (place in w[0] or place in w[1])
                     and (w[0] != f.zone or w[1] != f.area) and not any(p in w[0] for p in finished)}
            if any(a.ident in found for a in f.actors):
                self.doors |= found
                break
        if any(a.name in self.names for a in f.actors):
            self.doors = set()  # what we came for is here
        if self.gates:
            # A door we stand as near to as the floor lets us, or searched the island for, and still far from, is on another.
            self.across |= {a.ident: a.pos for a in f.actors if a.ident in self.doors and a.ident not in f.walk
                            and abs(a.pos - f.pos) > 25 and f.nav and (f.nav[0] == 3 and f.nav[2] < 3 or f.nav[3] > self.swept)}
            self.doors -= self.across.keys()
            if not any(a.ident in self.doors or a.ident in self.people for a in f.actors) and (way := self.cross(ai, f)):
                return way
        if not any(a.ident in self.doors or a.ident in self.people for a in f.actors) and f.nav and f.nav[3] > self.swept \
                and hint.get('stay', 'nowhere') not in f.zone and not here:
            # Searched everything here. Try the way to the place we have been least.
            ways = {a.ident: self.ways[a.ident][0] for a in f.actors if a.ident in self.ways}
            least = min((self.visited.get(w, 0) for w in ways.values()), default=0)
            ways = {i: w for i, w in ways.items() if self.visited.get(w, 0) == least}
            # Keep to one: the walk there may take it out of sight, and another way out would turn us back.
            world, chosen, at, until = self.chosen or (None, None, None, 0)
            seen = any(a.ident == chosen for a in f.actors)
            if world != f.world or f.tick >= until or not seen and abs(at - f.pos) < 10:
                others = [a for a in f.actors if a.ident in ways and (a.ident != chosen or len(ways) == 1)]
                door = min(others, key=lambda a: f.walk.get(a.ident, 1e9), default=None)
                self.chosen = door and (f.world, door.ident, door.pos, f.tick + 120000)
                seen = bool(door)
            if self.chosen and seen:
                self.doors = {self.chosen[1]}
            elif self.chosen:
                f.marker = self.chosen[2]
        # A town with no door out (Act IV): back the way we came, by the portal we left by, or else by the waypoint.
        portal = next((a for a in f.actors if a.name == 'hearthPortal'), None)
        if f.act == 300 and f.zone == self.camp and portal and ai.vendor is None and self.worlds - {self.camp}:
            to = portal.pos - f.pos
            return (0j, ai.pulse('return', 0, 850), 'take return portal') if abs(to) < 7 else (to, -1, 'return to portal')
        # The step's waypoint is in another piece of the desert: to camp, and from there by the map.
        # Westmarch too: its Pandemonium portal is gone after a reload, but the waypoint goes there.
        far = (f.act == 100 or f.act in (300, 400) and f.zone == self.camp) and f.areas and not hint.get('walk') and f.areas[0] != self.hub and not self.doors
        if far and f.zone == self.out and region(f.area) != region(f.areas[0]) and ai.free(f):
            return 0j, ai.pulse('town portal', 14, 7500), 'town portal'
        if hint.get('walk') and f.zone == self.out and region(f.area) == 'oasis' and ai.free(f):
            return 0j, ai.pulse('town portal', 14, 7500), 'town portal'
        if far and f.zone == self.camp:
            f.marker = self.post
            post = next((a for a in f.actors if a.name == 'Waypoint'), None)
            if post and abs(post.pos - f.pos) < 4:
                return 0j, ai.pulse('travel', 0, 700), 'use Waypoint'
            if post:
                f.marker = post.pos
                return post.pos - f.pos, -1, 'approach Waypoint'
        if not ai.fit(f):  # a stone portal takes a while to open: first deal with who is here
            self.doors -= {a.ident for a in f.actors if 'Stone' in a.name}
        # The fortress's portals stand on a dais the hero stops 17 short of.
        door = next((a for a in f.actors if a.ident in self.doors and abs(a.pos - f.pos) < (19 if 'fortress' in f.zone else 13)), None)
        if door and 'Stone' in door.name and abs(door.pos - f.pos) < 8:
            return 0j, ai.stone(f), 'use door ' + door.name
        if door:
            return door.pos - f.pos, ai.pulse('door', 0, 500), 'use door ' + door.name
        if hint.get('leave') and f.zone not in (self.camp, self.out) and not any(w in f.zone for w in self.worlds) and ai.free(f):
            return 0j, ai.pulse('town portal', 14, 7500), 'town portal'
        # A side cave, while we know where to look outside.
        if f.zone not in (self.camp, self.out) and any(at for _, at in hint.get('doors', {}).values()) and ai.free(f) \
                and not any(p in f.zone or p in f.area for p in hint['doors']):
            return 0j, ai.pulse('town portal', 14, 7500), 'town portal'
        boss = next((a for a in f.actors if a.name == 'Belial'), None)
        if boss and abs(boss.pos - f.pos) < 45 and f.hp > .45:
            gap = boss.pos - f.pos
            return (gap, -1, 'approach Belial') if abs(gap) > 24 else (gap, ai.pulse('boss', 0, 450), 'fight Belial')
        huge = next((a for a in f.actors if a.kind == 'E' and abs(a.pos - f.pos) < 30 and (
            'DemonHeart' in a.name or a.name == 'Azmodan')), None)
        if huge and (f.tick - ai.idle_since > 400 or abs(huge.pos - f.pos) < 20):  # we never get to the middle of it
            return huge.pos - f.pos, ai.pulse('boss', 0, 450), 'fight ' + huge.name
        # Whoever stands next to us comes before a wide one.
        large = next((a for a in f.actors if wide(f, a)), None)
        if large and not any(a.kind == 'E' and a is not large and abs(a.pos - f.pos) < 8 for a in f.actors):
            return large.pos - f.pos, ai.pulse('wide', 0, 450), 'fight ' + large.name
        # Big machines stop the hero well short of their middle. A cage can also be all that keeps
        # the enemies behind it away from us, so they needn't be dead first.
        big = next((a for a in f.actors if a.kind == 'G' and 8 < abs(a.pos - f.pos) < (
            27 if a.quest else 16 if a.name in self.names or 'TowerDoor' in a.name else 0)), None)
        if big and ai.fit(f, 14) and (abs(big.pos - f.pos) < 24 or f.nav and f.nav[2] < 8):
            return big.pos - f.pos, ai.pulse('operate', 0, 600), 'use machine ' + big.name
        active = {q for q, _ in steps}
        if f.zone == self.camp and ai.junk and ai.vendor is None and self.shopped != self.visited[self.camp]:
            self.shopped = self.visited[self.camp]
            ai.vendor, ai.back = 'shop', False
            return ai.sell(f)
        pins = [p for q, p in f.pins if q in active]
        if not f.marker and pins:
            f.marker = min(pins, key=lambda p: abs(p - f.pos))
        if not f.marker and not any(a.ident in self.doors for a in f.actors):
            def leads(way):
                return way[0] != f.zone and not any(p in way[0] for p in finished) and (way[0] in self.worlds or way[1] in self.areas or
                                             any(p in way[0] or p in way[1] for p in wanted))
            spots = [p for way, p in self.places.get(f.zone, {}).items() if leads(way)]
            spots = spots or [p for at in wanted.values() if at for p in (at if isinstance(at, tuple) else (at,))
                              if f.zone == self.out]
            # A door is not always where it was in another game. Standing there without seeing it is proof.
            self.empty |= {p for p in spots if abs(p - f.pos) < (25 if f.nav and f.nav[1] == 1 and f.nav[2] < 3 else 9) and not any(
                abs(a.pos - p) < 20 and a.ident in self.ways and leads(self.ways[a.ident]) for a in f.actors)}
            spots = [p for p in spots if p not in self.empty and p not in self.across.values()]
            f.marker = min(spots, key=lambda p: abs(p - f.pos), default=None)
        lead = next((a for a in f.actors if a.name == 'EnchantressNPC'), None)
        if lead:
            self.lead = f.world, lead.pos  # also before the step that follows her
        meet = hint.get('meet')
        if meet and f.zone == self.out and abs(meet - f.pos) < 12:
            self.met = steps
        if meet and f.zone == self.out and getattr(self, 'met', None) != steps:
            f.marker = meet
        elif hint.get('follow'):
            if getattr(self, 'lead', (0, 0))[0] == f.world:
                f.marker = self.lead[1]
        elif route and not f.marker and not (
                f.tick - self.started > 600000 and f.tick // 180000 % 2):  # they don't help: look around at times
            f.marker = ai.follow(f, (steps, f.zone), route)
            if not f.marker and hint.get('round'):
                ai.waypoints[steps, f.zone] = 0  # something was missed
            f.marker = f.marker or route[-1]
            f.hold = bool(hint.get('hold')) and f.marker == route[-1]
        post = hint.get('post')
        at = self.posts.get(f.zone)
        if post and at is not None and not f.marker and abs(at - f.pos) > 25 and not any(a.name in self.names for a in f.actors):
            f.marker = at  # out of sight, so back where he stands guard
        if f.marker or any(a.ident in self.doors or a.ident in self.people or a.name in self.names for a in f.actors):
            return
        if self.camp in self.worlds and f.zone != self.camp and ai.free(f):
            return 0j, ai.pulse('town portal', 14, 7500), 'town portal'

    def priority(self, ai, f, a, d):
        if a.kind == 'E' and any(n in a.name for n in BARRED) and d > 9:
            # A wide one stops us before we are near it. If we still get on, leave it alone.
            return d - 146 if 700 < f.tick - ai.idle_since < 6000 else 999
        if a.kind == 'E' and self.names & BREEDERS.keys() and f.zone in BREEDERS.values():
            # The brood never ends: go for her, and only cut through what holds us up.
            if a.name not in BREEDERS:
                return d if d < 10 and f.tick - ai.idle_since > 1000 else 999
            return d - 60
        if a.kind == 'E' and (d < 8 or a.name in self.names and d < 60):
            return d - 148
        if a.kind == 'G' and ('_door_' in a.name.lower() or 'TowerDoor' in a.name) and d < (60 if 'Door_Giant' in a.name else 16):
            # Westmarch spells it _Door_, and its giant gates shut off whole streets, where the way on may be.
            return d - 147  # shut, and maybe on the way to the portal we know
        if self.smash and any(n in a.name for n in BARRED) and abs(a.pos - self.smash) < 12 and d < 60:
            return d - 146
        if a.ident in self.doors:
            return min(d, 60) - 145
        if a.kind != 'E' and (a.name in self.names or a.ident in self.people):
            return min(d, 60) - 130
        if a.name.startswith('PVP') or a.name.endswith('Shortcut'):
            return 999
        if a.ident in self.ways:
            return 999  # leads somewhere else
        if a.kind == 'N':
            return 999 if not a.quest or a.ident in f.news else d - 65


class Desert(Scout):
    def __init__(self, folder=None):
        super().__init__(folder)
        self.chapter = Guide()
        self.dead = False  # since the gear was last mended: every death wears it, and broken gear gives nothing
        self.leaving = self.portless = None  # when a portal trip began; where none would open
        self.retry = 0
        self.asked = self.barred = None  # world, first and last tick of asking for a portal; until when not to ask again
        self.healing = False  # on the way to a well
        self.wells = set()  # those seen, by place: they are listed only from close by
        self.lair = self.fell = None  # where we last met a boss; where one beat us, and the steps we were at

    def decide(self, f):
        c = self.chapter
        c.camp, c.hub, c.out, c.post, c.pedlar, c.back = LAND.get(f.act, LAND[100])
        if f.boss is not None or any(a.kind == 'E' and any(t[1] == KILL and t[4] == a.name for t in f.aims) for a in f.actors):
            self.lair = f.zone  # not all of them show their health in a bar: Maghda doesn't
        if not f.alive:
            self.dead = True
            if self.lair == f.zone:
                # The story's step only: a side event stays open for the rest of the act, and would call us back in all of it.
                story = {t[0] for t in f.aims}
                self.fell = f.zone, [q[:2] for q in f.quests if q[2] == 1 and (q[0] in story or not story)]
        elif self.dead and self.vendor is None and not any(a.kind == 'E' and abs(a.pos - f.pos) < 32 for a in f.actors):
            # Back on our feet: to the smith, then back through the portal.
            if f.zone == c.camp or not self.portless or self.portless != f.zone or f.tick > self.retry:
                self.vendor, self.back = ('smith', False) if f.zone == c.camp else ('outbound', True)
                self.sale_at, self.leaving = f.tick, None
        c.islands(f)
        for a in f.actors:
            if a.ident in f.ways:
                a.name = a.name.replace('portal', 'Portal')  # some ladders are spelled that way
            if any(h['post'] in a.name for h in HINTS.values() if 'post' in h):
                c.posts[f.zone] = a.pos  # before it is left out as not worth fighting
        result = super().decide(f)
        if result[2] == 'town portal' and self.vendor is None:
            if not self.asked or self.asked[0] != f.world or f.tick - self.asked[2] > 30000:
                self.asked = f.world, f.tick, f.tick
            self.asked = *self.asked[:2], f.tick
            if f.tick - self.asked[1] > 50000:
                # None opens while anything still fights us, however far off: look for it, or for another way out.
                self.asked, self.barred = None, f.tick + 60000
        # A boss's arena has healing wells. Worn down with the potion used up, run for one: he hits harder than we heal.
        seen = {(f.world, a.pos) for a in f.actors if a.name.startswith('HealthWell')}
        self.wells = seen | {w for w in self.wells if w[0] == f.world and abs(w[1] - f.pos) > 30}  # one used up is gone
        wells = [at for _, at in self.wells] if f.boss is not None or self.healing else ()
        self.healing = bool(f.alive and wells and f.hp < (.9 if self.healing else .5))
        if self.healing and result[2] != 'potion':
            well = min(wells, key=lambda at: abs(at - f.pos))
            to = well - f.pos
            return to, self.pulse('well', 0, 300) if abs(to) < 7 else -1, 'approach healing well', 3 if abs(to) > 7 else 0, well, int(abs(to) > 12 and f.tick // 150 % 10 == 0), ANY
        return result

    def reachable(self, f, a):
        if 'Garden_Corruption_Monster' in a.name and not (f.nav and f.nav[3]):
            return False
        if 'Hellportal_Pillar' in a.name and any('MalletDemon' in b.name for b in f.actors):
            return False
        if wide(f, a) or a.kind == 'E' and any(n in a.name for n in WIDE) and f.walk.get(a.ident, ANY) < 1.8 * abs(a.pos - f.pos) + 16:
            return True
        return a.name == 'Belial' or a.name in self.chapter.names and a.name in WIDE or super().reachable(f, a)  # he stands beyond the edge of the floor

    def fit(self, f, clear=30):
        return not any(a.kind == 'E' and abs(a.pos - f.pos) < clear and not any(n in a.name for n in BARRED) for a in f.actors)

    def free(self, f):
        """Is it worth asking for a town portal?"""
        return f.tick >= (self.barred or 0) and self.fit(f)

    def sell(self, f):
        """Sell what is marked as junk to the pedlar in the camp, and go back if we left for that."""
        since = f.tick - self.sale_at
        def then(state, vector, button, reason):
            self.vendor, self.sale_at = state, f.tick
            return vector, button, reason
        if self.vendor != 'outbound':
            self.leaving = None
        if self.vendor == 'outbound':
            if f.zone != self.chapter.camp:
                self.leaving = self.leaving or f.tick
                if f.tick - self.leaving > 40000:  # no portal opens in a boss's arena: mend later, when one can
                    self.leaving = None
                    self.portless, self.retry = f.zone, f.tick + 150000  # or a fight broke the cast off: try again later
                    return then(None, 0j, -1, 'no portal here')
                return 0j, self.pulse('vendor portal', 14, 7500), 'town portal'
            self.vendor, self.back = 'shop', self.leaving is not None  # already in the camp, the next step may be here too
        if f.zone != self.chapter.camp:
            return then(None, 0j, -1, 'resume campaign')
        if self.vendor == 'shop':
            pedlar = next((a for a in f.actors if 'Vendor_Peddler' in a.name or 'UniqueVendor' in a.name and abs(a.pos - self.chapter.pedlar) < 25), None)
            to = (pedlar.pos if pedlar else self.chapter.pedlar) - f.pos
            if abs(to) > 5:
                return to, -1, 'approach merchant'
            return then('trade', 0j, 0, 'talk to merchant')
        if self.vendor == 'trade' and since > 1300:
            return then('sell', 0j, 7, 'switch to sell')
        if self.vendor == 'sell' and since > 900:
            return then('sold', 0j, 5, 'sell marked junk')
        if self.vendor == 'sold' and since > 900:
            return then('smith', 0j, 1, 'close shop')
        # The smith mends everything at once: talk, the anvil, three tabs right to Repair, Repair All, close.
        # Menus open in real time, not the quickened game's, so each press waits its own while.
        wait = 6000  # about three quarters of a second at the 8x clock
        if self.vendor == 'smith' and since > wait:
            smith = next((a for a in f.actors if a.name == 'PT_Blacksmith'), None)
            spot = SMITHS.get(f.act, SMITHS[100])
            if not smith and abs(spot - f.pos) > 12 and since < 60000:  # he walks up and down, at times out of sight
                return spot - f.pos, -1, 'look for smith'
            if not smith:
                self.dead = False  # or we would ask for ever
                return then('return' if self.back else None, 0j, -1, 'no smith')
            if abs(smith.pos - f.pos) > 5:
                return smith.pos - f.pos, -1, 'approach smith'
            self.most = f.most
            return then('anvil', 0j, 0, 'talk to smith')
        steps = {'anvil': ('tab1', 2, 'open anvil'), 'tab1': ('tab2', 7, 'next tab'), 'tab2': ('tab3', 7, 'next tab'),
                 'tab3': ('mend', 7, 'repair tab'), 'mend': ('mended', 2, 'repair all')}
        if self.vendor in steps and since > wait:
            state, button, reason = steps[self.vendor]
            return then(state, 0j, button, reason)
        if self.vendor == 'mended' and since > wait:
            self.dead = False
            print('MEND', f.tick, getattr(self, 'most', 0), f.most, flush=True)  # the most life before and after
            return then('return' if self.back else None, 0j, 1, 'close anvil')
        if self.vendor == 'return' and since > 900:
            portal = next((a for a in f.actors if a.name == 'hearthPortal'), None)
            if not portal:
                return then(None, 0j, -1, 'resume campaign') if since > 20000 else (self.chapter.back - f.pos, -1, 'return to portal')
            to = portal.pos - f.pos
            return (0j, self.pulse('return', 0, 850), 'take return portal') if abs(to) < 7 else (to, -1, 'return to portal')
        return 0j, -1, 'trade'
