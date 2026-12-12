#include "view/brief_view.hpp"

#include <cstdio>
#include <string>

#include "ecs/singleton.hpp"
#include "view/craft.hpp"
#include "view/draw2d.hpp"
#include "view/labels.hpp"

namespace prosthetic::game {

namespace {

constexpr f32 kEventW = 420.0f; // the event card
constexpr f32 kEventH = 520.0f;
constexpr f32 kOptionTop = 112.0f; // the option cards, from the screen's top
constexpr f32 kOptionH = 430.0f;
constexpr f32 kOptionGap = 20.0f;
constexpr f32 kPreviewH = 190.0f; // the rig drawing on each option card
constexpr f32 kPreviewPpu = 40.0f;
constexpr f32 kStartW = 340.0f;
constexpr f32 kStartH = 60.0f;

Vec2 centreOf(SDL_FRect r) {
    return Vec2{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
}

void drawEventCard(SDL_Renderer* r, Vec2 c, EventId id, const Theme& theme) {
    const EventText& e = eventText(id);
    const f32 angle = tilt(static_cast<u32>(id) + 11u, 1.5f);
    drawNotebook(r, c, Vec2{kEventW, kEventH}, angle, 96.0f, 30.0f, theme);
    drawTape(r, c + Vec2{0.0f, -kEventH * 0.5f}, Vec2{140.0f, 34.0f}, -angle * 3.0f, theme);
    const f32 left = -kEventW * 0.5f + 42.0f;
    const f32 wrapW = kEventW - 70.0f;
    const auto at = [&](f32 y) { return onCard(c, angle, Vec2{left, -kEventH * 0.5f + y}); };
    drawText(r, at(28.0f), 18.0f, theme.textSoft, "下一場比賽", TextAlign::Left, angle);
    drawText(r, at(50.0f), 40.0f, theme.text, e.title, TextAlign::Left, angle);
    drawText(r, at(122.0f), 20.0f, theme.hazard, "怎麼贏", TextAlign::Left, angle);
    drawText(r, at(152.0f), 20.0f, theme.text, wrapText(e.goal, 20.0f, wrapW), TextAlign::Left, angle);
    drawText(r, at(242.0f), 20.0f, theme.hazard, "小心", TextAlign::Left, angle);
    drawText(r, at(272.0f), 20.0f, theme.text, wrapText(e.tip, 20.0f, wrapW), TextAlign::Left, angle);
    drawText(r, at(392.0f), 20.0f, theme.hazard, "好用的零件", TextAlign::Left, angle);
    drawText(r, at(422.0f), 20.0f, theme.text, wrapText(e.parts, 20.0f, wrapW), TextAlign::Left, angle);
}

} // namespace

void BriefView::render(SDL_Renderer* r, MatchFlow& m, SDL_FRect screen, const Theme& theme,
                       ClickZones& zones) {
    const MatchState& s = m.state();
    const MatchPlayer& person = m.player(kHumanSeat);
    const Tuning& tuning = ecs::singleton<MatchSettings>(m.world).tuning;
    const BriefOptions options = briefOptions(m.world, kHumanSeat);
    const EventId id = s.order[s.round < kMaxRounds ? s.round : 0u];

    drawKraft(r, screen, theme);
    drawTape(r, Vec2{screen.x + screen.w * 0.5f, screen.y + 30.0f}, Vec2{screen.w - 24.0f, 46.0f}, 0.0f,
             theme);
    char line[96];
    std::snprintf(line, sizeof line, "第 %u 輪／共 %u 輪", s.round + 1u, static_cast<unsigned>(s.rounds));
    drawText(r, Vec2{screen.x + 32.0f, screen.y + 17.0f}, 22.0f, theme.text, line);
    drawText(r, Vec2{screen.x + screen.w - 32.0f, screen.y + 17.0f}, 22.0f, theme.textSoft,
             "先看看比賽，再挑一台機體開始改", TextAlign::Right);

    drawEventCard(r, Vec2{screen.x + 24.0f + kEventW * 0.5f, screen.y + 72.0f + kEventH * 0.5f}, id, theme);
    // This round's twist, known before building so the rig can be made for it.
    const Mutator twist = s.round < kMaxRounds ? roundMutator(s.seed, s.round, tuning) : Mutator::None;
    if (twist != Mutator::None) {
        const Vec2 c{screen.x + 24.0f + kEventW * 0.5f, screen.y + 72.0f + kEventH + 52.0f};
        const f32 angle = tilt(static_cast<u32>(twist) + 3u, 1.5f);
        drawCard(r, c, Vec2{kEventW - 20.0f, 84.0f}, angle, theme.sticky, theme, 3.0f);
        std::snprintf(line, sizeof line, "這一輪：%s", mutatorName(twist));
        drawText(r, onCard(c, angle, Vec2{-kEventW * 0.5f + 28.0f, -32.0f}), 22.0f, theme.hazard, line,
                 TextAlign::Left, angle);
        drawText(r, onCard(c, angle, Vec2{-kEventW * 0.5f + 28.0f, 2.0f}), 17.0f, theme.text, mutatorBlurb(twist),
                 TextAlign::Left, angle);
    }

    const f32 left = screen.x + 24.0f + kEventW + 40.0f;
    const f32 width = screen.x + screen.w - 24.0f - left;
    drawText(r, Vec2{left, screen.y + 70.0f}, 26.0f, theme.text, "從哪一台開始改？");
    const f32 cardW =
        (width - kOptionGap * static_cast<f32>(kBriefOptions - 1)) / static_cast<f32>(kBriefOptions);
    for (u32 i = 0; i < options.count; ++i) {
        const BriefOption& o = options.items[i];
        const SDL_FRect card{left + static_cast<f32>(i) * (cardW + kOptionGap), screen.y + kOptionTop, cardW,
                             kOptionH};
        const bool chosen = person.choice == i;
        const bool hover = zones.hovered(card);
        const f32 rise = hover || chosen ? 4.0f : 0.0f;
        const Vec2 c = centreOf(card) - Vec2{0.0f, rise};
        const f32 angle = tilt(i * 7u + 1u, 1.5f);
        drawCard(r, c, Vec2{card.w, card.h}, angle, chosen ? theme.sticky : theme.paper, theme, 3.0f + rise);
        if (chosen) {
            drawPin(r, onCard(c, angle, Vec2{0.0f, -card.h * 0.5f + 12.0f}), theme);
        }
        const SDL_FRect pane{card.x + 12.0f, card.y + 26.0f - rise, card.w - 24.0f, kPreviewH};
        drawMat(r, pane, theme);
        std::unique_ptr<RigPreview>& preview = previews[i];
        if (preview == nullptr) {
            preview = std::make_unique<RigPreview>(r, tuning);
        }
        preview->show(o.design, kHumanSeat);
        preview->render(pane, kPreviewPpu, theme);
        const f32 x = card.x + 16.0f;
        f32 y = pane.y + pane.h + 14.0f;
        drawText(r, Vec2{x, y}, 28.0f, theme.text, templateTitle(o.keep ? "" : o.name));
        y += 42.0f;
        drawText(r, Vec2{x, y}, 16.0f, theme.textSoft,
                 wrapText(templateBlurb(o.keep ? "" : o.name), 16.0f, card.w - 32.0f));
        std::snprintf(line, sizeof line, "花費 %.0f／預算 %.0f",
                      static_cast<double>(totalCost(o.design, tuning)), static_cast<double>(person.budget));
        drawText(r, Vec2{x, card.y + card.h - 38.0f - rise}, 17.0f, theme.text, line);
        zones.add(card, MatchCommand{MatchCommandKind::Choose, static_cast<u8>(i)});
    }
    const SDL_FRect start{screen.x + screen.w - 24.0f - kStartW, screen.y + kOptionTop + kOptionH + 34.0f,
                          kStartW, kStartH};
    drawButton(r, zones, start, "開始組裝！（Enter）", 26.0f, theme, theme.button, true,
               MatchCommand{MatchCommandKind::Ready});
    drawText(r, Vec2{left, start.y + 8.0f}, 17.0f, theme.textSoft,
             wrapText("點一張卡片選一台，再按「開始組裝」。\n選好之後每個零件都還能改。", 17.0f,
                      start.x - left - 24.0f));
}

} // namespace prosthetic::game
