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
constexpr f32 kMargin = 16.0f;
constexpr f32 kPaletteHeight = 78.0f;
constexpr f32 kPaletteGap = 6.0f;
constexpr f32 kHintHeight = 22.0f;
constexpr f32 kPanelWidth = 236.0f;
constexpr f32 kSocketPixels = 22.0f; // side of a socket's click zone
constexpr f32 kKeyButton = 44.0f;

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

void fillRect(SDL_Renderer* r, SDL_FRect rect, Color c) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r, &rect);
}

void outline(SDL_Renderer* r, SDL_FRect rect, Color c) {
    SDL_SetRenderDrawColorFloat(r, c.r, c.g, c.b, c.a);
    SDL_RenderRect(r, &rect);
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

MatchCommand benchCommand(BenchCommandKind kind, u8 arg = 0) {
    return MatchCommand{MatchCommandKind::Bench, 0, BenchCommand{kind, arg}};
}

// The part palette along the bottom: one card per part type, clicked to place or swap.
void drawPalette(SDL_Renderer* r, SDL_FRect pane, const BenchPlayer& bp, const Tuning& tuning,
                 const Theme& theme, ClickZones& zones) {
    const f32 width = (pane.w - 2.0f * kMargin - kPaletteGap * static_cast<f32>(kPartTypeCount - 1)) /
                      static_cast<f32>(kPartTypeCount);
    const f32 y = pane.y + pane.h - kHintHeight - kPaletteHeight;
    const f32 spent = totalCost(bp.design, tuning) - couponDiscount(bp.design, tuning, bp.coupon);
    char line[32];
    for (u32 i = 0; i < kPartTypeCount; ++i) {
        const PartType type = static_cast<PartType>(i);
        const SDL_FRect card{pane.x + kMargin + static_cast<f32>(i) * (width + kPaletteGap), y, width,
                             kPaletteHeight};
        const f32 cost = partStats(tuning, type).cost;
        const bool affordable = spent + cost <= bp.budget + 1e-4f;
        const bool chosen = bp.preview == type;
        const bool hover = zones.hovered(card);
        fillRect(r, card, Color{0.0f, 0.0f, 0.0f, hover ? 0.8f : 0.6f});
        outline(r, card, chosen ? theme.cursor : (hover ? theme.text : scaleColor(theme.text, 0.35f)));
        const Color ink = affordable ? theme.text : scaleColor(theme.text, 0.45f);
        const PartGeometry& g = partGeometry(type);
        const char letter[2] = {g.letter, '\0'};
        drawText(r, Vec2{card.x + (card.w - textWidth(letter, 24.0f)) * 0.5f, card.y + 8.0f}, 24.0f,
                 chosen ? theme.cursor : ink, letter);
        drawText(r, Vec2{card.x + (card.w - textWidth(g.name, 8.0f)) * 0.5f, card.y + 42.0f}, 8.0f, ink,
                 g.name);
        std::snprintf(line, sizeof line, "%.0f", static_cast<double>(cost));
        drawText(r, Vec2{card.x + (card.w - textWidth(line, 8.0f)) * 0.5f, card.y + 58.0f}, 8.0f,
                 affordable ? theme.cursor : theme.hazard, line);
        zones.add(card, benchCommand(BenchCommandKind::ChoosePart, static_cast<u8>(i)));
    }
}

// The selected socket's panel: what is there, its keys and a remove button.
void drawSocketPanel(SDL_Renderer* r, SDL_FRect pane, const BenchPlayer& bp, u32 socket, const Slot& slot,
                     const Theme& theme, ClickZones& zones) {
    const SDL_FRect panel{pane.x + pane.w - kPanelWidth - kMargin, pane.y + 96.0f, kPanelWidth, 210.0f};
    fillRect(r, panel, Color{0.0f, 0.0f, 0.0f, 0.6f});
    const f32 x = panel.x + 14.0f;
    const i32 child = childAt(bp.design, slot.parent, slot.socket);
    if (child == kNoNode) {
        drawText(r, Vec2{x, panel.y + 14.0f}, 16.0f, theme.cursor, "EMPTY SOCKET");
        drawText(r, Vec2{x, panel.y + 50.0f}, 8.0f, theme.text, "CLICK A PART BELOW");
        drawText(r, Vec2{x, panel.y + 66.0f}, 8.0f, theme.text, "TO ATTACH IT HERE.");
        return;
    }
    const PartNode& node = bp.design.nodes[static_cast<u32>(child)];
    drawText(r, Vec2{x, panel.y + 14.0f}, 16.0f, theme.cursor, partGeometry(node.type).name);
    if (isActuated(node.type)) {
        drawText(r, Vec2{x, panel.y + 50.0f}, 8.0f, theme.text, "KEYS (CLICK: ON, REVERSED, OFF)");
        for (u32 k = 0; k < static_cast<u32>(kActionButtonCount); ++k) {
            const SDL_FRect key{x + static_cast<f32>(k) * (kKeyButton + 8.0f), panel.y + 68.0f, kKeyButton,
                                kKeyButton};
            const i8 b = node.bind[k];
            const char label[3] = {static_cast<char>('1' + k), b < 0 ? '-' : '\0', '\0'};
            drawButton(r, zones, key, label, 16.0f, theme, b < 0 ? theme.hazard : theme.cursor, b != 0,
                       benchCommand(BenchCommandKind::CycleKey, static_cast<u8>(k)));
        }
    } else {
        drawText(r, Vec2{x, panel.y + 50.0f}, 8.0f, theme.text, "PASSIVE: NEEDS NO KEY");
    }
    drawButton(r, zones, SDL_FRect{x, panel.y + 140.0f, kPanelWidth - 28.0f, 40.0f}, "REMOVE", 16.0f, theme,
               theme.hazard, false, benchCommand(BenchCommandKind::Remove, static_cast<u8>(socket)));
}

} // namespace

