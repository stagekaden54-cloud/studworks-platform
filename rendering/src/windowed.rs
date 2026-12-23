//! Windowed client: day/night sky tint, textured/solid ground, lit avatar, HUD, look.
//! Full long-form renderer is in git history (f532475 on the 2016 rewrite branch);
//! this is a compact restore that compiles and runs without multi-file includes.

use std::collections::HashSet;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::Instant;

use crate::hud::Hud;
use crate::mesh::{load_mesh_file, unit_cube, LitVertex, LoadedMesh};
use bytemuck::{Pod, Zeroable};
use glam::{Mat4, Vec3};
use winit::{
    dpi::LogicalSize,
    event::{ElementState, Event, KeyEvent, WindowEvent},
    event_loop::EventLoop,
    keyboard::{KeyCode, PhysicalKey},
    window::WindowBuilder,
};

/// One character the play window should draw from server-authoritative state.
#[derive(Clone, Copy, Debug)]
pub struct PlayCharacter {
    pub position: [f32; 3],
    pub is_local: bool,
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
    controls: PlayControls,
    status: String,
    jump_held: bool,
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
                controls: PlayControls::default(),
                status: "Connecting".to_owned(),
                jump_held: false,
            }),
        }
    }

    pub fn set_characters(&self, characters: Vec<PlayCharacter>) {
        if let Ok(mut inner) = self.inner.lock() {
            inner.characters = characters;
        }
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
}

