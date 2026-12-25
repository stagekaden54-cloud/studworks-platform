#include "studworks/audio_apple.hpp"

#import <AudioToolbox/AudioToolbox.h>
#import <Foundation/Foundation.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>

namespace studworks {
namespace {

constexpr int kQueueCount = 4;
constexpr UInt32 kBufferBytes = 4096;

struct QueuedSound {
    std::vector<std::uint8_t> pcm;
    std::size_t offset = 0;
    bool loop = false;
    float gain = 1.0f;
};

struct AppleAudioImpl {
    AudioQueueRef queue = nullptr;
    AudioStreamBasicDescription format{};
    std::mutex mutex;
    std::vector<QueuedSound> playing;
    QueuedSound music;
    bool music_active = false;
    float master = 1.0f;
};

bool parse_wav_pcm(const std::vector<std::uint8_t>& wav, std::vector<std::uint8_t>& pcm, std::uint32_t& sample_rate) {
    if (wav.size() < 44) {
        return false;
    }
    if (std::memcmp(wav.data(), "RIFF", 4) != 0 || std::memcmp(wav.data() + 8, "WAVE", 4) != 0) {
        return false;
    }
    sample_rate = static_cast<std::uint32_t>(wav[24] | (wav[25] << 8) | (wav[26] << 16) | (wav[27] << 24));
    std::size_t offset = 12;
    while (offset + 8 <= wav.size()) {
        const char* id = reinterpret_cast<const char*>(wav.data() + offset);
        const std::uint32_t size = static_cast<std::uint32_t>(wav[offset + 4] | (wav[offset + 5] << 8) |
                                                              (wav[offset + 6] << 16) | (wav[offset + 7] << 24));
        offset += 8;
        if (std::memcmp(id, "data", 4) == 0) {
            if (offset + size > wav.size()) {
                return false;
            }
            pcm.assign(wav.begin() + static_cast<std::ptrdiff_t>(offset),
                       wav.begin() + static_cast<std::ptrdiff_t>(offset + size));
            return !pcm.empty() && sample_rate > 0;
        }
        offset += size;
    }
    return false;
}

void fill_buffer(AppleAudioImpl* impl, AudioQueueBufferRef buffer) {
    std::memset(buffer->mAudioData, 0, buffer->mAudioDataBytesCapacity);
    auto* out = static_cast<std::int16_t*>(buffer->mAudioData);
    const UInt32 frames = buffer->mAudioDataBytesCapacity / 2;
    std::lock_guard<std::mutex> lock(impl->mutex);
    for (UInt32 i = 0; i < frames; ++i) {
        int mixed = 0;
        auto mix_sound = [&](QueuedSound& sound) {
            if (sound.offset + 1 >= sound.pcm.size()) {
                if (sound.loop && !sound.pcm.empty()) {
                    sound.offset = 0;
                } else {
                    return;
                }
            }
            const std::int16_t sample =
                static_cast<std::int16_t>(sound.pcm[sound.offset] | (sound.pcm[sound.offset + 1] << 8));
            mixed += static_cast<int>(static_cast<float>(sample) * sound.gain * impl->master);
            sound.offset += 2;
        };
        if (impl->music_active) {
            mix_sound(impl->music);
        }
        for (QueuedSound& sound : impl->playing) {
            mix_sound(sound);
        }
        mixed = std::max(-32767, std::min(32767, mixed));
        out[i] = static_cast<std::int16_t>(mixed);
    }
    impl->playing.erase(std::remove_if(impl->playing.begin(), impl->playing.end(),
                                       [](const QueuedSound& sound) { return !sound.loop && sound.offset >= sound.pcm.size(); }),
                        impl->playing.end());
    buffer->mAudioDataByteSize = frames * 2;
}

void queue_callback(void* user, AudioQueueRef queue, AudioQueueBufferRef buffer) {
    auto* impl = static_cast<AppleAudioImpl*>(user);
    fill_buffer(impl, buffer);
    AudioQueueEnqueueBuffer(queue, buffer, 0, nullptr);
}

}  // namespace

bool apple_audio_start(AppleAudioDevice& device, std::string& error) {
    apple_audio_stop(device);
    auto* impl = new AppleAudioImpl();
    impl->format.mSampleRate = 22050;
    impl->format.mFormatID = kAudioFormatLinearPCM;
    impl->format.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
    impl->format.mBytesPerPacket = 2;
    impl->format.mFramesPerPacket = 1;
    impl->format.mBytesPerFrame = 2;
    impl->format.mChannelsPerFrame = 1;
    impl->format.mBitsPerChannel = 16;
    OSStatus status = AudioQueueNewOutput(&impl->format, queue_callback, impl, nullptr, nullptr, 0, &impl->queue);
    if (status != noErr || !impl->queue) {
        delete impl;
        error = "Core Audio output queue failed";
        return false;
    }
    for (int i = 0; i < kQueueCount; ++i) {
        AudioQueueBufferRef buffer = nullptr;
        status = AudioQueueAllocateBuffer(impl->queue, kBufferBytes, &buffer);
        if (status != noErr || !buffer) {
            AudioQueueDispose(impl->queue, true);
            delete impl;
            error = "Core Audio buffer allocation failed";
            return false;
        }
        fill_buffer(impl, buffer);
        AudioQueueEnqueueBuffer(impl->queue, buffer, 0, nullptr);
    }
    status = AudioQueueStart(impl->queue, nullptr);
    if (status != noErr) {
        AudioQueueDispose(impl->queue, true);
        delete impl;
        error = "Core Audio start failed";
        return false;
    }
    device.impl = impl;
    return true;
}

void apple_audio_stop(AppleAudioDevice& device) {
    auto* impl = static_cast<AppleAudioImpl*>(device.impl);
    if (!impl) {
        return;
    }
    if (impl->queue) {
        AudioQueueStop(impl->queue, true);
        AudioQueueDispose(impl->queue, true);
    }
    delete impl;
    device.impl = nullptr;
}

bool apple_audio_play_pcm(AppleAudioDevice& device, const std::vector<std::uint8_t>& wav, float gain) {
    auto* impl = static_cast<AppleAudioImpl*>(device.impl);
    if (!impl) {
        return false;
    }
    QueuedSound sound;
    std::uint32_t sample_rate = 0;
    if (!parse_wav_pcm(wav, sound.pcm, sample_rate)) {
        return false;
    }
    sound.gain = gain;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->playing.push_back(std::move(sound));
    return true;
}

bool apple_audio_play_music(AppleAudioDevice& device, const std::vector<std::uint8_t>& wav, float gain) {
    auto* impl = static_cast<AppleAudioImpl*>(device.impl);
    if (!impl) {
        return false;
    }
    QueuedSound music;
    std::uint32_t sample_rate = 0;
    if (!parse_wav_pcm(wav, music.pcm, sample_rate)) {
        return false;
    }
    music.loop = true;
    music.gain = gain;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->music = std::move(music);
    impl->music_active = true;
    return true;
}

void apple_audio_stop_music(AppleAudioDevice& device) {
    auto* impl = static_cast<AppleAudioImpl*>(device.impl);
    if (!impl) {
        return;
    }
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->music_active = false;
    impl->music = {};
}

void apple_audio_set_master(AppleAudioDevice& device, float gain) {
    auto* impl = static_cast<AppleAudioImpl*>(device.impl);
    if (!impl) {
        return;
    }
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->master = gain;
}

void apple_audio_update(AppleAudioDevice&) {}

}  // namespace studworks
