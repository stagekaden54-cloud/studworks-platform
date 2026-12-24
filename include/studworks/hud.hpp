#pragma once

#include <string>
#include <vector>

namespace studworks {

enum class HudPlatformBadge { None, Windows, Ios };
enum class MenuTab { Players, Settings, Controls };

struct HudRosterRow {
    std::string username;
    HudPlatformBadge badge = HudPlatformBadge::None;
};

struct HudFrame {
    bool show_menu = true;
    bool menu_open = false;
    MenuTab menu_tab = MenuTab::Players;
    const std::vector<HudRosterRow>* roster = nullptr;
    std::size_t list_scroll = 0;
    bool chat_open = false;
    const std::vector<std::string>* chat_lines = nullptr;
    const char* chat_draft = "";
    const char* quality_label = "High";
    unsigned fps_cap = 60;
    float health = 1.0f;
    bool touch_controls = false;
    float stick_cx = 0;
    float stick_cy = 0;
    float stick_radius = 0;
    float stick_knob_x = 0;
    float stick_knob_y = 0;
    float jump_cx = 0;
    float jump_cy = 0;
    float jump_radius = 0;
    bool jump_down = false;
};

void hud_set_safe_area(float left, float top, float right, float bottom);
void hud_set_scale(float scale);

bool menu_button_contains(float x, float y);
bool chat_button_contains(float x, float y);
MenuTab menu_tab_at(float x, float y);
bool settings_quality_contains(float x, float y);
bool settings_fps_contains(float x, float y);

class Hud {
public:
    bool init(const std::string& content_dir, std::string& error);
    void shutdown();
    void draw(float screen_w, float screen_h, const HudFrame& frame);

private:
    unsigned program_ = 0;
    unsigned vao_ = 0;
    unsigned vbo_ = 0;
    unsigned white_ = 0;
    unsigned health_left_ = 0;
    unsigned health_center_ = 0;
    unsigned health_right_ = 0;
    unsigned backpack_ = 0;
    unsigned font_ = 0;
    unsigned circle_ = 0;
    int atlas_w_ = 0;
    int atlas_h_ = 0;

    unsigned upload_rgba(int w, int h, const unsigned char* pixels);
    void draw_sprite(unsigned texture, float x, float y, float w, float h, float screen_w, float screen_h,
                     const float tint[4], const float uv[4]);
    void draw_text(const std::string& text, float x, float y, float scale, float screen_w, float screen_h);
};

}  // namespace studworks
