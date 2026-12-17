#include "Ecs/EventWorld.hpp"

#include "Core/Assert.hpp"
#include "Ecs/DestroyAll.hpp"

namespace nuts_bolts::ecs {

void AttachEventWorld(World& w, World& events, u32 capacity) {
    NUTS_BOLTS_ASSERT(capacity <= MAX_EVENTS, "more events than ForEachEvent can order");
    w.RegisterComponent<EventWorld>("EventWorld");
    w.SpawnWith(EventWorld{&events});
    events.RegisterComponent<EventQueue>("EventQueue");
    events.RegisterComponent<EventOrder>("EventOrder");
    events.SpawnWith(EventQueue{0, capacity});
}

World& GetEventWorld(World& w) {
    return *GetSingleton<EventWorld>(w).world;
}

const EventQueue& GetEventQueue(World& w) {
    return GetSingleton<EventQueue>(GetEventWorld(w));
}

void ClearEvents(World& w) {
    World& events = GetEventWorld(w);
    DestroyAll<EventOrder>(events);
    GetSingleton<EventQueue>(events).count = 0;
}

} // namespace nuts_bolts::ecs
