#include "studworks/protocol.hpp"

#include "studworks/json.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace studworks {
namespace {

Json transform_json(const Transform& transform) {
    Json object = json_object();
    Json position = json_array();
    Json rotation = json_array();
    Json scale = json_array();
    for (int i = 0; i < 3; ++i) {
        position.array.push_back(json_number(transform.position[i]));
        rotation.array.push_back(json_number(transform.rotation_degrees[i]));
        scale.array.push_back(json_number(transform.scale[i]));
    }
    object.object["position"] = position;
    object.object["rotation_degrees"] = rotation;
    object.object["scale"] = scale;
    return object;
}

bool read_transform(const Json* value, Transform& transform) {
    if (!value || !value->is_object()) {
        return false;
    }
    const Json* position = value->get("position");
    const Json* rotation = value->get("rotation_degrees");
    const Json* scale = value->get("scale");
    if (!position || !rotation || !scale || position->array.size() != 3 || rotation->array.size() != 3 ||
        scale->array.size() != 3) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        transform.position[i] = static_cast<float>(position->array[static_cast<std::size_t>(i)].as_number());
        transform.rotation_degrees[i] = static_cast<float>(rotation->array[static_cast<std::size_t>(i)].as_number());
        transform.scale[i] = static_cast<float>(scale->array[static_cast<std::size_t>(i)].as_number());
    }
    return transform.is_finite();
}

Json entity_json(Entity entity) {
    Json object = json_object();
    object.object["index"] = json_number(entity.index);
    object.object["generation"] = json_number(entity.generation);
    return object;
}

Entity read_entity(const Json* value) {
    Entity entity;
    if (value && value->is_object()) {
        entity.index = static_cast<std::uint32_t>(value->get("index") ? value->get("index")->as_number() : 0);
        entity.generation =
            static_cast<std::uint32_t>(value->get("generation") ? value->get("generation")->as_number() : 0);
    }
    return entity;
}

const char* reject_name(JoinRejectReason reason) {
    switch (reason) {
        case JoinRejectReason::InvalidPlayerId:
            return "InvalidPlayerId";
        case JoinRejectReason::InvalidUsername:
            return "InvalidUsername";
        case JoinRejectReason::DuplicatePlayer:
            return "DuplicatePlayer";
        case JoinRejectReason::Unauthorized:
            return "Unauthorized";
        case JoinRejectReason::UnsupportedPlatform:
            return "UnsupportedPlatform";
        case JoinRejectReason::ServerFull:
            return "ServerFull";
    }
    return "Unauthorized";
}

JoinRejectReason parse_reject(const std::string& name) {
    if (name == "InvalidPlayerId") {
        return JoinRejectReason::InvalidPlayerId;
    }
    if (name == "InvalidUsername") {
        return JoinRejectReason::InvalidUsername;
    }
    if (name == "DuplicatePlayer") {
        return JoinRejectReason::DuplicatePlayer;
    }
    if (name == "UnsupportedPlatform") {
        return JoinRejectReason::UnsupportedPlatform;
    }
    if (name == "ServerFull") {
        return JoinRejectReason::ServerFull;
    }
    return JoinRejectReason::Unauthorized;
}

JoinRejectReason from_player_error(PlayerError error) {
    switch (error) {
        case PlayerError::InvalidId:
            return JoinRejectReason::InvalidPlayerId;
        case PlayerError::InvalidUsername:
            return JoinRejectReason::InvalidUsername;
        case PlayerError::DuplicatePlayer:
            return JoinRejectReason::DuplicatePlayer;
    }
    return JoinRejectReason::InvalidUsername;
}

}  // namespace

const char* platform_name(ClientPlatform platform) {
    switch (platform) {
        case ClientPlatform::Windows:
            return "Windows";
        case ClientPlatform::Ios:
            return "Ios";
        case ClientPlatform::Linux:
            return "Linux";
        case ClientPlatform::MacOs:
            return "MacOs";
    }
    return "Windows";
}

std::optional<ClientPlatform> parse_platform(const std::string& name) {
    if (name == "Windows") {
        return ClientPlatform::Windows;
    }
    if (name == "Ios") {
        return ClientPlatform::Ios;
    }
    if (name == "Linux") {
        return ClientPlatform::Linux;
    }
    if (name == "MacOs") {
        return ClientPlatform::MacOs;
    }
    return std::nullopt;
}

