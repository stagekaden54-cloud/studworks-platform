#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace studworks {

enum class SoundId { Jump, Footstep, UiClick };

struct MixVolumes {
    float master = 1.0f;
    float sfx = 1.0f;
    float music = 0.7f;
};

class AudioEngine {
public:
    static AudioEngine silent();
    static AudioEngine with_device();

    ~AudioEngine();
    AudioEngine(AudioEngine&& other) noexcept;
    AudioEngine& operator=(AudioEngine&& other) noexcept;
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool has_device() const { return system_ != nullptr || apple_device_ != nullptr; }
    const std::string& last_error() const { return last_error_; }
    MixVolumes volumes() const { return volumes_; }
    void set_volumes(MixVolumes volumes);
    void set_muted(bool muted);
    bool is_muted() const { return muted_; }
    const std::vector<SoundId>& played() const { return played_; }
    bool play(SoundId sound);
    bool play_music();
    void stop_music();
    void update();

private:
    AudioEngine() = default;
    void apply_master();
    void shutdown();
    bool load_generated(SoundId sound);
    std::vector<std::uint8_t> sine_wav(float freq, float duration, std::uint32_t sample_rate, float gain) const;

    MixVolumes volumes_{};
    bool muted_ = false;
    std::vector<SoundId> played_;
    void* module_ = nullptr;
    void* system_ = nullptr;
    void* sounds_[3] = {nullptr, nullptr, nullptr};
    void* music_ = nullptr;
    void* music_channel_ = nullptr;
    void* apple_device_ = nullptr;
    std::string last_error_;
    std::string cache_dir_;
};

}  // namespace studworks
