"""Act I continuation from the Desolate Chamber checkpoint."""

class Chapter:
    def __init__(self):
        self.target = ()
        self.started = 0
        self.stage = None
        self.trained = False
        self.visited = []

    def plan(self, ai, f):
        self.target = ()
        from campaign_armor import Review
        safe = (not any(a.kind == 'E' for a in f.actors) and f.hp>.95
                and not (ai.drop and f.tick-ai.drop[1]<1200) and f.tick>=ai.compare_at)
        if (ai.folder and safe and not ai.pending and not getattr(self,'queen_review',False)
                and any(q[:3]==(72546,47,1) for q in f.quests)):
            self.queen_review = True
            ai.checked_weapon = self.reviewed = 0
            return 0j,-1,'review boss drops'
        if ai.folder and safe and not ai.pending and f.level > getattr(self,'reviewed',0):
            self.reviewed = f.level
            self.review = Review(f.tick)
        review = getattr(self,'review',None)
        if review and review.queue:
            return review.advance(ai,f)
        if (safe and ai.junk and f.free is not None and f.free<25 and
                f.zone=='trOUT_Town' and abs(f.pos-(2950+2790j))<90):
            ai.vendor = 'shop'
            return ai.sell(f)
        if not getattr(self, 'trained', False) and f.level>=12 and safe and ai.folder:
            from campaign_armor import Training
            self.trained = True
            self.review = Training(f.tick)
            return self.review.advance(ai,f)
        if (safe and ai.folder and not ai.pending and f.free is not None and f.free<=6
                and ai.vendor is None and not getattr(self,'triaged',False)
                and f.tick>=getattr(self,'next_triage',0)):
            from campaign_armor import Triage
            self.next_triage = f.tick+180000
            self.triaged = True
            self.review = Triage(f.tick)
            return self.review.advance(ai,f)
        if f.free is not None and f.free > 6:
            self.triaged = False
        if (safe and ai.junk and f.free in (5, 6) and hasattr(self,'next_triage')
                and (f.zone.startswith('trDun_Leoric_Level') or
                     (f.zone=='trOUT_Town' and f.pos.imag>3500))):
            ai.vendor = 'outbound'
            ai.return_entry = ai.entry
            ai.saved_search = (ai.nodes, ai.scanned, ai.trail, ai.visits)
            return ai.sell(f)
        # Use Overpower when closing on a pack.
        if f.level >= 10 and not ai.pending:
            enemies = [a for a in f.actors if a.kind=='E' and abs(a.z-f.z)<7 and abs(a.pos-f.pos)<10]
            if enemies and ai.pulse('overpower',2,10500)==2:
                closest = min(enemies,key=lambda a:abs(a.pos-f.pos))
                return closest.pos-f.pos, 2, 'overpower'
        if (ai.folder and not getattr(self,'serviced',False)
                and (getattr(self,'repair_trip',False) or
                     (f.zone=='trDun_Leoric_Level03' and safe and not ai.pending
                      and (any(a.name=='Boss_Portal_Butcher' for a in f.actors)
                           or any(q[:3]==(72801,7,1) for q in f.quests))))):
            return self.service(ai,f)
        stage = (f.zone, tuple(f.quests))
        if self.stage != stage:
            if self.stage and self.stage[0] != f.zone and f.zone=='trOUT_Town':
                self.visited.append(f.pos)
            self.stage = stage
            self.started = f.tick
        if not f.marker and f.pins:
            f.marker = min((p for q,p in f.pins), key=lambda p: abs(p-f.pos))
        command = None
        for route in (self.broken_blade, self.drowned_temple, self.wortham, self.trailing_the_coven):
            command = command or route(ai, f)
        command = command or self.imprisoned_angel(ai, f, safe)
        if f.zone == 'trOUT_Town' and abs(f.pos - (2950+2790j)) < 260 and any(
                q[2] == 1 and (q[0] == 72738 and q[1] in (112, 8, 26, 28, 12, 14, 30, 38, 69)
                               or q[0] == 72546 and q[1] in (29, 36, 10, 51)
                               or q[0] == 72801 and q[1] in (21, 65, 2, 34, 17, 19, 36, 7)) for q in f.quests):
            # Back in town in the middle of a quest. The map opens on the right waypoint.
            self.target = ('Waypoint_Town',)
            f.marker = 2982+2835j
        return command

    def broken_blade(self, ai, f):
        king = next((q[1] for q in f.quests if q[0]==72061 and q[2]==1), None)
        if f.zone == 'a1trDun_Tyrael_Level09' and king == 52:
            return 0j, ai.pulse('town portal',14,7000), 'return to Tristram'
        meteor = next((q[1] for q in f.quests if q[0]==117779 and q[2]==1), None)
        if meteor == 5 and f.zone != 'trOUT_Town':
            return 0j, ai.pulse('town portal',14,7100), 'bring shard to Cain'
        if meteor == 10:
            if f.zone != 'trOUT_Town':
                self.target = ('g_Portal_ArchTall_Orange',)
                # With routes, heading for the entry and exploring from it would undo each other.
                f.marker = None if f.nav else ai.entry
            else:
                # Sweep the field between the cemetery and the northern road.
                points = [2280+700j, 2490+765j, 2650+815j, 2620+1010j,
                          2520+1200j, 2410+1310j, 2240+1180j, 2210+960j,
                          2210+770j, 2000+620j, 1920+420j, 1780+350j,
                          1620+530j, 1770+710j, 1930+790j, 2100+1300j]
                index = getattr(self,'field_index',0)
                if abs(f.pos-points[index]) < 35 or f.tick-self.started > 38000:
                    self.field_index = index = (index+1)%len(points)
                    self.started = f.tick
                f.marker = f.marker or points[index]
        # Step 10 starts in the field, so in town or on the road it is after a reload or a death.
        back = meteor == 10 and f.zone == 'trOUT_Town' and (f.pos.real > 2700 or f.pos.imag > 1500)
        if (meteor == 1 or back) and f.pos.real < 2500:
            f.marker = 2140+1825j if f.pos.imag>1860 else 2110+1480j
        elif meteor == 1 or back:
            self.target = ('Waypoint_Town',)
            f.marker = 2982+2835j
        elif f.zone == 'trOUT_Town' and king != 48 and f.pos.real > 2700:
            self.target = ('Cain',)
            f.marker = 3020+2805j
        if f.zone == 'trOUT_Town' and king == 48:
            self.target = ('Waypoint_Town',)
            f.marker = 2982+2835j

        if f.zone == 'a1trDun_Level07':
            self.target = ('Boss_Portal_SkeletonKing','trDun_SkeletonKing_Sealed_Door')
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
            if x < 370 and y < 530:
                f.marker = 343+484j

        if f.zone == 'a1trDun_King_Level08':
            self.target = ('g_Portal_Rectangle_Blue',)
            x,y = f.pos.real,f.pos.imag
            f.marker = 340+424j if y>435 else 255+425j if x>270 and y>405 else 255+300j if y>315 else 340+252j

        if f.zone == 'trOUT_Town' and meteor is None and not any(q[0]==72738 for q in f.quests) and any(q[:3]==(117779,7,2) for q in f.quests):
            self.target = ('Leah',)
            f.marker = 2941+2800j

    def drowned_temple(self, ai, f):
        blade = next((q[1] for q in f.quests if q[0]==72738 and q[2]==1),None)
        if blade:
            self.target = ()
            f.marker = None
            if f.zone == 'trOUT_Town':
                if f.pos.real>2800:
                    self.target = ('Waypoint_Town',)
                    f.marker = 2982+2835j
                else:
                    f.marker = 1840+818j if f.pos.real>1870 else 1490+820j

        if blade == 112:
            f.marker = 1434+794j if f.pos.real>1446 else 1210+813j

        if blade == 8:
            f.marker = 1260+645j

        if blade == 26 or (blade == 14 and f.zone=="trOUT_Town"):
            x,y = f.pos.real, f.pos.imag
            if x<1160:
                if x<580 and y<760:
                    f.marker = 590+670j if y<680 or x>572 else 554+666j
                elif x<800:
                    f.marker = 610+780j if x<609 and y<770 else 835+840j
                else:
                    f.marker = 944+740j if x<922 else 1060+740j if x<1000 else 1207+740j
            elif y>775:
                f.marker = 1258+794j if x>1270 else 1258+750j
            elif f.z>42:
                f.marker = 1207+741j if abs(x-1207)>7 else 1207+684j
            else:
                f.marker = 1207+692j if y>705 else 1256+690j

        if blade == 69 and not any(a.kind=='E' and abs(a.pos-f.pos)<40 for a in f.actors):
            # The guardians rise on both sides of the court, some of them out of sight.
            side = getattr(self,'court',270+338j)
            if abs(f.pos-side) < 14:
                side = 285+290j if side.imag > 320 else 270+338j
            self.court = f.marker = side

        if blade == 28:
            x,y=f.pos.real,f.pos.imag
            f.marker = 1310+745j if x>1300 and y<730 else 1200+745j if x>1220 else 990+740j

        if blade in (12,14) and 'nephalem' in f.zone.lower():
            count = next(q[3:5] for q in f.quests if q[0]==72738)
            if getattr(self,'cave',None) != f.world:
                self.cave, self.initial = f.world, count
            if blade != 12 or count != self.initial:
                self.target = ('g_Portal_Square_Orange',)
                for a in f.actors:
                    if a.name in self.target and abs(a.pos-f.pos)<12:
                        return a.pos-f.pos, ai.pulse('portal',0,500), 'enter '+a.name
                f.marker = ai.entry
            return
        if blade == 12:
            f.marker = 835+740j if f.pos.real>930 else None
            if f.zone=='trOUT_Town':
                if f.pos.real < 900:
                    points = [430+885j, 565+760j, 560+570j, 410+520j,
                              250+580j, 275+745j, 520+710j, 690+520j,
                              760+730j, 680+910j, 400+990j, 235+900j]
                    i = getattr(self, 'wood_index',1)
                    if abs(f.pos-points[i])<43 or f.tick-self.started>35000:
                        self.wood_index = i = (i+1)%len(points)
                        self.started = f.tick
                    f.marker = points[i]

        if blade == 14 and f.zone=='trOUT_Town' and any(q[0]==72738 and q[3]==1 for q in f.quests):
            f.marker = 1207+745j if x<1230 and y<735 else 1308+745j if x<1300 else 1308+685j

        if blade == 30 and f.zone=='trOUT_Town':
            x,y=f.pos.real,f.pos.imag
            if f.z<15:
                self.target = ('g_Portal_Rectangle_Orange',)
            f.marker = complex(1307 if x>1256 else 1207,698) if y>714 else 1256+697j if f.z>14 else 1256+650j

        if blade == 38:
            f.marker = 290+375j if f.pos.real>330 else 160+220j

        if blade == 103:
            f.marker = 260+274j if f.pos.imag>292 else 100+274j

        if blade == 56:
            if f.zone != 'trOUT_Town':
                return 0j, ai.pulse('town portal',14,7100), 'return glowing shard'
            self.target = ('Cain',)
            f.marker = 3020+2805j

    def wortham(self, ai, f):
        town = next((q[1] for q in f.quests if q[0]==73236 and q[2]==1), None)
        if town:
            self.target = ()
            f.marker = None
        if town == 34:
            self.target = ('Ferryman',)
            x,y=f.pos.real,f.pos.imag
            if x < 3005 and y > 2750:
                f.marker = 3020 + 2802j
            elif y > 2725:
                f.marker = 3020 + 2710j
            elif x > 2955 and y > 2670:
                f.marker = 2940 + 2710j
            elif y > 2620:
                f.marker = 2935 + 2608j
            else:
                f.marker = 3130 + 2590j

        if town in (20,63):
            if f.pos.real < 574 and 665 < f.pos.imag < 875:
                f.marker = 538 + 886j
            elif f.pos.real < 580 and f.pos.imag >= 875:
                f.marker = 601 + 882j
            elif f.pos.imag > 833:
                f.marker = 612 + 810j
            elif f.pos.real < 599 and f.pos.imag > 670:
                f.marker = 618 + 810j
            elif f.pos.imag > 675:
                f.marker = 624 + 640j
            elif f.pos.imag > 610:
                f.marker = 612 + 587j
            else:
                f.marker = 554 + 551j

        if town in (16,59):
            f.marker = 557+564j

        if town == 65:
            self.target = ('g_Portal_Square_Orange',)
            f.marker = 515+580j

        if town == 67:
            f.marker = 178+147j if f.pos.imag<132 else 75+146j
        if town == 69:
            if 'ChapelCellar' in f.zone:
                return 0j, ai.pulse('town portal',14,7100), 'report to Cain'
            if f.zone == 'trOUT_Town':
                self.target = ('Boss_Portal_BinklesHulkOut',) if f.pos.real<2955 else ('Cain',)
                f.marker = 2950+2809j if f.pos.real>2955 else 2922+2790j
            if f.zone=='trOut_Tristram_Inn':
                f.marker = 82+122j

        if any(q[:3]==(73236,9,2) for q in f.quests) and not any(q[0]==72546 for q in f.quests):
            self.target = ('Leah',)
            f.marker = 2950+2796j

    def trailing_the_coven(self, ai, f):
        coven = next((q[1] for q in f.quests if q[0]==72546 and q[2]==1), None)
        if coven:
            self.target = ()
            f.marker = None
        if coven == 8:
            if f.zone=='trOUT_Town':
                self.target = ('hearthPortal',) if any(a.name=='hearthPortal' for a in f.actors) else ('Waypoint_Town',)
                f.marker = 2985+2800j
            elif 'ChapelCellar' in f.zone:
                self.target = ('g_Portal_Rectangle_Blue',)
                f.marker = 178+147j if f.pos.real<158 else 177+51j

            elif f.zone=='trOUT_TownAttack':
                x,y=f.pos.real,f.pos.imag
                if x < 298 and f.z < 69:
                    f.marker = 269 + 290j if f.z > 44 else 222 + 317j
                elif x < 280 and f.z < 87:
                    f.marker = 218 + 258j
                elif x < 538 and y > 559:
                    f.marker = 555 + 596j
                elif y > 540:
                    f.marker = 567 + 521j
                elif x > 450:
                    f.marker = 425 + 506j
                elif x > 313:
                    f.marker = 300 + 407j
                elif x > 142 and y > 411:
                    f.marker = 120 + 425j
                elif y > 354:
                    f.marker = 132 + 343j
                elif y > 265:
                    f.marker = 153 + 243j
                else:
                    f.marker = 218 + 260j
                self.target = ('g_Portal_Rectangle_Orange','g_Portal_ArchTall_Orange')

        if coven == 31:
            f.marker = 291+360j
            if abs(f.pos-f.marker)<13:
                return f.marker-f.pos, ai.pulse('captive',0,580), 'talk through web'

        if coven in (21,23):
            f.marker = 313+349j if coven==21 else 291+360j
            if coven==23 and abs(f.pos-f.marker)<13:
                return f.marker-f.pos, ai.pulse('venom',0,550), 'free Karyna'

        if coven==26 and f.zone=='a1Dun_SpiderCave_02':
            self.target = tuple(a.name for a in f.actors if 'Portal' in a.name and a.pos.real<330)
            f.marker = 234+361j

        if coven == 47:
            self.target = ('Mystic_B',)
            f.marker = 2325+4950j if f.pos.imag<4937 else 2238+4951j

        if coven==29:
            x,y=f.pos.real,f.pos.imag
            if x < 2324 and y > 4910:
                f.marker = 2345 + 4950j
            elif (x > 2410 or x < 2355 or y > 4880) and y > 4730:
                f.marker = 2385 + 4855j
            elif y > 4804 and abs(x - 2391) > 4:
                f.marker = 2391 + 4830j
            else:
                f.marker = 2391 + 4510j

        if coven==29 and f.pos.imag<4650:
            points = [2310+4410j,2310+4180j,2140+4060j,2031+4005j,2080+4400j,2150+4240j,
                      2300+4230j,2460+4200j,2590+4320j,2600+4480j,
                      2450+4540j,2260+4550j,2170+4430j,2000+4270j,
                      1960+4130j,2140+4050j,2340+4070j,2500+4070j,2590+4200j,2530+4090j,2470+4000j,
                      2470+3960j,2340+3780j,2130+3790j,1970+3990j,
                      1860+3870j,1850+4120j,1900+4410j,2170+4200j]
            i = getattr(self, 'highland_index',0)
            if abs(f.pos-points[i])<35 or f.tick-self.started>33000:
                self.highland_index = i = (i+1)%len(points)
                self.started = f.tick
            f.marker = points[i]

        if coven==36:
            if f.pos.imag < 4052 and f.pos.real > 1860:
                f.marker = 1948 + 4075j
            elif f.pos.real > 1923:
                f.marker = 1918 + 4073j
            elif f.pos.real > 1845:
                f.marker = 1830 + 4075j
            else:
                f.marker = 1470 + 4075j

        # Each switchback climbs ten units. Stay on this floor until the turn.
        if coven==10:
            x,y=f.pos.real,f.pos.imag
            if x<1720 or getattr(self,'north',False):
                self.north = True
            elif f.z<9:
                f.marker = 1917+4072j if x>1927 else 1908+3965j
            elif f.z<17:
                if y>3935:
                    f.marker = 1914+3910j
                elif x>1887:
                    f.marker = 1880+3907j
                else:
                    f.marker = 1867+3945j
            elif f.z>=37:
                f.marker = 1740+4140j if y<4100 else 1500+4160j
            elif x<1822 or f.z>23:
                f.marker = 1800+3910j if y>3940 else 1730+3920j
            elif y<4100:
                f.marker = 1855+4140j
            else:
                f.marker = 1610+4160j

        if coven==10 and f.nav is not None:
            f.marker = 1060+3530j  # the route planner finds the switchbacks itself
        elif coven==10 and getattr(self,'north',False):
            if f.z>45:
                f.marker = 1420+3955j if y<3946 and f.z<58 else 1270+3956j if x>1310 else 1060+3730j if x>1080 else 1060+3530j
            elif x>1500 or y<3990:
                f.marker = 1480+4020j
            else:
                f.marker = 1436+4014j if abs(x-1436)>9 else 1436+3935j

        if coven==51:
            if f.pos.imag<3460 and abs(f.pos.real-1080)>14:
                f.marker = 1080+3435j
                return
            if f.pos.imag>3570:
                self.target = ('TrOut_Highlands_Manor_Front_Gate',)
            else:
                self.target = tuple(a.name for a in f.actors if 'Portal' in a.name)
            f.marker = 1080+3360j

        # Take the unblocked staircase to the side room and balcony.
        if coven==34 and f.zone=='a1dun_Leor_Manor':
            x,y=f.pos.real,f.pos.imag
            if abs(x - 370) > 23 and f.z < 7:
                f.marker = 370 + 646j
            elif f.z < 10:
                f.marker = 370 + 610j
            elif x < 360 and y < 605:
                f.marker = 354 + 610j
            elif x < 384 and f.z < 16:
                f.marker = 387 + 612j
            elif f.z < 25:
                f.marker = 424 + 571j
            elif x < 463 and y > 572:
                f.marker = 471 + 584j
            elif y > 542 or (y < 511 and x > 430):
                f.marker = 459 + 527j
            else:
                f.marker = 324 + 527j

        if coven==34 and f.zone=='a1dun_Leor_Manor' and f.z>24 and (f.pos.real<390 or f.pos.imag<500):
            f.marker = 370+305j

        if coven==34 and f.zone=='a1dun_Leor_Manor' and f.pos.imag<480:
            f.marker = 447+427j if f.z>15 and f.pos.imag<444 else 380+380j

        if any(q[:3]==(72546,16,2) for q in f.quests) and not any(q[0]==72801 for q in f.quests):
            self.target = ('A1C1DyingCaravanGuy',)
            f.marker = 369+359j

    def imprisoned_angel(self, ai, f, safe):
        angel = next((q[1] for q in f.quests if q[0]==72801 and q[2]==1),None)
        if angel:
            self.target = ()
            f.marker = None
        if angel==1 and f.zone=='a1dun_Leor_Manor':
            if f.z<-20:
                self.target = ('g_Portal_RectangleTall_Orange',)
                f.marker = 446+385j

        if angel and f.zone.startswith('trDun_Leoric_Level'):
            if getattr(self,'floor',None)!=f.world:
                self.floor = f.world
                self.unseen = {}
                self.probe_at = self.started + 30000
            for a in f.actors:
                if a.kind=='E':
                    self.unseen.setdefault(a.ident,a.pos)
            if not ai.retrace and f.tick>self.probe_at and not any(a.kind=='E' for a in f.actors):
                self.probe_at = f.tick+18000
                targets = list(self.unseen.values())
                if targets and ai.nodes:
                    p = max(targets,key=lambda t:min(abs(t-n[0]) for n in ai.nodes))
                    self.probe(ai,f,p)
                    self.unseen = {k:v for k,v in self.unseen.items() if abs(v-p)>24}

        # Keep to the open side of the spike switch before crossing the blades.
        if (angel==21 and abs(f.pos-(643+807j))<75 and f.pos.real>600 and
                any('Spike_Spawner_Switch' in a.name and abs(a.pos-(643+805j))<5 for a in f.actors)):
            ai.retrace.clear()
            f.marker = 662+821j if f.pos.imag<817 and f.pos.real>632 else 575+821j

        if angel == 2 and f.zone == 'trOut_Highlands_DunExteriorA':
            f.marker = 510+215j if f.pos.imag>261 else 190+235j

        if angel == 17 and f.zone == 'trDun_Jail_Level01':
            self.free_prisoners(ai, f)

        if angel == 19 and f.zone == 'trDun_Jail_Level01':
            ai.retrace.clear()
            x, y = f.pos.real, f.pos.imag
            if y<430 and x<469:
                f.marker=323+352j if y>375 and x<337 else 486+355j
            elif y<565:
                f.marker=483+585j
            else:
                f.marker=340+580j

        if angel == 36 and f.zone == 'trDun_Jail_Level01':
            if ai.folder and safe and not ai.pending and not getattr(self,'warden_review',False):
                self.warden_review = True
                ai.checked_weapon = self.reviewed = 0
                return 0j,-1,'review Warden drops'
            ai.retrace.clear()
            self.target = ('g_Portal_Arch_Orange',)
            if f.pos.real<385 and f.pos.imag<593:
                f.marker = 362+605j
            elif f.pos.real<472:
                f.marker = 485+596j
            elif f.pos.real>674 and f.pos.imag>591:
                f.marker = 690+574j
            elif f.z>-35 and (f.pos.real<550 or f.pos.imag>591):
                f.marker = 520+675j if f.pos.imag<650 and f.pos.real<550 else 705+661j
            else:
                f.marker = 540+582j

        if (angel == 36 and f.zone == 'trDun_Leoric_Level03' and
                abs(ai.entry-(320+1060j))<30 and not getattr(self,'crossed',False)):
            # Check the side passage at the junction before revisiting the entrance.
            x, y = f.pos.real, f.pos.imag
            if 738<x<890 and 510<y<790:
                ai.retrace.clear()
                if y>646:
                    f.marker = 825+622j
                elif x>782 and y>568:
                    f.marker = 761+624j
                else:
                    f.marker = 771+460j
            if y<510:
                self.crossed=True

        if (angel==36 and f.zone=='trDun_Leoric_Level03' and ai.nodes and
                abs(ai.entry-(320+1060j))<30 and not getattr(self,'reached_end',False)):
            if f.pos.imag>1170 and f.pos.real>770:
                ai.retrace.clear()
                f.marker = 1060+1310j if f.pos.imag<1280 else 739+1300j
                if f.pos.real<790:
                    self.reached_end = True
            elif not ai.retrace and f.tick>getattr(self,'fork_at',0):
                self.fork_at = f.tick+40000
                self.probe(ai,f,1060+1301j)

        if angel == 7 and f.zone == 'trDun_ButchersLair_02':
            if getattr(self,'arena',None) != f.world:
                self.arena = f.world
                self.wells = {124+62j:0, 62+126j:0}
            wells = [p for p,t in self.wells.items() if f.tick>t]
            if f.hp < .47 and wells and f.tick-ai.last_press.get('drank',0)>1300:
                well = min(wells,key=lambda p:abs(p-f.pos))
                delta = well - f.pos
                if abs(delta)<13:
                    if getattr(self,'using',None)!=well:
                        self.using, self.well_at=well,f.tick
                    if f.tick-self.well_at>1800:
                        self.wells[well]=f.tick+40000
                        self.using=None
                        ai.last_press['drank']=f.tick
                    return delta,ai.pulse('well',0,260),'use healing well'
                boss = next((a for a in f.actors if a.name=='Butcher'),None)
                if boss and abs(boss.pos-f.pos)<17:
                    toward = boss.pos-f.pos
                    if (toward*delta.conjugate()).real>0:
                        tangent = toward*1j
                        delta = tangent if (tangent*delta.conjugate()).real>0 else -tangent
                if ai.folder and ai.pulse('escape',0,1800)==0:
                    horizontal = delta.imag-delta.real
                    vertical = delta.imag+delta.real
                    if abs(horizontal)>abs(vertical):
                        stick = 'RSRIGHT' if horizontal>0 else 'RSLEFT'
                    else:
                        stick = 'RSDOWN' if vertical>0 else 'RSUP'
                    with (ai.folder/'buttons').open('a') as out:
                        print(stick+'@0.18',file=out)
                    return delta,-1,'roll to healing well'
                return delta,-1,'approach healing well'

        if angel == 7 and f.zone == 'trDun_Leoric_Level03':
            f.marker = 736+1300j
            self.target = ('Boss_Portal_Butcher',)

        if angel == 41 and f.zone=='trDun_ButchersLair_02':
            f.marker=40+40j
            if f.tick-self.started>16000:
                self.target=('g_Portal_Arch_Orange',)

        if any(q[:3]==(72801,13,2) for q in f.quests) and f.zone=='a1dun_Labyrinth_01':
            x, y = f.pos.real, f.pos.imag
            if f.z>-14:
                f.marker=282+180j if x>298 else 280+98j
            else:
                f.marker=340+88j

        home = next((q[1] for q in f.quests if q[0]==136656 and q[2]==1),None)
        if home and f.zone=='a1dun_Labyrinth_01':
            self.target=('g_Portal_TownPortal',)
            f.marker=340+60j
        if home and f.zone=='trOUT_Town':
            self.target=('Hub_CaravanLeader',) if home==8 else ('Tyrael',)
            f.marker=2955+2853j if home==8 else 2950+2790j

    def free_prisoners(self, ai, f):
        if not hasattr(self, 'cells'):
            self.cells = {}
        for a in f.actors:
            if a.name == 'Ghost_Jail_Prisoner':
                if a.quest:
                    self.cells.setdefault(a.pos, f.tick)
                else:
                    self.cells.pop(a.pos, None)
        if ai.nodes and not ai.retrace and f.tick-self.started>60000:
            for pos, seen in self.cells.items():
                if f.tick-seen>60000 and abs(pos-f.pos)>80:
                    self.cells[pos]=f.tick
                    self.probe(ai,f,pos)
                    break

        count = next(q[3] for q in f.quests if q[0]==72801)
        if count > getattr(self,'freed',count) and self.cells:
            closest = min(self.cells, key=lambda p:abs(p-f.pos))
            if abs(closest-f.pos)<18:
                self.cells.pop(closest)
        self.freed = count
        self.cell_detour = False
        # These fixed cells are visible through walls. Approach the openings
        # only when the corresponding randomized remains have been spotted.
        # With routes the planner finds the way into this one itself, and it isn't always this way.
        by_hand = f.nav is None
        for pos in self.cells:
            if by_hand and abs(pos-(323+400j))<2 and abs(f.pos-pos)<120:
                x, y = (f.pos-pos).real, (f.pos-pos).imag
                if y<-69:
                    self.cell_detour=True
                    f.marker=343+307j if x<15 else 342+365j
                    break
                if abs(x)<10 and y < 22:
                    f.marker = pos
                    break
                ai.retrace.clear()
                self.cell_detour = True
                if y>45 and abs(x-27)>10:
                    f.marker = pos+27+75j
                elif x>46 and y<45:
                    f.marker = pos+26
                elif y>-42 and x>14:
                    f.marker = pos+30-53j
                else:
                    f.marker = pos-45j

        # Clear the paired remains in the adjoining cell before going around
        # the bars to the separate south entrance.
        paired = any(abs(p-(420+279j))<24 for p in self.cells)
        if (not paired and any(abs(p-(440+318j))<2 for p in self.cells)
                and abs(f.pos-(440+318j))<115):
            x, y = f.pos.real, f.pos.imag
            if y < 306:
                self.cell_detour=True
                ai.retrace.clear()
                if x<430 and y>258:
                    f.marker=440+279j
                elif x<454 and y>254:
                    f.marker=439+240j
                elif x<468:
                    f.marker=478+242j
                else:
                    f.marker=480+318j

        if (by_hand and any(abs(p-(323+400j))<2 for p in self.cells) and
                356<f.pos.real<510 and 342<f.pos.imag<435):
            self.cell_detour = True
            ai.retrace.clear()
            if f.pos.imag>377 and f.pos.real>420:
                f.marker = 486+408j if f.pos.real<470 else 483+352j
            else:
                f.marker = 340+355j

    def priority(self, ai, f, a, d):
        if a.name=='Ghost_Jail_Prisoner' and getattr(self,'cell_detour',False):
            return 999
        if a.name=='Ghost_Jail_Prisoner' and a.quest and (d<18 or (abs(a.pos.imag-f.pos.imag)<10 and abs(a.pos-(400+276j))<1)):
            return d-147
        if f.zone == 'trDun_Jail_Level01' and 'Jail_Door_Breakable' in a.name:
            if getattr(self, 'cell_detour', False) and d>21:
                return 999
            if any(p.name == 'Ghost_Jail_Prisoner' and p.quest and abs(p.pos-a.pos)<68 for p in f.actors):
                return d-122
        if a.name == 'graveDigger_Warden':
            return d-172
        if 'Jail_Door_A' in a.name and f.zone == 'trDun_Leoric_Level02':
            return d-130
        if 'IconDoor' in a.name and any(q[:3]==(73236,69,1) for q in f.quests):
            door = 2922+2781j if f.zone=='trOUT_Town' else 82+124j
            return d-120 if abs(a.pos-door)<20 else 999
        if f.free is not None and f.free<=1 and '_norm_' in a.name.lower() and not a.quest:
            return 999
        if a.name.startswith('HealthGlobe') and f.hp<.72 and d<36:
            return d-205
        if any(q[:3]==(117779,10,1) for q in f.quests) and 'Portal' in a.name and f.zone=='trOUT_Town' and f.pos.imag<1550:
            # The crater is a round hole. An arch is a side dungeon.
            if 'Circle' not in a.name or any(abs(a.pos-p)<30 for p in self.visited):
                return 999
            return d-80
        if f.zone=='trOUT_Town' and f.pos.real<1030 and any(q[:3]==(72738,12,1) for q in f.quests) and 'Portal' in a.name:
            return 999 if any(abs(p-a.pos)<28 for p in self.visited) else d-85
        if (f.zone in ('a1Dun_SpiderCave_01', 'trOut_Highlands_DunExteriorA') or f.zone.startswith('trDun_Leoric_Level')) and 'Portal' in a.name:
            return d-95 if abs(a.pos-ai.entry)>55 else 999
        if a.name in self.target:
            return d-130
        if a.name == 'Tyrael_Ritual' and a.quest:
            return d-130  # with no quest open, the first half's rules would send us to Cain
        if a.kind == 'N' and (self.target or a.name.startswith(('PT_', 'PVP_'))):
            return 999
        if a.kind=='E' and d<8 and 'Butcher' not in a.name:
            return d-148
        if a.kind == 'E' and 'Butcher' in a.name:
            return d-155
        if a.kind == 'G' and 'WoodDoor' in a.name:
            return d-30

    def probe(self, ai, f, target):
        # A passage can end just short of terrain the local probes have
        # sampled. Walk the graph to the closest known point, then test it.
        from collections import deque
        start = ai.record(f)
        queue = deque([start])
        parent = {start: None}
        while queue:
            node = queue.popleft()
            for n in sorted(ai.nodes[node][2]):
                if n not in parent:
                    queue.append(n)
                    parent[n] = node
        node = min(parent,key=lambda i:abs(ai.nodes[i][0]-target))
        gap = abs(ai.nodes[node][0]-target)
        if gap<22 or gap>75:
            return
        route = [target]
        while node!=start:
            route.append(ai.nodes[node][0])
            node = parent[node]
        ai.retrace = route[::-1]
        ai.leg_since = f.tick
        ai.route.clear()
        ai.leg = None


    def service(self,ai,f):
        ai.idle_since = ai.last_move = ai.roll_at = f.tick+5000
        if not getattr(self,'repair_trip',False):
            self.repair_trip=True
            self.return_floor=ai.entry
        if f.zone!='trOUT_Town':
            return 0j,ai.pulse('town portal',14,7000),'town for repairs'
        if getattr(self,'at_shop',False):
            self.serviced=True
            self.repair_trip=False
            ai.vendor='return'
            ai.return_entry=self.return_floor
            ai.saved_search=(ai.nodes,ai.scanned,ai.trail,ai.visits)
            ai.sale_at=f.tick
            return 0j,-1,'return after repairs'
        ai.vendor='shop'
        command=ai.sell(f)
        if ai.vendor=='trade':
            from campaign_armor import BossGear
            self.at_shop=True
            self.review=BossGear(f.tick)
        ai.vendor=None
        return command
