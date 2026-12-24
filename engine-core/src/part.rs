/// Surface finish for a world part. These stay in the Classic plastic/matte range.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Material {
    #[default]
    Plastic,
    SmoothPlastic,
    Matte,
}

/// A basic block-like object that can be placed in a world.
#[derive(Clone, Debug, PartialEq)]
pub struct Part {
    name: String,
    anchored: bool,
    color: [u8; 3],
    material: Material,
    size: [f32; 3],
}

impl Part {
    /// Creates a part with a name and anchored state.
    pub fn new(name: impl Into<String>, anchored: bool) -> Self {
        Self {
            name: name.into(),
            anchored,
            color: [163, 162, 165],
            material: Material::Plastic,
            size: [4.0, 1.0, 2.0],
        }
    }

    /// Returns the part's display/debug name.
    pub fn name(&self) -> &str {
        &self.name
    }

    /// Returns whether the part is fixed in place.
    pub fn is_anchored(&self) -> bool {
        self.anchored
    }

    /// Changes whether the part is fixed in place.
    pub fn set_anchored(&mut self, anchored: bool) {
        self.anchored = anchored;
    }

    /// RGB color in 0..=255.
    pub fn color(&self) -> [u8; 3] {
        self.color
    }

    /// Sets the part color.
    pub fn set_color(&mut self, color: [u8; 3]) {
        self.color = color;
    }

    /// Current material.
    pub fn material(&self) -> Material {
        self.material
    }

    /// Sets the part material.
    pub fn set_material(&mut self, material: Material) {
        self.material = material;
    }

    /// Size in studs along local X, Y, and Z.
    pub fn size(&self) -> [f32; 3] {
        self.size
    }

    /// Sets the part size. Non-finite or non-positive axes are rejected.
    pub fn set_size(&mut self, size: [f32; 3]) -> bool {
        if size.iter().all(|axis| axis.is_finite() && *axis > 0.0) {
            self.size = size;
            true
        } else {
            false
        }
    }
}
