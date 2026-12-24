//! Foundational, platform-independent types for the Studworks engine.
//!
//! This crate intentionally starts with a small scene model. Rendering,
//! physics, networking, and platform integrations will be layered on top
//! after the core data model is stable.

mod chat;
mod classic;
mod diagnostics;
mod engine;
mod part;
mod quality;
mod scene;
mod scenery;
mod transform;
mod world;

pub use chat::{filter_chat, MAX_CHAT_CHARS};
pub use classic::{
    classic_hitboxes, classic_hitboxes_at, hitbox_contains, hitboxes_overlap, ClassicHitbox,
    ClassicPart, ARM_SIZE, CLASSIC_TRIANGLE_BUDGET, HEAD_SIZE, LEG_SIZE, TORSO_SIZE,
};
pub use diagnostics::FrameProfiler;
pub use engine::Engine;
pub use part::{Material, Part};
pub use quality::{clamp_fps_cap, next_fps_cap, QualityPreset, FPS_CAPS};
pub use scene::{starter_place, SceneError, SceneFile, ScenePart};
pub use scenery::{play_scenery, segment_hits_scenery, SceneBox};
pub use transform::Transform;
pub use world::{Entity, World, WorldError};
