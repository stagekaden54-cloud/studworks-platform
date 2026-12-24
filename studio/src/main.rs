//! Studworks Studio foundation.
//!
//! `--headless` loads the Starter Place, lists Explorer entries, and runs a
//! read-only Luau print. The default launch opens the windowed Starter Place.

use std::sync::{Arc, Mutex};

use studworks_engine_core::{starter_place, Engine};
use studworks_scripting::{RuntimeConfig, ScriptPermissions, ScriptRuntime};

fn load_starter() -> Engine {
    let mut engine = Engine::new();
    starter_place()
        .spawn_into(engine.world_mut())
        .expect("starter place");
    engine
}

fn run_headless() {
    let engine = load_starter();
    println!("Studworks Studio Starter Place");
    println!("parts={}", engine.world().part_count());
    for (_, part, transform) in engine.world().iter() {
        println!(
            "explorer name={} anchored={} pos={:?}",
            part.name(),
            part.is_anchored(),
            transform.position
        );
    }

    let mut script_world = studworks_engine_core::World::new();
    starter_place()
        .spawn_into(&mut script_world)
        .expect("starter place");
    let world = Arc::new(Mutex::new(script_world));
    let mut runtime = ScriptRuntime::new(RuntimeConfig::default()).expect("luau");
    runtime
        .bind_world(Arc::clone(&world), ScriptPermissions::default())
        .expect("bind");
    let output = runtime
        .execute(
            "studio_boot",
            "print('Studio Luau ready')\nprint(workspace:GetPartCount())",
        )
        .expect("script");
    for line in output.logs {
        println!("output {line}");
    }
}

fn main() {
    match std::env::args().nth(1).as_deref() {
        Some("--headless") => run_headless(),
        Some(other) => {
            eprintln!("unknown flag {other}; use (default windowed) | --headless");
            std::process::exit(2);
        }
        None => {
            println!("Studworks Studio opening the Starter Place");
            studworks_rendering::run_windowed();
        }
    }
}
