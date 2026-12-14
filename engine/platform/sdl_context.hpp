#pragma once

namespace nuts_bolts {

// RAII owner of the SDL library: SDL_Init on construction, SDL_Quit on destruction.
// Move-only. Construction failure is reported through ok(); the error is logged.
class SdlContext {
public:
    SdlContext();
    ~SdlContext();

    SdlContext(const SdlContext&) = delete;
    SdlContext& operator=(const SdlContext&) = delete;
    SdlContext(SdlContext&& other) noexcept;
    SdlContext& operator=(SdlContext&& other) noexcept;

    bool ok() const { return active_; }

private:
    bool active_ = false;
};

} // namespace nuts_bolts
