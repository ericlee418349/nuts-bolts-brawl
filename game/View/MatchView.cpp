#include "View/MatchView.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

#include "Arena/ContestArena.hpp"
#include "Contest/ContestRules.hpp"
#include "Contest/Ghosts.hpp"
#include "Ecs/Singleton.hpp"
#include "Parts/PartCatalog.hpp"
#include "Physics/PhysicsComponents.hpp"
#include "Rig/RigComponents.hpp"
#include "View/Craft.hpp"
#include "View/Draw2d.hpp"
#include "View/Labels.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 BANNER_SECONDS = 2.6f;
constexpr f32 HUD_PX = 20.0f;           // HUD text
constexpr f32 STATUS_HEIGHT = 46.0f;    // a seat's status card along the bottom
constexpr f32 TOP_STRIP_HEIGHT = 50.0f; // the tape strip along the top of a contest
constexpr f32 KEY_HINT_PX = 16.0f;      // the key line shown during play
constexpr f32 POINTER_LIFT = 1.7f;      // metres above the player's core where the "你" tag points
constexpr f32 BIG_NUMBER_PX = 150.0f;

f32 MeasureTextBlockHeight(std::string_view text, f32 px) {
    return px * (1.0f + TEXT_LINE_SPACING * static_cast<f32>(std::count(text.begin(), text.end(), '\n')));
}

Color GetPlayerColor(const Theme& theme, u32 p) {
    return theme.players[p % theme.players.size()];
}

Vec2 GetRectCenter(SDL_FRect r) {
    return Vec2{r.x + r.w * 0.5f, r.y + r.h * 0.5f};
}

// How the screen names a seat: the person is 你, the others are numbered computers.
const char* GetSeatName(MatchFlow& m, u32 p) {
    return GetSeatLabel(p < m.PlayerCount() && m.GetPlayer(p).isHuman != 0, p, m.PeopleCount());
}

void FillRect(SDL_Renderer* r, SDL_FRect rect, Color c) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r, &rect);
}

// Big text with a white sticker edge, centred on x with its top at y.
void DrawStickerText(SDL_Renderer* r, Vec2 at, f32 px, Color color, std::string_view text, const Theme& theme,
                     f32 angle = 0.0f) {
    DrawOutlinedText(r, at, px, color, theme.outline, text, TextAlign::Center, angle);
}

// A tape strip across the top of the screen with a title on the left and a note on the right.
void DrawTopStrip(SDL_Renderer* r, SDL_FRect screen, std::string_view title, std::string_view note,
                  const Theme& theme) {
    DrawTape(r, Vec2{screen.x + screen.w * 0.5f, screen.y + 30.0f}, Vec2{screen.w - 24.0f, 46.0f}, 0.0f,
             theme);
    DrawUiText(r, Vec2{screen.x + 32.0f, screen.y + 15.0f}, 26.0f, theme.text, title);
    DrawUiText(r, Vec2{screen.x + screen.w - 32.0f, screen.y + 18.0f}, 20.0f, theme.textSoft, note,
               TextAlign::Right);
}

// "第 1 輪／共 3 輪"
std::string FormatRoundLine(const MatchState& s) {
    char line[48];
    std::snprintf(line, sizeof line, "第 %u 輪／共 %u 輪", s.round + 1u, static_cast<unsigned>(s.rounds));
    return line;
}

// "第 1 名"
std::string PlaceLine(u32 place) {
    char line[16];
    std::snprintf(line, sizeof line, "第 %u 名", place + 1u);
    return line;
}

const char* GetRankingRule(ContestType contest) {
    switch (contest) {
    case ContestType::Bridge:
    case ContestType::Hill:
        return "先比完賽時間；未完賽比最遠進度";
    case ContestType::Ring:
        return "先比是否出局，再比剩餘命數、撞下次數；越晚出局越前面";
    case ContestType::Heist:
        return "先比進球數，同分比較最後碰到皇冠的累計時間";
    case ContestType::Sumo:
        return "先比是否出局，再比命數、撞下次數、離圈邊距離；越晚出局越前面";
    case ContestType::Count:
        return "";
    }
    return "";
}

void FormatAnnouncement(MatchFlow& m, const Announcement& a, char* out, std::size_t size) {
    const bool isKnockedOut = a.type == GameEventType::Fall && a.other != NO_PLAYER;
    FormatAnnouncementLine(a.type, a.player == NO_PLAYER ? "" : GetSeatName(m, a.player),
                           isKnockedOut ? GetSeatName(m, a.other) : "", a.other, out, size,
                           a.isTrapFall != 0);
}

