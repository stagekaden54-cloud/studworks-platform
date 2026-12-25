#include "studworks/hud.hpp"

#include "studworks/assets.hpp"
#include "studworks/gl.hpp"
#include "studworks/math.hpp"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace studworks {
namespace {

constexpr float kMenuX = 16.0f;
constexpr float kMenuY = 16.0f;
constexpr float kMenuSize = 44.0f;
float g_safe_left = 0;
float g_safe_top = 0;
float g_safe_right = 0;
float g_safe_bottom = 0;
float g_ui_scale = 1.0f;

float ui(float value) { return value * g_ui_scale; }
float menu_x() { return ui(kMenuX) + g_safe_left; }
float menu_y() { return ui(kMenuY) + g_safe_top; }
float menu_size() { return ui(kMenuSize); }
constexpr const char* kFontChars = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_abcdefghijklmnopqrstuvwxyz./:#>-";

const char* kUiVert = R"(layout(location=0) in vec2 pos;
layout(location=1) in vec2 uv;
uniform mat4 view_proj;
uniform vec4 uv_rect;
out vec2 v_uv;
void main(){
  gl_Position = view_proj * vec4(pos, 0.0, 1.0);
  v_uv = uv_rect.xy + uv * (uv_rect.zw - uv_rect.xy);
}
)";

const char* kUiFrag = R"(in vec2 v_uv;
uniform sampler2D tex;
uniform vec4 tint;
out vec4 color;
void main(){
  vec4 c = texture(tex, v_uv) * tint;
  if(c.a < 0.02) discard;
  color = c;
}
)";

unsigned compile(GLenum type, const char* source, std::string& error) {
    const GLuint shader = glCreateShader(type);
    const std::string wrapped = gl_shader_source(source);
    const char* compiled = wrapped.c_str();
    glShaderSource(shader, 1, &compiled, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(shader, 512, nullptr, log);
        error = log;
        return 0;
    }
    return shader;
}

