#include "view/rig_preview.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

#include "physics/physics_components.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"

namespace prosthetic::game {

RigPreview::RigPreview(SDL_Renderer* r, const Tuning& tuning) : renderer_(r), tuning_(tuning) {}

void RigPreview::show(const Blueprint& design, u8 player) {
    if (built_ && player == player_ && std::memcmp(&design, &shown_, sizeof design) == 0) {
        return;
    }
    shown_ = design;
    player_ = player;
    built_ = true;
    auto arena = std::make_unique<Arena>(tuning_, ArenaOptions{0.0f});
    rig_ = spawnRig(arena->world, design, player, Vec2{}, 0.0f);
    // One step settles the joints and writes every pose the view reads.
    const std::array<InputFrame, 4> still{};
    arena->step(still);
    if (view_ == nullptr) {
        view_ = std::make_unique<ArenaView>(renderer_, *arena, SDL_FRect{0.0f, 0.0f, 1.0f, 1.0f}, 1.0f);
        view_->paper = false;
    } else {
        view_->setArena(*arena); // before the old arena goes: the view lets go of it first
    }
    arena_ = std::move(arena);
}

void RigPreview::render(SDL_FRect pane, f32 pixelsPerUnit, const Theme& theme) {
    if (view_ == nullptr) {
        return;
    }
    view_->setPane(pane, pixelsPerUnit);
    view_->camera().center = rigCentre(arena_->world, rig_);
    view_->render(1.0f, theme);
}

Vec2 rigCentre(ecs::World& w, ecs::Entity rig) {
    Vec2 lo{1e9f, 1e9f};
    Vec2 hi{-1e9f, -1e9f};
    w.query<RigPart, physics::Pose>(ecs::Without<Debris>{})
        .each([&](ecs::Entity, const RigPart& p, const physics::Pose& pose) {
            if (p.owner != rig) {
                return;
            }
            lo = Vec2{std::min(lo.x, pose.position.x), std::min(lo.y, pose.position.y)};
            hi = Vec2{std::max(hi.x, pose.position.x), std::max(hi.y, pose.position.y)};
        });
    if (lo.x > hi.x) {
        const physics::Pose* core = w.alive(rig) ? w.get<physics::Pose>(rig) : nullptr;
        return core != nullptr ? core->position : Vec2{};
    }
    return (lo + hi) * 0.5f;
}

} // namespace prosthetic::game
