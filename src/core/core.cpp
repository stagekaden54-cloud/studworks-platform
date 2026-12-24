#include "studworks/core.hpp"

#include "studworks/json.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace studworks {
namespace {

bool finite3(const float v[3]) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

int clampf_u8(float v) {
    if (v < 0.0f) {
        return 0;
    }
    if (v > 255.0f) {
        return 255;
    }
    return static_cast<int>(v);
}

Json vec3_json(const float v[3]) {
    Json array = json_array();
    array.array.push_back(json_number(v[0]));
    array.array.push_back(json_number(v[1]));
    array.array.push_back(json_number(v[2]));
    return array;
}

bool read_vec3(const Json* value, float out[3]) {
    if (!value || !value->is_array() || value->array.size() != 3) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        if (!value->array[static_cast<std::size_t>(i)].is_number()) {
            return false;
        }
        out[i] = static_cast<float>(value->array[static_cast<std::size_t>(i)].number);
    }
    return true;
}

bool read_color(const Json* value, std::uint8_t out[3]) {
    float tmp[3];
    if (!read_vec3(value, tmp)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        out[i] = static_cast<std::uint8_t>(clampf_u8(tmp[i]));
    }
    return true;
}

std::optional<float> segment_box_entry(const float origin[3], const float delta[3], const SceneBox& box,
                                       float pad) {
    float t_min = 0.0f;
    float t_max = 1.0f;
    for (int axis = 0; axis < 3; ++axis) {
        const float start = origin[axis];
        const float step = delta[axis];
        const float min = box.center[axis] - box.half[axis] - pad;
        const float max = box.center[axis] + box.half[axis] + pad;
        if (std::fabs(step) < 1e-6f) {
            if (start < min || start > max) {
                return std::nullopt;
            }
            continue;
        }
        float enter = (min - start) / step;
        float leave = (max - start) / step;
        if (enter > leave) {
            std::swap(enter, leave);
        }
        t_min = std::max(t_min, enter);
        t_max = std::min(t_max, leave);
        if (t_min > t_max) {
            return std::nullopt;
        }
    }
    if (t_max < 0.0f || t_min > 1.0f) {
        return std::nullopt;
    }
    return std::max(t_min, 0.0f);
}

ScenePart make_part(const char* name, bool anchored, std::uint8_t r, std::uint8_t g, std::uint8_t b, float sx,
                    float sy, float sz, float x, float y, float z) {
    ScenePart part;
    part.name = name;
    part.anchored = anchored;
    part.color[0] = r;
    part.color[1] = g;
    part.color[2] = b;
    part.size[0] = sx;
    part.size[1] = sy;
    part.size[2] = sz;
    part.transform = Transform::at(x, y, z);
    return part;
}

SceneryInstance scenery_box(float cx, float cy, float cz, float hx, float hy, float hz, float r, float g, float b) {
    SceneryInstance instance;
    instance.box.center[0] = cx;
    instance.box.center[1] = cy;
    instance.box.center[2] = cz;
    instance.box.half[0] = hx;
    instance.box.half[1] = hy;
    instance.box.half[2] = hz;
    instance.color[0] = r;
    instance.color[1] = g;
    instance.color[2] = b;
    instance.color[3] = 1.0f;
    return instance;
}

}  // namespace

Transform Transform::identity() { return {}; }

Transform Transform::at(float x, float y, float z) {
    Transform transform;
    transform.position[0] = x;
    transform.position[1] = y;
    transform.position[2] = z;
    return transform;
}

bool Transform::is_finite() const {
    return finite3(position) && finite3(rotation_degrees) && finite3(scale);
}

Part::Part(std::string name, bool anchored) : name_(std::move(name)), anchored_(anchored) {}

void Part::set_color(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    color_[0] = r;
    color_[1] = g;
    color_[2] = b;
}

bool Part::set_size(float x, float y, float z) {
    if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && x > 0.0f && y > 0.0f && z > 0.0f) {
        size_[0] = x;
        size_[1] = y;
        size_[2] = z;
        return true;
    }
    return false;
}

