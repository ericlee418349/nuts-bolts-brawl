#include "view/bench_overlay.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

#include "ecs/singleton.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"
#include "view/craft.hpp"
#include "view/draw2d.hpp"
#include "view/labels.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 MARGIN = 16.0f;
constexpr f32 TOP = 64.0f;           // the mat and the test track start below the step strip
constexpr f32 PANEL_HEIGHT = 424.0f; // height of the mat and the test track
constexpr f32 MAT_WIDTH = 560.0f;    // the cutting mat's width
constexpr f32 TITLE_HEIGHT = 40.0f;  // a panel's title row
constexpr f32 CARD_WIDTH = 224.0f;   // the chosen socket's index card
constexpr f32 CARD_HEIGHT = 300.0f;
constexpr f32 TRAY_Y = 500.0f; // the part tray's top, from the screen's top
constexpr f32 TRAY_HEIGHT = 150.0f;
constexpr f32 SIDE_WIDTH = 252.0f;              // the sticky note and ready button column
constexpr f32 PART_GAP = 8.0f;                  // between part cards
constexpr f32 PREVIEW_PIXELS_PER_UNIT = 128.0f; // the most the design may be zoomed in; it shrinks to fit
constexpr f32 DRIVE_PIXELS_PER_UNIT = 52.0f;
constexpr f32 SOCKET_PIXELS = 26.0f;     // side of a socket's click zone at full zoom...
constexpr f32 SOCKET_MIN_PIXELS = 16.0f; // ...never smaller than this when a big design zooms out
constexpr f32 SOCKET_PER_UNIT = 0.36f;   // zone side per pixel-per-metre: the core's 8 sockets stay apart
constexpr f32 KEY_BUTTON = 40.0f;
constexpr f32 LEGEND_HEIGHT = 58.0f; // the key legend under the test track
constexpr f32 BODY_PX = 17.0f;       // ordinary text
constexpr f32 TITLE_PX = 22.0f;      // panel titles

MatchCommand MakeBenchCommand(BenchCommandType type, u8 arg = 0) {
    return MatchCommand{MatchCommandType::Bench, 0, BenchCommand{type, arg}};
}

Vec2 GetRectCenter(SDL_FRect r) {
    return Vec2{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
}

// Body of node (CORE_PARENT: the core) of the rig, or a null entity.
ecs::Entity FindNodeBody(ecs::World& sim, ecs::Entity rig, i32 node) {
    if (node == CORE_PARENT) {
        return rig;
    }
    ecs::Entity found{};
    sim.Query<RigPart>().Each([&](ecs::Entity e, const RigPart& p) {
        if (p.owner == rig && p.node == node && e != rig) {
            found = e;
        }
    });
    return found;
}

// A strip of tape with a title written on it, its left end at left.
void DrawTapeTitle(SDL_Renderer* r, Vec2 left, std::string_view title, const Theme& theme) {
    const f32 w = MeasureTextWidth(title, TITLE_PX) + 28.0f;
    const f32 angle = GetTilt(static_cast<u32>(left.x), 1.5f);
    const Vec2 c{left.x + w * 0.5f, left.y};
    DrawTape(r, c, Vec2{w, TITLE_PX + 14.0f}, angle, theme);
    DrawUiText(r, Vec2{c.x, c.y - TITLE_PX * 0.62f}, TITLE_PX, theme.text, title, TextAlign::Center, angle);
}

void DrawSteps(SDL_Renderer* r, SDL_FRect screen, u32 step, const BenchHeader& header, const Theme& theme) {
    DrawTape(r, Vec2{screen.x + screen.w * 0.5f, screen.y + 30.0f}, Vec2{screen.w - 24.0f, 46.0f}, 0.0f,
             theme);
    constexpr std::array<const char*, 3> STEPS{"點圓圈選位置", "點下面的零件貼上去", "用鍵盤在右邊試走"};
    f32 x = screen.x + 32.0f;
    const f32 y = screen.y + 30.0f;
    for (u32 i = 0; i < STEPS.size(); ++i) {
        const bool isCurrent = i + 1 == step;
        const f32 w = MeasureTextWidth(STEPS[i], 19.0f) + 44.0f;
        if (isCurrent) {
            DrawCard(r, Vec2{x + w * 0.5f - 6.0f, y}, Vec2{w + 8.0f, 36.0f}, GetTilt(i, 1.0f), theme.cursor,
                     theme, 2.0f);
        }
        FillDisc(r, Vec2{x + 8.0f, y}, 12.0f, isCurrent ? theme.text : theme.textSoft);
        char number[4];
        std::snprintf(number, sizeof number, "%u", i + 1);
        DrawUiText(r, Vec2{x + 8.0f, y - 9.0f}, 15.0f, theme.paper, number, TextAlign::Center);
        DrawUiText(r, Vec2{x + 26.0f, y - 12.0f}, 19.0f, isCurrent ? theme.text : theme.textSoft, STEPS[i]);
        x += w + 18.0f;
        if (i + 1 < STEPS.size()) {
            DrawUiText(r, Vec2{x - 16.0f, y - 12.0f}, 19.0f, theme.textSoft, "→", TextAlign::Center);
        }
    }
    if (!header.title.empty()) {
        DrawUiText(r, Vec2{screen.x + screen.w - 32.0f, y - 13.0f}, 22.0f, theme.text, header.title,
                   TextAlign::Right);
    }
}

} // namespace

