#include "studworks/audio.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#ifdef __APPLE__
#include "studworks/audio_apple.hpp"
#endif

namespace studworks {
namespace {

using FMOD_RESULT = int;
constexpr FMOD_RESULT FMOD_OK = 0;
constexpr unsigned FMOD_INIT_NORMAL = 0;
constexpr unsigned FMOD_DEFAULT = 0;
constexpr unsigned FMOD_LOOP_NORMAL = 0x00000002;
constexpr unsigned FMOD_2D = 0x00000008;

using SystemCreateFn = FMOD_RESULT (*)(void**, unsigned);
using SystemInitFn = FMOD_RESULT (*)(void*, int, unsigned, void*);
using SystemCloseFn = FMOD_RESULT (*)(void*);
using SystemReleaseFn = FMOD_RESULT (*)(void*);
using SystemUpdateFn = FMOD_RESULT (*)(void*);
using SystemCreateSoundFn = FMOD_RESULT (*)(void*, const char*, unsigned, void*, void**);
using SystemCreateStreamFn = FMOD_RESULT (*)(void*, const char*, unsigned, void*, void**);
using SystemPlaySoundFn = FMOD_RESULT (*)(void*, void*, void*, int, void**);
using SystemGetMasterFn = FMOD_RESULT (*)(void*, void**);
using ChannelGroupSetVolumeFn = FMOD_RESULT (*)(void*, float);
using SoundReleaseFn = FMOD_RESULT (*)(void*);
using ChannelStopFn = FMOD_RESULT (*)(void*);

struct FmodApi {
    SystemCreateFn create = nullptr;
    SystemInitFn init = nullptr;
    SystemCloseFn close = nullptr;
    SystemReleaseFn release = nullptr;
    SystemUpdateFn update = nullptr;
    SystemCreateSoundFn create_sound = nullptr;
    SystemCreateStreamFn create_stream = nullptr;
    SystemPlaySoundFn play_sound = nullptr;
    SystemGetMasterFn get_master = nullptr;
    ChannelGroupSetVolumeFn set_volume = nullptr;
    SoundReleaseFn sound_release = nullptr;
    ChannelStopFn channel_stop = nullptr;
};

FmodApi g_api;

void* load_symbol(void* module, const char* name) {
#ifdef _WIN32
    return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(module), name));
#else
    return dlsym(module, name);
#endif
}

bool bind_api(void* module) {
    g_api.create = reinterpret_cast<SystemCreateFn>(load_symbol(module, "FMOD_System_Create"));
    g_api.init = reinterpret_cast<SystemInitFn>(load_symbol(module, "FMOD_System_Init"));
    g_api.close = reinterpret_cast<SystemCloseFn>(load_symbol(module, "FMOD_System_Close"));
    g_api.release = reinterpret_cast<SystemReleaseFn>(load_symbol(module, "FMOD_System_Release"));
    g_api.update = reinterpret_cast<SystemUpdateFn>(load_symbol(module, "FMOD_System_Update"));
    g_api.create_sound = reinterpret_cast<SystemCreateSoundFn>(load_symbol(module, "FMOD_System_CreateSound"));
    g_api.create_stream = reinterpret_cast<SystemCreateStreamFn>(load_symbol(module, "FMOD_System_CreateStream"));
    g_api.play_sound = reinterpret_cast<SystemPlaySoundFn>(load_symbol(module, "FMOD_System_PlaySound"));
    g_api.get_master = reinterpret_cast<SystemGetMasterFn>(load_symbol(module, "FMOD_System_GetMasterChannelGroup"));
    g_api.set_volume = reinterpret_cast<ChannelGroupSetVolumeFn>(load_symbol(module, "FMOD_ChannelGroup_SetVolume"));
    g_api.sound_release = reinterpret_cast<SoundReleaseFn>(load_symbol(module, "FMOD_Sound_Release"));
    g_api.channel_stop = reinterpret_cast<ChannelStopFn>(load_symbol(module, "FMOD_Channel_Stop"));
    return g_api.create && g_api.init && g_api.close && g_api.release && g_api.update && g_api.create_sound &&
           g_api.play_sound && g_api.get_master && g_api.set_volume && g_api.sound_release;
}