std::optional<Entity> World::spawn_part(Part part, Transform transform) {
    if (!free_slots_.empty()) {
        const std::uint32_t index = free_slots_.back();
        free_slots_.pop_back();
        Slot& slot = slots_[index];
        slot.part = std::move(part);
        slot.transform = transform;
        ++part_count_;
        return Entity{index, slot.generation};
    }
    if (slots_.size() >= 0xffffffffu) {
        return std::nullopt;
    }
    const std::uint32_t index = static_cast<std::uint32_t>(slots_.size());
    Slot slot;
    slot.part = std::move(part);
    slot.transform = transform;
    slots_.push_back(std::move(slot));
    ++part_count_;
    return Entity{index, 0};
}

bool World::despawn(Entity entity) {
    Slot* slot = slot_mut(entity);
    if (!slot || !slot->part) {
        return false;
    }
    slot->part.reset();
    slot->transform = Transform::identity();
    --part_count_;
    if (slot->generation < 0xffffffffu) {
        ++slot->generation;
        free_slots_.push_back(entity.index);
    }
    return true;
}

bool World::contains(Entity entity) const {
    const Slot* found = slot(entity);
    return found && found->part.has_value();
}

const Part* World::part(Entity entity) const {
    const Slot* found = slot(entity);
    return found && found->part ? &*found->part : nullptr;
}

Part* World::part_mut(Entity entity) {
    Slot* found = slot_mut(entity);
    return found && found->part ? &*found->part : nullptr;
}

const Transform* World::transform(Entity entity) const {
    const Slot* found = slot(entity);
    return found && found->part ? &found->transform : nullptr;
}

bool World::set_transform(Entity entity, Transform transform) {
    Slot* found = slot_mut(entity);
    if (!found || !found->part) {
        return false;
    }
    found->transform = transform;
    return true;
}

std::optional<Entity> World::find_by_name(const std::string& name) const {
    std::optional<Entity> found;
    for_each([&](Entity entity, const Part& part, const Transform&) {
        if (!found && part.name() == name) {
            found = entity;
        }
    });
    return found;
}

const World::Slot* World::slot(Entity entity) const {
    if (entity.index >= slots_.size()) {
        return nullptr;
    }
    const Slot& found = slots_[entity.index];
    return found.generation == entity.generation ? &found : nullptr;
}

World::Slot* World::slot_mut(Entity entity) {
    if (entity.index >= slots_.size()) {
        return nullptr;
    }
    Slot& found = slots_[entity.index];
    return found.generation == entity.generation ? &found : nullptr;
}

void classic_hitboxes(ClassicHitbox out[6]) {
    out[0] = {ClassicPart::Head, {0.0f, 4.6f, 0.0f}, {0.6f, 0.6f, 0.6f}};
    out[1] = {ClassicPart::Torso, {0.0f, 3.0f, 0.0f}, {1.0f, 1.0f, 0.5f}};
    out[2] = {ClassicPart::LeftArm, {-1.5f, 3.0f, 0.0f}, {0.5f, 1.0f, 0.5f}};
    out[3] = {ClassicPart::RightArm, {1.5f, 3.0f, 0.0f}, {0.5f, 1.0f, 0.5f}};
    out[4] = {ClassicPart::LeftLeg, {-0.5f, 1.0f, 0.0f}, {0.5f, 1.0f, 0.5f}};
    out[5] = {ClassicPart::RightLeg, {0.5f, 1.0f, 0.0f}, {0.5f, 1.0f, 0.5f}};
}

void classic_hitboxes_at(const float feet[3], ClassicHitbox out[6]) {
    classic_hitboxes(out);
    for (int i = 0; i < 6; ++i) {
        out[i].center[0] += feet[0];
        out[i].center[1] += feet[1];
        out[i].center[2] += feet[2];
    }
}

bool hitboxes_overlap(const ClassicHitbox& a, const ClassicHitbox& b) {
    for (int axis = 0; axis < 3; ++axis) {
        if (std::fabs(a.center[axis] - b.center[axis]) > a.half[axis] + b.half[axis]) {
            return false;
        }
    }
    return true;
}