void DrawPartIcon(SDL_Renderer* r, PartType type, SDL_FRect box, Color fill, const Theme& theme) {
    const PartGeometry& g = GetPartGeometry(type);
    Vec2 lo{1e9f, 1e9f};
    Vec2 hi{-1e9f, -1e9f};
    for (u32 i = 0; i < g.shapeCount; ++i) {
        const PartShape& s = g.shapes[i];
        const Vec2 half = s.isCircle ? Vec2{s.halfWidth, s.halfWidth} : Vec2{s.halfWidth, s.halfHeight};
        lo = Vec2{std::min(lo.x, s.center.x - half.x), std::min(lo.y, s.center.y - half.y)};
        hi = Vec2{std::max(hi.x, s.center.x + half.x), std::max(hi.y, s.center.y + half.y)};
    }
    if (lo.x >= hi.x || lo.y >= hi.y) {
        return;
    }
    // Scale each silhouette against its own card. Long parts use the limiting dimension;
    // compact heads get the same readable presence without changing their physics geometry.
    constexpr f32 ICON_MARGIN = 8.0f;
    const f32 scale =
        std::min((box.w - 2.0f * ICON_MARGIN) / (hi.x - lo.x), (box.h - 2.0f * ICON_MARGIN) / (hi.y - lo.y));
    const Vec2 mid = (lo + hi) * 0.5f;
    const Vec2 c = GetRectCenter(box);
    const auto place = [&](Vec2 p) { return Vec2{c.x + (p.x - mid.x) * scale, c.y - (p.y - mid.y) * scale}; };
    for (const f32 grow : {3.0f, 0.0f}) { // the white edge first, then the sticker
        const Color color = grow > 0.0f ? theme.outline : fill;
        for (u32 i = 0; i < g.shapeCount; ++i) {
            const PartShape& s = g.shapes[i];
            if (s.isCircle) {
                const f32 radius = s.halfWidth * scale;
                const Vec2 center = place(s.center);
                const bool isBalloon = grow == 0.0f && type == PartType::Balloon;
                FillDisc(r, center, radius + grow, isBalloon ? MixColor(color, theme.paper, 0.24f) : color);
                if (isBalloon) {
                    DrawBalloonMark(r, center, radius, 0.0f, theme);
                }
            } else {
                const Vec2 size{s.halfWidth * 2.0f * scale + grow * 2.0f,
                                s.halfHeight * 2.0f * scale + grow * 2.0f};
                FillQuad(r, MakeTurnedRect(place(s.center), size, 0.0f), color);
            }
        }
    }
    DrawPartMark(r, type, c, Vec2{(hi.x - lo.x) * scale, (hi.y - lo.y) * scale}, 0.0f, fill, false, theme);
}

