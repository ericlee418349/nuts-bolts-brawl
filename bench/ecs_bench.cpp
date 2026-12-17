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
    static constexpr nuts_bolts::ecs::Storage STORAGE = nuts_bolts::ecs::Storage::Sparse;
    f32 seconds;
};

constexpr f32 DT = 1.0f / 60.0f;
constexpr int CHECKSUM_STEPS = 10;
constexpr f64 REL_TOLERANCE = 1e-3;

// Order-independent fingerprint of a multiset of float values. All three implementations
// perform exactly the same float operations per entity (same expression, /fp:precise), so
// every value must be bit-identical across them regardless of iteration order. `hash` is a
// wrapping sum of mixed bit patterns: one skipped, duplicated or un-updated entity changes it.
// `sum` (double accumulation) is kept as a human-readable, tolerance-compared value.
struct Digest {
    f64 sum = 0.0;
    u64 hash = 0;
    u32 count = 0;

    static u64 Mix(u64 z) { // splitmix64 finalizer
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    void Add(f32 a, f32 b) {
        sum += f64{a} + f64{b};
        hash += Mix((u64{std::bit_cast<u32>(a)} << 32) | u64{std::bit_cast<u32>(b)});
        ++count;
    }
    void Add(f32 a) {
        sum += f64{a};
        hash += Mix(u64{std::bit_cast<u32>(a)});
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

std::vector<InitData> MakeInitData(u32 n) {
    nuts_bolts::Pcg32 rng(2026, 15);
    std::vector<InitData> out(n);
    for (InitData& d : out) {
        d.pos = {rng.NextInRange(-100.0f, 100.0f), rng.NextInRange(-100.0f, 100.0f)};
        d.vel = {rng.NextInRange(-1.0f, 1.0f), rng.NextInRange(-1.0f, 1.0f)};
        d.rot = {rng.NextInRange(-3.0f, 3.0f)};
        d.angVel = {rng.NextInRange(-1.0f, 1.0f)};
    }
    return out;
}

// 10% of [0, n), distinct, chosen by a partial Fisher-Yates shuffle driven by Pcg32(1, 1).
std::vector<u32> MakeToggleSelection(u32 n) {
    std::vector<u32> idx(n);
    for (u32 i = 0; i < n; ++i) {
        idx[i] = i;
    }
    nuts_bolts::Pcg32 rng(1, 1);
    const u32 k = n / 10;
    for (u32 i = 0; i < k; ++i) {
        const u32 j = i + rng.NextBelow(n - i);
        std::swap(idx[i], idx[j]);
    }
    idx.resize(k);
    return idx;
}

// The per-entity math, shared verbatim by every implementation (the OOP components inline
// the same expressions).
inline void Integrate(Pos& p, const Vel& v, f32 dt) {
    p.x += v.x * dt;
    p.y += v.y * dt;
}
inline void Integrate(Rot& r, const AngVel& w, f32 dt) {
    r.angle += w.omega * dt;
}

// ---- Implementation adapters (identical interface, so scenarios are written once) ---------

class EcsImpl {
public:
    static constexpr const char* NAME = "nuts_bolts::ecs";

    EcsImpl() {
        _world.RegisterComponent<Pos>("Pos");
        _world.RegisterComponent<Vel>("Vel");
        _world.RegisterComponent<Rot>("Rot");
        _world.RegisterComponent<AngVel>("AngVel");
        _world.RegisterComponent<StunnedTable>("StunnedTable");
        _world.RegisterComponent<StunnedSparse>("StunnedSparse");
    }

    void Spawn2(const std::vector<InitData>& init) {
        _entities.clear();
        _entities.reserve(init.size());
        for (const InitData& d : init) {
            _entities.push_back(_world.SpawnWith(Pos{d.pos}, Vel{d.vel}));
        }
    }
    void Spawn4(const std::vector<InitData>& init) {
        _entities.clear();
        _entities.reserve(init.size());
        for (const InitData& d : init) {
            _entities.push_back(_world.SpawnWith(Pos{d.pos}, Vel{d.vel}, Rot{d.rot}, AngVel{d.angVel}));
        }
    }
    void DestroyAll() {
        for (const nuts_bolts::ecs::Entity e : _entities) {
            _world.Destroy(e);
        }
        _entities.clear();
    }

    void Iterate2(f32 dt) {
        _world.Query<Pos, Vel>().EachChunk(
            [dt](std::span<const nuts_bolts::ecs::Entity>, std::span<Pos> p, std::span<Vel> v) {
                const std::size_t n = p.size();
                for (std::size_t i = 0; i < n; ++i) {
                    Integrate(p[i], v[i], dt);
                }
            });
    }
    void Iterate4(f32 dt) {
        _world.Query<Pos, Vel, Rot, AngVel>().EachChunk([dt](std::span<const nuts_bolts::ecs::Entity>,
                                                             std::span<Pos> p, std::span<Vel> v,
                                                             std::span<Rot> r, std::span<AngVel> w) {
            const std::size_t n = p.size();
            for (std::size_t i = 0; i < n; ++i) {
                Integrate(p[i], v[i], dt);
                Integrate(r[i], w[i], dt);
            }
        });
    }

    // Direct World::add/remove outside of any iteration (no CommandBuffer involved).
    template <class Stunned>
    void AddStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            _world.Add<Stunned>(_entities[i], Stunned{1.0f});
        }
    }
    template <class Stunned>
    void RemoveStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            _world.Remove<Stunned>(_entities[i]);
        }
    }

    Digest SumPos() {
        Digest s;
        _world.Query<Pos>().Each([&s](nuts_bolts::ecs::Entity, Pos& p) { s.Add(p.x, p.y); });
        return s;
    }
    Digest SumRot() {
        Digest s;
        _world.Query<Rot>().Each([&s](nuts_bolts::ecs::Entity, Rot& r) { s.Add(r.angle); });
        return s;
    }
    template <class Stunned>
    Digest SumStunnedPos() {
        Digest s;
        _world.Query<Pos, Stunned>().Each(
            [&s](nuts_bolts::ecs::Entity, Pos& p, Stunned&) { s.Add(p.x, p.y); });
        return s;
    }
    template <class Stunned>
    u32 StunnedCount() {
        return _world.Query<Stunned>().Count();
    }
    u32 AliveCount() const { return _world.EntityCount(); }

