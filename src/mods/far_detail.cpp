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

// The offset multiplier for the view the world is loaded for: the game's 2, or more once the
// camera is further than that view's own distance allows (half a camera distance to spare,
// so the scenes at the sides of a 2.5x view are in).
float D3ModFarDetailSceneMultiplier(float flGame)
{
    const float flNeeded = D3ModFarDetail() + 0.5f;
    return flNeeded > flGame ? flNeeded : flGame;
}
