// Detail at the screen's edges with the camera pulled back (issue #496).
//
// The game draws some things only within a fixed range of the hero, sized for its own camera:
//   - the sun's shadow map covers a square 128 units wide around the hero
//     (X/Client/Camera/CameraManager.cpp, sBuildOutdoorShadowCam);
//   - clutter (grass, small debris and other ground details) fades out 85 units from the hero
//     (X/Client/ParticleRenderUpdate.cpp, CLUTTER_DISTANCE_MAX);
//   - the world around a hero is loaded, and its actors sent by the server, for a view from
//     twice the camera's distance (X/Common/SceneCommon.cpp, SceneGetPlayerFrustumCorners);
//   - the camera's own far plane (X/Client/Camera/Components/CameraSettingsComponent.cpp).
// With Camera distance or the zoom (src/mods/camera_zoom.cpp) the camera can be 2.5 times as
// far, and these ranges end well inside the picture: shadows and small things stop at a line.
// Each grows with the camera's distance. At the game's own distance or closer nothing changes.
//
// A bigger shadow square spreads the same shadow map over more ground, so shadows get softer;
// Options > Video > Shadow detail (shadow_size 2048 or 4096) keeps them sharp.

float D3ModCameraDistanceApplied();  // src/mods/camera_zoom.cpp

// The camera's distance as a multiple of the game's own, never under 1.
float D3ModFarDetail()
{
    const float fl = D3ModCameraDistanceApplied();
    return fl > 1.0f ? fl : 1.0f;
}

// The offset multiplier for the view the world is loaded for: the game's 2, or more once the
// camera is further than that view's own distance allows (half a camera distance to spare,
// so the scenes at the sides of a 2.5x view are in).
float D3ModFarDetailSceneMultiplier(float flGame)
{
    const float flNeeded = D3ModFarDetail() + 0.5f;
    return flNeeded > flGame ? flNeeded : flGame;
}
