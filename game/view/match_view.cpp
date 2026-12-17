#include "view/match_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

#include "arena/event_arena.hpp"
#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "event/ghosts.hpp"
#include "parts/part_catalog.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_components.hpp"
#include "view/craft.hpp"
#include "view/draw2d.hpp"
#include "view/labels.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kBannerSeconds = 2.6f;
constexpr f32 kHudPx = 20.0f;      // HUD text
constexpr f32 kStatusH = 46.0f;    // a seat's status card along the bottom
constexpr f32 kTopStripH = 50.0f;  // the tape strip along the top of an event
constexpr f32 kKeyHintPx = 16.0f;  // the key line shown during play
constexpr f32 kPointerLift = 1.7f; // metres above the player's core where the "你" tag points
constexpr f32 kBigNumberPx = 150.0f;

f32 textBlockHeight(std::string_view text, f32 px) {
    return px * (1.0f + kTextLineSpacing * static_cast<f32>(std::count(text.begin(), text.end(), '\n')));
}

Color playerColor(const Theme& theme, u32 p) {
    return theme.players[p % theme.players.size()];
}

Vec2 centreOf(SDL_FRect r) {
    return Vec2{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
}

// How the screen names a seat: the person is 你, the others are numbered computers.
const char* seatName(MatchFlow& m, u32 p) {
    return seatLabel(p < m.players() && m.player(p).human != 0, p, m.people());
}

void fillRect(SDL_Renderer* r, SDL_FRect rect, Color c) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r, &rect);
}

// Big text with a white sticker edge, centred on x with its top at y.
void stickerText(SDL_Renderer* r, Vec2 at, f32 px, Color color, std::string_view text, const Theme& theme,
                 f32 angle = 0.0f) {
    drawOutlinedText(r, at, px, color, theme.outline, text, TextAlign::Center, angle);
}

// A tape strip across the top of the screen with a title on the left and a note on the right.
void topStrip(SDL_Renderer* r, SDL_FRect screen, std::string_view title, std::string_view note,
              const Theme& theme) {
    drawTape(r, Vec2{screen.x + screen.w * 0.5f, screen.y + 30.0f}, Vec2{screen.w - 24.0f, 46.0f}, 0.0f,
             theme);
    drawText(r, Vec2{screen.x + 32.0f, screen.y + 15.0f}, 26.0f, theme.text, title);
    drawText(r, Vec2{screen.x + screen.w - 32.0f, screen.y + 18.0f}, 20.0f, theme.textSoft, note,
             TextAlign::Right);
}

// "第 1 輪／共 3 輪"
std::string roundLine(const MatchState& s) {
    char line[48];
    std::snprintf(line, sizeof line, "第 %u 輪／共 %u 輪", s.round + 1u, static_cast<unsigned>(s.rounds));
    return line;
}

// "第 1 名"
std::string placeLine(u32 place) {
    char line[16];
    std::snprintf(line, sizeof line, "第 %u 名", place + 1u);
    return line;
}

const char* rankingRule(EventId id) {
    switch (id) {
    case EventId::Bridge:
    case EventId::Hill:
        return "先比完賽時間；未完賽比最遠進度";
    case EventId::Ring:
        return "先比是否出局，再比剩餘命數、撞下次數；越晚出局越前面";
    case EventId::Heist:
        return "先比進球數，同分比較最後碰到皇冠的累計時間";
    case EventId::Sumo:
        return "先比是否出局，再比命數、撞下次數、離圈邊距離；越晚出局越前面";
    case EventId::Count:
        return "";
    }
    return "";
}

void announcementText(MatchFlow& m, const Announcement& a, char* out, std::size_t size) {
    const bool knocked = a.type == GameEventType::Fall && a.other != kNoPlayer;
    announcementLine(a.type, a.player == kNoPlayer ? "" : seatName(m, a.player),
                     knocked ? seatName(m, a.other) : "", a.other, out, size, a.trap != 0);
}

// The title a screen change shows, or "" for changes that need none.
std::string transitionTitle(MatchFlow& m, MatchPhase phase) {
    const MatchState& s = m.state();
    switch (phase) {
    case MatchPhase::Brief:
        return roundLine(s);
    case MatchPhase::Build:
        return "開始組裝！";
    case MatchPhase::Countdown:
        return eventText(s.order[s.round < kMaxRounds ? s.round : 0u]).title;
    case MatchPhase::Market:
        return "零件市集";
    case MatchPhase::Awards:
        return "頒獎時間";
    case MatchPhase::Final:
        return "最後排名";
    case MatchPhase::Highlight:
        return "精彩重播";
    case MatchPhase::Lobby:
    case MatchPhase::Play:
    case MatchPhase::Outro:
    case MatchPhase::Results:
    case MatchPhase::Count:
        break;
    }
    return {};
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
                 ready >= 1.0f ? theme.cursor : withAlpha(theme.text, 0.5f));
    });
}

