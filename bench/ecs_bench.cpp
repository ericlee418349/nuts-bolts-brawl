// ECS benchmark: nuts_bolts::ecs (archetype) vs a pure sparse-set registry vs naive OOP GameObjects.
//
// Every scenario is first run through a correctness gate: the same deterministic workload is
// applied to all three implementations and their Pos (and Rot) digests must agree: an exact
// order-independent hash of the bit patterns plus the entity count, and the double-accumulated
// sum within relative 1e-3. Otherwise the program prints the offending scenario and exits with 1.
// Only then are the timed runs executed. Setup always happens outside the timed region.

#define ANKERL_NANOBENCH_IMPLEMENT
#include <nanobench.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string>
#include <vector>

#include "baseline_oop.hpp"
#include "baseline_sparse.hpp"
#include "core/rng.hpp"
#include "core/types.hpp"
#include "ecs/world.hpp"

namespace {

using nuts_bolts::f32;
using nuts_bolts::f64;
using nuts_bolts::u32;
using nuts_bolts::u64;

// ---- Bench-local component types ----------------------------------------------------------

struct Pos {
    f32 x;
    f32 y;
};
struct Vel {
    f32 x;
    f32 y;
};
struct Rot {
    f32 angle;
};
struct AngVel {
    f32 omega;
};
struct StunnedTable {
    f32 seconds;
};
struct StunnedSparse {
    static constexpr nuts_bolts::ecs::Storage kStorage = nuts_bolts::ecs::Storage::Sparse;
    f32 seconds;
};

constexpr f32 kDt = 1.0f / 60.0f;
constexpr int kChecksumSteps = 10;
constexpr f64 kRelTolerance = 1e-3;

// Order-independent fingerprint of a multiset of float values. All three implementations
// perform exactly the same float operations per entity (same expression, /fp:precise), so
// every value must be bit-identical across them regardless of iteration order. `hash` is a
// wrapping sum of mixed bit patterns: one skipped, duplicated or un-updated entity changes it.
// `sum` (double accumulation) is kept as a human-readable, tolerance-compared value.
struct Digest {
    f64 sum = 0.0;
    u64 hash = 0;
    u32 count = 0;

    static u64 mix(u64 z) { // splitmix64 finalizer
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    void add(f32 a, f32 b) {
        sum += f64{a} + f64{b};
        hash += mix((u64{std::bit_cast<u32>(a)} << 32) | u64{std::bit_cast<u32>(b)});
        ++count;
    }
    void add(f32 a) {
        sum += f64{a};
        hash += mix(u64{std::bit_cast<u32>(a)});
        ++count;
    }
    Digest& operator+=(const Digest& o) {
        sum += o.sum;
        hash += o.hash;
        count += o.count;
        return *this;
    }
};

// Initial values shared by all implementations.
struct InitData {
    Pos pos;
    Vel vel;
    Rot rot;
    AngVel angVel;
};

std::vector<InitData> makeInitData(u32 n) {
    nuts_bolts::Pcg32 rng(2026, 15);
    std::vector<InitData> out(n);
    for (InitData& d : out) {
        d.pos = {rng.nextInRange(-100.0f, 100.0f), rng.nextInRange(-100.0f, 100.0f)};
        d.vel = {rng.nextInRange(-1.0f, 1.0f), rng.nextInRange(-1.0f, 1.0f)};
        d.rot = {rng.nextInRange(-3.0f, 3.0f)};
        d.angVel = {rng.nextInRange(-1.0f, 1.0f)};
    }
    return out;
}

// 10% of [0, n), distinct, chosen by a partial Fisher-Yates shuffle driven by Pcg32(1, 1).
std::vector<u32> makeToggleSelection(u32 n) {
    std::vector<u32> idx(n);
    for (u32 i = 0; i < n; ++i) {
        idx[i] = i;
    }
    nuts_bolts::Pcg32 rng(1, 1);
    const u32 k = n / 10;
    for (u32 i = 0; i < k; ++i) {
        const u32 j = i + rng.nextBelow(n - i);
        std::swap(idx[i], idx[j]);
    }
    idx.resize(k);
    return idx;
}

// The per-entity math, shared verbatim by every implementation (the OOP components inline
// the same expressions).
inline void integrate(Pos& p, const Vel& v, f32 dt) {
    p.x += v.x * dt;
    p.y += v.y * dt;
}
inline void integrate(Rot& r, const AngVel& w, f32 dt) {
    r.angle += w.omega * dt;
}

// ---- Implementation adapters (identical interface, so scenarios are written once) ---------

class EcsImpl {
public:
    static constexpr const char* kName = "nuts_bolts::ecs";

