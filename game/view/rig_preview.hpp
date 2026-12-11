#pragma once

#include <SDL3/SDL.h>

#include <memory>

#include "blueprint/blueprint.hpp"
#include "sandbox/arena.hpp"
#include "theme.hpp"
#include "tuning/tuning.hpp"
#include "view/arena_view.hpp"

namespace prosthetic::game {

// A design drawn on its own, standing still: a view-owned arena without gravity that holds
// only the rig and is stepped once, so the rig sits where it was spawned. The bench's
// blueprint and the brief's template cards draw with it; the simulation never sees it.
class RigPreview {
public:
    RigPreview(SDL_Renderer* r, const Tuning& tuning);

    // Rebuilds the rig when design (or player) differs from the one shown.
    void show(const Blueprint& design, u8 player);
    // Draws the rig centred in pane at pixelsPerUnit, over whatever is already there.
    void render(SDL_FRect pane, f32 pixelsPerUnit, const Theme& theme);

    ecs::World& world() { return arena_->world; }
    ecs::Entity rig() const { return rig_; }
    ArenaView& view() { return *view_; }

private:
    SDL_Renderer* renderer_;
    Tuning tuning_;
    std::unique_ptr<Arena> arena_;
    std::unique_ptr<ArenaView> view_;
    Blueprint shown_{};
    ecs::Entity rig_{};
    u8 player_ = 0;
    bool built_ = false;
};

// The middle of the rig's bodies (world units), for centring it.
Vec2 rigCentre(ecs::World& w, ecs::Entity rig);

} // namespace prosthetic::game
