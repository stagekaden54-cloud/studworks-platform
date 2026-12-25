#include "studworks/platform.hpp"

#include "studworks/gl.hpp"

#include <SDL.h>

#include <cmath>
#include <filesystem>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#ifdef __APPLE__
#include "studworks/ios_support.hpp"
#include <TargetConditionals.h>
#endif

namespace studworks {
namespace {

#if defined(__APPLE__) && TARGET_OS_IPHONE
constexpr bool kIos = true;
#else
constexpr bool kIos = false;
#endif

struct TouchFinger {
    SDL_FingerID id = 0;
    bool active = false;
    enum class Role { None, Stick, Look, Jump, Hud } role = Role::None;
    float x = 0;
    float y = 0;
};

TouchFinger g_fingers[8];
float g_pixel_scale = 1.0f;
int g_draw_w = 1280;
int g_draw_h = 720;

float clampf_local(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void refresh_drawable(SDL_Window* window, InputState& input) {
    int window_w = input.width;
    int window_h = input.height;
    int draw_w = input.width;
    int draw_h = input.height;
    if (window) {
        SDL_GetWindowSize(window, &window_w, &window_h);
        SDL_GL_GetDrawableSize(window, &draw_w, &draw_h);
    }
    g_draw_w = draw_w > 0 ? draw_w : 1;
    g_draw_h = draw_h > 0 ? draw_h : 1;
    g_pixel_scale = window_w > 0 ? static_cast<float>(g_draw_w) / static_cast<float>(window_w) : 1.0f;
    input.width = g_draw_w;
    input.height = g_draw_h;
    input.pixel_scale = g_pixel_scale;
}

void layout_touch(InputState& input) {
    platform_safe_insets(input.safe_left, input.safe_top, input.safe_right, input.safe_bottom);
    input.safe_left *= g_pixel_scale;
    input.safe_top *= g_pixel_scale;
    input.safe_right *= g_pixel_scale;
    input.safe_bottom *= g_pixel_scale;
    input.touch_controls = kIos;
    input.stick_radius = 72.0f * g_pixel_scale;
    input.jump_radius = 46.0f * g_pixel_scale;
    input.stick_cx = input.safe_left + 96.0f * g_pixel_scale;
    input.stick_cy = static_cast<float>(input.height) - input.safe_bottom - 96.0f * g_pixel_scale;
    input.jump_cx = static_cast<float>(input.width) - input.safe_right - 78.0f * g_pixel_scale;
    input.jump_cy = static_cast<float>(input.height) - input.safe_bottom - 150.0f * g_pixel_scale;
    if (input.stick_knob_x == 0 && input.stick_knob_y == 0) {
        input.stick_knob_x = input.stick_cx;
        input.stick_knob_y = input.stick_cy;
    }
}

TouchFinger* find_finger(SDL_FingerID id) {
    for (TouchFinger& finger : g_fingers) {
        if (finger.active && finger.id == id) {
            return &finger;
        }
    }
    return nullptr;
}

TouchFinger* alloc_finger(SDL_FingerID id) {
    if (TouchFinger* existing = find_finger(id)) {
        return existing;
    }
    for (TouchFinger& finger : g_fingers) {
        if (!finger.active) {
            finger = {};
            finger.active = true;
            finger.id = id;
            return &finger;
        }
    }
    return nullptr;
}

bool jump_contains(const InputState& input, float x, float y) {
    const float dx = x - input.jump_cx;
    const float dy = y - input.jump_cy;
    return dx * dx + dy * dy <= input.jump_radius * input.jump_radius;
}

bool stick_contains(const InputState& input, float x, float y) {
    const float dx = x - input.stick_cx;
    const float dy = y - input.stick_cy;
    const float reach = input.stick_radius * 1.35f;
    return dx * dx + dy * dy <= reach * reach;
}

void apply_stick(InputState& input, float x, float y) {
    float dx = x - input.stick_cx;
    float dy = y - input.stick_cy;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length > input.stick_radius && length > 0.0f) {
        dx *= input.stick_radius / length;
        dy *= input.stick_radius / length;
    }
    input.stick_knob_x = input.stick_cx + dx;
    input.stick_knob_y = input.stick_cy + dy;
    touch_stick_vector(dx, dy, input.stick_radius, input.touch_move_x, input.touch_move_z);
}

void refresh_touch_state(InputState& input) {
    input.touch_move_x = 0;
    input.touch_move_z = 0;
    input.touch_jump = false;
    input.stick_knob_x = input.stick_cx;
    input.stick_knob_y = input.stick_cy;
    for (const TouchFinger& finger : g_fingers) {
        if (!finger.active) {
            continue;
        }
        if (finger.role == TouchFinger::Role::Stick) {
            apply_stick(input, finger.x, finger.y);
        } else if (finger.role == TouchFinger::Role::Jump) {
            input.touch_jump = true;
        }
    }
}

}  // namespace

void touch_stick_vector(float dx, float dy, float radius, float& move_x, float& move_z) {
    move_x = 0;
    move_z = 0;
    if (radius <= 0.0f) {
        return;
    }
    move_x = clampf_local(dx / radius, -1.0f, 1.0f);
    move_z = clampf_local(dy / radius, -1.0f, 1.0f);
    const float length = std::sqrt(move_x * move_x + move_z * move_z);
    if (length < 0.18f) {
        move_x = 0;
        move_z = 0;
        return;
    }
    if (length > 1.0f) {
        move_x /= length;
        move_z /= length;
    }
}

void platform_safe_insets(float& left, float& top, float& right, float& bottom) {
#ifdef __APPLE__
    ios_safe_insets(left, top, right, bottom);
#else
    left = top = right = bottom = 0;
#endif
}

bool Platform::create(const std::string& title, int width, int height, std::string& error) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER) != 0) {
        error = SDL_GetError();
        return false;
    }
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
#ifdef STUDWORKS_GLES
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (kIos) {
        flags |= SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS;
    }
    window_ = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height, flags);
    if (!window_) {
        error = SDL_GetError();
        return false;
    }
    gl_context_ = SDL_GL_CreateContext(window_);
    if (!gl_context_) {
        error = SDL_GetError();
        return false;
    }
    SDL_GL_SetSwapInterval(1);
    if (!kIos) {
        SDL_StartTextInput();
    }
    return true;
}

