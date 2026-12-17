#include "app/audio_out.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace nuts_bolts::app {

namespace {

constexpr u32 kChannels = 2;
constexpr u32 kMaxMixFrames = 4096; // after a long stall, catch up this much at most

void writeU32(std::ofstream& out, u32 v) {
    const std::array<char, 4> b{static_cast<char>(v), static_cast<char>(v >> 8), static_cast<char>(v >> 16),
                                static_cast<char>(v >> 24)};
    out.write(b.data(), b.size());
}
void writeU16(std::ofstream& out, u16 v) {
    const std::array<char, 2> b{static_cast<char>(v), static_cast<char>(v >> 8)};
    out.write(b.data(), b.size());
}

} // namespace

AudioOut::AudioOut(u32 rate) : rate_(rate) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("no audio: %s", SDL_GetError());
        return;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, static_cast<int>(kChannels), static_cast<int>(rate)};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (stream_ == nullptr) {
        SDL_Log("no audio device: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }
    SDL_ResumeAudioStreamDevice(stream_);
}

AudioOut::~AudioOut() {
    if (stream_ != nullptr) {
        SDL_DestroyAudioStream(stream_);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
}

u32 AudioOut::countFramesWanted() const {
    if (stream_ == nullptr) {
        return 0;
    }
    const int queuedBytes = std::max(0, SDL_GetAudioStreamQueued(stream_));
    const u32 queued = static_cast<u32>(queuedBytes) / static_cast<u32>(sizeof(f32) * kChannels);
    const u32 lead = static_cast<u32>(kAudioLeadSeconds * static_cast<f32>(rate_));
    return queued >= lead ? 0u : std::min(lead - queued, kMaxMixFrames);
}

void AudioOut::push(std::span<const f32> interleaved) {
    if (stream_ != nullptr && !interleaved.empty()) {
        SDL_PutAudioStreamData(stream_, interleaved.data(), static_cast<int>(interleaved.size_bytes()));
    }
}

WavFile::WavFile(const char* path, u32 rate) : out_(path, std::ios::binary | std::ios::trunc) {
    if (!out_) {
        return;
    }
    out_.write("RIFF", 4);
    writeU32(out_, 0); // filled in by the destructor
    out_.write("WAVEfmt ", 8);
    writeU32(out_, 16);
    writeU16(out_, 1); // PCM
    writeU16(out_, static_cast<u16>(kChannels));
    writeU32(out_, rate);
    writeU32(out_, rate * kChannels * 2);
    writeU16(out_, static_cast<u16>(kChannels * 2));
    writeU16(out_, 16);
    out_.write("data", 4);
    writeU32(out_, 0); // filled in by the destructor
}

WavFile::~WavFile() {
    if (!out_) {
        return;
    }
    out_.seekp(4);
    writeU32(out_, 36 + bytes_);
    out_.seekp(40);
    writeU32(out_, bytes_);
}

void WavFile::write(std::span<const f32> interleaved) {
    for (const f32 s : interleaved) {
        const f32 c = std::clamp(s, -1.0f, 1.0f);
        writeU16(out_, static_cast<u16>(static_cast<i16>(std::lround(c * 32767.0f))));
    }
    bytes_ += static_cast<u32>(interleaved.size() * 2);
}

} // namespace nuts_bolts::app
