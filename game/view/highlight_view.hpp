#pragma once

#include <SDL3/SDL.h>

#include "match/match.hpp"
#include "replay/highlights.hpp"
#include "replay/snapshot.hpp"
#include "theme.hpp"

namespace prosthetic::game {

// Plays one clip from the snapshot ring in a pane, looping, at replay.slowmo speed. The
// camera frames where the protagonist's core went during the clip. Reads, never writes.
void drawClip(SDL_Renderer* r, SDL_FRect pane, const SnapshotRing& ring, const Clip& clip, f32 seconds,
              const Tuning& tuning, const Theme& theme);

// The Highlights phase: the clips 2x2 with captions, each voter's cursor and vote, the
// category being voted on, and the tallies at the end.
void drawHighlights(SDL_Renderer* r, SDL_FRect screen, MatchFlow& match, const Theme& theme,
                    const Captions& captions);

} // namespace prosthetic::game
