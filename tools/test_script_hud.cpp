// Native input tests for the scripts overlay. No save, renderer or game required.
#include "host/script_hud.h"
#include "host/window.h"
#include "imgui.h"
#include <cstdio>
#include <cstdlib>

using namespace ScriptHUD;
static int tapped = -1;
static int taps;
static int reads;

extern "C" void d3_pad_tap(int pad, int)
{
    tapped = pad;
    ++taps;
}

bool ScriptHUD::ReadIcon(int, HUDIcon & icon)
{
    ++reads;
    icon = {};
    return true;
}

static void Check(bool ok, const char * why)
{
    if (!ok)
    {
        fprintf(stderr, "FAILED: %s\n", why);
        exit(1);
    }
}

static void Frame()
{
    ImGui::NewFrame();
    Draw();
    ImGui::Render();
}

int main()
{
    ImGui::CreateContext();
    auto & io = ImGui::GetIO();
    io.DisplaySize = {1280, 720};
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    Check(!Requested() && !Visible(), "empty layout");

    Panel panel;
    panel.name = "test.lua";
    panel.actionBar = true;
    Widget skill = {};
    skill.slot = 6;
    panel.widgets.push_back(skill);
    Layout({panel});
    Check(Requested() && !Visible(), "layout waits for client data");
    HUDSnapshot hud = {};
    hud.life = hud.maxLife = 100;
    auto & slot = hud.skills[5];
    slot.power = 42;
    slot.pad = D3_PAD_ZR;
    slot.cooldown = 2;
    slot.duration = 4;
    Publish(hud);
    for (int i = 0; i < 4; ++i) Frame();
    Check(Visible() && Hit(.5f, .92f) && !Hit(.1f, .1f), "panel hit test");
    float unit = ImGui::GetFontSize();
    auto point = [&]() {
        io.AddMousePosEvent(640 - 10 * unit, 720 - 4.5f * unit);
        Frame();
    };
    auto button = [&](bool down) {
        io.AddMouseButtonEvent(0, down);
        Frame();
    };
    point();
    button(true);
    button(false);
    slot.cooldown = 0;
    Publish(hud);
    Check(!taps, "cooldown rejects click");
    Frame();
    button(true);
    button(false);
    Publish(hud);
    Publish(hud);
    Check(taps == 1 && tapped == D3_PAD_ZR && reads == 1, "one cast and one icon load");
    button(true);
    button(false);
    slot.pad = D3_PAD_Y;
    Publish(hud);
    Check(taps == 1, "remap cancels queued cast");
    slot.channel = true;
    Publish(hud);
    Frame();
    button(true);
    Publish(hud);
    io.AddMousePosEvent(400, 200);
    Frame();
    Check(HeldPad() == D3_PAD_Y, "channel survives drag");
    button(false);
    Check(HeldPad() == -1, "release outside the panel");
    point();
    button(true);
    Publish(hud);
    Check(HeldPad() == D3_PAD_Y, "second channel");
    Layout({});
    Check(HeldPad() == -1 && !Visible() && !Hit(.5f, .92f), "script removal cancels input");
    Cancel();
    ImGui::DestroyContext();
    puts("Script HUD input tests passed");
}