ClientPlatform current_platform() {
#ifdef _WIN32
    return ClientPlatform::Windows;
#elif defined(__APPLE__)
#if TARGET_OS_IPHONE
    return ClientPlatform::Ios;
#else
    return ClientPlatform::MacOs;
#endif
#else
    return ClientPlatform::Linux;
#endif
}

bool server_accepts_platform(ClientPlatform) { return true; }

std::string encode_envelope(const WireEnvelope& envelope) {
    Json root = json_object();
    if (envelope.from_client) {
        root.object["side"] = json_string("client");
        const ClientMessage& message = envelope.client;
        switch (message.kind) {
            case ClientMessage::Kind::Join:
                root.object["t"] = json_string("Join");
                root.object["username"] = json_string(message.username);
                root.object["join_token"] = json_string(message.join_token);
                root.object["platform"] = json_string(platform_name(message.platform));
                break;
            case ClientMessage::Kind::RequestCharacter:
                root.object["t"] = json_string("RequestCharacter");
                break;
            case ClientMessage::Kind::Input:
                root.object["t"] = json_string("Input");
                root.object["move_x"] = json_number(message.move_x);
                root.object["move_z"] = json_number(message.move_z);
                root.object["jump"] = json_bool(message.jump);
                break;
            case ClientMessage::Kind::Chat:
                root.object["t"] = json_string("Chat");
                root.object["text"] = json_string(message.text);
                break;
            case ClientMessage::Kind::ResetCharacter:
                root.object["t"] = json_string("ResetCharacter");
                break;
            case ClientMessage::Kind::Leave:
                root.object["t"] = json_string("Leave");
                break;
        }
    } else {
        root.object["side"] = json_string("server");
        const ServerMessage& message = envelope.server;
        root.object["player_id"] = json_number(static_cast<double>(message.player_id.get()));
        switch (message.kind) {
            case ServerMessage::Kind::JoinAccepted:
                root.object["t"] = json_string("JoinAccepted");
                break;
            case ServerMessage::Kind::JoinRejected:
                root.object["t"] = json_string("JoinRejected");
                root.object["reason"] = json_string(reject_name(message.reason));
                break;
            case ServerMessage::Kind::WorldSnapshot: {
                root.object["t"] = json_string("WorldSnapshot");
                Json characters = json_array();
                for (const CharacterSnapshot& snapshot : message.characters) {
                    Json item = json_object();
                    item.object["player_id"] = json_number(static_cast<double>(snapshot.player_id.get()));
                    item.object["entity"] = entity_json(snapshot.entity);
                    item.object["transform"] = transform_json(snapshot.transform);
                    characters.array.push_back(item);
                }
                root.object["characters"] = characters;
                break;
            }
            case ServerMessage::Kind::CharacterSpawned:
                root.object["t"] = json_string("CharacterSpawned");
                root.object["entity"] = entity_json(message.entity);
                root.object["transform"] = transform_json(message.transform);
                break;
            case ServerMessage::Kind::CharacterDespawned:
                root.object["t"] = json_string("CharacterDespawned");
                root.object["entity"] = entity_json(message.entity);
                break;
            case ServerMessage::Kind::TransformUpdated:
                root.object["t"] = json_string("TransformUpdated");
                root.object["entity"] = entity_json(message.entity);
                root.object["transform"] = transform_json(message.transform);
                break;
            case ServerMessage::Kind::PlayerLeft:
                root.object["t"] = json_string("PlayerLeft");
                break;
            case ServerMessage::Kind::PlayerRoster: {
                root.object["t"] = json_string("PlayerRoster");
                Json players = json_array();
                for (const RosterEntry& entry : message.players) {
                    Json item = json_object();
                    item.object["player_id"] = json_number(static_cast<double>(entry.player_id.get()));
                    item.object["username"] = json_string(entry.username);
                    item.object["platform"] = json_string(platform_name(entry.platform));
                    players.array.push_back(item);
                }
                root.object["players"] = players;
                break;
            }
            case ServerMessage::Kind::PlayerJoined:
                root.object["t"] = json_string("PlayerJoined");
                root.object["username"] = json_string(message.username);
                root.object["platform"] = json_string(platform_name(message.platform));
                break;
            case ServerMessage::Kind::ChatBroadcast:
                root.object["t"] = json_string("ChatBroadcast");
                root.object["username"] = json_string(message.username);
                root.object["text"] = json_string(message.text);
                break;
        }
    }
    const std::string payload = root.dump();
    std::string frame(4 + payload.size(), '\0');
    const std::uint32_t length = static_cast<std::uint32_t>(payload.size());
    frame[0] = static_cast<char>(length & 0xff);
    frame[1] = static_cast<char>((length >> 8) & 0xff);
    frame[2] = static_cast<char>((length >> 16) & 0xff);
    frame[3] = static_cast<char>((length >> 24) & 0xff);
    std::memcpy(frame.data() + 4, payload.data(), payload.size());
    return frame;
}