void drawEventDecor(SDL_Renderer* r, ArenaView& view, ecs::World& arena, const Theme& theme) {
    drawGhosts(r, view, arena, theme);
    const EventClock& clock = eventClock(arena);
    switch (clock.id) {
    case EventId::Bridge:
    case EventId::Hill: {
        // A chequered finish band and paper flags on the checkpoints.
        const RaceCourse course = raceCourse(clock.id);
        for (int i = 0; i < 10; ++i) {
            const Vec2 a = view.toScreen(Vec2{course.finishX, course.finishY + static_cast<f32>(i) * 0.5f});
            const Vec2 b =
                view.toScreen(Vec2{course.finishX + 0.5f, course.finishY + static_cast<f32>(i + 1) * 0.5f});
            fillRect(r, SDL_FRect{a.x, b.y, b.x - a.x, a.y - b.y}, i % 2 == 0 ? theme.paper : theme.text);
        }
        for (u32 i = 1; i < course.count; ++i) {
            const Vec2 base = course.checkpoints[i] + Vec2{-2.0f, 0.0f};
            const Vec2 foot = view.toScreen(base);
            const Vec2 top = view.toScreen(base + Vec2{0.0f, 2.2f});
            drawLine(r, foot, top, 3.0f, theme.textSoft);
            const std::array<Vec2, 3> flag{top, view.toScreen(base + Vec2{0.9f, 1.9f}),
                                           view.toScreen(base + Vec2{0.0f, 1.6f})};
            fillConvex(r, flag, theme.hazard);
        }
        break;
    }
    case EventId::Heist: {
        const HeistTuning& h = ecs::singleton<ActiveTuning>(arena).value.levels.heist;
        for (const f32 side : {-1.0f, 1.0f}) {
            const Vec2 a = view.toScreen(Vec2{side * h.goalLine, h.goalTop});
            const Vec2 b = view.toScreen(Vec2{side * 19.5f, 0.0f});
            const SDL_FRect zone{std::min(a.x, b.x), a.y, std::fabs(b.x - a.x), b.y - a.y};
            fillRect(r, zone, withAlpha(theme.cursor, 0.48f));
            const f32 labelPx = std::min(20.0f, zone.w * 0.34f);
            drawOutlinedText(r, Vec2{zone.x + zone.w * 0.5f, zone.y + 8.0f}, labelPx, theme.text, theme.paper,
                             "球門", TextAlign::Center);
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
            fillRect(r, SDL_FRect{a.x, a.y, b.x - a.x, b.y - a.y}, theme.paper);
        }
        break;
    }
    case EventId::Count:
        break;
    }
}

namespace {

// A fixed-arena event's whole field, grown to take in every rig still in play: one flung high by
// the spin arm or past the edge stays on screen until it drops below the floor and is out.
void frameField(ArenaView& view, ecs::World& arena, Vec2 lo, Vec2 hi, bool snap) {
    const f32 floorY = lo.y + 1.0f; // below this a rig is falling out: let it go
    arena.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        const std::optional<Vec2> p = arena.alive(c.rig) ? view.smoothPosition(c.rig) : std::nullopt;
        if (p && p->y > floorY) {
            lo.x = std::min(lo.x, p->x - 2.0f);
            hi.x = std::max(hi.x, p->x + 2.0f);
            hi.y = std::max(hi.y, p->y + 2.5f);
        }
    });
    view.frame(lo, hi, 8.0f, 60.0f, snap);
}

} // namespace

