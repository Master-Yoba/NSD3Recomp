"""What the pilot of Act II needs to know to go on through Act III. See HINTS in campaign_act2."""
from campaign_act2 import HINTS, LAND, PLACES

LAND[200] = 'a3dun_hub_keep', 'A3_Dun_Keep_Hub', 'a3dun_hub_keep', 402+414j, 445+318j, 377+413j

KEEP = 'a3dun_hub_keep'
ARMORY = 'a3Dun_Keep_Hub_Inn'
FIELDS = 'A3_Battlefields_02'
RAMPART = 'a3dun_rmpt_Level01'

PLACES.update({
    ARMORY: {(KEEP, 'A3_Dun_Keep_Hub'): 352+281j},
    KEEP: {(ARMORY, 'A3_Dun_Keep_Hub_Inn'): 320+452j,
           (RAMPART, 'A3_dun_rmpt_Level01'): 155+457j,
           ('a3Dun_Keep_Level03', 'A3_Dun_Keep_Level03'): 356+282j,
           (FIELDS, 'A3_Dun_Battlefield_Gate'): 120+358j},
    RAMPART: {('a3Dun_rmpt_Level02', 'A3_dun_rmpt_Level02'): 2692+2671j, (KEEP, 'A3_Dun_Keep_Hub'): 3810+3679j},
})

HINTS.update({
    # The five signal fires, in the order of the way along the wall.
    (93595, 8): {'doors': {RAMPART: (None, 0)}, 'round': True, 'at': {RAMPART: [3690+3725j, 3500+3700j, 3555+3410j, 3480+3470j, 3222+3390j, 2917+3560j,
                                        2705+3265j, 2770+2960j, 2832+2690j]}},
    (93595, 26): {'stay': RAMPART, 'doors': {RAMPART: (None, 0)}, 'round': True, 'at': {RAMPART: [2832+2690j]}},
    # The catapults: stay with the men who raise them.
    (154195, 6): {'smash': 3496+3431j, 'at': {'a3Dun_rmpt_Level02': [3498+3440j, 3506+3526j]}},
    # Whoever wanders off during the second one's attack finds it never ends.
    (154436, 6): {'hold': True, 'at': {'a3Dun_rmpt_Level02': [3193+3297j]}},
    # Down through the Keep Depths. Azmodan speaks on the second floor.
    (93697, 20): {'doors': {'Keep_Level03': (None, 0), 'Keep_Level04': (None, 0)}},
    (93697, 18): {'stay': 'Keep_Level04', 'doors': {'Keep_Level03': (None, 0), 'Keep_Level04': (None, 0)}},
    (93697, 22): {'doors': {'Keep_Level03': (None, 0), 'Keep_Level04': (None, 0), 'Keep_Level05': (None, 0), 'Gluttony': (None, 0)}},
    (93697, 1): {'doors': {'Keep_Level03': (None, 0), 'Keep_Level04': (None, 0), 'Keep_Level05': (None, 0), 'Gluttony': (None, 0)}},
    (93697, 16): {'home': True},
    # The soulstone is in the armory.
    **dict.fromkeys(((203595, 1), (203595, 4), (203595, 6), (101750, 14), (101750, 6), (101750, 8)),
                    {'stay': ARMORY, 'doors': {KEEP: (None, 0), ARMORY: (None, 0)}}),
    (101756, 6): {'stay': FIELDS, 'doors': {FIELDS: (None, 0)}},
    (101756, 9): {'stay': FIELDS, 'doors': {FIELDS: (None, 0)}},
    (101756, 1): {'use': 'a3Battlefield_Demon_TrebuchetDevice', 'at': {FIELDS: [3038+590j]}, 'stay': FIELDS, 'doors': {FIELDS: (None, 0)}},
    # Over the bridge to the Siegebreaker, who stands behind a door of his own.
    (101750, 1): {'stay': FIELDS, 'doors': {FIELDS: (None, 0), 'A3_Battlefields_03': (None, 0)},
                  'at': {FIELDS: [2900+545j, 2240+595j, 1500+605j, 720+600j, 567+599j]}},
    (101750, 10): {'stay': 'A3_Battlefields_03', 'doors': {FIELDS: (None, 0), 'A3_Battlefields_03': (None, 0)}},
    # Arreat Crater: down one tower to its heart, across, and down the other.
    **dict.fromkeys(((101758, 10), (101758, 41), (101758, 25)), {'doors': dict.fromkeys(
        ('Crater_Level_01', 'Crater_ST_Level01', 'Crater_ST_Level02', 'Crater_ST_Level04'), (None, 0))}),
    **dict.fromkeys(((101758, n) for n in (14, 29)), {'doors': dict.fromkeys(
        ('Crater_Level_02', 'Crater_ST_Level01B', 'Crater_ST_Level02B', 'Crater_ST_Level04B'), (None, 0))}),
    **dict.fromkeys(((101758, 23), (101758, 27)), {'stay': 'Crater_ST_Level04B', 'doors': dict.fromkeys(('Crater_Level_02', 'Crater_ST_Level01B', 'Crater_ST_Level02B', 'Crater_ST_Level04B'), (None, 0)),
                   'at': {'a3dun_Crater_ST_Level04B': [1085+1040j]}}),
    **dict.fromkeys(((101758, 1), (101758, 32)), {'stay': 'Azmodan', 'use': 'Azmodan_BSS_soul', 'at': {'a3dun_Azmodan_Arena': [464+500j]},
                    'doors': {'Crater_Level_03': (None, 0), 'Azmodan': (None, 0)}}),
    (101758, 5): {'home': True},
    (101758, 39): {'home': True, 'stay': KEEP},
    **dict.fromkeys(((101758, n) for n in (46, 34, 36)), {'home': (ARMORY, 'Hub_Adria_Tower'), 'stay': 'Hub_Adria_Tower', 'use': 'event47_BigPortal', 'at': {'a3dun_Hub_Adria_Tower': [124+102j]}, 'doors': dict.fromkeys((KEEP, ARMORY, 'Hub_Adria_Tower'), (None, 0))}),
})
