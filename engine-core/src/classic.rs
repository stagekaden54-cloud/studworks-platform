//! Original Studworks Classic six-part rig proportions and hitboxes.

/// Torso size in studs.
pub const TORSO_SIZE: [f32; 3] = [2.0, 2.0, 1.0];
/// Head size in studs.
pub const HEAD_SIZE: [f32; 3] = [1.2, 1.2, 1.2];
/// Arm size in studs.
pub const ARM_SIZE: [f32; 3] = [1.0, 2.0, 1.0];
/// Leg size in studs.
pub const LEG_SIZE: [f32; 3] = [1.0, 2.0, 1.0];

/// Design budget for one Classic character, in triangles.
pub const CLASSIC_TRIANGLE_BUDGET: (u32, u32) = (300, 600);

/// One Classic body part.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ClassicPart {
    Head,
    Torso,
    LeftArm,
    RightArm,
    LeftLeg,
    RightLeg,
}

impl ClassicPart {
    /// All six parts in a stable order.
    pub const ALL: [Self; 6] = [
        Self::Head,
        Self::Torso,
        Self::LeftArm,
        Self::RightArm,
        Self::LeftLeg,
        Self::RightLeg,
    ];

    /// Size of this part in studs.
    pub const fn size(self) -> [f32; 3] {
        match self {
            Self::Head => HEAD_SIZE,
            Self::Torso => TORSO_SIZE,
            Self::LeftArm | Self::RightArm => ARM_SIZE,
            Self::LeftLeg | Self::RightLeg => LEG_SIZE,
        }
    }
}

/// Axis-aligned hitbox for one Classic part, relative to the character feet.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct ClassicHitbox {
    pub part: ClassicPart,
    pub center: [f32; 3],
    pub half: [f32; 3],
}

/// Standing Classic hitboxes with the feet at the origin.
pub fn classic_hitboxes() -> [ClassicHitbox; 6] {
    [
        ClassicHitbox {
            part: ClassicPart::Head,
            center: [0.0, 4.6, 0.0],
            half: [0.6, 0.6, 0.6],
        },
        ClassicHitbox {
            part: ClassicPart::Torso,
            center: [0.0, 3.0, 0.0],
            half: [1.0, 1.0, 0.5],
        },
        ClassicHitbox {
            part: ClassicPart::LeftArm,
            center: [-1.5, 3.0, 0.0],
            half: [0.5, 1.0, 0.5],
        },
        ClassicHitbox {
            part: ClassicPart::RightArm,
            center: [1.5, 3.0, 0.0],
            half: [0.5, 1.0, 0.5],
        },
        ClassicHitbox {
            part: ClassicPart::LeftLeg,
            center: [-0.5, 1.0, 0.0],
            half: [0.5, 1.0, 0.5],
        },
        ClassicHitbox {
            part: ClassicPart::RightLeg,
            center: [0.5, 1.0, 0.0],
            half: [0.5, 1.0, 0.5],
        },
    ]
}

/// Translate standing hitboxes to a world feet position.
pub fn classic_hitboxes_at(feet: [f32; 3]) -> [ClassicHitbox; 6] {
    let mut boxes = classic_hitboxes();
    for hitbox in &mut boxes {
        hitbox.center[0] += feet[0];
        hitbox.center[1] += feet[1];
        hitbox.center[2] += feet[2];
    }
    boxes
}

/// True when two axis-aligned hitboxes overlap.
pub fn hitboxes_overlap(a: &ClassicHitbox, b: &ClassicHitbox) -> bool {
    (0..3).all(|axis| (a.center[axis] - b.center[axis]).abs() <= a.half[axis] + b.half[axis])
}

/// True when a world point lies inside the hitbox.
pub fn hitbox_contains(hitbox: &ClassicHitbox, point: [f32; 3]) -> bool {
    (0..3).all(|axis| (point[axis] - hitbox.center[axis]).abs() <= hitbox.half[axis])
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn classic_sizes_match_the_blueprint() {
        assert_eq!(ClassicPart::Torso.size(), [2.0, 2.0, 1.0]);
        assert_eq!(ClassicPart::Head.size(), [1.2, 1.2, 1.2]);
        assert_eq!(ClassicPart::LeftArm.size(), [1.0, 2.0, 1.0]);
        assert_eq!(ClassicPart::RightLeg.size(), [1.0, 2.0, 1.0]);
    }

    #[test]
    fn standing_head_sits_above_the_torso() {
        let boxes = classic_hitboxes();
        let head = boxes
            .iter()
            .find(|hitbox| hitbox.part == ClassicPart::Head)
            .unwrap();
        let torso = boxes
            .iter()
            .find(|hitbox| hitbox.part == ClassicPart::Torso)
            .unwrap();
        assert!(head.center[1] > torso.center[1]);
        assert!(!hitboxes_overlap(head, &boxes[4]));
    }

    #[test]
    fn translated_hitboxes_follow_the_feet() {
        let boxes = classic_hitboxes_at([6.0, 0.0, -2.0]);
        assert!(hitbox_contains(&boxes[1], [6.0, 3.0, -2.0]));
        assert!(!hitbox_contains(&boxes[1], [0.0, 3.0, 0.0]));
    }
}
