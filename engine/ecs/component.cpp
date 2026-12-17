#include "ecs/component.hpp"

#include <atomic>

namespace nuts_bolts::ecs {

const ComponentInfo& ComponentTypes::GetInfo(ComponentId id) const {
    NUTS_BOLTS_ASSERT(id < _infos.size(), "component id not registered");
    return _infos[id];
}

u32 ComponentTypes::Count() const {
    return static_cast<u32>(_infos.size());
}

namespace detail {

u32 AllocateTypeIndex() {
    static std::atomic<u32> next{0};
    return next.fetch_add(1, std::memory_order_relaxed);
}

} // namespace detail

} // namespace nuts_bolts::ecs
