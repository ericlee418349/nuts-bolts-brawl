#include "view/match_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "ecs/singleton.hpp"
#include "parts/part_catalog.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_components.hpp"
#include "view/bench_overlay.hpp"
#include "view/draw2d.hpp"

namespace prosthetic::game {

namespace {

constexpr f32 kBannerSeconds = 2.6f;
constexpr std::array<const char*, 4> kPlaceNames{"1ST", "2ND", "3RD", "4TH"};

constexpr f32 kHudMargin = 14.0f;  // pixels between a seat's column edge and its status
constexpr f32 kGlyphPixels = 8.0f; // the debug font's glyph height at scale 1
constexpr std::array<f32, 3> kHudScales{2.0f, 1.5f, 1.0f};
constexpr f32 kBenchPixelsPerUnit = 64.0f;
constexpr const char* kDriveKeys = "A/D MOVE   SPACE JUMP   J K L ; (OR 1-4) PARTS   HOLD SHIFT: PICK UP";

constexpr std::array<const char*, kMaxContestants> kCpuNames{"CPU 1", "CPU 2", "CPU 3", "CPU 4"};

Color playerColor(const Theme& theme, u32 p) {
    return theme.players[p % theme.players.size()];
}

// How the screen names a seat: the person is YOU, the others are numbered computers.
const char* seatName(MatchFlow& m, u32 p) {
    return p < m.players() && m.player(p).human != 0 ? "YOU" : kCpuNames[p % kCpuNames.size()];
}

// The largest HUD text scale at which text fits in width pixels (the smallest if none does).
f32 hudScaleToFit(const char* text, f32 width) {
    for (const f32 scale : kHudScales) {
        if (textWidth(text, scale * 8.0f) <= width) {
            return scale;
        }
    }
    return kHudScales.back();
}

void fillRect(SDL_Renderer* r, SDL_FRect rect, Color c) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r, &rect);
}

void centeredText(SDL_Renderer* r, f32 cx, f32 y, f32 scale, Color c, const char* text) {
    drawText(r, Vec2{cx - textWidth(text, scale * 8.0f) * 0.5f, y}, scale * 8.0f, c, text);
}

void clear(SDL_Renderer* r, SDL_FRect screen, const Theme& theme) {
    fillRect(r, screen, Color{theme.background.r, theme.background.g, theme.background.b, 1.0f});
}

// ---- event HUD ----

void announcementText(MatchFlow& m, const Announcement& a, char* out, std::size_t size) {
    switch (a.type) {
    case GameEventType::Finish:
        std::snprintf(out, size, "%s FINISHED #%u", seatName(m, a.player), static_cast<unsigned>(a.other));
        break;
    case GameEventType::Fall:
        if (a.other != kNoPlayer) {
            std::snprintf(out, size, "%s KNOCKED OUT %s", seatName(m, a.other), seatName(m, a.player));
        } else {
            std::snprintf(out, size, "%s FELL", seatName(m, a.player));
        }
        break;
    case GameEventType::Eliminated:
        std::snprintf(out, size, "%s %s OUT", seatName(m, a.player),
                      a.player < m.players() && m.player(a.player).human != 0 ? "ARE" : "IS");
        break;
    case GameEventType::Goal:
        std::snprintf(out, size, "GOAL! %s", seatName(m, a.player));
        break;
    case GameEventType::OwnGoal:
        std::snprintf(out, size, "IN THE NET - NOBODY SCORES");
        break;
    default:
        out[0] = '\0';
        break;
    }
}

} // namespace

