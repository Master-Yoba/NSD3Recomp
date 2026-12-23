"""Inventory wheel checks driven only by controller inputs and the comparison UI."""
from campaign_hud import best_row, capture, pixels

# Centers in the 1080p English inventory. Weapons get their own review.
SLOTS = [('chest',480,151), ('head',576,151), ('shoulders',399,193),
         ('gloves',344,259), ('wrists',712,259), ('belt',345,443),
         ('legs',403,514), ('feet',483,550), ('off hand',733,353)]


def offer(path, x, y):
    count = pixels(path, 0, 0, 1920, 1080)
    gold = lambda b,g,r: r>200 and g>105 and b<90
    if not count or count(x-36,y-36,72,72,gold) < 100:
        return None
    if count(1320,160,170,29,gold) < 65 or count(930,161,120,26,gold) < 45:
        return None
    return best_row(count)


class Review:
    def __init__(self, tick):
        self.queue = [(10,'open armor',800)]
        for name,x,y in SLOTS:
            dx,dy = x-528, (y-353)*1.45
            self.queue.append((complex(dy-dx,dy+dx)/250,name,500))
            self.queue.append(((x,y),name,300))
        self.queue.append((1,'close armor',600))
        self.at = tick

    def advance(self, ai, f):
        ai.idle_since = ai.last_move = f.tick
        action, name, delay = self.queue[0]
        if f.tick < self.at:
            return self.stick if action == 'hold' else 0j,-1,'inventory wait'
        self.queue.pop(0)
        self.at = f.tick+delay
        if isinstance(action, complex):
            # Hold the stick long enough to move the category highlight.
            self.queue.insert(0, ('hold',name,200))
            self.stick = action
            return action,-1,'browse '+name
        if action == 'hold':
            return 0j,-1,'settle '+name
        if isinstance(action, tuple):
            row = capture(ai.folder, lambda p: offer(p,*action))
            if row is not None:
                self.queue[:0] = ([(0,'select '+name,550)] + [(15,'next '+name,400)]*row
                                  + [(0,'equip '+name,650)])
            return 0j,-1,f'compare {name} row {row}'
        return 0j,action,name


class Training(Review):
    """Configure level 12 skills via the same wheel as the armor review."""
    def __init__(self, tick):
        self.at = tick
        self.queue = [(10, 'open inventory', 700), (7, 'skills', 750)]
        for stick, name, centers, desired in (
                (1-1j, 'Cleave / Rupture', (1000,1123,1245,1367), 1),
                (-1.6j, 'Rend / Ravage', (943,1065,1184,1307,1428), 1),
                (-.8-1.35j, 'Ground Stomp / Deafening Crash', (1000,1123,1245,1367), 0),
                (1.8-.32j, 'Ruthless', (875,983), 1)):
            self.queue.append((stick, name, 450))
            self.queue.append(('check', name, (centers, desired)))
        self.queue.append((1, 'leave skills', 650))

    def advance(self, ai, f):
        action, name, data = self.queue[0]
        ai.roll_at = f.tick + 18000
        if action != 'check' or f.tick < self.at:
            return super().advance(ai, f)
        self.queue.pop(0)
        centers, desired = data
        passive = name == 'Ruthless'

        def selection(path):
            count = pixels(path, 0, 0, 1920, 1080)
            if not count or count(660, 54, 132, 45, lambda b,g,r: r>165 and g<60 and b<50)<115:
                return None
            checks = [i for i,x in enumerate(centers)
                      if count(x-25,292,50,40,lambda b,g,r:g>135 and r<110 and b<90)>100]
            if not checks and passive:
                return 0
            return checks[0] if len(checks)==1 else None

        current = capture(ai.folder, selection)
        if current is not None:
            steps = [14 if desired>current else 12]*abs(desired-current)
            buttons = [0]+steps+([0] if passive else [0,0,1,1])
            self.queue[:0] = [(b,name,520) for b in buttons]
        return 0j,-1,f'check {name} selection {current}'


def inferior_rows(path, x, y):
    """Only select rows showing a loss, no primary benefit, and no large recovery gain."""
    count = pixels(path, 0, 0, 1920, 1080)
    gold = lambda b,g,r: r>200 and g>105 and b<90
    if (not count or count(x-36,y-36,72,72,gold)<100 or
            count(1320,160,170,29,gold)<65 or count(930,161,120,26,gold)<45):
        return []
    rows = []
    for row, center in enumerate((346,519,692,865)):
        red = lambda b,g,r: r>165 and g<55 and b<50
        green = lambda b,g,r: g>155 and r<180 and b<80
        losses = count(910,center-9,140,18,red)
        gains = count(910,center-9,140,18,green)
        recovery = count(1088,center-9,44,18,green)
        if losses>65 and gains<10 and recovery<75:
            rows.append(row)
    return rows


