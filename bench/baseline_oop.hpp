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
// - every frame the scene calls the virtual Update() of every component of every object;
// - components look up siblings with dynamic_cast (GetComponent-style), but cache the
//   pointer once in OnAttach() instead of searching every frame, as is common practice.
//
// It is not deliberately pessimised: there is no per-frame lookup, no std::shared_ptr,
// no std::function, no string keys.
namespace nuts_bolts::bench::oop {

class GameObject;

class Component {
public:
    virtual ~Component() = default;
    // Called once right after the component is added to its owner.
    virtual void OnAttach(GameObject& owner) { (void)owner; }
    virtual void Update(GameObject& owner, float dt) {
        (void)owner;
        (void)dt;
    }
};

class GameObject {
public:
    template <class T, class... A>
    T* AddComponent(A&&... args) {
        auto component = std::make_unique<T>(std::forward<A>(args)...);
        T* raw = component.get();
        _components.push_back(std::move(component));
        raw->OnAttach(*this);
        return raw;
    }

    // First component of type T, or nullptr.
    template <class T>
    T* GetComponent() {
        for (const std::unique_ptr<Component>& c : _components) {
            if (T* p = dynamic_cast<T*>(c.get())) {
                return p;
            }
        }
        return nullptr;
    }

    // Removes (and destroys) the first component of type T, if any.
    template <class T>
    void RemoveComponent() {
        const auto it =
            std::find_if(_components.begin(), _components.end(), [](const std::unique_ptr<Component>& c) {
                return dynamic_cast<T*>(c.get()) != nullptr;
            });
        if (it != _components.end()) {
            _components.erase(it);
        }
    }

    void Update(float dt) {
        for (const std::unique_ptr<Component>& c : _components) {
            c->Update(*this, dt);
        }
    }

private:
    std::vector<std::unique_ptr<Component>> _components;
};

class Scene {
public:
    GameObject* Create() {
        _objects.push_back(std::make_unique<GameObject>());
        return _objects.back().get();
    }

    void Update(float dt) {
        for (const std::unique_ptr<GameObject>& o : _objects) {
            o->Update(dt);
        }
    }

    // Destroys every object (one delete per component and per object).
    void Clear() { _objects.clear(); }
    void Reserve(std::size_t n) { _objects.reserve(n); }

    std::size_t size() const { return _objects.size(); }
    GameObject& At(std::size_t i) { return *_objects[i]; }

private:
    std::vector<std::unique_ptr<GameObject>> _objects;
};

// ---- Concrete components used by the benchmark -------------------------------------------

struct PosComponent final : Component {
    PosComponent(float px, float py) : x(px), y(py) {}
    float x;
    float y;
};

struct VelComponent final : Component {
    VelComponent(float vx, float vy) : x(vx), y(vy) {}
    void OnAttach(GameObject& owner) override { pos = owner.GetComponent<PosComponent>(); }
    void Update(GameObject& owner, float dt) override {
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
    void OnAttach(GameObject& owner) override { rot = owner.GetComponent<RotComponent>(); }
    void Update(GameObject& owner, float dt) override {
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
