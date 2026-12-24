//! Graphics quality presets and frame-rate caps.

/// Named quality preset. Custom keeps the last explicit values.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum QualityPreset {
    Low,
    Medium,
    #[default]
    High,
    Ultra,
    Max,
    Custom,
}

impl QualityPreset {
    /// Parse a preset name from settings UI or config.
    pub fn parse(name: &str) -> Option<Self> {
        match name {
            "Low" | "low" => Some(Self::Low),
            "Medium" | "medium" => Some(Self::Medium),
            "High" | "high" => Some(Self::High),
            "Ultra" | "ultra" => Some(Self::Ultra),
            "Max" | "max" => Some(Self::Max),
            "Custom" | "custom" => Some(Self::Custom),
            _ => None,
        }
    }

    /// Display name used by the settings menu.
    pub const fn label(self) -> &'static str {
        match self {
            Self::Low => "Low",
            Self::Medium => "Medium",
            Self::High => "High",
            Self::Ultra => "Ultra",
            Self::Max => "Max",
            Self::Custom => "Custom",
        }
    }

    /// View distance in studs.
    pub const fn view_distance(self) -> f32 {
        match self {
            Self::Low => 80.0,
            Self::Medium => 120.0,
            Self::High | Self::Custom => 180.0,
            Self::Ultra => 240.0,
            Self::Max => 320.0,
        }
    }

    /// Shadow map size. Zero disables shadows.
    pub const fn shadow_map_size(self) -> u32 {
        match self {
            Self::Low => 0,
            Self::Medium => 512,
            Self::High | Self::Custom => 1024,
            Self::Ultra => 2048,
            Self::Max => 4096,
        }
    }

    /// Next preset when cycling the settings row.
    pub const fn next(self) -> Self {
        match self {
            Self::Low => Self::Medium,
            Self::Medium => Self::High,
            Self::High => Self::Ultra,
            Self::Ultra => Self::Max,
            Self::Max => Self::Low,
            Self::Custom => Self::High,
        }
    }
}

/// Frame-rate caps the clients may offer. Actual delivery depends on the device.
pub const FPS_CAPS: [u32; 3] = [30, 60, 120];

/// Clamp a requested FPS cap to a supported value.
pub fn clamp_fps_cap(requested: u32) -> u32 {
    FPS_CAPS
        .iter()
        .copied()
        .min_by_key(|cap| cap.abs_diff(requested))
        .unwrap_or(60)
}

/// Cycle to the next supported FPS cap.
pub fn next_fps_cap(current: u32) -> u32 {
    match clamp_fps_cap(current) {
        30 => 60,
        60 => 120,
        _ => 30,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn presets_increase_view_distance() {
        assert!(QualityPreset::Low.view_distance() < QualityPreset::High.view_distance());
        assert!(QualityPreset::High.view_distance() < QualityPreset::Max.view_distance());
    }

    #[test]
    fn fps_caps_snap_to_supported_values() {
        assert_eq!(clamp_fps_cap(58), 60);
        assert_eq!(next_fps_cap(60), 120);
        assert_eq!(next_fps_cap(120), 30);
    }
}
