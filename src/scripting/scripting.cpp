#include "studworks/scripting.hpp"

#include <lua.h>
#include <luacode.h>
#include <lualib.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace studworks {
namespace {

constexpr const char* kPartMeta = "StudworksPart";

struct MemoryBudget {
    std::size_t used = 0;
    std::size_t limit = 0;
};

void* budget_alloc(void* ud, void* ptr, size_t osize, size_t nsize) {
    auto* budget = static_cast<MemoryBudget*>(ud);
    if (nsize == 0) {
        if (ptr) {
            budget->used = budget->used > osize ? budget->used - osize : 0;
            std::free(ptr);
        }
        return nullptr;
    }
    if (nsize > osize) {
        const std::size_t extra = nsize - (ptr ? osize : 0);
        if (budget->used + extra > budget->limit) {
            return nullptr;
        }
    }
    void* next = std::realloc(ptr, nsize);
    if (!next) {
        return nullptr;
    }
    if (ptr) {
        budget->used = budget->used > osize ? budget->used - osize : 0;
    }
    budget->used += nsize;
    return next;
}

struct PartHandle {
    Entity entity;
};

}  // namespace

struct ScriptRuntime::Impl {
    lua_State* lua = nullptr;
    RuntimeConfig config;
    MemoryBudget budget;
    World* world = nullptr;
    ScriptPermissions permissions;
    std::vector<WorldCommand> commands;
    std::vector<std::string> logs;
    std::uint64_t interrupts = 0;
    std::size_t created_parts = 0;
    bool sandboxed = false;
};

namespace {

ScriptRuntime::Impl* runtime_from(lua_State* L) {
    lua_getfield(L, LUA_REGISTRYINDEX, "studworks.runtime");
    auto* impl = static_cast<ScriptRuntime::Impl*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    return impl;
}

void interrupt_hook(lua_State* L, int gc) {
    if (gc >= 0) {
        return;
    }
    ScriptRuntime::Impl* impl = runtime_from(L);
    if (!impl) {
        return;
    }
    ++impl->interrupts;
    if (impl->interrupts > impl->config.max_interrupts_per_execution) {
        luaL_error(L, "script execution-work limit exceeded");
    }
}

int capture_print(lua_State* L) {
    ScriptRuntime::Impl* impl = runtime_from(L);
    const int count = lua_gettop(L);
    std::string line;
    for (int i = 1; i <= count; ++i) {
        if (i > 1) {
            line.push_back('\t');
        }
        size_t len = 0;
        const char* text = luaL_tolstring(L, i, &len);
        if (text) {
            line.append(text, len);
        }
        lua_pop(L, 1);
    }
    if (impl) {
        std::size_t used = 0;
        for (const std::string& existing : impl->logs) {
            used += existing.size();
        }
        const std::size_t budget = impl->config.max_memory_bytes / 4;
        if (used + line.size() > budget) {
            luaL_error(L, "script output limit exceeded");
        }
        impl->logs.push_back(line);
    }
    return 0;
}

PartHandle* check_part(lua_State* L, int index) {
    return static_cast<PartHandle*>(luaL_checkudata(L, index, kPartMeta));
}

int part_name(lua_State* L) {
    ScriptRuntime::Impl* impl = runtime_from(L);
    PartHandle* handle = check_part(L, 1);
    if (!impl || !impl->world) {
        luaL_error(L, "world is unavailable");
    }
    const Part* part = impl->world->part(handle->entity);
    if (!part) {
        luaL_error(L, "part no longer exists");
    }
    lua_pushstring(L, part->name().c_str());
    return 1;
}

int part_is_anchored(lua_State* L) {
    ScriptRuntime::Impl* impl = runtime_from(L);
    PartHandle* handle = check_part(L, 1);
    if (!impl || !impl->world) {
        luaL_error(L, "world is unavailable");
    }
    const Part* part = impl->world->part(handle->entity);
    if (!part) {
        luaL_error(L, "part no longer exists");
    }
    lua_pushboolean(L, part->is_anchored() ? 1 : 0);
    return 1;
}

int part_get_position(lua_State* L) {
    ScriptRuntime::Impl* impl = runtime_from(L);
    PartHandle* handle = check_part(L, 1);
    if (!impl || !impl->world) {
        luaL_error(L, "world is unavailable");
    }
    const Transform* transform = impl->world->transform(handle->entity);
    if (!transform) {
        luaL_error(L, "part no longer exists");
    }
    lua_pushnumber(L, transform->position[0]);
    lua_pushnumber(L, transform->position[1]);
    lua_pushnumber(L, transform->position[2]);
    return 3;
}

int part_set_anchored(lua_State* L) {
    ScriptRuntime::Impl* impl = runtime_from(L);
    PartHandle* handle = check_part(L, 1);
    const bool anchored = luaL_checkboolean(L, 2) != 0;
    if (!impl || !impl->permissions.can_modify_parts) {
        luaL_error(L, "script lacks permission to modify parts");
    }
    WorldCommand command;
    command.kind = WorldCommandKind::SetAnchored;
    command.entity = handle->entity;
    command.anchored = anchored;
    impl->commands.push_back(command);
    return 0;
}

int part_set_position(lua_State* L) {
    ScriptRuntime::Impl* impl = runtime_from(L);
    PartHandle* handle = check_part(L, 1);
    const float x = static_cast<float>(luaL_checknumber(L, 2));
    const float y = static_cast<float>(luaL_checknumber(L, 3));
    const float z = static_cast<float>(luaL_checknumber(L, 4));
    if (!impl || !impl->permissions.can_modify_parts) {
        luaL_error(L, "script lacks permission to modify parts");
    }
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
        luaL_error(L, "position components must be finite numbers");
    }
    WorldCommand command;
    command.kind = WorldCommandKind::SetPosition;
    command.entity = handle->entity;
    command.position[0] = x;
    command.position[1] = y;
    command.position[2] = z;
    impl->commands.push_back(command);
    return 0;
}