void glyph_bits(char ch, unsigned char out[7]) {
    const unsigned char blank[7] = {0, 0, 0, 0, 0, 0, 0};
    std::memcpy(out, blank, 7);
    switch (ch) {
        case '0': { const unsigned char b[7] = {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}; std::memcpy(out,b,7);} break;
        case '1': { const unsigned char b[7] = {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}; std::memcpy(out,b,7);} break;
        case '2': { const unsigned char b[7] = {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}; std::memcpy(out,b,7);} break;
        case '3': { const unsigned char b[7] = {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}; std::memcpy(out,b,7);} break;
        case '4': { const unsigned char b[7] = {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}; std::memcpy(out,b,7);} break;
        case '5': { const unsigned char b[7] = {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}; std::memcpy(out,b,7);} break;
        case '6': { const unsigned char b[7] = {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}; std::memcpy(out,b,7);} break;
        case '7': { const unsigned char b[7] = {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}; std::memcpy(out,b,7);} break;
        case '8': { const unsigned char b[7] = {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}; std::memcpy(out,b,7);} break;
        case '9': { const unsigned char b[7] = {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}; std::memcpy(out,b,7);} break;
        case 'A': { const unsigned char b[7] = {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}; std::memcpy(out,b,7);} break;
        case 'B': { const unsigned char b[7] = {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}; std::memcpy(out,b,7);} break;
        case 'C': { const unsigned char b[7] = {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}; std::memcpy(out,b,7);} break;
        case 'D': { const unsigned char b[7] = {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E}; std::memcpy(out,b,7);} break;
        case 'E': { const unsigned char b[7] = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}; std::memcpy(out,b,7);} break;
        case 'F': { const unsigned char b[7] = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}; std::memcpy(out,b,7);} break;
        case 'G': { const unsigned char b[7] = {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}; std::memcpy(out,b,7);} break;
        case 'H': { const unsigned char b[7] = {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}; std::memcpy(out,b,7);} break;
        case 'I': { const unsigned char b[7] = {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}; std::memcpy(out,b,7);} break;
        case 'J': { const unsigned char b[7] = {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}; std::memcpy(out,b,7);} break;
        case 'K': { const unsigned char b[7] = {0x11,0x12,0x14,0x18,0x14,0x12,0x11}; std::memcpy(out,b,7);} break;
        case 'L': { const unsigned char b[7] = {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}; std::memcpy(out,b,7);} break;
        case 'M': { const unsigned char b[7] = {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}; std::memcpy(out,b,7);} break;
        case 'N': { const unsigned char b[7] = {0x11,0x19,0x15,0x13,0x11,0x11,0x11}; std::memcpy(out,b,7);} break;
        case 'O': { const unsigned char b[7] = {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}; std::memcpy(out,b,7);} break;
        case 'P': { const unsigned char b[7] = {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}; std::memcpy(out,b,7);} break;
        case 'Q': { const unsigned char b[7] = {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}; std::memcpy(out,b,7);} break;
        case 'R': { const unsigned char b[7] = {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}; std::memcpy(out,b,7);} break;
        case 'S': { const unsigned char b[7] = {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}; std::memcpy(out,b,7);} break;
        case 'T': { const unsigned char b[7] = {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}; std::memcpy(out,b,7);} break;
        case 'U': { const unsigned char b[7] = {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}; std::memcpy(out,b,7);} break;
        case 'V': { const unsigned char b[7] = {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}; std::memcpy(out,b,7);} break;
        case 'W': { const unsigned char b[7] = {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}; std::memcpy(out,b,7);} break;
        case 'X': { const unsigned char b[7] = {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}; std::memcpy(out,b,7);} break;
        case 'Y': { const unsigned char b[7] = {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}; std::memcpy(out,b,7);} break;
        case 'Z': { const unsigned char b[7] = {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}; std::memcpy(out,b,7);} break;
        case 'a': { const unsigned char b[7] = {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F}; std::memcpy(out,b,7);} break;
        case 'b': { const unsigned char b[7] = {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E}; std::memcpy(out,b,7);} break;
        case 'c': { const unsigned char b[7] = {0x00,0x00,0x0E,0x11,0x10,0x11,0x0E}; std::memcpy(out,b,7);} break;
        case 'd': { const unsigned char b[7] = {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F}; std::memcpy(out,b,7);} break;
        case 'e': { const unsigned char b[7] = {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E}; std::memcpy(out,b,7);} break;
        case 'f': { const unsigned char b[7] = {0x06,0x08,0x1C,0x08,0x08,0x08,0x08}; std::memcpy(out,b,7);} break;
        case 'g': { const unsigned char b[7] = {0x00,0x0F,0x11,0x11,0x0F,0x01,0x0E}; std::memcpy(out,b,7);} break;
        case 'h': { const unsigned char b[7] = {0x10,0x10,0x1E,0x11,0x11,0x11,0x11}; std::memcpy(out,b,7);} break;
        case 'i': { const unsigned char b[7] = {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E}; std::memcpy(out,b,7);} break;
        case 'j': { const unsigned char b[7] = {0x02,0x00,0x06,0x02,0x02,0x12,0x0C}; std::memcpy(out,b,7);} break;
        case 'k': { const unsigned char b[7] = {0x10,0x10,0x12,0x14,0x18,0x14,0x12}; std::memcpy(out,b,7);} break;
        case 'l': { const unsigned char b[7] = {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E}; std::memcpy(out,b,7);} break;
        case 'm': { const unsigned char b[7] = {0x00,0x00,0x1A,0x15,0x15,0x15,0x15}; std::memcpy(out,b,7);} break;
        case 'n': { const unsigned char b[7] = {0x00,0x00,0x1E,0x11,0x11,0x11,0x11}; std::memcpy(out,b,7);} break;
        case 'o': { const unsigned char b[7] = {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E}; std::memcpy(out,b,7);} break;
        case 'p': { const unsigned char b[7] = {0x00,0x1E,0x11,0x11,0x1E,0x10,0x10}; std::memcpy(out,b,7);} break;
        case 'q': { const unsigned char b[7] = {0x00,0x0F,0x11,0x11,0x0F,0x01,0x01}; std::memcpy(out,b,7);} break;
        case 'r': { const unsigned char b[7] = {0x00,0x00,0x16,0x19,0x10,0x10,0x10}; std::memcpy(out,b,7);} break;
        case 's': { const unsigned char b[7] = {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E}; std::memcpy(out,b,7);} break;
        case 't': { const unsigned char b[7] = {0x08,0x08,0x1C,0x08,0x08,0x09,0x06}; std::memcpy(out,b,7);} break;
        case 'u': { const unsigned char b[7] = {0x00,0x00,0x11,0x11,0x11,0x13,0x0D}; std::memcpy(out,b,7);} break;
        case 'v': { const unsigned char b[7] = {0x00,0x00,0x11,0x11,0x11,0x0A,0x04}; std::memcpy(out,b,7);} break;
        case 'w': { const unsigned char b[7] = {0x00,0x00,0x11,0x11,0x15,0x15,0x0A}; std::memcpy(out,b,7);} break;
        case 'x': { const unsigned char b[7] = {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11}; std::memcpy(out,b,7);} break;
        case 'y': { const unsigned char b[7] = {0x00,0x11,0x11,0x11,0x0F,0x01,0x0E}; std::memcpy(out,b,7);} break;
        case 'z': { const unsigned char b[7] = {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F}; std::memcpy(out,b,7);} break;
        case '_': { const unsigned char b[7] = {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}; std::memcpy(out,b,7);} break;
        case '.': { const unsigned char b[7] = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}; std::memcpy(out,b,7);} break;
        case '/': { const unsigned char b[7] = {0x01,0x02,0x04,0x04,0x08,0x10,0x10}; std::memcpy(out,b,7);} break;
        case ':': { const unsigned char b[7] = {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}; std::memcpy(out,b,7);} break;
        case '#': { const unsigned char b[7] = {0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A}; std::memcpy(out,b,7);} break;
        case '>': { const unsigned char b[7] = {0x10,0x08,0x04,0x02,0x04,0x08,0x10}; std::memcpy(out,b,7);} break;
        case '-': { const unsigned char b[7] = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}; std::memcpy(out,b,7);} break;
        default: break;
    }
}

}  // namespace

