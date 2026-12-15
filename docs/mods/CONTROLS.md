# Controls

[Mods](../MODS.md) > Controls

These rows are on **Mods > Controls** in the game. Every mod is off until you switch it on there.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

**Controls**: which controller button uses the health potion, target lock, Town Portal
and skills 2 to 6 (issue #39). **Player** picks whose layout the page shows (each
player's controller has its own; it starts on the player who opened Options, and player
1's is also the touch controls'). **Layout** starts from **Switch** (potion on R, target
lock on L, skills on ZL and ZR, the game's own) or **PlayStation/Xbox** (potion on L1,
target lock on L2, skills on R1 and R2); then each action steps through the buttons.
Giving an action a button another one had swaps the two, so every button still does one
thing. The primary skill stays on the confirm button, which also picks up and talks, and
the menus' buttons (confirm, back, the shoulder tabs) don't move. The button prompts
follow: the potion's and the skills' buttons on the HUD, the skills screen, and, from
PS4 data, Options > Controller. Unset, the Switch's data starts on the Switch layout and
the PS4's on the PlayStation/Xbox one. Settings `controls`, `controls_p2` to
`controls_p4` in `mods.txt`: `switch`, `playstation`, or a layout with changes, such as
`playstation:potion=rb,skill5=lb` (buttons named as on an Xbox pad: `a b x y lb rb lt rt
right`). `src/mods/controls.cpp`. The layout only moves buttons: which controller's
pictures the prompts show is **Button Prompts**, the row after the buttons (the same setting as
Options > Video's, issue #189). Its Auto picks by the controller, and most PC pads, such
as 8BitDo's in their X-input mode, count as Xbox; choose PlayStation for PlayStation
pictures.

**Background Controller Input** (setting `background_input`, issue #443), the page's last
row, lets controllers keep playing the game while its window doesn't have the focus, such
as while a browser or a chat window is in front, like the "background input" setting most
emulators have. It takes effect at once. The keyboard and mouse still only play the game
while its window is in front. Off by default. Not on Android or iOS. `src/host/window.cpp`
(FollowBackgroundInput).
