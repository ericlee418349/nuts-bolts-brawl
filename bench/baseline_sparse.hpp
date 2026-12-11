#pragma once

#include <array>
#include <cstddef>
#include <limits>
#include <tuple>
#include <type_traits>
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
namespace prosthetic::bench::sparse {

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
    T* values() { return values_.data(); }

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

    // fn(Entity, Ts&...) for every entity that has all of Ts. Walks the smallest set in dense
    // order, reads its own value by dense position and checks `contains` only on the others.
    template <class... Ts, class Fn>
    void each(Fn&& fn) {
        const std::array<u32, sizeof...(Ts)> sizes{set<Ts>().size()...};
        std::size_t smallest = 0;
        for (std::size_t k = 1; k < sizes.size(); ++k) {
            if (sizes[k] < sizes[smallest]) {
                smallest = k;
            }
        }
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            ((I == smallest ? walk<I, Ts...>(fn) : void()), ...);
        }(std::index_sequence_for<Ts...>{});
    }

private:
    // Iteration driven by the D-th type of Ts.
    template <std::size_t D, class... Ts, class Fn>
    void walk(Fn& fn) {
        using Driver = std::tuple_element_t<D, std::tuple<Ts...>>;
        SparseSet<Driver>& driver = set<Driver>();
        const std::vector<Entity>& entities = driver.entities();
        Driver* values = driver.values();
        const std::size_t n = entities.size();
        for (std::size_t i = 0; i < n; ++i) {
            const Entity e = entities[i];
            if (!(otherHas<Driver, Ts>(e) && ...)) {
                continue;
            }
            fn(e, valueOf<Driver, Ts>(values, i, e)...);
        }
    }

    template <class Driver, class T>
    bool otherHas(Entity e) {
        if constexpr (std::is_same_v<Driver, T>) {
            (void)e;
            return true;
        } else {
            return set<T>().contains(e);
        }
    }

    template <class Driver, class T>
    T& valueOf(Driver* driverValues, std::size_t i, Entity e) {
        if constexpr (std::is_same_v<Driver, T>) {
            (void)e;
            return driverValues[i];
        } else {
            (void)driverValues;
            (void)i;
            return set<T>().get(e);
        }
    }

    std::tuple<SparseSet<Cs>...> sets_;
    std::vector<Entity> free_;
    Entity next_ = 0;
};

} // namespace prosthetic::bench::sparse
