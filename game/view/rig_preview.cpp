#include "view/rig_preview.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <utility>

#include "parts/part_catalog.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"

namespace nuts_bolts::game {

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
    constexpr f32 kFill = 0.86f; // of the pane the rig may take up, leaving room for its outline
    const RigBounds b = rigBounds(arena_->world, rig_, tuning_.core.radius);
    const Vec2 size = b.hi - b.lo;
    f32 ppu = pixelsPerUnit;
    if (size.x > 0.0f && size.y > 0.0f) {
        ppu = std::min({ppu, pane.w * kFill / size.x, pane.h * kFill / size.y});
    }
    view_->setPane(pane, ppu);
    view_->camera().center = (b.lo + b.hi) * 0.5f;
    view_->render(1.0f, theme);
}

Vec2 partMiddle(PartType type, Vec2 position, f32 angle) {
    const PartGeometry& g = partGeometry(type);
    if (g.shapeCount == 0) {
        return position;
    }
    Vec2 sum{};
    for (u32 i = 0; i < g.shapeCount; ++i) {
        sum = sum + g.shapes[i].center;
    }
    const Vec2 local = sum * (1.0f / static_cast<f32>(g.shapeCount));
    const f32 c = std::cos(angle);
    const f32 s = std::sin(angle);
    return position + Vec2{local.x * c - local.y * s, local.x * s + local.y * c};
}

RigBounds rigBounds(ecs::World& w, ecs::Entity rig, f32 coreRadius) {
    RigBounds b{Vec2{1e9f, 1e9f}, Vec2{-1e9f, -1e9f}};
    const auto grow = [&](Vec2 at, f32 reach) {
        b.lo = Vec2{std::min(b.lo.x, at.x - reach), std::min(b.lo.y, at.y - reach)};
        b.hi = Vec2{std::max(b.hi.x, at.x + reach), std::max(b.hi.y, at.y + reach)};
    };
    w.query<RigPart, physics::Pose>(ecs::Without<Debris>{})
        .each([&](ecs::Entity e, const RigPart& p, const physics::Pose& pose) {
            if (e == rig) {
                grow(pose.position, coreRadius);
                return;
            }
            if (p.owner != rig) {
                return;
            }
            const PartGeometry& g = partGeometry(p.type);
            const f32 c = std::cos(pose.angle);
            const f32 s = std::sin(pose.angle);
            for (u32 i = 0; i < g.shapeCount; ++i) {
                const PartShape& shape = g.shapes[i];
                const Vec2 at = pose.position + Vec2{shape.center.x * c - shape.center.y * s,
                                                     shape.center.x * s + shape.center.y * c};
                grow(at, shape.circle ? shape.halfW : std::hypot(shape.halfW, shape.halfH));
            }
        });
    if (b.lo.x > b.hi.x) {
        const physics::Pose* core = w.alive(rig) ? w.get<physics::Pose>(rig) : nullptr;
        const Vec2 at = core != nullptr ? core->position : Vec2{};
        return RigBounds{at - Vec2{coreRadius, coreRadius}, at + Vec2{coreRadius, coreRadius}};
    }
    return b;
}

} // namespace nuts_bolts::game
