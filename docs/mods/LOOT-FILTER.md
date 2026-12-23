# Loot Filter

[Mods](../MODS.md) > Loot Filter

These rows are on **Mods > Loot Filter** in the game, and on the **Loot Filter** page of the F10
overlay menu (both middle buttons on a controller), which also has the wishlist. Every mod is off
until you switch it on. How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

An item on the ground is asked, in this order (issue 404):

1. **Wishlist**: a wished-for item is picked up when you walk over it and never salvaged.
2. **Salvage filters**: the first block in `salvage.txt` that the item meets.
3. The item's **rarity row**.
4. **Auto salvage**.

## Rarity rows

- **Grey items**, **White items**, **Blue items**, **Yellow items**, **Legendary items**, **Set
  items**, **Ancient items** and **Primal items** (settings `loot_grey`, `loot_white`,
  `loot_blue`, `loot_yellow`, `loot_legendary`, `loot_set`, `loot_ancient`, `loot_primal`; issue
  404) are each **Leave** (the game's own way), **Pick Up** (walking over one picks it up, like
  gold) or **Salvage** (walking over one picks it up and salvages it at once, as the blacksmith
  would: materials, gems in its sockets and Forgotten Souls come back as usual). Ancient and primal
  legendary and set items go by their own rows, not by **Legendary items** or **Set items**. They
  apply to weapons, armour and jewellery; gems, crafting materials and potions are left to **Pick
  up everything**. Items you drop yourself stay on the ground. Salvaged items are gone for good:
  put what you want to keep on the wishlist or in a Keep block.

## Wishlist

