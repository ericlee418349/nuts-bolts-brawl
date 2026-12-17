#include "app/audio_out.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace nuts_bolts::app {

namespace {

constexpr u32 CHANNELS = 2;
constexpr u32 MAX_MIX_FRAMES = 4096; // after a long stall, catch up this much at most

void WriteU32(std::ofstream& out, u32 v) {
    const std::array<char, 4> b{static_cast<char>(v), static_cast<char>(v >> 8), static_cast<char>(v >> 16),
                                static_cast<char>(v >> 24)};
    out.write(b.data(), b.size());
}
void WriteU16(std::ofstream& out, u16 v) {
    const std::array<char, 2> b{static_cast<char>(v), static_cast<char>(v >> 8)};
    out.write(b.data(), b.size());
}

} // namespace

AudioOut::AudioOut(u32 rate) : _rate(rate) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("no audio: %s", SDL_GetError());
        return;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, static_cast<int>(CHANNELS), static_cast<int>(rate)};
    _stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (_stream == nullptr) {
        SDL_Log("no audio device: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }
    SDL_ResumeAudioStreamDevice(_stream);
}

AudioOut::~AudioOut() {
    if (_stream != nullptr) {
        SDL_DestroyAudioStream(_stream);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
}

u32 AudioOut::CountFramesWanted() const {
    if (_stream == nullptr) {
        return 0;
    }
    const int queuedBytes = std::max(0, SDL_GetAudioStreamQueued(_stream));
    const u32 queued = static_cast<u32>(queuedBytes) / static_cast<u32>(sizeof(f32) * CHANNELS);
    const u32 lead = static_cast<u32>(AUDIO_LEAD_SECONDS * static_cast<f32>(_rate));
    return queued >= lead ? 0u : std::min(lead - queued, MAX_MIX_FRAMES);
}

void AudioOut::Push(std::span<const f32> interleaved) {
    if (_stream != nullptr && !interleaved.empty()) {
        SDL_PutAudioStreamData(_stream, interleaved.data(), static_cast<int>(interleaved.size_bytes()));
    }
}

WavFile::WavFile(const char* path, u32 rate) : _out(path, std::ios::binary | std::ios::trunc) {
    if (!_out) {
        return;
    }
    _out.write("RIFF", 4);
    WriteU32(_out, 0); // filled in by the destructor
    _out.write("WAVEfmt ", 8);
    WriteU32(_out, 16);
    WriteU16(_out, 1); // PCM
    WriteU16(_out, static_cast<u16>(CHANNELS));
    WriteU32(_out, rate);
    WriteU32(_out, rate * CHANNELS * 2);
    WriteU16(_out, static_cast<u16>(CHANNELS * 2));
    WriteU16(_out, 16);
    _out.write("data", 4);
    WriteU32(_out, 0); // filled in by the destructor
}

WavFile::~WavFile() {
    if (!_out) {
        return;
    }
    _out.seekp(4);
    WriteU32(_out, 36 + _bytes);
    _out.seekp(40);
    WriteU32(_out, _bytes);
}

void WavFile::Write(std::span<const f32> interleaved) {
    for (const f32 s : interleaved) {
        const f32 c = std::clamp(s, -1.0f, 1.0f);
        WriteU16(_out, static_cast<u16>(static_cast<i16>(std::lround(c * 32767.0f))));
    }
    _bytes += static_cast<u32>(interleaved.size() * 2);
}

} // namespace nuts_bolts::app
