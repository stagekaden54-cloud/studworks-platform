//! Windowed client: sky, studded baseplate, six-part Classic body, HUD, and look.

use crate::hud::{
    chat_button_contains, menu_button_contains_inset, menu_tab_at, settings_fps_contains,
    settings_quality_contains, Hud, HudFrame, HudPlatformBadge, HudRosterRow, MenuTab,
};
use crate::mesh::{load_mesh_file, unit_cube, LitVertex, LoadedMesh};
use bytemuck::{Pod, Zeroable};
use glam::{Mat4, Vec3};
use std::collections::{HashMap, HashSet};
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};
use studworks_audio::{AudioEngine, SoundId};
use studworks_engine_core::{next_fps_cap, QualityPreset};
use winit::{
    dpi::LogicalSize,
    event::{ElementState, Event, KeyEvent, MouseButton, MouseScrollDelta, WindowEvent},
    event_loop::{ControlFlow, EventLoop},
    keyboard::{KeyCode, PhysicalKey},
    window::WindowBuilder,
};

/// One character the play window should draw from server-authoritative state.
#[derive(Clone, Copy, Debug)]
pub struct PlayCharacter {
    pub player_id: u64,
    pub position: [f32; 3],
    pub is_local: bool,
}

/// One roster row shown in the player list. The badge comes from the server.
#[derive(Clone, Debug)]
pub struct PlayRosterEntry {
    pub username: String,
    pub badge: HudPlatformBadge,
}

/// Latest local movement request collected from the play window.
#[derive(Clone, Copy, Debug, Default)]
pub struct PlayControls {
    pub move_x: f32,
    pub move_z: f32,
    pub jump: bool,
}

struct PlayInner {
    characters: Vec<PlayCharacter>,
    roster: Vec<PlayRosterEntry>,
    controls: PlayControls,
    status: String,
    jump_held: bool,
    chat: Vec<String>,
    pending_chat: Option<String>,
    reset_requested: bool,
    leave_requested: bool,
}

/// Shared state between the network thread and the windowed play loop.
pub struct PlayBridge {
    inner: Mutex<PlayInner>,
}

impl PlayBridge {
    pub fn new() -> Self {
        Self {
            inner: Mutex::new(PlayInner {
                characters: Vec::new(),
                roster: Vec::new(),
                controls: PlayControls::default(),
                status: "Connecting".to_owned(),
                jump_held: false,
                chat: Vec::new(),
                pending_chat: None,
                reset_requested: false,
                leave_requested: false,
            }),
        }
    }

    pub fn set_characters(&self, characters: Vec<PlayCharacter>) {
        if let Ok(mut inner) = self.inner.lock() {
            inner.characters = characters;
        }
    }

    pub fn set_roster(&self, roster: Vec<PlayRosterEntry>) {
        if let Ok(mut inner) = self.inner.lock() {
            inner.roster = roster;
        }
    }

    pub fn roster(&self) -> Vec<PlayRosterEntry> {
        self.inner
            .lock()
            .map(|inner| inner.roster.clone())
            .unwrap_or_default()
    }

    pub fn set_status(&self, status: impl Into<String>) {
        if let Ok(mut inner) = self.inner.lock() {
            inner.status = status.into();
        }
    }

    pub fn status(&self) -> String {
        self.inner
            .lock()
            .map(|inner| inner.status.clone())
            .unwrap_or_else(|_| "Play state unavailable".to_owned())
    }

    pub fn characters(&self) -> Vec<PlayCharacter> {
        self.inner
            .lock()
            .map(|inner| inner.characters.clone())
            .unwrap_or_default()
    }

    pub fn take_controls(&self) -> PlayControls {
        let Ok(mut inner) = self.inner.lock() else {
            return PlayControls::default();
        };
        let controls = inner.controls;
        inner.controls.jump = false;
        controls
    }

    fn set_move(&self, move_x: f32, move_z: f32) {
        if let Ok(mut inner) = self.inner.lock() {
            inner.controls.move_x = move_x;
            inner.controls.move_z = move_z;
        }
    }

    fn set_jump_held(&self, held: bool) {
        if let Ok(mut inner) = self.inner.lock() {
            if held && !inner.jump_held {
                inner.controls.jump = true;
            }
            inner.jump_held = held;
        }
    }

    pub fn set_chat(&self, chat: Vec<String>) {
        if let Ok(mut inner) = self.inner.lock() {
            inner.chat = chat;
        }
    }

    pub fn chat(&self) -> Vec<String> {
        self.inner
            .lock()
            .map(|inner| inner.chat.clone())
            .unwrap_or_default()
    }

    pub fn queue_chat(&self, text: String) {
        if let Ok(mut inner) = self.inner.lock() {
            inner.pending_chat = Some(text);
        }
    }

    pub fn take_chat(&self) -> Option<String> {
        self.inner
            .lock()
            .ok()
            .and_then(|mut inner| inner.pending_chat.take())
    }

    pub fn request_reset(&self) {
        if let Ok(mut inner) = self.inner.lock() {
            inner.reset_requested = true;
        }
    }

    pub fn take_reset(&self) -> bool {
        self.inner
            .lock()
            .map(|mut inner| {
                let requested = inner.reset_requested;
                inner.reset_requested = false;
                requested
            })
            .unwrap_or(false)
    }

    pub fn request_leave(&self) {
        if let Ok(mut inner) = self.inner.lock() {
            inner.leave_requested = true;
        }
    }

    pub fn leave_requested(&self) -> bool {
        self.inner
            .lock()
            .map(|inner| inner.leave_requested)
            .unwrap_or(false)
    }
}

impl Default for PlayBridge {
    fn default() -> Self {
        Self::new()
    }
}

/// One axis-aligned scenery box, stored as a center and half-extents.
#[derive(Clone, Copy, Debug)]
pub struct SceneBox {
    pub center: Vec3,
    pub half: Vec3,
}

/// Buildings and block trees placed around the spawn area.
pub fn play_scenery() -> Vec<(SceneBox, [f32; 4])> {
    studworks_engine_core::play_scenery()
        .into_iter()
        .map(|(scene_box, color)| {
            (
                SceneBox {
                    center: Vec3::from_array(scene_box.center),
                    half: Vec3::from_array(scene_box.half),
                },
                color,
            )
        })
        .collect()
}

fn point_in_box(point: Vec3, scene_box: SceneBox, pad: f32) -> bool {
    let half = scene_box.half + Vec3::splat(pad);
    (point.x - scene_box.center.x).abs() <= half.x
        && (point.y - scene_box.center.y).abs() <= half.y
        && (point.z - scene_box.center.z).abs() <= half.z
}

