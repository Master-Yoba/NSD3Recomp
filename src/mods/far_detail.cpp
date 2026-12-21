// Detail at the screen's edges with the camera pulled back or a wide screen (issue #496).
//
// The game draws some things only within a fixed range of the hero, sized for its own camera
// on a 16:9 screen:
//   - the sun's shadow map covers a square 128 units wide around the hero
//     (X/Client/Camera/CameraManager.cpp, sBuildOutdoorShadowCam);
//   - clutter (grass, small debris and other ground details) fades out 85 units from the hero
//     (X/Client/ParticleRenderUpdate.cpp, CLUTTER_DISTANCE_MAX);
//   - the world around a hero is loaded, and its actors sent by the server, for a view from
//     twice the camera's distance, cut off by a far plane (X/Common/SceneCommon.cpp,
//     SceneGetPlayerFrustumCorners and sGetFarPlane);
//   - monsters and what else markers place, props like the blacksmith's anvil among them, are
//     switched on within 120 units of the hero (X/Common/InactiveMarker.cpp), and monsters are
//     sent to the player within the same range (X/Server/Actors/Actors.cpp);
//   - the camera's own far plane (X/Client/Camera/Components/CameraSettingsComponent.cpp), which
//     the console camera then caps at the world's far plane cap
//     (X/Client/Camera/ConsoleViewController.cpp, ClampFarClip).
// With Camera distance or the zoom (src/mods/camera_zoom.cpp) the camera can be 2.5 times as
// far, and these ranges end well inside the picture: shadows and small things stop at a line,
// and props near the top of the screen are never sent. Each grows with the camera's distance.
//
// The cameras keep their height of view on any screen, so a screen wider than 16:9 sees more
// to the sides (src/mods/settings_game.cpp). The shadow square, the clutter range and the
// monsters' range, which reach the same distance all round the hero, grow with the screen's
// width too.
//
// That alone keeps the ranges as they are on the game's own camera, where the far corners of the
// view already end past them: the sun's square reaches about 1.5 times, clutter about 1.35
// times less far than the ground in the top corners. Pulled back, the bare scaling would just
// move that line further out, still on the screen (issue #496 at Camera distance 1.25: shadows
// and grass gone near the top, there at 2 only because the same spot is then further down the
// screen). So with the camera pulled back the shadow square and the clutter range also take in
// all the ground the camera sees, measured each frame from the camera's view
// (CameraManager.cpp.patch, D3ModViewReach): in full from Camera distance 1.25, eased in between
// 1 and 1.25 so the zoom changes them smoothly, and the game's camera at distance 1 is untouched.
//
// A bigger shadow square spreads the same shadow map over more ground, so shadows get softer;
// Options > Video > Shadow detail (shadow_size 2048 or 4096) keeps them sharp.

float D3ModCameraDistanceApplied();  // src/mods/camera_zoom.cpp
float D3ModRenderAspect();           // src/mods/settings_game.cpp

// The camera's distance as a multiple of the game's own, never under 1.
float D3ModFarDetail()
{
    const float fl = D3ModCameraDistanceApplied();
    return fl > 1.0f ? fl : 1.0f;
}

// For ranges that reach the same distance all round the hero (the shadow square, clutter,
// monsters): D3ModFarDetail(), times as much again as the screen is wider than 16:9.
float D3ModFarDetailRound()
{
    const float flWide = D3ModRenderAspect() / (16.0f / 9.0f);
    return D3ModFarDetail() * (flWide > 1.0f ? flWide : 1.0f);
}

namespace {

float sgflClutter;  // the clutter range for this frame, or 0 before the first is measured

// flScaled (the game's range times D3ModFarDetailRound()) grown towards flNeeded, all of the way
// from distance 1.25, but at most twice flScaled.
float sFitToView(float flScaled, float flNeeded)
{
    float flWeight = (D3ModFarDetail() - 1.0f) / 0.25f;
    flWeight = flWeight < 0.0f ? 0.0f : flWeight > 1.0f ? 1.0f : flWeight;
    if (flNeeded > 2.0f * flScaled)
    {
        flNeeded = 2.0f * flScaled;
    }
    return flNeeded > flScaled ? flScaled + (flNeeded - flScaled) * flWeight : flScaled;
}

}  // namespace

// The width of the sun's shadow square, from the game's (128) and how far across the sun's
// direction the ground the camera sees reaches from the hero (half a square's width), with a
// little to spare for what casts shadows there.
float D3ModFarDetailShadowWidth(float flGame, float flReach)
{
    return sFitToView(flGame * D3ModFarDetailRound(), 2.0f * flReach * 1.05f);
}

// Once a frame (CGame.cpp.patch): how far from the hero the ground the camera sees reaches.
void D3ModFarDetailSetClutterReach(float flReach)
{
    sgflClutter = sFitToView(85.0f * D3ModFarDetailRound(), flReach * 1.05f);
}

// The clutter range, from the game's (85).
float D3ModFarDetailClutter(float flGame)
{
    return sgflClutter > 0.0f ? sgflClutter * (flGame / 85.0f) : flGame * D3ModFarDetailRound();
}

// The offset multiplier for the view the world is loaded for: the game's 2, or more once the
// camera is further than that view's own distance allows (half a camera distance to spare,
// so the scenes at the sides of a 2.5x view are in).
float D3ModFarDetailSceneMultiplier(float flGame)
{
    const float flNeeded = D3ModFarDetail() + 0.5f;
    return flNeeded > flGame ? flNeeded : flGame;
}