bool hitbox_contains(const ClassicHitbox& hitbox, const float point[3]) {
    for (int axis = 0; axis < 3; ++axis) {
        if (std::fabs(point[axis] - hitbox.center[axis]) > hitbox.half[axis]) {
            return false;
        }
    }
    return true;
}

const char* quality_label(QualityPreset preset) {
    switch (preset) {
        case QualityPreset::Low:
            return "Low";
        case QualityPreset::Medium:
            return "Medium";
        case QualityPreset::High:
            return "High";
        case QualityPreset::Ultra:
            return "Ultra";
        case QualityPreset::Max:
            return "Max";
        case QualityPreset::Custom:
            return "Custom";
    }
    return "High";
}

float quality_view_distance(QualityPreset preset) {
    switch (preset) {
        case QualityPreset::Low:
            return 80.0f;
        case QualityPreset::Medium:
            return 120.0f;
        case QualityPreset::Ultra:
            return 240.0f;
        case QualityPreset::Max:
            return 320.0f;
        case QualityPreset::High:
        case QualityPreset::Custom:
            return 180.0f;
    }
    return 180.0f;
}

std::uint32_t quality_shadow_map_size(QualityPreset preset) {
    switch (preset) {
        case QualityPreset::Low:
            return 0;
        case QualityPreset::Medium:
            return 512;
        case QualityPreset::Ultra:
            return 2048;
        case QualityPreset::Max:
            return 4096;
        case QualityPreset::High:
        case QualityPreset::Custom:
            return 1024;
    }
    return 1024;
}

QualityPreset quality_next(QualityPreset preset) {
    switch (preset) {
        case QualityPreset::Low:
            return QualityPreset::Medium;
        case QualityPreset::Medium:
            return QualityPreset::High;
        case QualityPreset::High:
            return QualityPreset::Ultra;
        case QualityPreset::Ultra:
            return QualityPreset::Max;
        case QualityPreset::Max:
            return QualityPreset::Low;
        case QualityPreset::Custom:
            return QualityPreset::High;
    }
    return QualityPreset::High;
}

std::uint32_t clamp_fps_cap(std::uint32_t requested) {
    const std::uint32_t caps[3] = {30, 60, 120};
    std::uint32_t best = 60;
    std::uint32_t best_diff = 0xffffffffu;
    for (std::uint32_t cap : caps) {
        const std::uint32_t diff = cap > requested ? cap - requested : requested - cap;
        if (diff < best_diff) {
            best = cap;
            best_diff = diff;
        }
    }
    return best;
}

std::uint32_t next_fps_cap(std::uint32_t current) {
    switch (clamp_fps_cap(current)) {
        case 30:
            return 60;
        case 60:
            return 120;
        default:
            return 30;
    }
}

Material parse_material(const std::string& name) {
    if (name == "SmoothPlastic" || name == "smooth_plastic") {
        return Material::SmoothPlastic;
    }
    if (name == "Matte" || name == "matte") {
        return Material::Matte;
    }
    return Material::Plastic;
}

std::string SceneFile::to_json() const {
    Json root = json_object();
    root.object["format"] = json_string(format);
    root.object["version"] = json_number(version);
    root.object["name"] = json_string(name);
    Json parts_json = json_array();
    for (const ScenePart& part : parts) {
        Json item = json_object();
        item.object["name"] = json_string(part.name);
        item.object["anchored"] = json_bool(part.anchored);
        Json color = json_array();
        color.array.push_back(json_number(part.color[0]));
        color.array.push_back(json_number(part.color[1]));
        color.array.push_back(json_number(part.color[2]));
        item.object["color"] = color;
        item.object["material"] = json_string(part.material);
        item.object["size"] = vec3_json(part.size);
        Json transform = json_object();
        transform.object["position"] = vec3_json(part.transform.position);
        transform.object["rotation_degrees"] = vec3_json(part.transform.rotation_degrees);
        transform.object["scale"] = vec3_json(part.transform.scale);
        item.object["transform"] = transform;
        parts_json.array.push_back(item);
    }
    root.object["parts"] = parts_json;
    return root.dump(2);
}

