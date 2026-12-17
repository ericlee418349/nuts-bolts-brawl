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
// no query is iterating. World owns one instance, reachable through World::commands().
//
// Recording order is application order. Ops whose entity is no longer alive when they are
// applied (for example because an earlier op destroyed it) are skipped and counted.
//
// Storage: a vector of ops plus one raw payload buffer that holds the component values of
// add ops, each aligned for its type. Ops refer to payloads by offset because the buffer
// may be reallocated while recording. flush() and clear() keep all capacity, so a
// steady-state record/flush cycle allocates nothing.
//
// Unlike a plain byte vector, the payload buffer is relocated by moving each non-trivial
// value, so components with self-referencing state stay valid.
class CommandBuffer {
public:
    // The largest component alignment a payload can hold.
    static constexpr u32 kMaxPayloadAlign = 64;

    // owner and types must outlive the buffer (World declares its registry first).
    CommandBuffer(World& owner, const ComponentTypes& types) : owner_(owner), types_(types) {}
    ~CommandBuffer() {
        clear();
        release();
    }

    CommandBuffer(const CommandBuffer&) = delete;
    CommandBuffer& operator=(const CommandBuffer&) = delete;

    // Creates the entity immediately (NOT deferred), in the empty archetype (id 0). Safe during
    // iteration because queries never visit the empty archetype. Components are added with add()
    // and applied at flush(). Because the entity already exists, clear() or a flush that throws
    // before reaching its add ops leaves it alive and component-less; record a destroy() or
    // destroy it directly if that matters.
    Entity spawn();

    // Records adding T (overwriting an existing T) to e.
    template <class T>
    void add(Entity e, T value) {
        static_assert(std::is_nothrow_move_constructible_v<T>,
                      "components must be nothrow move constructible");
        static_assert(alignof(T) <= kMaxPayloadAlign,
                      "component alignment exceeds CommandBuffer payload alignment");
        const ComponentId id = types_.getId<T>();
        // Allocate everything that can throw before constructing the payload, so a failure
        // leaves neither a leaked value nor an advanced payload cursor.
        reserveOneMore(commands_);
        const u32 offset = reservePayload(static_cast<u32>(sizeof(T)), static_cast<u32>(alignof(T)));
        ::new (payload_ + offset) T(std::move(value));
        commands_.push_back(Command{CommandType::Add, e, id, offset});
    }

    // Records removing T from e (a no-op at flush time if e has no T).
    template <class T>
    void remove(Entity e) {
        commands_.push_back(Command{CommandType::Remove, e, types_.getId<T>(), 0});
    }

    // Records destroying e.
    void destroy(Entity e) { commands_.push_back(Command{CommandType::Destroy, e, kInvalidComponent, 0}); }

    // Applies all recorded ops in order, then clears. w must be the owning World, and flush
    // must not be called during iteration.
    void flush(World& w);

    // Drops all recorded ops, destroying unapplied payloads. Keeps capacity.
    void clear();

    u32 pending() const { return static_cast<u32>(commands_.size()); }
    // Ops skipped because their entity was dead when applied; cumulative since construction.
    u32 skippedOps() const { return skipped_; }

private:
    enum class CommandType : u8 { Add, Remove, Destroy };

    struct Command {
        CommandType type;
        Entity entity;
        ComponentId component;
        u32 offset; // payload offset, Add only
    };

    // Returns the aligned offset of size bytes of new payload space (growing the buffer if needed).
    u32 reservePayload(u32 size, u32 align);
    void destroyPayload(const Command& command); // no-op unless command is a non-trivial Add
    void growPayload(std::size_t minCapacity);
    void release();

    World& owner_;
    const ComponentTypes& types_;
    std::vector<Command> commands_;
    std::byte* payload_ = nullptr; // aligned to kMaxPayloadAlign
    std::size_t payloadSize_ = 0;
    std::size_t payloadCapacity_ = 0;
    u32 skipped_ = 0;
};

} // namespace nuts_bolts::ecs
