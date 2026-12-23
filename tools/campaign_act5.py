"""What the pilot needs to know to go on through Act V. See HINTS in campaign_act2."""
from campaign_act2 import HINTS, LAND, WIDE

# The town, its name on the map, the streets around it, and in the town the waypoint, the innkeeper (who buys what we
# sell: the smith doesn't, so the bags stayed full and we kept going back) and where portals open.
LAND[400] = 'X1_Westmarch_Hub', 'x1_Westm_Hub', 'X1_WESTM_ZONE_01', 558+765j, 542+777j, 545+753j

STREETS, COURT, GRAVES, ROW = 'X1_WESTM_ZONE_01', 'DeathOrb_GideonsCourt', 'Graveyard_DeathOrb', 'DeathOrb_KerwinsRow'

# The Timeless Prison out on the battlefields holds a siege rune until it is smashed. No floor leads to its middle.
TRAP = 'X1_PandExt_TimeTrap'
# Urzael is a big one: the hero stops well short of his middle, and stood in his fire trying to get closer.
WIDE['x1_Urzael_Boss'] = 20
WIDE[TRAP] = 21

ARENA = 'Urzael_Arena'

HINTS.update({
    # The first death orbs are in Gideon's Court, through a portal at the streets' edge, though the map points at the
    # streets. Their other side doors are events and cellars that lead nowhere we need. A reload starts in the town.
    **dict.fromkeys(((284683, n) for n in (62, 57, 60, 1, 68, 30, 64, 66)),
                    {'stay': COURT, 'doors': {STREETS: (None, 0), COURT: (None, 0)}}),
    # The last orbs are in Kerwin's Row, through the graveyard beyond the court, though the map points at the graveyard.
    **dict.fromkeys(((284683, n) for n in (55, 49, 53, 34)),
                    {'stay': ROW, 'doors': {STREETS: (None, 0), COURT: (None, 0), GRAVES: (None, 0), ROW: (None, 0)}}),
    # Back to the town once the last orb is gone: by a portal, not the long way through the court and the streets.
    (284683, 42): {'home': True},
    # Urzael waits in his arena off the far streets. After a death the hero wakes in the streets or the town.
    **dict.fromkeys(((285098, n) for n in (6, 12, 14)), {'stay': ARENA, 'doors': {'X1_WESTM_ZONE_03': (None, 0), ARENA: (None, 0)}}),
    # Adria's trail: down through the first catacomb, not straight back up its ladder.
    (257120, 108): {'stay': 'x1_Catacombs_Level02',
                    'doors': {'x1_Bog_01': (None, 0), 'x1_Catacombs_Level01': (None, 0), 'x1_Catacombs_Level02': (None, 0)}},
    # After a reload Lorath still waits in Adria's arena, at the bottom of the catacombs.
    (257120, 78): {'stay': 'x1_Adria_Boss_Arena',
                   'doors': {'x1_Bog_01': (None, 0), 'x1_Catacombs_Level01': (None, 0), 'x1_Catacombs_Level02': (None, 0),
                             'x1_Adria_Boss_Arena': (None, 0)}},
    (257120, 115): {'home': True},  # Adria dead: Tyrael waits in Westmarch
    # Tyrael has opened the portal to Pandemonium in the town, and the step waits for the hero to go through. The town's
    # other gates lead to side events: a hero who took one spent minutes there and looking around the town.
    (263851, 15): {'home': ('x1_Heaven_Pandemonium_Portal',), 'stay': 'x1_Heaven_Pandemonium_Portal',
                   'doors': {'x1_Heaven_Pandemonium_Portal': (None, 0)}},
    # Pandemonium is reached by the portal in Westmarch, not by the town's other gates.
    **dict.fromkeys(((273790, n) for n in (35, 41, 1, 51, 11)),
                    {'stay': 'X1_Pand_Ext_GateOverlook',
                     'doors': {'X1_Westmarch_Hub': (None, 0), 'x1_Heaven_Pandemonium_Portal': (None, 0), 'X1_Pand_Ext_GateOverlook': (None, 0)}}),
    # Imperius sends the hero for two more siege runes, out on the battlefields past the gate.
    # Then the entrance to the ram, in the Siege Outpost out there too (the map still shows the gate).
    (273790, 43): {'stay': 'X1_Pand_Ext_2_Battlefields', 'kill': (TRAP,),
                   'doors': {'X1_Westmarch_Hub': (None, 0), 'x1_Heaven_Pandemonium_Portal': (None, 0),
                             'X1_Pand_Ext_GateOverlook': (None, 0), 'X1_Pand_Ext_2_Battlefields': (None, 0)}},
    (273790, 45): {'stay': 'X1_Pand_Ext_BatteringRam_Entrance',
                   'doors': {'X1_Westmarch_Hub': (None, 0), 'x1_Heaven_Pandemonium_Portal': (None, 0),
                             'X1_Pand_Ext_GateOverlook': (None, 0), 'X1_Pand_Ext_2_Battlefields': (None, 0),
                             'X1_Pand_Ext_BatteringRam_Entrance': (None, 0)}},
    # Malthael's arena is behind a small hall that the step does not name, at the top of the fortress.
    **dict.fromkeys(((273408, n) for n in (3, 8)), {'stay': 'x1_fortress_level_02', 'doors': {'x1_fortress_level_01': (None, 0), 'x1_fortress_level_02': (None, 0),
        'X1_fortress_malthael_entrance': (None, 0), 'X1_Malthael_Boss_Arena': (None, 0)}}),
})
