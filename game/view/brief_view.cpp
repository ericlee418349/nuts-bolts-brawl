#include "view/brief_view.hpp"

#include <cstdio>
#include <string>

#include "ecs/singleton.hpp"
#include "view/craft.hpp"
#include "view/draw2d.hpp"
#include "view/labels.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 CONTEST_CARD_WIDTH = 420.0f; // the contest card
constexpr f32 CONTEST_CARD_HEIGHT = 520.0f;
constexpr f32 OPTION_TOP = 112.0f; // the option cards, from the screen's top
constexpr f32 OPTION_HEIGHT = 430.0f;
constexpr f32 OPTION_GAP = 20.0f;
constexpr f32 PREVIEW_HEIGHT = 190.0f; // the rig drawing on each option card
constexpr f32 PREVIEW_PIXELS_PER_UNIT = 40.0f;
constexpr f32 START_WIDTH = 340.0f;
constexpr f32 START_HEIGHT = 60.0f;

Vec2 GetRectCenter(SDL_FRect r) {
    return Vec2{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
}

void DrawContestSketch(SDL_Renderer* r, Vec2 c, f32 angle, ContestType contest, const Theme& theme) {
    const auto at = [&](Vec2 p) { return GetCardPoint(c, angle, p); };
    const auto box = [&](Vec2 p, Vec2 size, Color color) {
        FillQuad(r, MakeTurnedRect(at(p), size, angle), color);
    };
    const auto line = [&](Vec2 a, Vec2 b, f32 width, Color color) {
        DrawLine(r, at(a), at(b), width, color);
    };
    const auto dot = [&](Vec2 p, f32 radius, Color color) { FillDisc(r, at(p), radius, color); };
    const Color grid = MixColor(theme.paper, theme.paperLine, 0.60f);
    box(Vec2{}, Vec2{336.0f, 116.0f}, MixColor(theme.paper, theme.paperLine, 0.23f));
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
        FillConvex(r, std::array{at(Vec2{127.0f, -25.0f}), at(Vec2{149.0f, -17.0f}), at(Vec2{127.0f, -8.0f})},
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
        DrawCrownMark(r, at(Vec2{0.0f, -5.0f}), 21.0f, angle, theme);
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
        FillConvex(r,
                   std::array{at(Vec2{129.0f, -63.0f}), at(Vec2{150.0f, -55.0f}), at(Vec2{129.0f, -47.0f})},
                   theme.button);
        break;
    case ContestType::Count:
        break;
    }
}

void DrawContestCard(SDL_Renderer* r, Vec2 c, ContestType contest, const Theme& theme) {
    const ContestText& e = GetContestText(contest);
    const f32 angle = GetTilt(static_cast<u32>(contest) + 11u, 1.5f);
    DrawNotebook(r, c, Vec2{CONTEST_CARD_WIDTH, CONTEST_CARD_HEIGHT}, angle, CONTEST_CARD_HEIGHT, 30.0f,
                 theme);
    DrawTape(r, c + Vec2{0.0f, -CONTEST_CARD_HEIGHT * 0.5f}, Vec2{140.0f, 34.0f}, -angle * 3.0f, theme);
    const f32 left = -CONTEST_CARD_WIDTH * 0.5f + 42.0f;
    const f32 wrapW = CONTEST_CARD_WIDTH - 70.0f;
    const auto at = [&](f32 y) {
        return GetCardPoint(c, angle, Vec2{left, -CONTEST_CARD_HEIGHT * 0.5f + y});
    };
    for (const f32 y : {231.0f, 327.0f, 423.0f}) {
        DrawLine(r, at(y), GetCardPoint(c, angle, Vec2{-left, -CONTEST_CARD_HEIGHT * 0.5f + y}), 1.0f,
                 theme.paperLine);
    }
    DrawUiText(r, at(28.0f), 18.0f, theme.textSoft, "下一場比賽", TextAlign::Left, angle);
    DrawUiText(r, at(50.0f), 40.0f, theme.text, e.title, TextAlign::Left, angle);
    DrawContestSketch(r, GetCardPoint(c, angle, Vec2{left + 168.0f, -CONTEST_CARD_HEIGHT * 0.5f + 165.0f}),
                      angle, contest, theme);
    DrawUiText(r, at(239.0f), 20.0f, theme.hazard, "怎麼贏", TextAlign::Left, angle);
    DrawUiText(r, at(267.0f), 20.0f, theme.text, WrapText(e.goal, 20.0f, wrapW), TextAlign::Left, angle);
    DrawUiText(r, at(335.0f), 20.0f, theme.hazard, "小心", TextAlign::Left, angle);
    DrawUiText(r, at(363.0f), 20.0f, theme.text, WrapText(e.tip, 20.0f, wrapW), TextAlign::Left, angle);
    DrawUiText(r, at(431.0f), 20.0f, theme.hazard, "好用的零件", TextAlign::Left, angle);
    DrawUiText(r, at(459.0f), 20.0f, theme.text, WrapText(e.parts, 20.0f, wrapW), TextAlign::Left, angle);
}

} // namespace

