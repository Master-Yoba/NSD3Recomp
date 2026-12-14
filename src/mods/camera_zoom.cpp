// Camera zoom while playing (issue #414): the camera moves closer to the hero or further away
// while a zoom key, the mouse wheel or the controller's zoom (a stick click held while the
// other stick is pushed up or down) is used, on top of the Camera distance mod.
//
// Settings (mods.txt):
//   camera_distance  the Camera distance row's multiple (1, 1.25, 1.5, 2), as before;
//   camera_zoom      the zoom on top of it, saved a second after the last change so the next
//                    start keeps it. Choosing a Camera distance on Mods: Gameplay puts it back
//                    to 1, so that row's choice is what shows;
//   zoom_button      the controller's zoom: -1 or 1 (or unset) hold L3 and push the right
//                    stick, 2 hold R3 and push the left stick, 0 none. src/host/window.cpp reads it.
// The keys are on Mods: Keyboard and mouse ("Zoom camera in" = and keypad +, "Zoom camera
// out" - and keypad -, src/host/keys.cpp). The wheel zooms unless the hideout builder has it.
//
// The camera's distance from the hero, the two multiplied, stays between kMin and kMax times
// the game's own. ConsoleViewController.cpp.patch moves the view by D3ModCameraDistance();
// OrbitFollowComponent.cpp.patch takes last frame's move back out with
// D3ModCameraDistanceApplied() (issue 336), and the map overlay scales with it.

#include <math.h>
#include <stdio.h>
#include <time.h>

extern "C" float d3_camera_zoom_input(int * pnWheel);  // src/host/window.cpp
bool D3ModHideoutBuilderOn() __attribute__((weak));    // src/mods/hideout_builder.cpp

namespace {

const float kMin = 0.5f;           // the closest, times the game's own distance
const float kMax = 2.5f;           // the furthest: past it the fog and unloaded edges show
const float kRate = 0.6f;          // held: the distance changes by e^(this) a second
const float kWheelStep = 1.1f;     // a wheel notch: this many times further or closer
const double kSaveAfter = 1.0;     // seconds without a change before camera_zoom is saved

bool sgbStarted;
float sgflZoom = 1.0f;
float sgflBase = 1.0f;             // camera_distance when last looked at
float sgflApplied = 1.0f;          // the multiple last given to the view
double sgflLastTime;
double sgflChangedAt;              // when the zoom last changed and is not saved yet, or 0
unsigned sgnSeen = ~0u;            // d3_mod_generation() when the settings were last read

double sNow()
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

float sBase()
{
    const float fl = d3_mod_float("camera_distance", 1.0f);
    return fl > 0.0f && fl <= 4.0f ? fl : 1.0f;
}

float sClampZoom(float flZoom, float flBase)
{
    const float flLow = kMin / flBase, flHigh = kMax / flBase;
    return flZoom < flLow ? flLow : flZoom > flHigh ? flHigh : flZoom;
}

void sSave()
{
    char sz[32];
    snprintf(sz, sizeof sz, "%.3g", sgflZoom);
    d3_mod_set("camera_zoom", fabsf(sgflZoom - 1.0f) < 0.005f ? "" : sz);
    fprintf(stderr, "camera zoom: %.2f (distance %.2f)\n", sgflZoom, sgflZoom * sgflBase);
    sgflChangedAt = 0.0;
}

}  // namespace

// The zoom alone (1: none), for the chase camera (src/mods/chase_camera.cpp).
float D3ModCameraZoom()
{
    return sgflZoom;
}

// Once a frame, as the console camera's view is made: reads the zoom inputs and returns the
// multiple of the game's distance to move the camera to.
float D3ModCameraDistance()
{
    const double flNow = sNow();
    if (!sgbStarted)
    {
        sgbStarted = true;
        sgflBase = sBase();
        const float fl = d3_mod_float("camera_zoom", 1.0f);
        sgflZoom = sClampZoom(fl > 0.0f ? fl : 1.0f, sgflBase);
        sgnSeen = d3_mod_generation();
    }
    else if (d3_mod_generation() != sgnSeen)
    {
        sgnSeen = d3_mod_generation();
        const float flBase = sBase();
        if (fabsf(flBase - sgflBase) > 0.001f)
        {
            // A Camera distance was chosen: that is the distance now.
            sgflBase = flBase;
            sgflZoom = 1.0f;
            sSave();
        }
    }

    float flDt = sgflLastTime > 0.0 ? (float)(flNow - sgflLastTime) : 0.0f;
    sgflLastTime = flNow;
    flDt = flDt < 0.0f ? 0.0f : flDt > 0.1f ? 0.1f : flDt;  // after a pause, no jump

    int nWheel = 0;
    const float flHeld = d3_camera_zoom_input(&nWheel);  // in is positive
    if (D3ModHideoutBuilderOn && D3ModHideoutBuilderOn())
    {
        nWheel = 0;  // the builder turns and scrolls with it
    }
    const float flBefore = sgflZoom;
    float flZoom = sgflZoom;
    if (flHeld != 0.0f)
    {
        flZoom *= expf(-flHeld * kRate * flDt);
    }
    if (nWheel)
    {
        flZoom *= powf(kWheelStep, (float)-nWheel);
    }
    sgflZoom = sClampZoom(flZoom, sgflBase);
    if (sgflZoom != flBefore)
    {
        sgflChangedAt = flNow;
    }
    else if (sgflChangedAt > 0.0 && flNow - sgflChangedAt > kSaveAfter)
    {
        sSave();
    }
    sgflApplied = sgflZoom * sgflBase;
    return sgflApplied;
}

// The multiple the view was last moved by (1 before the first frame).
float D3ModCameraDistanceApplied()
{
    return sgflApplied;
}
