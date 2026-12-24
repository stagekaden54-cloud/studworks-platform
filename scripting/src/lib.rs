//! Sandboxed Luau runtime integration for Studworks.
//!
//! Engine APIs are opt-in. A host must explicitly bind a world and choose
//! script permissions. Mutations never write the world from the VM; they enqueue
//! commands that the authoritative host applies after validation.

use std::error::Error;
use std::fmt;
use std::sync::{
    atomic::{AtomicU64, AtomicUsize, Ordering},
    Arc, Mutex,
};

use mlua::{Error as LuaError, Lua, MultiValue, UserData, UserDataMethods, VmState};
use studworks_engine_core::{Entity, Part, Transform, World};

/// Resource limits applied to one script runtime.
#[derive(Clone, Debug)]
pub struct RuntimeConfig {
    /// Maximum memory available to this VM, in bytes.
    pub max_memory_bytes: usize,
    /// Maximum source size accepted by execute(), in bytes.
    pub max_source_bytes: usize,
    /// Maximum Luau interrupt callbacks allowed during one execute() call.
    ///
    /// This is a VM-safepoint budget, not a precise wall-clock timeout or
    /// instruction count. It is intended to stop runaway loops cooperatively.
    pub max_interrupts_per_execution: u64,
}

impl Default for RuntimeConfig {
    fn default() -> Self {
        Self {
            max_memory_bytes: 16 * 1024 * 1024,
            max_source_bytes: 256 * 1024,
            max_interrupts_per_execution: 10_000,
        }
    }
}

/// Permissions granted when a world is exposed to a script.
#[derive(Clone, Copy, Debug)]
pub struct ScriptPermissions {
    /// Allow reading the world and part properties.
    pub can_read_world: bool,
    /// Allow requesting new parts.
    pub can_create_parts: bool,
    /// Allow requesting property changes on existing parts.
    pub can_modify_parts: bool,
    /// Maximum number of parts this runtime may create over its lifetime.
    pub max_created_parts: usize,
}

impl Default for ScriptPermissions {
    fn default() -> Self {
        Self {
            can_read_world: true,
            can_create_parts: false,
            can_modify_parts: false,
            max_created_parts: 0,
        }
    }
}

/// One server-authoritative world mutation requested by a script.
#[derive(Clone, Debug, PartialEq)]
pub enum WorldCommand {
    CreatePart { name: String, anchored: bool },
    SetAnchored { entity: Entity, anchored: bool },
    SetPosition { entity: Entity, position: [f32; 3] },
}

/// Apply one validated command to the authoritative world.
pub fn apply_world_command(world: &mut World, command: &WorldCommand) -> Result<(), ScriptError> {
    match command {
        WorldCommand::CreatePart { name, anchored } => world
            .spawn_part(Part::new(name.clone(), *anchored), Transform::default())
            .map(|_| ())
            .map_err(|error| ScriptError::new(format!("could not create part: {error:?}"))),
        WorldCommand::SetAnchored { entity, anchored } => {
            let part = world
                .part_mut(*entity)
                .ok_or_else(|| ScriptError::new("part no longer exists"))?;
            part.set_anchored(*anchored);
            Ok(())
        }
        WorldCommand::SetPosition { entity, position } => {
            if !position.iter().all(|value| value.is_finite()) {
                return Err(ScriptError::new(
                    "position components must be finite numbers",
                ));
            }
            let mut transform = *world
                .transform(*entity)
                .ok_or_else(|| ScriptError::new("part no longer exists"))?;
            transform.position = *position;
            if world.set_transform(*entity, transform) {
                Ok(())
            } else {
                Err(ScriptError::new("part no longer exists"))
            }
        }
    }
}

#[derive(Clone)]
struct PartHandle {
    world: Arc<Mutex<World>>,
    commands: Arc<Mutex<Vec<WorldCommand>>>,
    entity: Entity,
    can_modify: bool,
}

