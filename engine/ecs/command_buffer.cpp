#include "ecs/command_buffer.hpp"

#include <cstring>

#include "ecs/world.hpp"

namespace po::ecs {

Entity CommandBuffer::spawn() { return owner_.spawnDeferred(); }

u32 CommandBuffer::reservePayload(u32 size, u32 align) {
    const std::size_t offset = (payloadSize_ + align - 1) / align * align;
    const std::size_t end = offset + size;
    PO_ASSERT(end <= 0xFFFFFFFFu, "CommandBuffer: payload too large");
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
    for (const Op& op : ops_) {
        if (op.kind != Kind::Add) {
            continue;
        }
        const ComponentInfo& info = types_.info(op.component);
        if (info.trivial) {
            std::memcpy(fresh + op.offset, payload_ + op.offset, info.size);
        } else {
            info.moveConstruct(fresh + op.offset, payload_ + op.offset); // also destroys the source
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
    for (const Op& op : ops_) {
        if (op.kind == Kind::Add) {
            const ComponentInfo& info = types_.info(op.component);
            if (!info.trivial) {
                info.destroy(payload_ + op.offset);
            }
        }
    }
    ops_.clear();
    payloadSize_ = 0;
}

void CommandBuffer::flush(World& w) {
    w.assertNotIterating();
    for (const Op& op : ops_) {
        const bool live = w.alive(op.entity);
        switch (op.kind) {
        case Kind::Add:
            if (live) {
                w.addErased(op.entity, op.component, payload_ + op.offset); // consumes the payload
            } else {
                const ComponentInfo& info = types_.info(op.component);
                if (!info.trivial) {
                    info.destroy(payload_ + op.offset);
                }
            }
            break;
        case Kind::Remove:
            if (live) {
                w.removeErased(op.entity, op.component);
            }
            break;
        case Kind::Destroy:
            if (live) {
                w.destroy(op.entity);
            }
            break;
        }
        if (!live) {
            ++skipped_;
        }
    }
    // Every payload was consumed or destroyed above; drop the ops without destroying again.
    ops_.clear();
    payloadSize_ = 0;
}

} // namespace po::ecs
