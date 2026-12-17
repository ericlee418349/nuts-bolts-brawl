#pragma once

#include <optional>

struct SDL_Window;
struct SDL_Renderer;
union SDL_Event;

namespace nuts_bolts {

// RAII window plus its renderer. Requires a live SdlContext. Move-only.
class Window {
public:
    // Called for every event PumpEvents sees (after coordinate conversion). A plain function
    // pointer plus user data, so pumping never allocates.
    using EventHandler = void (*)(void* user, const SDL_Event& ev);

    // Returns nullopt (and logs the SDL error) if the window or renderer cannot be created.
    // The renderer uses a w x h logical size (letterboxed), so drawing and touch coordinates
    // are the same on every screen, including phones with other resolutions.
    [[nodiscard]] static std::optional<Window> Create(const char* title, int w, int h);

    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&& other) noexcept;
    Window& operator=(Window&& other) noexcept;

    // Drains the SDL event queue, converting mouse and finger coordinates to render (logical)
    // coordinates and passing each event to handler if set. Returns false once a close
    // request or Escape was seen.
    bool PumpEvents(EventHandler handler = nullptr, void* user = nullptr);

    SDL_Window* SdlWindow() const { return _window; }
    SDL_Renderer* Renderer() const { return _renderer; }

private:
    Window(SDL_Window* window, SDL_Renderer* renderer) : _window(window), _renderer(renderer) {}
    void Destroy();

    SDL_Window* _window = nullptr;
    SDL_Renderer* _renderer = nullptr;
};

} // namespace nuts_bolts
