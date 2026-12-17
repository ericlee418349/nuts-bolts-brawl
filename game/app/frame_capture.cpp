#include "app/frame_capture.hpp"

#include <cstddef>

#include "app/app_config.hpp"

namespace nuts_bolts::app {

bool saveScreenshot(SDL_Renderer* r, const char* path) {
    SDL_Surface* surface = SDL_RenderReadPixels(r, nullptr);
    if (surface == nullptr) {
        SDL_Log("SDL_RenderReadPixels failed: %s", SDL_GetError());
        return false;
    }
    const bool isOk = SDL_SaveBMP(surface, path);
    if (!isOk) {
        SDL_Log("SDL_SaveBMP failed: %s", SDL_GetError());
    }
    SDL_DestroySurface(surface);
    return isOk;
}

bool writeVideoFrame(SDL_Renderer* r, std::ofstream& out) {
    SDL_Surface* shot = SDL_RenderReadPixels(r, nullptr);
    if (shot == nullptr) {
        SDL_Log("SDL_RenderReadPixels failed: %s", SDL_GetError());
        return false;
    }
    if (shot->w != kWindowWidth || shot->h != kWindowHeight) {
        SDL_Surface* sized = SDL_ScaleSurface(shot, kWindowWidth, kWindowHeight, SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(shot);
        shot = sized;
    }
    SDL_Surface* rgb = shot != nullptr ? SDL_ConvertSurface(shot, SDL_PIXELFORMAT_RGB24) : nullptr;
    SDL_DestroySurface(shot);
    if (rgb == nullptr) {
        SDL_Log("converting a video frame failed: %s", SDL_GetError());
        return false;
    }
    const auto* pixels = static_cast<const char*>(rgb->pixels);
    const auto row = static_cast<std::streamsize>(rgb->w) * 3;
    for (int y = 0; y < rgb->h && out.good(); ++y) {
        out.write(pixels + static_cast<std::ptrdiff_t>(y) * rgb->pitch, row);
    }
    const bool isOk = out.good();
    SDL_DestroySurface(rgb);
    if (!isOk) {
        SDL_Log("writing a video frame failed");
    }
    return isOk;
}

} // namespace nuts_bolts::app
