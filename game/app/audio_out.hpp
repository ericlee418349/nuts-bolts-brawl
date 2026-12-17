#pragma once

#include <SDL3/SDL.h>

#include <fstream>
#include <span>

#include "core/types.hpp"

namespace nuts_bolts::app {

// The sound card: an SDL audio stream fed from the main thread each frame. Keeps about
// kAudioLeadSeconds queued, so a late frame does not starve it and a cue is heard within
// that long. Without an audio device the game runs silent.
inline constexpr f32 kAudioLeadSeconds = 0.06f;

class AudioOut {
public:
    explicit AudioOut(u32 rate);
    ~AudioOut();
    AudioOut(const AudioOut&) = delete;
    AudioOut& operator=(const AudioOut&) = delete;

    bool isOk() const { return stream_ != nullptr; }
    // Stereo frames to mix this frame to stay kAudioLeadSeconds ahead.
    u32 countFramesWanted() const;
    void push(std::span<const f32> interleaved);

private:
    SDL_AudioStream* stream_ = nullptr;
    u32 rate_;
};

// A 16-bit stereo WAV written as it goes; the sizes in the header are filled in at the end.
class WavFile {
public:
    WavFile(const char* path, u32 rate);
    ~WavFile();
    WavFile(const WavFile&) = delete;
    WavFile& operator=(const WavFile&) = delete;

    bool isOk() const { return static_cast<bool>(out_); }
    void write(std::span<const f32> interleaved);

private:
    std::ofstream out_;
    u32 bytes_ = 0;
};

} // namespace nuts_bolts::app
