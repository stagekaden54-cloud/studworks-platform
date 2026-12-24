#include "studworks/renderer.hpp"

#include "studworks/gl.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace studworks {
namespace {

const char* kSkyVert = R"(#version 330 core
layout(location=0) in vec3 p;
uniform mat4 view_proj;
out vec3 v_dir;
void main(){
  vec4 c = view_proj * vec4(p, 1.0);
  gl_Position = vec4(c.xy, c.w, c.w);
  v_dir = p;
}
)";

const char* kSkyFrag = R"(#version 330 core
in vec3 v_dir;
out vec4 color;
float hash21(vec2 p){ return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
void main(){
  vec3 dir = normalize(v_dir);
  float t = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
  vec3 sky = mix(vec3(0.72, 0.84, 0.98), vec3(0.28, 0.52, 0.92), t);
  vec2 cloud_uv = dir.xz / max(dir.y + 0.28, 0.12);
  vec2 cell = floor(cloud_uv * 3.4);
  vec2 local = fract(cloud_uv * 3.4) - vec2(0.5);
  float puff = hash21(cell);
  float cloud = smoothstep(0.48, 0.12, length(local)) * step(0.62, puff) * smoothstep(0.04, 0.28, dir.y);
  sky = mix(sky, vec3(0.97, 0.98, 1.0), cloud * 0.72);
  color = vec4(sky, 1.0);
}
)";

const char* kGroundVert = R"(#version 330 core
layout(location=0) in vec3 p;
layout(location=1) in vec2 uv;
uniform mat4 view_proj;
out vec2 v_uv;
void main(){
  gl_Position = view_proj * vec4(p, 1.0);
  v_uv = uv;
}
)";

const char* kGroundFrag = R"(#version 330 core
in vec2 v_uv;
out vec4 color;
void main(){
  vec2 cell = fract(v_uv);
  vec2 centered = cell - vec2(0.5);
  float stud = length(centered);
  float stud_mask = 1.0 - smoothstep(0.22, 0.34, stud);
  vec3 grass = vec3(0.22, 0.68, 0.24);
  vec3 stud_col = vec3(0.34, 0.82, 0.32);
  float highlight = smoothstep(0.18, 0.0, length(centered - vec2(-0.08, -0.08)));
  float shade = smoothstep(0.10, 0.30, length(centered - vec2(0.10, 0.10)));
  float edge = min(min(cell.x, 1.0 - cell.x), min(cell.y, 1.0 - cell.y));
  float seam = 1.0 - smoothstep(0.0, 0.03, edge);
  vec3 col = mix(grass, stud_col, stud_mask);
  col = mix(col, vec3(0.55, 0.92, 0.42), highlight * stud_mask * 0.55);
  col = mix(col, grass * 0.72, shade * stud_mask * 0.45);
  col = mix(col, grass * 0.78, seam * 0.55);
  color = vec4(col, 1.0);
}
)";

const char* kLitVert = R"(#version 330 core
layout(location=0) in vec3 p;
layout(location=1) in vec3 n;
uniform mat4 view_proj;
uniform mat4 model;
out vec3 v_n;
void main(){
  gl_Position = view_proj * model * vec4(p, 1.0);
  v_n = mat3(model) * n;
}
)";

const char* kLitFrag = R"(#version 330 core
in vec3 v_n;
uniform vec4 color;
uniform vec3 light_dir;
out vec4 frag;
void main(){
  vec3 n = normalize(v_n);
  float nd = max(dot(n, normalize(light_dir)), 0.0);
  float hemi = 0.22 * (n.y * 0.5 + 0.5);
  float lit = 0.42 + hemi + 0.62 * nd;
  frag = vec4(color.rgb * lit, 1.0);
}
)";

unsigned compile_shader(GLenum type, const char* source, std::string& error) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(shader, 1024, nullptr, log);
        error = log;
        return 0;
    }
    return shader;
}

