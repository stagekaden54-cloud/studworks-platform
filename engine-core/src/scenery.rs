//! Shared play-scene scenery boxes used by rendering, physics, and interest management.

/// One axis-aligned scenery box, stored as a center and half-extents.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct SceneBox {
    pub center: [f32; 3],
    pub half: [f32; 3],
}

/// Buildings and block trees placed around the spawn area.
pub fn play_scenery() -> Vec<(SceneBox, [f32; 4])> {
    let mut scenery = vec![
        (
            SceneBox {
                center: [14.0, 2.0, -16.0],
                half: [3.2, 2.0, 2.4],
            },
            [0.78, 0.80, 0.84, 1.0],
        ),
        (
            SceneBox {
                center: [14.0, 4.3, -16.0],
                half: [3.4, 0.3, 2.6],
            },
            [0.55, 0.28, 0.22, 1.0],
        ),
        (
            SceneBox {
                center: [-18.0, 3.0, -12.0],
                half: [2.2, 3.0, 2.2],
            },
            [0.62, 0.66, 0.72, 1.0],
        ),
        (
            SceneBox {
                center: [8.0, 0.7, -10.0],
                half: [2.4, 0.7, 1.2],
            },
            [0.86, 0.55, 0.22, 1.0],
        ),
    ];
    let tree_spots = [
        [-16.0, 0.0, -10.0],
        [10.0, 0.0, -16.0],
        [-18.0, 0.0, 12.0],
        [28.0, 0.0, 16.0],
        [34.0, 0.0, -14.0],
        [48.0, 0.0, 10.0],
    ];
    for spot in tree_spots {
        scenery.push((
            SceneBox {
                center: [spot[0], 1.6, spot[2]],
                half: [0.35, 1.6, 0.35],
            },
            [0.42, 0.26, 0.14, 1.0],
        ));
        scenery.push((
            SceneBox {
                center: [spot[0], 3.6, spot[2]],
                half: [1.7, 1.3, 1.7],
            },
            [0.18, 0.55, 0.22, 1.0],
        ));
        scenery.push((
            SceneBox {
                center: [spot[0], 4.8, spot[2]],
                half: [1.15, 0.8, 1.15],
            },
            [0.24, 0.64, 0.26, 1.0],
        ));
    }
    scenery
}

/// True when a segment from `origin` to `target` hits a scenery box.
pub fn segment_hits_scenery(origin: [f32; 3], target: [f32; 3], scenery: &[SceneBox]) -> bool {
    let delta = [
        target[0] - origin[0],
        target[1] - origin[1],
        target[2] - origin[2],
    ];
    scenery
        .iter()
        .any(|scene_box| segment_box_entry(origin, delta, *scene_box, 0.05).is_some())
}

fn segment_box_entry(
    origin: [f32; 3],
    delta: [f32; 3],
    scene_box: SceneBox,
    pad: f32,
) -> Option<f32> {
    let mut t_min = 0.0f32;
    let mut t_max = 1.0f32;
    for axis in 0..3 {
        let start = origin[axis];
        let step = delta[axis];
        let min = scene_box.center[axis] - scene_box.half[axis] - pad;
        let max = scene_box.center[axis] + scene_box.half[axis] + pad;
        if step.abs() < 1e-6 {
            if start < min || start > max {
                return None;
            }
            continue;
        }
        let mut enter = (min - start) / step;
        let mut leave = (max - start) / step;
        if enter > leave {
            std::mem::swap(&mut enter, &mut leave);
        }
        t_min = t_min.max(enter);
        t_max = t_max.min(leave);
        if t_min > t_max {
            return None;
        }
    }
    if t_max < 0.0 || t_min > 1.0 {
        None
    } else {
        Some(t_min.max(0.0))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn spawn_to_nearby_point_is_clear() {
        let boxes: Vec<SceneBox> = play_scenery().into_iter().map(|(b, _)| b).collect();
        assert!(!segment_hits_scenery(
            [0.0, 3.0, 0.0],
            [6.0, 3.0, 0.0],
            &boxes
        ));
    }

    #[test]
    fn tree_blocks_a_line_through_the_canopy() {
        let boxes: Vec<SceneBox> = play_scenery().into_iter().map(|(b, _)| b).collect();
        assert!(segment_hits_scenery(
            [-16.0, 3.6, -4.0],
            [-16.0, 3.6, -16.0],
            &boxes
        ));
    }
}
