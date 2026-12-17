#include "platform/sdl_context.hpp"

#include <SDL3/SDL.h>

namespace nuts_bolts {

SdlContext::SdlContext() {
    isActive_ = SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD);
    if (!isActive_) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
    }
}

SdlContext::~SdlContext() {
    if (isActive_) {
        SDL_Quit();
    }
}

SdlContext::SdlContext(SdlContext&& other) noexcept : isActive_(other.isActive_) {
    other.isActive_ = false;
}

SdlContext& SdlContext::operator=(SdlContext&& other) noexcept {
    if (this != &other) {
        if (isActive_) {
            SDL_Quit();
        }
        isActive_ = other.isActive_;
        other.isActive_ = false;
    }
    return *this;
}

} // namespace nuts_bolts
