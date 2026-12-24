#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace studworks {

struct Transform {
    float position[3] = {0.0f, 0.0f, 0.0f};
    float rotation_degrees[3] = {0.0f, 0.0f, 0.0f};
    float scale[3] = {1.0f, 1.0f, 1.0f};

    static Transform identity();
    static Transform at(float x, float y, float z);
    bool is_finite() const;
};

enum class Material { Plastic, SmoothPlastic, Matte };

class Part {
public:
    Part(std::string name, bool anchored);

    const std::string& name() const { return name_; }
    bool is_anchored() const { return anchored_; }
    void set_anchored(bool anchored) { anchored_ = anchored; }
    const std::uint8_t* color() const { return color_; }
    void set_color(std::uint8_t r, std::uint8_t g, std::uint8_t b);
    Material material() const { return material_; }
    void set_material(Material material) { material_ = material; }
    const float* size() const { return size_; }
    bool set_size(float x, float y, float z);

private:
    std::string name_;
    bool anchored_ = false;
    std::uint8_t color_[3] = {163, 162, 165};
    Material material_ = Material::Plastic;
    float size_[3] = {4.0f, 1.0f, 2.0f};
};

struct Entity {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;
    bool operator==(const Entity& other) const {
        return index == other.index && generation == other.generation;
    }
};

class World {
public:
    std::optional<Entity> spawn_part(Part part, Transform transform);
    bool despawn(Entity entity);
    bool contains(Entity entity) const;
    const Part* part(Entity entity) const;
    Part* part_mut(Entity entity);
    const Transform* transform(Entity entity) const;
    bool set_transform(Entity entity, Transform transform);
    std::size_t part_count() const { return part_count_; }
    std::optional<Entity> find_by_name(const std::string& name) const;

    template <typename Fn>
    void for_each(Fn&& fn) const {
        for (std::uint32_t i = 0; i < slots_.size(); ++i) {
            const Slot& slot = slots_[i];
            if (!slot.part) {
                continue;
            }
            fn(Entity{i, slot.generation}, *slot.part, slot.transform);
        }
    }

private:
    struct Slot {
        std::uint32_t generation = 0;
        std::optional<Part> part;
        Transform transform;
    };

    const Slot* slot(Entity entity) const;
    Slot* slot_mut(Entity entity);

    std::vector<Slot> slots_;
    std::vector<std::uint32_t> free_slots_;
    std::size_t part_count_ = 0;
};

enum class ClassicPart { Head, Torso, LeftArm, RightArm, LeftLeg, RightLeg };

struct ClassicHitbox {
    ClassicPart part = ClassicPart::Torso;
    float center[3] = {0, 0, 0};
    float half[3] = {0, 0, 0};
};

constexpr float kTorsoSize[3] = {2.0f, 2.0f, 1.0f};
constexpr float kHeadSize[3] = {1.2f, 1.2f, 1.2f};
constexpr float kArmSize[3] = {1.0f, 2.0f, 1.0f};
constexpr float kLegSize[3] = {1.0f, 2.0f, 1.0f};

void classic_hitboxes(ClassicHitbox out[6]);
void classic_hitboxes_at(const float feet[3], ClassicHitbox out[6]);
bool hitboxes_overlap(const ClassicHitbox& a, const ClassicHitbox& b);
bool hitbox_contains(const ClassicHitbox& hitbox, const float point[3]);

enum class QualityPreset { Low, Medium, High, Ultra, Max, Custom };

const char* quality_label(QualityPreset preset);
float quality_view_distance(QualityPreset preset);
std::uint32_t quality_shadow_map_size(QualityPreset preset);
QualityPreset quality_next(QualityPreset preset);
std::uint32_t clamp_fps_cap(std::uint32_t requested);
std::uint32_t next_fps_cap(std::uint32_t current);

struct SceneBox {
    float center[3] = {0, 0, 0};
    float half[3] = {0, 0, 0};
};

struct SceneryInstance {
    SceneBox box;
    float color[4] = {1, 1, 1, 1};
};

struct ScenePart {
    std::string name;
    bool anchored = true;
    std::uint8_t color[3] = {163, 162, 165};
    std::string material = "Plastic";
    float size[3] = {4, 1, 2};
    Transform transform;
};

struct SceneFile {
    std::string format = "studworks-scene";
    std::uint32_t version = 1;
    std::string name;
    std::vector<ScenePart> parts;

    std::string to_json() const;
    static std::optional<SceneFile> from_json(const std::string& source, std::string* error);
    bool validate(std::string* error) const;
    std::size_t spawn_into(World& world) const;
};

SceneFile starter_place();
std::vector<SceneryInstance> play_scenery();
bool segment_hits_scenery(const float origin[3], const float target[3], const std::vector<SceneBox>& scenery);

constexpr std::size_t kMaxChatChars = 200;
std::optional<std::string> filter_chat(const std::string& input);

class FrameProfiler {
public:
    explicit FrameProfiler(std::size_t capacity = 120);
    void record(float dt_seconds);
    float average_fps() const;
    float worst_frame_ms() const;

private:
    std::vector<float> samples_;
    std::size_t capacity_ = 120;
    std::size_t next_ = 0;
    bool filled_ = false;
};

class Engine {
public:
    World& world() { return world_; }
    const World& world() const { return world_; }

private:
    World world_;
};

Material parse_material(const std::string& name);

}  // namespace studworks