private:
    nuts_bolts::ecs::World _world;
    std::vector<nuts_bolts::ecs::Entity> _entities;
};

class SparseImpl {
public:
    static constexpr const char* NAME = "baseline_sparse";
    using Registry = nuts_bolts::bench::sparse::Registry<Pos, Vel, Rot, AngVel, StunnedTable, StunnedSparse>;
    using Entity = nuts_bolts::bench::sparse::Entity;

    void Spawn2(const std::vector<InitData>& init) {
        _entities.clear();
        _entities.reserve(init.size());
        for (const InitData& d : init) {
            const Entity e = _reg.Create();
            _reg.Add(e, d.pos);
            _reg.Add(e, d.vel);
            _entities.push_back(e);
        }
    }
    void Spawn4(const std::vector<InitData>& init) {
        _entities.clear();
        _entities.reserve(init.size());
        for (const InitData& d : init) {
            const Entity e = _reg.Create();
            _reg.Add(e, d.pos);
            _reg.Add(e, d.vel);
            _reg.Add(e, d.rot);
            _reg.Add(e, d.angVel);
            _entities.push_back(e);
        }
    }
    void DestroyAll() {
        for (const Entity e : _entities) {
            _reg.Destroy(e);
        }
        _entities.clear();
    }

    void Iterate2(f32 dt) {
        _reg.Each<Pos, Vel>([dt](Entity, Pos& p, Vel& v) { Integrate(p, v, dt); });
    }
    void Iterate4(f32 dt) {
        _reg.Each<Pos, Vel, Rot, AngVel>([dt](Entity, Pos& p, Vel& v, Rot& r, AngVel& w) {
            Integrate(p, v, dt);
            Integrate(r, w, dt);
        });
    }

    // Both Stunned variants are a plain set insert/remove here.
    template <class Stunned>
    void AddStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            _reg.Add(_entities[i], Stunned{1.0f});
        }
    }
    template <class Stunned>
    void RemoveStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            _reg.Remove<Stunned>(_entities[i]);
        }
    }

    Digest SumPos() {
        Digest s;
        _reg.Each<Pos>([&s](Entity, Pos& p) { s.Add(p.x, p.y); });
        return s;
    }
    Digest SumRot() {
        Digest s;
        _reg.Each<Rot>([&s](Entity, Rot& r) { s.Add(r.angle); });
        return s;
    }
    template <class Stunned>
    Digest SumStunnedPos() {
        Digest s;
        _reg.Each<Pos, Stunned>([&s](Entity, Pos& p, Stunned&) { s.Add(p.x, p.y); });
        return s;
    }
    template <class Stunned>
    u32 StunnedCount() {
        return _reg.Set<Stunned>().size();
    }
    u32 AliveCount() const { return _reg.AliveCount(); }

