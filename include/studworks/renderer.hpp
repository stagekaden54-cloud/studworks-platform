#pragma once

#include "studworks/core.hpp"
#include "studworks/hud.hpp"
#include "studworks/math.hpp"
#include "studworks/mesh.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace studworks {

struct DrawCharacter {
    std::uint64_t player_id = 0;
    float position[3] = {0, 2, 0};
    bool is_local = false;
};

class Renderer {
public:
    bool init(const std::string& content_dir, std::string& error);
    void shutdown();
    void resize(int width, int height);
    void set_quality(QualityPreset preset) { quality_ = preset; }
    void draw(const std::vector<DrawCharacter>& characters, float yaw, float pitch, float distance, float dt,
              const HudFrame& hud);

    Hud& hud() { return hud_; }

private:
    struct GpuMesh {
        unsigned vao = 0;
        unsigned vbo = 0;
        unsigned ibo = 0;
        unsigned count = 0;
    };
    struct BodyAnim {
        Vec3 last{};
        float yaw = 0;
        float phase = 0;
        float speed = 0;
    };

    unsigned compile_program(const char* vs, const char* fs, std::string& error);
    GpuMesh upload_mesh(const LoadedMesh& mesh);
    void draw_lit(const GpuMesh& mesh, const Mat4& model, const float color[4], const Mat4& view_proj);

    unsigned sky_program_ = 0;
    unsigned ground_program_ = 0;
    unsigned lit_program_ = 0;
    GpuMesh sky_;
    GpuMesh ground_;
    GpuMesh cube_;
    GpuMesh head_;
    GpuMesh torso_;
    Hud hud_;
    QualityPreset quality_ = QualityPreset::High;
    int width_ = 1280;
    int height_ = 720;
    unsigned fbo_ = 0;
    unsigned color_tex_ = 0;
    unsigned depth_rb_ = 0;
    std::unordered_map<std::uint64_t, BodyAnim> anims_;
    std::vector<SceneryInstance> scenery_;
};

Vec3 camera_eye(Vec3 focus, float yaw, float pitch, float distance, const std::vector<SceneBox>& scenery);
void camera_relative_move(float move_x, float move_z, float yaw, float& world_x, float& world_z);
void movement_from_keys(bool forward, bool back, bool left, bool right, float& move_x, float& move_z);

}  // namespace studworks
