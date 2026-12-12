#include "platform/window.hpp"

#include <SDL3/SDL.h>

namespace prosthetic {

std::optional<Window> Window::create(const char* title, int w, int h) {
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
    destroy();
}

void Window::destroy() {
    if (renderer_ != nullptr) {
        SDL_DestroyRenderer(renderer_);
    }
    if (window_ != nullptr) {
        SDL_DestroyWindow(window_);
    }
    renderer_ = nullptr;
    window_ = nullptr;
}

Window::Window(Window&& other) noexcept : window_(other.window_), renderer_(other.renderer_) {
    other.window_ = nullptr;
    other.renderer_ = nullptr;
}

Window& Window::operator=(Window&& other) noexcept {
    if (this != &other) {
        destroy();
        window_ = other.window_;
        renderer_ = other.renderer_;
        other.window_ = nullptr;
        other.renderer_ = nullptr;
    }
    return *this;
}

bool Window::pumpEvents(EventHandler handler, void* user) {
    bool keepRunning = true;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        SDL_ConvertEventToRenderCoordinates(renderer_, &ev);
        if (handler != nullptr) {
            handler(user, ev);
        }
        const bool escape = ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE;
        if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED || escape) {
            keepRunning = false;
        }
    }
    return keepRunning;
}

} // namespace prosthetic