void* open_fmod() {
#ifdef _WIN32
    const char* names[] = {"fmod.dll", "fmodL.dll"};
    for (const char* name : names) {
        if (HMODULE module = LoadLibraryA(name)) {
            return module;
        }
    }
    return nullptr;
#else
    const char* names[] = {"libfmod.dylib", "libfmod.so", "libfmodL.dylib"};
    for (const char* name : names) {
        if (void* module = dlopen(name, RTLD_NOW)) {
            return module;
        }
    }
    return nullptr;
#endif
}

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

}  // namespace

AudioEngine AudioEngine::silent() { return {}; }

AudioEngine AudioEngine::with_device() {
    AudioEngine engine;
    engine.module_ = open_fmod();
    if (!engine.module_) {
#ifdef __APPLE__
        AppleAudioDevice device;
        std::string apple_error;
        if (apple_audio_start(device, apple_error)) {
            engine.apple_device_ = device.impl;
            engine.last_error_.clear();
            engine.apply_master();
            return engine;
        }
        engine.last_error_ = apple_error.empty() ? "Core Audio output failed" : apple_error;
        return engine;
#else
        engine.last_error_ = "FMOD runtime library was not found. Install the official FMOD Engine SDK and place fmod.dll next to Studworks.exe.";
        return engine;
#endif
    }
    if (!bind_api(engine.module_)) {
        engine.last_error_ = "FMOD runtime is missing required Core API entry points";
        engine.shutdown();
        return engine;
    }
    const unsigned versions[] = {0x00020401, 0x00020400, 0x00020316, 0x00020300, 0x00020220, 0x00020200};
    FMOD_RESULT created = -1;
    for (unsigned version : versions) {
        created = g_api.create(&engine.system_, version);
        if (created == FMOD_OK) {
            break;
        }
        engine.system_ = nullptr;
    }
    if (created != FMOD_OK || !engine.system_) {
        engine.last_error_ = "FMOD_System_Create failed";
        engine.shutdown();
        return engine;
    }
    if (g_api.init(engine.system_, 64, FMOD_INIT_NORMAL, nullptr) != FMOD_OK) {
        engine.last_error_ = "FMOD_System_Init failed";
        engine.shutdown();
        return engine;
    }
#ifdef _WIN32
    char temp[MAX_PATH];
    GetTempPathA(MAX_PATH, temp);
    engine.cache_dir_ = temp;
#else
    engine.cache_dir_ = "/tmp/";
#endif
    engine.load_generated(SoundId::Jump);
    engine.load_generated(SoundId::Footstep);
    engine.load_generated(SoundId::UiClick);
    engine.apply_master();
    return engine;
}

AudioEngine::~AudioEngine() { shutdown(); }

AudioEngine::AudioEngine(AudioEngine&& other) noexcept { *this = std::move(other); }

AudioEngine& AudioEngine::operator=(AudioEngine&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    shutdown();
    volumes_ = other.volumes_;
    muted_ = other.muted_;
    played_ = std::move(other.played_);
    module_ = other.module_;
    system_ = other.system_;
    for (int i = 0; i < 3; ++i) {
        sounds_[i] = other.sounds_[i];
        other.sounds_[i] = nullptr;
    }
    music_ = other.music_;
    music_channel_ = other.music_channel_;
    last_error_ = std::move(other.last_error_);
    cache_dir_ = std::move(other.cache_dir_);
    other.module_ = nullptr;
    other.system_ = nullptr;
    other.music_ = nullptr;
    other.music_channel_ = nullptr;
    apple_device_ = other.apple_device_;
    other.apple_device_ = nullptr;
    return *this;
}