void Platform::destroy() {
    if (gl_context_) {
        SDL_GL_DeleteContext(gl_context_);
        gl_context_ = nullptr;
    }
    if (window_) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    SDL_Quit();
}

void Platform::poll(InputState& input) {
    input.mouse_dx = 0;
    input.mouse_dy = 0;
    input.look_dx = 0;
    input.look_dy = 0;
    input.wheel = 0;
    input.left_pressed = false;
    input.key_escape = false;
    input.key_slash = false;
    input.key_l = false;
    input.key_r = false;
    input.key_enter = false;
    input.key_backspace = false;
    input.key_left = false;
    input.key_right = false;
    input.key_up = false;
    input.key_down = false;
    input.fullscreen_toggle = false;
    input.resized = false;
    input.text.clear();
    refresh_drawable(window_, input);
    layout_touch(input);

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_QUIT:
            case SDL_APP_TERMINATING:
                input.quit = true;
                break;
            case SDL_WINDOWEVENT:
                if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    input.resized = true;
                    refresh_drawable(window_, input);
                    layout_touch(input);
                } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                    input.focused = true;
                } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    input.focused = false;
                }
                break;
            case SDL_MOUSEMOTION:
                input.mouse_dx += static_cast<float>(event.motion.xrel) * g_pixel_scale;
                input.mouse_dy += static_cast<float>(event.motion.yrel) * g_pixel_scale;
                input.mouse_x = static_cast<float>(event.motion.x) * g_pixel_scale;
                input.mouse_y = static_cast<float>(event.motion.y) * g_pixel_scale;
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (event.button.button == SDL_BUTTON_LEFT) {
                    input.left_pressed = true;
                }
                if (event.button.button == SDL_BUTTON_RIGHT) {
                    input.right_down = true;
                }
                input.mouse_x = static_cast<float>(event.button.x) * g_pixel_scale;
                input.mouse_y = static_cast<float>(event.button.y) * g_pixel_scale;
                break;
            case SDL_MOUSEBUTTONUP:
                if (event.button.button == SDL_BUTTON_RIGHT) {
                    input.right_down = false;
                }
                break;
            case SDL_MOUSEWHEEL:
                input.wheel += static_cast<float>(event.wheel.y);
                break;
            case SDL_FINGERDOWN:
            case SDL_FINGERMOTION:
            case SDL_FINGERUP: {
                const float x = event.tfinger.x * static_cast<float>(g_draw_w);
                const float y = event.tfinger.y * static_cast<float>(g_draw_h);
                if (event.type == SDL_FINGERDOWN) {
                    TouchFinger* finger = alloc_finger(event.tfinger.fingerId);
                    if (!finger) {
                        break;
                    }
                    finger->x = x;
                    finger->y = y;
                    input.mouse_x = x;
                    input.mouse_y = y;
                    const bool hud_zone = y <= input.safe_top + 240.0f * g_pixel_scale &&
                                          x <= input.safe_left + 340.0f * g_pixel_scale;
                    const bool stick_zone = x < static_cast<float>(g_draw_w) * 0.45f &&
                                            y > static_cast<float>(g_draw_h) * 0.48f;
                    if (hud_zone) {
                        finger->role = TouchFinger::Role::Hud;
                        input.left_pressed = true;
                    } else if (jump_contains(input, x, y)) {
                        finger->role = TouchFinger::Role::Jump;
                    } else if (stick_contains(input, x, y) || stick_zone) {
                        finger->role = TouchFinger::Role::Stick;
                    } else {
                        finger->role = TouchFinger::Role::Look;
                    }
                } else if (TouchFinger* finger = find_finger(event.tfinger.fingerId)) {
                    if (event.type == SDL_FINGERMOTION) {
                        if (finger->role == TouchFinger::Role::Look) {
                            input.look_dx += x - finger->x;
                            input.look_dy += y - finger->y;
                        }
                        finger->x = x;
                        finger->y = y;
                        input.mouse_x = x;
                        input.mouse_y = y;
                    } else {
                        finger->active = false;
                    }
                }
                refresh_touch_state(input);
                break;
            }
            case SDL_TEXTINPUT:
                input.text += event.text.text;
                break;
            case SDL_KEYDOWN:
                switch (event.key.keysym.scancode) {
                    case SDL_SCANCODE_W:
                        input.key_w = true;
                        break;
                    case SDL_SCANCODE_A:
                        input.key_a = true;
                        break;
                    case SDL_SCANCODE_S:
                        input.key_s = true;
                        break;
                    case SDL_SCANCODE_D:
                        input.key_d = true;
                        break;
                    case SDL_SCANCODE_SPACE:
                        input.key_space = true;
                        break;
                    case SDL_SCANCODE_ESCAPE:
                        input.key_escape = true;
                        break;
                    case SDL_SCANCODE_SLASH:
                        input.key_slash = true;
                        break;
                    case SDL_SCANCODE_L:
                        input.key_l = true;
                        break;
                    case SDL_SCANCODE_R:
                        input.key_r = true;
                        break;
                    case SDL_SCANCODE_RETURN:
                        input.key_enter = true;
                        break;
                    case SDL_SCANCODE_BACKSPACE:
                        input.key_backspace = true;
                        break;
                    case SDL_SCANCODE_LEFT:
                        input.key_left = true;
                        break;
                    case SDL_SCANCODE_RIGHT:
                        input.key_right = true;
                        break;
                    case SDL_SCANCODE_UP:
                        input.key_up = true;
                        break;
                    case SDL_SCANCODE_DOWN:
                        input.key_down = true;
                        break;
                    case SDL_SCANCODE_F11:
                        input.fullscreen_toggle = true;
                        break;
                    default:
                        break;
                }
                break;
            case SDL_KEYUP:
                switch (event.key.keysym.scancode) {
                    case SDL_SCANCODE_W:
                        input.key_w = false;
                        break;
                    case SDL_SCANCODE_A:
                        input.key_a = false;
                        break;
                    case SDL_SCANCODE_S:
                        input.key_s = false;
                        break;
                    case SDL_SCANCODE_D:
                        input.key_d = false;
                        break;
                    case SDL_SCANCODE_SPACE:
                        input.key_space = false;
                        break;
                    default:
                        break;
                }
                break;
            default:
                break;
        }
    }
    refresh_touch_state(input);
}

