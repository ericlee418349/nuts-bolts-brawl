#include "demo_view.hpp"

#include <array>
#include <utility>

#include "asset/asset_components.hpp"
#include "core/assert.hpp"
#include "demo_simulation.hpp"
#include "input/player_input.hpp"
#include "platform/render_systems.hpp"
#include "view/view_components.hpp"
#include "view/view_systems.hpp"

namespace prosthetic::game {

namespace {

using view::CircleSprite;
using view::Color;
using view::DrawLayer;
using view::RectSprite;
using view::RenderTransform;
using view::SimulationEntity;
using view::SimulationSnapshot;

constexpr u8 kLayerArena = 0;
constexpr u8 kLayerDrift = 1;
constexpr u8 kLayerPlayers = 2;
constexpr u32 kInitialIndexCapacity = 512;

ecs::World& simulationOf(ecs::World& w, u64& tick) {
    ecs::World* sim = nullptr;
    w.query<view::SimulationSource>().each([&](ecs::Entity, const view::SimulationSource& s) {
        sim = s.world;
        tick = s.tick;
    });
    PROSTHETIC_ASSERT(sim != nullptr, "view World has no SimulationSource");
    return *sim;
}

SimulationToView& viewIndex(ecs::World& w) {
    SimulationToView* index = nullptr;
    w.query<SimulationToView>().each([&](ecs::Entity, SimulationToView& m) { index = &m; });
    PROSTHETIC_ASSERT(index != nullptr, "view World has no SimulationToView");
    return *index;
}

ThemeLink& themeLink(ecs::World& w) {
    ThemeLink* link = nullptr;
    w.query<ThemeLink>().each([&](ecs::Entity, ThemeLink& l) { link = &l; });
    PROSTHETIC_ASSERT(link != nullptr, "view World has no ThemeLink");
    return *link;
}

// Returns the view twin of a simulation entity, spawning it on first sight.
ecs::Entity viewEntityFor(ecs::World& w, std::vector<ecs::Entity>& index, ecs::Entity simEntity, Vec2 pos,
                          const input::PlayerInput* player, const DemoTheme& theme) {
    const u32 i = simEntity.index();
    if (i >= index.size()) {
        index.resize(i + 1); // grows only while new entities appear
    }
    ecs::Entity& slot = index[i];
    if (!slot.isNull() && w.alive(slot)) {
        const SimulationEntity* link = w.get<SimulationEntity>(slot);
        if (link != nullptr && link->id == simEntity) {
            return slot;
        }
        w.destroy(slot); // the index was reused by a new simulation entity
    }
    const SimulationSnapshot snap{pos, pos};
    if (player != nullptr) {
        slot = w.spawnWith(SimulationEntity{simEntity}, snap, RenderTransform{pos},
                           CircleSprite{theme.playerRadius, theme.players[player->player % kPlayers], true},
                           DrawLayer{kLayerPlayers}, PlayerAvatar{player->player, 0});
    } else {
        slot = w.spawnWith(SimulationEntity{simEntity}, snap, RenderTransform{pos},
                           RectSprite{{theme.driftSize, theme.driftSize}, theme.drift, true},
                           DrawLayer{kLayerDrift});
    }
    return slot;
}

// ViewPhase::Sync, before syncFromSimulation: when the theme asset was (re)parsed, copies it
// and recolours and resizes every existing sprite, so edits to the data file show at once.
void applyThemeSystem(ecs::World& w, const ecs::TickContext&) {
    ThemeLink& link = themeLink(w);
    const asset::AssetParsed* parsed = link.assets->get<asset::AssetParsed>(link.asset);
    const DemoTheme* theme = link.assets->get<DemoTheme>(link.asset);
    PROSTHETIC_ASSERT(parsed != nullptr && theme != nullptr, "ThemeLink does not point at a DemoTheme asset");
    if (parsed->version == link.appliedVersion) {
        return;
    }
    link.appliedVersion = parsed->version;
    link.theme = *theme;
    const DemoTheme& t = link.theme;

    platform::renderTarget(w).clearColor = t.background;
    w.query<RectSprite, ArenaOutline>().each(
        [&](ecs::Entity, RectSprite& r, ArenaOutline&) { r.color = t.arena; });
    w.query<RectSprite, SimulationEntity>().each([&](ecs::Entity, RectSprite& r, SimulationEntity&) {
        r.color = t.drift;
        r.size = Vec2{t.driftSize, t.driftSize};
    });
    w.query<CircleSprite, PlayerAvatar>().each([&](ecs::Entity, CircleSprite& c, const PlayerAvatar& a) {
        c.color = t.players[a.player % kPlayers];
        c.radius = (a.buttons & kButtonJump) != 0 ? t.playerJumpRadius : t.playerRadius;
    });
}

// ViewPhase::Sync: when the simulation has advanced since the last sync, push every Pos
// into its view twin's snapshot and copy player buttons, and despawn view entities whose
// simulation entity is gone. Frames without a new tick only re-interpolate. If several ticks
// ran in one frame, the older ones are skipped: the view interpolates from the last synced one.
void syncFromSimulationSystem(ecs::World& w, const ecs::TickContext&) {
    u64 tick = 0;
    ecs::World& sim = simulationOf(w, tick);
    SimulationToView& map = viewIndex(w);
    if (map.syncedTick == tick) {
        return;
    }
    map.syncedTick = tick;
    std::vector<ecs::Entity>& index = map.byIndex;
    const DemoTheme& theme = themeLink(w).theme;

    sim.query<Pos>().each([&](ecs::Entity simEntity, Pos& p) {
        const input::PlayerInput* player = sim.get<input::PlayerInput>(simEntity);
        const ecs::Entity e = viewEntityFor(w, index, simEntity, p.value, player, theme);
        view::pushSnapshot(*w.get<SimulationSnapshot>(e), p.value, kArenaHalf);
        if (player != nullptr) {
            const u8 buttons = player->now.buttons;
            w.get<PlayerAvatar>(e)->buttons = buttons;
            w.get<CircleSprite>(e)->radius =
                (buttons & kButtonJump) != 0 ? theme.playerJumpRadius : theme.playerRadius;
        }
    });

    w.query<SimulationEntity>().each([&](ecs::Entity e, const SimulationEntity& link) {
        if (!sim.alive(link.id)) {
            w.commands().destroy(e);
        }
    });
}

// ViewPhase::Draw, after the sprites: one marker per held action button above each player,
// and a ring while pick is held.
void drawPlayerMarkersSystem(ecs::World& w, const ecs::TickContext&) {
    SDL_Renderer* r = platform::renderTarget(w).renderer;
    const view::Camera& cam = platform::camera(w);
    w.query<PlayerAvatar, RenderTransform, CircleSprite>().each(
        [&](ecs::Entity, const PlayerAvatar& a, const RenderTransform& t, const CircleSprite& c) {
            const Vec2 s = view::worldToScreen(cam, t.position);
            const f32 radius = c.radius * cam.pixelsPerUnit;
            SDL_SetRenderDrawColor(r, 0xff, 0xff, 0xff, 0xff);
            for (int i = 0; i < kActionButtonCount; ++i) {
                if ((a.buttons & actionButton(i)) != 0) {
                    const SDL_FRect mark{s.x - 15.0f + 8.0f * static_cast<f32>(i), s.y - radius - 10.0f, 6.0f,
                                         6.0f};
                    SDL_RenderFillRect(r, &mark);
                }
            }
            if ((a.buttons & kButtonPick) != 0) {
                platform::drawCircle(r, s, radius + 6.0f, SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f});
            }
        });
}

} // namespace