void AudioEngine::shutdown() {
    stop_music();
#ifdef __APPLE__
    if (apple_device_) {
        AppleAudioDevice device;
        device.impl = apple_device_;
        apple_audio_stop(device);
        apple_device_ = nullptr;
    }
#endif
    if (system_ && g_api.sound_release) {
        for (void*& sound : sounds_) {
            if (sound) {
                g_api.sound_release(sound);
                sound = nullptr;
            }
        }
        if (music_) {
            g_api.sound_release(music_);
            music_ = nullptr;
        }
    }
    if (system_ && g_api.close) {
        g_api.close(system_);
    }
    if (system_ && g_api.release) {
        g_api.release(system_);
    }
    system_ = nullptr;
    if (module_) {
#ifdef _WIN32
        FreeLibrary(static_cast<HMODULE>(module_));
#else
        dlclose(module_);
#endif
        module_ = nullptr;
    }
}

void AudioEngine::set_volumes(MixVolumes volumes) {
    volumes.master = clampf(volumes.master, 0.0f, 1.0f);
    volumes.sfx = clampf(volumes.sfx, 0.0f, 1.0f);
    volumes.music = clampf(volumes.music, 0.0f, 1.0f);
    volumes_ = volumes;
    apply_master();
}

void AudioEngine::set_muted(bool muted) {
    muted_ = muted;
    apply_master();
}

void AudioEngine::apply_master() {
#ifdef __APPLE__
    if (apple_device_) {
        AppleAudioDevice device;
        device.impl = apple_device_;
        apple_audio_set_master(device, muted_ ? 0.0f : volumes_.master);
        return;
    }
#endif
    if (!system_ || !g_api.get_master || !g_api.set_volume) {
        return;
    }
    void* master = nullptr;
    if (g_api.get_master(system_, &master) == FMOD_OK && master) {
        g_api.set_volume(master, muted_ ? 0.0f : volumes_.master);
    }
}

std::vector<std::uint8_t> AudioEngine::sine_wav(float freq, float duration, std::uint32_t sample_rate,
                                               float gain) const {
    const std::uint32_t frames = std::max(1u, static_cast<std::uint32_t>(duration * static_cast<float>(sample_rate)));
    std::vector<std::uint8_t> pcm;
    pcm.reserve(frames * 2);
    for (std::uint32_t index = 0; index < frames; ++index) {
        const float t = static_cast<float>(index) / static_cast<float>(sample_rate);
        const float envelope = 1.0f - static_cast<float>(index) / static_cast<float>(frames);
        const float sample = std::sin(t * freq * 6.28318530718f) * envelope * clampf(gain, 0.0f, 1.0f);
        const auto quantized = static_cast<std::int16_t>(sample * 32767.0f);
        pcm.push_back(static_cast<std::uint8_t>(quantized & 0xff));
        pcm.push_back(static_cast<std::uint8_t>((quantized >> 8) & 0xff));
    }
    const std::uint32_t data_len = static_cast<std::uint32_t>(pcm.size());
    std::vector<std::uint8_t> wav;
    auto append_u32 = [&](std::uint32_t value) {
        wav.push_back(static_cast<std::uint8_t>(value & 0xff));
        wav.push_back(static_cast<std::uint8_t>((value >> 8) & 0xff));
        wav.push_back(static_cast<std::uint8_t>((value >> 16) & 0xff));
        wav.push_back(static_cast<std::uint8_t>((value >> 24) & 0xff));
    };
    auto append_u16 = [&](std::uint16_t value) {
        wav.push_back(static_cast<std::uint8_t>(value & 0xff));
        wav.push_back(static_cast<std::uint8_t>((value >> 8) & 0xff));
    };
    wav.insert(wav.end(), {'R', 'I', 'F', 'F'});
    append_u32(36 + data_len);
    wav.insert(wav.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    append_u32(16);
    append_u16(1);
    append_u16(1);
    append_u32(sample_rate);
    append_u32(sample_rate * 2);
    append_u16(2);
    append_u16(16);
    wav.insert(wav.end(), {'d', 'a', 't', 'a'});
    append_u32(data_len);
    wav.insert(wav.end(), pcm.begin(), pcm.end());
    return wav;
}

bool AudioEngine::load_generated(SoundId sound) {
    if (!system_) {
        return false;
    }
    float freq = 520.0f;
    float duration = 0.12f;
    const char* name = "jump";
    int index = 0;
    if (sound == SoundId::Footstep) {
        freq = 180.0f;
        duration = 0.06f;
        name = "footstep";
        index = 1;
    } else if (sound == SoundId::UiClick) {
        freq = 880.0f;
        duration = 0.04f;
        name = "click";
        index = 2;
    }
    const auto wav = sine_wav(freq, duration, 22050, 1.0f);
    const std::string path = cache_dir_ + "studworks_" + name + ".wav";
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(wav.data()), static_cast<std::streamsize>(wav.size()));
    out.close();
    return g_api.create_sound(system_, path.c_str(), FMOD_DEFAULT | FMOD_2D, nullptr, &sounds_[index]) == FMOD_OK;
}