private:
    Registry _reg;
    std::vector<Entity> _entities;
};

class OopImpl {
public:
    static constexpr const char* NAME = "baseline_oop";

    void Spawn2(const std::vector<InitData>& init) {
        _scene.Reserve(init.size());
        for (const InitData& d : init) {
            nuts_bolts::bench::oop::GameObject* o = _scene.Create();
            o->AddComponent<nuts_bolts::bench::oop::PosComponent>(d.pos.x, d.pos.y);
            o->AddComponent<nuts_bolts::bench::oop::VelComponent>(d.vel.x, d.vel.y);
        }
    }
    void Spawn4(const std::vector<InitData>& init) {
        _scene.Reserve(init.size());
        for (const InitData& d : init) {
            nuts_bolts::bench::oop::GameObject* o = _scene.Create();
            o->AddComponent<nuts_bolts::bench::oop::PosComponent>(d.pos.x, d.pos.y);
            o->AddComponent<nuts_bolts::bench::oop::VelComponent>(d.vel.x, d.vel.y);
            o->AddComponent<nuts_bolts::bench::oop::RotComponent>(d.rot.angle);
            o->AddComponent<nuts_bolts::bench::oop::AngVelComponent>(d.angVel.omega);
        }
    }
    void DestroyAll() { _scene.Clear(); }

    // A naive OOP frame does not know about "queries": it updates every component.
    void Iterate2(f32 dt) { _scene.Update(dt); }
    void Iterate4(f32 dt) { _scene.Update(dt); }

    // There is a single Stunned component class; both variants push/erase it.
    template <class Stunned>
    void AddStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            _scene.At(i).AddComponent<nuts_bolts::bench::oop::StunnedComponent>(1.0f);
        }
    }
    template <class Stunned>
    void RemoveStunned(const std::vector<u32>& selection) {
        for (const u32 i : selection) {
            _scene.At(i).RemoveComponent<nuts_bolts::bench::oop::StunnedComponent>();
        }
    }

    Digest SumPos() {
        Digest s;
        for (std::size_t i = 0; i < _scene.size(); ++i) {
            if (const auto* p = _scene.At(i).GetComponent<nuts_bolts::bench::oop::PosComponent>()) {
                s.Add(p->x, p->y);
            }
        }
        return s;
    }
    Digest SumRot() {
        Digest s;
        for (std::size_t i = 0; i < _scene.size(); ++i) {
            if (const auto* r = _scene.At(i).GetComponent<nuts_bolts::bench::oop::RotComponent>()) {
                s.Add(r->angle);
            }
        }
        return s;
    }
    template <class Stunned>
    Digest SumStunnedPos() {
        Digest s;
        for (std::size_t i = 0; i < _scene.size(); ++i) {
            nuts_bolts::bench::oop::GameObject& o = _scene.At(i);
            if (o.GetComponent<nuts_bolts::bench::oop::StunnedComponent>() != nullptr) {
                const auto* p = o.GetComponent<nuts_bolts::bench::oop::PosComponent>();
                s.Add(p->x, p->y);
            }
        }
        return s;
    }
    template <class Stunned>
    u32 StunnedCount() {
        u32 n = 0;
        for (std::size_t i = 0; i < _scene.size(); ++i) {
            n += _scene.At(i).GetComponent<nuts_bolts::bench::oop::StunnedComponent>() != nullptr ? 1u : 0u;
        }
        return n;
    }
    u32 AliveCount() const { return static_cast<u32>(_scene.size()); }

private:
    nuts_bolts::bench::oop::Scene _scene;
};

// ---- Scenarios -----------------------------------------------------------------------------

enum class Scenario { Iterate2, Iterate4, ToggleTable, ToggleSparse, Churn };

