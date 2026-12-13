# Keyboard and Mouse

[Mods](../MODS.md) > Keyboard and Mouse

These rows are on **Mods > Keyboard and Mouse** in the game. Every mod is off until you switch it on there.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

**Keyboard and Mouse**: the keyboard's keys (it is player 1's controller) and the mouse's
buttons. A row for each way the keys push the sticks and each controller button they press
shows its keys; press accept on it, then the new key (Escape cancels, except on the B
button's row; F1 to F12 stay hotkeys). A key another row had moves to the changed row's
old key. **Use the mouse** is the Mouse setting; then the left, right, middle and two side
buttons each walk toward the pointer, do nothing, or hold a controller button in a game (a
left click on a menu still clicks it). **Reset keys and mouse** (pressed twice) puts them
back. Settings `keys` (the rows that differ, such as `a=f,b=escape+q,l3=none`, keys by
SDL's names in lower case with `_` for a space) and `mouse_buttons` (such as
`left=walk,right=a,middle=x,back=none,forward=zr`). `src/host/keys.cpp`,
`src/mods/mouse.cpp`.
