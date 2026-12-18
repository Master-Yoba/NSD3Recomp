# Campaign controller prototype

This is an experimental offline test for a single Barbarian. The current goal is a
fresh Normal campaign through the Skeleton King. No live clear has been verified.

Build the no-Switch desktop profile per AGENTS.md in a private build folder with
`-DD3_MOD_CHEATS=0 -DD3_MOD_LAN=0`. Use validated PS4 inputs, a new empty test
save and a separate empty directory for observations. Never use a real save.
Check for other game processes before launching. Set D3_CAMPAIGN_QA to the
absolute observation directory in the game environment. Keep the default
controller bindings. Complete any first-run prompts yourself, create a Barbarian
and start a solo campaign. Menu setup is currently separate from the pilot.

Run `python3 -B tools/campaign_qa.py "$D3_CAMPAIGN_QA" --seconds 900` with
the same directory in the pilot environment. Stop with Ctrl+C. The pilot writes
only pad commands. Each command echoes the world and timestamp of a client
observation and expires after 220 ms, plus up to 120 ms of host input lifetime.
The client checks offline solo state before reading commands. Keep this folder
private and start with a new one each run.

The client reports nearby replicated actors, the minimap objective, quest
counters, local terrain probes and hero state. It can see nearby actors outside
the camera. The pilot scores nearby threats and quest targets, steers toward a
marker, and tries alternate directions after a stall. It uses the primary
attack and interaction button, potion and checkpoint revive. It does not yet
manage gear, skill upgrades, campaign-specific puzzles or reliable multi-floor
exploration. Watch for false targets and repeated interactions.

Keep game stderr and pilot output together for each attempt. The server prints
`campaign-qa: Skeleton King killed` only from the monster death event in solo
campaign play. Check the credited killer, quest change and uninterrupted input
history before calling a run autonomous. A missing actor or a level transition
alone does not prove a kill.

Run `python3 -B tools/test_campaign_qa.py -v` for synthetic decision tests.
