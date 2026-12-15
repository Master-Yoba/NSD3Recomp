// Toggle channelled skills (setting channel_toggle, Mods: Accessibility; Diablo IV's "Skill
// Toggle Behavior"), included into a patched copy of X/Client/CPlayerInput.cpp after
// autocast.inc; PlayerInputUpdate calls sD3ModChannelToggle once a frame for each local player.
//
// Skills that channel while their button is held (Whirlwind, Strafe, Disintegrate, Firebats,
// Siphon Blood, Arcane Torrent, Rapid Fire, Ray of Frost...) are hard to keep holding. With the
// mod one press starts holding the button and the next lets it go. The game side only says
// which of the controller's buttons hold such a skill right now (nn::hid's button bits, through
// D3ModNpadMaskForButton in InputNX64.cpp); the host (src/host/window.cpp) keeps those buttons
// down between presses. While a menu or dialog is open, the game is paused or the hero is dead,
// no button is named, so a held one is let go.

extern "C" void d3_input_channel_buttons(int player, uint64_t mask);   // src/host/window.cpp
uint64_t D3ModNpadMaskForButton(int32 eButton);                         // X/Client/Input/InputNX64.cpp (patched)
namespace Controller { InputButton GetButtonFromSlot(int32 nSlot, const Player * ptPlayer); }

namespace {
uint64_t sgqwD3ChannelMask[4];
}

void sD3ModChannelToggle(Player * ptPlayer)
{
    if (!ptPlayer)
        return;
    const int32 nController = ptPlayer->nControllerIndex;
    if (nController < 0 || nController >= 4)
        return;
    uint64_t qwMask = 0;
    ActorCommonData * ptACD = ACDTryToGet(ptPlayer->idPlayerACD);
    if (d3_mod_on("channel_toggle") && ptACD && !GameIsPaused() && !GameIsSoftPaused() && !CGameInScriptedSequence() &&
        !Console::Screens::IsScreenSetOpen() && !Console::Screens::IsModalDialogVisible() &&
        ptACD->AttributesGetFloat(FastAttribKey(ATTRIBUTE_HITPOINTS_CUR)) > 0.0f)
    {
        for (int32 nSlot = 0; nSlot < 6; nSlot++)
        {
            const SNO snoPower = PlayerGetHotbarBtnAssignment(ptPlayer, nSlot).m_snoPower;
            if (snoPower == SNO_NONE || !PowerIsChannelled(*ptACD, AutoPowerDefinitionR(snoPower)))
                continue;
            qwMask |= D3ModNpadMaskForButton((int32)Controller::GetButtonFromSlot(nSlot, ptPlayer));
        }
    }
    if (qwMask != sgqwD3ChannelMask[nController])
    {
        sgqwD3ChannelMask[nController] = qwMask;
        fprintf(stderr, "channel toggle: player %d buttons %04llx\n", (int)(nController + 1), (unsigned long long)qwMask);
    }
    d3_input_channel_buttons(nController, qwMask);
}
