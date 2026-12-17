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

RigPreview::RigPreview(SDL_Renderer* r, const Tuning& tuning) : _renderer(r), _tuning(tuning) {}

void RigPreview::ShowDesign(const Blueprint& design, u8 player) {
    if (_isBuilt && player == _player && std::memcmp(&design, &_shown, sizeof design) == 0) {
        return;
    }
    _shown = design;
    _player = player;
    _isBuilt = true;
    auto arena = std::make_unique<Arena>(_tuning, ArenaOptions{0.0f});
    _rig = SpawnRig(arena->world, design, player, Vec2{}, 0.0f);
    // One step settles the joints and writes every pose the view reads.
    const std::array<InputFrame, 4> still{};
    arena->Step(still);
    if (_view == nullptr) {
        _view = std::make_unique<ArenaView>(_renderer, *arena, SDL_FRect{0.0f, 0.0f, 1.0f, 1.0f}, 1.0f);
        _view->hasPaper = false;
    } else {
        _view->SetArena(*arena); // before the old arena goes: the view lets go of it first
    }
    _arena = std::move(arena);
}

void RigPreview::Render(SDL_FRect pane, f32 pixelsPerUnit, const Theme& theme) {
    if (_view == nullptr) {
        return;
    }
    constexpr f32 FILL = 0.86f; // of the pane the rig may take up, leaving room for its outline
    const RigBounds b = ComputeRigBounds(_arena->world, _rig, _tuning.core.radius);
    const Vec2 size = b.upper - b.lower;
    f32 ppu = pixelsPerUnit;
    if (size.x > 0.0f && size.y > 0.0f) {
        ppu = std::min({ppu, pane.w * FILL / size.x, pane.h * FILL / size.y});
    }
    _view->SetPane(pane, ppu);
    _view->Camera().center = (b.lower + b.upper) * 0.5f;
    _view->Render(1.0f, theme);
}

Vec2 GetPartMiddle(PartType type, Vec2 position, f32 angle) {
    const PartGeometry& g = GetPartGeometry(type);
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

RigBounds ComputeRigBounds(ecs::World& w, ecs::Entity rig, f32 coreRadius) {
    RigBounds b{Vec2{1e9f, 1e9f}, Vec2{-1e9f, -1e9f}};
    const auto grow = [&](Vec2 at, f32 reach) {
        b.lower = Vec2{std::min(b.lower.x, at.x - reach), std::min(b.lower.y, at.y - reach)};
        b.upper = Vec2{std::max(b.upper.x, at.x + reach), std::max(b.upper.y, at.y + reach)};
    };
    w.Query<RigPart, physics::Pose>(ecs::Without<Debris>{})
        .Each([&](ecs::Entity e, const RigPart& p, const physics::Pose& pose) {
            if (e == rig) {
                grow(pose.position, coreRadius);
                return;
            }
            if (p.owner != rig) {
                return;
            }
            const PartGeometry& g = GetPartGeometry(p.type);
            const f32 c = std::cos(pose.angle);
            const f32 s = std::sin(pose.angle);
            for (u32 i = 0; i < g.shapeCount; ++i) {
                const PartShape& shape = g.shapes[i];
                const Vec2 at = pose.position + Vec2{shape.center.x * c - shape.center.y * s,
                                                     shape.center.x * s + shape.center.y * c};
                grow(at, shape.isCircle ? shape.halfWidth : std::hypot(shape.halfWidth, shape.halfHeight));
            }
        });
    if (b.lower.x > b.upper.x) {
        const physics::Pose* core = w.IsAlive(rig) ? w.Get<physics::Pose>(rig) : nullptr;
        const Vec2 at = core != nullptr ? core->position : Vec2{};
        return RigBounds{at - Vec2{coreRadius, coreRadius}, at + Vec2{coreRadius, coreRadius}};
    }
    return b;
}

} // namespace nuts_bolts::game
