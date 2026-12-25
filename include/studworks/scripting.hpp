#pragma once

#include "studworks/core.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace studworks {

struct RuntimeConfig {
    std::size_t max_memory_bytes = 16 * 1024 * 1024;
    std::size_t max_source_bytes = 256 * 1024;
    std::uint64_t max_interrupts_per_execution = 10000;
};

struct ScriptPermissions {
    bool can_read_world = true;
    bool can_create_parts = false;
    bool can_modify_parts = false;
    std::size_t max_created_parts = 0;
};

enum class WorldCommandKind { CreatePart, SetAnchored, SetPosition };

struct WorldCommand {
    WorldCommandKind kind = WorldCommandKind::CreatePart;
    std::string name;
    bool anchored = true;
    Entity entity{};
    float position[3] = {0, 0, 0};
};

struct ScriptError {
    std::string message;
};

struct ExecutionOutput {
    std::vector<std::string> logs;
};

bool apply_world_command(World& world, const WorldCommand& command, ScriptError& error);

class ScriptRuntime {
public:
    ScriptRuntime();
    ~ScriptRuntime();
    ScriptRuntime(ScriptRuntime&& other) noexcept;
    ScriptRuntime& operator=(ScriptRuntime&& other) noexcept;
    ScriptRuntime(const ScriptRuntime&) = delete;
    ScriptRuntime& operator=(const ScriptRuntime&) = delete;

    bool create(const RuntimeConfig& config, ScriptError& error);
    bool bind_world(World* world, const ScriptPermissions& permissions, ScriptError& error);
    bool execute(const std::string& chunk_name, const std::string& source, ExecutionOutput& output, ScriptError& error);
    bool apply_pending(ScriptError& error);
    std::size_t used_memory_bytes() const;

    struct Impl;

private:
    Impl* impl_ = nullptr;
};

}  // namespace studworks
