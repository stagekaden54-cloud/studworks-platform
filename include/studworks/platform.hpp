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
};

class Platform {
public:
    bool create(const std::string& title, int width, int height, std::string& error);
    void destroy();
    void poll(InputState& input);
    void swap();
    void set_title(const std::string& title);
    void set_fullscreen(bool enabled);
    bool fullscreen() const { return fullscreen_; }
    SDL_Window* window() const { return window_; }
    void* gl_get_proc(const char* name);

private:
    SDL_Window* window_ = nullptr;
    void* gl_context_ = nullptr;
    bool fullscreen_ = false;
};

std::string find_content_dir();

}  // namespace studworks
