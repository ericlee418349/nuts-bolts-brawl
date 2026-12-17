#include "view/brief_view.hpp"

#include <cstdio>
#include <string>

#include "ecs/singleton.hpp"
#include "view/craft.hpp"
#include "view/draw2d.hpp"
#include "view/labels.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kContestCardWidth = 420.0f; // the contest card
constexpr f32 kContestCardHeight = 520.0f;
constexpr f32 kOptionTop = 112.0f; // the option cards, from the screen's top
constexpr f32 kOptionHeight = 430.0f;
constexpr f32 kOptionGap = 20.0f;
constexpr f32 kPreviewHeight = 190.0f; // the rig drawing on each option card
constexpr f32 kPreviewPixelsPerUnit = 40.0f;
constexpr f32 kStartWidth = 340.0f;
constexpr f32 kStartHeight = 60.0f;

Vec2 getRectCenter(SDL_FRect r) {
    return Vec2{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
}

void drawContestSketch(SDL_Renderer* r, Vec2 c, f32 angle, ContestType contest, const Theme& theme) {
    const auto at = [&](Vec2 p) { return getCardPoint(c, angle, p); };
    const auto box = [&](Vec2 p, Vec2 size, Color color) {
        fillQuad(r, makeTurnedRect(at(p), size, angle), color);
    };
    const auto line = [&](Vec2 a, Vec2 b, f32 width, Color color) {
        drawLine(r, at(a), at(b), width, color);
    };
    const auto dot = [&](Vec2 p, f32 radius, Color color) { fillDisc(r, at(p), radius, color); };
    const Color grid = mixColor(theme.paper, theme.paperLine, 0.60f);
    box(Vec2{}, Vec2{336.0f, 116.0f}, mixColor(theme.paper, theme.paperLine, 0.23f));
    for (f32 x = -144.0f; x <= 144.0f; x += 24.0f) {
        line(Vec2{x, -57.0f}, Vec2{x, 57.0f}, 1.0f, grid);
    }
    for (f32 y = -36.0f; y <= 36.0f; y += 24.0f) {
        line(Vec2{-167.0f, y}, Vec2{167.0f, y}, 1.0f, grid);
    }

    switch (contest) {
    case ContestType::Bridge:
        box(Vec2{-110.0f, 34.0f}, Vec2{76.0f, 12.0f}, theme.terrainDark);
        box(Vec2{-9.0f, 34.0f}, Vec2{88.0f, 12.0f}, theme.terrainDark);
        box(Vec2{104.0f, 22.0f}, Vec2{88.0f, 12.0f}, theme.terrainDark);
        line(Vec2{-8.0f, -38.0f}, Vec2{15.0f, 2.0f}, 4.0f, theme.textSoft);
        dot(Vec2{-8.0f, -38.0f}, 5.0f, theme.textSoft);
        dot(Vec2{15.0f, 2.0f}, 11.0f, theme.hazard);
        line(Vec2{126.0f, 17.0f}, Vec2{126.0f, -24.0f}, 3.0f, theme.textSoft);
        fillConvex(r, std::array{at(Vec2{127.0f, -25.0f}), at(Vec2{149.0f, -17.0f}), at(Vec2{127.0f, -8.0f})},
                   theme.button);
        break;
    case ContestType::Ring:
        box(Vec2{0.0f, 31.0f}, Vec2{160.0f, 15.0f}, theme.terrainDark);
        line(Vec2{-86.0f, 31.0f}, Vec2{-139.0f, 31.0f}, 2.0f, theme.terrain);
        line(Vec2{86.0f, 31.0f}, Vec2{139.0f, 31.0f}, 2.0f, theme.terrain);
        line(Vec2{-49.0f, -32.0f}, Vec2{49.0f, 20.0f}, 8.0f, theme.hazard);
        line(Vec2{-37.0f, 16.0f}, Vec2{36.0f, -29.0f}, 8.0f, theme.hazard);
        dot(Vec2{0.0f, -6.0f}, 9.0f, theme.textSoft);
        break;
    case ContestType::Heist:
        box(Vec2{0.0f, 36.0f}, Vec2{284.0f, 11.0f}, theme.terrainDark);
        for (const f32 side : {-1.0f, 1.0f}) {
            const Color goal = theme.players[side < 0.0f ? 0 : 1];
            line(Vec2{side * 137.0f, 30.0f}, Vec2{side * 137.0f, -15.0f}, 5.0f, goal);
            line(Vec2{side * 137.0f, -15.0f}, Vec2{side * 96.0f, -15.0f}, 5.0f, goal);
        }
        dot(Vec2{0.0f, -5.0f}, 24.0f, theme.outline);
        dot(Vec2{0.0f, -5.0f}, 21.0f, theme.cursor);
        drawCrownMark(r, at(Vec2{0.0f, -5.0f}), 21.0f, angle, theme);
        break;
    case ContestType::Sumo:
        box(Vec2{0.0f, 32.0f}, Vec2{205.0f, 15.0f}, theme.terrainDark);
        line(Vec2{-86.0f, 23.0f}, Vec2{-86.0f, -26.0f}, 3.0f, theme.hazard);
        line(Vec2{86.0f, 23.0f}, Vec2{86.0f, -26.0f}, 3.0f, theme.hazard);
        dot(Vec2{-16.0f, 5.0f}, 17.0f, theme.players[0]);
        dot(Vec2{19.0f, 5.0f}, 17.0f, theme.players[1]);
        for (const f32 side : {-1.0f, 1.0f}) {
            const Vec2 tip{side * 72.0f, 5.0f};
            line(Vec2{side * 47.0f, 5.0f}, tip, 3.0f, theme.textSoft);
            line(Vec2{side * 63.0f, -3.0f}, tip, 3.0f, theme.textSoft);
            line(Vec2{side * 63.0f, 13.0f}, tip, 3.0f, theme.textSoft);
        }
        break;
    case ContestType::Hill:
        // Three slopes, each steeper, a boulder rolling down and the flag on top.
        line(Vec2{-150.0f, 40.0f}, Vec2{-95.0f, 40.0f}, 6.0f, theme.terrainDark);
        line(Vec2{-95.0f, 40.0f}, Vec2{-40.0f, 25.0f}, 6.0f, theme.terrainDark);
        line(Vec2{-40.0f, 25.0f}, Vec2{-20.0f, 25.0f}, 6.0f, theme.terrainDark);
        line(Vec2{-20.0f, 25.0f}, Vec2{35.0f, 2.0f}, 6.0f, theme.terrainDark);
        line(Vec2{35.0f, 2.0f}, Vec2{55.0f, 2.0f}, 6.0f, theme.terrainDark);
        line(Vec2{55.0f, 2.0f}, Vec2{105.0f, -27.0f}, 6.0f, theme.terrainDark);
        line(Vec2{105.0f, -27.0f}, Vec2{150.0f, -27.0f}, 6.0f, theme.terrainDark);
        dot(Vec2{70.0f, -18.0f}, 11.0f, theme.textSoft);
        line(Vec2{52.0f, -14.0f}, Vec2{38.0f, -6.0f}, 3.0f, theme.textSoft);
        line(Vec2{128.0f, -27.0f}, Vec2{128.0f, -62.0f}, 3.0f, theme.textSoft);
        fillConvex(r,
                   std::array{at(Vec2{129.0f, -63.0f}), at(Vec2{150.0f, -55.0f}), at(Vec2{129.0f, -47.0f})},
                   theme.button);
        break;
    case ContestType::Count:
        break;
    }
}

void drawContestCard(SDL_Renderer* r, Vec2 c, ContestType contest, const Theme& theme) {
    const ContestText& e = getContestText(contest);
    const f32 angle = getTilt(static_cast<u32>(contest) + 11u, 1.5f);
    drawNotebook(r, c, Vec2{kContestCardWidth, kContestCardHeight}, angle, kContestCardHeight, 30.0f, theme);
    drawTape(r, c + Vec2{0.0f, -kContestCardHeight * 0.5f}, Vec2{140.0f, 34.0f}, -angle * 3.0f, theme);
    const f32 left = -kContestCardWidth * 0.5f + 42.0f;
    const f32 wrapW = kContestCardWidth - 70.0f;
    const auto at = [&](f32 y) { return getCardPoint(c, angle, Vec2{left, -kContestCardHeight * 0.5f + y}); };
    for (const f32 y : {231.0f, 327.0f, 423.0f}) {
        drawLine(r, at(y), getCardPoint(c, angle, Vec2{-left, -kContestCardHeight * 0.5f + y}), 1.0f,
                 theme.paperLine);
    }
    drawText(r, at(28.0f), 18.0f, theme.textSoft, "下一場比賽", TextAlign::Left, angle);
    drawText(r, at(50.0f), 40.0f, theme.text, e.title, TextAlign::Left, angle);
    drawContestSketch(r, getCardPoint(c, angle, Vec2{left + 168.0f, -kContestCardHeight * 0.5f + 165.0f}),
                      angle, contest, theme);
    drawText(r, at(239.0f), 20.0f, theme.hazard, "怎麼贏", TextAlign::Left, angle);
    drawText(r, at(267.0f), 20.0f, theme.text, wrapText(e.goal, 20.0f, wrapW), TextAlign::Left, angle);
    drawText(r, at(335.0f), 20.0f, theme.hazard, "小心", TextAlign::Left, angle);
    drawText(r, at(363.0f), 20.0f, theme.text, wrapText(e.tip, 20.0f, wrapW), TextAlign::Left, angle);
    drawText(r, at(431.0f), 20.0f, theme.hazard, "好用的零件", TextAlign::Left, angle);
    drawText(r, at(459.0f), 20.0f, theme.text, wrapText(e.parts, 20.0f, wrapW), TextAlign::Left, angle);
}

} // namespace

