//! Native Studworks scene format and the Starter Place.

use serde::{Deserialize, Serialize};

use crate::{Material, Part, Transform, World, WorldError};

/// One serialized part in a Studworks scene.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct ScenePart {
    pub name: String,
    pub anchored: bool,
    pub color: [u8; 3],
    pub material: String,
    pub size: [f32; 3],
    pub transform: Transform,
}

/// Versioned Studworks scene document.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct SceneFile {
    pub format: String,
    pub version: u32,
    pub name: String,
    pub parts: Vec<ScenePart>,
}

impl SceneFile {
    /// Current native format identifier.
    pub const FORMAT: &'static str = "studworks-scene";
    /// Current native format version.
    pub const VERSION: u32 = 1;

    /// Serialize this scene as pretty JSON.
    pub fn to_json(&self) -> Result<String, SceneError> {
        serde_json::to_string_pretty(self).map_err(|error| SceneError::Encode(error.to_string()))
    }

    /// Parse a native Studworks scene. Imported scripts are never executed here.
    pub fn from_json(source: &str) -> Result<Self, SceneError> {
        let scene: Self =
            serde_json::from_str(source).map_err(|error| SceneError::Decode(error.to_string()))?;
        scene.validate()?;
        Ok(scene)
    }

    /// Reject unknown formats, empty names, and non-finite transforms.
    pub fn validate(&self) -> Result<(), SceneError> {
        if self.format != Self::FORMAT {
            return Err(SceneError::UnsupportedFormat(self.format.clone()));
        }
        if self.version != Self::VERSION {
            return Err(SceneError::UnsupportedVersion(self.version));
        }
        if self.name.trim().is_empty() {
            return Err(SceneError::Invalid("scene name is empty".into()));
        }
        if self.parts.len() > 10_000 {
            return Err(SceneError::Invalid("scene exceeds the part budget".into()));
        }
        for part in &self.parts {
            if part.name.trim().is_empty() {
                return Err(SceneError::Invalid("part name is empty".into()));
            }
            if !part.transform.is_finite() {
                return Err(SceneError::Invalid(format!(
                    "part {} has a non-finite transform",
                    part.name
                )));
            }
            if !part.size.iter().all(|axis| axis.is_finite() && *axis > 0.0) {
                return Err(SceneError::Invalid(format!(
                    "part {} has an invalid size",
                    part.name
                )));
            }
        }
        Ok(())
    }

    /// Spawn every scene part into a world.
    pub fn spawn_into(&self, world: &mut World) -> Result<usize, WorldError> {
        let mut spawned = 0;
        for scene_part in &self.parts {
            let mut part = Part::new(scene_part.name.clone(), scene_part.anchored);
            part.set_color(scene_part.color);
            part.set_material(parse_material(&scene_part.material));
            let _ = part.set_size(scene_part.size);
            world.spawn_part(part, scene_part.transform)?;
            spawned += 1;
        }
        Ok(spawned)
    }
}

/// Scene load or validation failure.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum SceneError {
    Encode(String),
    Decode(String),
    UnsupportedFormat(String),
    UnsupportedVersion(u32),
    Invalid(String),
}

fn parse_material(name: &str) -> Material {
    match name {
        "SmoothPlastic" | "smooth_plastic" => Material::SmoothPlastic,
        "Matte" | "matte" => Material::Matte,
        _ => Material::Plastic,
    }
}

fn scene_part(
    name: &str,
    anchored: bool,
    color: [u8; 3],
    size: [f32; 3],
    position: [f32; 3],
) -> ScenePart {
    ScenePart {
        name: name.into(),
        anchored,
        color,
        material: "Plastic".into(),
        size,
        transform: Transform::new(position, [0.0; 3], [1.0; 3]),
    }
}

/// Default Starter Place: baseplate, spawn, camera marker, and a few building blocks.
pub fn starter_place() -> SceneFile {
    SceneFile {
        format: SceneFile::FORMAT.into(),
        version: SceneFile::VERSION,
        name: "Starter Place".into(),
        parts: vec![
            scene_part(
                "Baseplate",
                true,
                [56, 173, 61],
                [512.0, 1.0, 512.0],
                [0.0, -0.5, 0.0],
            ),
            scene_part(
                "SpawnLocation",
                true,
                [242, 243, 243],
                [6.0, 0.2, 6.0],
                [0.0, 0.1, 0.0],
            ),
            scene_part(
                "BlockA",
                true,
                [196, 40, 28],
                [4.0, 2.0, 2.0],
                [8.0, 1.0, -10.0],
            ),
            scene_part(
                "BlockB",
                true,
                [13, 105, 172],
                [2.0, 4.0, 2.0],
                [-8.0, 2.0, -10.0],
            ),
            scene_part(
                "BlockC",
                true,
                [245, 205, 48],
                [3.0, 1.0, 3.0],
                [0.0, 0.5, -14.0],
            ),
        ],
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn starter_place_round_trips_through_json() {
        let scene = starter_place();
        let json = scene.to_json().unwrap();
        let loaded = SceneFile::from_json(&json).unwrap();
        assert_eq!(loaded.parts.len(), scene.parts.len());
        assert_eq!(loaded.name, "Starter Place");
    }

    #[test]
    fn rejects_unknown_scene_formats() {
        let mut scene = starter_place();
        scene.format = "other".into();
        let json = serde_json::to_string(&scene).unwrap();
        assert!(SceneFile::from_json(&json).is_err());
    }

    #[test]
    fn starter_place_spawns_into_a_world() {
        let mut world = World::new();
        let spawned = starter_place().spawn_into(&mut world).unwrap();
        assert_eq!(spawned, 5);
        assert_eq!(world.part_count(), 5);
        assert!(world.find_by_name("Baseplate").is_some());
    }
}