bool point_in_box(Vec3 point, const SceneBox& box, float pad) {
    return std::fabs(point.x - box.center[0]) <= box.half[0] + pad &&
           std::fabs(point.y - box.center[1]) <= box.half[1] + pad &&
           std::fabs(point.z - box.center[2]) <= box.half[2] + pad;
}

std::optional<float> segment_box_entry(Vec3 origin, Vec3 delta, const SceneBox& box, float pad) {
    float t_min = 0.0f;
    float t_max = 1.0f;
    const float start[3] = {origin.x, origin.y, origin.z};
    const float step[3] = {delta.x, delta.y, delta.z};
    for (int axis = 0; axis < 3; ++axis) {
        const float min = box.center[axis] - box.half[axis] - pad;
        const float max = box.center[axis] + box.half[axis] + pad;
        if (std::fabs(step[axis]) < 1e-6f) {
            if (start[axis] < min || start[axis] > max) {
                return std::nullopt;
            }
            continue;
        }
        float enter = (min - start[axis]) / step[axis];
        float leave = (max - start[axis]) / step[axis];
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

Mat4 swung_part(const Mat4& root, Vec3 pivot, Vec3 center, Vec3 scale, float swing) {
    return root * Mat4::translation(pivot) * Mat4::rotation_x(swing) * Mat4::translation(center - pivot) *
           Mat4::scale(scale);
}

}  // namespace

Vec3 camera_eye(Vec3 focus, float yaw, float pitch, float distance, const std::vector<SceneBox>& scenery) {
    const Vec3 desired{focus.x + std::sin(yaw) * distance, focus.y + 1.8f + pitch * distance * 0.28f,
                       focus.z + std::cos(yaw) * distance};
    const Vec3 delta = desired - focus;
    const float length = std::max(delta.length(), 1e-4f);
    float hit = 1.0f;
    for (const SceneBox& box : scenery) {
        if (point_in_box(focus, box, 0.2f)) {
            continue;
        }
        if (auto entry = segment_box_entry(focus, delta, box, 0.7f)) {
            hit = std::min(hit, *entry);
        }
    }
    Vec3 eye = desired;
    if (hit < 1.0f) {
        const float backed = clampf(hit - 0.8f / length, 0.0f, hit);
        eye = focus + delta * clampf(backed, 0.0f, 1.0f);
    }
    eye.y = std::max(eye.y, 0.8f);
    return eye;
}

void camera_relative_move(float move_x, float move_z, float yaw, float& world_x, float& world_z) {
    const float s = std::sin(yaw);
    const float c = std::cos(yaw);
    world_x = c * move_x + (-s) * (-move_z);
    world_z = (-s) * move_x + (-c) * (-move_z);
    const float length = std::sqrt(world_x * world_x + world_z * world_z);
    if (length > 1.0f) {
        world_x /= length;
        world_z /= length;
    }
}

void movement_from_keys(bool forward, bool back, bool left, bool right, float& move_x, float& move_z) {
    move_x = 0;
    move_z = 0;
    if (right) {
        move_x += 1;
    }
    if (left) {
        move_x -= 1;
    }
    if (back) {
        move_z += 1;
    }
    if (forward) {
        move_z -= 1;
    }
    const float length = std::sqrt(move_x * move_x + move_z * move_z);
    if (length > 1.0f) {
        move_x /= length;
        move_z /= length;
    }
}

unsigned Renderer::compile_program(const char* vs, const char* fs, std::string& error) {
    const unsigned v = compile_shader(GL_VERTEX_SHADER, vs, error);
    const unsigned f = compile_shader(GL_FRAGMENT_SHADER, fs, error);
    if (!v || !f) {
        return 0;
    }
    const unsigned program = glCreateProgram();
    glAttachShader(program, v);
    glAttachShader(program, f);
    glLinkProgram(program);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        error = "shader link failed";
        return 0;
    }
    return program;
}