void drawBenchOverlay(SDL_Renderer* r, ArenaView& view, BuildBench& bench, u32 player, const Theme& theme,
                      ClickZones& zones) {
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
    drawText(r, Vec2{pane.x + kMargin, pane.y + 14.0f}, 24.0f, mine, editing ? "BUILD" : "TEST DRIVE");
    const f32 cost = totalCost(bp->design, tuning) - couponDiscount(bp->design, tuning, bp->coupon);
    std::snprintf(line, sizeof line, "COST %.0f / %.0f   PARTS %u / %.0f", static_cast<double>(cost),
                  static_cast<double>(bp->budget), static_cast<unsigned>(bp->design.count),
                  static_cast<double>(tuning.maxParts));
    drawText(r, Vec2{pane.x + kMargin, pane.y + 48.0f}, 16.0f, cost > bp->budget ? theme.hazard : theme.text,
             line);
    if (bp->coupon.type < PartType::Count) {
        std::snprintf(line, sizeof line, "MARKET: NEW %s -%.0f%%", partGeometry(bp->coupon.type).name,
                      static_cast<double>(tuning.market.discount * 100.0f));
        drawText(r, Vec2{pane.x + kMargin, pane.y + 72.0f}, 8.0f, theme.cursor, line);
    }
    if (bp->messageTime > 0.0f) {
        const char* msg = benchMessageText(bp->message);
        const Color c = bp->message == BenchMessage::OverBudget || bp->message == BenchMessage::Full
                            ? theme.hazard
                            : theme.cursor;
        drawText(r, Vec2{pane.x + (pane.w - textWidth(msg, 16.0f)) * 0.5f, pane.y + 96.0f}, 16.0f, c, msg);
    }
    drawButton(r, zones,
               SDL_FRect{pane.x + pane.w - kPanelWidth - kMargin, pane.y + 14.0f, kPanelWidth, 34.0f},
               editing ? "TEST DRIVE (TAB)" : "BACK TO BUILD (TAB)", 12.0f, theme, theme.cursor, !editing,
               benchCommand(BenchCommandKind::ToggleDrive));
    const char* hint =
        editing ? "CLICK A SOCKET, THEN A PART.  RIGHT CLICK A SOCKET: REMOVE.  1-4: TOGGLE KEYS"
                : "A/D MOVE   SPACE JUMP   J K L ; (OR 1-4) PARTS   HOLD SHIFT NEAR A PIECE: PICK UP";
    drawText(r, Vec2{pane.x + kMargin, pane.y + pane.h - 16.0f}, 8.0f, scaleColor(theme.text, 0.75f), hint);
    if (!editing || !sim.alive(sb->rig)) {
        return;
    }
    drawPalette(r, pane, *bp, tuning, theme, zones);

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
                drawText(r, Vec2{at.x - textWidth(label, 8.0f) * 0.5f, at.y - 4.0f}, 8.0f, theme.text, label);
            }
        });

    // Every socket: a small ring to click (filled when a part sits there); the selected one
    // gets the cursor ring and a tick pointing the way a new part would go.
    const SlotList slots = listSlots(bp->design);
    const u32 cursor = bp->cursor < slots.count ? bp->cursor : 0u;
    const f32 ppu = view.camera().pixelsPerUnit;
    for (u32 i = 0; i < slots.count; ++i) {
        const Slot slot = slots.slots[i];
        const ecs::Entity body = bodyOfNode(sim, sb->rig, slot.parent);
        if (!sim.alive(body)) {
            continue;
        }
        const SocketPose sp = socketPose(sim, body, slot.socket);
        const Vec2 at = view.toScreen(sp.position);
        const SDL_FRect zone{at.x - kSocketPixels * 0.5f, at.y - kSocketPixels * 0.5f, kSocketPixels,
                             kSocketPixels};
        const bool occupied = childAt(bp->design, slot.parent, slot.socket) != kNoNode;
        const bool hover = zones.hovered(zone);
        const Color c = hover ? theme.cursor : scaleColor(theme.text, occupied ? 0.9f : 0.6f);
        if (occupied) {
            fillDisc(r, at, 3.0f, c);
        }
        ring(r, at, hover ? 8.0f : 6.0f, c);
        std::optional<MatchCommand> remove;
        if (occupied) {
            remove = benchCommand(BenchCommandKind::Remove, static_cast<u8>(i));
        }
        zones.add(zone, benchCommand(BenchCommandKind::SelectSocket, static_cast<u8>(i)), remove);
        if (i != cursor) {
            continue;
        }
        const Vec2 tip = view.toScreen(sp.position + Vec2{std::cos(sp.angle), std::sin(sp.angle)} * 0.6f);
        ring(r, at, 0.22f * ppu, theme.cursor);
        SDL_SetRenderDrawColorFloat(r, theme.cursor.r, theme.cursor.g, theme.cursor.b, 1.0f);
        SDL_RenderLine(r, at.x, at.y, tip.x, tip.y);
        if (!occupied) {
            const char letter[2] = {partGeometry(bp->preview).letter, '\0'};
            drawText(r, Vec2{tip.x - 8.0f, tip.y - 8.0f}, 16.0f, theme.cursor, letter);
        }
        drawSocketPanel(r, pane, *bp, i, slot, theme, zones);
    }
}

} // namespace prosthetic::game