std::optional<WireEnvelope> try_decode(std::vector<std::uint8_t>& buffer, std::string* error) {
    if (buffer.size() < 4) {
        return std::nullopt;
    }
    const std::uint32_t length = static_cast<std::uint32_t>(buffer[0]) |
                                 (static_cast<std::uint32_t>(buffer[1]) << 8) |
                                 (static_cast<std::uint32_t>(buffer[2]) << 16) |
                                 (static_cast<std::uint32_t>(buffer[3]) << 24);
    if (length > kMaxFrameBytes) {
        if (error) {
            *error = "frame too large";
        }
        return std::nullopt;
    }
    if (buffer.size() < 4 + length) {
        return std::nullopt;
    }
    const std::string payload(buffer.begin() + 4, buffer.begin() + 4 + static_cast<std::ptrdiff_t>(length));
    buffer.erase(buffer.begin(), buffer.begin() + 4 + static_cast<std::ptrdiff_t>(length));
    std::string parse_error;
    Json root = Json::parse(payload, &parse_error);
    if (!parse_error.empty() || !root.is_object()) {
        if (error) {
            *error = parse_error.empty() ? "invalid envelope" : parse_error;
        }
        return std::nullopt;
    }
    WireEnvelope envelope;
    const std::string side = root.get("side") ? root.get("side")->as_string() : "";
    const std::string type = root.get("t") ? root.get("t")->as_string() : "";
    envelope.from_client = side != "server";
    if (envelope.from_client) {
        if (type == "Join") {
            envelope.client.kind = ClientMessage::Kind::Join;
            envelope.client.username = root.get("username") ? root.get("username")->as_string() : "";
            envelope.client.join_token = root.get("join_token") ? root.get("join_token")->as_string() : "";
            envelope.client.platform =
                parse_platform(root.get("platform") ? root.get("platform")->as_string() : "Windows")
                    .value_or(ClientPlatform::Windows);
        } else if (type == "RequestCharacter") {
            envelope.client.kind = ClientMessage::Kind::RequestCharacter;
        } else if (type == "Input") {
            envelope.client.kind = ClientMessage::Kind::Input;
            envelope.client.move_x = static_cast<float>(root.get("move_x") ? root.get("move_x")->as_number() : 0);
            envelope.client.move_z = static_cast<float>(root.get("move_z") ? root.get("move_z")->as_number() : 0);
            envelope.client.jump = root.get("jump") && root.get("jump")->as_bool();
        } else if (type == "Chat") {
            envelope.client.kind = ClientMessage::Kind::Chat;
            envelope.client.text = root.get("text") ? root.get("text")->as_string() : "";
        } else if (type == "ResetCharacter") {
            envelope.client.kind = ClientMessage::Kind::ResetCharacter;
        } else {
            envelope.client.kind = ClientMessage::Kind::Leave;
        }
        return envelope;
    }
    envelope.server.player_id.value =
        static_cast<std::uint64_t>(root.get("player_id") ? root.get("player_id")->as_number() : 0);
    if (type == "JoinAccepted") {
        envelope.server.kind = ServerMessage::Kind::JoinAccepted;
    } else if (type == "JoinRejected") {
        envelope.server.kind = ServerMessage::Kind::JoinRejected;
        envelope.server.reason = parse_reject(root.get("reason") ? root.get("reason")->as_string() : "");
    } else if (type == "WorldSnapshot") {
        envelope.server.kind = ServerMessage::Kind::WorldSnapshot;
        if (const Json* characters = root.get("characters")) {
            for (const Json& item : characters->array) {
                CharacterSnapshot snapshot{};
                snapshot.player_id.value =
                    static_cast<std::uint64_t>(item.get("player_id") ? item.get("player_id")->as_number() : 0);
                snapshot.entity = read_entity(item.get("entity"));
                read_transform(item.get("transform"), snapshot.transform);
                envelope.server.characters.push_back(snapshot);
            }
        }
    } else if (type == "CharacterSpawned") {
        envelope.server.kind = ServerMessage::Kind::CharacterSpawned;
        envelope.server.entity = read_entity(root.get("entity"));
        read_transform(root.get("transform"), envelope.server.transform);
    } else if (type == "CharacterDespawned") {
        envelope.server.kind = ServerMessage::Kind::CharacterDespawned;
        envelope.server.entity = read_entity(root.get("entity"));
    } else if (type == "TransformUpdated") {
        envelope.server.kind = ServerMessage::Kind::TransformUpdated;
        envelope.server.entity = read_entity(root.get("entity"));
        read_transform(root.get("transform"), envelope.server.transform);
    } else if (type == "PlayerLeft") {
        envelope.server.kind = ServerMessage::Kind::PlayerLeft;
    } else if (type == "PlayerRoster") {
        envelope.server.kind = ServerMessage::Kind::PlayerRoster;
        if (const Json* players = root.get("players")) {
            for (const Json& item : players->array) {
                RosterEntry entry{};
                entry.player_id.value =
                    static_cast<std::uint64_t>(item.get("player_id") ? item.get("player_id")->as_number() : 0);
                entry.username = item.get("username") ? item.get("username")->as_string() : "";
                entry.platform = parse_platform(item.get("platform") ? item.get("platform")->as_string() : "Windows")
                                     .value_or(ClientPlatform::Windows);
                envelope.server.players.push_back(entry);
            }
        }
    } else if (type == "PlayerJoined") {
        envelope.server.kind = ServerMessage::Kind::PlayerJoined;
        envelope.server.username = root.get("username") ? root.get("username")->as_string() : "";
        envelope.server.platform =
            parse_platform(root.get("platform") ? root.get("platform")->as_string() : "Windows")
                .value_or(ClientPlatform::Windows);
    } else {
        envelope.server.kind = ServerMessage::Kind::ChatBroadcast;
        envelope.server.username = root.get("username") ? root.get("username")->as_string() : "";
        envelope.server.text = root.get("text") ? root.get("text")->as_string() : "";
    }
    return envelope;
}