void hud_set_safe_area(float left, float top, float right, float bottom) {
    g_safe_left = left;
    g_safe_top = top;
    g_safe_right = right;
    g_safe_bottom = bottom;
}

void hud_set_scale(float scale) { g_ui_scale = scale > 0.1f ? scale : 1.0f; }

bool menu_button_contains(float x, float y) {
    const float dx = x - (menu_x() + menu_size() * 0.5f);
    const float dy = y - (menu_y() + menu_size() * 0.5f);
    return dx * dx + dy * dy <= (menu_size() * 0.5f) * (menu_size() * 0.5f);
}

bool chat_button_contains(float x, float y) {
    return x >= menu_x() + menu_size() + ui(4.0f) && x <= menu_x() + menu_size() + ui(32.0f) && y >= menu_y() &&
           y <= menu_y() + menu_size();
}

MenuTab menu_tab_at(float x, float y) {
    const float panel_y = menu_y() + menu_size() + ui(8.0f);
    if (y < panel_y || y > panel_y + ui(28.0f) || x < menu_x() || x > menu_x() + ui(280.0f)) {
        return MenuTab::Players;
    }
    const float local = x - menu_x();
    if (local < ui(90.0f)) {
        return MenuTab::Players;
    }
    if (local < ui(180.0f)) {
        return MenuTab::Settings;
    }
    return MenuTab::Controls;
}

bool settings_quality_contains(float x, float y) {
    const float panel_y = menu_y() + menu_size() + ui(8.0f);
    return x >= menu_x() && x <= menu_x() + ui(280.0f) && y >= panel_y + ui(36.0f) && y <= panel_y + ui(64.0f);
}

bool settings_fps_contains(float x, float y) {
    const float panel_y = menu_y() + menu_size() + ui(8.0f);
    return x >= menu_x() && x <= menu_x() + ui(280.0f) && y >= panel_y + ui(64.0f) && y <= panel_y + ui(92.0f);
}

unsigned Hud::upload_rgba(int w, int h, const unsigned char* pixels) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

