// Light shadows (setting light_shadows, 0 to 1, off unless set): the game's point lights, such as
// torches, candles and the hero's own light, cast short shadows. (Spells give off no point lights
// in the console data: they would need lights of their own to cast shadows.)
//
// Diablo III lights each draw with a list of the lights near it, and only the sun casts shadows
// (one shadow map round the hero, SubObjectGfx.cpp). A light here has no shadow map: the renderer
// (d3_light_shadows: src/gfx/vulkan/vk_post.cpp DrawLightShadows, src/gfx/metal/nvn_metal.mm) steps
// through the depth buffer from each pixel towards each of the brightest lights on screen, and
// where something stands in the way takes off roughly the share of the pixel's light that light
// gave it (worked out from its distance, radius, colour and the surface's facing). Screen-space,
// so a shadow is short and only something on screen can cast one.
//
// CGame.cpp's sSceneDraw calls D3ModLightShadows once the solid world and the sky are drawn and
// before anything see-through (patches/X/Client/CGame.cpp.patch): spell effects, ground warnings,
// auras, damage numbers and the HUD are drawn over the darkened world as they are, so the shadows
// never hide what a fight needs to show.
//
// D3_LIGHT_SHADOWS_LOG=1 writes the lights chosen to d3.log every 2 seconds.
// D3_LIGHT_SHADOWS_TUNE="length thickness" changes how far a shadow reaches and how thick an
// object is taken to be (world units; 12 and 2.5 unless set).
#include "X/Client/Camera/Camera.h"
#include "X/Client/RWindow.h"
#include "X/Sigma/Math/Matrix.h"
#include "X/Sigma/Math/Rect.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

const Camera & CameraManagerGetCamera(const int32 nCameraIndex);   // X/Client/Camera/CameraManager.cpp
extern "C" int d3_lights_for_shadows(float * pflOut, int nMax);      // patches/X/Client/Lights.cpp.patch

// Shared with the renderers (src/gfx/vulkan/vk_post.h d3post::LightShadows, src/gfx/metal/nvn_metal.mm;
// keep them in step).
struct D3LightShadows
{
    float proj[4];          // the projection's _11, _22, _33 (times _34's sign) and _43, as the picture filters'
    int width, height;      // the part of the depth buffer the 3D picture used
    float strength;         // 0 to 1, or up to 3 for a stronger look: more of each light taken off,
                            // falling off more slowly, and shadows half as long again
    float length;           // how far a shadow reaches, in world units
    float thickness;        // how thick something in the depth buffer is taken to be
    int count;              // lights below, 0 to 4
    float light[4][4];      // view space (x right, y up, z the distance ahead), radius
    float color[4][3];      // the light's colour and brightness, 0 to 2
};
extern "C" __attribute__((weak)) void d3_light_shadows(const D3LightShadows * ptShadows);

// Spell glow (setting spell_glow, 0 to 2, off unless set): the light spell effects, fire and other
// see-through glows give off brightens the ground, walls and monsters round them. Nothing in the
// game's data says where that light is or what colour (spells have no lights of their own), so it is
// taken from the picture: the renderer keeps what the see-through layers added to the scene (the
// picture after them less a copy from before), a quarter size and blurred wide, and the next frame
// brightens the solid world by it, in its colour, before those layers are drawn again: the effects
// themselves, ground warnings and the HUD are not changed. Shared with the renderers
// (src/gfx/vulkan/vk_post.h d3post::SpellGlow, src/gfx/metal/nvn_metal.mm).
struct D3SpellGlow
{
    float proj[4];
    int width, height;
    float strength;
};
extern "C" __attribute__((weak)) void d3_spell_glow(const D3SpellGlow * ptGlow, int nPhase);

