#pragma once

#include <SDL3/SDL.h>

#include <fstream>

namespace nuts_bolts::app {

// Saves the current render target as a BMP. Must be called before SDL_RenderPresent.
bool SaveScreenshot(SDL_Renderer* r, const char* path);

// Appends the frame as raw RGB24 rows, WINDOW_WIDTH x WINDOW_HEIGHT whatever the output's pixel size.
bool WriteVideoFrame(SDL_Renderer* r, std::ofstream& out);

} // namespace nuts_bolts::app