Session::Session() { starter_place().spawn_into(world_); }

Session Session::with_max_players(std::size_t max_players) {
    Session session;
    session.max_players_ = std::min(std::max(max_players, kMinPlayers), kMaxPlayers);
    return session;
}

void Session::push(std::optional<PlayerId> target, ServerMessage message) {
    outbound_.push_back({target, std::move(message)});
}

std::vector<std::pair<std::optional<PlayerId>, ServerMessage>> Session::drain_outbound() {
    auto outbound = std::move(outbound_);
    outbound_.clear();
    return outbound;
}

std::optional<RosterEntry> Session::roster_entry(PlayerId player_id) const {
    const Player* player = players_.get(player_id);
    const auto platform = platforms_.find(player_id);
    if (!player || platform == platforms_.end()) {
        return std::nullopt;
    }
    RosterEntry entry;
    entry.player_id = player_id;
    entry.username = player->username();
    entry.platform = platform->second;
    return entry;
}

std::vector<RosterEntry> Session::roster() const {
    std::vector<RosterEntry> entries;
    players_.for_each([&](const Player& player) {
        if (auto entry = roster_entry(player.id())) {
            entries.push_back(*entry);
        }
    });
    return entries;
}

std::vector<CharacterSnapshot> Session::character_snapshot(PlayerId except) const {
    std::vector<CharacterSnapshot> characters;
    players_.for_each([&](const Player& player) {
        if (player.id() == except || !player.character()) {
            return;
        }
        const Transform* transform = world_.transform(*player.character());
        if (!transform) {
            return;
        }
        CharacterSnapshot snapshot;
        snapshot.player_id = player.id();
        snapshot.entity = *player.character();
        snapshot.transform = *transform;
        characters.push_back(snapshot);
    });
    return characters;
}

