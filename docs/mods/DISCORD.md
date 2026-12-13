# Discord presence

[Mods](../MODS.md) > Discord presence

With Discord's desktop program running on the same computer (Windows, Linux or macOS), the
game shows what you're doing on your Discord profile: "In the menus", or your hero, such as
"Level 70 Crusader, Paragon 312", whether you play solo or in a party (with how many of 4),
and how long you've played. It talks only to the Discord program on your computer, through
Discord's local connection; when Discord isn't running, nothing happens.

- `discord = 0` in `mods.txt` (or RecompLauncher's **Discord presence** setting) turns it off.
- `discord_app = <id>`: the Discord application the presence shows under. Discord needs one,
  made in its [developer portal](https://discord.com/developers/applications); its name is the
  game name Discord shows. A release sets it with `-DD3_MOD_DISCORD_APP=<id>`. Without one,
  nothing is shown.
- `discord_image = <name>`: an image uploaded to that application (Rich Presence, Art
  Assets), shown beside the text. None is in this project.

The game's log says `discord: connected` once Discord has taken it.