namespace {

const int kMost = 4;
unsigned sgnSeen = ~0u;
float sgflStrength;
float sgflGlow;
float sgflLength = 12.0f, sgflThickness = 2.5f;

void sReadSettings()
{
    const unsigned n = d3_mod_generation();
    if (n == sgnSeen)
    {
        return;
    }
    sgnSeen = n;
    float fl = d3_mod_float("light_shadows", 0.0f);
    sgflStrength = fl < 0 ? 0 : fl > 3 ? 3 : fl;      // above 1: stronger and longer (see D3LightShadows)
    fl = d3_mod_float("spell_glow", 0.0f);
    sgflGlow = fl < 0 ? 0 : fl > 4 ? 4 : fl;
    if (const char * sz = getenv("D3_LIGHT_SHADOWS_TUNE"))
    {
        float flLength, flThickness;
        if (sscanf(sz, "%f %f", &flLength, &flThickness) == 2 && flLength > 0 && flThickness > 0)
        {
            sgflLength = flLength;
            sgflThickness = flThickness;
        }
    }
    fprintf(stderr, "light shadows: %.2f (reach %.1f, thickness %.1f), spell glow %.2f\n", sgflStrength, sgflLength, sgflThickness,
            sgflGlow);
}

struct Pick
{
    float view[4];
    float color[3];
    float fromHero;
    float score;
};

}  // namespace