void BriefView::Render(SDL_Renderer* r, MatchFlow& m, SDL_FRect screen, const Theme& theme,
                       ClickZones& zones) {
    const MatchState& s = m.State();
    const u8 seat = m.ScreenSeat();
    const MatchPlayer& person = m.GetPlayer(seat);
    const Tuning& tuning = ecs::GetSingleton<MatchSettings>(m.world).tuning;
    const BriefOptions options = CreateBriefOptions(m.world, seat);
    const ContestType contest = s.order[s.round < MAX_ROUNDS ? s.round : 0u];

    DrawKraft(r, screen, theme);
    DrawTape(r, Vec2{screen.x + screen.w * 0.5f, screen.y + 30.0f}, Vec2{screen.w - 24.0f, 46.0f}, 0.0f,
             theme);
    char line[96];
    std::snprintf(line, sizeof line, "第 %u 輪／共 %u 輪", s.round + 1u, static_cast<unsigned>(s.rounds));
    DrawUiText(r, Vec2{screen.x + 32.0f, screen.y + 17.0f}, 22.0f, theme.text, line);
    // Several people pick in turn; on the first card more can still join with a gamepad.
    std::string hint = "先看這輪規則，再挑一台機體";
    if (m.PeopleCount() > 1) {
        hint = std::string("輪到 ") + GetSeatLabel(true, seat, m.PeopleCount()) + " 挑機體";
    }
    if (s.round == 0 && m.PeopleCount() < m.PlayerCount()) {
        hint += "　手把按 Start 加入";
    }
    DrawUiText(r, Vec2{screen.x + screen.w - 32.0f, screen.y + 17.0f}, 22.0f, theme.textSoft, hint,
               TextAlign::Right);

    DrawContestCard(
        r, Vec2{screen.x + 24.0f + CONTEST_CARD_WIDTH * 0.5f, screen.y + 72.0f + CONTEST_CARD_HEIGHT * 0.5f},
        contest, theme);
    // This round's twist, known before building so the rig can be made for it.
    const Mutator twist = s.round < MAX_ROUNDS ? GetRoundMutator(s.seed, s.round, tuning) : Mutator::None;
    if (twist != Mutator::None) {
        const Vec2 c{screen.x + 24.0f + CONTEST_CARD_WIDTH * 0.5f,
                     screen.y + 72.0f + CONTEST_CARD_HEIGHT + 52.0f};
        const f32 angle = GetTilt(static_cast<u32>(twist) + 3u, 1.5f);
        DrawCard(r, c, Vec2{CONTEST_CARD_WIDTH - 20.0f, 84.0f}, angle, theme.sticky, theme, 3.0f);
        std::snprintf(line, sizeof line, "這一輪：%s", GetMutatorName(twist));
        DrawUiText(r, GetCardPoint(c, angle, Vec2{-CONTEST_CARD_WIDTH * 0.5f + 28.0f, -32.0f}), 22.0f,
                   theme.hazard, line, TextAlign::Left, angle);
        DrawUiText(r, GetCardPoint(c, angle, Vec2{-CONTEST_CARD_WIDTH * 0.5f + 28.0f, 2.0f}), 17.0f,
                   theme.text, GetMutatorBlurb(twist), TextAlign::Left, angle);
    }

    const f32 left = screen.x + 24.0f + CONTEST_CARD_WIDTH + 40.0f;
    const f32 width = screen.x + screen.w - 24.0f - left;
    DrawUiText(r, Vec2{left, screen.y + 70.0f}, 26.0f, theme.text, "從哪一台開始改？");
    const f32 cardW =
        (width - OPTION_GAP * static_cast<f32>(BRIEF_OPTIONS - 1)) / static_cast<f32>(BRIEF_OPTIONS);
    for (u32 i = 0; i < options.count; ++i) {
        const BriefOption& o = options.items[i];
        const SDL_FRect card{left + static_cast<f32>(i) * (cardW + OPTION_GAP), screen.y + OPTION_TOP, cardW,
                             OPTION_HEIGHT};
        const bool isChosen = person.choiceIndex == i;
        const bool isPointedAt = zones.IsHovered(card);
        const f32 rise = isPointedAt || isChosen ? 4.0f : 0.0f;
        const Vec2 c = GetRectCenter(card) - Vec2{0.0f, rise};
        const f32 angle = GetTilt(i * 7u + 1u, 1.5f);
        DrawCard(r, c, Vec2{card.w, card.h}, angle, isChosen ? theme.sticky : theme.paper, theme,
                 3.0f + rise);
        if (isChosen) {
            DrawPin(r, GetCardPoint(c, angle, Vec2{0.0f, -card.h * 0.5f + 12.0f}), theme);
        }
        const SDL_FRect pane{card.x + 12.0f, card.y + 26.0f - rise, card.w - 24.0f, PREVIEW_HEIGHT};
        DrawMat(r, pane, theme);
        std::unique_ptr<RigPreview>& preview = previews[i];
        if (preview == nullptr) {
            preview = std::make_unique<RigPreview>(r, tuning);
        }
        preview->ShowDesign(o.design, seat);
        preview->Render(pane, PREVIEW_PIXELS_PER_UNIT, theme);
        const f32 x = card.x + 16.0f;
        f32 y = pane.y + pane.h + 14.0f;
        DrawUiText(r, Vec2{x, y}, 28.0f, theme.text, GetTemplateTitle(o.isLastRoundRig ? "" : o.name));
        y += 42.0f;
        DrawUiText(r, Vec2{x, y}, 16.0f, theme.textSoft,
                   WrapText(GetTemplateBlurb(o.isLastRoundRig ? "" : o.name), 16.0f, card.w - 32.0f));
        const f32 remaining = person.budget - ComputeTotalCost(o.design, tuning);
        const bool isOverBudget = remaining < -1e-4f;
        std::snprintf(line, sizeof line, isOverBudget ? "超出預算 %.0f" : "剩餘預算 %.0f",
                      static_cast<double>(isOverBudget ? -remaining : remaining));
        const f32 footerY = card.y + card.h - 38.0f - rise;
        DrawUiText(r, Vec2{x, footerY}, 19.0f, isOverBudget ? theme.hazard : theme.text, line);
        if (isChosen) {
            DrawUiText(r, Vec2{card.x + card.w - 16.0f, footerY}, 17.0f, theme.text, "已選取",
                       TextAlign::Right);
        }
        zones.Add(card, MatchCommand{MatchCommandType::Choose, static_cast<u8>(i)});
    }
    const SDL_FRect start{screen.x + screen.w - 24.0f - START_WIDTH,
                          screen.y + OPTION_TOP + OPTION_HEIGHT + 34.0f, START_WIDTH, START_HEIGHT};
    DrawButton(r, zones, start, "開始組裝！（Enter）", 26.0f, theme, theme.button, true,
               MatchCommand{MatchCommandType::Ready});
    DrawUiText(
        r, Vec2{left, start.y + 8.0f}, 17.0f, theme.textSoft,
        WrapText("點卡片或按 ←／→ 切換機體。\n進組裝台後還可以換零件。", 17.0f, start.x - left - 24.0f));
}

} // namespace nuts_bolts::game
