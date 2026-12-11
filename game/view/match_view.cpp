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
#include "view/highlight_view.hpp"

namespace prosthetic::game {

namespace {

constexpr f32 kBannerSeconds = 2.6f;
constexpr std::array<const char*, 4> kPlaceNames{"1ST", "2ND", "3RD", "4TH"};

constexpr f32 kHudMargin = 14.0f;  // pixels between a seat's column edge and its status
constexpr f32 kGlyphPixels = 8.0f; // the debug font's glyph height at scale 1
constexpr std::array<f32, 3> kHudScales{2.0f, 1.5f, 1.0f};

Color playerColor(const Theme& theme, u32 p) {
    return theme.players[p % theme.players.size()];
}

// The largest HUD text scale at which text fits in width pixels (the smallest if none does).
f32 hudScaleToFit(const char* text, f32 width) {
    for (const f32 scale : kHudScales) {
        if (textWidth(text, scale) <= width) {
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
    drawText(r, Vec2{cx - textWidth(text, scale) * 0.5f, y}, scale, c, text);
}

void clear(SDL_Renderer* r, SDL_FRect screen, const Theme& theme) {
    fillRect(r, screen, Color{theme.background.r, theme.background.g, theme.background.b, 1.0f});
}

// ---- lobby ----

void renderLobby(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme) {
    clear(r, screen, theme);
    const f32 cx = screen.x + screen.w * 0.5f;
    centeredText(r, cx, screen.y + 70.0f, 5.0f, theme.cursor, "PROSTHETIC OLYMPICS");
    centeredText(r, cx, screen.y + 130.0f, 2.0f, theme.text, "BUILD A ROBOT. BREAK IT. WIN ANYWAY.");
    const f32 boxW = 260.0f;
    const f32 gap = 30.0f;
    const f32 x0 = cx - (boxW * 4.0f + gap * 3.0f) * 0.5f;
    for (u32 p = 0; p < m.players(); ++p) {
        const MatchPlayer& mp = m.player(p);
        const SDL_FRect box{x0 + static_cast<f32>(p) * (boxW + gap), screen.y + 220.0f, boxW, 200.0f};
        const Color c = playerColor(theme, p);
        fillRect(r, box, mp.joined != 0 ? Color{c.r, c.g, c.b, 0.25f} : Color{1.0f, 1.0f, 1.0f, 0.05f});
        char line[32];
        std::snprintf(line, sizeof line, "P%u", p + 1);
        centeredText(r, box.x + boxW * 0.5f, box.y + 30.0f, 4.0f, c, line);
        centeredText(r, box.x + boxW * 0.5f, box.y + 110.0f, 2.0f, theme.text,
                     mp.joined != 0 ? "JOINED" : "BOT");
        if (mp.joined == 0) {
            centeredText(r, box.x + boxW * 0.5f, box.y + 150.0f, 1.0f, scaleColor(theme.text, 0.7f),
                         "PRESS JUMP TO JOIN");
        }
    }
    centeredText(r, cx, screen.y + 480.0f, 2.0f, theme.cursor, "JOINED PLAYER: ACTION 1 TO START");
    centeredText(
        r, cx, screen.y + 530.0f, 1.0f, scaleColor(theme.text, 0.75f),
        "KEYS  P1: A/D W S Q E R F   P2: J/L I K U O P ;   P3: ARROWS, NUMPAD 1 2 3 0   PADS: P1-P4");
    centeredText(r, cx, screen.y + 550.0f, 1.0f, scaleColor(theme.text, 0.75f),
                 "MOVE / JUMP / PICK / ACTION 1-4. THREE EVENTS, PLACEMENT POINTS 3-2-1-0.");
}

// ---- event HUD ----

void announcementText(const Announcement& a, char* out, std::size_t size) {
    switch (a.type) {
    case GameEventType::Finish:
        std::snprintf(out, size, "P%u FINISHED #%u", a.player + 1u, static_cast<unsigned>(a.other));
        break;
    case GameEventType::Fall:
        if (a.other != kNoPlayer) {
            std::snprintf(out, size, "P%u KNOCKED OUT P%u", a.other + 1u, a.player + 1u);
        } else {
            std::snprintf(out, size, "P%u FELL", a.player + 1u);
        }
        break;
    case GameEventType::Eliminated:
        std::snprintf(out, size, "P%u IS OUT", a.player + 1u);
        break;
    case GameEventType::Goal:
        std::snprintf(out, size, "GOAL! P%u", a.player + 1u);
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
    const f32 votePoints = ecs::singleton<MatchSettings>(m.world).tuning.votePoints;
    for (u32 i = 0; i < res.ranking.count; ++i) {
        const u8 p = res.ranking.order[i];
        const f32 y = panel.y + 100.0f + static_cast<f32>(i) * 64.0f;
        std::snprintf(line, sizeof line, "%s  P%u", kPlaceNames[res.ranking.place[i]], p + 1u);
        drawText(r, Vec2{panel.x + 40.0f, y}, 3.0f, playerColor(theme, p), line);
        drawText(r, Vec2{panel.x + 300.0f, y + 6.0f}, 2.0f, theme.text, res.detail[p].data());
        if (res.votes[p] > 0) {
            std::snprintf(line, sizeof line, "+%u +%u VOTES = %u", static_cast<unsigned>(res.gains[p]),
                          static_cast<unsigned>(static_cast<f32>(res.votes[p]) * votePoints),
                          static_cast<unsigned>(m.player(p).score));
        } else {
            std::snprintf(line, sizeof line, "+%u = %u", static_cast<unsigned>(res.gains[p]),
                          static_cast<unsigned>(m.player(p).score));
        }
        drawText(r, Vec2{panel.x + 500.0f, y + 6.0f}, 2.0f, theme.cursor, line);
    }
}

void renderMarket(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme) {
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
    constexpr f32 kCardW = 240.0f;
    constexpr f32 kGap = 40.0f;
    const f32 left = cx - (kCardW * kMarketOffers + kGap * (kMarketOffers - 1)) * 0.5f;
    for (u32 o = 0; o < kMarketOffers; ++o) {
        const SDL_FRect card{left + static_cast<f32>(o) * (kCardW + kGap), screen.y + 170.0f, kCardW, 260.0f};
        const u8 owner = mk.takenBy[o];
        fillRect(r, card, Color{0.0f, 0.0f, 0.0f, owner == kNoPlayer ? 0.55f : 0.3f});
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
            std::snprintf(line, sizeof line, "P%u", owner + 1u);
            centeredText(r, card.x + card.w * 0.5f, card.y + 215.0f, 3.0f, playerColor(theme, owner), line);
        }
    }
    if (picking) {
        std::snprintf(line, sizeof line, "P%u PICKS  %d", picker + 1u, static_cast<int>(std::ceil(mk.timer)));
        centeredText(r, cx, screen.y + 470.0f, 3.0f, playerColor(theme, picker), line);
        centeredText(r, cx, screen.y + 510.0f, 1.0f, scaleColor(theme.text, 0.75f),
                     "LEFT/RIGHT CHOOSE   ACTION 1 BUY   JUMP PASS");
    } else {
        centeredText(r, cx, screen.y + 470.0f, 3.0f, theme.text, "SOLD OUT");
    }
    constexpr f32 kOrderStep = 190.0f;
    centeredText(r, cx, screen.y + 560.0f, 1.0f, scaleColor(theme.text, 0.75f), "PICKING ORDER (SCORE)");
    for (u32 i = 0; i < m.players(); ++i) {
        const u8 p = mk.order[i];
        std::snprintf(line, sizeof line, "%u. P%u (%u)", i + 1u, p + 1u,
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
        drawText(r, Vec2{cx - 380.0f, y}, 3.0f, theme.text, kAwardNames[static_cast<u32>(aw.kind)]);
        switch (aw.kind) {
        case AwardKind::FrequentFlyer:
            std::snprintf(line, sizeof line, "%.1f S IN THE AIR", static_cast<double>(aw.value));
            break;
        case AwardKind::MostBroken:
            std::snprintf(line, sizeof line, "%.0f PARTS LOST", static_cast<double>(aw.value));
            break;
        case AwardKind::BestSupporting:
            std::snprintf(line, sizeof line, "%.0f VOTES, NO WINS", static_cast<double>(aw.value));
            break;
        case AwardKind::Poltergeist:
            std::snprintf(line, sizeof line, "%.0f GHOST DROPS", static_cast<double>(aw.value));
            break;
        case AwardKind::Daredevil:
        case AwardKind::Count:
            std::snprintf(line, sizeof line, "%.0f FALLS", static_cast<double>(aw.value));
            break;
        }
        drawText(r, Vec2{cx - 380.0f, y + 34.0f}, 1.0f, scaleColor(theme.text, 0.75f), line);
        std::snprintf(line, sizeof line, "P%u  +%.0f", aw.player + 1u, static_cast<double>(points));
        drawText(r, Vec2{cx + 160.0f, y}, 4.0f, playerColor(theme, aw.player), line);
    }
}

void renderFinal(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme) {
    clear(r, screen, theme);
    const MatchState& s = m.state();
    const f32 cx = screen.x + screen.w * 0.5f;
    const auto order = m.standings();
    char line[96];
    std::snprintf(line, sizeof line, "P%u WINS!", order[0] + 1u);
    centeredText(r, cx, screen.y + 60.0f, 6.0f, playerColor(theme, order[0]), line);
    centeredText(r, cx, screen.y + 140.0f, 2.0f, theme.text, "FINAL STANDINGS");
    f32 x = cx - 300.0f;
    for (u32 round = 0; round < s.rounds; ++round) {
        std::snprintf(line, sizeof line, "%.6s", eventRules(s.order[round]).name);
        drawText(r, Vec2{x + 250.0f + static_cast<f32>(round) * 90.0f, screen.y + 190.0f}, 1.0f,
                 scaleColor(theme.text, 0.7f), line);
    }
    for (u32 place = 0; place < m.players(); ++place) {
        const u8 p = order[place];
        const f32 y = screen.y + 220.0f + static_cast<f32>(place) * 70.0f;
        std::snprintf(line, sizeof line, "%s  P%u", kPlaceNames[place], p + 1u);
        drawText(r, Vec2{x, y}, 3.0f, playerColor(theme, p), line);
        for (u32 round = 0; round < s.rounds; ++round) {
            std::snprintf(line, sizeof line, "+%u",
                          static_cast<unsigned>(s.results[round].gains[p] + s.results[round].votes[p]));
            drawText(r, Vec2{x + 250.0f + static_cast<f32>(round) * 90.0f, y + 6.0f}, 2.0f, theme.text, line);
        }
        u32 titles = 0;
        const AwardState& awards = ecs::singleton<AwardState>(m.world);
        for (u32 i = 0; i < awards.count; ++i) {
            titles += awards.awards[i].player == p ? 1u : 0u;
        }
        if (titles > 0) {
            std::snprintf(line, sizeof line, "+%u AWD", titles);
            drawText(r, Vec2{x + 250.0f + static_cast<f32>(s.rounds) * 90.0f, y + 6.0f}, 2.0f, theme.cursor,
                     line);
        }
        std::snprintf(line, sizeof line, "%u", static_cast<unsigned>(m.player(p).score));
        drawText(r, Vec2{x + 250.0f + static_cast<f32>(s.rounds + 1) * 90.0f + 40.0f, y}, 3.0f, theme.cursor,
                 line);
    }
    centeredText(r, cx, screen.y + screen.h - 60.0f, 1.0f, scaleColor(theme.text, 0.7f),
                 "ACTION 1: BACK TO THE LOBBY");
}

} // namespace

void BenchPanes::render(SDL_Renderer* r, BuildBench& b, u32 players, SDL_FRect area, f32 alpha,
                        const Theme& theme) {
    for (u32 p = 0; p < players && p < views.size(); ++p) {
        const SDL_FRect pane{area.x + static_cast<f32>(p % 2) * area.w * 0.5f,
                             area.y + static_cast<f32>(p / 2) * area.h * 0.5f, area.w * 0.5f, area.h * 0.5f};
        Arena& arena = *b.world.get<BenchSandbox>(b.playerEntity(p))->arena;
        const bool rebind = boundSerial[p] != arena.serial;
        boundSerial[p] = arena.serial;
        if (views[p] == nullptr) {
            views[p] = std::make_unique<ArenaView>(r, arena, pane, 34.0f);
        } else if (rebind) {
            views[p]->setArena(arena);
            views[p]->setPane(pane, 34.0f);
        }
        views[p]->follow(b.world.get<BenchSandbox>(b.playerEntity(p))->rig, Vec2{0.0f, 1.5f});
        views[p]->render(alpha, theme);
        drawBenchOverlay(r, *views[p], b, p, theme);
    }
    fillRect(r, SDL_FRect{area.x + area.w * 0.5f - 1.0f, area.y, 2.0f, area.h},
             Color{0.0f, 0.0f, 0.0f, 1.0f});
    fillRect(r, SDL_FRect{area.x, area.y + area.h * 0.5f - 1.0f, area.w, 2.0f},
             Color{0.0f, 0.0f, 0.0f, 1.0f});
}

MatchView::MatchView(SDL_Renderer* r, f32 width, f32 height)
    : renderer(r), screen{0.0f, 0.0f, width, height} {}

void MatchView::render(MatchFlow& m, const Theme& theme, const Captions& captions, f32 alpha,
                       f32 frameSeconds) {
    SDL_Renderer* r = renderer;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const MatchState& s = m.state();
    switch (s.phase) {
    case MatchPhase::Lobby:
        renderLobby(r, screen, m, theme);
        break;
    case MatchPhase::Build: {
        BuildBench& b = *m.stage().bench;
        bench.render(r, b, m.players(), screen, alpha, theme);
        const f32 cx = screen.x + screen.w * 0.5f;
        char line[48];
        std::snprintf(line, sizeof line, "%s %02d", s.round == 0 ? "BUILD" : "REBUILD",
                      static_cast<int>(std::ceil(s.timer)));
        fillRect(r, SDL_FRect{cx - 110.0f, screen.y + screen.h * 0.5f - 20.0f, 220.0f, 40.0f},
                 Color{0.0f, 0.0f, 0.0f, 0.8f});
        centeredText(r, cx, screen.y + screen.h * 0.5f - 12.0f, 3.0f, theme.cursor, line);
        for (u32 p = 0; p < m.players(); ++p) {
            const MatchPlayer& mp = m.player(p);
            const f32 px = screen.x + static_cast<f32>(p % 2) * screen.w * 0.5f;
            const f32 py = screen.y + static_cast<f32>(p / 2) * screen.h * 0.5f;
            const char* tag = mp.human == 0 ? "BOT" : (mp.ready != 0 ? "READY" : "DRIVE + ^ = READY");
            drawText(r, Vec2{px + screen.w * 0.5f - textWidth(tag, 1.0f) - 10.0f, py + 32.0f}, 1.0f,
                     mp.ready != 0 ? theme.cursor : theme.text, tag);
        }
        break;
    }
    case MatchPhase::Countdown:
    case MatchPhase::Play:
    case MatchPhase::Outro:
        renderEvent(m, theme, alpha, frameSeconds);
        break;
    case MatchPhase::Highlights:
        drawHighlights(r, screen, m, theme, captions);
        break;
    case MatchPhase::Results:
        renderEvent(m, theme, alpha, frameSeconds);
        renderResults(r, screen, m, theme);
        break;
    case MatchPhase::Market:
        renderMarket(r, screen, m, theme);
        break;
    case MatchPhase::Awards:
        renderAwards(r, screen, m, theme);
        break;
    case MatchPhase::Final:
        renderFinal(r, screen, m, theme);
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
    }
    frameEvent(*event, arena->world, fresh);
    event->render(alpha, theme);
    drawEventDecor(r, *event, arena->world, theme);

    const MatchState& s = m.state();
    const EventRules& rules = eventRules(eventClock(arena->world).id);
    const f32 cx = screen.x + screen.w * 0.5f;
    char line[64];
    // Top bar: event name and clock.
    fillRect(r, SDL_FRect{screen.x, screen.y, screen.w, 44.0f}, Color{0.0f, 0.0f, 0.0f, 0.55f});
    drawText(r, Vec2{screen.x + 14.0f, screen.y + 12.0f}, 2.0f, theme.cursor, rules.name);
    const Mutator mutator = eventClock(arena->world).mutator;
    if (mutator != Mutator::None) {
        drawText(r, Vec2{screen.x + 14.0f + textWidth(rules.name, 2.0f) + 24.0f, screen.y + 12.0f}, 2.0f,
                 theme.hazard, kMutatorNames[static_cast<u32>(mutator)]);
    }
    std::snprintf(line, sizeof line, "ROUND %u/%u", s.round + 1u, static_cast<unsigned>(s.rounds));
    drawText(r, Vec2{screen.x + screen.w - textWidth(line, 2.0f) - 14.0f, screen.y + 12.0f}, 2.0f, theme.text,
             line);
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
        std::snprintf(line, sizeof line, "P%u%s %s", p + 1u, m.player(p).human == 0 ? "(BOT)" : "", status);
        // Long statuses ("P1(BOT) LIVES 3  KO 0") would run into the next seat: shrink to fit.
        const f32 scale = hudScaleToFit(line, colW - 2.0f * kHudMargin);
        drawText(r,
                 Vec2{screen.x + static_cast<f32>(p) * colW + kHudMargin,
                      screen.y + screen.h - 20.0f - kGlyphPixels * 0.5f * scale},
                 scale, playerColor(theme, p), line);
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
        announcementText(a, b.text, sizeof b.text);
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