void push_part(lua_State* L, Entity entity) {
    auto* handle = static_cast<PartHandle*>(lua_newuserdata(L, sizeof(PartHandle)));
    handle->entity = entity;
    luaL_getmetatable(L, kPartMeta);
    lua_setmetatable(L, -2);
}

int workspace_get_part_count(lua_State* L) {
    ScriptRuntime::Impl* impl = runtime_from(L);
    if (!impl || !impl->world || !impl->permissions.can_read_world) {
        luaL_error(L, "script lacks permission to read the world");
    }
    lua_pushinteger(L, static_cast<int>(impl->world->part_count()));
    return 1;
}

int workspace_get_part(lua_State* L) {
    ScriptRuntime::Impl* impl = runtime_from(L);
    const int index = luaL_checkinteger(L, 2);
    if (!impl || !impl->world || !impl->permissions.can_read_world) {
        luaL_error(L, "script lacks permission to read the world");
    }
    if (index <= 0) {
        lua_pushnil(L);
        return 1;
    }
    int current = 0;
    Entity found{};
    bool matched = false;
    impl->world->for_each([&](Entity entity, const Part&, const Transform&) {
        ++current;
        if (current == index) {
            found = entity;
            matched = true;
        }
    });
    if (!matched) {
        lua_pushnil(L);
        return 1;
    }
    push_part(L, found);
    return 1;
}

int workspace_find_part(lua_State* L) {
    ScriptRuntime::Impl* impl = runtime_from(L);
    const char* name = luaL_checkstring(L, 2);
    if (!impl || !impl->world || !impl->permissions.can_read_world) {
        luaL_error(L, "script lacks permission to read the world");
    }
    const auto entity = impl->world->find_by_name(name ? name : "");
    if (!entity) {
        lua_pushnil(L);
        return 1;
    }
    push_part(L, *entity);
    return 1;
}