void drawGhosts(SDL_Renderer* r, ArenaView& view, ecs::World& arena, const Theme& theme) {
    const f32 ppu = view.camera().pixelsPerUnit;
    const f32 cooldown = ecs::singleton<ActiveTuning>(arena).value.ghosts.dropCooldown;
    arena.query<Ghost>().each([&](ecs::Entity, const Ghost& g) {
        const Vec2 at = view.toScreen(g.pos);
        drawGhostSheet(r, at, ppu, playerColor(theme, g.player), theme);
        // Recharge bar: full when the next drop is ready.
        const f32 ready = g.cooldown <= 0.0f ? 1.0f : 1.0f - std::min(1.0f, g.cooldown / cooldown);
        fillRect(r, SDL_FRect{at.x - 0.5f * ppu, at.y + 0.65f * ppu, ppu * ready, 0.1f * ppu},
                 ready >= 1.0f ? theme.cursor : scaleColor(theme.text, 0.6f));
    });
}

void drawEventDecor(SDL_Renderer* r, ArenaView& view, ecs::World& arena, const Theme& theme) {
    drawGhosts(r, view, arena, theme);
    const EventClock& clock = eventClock(arena);
    switch (clock.id) {
    case EventId::Bridge: {
        // Checkered finish band and the checkpoint flags.
        for (int i = 0; i < 10; ++i) {
            const Vec2 a = view.toScreen(Vec2{kBridgeFinishX, 1.3f + static_cast<f32>(i) * 0.5f});
            const Vec2 b = view.toScreen(Vec2{kBridgeFinishX + 0.5f, 1.3f + static_cast<f32>(i + 1) * 0.5f});
            fillRect(r, SDL_FRect{a.x, b.y, b.x - a.x, a.y - b.y},
                     i % 2 == 0 ? Color{1.0f, 1.0f, 1.0f, 0.9f} : Color{0.1f, 0.1f, 0.1f, 0.9f});
        }
        for (std::size_t i = 1; i < kBridgeCheckpoints.size(); ++i) {
            const Vec2 base = kBridgeCheckpoints[i] + Vec2{-2.0f, 0.0f};
            const Vec2 foot = view.toScreen(base);
            const Vec2 top = view.toScreen(base + Vec2{0.0f, 2.2f});
            SDL_SetRenderDrawColorFloat(r, theme.text.r, theme.text.g, theme.text.b, 0.8f);
            SDL_RenderLine(r, foot.x, foot.y, top.x, top.y);
            const std::array<Vec2, 3> flag{top, view.toScreen(base + Vec2{0.9f, 1.9f}),
                                           view.toScreen(base + Vec2{0.0f, 1.6f})};
            fillConvex(r, flag, theme.cursor);
        }
        break;
    }
    case EventId::Heist: {
        const HeistTuning& h = ecs::singleton<ActiveTuning>(arena).value.levels.heist;
        for (const f32 side : {-1.0f, 1.0f}) {
            const Vec2 a = view.toScreen(Vec2{side * h.goalLine, h.goalTop});
            const Vec2 b = view.toScreen(Vec2{side * 19.5f, 0.0f});
            const SDL_FRect zone{std::min(a.x, b.x), a.y, std::fabs(b.x - a.x), b.y - a.y};
            fillRect(r, zone, Color{theme.cursor.r, theme.cursor.g, theme.cursor.b, 0.16f});
        }
        break;
    }
    case EventId::Ring: {
        const f32 hubY = ecs::singleton<ActiveTuning>(arena).value.levels.ring.hubY;
        fillDisc(r, view.toScreen(Vec2{0.0f, hubY}), 0.35f * view.camera().pixelsPerUnit, theme.text);
        break;
    }
    case EventId::Sumo: {
        // The starting lines (shikiri-sen) in the middle of the ring.
        for (const f32 x : {-0.6f, 0.6f}) {
            const Vec2 a = view.toScreen(Vec2{x - 0.08f, 0.02f});
            const Vec2 b = view.toScreen(Vec2{x + 0.08f, -0.1f});
            fillRect(r, SDL_FRect{a.x, a.y, b.x - a.x, b.y - a.y}, theme.text);
        }
        break;
    }
    case EventId::Count:
        break;
    }
}