void frameEvent(ArenaView& view, ecs::World& arena, bool snap, std::optional<u8> focus) {
    const EventId id = eventClock(arena).id;
    if (id == EventId::Ring) {
        frameField(view, arena, Vec2{-12.5f, -3.0f}, Vec2{12.5f, 9.5f}, snap);
        return;
    }
    if (id == EventId::Sumo) {
        frameField(view, arena, Vec2{-10.0f, -3.0f}, Vec2{10.0f, 8.0f}, snap);
        return;
    }
    if (id == EventId::Heist) {
        frameField(view, arena, Vec2{-20.0f, -1.0f}, Vec2{20.0f, 14.6f}, snap);
        return;
    }
    Vec2 lo{1e9f, 1e9f};
    Vec2 hi{-1e9f, -1e9f};
    constexpr f32 kFocusReach = 20.0f; // metres either side of the focus rig still framed
    std::optional<f32> focusX;
    if (focus) {
        const Contestant* mine = findContestant(arena, *focus);
        if (const std::optional<Vec2> p =
                mine != nullptr && arena.alive(mine->rig) ? view.smoothPosition(mine->rig) : std::nullopt) {
            focusX = p->x;
        }
    }
    // Where the rigs are drawn this frame, not where the last tick left them: framing on tick
    // positions moves the camera in steps whenever a frame runs zero or two ticks.
    arena.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (const std::optional<Vec2> p = arena.alive(c.rig) ? view.smoothPosition(c.rig) : std::nullopt) {
            if (focusX && std::fabs(p->x - *focusX) > kFocusReach) {
                return; // far ahead or behind: the edge of the screen is enough
            }
            lo = Vec2{std::min(lo.x, p->x), std::min(lo.y, p->y)};
            hi = Vec2{std::max(hi.x, p->x), std::max(hi.y, p->y)};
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

// Round results on a notebook page over the finished event.
void renderResults(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme) {
    const MatchState& s = m.state();
    const RoundResult& res = s.results[s.round];
    const Vec2 c = centreOf(screen) + Vec2{0.0f, 20.0f};
    const f32 angle = tilt(s.round + 21u, 1.2f);
    constexpr f32 kW = 760.0f;
    constexpr f32 kH = 440.0f;
    drawNotebook(r, c, Vec2{kW, kH}, angle, 110.0f, 70.0f, theme);
    drawTape(r, onCard(c, angle, Vec2{0.0f, -kH * 0.5f}), Vec2{160.0f, 34.0f}, angle + 0.05f, theme);
    const auto at = [&](f32 x, f32 y) { return onCard(c, angle, Vec2{-kW * 0.5f + x, -kH * 0.5f + y}); };
    char line[96];
    std::snprintf(line, sizeof line, "%s　成績", eventText(res.id).title);
    drawText(r, at(60.0f, 34.0f), 34.0f, theme.text, line, TextAlign::Left, angle);
    drawText(r, at(kW - 40.0f, 44.0f), 20.0f, theme.textSoft, roundLine(s), TextAlign::Right, angle);
    drawText(r, at(60.0f, 80.0f), 18.0f, theme.textSoft, rankingRule(res.id), TextAlign::Left, angle);
    Arena* arena = m.stage().arena.get();
    for (u32 i = 0; i < res.ranking.count; ++i) {
        const u8 p = res.ranking.order[i];
        const f32 y = 126.0f + static_cast<f32>(i) * 70.0f;
        drawText(r, at(60.0f, y), 28.0f, theme.hazard, placeLine(res.ranking.place[i]), TextAlign::Left,
                 angle);
        fillDisc(r, at(166.0f, y + 17.0f), 5.0f, playerColor(theme, p));
        drawText(r, at(180.0f, y), 28.0f, theme.text, seatName(m, p), TextAlign::Left, angle);
        // The finished event is still there to ask; the recorded line is the fallback.
        char status[48];
        const Contestant* seat = arena != nullptr ? findContestant(arena->world, p) : nullptr;
        if (seat != nullptr && res.id == EventId::Heist) {
            std::snprintf(status, sizeof status, "進球 %u　皇冠 %.1f 秒", static_cast<unsigned>(seat->goals),
                          static_cast<double>(seat->holdTime));
        } else if (seat != nullptr && res.id == EventId::Sumo && seat->eliminated == 0) {
            std::snprintf(status, sizeof status, "%u 命　撞下 %u　離圈邊 %.1f",
                          static_cast<unsigned>(seat->lives), static_cast<unsigned>(seat->kos),
                          static_cast<double>(seat->edgeRoom));
        } else if (seat != nullptr) {
            statusLine(res.id, *seat, status, sizeof status);
        } else {
            std::snprintf(status, sizeof status, "%s", res.detail[p].data());
        }
        drawText(r, at(330.0f, y + 6.0f), 20.0f, theme.textSoft, status, TextAlign::Left, angle);
        if (const std::string note = designNoteText(res.notes[p]); !note.empty()) {
            drawText(r, at(330.0f, y + 32.0f), 16.0f, theme.hazard, note, TextAlign::Left, angle);
        }
        std::snprintf(line, sizeof line, "+%u 分　共 %u 分", static_cast<unsigned>(res.gains[p]),
                      static_cast<unsigned>(m.player(p).score));
        drawText(r, at(kW - 40.0f, y + 4.0f), 22.0f, theme.text, line, TextAlign::Right, angle);
    }
}

void renderMarket(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme, ClickZones& zones) {
    drawKraft(r, screen, theme);
    const MarketState& mk = ecs::singleton<MarketState>(m.world);
    const Tuning& t = ecs::singleton<MatchSettings>(m.world).tuning;
    const MatchState& s = m.state();
    const f32 cx = screen.x + screen.w * 0.5f;
    char line[128];
    if (t.market.discount >= 1.0f) {
        std::snprintf(line, sizeof line, "下一次組裝時，第一個這種零件不用錢。分數最低的先挑。");
    } else {
        std::snprintf(line, sizeof line, "下一次組裝時，買的第一個這種零件打 %.0f 折。分數最低的先挑。",
                      static_cast<double>((1.0f - t.market.discount) * 10.0f));
    }
    const std::string next = std::string("下輪：") + eventText(s.order[s.round]).title + "　" + roundLine(s);
    topStrip(r, screen, "零件市集", next, theme);
    drawText(r, Vec2{cx, screen.y + 74.0f}, 20.0f, theme.textSoft, line, TextAlign::Center);
    const bool picking = mk.turn < m.players();
    const u8 picker = picking ? mk.order[mk.turn] : kNoPlayer;
    const bool mine = picking && m.player(picker).human != 0;
    constexpr f32 kCardW = 250.0f;
    constexpr f32 kCardH = 308.0f;
    constexpr f32 kGap = 30.0f;
    constexpr f32 kOffers = static_cast<f32>(kMarketOffers);
    const f32 left = cx - (kCardW * kOffers + kGap * (kOffers - 1.0f)) * 0.5f;
    for (u32 o = 0; o < kMarketOffers; ++o) {
        const SDL_FRect card{left + static_cast<f32>(o) * (kCardW + kGap), screen.y + 120.0f, kCardW, kCardH};
        const u8 owner = mk.takenBy[o];
        const bool open = owner == kNoPlayer;
        const bool hover = mine && open && zones.hovered(card);
        const bool pointed = picking && o == mk.cursor;
        const f32 rise = hover || pointed ? 4.0f : 0.0f;
        const Vec2 c = centreOf(card) - Vec2{0.0f, rise};
        const f32 angle = tilt(o * 5u + 3u, 2.0f);
        drawCard(r, c, Vec2{card.w, card.h}, angle, open ? theme.paper : withAlpha(theme.paper, 0.55f), theme,
                 3.0f + rise);
        if (pointed) {
            drawPin(r, onCard(c, angle, Vec2{0.0f, -card.h * 0.5f + 12.0f}), theme);
        }
        if (mine && open) {
            zones.add(card, MatchCommand{MatchCommandKind::Buy, static_cast<u8>(o)});
        }
        const PartType type = mk.offers[o];
        drawPartIcon(r, type, SDL_FRect{card.x + 40.0f, card.y + 30.0f - rise, card.w - 80.0f, 110.0f},
                     open ? theme.button : theme.debris, theme);
        drawText(r, onCard(c, angle, Vec2{0.0f, 10.0f}), 32.0f, theme.text, partName(type), TextAlign::Center,
                 angle);
        const f32 cost = partStats(t, type).cost;
        const f32 price = cost * (1.0f - t.market.discount);
        if (price <= 0.0f) {
            std::snprintf(line, sizeof line, "可省 %g 預算", static_cast<double>(cost));
        } else {
            std::snprintf(line, sizeof line, "原價 %g → %g", static_cast<double>(cost),
                          static_cast<double>(price));
        }
        drawText(r, onCard(c, angle, Vec2{0.0f, 48.0f}), 20.0f, theme.textSoft, line, TextAlign::Center,
                 angle);
        constexpr f32 kBlurbPx = 16.0f;
        drawText(r, onCard(c, angle, Vec2{0.0f, 77.0f}), kBlurbPx, open ? theme.text : theme.textSoft,
                 wrapText(partBlurb(type), kBlurbPx, card.w - 32.0f), TextAlign::Center, angle);
        if (!open) {
            drawCard(r, onCard(c, angle, Vec2{0.0f, 132.0f}), Vec2{150.0f, 28.0f}, angle - 0.07f,
                     playerColor(theme, owner), theme, 2.0f);
            std::snprintf(line, sizeof line, "%s 已選", seatName(m, owner));
            drawText(r, onCard(c, angle, Vec2{0.0f, 121.0f}), 17.0f, theme.text, line, TextAlign::Center,
                     angle - 0.07f);
        }
    }
    const f32 y = screen.y + 440.0f;
    if (mine) {
        std::snprintf(line, sizeof line, "輪到你選優惠　%d 秒", static_cast<int>(std::ceil(mk.timer)));
        drawText(r, Vec2{cx, y}, 30.0f, theme.text, line, TextAlign::Center);
        drawButton(r, zones, SDL_FRect{cx - 100.0f, y + 46.0f, 200.0f, 44.0f}, "跳過", 22.0f, theme,
                   theme.hazard, false, MatchCommand{MatchCommandKind::Pass});
        drawText(r, Vec2{cx, y + 100.0f}, 17.0f, theme.textSoft,
                 "點卡片選取（或 A D 切換、J 確定、空白鍵跳過）", TextAlign::Center);
        drawText(r, Vec2{cx, y + 124.0f}, 17.0f, theme.textSoft, "時間到會自動選取有圖釘的卡片",
                 TextAlign::Center);
    } else if (picking) {
        std::snprintf(line, sizeof line, "%s 正在挑選　%d 秒", seatName(m, picker),
                      static_cast<int>(std::ceil(mk.timer)));
        drawText(r, Vec2{cx, y + 10.0f}, 30.0f, theme.text, line, TextAlign::Center);
    } else {
        drawText(r, Vec2{cx, y + 10.0f}, 30.0f, theme.text, "挑選結束", TextAlign::Center);
    }
    constexpr f32 kOrderStep = 220.0f;
    drawText(r, Vec2{cx, screen.y + 590.0f}, 18.0f, theme.textSoft, "挑選順序（目前分數）",
             TextAlign::Center);
    for (u32 i = 0; i < m.players(); ++i) {
        const u8 p = mk.order[i];
        std::snprintf(line, sizeof line, "%u. %s（%u 分）", i + 1u, seatName(m, p),
                      static_cast<unsigned>(m.player(p).score));
        const f32 slot = cx + (static_cast<f32>(i) - static_cast<f32>(m.players() - 1) * 0.5f) * kOrderStep;
        const f32 width = textWidth(line, 20.0f);
        fillDisc(r, Vec2{slot - width * 0.5f - 8.0f, screen.y + 636.0f}, 4.0f, playerColor(theme, p));
        drawText(r, Vec2{slot + 4.0f, screen.y + 624.0f}, 20.0f, theme.text, line, TextAlign::Center);
    }
}

void renderAwards(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme) {
    drawKraft(r, screen, theme);
    topStrip(r, screen, "頒獎時間",
             m.player(kHumanSeat).human != 0 ? "最會出糗的也有獎　Enter 快轉" : "最會出糗的也有獎", theme);
    const AwardState& a = ecs::singleton<AwardState>(m.world);
    const f32 points = ecs::singleton<MatchSettings>(m.world).tuning.awardPoints;
    const f32 cx = screen.x + screen.w * 0.5f;
    char line[96];
    for (u32 i = 0; i < a.count; ++i) {
        if (a.time < static_cast<f32>(i) * kAwardRevealSeconds) {
            break;
        }
        const Award& aw = a.awards[i];
        const Vec2 c{cx, screen.y + 130.0f + static_cast<f32>(i) * 112.0f};
        const f32 angle = tilt(i * 9u + 2u, 1.5f);
        drawCard(r, c, Vec2{820.0f, 96.0f}, angle, theme.paper, theme, 4.0f);
        drawStar(r, onCard(c, angle, Vec2{-370.0f, 0.0f}), 30.0f, angle, theme.sticky, theme);
        drawText(r, onCard(c, angle, Vec2{-320.0f, -36.0f}), 32.0f, theme.text, awardTitle(aw.kind),
                 TextAlign::Left, angle);
        awardDetail(aw.kind, aw.value, line, sizeof line);
        drawText(r, onCard(c, angle, Vec2{-320.0f, 6.0f}), 20.0f, theme.textSoft, line, TextAlign::Left,
                 angle);
        std::snprintf(line, sizeof line, "%s　+%.0f 分", seatName(m, aw.player), static_cast<double>(points));
        drawText(r, onCard(c, angle, Vec2{380.0f, -22.0f}), 34.0f, playerColor(theme, aw.player), line,
                 TextAlign::Right, angle);
    }
}

void renderFinal(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme, ClickZones& zones) {
    drawKraft(r, screen, theme);
    const MatchState& s = m.state();
    const f32 cx = screen.x + screen.w * 0.5f;
    const Ranking standing = m.standings();
    const auto& order = standing.order;
    u32 winners = 0;
    bool humanWon = false;
    for (u32 i = 0; i < standing.count && standing.place[i] == 0; ++i) {
        ++winners;
        humanWon = humanWon || m.player(order[i]).human != 0;
    }
    char line[96];
    if (winners > 1 && humanWon && m.people() == 1) {
        std::snprintf(line, sizeof line, "你並列第一！");
    } else if (winners > 1) {
        std::snprintf(line, sizeof line, "%u 人並列第一！", winners);
    } else if (humanWon && m.people() == 1) {
        std::snprintf(line, sizeof line, "你贏了！");
    } else {
        std::snprintf(line, sizeof line, "%s 贏了！", seatName(m, order[0]));
    }
    const u8 headline = [&] {
        for (u32 i = 0; i < winners; ++i) {
            if (m.player(order[i]).human != 0) {
                return order[i];
            }
        }
        return order[0];
    }();
    stickerText(r, Vec2{cx, screen.y + 30.0f}, 72.0f, playerColor(theme, headline), line, theme,
                tilt(5u, 2.0f));
    if (s.botsOnly == 0 && !humanWon) {
        const auto you = std::find(order.begin(), order.begin() + standing.count, kHumanSeat);
        if (you != order.begin() + standing.count) {
            const auto row = static_cast<std::size_t>(you - order.begin());
            std::snprintf(line, sizeof line, "你是第 %u 名", static_cast<unsigned>(standing.place[row]) + 1u);
            drawText(r, Vec2{cx, screen.y + 119.0f}, 24.0f, theme.text, line, TextAlign::Center);
        }
    }
    drawText(r, Vec2{cx, screen.y + 151.0f}, 17.0f, theme.textSoft,
             "總分相同時，比各輪比賽得分；仍相同就並列", TextAlign::Center);
    const Vec2 c{cx, screen.y + 390.0f};
    constexpr f32 kW = 900.0f;
    constexpr f32 kH = 420.0f;
    drawNotebook(r, c, Vec2{kW, kH}, 0.0f, 80.0f, 70.0f, theme);
    const f32 x = c.x - kW * 0.5f + 50.0f;
    const f32 top = c.y - kH * 0.5f;
    constexpr f32 kRoundCol = 258.0f;
    constexpr f32 kRoundStep = 108.0f;
    drawText(r, Vec2{x, top + 30.0f}, 24.0f, theme.text, "最後排名");
    for (u32 round = 0; round < s.rounds; ++round) {
        drawText(r, Vec2{x + kRoundCol + static_cast<f32>(round) * kRoundStep, top + 36.0f}, 18.0f,
                 theme.textSoft, eventText(s.order[round]).title);
    }
    drawText(r, Vec2{x + kRoundCol + static_cast<f32>(s.rounds) * kRoundStep, top + 36.0f}, 18.0f,
             theme.textSoft, "獎");
    for (u32 place = 0; place < m.players(); ++place) {
        const u8 p = order[place];
        const f32 y = top + 94.0f + static_cast<f32>(place) * 70.0f;
        if (m.player(p).human != 0) {
            fillRect(r, SDL_FRect{x - 12.0f, y - 7.0f, kW - 70.0f, 46.0f}, withAlpha(theme.sticky, 0.68f));
        }
        drawText(r, Vec2{x, y}, 28.0f, theme.hazard, placeLine(standing.place[place]));
        fillDisc(r, Vec2{x + 105.0f, y + 16.0f}, 5.0f, playerColor(theme, p));
        drawText(r, Vec2{x + 120.0f, y}, 28.0f, theme.text, seatName(m, p));
        for (u32 round = 0; round < s.rounds; ++round) {
            std::snprintf(line, sizeof line, "+%u", static_cast<unsigned>(s.results[round].gains[p]));
            drawText(r, Vec2{x + kRoundCol + static_cast<f32>(round) * kRoundStep, y + 4.0f}, 22.0f,
                     theme.text, line);
        }
        u32 titles = 0;
        const AwardState& awards = ecs::singleton<AwardState>(m.world);
        for (u32 i = 0; i < awards.count; ++i) {
            titles += awards.awards[i].player == p ? 1u : 0u;
        }
        std::snprintf(line, sizeof line, "%u", titles);
        drawText(r, Vec2{x + kRoundCol + static_cast<f32>(s.rounds) * kRoundStep, y + 4.0f}, 22.0f,
                 theme.text, line);
        std::snprintf(line, sizeof line, "%u 分", static_cast<unsigned>(m.player(p).score));
        drawText(r, Vec2{c.x + kW * 0.5f - 40.0f, y}, 28.0f, theme.text, line, TextAlign::Right);
    }
    if (s.botsOnly == 0) {
        drawButton(r, zones, SDL_FRect{cx - 150.0f, screen.y + screen.h - 80.0f, 300.0f, 54.0f},
                   "再玩一次（Enter）", 24.0f, theme, theme.button, true,
                   MatchCommand{MatchCommandKind::Continue});
    }
}

} // namespace

MatchView::MatchView(SDL_Renderer* r, f32 width, f32 height)
    : renderer(r), screen{0.0f, 0.0f, width, height} {}

void MatchView::render(MatchFlow& m, const Theme& theme, f32 alpha, f32 frameSeconds) {
    SDL_Renderer* r = renderer;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    zones.clear();
    const MatchState& s = m.state();
    if (s.phase != shownPhase) {
        const std::string title = transitionTitle(m, s.phase);
        if (!title.empty() && shownPhase != MatchPhase::Count) {
            transition.start(title);
        }
        shownPhase = s.phase;
    }
    switch (s.phase) {
    case MatchPhase::Lobby:
        drawKraft(r, screen, theme); // passed through within a tick: never on screen for long
        break;
    case MatchPhase::Brief:
        brief.render(r, m, screen, theme, zones);
        break;
    case MatchPhase::Build: {
        BuildBench& b = *m.stage().bench;
        BenchHeader header;
        header.title = roundLine(s) + "　" + eventText(s.order[s.round < kMaxRounds ? s.round : 0u]).title;
        header.match = m.people() > 0;
        if (m.people() > 1) {
            header.title = std::string("輪到 ") + seatName(m, m.screenSeat()) + " 組裝　" + header.title;
        }
        const Tuning& t = ecs::singleton<MatchSettings>(m.world).tuning;
        const f32 limit = s.round == 0 ? t.durations.build : t.durations.rebuild;
        header.secondsLeft = limit > 0.0f ? std::max(s.timer, 0.01f) : 0.0f;
        bench.render(r, b, m.screenSeat(), screen, alpha, theme, zones, header);
        break;
    }
    case MatchPhase::Countdown:
    case MatchPhase::Play:
    case MatchPhase::Outro:
        renderEvent(m, theme, alpha, frameSeconds);
        break;
    case MatchPhase::Highlight:
        highlight.render(r, m, screen, theme, frameSeconds);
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
    if (transition.active()) {
        zones.clear(); // nothing under the sheet can be clicked
        transition.draw(r, screen, theme, frameSeconds);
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
    event->sync(alpha, frameSeconds);
    // One person: the camera keeps them in view. Several (or none): it frames everyone.
    frameEvent(*event, arena->world, fresh, m.people() == 1 ? std::optional<u8>{kHumanSeat} : std::nullopt);
    event->render(alpha, theme);
    drawEventDecor(r, *event, arena->world, theme);
    impacts.take(ecs::singleton<EffectFeed>(m.world));
    impacts.render(r, event->camera(), theme, frameSeconds);

    const MatchState& s = m.state();
    // Which rig is yours: a tag over it, or an arrow at the edge when it is off screen.
    const bool live =
        s.phase == MatchPhase::Countdown || s.phase == MatchPhase::Play || s.phase == MatchPhase::Outro;
    const bool human = m.player(kHumanSeat).human != 0;
    // Every person's rig or ghost gets a tag (你, or 1P-4P), or an edge arrow when off screen.
    auto ghostOf = [&](u8 seat) -> const Ghost* {
        const Contestant* c = findContestant(arena->world, seat);
        return live && c != nullptr && !arena->world.alive(c->rig) ? findGhost(arena->world, seat) : nullptr;
    };
    const Ghost* myGhost = human ? ghostOf(kHumanSeat) : nullptr;
    for (u32 p = 0; p < m.players(); ++p) {
        const Contestant* rider =
            m.player(p).human != 0 ? findContestant(arena->world, static_cast<u8>(p)) : nullptr;
        const bool rides = rider != nullptr && arena->world.alive(rider->rig);
        const Ghost* ghost = rider != nullptr ? ghostOf(static_cast<u8>(p)) : nullptr;
        if (!live || (!rides && ghost == nullptr)) {
            continue;
        }
        const ArenaCamera& cam = event->camera();
        const Vec2 at = ghost != nullptr
                            ? ghost->pos
                            : event->smoothPosition(rider->rig)
                                  .value_or(arena->world.get<physics::Pose>(rider->rig)->position);
        const f32 lift = ghost != nullptr ? 1.0f : kPointerLift;
        const SDL_FRect field{screen.x, screen.y + kTopStripH, screen.w,
                              screen.h - kTopStripH - kStatusH - 10.0f};
        const PointerSpot spot = pointerSpot(field, cameraToScreen(cam, at + Vec2{0.0f, lift}), 30.0f);
        drawPlayerPointer(r, spot, playerColor(theme, p), theme, seatName(m, p));
    }
    const EventId id = eventClock(arena->world).id;
    const EventText& text = eventText(id);
    const f32 cx = screen.x + screen.w * 0.5f;
    char line[96];
    // Top strip: the event, its twist and the round; the clock on a sticker in the middle.
    drawTape(r, Vec2{cx, screen.y + kTopStripH * 0.5f + 4.0f}, Vec2{screen.w - 24.0f, kTopStripH - 6.0f},
             0.0f, theme);
    drawText(r, Vec2{screen.x + 32.0f, screen.y + 14.0f}, 24.0f, theme.text, text.title);
    const Mutator mutator = eventClock(arena->world).mutator;
    if (mutator != Mutator::None) {
        const f32 x = screen.x + 32.0f + textWidth(text.title, 24.0f) + 20.0f;
        const f32 w = textWidth(mutatorName(mutator), 18.0f) + 20.0f;
        drawCard(r, Vec2{x + w * 0.5f, screen.y + 27.0f}, Vec2{w, 30.0f}, tilt(9u, 3.0f), theme.hazard, theme,
                 2.0f);
        drawText(r, Vec2{x + w * 0.5f, screen.y + 16.0f}, 18.0f, theme.paper, mutatorName(mutator),
                 TextAlign::Center);
    }
    drawText(r, Vec2{screen.x + screen.w - 32.0f, screen.y + 16.0f}, 20.0f, theme.textSoft, roundLine(s),
             TextAlign::Right);
    if (s.phase == MatchPhase::Play) {
        std::snprintf(line, sizeof line, "%d", static_cast<int>(std::ceil(s.timer)));
        const bool late = s.timer <= 10.0f;
        fillDisc(r, Vec2{cx, screen.y + 30.0f}, 30.0f, theme.outline);
        fillDisc(r, Vec2{cx, screen.y + 30.0f}, 27.0f, late ? theme.hazard : theme.sticky);
        drawText(r, Vec2{cx, screen.y + 15.0f}, 28.0f, late ? theme.paper : theme.text, line,
                 TextAlign::Center);
    }
    // Bottom: a status card per seat.
    const f32 colW = (screen.w - 24.0f) / static_cast<f32>(m.players());
    for (u32 p = 0; p < m.players(); ++p) {
        const Contestant* c = findContestant(arena->world, static_cast<u8>(p));
        if (c == nullptr) {
            continue;
        }
        char status[48];
        statusLine(id, *c, status, sizeof status);
        const SDL_FRect card{screen.x + 12.0f + static_cast<f32>(p) * colW + 6.0f,
                             screen.y + screen.h - kStatusH - 10.0f, colW - 12.0f, kStatusH};
        // Level, unlike the paper elsewhere: a slight turn reads as a broken edge at this width.
        const Color paper = m.player(p).human != 0 ? theme.sticky : theme.paper;
        drawCard(r, centreOf(card), Vec2{card.w, card.h}, 0.0f, paper, theme, 3.0f);
        fillRect(r, SDL_FRect{card.x, card.y, 8.0f, card.h}, playerColor(theme, p));
        drawText(r, Vec2{card.x + 18.0f, card.y + 11.0f}, kHudPx, theme.text, seatName(m, p));
        const bool respawning =
            m.player(p).human != 0 && ghostOf(static_cast<u8>(p)) != nullptr && c->eliminated == 0;
        if (respawning) {
            std::snprintf(status, sizeof status, "%d 秒後回場",
                          std::max(1, static_cast<int>(std::ceil(c->respawnTimer))));
        }
        drawText(r, Vec2{card.x + card.w - 12.0f, card.y + 12.0f}, kHudPx - 2.0f,
                 respawning ? theme.textSoft : theme.text, status, TextAlign::Right);
    }
    // Countdown and the end.
    const f32 cy = screen.y + screen.h * 0.5f;
    if (s.phase == MatchPhase::Countdown) {
        std::snprintf(line, sizeof line, "%d", static_cast<int>(std::ceil(s.timer)));
        stickerText(r, Vec2{cx, cy - 60.0f}, kBigNumberPx, theme.button, line, theme, tilt(4u, 4.0f));
        // Up under the top strip: the rigs stand at the bottom half, and you should see yours.
        constexpr f32 kGoalW = 660.0f;
        constexpr f32 kGoalPx = 26.0f;
        constexpr f32 kKeysPx = 19.0f;
        const std::string rules = wrapText(text.goal, kGoalPx, kGoalW - 48.0f);
        const std::string keys =
            human ? wrapText(driveLegend(m.player(kHumanSeat).design), kKeysPx, kGoalW - 48.0f)
                  : std::string{};
        const f32 rulesY = screen.y + kTopStripH + 30.0f;
        const f32 twistY = rulesY + textBlockHeight(rules, kGoalPx) + 10.0f;
        const f32 keysY = twistY + (mutator != Mutator::None ? 30.0f : 0.0f);
        const f32 bottom = keys.empty() ? keysY : keysY + textBlockHeight(keys, kKeysPx) + 12.0f;
        const SDL_FRect goal{cx - kGoalW * 0.5f, rulesY - 14.0f, kGoalW, bottom - (rulesY - 14.0f)};
        drawCard(r, centreOf(goal), Vec2{goal.w, goal.h}, tilt(2u, 1.0f), theme.paper, theme, 4.0f);
        drawText(r, Vec2{cx, rulesY}, kGoalPx, theme.text, rules, TextAlign::Center);
        if (mutator != Mutator::None) {
            std::snprintf(line, sizeof line, "這一場：%s", mutatorName(mutator));
            drawText(r, Vec2{cx, twistY}, 22.0f, theme.hazard, line, TextAlign::Center);
        }
        if (!keys.empty()) {
            drawText(r, Vec2{cx, keysY}, kKeysPx, theme.text, keys, TextAlign::Center);
        }
    }
    // Your keys stay on screen while you play, small, above your status card.
    if (s.phase == MatchPhase::Play && human) {
        // With several people this is 1P's keyboard; the gamepads have A B X Y on the same keys.
        const std::string keys =
            std::string(m.people() > 1 ? "1P　" : "") +
            (myGhost != nullptr ? "鬼魂：W A S D 移動　J 放陷阱" : driveLegend(m.player(kHumanSeat).design));
        const f32 keyWidth = textWidth(keys, kKeyHintPx);
        const f32 maxKeyWidth = screen.w - 64.0f;
        const f32 w = std::min(keyWidth, maxKeyWidth) + 24.0f;
        const std::string wrapped = keyWidth <= maxKeyWidth ? keys : wrapText(keys, kKeyHintPx, maxKeyWidth);
        const f32 height = textBlockHeight(wrapped, kKeyHintPx) + 12.0f;
        const SDL_FRect hint{screen.x + 18.0f, screen.y + screen.h - kStatusH - 18.0f - height, w, height};
        fillRect(r, hint, withAlpha(theme.paper, 0.85f));
        drawText(r, Vec2{hint.x + 12.0f, hint.y + 6.0f}, kKeyHintPx, theme.text, wrapped);
    }
    if (s.phase == MatchPhase::Play && eventClock(arena->world).time < 1.0f) {
        stickerText(r, Vec2{cx, cy - 110.0f}, 120.0f, theme.button, "開始！", theme, tilt(6u, 4.0f));
    } else if (s.phase == MatchPhase::Outro) {
        stickerText(r, Vec2{cx, cy - 100.0f}, 100.0f, theme.hazard, "結束！", theme, tilt(8u, 4.0f));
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
    constexpr u32 kVisibleBanners = 2;
    for (u32 i = 0; i < std::min(bannerCount, kVisibleBanners); ++i) {
        Banner& b = banners[i];
        b.age += frameSeconds;
        if (b.age > kBannerSeconds || b.text[0] == '\0') {
            continue;
        }
        const f32 fade = std::clamp((kBannerSeconds - b.age) / 0.4f, 0.0f, 1.0f);
        const f32 w = textWidth(b.text, 22.0f) + 40.0f;
        const Vec2 c{screen.x + screen.w - 26.0f - w * 0.5f,
                     screen.y + kTopStripH + 34.0f + static_cast<f32>(i) * 44.0f};
        const f32 angle = tilt(static_cast<u32>(b.text[0]) + i, 1.5f);
        drawCard(r, c, Vec2{w, 38.0f}, angle, withAlpha(theme.paper, fade), theme, 2.0f * fade);
        fillDisc(r, onCard(c, angle, Vec2{-w * 0.5f + 14.0f, 0.0f}), 6.0f, withAlpha(b.color, fade));
        drawText(r, Vec2{c.x + 6.0f, c.y - 13.0f}, 22.0f, withAlpha(theme.text, fade), b.text,
                 TextAlign::Center, angle);
    }
}

} // namespace nuts_bolts::game
