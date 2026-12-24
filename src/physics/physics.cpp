#include "studworks/physics.hpp"

#include "studworks/math.hpp"

#include <algorithm>
#include <cmath>

namespace studworks {
namespace {

SceneBox ground_box() {
    SceneBox box;
    box.center[0] = 0.0f;
    box.center[1] = -0.5f;
    box.center[2] = 0.0f;
    box.half[0] = 400.0f;
    box.half[1] = 0.5f;
    box.half[2] = 400.0f;
    return box;
}

bool ray_aabb(const float origin[3], const float dir[3], float max_t, const SceneBox& box, float* hit_t) {
    float t_min = 0.0f;
    float t_max = max_t;
    for (int axis = 0; axis < 3; ++axis) {
        const float min = box.center[axis] - box.half[axis];
        const float max = box.center[axis] + box.half[axis];
        if (std::fabs(dir[axis]) < 1e-8f) {
            if (origin[axis] < min || origin[axis] > max) {
                return false;
            }
            continue;
        }
        float enter = (min - origin[axis]) / dir[axis];
        float leave = (max - origin[axis]) / dir[axis];
        if (enter > leave) {
            std::swap(enter, leave);
        }
        t_min = std::max(t_min, enter);
        t_max = std::min(t_max, leave);
        if (t_min > t_max) {
            return false;
        }
    }
    *hit_t = t_min;
    return t_max >= 0.0f && t_min <= max_t;
}

}  // namespace

PhysicsWorld::PhysicsWorld() {
    colliders_.push_back(ground_box());
    for (const SceneryInstance& instance : play_scenery()) {
        colliders_.push_back(instance.box);
    }
}

void PhysicsWorld::spawn_character(std::uint64_t player, const Transform& transform) {
    remove_character(player);
    Body body;
    body.position[0] = transform.position[0];
    body.position[1] = transform.position[1] < 1.0f ? 2.0f : transform.position[1];
    body.position[2] = transform.position[2];
    characters_[player] = body;
}

void PhysicsWorld::remove_character(std::uint64_t player) { characters_.erase(player); }

void PhysicsWorld::set_character_input(std::uint64_t player, float move_x, float move_z, bool jump) {
    auto it = characters_.find(player);
    if (it == characters_.end()) {
        return;
    }
    float mx = clampf(move_x, -1.0f, 1.0f);
    float mz = clampf(move_z, -1.0f, 1.0f);
    const float len = std::sqrt(mx * mx + mz * mz);
    if (len > 1.0f) {
        mx /= len;
        mz /= len;
    }
    it->second.move_x = mx;
    it->second.move_z = mz;
    it->second.jump = jump;
}

bool PhysicsWorld::overlaps_box(const Body& body, const SceneBox& box) const {
    const float closest[3] = {
        clampf(body.position[0], box.center[0] - box.half[0], box.center[0] + box.half[0]),
        clampf(body.position[1], box.center[1] - box.half[1], box.center[1] + box.half[1]),
        clampf(body.position[2], box.center[2] - box.half[2], box.center[2] + box.half[2]),
    };
    const float dx = body.position[0] - closest[0];
    const float dy = body.position[1] - closest[1];
    const float dz = body.position[2] - closest[2];
    const float radius = kCapsuleRadius;
    const float half = kCapsuleHalfHeight;
    if (std::fabs(dy) > half + radius) {
        return false;
    }
    return dx * dx + dz * dz <= radius * radius + 1e-4f;
}

bool PhysicsWorld::grounded(const Body& body) const {
    const float origin[3] = {body.position[0], body.position[1], body.position[2]};
    const float dir[3] = {0.0f, -1.0f, 0.0f};
    for (const SceneBox& box : colliders_) {
        float hit = 0.0f;
        if (ray_aabb(origin, dir, 1.1f, box, &hit) && hit < 1.05f) {
            return true;
        }
    }
    return std::fabs(body.velocity[1]) < 0.5f && body.position[1] < 1.2f;
}

void PhysicsWorld::resolve_collisions(Body& body) const {
    for (const SceneBox& box : colliders_) {
        if (!overlaps_box(body, box)) {
            continue;
        }
        const float top = box.center[1] + box.half[1];
        const float feet = body.position[1] - kFeetOffset;
        if (feet < top + 0.05f && body.velocity[1] <= 0.0f &&
            body.position[0] >= box.center[0] - box.half[0] - kCapsuleRadius &&
            body.position[0] <= box.center[0] + box.half[0] + kCapsuleRadius &&
            body.position[2] >= box.center[2] - box.half[2] - kCapsuleRadius &&
            body.position[2] <= box.center[2] + box.half[2] + kCapsuleRadius &&
            body.position[1] >= box.center[1]) {
            body.position[1] = top + kFeetOffset;
            body.velocity[1] = 0.0f;
            body.grounded = true;
            continue;
        }
        const float dx = body.position[0] - box.center[0];
        const float dz = body.position[2] - box.center[2];
        const float px = box.half[0] + kCapsuleRadius - std::fabs(dx);
        const float pz = box.half[2] + kCapsuleRadius - std::fabs(dz);
        if (px < pz) {
            body.position[0] += dx < 0.0f ? -px : px;
            body.velocity[0] = 0.0f;
        } else {
            body.position[2] += dz < 0.0f ? -pz : pz;
            body.velocity[2] = 0.0f;
        }
    }
}

void PhysicsWorld::step(float dt) {
    if (!std::isfinite(dt) || dt <= 0.0f) {
        return;
    }
    dt = std::min(dt, 0.05f);
    for (auto& entry : characters_) {
        Body& body = entry.second;
        body.grounded = grounded(body);
        body.velocity[0] = body.move_x * kWalkSpeed;
        body.velocity[2] = body.move_z * kWalkSpeed;
        if (body.jump && body.grounded) {
            body.velocity[1] = kJumpSpeed;
            body.grounded = false;
        }
        body.jump = false;
        body.velocity[1] += kGravityY * dt;
        body.position[0] += body.velocity[0] * dt;
        body.position[1] += body.velocity[1] * dt;
        body.position[2] += body.velocity[2] * dt;
        resolve_collisions(body);
        if (body.position[1] < kFeetOffset) {
            body.position[1] = kFeetOffset;
            body.velocity[1] = 0.0f;
            body.grounded = true;
        }
    }
}

std::optional<Transform> PhysicsWorld::character_transform(std::uint64_t player) const {
    const auto it = characters_.find(player);
    if (it == characters_.end()) {
        return std::nullopt;
    }
    return Transform::at(it->second.position[0], it->second.position[1], it->second.position[2]);
}

void PhysicsWorld::reset_character(std::uint64_t player, const Transform& transform) {
    spawn_character(player, transform);
}

bool PhysicsWorld::has_line_of_sight(const float from[3], const float to[3]) const {
    const float delta[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float distance = std::sqrt(delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2]);
    if (distance <= 1e-4f) {
        return true;
    }
    const float dir[3] = {delta[0] / distance, delta[1] / distance, delta[2] / distance};
    for (std::size_t i = 1; i < colliders_.size(); ++i) {
        float hit = 0.0f;
        if (ray_aabb(from, dir, distance, colliders_[i], &hit) && hit < distance - 0.35f) {
            return false;
        }
    }
    return true;
}

bool PhysicsWorld::character_hitboxes(std::uint64_t player, ClassicHitbox out[6]) const {
    const auto transform = character_transform(player);
    if (!transform) {
        return false;
    }
    const float feet[3] = {transform->position[0], transform->position[1] - kFeetOffset, transform->position[2]};
    classic_hitboxes_at(feet, out);
    return true;
}

bool PhysicsWorld::characters_overlap(std::uint64_t a, std::uint64_t b) const {
    ClassicHitbox left[6];
    ClassicHitbox right[6];
    if (!character_hitboxes(a, left) || !character_hitboxes(b, right)) {
        return false;
    }
    for (int i = 0; i < 6; ++i) {
        for (int j = 0; j < 6; ++j) {
            if (hitboxes_overlap(left[i], right[j])) {
                return true;
            }
        }
    }
    return false;
}

}  // namespace studworks