    EcsImpl() {
        world_.registerComponent<Pos>("Pos");
        world_.registerComponent<Vel>("Vel");
        world_.registerComponent<Rot>("Rot");
        world_.registerComponent<AngVel>("AngVel");
        world_.registerComponent<StunnedTable>("StunnedTable");
        world_.registerComponent<StunnedSparse>("StunnedSparse");
    }

    void spawn2(const std::vector<InitData>& init) {
        entities_.clear();
        entities_.reserve(init.size());
        for (const InitData& d : init) {
            entities_.push_back(world_.spawnWith(Pos{d.pos}, Vel{d.vel}));
        }
    }
    void spawn4(const std::vector<InitData>& init) {
        entities_.clear();
        entities_.reserve(init.size());
        for (const InitData& d : init) {
            entities_.push_back(world_.spawnWith(Pos{d.pos}, Vel{d.vel}, Rot{d.rot}, AngVel{d.angVel}));
        }
    }
    void destroyAll() {
        for (const nuts_bolts::ecs::Entity e : entities_) {
            world_.destroy(e);
        }
        entities_.clear();
    }

    void iterate2(f32 dt) {
        world_.query<Pos, Vel>().eachChunk(
            [dt](std::span<const nuts_bolts::ecs::Entity>, std::span<Pos> p, std::span<Vel> v) {
                const std::size_t n = p.size();
                for (std::size_t i = 0; i < n; ++i) {
                    integrate(p[i], v[i], dt);
                }
            });
    }
    void iterate4(f32 dt) {
        world_.query<Pos, Vel, Rot, AngVel>().eachChunk([dt](std::span<const nuts_bolts::ecs::Entity>,
                                                             std::span<Pos> p, std::span<Vel> v,
                                                             std::span<Rot> r, std::span<AngVel> w) {
            const std::size_t n = p.size();
            for (std::size_t i = 0; i < n; ++i) {
                integrate(p[i], v[i], dt);
                integrate(r[i], w[i], dt);
            }
        });
    }

    // Direct World::add/remove outside of any iteration (no CommandBuffer involved).
    template <class Stunned>
    void addStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            world_.add<Stunned>(entities_[i], Stunned{1.0f});
        }
    }
    template <class Stunned>
    void removeStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            world_.remove<Stunned>(entities_[i]);
        }
    }

    Digest sumPos() {
        Digest s;
        world_.query<Pos>().each([&s](nuts_bolts::ecs::Entity, Pos& p) { s.add(p.x, p.y); });
        return s;
    }
    Digest sumRot() {
        Digest s;
        world_.query<Rot>().each([&s](nuts_bolts::ecs::Entity, Rot& r) { s.add(r.angle); });
        return s;
    }
    template <class Stunned>
    Digest sumStunnedPos() {
        Digest s;
        world_.query<Pos, Stunned>().each(
            [&s](nuts_bolts::ecs::Entity, Pos& p, Stunned&) { s.add(p.x, p.y); });
        return s;
    }
    template <class Stunned>
    u32 stunnedCount() {
        return world_.query<Stunned>().count();
    }
    u32 aliveCount() const { return world_.entityCount(); }

private:
    nuts_bolts::ecs::World world_;
    std::vector<nuts_bolts::ecs::Entity> entities_;
};

class SparseImpl {
public:
    static constexpr const char* kName = "baseline_sparse";
    using Registry = nuts_bolts::bench::sparse::Registry<Pos, Vel, Rot, AngVel, StunnedTable, StunnedSparse>;
    using Entity = nuts_bolts::bench::sparse::Entity;