Renderer::GpuMesh Renderer::upload_mesh(const LoadedMesh& mesh) {
    GpuMesh gpu;
    glGenVertexArrays(1, &gpu.vao);
    glGenBuffers(1, &gpu.vbo);
    glGenBuffers(1, &gpu.ibo);
    glBindVertexArray(gpu.vao);
    glBindBuffer(GL_ARRAY_BUFFER, gpu.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(LitVertex)), mesh.vertices.data(),
                 GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(std::uint32_t)),
                 mesh.indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LitVertex), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(LitVertex), reinterpret_cast<void*>(12));
    gpu.count = static_cast<unsigned>(mesh.indices.size());
    return gpu;
}

bool Renderer::init(const std::string& content_dir, std::string& error) {
    sky_program_ = compile_program(kSkyVert, kSkyFrag, error);
    ground_program_ = compile_program(kGroundVert, kGroundFrag, error);
    lit_program_ = compile_program(kLitVert, kLitFrag, error);
    if (!sky_program_ || !ground_program_ || !lit_program_) {
        return false;
    }

    LoadedMesh sky;
    const float cube[][3] = {{1, -1, -1}, {1, -1, 1}, {1, 1, 1}, {1, -1, -1}, {1, 1, 1}, {1, 1, -1},
                             {-1, -1, 1}, {-1, -1, -1}, {-1, 1, -1}, {-1, -1, 1}, {-1, 1, -1}, {-1, 1, 1},
                             {-1, 1, -1}, {1, 1, -1}, {1, 1, 1}, {-1, 1, -1}, {1, 1, 1}, {-1, 1, 1},
                             {-1, -1, 1}, {1, -1, 1}, {1, -1, -1}, {-1, -1, 1}, {1, -1, -1}, {-1, -1, -1},
                             {1, -1, 1}, {-1, -1, 1}, {-1, 1, 1}, {1, -1, 1}, {-1, 1, 1}, {1, 1, 1},
                             {-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, -1, -1}, {1, 1, -1}, {-1, 1, -1}};
    for (int i = 0; i < 36; ++i) {
        LitVertex v{};
        v.position[0] = cube[i][0];
        v.position[1] = cube[i][1];
        v.position[2] = cube[i][2];
        sky.vertices.push_back(v);
        sky.indices.push_back(static_cast<std::uint32_t>(i));
    }
    sky_ = upload_mesh(sky);

    LoadedMesh ground;
    const float s = 200.0f;
    const float gv[][5] = {{-s, 0, -s, -s, -s}, {s, 0, -s, s, -s}, {s, 0, s, s, s},
                           {-s, 0, -s, -s, -s}, {s, 0, s, s, s}, {-s, 0, s, -s, s}};
    glGenVertexArrays(1, &ground_.vao);
    glGenBuffers(1, &ground_.vbo);
    glBindVertexArray(ground_.vao);
    glBindBuffer(GL_ARRAY_BUFFER, ground_.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(gv), gv, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 20, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 20, reinterpret_cast<void*>(12));
    ground_.count = 6;

    cube_ = upload_mesh(unit_cube());
    head_ = cube_;
    torso_ = cube_;
    LoadedMesh torso_mesh;
    std::string mesh_error;
    if (load_mesh_file(content_dir + "/avatar/torso.mesh", torso_mesh, mesh_error)) {
        torso_ = upload_mesh(torso_mesh);
    }
    scenery_ = play_scenery();
    if (!hud_.init(content_dir, error)) {
        return false;
    }
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    resize(width_, height_);
    return true;
}

