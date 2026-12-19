"""Act II: follows what the game says the current step waits for, instead of fixed routes.

The client lists the step's targets (a person, a monster, a lever, a world to enter), the
quest markers and where every portal leads. Only what those leave open is written down here.
"""
from campaign_qa import BARRED
from campaign_scout import Scout

TALK, OWN, KILL, USE, AREA, SCENE, WORLD, PLACE, GROUP = 0, 1, 2, 3, 4, 5, 6, 7, 11
CAMP = 'caOUT_RefugeeCamp'


# What the game does not say about a step. follow: the person to stay with. doors: portals that
# count as the target, by a part of the place's name, each with the aim that ends it and where
# it usually is, or all the places it has been.
# at: places to walk to in turn. meet: where somebody waits who then comes along. use: a thing
# the quest wants pressed. home: the camp is next. leave: portal out of a cave that is done with.
# walk: there is no waypoint. stay: the place not to leave once searched.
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

HUB = 'A2_caOut_CT_RefugeeCamp_Hub'


def region(area):
    """The desert is one world in pieces that only portals and waypoints join."""
    return 'oasis' if 'Oasis' in area or 'Boneyard' in area else 'west'


class Guide:
    """The part of the pilot that knows the quest. Same two calls as the Act I chapter."""
    def __init__(self):
        self.stage, self.started = None, 0
        self.names, self.worlds = set(), set()
        self.visited = {}
        self.signs = set()
        self.shopped = 0
        self.seen = {}
        self.places = {}  # zone: {where a door leads: where it is}
        self.empty = set()
        self.ways = {}  # every door seen, since the client forgets the far ones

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
        left = [a for a in f.aims if not a[3]]
        self.names = {a[4] for a in left if a[1] in (KILL, USE)}
        if 'use' in hint:
            self.names.add(hint['use'])
        self.worlds = {a[4] for a in left if a[1] == WORLD} | {w for _, w in f.afar}
        if hint.get('home') and f.zone != CAMP:
            self.worlds.add(CAMP)
        self.areas = {a[4] for a in left if a[1] == AREA}
        self.people = {i for i, (icon, ours) in f.news.items() if icon == 1 or icon > 0 and (ours or not steps)}
        for a in f.actors:
            sign = a.name, f.news.get(a.ident)
            if sign[1] and sign not in self.signs:
                self.signs.add(sign)
                print('SIGN', f.tick, *sign, f'{a.pos:.0f}', flush=True)
        self.people -= {a.ident for a in f.actors if a.name.startswith(('PT_', 'PVP_'))}
        self.doors = {i for i, (w, a) in self.ways.items() if w in self.worlds or a in self.areas}
        open_aims = {a[4] for a in f.aims if not any(b[4] == a[4] and (b[3] or b[2]) for b in f.aims)}
        def over(aim):  # by its name, or by its number for the items to be brought
            return aim is not None and (aim not in open_aims if isinstance(aim, str) else f.aims[aim][2] > 0 or f.aims[aim][3])
        wanted = {place: at for place, (aim, at) in hint.get('doors', {}).items() if not over(aim)}
        finished = [place for place, (aim, at) in hint.get('doors', {}).items() if over(aim)]
        if any(p in f.zone for p in finished) and not any(p in f.zone or p in f.area for p in wanted if p not in finished[0]):
            self.doors |= {i for i, w in self.ways.items() if w[0] == 'caOUT_Town'}
            self.worlds.add('caOUT_Town')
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
        if not any(a.ident in self.doors or a.ident in self.people for a in f.actors) and f.nav and f.nav[3] > self.swept \
                and hint.get('stay', 'nowhere') not in f.zone:
            # Searched everything here. Try the way to the place we have been least.
            ways = {a.ident: self.ways[a.ident][0] for a in f.actors if a.ident in self.ways}
            least = min((self.visited.get(w, 0) for w in ways.values()), default=0)
            self.doors = {i for i, w in ways.items() if self.visited.get(w, 0) == least}
        # The step's waypoint is in another piece of the desert: to camp, and from there by the map.
        far = f.areas and not hint.get('walk') and f.areas[0] != HUB and not self.doors
        if far and f.zone == 'caOUT_Town' and region(f.area) != region(f.areas[0]) and ai.fit(f):
            return 0j, ai.pulse('town portal', 14, 7500), 'town portal'
        if hint.get('walk') and f.zone == 'caOUT_Town' and region(f.area) == 'oasis' and ai.fit(f):
            return 0j, ai.pulse('town portal', 14, 7500), 'town portal'
        if far and f.zone == CAMP:
            f.marker = 325+291j
            post = next((a for a in f.actors if a.name == 'Waypoint'), None)
            if post and abs(post.pos - f.pos) < 4:
                return 0j, ai.pulse('travel', 0, 700), 'use Waypoint'
            if post:
                f.marker = post.pos
                return post.pos - f.pos, -1, 'approach Waypoint'
        if not ai.fit(f):  # a stone portal takes a while to open: first deal with who is here
            self.doors -= {a.ident for a in f.actors if 'Stone' in a.name}
        door = next((a for a in f.actors if a.ident in self.doors and abs(a.pos - f.pos) < 13), None)
        if door and 'Stone' in door.name and abs(door.pos - f.pos) < 8:
            if not getattr(self, 'stone', None) or self.stone[0] != door.ident:
                self.stone = door.ident, f.tick
            if f.tick - self.stone[1] < 20000:
                ai.idle_since = f.tick  # closing menus would say no
            return 0j, ai.pulse('stone', 0, 3000), 'use door ' + door.name  # asks first; the second press says yes
        if door:
            return door.pos - f.pos, ai.pulse('door', 0, 500), 'use door ' + door.name
        if hint.get('leave') and f.zone not in (CAMP, 'caOUT_Town') and not any(w in f.zone for w in self.worlds) and ai.fit(f):
            return 0j, ai.pulse('town portal', 14, 7500), 'town portal'
        # A side cave, while we know where to look outside.
        if f.zone not in (CAMP, 'caOUT_Town') and any(at for _, at in hint.get('doors', {}).values()) and ai.fit(f) \
                and not any(p in f.zone or p in f.area for p in hint['doors']):
            return 0j, ai.pulse('town portal', 14, 7500), 'town portal'
        boss = next((a for a in f.actors if a.name == 'Belial'), None)
        if boss and abs(boss.pos - f.pos) < 45 and f.hp > .45:
            gap = boss.pos - f.pos
            return (gap, -1, 'approach Belial') if abs(gap) > 24 else (gap, ai.pulse('boss', 0, 450), 'fight Belial')
        # Big machines stop the hero well short of their middle. A cage can also be all that keeps
        # the enemies behind it away from us, so they needn't be dead first.
        big = next((a for a in f.actors if a.kind == 'G' and a.quest and 8 < abs(a.pos - f.pos) < 27), None)
        if big and ai.fit(f, 14) and (abs(big.pos - f.pos) < 24 or f.nav and f.nav[2] < 8):
            return big.pos - f.pos, ai.pulse('operate', 0, 600), 'use machine ' + big.name
        active = {q for q, _ in steps}
        if f.zone == CAMP and ai.junk and ai.vendor is None and self.shopped != self.visited[CAMP]:
            self.shopped = self.visited[CAMP]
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
                              if f.zone == 'caOUT_Town']
            # A door is not always where it was in another game. Standing there without seeing it is proof.
            self.empty |= {p for p in spots if abs(p - f.pos) < (25 if f.nav and f.nav[1] == 1 and f.nav[2] < 3 else 9) and not any(
                abs(a.pos - p) < 20 and a.ident in self.ways and leads(self.ways[a.ident]) for a in f.actors)}
            spots = [p for p in spots if p not in self.empty]
            f.marker = min(spots, key=lambda p: abs(p - f.pos), default=None)
        lead = next((a for a in f.actors if a.name == 'EnchantressNPC'), None)
        if lead:
            self.lead = f.world, lead.pos  # also before the step that follows her
        meet = hint.get('meet')
        if meet and f.zone == 'caOUT_Town' and abs(meet - f.pos) < 12:
            self.met = steps
        if meet and f.zone == 'caOUT_Town' and getattr(self, 'met', None) != steps:
            f.marker = meet
        elif hint.get('follow'):
            if getattr(self, 'lead', (0, 0))[0] == f.world:
                f.marker = self.lead[1]
        elif hint.get('at') and not f.marker and f.zone == 'caOUT_Town' and not (
                f.tick - self.started > 600000 and f.tick // 180000 % 2):  # they don't help: look around at times
            f.marker = ai.follow(f, steps, hint['at']) or hint['at'][-1]
        if f.marker or any(a.ident in self.doors or a.ident in self.people or a.name in self.names for a in f.actors):
            return
        if CAMP in self.worlds and f.zone != CAMP and ai.fit(f):
            return 0j, ai.pulse('town portal', 14, 7500), 'town portal'

    def priority(self, ai, f, a, d):
        if a.kind == 'E' and any(n in a.name for n in BARRED) and d > 9:
            # A wide one stops us before we are near it. If we still get on, leave it alone.
            return d - 146 if 700 < f.tick - ai.idle_since < 6000 else 999
        if a.kind == 'E' and (d < 8 or a.name in self.names and d < 60):
            return d - 148
        if a.kind == 'G' and '_door_' in a.name and d < 16:
            return d - 147  # shut, and maybe on the way to the portal we know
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

    def decide(self, f):
        for a in f.actors:
            if a.ident in f.ways:
                a.name = a.name.replace('portal', 'Portal')  # some ladders are spelled that way
        return super().decide(f)

    def reachable(self, f, a):
        return a.name == 'Belial' or super().reachable(f, a)  # he stands beyond the edge of the floor

    def fit(self, f, clear=30):
        return not any(a.kind == 'E' and abs(a.pos - f.pos) < clear and not any(n in a.name for n in BARRED) for a in f.actors)

    def sell(self, f):
        """Sell what is marked as junk to the pedlar in the camp, and go back if we left for that."""
        since = f.tick - self.sale_at
        def then(state, vector, button, reason):
            self.vendor, self.sale_at = state, f.tick
            return vector, button, reason
        if self.vendor == 'outbound':
            if f.zone != CAMP:
                return 0j, self.pulse('vendor portal', 14, 7500), 'town portal'
            self.vendor, self.back = 'shop', True
        if f.zone != CAMP:
            return then(None, 0j, -1, 'resume campaign')
        if self.vendor == 'shop':
            pedlar = next((a for a in f.actors if 'Vendor_Peddler' in a.name), None)
            to = (pedlar.pos if pedlar else 286+276j) - f.pos
            if abs(to) > 5:
                return to, -1, 'approach merchant'
            return then('trade', 0j, 0, 'talk to merchant')
        if self.vendor == 'trade' and since > 1300:
            return then('sell', 0j, 7, 'switch to sell')
        if self.vendor == 'sell' and since > 900:
            return then('sold', 0j, 5, 'sell marked junk')
        if self.vendor == 'sold' and since > 900:
            return then('return' if self.back else None, 0j, 1, 'close shop')
        if self.vendor == 'return' and since > 900:
            portal = next((a for a in f.actors if a.name == 'hearthPortal'), None)
            if not portal:
                return then(None, 0j, -1, 'resume campaign') if since > 20000 else (310+273j - f.pos, -1, 'return to portal')
            to = portal.pos - f.pos
            return (0j, self.pulse('return', 0, 850), 'take return portal') if abs(to) < 7 else (to, -1, 'return to portal')
        return 0j, -1, 'trade'