bool Hud::init(const std::string& content_dir, std::string& error) {
    const unsigned vs = compile(GL_VERTEX_SHADER, kUiVert, error);
    const unsigned fs = compile(GL_FRAGMENT_SHADER, kUiFrag, error);
    if (!vs || !fs) {
        return false;
    }
    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        error = "UI shader link failed";
        return false;
    }
    const float quad[] = {0, 0, 0, 0, 1, 0, 1, 0, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 1, 0, 1};
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, reinterpret_cast<void*>(8));

    const unsigned char white[16] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
    white_ = upload_rgba(2, 2, white);

    auto load_or_solid = [&](const std::string& path, unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
        ImageAsset image;
        AssetError asset_error;
        if (!content_dir.empty() && load_rgba_file(path, image, asset_error)) {
            return upload_rgba(static_cast<int>(image.width), static_cast<int>(image.height), image.rgba.data());
        }
        const unsigned char pixel[4] = {r, g, b, a};
        std::vector<unsigned char> fill(8 * 8 * 4);
        for (int i = 0; i < 64; ++i) {
            std::memcpy(fill.data() + i * 4, pixel, 4);
        }
        return upload_rgba(8, 8, fill.data());
    };
    const std::string ui = content_dir + "/textures/ui/";
    health_left_ = load_or_solid(ui + "Health-BKG-Left-Cap.png", 40, 40, 40, 220);
    health_center_ = load_or_solid(ui + "Health-BKG-Center.png", 40, 40, 40, 220);
    health_right_ = load_or_solid(ui + "Health-BKG-Right-Cap.png", 40, 40, 40, 220);
    backpack_ = load_or_solid(ui + "Backpack/Backpack.png", 200, 180, 60, 255);

    const int cols = 16;
    const int glyph_w = 6;
    const int glyph_h = 8;
    const int count = static_cast<int>(std::strlen(kFontChars));
    const int rows = (count + cols - 1) / cols;
    atlas_w_ = cols * glyph_w;
    atlas_h_ = rows * glyph_h;
    std::vector<unsigned char> atlas(static_cast<std::size_t>(atlas_w_ * atlas_h_ * 4), 0);
    for (int index = 0; index < count; ++index) {
        unsigned char bits[7];
        glyph_bits(kFontChars[index], bits);
        const int col = index % cols;
        const int row = index / cols;
        for (int y = 0; y < 7; ++y) {
            for (int x = 0; x < 5; ++x) {
                if (bits[y] & (1 << (4 - x))) {
                    const int px = col * glyph_w + x;
                    const int py = row * glyph_h + y;
                    unsigned char* p = atlas.data() + (py * atlas_w_ + px) * 4;
                    p[0] = p[1] = p[2] = p[3] = 255;
                }
            }
        }
    }
    font_ = upload_rgba(atlas_w_, atlas_h_, atlas.data());

    std::vector<unsigned char> circle(64 * 64 * 4, 0);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            const float dx = static_cast<float>(x) - 31.5f;
            const float dy = static_cast<float>(y) - 31.5f;
            const float dist = std::sqrt(dx * dx + dy * dy);
            unsigned char alpha = 0;
            if (dist <= 29.5f) {
                alpha = 255;
            } else if (dist <= 30.5f) {
                alpha = static_cast<unsigned char>((30.5f - dist) * 255.0f);
            }
            unsigned char* p = circle.data() + (y * 64 + x) * 4;
            p[3] = alpha;
        }
    }
    circle_ = upload_rgba(64, 64, circle.data());
    return true;
}

void Hud::shutdown() {
    if (program_) {
        glDeleteProgram(program_);
    }
    if (vbo_) {
        glDeleteBuffers(1, &vbo_);
    }
    if (vao_) {
        glDeleteVertexArrays(1, &vao_);
    }
    GLuint textures[] = {white_, health_left_, health_center_, health_right_, backpack_, font_, circle_};
    glDeleteTextures(7, textures);
    program_ = vao_ = vbo_ = 0;
}