void Session::push_transform_interested(Entity entity, Transform transform, PlayerId owner) {
    ServerMessage message;
    message.kind = ServerMessage::Kind::TransformUpdated;
    message.entity = entity;
    message.transform = transform;
    push(owner, message);
    const float radius_sq = interest_radius_ * interest_radius_;
    players_.for_each([&](const Player& player) {
        if (player.id() == owner || !player.character()) {
            return;
        }
        const Transform* observer = world_.transform(*player.character());
        if (!observer) {
            return;
        }
        const float dx = observer->position[0] - transform.position[0];
        const float dy = observer->position[1] - transform.position[1];
        const float dz = observer->position[2] - transform.position[2];
        if (dx * dx + dy * dy + dz * dz <= radius_sq &&
            physics_.has_line_of_sight(observer->position, transform.position)) {
            push(player.id(), message);
        }
    });
}

void Session::handle_join(PlayerId from, const std::string& username, ClientPlatform platform) {
    if (!server_accepts_platform(platform)) {
        ServerMessage rejected;
        rejected.kind = ServerMessage::Kind::JoinRejected;
        rejected.reason = JoinRejectReason::UnsupportedPlatform;
        push(from, rejected);
        return;
    }
    if (players_.size() >= max_players_) {
        ServerMessage rejected;
        rejected.kind = ServerMessage::Kind::JoinRejected;
        rejected.reason = JoinRejectReason::ServerFull;
        push(from, rejected);
        return;
    }
    PlayerError error = PlayerError::InvalidUsername;
    auto player = Player::create(from, username, &error);
    if (!player) {
        ServerMessage rejected;
        rejected.kind = ServerMessage::Kind::JoinRejected;
        rejected.reason = from_player_error(error);
        push(from, rejected);
        return;
    }
    if (!players_.insert(std::move(*player), &error)) {
        ServerMessage rejected;
        rejected.kind = ServerMessage::Kind::JoinRejected;
        rejected.reason = from_player_error(error);
        push(from, rejected);
        return;
    }
    inputs_[from] = {};
    rates_[from] = {};
    chat_rates_[from] = {};
    platforms_[from] = platform;
    ServerMessage accepted;
    accepted.kind = ServerMessage::Kind::JoinAccepted;
    accepted.player_id = from;
    push(from, accepted);
    ServerMessage roster_message;
    roster_message.kind = ServerMessage::Kind::PlayerRoster;
    roster_message.players = roster();
    push(from, roster_message);
    if (auto entry = roster_entry(from)) {
        ServerMessage joined;
        joined.kind = ServerMessage::Kind::PlayerJoined;
        joined.player_id = entry->player_id;
        joined.username = entry->username;
        joined.platform = entry->platform;
        push(std::nullopt, joined);
    }
    auto characters = character_snapshot(from);
    if (!characters.empty()) {
        ServerMessage snapshot;
        snapshot.kind = ServerMessage::Kind::WorldSnapshot;
        snapshot.characters = std::move(characters);
        push(from, snapshot);
    }
}

void Session::handle_request_character(PlayerId from) {
    Player* player = players_.get(from);
    if (!player) {
        return;
    }
    if (!player->respawn_transform()) {
        std::vector<std::pair<float, float>> occupied;
        players_.for_each([&](const Player& other) {
            if (other.id() == from || !other.respawn_transform()) {
                return;
            }
            occupied.push_back({other.respawn_transform()->position[0], other.respawn_transform()->position[2]});
        });
        std::uint32_t slot = 0;
        float spawn_x = 0;
        float spawn_z = 0;
        while (true) {
            spawn_x = static_cast<float>(slot % 10) * 6.0f;
            spawn_z = static_cast<float>(slot / 10) * 6.0f;
            bool free = true;
            for (const auto& taken : occupied) {
                if (std::fabs(taken.first - spawn_x) < 1.0f && std::fabs(taken.second - spawn_z) < 1.0f) {
                    free = false;
                    break;
                }
            }
            if (free) {
                break;
            }
            ++slot;
        }
        player->set_respawn_transform(Transform::at(spawn_x, 2.0f, spawn_z));
    }
    auto entity = players_.spawn_character(world_, from);
    if (!entity) {
        return;
    }
    Transform transform = world_.transform(*entity) ? *world_.transform(*entity) : Transform::identity();
    physics_.spawn_character(from.get(), transform);
    if (auto phys = physics_.character_transform(from.get())) {
        world_.set_transform(*entity, *phys);
        transform = *phys;
    }
    ServerMessage spawned;
    spawned.kind = ServerMessage::Kind::CharacterSpawned;
    spawned.player_id = from;
    spawned.entity = *entity;
    spawned.transform = transform;
    push(std::nullopt, spawned);
}