int workspace_create_part(lua_State* L) {
    ScriptRuntime::Impl* impl = runtime_from(L);
    const char* name = luaL_checkstring(L, 2);
    const bool anchored = luaL_checkboolean(L, 3) != 0;
    if (!impl || !impl->permissions.can_create_parts) {
        luaL_error(L, "script lacks permission to create parts");
    }
    if (impl->created_parts >= impl->permissions.max_created_parts) {
        luaL_error(L, "script part-creation limit exceeded");
    }
    ++impl->created_parts;
    WorldCommand command;
    command.kind = WorldCommandKind::CreatePart;
    command.name = name ? name : "";
    command.anchored = anchored;
    impl->commands.push_back(command);
    return 0;
}

void register_part_metatable(lua_State* L) {
    luaL_newmetatable(L, kPartMeta);
    lua_pushvalue(L, -1);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, part_name, "Name");
    lua_setfield(L, -2, "Name");
    lua_pushcfunction(L, part_is_anchored, "IsAnchored");
    lua_setfield(L, -2, "IsAnchored");
    lua_pushcfunction(L, part_get_position, "GetPosition");
    lua_setfield(L, -2, "GetPosition");
    lua_pushcfunction(L, part_set_anchored, "SetAnchored");
    lua_setfield(L, -2, "SetAnchored");
    lua_pushcfunction(L, part_set_position, "SetPosition");
    lua_setfield(L, -2, "SetPosition");
    lua_pop(L, 1);
}

}  // namespace

bool apply_world_command(World& world, const WorldCommand& command, ScriptError& error) {
    switch (command.kind) {
        case WorldCommandKind::CreatePart: {
            if (!world.spawn_part(Part(command.name, command.anchored), Transform::identity())) {
                error.message = "could not create part";
                return false;
            }
            return true;
        }
        case WorldCommandKind::SetAnchored: {
            Part* part = world.part_mut(command.entity);
            if (!part) {
                error.message = "part no longer exists";
                return false;
            }
            part->set_anchored(command.anchored);
            return true;
        }
        case WorldCommandKind::SetPosition: {
            if (!std::isfinite(command.position[0]) || !std::isfinite(command.position[1]) ||
                !std::isfinite(command.position[2])) {
                error.message = "position components must be finite numbers";
                return false;
            }
            const Transform* current = world.transform(command.entity);
            if (!current) {
                error.message = "part no longer exists";
                return false;
            }
            Transform next = *current;
            next.position[0] = command.position[0];
            next.position[1] = command.position[1];
            next.position[2] = command.position[2];
            if (!world.set_transform(command.entity, next)) {
                error.message = "part no longer exists";
                return false;
            }
            return true;
        }
    }
    error.message = "unknown world command";
    return false;
}

ScriptRuntime::ScriptRuntime() = default;

ScriptRuntime::~ScriptRuntime() {
    if (impl_) {
        if (impl_->lua) {
            lua_close(impl_->lua);
        }
        delete impl_;
        impl_ = nullptr;
    }
}

ScriptRuntime::ScriptRuntime(ScriptRuntime&& other) noexcept : impl_(other.impl_) { other.impl_ = nullptr; }

ScriptRuntime& ScriptRuntime::operator=(ScriptRuntime&& other) noexcept {
    if (this != &other) {
        if (impl_) {
            if (impl_->lua) {
                lua_close(impl_->lua);
            }
            delete impl_;
        }
        impl_ = other.impl_;
        other.impl_ = nullptr;
    }
    return *this;
}

bool ScriptRuntime::create(const RuntimeConfig& config, ScriptError& error) {
    if (config.max_memory_bytes == 0 || config.max_source_bytes == 0 || config.max_interrupts_per_execution == 0) {
        error.message = "runtime limits must all be greater than zero";
        return false;
    }
    if (impl_) {
        if (impl_->lua) {
            lua_close(impl_->lua);
        }
        delete impl_;
    }
    impl_ = new Impl();
    impl_->config = config;
    impl_->budget.limit = config.max_memory_bytes;
    impl_->lua = lua_newstate(budget_alloc, &impl_->budget);
    if (!impl_->lua) {
        error.message = "could not create Luau VM";
        return false;
    }
    lua_pushlightuserdata(impl_->lua, impl_);
    lua_setfield(impl_->lua, LUA_REGISTRYINDEX, "studworks.runtime");
    luaL_openlibs(impl_->lua);
    lua_pushcfunction(impl_->lua, capture_print, "print");
    lua_setglobal(impl_->lua, "print");
    lua_callbacks(impl_->lua)->interrupt = interrupt_hook;
    register_part_metatable(impl_->lua);
    return true;
}

