#pragma once

#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

#include "core/assert.hpp"
#include "core/types.hpp"
#include "core/vector_growth.hpp"
#include "ecs/component.hpp"
#include "ecs/entity.hpp"

namespace nuts_bolts::ecs {

class World;

// Records structural changes (spawn/add/remove/destroy) so they can be applied later, when
// no query is iterating. World owns one instance, reachable through World::Commands().
//
// Recording order is application order. Ops whose entity is no longer alive when they are
// applied (for example because an earlier op destroyed it) are skipped and counted.
//
// Storage: a vector of ops plus one raw payload buffer that holds the component values of
// add ops, each aligned for its type. Ops refer to payloads by offset because the buffer
// may be reallocated while recording. Flush() and Clear() keep all capacity, so a
// steady-state record/flush cycle allocates nothing.
//
// Unlike a plain byte vector, the payload buffer is relocated by moving each non-trivial
// value, so components with self-referencing state stay valid.
class CommandBuffer {
public:
    // The largest component alignment a payload can hold.
    static constexpr u32 MAX_PAYLOAD_ALIGN = 64;

    // owner and types must outlive the buffer (World declares its registry first).
    CommandBuffer(World& owner, const ComponentTypes& types) : _owner(owner), _types(types) {}
    ~CommandBuffer() {
        Clear();
        Release();
    }

    CommandBuffer(const CommandBuffer&) = delete;
    CommandBuffer& operator=(const CommandBuffer&) = delete;

    // Creates the entity immediately (NOT deferred), in the empty archetype (id 0). Safe during
    // iteration because queries never visit the empty archetype. Components are added with Add()
    // and applied at Flush(). Because the entity already exists, Clear() or a flush that throws
    // before reaching its add ops leaves it alive and component-less; record a Destroy() or
    // destroy it directly if that matters.
    Entity Spawn();

    // Records adding T (overwriting an existing T) to e.
    template <class T>
    void Add(Entity e, T value) {
        static_assert(std::is_nothrow_move_constructible_v<T>,
                      "components must be nothrow move constructible");
        static_assert(alignof(T) <= MAX_PAYLOAD_ALIGN,
                      "component alignment exceeds CommandBuffer payload alignment");
        const ComponentId id = _types.GetId<T>();
        // Allocate everything that can throw before constructing the payload, so a failure
        // leaves neither a leaked value nor an advanced payload cursor.
        ReserveOneMore(_commands);
        const u32 offset = ReservePayload(static_cast<u32>(sizeof(T)), static_cast<u32>(alignof(T)));
        ::new (_payload + offset) T(std::move(value));
        _commands.push_back(Command{CommandType::Add, e, id, offset});
    }

    // Records removing T from e (a no-op at flush time if e has no T).
    template <class T>
    void Remove(Entity e) {
        _commands.push_back(Command{CommandType::Remove, e, _types.GetId<T>(), 0});
    }

    // Records destroying e.
    void Destroy(Entity e) { _commands.push_back(Command{CommandType::Destroy, e, INVALID_COMPONENT, 0}); }

    // Applies all recorded ops in order, then clears. w must be the owning World, and flush
    // must not be called during iteration.
    void Flush(World& w);

    // Drops all recorded ops, destroying unapplied payloads. Keeps capacity.
    void Clear();

    u32 Pending() const { return static_cast<u32>(_commands.size()); }
    // Ops skipped because their entity was dead when applied; cumulative since construction.
    u32 SkippedOps() const { return _skipped; }

private:
    enum class CommandType : u8 { Add, Remove, Destroy };

    struct Command {
        CommandType type;
        Entity entity;
        ComponentId component;
        u32 offset; // payload offset, Add only
    };

    // Returns the aligned offset of size bytes of new payload space (growing the buffer if needed).
    u32 ReservePayload(u32 size, u32 align);
    void DestroyPayload(const Command& command); // no-op unless command is a non-trivial Add
    void GrowPayload(std::size_t minCapacity);
    void Release();

    World& _owner;
    const ComponentTypes& _types;
    std::vector<Command> _commands;
    std::byte* _payload = nullptr; // aligned to MAX_PAYLOAD_ALIGN
    std::size_t _payloadSize = 0;
    std::size_t _payloadCapacity = 0;
    u32 _skipped = 0;
};

} // namespace nuts_bolts::ecs