std::optional<SceneFile> SceneFile::from_json(const std::string& source, std::string* error) {
    std::string parse_error;
    Json root = Json::parse(source, &parse_error);
    if (!parse_error.empty() || !root.is_object()) {
        if (error) {
            *error = parse_error.empty() ? "scene JSON must be an object" : parse_error;
        }
        return std::nullopt;
    }
    SceneFile scene;
    scene.format = root.get("format") ? root.get("format")->as_string() : "";
    scene.version = static_cast<std::uint32_t>(root.get("version") ? root.get("version")->as_number() : 0);
    scene.name = root.get("name") ? root.get("name")->as_string() : "";
    const Json* parts = root.get("parts");
    if (!parts || !parts->is_array()) {
        if (error) {
            *error = "scene parts are missing";
        }
        return std::nullopt;
    }
    for (const Json& item : parts->array) {
        ScenePart part;
        part.name = item.get("name") ? item.get("name")->as_string() : "";
        part.anchored = item.get("anchored") ? item.get("anchored")->as_bool(true) : true;
        if (!read_color(item.get("color"), part.color) || !read_vec3(item.get("size"), part.size)) {
            if (error) {
                *error = "scene part is missing color or size";
            }
            return std::nullopt;
        }
        part.material = item.get("material") ? item.get("material")->as_string("Plastic") : "Plastic";
        const Json* transform = item.get("transform");
        if (!transform || !read_vec3(transform->get("position"), part.transform.position) ||
            !read_vec3(transform->get("rotation_degrees"), part.transform.rotation_degrees) ||
            !read_vec3(transform->get("scale"), part.transform.scale)) {
            if (error) {
                *error = "scene part transform is invalid";
            }
            return std::nullopt;
        }
        scene.parts.push_back(part);
    }
    if (!scene.validate(error)) {
        return std::nullopt;
    }
    return scene;
}

bool SceneFile::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    if (format != "studworks-scene") {
        return fail("unsupported scene format");
    }
    if (version != 1) {
        return fail("unsupported scene version");
    }
    if (name.find_first_not_of(" \t\r\n") == std::string::npos) {
        return fail("scene name is empty");
    }
    if (parts.size() > 10000) {
        return fail("scene exceeds the part budget");
    }
    for (const ScenePart& part : parts) {
        if (part.name.find_first_not_of(" \t\r\n") == std::string::npos) {
            return fail("part name is empty");
        }
        if (!part.transform.is_finite()) {
            return fail("part has a non-finite transform");
        }
        if (!(part.size[0] > 0.0f && part.size[1] > 0.0f && part.size[2] > 0.0f) || !finite3(part.size)) {
            return fail("part has an invalid size");
        }
    }
    return true;
}

std::size_t SceneFile::spawn_into(World& world) const {
    std::size_t spawned = 0;
    for (const ScenePart& scene_part : parts) {
        Part part(scene_part.name, scene_part.anchored);
        part.set_color(scene_part.color[0], scene_part.color[1], scene_part.color[2]);
        part.set_material(parse_material(scene_part.material));
        part.set_size(scene_part.size[0], scene_part.size[1], scene_part.size[2]);
        if (world.spawn_part(std::move(part), scene_part.transform)) {
            ++spawned;
        }
    }
    return spawned;
}

SceneFile starter_place() {
    SceneFile scene;
    scene.name = "Starter Place";
    scene.parts = {
        make_part("Baseplate", true, 56, 173, 61, 512.0f, 1.0f, 512.0f, 0.0f, -0.5f, 0.0f),
        make_part("SpawnLocation", true, 242, 243, 243, 6.0f, 0.2f, 6.0f, 0.0f, 0.1f, 0.0f),
        make_part("BlockA", true, 196, 40, 28, 4.0f, 2.0f, 2.0f, 8.0f, 1.0f, -10.0f),
        make_part("BlockB", true, 13, 105, 172, 2.0f, 4.0f, 2.0f, -8.0f, 2.0f, -10.0f),
        make_part("BlockC", true, 245, 205, 48, 3.0f, 1.0f, 3.0f, 0.0f, 0.5f, -14.0f),
    };
    return scene;
}