void frameEvent(ArenaView& view, ecs::World& arena, bool snap) {
    const EventId id = eventClock(arena).id;
    if (id == EventId::Ring) {
        view.frame(Vec2{-12.5f, -3.0f}, Vec2{12.5f, 9.5f}, 10.0f, 60.0f, snap);
        return;
    }
    if (id == EventId::Sumo) {
        view.frame(Vec2{-10.0f, -3.0f}, Vec2{10.0f, 8.0f}, 10.0f, 60.0f, snap);
        return;
    }
    if (id == EventId::Heist) {
        view.frame(Vec2{-20.0f, -1.0f}, Vec2{20.0f, 14.6f}, 10.0f, 60.0f, snap);
        return;
    }
    Vec2 lo{1e9f, 1e9f};
    Vec2 hi{-1e9f, -1e9f};
    arena.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (const physics::Pose* p = arena.alive(c.rig) ? arena.get<physics::Pose>(c.rig) : nullptr) {
            lo = Vec2{std::min(lo.x, p->position.x), std::min(lo.y, p->position.y)};
            hi = Vec2{std::max(hi.x, p->position.x), std::max(hi.y, p->position.y)};
        }
    });
    if (lo.x > hi.x) {
        return; // nobody on the field: keep looking where we were
    }
    lo = lo - Vec2{7.0f, 3.0f};
    hi = hi + Vec2{7.0f, 6.0f};
    const f32 minWidth = 26.0f;
    if (hi.x - lo.x < minWidth) {
        const f32 grow = (minWidth - (hi.x - lo.x)) * 0.5f;
        lo.x -= grow;
        hi.x += grow;
    }
    view.frame(lo, hi, 12.0f, 40.0f, snap);
}

