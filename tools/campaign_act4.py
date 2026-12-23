"""What the pilot needs to know to go on through Act IV. See HINTS in campaign_act2."""
from campaign_act2 import HINTS, LAND

# The town of Act IV is the Keep again, under another name. Its only ways out are the waypoint
# and a portal back, and the Keep's own doors stay shut.
LAND[300] = 'a4dun_heaven_hub_keep', 'A4_Dun_Keep_Hub', 'a4dun_heaven_hub_keep', 402+414j, 445+318j, 377+413j

LIBRARY = 'LibraryOfFate'

HINTS.update({
    # Rakanoth and Auriel are in the Library of Fate, though the map points at the Gardens outside.
    **dict.fromkeys(((113910, n) for n in (17, 11, 13)), {'stay': LIBRARY, 'doors': {LIBRARY: (None, 0)}}),
    # Each hell rift in the Gardens is a portal to close from the far side, and then to get out of.
    # The rift closes when its guard and the pillar are gone. Out of sight, he is back by the pillar.
    (113910, 44): {'stay': 'Hell_Portal', 'doors': {'Hell_Portal': (None, 0)}, 'kill': ('MalletDemon_A_Unique_01',), 'post': 'Hellportal_Pillar'},
    (113910, 48): {'stay': 'Hell_Portal', 'doors': {'Hell_Portal': (None, 0)}, 'kill': ('MalletDemon_A_Unique_02',), 'post': 'Hellportal_Pillar'},
    **dict.fromkeys(((113910, 62), (113910, 60)), {'home': True}),
    # To Izual on the ramparts. A reload starts in the hall below, which also has a way back to the Gardens.
    (114901, 24): {'doors': dict.fromkeys(('Garden3_SpireEntrance', 'Spire_Level_00', 'Spire_Level_01', 'spire_exterior'), (None, 0))},
    # After Izual: on along the ramparts into Spire Level 2, and up from it to the Pinnacle where Tyrael waits.
    # A reload starts at the Spire's entrance, so the whole climb.
    **dict.fromkeys(((114901, 7), (114901, 20)), {'doors': dict.fromkeys(
        ('Spire_Level_00', 'Spire_Level_01', 'spire_exterior', 'Spire_Level_02', 'DiabloEntrance'), (None, 0))}),
    # After a reload the end of the act is back in the arena, where the others wait by Diablo's body.
    (114901, 17): {'stay': 'Diablo_Arena', 'doors': {'Diablo_Arena': (None, 0)}},
})