impl UserData for PartHandle {
    fn add_methods<M: UserDataMethods<Self>>(methods: &mut M) {
        methods.add_method("Name", |_, this, ()| {
            let world = this
                .world
                .lock()
                .map_err(|_| LuaError::RuntimeError("world is unavailable".to_owned()))?;
            let part = world
                .part(this.entity)
                .ok_or_else(|| LuaError::RuntimeError("part no longer exists".to_owned()))?;
            Ok(part.name().to_owned())
        });

        methods.add_method("IsAnchored", |_, this, ()| {
            let world = this
                .world
                .lock()
                .map_err(|_| LuaError::RuntimeError("world is unavailable".to_owned()))?;
            let part = world
                .part(this.entity)
                .ok_or_else(|| LuaError::RuntimeError("part no longer exists".to_owned()))?;
            Ok(part.is_anchored())
        });

        methods.add_method("GetPosition", |_, this, ()| {
            let world = this
                .world
                .lock()
                .map_err(|_| LuaError::RuntimeError("world is unavailable".to_owned()))?;
            let transform = world
                .transform(this.entity)
                .ok_or_else(|| LuaError::RuntimeError("part no longer exists".to_owned()))?;
            Ok((
                transform.position[0],
                transform.position[1],
                transform.position[2],
            ))
        });

        methods.add_method("SetAnchored", |_, this, anchored: bool| {
            if !this.can_modify {
                return Err(LuaError::RuntimeError(
                    "script lacks permission to modify parts".to_owned(),
                ));
            }
            this.commands
                .lock()
                .map_err(|_| LuaError::RuntimeError("command queue is unavailable".to_owned()))?
                .push(WorldCommand::SetAnchored {
                    entity: this.entity,
                    anchored,
                });
            Ok(())
        });

        methods.add_method("SetPosition", |_, this, (x, y, z): (f32, f32, f32)| {
            if !this.can_modify {
                return Err(LuaError::RuntimeError(
                    "script lacks permission to modify parts".to_owned(),
                ));
            }
            if !x.is_finite() || !y.is_finite() || !z.is_finite() {
                return Err(LuaError::RuntimeError(
                    "position components must be finite numbers".to_owned(),
                ));
            }
            this.commands
                .lock()
                .map_err(|_| LuaError::RuntimeError("command queue is unavailable".to_owned()))?
                .push(WorldCommand::SetPosition {
                    entity: this.entity,
                    position: [x, y, z],
                });
            Ok(())
        });
    }
}

/// An error returned while creating or executing a script runtime.
#[derive(Clone, Debug, Eq, PartialEq)]
pub struct ScriptError {
    message: String,
}

impl ScriptError {
    fn new(message: impl Into<String>) -> Self {
        Self {
            message: message.into(),
        }
    }
}

impl fmt::Display for ScriptError {
    fn fmt(&self, formatter: &mut fmt::Formatter<'_>) -> fmt::Result {
        formatter.write_str(&self.message)
    }
}

impl Error for ScriptError {}

/// Output captured from a single script execution.
#[derive(Clone, Debug, Default, Eq, PartialEq)]
pub struct ExecutionOutput {
    /// Lines written through the runtime's print() function.
    pub logs: Vec<String>,
}

/// A restricted Luau VM with memory and execution-work limits.
pub struct ScriptRuntime {
    lua: Lua,
    config: RuntimeConfig,
    logs: Arc<Mutex<Vec<String>>>,
    interrupt_count: Arc<AtomicU64>,
    commands: Arc<Mutex<Vec<WorldCommand>>>,
    bound_world: Option<Arc<Mutex<World>>>,
}

impl ScriptRuntime {
    /// Create a runtime with the supplied resource limits.
    pub fn new(config: RuntimeConfig) -> Result<Self, ScriptError> {
        if config.max_memory_bytes == 0
            || config.max_source_bytes == 0
            || config.max_interrupts_per_execution == 0
        {
            return Err(ScriptError::new(
                "runtime limits must all be greater than zero",
            ));
        }

        // Luau's safe VM does not expose native C module loading. The Luau
        // sandbox below additionally freezes shared libraries and built-ins.
        let lua = Lua::new();
        lua.set_memory_limit(config.max_memory_bytes)
            .map_err(|error| ScriptError::new(error.to_string()))?;

        let logs = Arc::new(Mutex::new(Vec::new()));
        let log_sink = Arc::clone(&logs);
        let print = lua
            .create_function(move |_, values: MultiValue| {
                let line = values
                    .into_iter()
                    .map(|value| format!("{value:?}"))
                    .collect::<Vec<_>>()
                    .join("\t");

                if let Ok(mut captured) = log_sink.lock() {
                    captured.push(line);
                }
                Ok(())
            })
            .map_err(|error| ScriptError::new(error.to_string()))?;
        lua.globals()
            .set("print", print)
            .map_err(|error| ScriptError::new(error.to_string()))?;

        let interrupt_count = Arc::new(AtomicU64::new(0));
        let interrupt_counter = Arc::clone(&interrupt_count);
        let interrupt_limit = config.max_interrupts_per_execution;
        lua.set_interrupt(move |_| {
            let current = interrupt_counter.fetch_add(1, Ordering::Relaxed) + 1;
            if current > interrupt_limit {
                return Err(LuaError::RuntimeError(
                    "script execution-work limit exceeded".to_owned(),
                ));
            }
            Ok(VmState::Continue)
        });

        lua.sandbox(true)
            .map_err(|error| ScriptError::new(error.to_string()))?;

        Ok(Self {
            lua,
            config,
            logs,
            interrupt_count,
            commands: Arc::new(Mutex::new(Vec::new())),
            bound_world: None,
        })
    }

