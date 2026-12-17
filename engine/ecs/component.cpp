#include "ecs/component.hpp"

#include <atomic>

namespace nuts_bolts::ecs {

const ComponentInfo& ComponentTypes::getInfo(ComponentId id) const {
    NUTS_BOLTS_ASSERT(id < infos_.size(), "component id not registered");
    return infos_[id];
}

u32 ComponentTypes::count() const {
    return static_cast<u32>(infos_.size());
}

namespace detail {

u32 allocateTypeIndex() {
    static std::atomic<u32> next{0};
    return next.fetch_add(1, std::memory_order_relaxed);
}

} // namespace detail

} // namespace nuts_bolts::ecs
