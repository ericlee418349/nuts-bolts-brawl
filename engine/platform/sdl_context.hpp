#pragma once

namespace nuts_bolts {

// RAII owner of the SDL library: SDL_Init on construction, SDL_Quit on destruction.
// Move-only. Construction failure is reported through isOk(); the error is logged.
class SdlContext {
public:
    SdlContext();
    ~SdlContext();

    SdlContext(const SdlContext&) = delete;
    SdlContext& operator=(const SdlContext&) = delete;
    SdlContext(SdlContext&& other) noexcept;
    SdlContext& operator=(SdlContext&& other) noexcept;

    bool isOk() const { return isActive_; }

private:
    bool isActive_ = false;
};

} // namespace nuts_bolts
