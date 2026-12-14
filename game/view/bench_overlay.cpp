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

namespace prosthetic::game {

namespace {

constexpr f32 kMargin = 16.0f;
constexpr f32 kTop = 64.0f;     // the mat and the test track start below the step strip
constexpr f32 kPanelH = 424.0f; // height of the mat and the test track
constexpr f32 kMatW = 560.0f;   // the cutting mat's width
constexpr f32 kTitleH = 40.0f;  // a panel's title row
constexpr f32 kCardW = 224.0f;  // the chosen socket's index card
constexpr f32 kCardH = 300.0f;
constexpr f32 kTrayY = 500.0f; // the part tray's top, from the screen's top
constexpr f32 kTrayH = 150.0f;
constexpr f32 kSideW = 252.0f;      // the sticky note and ready button column
constexpr f32 kPartGap = 8.0f;      // between part cards
constexpr f32 kPreviewPpu = 128.0f; // the most the design may be zoomed in; it shrinks to fit
constexpr f32 kDrivePpu = 52.0f;
constexpr f32 kSocketPixels = 26.0f;    // side of a socket's click zone at full zoom...
constexpr f32 kSocketMinPixels = 16.0f; // ...never smaller than this when a big design zooms out
constexpr f32 kSocketPerUnit = 0.36f;   // zone side per pixel-per-metre: the core's 8 sockets stay apart
constexpr f32 kKeyButton = 40.0f;
constexpr f32 kLegendH = 58.0f; // the key legend under the test track
constexpr f32 kBodyPx = 17.0f;  // ordinary text
constexpr f32 kTitlePx = 22.0f; // panel titles

MatchCommand benchCommand(BenchCommandKind kind, u8 arg = 0) {
    return MatchCommand{MatchCommandKind::Bench, 0, BenchCommand{kind, arg}};
}

Vec2 centreOf(SDL_FRect r) {
    return Vec2{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
}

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

// A strip of tape with a title written on it, its left end at left.
void tapeTitle(SDL_Renderer* r, Vec2 left, std::string_view title, const Theme& theme) {
    const f32 w = textWidth(title, kTitlePx) + 28.0f;
    const f32 angle = tilt(static_cast<u32>(left.x), 1.5f);
    const Vec2 c{left.x + w * 0.5f, left.y};
    drawTape(r, c, Vec2{w, kTitlePx + 14.0f}, angle, theme);
    drawText(r, Vec2{c.x, c.y - kTitlePx * 0.62f}, kTitlePx, theme.text, title, TextAlign::Center, angle);
}

void drawSteps(SDL_Renderer* r, SDL_FRect screen, u32 step, const BenchHeader& header, const Theme& theme) {
    drawTape(r, Vec2{screen.x + screen.w * 0.5f, screen.y + 30.0f}, Vec2{screen.w - 24.0f, 46.0f}, 0.0f,
             theme);
    constexpr std::array<const char*, 3> kSteps{"點圓圈選位置", "點下面的零件貼上去", "用鍵盤在右邊試走"};
    f32 x = screen.x + 32.0f;
    const f32 y = screen.y + 30.0f;
    for (u32 i = 0; i < kSteps.size(); ++i) {
        const bool now = i + 1 == step;
        const f32 w = textWidth(kSteps[i], 19.0f) + 44.0f;
        if (now) {
            drawCard(r, Vec2{x + w * 0.5f - 6.0f, y}, Vec2{w + 8.0f, 36.0f}, tilt(i, 1.0f), theme.cursor,
                     theme, 2.0f);
        }
        fillDisc(r, Vec2{x + 8.0f, y}, 12.0f, now ? theme.text : theme.textSoft);
        char number[4];
        std::snprintf(number, sizeof number, "%u", i + 1);
        drawText(r, Vec2{x + 8.0f, y - 9.0f}, 15.0f, theme.paper, number, TextAlign::Center);
        drawText(r, Vec2{x + 26.0f, y - 12.0f}, 19.0f, now ? theme.text : theme.textSoft, kSteps[i]);
        x += w + 18.0f;
        if (i + 1 < kSteps.size()) {
            drawText(r, Vec2{x - 16.0f, y - 12.0f}, 19.0f, theme.textSoft, "→", TextAlign::Center);
        }
    }
    if (!header.title.empty()) {
        drawText(r, Vec2{screen.x + screen.w - 32.0f, y - 13.0f}, 22.0f, theme.text, header.title,
                 TextAlign::Right);
    }
}

} // namespace

void drawPartIcon(SDL_Renderer* r, PartType type, SDL_FRect box, Color fill, const Theme& theme) {
    const PartGeometry& g = partGeometry(type);
    Vec2 lo{1e9f, 1e9f};
    Vec2 hi{-1e9f, -1e9f};
    for (u32 i = 0; i < g.shapeCount; ++i) {
        const PartShape& s = g.shapes[i];
        const Vec2 half = s.circle ? Vec2{s.halfW, s.halfW} : Vec2{s.halfW, s.halfH};
        lo = Vec2{std::min(lo.x, s.center.x - half.x), std::min(lo.y, s.center.y - half.y)};
        hi = Vec2{std::max(hi.x, s.center.x + half.x), std::max(hi.y, s.center.y + half.y)};
    }
    if (lo.x >= hi.x || lo.y >= hi.y) {
        return;
    }
    // Scale each silhouette against its own card. Long parts use the limiting dimension;
    // compact heads get the same readable presence without changing their physics geometry.
    constexpr f32 kIconMargin = 8.0f;
    const f32 scale = std::min((box.w - 2.0f * kIconMargin) / (hi.x - lo.x),
                               (box.h - 2.0f * kIconMargin) / (hi.y - lo.y));
    const Vec2 mid = (lo + hi) * 0.5f;
    const Vec2 c = centreOf(box);
    const auto place = [&](Vec2 p) { return Vec2{c.x + (p.x - mid.x) * scale, c.y - (p.y - mid.y) * scale}; };
    for (const f32 grow : {3.0f, 0.0f}) { // the white edge first, then the sticker
        const Color color = grow > 0.0f ? theme.outline : fill;
        for (u32 i = 0; i < g.shapeCount; ++i) {
            const PartShape& s = g.shapes[i];
            if (s.circle) {
                const f32 radius = s.halfW * scale;
                const Vec2 center = place(s.center);
                const bool balloon = grow == 0.0f && type == PartType::Balloon;
                fillDisc(r, center, radius + grow, balloon ? mixColor(color, theme.paper, 0.24f) : color);
                if (balloon) {
                    drawBalloonMark(r, center, radius, 0.0f, theme);
                }
            } else {
                const Vec2 size{s.halfW * 2.0f * scale + grow * 2.0f, s.halfH * 2.0f * scale + grow * 2.0f};
                fillQuad(r, turnedRect(place(s.center), size, 0.0f), color);
            }
        }
    }
    drawPartMark(r, type, c, Vec2{(hi.x - lo.x) * scale, (hi.y - lo.y) * scale}, 0.0f, fill, false, theme);
}

namespace {

// The cutting mat: the design standing still, its sockets and its key stickers.
void drawMatPanel(SDL_Renderer* r, RigPreview& preview, SDL_FRect mat, const BenchPlayer& bp,
                  const Theme& theme, ClickZones& zones) {
    drawCard(r, centreOf(mat), Vec2{mat.w, mat.h}, 0.0f, theme.mat, theme, 4.0f);
    drawMat(r, mat, theme);
    tapeTitle(r, Vec2{mat.x + 18.0f, mat.y + 6.0f}, "設計圖（用滑鼠改）", theme);

    const SDL_FRect pane{mat.x + 8.0f, mat.y + kTitleH, mat.w - kCardW - 24.0f, mat.h - kTitleH - 8.0f};
    preview.show(bp.design, bp.player);
    preview.render(pane, kPreviewPpu, theme);
    ecs::World& pw = preview.world();
    ArenaView& view = preview.view();

    // Key stickers on every part with a key.
    pw.query<RigPart, physics::Pose>(ecs::Without<Debris>{})
        .each([&](ecs::Entity e, const RigPart& p, const physics::Pose& pose) {
            if (p.owner != preview.rig() || e == preview.rig() || p.node < 0 || p.node >= bp.design.count) {
                return;
            }
            std::string label;
            const PartNode& node = bp.design.nodes[static_cast<u32>(p.node)];
            for (u32 k = 0; k < static_cast<u32>(kActionButtonCount); ++k) {
                const std::string one = keySticker(k, node.bind[k]);
                label += label.empty() || one.empty() ? "" : " ";
                label += one;
            }
            if (label.empty()) {
                return;
            }
            const Vec2 at = view.toScreen(partMiddle(p.type, pose.position, pose.angle));
            const f32 w = textWidth(label, 15.0f) + 10.0f;
            drawCard(r, at, Vec2{w, 22.0f}, tilt(static_cast<u32>(p.node), 6.0f), theme.paper, theme, 2.0f);
            drawText(r, Vec2{at.x, at.y - 9.0f}, 15.0f, theme.text, label, TextAlign::Center);
        });

    // Every socket: a circle to click (dashed when empty); the chosen one is highlighted with a
    // tick pointing the way a new part would go.
    const SlotList slots = listSlots(bp.design);
    const f32 socketPx =
        std::clamp(view.camera().pixelsPerUnit * kSocketPerUnit, kSocketMinPixels, kSocketPixels);
    const f32 ringR = socketPx * 0.36f;
    for (u32 i = 0; i < slots.count; ++i) {
        const Slot slot = slots.slots[i];
        const ecs::Entity body = bodyOfNode(pw, preview.rig(), slot.parent);
        if (!pw.alive(body)) {
            continue;
        }
        const SocketPose sp = socketPose(pw, body, slot.socket);
        const Vec2 at = view.toScreen(sp.position);
        const SDL_FRect zone{at.x - socketPx * 0.5f, at.y - socketPx * 0.5f, socketPx, socketPx};
        const bool occupied = childAt(bp.design, slot.parent, slot.socket) != kNoNode;
        const bool chosen = bp.selected != 0 && bp.cursor == i;
        const bool hover = zones.hovered(zone);
        if (chosen) {
            fillDisc(r, at, ringR * 1.5f, withAlpha(theme.cursor, 0.75f));
            const Vec2 dir{std::cos(sp.angle), -std::sin(sp.angle)};
            drawLine(r, at + dir * (ringR * 1.5f), at + dir * (ringR * 3.2f), 3.0f, theme.cursor);
        }
        const Color ring = hover ? theme.button : (chosen ? theme.text : theme.outline);
        drawRing(r, at, hover || chosen ? ringR * 1.2f : ringR, 2.5f, ring, !occupied);
        std::optional<MatchCommand> remove;
        if (occupied) {
            remove = benchCommand(BenchCommandKind::Remove, static_cast<u8>(i));
        }
        zones.add(zone, benchCommand(BenchCommandKind::SelectSocket, static_cast<u8>(i)), remove);
    }
}

// The chosen socket's index card, pinned to the mat.
void drawIndexCard(SDL_Renderer* r, SDL_FRect mat, const BenchPlayer& bp, const Theme& theme,
                   ClickZones& zones) {
    const SDL_FRect card{mat.x + mat.w - kCardW - 10.0f, mat.y + kTitleH + 4.0f, kCardW, kCardH};
    const f32 angle = tilt(7u, 1.2f);
    drawCard(r, centreOf(card), Vec2{card.w, card.h}, angle, theme.paper, theme, 4.0f);
    drawPin(r, Vec2{card.x + card.w * 0.5f, card.y + 10.0f}, theme);
    const f32 x = card.x + 16.0f;
    const f32 wrapW = card.w - 32.0f;
    const SlotList slots = listSlots(bp.design);
    if (bp.selected == 0 || bp.cursor >= slots.count) {
        drawText(r, Vec2{x, card.y + 30.0f}, kTitlePx, theme.text, "還沒選位置");
        drawText(r, Vec2{x, card.y + 66.0f}, kBodyPx, theme.textSoft,
                 wrapText("點左邊機體上的圓圈，選一個地方裝零件。", kBodyPx, wrapW));
        return;
    }
    const Slot slot = slots.slots[bp.cursor];
    const i32 child = childAt(bp.design, slot.parent, slot.socket);
    if (child == kNoNode) {
        drawText(r, Vec2{x, card.y + 30.0f}, kTitlePx, theme.text, "空的位置");
        drawText(r, Vec2{x, card.y + 66.0f}, kBodyPx, theme.textSoft,
                 wrapText("點下面的零件，就會貼到這裡。", kBodyPx, wrapW));
        return;
    }
    const PartNode& node = bp.design.nodes[static_cast<u32>(child)];
    drawText(r, Vec2{x, card.y + 30.0f}, kTitlePx + 4.0f, theme.text, partName(node.type));
    drawText(r, Vec2{x, card.y + 66.0f}, kBodyPx - 1.0f, theme.textSoft,
             wrapText(partBlurb(node.type), kBodyPx - 1.0f, wrapW));
    if (isActuated(node.type)) {
        drawText(r, Vec2{x, card.y + 134.0f}, kBodyPx - 1.0f, theme.text, "按鍵（點一下：開、反向、關）");
        for (u32 k = 0; k < static_cast<u32>(kActionButtonCount); ++k) {
            const SDL_FRect key{x + static_cast<f32>(k) * (kKeyButton + 8.0f), card.y + 160.0f, kKeyButton,
                                kKeyButton};
            const i8 b = node.bind[k];
            const std::string label = b != 0 ? keySticker(k, b) : std::string(keyName(k));
            drawButton(r, zones, key, label, 17.0f, theme, b < 0 ? theme.hazard : theme.button, b != 0,
                       benchCommand(BenchCommandKind::CycleKey, static_cast<u8>(k)));
        }
    } else {
        drawText(r, Vec2{x, card.y + 140.0f}, kBodyPx, theme.text, "不用按鍵，裝上就有用");
    }
    drawButton(r, zones, SDL_FRect{x, card.y + card.h - 64.0f, card.w - 32.0f, 44.0f}, "拆掉（Delete）",
               19.0f, theme, theme.hazard, false, benchCommand(BenchCommandKind::Remove, bp.cursor));
}

// The test track: the sandbox, the keys for this design and 重來.
void drawTrackPanel(SDL_Renderer* r, ArenaView& drive, SDL_FRect panel, const BenchPlayer& bp, f32 alpha,
                    const Theme& theme, ClickZones& zones) {
    drawCard(r, centreOf(panel), Vec2{panel.w, panel.h}, 0.0f, theme.terrain, theme, 4.0f);
    const SDL_FRect pane{panel.x + 8.0f, panel.y + kTitleH, panel.w - 16.0f,
                         panel.h - kTitleH - kLegendH - 8.0f};
    drive.setPane(pane, kDrivePpu);
    drive.render(alpha, theme);
    tapeTitle(r, Vec2{panel.x + 18.0f, panel.y + 6.0f}, "試走道（用鍵盤開）", theme);
    drawButton(r, zones, SDL_FRect{panel.x + panel.w - 128.0f, panel.y + 4.0f, 116.0f, 32.0f}, "重置試走",
               18.0f, theme, theme.button, false, benchCommand(BenchCommandKind::Reset));
    const SDL_FRect legend{pane.x, pane.y + pane.h + 4.0f, pane.w, kLegendH - 4.0f};
    drawCard(r, centreOf(legend), Vec2{legend.w, legend.h}, 0.0f, theme.paper, theme, 0.0f);
    drawText(r, Vec2{legend.x + 10.0f, legend.y + 6.0f}, 17.0f, theme.text,
             wrapText(driveLegend(bp.design), 17.0f, legend.w - 20.0f));
}

// The part tray returns the hovered card's description and edit feedback for the hint line.
std::string drawTray(SDL_Renderer* r, SDL_FRect tray, const BenchPlayer& bp, const Tuning& tuning, Color mine,
                     const Theme& theme, ClickZones& zones) {
    drawCard(r, centreOf(tray), Vec2{tray.w, tray.h}, 0.0f, theme.terrain, theme, 4.0f);
    // Two tabs: the common parts first, the rest a click away.
    constexpr u32 kCommonCount = static_cast<u32>(kCommonParts.size());
    const bool more = bp.trayPage != 0;
    drawButton(r, zones, SDL_FRect{tray.x + 14.0f, tray.y - 8.0f, 150.0f, 34.0f}, "常用零件", 18.0f, theme,
               theme.button, !more, benchCommand(BenchCommandKind::ShowTray, 0));
    char moreLabel[32];
    std::snprintf(moreLabel, sizeof moreLabel, "更多零件（%u）", kPartTypeCount - kCommonCount);
    drawButton(r, zones, SDL_FRect{tray.x + 172.0f, tray.y - 8.0f, 150.0f, 34.0f}, moreLabel, 18.0f, theme,
               theme.button, more, benchCommand(BenchCommandKind::ShowTray, 1));
    std::array<PartType, kPartTypeCount> shown{};
    u32 shownCount = 0;
    for (u32 i = 0; i < kPartTypeCount; ++i) {
        const PartType type =
            more ? static_cast<PartType>(i) : (i < kCommonCount ? kCommonParts[i] : PartType::Count);
        if (type != PartType::Count && isCommonPart(type) != more) {
            shown[shownCount++] = type;
        }
    }
    const u32 columns = std::max(kCommonCount, shownCount); // the more page may hold more cards
    const f32 w = (tray.w - 24.0f - kPartGap * static_cast<f32>(columns - 1)) / static_cast<f32>(columns);
    const f32 spent = totalCost(bp.design, tuning) - couponDiscount(bp.design, tuning, bp.coupon);
    const SlotList slots = listSlots(bp.design);
    const bool selected = bp.selected != 0 && bp.cursor < slots.count;
    PartType here = PartType::Count; // the part in the chosen socket, marked in the tray
    if (selected) {
        const Slot slot = slots.slots[bp.cursor];
        if (const i32 child = childAt(bp.design, slot.parent, slot.socket); child != kNoNode) {
            here = bp.design.nodes[static_cast<u32>(child)].type;
        }
    }
    const Vec2 instruction{tray.x + 340.0f, tray.y + 2.0f};
    if (here != PartType::Count) {
        drawText(r, instruction, kBodyPx, theme.text, std::string("選零件替換：") + partName(here));
    } else {
        drawText(r, instruction, kBodyPx, theme.text,
                 selected ? "選零件裝到空插槽" : "先點設計圖上的圓圈選插槽");
    }
    std::string tooltip;
    for (u32 n = 0; n < shownCount; ++n) {
        const PartType type = shown[n];
        const u32 i = static_cast<u32>(type);
        const SDL_FRect card{tray.x + 12.0f + static_cast<f32>(n) * (w + kPartGap), tray.y + 34.0f, w,
                             tray.h - 44.0f};
        const f32 cost = partStats(tuning, type).cost;
        // Ask the bench to price the same edit on a copy, including any replaced parts and coupon.
        BenchPlayer proposed = bp;
        proposed.message = BenchMessage::None;
        if (selected) {
            applyBenchCommand(proposed, BenchCommand{BenchCommandKind::ChoosePart, static_cast<u8>(i)},
                              tuning);
        }
        const bool available =
            proposed.message != BenchMessage::OverBudget && proposed.message != BenchMessage::Full;
        const bool hover = zones.hovered(card);
        const f32 rise = hover ? 3.0f : 0.0f;
        const Vec2 c = centreOf(card) - Vec2{0.0f, rise};
        const f32 angle = tilt(i * 13u, 2.0f);
        drawCard(r, c, Vec2{card.w, card.h}, angle, here == type ? theme.cursor : theme.paper, theme,
                 2.0f + rise);
        drawPartIcon(r, type, SDL_FRect{card.x + 8.0f, card.y + 8.0f - rise, card.w - 16.0f, card.h - 46.0f},
                     available ? mine : theme.debris, theme);
        drawText(r, Vec2{c.x, card.y + card.h - 34.0f - rise}, 17.0f, available ? theme.text : theme.textSoft,
                 partName(type), TextAlign::Center, angle);
        const Vec2 price{card.x + card.w - 10.0f, card.y + 10.0f - rise};
        fillDisc(r, price, 11.0f, available ? theme.sticky : theme.hazard);
        char line[8];
        std::snprintf(line, sizeof line, "%.0f", static_cast<double>(cost));
        drawText(r, Vec2{price.x, price.y - 8.0f}, 15.0f, theme.text, line, TextAlign::Center);
        zones.add(card, benchCommand(BenchCommandKind::ChoosePart, static_cast<u8>(i)));
        if (hover) {
            tooltip = std::string(partName(type)) + "：" + partBlurb(type);
            if (!available) {
                tooltip += "　";
                tooltip += benchMessage(proposed.message);
            } else if (selected && here != type) {
                const f32 nextCost = totalCost(proposed.design, tuning) -
                                     couponDiscount(proposed.design, tuning, proposed.coupon);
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
void drawBudget(SDL_Renderer* r, SDL_FRect side, const BenchPlayer& bp, const Tuning& tuning,
                const BenchHeader& header, const Theme& theme, ClickZones& zones) {
    const f32 cost = totalCost(bp.design, tuning) - couponDiscount(bp.design, tuning, bp.coupon);
    const SDL_FRect note{side.x, side.y, side.w, header.match ? 92.0f : side.h};
    const f32 angle = tilt(3u, 2.0f);
    drawCard(r, centreOf(note), Vec2{note.w, note.h}, angle, theme.sticky, theme, 3.0f);
    // What is left to spend comes first: that is what decides the next part.
    char line[96];
    const f32 left = bp.budget - cost;
    if (left < -1e-4f) {
        std::snprintf(line, sizeof line, "超出預算 %.0f", static_cast<double>(-left));
    } else {
        std::snprintf(line, sizeof line, "還可以花 %.0f", static_cast<double>(std::max(0.0f, left)));
    }
    drawText(r, Vec2{note.x + 14.0f, note.y + 10.0f}, 24.0f, left < -1e-4f ? theme.hazard : theme.text, line,
             TextAlign::Left, angle);
    std::snprintf(line, sizeof line, "已用 %.0f / %.0f　零件 %u / %.0f", static_cast<double>(cost),
                  static_cast<double>(bp.budget), static_cast<unsigned>(bp.design.count),
                  static_cast<double>(tuning.maxParts));
    drawText(r, Vec2{note.x + 14.0f, note.y + 42.0f}, 17.0f, theme.textSoft, line, TextAlign::Left, angle);
    if (bp.coupon.type < PartType::Count) {
        if (tuning.market.discount >= 1.0f) {
            std::snprintf(line, sizeof line, "市集優惠：送你一個%s", partName(bp.coupon.type));
        } else {
            std::snprintf(line, sizeof line, "市集優惠：新的%s便宜 %.0f%%", partName(bp.coupon.type),
                          static_cast<double>(tuning.market.discount * 100.0f));
        }
        drawText(r, Vec2{note.x + 14.0f, note.y + 66.0f}, 15.0f, theme.text, line, TextAlign::Left, angle);
    }
    if (header.match) {
        drawButton(r, zones, SDL_FRect{side.x, side.y + side.h - 50.0f, side.w, 50.0f}, "準備好了！（Enter）",
                   22.0f, theme, theme.button, true, MatchCommand{MatchCommandKind::Ready});
    }
}

// The last edit's message, on a sticky note over the mat.
void drawMessage(SDL_Renderer* r, SDL_FRect mat, const BenchPlayer& bp, const Theme& theme) {
    if (bp.messageTime <= 0.0f || bp.message == BenchMessage::None) {
        return;
    }
    const std::string_view msg = benchMessage(bp.message);
    const bool bad = bp.message == BenchMessage::OverBudget || bp.message == BenchMessage::Full ||
                     bp.message == BenchMessage::PickSocketFirst;
    const f32 fade = std::min(1.0f, bp.messageTime / 0.3f);
    const Vec2 at{mat.x + (mat.w - kCardW) * 0.5f, mat.y + kTitleH + 26.0f};
    const f32 w = textWidth(msg, 22.0f) + 32.0f;
    drawCard(r, at, Vec2{w, 42.0f}, tilt(static_cast<u32>(bp.message), 3.0f),
             withAlpha(bad ? theme.hazard : theme.sticky, fade), theme, 3.0f * fade);
    drawText(r, Vec2{at.x, at.y - 13.0f}, 22.0f, withAlpha(bad ? theme.paper : theme.text, fade), msg,
             TextAlign::Center);
}

} // namespace

void BenchPane::render(SDL_Renderer* r, BuildBench& b, u32 player, SDL_FRect screen, f32 alpha,
                       const Theme& theme, ClickZones& zones, const BenchHeader& header) {
    const ecs::Entity pe = b.playerEntity(player);
    const BenchPlayer* bp = b.world.get<BenchPlayer>(pe);
    BenchSandbox* sandbox = b.world.get<BenchSandbox>(pe);
    if (bp == nullptr || sandbox == nullptr) {
        return;
    }
    const Tuning& tuning = ecs::singleton<BenchSettings>(b.world).tuning;
    Arena& arena = *sandbox->arena;
    const bool rebind = boundSerial != arena.serial;
    boundSerial = arena.serial;
    if (drive == nullptr) {
        drive = std::make_unique<ArenaView>(r, arena, screen, kDrivePpu);
    } else if (rebind) {
        drive->setArena(arena);
    }
    drive->follow(sandbox->rig, Vec2{0.0f, 1.0f});
    if (preview == nullptr || rebind) {
        preview = std::make_unique<RigPreview>(r, tuning);
    }

    drawKraft(r, screen, theme);
    drawSteps(r, screen, benchStep(*bp), header, theme);
    const SDL_FRect mat{screen.x + kMargin, screen.y + kTop, kMatW, kPanelH};
    const f32 trackX = mat.x + mat.w + kMargin;
    const SDL_FRect track{trackX, screen.y + kTop, screen.x + screen.w - kMargin - trackX, kPanelH};
    drawTrackPanel(r, *drive, track, *bp, alpha, theme, zones);
    drawMatPanel(r, *preview, mat, *bp, theme, zones);
    drawIndexCard(r, mat, *bp, theme, zones);

    const SDL_FRect tray{screen.x + kMargin, screen.y + kTrayY, screen.w - 2.0f * kMargin - kSideW - 12.0f,
                         kTrayH};
    const SDL_FRect side{tray.x + tray.w + 12.0f, screen.y + kTrayY, kSideW, kTrayH};
    drawBudget(r, side, *bp, tuning, header, theme, zones);
    const std::string hint =
        drawTray(r, tray, *bp, tuning, theme.players[player % theme.players.size()], theme, zones);
    // The hint line: the hovered part's description, else how to remove parts. Below the tray,
    // so it never covers the test track's key legend.
    const Vec2 hintAt{screen.x + kMargin + 4.0f, tray.y + tray.h + 14.0f};
    if (!hint.empty()) {
        drawText(r, hintAt, 17.0f, theme.text, hint);
    } else {
        drawText(r, hintAt, 17.0f, theme.textSoft,
                 "虛線圈是空插槽　實線圈有零件　右鍵或 Delete 可拆除　Ctrl+C 複製代碼　Ctrl+V 照代碼組裝");
    }
    if (header.secondsLeft > 0.0f) {
        char line[32];
        std::snprintf(line, sizeof line, "還剩 %d 秒", static_cast<int>(std::ceil(header.secondsLeft)));
        drawText(r, Vec2{side.x + side.w, tray.y + tray.h + 14.0f}, 18.0f,
                 header.secondsLeft <= 10.0f ? theme.hazard : theme.text, line, TextAlign::Right);
    }
    drawMessage(r, mat, *bp, theme);
}

} // namespace prosthetic::game