// The title a screen change shows, or "" for changes that need none.
std::string GetTransitionTitle(MatchFlow& m, MatchPhase phase) {
    const MatchState& s = m.State();
    switch (phase) {
    case MatchPhase::Brief:
        return FormatRoundLine(s);
    case MatchPhase::Build:
        return "開始組裝！";
    case MatchPhase::Countdown:
        return GetContestText(s.order[s.round < MAX_ROUNDS ? s.round : 0u]).title;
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

void DrawGhosts(SDL_Renderer* r, ArenaView& view, ecs::World& arena, const Theme& theme) {
    const f32 ppu = view.Camera().pixelsPerUnit;
    const f32 cooldown = ecs::GetSingleton<ActiveTuning>(arena).value.ghosts.dropCooldown;
    arena.Query<Ghost>().Each([&](ecs::Entity, const Ghost& g) {
        const Vec2 at = view.ToScreen(g.position);
        DrawGhostSheet(r, at, ppu, GetPlayerColor(theme, g.player), theme);
        // Recharge bar: full when the next drop is ready.
        const f32 ready = g.cooldown <= 0.0f ? 1.0f : 1.0f - std::min(1.0f, g.cooldown / cooldown);
        FillRect(r, SDL_FRect{at.x - 0.5f * ppu, at.y + 0.65f * ppu, ppu * ready, 0.1f * ppu},
                 ready >= 1.0f ? theme.cursor : WithAlpha(theme.text, 0.5f));
    });
}

void DrawContestDecor(SDL_Renderer* r, ArenaView& view, ecs::World& arena, const Theme& theme) {
    DrawGhosts(r, view, arena, theme);
    const ContestClock& clock = GetContestClock(arena);
    switch (clock.contest) {
    case ContestType::Bridge:
    case ContestType::Hill: {
        // A chequered finish band and paper flags on the checkpoints.
        const RaceCourse course = GetRaceCourse(clock.contest);
        for (int i = 0; i < 10; ++i) {
            const Vec2 a = view.ToScreen(Vec2{course.finishX, course.finishY + static_cast<f32>(i) * 0.5f});
            const Vec2 b =
                view.ToScreen(Vec2{course.finishX + 0.5f, course.finishY + static_cast<f32>(i + 1) * 0.5f});
            FillRect(r, SDL_FRect{a.x, b.y, b.x - a.x, a.y - b.y}, i % 2 == 0 ? theme.paper : theme.text);
        }
        for (u32 i = 1; i < course.checkpointCount; ++i) {
            const Vec2 base = course.checkpoints[i] + Vec2{-2.0f, 0.0f};
            const Vec2 foot = view.ToScreen(base);
            const Vec2 top = view.ToScreen(base + Vec2{0.0f, 2.2f});
            DrawLine(r, foot, top, 3.0f, theme.textSoft);
            const std::array<Vec2, 3> flag{top, view.ToScreen(base + Vec2{0.9f, 1.9f}),
                                           view.ToScreen(base + Vec2{0.0f, 1.6f})};
            FillConvex(r, flag, theme.hazard);
        }
        break;
    }
    case ContestType::Heist: {
        const HeistTuning& h = ecs::GetSingleton<ActiveTuning>(arena).value.levels.heist;
        for (const f32 side : {-1.0f, 1.0f}) {
            const Vec2 a = view.ToScreen(Vec2{side * h.goalLine, h.goalTop});
            const Vec2 b = view.ToScreen(Vec2{side * 19.5f, 0.0f});
            const SDL_FRect zone{std::min(a.x, b.x), a.y, std::fabs(b.x - a.x), b.y - a.y};
            FillRect(r, zone, WithAlpha(theme.cursor, 0.48f));
            const f32 labelPx = std::min(20.0f, zone.w * 0.34f);
            DrawOutlinedText(r, Vec2{zone.x + zone.w * 0.5f, zone.y + 8.0f}, labelPx, theme.text, theme.paper,
                             "球門", TextAlign::Center);
        }
        break;
    }
    case ContestType::Ring: {
        const f32 hubY = ecs::GetSingleton<ActiveTuning>(arena).value.levels.ring.hubY;
        FillDisc(r, view.ToScreen(Vec2{0.0f, hubY}), 0.35f * view.Camera().pixelsPerUnit, theme.text);
        break;
    }
    case ContestType::Sumo: {
        // The starting lines (shikiri-sen) in the middle of the ring.
        for (const f32 x : {-0.6f, 0.6f}) {
            const Vec2 a = view.ToScreen(Vec2{x - 0.08f, 0.02f});
            const Vec2 b = view.ToScreen(Vec2{x + 0.08f, -0.1f});
            FillRect(r, SDL_FRect{a.x, a.y, b.x - a.x, b.y - a.y}, theme.paper);
        }
        break;
    }
    case ContestType::Count:
        break;
    }
}

namespace {

// A fixed-arena contest's whole field, grown to take in every rig still in play: one flung high by
// the spin arm or past the edge stays on screen until it drops below the floor and is out.
void FrameField(ArenaView& view, ecs::World& arena, Vec2 lo, Vec2 hi, bool shouldSnap) {
    const f32 floorY = lo.y + 1.0f; // below this a rig is falling out: let it go
    arena.Query<Contestant>().Each([&](ecs::Entity, const Contestant& c) {
        const std::optional<Vec2> p = arena.IsAlive(c.rig) ? view.GetSmoothPosition(c.rig) : std::nullopt;
        if (p && p->y > floorY) {
            lo.x = std::min(lo.x, p->x - 2.0f);
            hi.x = std::max(hi.x, p->x + 2.0f);
            hi.y = std::max(hi.y, p->y + 2.5f);
        }
    });
    view.FrameArea(lo, hi, 8.0f, 60.0f, shouldSnap);
}

} // namespace

void FrameContest(ArenaView& view, ecs::World& arena, bool shouldSnap, std::optional<u8> focus) {
    const ContestType contest = GetContestClock(arena).contest;
    if (contest == ContestType::Ring) {
        FrameField(view, arena, Vec2{-12.5f, -3.0f}, Vec2{12.5f, 9.5f}, shouldSnap);
        return;
    }
    if (contest == ContestType::Sumo) {
        FrameField(view, arena, Vec2{-10.0f, -3.0f}, Vec2{10.0f, 8.0f}, shouldSnap);
        return;
    }
    if (contest == ContestType::Heist) {
        FrameField(view, arena, Vec2{-20.0f, -1.0f}, Vec2{20.0f, 14.6f}, shouldSnap);
        return;
    }
    Vec2 lo{1e9f, 1e9f};
    Vec2 hi{-1e9f, -1e9f};
    constexpr f32 FOCUS_REACH = 20.0f; // metres either side of the focus rig still framed
    std::optional<f32> focusX;
    if (focus) {
        const Contestant* mine = FindContestant(arena, *focus);
        if (const std::optional<Vec2> p = mine != nullptr && arena.IsAlive(mine->rig)
                                              ? view.GetSmoothPosition(mine->rig)
                                              : std::nullopt) {
            focusX = p->x;
        }
    }
    // Where the rigs are drawn this frame, not where the last tick left them: framing on tick
    // positions moves the camera in steps whenever a frame runs zero or two ticks.
    arena.Query<Contestant>().Each([&](ecs::Entity, const Contestant& c) {
        if (const std::optional<Vec2> p =
                arena.IsAlive(c.rig) ? view.GetSmoothPosition(c.rig) : std::nullopt) {
            if (focusX && std::fabs(p->x - *focusX) > FOCUS_REACH) {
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
    view.FrameArea(lo, hi, 12.0f, 40.0f, shouldSnap);
}

namespace {

// Round results on a notebook page over the finished contest.
void RenderResults(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme) {
    const MatchState& s = m.State();
    const RoundResult& res = s.results[s.round];
    const Vec2 c = GetRectCenter(screen) + Vec2{0.0f, 20.0f};
    const f32 angle = GetTilt(s.round + 21u, 1.2f);
    constexpr f32 WIDTH = 760.0f;
    constexpr f32 HEIGHT = 440.0f;
    DrawNotebook(r, c, Vec2{WIDTH, HEIGHT}, angle, 110.0f, 70.0f, theme);
    DrawTape(r, GetCardPoint(c, angle, Vec2{0.0f, -HEIGHT * 0.5f}), Vec2{160.0f, 34.0f}, angle + 0.05f,
             theme);
    const auto at = [&](f32 x, f32 y) {
        return GetCardPoint(c, angle, Vec2{-WIDTH * 0.5f + x, -HEIGHT * 0.5f + y});
    };
    char line[96];
    std::snprintf(line, sizeof line, "%s　成績", GetContestText(res.contest).title);
    DrawUiText(r, at(60.0f, 34.0f), 34.0f, theme.text, line, TextAlign::Left, angle);
    DrawUiText(r, at(WIDTH - 40.0f, 44.0f), 20.0f, theme.textSoft, FormatRoundLine(s), TextAlign::Right,
               angle);
    DrawUiText(r, at(60.0f, 80.0f), 18.0f, theme.textSoft, GetRankingRule(res.contest), TextAlign::Left,
               angle);
    Arena* arena = m.Stage().arena.get();
    for (u32 i = 0; i < res.ranking.count; ++i) {
        const u8 p = res.ranking.order[i];
        const f32 y = 126.0f + static_cast<f32>(i) * 70.0f;
        DrawUiText(r, at(60.0f, y), 28.0f, theme.hazard, PlaceLine(res.ranking.place[i]), TextAlign::Left,
                   angle);
        FillDisc(r, at(166.0f, y + 17.0f), 5.0f, GetPlayerColor(theme, p));
        DrawUiText(r, at(180.0f, y), 28.0f, theme.text, GetSeatName(m, p), TextAlign::Left, angle);
        // The finished contest is still there to ask; the recorded line is the fallback.
        char status[48];
        const Contestant* seat = arena != nullptr ? FindContestant(arena->world, p) : nullptr;
        if (seat != nullptr && res.contest == ContestType::Heist) {
            std::snprintf(status, sizeof status, "進球 %u　皇冠 %.1f 秒", static_cast<unsigned>(seat->goals),
                          static_cast<double>(seat->holdTime));
        } else if (seat != nullptr && res.contest == ContestType::Sumo && seat->isEliminated == 0) {
            std::snprintf(status, sizeof status, "%u 命　撞下 %u　離圈邊 %.1f",
                          static_cast<unsigned>(seat->lives), static_cast<unsigned>(seat->ringKnockouts),
                          static_cast<double>(seat->edgeRoom));
        } else if (seat != nullptr) {
            FormatStatusLine(res.contest, *seat, status, sizeof status);
        } else {
            std::snprintf(status, sizeof status, "%s", res.detail[p].data());
        }
        DrawUiText(r, at(330.0f, y + 6.0f), 20.0f, theme.textSoft, status, TextAlign::Left, angle);
        if (const std::string note = FormatDesignNote(res.notes[p]); !note.empty()) {
            DrawUiText(r, at(330.0f, y + 32.0f), 16.0f, theme.hazard, note, TextAlign::Left, angle);
        }
        std::snprintf(line, sizeof line, "+%u 分　共 %u 分", static_cast<unsigned>(res.gains[p]),
                      static_cast<unsigned>(m.GetPlayer(p).score));
        DrawUiText(r, at(WIDTH - 40.0f, y + 4.0f), 22.0f, theme.text, line, TextAlign::Right, angle);
    }
}

void RenderMarket(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme, ClickZones& zones) {
    DrawKraft(r, screen, theme);
    const MarketState& mk = ecs::GetSingleton<MarketState>(m.world);
    const Tuning& t = ecs::GetSingleton<MatchSettings>(m.world).tuning;
    const MatchState& s = m.State();
    const f32 cx = screen.x + screen.w * 0.5f;
    char line[128];
    if (t.market.discount >= 1.0f) {
        std::snprintf(line, sizeof line, "下一次組裝時，第一個這種零件不用錢。分數最低的先挑。");
    } else {
        std::snprintf(line, sizeof line, "下一次組裝時，買的第一個這種零件打 %.0f 折。分數最低的先挑。",
                      static_cast<double>((1.0f - t.market.discount) * 10.0f));
    }
    const std::string next =
        std::string("下輪：") + GetContestText(s.order[s.round]).title + "　" + FormatRoundLine(s);
    DrawTopStrip(r, screen, "零件市集", next, theme);
    DrawUiText(r, Vec2{cx, screen.y + 74.0f}, 20.0f, theme.textSoft, line, TextAlign::Center);
    const bool isPicking = mk.turnIndex < m.PlayerCount();
    const u8 picker = isPicking ? mk.order[mk.turnIndex] : NO_PLAYER;
    const bool isMine = isPicking && m.GetPlayer(picker).isHuman != 0;
    constexpr f32 CARD_WIDTH = 250.0f;
    constexpr f32 CARD_HEIGHT = 308.0f;
    constexpr f32 GAP = 30.0f;
    constexpr f32 OFFERS = static_cast<f32>(MARKET_OFFERS);
    const f32 left = cx - (CARD_WIDTH * OFFERS + GAP * (OFFERS - 1.0f)) * 0.5f;
    for (u32 o = 0; o < MARKET_OFFERS; ++o) {
        const SDL_FRect card{left + static_cast<f32>(o) * (CARD_WIDTH + GAP), screen.y + 120.0f, CARD_WIDTH,
                             CARD_HEIGHT};
        const u8 owner = mk.takenBy[o];
        const bool isOpen = owner == NO_PLAYER;
        const bool isPointedAt = isMine && isOpen && zones.IsHovered(card);
        const bool isPointed = isPicking && o == mk.cursorIndex;
        const f32 rise = isPointedAt || isPointed ? 4.0f : 0.0f;
        const Vec2 c = GetRectCenter(card) - Vec2{0.0f, rise};
        const f32 angle = GetTilt(o * 5u + 3u, 2.0f);
        DrawCard(r, c, Vec2{card.w, card.h}, angle, isOpen ? theme.paper : WithAlpha(theme.paper, 0.55f),
                 theme, 3.0f + rise);
        if (isPointed) {
            DrawPin(r, GetCardPoint(c, angle, Vec2{0.0f, -card.h * 0.5f + 12.0f}), theme);
        }
        if (isMine && isOpen) {
            zones.Add(card, MatchRequest{MatchRequestType::Buy, static_cast<u8>(o)});
        }
        const PartType type = mk.offers[o];
        DrawPartIcon(r, type, SDL_FRect{card.x + 40.0f, card.y + 30.0f - rise, card.w - 80.0f, 110.0f},
                     isOpen ? theme.button : theme.debris, theme);
        DrawUiText(r, GetCardPoint(c, angle, Vec2{0.0f, 10.0f}), 32.0f, theme.text, GetPartName(type),
                   TextAlign::Center, angle);
        const f32 cost = GetPartStats(t, type).cost;
        const f32 price = cost * (1.0f - t.market.discount);
        if (price <= 0.0f) {
            std::snprintf(line, sizeof line, "可省 %g 預算", static_cast<double>(cost));
        } else {
            std::snprintf(line, sizeof line, "原價 %g → %g", static_cast<double>(cost),
                          static_cast<double>(price));
        }
        DrawUiText(r, GetCardPoint(c, angle, Vec2{0.0f, 48.0f}), 20.0f, theme.textSoft, line,
                   TextAlign::Center, angle);
        constexpr f32 BLURB_PX = 16.0f;
        DrawUiText(r, GetCardPoint(c, angle, Vec2{0.0f, 77.0f}), BLURB_PX,
                   isOpen ? theme.text : theme.textSoft,
                   WrapText(GetPartBlurb(type), BLURB_PX, card.w - 32.0f), TextAlign::Center, angle);
        if (!isOpen) {
            DrawCard(r, GetCardPoint(c, angle, Vec2{0.0f, 132.0f}), Vec2{150.0f, 28.0f}, angle - 0.07f,
                     GetPlayerColor(theme, owner), theme, 2.0f);
            std::snprintf(line, sizeof line, "%s 已選", GetSeatName(m, owner));
            DrawUiText(r, GetCardPoint(c, angle, Vec2{0.0f, 121.0f}), 17.0f, theme.text, line,
                       TextAlign::Center, angle - 0.07f);
        }
    }
    const f32 y = screen.y + 440.0f;
    if (isMine) {
        std::snprintf(line, sizeof line, "輪到你選優惠　%d 秒", static_cast<int>(std::ceil(mk.timer)));
        DrawUiText(r, Vec2{cx, y}, 30.0f, theme.text, line, TextAlign::Center);
        DrawButton(r, zones, SDL_FRect{cx - 100.0f, y + 46.0f, 200.0f, 44.0f}, "跳過", 22.0f, theme,
                   theme.hazard, false, MatchRequest{MatchRequestType::Pass});
        DrawUiText(r, Vec2{cx, y + 100.0f}, 17.0f, theme.textSoft,
                   "點卡片選取（或 A D 切換、J 確定、空白鍵跳過）", TextAlign::Center);
        DrawUiText(r, Vec2{cx, y + 124.0f}, 17.0f, theme.textSoft, "時間到會自動選取有圖釘的卡片",
                   TextAlign::Center);
    } else if (isPicking) {
        std::snprintf(line, sizeof line, "%s 正在挑選　%d 秒", GetSeatName(m, picker),
                      static_cast<int>(std::ceil(mk.timer)));
        DrawUiText(r, Vec2{cx, y + 10.0f}, 30.0f, theme.text, line, TextAlign::Center);
    } else {
        DrawUiText(r, Vec2{cx, y + 10.0f}, 30.0f, theme.text, "挑選結束", TextAlign::Center);
    }
    constexpr f32 ORDER_STEP = 220.0f;
    DrawUiText(r, Vec2{cx, screen.y + 590.0f}, 18.0f, theme.textSoft, "挑選順序（目前分數）",
               TextAlign::Center);
    for (u32 i = 0; i < m.PlayerCount(); ++i) {
        const u8 p = mk.order[i];
        std::snprintf(line, sizeof line, "%u. %s（%u 分）", i + 1u, GetSeatName(m, p),
                      static_cast<unsigned>(m.GetPlayer(p).score));
        const f32 slot =
            cx + (static_cast<f32>(i) - static_cast<f32>(m.PlayerCount() - 1) * 0.5f) * ORDER_STEP;
        const f32 width = MeasureTextWidth(line, 20.0f);
        FillDisc(r, Vec2{slot - width * 0.5f - 8.0f, screen.y + 636.0f}, 4.0f, GetPlayerColor(theme, p));
        DrawUiText(r, Vec2{slot + 4.0f, screen.y + 624.0f}, 20.0f, theme.text, line, TextAlign::Center);
    }
}

void RenderAwards(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme) {
    DrawKraft(r, screen, theme);
    DrawTopStrip(r, screen, "頒獎時間",
                 m.GetPlayer(HUMAN_SEAT).isHuman != 0 ? "最會出糗的也有獎　Enter 快轉" : "最會出糗的也有獎",
                 theme);
    const AwardState& a = ecs::GetSingleton<AwardState>(m.world);
    const f32 points = ecs::GetSingleton<MatchSettings>(m.world).tuning.awardPoints;
    const f32 cx = screen.x + screen.w * 0.5f;
    char line[96];
    for (u32 i = 0; i < a.count; ++i) {
        if (a.time < static_cast<f32>(i) * AWARD_REVEAL_SECONDS) {
            break;
        }
        const Award& aw = a.awards[i];
        const Vec2 c{cx, screen.y + 130.0f + static_cast<f32>(i) * 112.0f};
        const f32 angle = GetTilt(i * 9u + 2u, 1.5f);
        DrawCard(r, c, Vec2{820.0f, 96.0f}, angle, theme.paper, theme, 4.0f);
        DrawStar(r, GetCardPoint(c, angle, Vec2{-370.0f, 0.0f}), 30.0f, angle, theme.sticky, theme);
        DrawUiText(r, GetCardPoint(c, angle, Vec2{-320.0f, -36.0f}), 32.0f, theme.text,
                   GetAwardTitle(aw.type), TextAlign::Left, angle);
        FormatAwardDetail(aw.type, aw.value, line, sizeof line);
        DrawUiText(r, GetCardPoint(c, angle, Vec2{-320.0f, 6.0f}), 20.0f, theme.textSoft, line,
                   TextAlign::Left, angle);
        std::snprintf(line, sizeof line, "%s　+%.0f 分", GetSeatName(m, aw.player),
                      static_cast<double>(points));
        DrawUiText(r, GetCardPoint(c, angle, Vec2{380.0f, -22.0f}), 34.0f, GetPlayerColor(theme, aw.player),
                   line, TextAlign::Right, angle);
    }
}

void RenderFinal(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme, ClickZones& zones) {
    DrawKraft(r, screen, theme);
    const MatchState& s = m.State();
    const f32 cx = screen.x + screen.w * 0.5f;
    const Ranking standing = m.ComputeStandings();
    const auto& order = standing.order;
    u32 winners = 0;
    bool hasHumanWon = false;
    for (u32 i = 0; i < standing.count && standing.place[i] == 0; ++i) {
        ++winners;
        hasHumanWon = hasHumanWon || m.GetPlayer(order[i]).isHuman != 0;
    }
    char line[96];
    if (winners > 1 && hasHumanWon && m.PeopleCount() == 1) {
        std::snprintf(line, sizeof line, "你並列第一！");
    } else if (winners > 1) {
        std::snprintf(line, sizeof line, "%u 人並列第一！", winners);
    } else if (hasHumanWon && m.PeopleCount() == 1) {
        std::snprintf(line, sizeof line, "你贏了！");
    } else {
        std::snprintf(line, sizeof line, "%s 贏了！", GetSeatName(m, order[0]));
    }
    const u8 headline = [&] {
        for (u32 i = 0; i < winners; ++i) {
            if (m.GetPlayer(order[i]).isHuman != 0) {
                return order[i];
            }
        }
        return order[0];
    }();
    DrawStickerText(r, Vec2{cx, screen.y + 30.0f}, 72.0f, GetPlayerColor(theme, headline), line, theme,
                    GetTilt(5u, 2.0f));
    if (s.isBotsOnly == 0 && !hasHumanWon) {
        const auto you = std::find(order.begin(), order.begin() + standing.count, HUMAN_SEAT);
        if (you != order.begin() + standing.count) {
            const auto row = static_cast<std::size_t>(you - order.begin());
            std::snprintf(line, sizeof line, "你是第 %u 名", static_cast<unsigned>(standing.place[row]) + 1u);
            DrawUiText(r, Vec2{cx, screen.y + 119.0f}, 24.0f, theme.text, line, TextAlign::Center);
        }
    }
    DrawUiText(r, Vec2{cx, screen.y + 151.0f}, 17.0f, theme.textSoft,
               "總分相同時，比各輪比賽得分；仍相同就並列", TextAlign::Center);
    const Vec2 c{cx, screen.y + 390.0f};
    constexpr f32 WIDTH = 900.0f;
    constexpr f32 HEIGHT = 420.0f;
    DrawNotebook(r, c, Vec2{WIDTH, HEIGHT}, 0.0f, 80.0f, 70.0f, theme);
    const f32 x = c.x - WIDTH * 0.5f + 50.0f;
    const f32 top = c.y - HEIGHT * 0.5f;
    constexpr f32 ROUND_COLUMN_WIDTH = 258.0f;
    constexpr f32 ROUND_STEP = 108.0f;
    DrawUiText(r, Vec2{x, top + 30.0f}, 24.0f, theme.text, "最後排名");
    for (u32 round = 0; round < s.rounds; ++round) {
        DrawUiText(r, Vec2{x + ROUND_COLUMN_WIDTH + static_cast<f32>(round) * ROUND_STEP, top + 36.0f}, 18.0f,
                   theme.textSoft, GetContestText(s.order[round]).title);
    }
    DrawUiText(r, Vec2{x + ROUND_COLUMN_WIDTH + static_cast<f32>(s.rounds) * ROUND_STEP, top + 36.0f}, 18.0f,
               theme.textSoft, "獎");
    for (u32 place = 0; place < m.PlayerCount(); ++place) {
        const u8 p = order[place];
        const f32 y = top + 94.0f + static_cast<f32>(place) * 70.0f;
        if (m.GetPlayer(p).isHuman != 0) {
            FillRect(r, SDL_FRect{x - 12.0f, y - 7.0f, WIDTH - 70.0f, 46.0f}, WithAlpha(theme.sticky, 0.68f));
        }
        DrawUiText(r, Vec2{x, y}, 28.0f, theme.hazard, PlaceLine(standing.place[place]));
        FillDisc(r, Vec2{x + 105.0f, y + 16.0f}, 5.0f, GetPlayerColor(theme, p));
        DrawUiText(r, Vec2{x + 120.0f, y}, 28.0f, theme.text, GetSeatName(m, p));
        for (u32 round = 0; round < s.rounds; ++round) {
            std::snprintf(line, sizeof line, "+%u", static_cast<unsigned>(s.results[round].gains[p]));
            DrawUiText(r, Vec2{x + ROUND_COLUMN_WIDTH + static_cast<f32>(round) * ROUND_STEP, y + 4.0f},
                       22.0f, theme.text, line);
        }
        u32 titles = 0;
        const AwardState& awards = ecs::GetSingleton<AwardState>(m.world);
        for (u32 i = 0; i < awards.count; ++i) {
            titles += awards.awards[i].player == p ? 1u : 0u;
        }
        std::snprintf(line, sizeof line, "%u", titles);
        DrawUiText(r, Vec2{x + ROUND_COLUMN_WIDTH + static_cast<f32>(s.rounds) * ROUND_STEP, y + 4.0f}, 22.0f,
                   theme.text, line);
        std::snprintf(line, sizeof line, "%u 分", static_cast<unsigned>(m.GetPlayer(p).score));
        DrawUiText(r, Vec2{c.x + WIDTH * 0.5f - 40.0f, y}, 28.0f, theme.text, line, TextAlign::Right);
    }
    if (s.isBotsOnly == 0) {
        DrawButton(r, zones, SDL_FRect{cx - 150.0f, screen.y + screen.h - 80.0f, 300.0f, 54.0f},
                   "再玩一次（Enter）", 24.0f, theme, theme.button, true,
                   MatchRequest{MatchRequestType::Continue});
    }
}

} // namespace

MatchView::MatchView(SDL_Renderer* r, f32 width, f32 height)
    : renderer(r), screen{0.0f, 0.0f, width, height} {}

void MatchView::Render(MatchFlow& m, const Theme& theme, f32 alpha, f32 frameSeconds) {
    SDL_Renderer* r = renderer;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    zones.Clear();
    const MatchState& s = m.State();
    if (s.phase != shownPhase) {
        const std::string title = GetTransitionTitle(m, s.phase);
        if (!title.empty() && shownPhase != MatchPhase::Count) {
            transition.Start(title);
        }
        shownPhase = s.phase;
    }
    switch (s.phase) {
    case MatchPhase::Lobby:
        DrawKraft(r, screen, theme); // passed through within a tick: never on screen for long
        break;
    case MatchPhase::Brief:
        brief.Render(r, m, screen, theme, zones);
        break;
    case MatchPhase::Build: {
        BuildBench& b = *m.Stage().bench;
        BenchHeader header;
        header.title =
            FormatRoundLine(s) + "　" + GetContestText(s.order[s.round < MAX_ROUNDS ? s.round : 0u]).title;
        header.hasMatch = m.PeopleCount() > 0;
        if (m.PeopleCount() > 1) {
            header.title = std::string("輪到 ") + GetSeatName(m, m.ScreenSeat()) + " 組裝　" + header.title;
        }
        const Tuning& t = ecs::GetSingleton<MatchSettings>(m.world).tuning;
        const f32 limit = s.round == 0 ? t.durations.build : t.durations.rebuild;
        header.secondsLeft = limit > 0.0f ? std::max(s.timer, 0.01f) : 0.0f;
        bench.Render(r, b, m.ScreenSeat(), screen, alpha, theme, zones, header);
        break;
    }
    case MatchPhase::Countdown:
    case MatchPhase::Play:
    case MatchPhase::Outro:
        RenderContest(m, theme, alpha, frameSeconds);
        break;
    case MatchPhase::Highlight:
        highlight.Render(r, m, screen, theme, frameSeconds);
        break;
    case MatchPhase::Results:
        RenderContest(m, theme, alpha, frameSeconds);
        RenderResults(r, screen, m, theme);
        break;
    case MatchPhase::Market:
        RenderMarket(r, screen, m, theme, zones);
        break;
    case MatchPhase::Awards:
        RenderAwards(r, screen, m, theme);
        break;
    case MatchPhase::Final:
        RenderFinal(r, screen, m, theme, zones);
        break;
    case MatchPhase::Count:
        break;
    }
    if (transition.IsActive()) {
        zones.Clear(); // nothing under the sheet can be clicked
        transition.Draw(r, screen, theme, frameSeconds);
    }
}

void MatchView::RenderContest(MatchFlow& m, const Theme& theme, f32 alpha, f32 frameSeconds) {
    SDL_Renderer* r = renderer;
    Arena* arena = m.Stage().arena.get();
    if (arena == nullptr) {
        return;
    }
    const bool isFresh = contestArenaSerial != arena->serial;
    if (isFresh) {
        contestArenaSerial = arena->serial;
        if (contestView == nullptr) {
            contestView = std::make_unique<ArenaView>(r, *arena, screen, 24.0f);
        } else {
            contestView->SetArena(*arena);
        }
        bannerCount = 0;
        seenSerial = ecs::GetSingleton<MatchFeed>(m.world).serial;
        impacts.Reset(ecs::GetSingleton<EffectFeed>(m.world));
    }
    contestView->Sync(alpha, frameSeconds);
    // One person: the camera keeps them in view. Several (or none): it frames everyone.
    FrameContest(*contestView, arena->world, isFresh,
                 m.PeopleCount() == 1 ? std::optional<u8>{HUMAN_SEAT} : std::nullopt);
    contestView->Render(alpha, theme);
    DrawContestDecor(r, *contestView, arena->world, theme);
    impacts.TakeImpacts(ecs::GetSingleton<EffectFeed>(m.world));
    impacts.Render(r, contestView->Camera(), theme, frameSeconds);

    const MatchState& s = m.State();
    // Which rig is yours: a tag over it, or an arrow at the edge when it is off screen.
    const bool isLive =
        s.phase == MatchPhase::Countdown || s.phase == MatchPhase::Play || s.phase == MatchPhase::Outro;
    const bool isHuman = m.GetPlayer(HUMAN_SEAT).isHuman != 0;
    // Every person's rig or ghost gets a tag (你, or 1P-4P), or an edge arrow when off screen.
    auto ghostOf = [&](u8 seat) -> const Ghost* {
        const Contestant* c = FindContestant(arena->world, seat);
        return isLive && c != nullptr && !arena->world.IsAlive(c->rig) ? FindGhost(arena->world, seat)
                                                                       : nullptr;
    };
    const Ghost* myGhost = isHuman ? ghostOf(HUMAN_SEAT) : nullptr;
    for (u32 p = 0; p < m.PlayerCount(); ++p) {
        const Contestant* rider =
            m.GetPlayer(p).isHuman != 0 ? FindContestant(arena->world, static_cast<u8>(p)) : nullptr;
        const bool isRiding = rider != nullptr && arena->world.IsAlive(rider->rig);
        const Ghost* ghost = rider != nullptr ? ghostOf(static_cast<u8>(p)) : nullptr;
        if (!isLive || (!isRiding && ghost == nullptr)) {
            continue;
        }
        const ArenaCamera& cam = contestView->Camera();
        const Vec2 at = ghost != nullptr
                            ? ghost->position
                            : contestView->GetSmoothPosition(rider->rig)
                                  .value_or(arena->world.Get<physics::Pose>(rider->rig)->position);
        const f32 lift = ghost != nullptr ? 1.0f : POINTER_LIFT;
        const SDL_FRect field{screen.x, screen.y + TOP_STRIP_HEIGHT, screen.w,
                              screen.h - TOP_STRIP_HEIGHT - STATUS_HEIGHT - 10.0f};
        const PointerSpot spot = FindPointerSpot(field, WorldToScreen(cam, at + Vec2{0.0f, lift}), 30.0f);
        DrawPlayerPointer(r, spot, GetPlayerColor(theme, p), theme, GetSeatName(m, p));
    }
    const ContestType contest = GetContestClock(arena->world).contest;
    const ContestText& text = GetContestText(contest);
    const f32 cx = screen.x + screen.w * 0.5f;
    char line[96];
    // Top strip: the contest, its twist and the round; the clock on a sticker in the middle.
    DrawTape(r, Vec2{cx, screen.y + TOP_STRIP_HEIGHT * 0.5f + 4.0f},
             Vec2{screen.w - 24.0f, TOP_STRIP_HEIGHT - 6.0f}, 0.0f, theme);
    DrawUiText(r, Vec2{screen.x + 32.0f, screen.y + 14.0f}, 24.0f, theme.text, text.title);
    const Mutator mutator = GetContestClock(arena->world).mutator;
    if (mutator != Mutator::None) {
        const f32 x = screen.x + 32.0f + MeasureTextWidth(text.title, 24.0f) + 20.0f;
        const f32 w = MeasureTextWidth(GetMutatorName(mutator), 18.0f) + 20.0f;
        DrawCard(r, Vec2{x + w * 0.5f, screen.y + 27.0f}, Vec2{w, 30.0f}, GetTilt(9u, 3.0f), theme.hazard,
                 theme, 2.0f);
        DrawUiText(r, Vec2{x + w * 0.5f, screen.y + 16.0f}, 18.0f, theme.paper, GetMutatorName(mutator),
                   TextAlign::Center);
    }
    DrawUiText(r, Vec2{screen.x + screen.w - 32.0f, screen.y + 16.0f}, 20.0f, theme.textSoft,
               FormatRoundLine(s), TextAlign::Right);
    if (s.phase == MatchPhase::Play) {
        std::snprintf(line, sizeof line, "%d", static_cast<int>(std::ceil(s.timer)));
        const bool isLate = s.timer <= 10.0f;
        FillDisc(r, Vec2{cx, screen.y + 30.0f}, 30.0f, theme.outline);
        FillDisc(r, Vec2{cx, screen.y + 30.0f}, 27.0f, isLate ? theme.hazard : theme.sticky);
        DrawUiText(r, Vec2{cx, screen.y + 15.0f}, 28.0f, isLate ? theme.paper : theme.text, line,
                   TextAlign::Center);
    }
    // Bottom: a status card per seat.
    const f32 colW = (screen.w - 24.0f) / static_cast<f32>(m.PlayerCount());
    for (u32 p = 0; p < m.PlayerCount(); ++p) {
        const Contestant* c = FindContestant(arena->world, static_cast<u8>(p));
        if (c == nullptr) {
            continue;
        }
        char status[48];
        FormatStatusLine(contest, *c, status, sizeof status);
        const SDL_FRect card{screen.x + 12.0f + static_cast<f32>(p) * colW + 6.0f,
                             screen.y + screen.h - STATUS_HEIGHT - 10.0f, colW - 12.0f, STATUS_HEIGHT};
        // Level, unlike the paper elsewhere: a slight turn reads as a broken edge at this width.
        const Color paper = m.GetPlayer(p).isHuman != 0 ? theme.sticky : theme.paper;
        DrawCard(r, GetRectCenter(card), Vec2{card.w, card.h}, 0.0f, paper, theme, 3.0f);
        FillRect(r, SDL_FRect{card.x, card.y, 8.0f, card.h}, GetPlayerColor(theme, p));
        DrawUiText(r, Vec2{card.x + 18.0f, card.y + 11.0f}, HUD_PX, theme.text, GetSeatName(m, p));
        const bool isRespawning =
            m.GetPlayer(p).isHuman != 0 && ghostOf(static_cast<u8>(p)) != nullptr && c->isEliminated == 0;
        if (isRespawning) {
            std::snprintf(status, sizeof status, "%d 秒後回場",
                          std::max(1, static_cast<int>(std::ceil(c->respawnTimer))));
        }
        DrawUiText(r, Vec2{card.x + card.w - 12.0f, card.y + 12.0f}, HUD_PX - 2.0f,
                   isRespawning ? theme.textSoft : theme.text, status, TextAlign::Right);
    }
    // Countdown and the end.
    const f32 cy = screen.y + screen.h * 0.5f;
    if (s.phase == MatchPhase::Countdown) {
        std::snprintf(line, sizeof line, "%d", static_cast<int>(std::ceil(s.timer)));
        DrawStickerText(r, Vec2{cx, cy - 60.0f}, BIG_NUMBER_PX, theme.button, line, theme, GetTilt(4u, 4.0f));
        // Up under the top strip: the rigs stand at the bottom half, and you should see yours.
        constexpr f32 GOAL_WIDTH = 660.0f;
        constexpr f32 GOAL_PX = 26.0f;
        constexpr f32 KEYS_PX = 19.0f;
        const std::string rules = WrapText(text.goal, GOAL_PX, GOAL_WIDTH - 48.0f);
        const std::string keys =
            isHuman ? WrapText(FormatDriveLegend(m.GetPlayer(HUMAN_SEAT).design), KEYS_PX, GOAL_WIDTH - 48.0f)
                    : std::string{};
        const f32 rulesY = screen.y + TOP_STRIP_HEIGHT + 30.0f;
        const f32 twistY = rulesY + MeasureTextBlockHeight(rules, GOAL_PX) + 10.0f;
        const f32 keysY = twistY + (mutator != Mutator::None ? 30.0f : 0.0f);
        const f32 bottom = keys.empty() ? keysY : keysY + MeasureTextBlockHeight(keys, KEYS_PX) + 12.0f;
        const SDL_FRect goal{cx - GOAL_WIDTH * 0.5f, rulesY - 14.0f, GOAL_WIDTH, bottom - (rulesY - 14.0f)};
        DrawCard(r, GetRectCenter(goal), Vec2{goal.w, goal.h}, GetTilt(2u, 1.0f), theme.paper, theme, 4.0f);
        DrawUiText(r, Vec2{cx, rulesY}, GOAL_PX, theme.text, rules, TextAlign::Center);
        if (mutator != Mutator::None) {
            std::snprintf(line, sizeof line, "這一場：%s", GetMutatorName(mutator));
            DrawUiText(r, Vec2{cx, twistY}, 22.0f, theme.hazard, line, TextAlign::Center);
        }
        if (!keys.empty()) {
            DrawUiText(r, Vec2{cx, keysY}, KEYS_PX, theme.text, keys, TextAlign::Center);
        }
    }
    // Your keys stay on screen while you play, small, above your status card.
    if (s.phase == MatchPhase::Play && isHuman) {
        // With several people this is 1P's keyboard; the gamepads have A B X Y on the same keys.
        const std::string keys = std::string(m.PeopleCount() > 1 ? "1P　" : "") +
                                 (myGhost != nullptr ? "鬼魂：W A S D 移動　J 放陷阱"
                                                     : FormatDriveLegend(m.GetPlayer(HUMAN_SEAT).design));
        const f32 keyWidth = MeasureTextWidth(keys, KEY_HINT_PX);
        const f32 maxKeyWidth = screen.w - 64.0f;
        const f32 w = std::min(keyWidth, maxKeyWidth) + 24.0f;
        const std::string wrapped = keyWidth <= maxKeyWidth ? keys : WrapText(keys, KEY_HINT_PX, maxKeyWidth);
        const f32 height = MeasureTextBlockHeight(wrapped, KEY_HINT_PX) + 12.0f;
        const SDL_FRect hint{screen.x + 18.0f, screen.y + screen.h - STATUS_HEIGHT - 18.0f - height, w,
                             height};
        FillRect(r, hint, WithAlpha(theme.paper, 0.85f));
        DrawUiText(r, Vec2{hint.x + 12.0f, hint.y + 6.0f}, KEY_HINT_PX, theme.text, wrapped);
    }
    if (s.phase == MatchPhase::Play && GetContestClock(arena->world).time < 1.0f) {
        DrawStickerText(r, Vec2{cx, cy - 110.0f}, 120.0f, theme.button, "開始！", theme, GetTilt(6u, 4.0f));
    } else if (s.phase == MatchPhase::Outro) {
        DrawStickerText(r, Vec2{cx, cy - 100.0f}, 100.0f, theme.hazard, "結束！", theme, GetTilt(8u, 4.0f));
    }

    // Announcements, newest on top, each for a few seconds.
    const MatchFeed& feed = ecs::GetSingleton<MatchFeed>(m.world);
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
        FormatAnnouncement(m, a, b.text, sizeof b.text);
        const u8 who = a.type == GameEventType::Fall && a.other != NO_PLAYER ? a.other : a.player;
        b.color = who == NO_PLAYER ? theme.text : GetPlayerColor(theme, who);
        b.ageSeconds = 0.0f;
        bannerCount = std::min<u32>(bannerCount + 1, static_cast<u32>(banners.size()));
    }
    constexpr u32 VISIBLE_BANNERS = 2;
    for (u32 i = 0; i < std::min(bannerCount, VISIBLE_BANNERS); ++i) {
        Banner& b = banners[i];
        b.ageSeconds += frameSeconds;
        if (b.ageSeconds > BANNER_SECONDS || b.text[0] == '\0') {
            continue;
        }
        const f32 fade = std::clamp((BANNER_SECONDS - b.ageSeconds) / 0.4f, 0.0f, 1.0f);
        const f32 w = MeasureTextWidth(b.text, 22.0f) + 40.0f;
        const Vec2 c{screen.x + screen.w - 26.0f - w * 0.5f,
                     screen.y + TOP_STRIP_HEIGHT + 34.0f + static_cast<f32>(i) * 44.0f};
        const f32 angle = GetTilt(static_cast<u32>(b.text[0]) + i, 1.5f);
        DrawCard(r, c, Vec2{w, 38.0f}, angle, WithAlpha(theme.paper, fade), theme, 2.0f * fade);
        FillDisc(r, GetCardPoint(c, angle, Vec2{-w * 0.5f + 14.0f, 0.0f}), 6.0f, WithAlpha(b.color, fade));
        DrawUiText(r, Vec2{c.x + 6.0f, c.y - 13.0f}, 22.0f, WithAlpha(theme.text, fade), b.text,
                   TextAlign::Center, angle);
    }
}

} // namespace nuts_bolts::game