fn segment_box_entry(origin: Vec3, delta: Vec3, scene_box: SceneBox, pad: f32) -> Option<f32> {
    let half = scene_box.half + Vec3::splat(pad);
    let mut t_min = 0.0f32;
    let mut t_max = 1.0f32;
    for axis in 0..3 {
        let start = origin[axis];
        let step = delta[axis];
        let min = scene_box.center[axis] - half[axis];
        let max = scene_box.center[axis] + half[axis];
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

/// Place the third-person camera, pulling it in when scenery sits between it and the player.
pub fn camera_eye(focus: Vec3, yaw: f32, pitch: f32, distance: f32, scenery: &[SceneBox]) -> Vec3 {
    let desired = Vec3::new(
        focus.x + yaw.sin() * distance,
        focus.y + 1.8 + pitch * distance * 0.28,
        focus.z + yaw.cos() * distance,
    );
    let delta = desired - focus;
    let length = delta.length().max(1e-4);
    let mut hit = 1.0f32;
    for scene_box in scenery {
        if point_in_box(focus, *scene_box, 0.2) {
            continue;
        }
        if let Some(entry) = segment_box_entry(focus, delta, *scene_box, 0.7) {
            hit = hit.min(entry);
        }
    }
    let mut eye = if hit >= 1.0 {
        desired
    } else {
        let backed = (hit - 0.8 / length).max(0.0).min(hit);
        focus + delta * backed.clamp(0.0, 1.0)
    };
    eye.y = eye.y.max(0.8);
    eye
}

/// Turn camera-relative WASD axes into world movement for the current camera yaw.
pub fn camera_relative_move(move_x: f32, move_z: f32, yaw: f32) -> (f32, f32) {
    let sin = yaw.sin();
    let cos = yaw.cos();
    let forward_x = -sin;
    let forward_z = -cos;
    let right_x = cos;
    let right_z = -sin;
    let world_x = right_x * move_x + forward_x * (-move_z);
    let world_z = right_z * move_x + forward_z * (-move_z);
    let length = (world_x * world_x + world_z * world_z).sqrt();
    if length > 1.0 {
        (world_x / length, world_z / length)
    } else {
        (world_x, world_z)
    }
}

/// Convert held WASD keys into clamped movement axes.
pub fn movement_from_keys(forward: bool, back: bool, left: bool, right: bool) -> (f32, f32) {
    let mut move_x: f32 = 0.0;
    let mut move_z: f32 = 0.0;
    if right {
        move_x += 1.0;
    }
    if left {
        move_x -= 1.0;
    }
    if back {
        move_z += 1.0;
    }
    if forward {
        move_z -= 1.0;
    }
    let length = (move_x * move_x + move_z * move_z).sqrt();
    if length > 1.0 {
        move_x /= length;
        move_z /= length;
    }
    (move_x, move_z)
}

const CLASSIC_PARTS: usize = 10;
const SKIN: [f32; 4] = [0.96, 0.80, 0.62, 1.0];
const FACE: [f32; 4] = [0.12, 0.10, 0.10, 1.0];
const SHADOW: [f32; 4] = [0.18, 0.32, 0.18, 1.0];

/// Physics capsule half-height 0.5 plus radius 0.35, so the feet sit this far below the body center.
fn feet_from_physics(position: [f32; 3]) -> Vec3 {
    Vec3::new(position[0], position[1] - 0.85, position[2])
}

#[derive(Clone, Copy)]
struct BodyPose {
    yaw: f32,
    swing: f32,
    jump: f32,
}

impl BodyPose {
    fn idle() -> Self {
        Self {
            yaw: 0.0,
            swing: 0.0,
            jump: 0.0,
        }
    }
}

struct BodyAnim {
    last: Vec3,
    yaw: f32,
    phase: f32,
    speed: f32,
}

fn swung_part(root: Mat4, pivot: Vec3, center: Vec3, scale: Vec3, swing: f32) -> Mat4 {
    root * Mat4::from_translation(pivot)
        * Mat4::from_rotation_x(swing)
        * Mat4::from_translation(center - pivot)
        * Mat4::from_scale(scale)
}

fn classic_models(feet: Vec3, pose: BodyPose) -> [Mat4; CLASSIC_PARTS] {
    let root = Mat4::from_translation(feet) * Mat4::from_rotation_y(pose.yaw);
    let arm_scale = Vec3::new(0.5, 1.0, 0.5);
    let leg_scale = Vec3::new(0.46, 1.0, 0.5);
    let walk = pose.swing * (1.0 - pose.jump);
    let left_arm = walk - pose.jump * 1.15;
    let right_arm = -walk - pose.jump * 1.15;
    let left_leg = -walk - pose.jump * 0.35;
    let right_leg = walk - pose.jump * 0.35;
    let face =
        |offset: Vec3, scale: Vec3| root * Mat4::from_translation(offset) * Mat4::from_scale(scale);
    [
        root * Mat4::from_translation(Vec3::new(0.0, 4.6, 0.0))
            * Mat4::from_scale(Vec3::splat(0.6)),
        root * Mat4::from_translation(Vec3::new(0.0, 3.0, 0.0)),
        swung_part(
            root,
            Vec3::new(-1.5, 3.5, 0.0),
            Vec3::new(-1.5, 3.0, 0.0),
            arm_scale,
            left_arm,
        ),
        swung_part(
            root,
            Vec3::new(1.5, 3.5, 0.0),
            Vec3::new(1.5, 3.0, 0.0),
            arm_scale,
            right_arm,
        ),
        swung_part(
            root,
            Vec3::new(-0.52, 1.5, 0.0),
            Vec3::new(-0.52, 1.0, 0.0),
            leg_scale,
            left_leg,
        ),
        swung_part(
            root,
            Vec3::new(0.52, 1.5, 0.0),
            Vec3::new(0.52, 1.0, 0.0),
            leg_scale,
            right_leg,
        ),
        Mat4::from_translation(feet + Vec3::new(0.0, 0.03, 0.0))
            * Mat4::from_scale(Vec3::new(1.5, 0.03, 1.1)),
        face(Vec3::new(-0.24, 4.72, -0.60), Vec3::new(0.10, 0.12, 0.04)),
        face(Vec3::new(0.24, 4.72, -0.60), Vec3::new(0.10, 0.12, 0.04)),
        face(Vec3::new(0.0, 4.36, -0.60), Vec3::new(0.22, 0.05, 0.04)),
    ]
}

fn step_body_anim(anim: &mut BodyAnim, feet: Vec3, dt: f32) -> BodyPose {
    let dt = dt.clamp(0.0, 0.1);
    let delta = feet - anim.last;
    anim.last = feet;
    let horiz = Vec3::new(delta.x, 0.0, delta.z).length();
    let instant = if dt > 0.0 { horiz / dt } else { 0.0 };
    anim.speed = anim.speed * 0.82 + instant * 0.18;
    let speed = anim.speed;
    let vertical = if dt > 0.0 { delta.y / dt } else { 0.0 };
    if horiz > 0.002 {
        anim.yaw = (-delta.x).atan2(-delta.z);
    }
    if speed > 0.35 {
        anim.phase += dt * (8.0 + speed * 0.4);
    }
    let jump = if feet.y > 0.12 || vertical > 1.2 {
        1.0
    } else {
        0.0
    };
    let swing = if jump > 0.5 {
        0.0
    } else {
        anim.phase.sin() * (speed / 6.0).clamp(0.0, 1.0) * 1.05
    };
    BodyPose {
        yaw: anim.yaw,
        swing,
        jump,
    }
}

fn classic_colors(shirt: [f32; 4], pants: [f32; 4]) -> [[f32; 4]; CLASSIC_PARTS] {
    [
        SKIN, shirt, SKIN, SKIN, pants, pants, SHADOW, FACE, FACE, FACE,
    ]
}

const SKY_WGSL: &str = r#"
struct U { view_proj: mat4x4<f32>, tint: vec4<f32> };
@group(0) @binding(0) var<uniform> u: U;
struct VO { @builtin(position) pos: vec4<f32>, @location(0) dir: vec3<f32> };
@vertex fn vs_main(@location(0) p: vec3<f32>) -> VO {
    var o: VO;
    var c = u.view_proj * vec4<f32>(p, 1.0);
    o.pos = vec4<f32>(c.xy, c.w, c.w);
    o.dir = p;
    return o;
}
fn hash21(p: vec2<f32>) -> f32 {
    return fract(sin(dot(p, vec2<f32>(127.1, 311.7))) * 43758.5453);
}
@fragment fn fs_main(i: VO) -> @location(0) vec4<f32> {
    let dir = normalize(i.dir);
    let t = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
    let top = vec3<f32>(0.28, 0.52, 0.92);
    let bot = vec3<f32>(0.72, 0.84, 0.98);
    var sky = mix(bot, top, t);
    let cloud_uv = dir.xz / max(dir.y + 0.28, 0.12);
    let cell = floor(cloud_uv * 3.4);
    let local = fract(cloud_uv * 3.4) - vec2<f32>(0.5, 0.5);
    let puff = hash21(cell);
    let cloud = smoothstep(0.48, 0.12, length(local)) * step(0.62, puff) * smoothstep(0.04, 0.28, dir.y);
    sky = mix(sky, vec3<f32>(0.97, 0.98, 1.0), cloud * 0.72);
    return vec4<f32>(sky * u.tint.rgb, 1.0);
}
"#;

const GROUND_WGSL: &str = r#"
struct U { view_proj: mat4x4<f32>, tint: vec4<f32> };
@group(0) @binding(0) var<uniform> u: U;
struct VI { @location(0) p: vec3<f32>, @location(1) uv: vec2<f32> };
struct VO { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> };
@vertex fn vs_main(i: VI) -> VO {
    var o: VO;
    o.pos = u.view_proj * vec4<f32>(i.p, 1.0);
    o.uv = i.uv;
    return o;
}
@fragment fn fs_main(i: VO) -> @location(0) vec4<f32> {
    let cell = fract(i.uv);
    let centered = cell - vec2<f32>(0.5, 0.5);
    let stud = length(centered);
    let stud_mask = 1.0 - smoothstep(0.22, 0.34, stud);
    let grass = vec3<f32>(0.22, 0.68, 0.24);
    let stud_col = vec3<f32>(0.34, 0.82, 0.32);
    let highlight = smoothstep(0.18, 0.0, length(centered - vec2<f32>(-0.08, -0.08)));
    let shade = smoothstep(0.10, 0.30, length(centered - vec2<f32>(0.10, 0.10)));
    let edge = min(min(cell.x, 1.0 - cell.x), min(cell.y, 1.0 - cell.y));
    let seam = 1.0 - smoothstep(0.0, 0.03, edge);
    let fw = fwidth(i.uv);
    let detail = 1.0 - smoothstep(0.08, 0.28, max(fw.x, fw.y));
    var col = mix(grass, stud_col, stud_mask * detail);
    col = mix(col, vec3<f32>(0.55, 0.92, 0.42), highlight * stud_mask * detail * 0.55);
    col = mix(col, grass * 0.72, shade * stud_mask * detail * 0.45);
    col = mix(col, grass * 0.78, seam * detail * 0.55);
    return vec4<f32>(col * u.tint.rgb, 1.0);
}
"#;

const LIT_WGSL: &str = r#"
struct U {
    view_proj: mat4x4<f32>,
    model: mat4x4<f32>,
    color: vec4<f32>,
    light_dir: vec4<f32>,
};
@group(0) @binding(0) var<uniform> u: U;
struct VI { @location(0) p: vec3<f32>, @location(1) n: vec3<f32> };
struct VO { @builtin(position) pos: vec4<f32>, @location(0) n: vec3<f32> };
@vertex fn vs_main(i: VI) -> VO {
    var o: VO;
    o.pos = u.view_proj * (u.model * vec4<f32>(i.p, 1.0));
    o.n = (u.model * vec4<f32>(i.n, 0.0)).xyz;
    return o;
}
@fragment fn fs_main(i: VO) -> @location(0) vec4<f32> {
    let n = normalize(i.n);
    let nd = max(dot(n, normalize(u.light_dir.xyz)), 0.0);
    let hemi = 0.22 * (n.y * 0.5 + 0.5);
    let lit = 0.42 + hemi + 0.62 * nd;
    return vec4<f32>(u.color.rgb * lit, 1.0);
}
"#;

#[repr(C)]
#[derive(Clone, Copy, Pod, Zeroable)]
struct MeshVertex {
    position: [f32; 3],
    uv: [f32; 2],
}

#[repr(C)]
#[derive(Clone, Copy, Pod, Zeroable)]
struct MatTintU {
    view_proj: [[f32; 4]; 4],
    tint: [f32; 4],
}

#[repr(C)]
#[derive(Clone, Copy, Pod, Zeroable)]
struct LitU {
    view_proj: [[f32; 4]; 4],
    model: [[f32; 4]; 4],
    color: [f32; 4],
    light_dir: [f32; 4],
}

struct MeshGpu {
    vb: wgpu::Buffer,
    ib: wgpu::Buffer,
    count: u32,
    ub: wgpu::Buffer,
    bg: wgpu::BindGroup,
    color: [f32; 4],
    model: Mat4,
}

fn find_content() -> Option<PathBuf> {
    let mut candidates = vec![
        PathBuf::from("content"),
        PathBuf::from("../content"),
        PathBuf::from("../../content"),
    ];
    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent() {
            candidates.push(dir.join("content"));
        }
    }
    candidates.into_iter().find(|p| p.is_dir())
}

fn sky_cube_verts() -> Vec<[f32; 3]> {
    let f = [
        [1.0, -1.0, -1.0],
        [1.0, -1.0, 1.0],
        [1.0, 1.0, 1.0],
        [1.0, -1.0, -1.0],
        [1.0, 1.0, 1.0],
        [1.0, 1.0, -1.0],
        [-1.0, -1.0, 1.0],
        [-1.0, -1.0, -1.0],
        [-1.0, 1.0, -1.0],
        [-1.0, -1.0, 1.0],
        [-1.0, 1.0, -1.0],
        [-1.0, 1.0, 1.0],
        [-1.0, 1.0, -1.0],
        [1.0, 1.0, -1.0],
        [1.0, 1.0, 1.0],
        [-1.0, 1.0, -1.0],
        [1.0, 1.0, 1.0],
        [-1.0, 1.0, 1.0],
        [-1.0, -1.0, 1.0],
        [1.0, -1.0, 1.0],
        [1.0, -1.0, -1.0],
        [-1.0, -1.0, 1.0],
        [1.0, -1.0, -1.0],
        [-1.0, -1.0, -1.0],
        [1.0, -1.0, 1.0],
        [-1.0, -1.0, 1.0],
        [-1.0, 1.0, 1.0],
        [1.0, -1.0, 1.0],
        [-1.0, 1.0, 1.0],
        [1.0, 1.0, 1.0],
        [-1.0, -1.0, -1.0],
        [1.0, -1.0, -1.0],
        [1.0, 1.0, -1.0],
        [-1.0, -1.0, -1.0],
        [1.0, 1.0, -1.0],
        [-1.0, 1.0, -1.0],
    ];
    f.into_iter().collect()
}

fn upload_mesh(
    device: &wgpu::Device,
    queue: &wgpu::Queue,
    layout: &wgpu::BindGroupLayout,
    mesh: &LoadedMesh,
    color: [f32; 4],
    model: Mat4,
    label: &str,
) -> MeshGpu {
    let vb = device.create_buffer(&wgpu::BufferDescriptor {
        label: Some(label),
        size: (mesh.vertices.len() * std::mem::size_of::<LitVertex>()) as u64,
        usage: wgpu::BufferUsages::VERTEX | wgpu::BufferUsages::COPY_DST,
        mapped_at_creation: false,
    });
    queue.write_buffer(&vb, 0, bytemuck::cast_slice(&mesh.vertices));
    let ib = device.create_buffer(&wgpu::BufferDescriptor {
        label: Some(label),
        size: (mesh.indices.len() * 4) as u64,
        usage: wgpu::BufferUsages::INDEX | wgpu::BufferUsages::COPY_DST,
        mapped_at_creation: false,
    });
    queue.write_buffer(&ib, 0, bytemuck::cast_slice(&mesh.indices));
    let ub = device.create_buffer(&wgpu::BufferDescriptor {
        label: Some(label),
        size: std::mem::size_of::<LitU>() as u64,
        usage: wgpu::BufferUsages::UNIFORM | wgpu::BufferUsages::COPY_DST,
        mapped_at_creation: false,
    });
    let bg = device.create_bind_group(&wgpu::BindGroupDescriptor {
        label: Some(label),
        layout,
        entries: &[wgpu::BindGroupEntry {
            binding: 0,
            resource: ub.as_entire_binding(),
        }],
    });
    MeshGpu {
        vb,
        ib,
        count: mesh.indices.len() as u32,
        ub,
        bg,
        color,
        model,
    }
}

struct App {
    surface: wgpu::Surface<'static>,
    device: wgpu::Device,
    queue: wgpu::Queue,
    config: wgpu::SurfaceConfiguration,
    size: winit::dpi::PhysicalSize<u32>,
    depth: wgpu::TextureView,
    sky_pipe: wgpu::RenderPipeline,
    sky_vb: wgpu::Buffer,
    sky_vc: u32,
    sky_ub: wgpu::Buffer,
    sky_bg: wgpu::BindGroup,
    ground_pipe: wgpu::RenderPipeline,
    ground_vb: wgpu::Buffer,
    ground_vc: u32,
    ground_ub: wgpu::Buffer,
    ground_bg: wgpu::BindGroup,
    lit_pipe: wgpu::RenderPipeline,
    lit_layout: wgpu::BindGroupLayout,
    head_mesh: LoadedMesh,
    torso_mesh: LoadedMesh,
    limb_mesh: LoadedMesh,
    avatar: Vec<MeshGpu>,
    scenery: Vec<MeshGpu>,
    scenery_boxes: Vec<SceneBox>,
    hud: Hud,
    yaw: f32,
    pitch: f32,
    camera_distance: f32,
    play: Option<Arc<PlayBridge>>,
    held_keys: HashSet<KeyCode>,
    body_anims: HashMap<u64, BodyAnim>,
    last_frame: Instant,
    cursor: (f32, f32),
    menu_open: bool,
    menu_tab: MenuTab,
    list_scroll: usize,
    right_drag: bool,
    chat_open: bool,
    chat_draft: String,
    quality: QualityPreset,
    fps_cap: u32,
    audio: AudioEngine,
    audio_init_attempted: bool,
    touch_move: Option<(f32, f32)>,
    move_touch: Option<u64>,
    jump_touch: Option<u64>,
    camera_touch: Option<u64>,
    show_touch: bool,
    safe_inset: f32,
    last_footstep: Instant,
    last_present: Instant,
}

impl App {
    fn depth(device: &wgpu::Device, cfg: &wgpu::SurfaceConfiguration) -> wgpu::TextureView {
        device
            .create_texture(&wgpu::TextureDescriptor {
                label: Some("depth"),
                size: wgpu::Extent3d {
                    width: cfg.width,
                    height: cfg.height,
                    depth_or_array_layers: 1,
                },
                mip_level_count: 1,
                sample_count: 1,
                dimension: wgpu::TextureDimension::D2,
                format: wgpu::TextureFormat::Depth32Float,
                usage: wgpu::TextureUsages::RENDER_ATTACHMENT,
                view_formats: &[],
            })
            .create_view(&wgpu::TextureViewDescriptor::default())
    }

    async fn new(window: Arc<winit::window::Window>, play: Option<Arc<PlayBridge>>) -> Self {
        let size = window.inner_size();
        let instance = wgpu::Instance::new(wgpu::InstanceDescriptor {
            backends: wgpu::Backends::PRIMARY,
            ..Default::default()
        });
        let surface = instance.create_surface(window.clone()).expect("surface");
        let adapter = instance
            .request_adapter(&wgpu::RequestAdapterOptions {
                power_preference: wgpu::PowerPreference::HighPerformance,
                compatible_surface: Some(&surface),
                force_fallback_adapter: false,
            })
            .await
            .expect("adapter");
        let (device, queue) = adapter
            .request_device(
                &wgpu::DeviceDescriptor {
                    label: Some("dev"),
                    required_features: wgpu::Features::empty(),
                    required_limits: wgpu::Limits::default(),
                },
                None,
            )
            .await
            .expect("device");
        let caps = surface.get_capabilities(&adapter);
        let format = caps
            .formats
            .iter()
            .copied()
            .find(|f| f.is_srgb())
            .unwrap_or(caps.formats[0]);
        let config = wgpu::SurfaceConfiguration {
            usage: wgpu::TextureUsages::RENDER_ATTACHMENT,
            format,
            width: size.width.max(1),
            height: size.height.max(1),
            present_mode: caps.present_modes[0],
            alpha_mode: caps.alpha_modes[0],
            view_formats: vec![],
            desired_maximum_frame_latency: 2,
        };
        surface.configure(&device, &config);
        let depth = Self::depth(&device, &config);
        let content = find_content();

        let ub_layout = device.create_bind_group_layout(&wgpu::BindGroupLayoutDescriptor {
            label: None,
            entries: &[wgpu::BindGroupLayoutEntry {
                binding: 0,
                visibility: wgpu::ShaderStages::VERTEX | wgpu::ShaderStages::FRAGMENT,
                ty: wgpu::BindingType::Buffer {
                    ty: wgpu::BufferBindingType::Uniform,
                    has_dynamic_offset: false,
                    min_binding_size: None,
                },
                count: None,
            }],
        });

        let make_pipe = |shader_src: &str,
                         vstride: u64,
                         attrs: &[wgpu::VertexAttribute],
                         label: &str,
                         depth_compare: Option<wgpu::CompareFunction>,
                         depth_write: bool| {
            let shader = device.create_shader_module(wgpu::ShaderModuleDescriptor {
                label: Some(label),
                source: wgpu::ShaderSource::Wgsl(shader_src.into()),
            });
            let pl = device.create_pipeline_layout(&wgpu::PipelineLayoutDescriptor {
                label: Some(label),
                bind_group_layouts: &[&ub_layout],
                push_constant_ranges: &[],
            });
            device.create_render_pipeline(&wgpu::RenderPipelineDescriptor {
                label: Some(label),
                layout: Some(&pl),
                vertex: wgpu::VertexState {
                    module: &shader,
                    entry_point: "vs_main",
                    buffers: &[wgpu::VertexBufferLayout {
                        array_stride: vstride,
                        step_mode: wgpu::VertexStepMode::Vertex,
                        attributes: attrs,
                    }],
                },
                fragment: Some(wgpu::FragmentState {
                    module: &shader,
                    entry_point: "fs_main",
                    targets: &[Some(wgpu::ColorTargetState {
                        format,
                        blend: Some(wgpu::BlendState::REPLACE),
                        write_mask: wgpu::ColorWrites::ALL,
                    })],
                }),
                primitive: wgpu::PrimitiveState {
                    topology: wgpu::PrimitiveTopology::TriangleList,
                    cull_mode: None,
                    ..Default::default()
                },
                depth_stencil: depth_compare.map(|compare| wgpu::DepthStencilState {
                    format: wgpu::TextureFormat::Depth32Float,
                    depth_write_enabled: depth_write,
                    depth_compare: compare,
                    stencil: wgpu::StencilState::default(),
                    bias: wgpu::DepthBiasState::default(),
                }),
                multisample: Default::default(),
                multiview: None,
            })
        };

        let sky_pipe = make_pipe(
            SKY_WGSL,
            12,
            &wgpu::vertex_attr_array![0 => Float32x3],
            "sky",
            Some(wgpu::CompareFunction::Always),
            false,
        );
        let ground_pipe = make_pipe(
            GROUND_WGSL,
            20,
            &wgpu::vertex_attr_array![0 => Float32x3, 1 => Float32x2],
            "ground",
            Some(wgpu::CompareFunction::Less),
            true,
        );
        let lit_pipe = make_pipe(
            LIT_WGSL,
            24,
            &wgpu::vertex_attr_array![0 => Float32x3, 1 => Float32x3],
            "lit",
            Some(wgpu::CompareFunction::Less),
            true,
        );

        let sky_v = sky_cube_verts();
        let sky_vb = device.create_buffer(&wgpu::BufferDescriptor {
            label: Some("sky-vb"),
            size: (sky_v.len() * 12) as u64,
            usage: wgpu::BufferUsages::VERTEX | wgpu::BufferUsages::COPY_DST,
            mapped_at_creation: false,
        });
        queue.write_buffer(&sky_vb, 0, bytemuck::cast_slice(&sky_v));
        let sky_ub = device.create_buffer(&wgpu::BufferDescriptor {
            label: Some("sky-u"),
            size: std::mem::size_of::<MatTintU>() as u64,
            usage: wgpu::BufferUsages::UNIFORM | wgpu::BufferUsages::COPY_DST,
            mapped_at_creation: false,
        });
        let sky_bg = device.create_bind_group(&wgpu::BindGroupDescriptor {
            label: None,
            layout: &ub_layout,
            entries: &[wgpu::BindGroupEntry {
                binding: 0,
                resource: sky_ub.as_entire_binding(),
            }],
        });

        // Match the server physics ground (half-extent 200) so walking stays on the visible plane.
        let s = 200.0f32;
        let ground = [
            MeshVertex {
                position: [-s, 0.0, -s],
                uv: [-s, -s],
            },
            MeshVertex {
                position: [s, 0.0, -s],
                uv: [s, -s],
            },
            MeshVertex {
                position: [s, 0.0, s],
                uv: [s, s],
            },
            MeshVertex {
                position: [-s, 0.0, -s],
                uv: [-s, -s],
            },
            MeshVertex {
                position: [s, 0.0, s],
                uv: [s, s],
            },
            MeshVertex {
                position: [-s, 0.0, s],
                uv: [-s, s],
            },
        ];
        let ground_vb = device.create_buffer(&wgpu::BufferDescriptor {
            label: Some("ground-vb"),
            size: (ground.len() * 20) as u64,
            usage: wgpu::BufferUsages::VERTEX | wgpu::BufferUsages::COPY_DST,
            mapped_at_creation: false,
        });
        queue.write_buffer(&ground_vb, 0, bytemuck::cast_slice(&ground));
        let ground_ub = device.create_buffer(&wgpu::BufferDescriptor {
            label: Some("ground-u"),
            size: std::mem::size_of::<MatTintU>() as u64,
            usage: wgpu::BufferUsages::UNIFORM | wgpu::BufferUsages::COPY_DST,
            mapped_at_creation: false,
        });
        let ground_bg = device.create_bind_group(&wgpu::BindGroupDescriptor {
            label: None,
            layout: &ub_layout,
            entries: &[wgpu::BindGroupEntry {
                binding: 0,
                resource: ground_ub.as_entire_binding(),
            }],
        });

        let load_avatar_mesh = |name: &str| {
            content
                .as_ref()
                .and_then(|c| {
                    let p = c.join(format!("avatar/{name}.mesh"));
                    load_mesh_file(&p).ok()
                })
                .unwrap_or_else(unit_cube)
        };
        let head_mesh = unit_cube();
        let torso_mesh = load_avatar_mesh("torso");
        let limb_mesh = unit_cube();
        let mut avatar = Vec::new();
        if play.is_none() {
            let models = classic_models(Vec3::ZERO, BodyPose::idle());
            let colors = classic_colors([0.16, 0.45, 0.86, 1.0], [0.18, 0.42, 0.28, 1.0]);
            for part in 0..CLASSIC_PARTS {
                let mesh = match part {
                    0 => &head_mesh,
                    1 => &torso_mesh,
                    _ => &limb_mesh,
                };
                avatar.push(upload_mesh(
                    &device,
                    &queue,
                    &ub_layout,
                    mesh,
                    colors[part],
                    models[part],
                    "demo-part",
                ));
            }
        }

        let scenery_specs = play_scenery();
        let scenery_boxes = scenery_specs
            .iter()
            .map(|(scene_box, _)| *scene_box)
            .collect();
        let mut scenery = Vec::new();
        for (scene_box, color) in scenery_specs {
            scenery.push(upload_mesh(
                &device,
                &queue,
                &ub_layout,
                &limb_mesh,
                color,
                Mat4::from_translation(scene_box.center) * Mat4::from_scale(scene_box.half),
                "scenery",
            ));
        }

        let hud = Hud::new(&device, &queue, format, content.as_deref());
        log::info!("windowed client ready");

        Self {
            surface,
            device,
            queue,
            config,
            size,
            depth,
            sky_pipe,
            sky_vb,
            sky_vc: sky_v.len() as u32,
            sky_ub,
            sky_bg,
            ground_pipe,
            ground_vb,
            ground_vc: 6,
            ground_ub,
            ground_bg,
            lit_pipe,
            lit_layout: ub_layout,
            head_mesh,
            torso_mesh,
            limb_mesh,
            avatar,
            scenery,
            scenery_boxes,
            hud,
            yaw: 0.0,
            pitch: -0.18,
            camera_distance: 12.0,
            play,
            held_keys: HashSet::new(),
            body_anims: HashMap::new(),
            last_frame: Instant::now(),
            cursor: (0.0, 0.0),
            menu_open: false,
            menu_tab: MenuTab::Players,
            list_scroll: 0,
            right_drag: false,
            chat_open: false,
            chat_draft: String::new(),
            quality: QualityPreset::High,
            fps_cap: 60,
            audio: AudioEngine::silent(),
            audio_init_attempted: false,
            touch_move: None,
            move_touch: None,
            jump_touch: None,
            camera_touch: None,
            show_touch: cfg!(target_os = "ios"),
            safe_inset: if cfg!(target_os = "ios") { 24.0 } else { 0.0 },
            last_footstep: Instant::now(),
            last_present: Instant::now(),
        }
    }

    fn sync_play_avatars(&mut self) {
        let Some(play) = self.play.as_ref() else {
            return;
        };
        let now = Instant::now();
        let dt = now.duration_since(self.last_frame).as_secs_f32();
        self.last_frame = now;
        let characters = play.characters();
        let needed = characters.len() * CLASSIC_PARTS;
        while self.avatar.len() < needed {
            let part = self.avatar.len() % CLASSIC_PARTS;
            let mesh = match part {
                0 => self.head_mesh.clone(),
                1 => self.torso_mesh.clone(),
                _ => self.limb_mesh.clone(),
            };
            self.avatar.push(upload_mesh(
                &self.device,
                &self.queue,
                &self.lit_layout,
                &mesh,
                [1.0, 1.0, 1.0, 1.0],
                Mat4::IDENTITY,
                "play-part",
            ));
        }
        self.avatar.truncate(needed);

        let live: HashSet<u64> = characters
            .iter()
            .map(|character| character.player_id)
            .collect();
        self.body_anims
            .retain(|player_id, _| live.contains(player_id));

        for (index, character) in characters.iter().enumerate() {
            let feet = feet_from_physics(character.position);
            let anim = self
                .body_anims
                .entry(character.player_id)
                .or_insert(BodyAnim {
                    last: feet,
                    yaw: 0.0,
                    phase: 0.0,
                    speed: 0.0,
                });
            let pose = step_body_anim(anim, feet, dt);
            if character.is_local
                && pose.jump < 0.5
                && anim.speed > 1.0
                && self.last_footstep.elapsed().as_secs_f32() > 0.32
            {
                self.audio.play(SoundId::Footstep);
                self.last_footstep = Instant::now();
            }
            let (shirt, pants) = if character.is_local {
                ([0.16, 0.45, 0.86, 1.0], [0.18, 0.42, 0.28, 1.0])
            } else {
                ([0.22, 0.68, 0.38, 1.0], [0.28, 0.32, 0.55, 1.0])
            };
            let models = classic_models(feet, pose);
            let colors = classic_colors(shirt, pants);
            for part in 0..CLASSIC_PARTS {
                if let Some(mesh) = self.avatar.get_mut(index * CLASSIC_PARTS + part) {
                    mesh.model = models[part];
                    mesh.color = colors[part];
                }
            }
        }
    }

    fn camera_focus(&self) -> Vec3 {
        if let Some(play) = self.play.as_ref() {
            if let Some(local) = play
                .characters()
                .into_iter()
                .find(|character| character.is_local)
            {
                return feet_from_physics(local.position) + Vec3::new(0.0, 3.15, 0.0);
            }
        }
        Vec3::new(0.0, 3.15, 0.0)
    }

    fn ensure_audio_device(&mut self) {
        if !self.audio_init_attempted && cfg!(target_os = "windows") {
            self.audio_init_attempted = true;
            self.audio = AudioEngine::with_device();
        }
    }

    fn apply_held_movement(&self) {
        let Some(play) = self.play.as_ref() else {
            return;
        };
        let (mut move_x, mut move_z) = movement_from_keys(
            self.held_keys.contains(&KeyCode::KeyW),
            self.held_keys.contains(&KeyCode::KeyS),
            self.held_keys.contains(&KeyCode::KeyA),
            self.held_keys.contains(&KeyCode::KeyD),
        );
        if let Some((touch_x, touch_z)) = self.touch_move {
            move_x = touch_x;
            move_z = touch_z;
        }
        let (world_x, world_z) = camera_relative_move(move_x, move_z, self.yaw);
        play.set_move(world_x, world_z);
        play.set_jump_held(self.held_keys.contains(&KeyCode::Space));
    }

    fn resize(&mut self, size: winit::dpi::PhysicalSize<u32>) {
        if size.width == 0 || size.height == 0 {
            return;
        }
        self.size = size;
        self.config.width = size.width;
        self.config.height = size.height;
        self.surface.configure(&self.device, &self.config);
        self.depth = Self::depth(&self.device, &self.config);
    }

    fn render(&mut self) -> Result<(), wgpu::SurfaceError> {
        let tint = [1.0, 1.0, 1.0, 1.0];
        let light = Vec3::new(-0.35, 0.85, 0.40).normalize();

        self.sync_play_avatars();
        let focus = self.camera_focus();
        let eye = camera_eye(
            focus,
            self.yaw,
            self.pitch,
            self.camera_distance,
            &self.scenery_boxes,
        );
        let view = Mat4::look_at_rh(eye, focus, Vec3::Y);
        let proj = Mat4::perspective_rh(
            50f32.to_radians(),
            self.config.width as f32 / self.config.height as f32,
            0.1,
            800.0,
        );
        let vp = proj * view;
        let (_, view_rotation, _) = view.to_scale_rotation_translation();
        let sky_vp = proj * Mat4::from_quat(view_rotation);

        let frame = self.surface.get_current_texture()?;
        let view_tex = frame
            .texture
            .create_view(&wgpu::TextureViewDescriptor::default());
        let mut encoder = self
            .device
            .create_command_encoder(&wgpu::CommandEncoderDescriptor { label: None });

        {
            let mut pass = encoder.begin_render_pass(&wgpu::RenderPassDescriptor {
                label: None,
                color_attachments: &[Some(wgpu::RenderPassColorAttachment {
                    view: &view_tex,
                    resolve_target: None,
                    ops: wgpu::Operations {
                        load: wgpu::LoadOp::Clear(wgpu::Color {
                            r: 0.2,
                            g: 0.3,
                            b: 0.45,
                            a: 1.0,
                        }),
                        store: wgpu::StoreOp::Store,
                    },
                })],
                depth_stencil_attachment: Some(wgpu::RenderPassDepthStencilAttachment {
                    view: &self.depth,
                    depth_ops: Some(wgpu::Operations {
                        load: wgpu::LoadOp::Clear(1.0),
                        store: wgpu::StoreOp::Store,
                    }),
                    stencil_ops: None,
                }),
                occlusion_query_set: None,
                timestamp_writes: None,
            });

            let sky_u = MatTintU {
                view_proj: sky_vp.to_cols_array_2d(),
                tint,
            };
            self.queue
                .write_buffer(&self.sky_ub, 0, bytemuck::bytes_of(&sky_u));
            pass.set_pipeline(&self.sky_pipe);
            pass.set_bind_group(0, &self.sky_bg, &[]);
            pass.set_vertex_buffer(0, self.sky_vb.slice(..));
            pass.draw(0..self.sky_vc, 0..1);

            let ground_u = MatTintU {
                view_proj: vp.to_cols_array_2d(),
                tint,
            };
            self.queue
                .write_buffer(&self.ground_ub, 0, bytemuck::bytes_of(&ground_u));
            pass.set_pipeline(&self.ground_pipe);
            pass.set_bind_group(0, &self.ground_bg, &[]);
            pass.set_vertex_buffer(0, self.ground_vb.slice(..));
            pass.draw(0..self.ground_vc, 0..1);

            pass.set_pipeline(&self.lit_pipe);
            let view_distance = self.quality.view_distance();
            let focus = self.camera_focus();
            for (index, part) in self.scenery.iter().enumerate() {
                if let Some(scene_box) = self.scenery_boxes.get(index) {
                    if (scene_box.center - focus).length() > view_distance {
                        continue;
                    }
                }
                let u = LitU {
                    view_proj: vp.to_cols_array_2d(),
                    model: part.model.to_cols_array_2d(),
                    color: part.color,
                    light_dir: [light.x, light.y, light.z, 0.0],
                };
                self.queue.write_buffer(&part.ub, 0, bytemuck::bytes_of(&u));
                pass.set_bind_group(0, &part.bg, &[]);
                pass.set_vertex_buffer(0, part.vb.slice(..));
                pass.set_index_buffer(part.ib.slice(..), wgpu::IndexFormat::Uint32);
                pass.draw_indexed(0..part.count, 0, 0..1);
            }
            for part in self.avatar.iter() {
                let u = LitU {
                    view_proj: vp.to_cols_array_2d(),
                    model: part.model.to_cols_array_2d(),
                    color: part.color,
                    light_dir: [light.x, light.y, light.z, 0.0],
                };
                self.queue.write_buffer(&part.ub, 0, bytemuck::bytes_of(&u));
                pass.set_bind_group(0, &part.bg, &[]);
                pass.set_vertex_buffer(0, part.vb.slice(..));
                pass.set_index_buffer(part.ib.slice(..), wgpu::IndexFormat::Uint32);
                pass.draw_indexed(0..part.count, 0, 0..1);
            }

            let roster = self
                .play
                .as_ref()
                .map(|play| {
                    play.roster()
                        .into_iter()
                        .map(|entry| HudRosterRow {
                            username: entry.username,
                            badge: entry.badge,
                        })
                        .collect::<Vec<_>>()
                })
                .unwrap_or_default();
            let chat_lines = self
                .play
                .as_ref()
                .map(|play| play.chat())
                .unwrap_or_default();
            let hud_frame = HudFrame {
                show_menu: self.play.is_some(),
                menu_open: self.menu_open,
                menu_tab: self.menu_tab,
                roster: &roster,
                list_scroll: self.list_scroll,
                chat_open: self.chat_open,
                chat_lines: &chat_lines,
                chat_draft: &self.chat_draft,
                quality_label: self.quality.label(),
                fps_cap: self.fps_cap,
                show_touch: self.show_touch,
                safe_inset: self.safe_inset,
            };
            self.hud.draw(
                &self.queue,
                &mut pass,
                self.config.width as f32,
                self.config.height as f32,
                &hud_frame,
            );
        }

        self.queue.submit(Some(encoder.finish()));
        frame.present();
        Ok(())
    }
}

fn run_window(title: &str, play: Option<Arc<PlayBridge>>) {
    env_logger::Builder::from_env(env_logger::Env::default().default_filter_or("info")).init();
    let event_loop = EventLoop::new().expect("event loop");
    let window = Arc::new(
        WindowBuilder::new()
            .with_title(title)
            .with_inner_size(LogicalSize::new(1280, 720))
            .build(&event_loop)
            .expect("window"),
    );
    let mut app = pollster::block_on(App::new(window.clone(), play.clone()));
    event_loop
        .run(move |event, elwt| match event {
            Event::WindowEvent { event, .. } => match event {
                WindowEvent::CloseRequested => elwt.exit(),
                WindowEvent::Resized(size) => app.resize(size),
                WindowEvent::CursorMoved { position, .. } => {
                    let next = (position.x as f32, position.y as f32);
                    if app.right_drag {
                        let dx = next.0 - app.cursor.0;
                        let dy = next.1 - app.cursor.1;
                        app.yaw -= dx * 0.005;
                        app.pitch = (app.pitch - dy * 0.004).clamp(-1.15, 0.45);
                        app.apply_held_movement();
                    }
                    app.cursor = next;
                }
                WindowEvent::Touch(touch) => {
                    let x = touch.location.x as f32;
                    let y = touch.location.y as f32;
                    let height = app.size.height as f32;
                    let width = app.size.width as f32;
                    match touch.phase {
                        winit::event::TouchPhase::Started => {
                            if play.is_some() && menu_button_contains_inset(x, y, app.safe_inset) {
                                app.menu_open = !app.menu_open;
                                app.list_scroll = 0;
                                app.audio.play(SoundId::UiClick);
                            } else if play.is_some() && chat_button_contains(x, y, app.safe_inset) {
                                app.chat_open = !app.chat_open;
                            } else if app.menu_open {
                                if let Some(tab) = menu_tab_at(x, y, app.safe_inset) {
                                    app.menu_tab = tab;
                                } else if app.menu_tab == MenuTab::Settings
                                    && settings_quality_contains(x, y, app.safe_inset)
                                {
                                    app.quality = app.quality.next();
                                } else if app.menu_tab == MenuTab::Settings
                                    && settings_fps_contains(x, y, app.safe_inset)
                                {
                                    app.fps_cap = next_fps_cap(app.fps_cap);
                                }
                            } else if y > height - 160.0 && x < 140.0 {
                                app.move_touch = Some(touch.id);
                                let cx = 76.0;
                                let cy = height - 100.0;
                                app.touch_move = Some((
                                    ((x - cx) / 48.0).clamp(-1.0, 1.0),
                                    ((y - cy) / 48.0).clamp(-1.0, 1.0),
                                ));
                                app.apply_held_movement();
                            } else if y > height - 160.0 && x > width - 140.0 {
                                app.jump_touch = Some(touch.id);
                                if let Some(play) = play.as_ref() {
                                    play.set_jump_held(true);
                                }
                            } else {
                                app.camera_touch = Some(touch.id);
                                app.cursor = (x, y);
                            }
                        }
                        winit::event::TouchPhase::Moved => {
                            if app.move_touch == Some(touch.id) {
                                let cx = 76.0;
                                let cy = height - 100.0;
                                app.touch_move = Some((
                                    ((x - cx) / 48.0).clamp(-1.0, 1.0),
                                    ((y - cy) / 48.0).clamp(-1.0, 1.0),
                                ));
                                app.apply_held_movement();
                            } else if app.camera_touch == Some(touch.id) {
                                let dx = x - app.cursor.0;
                                let dy = y - app.cursor.1;
                                app.yaw -= dx * 0.005;
                                app.pitch = (app.pitch - dy * 0.004).clamp(-1.15, 0.45);
                                app.cursor = (x, y);
                            }
                        }
                        winit::event::TouchPhase::Ended | winit::event::TouchPhase::Cancelled => {
                            if app.move_touch == Some(touch.id) {
                                app.move_touch = None;
                                app.touch_move = None;
                                app.apply_held_movement();
                            }
                            if app.jump_touch == Some(touch.id) {
                                app.jump_touch = None;
                                if let Some(play) = play.as_ref() {
                                    play.set_jump_held(false);
                                }
                            }
                            if app.camera_touch == Some(touch.id) {
                                app.camera_touch = None;
                            }
                        }
                    }
                }
                WindowEvent::MouseInput { state, button, .. } => match button {
                    MouseButton::Left if state == ElementState::Pressed => {
                        if play.is_some()
                            && menu_button_contains_inset(
                                app.cursor.0,
                                app.cursor.1,
                                app.safe_inset,
                            )
                        {
                            app.menu_open = !app.menu_open;
                            app.list_scroll = 0;
                            app.audio.play(SoundId::UiClick);
                        } else if play.is_some()
                            && chat_button_contains(app.cursor.0, app.cursor.1, app.safe_inset)
                        {
                            app.chat_open = !app.chat_open;
                        } else if app.menu_open {
                            if let Some(tab) =
                                menu_tab_at(app.cursor.0, app.cursor.1, app.safe_inset)
                            {
                                app.menu_tab = tab;
                            } else if app.menu_tab == MenuTab::Settings
                                && settings_quality_contains(
                                    app.cursor.0,
                                    app.cursor.1,
                                    app.safe_inset,
                                )
                            {
                                app.quality = app.quality.next();
                            } else if app.menu_tab == MenuTab::Settings
                                && settings_fps_contains(app.cursor.0, app.cursor.1, app.safe_inset)
                            {
                                app.fps_cap = next_fps_cap(app.fps_cap);
                            }
                        }
                    }
                    MouseButton::Right => {
                        app.right_drag = state == ElementState::Pressed;
                    }
                    _ => {}
                },
                WindowEvent::MouseWheel { delta, .. } => {
                    let step = match delta {
                        MouseScrollDelta::LineDelta(_, y) => y,
                        MouseScrollDelta::PixelDelta(pos) => pos.y as f32 / 40.0,
                    };
                    if app.menu_open {
                        if step < 0.0 {
                            app.list_scroll = app.list_scroll.saturating_add(1);
                        } else if step > 0.0 {
                            app.list_scroll = app.list_scroll.saturating_sub(1);
                        }
                    } else if step != 0.0 {
                        app.camera_distance = (app.camera_distance - step * 1.4).clamp(5.0, 32.0);
                    }
                }
                WindowEvent::KeyboardInput {
                    event:
                        KeyEvent {
                            physical_key: PhysicalKey::Code(code),
                            state,
                            text,
                            ..
                        },
                    ..
                } => {
                    match state {
                        ElementState::Pressed => {
                            if app.chat_open {
                                match code {
                                    KeyCode::Escape => app.chat_open = false,
                                    KeyCode::Enter => {
                                        if let Some(play) = play.as_ref() {
                                            if !app.chat_draft.trim().is_empty() {
                                                play.queue_chat(app.chat_draft.clone());
                                            }
                                        }
                                        app.chat_draft.clear();
                                        app.chat_open = false;
                                    }
                                    KeyCode::Backspace => {
                                        app.chat_draft.pop();
                                    }
                                    _ => {
                                        if let Some(text) = text {
                                            for ch in text.chars() {
                                                if !ch.is_control() && app.chat_draft.len() < 200 {
                                                    app.chat_draft.push(ch);
                                                }
                                            }
                                        }
                                    }
                                }
                            } else {
                                app.held_keys.insert(code);
                                match code {
                                    KeyCode::Escape => {
                                        if play.is_some() {
                                            app.menu_open = !app.menu_open;
                                        } else {
                                            elwt.exit();
                                        }
                                    }
                                    KeyCode::Slash => app.chat_open = true,
                                    KeyCode::KeyL => {
                                        if let Some(play) = play.as_ref() {
                                            play.request_leave();
                                        }
                                        elwt.exit();
                                    }
                                    KeyCode::KeyR => {
                                        if let Some(play) = play.as_ref() {
                                            play.request_reset();
                                        }
                                    }
                                    KeyCode::Space => {
                                        app.audio.play(SoundId::Jump);
                                    }
                                    KeyCode::ArrowLeft => app.yaw += 0.05,
                                    KeyCode::ArrowRight => app.yaw -= 0.05,
                                    KeyCode::ArrowUp => {
                                        app.pitch = (app.pitch + 0.04).clamp(-1.4, 1.4)
                                    }
                                    KeyCode::ArrowDown => {
                                        app.pitch = (app.pitch - 0.04).clamp(-1.4, 1.4)
                                    }
                                    _ => {}
                                }
                            }
                        }
                        ElementState::Released => {
                            app.held_keys.remove(&code);
                        }
                    }
                    app.apply_held_movement();
                }
                WindowEvent::RedrawRequested => {
                    if let Some(play) = play.as_ref() {
                        window.set_title(&format!("Studworks — {}", play.status()));
                    }
                    match app.render() {
                        Ok(()) => {}
                        Err(wgpu::SurfaceError::Lost) => app.resize(app.size),
                        Err(wgpu::SurfaceError::OutOfMemory) => elwt.exit(),
                        Err(e) => log::error!("{e:?}"),
                    }
                }
                _ => {}
            },
            Event::AboutToWait => {
                app.ensure_audio_device();
                let size = window.inner_size();
                if size.width > 0 && size.height > 0 && size != app.size {
                    app.resize(size);
                }
                if play.as_ref().is_some_and(|bridge| bridge.leave_requested()) {
                    elwt.exit();
                }
                let frame_budget = Duration::from_secs_f32(1.0 / app.fps_cap.max(1) as f32);
                let elapsed = app.last_present.elapsed();
                if elapsed >= frame_budget {
                    app.last_present = Instant::now();
                    window.request_redraw();
                    elwt.set_control_flow(ControlFlow::Poll);
                } else {
                    elwt.set_control_flow(ControlFlow::WaitUntil(
                        Instant::now() + (frame_budget - elapsed),
                    ));
                }
            }
            _ => {}
        })
        .expect("run");
}

pub fn run_windowed() {
    run_window("Studworks", None);
}

pub fn run_windowed_play(play: Arc<PlayBridge>) {
    run_window("Studworks", Some(play));
}

#[cfg(test)]
mod tests {
    use super::{
        camera_eye, camera_relative_move, classic_models, feet_from_physics, movement_from_keys,
        play_scenery, BodyPose, SceneBox,
    };
    use glam::Vec3;

    #[test]
    fn wasd_maps_to_clamped_axes() {
        assert_eq!(movement_from_keys(true, false, false, false), (0.0, -1.0));
        assert_eq!(movement_from_keys(false, false, false, true), (1.0, 0.0));
        let (x, z) = movement_from_keys(true, false, false, true);
        assert!((x * x + z * z - 1.0).abs() < 1e-5);
    }

    #[test]
    fn forward_follows_the_camera() {
        let (x, z) = camera_relative_move(0.0, -1.0, 0.0);
        assert!(x.abs() < 1e-5);
        assert!((z + 1.0).abs() < 1e-5);
        let (turned_x, turned_z) = camera_relative_move(0.0, -1.0, std::f32::consts::FRAC_PI_2);
        assert!((turned_x + 1.0).abs() < 1e-4);
        assert!(turned_z.abs() < 1e-4);
    }

    #[test]
    fn camera_pulls_in_before_a_blocking_box() {
        let focus = Vec3::new(0.0, 3.15, 0.0);
        let blocker = SceneBox {
            center: Vec3::new(0.0, 4.0, 8.0),
            half: Vec3::new(2.0, 3.0, 1.0),
        };
        let clear = camera_eye(focus, 0.0, -0.18, 12.0, &[]);
        let pulled = camera_eye(focus, 0.0, -0.18, 12.0, &[blocker]);
        assert!((clear - focus).length() > 10.0);
        assert!((pulled - focus).length() < (clear - focus).length() - 1.0);
        assert!(pulled.z < blocker.center.z - blocker.half.z);
    }

    #[test]
    fn open_spawn_keeps_the_full_camera_distance() {
        let boxes: Vec<SceneBox> = play_scenery()
            .into_iter()
            .map(|(scene_box, _)| scene_box)
            .collect();
        for slot in 0..8 {
            let focus = Vec3::new(slot as f32 * 6.0, 3.15, 0.0);
            let eye = camera_eye(focus, 0.0, -0.18, 12.0, &boxes);
            let open = camera_eye(focus, 0.0, -0.18, 12.0, &[]);
            let kept = (eye - focus).length();
            let full = (open - focus).length();
            assert!(kept > full - 0.5, "slot {slot} kept {kept} of {full}");
        }
    }

    #[test]
    fn camera_stays_out_when_the_player_is_inside_a_canopy() {
        let canopy = SceneBox {
            center: Vec3::new(0.0, 3.6, 0.0),
            half: Vec3::new(1.7, 1.3, 1.7),
        };
        let focus = Vec3::new(0.0, 3.15, 0.0);
        let eye = camera_eye(focus, 0.0, -0.18, 12.0, &[canopy]);
        let open = camera_eye(focus, 0.0, -0.18, 12.0, &[]);
        assert!((eye - open).length() < 1e-3);
    }

    #[test]
    fn zoomed_out_camera_stays_above_the_ground() {
        let focus = Vec3::new(0.0, 3.15, 0.0);
        let eye = camera_eye(focus, 0.0, -1.15, 32.0, &[]);
        assert!(eye.y >= 0.8);
    }

    #[test]
    fn classic_body_stands_on_the_feet() {
        let feet = feet_from_physics([0.0, 0.85, 0.0]);
        assert!((feet.y - 0.0).abs() < 1e-5);
        let models = classic_models(feet, BodyPose::idle());
        let head = models[0].to_scale_rotation_translation().2;
        let left_leg = models[4].to_scale_rotation_translation().2;
        assert!((head.y - 4.6).abs() < 1e-4);
        assert!((left_leg.y - 1.0).abs() < 1e-4);
        assert!(head.y > left_leg.y);
    }

    #[test]
    fn walk_and_jump_poses_move_the_limbs() {
        let feet = feet_from_physics([0.0, 0.85, 0.0]);
        let idle = classic_models(feet, BodyPose::idle());
        let walk = classic_models(
            feet,
            BodyPose {
                yaw: 0.0,
                swing: 0.7,
                jump: 0.0,
            },
        );
        let jump = classic_models(
            feet,
            BodyPose {
                yaw: 0.0,
                swing: 0.0,
                jump: 1.0,
            },
        );
        let idle_arm = idle[2].to_scale_rotation_translation().2;
        let walk_arm = walk[2].to_scale_rotation_translation().2;
        let jump_arm = jump[2].to_scale_rotation_translation().2;
        assert!((walk_arm - idle_arm).length() > 0.15);
        assert!((jump_arm - idle_arm).length() > 0.15);
    }
}
