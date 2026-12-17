#include "batch/trial.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include <nlohmann/json.hpp>

#include "arena/event_arena.hpp"
#include "arena/replay_arena.hpp"
#include "ecs/singleton.hpp"
#include "replay/input_log.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kDistanceWindow = 10.0f; // seconds for distance10s

const char* getBotName(BotType type) {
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

f32 getCoreX(ecs::World& w, const Contestant& c) {
    return w.isAlive(c.rig) ? w.get<physics::Pose>(c.rig)->position.x : 0.0f;
}

} // namespace

TrialResult runTrial(const Tuning& tuning, const TrialSpec& spec, InputLog* log) {
    const u32 playerCount = std::min(spec.playerCount, kMaxContestants);
    ContestSetup setup;
    setup.contest = spec.contest;
    setup.playerCount = playerCount;
    setup.designs = spec.designs;
    setup.seed = spec.seed;
    setup.mutator = spec.mutator;
    const std::unique_ptr<Arena> arena = createContestArena(tuning, setup);
    if (log != nullptr) {
        attachInputLog(*arena, setup, tuning, static_cast<u32>(spec.seconds * tuning.physics.tickHz) + 600u);
    }
    startContest(*arena);
    ecs::World& w = arena->world;

    std::vector<BotBrain> botTypes;
    botTypes.reserve(playerCount);
    std::array<f32, kMaxContestants> startX{};
    std::array<f32, kMaxContestants> bestX{};
    for (u32 p = 0; p < playerCount; ++p) {
        botTypes.push_back(makeBot(spec.botTypes[p], static_cast<u8>(p), spec.seed * 31u + p));
        const Contestant* c = findContestant(w, static_cast<u8>(p));
        startX[p] = c != nullptr ? getCoreX(w, *c) : 0.0f;
        bestX[p] = startX[p];
    }

    TrialResult out;
    const f32 dt = 1.0f / tuning.physics.tickHz;
    const u64 limit = static_cast<u64>(spec.seconds * tuning.physics.tickHz);
    const u64 window = static_cast<u64>(kDistanceWindow * tuning.physics.tickHz);
    std::array<u32, kMaxContestants> stuckTicks{};
    std::array<u32, kMaxContestants> aliveTicks{};
    std::array<InputFrame, kMaxContestants> frames{};
    u64 t = 0;
    for (; t < limit; ++t) {
        for (u32 p = 0; p < playerCount; ++p) {
            frames[p] = thinkBot(w, botTypes[p], dt);
        }
        arena->step(std::span<const InputFrame>(frames.data(), playerCount));
        for (const GameEvent& e : ecs::getSingleton<GameEvents>(w).events) {
            if (e.type == GameEventType::Break && e.player < playerCount) {
                ++out.seats[e.player].breaks;
            }
        }
        for (u32 p = 0; p < playerCount; ++p) {
            const Contestant* c = findContestant(w, static_cast<u8>(p));
            if (c == nullptr || !w.isAlive(c->rig)) {
                continue;
            }
            ++aliveTicks[p];
            const Rig& rig = *w.get<Rig>(c->rig);
            const b2BodyId body = w.get<physics::RigidBody>(c->rig)->id;
            const b2Vec2 v = b2Body_GetLinearVelocity(body);
            const f32 speed = std::sqrt(v.x * v.x + v.y * v.y);
            const bool isUpsideDown = std::cos(w.get<physics::Pose>(c->rig)->angle) < -0.5f;
            if (speed < kStuckSpeed && (rig.isGrounded == 0 || isUpsideDown)) {
                ++stuckTicks[p];
            }
            if (t < window) {
                bestX[p] = std::max(bestX[p], getCoreX(w, *c));
            }
        }
        if (hasContestEnded(*arena)) { // the same end as a match: rules, time limit or finish rush
            ++t;
            break;
        }
    }
    out.ticks = t;
    out.seconds = static_cast<f32>(t) * dt;
    const f32 minutes = std::max(out.seconds / 60.0f, 1e-3f);

    const Ranking ranking = rankContest(*arena);
    for (u32 i = 0; i < ranking.count; ++i) {
        out.seats[ranking.order[i]].finishPlace = static_cast<u8>(ranking.place[i] + 1);
    }
    for (u32 p = 0; p < playerCount; ++p) {
        SeatResult& s = out.seats[p];
        if (const Contestant* c = findContestant(w, static_cast<u8>(p))) {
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
        if (spec.botTypes[p] == BotType::Utility && s.stuckFraction >= kSuspiciousStuck) {
            out.isSuspicious = 1;
        }
    }
    out.hash = arena->computeStateHash();
    if (log != nullptr) {
        *log = std::move(ecs::getSingleton<InputLog>(w));
    }
    return out;
}

std::string formatTrialJson(const TrialSpec& spec, const TrialResult& r, std::span<const std::string> names) {
    nlohmann::json j;
    j["suite"] = kSuiteNames[static_cast<u32>(spec.suite)];
    j["event"] = kContestKeys[static_cast<u32>(spec.contest)];
    j["seed"] = spec.seed;
    j["mutator"] = kMutatorKeys[static_cast<u32>(spec.mutator)];
    j["ticks"] = r.ticks;
    j["seconds"] = r.seconds;
    char hash[17];
    std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(r.hash));
    j["hash"] = hash;
    j["suspicious"] = r.isSuspicious != 0;
    nlohmann::json seats = nlohmann::json::array();
    for (u32 p = 0; p < std::min(spec.playerCount, kMaxContestants); ++p) {
        const SeatResult& s = r.seats[p];
        const i16 id = spec.designIds[p];
        nlohmann::json seat;
        seat["design"] = id == kRandomWild       ? std::string("random-wild")
                         : id == kRandomSensible ? std::string("random-sensible")
                         : id >= 0 && static_cast<std::size_t>(id) < names.size()
                             ? names[static_cast<std::size_t>(id)]
                             : std::string("unknown");
        seat["bot"] = getBotName(spec.botTypes[p]);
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
        std::array<u32, kPartTypeCount> parts{};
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