void Renderer::resize(int width, int height) {
    width_ = std::max(width, 1);
    height_ = std::max(height, 1);
    glViewport(0, 0, width_, height_);
    if (fbo_) {
        glDeleteFramebuffers(1, &fbo_);
        glDeleteTextures(1, &color_tex_);
        glDeleteRenderbuffers(1, &depth_rb_);
    }
    glGenFramebuffers(1, &fbo_);
    glGenTextures(1, &color_tex_);
    glBindTexture(GL_TEXTURE_2D, color_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width_, height_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenRenderbuffers(1, &depth_rb_);
    glBindRenderbuffer(GL_RENDERBUFFER, depth_rb_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width_, height_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_tex_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_rb_);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::draw_lit(const GpuMesh& mesh, const Mat4& model, const float color[4], const Mat4& view_proj) {
    glUseProgram(lit_program_);
    glUniformMatrix4fv(glGetUniformLocation(lit_program_, "view_proj"), 1, GL_FALSE, view_proj.m);
    glUniformMatrix4fv(glGetUniformLocation(lit_program_, "model"), 1, GL_FALSE, model.m);
    glUniform4fv(glGetUniformLocation(lit_program_, "color"), 1, color);
    const float light[3] = {-0.35f, 0.85f, 0.40f};
    glUniform3fv(glGetUniformLocation(lit_program_, "light_dir"), 1, light);
    glBindVertexArray(mesh.vao);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh.count), GL_UNSIGNED_INT, nullptr);
}

