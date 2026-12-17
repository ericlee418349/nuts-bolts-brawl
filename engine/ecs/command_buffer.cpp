#include "ecs/command_buffer.hpp"

#include <cstring>

#include "ecs/world.hpp"

namespace nuts_bolts::ecs {

Entity CommandBuffer::spawn() {
    return owner_.spawnDeferred();
}

u32 CommandBuffer::reservePayload(u32 size, u32 align) {
    const std::size_t offset = (payloadSize_ + align - 1) / align * align;
    const std::size_t end = offset + size;
    NUTS_BOLTS_ASSERT(end <= 0xFFFFFFFFu, "CommandBuffer: payload too large");
    if (end > payloadCapacity_) {
        growPayload(end);
    }
    payloadSize_ = end;
    return static_cast<u32>(offset);
}

void CommandBuffer::growPayload(std::size_t minCapacity) {
    std::size_t capacity = payloadCapacity_ == 0 ? 256 : payloadCapacity_;
    while (capacity < minCapacity) {
        capacity *= 2;
    }
    auto* fresh = static_cast<std::byte*>(::operator new(capacity, std::align_val_t{kMaxPayloadAlign}));
    for (const Command& command : commands_) {
        if (command.type != CommandType::Add) {
            continue;
        }
        const ComponentInfo& info = types_.getInfo(command.component);
        if (info.isTrivial) {
            std::memcpy(fresh + command.offset, payload_ + command.offset, info.size);
        } else {
            info.moveConstruct(fresh + command.offset, payload_ + command.offset); // also destroys the source
        }
    }
    release();
    payload_ = fresh;
    payloadCapacity_ = capacity;
}

void CommandBuffer::release() {
    if (payload_ != nullptr) {
        ::operator delete(payload_, std::align_val_t{kMaxPayloadAlign});
        payload_ = nullptr;
        payloadCapacity_ = 0;
    }
}

void CommandBuffer::clear() {
    for (const Command& command : commands_) {
        destroyPayload(command);
    }
    commands_.clear();
    payloadSize_ = 0;
}

void CommandBuffer::flush(World& w) {
    NUTS_BOLTS_ASSERT(&w == &owner_, "CommandBuffer::flush: buffer belongs to another World");
    w.assertNotIterating();
    std::size_t i = 0;
    try {
        for (; i < commands_.size(); ++i) {
            const Command& command = commands_[i];
            const bool isLive = w.isAlive(command.entity);
            switch (command.type) {
            case CommandType::Add:
                if (isLive) {
                    w.addErased(command.entity, command.component,
                                payload_ + command.offset); // consumes the payload
                } else {
                    destroyPayload(command);
                }
                break;
            case CommandType::Remove:
                if (isLive) {
                    w.removeErased(command.entity, command.component);
                }
                break;
            case CommandType::Destroy:
                if (isLive) {
                    w.destroy(command.entity);
                }
                break;
            }
            if (!isLive) {
                ++skipped_;
            }
        }
    } catch (...) {
        // Op i failed before consuming its payload (addErased only constructs from the source
        // as its last step), so payloads of ops i.. are still alive; earlier ones are consumed.
        // Discard the rest so nothing is destroyed twice or re-applied by a later flush.
        for (; i < commands_.size(); ++i) {
            destroyPayload(commands_[i]);
        }
        commands_.clear();
        payloadSize_ = 0;
        throw;
    }
    // Every payload was consumed or destroyed above; drop the ops without destroying again.
    commands_.clear();
    payloadSize_ = 0;
}

void CommandBuffer::destroyPayload(const Command& command) {
    if (command.type == CommandType::Add) {
        const ComponentInfo& info = types_.getInfo(command.component);
        if (!info.isTrivial) {
            info.destroy(payload_ + command.offset);
        }
    }
}

} // namespace nuts_bolts::ecs
