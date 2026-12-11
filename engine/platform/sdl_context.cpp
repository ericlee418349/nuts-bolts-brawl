#include "platform/sdl_context.hpp"

#include <SDL3/SDL.h>

namespace prosthetic {

SdlContext::SdlContext() {
    active_ = SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO);
    if (!active_) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
    }
}

SdlContext::~SdlContext() {
    if (active_) {
        SDL_Quit();
    }
}

SdlContext::SdlContext(SdlContext&& other) noexcept : active_(other.active_) {
    other.active_ = false;
}

SdlContext& SdlContext::operator=(SdlContext&& other) noexcept {
    if (this != &other) {
        if (active_) {
            SDL_Quit();
        }
        active_ = other.active_;
        other.active_ = false;
    }
    return *this;
}

} // namespace prosthetic