DemoView::DemoView(SDL_Renderer* renderer, ecs::World& simulation, ecs::World& assets, ecs::Entity themeAsset,
                   f32 viewportW, f32 viewportH) {
    view::registerViewComponents(world);
    platform::registerRenderComponents(world);
    world.registerComponent<PlayerAvatar>("PlayerAvatar");
    world.registerComponent<SimulationToView>("SimulationToView");
    world.registerComponent<ThemeLink>("ThemeLink");
    world.registerComponent<ArenaOutline>("ArenaOutline");

    // The arena fills 90% of the viewport height.
    const f32 pixelsPerUnit = viewportH * 0.9f / (2.0f * kArenaHalf);
    view::spawnViewSingletons(world, view::Camera{{0.0f, 0.0f}, pixelsPerUnit, {viewportW, viewportH}},
                              simulation);
    const DemoTheme defaults;
    platform::spawnRenderSingletons(world, renderer, defaults.background, kDemoEntityCount);
    // ~0 never matches a parse version, so the first frame applies whatever the asset holds.
    world.spawnWith(ThemeLink{&assets, themeAsset, ~u32{0}, defaults});
    SimulationToView index;
    index.byIndex.reserve(kInitialIndexCapacity);
    world.spawnWith(std::move(index));
    world.spawnWith(RenderTransform{{0.0f, 0.0f}},
                    RectSprite{{2.0f * kArenaHalf, 2.0f * kArenaHalf}, defaults.arena, false},
                    DrawLayer{kLayerArena}, ArenaOutline{});

    scheduler.add(view::ViewPhase::Sync, "applyTheme", &applyThemeSystem);
    scheduler.add(view::ViewPhase::Sync, "syncFromSimulation", &syncFromSimulationSystem);
    platform::addRenderSystems(scheduler);
    scheduler.add(view::ViewPhase::Draw, "drawPlayerMarkers", &drawPlayerMarkersSystem);
}

void DemoView::render(u64 simulationTick, f32 alpha) {
    view::beginViewFrame(world, simulationTick, alpha);
    scheduler.tick(world, ecs::TickContext{simulationTick, 0.0f, {}});
}

} // namespace prosthetic::game
