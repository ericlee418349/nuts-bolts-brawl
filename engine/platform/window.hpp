#pragma once

#include <optional>

struct SDL_Window;
struct SDL_Renderer;

namespace po {

// RAII window plus its renderer. Requires a live SdlContext. Move-only.
class Window {
public:
    // Returns nullopt (and logs the SDL error) if the window or renderer cannot be created.
    [[nodiscard]] static std::optional<Window> create(const char* title, int w, int h);

    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&& other) noexcept;
    Window& operator=(Window&& other) noexcept;

    // Drains the SDL event queue. Returns false once a close request or Escape was seen.
    bool pumpEvents();

    SDL_Window* sdl() const { return window_; }
    SDL_Renderer* renderer() const { return renderer_; }

private:
    Window(SDL_Window* window, SDL_Renderer* renderer) : window_(window), renderer_(renderer) {}
    void destroy();

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
};

} // namespace po
