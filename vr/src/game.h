// Game-side hooks for speed.exe v1.3 (6,029,312 bytes).
#pragma once
#include "common.h"

// Check the host and all required hook sites before changing the import or game code.
bool Game_ValidateHooks();
bool Game_InstallHooks();

// True when the current frame rendered separate left/right eye images.
bool Game_StereoThisFrame();
// For the per-frame trace: reflection cube faces drawn this frame (bit per face), the rear view drawn,
// and the shadow map (0 per eye, 1 shared, 2 sharing paused).
void Game_TraceInfo(int* envFaces, int* rearView, int* shadow);
// Symmetric half-FOV tangents the game actually rendered with this frame.
void Game_RenderedFov(float* tanX, float* tanY);
// Called by the Present hook after the frame has been submitted.
void Game_EndOfFrame();

// True while an enabled third-person cinematic owns the player camera.
bool Game_CinematicCameraThisFrame();

// True while the game is in the world with the simulation running and unpaused - false on
// loading screens, the front end, results screens, and while the sim is paused.
bool DrivingUnpaused();

// Toggles the level-horizon camera at runtime.
void Game_ToggleLevel();

// Debug: toggles stereo rendering (VR stays on, game renders mono screen).
void Game_ToggleStereo();

// True when this copy can patch the game's reflection shader branch: the setting export hands
// MirrorShaders out only then, so the F4 menu never saves the key on a build without the patch.
bool Game_MirrorShaderPatchOk();
