#include "replay/input_log.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <span>
#include <type_traits>
#include <vector>

#include "ecs/singleton.hpp"
#include "event/events.hpp"

namespace nuts_bolts::game {

u32 eventTickBudget(const Tuning& t) {
    const f32 seconds = t.durations.countdown + t.durations.event + t.durations.outro + 5.0f;
    return static_cast<u32>(seconds * t.physics.tickHz);
}

void attachInputLog(Arena& arena, const EventSetup& setup, const Tuning& tuning, u32 reserveTicks) {
    InputLog log;
    log.setup = setup;
    log.tuning = tuning;
    log.ticks.reserve(reserveTicks);
    arena.world.spawnWith(std::move(log));
    arena.scheduler.add(ecs::Phase::Record, "recordInput", &recordInputSystem);
}

void recordInputSystem(ecs::World& w, const ecs::TickContext& ctx) {
    InputLog& log = ecs::singleton<InputLog>(w);
    if (log.truncated != 0) {
        return;
    }
    if (log.ticks.size() == log.ticks.capacity()) {
        log.truncated = 1;
        return;
    }
    if (log.playStart == kNotStarted && eventClock(w).started != 0) {
        log.playStart = static_cast<u32>(log.ticks.size());
    }
    TickRecord r;
    for (u32 p = 0; p < kMaxContestants; ++p) {
        r.frames[p] = ctx.input(p);
    }
    r.hash = simulationHash(w);
    log.ticks.push_back(r);
}

std::unique_ptr<Arena> replayArena(const InputLog& log) {
    return createEventArena(log.tuning, log.setup);
}

u64 replayTick(Arena& arena, const InputLog& log, u32 i) {
    if (i == log.playStart) {
        startEvent(arena);
    }
    const u32 players = std::min(log.setup.players, kMaxContestants);
    arena.step(std::span<const InputFrame>(log.ticks[i].frames.data(), players));
    return arena.stateHash();
}

ReplayCheck verifyInputLog(const InputLog& log) {
    ReplayCheck check;
    const std::unique_ptr<Arena> arena = replayArena(log);
    for (u32 i = 0; i < log.ticks.size(); ++i) {
        const u64 h = replayTick(*arena, log, i);
        if (h != log.ticks[i].hash && check.firstMismatch == kNoMismatch) {
            check.firstMismatch = i;
        }
        check.finalHash = h;
        ++check.ticks;
    }
    return check;
}

// ---- file format ----

namespace {

constexpr std::array<char, 5> kMagic{'N', 'B', 'R', 'E', 'C'};
// Half an hour at 60 Hz. A file may also be as long as its own tuning lets one event record
// (a fast tick rate or a long event), so the loader takes whichever is larger.
constexpr u32 kMaxFileTicks = 60u * 60u * 30u;

struct Writer {
    std::vector<u8> bytes;
    template <class T>
    void put(const T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        std::array<u8, sizeof(T)> raw{};
        std::memcpy(raw.data(), &v, sizeof(T));
        bytes.insert(bytes.end(), raw.begin(), raw.end());
    }
};

struct Reader {
    const std::vector<u8>& bytes;
    std::size_t at = 0;
    bool ok = true;
    template <class T>
    T get() {
        static_assert(std::is_trivially_copyable_v<T>);
        T v{};
        if (!ok || bytes.size() - at < sizeof(T)) {
            ok = false;
            return v;
        }
        std::memcpy(&v, bytes.data() + at, sizeof(T));
        at += sizeof(T);
        return v;
    }
};

u32 tuningFieldCount() {
    Tuning t = defaultTuning();
    u32 n = 0;
    visitTuning(t, [&](const char*, f32&) { ++n; });
    return n;
}

} // namespace

bool saveInputLog(const char* path, const InputLog& log, std::string& error) {
    Writer w;
    for (const char c : kMagic) {
        w.put(c);
    }
    w.put(kInputLogVersion);
    w.put(static_cast<u8>(log.setup.id));
    w.put(static_cast<u8>(log.setup.players));
    w.put(log.setup.seed);
    w.put(static_cast<u8>(log.setup.mutator));
    for (const Blueprint& bp : log.setup.designs) {
        w.put(bp.count);
        for (const PartNode& n : bp.nodes) {
            w.put(n); // eight single-byte fields: no padding
        }
    }
    Tuning t = log.tuning;
    w.put(tuningFieldCount());
    visitTuning(t, [&](const char*, f32& v) { w.put(v); });
    w.put(hashTuning(t));
    w.put(log.playStart);
    w.put(log.truncated);
    w.put(static_cast<u32>(log.ticks.size()));
    for (const TickRecord& r : log.ticks) {
        for (const InputFrame& f : r.frames) {
            w.put(f);
        }
        w.put(r.hash);
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        error = std::string("cannot open ") + path + " for writing";
        return false;
    }
    file.write(reinterpret_cast<const char*>(w.bytes.data()), static_cast<std::streamsize>(w.bytes.size()));
    file.close();
    if (!file) {
        error = std::string("cannot write ") + path;
        return false;
    }
    return true;
}

bool loadInputLog(const char* path, InputLog& out, std::string& error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = std::string("cannot open ") + path;
        return false;
    }
    const std::vector<u8> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};

    Reader r{bytes};
    for (const char c : kMagic) {
        if (r.get<char>() != c) {
            error = "not an input log (bad magic)";
            return false;
        }
    }
    if (const u16 version = r.get<u16>(); version != kInputLogVersion) {
        error = "unsupported input log version " + std::to_string(version);
        return false;
    }
    InputLog log;
    const u8 id = r.get<u8>();
    const u8 players = r.get<u8>();
    log.setup.seed = r.get<u64>();
    const u8 mutator = r.get<u8>();
    if (!r.ok || id >= kEventCount || players == 0 || players > kMaxContestants || mutator >= kMutatorCount) {
        error = "bad event header";
        return false;
    }
    log.setup.id = static_cast<EventId>(id);
    log.setup.players = players;
    log.setup.mutator = static_cast<Mutator>(mutator);
    for (Blueprint& bp : log.setup.designs) {
        bp.count = r.get<u8>();
        for (PartNode& node : bp.nodes) {
            node = r.get<PartNode>();
        }
        if (!r.ok || bp.count > kMaxParts || !validate(bp, kMaxParts)) {
            error = "bad blueprint";
            return false;
        }
    }
    if (r.get<u32>() != tuningFieldCount()) {
        error = "tuning layout differs from this build";
        return false;
    }
    Tuning t = defaultTuning();
    visitTuning(t, [&](const char*, f32& v) { v = r.get<f32>(); });
    if (r.get<u64>() != hashTuning(t) || !r.ok) {
        error = "tuning block is corrupt";
        return false;
    }
    if (std::string why; !validateTuning(t, why)) {
        error = "tuning out of range: " + why;
        return false;
    }
    log.tuning = t;
    log.playStart = r.get<u32>();
    log.truncated = r.get<u8>();
    const u32 count = r.get<u32>();
    const u32 maxTicks = std::max(kMaxFileTicks, eventTickBudget(t));
    if (!r.ok || count > maxTicks || (log.playStart != kNotStarted && log.playStart >= count)) {
        error = "bad tick count";
        return false;
    }
    constexpr std::size_t kTickBytes = sizeof(InputFrame) * kMaxContestants + sizeof(u64);
    if (bytes.size() - r.at != static_cast<std::size_t>(count) * kTickBytes) {
        error = "file length does not match its tick count";
        return false;
    }
    log.ticks.resize(count);
    for (TickRecord& rec : log.ticks) {
        for (InputFrame& fr : rec.frames) {
            fr = r.get<InputFrame>();
        }
        rec.hash = r.get<u64>();
    }
    out = std::move(log);
    return true;
}

} // namespace nuts_bolts::game