namespace {

// The cutting mat: the design standing still, its sockets and its key stickers.
void DrawMatPanel(SDL_Renderer* r, RigPreview& preview, SDL_FRect mat, const BenchPlayer& bp,
                  const Theme& theme, ClickZones& zones) {
    DrawCard(r, GetRectCenter(mat), Vec2{mat.w, mat.h}, 0.0f, theme.mat, theme, 4.0f);
    DrawMat(r, mat, theme);
    DrawTapeTitle(r, Vec2{mat.x + 18.0f, mat.y + 6.0f}, "設計圖（用滑鼠改）", theme);

    const SDL_FRect pane{mat.x + 8.0f, mat.y + TITLE_HEIGHT, mat.w - CARD_WIDTH - 24.0f,
                         mat.h - TITLE_HEIGHT - 8.0f};
    preview.ShowDesign(bp.design, bp.player);
    preview.Render(pane, PREVIEW_PIXELS_PER_UNIT, theme);
    ecs::World& pw = preview.PreviewWorld();
    ArenaView& view = preview.PreviewView();

    // Key stickers on every part with a key.
    pw.Query<RigPart, physics::Pose>(ecs::Without<Debris>{})
        .Each([&](ecs::Entity e, const RigPart& p, const physics::Pose& pose) {
            if (p.owner != preview.RigEntity() || e == preview.RigEntity() || p.node < 0 ||
                p.node >= bp.design.count) {
                return;
            }
            std::string label;
            const PartNode& node = bp.design.nodes[static_cast<u32>(p.node)];
            for (u32 k = 0; k < static_cast<u32>(ACTION_BUTTON_COUNT); ++k) {
                const std::string one = FormatKeySticker(k, node.bind[k]);
                label += label.empty() || one.empty() ? "" : " ";
                label += one;
            }
            if (label.empty()) {
                return;
            }
            const Vec2 at = view.ToScreen(GetPartMiddle(p.type, pose.position, pose.angle));
            const f32 w = MeasureTextWidth(label, 15.0f) + 10.0f;
            DrawCard(r, at, Vec2{w, 22.0f}, GetTilt(static_cast<u32>(p.node), 6.0f), theme.paper, theme,
                     2.0f);
            DrawUiText(r, Vec2{at.x, at.y - 9.0f}, 15.0f, theme.text, label, TextAlign::Center);
        });

    // Every socket: a circle to click (dashed when empty); the chosen one is highlighted with a
    // tick pointing the way a new part would go.
    const SlotList slots = ListSlots(bp.design);
    const f32 socketPx =
        std::clamp(view.Camera().pixelsPerUnit * SOCKET_PER_UNIT, SOCKET_MIN_PIXELS, SOCKET_PIXELS);
    const f32 ringR = socketPx * 0.36f;
    for (u32 i = 0; i < slots.count; ++i) {
        const Slot slot = slots.slots[i];
        const ecs::Entity body = FindNodeBody(pw, preview.RigEntity(), slot.parent);
        if (!pw.IsAlive(body)) {
            continue;
        }
        const SocketPose sp = GetSocketPose(pw, body, slot.socket);
        const Vec2 at = view.ToScreen(sp.position);
        const SDL_FRect zone{at.x - socketPx * 0.5f, at.y - socketPx * 0.5f, socketPx, socketPx};
        const bool isOccupied = FindChildAt(bp.design, slot.parent, slot.socket) != NO_NODE;
        const bool isChosen = bp.hasSelection != 0 && bp.cursor == i;
        const bool isPointedAt = zones.IsHovered(zone);
        if (isChosen) {
            FillDisc(r, at, ringR * 1.5f, WithAlpha(theme.cursor, 0.75f));
            const Vec2 dir{std::cos(sp.angle), -std::sin(sp.angle)};
            DrawLine(r, at + dir * (ringR * 1.5f), at + dir * (ringR * 3.2f), 3.0f, theme.cursor);
        }
        const Color ring = isPointedAt ? theme.button : (isChosen ? theme.text : theme.outline);
        DrawRing(r, at, isPointedAt || isChosen ? ringR * 1.2f : ringR, 2.5f, ring, !isOccupied);
        std::optional<MatchCommand> remove;
        if (isOccupied) {
            remove = MakeBenchCommand(BenchCommandType::Remove, static_cast<u8>(i));
        }
        zones.Add(zone, MakeBenchCommand(BenchCommandType::SelectSocket, static_cast<u8>(i)), remove);
    }
}

// The chosen socket's index card, pinned to the mat.
void DrawIndexCard(SDL_Renderer* r, SDL_FRect mat, const BenchPlayer& bp, const Theme& theme,
                   ClickZones& zones) {
    const SDL_FRect card{mat.x + mat.w - CARD_WIDTH - 10.0f, mat.y + TITLE_HEIGHT + 4.0f, CARD_WIDTH,
                         CARD_HEIGHT};
    const f32 angle = GetTilt(7u, 1.2f);
    DrawCard(r, GetRectCenter(card), Vec2{card.w, card.h}, angle, theme.paper, theme, 4.0f);
    DrawPin(r, Vec2{card.x + card.w * 0.5f, card.y + 10.0f}, theme);
    const f32 x = card.x + 16.0f;
    const f32 wrapW = card.w - 32.0f;
    const SlotList slots = ListSlots(bp.design);
    if (bp.hasSelection == 0 || bp.cursor >= slots.count) {
        DrawUiText(r, Vec2{x, card.y + 30.0f}, TITLE_PX, theme.text, "還沒選位置");
        DrawUiText(r, Vec2{x, card.y + 66.0f}, BODY_PX, theme.textSoft,
                   WrapText("點左邊機體上的圓圈，選一個地方裝零件。", BODY_PX, wrapW));
        return;
    }
    const Slot slot = slots.slots[bp.cursor];
    const i32 child = FindChildAt(bp.design, slot.parent, slot.socket);
    if (child == NO_NODE) {
        DrawUiText(r, Vec2{x, card.y + 30.0f}, TITLE_PX, theme.text, "空的位置");
        DrawUiText(r, Vec2{x, card.y + 66.0f}, BODY_PX, theme.textSoft,
                   WrapText("點下面的零件，就會貼到這裡。", BODY_PX, wrapW));
        return;
    }
    const PartNode& node = bp.design.nodes[static_cast<u32>(child)];
    DrawUiText(r, Vec2{x, card.y + 30.0f}, TITLE_PX + 4.0f, theme.text, GetPartName(node.type));
    DrawUiText(r, Vec2{x, card.y + 66.0f}, BODY_PX - 1.0f, theme.textSoft,
               WrapText(GetPartBlurb(node.type), BODY_PX - 1.0f, wrapW));
    if (IsActuated(node.type)) {
        DrawUiText(r, Vec2{x, card.y + 134.0f}, BODY_PX - 1.0f, theme.text, "按鍵（點一下：開、反向、關）");
        for (u32 k = 0; k < static_cast<u32>(ACTION_BUTTON_COUNT); ++k) {
            const SDL_FRect key{x + static_cast<f32>(k) * (KEY_BUTTON + 8.0f), card.y + 160.0f, KEY_BUTTON,
                                KEY_BUTTON};
            const i8 b = node.bind[k];
            const std::string label = b != 0 ? FormatKeySticker(k, b) : std::string(GetKeyName(k));
            DrawButton(r, zones, key, label, 17.0f, theme, b < 0 ? theme.hazard : theme.button, b != 0,
                       MakeBenchCommand(BenchCommandType::CycleKey, static_cast<u8>(k)));
        }
    } else {
        DrawUiText(r, Vec2{x, card.y + 140.0f}, BODY_PX, theme.text, "不用按鍵，裝上就有用");
    }
    DrawButton(r, zones, SDL_FRect{x, card.y + card.h - 64.0f, card.w - 32.0f, 44.0f}, "拆掉（Delete）",
               19.0f, theme, theme.hazard, false, MakeBenchCommand(BenchCommandType::Remove, bp.cursor));
}

// The test track: the sandbox, the keys for this design and 重來.
void DrawTrackPanel(SDL_Renderer* r, ArenaView& drive, SDL_FRect panel, const BenchPlayer& bp, f32 alpha,
                    const Theme& theme, ClickZones& zones) {
    DrawCard(r, GetRectCenter(panel), Vec2{panel.w, panel.h}, 0.0f, theme.terrain, theme, 4.0f);
    const SDL_FRect pane{panel.x + 8.0f, panel.y + TITLE_HEIGHT, panel.w - 16.0f,
                         panel.h - TITLE_HEIGHT - LEGEND_HEIGHT - 8.0f};
    drive.SetPane(pane, DRIVE_PIXELS_PER_UNIT);
    drive.Render(alpha, theme);
    DrawTapeTitle(r, Vec2{panel.x + 18.0f, panel.y + 6.0f}, "試走道（用鍵盤開）", theme);
    DrawButton(r, zones, SDL_FRect{panel.x + panel.w - 128.0f, panel.y + 4.0f, 116.0f, 32.0f}, "重置試走",
               18.0f, theme, theme.button, false, MakeBenchCommand(BenchCommandType::Reset));
    const SDL_FRect legend{pane.x, pane.y + pane.h + 4.0f, pane.w, LEGEND_HEIGHT - 4.0f};
    DrawCard(r, GetRectCenter(legend), Vec2{legend.w, legend.h}, 0.0f, theme.paper, theme, 0.0f);
    DrawUiText(r, Vec2{legend.x + 10.0f, legend.y + 6.0f}, 17.0f, theme.text,
               WrapText(FormatDriveLegend(bp.design), 17.0f, legend.w - 20.0f));
}

// The part tray returns the hovered card's description and edit feedback for the hint line.
std::string DrawTray(SDL_Renderer* r, SDL_FRect tray, const BenchPlayer& bp, const Tuning& tuning, Color mine,
                     const Theme& theme, ClickZones& zones) {
    DrawCard(r, GetRectCenter(tray), Vec2{tray.w, tray.h}, 0.0f, theme.terrain, theme, 4.0f);
    // Two tabs: the common parts first, the rest a click away.
    constexpr u32 COMMON_COUNT = static_cast<u32>(COMMON_PARTS.size());
    const bool isMoreTab = bp.trayPage != 0;
    DrawButton(r, zones, SDL_FRect{tray.x + 14.0f, tray.y - 8.0f, 150.0f, 34.0f}, "常用零件", 18.0f, theme,
               theme.button, !isMoreTab, MakeBenchCommand(BenchCommandType::ShowTray, 0));
    char moreLabel[32];
    std::snprintf(moreLabel, sizeof moreLabel, "更多零件（%u）", PART_TYPE_COUNT - COMMON_COUNT);
    DrawButton(r, zones, SDL_FRect{tray.x + 172.0f, tray.y - 8.0f, 150.0f, 34.0f}, moreLabel, 18.0f, theme,
               theme.button, isMoreTab, MakeBenchCommand(BenchCommandType::ShowTray, 1));
    std::array<PartType, PART_TYPE_COUNT> shown{};
    u32 shownCount = 0;
    for (u32 i = 0; i < PART_TYPE_COUNT; ++i) {
        const PartType type =
            isMoreTab ? static_cast<PartType>(i) : (i < COMMON_COUNT ? COMMON_PARTS[i] : PartType::Count);
        if (type != PartType::Count && IsCommonPart(type) != isMoreTab) {
            shown[shownCount++] = type;
        }
    }
    const u32 columns = std::max(COMMON_COUNT, shownCount); // the more page may hold more cards
    const f32 w = (tray.w - 24.0f - PART_GAP * static_cast<f32>(columns - 1)) / static_cast<f32>(columns);
    const f32 spent =
        ComputeTotalCost(bp.design, tuning) - ComputeCouponDiscount(bp.design, tuning, bp.coupon);
    const SlotList slots = ListSlots(bp.design);
    const bool isSelected = bp.hasSelection != 0 && bp.cursor < slots.count;
    PartType here = PartType::Count; // the part in the chosen socket, marked in the tray
    if (isSelected) {
        const Slot slot = slots.slots[bp.cursor];
        if (const i32 child = FindChildAt(bp.design, slot.parent, slot.socket); child != NO_NODE) {
            here = bp.design.nodes[static_cast<u32>(child)].type;
        }
    }
    const Vec2 instruction{tray.x + 340.0f, tray.y + 2.0f};
    if (here != PartType::Count) {
        DrawUiText(r, instruction, BODY_PX, theme.text, std::string("選零件替換：") + GetPartName(here));
    } else {
        DrawUiText(r, instruction, BODY_PX, theme.text,
                   isSelected ? "選零件裝到空插槽" : "先點設計圖上的圓圈選插槽");
    }
    std::string tooltip;
    for (u32 n = 0; n < shownCount; ++n) {
        const PartType type = shown[n];
        const u32 i = static_cast<u32>(type);
        const SDL_FRect card{tray.x + 12.0f + static_cast<f32>(n) * (w + PART_GAP), tray.y + 34.0f, w,
                             tray.h - 44.0f};
        const f32 cost = GetPartStats(tuning, type).cost;
        // Ask the bench to price the same edit on a copy, including any replaced parts and coupon.
        BenchPlayer proposed = bp;
        proposed.message = BenchMessage::None;
        if (isSelected) {
            ApplyBenchCommand(proposed, BenchCommand{BenchCommandType::ChoosePart, static_cast<u8>(i)},
                              tuning);
        }
        const bool isAvailable =
            proposed.message != BenchMessage::OverBudget && proposed.message != BenchMessage::Full;
        const bool isPointedAt = zones.IsHovered(card);
        const f32 rise = isPointedAt ? 3.0f : 0.0f;
        const Vec2 c = GetRectCenter(card) - Vec2{0.0f, rise};
        const f32 angle = GetTilt(i * 13u, 2.0f);
        DrawCard(r, c, Vec2{card.w, card.h}, angle, here == type ? theme.cursor : theme.paper, theme,
                 2.0f + rise);
        DrawPartIcon(r, type, SDL_FRect{card.x + 8.0f, card.y + 8.0f - rise, card.w - 16.0f, card.h - 46.0f},
                     isAvailable ? mine : theme.debris, theme);
        DrawUiText(r, Vec2{c.x, card.y + card.h - 34.0f - rise}, 17.0f,
                   isAvailable ? theme.text : theme.textSoft, GetPartName(type), TextAlign::Center, angle);
        const Vec2 price{card.x + card.w - 10.0f, card.y + 10.0f - rise};
        FillDisc(r, price, 11.0f, isAvailable ? theme.sticky : theme.hazard);
        char line[8];
        std::snprintf(line, sizeof line, "%.0f", static_cast<double>(cost));
        DrawUiText(r, Vec2{price.x, price.y - 8.0f}, 15.0f, theme.text, line, TextAlign::Center);
        zones.Add(card, MakeBenchCommand(BenchCommandType::ChoosePart, static_cast<u8>(i)));
        if (isPointedAt) {
            tooltip = std::string(GetPartName(type)) + "：" + GetPartBlurb(type);
            if (!isAvailable) {
                tooltip += "　";
                tooltip += GetBenchMessageText(proposed.message);
            } else if (isSelected && here != type) {
                const f32 nextCost = ComputeTotalCost(proposed.design, tuning) -
                                     ComputeCouponDiscount(proposed.design, tuning, proposed.coupon);
                const f32 change = nextCost - spent;
                char effect[64];
                if (std::fabs(change) < 1e-4f) {
                    tooltip += "　預算不變";
                } else {
                    std::snprintf(effect, sizeof effect, change > 0.0f ? "　多花 %g 預算" : "　省下 %g 預算",
                                  static_cast<double>(std::fabs(change)));
                    tooltip += effect;
                }
            }
        }
    }
    return tooltip;
}

// The sticky note with the budget, and the ready button.
void DrawBudget(SDL_Renderer* r, SDL_FRect side, const BenchPlayer& bp, const Tuning& tuning,
                const BenchHeader& header, const Theme& theme, ClickZones& zones) {
    const f32 cost =
        ComputeTotalCost(bp.design, tuning) - ComputeCouponDiscount(bp.design, tuning, bp.coupon);
    const SDL_FRect note{side.x, side.y, side.w, header.hasMatch ? 92.0f : side.h};
    const f32 angle = GetTilt(3u, 2.0f);
    DrawCard(r, GetRectCenter(note), Vec2{note.w, note.h}, angle, theme.sticky, theme, 3.0f);
    // What is left to spend comes first: that is what decides the next part.
    char line[96];
    const f32 left = bp.budget - cost;
    if (left < -1e-4f) {
        std::snprintf(line, sizeof line, "超出預算 %.0f", static_cast<double>(-left));
    } else {
        std::snprintf(line, sizeof line, "還可以花 %.0f", static_cast<double>(std::max(0.0f, left)));
    }
    DrawUiText(r, Vec2{note.x + 14.0f, note.y + 10.0f}, 24.0f, left < -1e-4f ? theme.hazard : theme.text,
               line, TextAlign::Left, angle);
    std::snprintf(line, sizeof line, "已用 %.0f / %.0f　零件 %u / %.0f", static_cast<double>(cost),
                  static_cast<double>(bp.budget), static_cast<unsigned>(bp.design.count),
                  static_cast<double>(tuning.maxParts));
    DrawUiText(r, Vec2{note.x + 14.0f, note.y + 42.0f}, 17.0f, theme.textSoft, line, TextAlign::Left, angle);
    if (bp.coupon.type < PartType::Count) {
        if (tuning.market.discount >= 1.0f) {
            std::snprintf(line, sizeof line, "市集優惠：送你一個%s", GetPartName(bp.coupon.type));
        } else {
            std::snprintf(line, sizeof line, "市集優惠：新的%s便宜 %.0f%%", GetPartName(bp.coupon.type),
                          static_cast<double>(tuning.market.discount * 100.0f));
        }
        DrawUiText(r, Vec2{note.x + 14.0f, note.y + 66.0f}, 15.0f, theme.text, line, TextAlign::Left, angle);
    }
    if (header.hasMatch) {
        DrawButton(r, zones, SDL_FRect{side.x, side.y + side.h - 50.0f, side.w, 50.0f}, "準備好了！（Enter）",
                   22.0f, theme, theme.button, true, MatchCommand{MatchCommandType::Ready});
    }
}

// The last edit's message, on a sticky note over the mat.
void DrawMessage(SDL_Renderer* r, SDL_FRect mat, const BenchPlayer& bp, const Theme& theme) {
    if (bp.messageSeconds <= 0.0f || bp.message == BenchMessage::None) {
        return;
    }
    const std::string_view msg = GetBenchMessageText(bp.message);
    const bool isBad = bp.message == BenchMessage::OverBudget || bp.message == BenchMessage::Full ||
                       bp.message == BenchMessage::PickSocketFirst;
    const f32 fade = std::min(1.0f, bp.messageSeconds / 0.3f);
    const Vec2 at{mat.x + (mat.w - CARD_WIDTH) * 0.5f, mat.y + TITLE_HEIGHT + 26.0f};
    const f32 w = MeasureTextWidth(msg, 22.0f) + 32.0f;
    DrawCard(r, at, Vec2{w, 42.0f}, GetTilt(static_cast<u32>(bp.message), 3.0f),
             WithAlpha(isBad ? theme.hazard : theme.sticky, fade), theme, 3.0f * fade);
    DrawUiText(r, Vec2{at.x, at.y - 13.0f}, 22.0f, WithAlpha(isBad ? theme.paper : theme.text, fade), msg,
               TextAlign::Center);
}

} // namespace