void Renderer::draw(const std::vector<DrawCharacter>& characters, float yaw, float pitch, float distance, float dt,
                    const HudFrame& hud) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClearColor(0.2f, 0.3f, 0.45f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Vec3 focus{0, 3.15f, 0};
    for (const DrawCharacter& character : characters) {
        if (character.is_local) {
            focus = {character.position[0], character.position[1] - 0.85f + 3.15f, character.position[2]};
        }
    }
    std::vector<SceneBox> boxes;
    for (const SceneryInstance& instance : scenery_) {
        boxes.push_back(instance.box);
    }
    const Vec3 eye = camera_eye(focus, yaw, pitch, distance, boxes);
    const Mat4 view = Mat4::look_at(eye, focus, {0, 1, 0});
    const Mat4 proj = Mat4::perspective(50.0f * 3.14159265f / 180.0f, static_cast<float>(width_) / static_cast<float>(height_),
                                        0.1f, 800.0f);
    const Mat4 vp = proj * view;
    Mat4 sky_view = view;
    sky_view.m[12] = sky_view.m[13] = sky_view.m[14] = 0;
    const Mat4 sky_vp = proj * sky_view;

    glDepthMask(GL_FALSE);
    glUseProgram(sky_program_);
    glUniformMatrix4fv(glGetUniformLocation(sky_program_, "view_proj"), 1, GL_FALSE, sky_vp.m);
    glBindVertexArray(sky_.vao);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(sky_.count), GL_UNSIGNED_INT, nullptr);
    glDepthMask(GL_TRUE);

    glUseProgram(ground_program_);
    glUniformMatrix4fv(glGetUniformLocation(ground_program_, "view_proj"), 1, GL_FALSE, vp.m);
    glBindVertexArray(ground_.vao);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    const float view_distance = quality_view_distance(quality_);
    for (const SceneryInstance& instance : scenery_) {
        const Vec3 center{instance.box.center[0], instance.box.center[1], instance.box.center[2]};
        if ((center - focus).length() > view_distance) {
            continue;
        }
        const Mat4 model = Mat4::translation(center) *
                           Mat4::scale({instance.box.half[0], instance.box.half[1], instance.box.half[2]});
        draw_lit(cube_, model, instance.color, vp);
    }

    for (const DrawCharacter& character : characters) {
        const Vec3 feet{character.position[0], character.position[1] - 0.85f, character.position[2]};
        BodyAnim& anim = anims_[character.player_id];
        if (anim.last.length() == 0.0f && anim.phase == 0.0f) {
            anim.last = feet;
        }
        const float step = clampf(dt, 0.0f, 0.1f);
        const Vec3 delta = feet - anim.last;
        anim.last = feet;
        const float horiz = Vec3{delta.x, 0, delta.z}.length();
        const float instant = step > 0 ? horiz / step : 0;
        anim.speed = anim.speed * 0.82f + instant * 0.18f;
        if (horiz > 0.002f) {
            anim.yaw = std::atan2(-delta.x, -delta.z);
        }
        if (anim.speed > 0.35f) {
            anim.phase += step * (8.0f + anim.speed * 0.4f);
        }
        const float jump = (feet.y > 0.12f || (step > 0 && delta.y / step > 1.2f)) ? 1.0f : 0.0f;
        const float swing = jump > 0.5f ? 0.0f : std::sin(anim.phase) * clampf(anim.speed / 6.0f, 0.0f, 1.0f) * 1.05f;
        const Mat4 root = Mat4::translation(feet) * Mat4::rotation_y(anim.yaw);
        const float walk = swing * (1.0f - jump);
        const float shirt[4] = {character.is_local ? 0.16f : 0.22f, character.is_local ? 0.45f : 0.68f,
                                character.is_local ? 0.86f : 0.38f, 1};
        const float pants[4] = {character.is_local ? 0.18f : 0.28f, character.is_local ? 0.42f : 0.32f,
                                character.is_local ? 0.28f : 0.55f, 1};
        const float skin[4] = {0.96f, 0.80f, 0.62f, 1};
        const float face[4] = {0.12f, 0.10f, 0.10f, 1};
        draw_lit(head_, root * Mat4::translation({0, 4.6f, 0}) * Mat4::scale({0.6f, 0.6f, 0.6f}), skin, vp);
        draw_lit(torso_, root * Mat4::translation({0, 3.0f, 0}), shirt, vp);
        draw_lit(cube_, swung_part(root, {-1.5f, 3.5f, 0}, {-1.5f, 3.0f, 0}, {0.5f, 1, 0.5f}, walk - jump * 1.15f), skin,
                 vp);
        draw_lit(cube_, swung_part(root, {1.5f, 3.5f, 0}, {1.5f, 3.0f, 0}, {0.5f, 1, 0.5f}, -walk - jump * 1.15f), skin,
                 vp);
        draw_lit(cube_, swung_part(root, {-0.52f, 1.5f, 0}, {-0.52f, 1.0f, 0}, {0.46f, 1, 0.5f}, -walk - jump * 0.35f),
                 pants, vp);
        draw_lit(cube_, swung_part(root, {0.52f, 1.5f, 0}, {0.52f, 1.0f, 0}, {0.46f, 1, 0.5f}, walk - jump * 0.35f),
                 pants, vp);
        const float shadow[4] = {0.18f, 0.32f, 0.18f, 1};
        draw_lit(cube_, Mat4::translation(feet + Vec3{0, 0.03f, 0}) * Mat4::scale({1.5f, 0.03f, 1.1f}), shadow, vp);
        draw_lit(cube_, root * Mat4::translation({-0.24f, 4.72f, -0.60f}) * Mat4::scale({0.10f, 0.12f, 0.04f}), face, vp);
        draw_lit(cube_, root * Mat4::translation({0.24f, 4.72f, -0.60f}) * Mat4::scale({0.10f, 0.12f, 0.04f}), face, vp);
        draw_lit(cube_, root * Mat4::translation({0.0f, 4.36f, -0.60f}) * Mat4::scale({0.22f, 0.05f, 0.04f}), face, vp);
    }

    hud_.draw(static_cast<float>(width_), static_cast<float>(height_), hud);
}

void Renderer::shutdown() {
    hud_.shutdown();
    auto destroy = [](GpuMesh& mesh) {
        if (mesh.ibo) {
            glDeleteBuffers(1, &mesh.ibo);
        }
        if (mesh.vbo) {
            glDeleteBuffers(1, &mesh.vbo);
        }
        if (mesh.vao) {
            glDeleteVertexArrays(1, &mesh.vao);
        }
        mesh = {};
    };
    destroy(sky_);
    destroy(ground_);
    destroy(cube_);
    if (torso_.vao != cube_.vao) {
        destroy(torso_);
    }
    if (sky_program_) {
        glDeleteProgram(sky_program_);
    }
    if (ground_program_) {
        glDeleteProgram(ground_program_);
    }
    if (lit_program_) {
        glDeleteProgram(lit_program_);
    }
}

}  // namespace studworks