    /// Bind a world as the Luau global `workspace`.
    ///
    /// Permissions default to read-only. Mutations enqueue commands; call
    /// [`Self::apply_pending`] on the authoritative host to commit them.
    pub fn bind_world(
        &mut self,
        world: Arc<Mutex<World>>,
        permissions: ScriptPermissions,
    ) -> Result<(), ScriptError> {
        let workspace = self
            .lua
            .create_table()
            .map_err(|error| ScriptError::new(error.to_string()))?;

        if permissions.can_read_world {
            let count_world = Arc::clone(&world);
            let get_part_count = self
                .lua
                .create_function(move |_, ()| {
                    let world = count_world
                        .lock()
                        .map_err(|_| LuaError::RuntimeError("world is unavailable".to_owned()))?;
                    Ok(world.part_count())
                })
                .map_err(|error| ScriptError::new(error.to_string()))?;
            workspace
                .set("GetPartCount", get_part_count)
                .map_err(|error| ScriptError::new(error.to_string()))?;

            let lookup_world = Arc::clone(&world);
            let lookup_commands = Arc::clone(&self.commands);
            let can_modify = permissions.can_modify_parts;
            let get_part = self
                .lua
                .create_function(move |lua, (_workspace, index): (mlua::Table, usize)| {
                    if index == 0 {
                        return Ok(None);
                    }
                    let world = lookup_world
                        .lock()
                        .map_err(|_| LuaError::RuntimeError("world is unavailable".to_owned()))?;
                    let Some((entity, _, _)) = world.iter().nth(index - 1) else {
                        return Ok(None);
                    };
                    drop(world);
                    let handle = PartHandle {
                        world: Arc::clone(&lookup_world),
                        commands: Arc::clone(&lookup_commands),
                        entity,
                        can_modify,
                    };
                    lua.create_userdata(handle).map(Some)
                })
                .map_err(|error| ScriptError::new(error.to_string()))?;
            workspace
                .set("GetPart", get_part)
                .map_err(|error| ScriptError::new(error.to_string()))?;
        }

        if permissions.can_create_parts {
            if permissions.max_created_parts == 0 {
                return Err(ScriptError::new(
                    "part creation requires a non-zero per-runtime creation limit",
                ));
            }

            let created_count = Arc::new(AtomicUsize::new(0));
            let creation_counter = Arc::clone(&created_count);
            let creation_limit = permissions.max_created_parts;
            let create_commands = Arc::clone(&self.commands);
            let create_part = self
                .lua
                .create_function(
                    move |_, (_workspace, name, anchored): (mlua::Table, String, bool)| {
                        let previous = creation_counter.fetch_add(1, Ordering::Relaxed);
                        if previous >= creation_limit {
                            creation_counter.fetch_sub(1, Ordering::Relaxed);
                            return Err(LuaError::RuntimeError(
                                "script part-creation limit exceeded".to_owned(),
                            ));
                        }
                        create_commands
                            .lock()
                            .map_err(|_| {
                                LuaError::RuntimeError("command queue is unavailable".to_owned())
                            })?
                            .push(WorldCommand::CreatePart { name, anchored });
                        Ok(())
                    },
                )
                .map_err(|error| ScriptError::new(error.to_string()))?;
            workspace
                .set("CreatePart", create_part)
                .map_err(|error| ScriptError::new(error.to_string()))?;
        }

        self.lua
            .globals()
            .set("workspace", workspace)
            .map_err(|error| ScriptError::new(error.to_string()))?;
        self.bound_world = Some(world);
        Ok(())
    }

    /// Apply queued script commands to the bound authoritative world.
    pub fn apply_pending(&self) -> Result<usize, ScriptError> {
        let Some(world) = self.bound_world.as_ref() else {
            return Ok(0);
        };
        let commands = self
            .commands
            .lock()
            .map_err(|_| ScriptError::new("command queue is unavailable"))?
            .drain(..)
            .collect::<Vec<_>>();
        let mut world = world
            .lock()
            .map_err(|_| ScriptError::new("world is unavailable"))?;
        for command in &commands {
            apply_world_command(&mut world, command)?;
        }
        Ok(commands.len())
    }

    /// Execute source code and return the print() output.
    ///
    /// Scripts run in the VM's sandboxed environment. The source-size limit is
    /// checked before compilation; VM memory and interrupt limits apply while
    /// compiling and executing.
    pub fn execute(&self, chunk_name: &str, source: &str) -> Result<ExecutionOutput, ScriptError> {
        if source.len() > self.config.max_source_bytes {
            return Err(ScriptError::new(
                "script source exceeds the configured size limit",
            ));
        }

        self.interrupt_count.store(0, Ordering::Relaxed);
        self.logs
            .lock()
            .map_err(|_| ScriptError::new("script log buffer is unavailable"))?
            .clear();

        self.lua
            .load(source)
            .set_name(chunk_name)
            .exec()
            .map_err(|error| ScriptError::new(error.to_string()))?;

        let logs = self
            .logs
            .lock()
            .map_err(|_| ScriptError::new("script log buffer is unavailable"))?
            .clone();

        Ok(ExecutionOutput { logs })
    }

