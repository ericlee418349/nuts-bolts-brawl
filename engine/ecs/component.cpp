#include "ecs/component.hpp"

namespace po::ecs {

const ComponentInfo& ComponentTypes::info(ComponentId id) const {
    PO_ASSERT(id < infos_.size(), "component id not registered");
    return infos_[id];
}

u32 ComponentTypes::count() const {
    return static_cast<u32>(infos_.size());
}

ComponentId ComponentTypes::find(const void* key) const {
    for (u32 i = 0; i < keys_.size(); ++i) {
        if (keys_[i] == key) {
            return static_cast<ComponentId>(i);
        }
    }
    return kInvalidComponent;
}

} // namespace po::ecs
