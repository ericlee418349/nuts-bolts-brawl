#include "Batch/Trial.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include <nlohmann/json.hpp>

#include "Arena/ContestArena.hpp"
#include "Arena/ReplayArena.hpp"
#include "Ecs/EventWorld.hpp"
#include "Ecs/Singleton.hpp"
#include "Replay/InputLog.hpp"
#include "Rig/RigComponents.hpp"
#include "Rig/RigEvents.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 DISTANCE_WINDOW = 10.0f; // seconds for distance10s

const char* GetBotName(BotType type) {
    switch (type) {
    case BotType::Utility:
        return "utility";
    case BotType::Sloppy:
        return "sloppy";
    case BotType::Masher:
        break;
    }
    return "masher";
}

f32 GetCoreX(ecs::World& w, const Contestant& c) {
    return w.IsAlive(c.rig) ? w.Get<physics::Pose>(c.rig)->position.x : 0.0f;
}

} // namespace

TrialResult RunTrial(const Tuning& tuning, const TrialSpec& spec, InputLog* log) {
    const u32 playerCount = std::min(spec.playerCount, MAX_CONTESTANTS);
    ContestSetup setup;
    setup.contest = spec.contest;
    setup.playerCount = playerCount;
    setup.designs = spec.designs;
    setup.seed = spec.seed;
    setup.mutator = spec.mutator;
    const std::unique_ptr<Arena> arena = CreateContestArena(tuning, setup);
    if (log != nullptr) {
        AttachInputLog(*arena, setup, tuning, static_cast<u32>(spec.seconds * tuning.physics.tickHz) + 600u);
    }
    StartContest(*arena);
    ecs::World& w = arena->world;

    std::vector<BotBrain> botTypes;
    botTypes.reserve(playerCount);
    std::array<f32, MAX_CONTESTANTS> startX{};
    std::array<f32, MAX_CONTESTANTS> bestX{};
    for (u32 p = 0; p < playerCount; ++p) {
        botTypes.push_back(MakeBot(spec.botTypes[p], static_cast<u8>(p), spec.seed * 31u + p));
        const Contestant* c = FindContestant(w, static_cast<u8>(p));
        startX[p] = c != nullptr ? GetCoreX(w, *c) : 0.0f;
        bestX[p] = startX[p];
    }

    TrialResult out;
    const f32 dt = 1.0f / tuning.physics.tickHz;
    const u64 limit = static_cast<u64>(spec.seconds * tuning.physics.tickHz);
    const u64 window = static_cast<u64>(DISTANCE_WINDOW * tuning.physics.tickHz);
    std::array<u32, MAX_CONTESTANTS> stuckTicks{};
    std::array<u32, MAX_CONTESTANTS> aliveTicks{};
    std::array<InputFrame, MAX_CONTESTANTS> frames{};
    u64 t = 0;
    for (; t < limit; ++t) {
        for (u32 p = 0; p < playerCount; ++p) {
            frames[p] = ThinkBot(w, botTypes[p], dt);
        }
        arena->Step(std::span<const InputFrame>(frames.data(), playerCount));
        ecs::ForEachEvent<BreakEvent>(w, [&](const BreakEvent& e) {
            if (e.player < playerCount) {
                ++out.seats[e.player].breaks;
            }
        });
        for (u32 p = 0; p < playerCount; ++p) {
            const Contestant* c = FindContestant(w, static_cast<u8>(p));
            if (c == nullptr || !w.IsAlive(c->rig)) {
                continue;
            }
            ++aliveTicks[p];
            const Rig& rig = *w.Get<Rig>(c->rig);
            const b2BodyId body = w.Get<physics::RigidBody>(c->rig)->id;
            const b2Vec2 v = b2Body_GetLinearVelocity(body);
            const f32 speed = std::sqrt(v.x * v.x + v.y * v.y);
            const bool isUpsideDown = std::cos(w.Get<physics::Pose>(c->rig)->angle) < -0.5f;
            if (speed < STUCK_SPEED && (rig.isGrounded == 0 || isUpsideDown)) {
                ++stuckTicks[p];
            }
            if (t < window) {
                bestX[p] = std::max(bestX[p], GetCoreX(w, *c));
            }
        }
        if (HasContestEnded(*arena)) { // the same end as a match: rules, time limit or finish rush
            ++t;
            break;
        }
    }
    out.ticks = t;
    out.seconds = static_cast<f32>(t) * dt;
    const f32 minutes = std::max(out.seconds / 60.0f, 1e-3f);

    const Ranking ranking = RankContest(*arena);
    for (u32 i = 0; i < ranking.count; ++i) {
        out.seats[ranking.order[i]].finishPlace = static_cast<u8>(ranking.place[i] + 1);
    }
    for (u32 p = 0; p < playerCount; ++p) {
        SeatResult& s = out.seats[p];
        if (const Contestant* c = FindContestant(w, static_cast<u8>(p))) {
            s.isFinished = c->isFinished;
            s.finishTime = c->finishTime;
            s.progress = c->progress;
            s.ringKnockouts = c->ringKnockouts;
            s.goals = c->goals;
            s.falls = c->falls;
        }
        s.distance10s = bestX[p] - startX[p];
        s.stuckFraction =
            aliveTicks[p] > 0 ? static_cast<f32>(stuckTicks[p]) / static_cast<f32>(aliveTicks[p]) : 1.0f;
        s.breaksPerMinute = static_cast<f32>(s.breaks) / minutes;
        if (spec.botTypes[p] == BotType::Utility && s.stuckFraction >= SUSPICIOUS_STUCK) {
            out.isSuspicious = 1;
        }
    }
    out.hash = arena->ComputeStateHash();
    if (log != nullptr) {
        *log = std::move(ecs::GetSingleton<InputLog>(w));
    }
    return out;
}