- **Wishlist** (setting `loot_wishlist`, on by default) and **Wishlist message** (setting
  `loot_wishlist_message`, on by default; issue 404): legendary and set items you wish for are
  always picked up when walked over and never salvaged, whatever the rows and `salvage.txt` say,
  and a message shows on screen when one drops.

  Choose them on the F10 overlay's **Loot Filter** page, below its rows, while playing a hero (the
  game lists its items once a game is running). **Add an item** lists every legendary and set item
  that drops, by **Type** (Ring, Amulet, Sword...) or by **Search**; choose one to add it. Open a
  wished-for item to ask for **Ancient or primal** or **Primal only** ones, and for stats it must
  have: only an Oculus Ring with Critical Hit Chance, for example, is kept, and the others go by
  the rows. **Remove from wishlist** takes it off.

  The wishlist is kept in `wishlist.txt` in the save folder, in `salvage.txt`'s language (one Keep
  block per item, with `item`, `ancient` and `stat` lines), and the game reads it again when it
  changes. The overlay writes the file again on each change, so hand-written rules go in
  `salvage.txt`.

  The stats (keys for `stat` lines in either file): `str`, `dex`, `int`, `vit`, `crit_chance`,
  `crit_damage`, `attack_speed`, `cooldown`, `resource_cost`, `area_damage`, `elite_damage`,
  `elite_reduction`, `elemental_damage` (any element), `skill_damage` (any one skill),
  `damage_percent` (weapons' +% damage), `weapon_damage` (added min-max damage), `life_percent`,
  `life_per_hit`, `life_per_kill`, `life_regen`, `all_resist`, `resist` (any one element),
  `armor`, `movement`, `sockets`, `pickup_radius`, `melee_reduction`, `ranged_reduction`,
  `globe_health`, `thorns`, `block`, `gold_find`, `magic_find`. An item has a stat when one of its
  affixes gives it, identified or not.

## Pickup and salvage rows

- **Pick up legendaries** and **Pick up everything** (`qol` items `AutoPickup` and
  `AutoPickupAll`) and **Pick up what fits** (`partial_pickup`): described on
  [Gameplay](GAMEPLAY.md) (Quality of life, and Unlocks and rewards); their rows are here.
- **Auto salvage** (settings `auto_salvage` and `salvage_filters`, issue 378): items a hero picks up, by walking over them or by pressing to pick up, are salvaged at once,
  as at the blacksmith. The materials, any gems in its sockets and Forgotten Souls come back as
  usual. Pairs well with **Pick up everything**. When the bag is full, an item that would be
  salvaged is salvaged where it lies instead of staying on the ground (issue 392). Two ways to
  choose what goes:
  - **Auto salvage** salvages grey and white items, up to blue, or up to yellow. It never
    salvages legendary, set, ancient or primal items.
  - **Salvage filters** reads `salvage.txt`, in the save folder, which works like a Path of Exile
    loot filter: blocks of rules, read from the top, where the first turned-on block an item meets
    decides. A **Keep** block keeps what it matches, so a Keep above a broad Salvage block (or above
    the Auto salvage row, which is asked only when no block matched) protects those items. The file
    is read again when it changes, so blocks can be edited and switched on or off while the game
    runs. A block starts with `Salvage` or `Keep` and an optional name; the lines under it are its
    rules, all of which an item must meet:

    ```
    # Comments start with #.
    Keep Anything with crit damage
    affix = Crit_Damage_Percent         # has any of these affixes (the game's affix names)

    Keep Good rings
    type = Ring
    ancient = only                      # only ancient or primal items

    Keep Oculus Rings with crit chance
    item = Oculus Ring                  # one legendary, by its name as shown or in the data
    stat = crit_chance                  # has every one of these stats (list below)

    Salvage Low blues and yellows
    quality = magic, rare               # inferior, normal, magic, rare, legendary, set
    level < 70                          # required level: <, <=, >, >=, = or !=

    Salvage Legendaries for other classes
    quality = legendary, set
    class = other                       # items this hero's class can't use (mine: ones it can)
    type != Ring, Amulet                # the game's item type names (Weapon, Armor, Jewelry,
                                        # Sword, Helm, Boots...); a type's children count
    sockets = 0                         # sockets, compared like level

    Keep Crusader gear for my AI hero
    hero = crusader                     # who picks it up (below)
    quality = legendary, set

    Salvage Switched off for now
    off                                 # a block that is off is skipped
    quality = rare
    ```

    `ancient` takes `no`, `yes` (ancient but not primal), `primal` (both), `only` (ancient or
    primal only) or `only primal`. `hero` is about who picks the item up: a class (`barbarian`,
    `crusader`, `demon hunter`, `monk`, `necromancer`, `witch doctor`, `wizard`), `me` (anybody but
    an [AI hero](EXPERIMENTAL.md)), `ai` (any AI hero) or `ai 1` to `ai 3`; one of the listed is
    enough. Without it a block is for everybody. `class = mine` and `other` look at the class of the
    hero who picks it up. In a Salvage block, with no `quality` line legendary and set items
    don't match, and with no `ancient` line ancient and primal items don't match, so they are never
    salvaged by accident. A Keep block matches every quality and ancient rank unless it says
    otherwise. `item` takes the names shown in the game (Oculus Ring) or the item's names in
    the game's data (`Unique_Ring_017_x1`); `stat` takes the stat keys listed under Wishlist below,
    and an item must have all of them (`not stat` for none of them). `affix` and `stat` look at
    unidentified items' affixes too. Starting the game with `D3_SALVAGE_LOG=1` logs every item
    picked up, with its data name, name as shown, item types, quality, affix names and stat keys,
    and which block or row decided, which helps when writing filters.

  Salvaged items are gone for good. Items the game won't salvage (vendor-bought, potions, quest
  items), gems, crafting materials and items with a transmog are never salvaged. In a shared game
  the host's settings and file count. `src/mods/salvage.cpp`, through
  `X/Common/ActorCommonData.cpp` and `X/Server/SGizmo.cpp`.


In a shared game the host's settings, wishlist and files count, for everyone's pickups, and the
wishlist message shows on the host's screen. `src/mods/salvage.cpp` (rules, rows, wishlist),
`src/host/overlay_loot.cpp` (the overlay's wishlist), through `X/Common/ActorCommonData.cpp`,
`X/Common/ActorInventory.cpp`, `X/Server/SGizmo.cpp` and `X/Server/Flippies.cpp`.
