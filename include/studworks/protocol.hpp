#pragma once

#include "studworks/core.hpp"
#include "studworks/physics.hpp"
#include "studworks/player.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace studworks {

constexpr float kTickHz = 20.0f;
constexpr float kInterestRadius = 120.0f;
constexpr std::uint32_t kMaxInputsPerSec = 30;
constexpr std::uint32_t kMaxChatPerSec = 4;
constexpr std::size_t kMinPlayers = 15;
constexpr std::size_t kMaxPlayers = 100;
constexpr std::size_t kMaxFrameBytes = 1024 * 1024;

enum class ClientPlatform { Windows, Ios, Linux, MacOs };
enum class JoinRejectReason {
    InvalidPlayerId,
    InvalidUsername,
    DuplicatePlayer,
    Unauthorized,
    UnsupportedPlatform,
    ServerFull
};

const char* platform_name(ClientPlatform platform);
std::optional<ClientPlatform> parse_platform(const std::string& name);
ClientPlatform current_platform();
bool server_accepts_platform(ClientPlatform platform);

struct ClientMessage {
    enum class Kind { Join, RequestCharacter, Input, Chat, ResetCharacter, Leave };
    Kind kind = Kind::Leave;
    std::string username;
    std::string join_token;
    ClientPlatform platform = ClientPlatform::Windows;
    float move_x = 0;
    float move_z = 0;
    bool jump = false;
    std::string text;
};

struct CharacterSnapshot {
    PlayerId player_id;
    Entity entity;
    Transform transform;
};

struct RosterEntry {
    PlayerId player_id;
    std::string username;
    ClientPlatform platform = ClientPlatform::Windows;
};

struct ServerMessage {
    enum class Kind {
        JoinAccepted,
        JoinRejected,
        WorldSnapshot,
        CharacterSpawned,
        CharacterDespawned,
        TransformUpdated,
        PlayerLeft,
        PlayerRoster,
        PlayerJoined,
        ChatBroadcast
    };
    Kind kind = Kind::JoinAccepted;
    PlayerId player_id{};
    JoinRejectReason reason = JoinRejectReason::Unauthorized;
    Entity entity;
    Transform transform;
    std::vector<CharacterSnapshot> characters;
    std::vector<RosterEntry> players;
    std::string username;
    ClientPlatform platform = ClientPlatform::Windows;
    std::string text;
};

struct WireEnvelope {
    bool from_client = true;
    ClientMessage client;
    ServerMessage server;
};

std::string encode_envelope(const WireEnvelope& envelope);
std::optional<WireEnvelope> try_decode(std::vector<std::uint8_t>& buffer, std::string* error);

class Session {
public:
    Session();
    static Session with_max_players(std::size_t max_players);

    World& world() { return world_; }
    const World& world() const { return world_; }
    PlayerDirectory& players() { return players_; }
    const PlayerDirectory& players() const { return players_; }

    void handle(PlayerId from, const ClientMessage& message);
    void tick(float dt);
    std::vector<std::pair<std::optional<PlayerId>, ServerMessage>> drain_outbound();

private:
    struct PlayerInput {
        float move_x = 0;
        float move_z = 0;
        bool jump = false;
    };
    struct RateWindow {
        std::uint32_t count = 0;
        float elapsed = 0;
    };

    void push(std::optional<PlayerId> target, ServerMessage message);
    void handle_join(PlayerId from, const std::string& username, ClientPlatform platform);
    void handle_request_character(PlayerId from);
    void handle_input(PlayerId from, float move_x, float move_z, bool jump);
    void handle_chat(PlayerId from, const std::string& text);
    void handle_reset(PlayerId from);
    void handle_leave(PlayerId from);
    std::vector<RosterEntry> roster() const;
    std::optional<RosterEntry> roster_entry(PlayerId player_id) const;
    std::vector<CharacterSnapshot> character_snapshot(PlayerId except) const;
    void push_transform_interested(Entity entity, Transform transform, PlayerId owner);

    World world_;
    PlayerDirectory players_;
    PhysicsWorld physics_;
    std::unordered_map<PlayerId, PlayerInput, PlayerIdHash> inputs_;
    std::unordered_map<PlayerId, RateWindow, PlayerIdHash> rates_;
    std::unordered_map<PlayerId, RateWindow, PlayerIdHash> chat_rates_;
    std::unordered_map<PlayerId, ClientPlatform, PlayerIdHash> platforms_;
    std::vector<std::pair<std::optional<PlayerId>, ServerMessage>> outbound_;
    float interest_radius_ = kInterestRadius;
    std::size_t max_players_ = kMaxPlayers;
};

struct VisibleCharacter {
    PlayerId player_id;
    Transform transform;
};

class ClientView {
public:
    std::optional<PlayerId> local_player;
    std::optional<JoinRejectReason> join_rejected;
    std::unordered_map<std::uint64_t, VisibleCharacter> parts;
    std::vector<RosterEntry> roster;
    std::vector<std::string> chat;

    void apply(const ServerMessage& message);
    std::vector<VisibleCharacter> characters() const;
    const VisibleCharacter* local_character() const;
};

}  // namespace studworks