void Session::handle_input(PlayerId from, float move_x, float move_z, bool jump) {
    if (!players_.get(from) || !std::isfinite(move_x) || !std::isfinite(move_z)) {
        return;
    }
    RateWindow& window = rates_[from];
    if (window.count >= kMaxInputsPerSec) {
        return;
    }
    ++window.count;
    PlayerInput& input = inputs_[from];
    input.move_x = move_x;
    input.move_z = move_z;
    input.jump = jump || input.jump;
}

void Session::handle_chat(PlayerId from, const std::string& text) {
    const Player* player = players_.get(from);
    if (!player) {
        return;
    }
    RateWindow& window = chat_rates_[from];
    if (window.count >= kMaxChatPerSec) {
        return;
    }
    ++window.count;
    auto filtered = filter_chat(text);
    if (!filtered) {
        return;
    }
    ServerMessage chat;
    chat.kind = ServerMessage::Kind::ChatBroadcast;
    chat.player_id = from;
    chat.username = player->username();
    chat.text = *filtered;
    push(std::nullopt, chat);
}

void Session::handle_reset(PlayerId from) {
    if (!players_.get(from)) {
        return;
    }
    if (const Player* player = players_.get(from); player && player->character()) {
        const Entity entity = *player->character();
        players_.despawn_character(world_, from);
        physics_.remove_character(from.get());
        ServerMessage despawned;
        despawned.kind = ServerMessage::Kind::CharacterDespawned;
        despawned.player_id = from;
        despawned.entity = entity;
        push(std::nullopt, despawned);
    }
    handle_request_character(from);
}

void Session::handle_leave(PlayerId from) {
    if (const Player* player = players_.get(from); player && player->character()) {
        const Entity entity = *player->character();
        players_.despawn_character(world_, from);
        physics_.remove_character(from.get());
        ServerMessage despawned;
        despawned.kind = ServerMessage::Kind::CharacterDespawned;
        despawned.player_id = from;
        despawned.entity = entity;
        push(std::nullopt, despawned);
    }
    inputs_.erase(from);
    rates_.erase(from);
    chat_rates_.erase(from);
    platforms_.erase(from);
    physics_.remove_character(from.get());
    if (players_.remove(from)) {
        ServerMessage left;
        left.kind = ServerMessage::Kind::PlayerLeft;
        left.player_id = from;
        push(std::nullopt, left);
    }
}

void Session::handle(PlayerId from, const ClientMessage& message) {
    switch (message.kind) {
        case ClientMessage::Kind::Join:
            handle_join(from, message.username, message.platform);
            break;
        case ClientMessage::Kind::RequestCharacter:
            handle_request_character(from);
            break;
        case ClientMessage::Kind::Input:
            handle_input(from, message.move_x, message.move_z, message.jump);
            break;
        case ClientMessage::Kind::Chat:
            handle_chat(from, message.text);
            break;
        case ClientMessage::Kind::ResetCharacter:
            handle_reset(from);
            break;
        case ClientMessage::Kind::Leave:
            handle_leave(from);
            break;
    }
}

