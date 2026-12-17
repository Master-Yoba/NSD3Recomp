#pragma once

#include <string>
#include <vector>

// Server scripts submit value-only layouts. Only native widgets handle input.
namespace ScriptHUD {
struct Widget
{
    int slot;  // 1..6, or zero for a meter
    char label[64];
    float value, maximum;
    int color;
};
struct Panel
{
    std::string name;
    bool actionBar = false;
    std::vector<Widget> widgets;
};
void Layout(std::vector<Panel> panels);
bool Requested();

// Client thread copies the active assignments and timers before rendering.
struct HUDSnapshot
{
    struct Skill
    {
        char name[128], label[64];
        float cooldown, duration;
        int power, pad;
        bool disabled, channel, active;
    };
    float life, maxLife, resource, maxResource;
    Skill skills[6];
};
struct HUDIcon
{
    enum { Size = 64 };
    unsigned char rgba[Size][Size][4];
};
bool ReadIcon(int power, HUDIcon & icon);
void Publish(const HUDSnapshot & hud);
void Cancel();
void Release();
int HeldPad();
bool Visible();
bool Hit(float x, float y);
void Draw();
}