std::vector<SceneryInstance> play_scenery() {
    std::vector<SceneryInstance> scenery = {
        scenery_box(14.0f, 2.0f, -16.0f, 3.2f, 2.0f, 2.4f, 0.78f, 0.80f, 0.84f),
        scenery_box(14.0f, 4.3f, -16.0f, 3.4f, 0.3f, 2.6f, 0.55f, 0.28f, 0.22f),
        scenery_box(-18.0f, 3.0f, -12.0f, 2.2f, 3.0f, 2.2f, 0.62f, 0.66f, 0.72f),
        scenery_box(8.0f, 0.7f, -10.0f, 2.4f, 0.7f, 1.2f, 0.86f, 0.55f, 0.22f),
    };
    const float spots[][3] = {{-16, 0, -10}, {10, 0, -16}, {-18, 0, 12}, {28, 0, 16}, {34, 0, -14}, {48, 0, 10}};
    for (const auto& spot : spots) {
        scenery.push_back(scenery_box(spot[0], 1.6f, spot[2], 0.35f, 1.6f, 0.35f, 0.42f, 0.26f, 0.14f));
        scenery.push_back(scenery_box(spot[0], 3.6f, spot[2], 1.7f, 1.3f, 1.7f, 0.18f, 0.55f, 0.22f));
        scenery.push_back(scenery_box(spot[0], 4.8f, spot[2], 1.15f, 0.8f, 1.15f, 0.24f, 0.64f, 0.26f));
    }
    return scenery;
}

bool segment_hits_scenery(const float origin[3], const float target[3], const std::vector<SceneBox>& scenery) {
    const float delta[3] = {target[0] - origin[0], target[1] - origin[1], target[2] - origin[2]};
    for (const SceneBox& box : scenery) {
        if (segment_box_entry(origin, delta, box, 0.05f)) {
            return true;
        }
    }
    return false;
}

std::optional<std::string> filter_chat(const std::string& input) {
    std::size_t start = 0;
    while (start < input.size() && std::isspace(static_cast<unsigned char>(input[start]))) {
        ++start;
    }
    std::size_t end = input.size();
    while (end > start && std::isspace(static_cast<unsigned char>(input[end - 1]))) {
        --end;
    }
    if (start == end) {
        return std::nullopt;
    }
    std::string bounded = input.substr(start, std::min(end - start, kMaxChatChars));
    std::string output;
    std::size_t i = 0;
    while (i < bounded.size()) {
        std::size_t token_end = i;
        while (token_end < bounded.size() &&
               std::isalnum(static_cast<unsigned char>(bounded[token_end]))) {
            ++token_end;
        }
        const std::string token = bounded.substr(i, token_end - i);
        std::string lower = token;
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lower == "damn" || lower == "hell" || lower == "crap") {
            output += "####";
        } else {
            output += token;
        }
        i = token_end;
        while (i < bounded.size() && !std::isalnum(static_cast<unsigned char>(bounded[i]))) {
            output.push_back(bounded[i++]);
        }
    }
    return output;
}

FrameProfiler::FrameProfiler(std::size_t capacity) : capacity_(std::max<std::size_t>(capacity, 1)) {
    samples_.assign(capacity_, 0.0f);
}

void FrameProfiler::record(float dt_seconds) {
    if (!std::isfinite(dt_seconds) || dt_seconds < 0.0f) {
        return;
    }
    samples_[next_] = dt_seconds;
    next_ = (next_ + 1) % capacity_;
    if (next_ == 0) {
        filled_ = true;
    }
}

float FrameProfiler::average_fps() const {
    const std::size_t count = filled_ ? capacity_ : next_;
    if (count == 0) {
        return 0.0f;
    }
    float total = 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        total += samples_[i];
    }
    return total <= 0.0f ? 0.0f : static_cast<float>(count) / total;
}

float FrameProfiler::worst_frame_ms() const {
    const std::size_t count = filled_ ? capacity_ : next_;
    float worst = 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        worst = std::max(worst, samples_[i]);
    }
    return worst * 1000.0f;
}

}  // namespace studworks
