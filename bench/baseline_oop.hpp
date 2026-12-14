#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include "core/types.hpp"

// Naive "GameObject + virtual Component" baseline, written the way a typical
// Unity-style engine would be written without data-oriented design:
//
// - the scene owns std::vector<std::unique_ptr<GameObject>>;
// - each GameObject owns std::vector<std::unique_ptr<Component>>;
// - every frame the scene calls the virtual update() of every component of every object;
// - components look up siblings with dynamic_cast (GetComponent-style), but cache the
//   pointer once in onAttach() instead of searching every frame, as is common practice.
//
// It is not deliberately pessimised: there is no per-frame lookup, no std::shared_ptr,
// no std::function, no string keys.
namespace nuts_bolts::bench::oop {

class GameObject;

class Component {
public:
    virtual ~Component() = default;
    // Called once right after the component is added to its owner.
    virtual void onAttach(GameObject& owner) { (void)owner; }
    virtual void update(GameObject& owner, float dt) {
        (void)owner;
        (void)dt;
    }
};

class GameObject {
public:
    template <class T, class... A>
    T* addComponent(A&&... args) {
        auto component = std::make_unique<T>(std::forward<A>(args)...);
        T* raw = component.get();
        components_.push_back(std::move(component));
        raw->onAttach(*this);
        return raw;
    }

    // First component of type T, or nullptr.
    template <class T>
    T* getComponent() {
        for (const std::unique_ptr<Component>& c : components_) {
            if (T* p = dynamic_cast<T*>(c.get())) {
                return p;
            }
        }
        return nullptr;
    }

    // Removes (and destroys) the first component of type T, if any.
    template <class T>
    void removeComponent() {
        const auto it =
            std::find_if(components_.begin(), components_.end(), [](const std::unique_ptr<Component>& c) {
                return dynamic_cast<T*>(c.get()) != nullptr;
            });
        if (it != components_.end()) {
            components_.erase(it);
        }
    }

    void update(float dt) {
        for (const std::unique_ptr<Component>& c : components_) {
            c->update(*this, dt);
        }
    }

private:
    std::vector<std::unique_ptr<Component>> components_;
};

class Scene {
public:
    GameObject* create() {
        objects_.push_back(std::make_unique<GameObject>());
        return objects_.back().get();
    }

    void update(float dt) {
        for (const std::unique_ptr<GameObject>& o : objects_) {
            o->update(dt);
        }
    }

    // Destroys every object (one delete per component and per object).
    void clear() { objects_.clear(); }
    void reserve(std::size_t n) { objects_.reserve(n); }

    std::size_t size() const { return objects_.size(); }
    GameObject& at(std::size_t i) { return *objects_[i]; }

private:
    std::vector<std::unique_ptr<GameObject>> objects_;
};

// ---- Concrete components used by the benchmark -------------------------------------------

struct PosComponent final : Component {
    PosComponent(float px, float py) : x(px), y(py) {}
    float x;
    float y;
};

struct VelComponent final : Component {
    VelComponent(float vx, float vy) : x(vx), y(vy) {}
    void onAttach(GameObject& owner) override { pos = owner.getComponent<PosComponent>(); }
    void update(GameObject& owner, float dt) override {
        (void)owner;
        pos->x += x * dt;
        pos->y += y * dt;
    }
    float x;
    float y;
    PosComponent* pos = nullptr;
};

struct RotComponent final : Component {
    explicit RotComponent(float a) : angle(a) {}
    float angle;
};

struct AngVelComponent final : Component {
    explicit AngVelComponent(float w) : omega(w) {}
    void onAttach(GameObject& owner) override { rot = owner.getComponent<RotComponent>(); }
    void update(GameObject& owner, float dt) override {
        (void)owner;
        rot->angle += omega * dt;
    }
    float omega;
    RotComponent* rot = nullptr;
};

struct StunnedComponent final : Component {
    explicit StunnedComponent(float s) : seconds(s) {}
    float seconds;
};

} // namespace nuts_bolts::bench::oop