std::string FormatTrialJson(const TrialSpec& spec, const TrialResult& r, std::span<const std::string> names) {
    nlohmann::json j;
    j["suite"] = SUITE_NAMES[static_cast<u32>(spec.suite)];
    j["event"] = CONTEST_KEYS[static_cast<u32>(spec.contest)];
    j["seed"] = spec.seed;
    j["mutator"] = MUTATOR_KEYS[static_cast<u32>(spec.mutator)];
    j["ticks"] = r.ticks;
    j["seconds"] = r.seconds;
    char hash[17];
    std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(r.hash));
    j["hash"] = hash;
    j["suspicious"] = r.isSuspicious != 0;
    nlohmann::json seats = nlohmann::json::array();
    for (u32 p = 0; p < std::min(spec.playerCount, MAX_CONTESTANTS); ++p) {
        const SeatResult& s = r.seats[p];
        const i16 id = spec.designIds[p];
        nlohmann::json seat;
        seat["design"] = id == RANDOM_WILD       ? std::string("random-wild")
                         : id == RANDOM_SENSIBLE ? std::string("random-sensible")
                         : id >= 0 && static_cast<std::size_t>(id) < names.size()
                             ? names[static_cast<std::size_t>(id)]
                             : std::string("unknown");
        seat["bot"] = GetBotName(spec.botTypes[p]);
        seat["place"] = s.finishPlace;
        seat["finished"] = s.isFinished != 0;
        seat["finishTime"] = s.finishTime;
        seat["progress"] = s.progress;
        seat["distance10s"] = s.distance10s;
        seat["stuck"] = s.stuckFraction;
        seat["breaks"] = s.breaks;
        seat["breaksPerMinute"] = s.breaksPerMinute;
        seat["kos"] = s.ringKnockouts;
        seat["goals"] = s.goals;
        seat["falls"] = s.falls;
        std::array<u32, PART_TYPE_COUNT> parts{};
        const Blueprint& bp = spec.designs[p];
        for (u32 i = 0; i < bp.count; ++i) {
            ++parts[static_cast<u32>(bp.nodes[i].type)];
        }
        seat["parts"] = parts;
        seats.push_back(std::move(seat));
    }
    j["seats"] = std::move(seats);
    return j.dump();
}

} // namespace nuts_bolts::game