    /// Return the current VM memory usage in bytes.
    pub fn used_memory_bytes(&self) -> usize {
        self.lua.used_memory()
    }
}

#[cfg(test)]
mod tests {
    use std::sync::{Arc, Mutex};

    use studworks_engine_core::{Part, Transform, World};

    use super::{RuntimeConfig, ScriptPermissions, ScriptRuntime};

    fn test_world() -> Arc<Mutex<World>> {
        let mut world = World::new();
        world
            .spawn_part(
                Part::new("Spawn", true),
                Transform::new([1.0, 2.0, 3.0], [0.0; 3], [1.0; 3]),
            )
            .unwrap();
        Arc::new(Mutex::new(world))
    }

    #[test]
    fn executes_luau_and_captures_print_output() {
        let runtime = ScriptRuntime::new(RuntimeConfig::default()).unwrap();

        let output = runtime
            .execute("basic_test", "print('Studworks Luau ready')")
            .unwrap();

        assert_eq!(output.logs.len(), 1);
        assert!(output.logs[0].contains("Studworks Luau ready"));
    }

    #[test]
    fn reports_syntax_and_runtime_errors() {
        let runtime = ScriptRuntime::new(RuntimeConfig::default()).unwrap();

        assert!(runtime.execute("syntax_error", "local =").is_err());
        assert!(runtime
            .execute("runtime_error", "error('expected test error')")
            .is_err());
    }

    #[test]
    fn rejects_oversized_source_before_execution() {
        let config = RuntimeConfig {
            max_source_bytes: 4,
            ..RuntimeConfig::default()
        };
        let runtime = ScriptRuntime::new(config).unwrap();

        assert!(runtime.execute("too_large", "print('too long')").is_err());
    }

    #[test]
    fn stops_runaway_luau_loops() {
        let config = RuntimeConfig {
            max_interrupts_per_execution: 100,
            ..RuntimeConfig::default()
        };
        let runtime = ScriptRuntime::new(config).unwrap();

        assert!(runtime.execute("runaway", "while true do end").is_err());
    }

    #[test]
    fn exposes_read_only_world_access_by_default() {
        let mut runtime = ScriptRuntime::new(RuntimeConfig::default()).unwrap();
        runtime
            .bind_world(test_world(), ScriptPermissions::default())
            .unwrap();

        let output = runtime
            .execute(
                "read_world",
                "local part = workspace:GetPart(1)\nprint(part:Name())\nprint(part:IsAnchored())",
            )
            .unwrap();

        assert_eq!(output.logs.len(), 2);
        assert!(output.logs[0].contains("Spawn"));
        assert!(output.logs[1].contains("true"));
        assert!(runtime
            .execute("denied_write", "workspace:GetPart(1):SetAnchored(false)")
            .is_err());
    }

    #[test]
    fn queues_mutations_until_the_host_applies_them() {
        let mut runtime = ScriptRuntime::new(RuntimeConfig::default()).unwrap();
        let world = test_world();
        runtime
            .bind_world(
                Arc::clone(&world),
                ScriptPermissions {
                    can_read_world: true,
                    can_create_parts: true,
                    can_modify_parts: true,
                    max_created_parts: 2,
                },
            )
            .unwrap();

        runtime
            .execute(
                "world_write",
                "workspace:GetPart(1):SetPosition(4, 5, 6)\nworkspace:GetPart(1):SetAnchored(false)",
            )
            .unwrap();

        {
            let world = world.lock().unwrap();
            let (_, part, transform) = world.iter().next().unwrap();
            assert!(part.is_anchored());
            assert_eq!(transform.position, [1.0, 2.0, 3.0]);
        }

        assert_eq!(runtime.apply_pending().unwrap(), 2);
        let world = world.lock().unwrap();
        let (_, part, transform) = world.iter().next().unwrap();
        assert!(!part.is_anchored());
        assert_eq!(transform.position, [4.0, 5.0, 6.0]);
    }

    #[test]
    fn enforces_per_runtime_part_creation_limit() {
        let mut runtime = ScriptRuntime::new(RuntimeConfig::default()).unwrap();
        runtime
            .bind_world(
                test_world(),
                ScriptPermissions {
                    can_create_parts: true,
                    max_created_parts: 1,
                    ..ScriptPermissions::default()
                },
            )
            .unwrap();

        assert!(runtime
            .execute(
                "part_limit",
                "workspace:CreatePart('One', true)\nworkspace:CreatePart('Two', true)",
            )
            .is_err());
    }
}