void BenchPane::Render(SDL_Renderer* r, BuildBench& b, u32 player, SDL_FRect screen, f32 alpha,
                       const Theme& theme, ClickZones& zones, const BenchHeader& header) {
    const ecs::Entity pe = b.GetPlayerEntity(player);
    const BenchPlayer* bp = b.world.Get<BenchPlayer>(pe);
    BenchSandbox* sandbox = b.world.Get<BenchSandbox>(pe);
    if (bp == nullptr || sandbox == nullptr) {
        return;
    }
    const Tuning& tuning = ecs::GetSingleton<BenchSettings>(b.world).tuning;
    Arena& arena = *sandbox->arena;
    const bool canRebind = boundSerial != arena.serial;
    boundSerial = arena.serial;
    if (drive == nullptr) {
        drive = std::make_unique<ArenaView>(r, arena, screen, DRIVE_PIXELS_PER_UNIT);
    } else if (canRebind) {
        drive->SetArena(arena);
    }
    drive->Follow(sandbox->rig, Vec2{0.0f, 1.0f});
    if (preview == nullptr || canRebind) {
        preview = std::make_unique<RigPreview>(r, tuning);
    }

    DrawKraft(r, screen, theme);
    DrawSteps(r, screen, GetBenchStep(*bp), header, theme);
    const SDL_FRect mat{screen.x + MARGIN, screen.y + TOP, MAT_WIDTH, PANEL_HEIGHT};
    const f32 trackX = mat.x + mat.w + MARGIN;
    const SDL_FRect track{trackX, screen.y + TOP, screen.x + screen.w - MARGIN - trackX, PANEL_HEIGHT};
    DrawTrackPanel(r, *drive, track, *bp, alpha, theme, zones);
    DrawMatPanel(r, *preview, mat, *bp, theme, zones);
    DrawIndexCard(r, mat, *bp, theme, zones);

    const SDL_FRect tray{screen.x + MARGIN, screen.y + TRAY_Y, screen.w - 2.0f * MARGIN - SIDE_WIDTH - 12.0f,
                         TRAY_HEIGHT};
    const SDL_FRect side{tray.x + tray.w + 12.0f, screen.y + TRAY_Y, SIDE_WIDTH, TRAY_HEIGHT};
    DrawBudget(r, side, *bp, tuning, header, theme, zones);
    const std::string hint =
        DrawTray(r, tray, *bp, tuning, theme.players[player % theme.players.size()], theme, zones);
    // The hint line: the hovered part's description, else how to remove parts. Below the tray,
    // so it never covers the test track's key legend.
    const Vec2 hintAt{screen.x + MARGIN + 4.0f, tray.y + tray.h + 14.0f};
    if (!hint.empty()) {
        DrawUiText(r, hintAt, 17.0f, theme.text, hint);
    } else {
        DrawUiText(r, hintAt, 17.0f, theme.textSoft,
                   "虛線圈是空插槽　實線圈有零件　右鍵或 Delete 可拆除　Ctrl+C 複製代碼　Ctrl+V 照代碼組裝");
    }
    if (header.secondsLeft > 0.0f) {
        char line[32];
        std::snprintf(line, sizeof line, "還剩 %d 秒", static_cast<int>(std::ceil(header.secondsLeft)));
        DrawUiText(r, Vec2{side.x + side.w, tray.y + tray.h + 14.0f}, 18.0f,
                   header.secondsLeft <= 10.0f ? theme.hazard : theme.text, line, TextAlign::Right);
    }
    DrawMessage(r, mat, *bp, theme);
}

} // namespace nuts_bolts::game
