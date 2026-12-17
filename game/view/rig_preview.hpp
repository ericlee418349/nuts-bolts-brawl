#pragma once

#include <SDL3/SDL.h>

#include <memory>

#include "arena/arena.hpp"
#include "blueprint/blueprint.hpp"
#include "theme.hpp"
#include "tuning/tuning.hpp"
#include "view/arena_view.hpp"

namespace nuts_bolts::game {

// A design drawn on its own, standing still: a view-owned arena without gravity that holds
// only the rig and is stepped once, so the rig sits where it was spawned. The bench's
// blueprint and the brief's template cards draw with it; the simulation never sees it.
class RigPreview {
public:
    RigPreview(SDL_Renderer* r, const Tuning& tuning);

    // Rebuilds the rig when design (or player) differs from the one shown.
    void showDesign(const Blueprint& design, u8 player);
    // Draws the rig centred in pane at pixelsPerUnit, or smaller where it would not fit, over
    // whatever is already there.
    void render(SDL_FRect pane, f32 pixelsPerUnit, const Theme& theme);

    ecs::World& previewWorld() { return arena_->world; }
    ecs::Entity rigEntity() const { return rig_; }
    ArenaView& previewView() { return *view_; }

private:
    SDL_Renderer* renderer_;
    Tuning tuning_;
    std::unique_ptr<Arena> arena_;
    std::unique_ptr<ArenaView> view_;
    Blueprint shown_{};
    ecs::Entity rig_{};
    u8 player_ = 0;
    bool isBuilt_ = false;
};

// World-space box around the rig's attached parts, shapes included; coreRadius sizes the core.
struct RigBounds {
    Vec2 lower;
    Vec2 upper;
};
RigBounds computeRigBounds(ecs::World& w, ecs::Entity rig, f32 coreRadius);

// Where a part's middle is (its shapes' average centre), from its body pose.
Vec2 getPartMiddle(PartType type, Vec2 position, f32 angle);

} // namespace nuts_bolts::game