void BriefView::render(SDL_Renderer* r, MatchFlow& m, SDL_FRect screen, const Theme& theme,
                       ClickZones& zones) {
    const MatchState& s = m.state();
    const u8 seat = m.screenSeat();
    const MatchPlayer& person = m.getPlayer(seat);
    const Tuning& tuning = ecs::getSingleton<MatchSettings>(m.world).tuning;
    const BriefOptions options = createBriefOptions(m.world, seat);
    const ContestType contest = s.order[s.round < kMaxRounds ? s.round : 0u];

    drawKraft(r, screen, theme);
    drawTape(r, Vec2{screen.x + screen.w * 0.5f, screen.y + 30.0f}, Vec2{screen.w - 24.0f, 46.0f}, 0.0f,
             theme);
    char line[96];
    std::snprintf(line, sizeof line, "第 %u 輪／共 %u 輪", s.round + 1u, static_cast<unsigned>(s.rounds));
    drawText(r, Vec2{screen.x + 32.0f, screen.y + 17.0f}, 22.0f, theme.text, line);
    // Several people pick in turn; on the first card more can still join with a gamepad.
    std::string hint = "先看這輪規則，再挑一台機體";
    if (m.peopleCount() > 1) {
        hint = std::string("輪到 ") + getSeatLabel(true, seat, m.peopleCount()) + " 挑機體";
    }
    if (s.round == 0 && m.peopleCount() < m.playerCount()) {
        hint += "　手把按 Start 加入";
    }
    drawText(r, Vec2{screen.x + screen.w - 32.0f, screen.y + 17.0f}, 22.0f, theme.textSoft, hint,
             TextAlign::Right);

    drawContestCard(
        r, Vec2{screen.x + 24.0f + kContestCardWidth * 0.5f, screen.y + 72.0f + kContestCardHeight * 0.5f},
        contest, theme);
    // This round's twist, known before building so the rig can be made for it.
    const Mutator twist = s.round < kMaxRounds ? getRoundMutator(s.seed, s.round, tuning) : Mutator::None;
    if (twist != Mutator::None) {
        const Vec2 c{screen.x + 24.0f + kContestCardWidth * 0.5f,
                     screen.y + 72.0f + kContestCardHeight + 52.0f};
        const f32 angle = getTilt(static_cast<u32>(twist) + 3u, 1.5f);
        drawCard(r, c, Vec2{kContestCardWidth - 20.0f, 84.0f}, angle, theme.sticky, theme, 3.0f);
        std::snprintf(line, sizeof line, "這一輪：%s", getMutatorName(twist));
        drawText(r, getCardPoint(c, angle, Vec2{-kContestCardWidth * 0.5f + 28.0f, -32.0f}), 22.0f,
                 theme.hazard, line, TextAlign::Left, angle);
        drawText(r, getCardPoint(c, angle, Vec2{-kContestCardWidth * 0.5f + 28.0f, 2.0f}), 17.0f, theme.text,
                 getMutatorBlurb(twist), TextAlign::Left, angle);
    }

    const f32 left = screen.x + 24.0f + kContestCardWidth + 40.0f;
    const f32 width = screen.x + screen.w - 24.0f - left;
    drawText(r, Vec2{left, screen.y + 70.0f}, 26.0f, theme.text, "從哪一台開始改？");
    const f32 cardW =
        (width - kOptionGap * static_cast<f32>(kBriefOptions - 1)) / static_cast<f32>(kBriefOptions);
    for (u32 i = 0; i < options.count; ++i) {
        const BriefOption& o = options.items[i];
        const SDL_FRect card{left + static_cast<f32>(i) * (cardW + kOptionGap), screen.y + kOptionTop, cardW,
                             kOptionHeight};
        const bool isChosen = person.choiceIndex == i;
        const bool isPointedAt = zones.isHovered(card);
        const f32 rise = isPointedAt || isChosen ? 4.0f : 0.0f;
        const Vec2 c = getRectCenter(card) - Vec2{0.0f, rise};
        const f32 angle = getTilt(i * 7u + 1u, 1.5f);
        drawCard(r, c, Vec2{card.w, card.h}, angle, isChosen ? theme.sticky : theme.paper, theme,
                 3.0f + rise);
        if (isChosen) {
            drawPin(r, getCardPoint(c, angle, Vec2{0.0f, -card.h * 0.5f + 12.0f}), theme);
        }
        const SDL_FRect pane{card.x + 12.0f, card.y + 26.0f - rise, card.w - 24.0f, kPreviewHeight};
        drawMat(r, pane, theme);
        std::unique_ptr<RigPreview>& preview = previews[i];
        if (preview == nullptr) {
            preview = std::make_unique<RigPreview>(r, tuning);
        }
        preview->showDesign(o.design, seat);
        preview->render(pane, kPreviewPixelsPerUnit, theme);
        const f32 x = card.x + 16.0f;
        f32 y = pane.y + pane.h + 14.0f;
        drawText(r, Vec2{x, y}, 28.0f, theme.text, getTemplateTitle(o.isLastRoundRig ? "" : o.name));
        y += 42.0f;
        drawText(r, Vec2{x, y}, 16.0f, theme.textSoft,
                 wrapText(getTemplateBlurb(o.isLastRoundRig ? "" : o.name), 16.0f, card.w - 32.0f));
        const f32 remaining = person.budget - computeTotalCost(o.design, tuning);
        const bool isOverBudget = remaining < -1e-4f;
        std::snprintf(line, sizeof line, isOverBudget ? "超出預算 %.0f" : "剩餘預算 %.0f",
                      static_cast<double>(isOverBudget ? -remaining : remaining));
        const f32 footerY = card.y + card.h - 38.0f - rise;
        drawText(r, Vec2{x, footerY}, 19.0f, isOverBudget ? theme.hazard : theme.text, line);
        if (isChosen) {
            drawText(r, Vec2{card.x + card.w - 16.0f, footerY}, 17.0f, theme.text, "已選取",
                     TextAlign::Right);
        }
        zones.add(card, MatchCommand{MatchCommandType::Choose, static_cast<u8>(i)});
    }
    const SDL_FRect start{screen.x + screen.w - 24.0f - kStartWidth,
                          screen.y + kOptionTop + kOptionHeight + 34.0f, kStartWidth, kStartHeight};
    drawButton(r, zones, start, "開始組裝！（Enter）", 26.0f, theme, theme.button, true,
               MatchCommand{MatchCommandType::Ready});
    drawText(r, Vec2{left, start.y + 8.0f}, 17.0f, theme.textSoft,
             wrapText("點卡片或按 ←／→ 切換機體。\n進組裝台後還可以換零件。", 17.0f, start.x - left - 24.0f));
}

} // namespace nuts_bolts::game