void Hud::draw_sprite(unsigned texture, float x, float y, float w, float h, float screen_w, float screen_h,
                      const float tint[4], const float uv[4]) {
    const Mat4 proj = Mat4::ortho(0, screen_w, screen_h, 0);
    Mat4 model = Mat4::translation({x, y, 0});
    model = model * Mat4::scale({w, h, 1});
    const Mat4 mvp = proj * model;
    glUseProgram(program_);
    glUniformMatrix4fv(glGetUniformLocation(program_, "view_proj"), 1, GL_FALSE, mvp.m);
    glUniform4fv(glGetUniformLocation(program_, "tint"), 1, tint);
    glUniform4fv(glGetUniformLocation(program_, "uv_rect"), 1, uv);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glUniform1i(glGetUniformLocation(program_, "tex"), 0);
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void Hud::draw_text(const std::string& text, float x, float y, float scale, float screen_w, float screen_h) {
    const float tint[4] = {1, 1, 1, 1};
    for (char ch : text) {
        const char* found = std::strchr(kFontChars, ch);
        if (found) {
            const int index = static_cast<int>(found - kFontChars);
            const int col = index % 16;
            const int row = index / 16;
            const float uv[4] = {static_cast<float>(col * 6) / static_cast<float>(atlas_w_),
                                 static_cast<float>(row * 8) / static_cast<float>(atlas_h_),
                                 static_cast<float>(col * 6 + 5) / static_cast<float>(atlas_w_),
                                 static_cast<float>(row * 8 + 7) / static_cast<float>(atlas_h_)};
            draw_sprite(font_, x, y, 6.0f * scale, 8.0f * scale, screen_w, screen_h, tint, uv);
        }
        x += 6.0f * scale;
    }
}

void Hud::draw(float screen_w, float screen_h, const HudFrame& frame) {
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const float white[4] = {1, 1, 1, 1};
    const float uv[4] = {0, 0, 1, 1};
    const float bar_w = ui(220.0f);
    const float bar_h = ui(22.0f);
    const float x0 = frame.show_menu ? menu_x() + menu_size() + ui(12.0f) : ui(16.0f) + g_safe_left;
    const float y0 = menu_y();
    draw_sprite(health_left_, x0, y0, ui(12), bar_h, screen_w, screen_h, white, uv);
    draw_sprite(health_center_, x0 + ui(12), y0, bar_w - ui(24), bar_h, screen_w, screen_h, white, uv);
    draw_sprite(health_right_, x0 + bar_w - ui(12), y0, ui(12), bar_h, screen_w, screen_h, white, uv);
    const float health = clampf(frame.health, 0.0f, 1.0f);
    const float fill[4] = {1.0f - health * 0.2f, 0.25f + health * 0.75f, 0.2f, 0.95f};
    if (health > 0.01f) {
        draw_sprite(white_, x0 + ui(3), y0 + ui(3), (bar_w - ui(6)) * health, bar_h - ui(6), screen_w, screen_h, fill, uv);
    }
    const float backpack_y =
        frame.touch_controls ? screen_h - g_safe_bottom - ui(220.0f) : screen_h - g_safe_bottom - ui(64.0f);
    draw_sprite(backpack_, screen_w - g_safe_right - ui(64.0f), backpack_y, ui(48), ui(48), screen_w, screen_h, white, uv);
    if (frame.show_menu) {
        const float circle_tint[4] = {0, 0, 0, 1};
        draw_sprite(circle_, menu_x(), menu_y(), menu_size(), menu_size(), screen_w, screen_h, circle_tint, uv);
        draw_text("S", menu_x() + ui(14.5f), menu_y() + ui(11.5f), 3.0f * g_ui_scale, screen_w, screen_h);
        draw_text("/", menu_x() + menu_size() + ui(10.0f), menu_y() + ui(12.0f), 2.4f * g_ui_scale, screen_w, screen_h);
        if (frame.menu_open) {
            const float panel[4] = {0.07f, 0.07f, 0.07f, 0.86f};
            draw_sprite(white_, menu_x(), menu_y() + menu_size() + ui(8.0f), ui(280), ui(180), screen_w, screen_h, panel,
                        uv);
            draw_text("Players  Settings  Controls", menu_x() + ui(12), menu_y() + menu_size() + ui(18), 1.6f * g_ui_scale,
                      screen_w, screen_h);
            if (frame.menu_tab == MenuTab::Players) {
                if (!frame.roster || frame.roster->empty()) {
                    draw_text("Waiting", menu_x() + ui(12), menu_y() + menu_size() + ui(48), 2.0f * g_ui_scale, screen_w,
                              screen_h);
                } else {
                    float y = menu_y() + menu_size() + ui(48);
                    for (const HudRosterRow& row : *frame.roster) {
                        std::string line = row.username;
                        if (row.badge == HudPlatformBadge::Windows) {
                            line += " Win";
                        } else if (row.badge == HudPlatformBadge::Ios) {
                            line += " iOS";
                        }
                        draw_text(line, menu_x() + ui(12), y, 2.0f * g_ui_scale, screen_w, screen_h);
                        y += ui(22);
                    }
                }
            } else if (frame.menu_tab == MenuTab::Settings) {
                draw_text(std::string("Quality ") + frame.quality_label, menu_x() + ui(12),
                          menu_y() + menu_size() + ui(48), 2.0f * g_ui_scale, screen_w, screen_h);
                draw_text("FPS " + std::to_string(frame.fps_cap), menu_x() + ui(12), menu_y() + menu_size() + ui(76),
                          2.0f * g_ui_scale, screen_w, screen_h);
                draw_text("Leave L  Reset R", menu_x() + ui(12), menu_y() + menu_size() + ui(104), 2.0f * g_ui_scale,
                          screen_w, screen_h);
            } else {
                const char* controls = frame.touch_controls ? "Stick look jump tap" : "WASD Space RMB wheel";
                draw_text(controls, menu_x() + ui(12), menu_y() + menu_size() + ui(48), 2.0f * g_ui_scale, screen_w,
                          screen_h);
            }
        }
        if (frame.chat_open) {
            const float chat_y = screen_h - g_safe_bottom - ui(180.0f);
            const float panel[4] = {0.07f, 0.07f, 0.07f, 0.85f};
            draw_sprite(white_, menu_x(), chat_y, ui(360), ui(150), screen_w, screen_h, panel, uv);
            if (frame.chat_lines) {
                float y = chat_y + ui(8);
                const auto& lines = *frame.chat_lines;
                const std::size_t start = lines.size() > 5 ? lines.size() - 5 : 0;
                for (std::size_t i = start; i < lines.size(); ++i) {
                    draw_text(lines[i], menu_x() + ui(8), y, 1.6f * g_ui_scale, screen_w, screen_h);
                    y += ui(20);
                }
            }
            draw_text(std::string("> ") + frame.chat_draft, menu_x() + ui(8), chat_y + ui(120), 1.6f * g_ui_scale,
                      screen_w, screen_h);
        }
    }
    if (frame.touch_controls) {
        const float stick_tint[4] = {0.05f, 0.05f, 0.05f, 0.45f};
        const float knob_tint[4] = {0.92f, 0.92f, 0.92f, 0.8f};
        const float jump_tint[4] = {frame.jump_down ? 0.95f : 0.15f, frame.jump_down ? 0.82f : 0.18f, 0.22f, 0.72f};
        draw_sprite(circle_, frame.stick_cx - frame.stick_radius, frame.stick_cy - frame.stick_radius,
                    frame.stick_radius * 2.0f, frame.stick_radius * 2.0f, screen_w, screen_h, stick_tint, uv);
        const float knob = frame.stick_radius * 0.46f;
        draw_sprite(circle_, frame.stick_knob_x - knob, frame.stick_knob_y - knob, knob * 2.0f, knob * 2.0f, screen_w,
                    screen_h, knob_tint, uv);
        draw_sprite(circle_, frame.jump_cx - frame.jump_radius, frame.jump_cy - frame.jump_radius,
                    frame.jump_radius * 2.0f, frame.jump_radius * 2.0f, screen_w, screen_h, jump_tint, uv);
        draw_text("JMP", frame.jump_cx - ui(16.0f), frame.jump_cy - ui(8.0f), 2.0f * g_ui_scale, screen_w, screen_h);
    }
    glEnable(GL_DEPTH_TEST);
}

}  // namespace studworks