    void spawn2(const std::vector<InitData>& init) {
        entities_.clear();
        entities_.reserve(init.size());
        for (const InitData& d : init) {
            const Entity e = reg_.create();
            reg_.add(e, d.pos);
            reg_.add(e, d.vel);
            entities_.push_back(e);
        }
    }
    void spawn4(const std::vector<InitData>& init) {
        entities_.clear();
        entities_.reserve(init.size());
        for (const InitData& d : init) {
            const Entity e = reg_.create();
            reg_.add(e, d.pos);
            reg_.add(e, d.vel);
            reg_.add(e, d.rot);
            reg_.add(e, d.angVel);
            entities_.push_back(e);
        }
    }
    void destroyAll() {
        for (const Entity e : entities_) {
            reg_.destroy(e);
        }
        entities_.clear();
    }

    void iterate2(f32 dt) {
        reg_.each<Pos, Vel>([dt](Entity, Pos& p, Vel& v) { integrate(p, v, dt); });
    }
    void iterate4(f32 dt) {
        reg_.each<Pos, Vel, Rot, AngVel>([dt](Entity, Pos& p, Vel& v, Rot& r, AngVel& w) {
            integrate(p, v, dt);
            integrate(r, w, dt);
        });
    }

    // Both Stunned variants are a plain set insert/remove here.
    template <class Stunned>
    void addStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            reg_.add(entities_[i], Stunned{1.0f});
        }
    }
    template <class Stunned>
    void removeStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            reg_.remove<Stunned>(entities_[i]);
        }
    }

    Digest sumPos() {
        Digest s;
        reg_.each<Pos>([&s](Entity, Pos& p) { s.add(p.x, p.y); });
        return s;
    }
    Digest sumRot() {
        Digest s;
        reg_.each<Rot>([&s](Entity, Rot& r) { s.add(r.angle); });
        return s;
    }
    template <class Stunned>
    Digest sumStunnedPos() {
        Digest s;
        reg_.each<Pos, Stunned>([&s](Entity, Pos& p, Stunned&) { s.add(p.x, p.y); });
        return s;
    }
    template <class Stunned>
    u32 stunnedCount() {
        return reg_.set<Stunned>().size();
    }
    u32 aliveCount() const { return reg_.aliveCount(); }

private:
    Registry reg_;
    std::vector<Entity> entities_;
};

class OopImpl {
public:
    static constexpr const char* kName = "baseline_oop";

    void spawn2(const std::vector<InitData>& init) {
        scene_.reserve(init.size());
        for (const InitData& d : init) {
            nuts_bolts::bench::oop::GameObject* o = scene_.create();
            o->addComponent<nuts_bolts::bench::oop::PosComponent>(d.pos.x, d.pos.y);
            o->addComponent<nuts_bolts::bench::oop::VelComponent>(d.vel.x, d.vel.y);
        }
    }
    void spawn4(const std::vector<InitData>& init) {
        scene_.reserve(init.size());
        for (const InitData& d : init) {
            nuts_bolts::bench::oop::GameObject* o = scene_.create();
            o->addComponent<nuts_bolts::bench::oop::PosComponent>(d.pos.x, d.pos.y);
            o->addComponent<nuts_bolts::bench::oop::VelComponent>(d.vel.x, d.vel.y);
            o->addComponent<nuts_bolts::bench::oop::RotComponent>(d.rot.angle);
            o->addComponent<nuts_bolts::bench::oop::AngVelComponent>(d.angVel.omega);
        }
    }
    void destroyAll() { scene_.clear(); }

    // A naive OOP frame does not know about "queries": it updates every component.
    void iterate2(f32 dt) { scene_.update(dt); }
    void iterate4(f32 dt) { scene_.update(dt); }