namespace {

void renderResults(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme) {
    const MatchState& s = m.state();
    const RoundResult& res = s.results[s.round];
    const f32 cx = screen.x + screen.w * 0.5f;
    const SDL_FRect panel{cx - 380.0f, screen.y + 140.0f, 760.0f, 400.0f};
    fillRect(r, panel, Color{0.0f, 0.0f, 0.0f, 0.75f});
    char line[96];
    std::snprintf(line, sizeof line, "%s  -  ROUND %u/%u", eventRules(res.id).name, s.round + 1u,
                  static_cast<unsigned>(s.rounds));
    centeredText(r, cx, panel.y + 24.0f, 3.0f, theme.cursor, line);
    for (u32 i = 0; i < res.ranking.count; ++i) {
        const u8 p = res.ranking.order[i];
        const f32 y = panel.y + 100.0f + static_cast<f32>(i) * 64.0f;
        std::snprintf(line, sizeof line, "%s  %s", kPlaceNames[res.ranking.place[i]], seatName(m, p));
        drawText(r, Vec2{panel.x + 40.0f, y}, 24.0f, playerColor(theme, p), line);
        drawText(r, Vec2{panel.x + 330.0f, y + 6.0f}, 16.0f, theme.text, res.detail[p].data());
        std::snprintf(line, sizeof line, "+%u = %u", static_cast<unsigned>(res.gains[p]),
                      static_cast<unsigned>(m.player(p).score));
        drawText(r, Vec2{panel.x + 560.0f, y + 6.0f}, 16.0f, theme.cursor, line);
    }
}

void renderMarket(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme, ClickZones& zones) {
    clear(r, screen, theme);
    const MarketState& mk = ecs::singleton<MarketState>(m.world);
    const Tuning& t = ecs::singleton<MatchSettings>(m.world).tuning;
    const f32 cx = screen.x + screen.w * 0.5f;
    char line[96];
    centeredText(r, cx, screen.y + 50.0f, 5.0f, theme.cursor, "MARKET");
    std::snprintf(line, sizeof line,
                  "PICK ONE PART AT %.0f%% OFF FOR THE NEXT BUILD. LOWEST SCORE PICKS FIRST.",
                  static_cast<double>(t.market.discount * 100.0f));
    centeredText(r, cx, screen.y + 110.0f, 1.0f, theme.text, line);
    const bool picking = mk.turn < m.players();
    const u8 picker = picking ? mk.order[mk.turn] : kNoPlayer;
    const bool mine = picking && m.player(picker).human != 0;
    constexpr f32 kCardW = 240.0f;
    constexpr f32 kGap = 40.0f;
    const f32 left = cx - (kCardW * kMarketOffers + kGap * (kMarketOffers - 1)) * 0.5f;
    for (u32 o = 0; o < kMarketOffers; ++o) {
        const SDL_FRect card{left + static_cast<f32>(o) * (kCardW + kGap), screen.y + 170.0f, kCardW, 260.0f};
        const u8 owner = mk.takenBy[o];
        const bool open = owner == kNoPlayer;
        fillRect(r, card,
                 Color{0.0f, 0.0f, 0.0f, open ? (mine && zones.hovered(card) ? 0.8f : 0.55f) : 0.3f});
        if (mine && open) {
            zones.add(card, MatchCommand{MatchCommandKind::Buy, static_cast<u8>(o)});
        }
        if (picking && o == mk.cursor) {
            fillRect(r, SDL_FRect{card.x - 4.0f, card.y - 4.0f, card.w + 8.0f, 4.0f},
                     playerColor(theme, picker));
            fillRect(r, SDL_FRect{card.x - 4.0f, card.y + card.h, card.w + 8.0f, 4.0f},
                     playerColor(theme, picker));
        }
        const PartGeometry& g = partGeometry(mk.offers[o]);
        std::snprintf(line, sizeof line, "%c", g.letter);
        centeredText(r, card.x + card.w * 0.5f, card.y + 30.0f, 10.0f,
                     owner == kNoPlayer ? theme.cursor : scaleColor(theme.text, 0.5f), line);
        centeredText(r, card.x + card.w * 0.5f, card.y + 130.0f, 3.0f, theme.text, g.name);
        const f32 cost = partStats(t, mk.offers[o]).cost;
        std::snprintf(line, sizeof line, "COST %.1f -> %.1f", static_cast<double>(cost),
                      static_cast<double>(cost * (1.0f - t.market.discount)));
        centeredText(r, card.x + card.w * 0.5f, card.y + 175.0f, 2.0f, theme.text, line);
        if (owner != kNoPlayer) {
            centeredText(r, card.x + card.w * 0.5f, card.y + 215.0f, 3.0f, playerColor(theme, owner),
                         seatName(m, owner));
        }
    }
    if (mine) {
        std::snprintf(line, sizeof line, "YOUR PICK  %d", static_cast<int>(std::ceil(mk.timer)));
        centeredText(r, cx, screen.y + 455.0f, 3.0f, playerColor(theme, picker), line);
        drawButton(r, zones, SDL_FRect{cx - 90.0f, screen.y + 490.0f, 180.0f, 36.0f}, "PASS", 16.0f, theme,
                   theme.hazard, false, MatchCommand{MatchCommandKind::Pass});
        centeredText(r, cx, screen.y + 535.0f, 1.0f, scaleColor(theme.text, 0.75f),
                     "CLICK A PART TO BUY IT  (OR A/D TO CHOOSE, J TO BUY, SPACE TO PASS)");
    } else if (picking) {
        std::snprintf(line, sizeof line, "%s PICKS  %d", seatName(m, picker),
                      static_cast<int>(std::ceil(mk.timer)));
        centeredText(r, cx, screen.y + 470.0f, 3.0f, playerColor(theme, picker), line);
    } else {
        centeredText(r, cx, screen.y + 470.0f, 3.0f, theme.text, "SOLD OUT");
    }
    constexpr f32 kOrderStep = 190.0f;
    centeredText(r, cx, screen.y + 560.0f, 1.0f, scaleColor(theme.text, 0.75f), "PICKING ORDER (SCORE)");
    for (u32 i = 0; i < m.players(); ++i) {
        const u8 p = mk.order[i];
        std::snprintf(line, sizeof line, "%u. %s (%u)", i + 1u, seatName(m, p),
                      static_cast<unsigned>(m.player(p).score));
        const f32 slot = cx + (static_cast<f32>(i) - static_cast<f32>(m.players() - 1) * 0.5f) * kOrderStep;
        centeredText(r, slot, screen.y + 590.0f, 2.0f, playerColor(theme, p), line);
    }
}

void renderAwards(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme) {
    clear(r, screen, theme);
    const AwardState& a = ecs::singleton<AwardState>(m.world);
    const f32 points = ecs::singleton<MatchSettings>(m.world).tuning.awardPoints;
    const f32 cx = screen.x + screen.w * 0.5f;
    char line[96];
    centeredText(r, cx, screen.y + 50.0f, 5.0f, theme.cursor, "AWARDS");
    for (u32 i = 0; i < a.count; ++i) {
        if (a.time < static_cast<f32>(i) * kAwardRevealSeconds) {
            break;
        }
        const Award& aw = a.awards[i];
        const f32 y = screen.y + 150.0f + static_cast<f32>(i) * 90.0f;
        drawText(r, Vec2{cx - 380.0f, y}, 24.0f, theme.text, kAwardNames[static_cast<u32>(aw.kind)]);
        switch (aw.kind) {
        case AwardKind::FrequentFlyer:
            std::snprintf(line, sizeof line, "%.1f S IN THE AIR", static_cast<double>(aw.value));
            break;
        case AwardKind::MostBroken:
            std::snprintf(line, sizeof line, "%.0f PARTS LOST", static_cast<double>(aw.value));
            break;
        case AwardKind::BestSupporting:
            std::snprintf(line, sizeof line, "%.0f KNOCKOUTS, NO WINS", static_cast<double>(aw.value));
            break;
        case AwardKind::Poltergeist:
            std::snprintf(line, sizeof line, "%.0f GHOST DROPS", static_cast<double>(aw.value));
            break;
        case AwardKind::Daredevil:
        case AwardKind::Count:
            std::snprintf(line, sizeof line, "%.0f FALLS", static_cast<double>(aw.value));
            break;
        }
        drawText(r, Vec2{cx - 380.0f, y + 34.0f}, 8.0f, scaleColor(theme.text, 0.75f), line);
        std::snprintf(line, sizeof line, "%s  +%.0f", seatName(m, aw.player), static_cast<double>(points));
        drawText(r, Vec2{cx + 160.0f, y}, 32.0f, playerColor(theme, aw.player), line);
    }
}

void renderFinal(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme, ClickZones& zones) {
    clear(r, screen, theme);
    const MatchState& s = m.state();
    const f32 cx = screen.x + screen.w * 0.5f;
    const auto order = m.standings();
    char line[96];
    if (m.player(order[0]).human != 0) {
        std::snprintf(line, sizeof line, "YOU WIN!");
    } else {
        std::snprintf(line, sizeof line, "%s WINS!", seatName(m, order[0]));
    }
    centeredText(r, cx, screen.y + 60.0f, 6.0f, playerColor(theme, order[0]), line);
    centeredText(r, cx, screen.y + 140.0f, 2.0f, theme.text, "FINAL STANDINGS");
    f32 x = cx - 300.0f;
    for (u32 round = 0; round < s.rounds; ++round) {
        std::snprintf(line, sizeof line, "%.6s", eventRules(s.order[round]).name);
        drawText(r, Vec2{x + 250.0f + static_cast<f32>(round) * 90.0f, screen.y + 190.0f}, 8.0f,
                 scaleColor(theme.text, 0.7f), line);
    }
    for (u32 place = 0; place < m.players(); ++place) {
        const u8 p = order[place];
        const f32 y = screen.y + 220.0f + static_cast<f32>(place) * 70.0f;
        std::snprintf(line, sizeof line, "%s  %s", kPlaceNames[place], seatName(m, p));
        drawText(r, Vec2{x, y}, 24.0f, playerColor(theme, p), line);
        for (u32 round = 0; round < s.rounds; ++round) {
            std::snprintf(line, sizeof line, "+%u", static_cast<unsigned>(s.results[round].gains[p]));
            drawText(r, Vec2{x + 250.0f + static_cast<f32>(round) * 90.0f, y + 6.0f}, 16.0f, theme.text,
                     line);
        }
        u32 titles = 0;
        const AwardState& awards = ecs::singleton<AwardState>(m.world);
        for (u32 i = 0; i < awards.count; ++i) {
            titles += awards.awards[i].player == p ? 1u : 0u;
        }
        if (titles > 0) {
            std::snprintf(line, sizeof line, "+%u AWD", titles);
            drawText(r, Vec2{x + 250.0f + static_cast<f32>(s.rounds) * 90.0f, y + 6.0f}, 16.0f, theme.cursor,
                     line);
        }
        std::snprintf(line, sizeof line, "%u", static_cast<unsigned>(m.player(p).score));
        drawText(r, Vec2{x + 250.0f + static_cast<f32>(s.rounds + 1) * 90.0f + 40.0f, y}, 24.0f, theme.cursor,
                 line);
    }
    if (s.botsOnly == 0) {
        drawButton(r, zones, SDL_FRect{cx - 130.0f, screen.y + screen.h - 90.0f, 260.0f, 44.0f}, "PLAY AGAIN",
                   16.0f, theme, theme.cursor, true, MatchCommand{MatchCommandKind::Continue});
        centeredText(r, cx, screen.y + screen.h - 36.0f, 1.0f, scaleColor(theme.text, 0.7f),
                     "OR PRESS ENTER");
    }
}

} // namespace

