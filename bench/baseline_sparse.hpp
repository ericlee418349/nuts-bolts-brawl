#pragma once

#include <array>
#include <cstddef>
#include <limits>
#include <tuple>
#include <utility>
#include <vector>

#include "core/types.hpp"

// Minimal pure sparse-set ECS used only as a benchmark baseline.
//
// Every component type has its own SparseSet (sparse index array + packed dense arrays).
// A view walks the smallest participating set in dense order and checks `contains` on
// the others, which is the classic EnTT-style "no groups" iteration strategy.
// Component types are fixed at compile time (a tuple of sets) so there is no type-erasure
// overhead; this is deliberately the best case for a sparse-set registry of this size.
namespace po::bench::sparse {

using Entity = u32;

template <class T>
class SparseSet {
public:
    static constexpr u32 kNone = std::numeric_limits<u32>::max();

    bool contains(Entity e) const { return e < sparse_.size() && sparse_[e] != kNone; }

    T& get(Entity e) { return values_[sparse_[e]]; }

    // Inserts or overwrites.
    T& insert(Entity e, T value) {
        if (e >= sparse_.size()) {
            sparse_.resize(static_cast<std::size_t>(e) + 1, kNone);
        }
        if (sparse_[e] != kNone) {
            values_[sparse_[e]] = std::move(value);
            return values_[sparse_[e]];
        }
        sparse_[e] = static_cast<u32>(dense_.size());
        dense_.push_back(e);
        values_.push_back(std::move(value));
        return values_.back();
    }

    // Swap-and-pop; does nothing if e is absent.
    void remove(Entity e) {
        if (!contains(e)) {
            return;
        }
        const u32 d = sparse_[e];
        const u32 last = static_cast<u32>(dense_.size() - 1);
        if (d != last) {
            dense_[d] = dense_[last];
            values_[d] = std::move(values_[last]);
            sparse_[dense_[d]] = d;
        }
        dense_.pop_back();
        values_.pop_back();
        sparse_[e] = kNone;
    }

    u32 size() const { return static_cast<u32>(dense_.size()); }
    const std::vector<Entity>& entities() const { return dense_; }

private:
    std::vector<u32> sparse_; // entity -> dense index
    std::vector<Entity> dense_;
    std::vector<T> values_;
};

template <class... Cs>
class Registry {
public:
    Entity create() {
        if (!free_.empty()) {
            const Entity e = free_.back();
            free_.pop_back();
            return e;
        }
        return next_++;
    }

    void destroy(Entity e) {
        (std::get<SparseSet<Cs>>(sets_).remove(e), ...);
        free_.push_back(e);
    }

    template <class T>
    T& add(Entity e, T value) {
        return std::get<SparseSet<T>>(sets_).insert(e, std::move(value));
    }

    template <class T>
    void remove(Entity e) {
        std::get<SparseSet<T>>(sets_).remove(e);
    }

    template <class T>
    SparseSet<T>& set() {
        return std::get<SparseSet<T>>(sets_);
    }

    u32 aliveCount() const { return next_ - static_cast<u32>(free_.size()); }

    // fn(Entity, Ts&...) for every entity that has all of Ts.
    template <class... Ts, class Fn>
    void each(Fn&& fn) {
        const std::array<u32, sizeof...(Ts)> sizes{set<Ts>().size()...};
        std::size_t smallest = 0;
        for (std::size_t k = 1; k < sizes.size(); ++k) {
            if (sizes[k] < sizes[smallest]) {
                smallest = k;
            }
        }
        const std::array<const std::vector<Entity>*, sizeof...(Ts)> drivers{&set<Ts>().entities()...};
        // Index loop: the driver set is not modified during iteration.
        const std::vector<Entity>& driver = *drivers[smallest];
        const std::size_t n = driver.size();
        for (std::size_t i = 0; i < n; ++i) {
            const Entity e = driver[i];
            if ((set<Ts>().contains(e) && ...)) {
                fn(e, set<Ts>().get(e)...);
            }
        }
    }

private:
    std::tuple<SparseSet<Cs>...> sets_;
    std::vector<Entity> free_;
    Entity next_ = 0;
};

} // namespace po::bench::sparse
