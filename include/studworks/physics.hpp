#pragma once

#include "studworks/core.hpp"

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace studworks {

constexpr float kWalkSpeed = 16.0f;
constexpr float kJumpSpeed = 8.5f;
constexpr float kGravityY = -24.0f;
constexpr float kCapsuleHalfHeight = 0.5f;
constexpr float kCapsuleRadius = 0.35f;
constexpr float kFeetOffset = 0.85f;

class PhysicsWorld {
public:
    PhysicsWorld();

    void spawn_character(std::uint64_t player, const Transform& transform);
    void remove_character(std::uint64_t player);
    void set_character_input(std::uint64_t player, float move_x, float move_z, bool jump);
    void step(float dt);
    std::optional<Transform> character_transform(std::uint64_t player) const;
    std::size_t character_count() const { return characters_.size(); }
    void reset_character(std::uint64_t player, const Transform& transform);
    bool has_line_of_sight(const float from[3], const float to[3]) const;
    bool character_hitboxes(std::uint64_t player, ClassicHitbox out[6]) const;
    bool characters_overlap(std::uint64_t a, std::uint64_t b) const;

private:
    struct Body {
        float position[3] = {0, 2, 0};
        float velocity[3] = {0, 0, 0};
        float move_x = 0;
        float move_z = 0;
        bool jump = false;
        bool grounded = false;
    };

    bool grounded(const Body& body) const;
    void resolve_collisions(Body& body) const;
    bool overlaps_box(const Body& body, const SceneBox& box) const;

    std::vector<SceneBox> colliders_;
    std::unordered_map<std::uint64_t, Body> characters_;
};

}  // namespace studworks
