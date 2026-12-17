#include "ecs/command_buffer.hpp"

#include <cstring>

#include "ecs/world.hpp"

namespace nuts_bolts::ecs {

Entity CommandBuffer::Spawn() {
    return _owner.SpawnDeferred();
}

u32 CommandBuffer::ReservePayload(u32 size, u32 align) {
    const std::size_t offset = (_payloadSize + align - 1) / align * align;
    const std::size_t end = offset + size;
    NUTS_BOLTS_ASSERT(end <= 0xFFFFFFFFu, "CommandBuffer: payload too large");
    if (end > _payloadCapacity) {
        GrowPayload(end);
    }
    _payloadSize = end;
    return static_cast<u32>(offset);
}

void CommandBuffer::GrowPayload(std::size_t minCapacity) {
    std::size_t capacity = _payloadCapacity == 0 ? 256 : _payloadCapacity;
    while (capacity < minCapacity) {
        capacity *= 2;
    }
    auto* fresh = static_cast<std::byte*>(::operator new(capacity, std::align_val_t{MAX_PAYLOAD_ALIGN}));
    for (const Command& command : _commands) {
        if (command.type != CommandType::Add) {
            continue;
        }
        const ComponentInfo& info = _types.GetInfo(command.component);
        if (info.isTrivial) {
            std::memcpy(fresh + command.offset, _payload + command.offset, info.size);
        } else {
            info.moveConstruct(fresh + command.offset, _payload + command.offset); // also destroys the source
        }
    }
    Release();
    _payload = fresh;
    _payloadCapacity = capacity;
}

void CommandBuffer::Release() {
    if (_payload != nullptr) {
        ::operator delete(_payload, std::align_val_t{MAX_PAYLOAD_ALIGN});
        _payload = nullptr;
        _payloadCapacity = 0;
    }
}

void CommandBuffer::Clear() {
    for (const Command& command : _commands) {
        DestroyPayload(command);
    }
    _commands.clear();
    _payloadSize = 0;
}

void CommandBuffer::Flush(World& w) {
    NUTS_BOLTS_ASSERT(&w == &_owner, "CommandBuffer::flush: buffer belongs to another World");
    w.AssertNotIterating();
    std::size_t i = 0;
    try {
        for (; i < _commands.size(); ++i) {
            const Command& command = _commands[i];
            const bool isLive = w.IsAlive(command.entity);
            switch (command.type) {
            case CommandType::Add:
                if (isLive) {
                    w.AddErased(command.entity, command.component,
                                _payload + command.offset); // consumes the payload
                } else {
                    DestroyPayload(command);
                }
                break;
            case CommandType::Remove:
                if (isLive) {
                    w.RemoveErased(command.entity, command.component);
                }
                break;
            case CommandType::Destroy:
                if (isLive) {
                    w.Destroy(command.entity);
                }
                break;
            }
            if (!isLive) {
                ++_skipped;
            }
        }
    } catch (...) {
        // Op i failed before consuming its payload (AddErased only constructs from the source
        // as its last step), so payloads of ops i.. are still alive; earlier ones are consumed.
        // Discard the rest so nothing is destroyed twice or re-applied by a later flush.
        for (; i < _commands.size(); ++i) {
            DestroyPayload(_commands[i]);
        }
        _commands.clear();
        _payloadSize = 0;
        throw;
    }
    // Every payload was consumed or destroyed above; drop the ops without destroying again.
    _commands.clear();
    _payloadSize = 0;
}

void CommandBuffer::DestroyPayload(const Command& command) {
    if (command.type == CommandType::Add) {
        const ComponentInfo& info = _types.GetInfo(command.component);
        if (!info.isTrivial) {
            info.destroy(_payload + command.offset);
        }
    }
}

} // namespace nuts_bolts::ecs
