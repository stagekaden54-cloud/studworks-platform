#include "studworks/assets.hpp"
#include "studworks/audio.hpp"
#include "studworks/core.hpp"
#include "studworks/game_net.hpp"
#include "studworks/http.hpp"
#include "studworks/physics.hpp"
#include "studworks/platform.hpp"
#include "studworks/protocol.hpp"
#include "studworks/renderer.hpp"
#include "studworks/scripting.hpp"
#include "studworks/tls.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <stdlib.h>
#endif

namespace {

int failures = 0;

void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

void set_env(const char* name, const std::string& value) {
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

}  // namespace

int main() {
    using namespace studworks;

    expect(Transform::identity().is_finite(), "default transform is finite");
    Transform bad = Transform::identity();
    bad.position[0] = std::nanf("");
    expect(!bad.is_finite(), "NaN transform is rejected");

    ClassicHitbox boxes[6];
    classic_hitboxes(boxes);
    expect(boxes[0].center[1] > boxes[1].center[1], "head sits above torso");
    const float feet[3] = {6, 0, -2};
    const float torso_point[3] = {6, 3, -2};
    classic_hitboxes_at(feet, boxes);
    expect(hitbox_contains(boxes[1], torso_point), "translated torso contains feet offset");

    expect(quality_view_distance(QualityPreset::Low) < quality_view_distance(QualityPreset::High),
           "quality view distance increases");
    expect(clamp_fps_cap(58) == 60, "fps cap snaps");
    expect(next_fps_cap(60) == 120, "fps cap cycles");

    SceneFile scene = starter_place();
    std::string error;
    auto loaded = SceneFile::from_json(scene.to_json(), &error);
    expect(loaded.has_value() && loaded->parts.size() == 5, "starter place round trips");
    World world;
    expect(starter_place().spawn_into(world) == 5, "starter place spawns");
    expect(world.find_by_name("Baseplate").has_value(), "baseplate exists");

    auto scenery = play_scenery();
    std::vector<SceneBox> scenery_boxes;
    for (const auto& instance : scenery) {
        scenery_boxes.push_back(instance.box);
    }
    const float spawn_a[3] = {0, 3, 0};
    const float spawn_b[3] = {6, 3, 0};
    const float tree_a[3] = {-16, 3.6f, -4};
    const float tree_b[3] = {-16, 3.6f, -16};
    expect(!segment_hits_scenery(spawn_a, spawn_b, scenery_boxes), "spawn LOS is clear");
    expect(segment_hits_scenery(tree_a, tree_b, scenery_boxes), "tree blocks LOS");
    expect(filter_chat("  hello damn world ").value_or("") == "hello #### world", "chat filter masks");
    expect(!filter_chat("   ").has_value(), "empty chat rejected");

    FrameProfiler profiler(4);
    for (int i = 0; i < 4; ++i) {
        profiler.record(1.0f / 60.0f);
    }
    expect(std::fabs(profiler.average_fps() - 60.0f) < 0.1f, "profiler fps");

    PhysicsWorld physics;
    physics.spawn_character(1, Transform::at(0, 5, 0));
    for (int i = 0; i < 120; ++i) {
        physics.step(1.0f / 30.0f);
    }
    auto settled = physics.character_transform(1);
    expect(settled && settled->position[1] < 2.5f && settled->position[1] > 0.2f, "character settles on ground");
    physics.spawn_character(2, Transform::at(0, 2, 0));
    for (int i = 0; i < 30; ++i) {
        physics.set_character_input(2, 1, 0, false);
        physics.step(1.0f / 20.0f);
    }
    auto walked = physics.character_transform(2);
    expect(walked && walked->position[0] > 0.5f, "walk input moves +X");
    const float building_a[3] = {14, 2, -8};
    const float building_b[3] = {14, 2, -24};
    expect(!physics.has_line_of_sight(building_a, building_b), "building blocks LOS");
    expect(physics.has_line_of_sight(spawn_a, spawn_b), "open LOS");

    Session session;
    auto first = *PlayerId::make(1);
    auto second = *PlayerId::make(2);
    ClientMessage join;
    join.kind = ClientMessage::Kind::Join;
    join.username = "First";
    join.platform = ClientPlatform::Windows;
    session.handle(first, join);
    ClientMessage request;
    request.kind = ClientMessage::Kind::RequestCharacter;
    session.handle(first, request);
    session.drain_outbound();
    join.username = "Second";
    join.platform = ClientPlatform::Ios;
    session.handle(second, join);
    bool snapshot = false;
    for (const auto& item : session.drain_outbound()) {
        if (item.second.kind == ServerMessage::Kind::WorldSnapshot) {
            snapshot = true;
        }
    }
    expect(snapshot, "late joiner receives snapshot");

    ClientView view;
    Session play;
    play.handle(first, join);
    play.handle(first, request);
    for (const auto& item : play.drain_outbound()) {
        view.apply(item.second);
    }
    ClientMessage input;
    input.kind = ClientMessage::Kind::Input;
    input.move_x = 1;
    play.handle(first, input);
    for (int i = 0; i < 20; ++i) {
        play.tick(0.05f);
    }
    for (const auto& item : play.drain_outbound()) {
        view.apply(item.second);
    }
    expect(view.local_character() && view.local_character()->transform.position[0] > 0.5f, "session walk replicates");

    join.username = "Local";
    Session chat_session;
    chat_session.handle(first, join);
    ClientMessage chat;
    chat.kind = ClientMessage::Kind::Chat;
    chat.text = "hello damn";
    chat_session.handle(first, chat);
    ClientView chat_view;
    for (const auto& item : chat_session.drain_outbound()) {
        chat_view.apply(item.second);
    }
    expect(!chat_view.chat.empty() && chat_view.chat.back() == "Local: hello ####", "chat is filtered");

    WireEnvelope envelope;
    envelope.from_client = true;
    envelope.client = join;
    const std::string frame = encode_envelope(envelope);
    std::vector<std::uint8_t> buffer(frame.begin(), frame.end());
    auto decoded = try_decode(buffer, &error);
    expect(decoded && decoded->client.username == "Local", "codec round trip");

    RuntimeMesh mesh;
    AssetError asset_error;
    const std::string obj = "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    expect(import_obj_bytes(std::vector<std::uint8_t>(obj.begin(), obj.end()), mesh, asset_error), "obj import");
    expect(!import_obj_bytes(std::vector<std::uint8_t>{'#', '!', '/', 'u'}, mesh, asset_error), "script rejected");

    AudioEngine audio = AudioEngine::silent();
    expect(audio.play(SoundId::Jump), "silent jump plays");
    audio.set_muted(true);
    expect(!audio.play(SoundId::Footstep), "mute blocks playback");

    HttpClient http;
    const HttpResponse bad_url = http.get("not-a-url");
    expect(!bad_url.error.empty(), "invalid URL is rejected");

    float mx = 0, mz = 0;
    movement_from_keys(true, false, false, false, mx, mz);
    expect(mx == 0 && mz == -1, "W maps forward");
    camera_relative_move(0, -1, 0, mx, mz);
    expect(std::fabs(mx) < 1e-5f && std::fabs(mz + 1) < 1e-5f, "forward follows camera");

    LoadedMesh cube = unit_cube();
    expect(cube.vertices.size() == 36 && cube.indices.size() == 36, "unit cube geometry");
    expect(menu_button_contains(38, 38), "menu button hit");
    float stick_x = 0;
    float stick_z = 0;
    touch_stick_vector(0, -72, 72, stick_x, stick_z);
    expect(std::fabs(stick_x) < 1e-5f && stick_z < -0.9f, "touch stick maps up to forward");
    touch_stick_vector(4, 3, 72, stick_x, stick_z);
    expect(stick_x == 0 && stick_z == 0, "touch stick deadzone ignores small motion");

    const std::vector<std::uint8_t> webp = {82,  73,  70,  70,  28, 0, 0, 0, 87, 69, 66, 80, 86, 80, 56, 76, 15, 0,
                                           0,   0,   47,  1,   64, 0, 0, 7, 16, 253, 143, 254, 7,  34, 162, 255, 1, 0};
    ImageAsset webp_image;
    expect(import_image_bytes(webp, webp_image, asset_error), "webp import");
    expect(webp_image.format == ImageFormat::WebP && webp_image.width == 2 && webp_image.height == 2, "webp size");

    ScriptRuntime runtime;
    ScriptError script_error;
    expect(runtime.create(RuntimeConfig{}, script_error), "luau runtime creates");
    World script_world;
    script_world.spawn_part(Part("Spawn", true), Transform::at(1, 2, 3));
    expect(runtime.bind_world(&script_world, ScriptPermissions{}, script_error), "luau binds read-only world");
    ExecutionOutput output;
    expect(runtime.execute("basic", "print('Studworks Luau ready')", output, script_error), "luau print executes");
    expect(!output.logs.empty() && output.logs[0].find("Studworks Luau ready") != std::string::npos, "luau print captured");
    expect(!runtime.execute("syntax", "local =", output, script_error), "luau syntax error");
    expect(runtime.execute("read", "local part = workspace:GetPart(1)\nprint(part:Name())", output, script_error),
           "luau reads part");
    expect(!output.logs.empty() && output.logs[0].find("Spawn") != std::string::npos, "luau part name");
    expect(!runtime.execute("denied", "workspace:GetPart(1):SetAnchored(false)", output, script_error),
           "luau write denied by default");

    ScriptRuntime writer;
    expect(writer.create(RuntimeConfig{}, script_error), "luau writer creates");
    ScriptPermissions write_perms;
    write_perms.can_read_world = true;
    write_perms.can_create_parts = true;
    write_perms.can_modify_parts = true;
    write_perms.max_created_parts = 2;
    expect(writer.bind_world(&script_world, write_perms, script_error), "luau binds writable world");
    expect(writer.execute("write", "workspace:GetPart(1):SetPosition(4, 5, 6)\nworkspace:CreatePart('Crate', true)", output,
                          script_error),
           "luau queues mutations");
    expect(script_world.part_count() == 1, "luau mutations wait for host apply");
    expect(writer.apply_pending(script_error), "luau applies queued commands");
    expect(script_world.part_count() == 2, "luau create part applied");
    const Transform* moved = script_world.transform(*script_world.find_by_name("Spawn"));
    expect(moved && moved->position[0] == 4.0f && moved->position[1] == 5.0f, "luau set position applied");

    RuntimeConfig tight;
    tight.max_interrupts_per_execution = 50;
    ScriptRuntime limited;
    expect(limited.create(tight, script_error), "luau limited runtime");
    expect(!limited.execute("loop", "while true do end", output, script_error), "luau runaway loop stopped");
    RuntimeConfig chatty;
    chatty.max_memory_bytes = 256 * 1024;
    chatty.max_interrupts_per_execution = 100000;
    ScriptRuntime noisy;
    expect(noisy.create(chatty, script_error), "luau output-capped runtime");
    expect(!noisy.execute("spam", "local s = string.rep('x', 256)\nfor i = 1, 2000 do print(s) end", output, script_error),
           "luau print output is capped");

    const auto temp = std::filesystem::temp_directory_path();
    const std::string cert_path = (temp / "studworks-test-cert.pem").string();
    const std::string key_path = (temp / "studworks-test-key.pem").string();
    std::string tls_error;
    expect(tls_write_localhost_identity(cert_path, key_path, tls_error), "localhost TLS identity writes");
    set_env("STUDWORKS_JOIN_TOKEN", "0123456789abcdef0123456789abcdef");
    set_env("STUDWORKS_TLS_CERT_PEM", cert_path);
    set_env("STUDWORKS_TLS_KEY_PEM", key_path);
    set_env("STUDWORKS_TLS_CA_PEM", cert_path);
    set_env("STUDWORKS_TLS_SERVER_NAME", "localhost");
    GameServer server;
    expect(server.start("127.0.0.1", 0, tls_error), "tls game server starts");
    GameClient client;
    bool joined = false;
    for (int attempt = 0; attempt < 20 && !joined; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        std::string join_error;
        joined = client.connect_to("127.0.0.1", server.bound_port(), "TlsPlayer", "0123456789abcdef0123456789abcdef",
                                   join_error);
    }
    expect(joined, "tls client joins");
    ClientView net_view;
    std::string net_status;
    for (int i = 0; i < 40 && !net_view.local_character(); ++i) {
        ClientMessage move;
        move.kind = ClientMessage::Kind::Input;
        move.move_x = 1;
        client.send(move);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        client.poll(net_view, net_status);
    }
    expect(net_view.local_character() != nullptr, "tls session spawns character");
    client.close();
    server.stop();
    std::filesystem::remove(cert_path);
    std::filesystem::remove(key_path);

    AudioEngine device_audio = AudioEngine::with_device();
#ifdef __APPLE__
    expect(device_audio.has_device(), "apple audio device opens");
#endif

    if (failures == 0) {
        std::cout << "all tests passed\n";
        return 0;
    }
    std::cerr << failures << " tests failed\n";
    return 1;
}
