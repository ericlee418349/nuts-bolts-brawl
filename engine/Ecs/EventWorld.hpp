#pragma once

#include <array>
#include <variant>

#include "Core/Types.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"

namespace nuts_bolts::ecs {

// Events are entities that live for one tick, in a World of their own beside the main one
// (ADR 0018). Systems send them while iterating the main World, where spawning is not allowed,
// and they never take an entity index or an archetype from it, so sending an event cannot change
// what the simulation does next or what it hashes.

// The most events a tick can keep.
inline constexpr u32 MAX_EVENTS = 256;

// Singleton of the main World: where its events live. Whoever owns the main World owns both.
struct EventWorld {
    World* world;
};

// Singleton of the event World.
struct EventQueue {
    u32 count; // events sent since the last ClearEvents
    u32 capacity;
};

// On every event: its place among this tick's events, so that readers of several types see them
// in the order they happened.
struct EventOrder {
    u32 index;
};

// Makes events the event World of w; at most capacity events are kept per tick. The caller
// registers the event types in events.
void AttachEventWorld(World& w, World& events, u32 capacity = MAX_EVENTS);

World& GetEventWorld(World& w);
const EventQueue& GetEventQueue(World& w);

// Destroys every event. Call it at the start of a tick, so that they can be read until the next.
void ClearEvents(World& w);

// Sends an event; dropped when this tick already has as many as the queue keeps.
template <class Event>
void SendEvent(World& w, const Event& event) {
    World& events = GetEventWorld(w);
    EventQueue& queue = GetSingleton<EventQueue>(events);
    if (queue.count < queue.capacity) {
        const EventOrder order{queue.count++};
        events.SpawnWith(order, event);
    }
}

namespace detail {

template <class... Events>
struct EventTypes {};

// ForEachEvent<A, B> and ForEachEvent<std::variant<A, B>> ask for the same events.
template <class... Events>
struct ListEventTypes {
    using Type = EventTypes<Events...>;
};
template <class... Events>
struct ListEventTypes<std::variant<Events...>> {
    using Type = EventTypes<Events...>;
};

// One event on its way to fn, its type folded into call.
template <class Fn>
struct EventSlot {
    const void* event = nullptr;
    void (*call)(Fn&, const void*) = nullptr;
};

template <class Event, class Fn>
void CollectEvents(World& events, std::array<EventSlot<Fn>, MAX_EVENTS>& slots) {
    events.Query<EventOrder, Event>().Each([&](Entity, const EventOrder& order, const Event& event) {
        slots[order.index].event = &event;
        slots[order.index].call = [](Fn& fn, const void* sent) { fn(*static_cast<const Event*>(sent)); };
    });
}

template <class Fn, class... Events>
void VisitEvents(World& w, Fn& fn, EventTypes<Events...>) {
    const u32 count = GetEventQueue(w).count;
    if (count == 0) {
        return;
    }
    World& events = GetEventWorld(w);
    std::array<EventSlot<Fn>, MAX_EVENTS> slots{};
    (CollectEvents<Events>(events, slots), ...);
    for (u32 i = 0; i < count; ++i) {
        if (slots[i].event != nullptr) {
            slots[i].call(fn, slots[i].event);
        }
    }
}

} // namespace detail

// Calls fn(const Event&) for each of this tick's events of the given types, or of a variant's
// alternatives, in the order they happened. fn must not send or clear events.
template <class... Events, class Fn>
void ForEachEvent(World& w, Fn&& fn) {
    detail::VisitEvents(w, fn, typename detail::ListEventTypes<Events...>::Type{});
}

} // namespace nuts_bolts::ecs