void BenchPane::render(SDL_Renderer* r, BuildBench& b, u32 player, SDL_FRect area, f32 alpha,
                       const Theme& theme, ClickZones& zones) {
    BenchSandbox* sandbox = b.world.get<BenchSandbox>(b.playerEntity(player));
    if (sandbox == nullptr) {
        return;
    }
    Arena& arena = *sandbox->arena;
    const bool rebind = boundSerial != arena.serial;
    boundSerial = arena.serial;
    if (view == nullptr) {
        view = std::make_unique<ArenaView>(r, arena, area, kBenchPixelsPerUnit);
    } else if (rebind) {
        view->setArena(arena);
        view->setPane(area, kBenchPixelsPerUnit);
    }
    view->follow(sandbox->rig, Vec2{0.0f, 1.0f});
    view->render(alpha, theme);
    drawBenchOverlay(r, *view, b, player, theme, zones);
}

MatchView::MatchView(SDL_Renderer* r, f32 width, f32 height)
    : renderer(r), screen{0.0f, 0.0f, width, height} {}

void MatchView::render(MatchFlow& m, const Theme& theme, f32 alpha, f32 frameSeconds) {
    SDL_Renderer* r = renderer;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    zones.clear();
    const MatchState& s = m.state();
    switch (s.phase) {
    case MatchPhase::Lobby:
        clear(r, screen, theme); // passed through within a tick: never on screen for long
        break;
    case MatchPhase::Build: {
        BuildBench& b = *m.stage().bench;
        bench.render(r, b, kHumanSeat, screen, alpha, theme, zones);
        const f32 cx = screen.x + screen.w * 0.5f;
        char line[48];
        std::snprintf(line, sizeof line, "%s %02d", s.round == 0 ? "BUILD" : "REBUILD",
                      static_cast<int>(std::ceil(s.timer)));
        fillRect(r, SDL_FRect{cx - 110.0f, screen.y + 10.0f, 220.0f, 40.0f}, Color{0.0f, 0.0f, 0.0f, 0.8f});
        centeredText(r, cx, screen.y + 18.0f, 3.0f, s.timer <= 10.0f ? theme.hazard : theme.cursor, line);
        std::snprintf(line, sizeof line, "ROUND %u/%u: %s", s.round + 1u, static_cast<unsigned>(s.rounds),
                      eventRules(s.order[s.round]).name);
        centeredText(r, cx, screen.y + 58.0f, 1.0f, theme.text, line);
        const MatchPlayer& me = m.player(kHumanSeat);
        if (me.human != 0) {
            drawButton(r, zones, SDL_FRect{screen.x + screen.w - 252.0f, screen.y + 54.0f, 236.0f, 34.0f},
                       me.ready != 0 ? "READY! (ENTER)" : "I'M READY (ENTER)", 12.0f, theme, theme.cursor,
                       me.ready != 0, MatchCommand{MatchCommandKind::Ready});
        }
        break;
    }
    case MatchPhase::Countdown:
    case MatchPhase::Play:
    case MatchPhase::Outro:
        renderEvent(m, theme, alpha, frameSeconds);
        break;
    case MatchPhase::Results:
        renderEvent(m, theme, alpha, frameSeconds);
        renderResults(r, screen, m, theme);
        break;
    case MatchPhase::Market:
        renderMarket(r, screen, m, theme, zones);
        break;
    case MatchPhase::Awards:
        renderAwards(r, screen, m, theme);
        break;
    case MatchPhase::Final:
        renderFinal(r, screen, m, theme, zones);
        break;
    case MatchPhase::Count:
        break;
    }
}