bool ScriptRuntime::bind_world(World* world, const ScriptPermissions& permissions, ScriptError& error) {
    if (!impl_ || !impl_->lua) {
        error.message = "script runtime is not created";
        return false;
    }
    if (impl_->sandboxed) {
        error.message = "world must be bound before the first script executes";
        return false;
    }
    if (!world) {
        error.message = "world is unavailable";
        return false;
    }
    if (permissions.can_create_parts && permissions.max_created_parts == 0) {
        error.message = "part creation requires a non-zero per-runtime creation limit";
        return false;
    }
    impl_->world = world;
    impl_->permissions = permissions;
    lua_newtable(impl_->lua);
    if (permissions.can_read_world) {
        lua_pushcfunction(impl_->lua, workspace_get_part_count, "GetPartCount");
        lua_setfield(impl_->lua, -2, "GetPartCount");
        lua_pushcfunction(impl_->lua, workspace_get_part, "GetPart");
        lua_setfield(impl_->lua, -2, "GetPart");
        lua_pushcfunction(impl_->lua, workspace_find_part, "FindPart");
        lua_setfield(impl_->lua, -2, "FindPart");
    }
    if (permissions.can_create_parts) {
        lua_pushcfunction(impl_->lua, workspace_create_part, "CreatePart");
        lua_setfield(impl_->lua, -2, "CreatePart");
    }
    lua_setglobal(impl_->lua, "workspace");
    return true;
}

bool ScriptRuntime::execute(const std::string& chunk_name, const std::string& source, ExecutionOutput& output,
                            ScriptError& error) {
    if (!impl_ || !impl_->lua) {
        error.message = "script runtime is not created";
        return false;
    }
    if (source.size() > impl_->config.max_source_bytes) {
        error.message = "script source exceeds the configured size limit";
        return false;
    }
    if (!impl_->sandboxed) {
        luaL_sandbox(impl_->lua);
        impl_->sandboxed = true;
    }
    impl_->interrupts = 0;
    impl_->logs.clear();
    size_t bytecode_size = 0;
    char* bytecode = luau_compile(source.c_str(), source.size(), nullptr, &bytecode_size);
    if (!bytecode) {
        error.message = "script compilation failed";
        return false;
    }
    const int load_status = luau_load(impl_->lua, chunk_name.c_str(), bytecode, bytecode_size, 0);
    std::free(bytecode);
    if (load_status != 0) {
        error.message = lua_tostring(impl_->lua, -1) ? lua_tostring(impl_->lua, -1) : "script load failed";
        lua_pop(impl_->lua, 1);
        impl_->logs.clear();
        return false;
    }
    if (lua_pcall(impl_->lua, 0, 0, 0) != 0) {
        error.message = lua_tostring(impl_->lua, -1) ? lua_tostring(impl_->lua, -1) : "script execution failed";
        lua_pop(impl_->lua, 1);
        impl_->logs.clear();
        return false;
    }
    output.logs = impl_->logs;
    return true;
}

bool ScriptRuntime::apply_pending(ScriptError& error) {
    if (!impl_ || !impl_->world) {
        return true;
    }
    for (const WorldCommand& command : impl_->commands) {
        if (!apply_world_command(*impl_->world, command, error)) {
            impl_->commands.clear();
            return false;
        }
    }
    impl_->commands.clear();
    return true;
}

std::size_t ScriptRuntime::used_memory_bytes() const {
    if (!impl_) {
        return 0;
    }
    return impl_->budget.used;
}

}  // namespace studworks
