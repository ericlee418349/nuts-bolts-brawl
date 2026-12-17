#include "Platform/Window.hpp"

#include <SDL3/SDL.h>

namespace nuts_bolts {

std::optional<Window> Window::Create(const char* title, int w, int h) {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer(title, w, h, 0, &window, &renderer)) {
        SDL_Log("SDL_CreateWindowAndRenderer failed: %s", SDL_GetError());
        return std::nullopt;
    }
    if (!SDL_SetRenderLogicalPresentation(renderer, w, h, SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
        SDL_Log("SDL_SetRenderLogicalPresentation failed: %s", SDL_GetError());
    }
    // Which backend and display the frames go to: the first thing to know about a hitch report.
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(display);
    SDL_Log("renderer %s on display \"%s\" at %.0f Hz", SDL_GetRendererName(renderer),
            SDL_GetDisplayName(display), mode != nullptr ? static_cast<double>(mode->refresh_rate) : 0.0);
    return Window(window, renderer);
}

Window::~Window() {
    Destroy();
}

void Window::Destroy() {
    if (_renderer != nullptr) {
        SDL_DestroyRenderer(_renderer);
    }
    if (_window != nullptr) {
        SDL_DestroyWindow(_window);
    }
    _renderer = nullptr;
    _window = nullptr;
}

Window::Window(Window&& other) noexcept : _window(other._window), _renderer(other._renderer) {
    other._window = nullptr;
    other._renderer = nullptr;
}

Window& Window::operator=(Window&& other) noexcept {
    if (this != &other) {
        Destroy();
        _window = other._window;
        _renderer = other._renderer;
        other._window = nullptr;
        other._renderer = nullptr;
    }
    return *this;
}

bool Window::PumpEvents(EventHandler handler, void* user) {
    bool isRunning = true;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        SDL_ConvertEventToRenderCoordinates(_renderer, &ev);
        if (handler != nullptr) {
            handler(user, ev);
        }
        const bool isEscape = ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE;
        if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED || isEscape) {
            isRunning = false;
        }
    }
    return isRunning;
}

} // namespace nuts_bolts