class Triage(Review):
    def __init__(self, tick):
        self.at = tick
        self.queue = [(10,'open inventory',800)]
        for name,x,y in [('weapon',325,353)]+SLOTS[:-1]:
            dx,dy = x-528, (y-353)*1.45
            self.queue.append((complex(dy-dx,dy+dx)/250,name,500))
            self.queue.append(('check',name,(x,y)))
        self.queue.append((1,'close inventory',750))

    def advance(self, ai, f):
        action,name,data = self.queue[0]
        ai.roll_at = f.tick+18000
        if f.tick>=self.at and action=='check':
            self.queue.pop(0)
            rows = capture(ai.folder, lambda p: inferior_rows(p,*data))
            if rows:
                self.marked = True
                row = rows[0]
                self.queue[:0] = ([(0,'browse '+name,550)]+[(15,'next row',400)]*row
                                  +[(5,'mark junk',600),(1,'leave list',600)])
            return 0j,-1,f'triage {name} {rows}'
        if name=='close inventory' and f.tick>=self.at and getattr(self,'marked',False):
            ai.junk += 1
        return super().advance(ai,f)


def unidentified_head(path):
    # Question mark on an orange item in the first row of Head.
    c = pixels(path, 0, 0, 1920, 1080)
    return (c and c(540,115,72,72,lambda b,g,r:r>200 and g>105 and b<90)>150
            and c(807,230,77,103,lambda b,g,r:b>180 and b>r+40)>150
            and c(806,205,84,133,lambda b,g,r:r>200 and 100<g<200 and b<50)>900)


def identified_upgrade(path):
    # Identify leaves the helmet selected in the details view. Its arrows
    # are offset from those in the scrollable list.
    c = pixels(path, 0, 0, 1920, 1080)
    green = lambda b,g,r: g>155 and r<180 and b<80
    return (c and all(c(x,356,45,19,green)>40 for x in (935,1017,1105))
            and c(930,356,227,19,lambda b,g,r:r>165 and g<55 and b<50)<10)


def deeper_weapon(path):
    # Only navigate relative to the fourth row if the orange selection
    # outline actually made it there. New pickups change the sort order.
    c = pixels(path, 0, 0, 1920, 1080)
    if c and c(792,709,378,10,lambda b,g,r:r>220 and 70<g<200 and b<50)>400:
        return best_row(c, weapon=True, burst=True)


def repair_tab(path):
    c = pixels(path, 0, 0, 1920, 1080)
    return c and c(1005,50,180,50,lambda b,g,r:r>175 and g<80)>140


class BossGear(Training):
    """Visit Tashun's repair tab, then prepare for sustained single-target combat."""
    def __init__(self, tick):
        self.at = tick+1350
        self.queue = [(7,'sell tab',650), (7,'repair tab',700),
                      ('read','repair',repair_tab), (1,'exit vendor',800),
                      (10,'open main hand',900), ('read','damage',None),
                      (-1.36-.97j,'head',500), ('read','identify',unidentified_head),
                      (7,'skills',750), (1-1j,'primary',450),
                      ('check','Frenzy / Sidearm',((1000,1123,1245,1367),2)),
                      (1,'close inventory',700)]

    def advance(self, ai, f):
        action, name, reader = self.queue[0]
        if action != 'read' or f.tick < self.at:
            return super().advance(ai, f)
        from campaign_hud import weapon_row
        self.queue.pop(0)
        self.at = f.tick+300
        if name == 'damage':
            row = capture(ai.folder, lambda p: weapon_row(p, burst=True))
            self.queue[:0] = [(0,'weapon list',600)]
            if row is None:
                self.queue[1:1] = [(15,'scroll weapon',480)]*4 + [('read','more',deeper_weapon)]
            else:
                self.queue[1:1] = [(15,'next weapon',480)]*row + [(0,'equip weapon',700)]
        elif name == 'more':
            row = capture(ai.folder, reader)
            if row is None:
                self.queue.insert(0,(1,'leave weapon list',650))
            else:
                self.queue[:0] = [(13,'previous weapon',480)]*(3-row) + [(0,'equip weapon',750)]
        elif name == 'repair' and capture(ai.folder, reader):
            self.queue.insert(0,(2,'repair all',900))
        elif name == 'identify' and capture(ai.folder, reader):
            self.queue[:0] = [(0,'select head',650), (3,'identify legendary',4000),
                              ('read','helmet',identified_upgrade)]
        elif name == 'helmet':
            if capture(ai.folder, reader):
                self.queue.insert(0,(0,'equip identified helmet',700))
            else:
                self.queue.insert(0,(1,'leave list',700))
        return 0j,-1,'review '+name
