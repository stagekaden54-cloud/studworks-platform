#include "studworks/player.hpp"

#include <cmath>
#include <utility>

namespace studworks {

bool valid_username(const std::string& value) {
    if (value.size() < 3 || value.size() > 20) {
        return false;
    }
    for (unsigned char byte : value) {
        const bool ok = (byte >= '0' && byte <= '9') || (byte >= 'A' && byte <= 'Z') ||
                        (byte >= 'a' && byte <= 'z') || byte == '_';
        if (!ok) {
            return false;
        }
    }
    return true;
}

Player::Player(PlayerId id, std::string username) : id_(id), username_(std::move(username)) {}

std::optional<Player> Player::create(PlayerId id, std::string username, PlayerError* error) {
    if (!valid_username(username)) {
        if (error) {
            *error = PlayerError::InvalidUsername;
        }
        return std::nullopt;
    }
    return Player(id, std::move(username));
}

void Player::begin_disconnect() {
    status_ = PlayerStatus::Disconnecting;
    character_.reset();
}

void Player::set_health(float health) {
    if (std::isfinite(health)) {
        health_ = health < 0.0f ? 0.0f : (health > 1.0f ? 1.0f : health);
    }
}

bool PlayerDirectory::insert(Player player, PlayerError* error) {
    if (players_.count(player.id()) != 0) {
        if (error) {
            *error = PlayerError::DuplicatePlayer;
        }
        return false;
    }
    players_.emplace(player.id(), std::move(player));
    return true;
}

Player* PlayerDirectory::get(PlayerId id) {
    auto it = players_.find(id);
    return it == players_.end() ? nullptr : &it->second;
}

const Player* PlayerDirectory::get(PlayerId id) const {
    auto it = players_.find(id);
    return it == players_.end() ? nullptr : &it->second;
}

std::optional<Player> PlayerDirectory::remove(PlayerId id) {
    auto it = players_.find(id);
    if (it == players_.end()) {
        return std::nullopt;
    }
    Player player = std::move(it->second);
    players_.erase(it);
    return player;
}

std::optional<Entity> PlayerDirectory::spawn_character(World& world, PlayerId player_id) {
    Player* player = get(player_id);
    if (!player || player->status() == PlayerStatus::Disconnecting) {
        return std::nullopt;
    }
    if (player->character()) {
        world.despawn(*player->character());
        player->set_character(std::nullopt);
    }
    const Transform transform = player->respawn_transform() ? *player->respawn_transform() : Transform::identity();
    auto entity = world.spawn_part(Part(player->username() + "_Character", false), transform);
    if (entity) {
        player->set_character(entity);
    }
    return entity;
}

bool PlayerDirectory::despawn_character(World& world, PlayerId player_id) {
    Player* player = get(player_id);
    if (!player || !player->character()) {
        return false;
    }
    const Entity entity = *player->character();
    player->set_character(std::nullopt);
    return world.despawn(entity);
}

}  // namespace studworks