    // There is a single Stunned component class; both variants push/erase it.
    template <class Stunned>
    void addStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            scene_.at(i).addComponent<nuts_bolts::bench::oop::StunnedComponent>(1.0f);
        }
    }
    template <class Stunned>
    void removeStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            scene_.at(i).removeComponent<nuts_bolts::bench::oop::StunnedComponent>();
        }
    }

    Digest sumPos() {
        Digest s;
        for (std::size_t i = 0; i < scene_.size(); ++i) {
            if (const auto* p = scene_.at(i).getComponent<nuts_bolts::bench::oop::PosComponent>()) {
                s.add(p->x, p->y);
            }
        }
        return s;
    }
    Digest sumRot() {
        Digest s;
        for (std::size_t i = 0; i < scene_.size(); ++i) {
            if (const auto* r = scene_.at(i).getComponent<nuts_bolts::bench::oop::RotComponent>()) {
                s.add(r->angle);
            }
        }
        return s;
    }
    template <class Stunned>
    Digest sumStunnedPos() {
        Digest s;
        for (std::size_t i = 0; i < scene_.size(); ++i) {
            nuts_bolts::bench::oop::GameObject& o = scene_.at(i);
            if (o.getComponent<nuts_bolts::bench::oop::StunnedComponent>() != nullptr) {
                const auto* p = o.getComponent<nuts_bolts::bench::oop::PosComponent>();
                s.add(p->x, p->y);
            }
        }
        return s;
    }
    template <class Stunned>
    u32 stunnedCount() {
        u32 n = 0;
        for (std::size_t i = 0; i < scene_.size(); ++i) {
            n += scene_.at(i).getComponent<nuts_bolts::bench::oop::StunnedComponent>() != nullptr ? 1u : 0u;
        }
        return n;
    }
    u32 aliveCount() const { return static_cast<u32>(scene_.size()); }

private:
    nuts_bolts::bench::oop::Scene scene_;
};

// ---- Scenarios -----------------------------------------------------------------------------

enum class Scenario { Iterate2, Iterate4, ToggleTable, ToggleSparse, Churn };

const char* getScenarioName(Scenario s) {
    switch (s) {
    case Scenario::Iterate2:
        return "iterate2";
    case Scenario::Iterate4:
        return "iterate4";
    case Scenario::ToggleTable:
        return "toggle (Table)";
    case Scenario::ToggleSparse:
        return "toggle (Sparse)";
    case Scenario::Churn:
        return "churn";
    }
    return "?";
}

// Values every implementation must agree on after the gate workload of a scenario.
struct Checksum {
    Digest pos;
    Digest rot;
    Digest stunnedPos;
    u32 stunned = 0;            // after the add phase
    u32 stunnedAfterRemove = 0; // must be 0
    u32 alive = 0;
};

template <class Impl, class Stunned>
Checksum toggleChecksum(const std::vector<InitData>& init, const std::vector<u32>& sel) {
    Impl impl;
    impl.spawn2(init);
    impl.template addStunned<Stunned>(sel);
    Checksum c;
    c.stunnedPos = impl.template sumStunnedPos<Stunned>();
    c.stunned = impl.template stunnedCount<Stunned>();
    impl.template removeStunned<Stunned>(sel);
    c.stunnedAfterRemove = impl.template stunnedCount<Stunned>();
    c.pos = impl.sumPos();
    c.alive = impl.aliveCount();
    return c;
}

template <class Impl>
Checksum runChecksum(Scenario s, const std::vector<InitData>& init, const std::vector<u32>& sel) {
    Checksum c;
    switch (s) {
    case Scenario::Iterate2: {
        Impl impl;
        impl.spawn2(init);
        for (int i = 0; i < kChecksumSteps; ++i) {
            impl.iterate2(kDt);
        }
        c.pos = impl.sumPos();
        c.alive = impl.aliveCount();
        break;
    }
    case Scenario::Iterate4: {
        Impl impl;
        impl.spawn4(init);
        for (int i = 0; i < kChecksumSteps; ++i) {
            impl.iterate4(kDt);
        }
        c.pos = impl.sumPos();
        c.rot = impl.sumRot();
        c.alive = impl.aliveCount();
        break;
    }
    case Scenario::ToggleTable:
        c = toggleChecksum<Impl, StunnedTable>(init, sel);
        break;
    case Scenario::ToggleSparse:
        c = toggleChecksum<Impl, StunnedSparse>(init, sel);
        break;
    case Scenario::Churn: {
        Impl impl;
        // Twice, so the second round exercises index/slot reuse.
        for (int round = 0; round < 2; ++round) {
            impl.spawn2(init);
            c.pos += impl.sumPos();
            impl.destroyAll();
        }
        c.alive = impl.aliveCount(); // must be 0 everywhere
        break;
    }
    }
    return c;
}