namespace {

void sShadows(RWindow & tRWindow, const IRect2D & rectRender)
{
    if (sgflStrength <= 0 || !d3_light_shadows)
    {
        return;
    }
    const Camera & tCamera = CameraManagerGetCamera(tRWindow.GetCameraIndex());
    const Matrix4x4 & v = tCamera.mView;
    const Matrix4x4 & m = tCamera.mProjection;
    // The distance ahead is z times _34 (1 or -1), as the picture filters' depth (src/mods/filters.cpp).
    const float flZSign = m._34 < 0 ? -1.0f : 1.0f;

    static float s_aflLights[256 * 8];
    const int nLights = d3_lights_for_shadows(s_aflLights, 256);
    Pick atPicks[kMost];
    int nPicks = 0;
    for (int i = 0; i < nLights; i++)
    {
        const float * pfl = s_aflLights + i * 8;
        float flRadius = pfl[3];
        const float r = pfl[4], g = pfl[5], b = pfl[6];
        const float flBright = 0.3f * r + 0.59f * g + 0.11f * b;
        const float flFromHero = pfl[7];
        // A light filling a whole area (an outdoor fill, a huge glow) would shadow everything
        // it reaches with the same long shadows: left to the sun's. At strong and strongest the
        // hero's own light (wide, dim, carried with the hero) is let in with a shorter reach, so
        // monsters and things round the hero throw shadows away from it.
        // Its colour is often a dim night tint, so it gets a fixed, plain strength instead; and
        // its radius goes to the shader negative, so the hero's own body is never taken to
        // block it (that would put a black patch round the hero's feet).
        const bool bHero = sgflStrength > 1.0f && flFromHero >= 0 && flFromHero < 12.0f && flRadius > 25.0f;
        if (bHero && flRadius > 40.0f)
        {
            flRadius = 40.0f;
        }
        if (flRadius < 1.0f || flRadius > 60.0f || flBright < 0.05f)
        {
            continue;
        }
        // Lights well away from the hero (down a stairwell, in the next room) light little of what a
        // fight shows and are often hidden behind the floor the hero stands on.
        if (flFromHero > 60.0f)
        {
            continue;
        }
        const float x = pfl[0], y = pfl[1], z = pfl[2];
        Pick t;
        t.fromHero = flFromHero;
        t.view[0] = x * v._11 + y * v._21 + z * v._31 + v._41;
        t.view[1] = x * v._12 + y * v._22 + z * v._32 + v._42;
        t.view[2] = (x * v._13 + y * v._23 + z * v._33 + v._43) * flZSign;
        t.view[3] = flRadius;
        // Off screen by more than its radius: it lights nothing seen.
        if (t.view[2] + flRadius < 0.5f)
        {
            continue;
        }
        const float flAhead = t.view[2] > 0.5f ? t.view[2] : 0.5f;
        const float flSx = t.view[0] * m._11 / flAhead, flSy = t.view[1] * m._22 / flAhead;
        const float flMargin = flRadius * (m._11 > m._22 ? m._11 : m._22) / flAhead;
        if (fabsf(flSx) > 1.0f + flMargin || fabsf(flSy) > 1.0f + flMargin)
        {
            continue;
        }
        const float flMost = r > g ? (r > b ? r : b) : (g > b ? g : b);
        const float flScale = flMost > 2.0f ? 2.0f / flMost : 1.0f;
        t.color[0] = r * flScale;
        t.color[1] = g * flScale;
        t.color[2] = b * flScale;
        if (bHero)
        {
            t.color[0] = t.color[1] = t.color[2] = 0.6f;
            t.view[3] = -flRadius;
        }
        // Bright, wide lights near the hero and the middle of the picture first.
        const float flCentre = 1.0f / (1.0f + flSx * flSx + flSy * flSy);
        const float flNear = flFromHero < 0 ? 1.0f : 1.0f / (1.0f + flFromHero * flFromHero * (1.0f / (30.0f * 30.0f)));
        t.score = (bHero ? 0.6f : flBright) * (flRadius < 25.0f ? flRadius : 25.0f) * flCentre * flNear;
        int nAt = nPicks < kMost ? nPicks++ : kMost;
        while (nAt > 0 && atPicks[nAt - 1].score < t.score)
        {
            if (nAt < kMost)
            {
                atPicks[nAt] = atPicks[nAt - 1];
            }
            nAt--;
        }
        if (nAt < kMost)
        {
            atPicks[nAt] = t;
        }
    }

    static const bool s_bLog = getenv("D3_LIGHT_SHADOWS_LOG") && *getenv("D3_LIGHT_SHADOWS_LOG") == '1';
    static time_t s_tLogged;
    if (s_bLog && time(nullptr) - s_tLogged >= 2)
    {
        s_tLogged = time(nullptr);
        fprintf(stderr, "light shadows: %d point lights, %d chosen\n", nLights, nPicks);
        for (int i = 0; i < nPicks; i++)
        {
            const Pick & t = atPicks[i];
            fprintf(stderr, "  view %.1f %.1f %.1f radius %.1f colour %.2f %.2f %.2f from hero %.1f score %.2f\n", t.view[0], t.view[1],
                    t.view[2], t.view[3], t.color[0], t.color[1], t.color[2], t.fromHero, t.score);
        }
    }
    if (!nPicks)
    {
        return;
    }

    D3LightShadows tShadows = {};
    tShadows.proj[0] = m._11;
    tShadows.proj[1] = m._22;
    tShadows.proj[2] = m._34 < 0 ? -m._33 : m._33;
    tShadows.proj[3] = m._43;
    tShadows.width = rectRender.right - rectRender.left;
    tShadows.height = rectRender.bottom - rectRender.top;
    tShadows.strength = sgflStrength;
    tShadows.length = sgflStrength > 1 ? sgflLength * 1.5f : sgflLength;
    tShadows.thickness = sgflThickness;
    tShadows.count = nPicks;
    for (int i = 0; i < nPicks; i++)
    {
        memcpy(tShadows.light[i], atPicks[i].view, sizeof tShadows.light[i]);
        memcpy(tShadows.color[i], atPicks[i].color, sizeof tShadows.color[i]);
    }
    d3_light_shadows(&tShadows);
}

// The spell glow's settings for this frame.
bool sGlow(RWindow & tRWindow, const IRect2D & rectRender, D3SpellGlow & tGlow)
{
    if (sgflGlow <= 0 || !d3_spell_glow)
    {
        return false;
    }
    const Matrix4x4 & m = CameraManagerGetCamera(tRWindow.GetCameraIndex()).mProjection;
    tGlow = D3SpellGlow{};
    tGlow.proj[0] = m._11;
    tGlow.proj[1] = m._22;
    tGlow.proj[2] = m._34 < 0 ? -m._33 : m._33;
    tGlow.proj[3] = m._43;
    tGlow.width = rectRender.right - rectRender.left;
    tGlow.height = rectRender.bottom - rectRender.top;
    tGlow.strength = sgflGlow;
    return true;
}

}  // namespace

// Called by sSceneDraw (patches/X/Client/CGame.cpp.patch) once the solid world and the sky are drawn.
void D3ModLightShadows(RWindow & tRWindow, const IRect2D & rectRender)
{
    sReadSettings();
    if (tRWindow.GetRWindowID() != RWindowMainWindow)
    {
        return;
    }
    sShadows(tRWindow, rectRender);
    D3SpellGlow tGlow;
    if (sGlow(tRWindow, rectRender, tGlow))
    {
        d3_spell_glow(&tGlow, 0);
    }
}

// Called by sSceneDraw once the see-through layers (spell effects, fire, glows) are drawn.
void D3ModSpellGlowCapture(RWindow & tRWindow, const IRect2D & rectRender)
{
    D3SpellGlow tGlow;
    if (tRWindow.GetRWindowID() == RWindowMainWindow && sGlow(tRWindow, rectRender, tGlow))
    {
        d3_spell_glow(&tGlow, 1);
    }
}