bool AudioEngine::play(SoundId sound) {
    played_.push_back(sound);
    const float gain = muted_ ? 0.0f : volumes_.sfx;
    if (gain <= 0.0f) {
        return false;
    }
    if (!system_ && !apple_device_) {
        return true;
    }
#ifdef __APPLE__
    if (apple_device_) {
        float freq = 520.0f;
        float duration = 0.12f;
        if (sound == SoundId::Footstep) {
            freq = 180.0f;
            duration = 0.06f;
        } else if (sound == SoundId::UiClick) {
            freq = 880.0f;
            duration = 0.04f;
        }
        AppleAudioDevice device;
        device.impl = apple_device_;
        apple_audio_play_pcm(device, sine_wav(freq, duration, 22050, 1.0f), gain);
        return true;
    }
#endif
    const int index = sound == SoundId::Jump ? 0 : (sound == SoundId::Footstep ? 1 : 2);
    if (!sounds_[index]) {
        load_generated(sound);
    }
    if (sounds_[index]) {
        g_api.play_sound(system_, sounds_[index], nullptr, 0, nullptr);
    }
    update();
    return true;
}

bool AudioEngine::play_music() {
#ifdef __APPLE__
    if (apple_device_) {
        AppleAudioDevice device;
        device.impl = apple_device_;
        return apple_audio_play_music(device, sine_wav(196.0f, 1.5f, 22050, volumes_.music), volumes_.music);
    }
#endif
    if (!system_ || !g_api.create_stream) {
        return false;
    }
    if (!music_) {
        const auto wav = sine_wav(196.0f, 1.5f, 22050, volumes_.music);
        const std::string path = cache_dir_ + "studworks_music.wav";
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(wav.data()), static_cast<std::streamsize>(wav.size()));
        out.close();
        if (g_api.create_stream(system_, path.c_str(), FMOD_DEFAULT | FMOD_2D | FMOD_LOOP_NORMAL, nullptr, &music_) !=
            FMOD_OK) {
            last_error_ = "FMOD music stream failed";
            return false;
        }
    }
    stop_music();
    return g_api.play_sound(system_, music_, nullptr, 0, &music_channel_) == FMOD_OK;
}

void AudioEngine::stop_music() {
#ifdef __APPLE__
    if (apple_device_) {
        AppleAudioDevice device;
        device.impl = apple_device_;
        apple_audio_stop_music(device);
        return;
    }
#endif
    if (music_channel_ && g_api.channel_stop) {
        g_api.channel_stop(music_channel_);
    }
    music_channel_ = nullptr;
}

void AudioEngine::update() {
#ifdef __APPLE__
    if (apple_device_) {
        AppleAudioDevice device;
        device.impl = apple_device_;
        apple_audio_update(device);
        return;
    }
#endif
    if (system_ && g_api.update) {
        g_api.update(system_);
    }
}

}  // namespace studworks
