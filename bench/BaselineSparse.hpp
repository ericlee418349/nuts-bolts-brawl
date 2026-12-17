#pragma once

#include <array>
#include <cstddef>
#include <limits>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "Core/Types.hpp"

// Minimal pure sparse-set ECS used only as a benchmark baseline.
//
// Every component type has its own SparseSet (sparse index array + packed dense arrays).
// A view walks the smallest participating set in dense order and checks `contains` on
// the others, which is the classic EnTT-style "no groups" iteration strategy.
// Component types are fixed at compile time (a tuple of sets) so there is no type-erasure
// overhead; this is deliberately the best case for a sparse-set registry of this size.
namespace nuts_bolts::bench::sparse {

using Entity = u32;

template <class T>
class SparseSet {
public:
    static constexpr u32 NONE = std::numeric_limits<u32>::max();

    bool Contains(Entity e) const { return e < _sparse.size() && _sparse[e] != NONE; }

    T& Get(Entity e) { return _values[_sparse[e]]; }

    // Inserts or overwrites.
    T& Insert(Entity e, T value) {
        if (e >= _sparse.size()) {
            _sparse.resize(static_cast<std::size_t>(e) + 1, NONE);
        }
        if (_sparse[e] != NONE) {
            _values[_sparse[e]] = std::move(value);
            return _values[_sparse[e]];
        }
        _sparse[e] = static_cast<u32>(_dense.size());
        _dense.push_back(e);
        _values.push_back(std::move(value));
        return _values.back();
    }

    // Swap-and-pop; does nothing if e is absent.
    void Remove(Entity e) {
        if (!Contains(e)) {
            return;
        }
        const u32 d = _sparse[e];
        const u32 last = static_cast<u32>(_dense.size() - 1);
        if (d != last) {
            _dense[d] = _dense[last];
            _values[d] = std::move(_values[last]);
            _sparse[_dense[d]] = d;
        }
        _dense.pop_back();
        _values.pop_back();
        _sparse[e] = NONE;
    }

    u32 size() const { return static_cast<u32>(_dense.size()); }
    const std::vector<Entity>& Entities() const { return _dense; }
    T* Values() { return _values.data(); }

private:
    std::vector<u32> _sparse; // entity -> dense index
    std::vector<Entity> _dense;
    std::vector<T> _values;
};

template <class... Cs>
class Registry {
public:
    Entity Create() {
        if (!_free.empty()) {
            const Entity e = _free.back();
            _free.pop_back();
            return e;
        }
        return _next++;
    }

    void Destroy(Entity e) {
        (std::get<SparseSet<Cs>>(_sets).Remove(e), ...);
        _free.push_back(e);
    }

    template <class T>
    T& Add(Entity e, T value) {
        return std::get<SparseSet<T>>(_sets).Insert(e, std::move(value));
    }

    template <class T>
    void Remove(Entity e) {
        std::get<SparseSet<T>>(_sets).Remove(e);
    }

    template <class T>
    SparseSet<T>& Set() {
        return std::get<SparseSet<T>>(_sets);
    }

    u32 AliveCount() const { return _next - static_cast<u32>(_free.size()); }

    // fn(Entity, Ts&...) for every entity that has all of Ts. Walks the smallest set in dense
    // order, reads its own value by dense position and checks `contains` only on the others.
    template <class... Ts, class Fn>
    void Each(Fn&& fn) {
        const std::array<u32, sizeof...(Ts)> sizes{Set<Ts>().size()...};
        std::size_t smallest = 0;
        for (std::size_t k = 1; k < sizes.size(); ++k) {
            if (sizes[k] < sizes[smallest]) {
                smallest = k;
            }
        }
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            ((I == smallest ? Walk<I, Ts...>(fn) : void()), ...);
        }(std::index_sequence_for<Ts...>{});
    }

private:
    // Iteration driven by the D-th type of Ts.
    template <std::size_t D, class... Ts, class Fn>
    void Walk(Fn& fn) {
        using Driver = std::tuple_element_t<D, std::tuple<Ts...>>;
        SparseSet<Driver>& driver = Set<Driver>();
        const std::vector<Entity>& entities = driver.Entities();
        Driver* values = driver.Values();
        const std::size_t n = entities.size();
        for (std::size_t i = 0; i < n; ++i) {
            const Entity e = entities[i];
            if (!(OtherHas<Driver, Ts>(e) && ...)) {
                continue;
            }
            fn(e, ValueOf<Driver, Ts>(values, i, e)...);
        }
    }

    template <class Driver, class T>
    bool OtherHas(Entity e) {
        if constexpr (std::is_same_v<Driver, T>) {
            (void)e;
            return true;
        } else {
            return Set<T>().Contains(e);
        }
    }

    template <class Driver, class T>
    T& ValueOf(Driver* driverValues, std::size_t i, Entity e) {
        if constexpr (std::is_same_v<Driver, T>) {
            (void)e;
            return driverValues[i];
        } else {
            (void)driverValues;
            (void)i;
            return Set<T>().Get(e);
        }
    }

    std::tuple<SparseSet<Cs>...> _sets;
    std::vector<Entity> _free;
    Entity _next = 0;
};

} // namespace nuts_bolts::bench::sparse
