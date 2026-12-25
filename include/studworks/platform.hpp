#pragma once

#include <string>

struct SDL_Window;

namespace studworks {

struct InputState {
    bool quit = false;
    bool resized = false;
    int width = 1280;
    int height = 720;
    float mouse_x = 0;
    float mouse_y = 0;
    float mouse_dx = 0;
    float mouse_dy = 0;
    float wheel = 0;
    bool left_pressed = false;
    bool right_down = false;
    bool focused = true;
    bool key_w = false;
    bool key_a = false;
    bool key_s = false;
    bool key_d = false;
    bool key_space = false;
    bool key_escape = false;
    bool key_slash = false;
    bool key_l = false;
    bool key_r = false;
    bool key_enter = false;
    bool key_backspace = false;
    bool key_left = false;
    bool key_right = false;
    bool key_up = false;
    bool key_down = false;
    bool fullscreen_toggle = false;
    std::string text;
    bool touch_controls = false;
    float touch_move_x = 0;
    float touch_move_z = 0;
    bool touch_jump = false;
    float look_dx = 0;
    float look_dy = 0;
    float stick_cx = 0;
    float stick_cy = 0;
    float stick_radius = 0;
    float stick_knob_x = 0;
    float stick_knob_y = 0;
    float jump_cx = 0;
    float jump_cy = 0;
    float jump_radius = 0;
    float safe_left = 0;
    float safe_top = 0;
    float safe_right = 0;
    float safe_bottom = 0;
    float pixel_scale = 1;
};

class Platform {
public:
    bool create(const std::string& title, int width, int height, std::string& error);
    void destroy();
    void poll(InputState& input);
    void swap();
    void set_title(const std::string& title);
    void set_fullscreen(bool enabled);
    void set_text_input(bool enabled);
    bool fullscreen() const { return fullscreen_; }
    SDL_Window* window() const { return window_; }
    void* gl_get_proc(const char* name);

private:
    SDL_Window* window_ = nullptr;
    void* gl_context_ = nullptr;
    bool fullscreen_ = false;
};

std::string find_content_dir();
void touch_stick_vector(float dx, float dy, float radius, float& move_x, float& move_z);
void platform_safe_insets(float& left, float& top, float& right, float& bottom);

}  // namespace studworks
