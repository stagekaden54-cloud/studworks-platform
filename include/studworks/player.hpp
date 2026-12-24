#pragma once

#include "studworks/core.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace studworks {

struct PlayerId {
    std::uint64_t value = 0;

    static std::optional<PlayerId> make(std::uint64_t raw) {
        if (raw == 0) {
            return std::nullopt;
        }
        PlayerId id;
        id.value = raw;
        return id;
    }
    std::uint64_t get() const { return value; }
    bool operator==(const PlayerId& other) const { return value == other.value; }
};

struct PlayerIdHash {
    std::size_t operator()(PlayerId id) const { return std::hash<std::uint64_t>{}(id.get()); }
};

enum class PlayerStatus { Connected, Disconnecting };
enum class PlayerError { InvalidId, InvalidUsername, DuplicatePlayer };

class Player {
public:
    static std::optional<Player> create(PlayerId id, std::string username, PlayerError* error);

    PlayerId id() const { return id_; }
    const std::string& username() const { return username_; }
    std::optional<Entity> character() const { return character_; }
    PlayerStatus status() const { return status_; }
    const Transform* respawn_transform() const { return respawn_ ? &*respawn_ : nullptr; }
    void set_character(std::optional<Entity> character) { character_ = character; }
    void set_respawn_transform(std::optional<Transform> transform) { respawn_ = transform; }
    void begin_disconnect();
    float health() const { return health_; }
    void set_health(float health);
    const std::uint8_t* shirt() const { return shirt_; }
    const std::uint8_t* pants() const { return pants_; }

private:
    Player(PlayerId id, std::string username);

    PlayerId id_;
    std::string username_;
    std::optional<Entity> character_;
    std::optional<Transform> respawn_;
    PlayerStatus status_ = PlayerStatus::Connected;
    float health_ = 1.0f;
    std::uint8_t shirt_[3] = {13, 105, 172};
    std::uint8_t pants_[3] = {164, 189, 71};
};

class PlayerDirectory {
public:
    bool insert(Player player, PlayerError* error);
    Player* get(PlayerId id);
    const Player* get(PlayerId id) const;
    std::optional<Player> remove(PlayerId id);
    std::size_t size() const { return players_.size(); }

    template <typename Fn>
    void for_each(Fn&& fn) const {
        for (const auto& entry : players_) {
            fn(entry.second);
        }
    }

    std::optional<Entity> spawn_character(World& world, PlayerId player_id);
    bool despawn_character(World& world, PlayerId player_id);

private:
    std::unordered_map<PlayerId, Player, PlayerIdHash> players_;
};

bool valid_username(const std::string& value);

}  // namespace studworks
