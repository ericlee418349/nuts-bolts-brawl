#include "Replay/InputLog.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <type_traits>
#include <vector>

#include "Contest/ContestRules.hpp"
#include "Ecs/Singleton.hpp"
#include "Replay/StateHash.hpp"

namespace nuts_bolts::game {

u32 GetContestTickBudget(const Tuning& t) {
    const f32 seconds = t.durations.countdown + t.durations.event + t.durations.outro + 5.0f;
    return static_cast<u32>(seconds * t.physics.tickHz);
}

void RecordInputSystem(ecs::World& w, const ecs::TickContext& ctx) {
    InputLog& log = ecs::GetSingleton<InputLog>(w);
    if (log.isTruncated != 0) {
        return;
    }
    if (log.ticks.size() == log.ticks.capacity()) {
        log.isTruncated = 1;
        return;
    }
    if (log.playStart == NOT_STARTED && GetContestClock(w).isStarted != 0) {
        log.playStart = static_cast<u32>(log.ticks.size());
    }
    TickRecord r;
    for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
        r.frames[p] = ctx.GetInput(p);
    }
    r.hash = ComputeSimulationHash(w);
    log.ticks.push_back(r);
}

// ---- file format ----

namespace {

constexpr std::array<char, 5> MAGIC{'N', 'B', 'R', 'E', 'C'};
// Half an hour at 60 Hz. A file may also be as long as its own tuning lets one contest record
// (a fast tick rate or a long contest), so the loader takes whichever is larger.
constexpr u32 MAX_FILE_TICKS = 60u * 60u * 30u;

struct Writer {
    std::vector<u8> bytes;
    template <class T>
    void Put(const T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        std::array<u8, sizeof(T)> raw{};
        std::memcpy(raw.data(), &v, sizeof(T));
        bytes.insert(bytes.end(), raw.begin(), raw.end());
    }
};

struct Reader {
    const std::vector<u8>& bytes;
    std::size_t offset = 0;
    bool isOk = true;
    template <class T>
    T Get() {
        static_assert(std::is_trivially_copyable_v<T>);
        T v{};
        if (!isOk || bytes.size() - offset < sizeof(T)) {
            isOk = false;
            return v;
        }
        std::memcpy(&v, bytes.data() + offset, sizeof(T));
        offset += sizeof(T);
        return v;
    }
};

u32 CountTuningFields() {
    Tuning t = CreateDefaultTuning();
    u32 n = 0;
    VisitTuning(t, [&](const char*, f32&) { ++n; });
    return n;
}

} // namespace

bool SaveInputLog(const char* path, const InputLog& log, std::string& error) {
    Writer w;
    for (const char c : MAGIC) {
        w.Put(c);
    }
    w.Put(INPUT_LOG_VERSION);
    w.Put(static_cast<u8>(log.setup.contest));
    w.Put(static_cast<u8>(log.setup.playerCount));
    w.Put(log.setup.seed);
    w.Put(static_cast<u8>(log.setup.mutator));
    for (const Blueprint& bp : log.setup.designs) {
        w.Put(bp.count);
        for (const PartNode& n : bp.nodes) {
            w.Put(n); // eight single-byte fields: no padding
        }
    }
    Tuning t = log.tuning;
    w.Put(CountTuningFields());
    VisitTuning(t, [&](const char*, f32& v) { w.Put(v); });
    w.Put(HashTuning(t));
    w.Put(log.playStart);
    w.Put(log.isTruncated);
    w.Put(static_cast<u32>(log.ticks.size()));
    for (const TickRecord& r : log.ticks) {
        for (const InputFrame& f : r.frames) {
            w.Put(f);
        }
        w.Put(r.hash);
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

bool LoadInputLog(const char* path, InputLog& out, std::string& error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = std::string("cannot open ") + path;
        return false;
    }
    const std::vector<u8> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};

    Reader r{bytes};
    for (const char c : MAGIC) {
        if (r.Get<char>() != c) {
            error = "not an input log (bad magic)";
            return false;
        }
    }
    if (const u16 version = r.Get<u16>(); version != INPUT_LOG_VERSION) {
        error = "unsupported input log version " + std::to_string(version);
        return false;
    }
    InputLog log;
    const u8 id = r.Get<u8>();
    const u8 players = r.Get<u8>();
    log.setup.seed = r.Get<u64>();
    const u8 mutator = r.Get<u8>();
    if (!r.isOk || id >= CONTEST_COUNT || players == 0 || players > MAX_CONTESTANTS ||
        mutator >= MUTATOR_COUNT) {
        error = "bad event header";
        return false;
    }
    log.setup.contest = static_cast<ContestType>(id);
    log.setup.playerCount = players;
    log.setup.mutator = static_cast<Mutator>(mutator);
    for (Blueprint& bp : log.setup.designs) {
        bp.count = r.Get<u8>();
        for (PartNode& node : bp.nodes) {
            node = r.Get<PartNode>();
        }
        if (!r.isOk || bp.count > MAX_PARTS || !IsValidBlueprint(bp, MAX_PARTS)) {
            error = "bad blueprint";
            return false;
        }
    }
    if (r.Get<u32>() != CountTuningFields()) {
        error = "tuning layout differs from this build";
        return false;
    }
    Tuning t = CreateDefaultTuning();
    VisitTuning(t, [&](const char*, f32& v) { v = r.Get<f32>(); });
    if (r.Get<u64>() != HashTuning(t) || !r.isOk) {
        error = "tuning block is corrupt";
        return false;
    }
    if (std::string why; !ValidateTuning(t, why)) {
        error = "tuning out of range: " + why;
        return false;
    }
    log.tuning = t;
    log.playStart = r.Get<u32>();
    log.isTruncated = r.Get<u8>();
    const u32 count = r.Get<u32>();
    const u32 maxTicks = std::max(MAX_FILE_TICKS, GetContestTickBudget(t));
    if (!r.isOk || count > maxTicks || (log.playStart != NOT_STARTED && log.playStart >= count)) {
        error = "bad tick count";
        return false;
    }
    constexpr std::size_t TICK_BYTES = sizeof(InputFrame) * MAX_CONTESTANTS + sizeof(u64);
    if (bytes.size() - r.offset != static_cast<std::size_t>(count) * TICK_BYTES) {
        error = "file length does not match its tick count";
        return false;
    }
    log.ticks.resize(count);
    for (TickRecord& rec : log.ticks) {
        for (InputFrame& fr : rec.frames) {
            fr = r.Get<InputFrame>();
        }
        rec.hash = r.Get<u64>();
    }
    out = std::move(log);
    return true;
}

} // namespace nuts_bolts::game
