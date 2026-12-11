#include "view/view_systems.hpp"

#include "core/assert.hpp"
#include "ecs/world.hpp"

namespace prosthetic::view {

void registerViewComponents(ecs::World& w) {
    w.registerComponent<SimulationSnapshot>("SimulationSnapshot");
    w.registerComponent<RenderTransform>("RenderTransform");
    w.registerComponent<CircleSprite>("CircleSprite");
    w.registerComponent<RectSprite>("RectSprite");
    w.registerComponent<DrawLayer>("DrawLayer");
    w.registerComponent<SimulationEntity>("SimulationEntity");
    w.registerComponent<Camera>("Camera");
    w.registerComponent<FrameTiming>("FrameTiming");
    w.registerComponent<SimulationSource>("SimulationSource");
}

void spawnViewSingletons(ecs::World& w, const Camera& camera, ecs::World& simulation) {
    w.spawnWith(Camera{camera});
    w.spawnWith(FrameTiming{0.0f});
    w.spawnWith(SimulationSource{&simulation, 0});
}

void pushSnapshot(SimulationSnapshot& s, Vec2 next, f32 snapDistance) {
    const Vec2 d = next - s.current;
    s.previous = lengthSq(d) > snapDistance * snapDistance ? next : s.current;
    s.current = next;
}

Vec2 interpolate(const SimulationSnapshot& s, f32 alpha) {
    const f32 t = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
    return s.previous + (s.current - s.previous) * t;
}

Vec2 worldToScreen(const Camera& camera, Vec2 world) {
    const Vec2 d = world - camera.center;
    return Vec2{camera.viewport.x * 0.5f + d.x * camera.pixelsPerUnit,
                camera.viewport.y * 0.5f - d.y * camera.pixelsPerUnit};
}

void interpolateSystem(ecs::World& w, const ecs::TickContext&) {
    f32 alpha = 1.0f;
    w.query<FrameTiming>().each([&](ecs::Entity, const FrameTiming& t) { alpha = t.alpha; });
    w.query<SimulationSnapshot, RenderTransform>().each(
        [&](ecs::Entity, const SimulationSnapshot& s, RenderTransform& r) {
            r.position = interpolate(s, alpha);
        });
}

void beginViewFrame(ecs::World& w, u64 simulationTick, f32 alpha) {
    u32 found = 0;
    w.query<FrameTiming>().each([&](ecs::Entity, FrameTiming& t) {
        t.alpha = alpha;
        ++found;
    });
    w.query<SimulationSource>().each([&](ecs::Entity, SimulationSource& s) {
        s.tick = simulationTick;
        ++found;
    });
    PROSTHETIC_ASSERT(found == 2, "view World needs one FrameTiming and one SimulationSource");
}

} // namespace prosthetic::view