bool isCloseEnough(f64 a, f64 b) {
    const f64 scale = std::max({std::fabs(a), std::fabs(b), 1.0});
    return std::fabs(a - b) <= kRelTolerance * scale;
}

bool isSameDigest(const Digest& a, const Digest& b) {
    return a.hash == b.hash && a.count == b.count && isCloseEnough(a.sum, b.sum);
}

bool isSameChecksum(const Checksum& a, const Checksum& b) {
    return isSameDigest(a.pos, b.pos) && isSameDigest(a.rot, b.rot) &&
           isSameDigest(a.stunnedPos, b.stunnedPos) && a.stunned == b.stunned &&
           a.stunnedAfterRemove == b.stunnedAfterRemove && a.alive == b.alive;
}

void printChecksum(const char* impl, const Checksum& c) {
    std::fprintf(
        stderr,
        "  %-16s pos=%.6f/%016llx/%u rot=%.6f/%016llx/%u stunnedPos=%.6f/%016llx/%u (sum/hash/count) "
        "stunned=%u stunnedAfterRemove=%u alive=%u\n",
        impl, c.pos.sum, static_cast<unsigned long long>(c.pos.hash), c.pos.count, c.rot.sum,
        static_cast<unsigned long long>(c.rot.hash), c.rot.count, c.stunnedPos.sum,
        static_cast<unsigned long long>(c.stunnedPos.hash), c.stunnedPos.count, c.stunned,
        c.stunnedAfterRemove, c.alive);
}

// Returns false (after printing a diagnostic) if the implementations disagree.
bool checkScenario(Scenario s, u32 n, const std::vector<InitData>& init, const std::vector<u32>& sel) {
    const Checksum ecs = runChecksum<EcsImpl>(s, init, sel);
    const Checksum sparse = runChecksum<SparseImpl>(s, init, sel);
    const Checksum oop = runChecksum<OopImpl>(s, init, sel);
    const bool isSparseOk = isSameChecksum(ecs, sparse);
    const bool isOopOk = isSameChecksum(ecs, oop);
    if (isSparseOk && isOopOk) {
        std::printf("checksum ok: %-16s n=%-6u pos=%.3f hash=%016llx count=%u\n", getScenarioName(s), n,
                    ecs.pos.sum, static_cast<unsigned long long>(ecs.pos.hash), ecs.pos.count);
        return true;
    }
    std::fprintf(stderr, "CHECKSUM MISMATCH in scenario '%s' (n=%u): %s%s disagree with %s\n",
                 getScenarioName(s), n, isSparseOk ? "" : SparseImpl::kName,
                 isOopOk ? "" : (isSparseOk ? OopImpl::kName : " and baseline_oop"), EcsImpl::kName);
    printChecksum(EcsImpl::kName, ecs);
    printChecksum(SparseImpl::kName, sparse);
    printChecksum(OopImpl::kName, oop);
    return false;
}

