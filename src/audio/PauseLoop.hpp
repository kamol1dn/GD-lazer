#pragma once

// osu!'s pause loop (GameplayMenuOverlay.pauseLoop, Gameplay/pause-loop): an
// ambient sample that loops while the pause menu is up, at the "Interface
// sounds" volume.
namespace lazer::pauseloop {

// The menu opened: fades in over 200 ms (InQuint), or to silence while the
// window isn't focused.
void start();

// The menu closed (resume, practice toggle, or taken away by anything else):
// fades out over 200 ms (OutQuad), then stops.
void stop();

// Leaving the level (quit, retry, edit): stops at once, as Player.OnExiting's
// StopAllSamples does.
void stopNow();

} // namespace lazer::pauseloop