const char* GetScenarioName(Scenario s) {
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
Checksum ToggleChecksum(const std::vector<InitData>& init, const std::vector<u32>& sel) {
    Impl impl;
    impl.Spawn2(init);
    impl.template AddStunned<Stunned>(sel);
    Checksum c;
    c.stunnedPos = impl.template SumStunnedPos<Stunned>();
    c.stunned = impl.template StunnedCount<Stunned>();
    impl.template RemoveStunned<Stunned>(sel);
    c.stunnedAfterRemove = impl.template StunnedCount<Stunned>();
    c.pos = impl.SumPos();
    c.alive = impl.AliveCount();
    return c;
}

template <class Impl>
Checksum RunChecksum(Scenario s, const std::vector<InitData>& init, const std::vector<u32>& sel) {
    Checksum c;
    switch (s) {
    case Scenario::Iterate2: {
        Impl impl;
        impl.Spawn2(init);
        for (int i = 0; i < CHECKSUM_STEPS; ++i) {
            impl.Iterate2(DT);
        }
        c.pos = impl.SumPos();
        c.alive = impl.AliveCount();
        break;
    }
    case Scenario::Iterate4: {
        Impl impl;
        impl.Spawn4(init);
        for (int i = 0; i < CHECKSUM_STEPS; ++i) {
            impl.Iterate4(DT);
        }
        c.pos = impl.SumPos();
        c.rot = impl.SumRot();
        c.alive = impl.AliveCount();
        break;
    }
    case Scenario::ToggleTable:
        c = ToggleChecksum<Impl, StunnedTable>(init, sel);
        break;
    case Scenario::ToggleSparse:
        c = ToggleChecksum<Impl, StunnedSparse>(init, sel);
        break;
    case Scenario::Churn: {
        Impl impl;
        // Twice, so the second round exercises index/slot reuse.
        for (int round = 0; round < 2; ++round) {
            impl.Spawn2(init);
            c.pos += impl.SumPos();
            impl.DestroyAll();
        }
        c.alive = impl.AliveCount(); // must be 0 everywhere
        break;
    }
    }
    return c;
}

bool IsCloseEnough(f64 a, f64 b) {
    const f64 scale = std::max({std::fabs(a), std::fabs(b), 1.0});
    return std::fabs(a - b) <= REL_TOLERANCE * scale;
}

bool IsSameDigest(const Digest& a, const Digest& b) {
    return a.hash == b.hash && a.count == b.count && IsCloseEnough(a.sum, b.sum);
}

bool IsSameChecksum(const Checksum& a, const Checksum& b) {
    return IsSameDigest(a.pos, b.pos) && IsSameDigest(a.rot, b.rot) &&
           IsSameDigest(a.stunnedPos, b.stunnedPos) && a.stunned == b.stunned &&
           a.stunnedAfterRemove == b.stunnedAfterRemove && a.alive == b.alive;
}

void PrintChecksum(const char* impl, const Checksum& c) {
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
bool CheckScenario(Scenario s, u32 n, const std::vector<InitData>& init, const std::vector<u32>& sel) {
    const Checksum ecs = RunChecksum<EcsImpl>(s, init, sel);
    const Checksum sparse = RunChecksum<SparseImpl>(s, init, sel);
    const Checksum oop = RunChecksum<OopImpl>(s, init, sel);
    const bool isSparseOk = IsSameChecksum(ecs, sparse);
    const bool isOopOk = IsSameChecksum(ecs, oop);
    if (isSparseOk && isOopOk) {
        std::printf("checksum ok: %-16s n=%-6u pos=%.3f hash=%016llx count=%u\n", GetScenarioName(s), n,
                    ecs.pos.sum, static_cast<unsigned long long>(ecs.pos.hash), ecs.pos.count);
        return true;
    }
    std::fprintf(stderr, "CHECKSUM MISMATCH in scenario '%s' (n=%u): %s%s disagree with %s\n",
                 GetScenarioName(s), n, isSparseOk ? "" : SparseImpl::NAME,
                 isOopOk ? "" : (isSparseOk ? OopImpl::NAME : " and baseline_oop"), EcsImpl::NAME);
    PrintChecksum(EcsImpl::NAME, ecs);
    PrintChecksum(SparseImpl::NAME, sparse);
    PrintChecksum(OopImpl::NAME, oop);
    return false;
}

// Timed run of one scenario for one implementation. Returns the median time per unit
// (entity, or toggled entity) in nanoseconds.
template <class Impl>
f64 RunScenario(ankerl::nanobench::Bench& bench, Scenario s, const std::vector<InitData>& init,
                const std::vector<u32>& sel) {
    namespace nb = ankerl::nanobench;
    const u32 n = static_cast<u32>(init.size());
    Impl impl; // setup below is outside the timed region
    switch (s) {
    case Scenario::Iterate2:
        impl.Spawn2(init);
        bench.batch(n).unit("entity").run(Impl::NAME, [&] { impl.Iterate2(DT); });
        break;
    case Scenario::Iterate4:
        impl.Spawn4(init);
        bench.batch(n).unit("entity").run(Impl::NAME, [&] { impl.Iterate4(DT); });
        break;
    case Scenario::ToggleTable:
        impl.Spawn2(init);
        bench.batch(sel.size()).unit("toggle").run(Impl::NAME, [&] {
            impl.template AddStunned<StunnedTable>(sel);
            impl.template RemoveStunned<StunnedTable>(sel);
        });
        break;
    case Scenario::ToggleSparse:
        impl.Spawn2(init);
        bench.batch(sel.size()).unit("toggle").run(Impl::NAME, [&] {
            impl.template AddStunned<StunnedSparse>(sel);
            impl.template RemoveStunned<StunnedSparse>(sel);
        });
        break;
    case Scenario::Churn:
        bench.batch(n).unit("entity").run(Impl::NAME, [&] {
            impl.Spawn2(init);
            impl.DestroyAll();
            nb::doNotOptimizeAway(impl.AliveCount());
        });
        break;
    }
    // Reading the final state keeps every store of the timed region observable.
    nb::doNotOptimizeAway(impl.SumPos().hash);
    // Result::median is seconds per Run() iteration; divide by the batch size for per-unit time.
    return bench.results().back().median(nb::Result::Measure::elapsed) / bench.batch() * 1e9;
}

struct Row {
    Scenario scenario;
    u32 n;
    f64 ecs;
    f64 sparse;
    f64 oop;
};

const char* GetBuildDescription() {
#if defined(NUTS_BOLTS_ENABLE_ASSERTS)
    return "NUTS_BOLTS_ENABLE_ASSERTS=ON";
#else
    return "NUTS_BOLTS_ENABLE_ASSERTS=OFF";
#endif
}

} // namespace

int main() {
    namespace nb = ankerl::nanobench;
    constexpr Scenario SCENARIOS[] = {Scenario::Iterate2, Scenario::Iterate4, Scenario::ToggleTable,
                                      Scenario::ToggleSparse, Scenario::Churn};
    constexpr u32 SIZES[] = {10000, 100000};

#if defined(_MSC_FULL_VER)
    std::printf("compiler: MSVC %d\n", _MSC_FULL_VER);
#elif defined(__clang__)
    std::printf("compiler: clang %s\n", __clang_version__);
#elif defined(__GNUC__)
    std::printf("compiler: gcc %s\n", __VERSION__);
#endif
#if defined(NDEBUG)
    std::printf("build: NDEBUG, %s\n\n", GetBuildDescription());
#else
    std::printf("build: debug (numbers are meaningless), %s\n\n", GetBuildDescription());
#endif

    // Correctness gate first: nothing is timed unless all implementations agree.
    for (const u32 n : SIZES) {
        const std::vector<InitData> init = MakeInitData(n);
        const std::vector<u32> sel = MakeToggleSelection(n);
        for (const Scenario s : SCENARIOS) {
            if (!CheckScenario(s, n, init, sel)) {
                return 1;
            }
        }
    }
    std::printf("\n");

    std::vector<Row> rows;
    for (const u32 n : SIZES) {
        const std::vector<InitData> init = MakeInitData(n);
        const std::vector<u32> sel = MakeToggleSelection(n);
        for (const Scenario s : SCENARIOS) {
            nb::Bench bench;
            bench.title(std::string(GetScenarioName(s)) + " n=" + std::to_string(n))
                .relative(true)
                .warmup(3)
                .epochs(11)
                .minEpochTime(std::chrono::milliseconds(40));
            Row row{s, n, 0.0, 0.0, 0.0};
            row.ecs = RunScenario<EcsImpl>(bench, s, init, sel);
            row.sparse = RunScenario<SparseImpl>(bench, s, init, sel);
            row.oop = RunScenario<OopImpl>(bench, s, init, sel);
            rows.push_back(row);
        }
    }

    std::printf("\n## Summary (median ns per entity; per toggled entity for toggle)\n\n");
    std::printf("| scenario | n | nuts_bolts::ecs | baseline_sparse | baseline_oop | oop / ecs |\n");
    std::printf("|---|---:|---:|---:|---:|---:|\n");
    for (const Row& r : rows) {
        std::printf("| %s | %u | %.2f | %.2f | %.2f | %.2fx |\n", GetScenarioName(r.scenario), r.n, r.ecs,
                    r.sparse, r.oop, r.oop / r.ecs);
    }
    return 0;
}