impl Default for PlayBridge {
    fn default() -> Self {
        Self::new()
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

const SKY_WGSL: &str = r#"
struct U { view_proj: mat4x4<f32>, tint: vec4<f32> };
@group(0) @binding(0) var<uniform> u: U;
struct VO { @builtin(position) pos: vec4<f32>, @location(0) y: f32 };
@vertex fn vs_main(@location(0) p: vec3<f32>) -> VO {
    var o: VO;
    var c = u.view_proj * vec4<f32>(p, 1.0);
    o.pos = vec4<f32>(c.xy, c.w, c.w);
    o.y = p.y;
    return o;
}
@fragment fn fs_main(i: VO) -> @location(0) vec4<f32> {
    let t = clamp(i.y * 0.5 + 0.5, 0.0, 1.0);
    let top = vec3<f32>(0.35, 0.55, 0.95);
    let bot = vec3<f32>(0.75, 0.85, 1.0);
    let sky = mix(bot, top, t);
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
    let c = vec3<f32>(0.25, 0.55, 0.22);
    let stripe = step(0.5, fract(i.uv.x * 8.0 + i.uv.y * 8.0));
    let g = mix(c, c * 0.85, stripe);
    return vec4<f32>(g * u.tint.rgb, 1.0);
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
    let nd = max(dot(normalize(i.n), normalize(u.light_dir.xyz)), 0.15);
    return vec4<f32>(u.color.rgb * nd, 1.0);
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
    [
        PathBuf::from("content"),
        PathBuf::from("../content"),
        PathBuf::from("../../content"),
    ]
    .into_iter()
    .find(|p| p.is_dir())
}

fn sky_tint(time: f32) -> [f32; 4] {
    let t = time.rem_euclid(1.0);
    let day = [1.0, 1.0, 1.0, 1.0];
    let night = [0.08, 0.10, 0.22, 1.0];
    let dawn = [1.0, 0.65, 0.45, 1.0];
    let lerp = |a: [f32; 4], b: [f32; 4], u: f32| {
        [
            a[0] + (b[0] - a[0]) * u,
            a[1] + (b[1] - a[1]) * u,
            a[2] + (b[2] - a[2]) * u,
            1.0,
        ]
    };
    if t < 0.25 {
        lerp(night, dawn, (t / 0.25).clamp(0.0, 1.0))
    } else if t < 0.35 {
        lerp(dawn, day, ((t - 0.25) / 0.10).clamp(0.0, 1.0))
    } else if t < 0.70 {
        day
    } else {
        lerp(day, night, ((t - 0.70) / 0.30).clamp(0.0, 1.0))
    }
}

fn sun_dir(time: f32) -> Vec3 {
    let a = (time.rem_euclid(1.0) - 0.25) * std::f32::consts::TAU;
    Vec3::new(a.cos(), a.sin(), 0.15).normalize()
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
    avatar: Vec<MeshGpu>,
    hud: Hud,
    yaw: f32,
    pitch: f32,
    time: f32,
    last: Instant,
    play: Option<Arc<PlayBridge>>,
    held_keys: HashSet<KeyCode>,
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
        let tiles = 40.0f32;
        let ground = [
            MeshVertex {
                position: [-s, 0.0, -s],
                uv: [0.0, 0.0],
            },
            MeshVertex {
                position: [s, 0.0, -s],
                uv: [tiles, 0.0],
            },
            MeshVertex {
                position: [s, 0.0, s],
                uv: [tiles, tiles],
            },
            MeshVertex {
                position: [-s, 0.0, -s],
                uv: [0.0, 0.0],
            },
            MeshVertex {
                position: [s, 0.0, s],
                uv: [tiles, tiles],
            },
            MeshVertex {
                position: [-s, 0.0, s],
                uv: [0.0, tiles],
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
        let head_mesh = load_avatar_mesh("head");
        let torso_mesh = load_avatar_mesh("torso");
        let mut avatar = Vec::new();
        if play.is_none() {
            avatar.push(upload_mesh(
                &device,
                &queue,
                &ub_layout,
                &head_mesh,
                [1.0, 0.85, 0.7, 1.0],
                Mat4::from_translation(Vec3::new(0.0, 5.0, 0.0)),
                "head",
            ));
            avatar.push(upload_mesh(
                &device,
                &queue,
                &ub_layout,
                &torso_mesh,
                [0.2, 0.55, 0.9, 1.0],
                Mat4::from_translation(Vec3::new(0.0, 3.0, 0.0))
                    * Mat4::from_scale(Vec3::new(2.0, 2.0, 1.0)),
                "torso",
            ));
        }

        let hud = Hud::new(&device, &queue, format, content.as_deref());
        log::info!("windowed client ready (compact renderer)");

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
            avatar,
            hud,
            yaw: 0.0,
            pitch: -0.25,
            time: 0.35,
            last: Instant::now(),
            play,
            held_keys: HashSet::new(),
        }
    }

    fn sync_play_avatars(&mut self) {
        let Some(play) = self.play.as_ref() else {
            return;
        };
        let characters = play.characters();
        let needed = characters.len() * 2;
        while self.avatar.len() < needed {
            let index = self.avatar.len();
            let is_head = index % 2 == 0;
            let mesh = if is_head {
                self.head_mesh.clone()
            } else {
                self.torso_mesh.clone()
            };
            self.avatar.push(upload_mesh(
                &self.device,
                &self.queue,
                &self.lit_layout,
                &mesh,
                [1.0, 1.0, 1.0, 1.0],
                Mat4::IDENTITY,
                if is_head { "play-head" } else { "play-torso" },
            ));
        }
        self.avatar.truncate(needed);

        for (index, character) in characters.iter().enumerate() {
            let origin = Vec3::from_array(character.position);
            let torso_color = if character.is_local {
                [0.2, 0.55, 0.9, 1.0]
            } else {
                [0.25, 0.7, 0.35, 1.0]
            };
            if let Some(head) = self.avatar.get_mut(index * 2) {
                head.color = [1.0, 0.85, 0.7, 1.0];
                head.model = Mat4::from_translation(origin + Vec3::new(0.0, 2.0, 0.0));
            }
            if let Some(torso) = self.avatar.get_mut(index * 2 + 1) {
                torso.color = torso_color;
                torso.model =
                    Mat4::from_translation(origin) * Mat4::from_scale(Vec3::new(2.0, 2.0, 1.0));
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
                return Vec3::from_array(local.position);
            }
        }
        Vec3::new(0.0, 3.0, 0.0)
    }

    fn apply_held_movement(&self) {
        let Some(play) = self.play.as_ref() else {
            return;
        };
        let (move_x, move_z) = movement_from_keys(
            self.held_keys.contains(&KeyCode::KeyW),
            self.held_keys.contains(&KeyCode::KeyS),
            self.held_keys.contains(&KeyCode::KeyA),
            self.held_keys.contains(&KeyCode::KeyD),
        );
        play.set_move(move_x, move_z);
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
        let dt = self.last.elapsed().as_secs_f32();
        self.last = Instant::now();
        self.time = (self.time + dt * 0.02).rem_euclid(1.0);
        let tint = sky_tint(self.time);
        let light = sun_dir(self.time);

        self.sync_play_avatars();
        let focus = self.camera_focus();
        let eye = Vec3::new(
            focus.x + self.yaw.sin() * 12.0,
            focus.y + 3.0 + self.pitch * 4.0,
            focus.z + self.yaw.cos() * 12.0,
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
            for part in &self.avatar {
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

            self.hud.draw(
                &self.queue,
                &mut pass,
                self.config.width as f32,
                self.config.height as f32,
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
                WindowEvent::KeyboardInput {
                    event:
                        KeyEvent {
                            physical_key: PhysicalKey::Code(code),
                            state,
                            ..
                        },
                    ..
                } => {
                    match state {
                        ElementState::Pressed => {
                            app.held_keys.insert(code);
                            match code {
                                KeyCode::Escape => elwt.exit(),
                                KeyCode::ArrowLeft => app.yaw += 0.05,
                                KeyCode::ArrowRight => app.yaw -= 0.05,
                                KeyCode::ArrowUp => app.pitch = (app.pitch + 0.04).clamp(-1.4, 1.4),
                                KeyCode::ArrowDown => {
                                    app.pitch = (app.pitch - 0.04).clamp(-1.4, 1.4)
                                }
                                _ => {}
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
            Event::AboutToWait => window.request_redraw(),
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
    use super::movement_from_keys;

    #[test]
    fn wasd_maps_to_clamped_axes() {
        assert_eq!(movement_from_keys(true, false, false, false), (0.0, -1.0));
        assert_eq!(movement_from_keys(false, false, false, true), (1.0, 0.0));
        let (x, z) = movement_from_keys(true, false, false, true);
        assert!((x * x + z * z - 1.0).abs() < 1e-5);
    }
}
