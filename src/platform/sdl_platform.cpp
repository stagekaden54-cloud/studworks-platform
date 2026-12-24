#include "studworks/platform.hpp"

#include <SDL.h>

#include <filesystem>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace studworks {

bool Platform::create(const std::string& title, int width, int height, std::string& error) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER) != 0) {
        error = SDL_GetError();
        return false;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    window_ = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height,
                               SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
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
    SDL_StartTextInput();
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

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_QUIT:
                input.quit = true;
                break;
            case SDL_WINDOWEVENT:
                if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    input.resized = true;
                    input.width = event.window.data1;
                    input.height = event.window.data2;
                } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                    input.focused = true;
                } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    input.focused = false;
                }
                break;
            case SDL_MOUSEMOTION:
                input.mouse_dx += static_cast<float>(event.motion.xrel);
                input.mouse_dy += static_cast<float>(event.motion.yrel);
                input.mouse_x = static_cast<float>(event.motion.x);
                input.mouse_y = static_cast<float>(event.motion.y);
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (event.button.button == SDL_BUTTON_LEFT) {
                    input.left_pressed = true;
                }
                if (event.button.button == SDL_BUTTON_RIGHT) {
                    input.right_down = true;
                }
                input.mouse_x = static_cast<float>(event.button.x);
                input.mouse_y = static_cast<float>(event.button.y);
                break;
            case SDL_MOUSEBUTTONUP:
                if (event.button.button == SDL_BUTTON_RIGHT) {
                    input.right_down = false;
                }
                break;
            case SDL_MOUSEWHEEL:
                input.wheel += static_cast<float>(event.wheel.y);
                break;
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
}

void Platform::swap() { SDL_GL_SwapWindow(window_); }

void Platform::set_title(const std::string& title) { SDL_SetWindowTitle(window_, title.c_str()); }

void Platform::set_fullscreen(bool enabled) {
    fullscreen_ = enabled;
    SDL_SetWindowFullscreen(window_, enabled ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

void* Platform::gl_get_proc(const char* name) { return SDL_GL_GetProcAddress(name); }

std::string find_content_dir() {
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
