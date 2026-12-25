#include "studworks/app.hpp"

#include "studworks/audio.hpp"
#include "studworks/core.hpp"
#include "studworks/game_net.hpp"
#include "studworks/gl.hpp"
#include "studworks/http.hpp"
#include "studworks/hud.hpp"
#include "studworks/platform.hpp"
#include "studworks/protocol.hpp"
#include "studworks/renderer.hpp"

#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

namespace studworks {
namespace {

void apply_outbound(Session& session, ClientView& view, PlayerId local) {
    for (const auto& item : session.drain_outbound()) {
        if (!item.first || *item.first == local) {
            view.apply(item.second);
        }
    }
}

std::vector<DrawCharacter> characters_from_view(const ClientView& view) {
    std::vector<DrawCharacter> characters;
    for (const VisibleCharacter& character : view.characters()) {
        DrawCharacter draw;
        draw.player_id = character.player_id.get();
        draw.position[0] = character.transform.position[0];
        draw.position[1] = character.transform.position[1];
        draw.position[2] = character.transform.position[2];
        draw.is_local = view.local_player && character.player_id == *view.local_player;
        characters.push_back(draw);
    }
    return characters;
}

std::vector<HudRosterRow> roster_from_view(const ClientView& view) {
    std::vector<HudRosterRow> rows;
    for (const RosterEntry& entry : view.roster) {
        HudRosterRow row;
        row.username = entry.username;
        row.badge = entry.platform == ClientPlatform::Windows
                        ? HudPlatformBadge::Windows
                        : (entry.platform == ClientPlatform::Ios ? HudPlatformBadge::Ios : HudPlatformBadge::None);
        rows.push_back(row);
    }
    return rows;
}

int run_play_loop(bool networked, GameClient* client, Session* local_session, PlayerId local) {
    Platform platform;
    std::string error;
    if (!platform.create("Studworks", 1280, 720, error)) {
        std::cerr << "window failed: " << error << "\n";
        return 1;
    }
    if (!load_gl([](const char* name) { return SDL_GL_GetProcAddress(name); })) {
        std::cerr << "OpenGL loader failed for " << gl_error_string() << "\n";
        return 1;
    }
    Renderer renderer;
    const std::string content = find_content_dir();
    if (!renderer.init(content, error)) {
        std::cerr << "renderer failed: " << error << "\n";
        return 1;
    }
    AudioEngine audio = AudioEngine::with_device();
    if (!audio.has_device()) {
        std::cerr << "audio: " << audio.last_error() << "\n";
        audio = AudioEngine::silent();
    } else {
        audio.play_music();
    }

    InputState input;
    input.width = 1280;
    input.height = 720;
    int draw_w = 1280;
    int draw_h = 720;
    SDL_GL_GetDrawableSize(platform.window(), &draw_w, &draw_h);
    input.width = draw_w;
    input.height = draw_h;
    renderer.resize(input.width, input.height);
    ClientView view;
    float yaw = 0.0f;
    float pitch = -0.18f;
    float distance = 12.0f;
    bool menu_open = false;
    MenuTab menu_tab = MenuTab::Players;
    bool chat_open = false;
    std::string chat_draft;
    QualityPreset quality = QualityPreset::High;
    std::uint32_t fps_cap = 60;
    bool jump_was_down = false;
    bool chat_was_open = false;
    auto last = std::chrono::steady_clock::now();
    float tick_accum = 0.0f;
    std::string status = networked ? "Connecting" : "Playing";

    if (local_session) {
        ClientMessage join;
        join.kind = ClientMessage::Kind::Join;
        join.username = "Local";
        join.platform = current_platform();
        local_session->handle(local, join);
        ClientMessage request;
        request.kind = ClientMessage::Kind::RequestCharacter;
        local_session->handle(local, request);
        apply_outbound(*local_session, view, local);
    }

    while (!input.quit) {
        platform.poll(input);
        if (input.resized) {
            renderer.resize(input.width, input.height);
        }
        if (input.fullscreen_toggle) {
            platform.set_fullscreen(!platform.fullscreen());
        }
        hud_set_safe_area(input.safe_left, input.safe_top, input.safe_right, input.safe_bottom);
        hud_set_scale(input.pixel_scale);
        if (input.right_down) {
            yaw -= input.mouse_dx * 0.005f;
            pitch = clampf(pitch - input.mouse_dy * 0.004f, -1.15f, 0.45f);
        }
        if (input.touch_controls && (input.look_dx != 0.0f || input.look_dy != 0.0f)) {
            yaw -= input.look_dx * 0.005f;
            pitch = clampf(pitch - input.look_dy * 0.004f, -1.15f, 0.45f);
        }
        if (input.left_pressed) {
            if (menu_button_contains(input.mouse_x, input.mouse_y)) {
                menu_open = !menu_open;
                audio.play(SoundId::UiClick);
            } else if (chat_button_contains(input.mouse_x, input.mouse_y)) {
                chat_open = !chat_open;
            } else if (menu_open) {
                const float panel_y = input.safe_top + (16.0f + 44.0f + 8.0f) * input.pixel_scale;
                if (input.mouse_y >= panel_y && input.mouse_y <= panel_y + 28.0f) {
                    menu_tab = menu_tab_at(input.mouse_x, input.mouse_y);
                } else if (menu_tab == MenuTab::Settings && settings_quality_contains(input.mouse_x, input.mouse_y)) {
                    quality = quality_next(quality);
                    renderer.set_quality(quality);
                } else if (menu_tab == MenuTab::Settings && settings_fps_contains(input.mouse_x, input.mouse_y)) {
                    fps_cap = next_fps_cap(fps_cap);
                }
            }
        }
        if (chat_open) {
            if (input.key_escape) {
                chat_open = false;
            }
            if (input.key_backspace && !chat_draft.empty()) {
                chat_draft.pop_back();
            }
            for (char ch : input.text) {
                if (chat_draft.size() < kMaxChatChars && static_cast<unsigned char>(ch) >= 32) {
                    chat_draft.push_back(ch);
                }
            }
            if (input.key_enter) {
                if (!chat_draft.empty()) {
                    if (client) {
                        ClientMessage chat;
                        chat.kind = ClientMessage::Kind::Chat;
                        chat.text = chat_draft;
                        client->send(chat);
                    } else if (local_session) {
                        ClientMessage chat;
                        chat.kind = ClientMessage::Kind::Chat;
                        chat.text = chat_draft;
                        local_session->handle(local, chat);
                    }
                }
                chat_draft.clear();
                chat_open = false;
            }
        } else {
            if (input.key_escape) {
                menu_open = !menu_open;
            }
            if (input.key_slash) {
                chat_open = true;
            }
            if (input.key_l) {
                input.quit = true;
            }
            if (input.key_r) {
                if (client) {
                    ClientMessage reset;
                    reset.kind = ClientMessage::Kind::ResetCharacter;
                    client->send(reset);
                } else if (local_session) {
                    ClientMessage reset;
                    reset.kind = ClientMessage::Kind::ResetCharacter;
                    local_session->handle(local, reset);
                }
            }
            if (input.key_left) {
                yaw += 0.05f;
            }
            if (input.key_right) {
                yaw -= 0.05f;
            }
            if (input.key_up) {
                pitch = clampf(pitch + 0.04f, -1.4f, 1.4f);
            }
            if (input.key_down) {
                pitch = clampf(pitch - 0.04f, -1.4f, 1.4f);
            }
        }
        if (chat_open != chat_was_open) {
            if (input.touch_controls) {
                platform.set_text_input(chat_open);
            }
            chat_was_open = chat_open;
        }
        if (menu_open) {
            if (input.wheel < 0) {
                // roster scroll reserved
            }
        } else if (input.wheel != 0.0f) {
            distance = clampf(distance - input.wheel * 1.4f, 5.0f, 32.0f);
        }

        float move_x = 0;
        float move_z = 0;
        movement_from_keys(input.key_w, input.key_s, input.key_a, input.key_d, move_x, move_z);
        if (input.touch_controls && (input.touch_move_x != 0.0f || input.touch_move_z != 0.0f)) {
            move_x = input.touch_move_x;
            move_z = input.touch_move_z;
        }
        float world_x = 0;
        float world_z = 0;
        camera_relative_move(move_x, move_z, yaw, world_x, world_z);
        const bool jump_down = input.key_space || input.touch_jump;
        const bool jump = jump_down && !jump_was_down;
        if (jump) {
            audio.play(SoundId::Jump);
        }
        jump_was_down = jump_down;

        const auto now = std::chrono::steady_clock::now();
        const float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        tick_accum += dt;

        ClientMessage input_message;
        input_message.kind = ClientMessage::Kind::Input;
        input_message.move_x = world_x;
        input_message.move_z = world_z;
        input_message.jump = jump;
        if (client) {
            if (tick_accum >= 0.05f) {
                client->send(input_message);
                tick_accum = 0;
            }
            client->poll(view, status);
        } else if (local_session) {
            local_session->handle(local, input_message);
            while (tick_accum >= 0.05f) {
                local_session->tick(0.05f);
                tick_accum -= 0.05f;
            }
            apply_outbound(*local_session, view, local);
        }

        auto roster = roster_from_view(view);
        HudFrame hud;
        hud.show_menu = true;
        hud.menu_open = menu_open;
        hud.menu_tab = menu_tab;
        hud.roster = &roster;
        hud.chat_open = chat_open;
        hud.chat_lines = &view.chat;
        hud.chat_draft = chat_draft.c_str();
        hud.quality_label = quality_label(quality);
        hud.fps_cap = fps_cap;
        hud.touch_controls = input.touch_controls;
        hud.stick_cx = input.stick_cx;
        hud.stick_cy = input.stick_cy;
        hud.stick_radius = input.stick_radius;
        hud.stick_knob_x = input.stick_knob_x;
        hud.stick_knob_y = input.stick_knob_y;
        hud.jump_cx = input.jump_cx;
        hud.jump_cy = input.jump_cy;
        hud.jump_radius = input.jump_radius;
        hud.jump_down = input.touch_jump;
        renderer.draw(characters_from_view(view), yaw, pitch, distance, dt, hud);
        platform.set_title("Studworks — " + status);
        platform.swap();
        audio.update();

        const float budget = 1.0f / static_cast<float>(std::max(fps_cap, 1u));
        if (dt < budget) {
            std::this_thread::sleep_for(std::chrono::duration<float>(budget - dt));
        }
    }

    audio.stop_music();
    renderer.shutdown();
    platform.destroy();
    return 0;
}

}  // namespace

int run_headless() {
    std::cout << "Studworks headless loopback client\n";
    Session session;
    ClientView view;
    auto local = PlayerId::make(1);
    ClientMessage join;
    join.kind = ClientMessage::Kind::Join;
    join.username = "Local";
    join.platform = current_platform();
    session.handle(*local, join);
    ClientMessage request;
    request.kind = ClientMessage::Kind::RequestCharacter;
    session.handle(*local, request);
    apply_outbound(session, view, *local);
    std::cout << "local_player=" << (view.local_player ? view.local_player->get() : 0) << " parts=" << view.parts.size()
              << "\n";
    ClientMessage input;
    input.kind = ClientMessage::Kind::Input;
    input.move_x = 1;
    session.handle(*local, input);
    session.tick(0.05f);
    apply_outbound(session, view, *local);
    std::cout << "after input/tick: parts=" << view.parts.size() << "\nDone.\n";
    return 0;
}

int run_windowed_local() {
    Session session;
    return run_play_loop(false, nullptr, &session, *PlayerId::make(1));
}

int run_join(const std::string& host, int port, const std::string& username) {
    const char* token = std::getenv("STUDWORKS_JOIN_TOKEN");
    if (!token) {
        std::cerr << "set STUDWORKS_JOIN_TOKEN to the server's shared join token\n";
        return 1;
    }
    GameClient client;
    std::string error;
    if (!client.connect_to(host, port, username, token, error)) {
        std::cerr << error << "\n";
        return 1;
    }
    const int result = run_play_loop(true, &client, nullptr, *PlayerId::make(1));
    client.close();
    return result;
}

int run_join_smoke(const std::string& host, int port, const std::string& username) {
    const char* token = std::getenv("STUDWORKS_JOIN_TOKEN");
    if (!token) {
        std::cerr << "set STUDWORKS_JOIN_TOKEN\n";
        return 1;
    }
    GameClient client;
    std::string error;
    if (!client.connect_to(host, port, username, token, error)) {
        std::cerr << error << "\n";
        return 1;
    }
    ClientView view;
    std::string status;
    for (int i = 0; i < 20; ++i) {
        ClientMessage input;
        input.kind = ClientMessage::Kind::Input;
        input.move_x = 1;
        client.send(input);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        client.poll(view, status);
    }
    const auto* local = view.local_character();
    std::cout << "join smoke status=" << status << " parts=" << view.parts.size();
    if (local) {
        std::cout << " x=" << local->transform.position[0] << " y=" << local->transform.position[1];
    }
    std::cout << "\n";
    const bool ok = local != nullptr;
    client.close();
    return ok ? 0 : 1;
}

int run_http_get(const std::string& url) {
    HttpClient client;
    const HttpResponse response = client.get(url);
    if (!response.error.empty()) {
        std::cerr << response.error << "\n";
        return 1;
    }
    std::cout << "status=" << response.status << " bytes=" << response.body.size() << "\n";
    return response.status > 0 ? 0 : 1;
}

int run_studio_headless() {
    Engine engine;
    starter_place().spawn_into(engine.world());
    std::cout << "Studworks Studio Starter Place\nparts=" << engine.world().part_count() << "\n";
    engine.world().for_each([](Entity, const Part& part, const Transform& transform) {
        std::cout << "explorer name=" << part.name() << " anchored=" << part.is_anchored()
                  << " pos=" << transform.position[0] << "," << transform.position[1] << "," << transform.position[2]
                  << "\n";
    });
    return 0;
}

}  // namespace studworks
