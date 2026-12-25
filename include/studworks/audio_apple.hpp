#pragma once

#include "studworks/audio.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace studworks {

struct AppleAudioDevice {
    void* impl = nullptr;
};

bool apple_audio_start(AppleAudioDevice& device, std::string& error);
void apple_audio_stop(AppleAudioDevice& device);
bool apple_audio_play_pcm(AppleAudioDevice& device, const std::vector<std::uint8_t>& wav, float gain);
bool apple_audio_play_music(AppleAudioDevice& device, const std::vector<std::uint8_t>& wav, float gain);
void apple_audio_stop_music(AppleAudioDevice& device);
void apple_audio_set_master(AppleAudioDevice& device, float gain);
void apple_audio_update(AppleAudioDevice& device);

}  // namespace studworks