void Platform::swap() {
    gl_bind_default_framebuffer();
    gl_bind_default_renderbuffer();
    SDL_GL_SwapWindow(window_);
}

void Platform::set_title(const std::string& title) { SDL_SetWindowTitle(window_, title.c_str()); }

void Platform::set_fullscreen(bool enabled) {
    fullscreen_ = enabled;
    SDL_SetWindowFullscreen(window_, enabled ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

void Platform::set_text_input(bool enabled) {
    if (enabled) {
        SDL_StartTextInput();
    } else {
        SDL_StopTextInput();
    }
}

void* Platform::gl_get_proc(const char* name) { return SDL_GL_GetProcAddress(name); }

std::string find_content_dir() {
#if defined(__APPLE__) && TARGET_OS_IPHONE
    if (char* base = SDL_GetBasePath()) {
        const std::filesystem::path bundled = std::filesystem::path(base) / "content";
        SDL_free(base);
        if (std::filesystem::exists(bundled)) {
            return bundled.string();
        }
    }
#endif
    const char* candidates[] = {"content", "../content", "../../content"};
    for (const char* candidate : candidates) {
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
#ifdef _WIN32
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::filesystem::path exe(path);
    const auto beside = exe.parent_path() / "content";
    if (std::filesystem::exists(beside)) {
        return beside.string();
    }
#endif
    return "content";
}

}  // namespace studworks
