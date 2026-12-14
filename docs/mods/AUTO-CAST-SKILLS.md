# Auto-cast Skills

[Mods](../MODS.md) > Auto-cast Skills

These rows are on **Mods > Auto-cast Skills** in the game. Every mod is off until you switch it on there.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

- **Auto-cast Skills** (issue #313): each skill slot can cast by itself, like the PC's
  num-lock trick. **Skill 1** to **Skill 6** (numbered as on **Controls**; each row also shows the button that skill is on, with your
  button prompts' picture and name, such as RB, R1 or R) are each **Off**,
  **When Ready** (whenever the cooldown is done and you can pay for it), **Before Buff Ends** (when
  the buff the skill button shows a timer for is gone, or **Recast Before Buff Ends** seconds from
  running out, 1 s by default, so stacks such as Sweeping Wind's are kept) or **Every Few Seconds**
  (every **Every Few Seconds** seconds, 7 by default, for gear that wants a skill used regularly,
  such as the Elusive Ring). A skill set to Before Buff Ends that shows no buff stops after its
  first cast and says so in `d3.log`. The cast goes through the same calls as pressing the
  skill's button, so resource, range and cooldowns still apply and a channel such as Whirlwind is
  handled as the button would be. After each auto-cast's animation the hero is left free for a
  moment, so a skill with no cooldown can't hide your own presses, such as the Town Portal's.
  Nothing is cast in town (unless **Auto-cast in Town** is on), with a menu open, while paused or
  in cutscenes. The settings are shared by every local player, each casting from their own skill
  bar. Settings `autocast_1` ... `autocast_6` (`off`, `ready`, `buff`, `every`), `autocast_lead`,
  `autocast_every`, `autocast_town`; also on the F10 overlay.
  **Wrath Without Stopping** (setting `wrath_no_interrupt`, off by default) makes Wrath of the
  Berserker cast the way war cries do, so it goes off during Whirlwind (or any channel) without
  ending it, whether you press it or auto-cast does. The stock console game won't start Wrath
  mid-channel at all. Its buff starts as soon as it's cast; standing still it still plays the
  roar. Client and server both decide this, so in an online game the host needs it on too.