void MatchView::renderEvent(MatchFlow& m, const Theme& theme, f32 alpha, f32 frameSeconds) {
    SDL_Renderer* r = renderer;
    Arena* arena = m.stage().arena.get();
    if (arena == nullptr) {
        return;
    }
    const bool fresh = eventSerial != arena->serial;
    if (fresh) {
        eventSerial = arena->serial;
        if (event == nullptr) {
            event = std::make_unique<ArenaView>(r, *arena, screen, 24.0f);
        } else {
            event->setArena(*arena);
        }
        bannerCount = 0;
        seenSerial = ecs::singleton<MatchFeed>(m.world).serial;
        impacts.reset(ecs::singleton<EffectFeed>(m.world));
    }
    frameEvent(*event, arena->world, fresh);
    event->render(alpha, theme);
    drawEventDecor(r, *event, arena->world, theme);
    impacts.take(ecs::singleton<EffectFeed>(m.world));
    impacts.render(r, event->camera(), theme, frameSeconds);

    const MatchState& s = m.state();
    const EventRules& rules = eventRules(eventClock(arena->world).id);
    const f32 cx = screen.x + screen.w * 0.5f;
    char line[64];
    // Top bar: event name and clock.
    fillRect(r, SDL_FRect{screen.x, screen.y, screen.w, 44.0f}, Color{0.0f, 0.0f, 0.0f, 0.55f});
    drawText(r, Vec2{screen.x + 14.0f, screen.y + 12.0f}, 16.0f, theme.cursor, rules.name);
    const Mutator mutator = eventClock(arena->world).mutator;
    if (mutator != Mutator::None) {
        drawText(r, Vec2{screen.x + 14.0f + textWidth(rules.name, 16.0f) + 24.0f, screen.y + 12.0f}, 16.0f,
                 theme.hazard, kMutatorNames[static_cast<u32>(mutator)]);
    }
    std::snprintf(line, sizeof line, "ROUND %u/%u", s.round + 1u, static_cast<unsigned>(s.rounds));
    drawText(r, Vec2{screen.x + screen.w - textWidth(line, 16.0f) - 14.0f, screen.y + 12.0f}, 16.0f,
             theme.text, line);
    if (s.phase == MatchPhase::Play) {
        std::snprintf(line, sizeof line, "%d", static_cast<int>(std::ceil(s.timer)));
        centeredText(r, cx, screen.y + 6.0f, 4.0f, s.timer <= 10.0f ? theme.hazard : theme.text, line);
    }
    // Bottom bar: every seat's status.
    const f32 colW = screen.w / static_cast<f32>(m.players());
    fillRect(r, SDL_FRect{screen.x, screen.y + screen.h - 40.0f, screen.w, 40.0f},
             Color{0.0f, 0.0f, 0.0f, 0.55f});
    for (u32 p = 0; p < m.players(); ++p) {
        const Contestant* c = findContestant(arena->world, static_cast<u8>(p));
        if (c == nullptr) {
            continue;
        }
        char status[32];
        rules.describe(*c, status, sizeof status);
        std::snprintf(line, sizeof line, "%s %s", seatName(m, p), status);
        // Long statuses ("P1(BOT) LIVES 3  KO 0") would run into the next seat: shrink to fit.
        const f32 scale = hudScaleToFit(line, colW - 2.0f * kHudMargin);
        drawText(r,
                 Vec2{screen.x + static_cast<f32>(p) * colW + kHudMargin,
                      screen.y + screen.h - 20.0f - kGlyphPixels * 0.5f * scale},
                 scale * 8.0f, playerColor(theme, p), line);
    }
    // Countdown and the end.
    if (s.phase == MatchPhase::Countdown) {
        std::snprintf(line, sizeof line, "%d", static_cast<int>(std::ceil(s.timer)));
        centeredText(r, cx, screen.y + screen.h * 0.5f - 60.0f, 14.0f, theme.cursor, line);
        centeredText(r, cx, screen.y + screen.h * 0.5f + 70.0f, 2.0f, theme.text, rules.intro);
        if (mutator != Mutator::None) {
            centeredText(r, cx, screen.y + screen.h * 0.5f + 100.0f, 3.0f, theme.hazard,
                         kMutatorNames[static_cast<u32>(mutator)]);
        }
        centeredText(r, cx, screen.y + screen.h - 70.0f, 1.0f, scaleColor(theme.text, 0.85f), kDriveKeys);
    } else if (s.phase == MatchPhase::Play && eventClock(arena->world).time < 1.0f) {
        centeredText(r, cx, screen.y + screen.h * 0.5f - 60.0f, 14.0f, theme.cursor, "GO!");
    } else if (s.phase == MatchPhase::Outro) {
        centeredText(r, cx, screen.y + screen.h * 0.5f - 50.0f, 10.0f, theme.cursor, "FINISH!");
    }

    // Announcements, newest on top, each for a few seconds.
    const MatchFeed& feed = ecs::singleton<MatchFeed>(m.world);
    while (seenSerial < feed.serial) {
        ++seenSerial;
        const Announcement& a = feed.items[seenSerial % feed.items.size()];
        if (a.serial != seenSerial) {
            continue; // overwritten before we saw it
        }
        for (u32 i = static_cast<u32>(banners.size()) - 1; i > 0; --i) {
            banners[i] = banners[i - 1];
        }
        Banner& b = banners[0];
        announcementText(m, a, b.text, sizeof b.text);
        const u8 who = a.type == GameEventType::Fall && a.other != kNoPlayer ? a.other : a.player;
        b.color = who == kNoPlayer ? theme.text : playerColor(theme, who);
        b.age = 0.0f;
        bannerCount = std::min<u32>(bannerCount + 1, static_cast<u32>(banners.size()));
    }
    for (u32 i = 0; i < bannerCount; ++i) {
        Banner& b = banners[i];
        b.age += frameSeconds;
        if (b.age > kBannerSeconds) {
            continue;
        }
        const f32 fade = std::clamp((kBannerSeconds - b.age) / 0.4f, 0.0f, 1.0f);
        centeredText(r, cx, screen.y + 64.0f + static_cast<f32>(i) * 30.0f, 2.0f,
                     Color{b.color.r, b.color.g, b.color.b, fade}, b.text);
    }
}

} // namespace prosthetic::game
