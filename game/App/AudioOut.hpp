#pragma once

#include <SDL3/SDL.h>

#include <fstream>
#include <span>

#include "Core/Types.hpp"

namespace nuts_bolts::app {

// The sound card: an SDL audio stream fed from the main thread each frame. Keeps about
// AUDIO_LEAD_SECONDS queued, so a late frame does not starve it and a cue is heard within
// that long. Without an audio device the game runs silent.
inline constexpr f32 AUDIO_LEAD_SECONDS = 0.06f;

class AudioOut {
public:
    explicit AudioOut(u32 rate);
    ~AudioOut();
    AudioOut(const AudioOut&) = delete;
    AudioOut& operator=(const AudioOut&) = delete;

    bool IsOk() const { return _stream != nullptr; }
    // Stereo frames to mix this frame to stay AUDIO_LEAD_SECONDS ahead.
    u32 CountFramesWanted() const;
    void Push(std::span<const f32> interleaved);

private:
    SDL_AudioStream* _stream = nullptr;
    u32 _rate;
};

// A 16-bit stereo WAV written as it goes; the sizes in the header are filled in at the end.
class WavFile {
public:
    WavFile(const char* path, u32 rate);
    ~WavFile();
    WavFile(const WavFile&) = delete;
    WavFile& operator=(const WavFile&) = delete;

    bool IsOk() const { return static_cast<bool>(_out); }
    void Write(std::span<const f32> interleaved);

private:
    std::ofstream _out;
    u32 _bytes = 0;
};

} // namespace nuts_bolts::app