void Session::tick(float dt) {
    if (!std::isfinite(dt) || dt <= 0.0f) {
        return;
    }
    auto advance = [&](auto& windows) {
        for (auto& entry : windows) {
            entry.second.elapsed += dt;
            if (entry.second.elapsed >= 1.0f) {
                entry.second.elapsed = 0.0f;
                entry.second.count = 0;
            }
        }
    };
    advance(rates_);
    advance(chat_rates_);

    std::vector<PlayerId> ids;
    players_.for_each([&](const Player& player) { ids.push_back(player.id()); });
    for (PlayerId player_id : ids) {
        const PlayerInput input = inputs_[player_id];
        physics_.set_character_input(player_id.get(), input.move_x, input.move_z, input.jump);
        inputs_[player_id].jump = false;
    }
    physics_.step(dt);
    for (PlayerId player_id : ids) {
        const Player* player = players_.get(player_id);
        if (!player || !player->character()) {
            continue;
        }
        auto next = physics_.character_transform(player_id.get());
        if (!next) {
            continue;
        }
        const Transform prev = world_.transform(*player->character()) ? *world_.transform(*player->character())
                                                                      : Transform::identity();
        if ((next->position[0] != prev.position[0] || next->position[1] != prev.position[1] ||
             next->position[2] != prev.position[2]) &&
            next->is_finite()) {
            world_.set_transform(*player->character(), *next);
            push_transform_interested(*player->character(), *next, player_id);
        }
    }
}

void ClientView::apply(const ServerMessage& message) {
    switch (message.kind) {
        case ServerMessage::Kind::JoinAccepted:
            local_player = message.player_id;
            join_rejected.reset();
            break;
        case ServerMessage::Kind::JoinRejected:
            join_rejected = message.reason;
            break;
        case ServerMessage::Kind::WorldSnapshot:
            for (const CharacterSnapshot& snapshot : message.characters) {
                parts[snapshot.entity.index] = VisibleCharacter{snapshot.player_id, snapshot.transform};
            }
            break;
        case ServerMessage::Kind::CharacterSpawned:
            parts[message.entity.index] = VisibleCharacter{message.player_id, message.transform};
            break;
        case ServerMessage::Kind::CharacterDespawned:
            parts.erase(message.entity.index);
            break;
        case ServerMessage::Kind::TransformUpdated:
            if (auto it = parts.find(message.entity.index); it != parts.end()) {
                it->second.transform = message.transform;
            }
            break;
        case ServerMessage::Kind::PlayerLeft:
            for (auto it = parts.begin(); it != parts.end();) {
                if (it->second.player_id == message.player_id) {
                    it = parts.erase(it);
                } else {
                    ++it;
                }
            }
            roster.erase(std::remove_if(roster.begin(), roster.end(),
                                        [&](const RosterEntry& entry) { return entry.player_id == message.player_id; }),
                         roster.end());
            break;
        case ServerMessage::Kind::PlayerRoster:
            roster = message.players;
            std::sort(roster.begin(), roster.end(),
                      [](const RosterEntry& a, const RosterEntry& b) { return a.username < b.username; });
            break;
        case ServerMessage::Kind::PlayerJoined: {
            bool found = false;
            for (RosterEntry& entry : roster) {
                if (entry.player_id == message.player_id) {
                    entry.username = message.username;
                    entry.platform = message.platform;
                    found = true;
                }
            }
            if (!found) {
                roster.push_back(RosterEntry{message.player_id, message.username, message.platform});
            }
            std::sort(roster.begin(), roster.end(),
                      [](const RosterEntry& a, const RosterEntry& b) { return a.username < b.username; });
            break;
        }
        case ServerMessage::Kind::ChatBroadcast:
            chat.push_back(message.username + ": " + message.text);
            if (chat.size() > 40) {
                chat.erase(chat.begin());
            }
            break;
    }
}

std::vector<VisibleCharacter> ClientView::characters() const {
    std::vector<VisibleCharacter> characters;
    for (const auto& entry : parts) {
        characters.push_back(entry.second);
    }
    std::sort(characters.begin(), characters.end(), [&](const VisibleCharacter& a, const VisibleCharacter& b) {
        const bool a_local = local_player && a.player_id == *local_player;
        const bool b_local = local_player && b.player_id == *local_player;
        if (a_local != b_local) {
            return a_local;
        }
        return a.player_id.get() < b.player_id.get();
    });
    return characters;
}

const VisibleCharacter* ClientView::local_character() const {
    if (!local_player) {
        return nullptr;
    }
    for (const auto& entry : parts) {
        if (entry.second.player_id == *local_player) {
            return &entry.second;
        }
    }
    return nullptr;
}

}  // namespace studworks
