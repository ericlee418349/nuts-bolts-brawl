#include "platform/sdl_context.hpp"

#include <SDL3/SDL.h>

namespace nuts_bolts {

SdlContext::SdlContext() {
    _isActive = SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD);
    if (!_isActive) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
    }
}

SdlContext::~SdlContext() {
    if (_isActive) {
        SDL_Quit();
    }
}

SdlContext::SdlContext(SdlContext&& other) noexcept : _isActive(other._isActive) {
    other._isActive = false;
}

SdlContext& SdlContext::operator=(SdlContext&& other) noexcept {
    if (this != &other) {
        if (_isActive) {
            SDL_Quit();
        }
        _isActive = other._isActive;
        other._isActive = false;
    }
    return *this;
}

} // namespace nuts_bolts