// Timed run of one scenario for one implementation. Returns the median time per unit
// (entity, or toggled entity) in nanoseconds.
template <class Impl>
f64 runScenario(ankerl::nanobench::Bench& bench, Scenario s, const std::vector<InitData>& init,
                const std::vector<u32>& sel) {
    namespace nb = ankerl::nanobench;
    const u32 n = static_cast<u32>(init.size());
    Impl impl; // setup below is outside the timed region
    switch (s) {
    case Scenario::Iterate2:
        impl.spawn2(init);
        bench.batch(n).unit("entity").run(Impl::kName, [&] { impl.iterate2(kDt); });
        break;
    case Scenario::Iterate4:
        impl.spawn4(init);
        bench.batch(n).unit("entity").run(Impl::kName, [&] { impl.iterate4(kDt); });
        break;
    case Scenario::ToggleTable:
        impl.spawn2(init);
        bench.batch(sel.size()).unit("toggle").run(Impl::kName, [&] {
            impl.template addStunned<StunnedTable>(sel);
            impl.template removeStunned<StunnedTable>(sel);
        });
        break;
    case Scenario::ToggleSparse:
        impl.spawn2(init);
        bench.batch(sel.size()).unit("toggle").run(Impl::kName, [&] {
            impl.template addStunned<StunnedSparse>(sel);
            impl.template removeStunned<StunnedSparse>(sel);
        });
        break;
    case Scenario::Churn:
        bench.batch(n).unit("entity").run(Impl::kName, [&] {
            impl.spawn2(init);
            impl.destroyAll();
            nb::doNotOptimizeAway(impl.aliveCount());
        });
        break;
    }
    // Reading the final state keeps every store of the timed region observable.
    nb::doNotOptimizeAway(impl.sumPos().hash);
    // Result::median is seconds per run() iteration; divide by the batch size for per-unit time.
    return bench.results().back().median(nb::Result::Measure::elapsed) / bench.batch() * 1e9;
}

struct Row {
    Scenario scenario;
    u32 n;
    f64 ecs;
    f64 sparse;
    f64 oop;
};

const char* getBuildDescription() {
#if defined(NUTS_BOLTS_ENABLE_ASSERTS)
    return "NUTS_BOLTS_ENABLE_ASSERTS=ON";
#else
    return "NUTS_BOLTS_ENABLE_ASSERTS=OFF";
#endif
}

} // namespace

int main() {
    namespace nb = ankerl::nanobench;
    constexpr Scenario kScenarios[] = {Scenario::Iterate2, Scenario::Iterate4, Scenario::ToggleTable,
                                       Scenario::ToggleSparse, Scenario::Churn};
    constexpr u32 kSizes[] = {10000, 100000};

#if defined(_MSC_FULL_VER)
    std::printf("compiler: MSVC %d\n", _MSC_FULL_VER);
#elif defined(__clang__)
    std::printf("compiler: clang %s\n", __clang_version__);
#elif defined(__GNUC__)
    std::printf("compiler: gcc %s\n", __VERSION__);
#endif
#if defined(NDEBUG)
    std::printf("build: NDEBUG, %s\n\n", getBuildDescription());
#else
    std::printf("build: debug (numbers are meaningless), %s\n\n", getBuildDescription());
#endif

    // Correctness gate first: nothing is timed unless all implementations agree.
    for (const u32 n : kSizes) {
        const std::vector<InitData> init = makeInitData(n);
        const std::vector<u32> sel = makeToggleSelection(n);
        for (const Scenario s : kScenarios) {
            if (!checkScenario(s, n, init, sel)) {
                return 1;
            }
        }
    }
    std::printf("\n");

    std::vector<Row> rows;
    for (const u32 n : kSizes) {
        const std::vector<InitData> init = makeInitData(n);
        const std::vector<u32> sel = makeToggleSelection(n);
        for (const Scenario s : kScenarios) {
            nb::Bench bench;
            bench.title(std::string(getScenarioName(s)) + " n=" + std::to_string(n))
                .relative(true)
                .warmup(3)
                .epochs(11)
                .minEpochTime(std::chrono::milliseconds(40));
            Row row{s, n, 0.0, 0.0, 0.0};
            row.ecs = runScenario<EcsImpl>(bench, s, init, sel);
            row.sparse = runScenario<SparseImpl>(bench, s, init, sel);
            row.oop = runScenario<OopImpl>(bench, s, init, sel);
            rows.push_back(row);
        }
    }

    std::printf("\n## Summary (median ns per entity; per toggled entity for toggle)\n\n");
    std::printf("| scenario | n | nuts_bolts::ecs | baseline_sparse | baseline_oop | oop / ecs |\n");
    std::printf("|---|---:|---:|---:|---:|---:|\n");
    for (const Row& r : rows) {
        std::printf("| %s | %u | %.2f | %.2f | %.2f | %.2fx |\n", getScenarioName(r.scenario), r.n, r.ecs,
                    r.sparse, r.oop, r.oop / r.ecs);
    }
    return 0;
}
