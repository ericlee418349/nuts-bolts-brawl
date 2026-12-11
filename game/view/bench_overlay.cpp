#include "view/bench_overlay.hpp"

#include <array>
#include <cmath>
#include <cstdio>

#include "ecs/singleton.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"
#include "view/draw2d.hpp"

namespace prosthetic::game {

namespace {

constexpr f32 kPi = 3.14159265359f;

// Body of node (kCoreParent: the core) of the rig, or a null entity.
ecs::Entity bodyOfNode(ecs::World& sim, ecs::Entity rig, i32 node) {
    if (node == kCoreParent) {
        return rig;
    }
    ecs::Entity found{};
    sim.query<RigPart>().each([&](ecs::Entity e, const RigPart& p) {
        if (p.owner == rig && p.node == node && e != rig) {
            found = e;
        }
    });
    return found;
}

void ring(SDL_Renderer* r, Vec2 c, f32 radius, Color color) {
    constexpr int kSegments = 24;
    std::array<Vec2, kSegments> pts{};
    for (int i = 0; i < kSegments; ++i) {
        const f32 a = 2.0f * kPi * static_cast<f32>(i) / static_cast<f32>(kSegments);
        pts[static_cast<std::size_t>(i)] = Vec2{c.x + radius * std::cos(a), c.y + radius * std::sin(a)};
    }
    strokeConvex(r, pts, color);
}

// "1 2- 4" for a part's bindings; empty if it has none.
void bindingLabel(const PartNode& node, char* out, std::size_t size) {
    std::size_t n = 0;
    out[0] = '\0';
    for (u32 k = 0; k < static_cast<u32>(kActionButtonCount) && n + 4 < size; ++k) {
        const i8 b = node.bind[k];
        if (b == 0) {
            continue;
        }
        if (n > 0) {
            out[n++] = ' ';
        }
        out[n++] = static_cast<char>('1' + k);
        if (b < 0) {
            out[n++] = '-';
        }
        out[n] = '\0';
    }
}

} // namespace

void drawBenchOverlay(SDL_Renderer* r, ArenaView& view, BuildBench& bench, u32 player, const Theme& theme) {
    const ecs::Entity pe = bench.playerEntity(player);
    BenchPlayer* bp = bench.world.get<BenchPlayer>(pe);
    BenchSandbox* sb = bench.world.get<BenchSandbox>(pe);
    if (bp == nullptr || sb == nullptr) {
        return;
    }
    const Tuning& tuning = ecs::singleton<BenchSettings>(bench.world).tuning;
    ecs::World& sim = sb->arena->world;
    const SDL_FRect pane = view.camera().pane;
    const Color mine = theme.players[player % theme.players.size()];
    const bool editing = bp->mode == BenchMode::Edit;

    char line[96];
    std::snprintf(line, sizeof line, "P%u %s", player + 1, editing ? "BUILD" : "TEST DRIVE");
    drawText(r, Vec2{pane.x + 10.0f, pane.y + 8.0f}, 2.0f, mine, line);
    const f32 cost = totalCost(bp->design, tuning) - couponDiscount(bp->design, tuning, bp->coupon);
    std::snprintf(line, sizeof line, "COST %.0f/%.0f  PARTS %u/%.0f", static_cast<double>(cost),
                  static_cast<double>(bp->budget), static_cast<unsigned>(bp->design.count),
                  static_cast<double>(tuning.maxParts));
    drawText(r, Vec2{pane.x + 10.0f, pane.y + 30.0f}, 1.0f, cost > bp->budget ? theme.hazard : theme.text,
             line);
    if (bp->coupon.type < PartType::Count) {
        std::snprintf(line, sizeof line, "MARKET: NEW %s -%.0f%%", partGeometry(bp->coupon.type).name,
                      static_cast<double>(tuning.market.discount * 100.0f));
        drawText(r, Vec2{pane.x + 10.0f, pane.y + 44.0f}, 1.0f, theme.cursor, line);
    }
    if (bp->messageTime > 0.0f) {
        const char* msg = benchMessageText(bp->message);
        const Color c = bp->message == BenchMessage::OverBudget || bp->message == BenchMessage::Full
                            ? theme.hazard
                            : theme.cursor;
        drawText(r, Vec2{pane.x + pane.w - textWidth(msg, 2.0f) - 10.0f, pane.y + 8.0f}, 2.0f, c, msg);
    }
    const char* hint = editing ? "<> SOCKET  ^ TYPE  1-4 PLACE/KEY  JUMP SWAP  PICK DEL  v DRIVE"
                               : "MOVE, JUMP, 1-4 PARTS, HOLD PICK = SCAVENGE   v BUILD";
    drawText(r, Vec2{pane.x + 10.0f, pane.y + pane.h - 16.0f}, 1.0f, scaleColor(theme.text, 0.75f), hint);

    if (!editing || !sim.alive(sb->rig)) {
        return;
    }
    const PartGeometry& preview = partGeometry(bp->preview);
    std::snprintf(line, sizeof line, "NEW PART: %s (%.0f)", preview.name,
                  static_cast<double>(partStats(tuning, bp->preview).cost));
    drawText(r, Vec2{pane.x + 10.0f, pane.y + 44.0f}, 1.0f, theme.cursor, line);

    // Key bindings next to every part of the rig.
    sim.query<RigPart, physics::Pose>(ecs::Without<Debris>{})
        .each([&](ecs::Entity e, const RigPart& p, const physics::Pose& pose) {
            if (p.owner != sb->rig || e == sb->rig || p.node < 0 || p.node >= bp->design.count) {
                return;
            }
            char label[16];
            bindingLabel(bp->design.nodes[static_cast<u32>(p.node)], label, sizeof label);
            if (label[0] != '\0') {
                const Vec2 at = view.toScreen(pose.position);
                drawText(r, Vec2{at.x - textWidth(label, 1.0f) * 0.5f, at.y - 4.0f}, 1.0f, theme.text, label);
            }
        });

    // The socket cursor: a ring at the socket, a tick showing the direction a part would point.
    const SlotList slots = listSlots(bp->design);
    if (bp->cursor >= slots.count) {
        return;
    }
    const Slot slot = slots.slots[bp->cursor];
    const ecs::Entity body = bodyOfNode(sim, sb->rig, slot.parent);
    if (!sim.alive(body)) {
        return;
    }
    const SocketPose sp = socketPose(sim, body, slot.socket);
    const f32 ppu = view.camera().pixelsPerUnit;
    const Vec2 at = view.toScreen(sp.position);
    const Vec2 tip = view.toScreen(sp.position + Vec2{std::cos(sp.angle), std::sin(sp.angle)} * 0.6f);
    const bool empty = childAt(bp->design, slot.parent, slot.socket) == kNoNode;
    ring(r, at, 0.22f * ppu, theme.cursor);
    SDL_SetRenderDrawColorFloat(r, theme.cursor.r, theme.cursor.g, theme.cursor.b, 1.0f);
    SDL_RenderLine(r, at.x, at.y, tip.x, tip.y);
    if (empty) {
        const char letter[2] = {preview.letter, '\0'};
        drawText(r, Vec2{tip.x - 8.0f, tip.y - 8.0f}, 2.0f, theme.cursor, letter);
    }
}

} // namespace prosthetic::game
