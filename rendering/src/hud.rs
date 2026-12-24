//! Classic Studworks HUD: health bar + backpack icon.
//!
//! Assets under `content/textures/ui/`:
//!   Health-BKG-Left-Cap.png, Health-BKG-Center.png, Health-BKG-Right-Cap.png
//!   Backpack/Backpack.png

use std::path::Path;

use bytemuck::{Pod, Zeroable};
use glam::Mat4;

const UI_WGSL: &str = r#"
struct U {
    view_proj: mat4x4<f32>,
    tint: vec4<f32>,
    uv_rect: vec4<f32>,
};
@group(0) @binding(0) var<uniform> u: U;
@group(0) @binding(1) var tex: texture_2d<f32>;
@group(0) @binding(2) var samp: sampler;
struct VI {
    @location(0) pos: vec2<f32>,
    @location(1) uv: vec2<f32>,
};
struct VO {
    @builtin(position) clip: vec4<f32>,
    @location(0) uv: vec2<f32>,
};
@vertex
fn vs_main(i: VI) -> VO {
    var o: VO;
    o.clip = u.view_proj * vec4<f32>(i.pos, 0.0, 1.0);
    o.uv = u.uv_rect.xy + i.uv * (u.uv_rect.zw - u.uv_rect.xy);
    return o;
}
@fragment
fn fs_main(i: VO) -> @location(0) vec4<f32> {
    let s = textureSample(tex, samp, i.uv);
    let c = s * u.tint;
    if (c.a < 0.02) { discard; }
    return c;
}
"#;

#[repr(C)]
#[derive(Clone, Copy, Pod, Zeroable)]
struct UiVertex {
    pos: [f32; 2],
    uv: [f32; 2],
}

#[repr(C)]
#[derive(Clone, Copy, Pod, Zeroable)]
struct UiUniform {
    view_proj: [[f32; 4]; 4],
    tint: [f32; 4],
    uv_rect: [f32; 4],
}

struct UiSprite {
    _tex: wgpu::Texture,
    bg: wgpu::BindGroup,
    ub: wgpu::Buffer,
}

const UNIFORM_STRIDE: u64 = 256;
const GLYPH_CAPACITY: usize = 2048;
const BADGE_CAPACITY: usize = 128;

/// Platform badge accepted by the server for one roster row.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum HudPlatformBadge {
    None,
    Windows,
    Ios,
}

/// One name in the player list. Badges appear only for platforms the server accepted.
#[derive(Clone, Debug)]
pub struct HudRosterRow {
    pub username: String,
    pub badge: HudPlatformBadge,
}

/// Active tab in the S system menu.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum MenuTab {
    #[default]
    Players,
    Settings,
    Controls,
}

/// Snapshot of HUD state for one frame.
pub struct HudFrame<'a> {
    pub show_menu: bool,
    pub menu_open: bool,
    pub menu_tab: MenuTab,
    pub roster: &'a [HudRosterRow],
    pub list_scroll: usize,
    pub chat_open: bool,
    pub chat_lines: &'a [String],
    pub chat_draft: &'a str,
    pub quality_label: &'a str,
    pub fps_cap: u32,
    pub show_touch: bool,
    pub safe_inset: f32,
}

const MENU_X: f32 = 16.0;
const MENU_Y: f32 = 16.0;
const MENU_SIZE: f32 = 44.0;

pub fn menu_button_contains_inset(x: f32, y: f32, inset: f32) -> bool {
    let cx = MENU_X + inset + MENU_SIZE * 0.5;
    let cy = MENU_Y + inset + MENU_SIZE * 0.5;
    let dx = x - cx;
    let dy = y - cy;
    dx * dx + dy * dy <= (MENU_SIZE * 0.5) * (MENU_SIZE * 0.5)
}

pub fn chat_button_contains(x: f32, y: f32, inset: f32) -> bool {
    let left = MENU_X + inset + MENU_SIZE + 4.0;
    let top = MENU_Y + inset;
    x >= left && x <= left + 28.0 && y >= top && y <= top + MENU_SIZE
}

pub fn menu_tab_at(x: f32, y: f32, inset: f32) -> Option<MenuTab> {
    let menu_x = MENU_X + inset;
    let panel_y = MENU_Y + inset + MENU_SIZE + 8.0;
    if y < panel_y || y > panel_y + 28.0 || x < menu_x || x > menu_x + 280.0 {
        return None;
    }
    let local = x - menu_x;
    if local < 90.0 {
        Some(MenuTab::Players)
    } else if local < 180.0 {
        Some(MenuTab::Settings)
    } else {
        Some(MenuTab::Controls)
    }
}

pub fn settings_quality_contains(x: f32, y: f32, inset: f32) -> bool {
    let menu_x = MENU_X + inset;
    let panel_y = MENU_Y + inset + MENU_SIZE + 8.0;
    x >= menu_x && x <= menu_x + 280.0 && y >= panel_y + 36.0 && y <= panel_y + 64.0
}

pub fn settings_fps_contains(x: f32, y: f32, inset: f32) -> bool {
    let menu_x = MENU_X + inset;
    let panel_y = MENU_Y + inset + MENU_SIZE + 8.0;
    x >= menu_x && x <= menu_x + 280.0 && y >= panel_y + 64.0 && y <= panel_y + 92.0
}

pub struct Hud {
    pipeline: wgpu::RenderPipeline,
    vb: wgpu::Buffer,
    health_left: UiSprite,
    health_center: UiSprite,
    health_right: UiSprite,
    fill: UiSprite,
    backpack: UiSprite,
    circle: UiSprite,
    panel: UiSprite,
    _font_tex: wgpu::Texture,
    glyph_ub: wgpu::Buffer,
    glyph_bg: wgpu::BindGroup,
    glyph_cursor: std::cell::Cell<usize>,
    _badge_tex: wgpu::Texture,
    badge_ub: wgpu::Buffer,
    badge_bg: wgpu::BindGroup,
    badge_cursor: std::cell::Cell<usize>,
    _ios_tex: wgpu::Texture,
    ios_ub: wgpu::Buffer,
    ios_bg: wgpu::BindGroup,
    ios_cursor: std::cell::Cell<usize>,
    /// 0.0 ..= 1.0
    pub health: f32,
}

fn load_rgba(path: &Path, fallback: [u8; 4]) -> image::RgbaImage {
    image::open(path).map(|i| i.to_rgba8()).unwrap_or_else(|_| {
        let mut img = image::RgbaImage::new(8, 8);
        for p in img.pixels_mut() {
            *p = image::Rgba(fallback);
        }
        img
    })
}

fn solid_rgba(color: [u8; 4]) -> image::RgbaImage {
    let mut img = image::RgbaImage::new(4, 4);
    for p in img.pixels_mut() {
        *p = image::Rgba(color);
    }
    img
}

fn upload_sprite(
    device: &wgpu::Device,
    queue: &wgpu::Queue,
    layout: &wgpu::BindGroupLayout,
    sampler: &wgpu::Sampler,
    img: &image::RgbaImage,
    label: &str,
) -> UiSprite {
    let (w, h) = img.dimensions();
    let tex = device.create_texture(&wgpu::TextureDescriptor {
        label: Some(label),
        size: wgpu::Extent3d {
            width: w,
            height: h,
            depth_or_array_layers: 1,
        },
        mip_level_count: 1,
        sample_count: 1,
        dimension: wgpu::TextureDimension::D2,
        format: wgpu::TextureFormat::Rgba8UnormSrgb,
        usage: wgpu::TextureUsages::TEXTURE_BINDING | wgpu::TextureUsages::COPY_DST,
        view_formats: &[],
    });
    queue.write_texture(
        wgpu::ImageCopyTexture {
            texture: &tex,
            mip_level: 0,
            origin: wgpu::Origin3d::ZERO,
            aspect: wgpu::TextureAspect::All,
        },
        img.as_raw(),
        wgpu::ImageDataLayout {
            offset: 0,
            bytes_per_row: Some(4 * w),
            rows_per_image: Some(h),
        },
        wgpu::Extent3d {
            width: w,
            height: h,
            depth_or_array_layers: 1,
        },
    );
    let view = tex.create_view(&wgpu::TextureViewDescriptor::default());
    let ub = device.create_buffer(&wgpu::BufferDescriptor {
        label: Some(label),
        size: std::mem::size_of::<UiUniform>() as u64,
        usage: wgpu::BufferUsages::UNIFORM | wgpu::BufferUsages::COPY_DST,
        mapped_at_creation: false,
    });
    let bg = device.create_bind_group(&wgpu::BindGroupDescriptor {
        label: Some(label),
        layout,
        entries: &[
            wgpu::BindGroupEntry {
                binding: 0,
                resource: ub.as_entire_binding(),
            },
            wgpu::BindGroupEntry {
                binding: 1,
                resource: wgpu::BindingResource::TextureView(&view),
            },
            wgpu::BindGroupEntry {
                binding: 2,
                resource: wgpu::BindingResource::Sampler(sampler),
            },
        ],
    });
    UiSprite { _tex: tex, bg, ub }
}

impl Hud {
    pub fn new(
        device: &wgpu::Device,
        queue: &wgpu::Queue,
        format: wgpu::TextureFormat,
        content: Option<&Path>,
    ) -> Self {
        let ui_dir = content.map(|c| c.join("textures/ui"));
        let bgl = device.create_bind_group_layout(&wgpu::BindGroupLayoutDescriptor {
            label: Some("ui-bgl"),
            entries: &[
                wgpu::BindGroupLayoutEntry {
                    binding: 0,
                    visibility: wgpu::ShaderStages::VERTEX | wgpu::ShaderStages::FRAGMENT,
                    ty: wgpu::BindingType::Buffer {
                        ty: wgpu::BufferBindingType::Uniform,
                        has_dynamic_offset: true,
                        min_binding_size: None,
                    },
                    count: None,
                },
                wgpu::BindGroupLayoutEntry {
                    binding: 1,
                    visibility: wgpu::ShaderStages::FRAGMENT,
                    ty: wgpu::BindingType::Texture {
                        sample_type: wgpu::TextureSampleType::Float { filterable: true },
                        view_dimension: wgpu::TextureViewDimension::D2,
                        multisampled: false,
                    },
                    count: None,
                },
                wgpu::BindGroupLayoutEntry {
                    binding: 2,
                    visibility: wgpu::ShaderStages::FRAGMENT,
                    ty: wgpu::BindingType::Sampler(wgpu::SamplerBindingType::Filtering),
                    count: None,
                },
            ],
        });
        let sampler = device.create_sampler(&wgpu::SamplerDescriptor {
            address_mode_u: wgpu::AddressMode::ClampToEdge,
            address_mode_v: wgpu::AddressMode::ClampToEdge,
            address_mode_w: wgpu::AddressMode::ClampToEdge,
            mag_filter: wgpu::FilterMode::Linear,
            min_filter: wgpu::FilterMode::Linear,
            ..Default::default()
        });
        let shader = device.create_shader_module(wgpu::ShaderModuleDescriptor {
            label: Some("ui-shader"),
            source: wgpu::ShaderSource::Wgsl(UI_WGSL.into()),
        });
        let pl = device.create_pipeline_layout(&wgpu::PipelineLayoutDescriptor {
            label: Some("ui-pl"),
            bind_group_layouts: &[&bgl],
            push_constant_ranges: &[],
        });
        let pipeline = device.create_render_pipeline(&wgpu::RenderPipelineDescriptor {
            label: Some("ui-pipeline"),
            layout: Some(&pl),
            vertex: wgpu::VertexState {
                module: &shader,
                entry_point: "vs_main",
                buffers: &[wgpu::VertexBufferLayout {
                    array_stride: 16,
                    step_mode: wgpu::VertexStepMode::Vertex,
                    attributes: &wgpu::vertex_attr_array![0 => Float32x2, 1 => Float32x2],
                }],
            },
            fragment: Some(wgpu::FragmentState {
                module: &shader,
                entry_point: "fs_main",
                targets: &[Some(wgpu::ColorTargetState {
                    format,
                    blend: Some(wgpu::BlendState::ALPHA_BLENDING),
                    write_mask: wgpu::ColorWrites::ALL,
                })],
            }),
            primitive: wgpu::PrimitiveState {
                topology: wgpu::PrimitiveTopology::TriangleList,
                cull_mode: None,
                ..Default::default()
            },
            depth_stencil: Some(wgpu::DepthStencilState {
                format: wgpu::TextureFormat::Depth32Float,
                depth_write_enabled: false,
                depth_compare: wgpu::CompareFunction::Always,
                stencil: wgpu::StencilState::default(),
                bias: wgpu::DepthBiasState::default(),
            }),
            multisample: Default::default(),
            multiview: None,
        });

        let quad = [
            UiVertex {
                pos: [0.0, 0.0],
                uv: [0.0, 0.0],
            },
            UiVertex {
                pos: [1.0, 0.0],
                uv: [1.0, 0.0],
            },
            UiVertex {
                pos: [1.0, 1.0],
                uv: [1.0, 1.0],
            },
            UiVertex {
                pos: [0.0, 0.0],
                uv: [0.0, 0.0],
            },
            UiVertex {
                pos: [1.0, 1.0],
                uv: [1.0, 1.0],
            },
            UiVertex {
                pos: [0.0, 1.0],
                uv: [0.0, 1.0],
            },
        ];
        let vb = device.create_buffer(&wgpu::BufferDescriptor {
            label: Some("ui-quad"),
            size: (quad.len() * 16) as u64,
            usage: wgpu::BufferUsages::VERTEX | wgpu::BufferUsages::COPY_DST,
            mapped_at_creation: false,
        });
        queue.write_buffer(&vb, 0, bytemuck::cast_slice(&quad));

        let ui = ui_dir.as_deref();
        let left_img = ui
            .map(|d| load_rgba(&d.join("Health-BKG-Left-Cap.png"), [40, 40, 40, 220]))
            .unwrap_or_else(|| solid_rgba([40, 40, 40, 220]));
        let center_img = ui
            .map(|d| load_rgba(&d.join("Health-BKG-Center.png"), [40, 40, 40, 220]))
            .unwrap_or_else(|| solid_rgba([40, 40, 40, 220]));
        let right_img = ui
            .map(|d| load_rgba(&d.join("Health-BKG-Right-Cap.png"), [40, 40, 40, 220]))
            .unwrap_or_else(|| solid_rgba([40, 40, 40, 220]));
        let pack_img = ui
            .map(|d| load_rgba(&d.join("Backpack/Backpack.png"), [200, 180, 60, 255]))
            .unwrap_or_else(|| solid_rgba([200, 180, 60, 255]));

        let health_left = upload_sprite(device, queue, &bgl, &sampler, &left_img, "hp-left");
        let health_center = upload_sprite(device, queue, &bgl, &sampler, &center_img, "hp-center");
        let health_right = upload_sprite(device, queue, &bgl, &sampler, &right_img, "hp-right");
        let fill = upload_sprite(
            device,
            queue,
            &bgl,
            &sampler,
            &solid_rgba([40, 200, 60, 230]),
            "hp-fill",
        );
        let backpack = upload_sprite(device, queue, &bgl, &sampler, &pack_img, "backpack");
        let circle = upload_sprite(
            device,
            queue,
            &bgl,
            &sampler,
            &circle_image(),
            "menu-circle",
        );
        let panel = upload_sprite(
            device,
            queue,
            &bgl,
            &sampler,
            &solid_rgba([18, 18, 18, 220]),
            "menu-panel",
        );
        let font = upload_sprite(device, queue, &bgl, &sampler, &font_atlas(), "menu-font");
        let font_view = font
            ._tex
            .create_view(&wgpu::TextureViewDescriptor::default());
        let glyph_ub = device.create_buffer(&wgpu::BufferDescriptor {
            label: Some("glyph-u"),
            size: UNIFORM_STRIDE * GLYPH_CAPACITY as u64,
            usage: wgpu::BufferUsages::UNIFORM | wgpu::BufferUsages::COPY_DST,
            mapped_at_creation: false,
        });
        let glyph_bg = device.create_bind_group(&wgpu::BindGroupDescriptor {
            label: Some("glyph-bg"),
            layout: &bgl,
            entries: &[
                wgpu::BindGroupEntry {
                    binding: 0,
                    resource: wgpu::BindingResource::Buffer(wgpu::BufferBinding {
                        buffer: &glyph_ub,
                        offset: 0,
                        size: std::num::NonZeroU64::new(std::mem::size_of::<UiUniform>() as u64),
                    }),
                },
                wgpu::BindGroupEntry {
                    binding: 1,
                    resource: wgpu::BindingResource::TextureView(&font_view),
                },
                wgpu::BindGroupEntry {
                    binding: 2,
                    resource: wgpu::BindingResource::Sampler(&sampler),
                },
            ],
        });
        let windows_badge = upload_sprite(
            device,
            queue,
            &bgl,
            &sampler,
            &windows_badge_image(),
            "windows-badge",
        );
        let badge_view = windows_badge
            ._tex
            .create_view(&wgpu::TextureViewDescriptor::default());
        let badge_ub = device.create_buffer(&wgpu::BufferDescriptor {
            label: Some("badge-u"),
            size: UNIFORM_STRIDE * BADGE_CAPACITY as u64,
            usage: wgpu::BufferUsages::UNIFORM | wgpu::BufferUsages::COPY_DST,
            mapped_at_creation: false,
        });
        let badge_bg = device.create_bind_group(&wgpu::BindGroupDescriptor {
            label: Some("badge-bg"),
            layout: &bgl,
            entries: &[
                wgpu::BindGroupEntry {
                    binding: 0,
                    resource: wgpu::BindingResource::Buffer(wgpu::BufferBinding {
                        buffer: &badge_ub,
                        offset: 0,
                        size: std::num::NonZeroU64::new(std::mem::size_of::<UiUniform>() as u64),
                    }),
                },
                wgpu::BindGroupEntry {
                    binding: 1,
                    resource: wgpu::BindingResource::TextureView(&badge_view),
                },
                wgpu::BindGroupEntry {
                    binding: 2,
                    resource: wgpu::BindingResource::Sampler(&sampler),
                },
            ],
        });
        let ios_badge = upload_sprite(
            device,
            queue,
            &bgl,
            &sampler,
            &ios_badge_image(),
            "ios-badge",
        );
        let ios_view = ios_badge
            ._tex
            .create_view(&wgpu::TextureViewDescriptor::default());
        let ios_ub = device.create_buffer(&wgpu::BufferDescriptor {
            label: Some("ios-u"),
            size: UNIFORM_STRIDE * BADGE_CAPACITY as u64,
            usage: wgpu::BufferUsages::UNIFORM | wgpu::BufferUsages::COPY_DST,
            mapped_at_creation: false,
        });
        let ios_bg = device.create_bind_group(&wgpu::BindGroupDescriptor {
            label: Some("ios-bg"),
            layout: &bgl,
            entries: &[
                wgpu::BindGroupEntry {
                    binding: 0,
                    resource: wgpu::BindingResource::Buffer(wgpu::BufferBinding {
                        buffer: &ios_ub,
                        offset: 0,
                        size: std::num::NonZeroU64::new(std::mem::size_of::<UiUniform>() as u64),
                    }),
                },
                wgpu::BindGroupEntry {
                    binding: 1,
                    resource: wgpu::BindingResource::TextureView(&ios_view),
                },
                wgpu::BindGroupEntry {
                    binding: 2,
                    resource: wgpu::BindingResource::Sampler(&sampler),
                },
            ],
        });

        log::info!("HUD loaded (health bar, backpack, player menu)");

        Self {
            pipeline,
            vb,
            health_left,
            health_center,
            health_right,
            fill,
            backpack,
            circle,
            panel,
            _font_tex: font._tex,
            glyph_ub,
            glyph_bg,
            glyph_cursor: std::cell::Cell::new(0),
            _badge_tex: windows_badge._tex,
            badge_ub,
            badge_bg,
            badge_cursor: std::cell::Cell::new(0),
            _ios_tex: ios_badge._tex,
            ios_ub,
            ios_bg,
            ios_cursor: std::cell::Cell::new(0),
            health: 1.0,
        }
    }

    #[allow(clippy::too_many_arguments)]
    fn draw_sprite<'a>(
        &'a self,
        queue: &wgpu::Queue,
        pass: &mut wgpu::RenderPass<'a>,
        sprite: &'a UiSprite,
        x: f32,
        y: f32,
        w: f32,
        h: f32,
        screen_w: f32,
        screen_h: f32,
        tint: [f32; 4],
    ) {
        // Pixel coords: origin top-left, Y down → NDC-ish via ortho
        let proj = Mat4::orthographic_rh(0.0, screen_w, screen_h, 0.0, -1.0, 1.0);
        let model = Mat4::from_translation(glam::Vec3::new(x, y, 0.0))
            * Mat4::from_scale(glam::Vec3::new(w, h, 1.0));
        let u = UiUniform {
            view_proj: (proj * model).to_cols_array_2d(),
            tint,
            uv_rect: [0.0, 0.0, 1.0, 1.0],
        };
        queue.write_buffer(&sprite.ub, 0, bytemuck::bytes_of(&u));
        pass.set_bind_group(0, &sprite.bg, &[0]);
        pass.set_vertex_buffer(0, self.vb.slice(..));
        pass.draw(0..6, 0..1);
    }

    #[allow(clippy::too_many_arguments)]
    fn draw_badge<'a>(
        &'a self,
        queue: &wgpu::Queue,
        pass: &mut wgpu::RenderPass<'a>,
        x: f32,
        y: f32,
        w: f32,
        h: f32,
        screen_w: f32,
        screen_h: f32,
    ) {
        let index = self.badge_cursor.get();
        if index >= BADGE_CAPACITY {
            return;
        }
        self.badge_cursor.set(index + 1);
        let offset = index as u64 * UNIFORM_STRIDE;
        let proj = Mat4::orthographic_rh(0.0, screen_w, screen_h, 0.0, -1.0, 1.0);
        let model = Mat4::from_translation(glam::Vec3::new(x, y, 0.0))
            * Mat4::from_scale(glam::Vec3::new(w, h, 1.0));
        let u = UiUniform {
            view_proj: (proj * model).to_cols_array_2d(),
            tint: [1.0, 1.0, 1.0, 1.0],
            uv_rect: [0.0, 0.0, 1.0, 1.0],
        };
        queue.write_buffer(&self.badge_ub, offset, bytemuck::bytes_of(&u));
        pass.set_bind_group(0, &self.badge_bg, &[offset as u32]);
        pass.set_vertex_buffer(0, self.vb.slice(..));
        pass.draw(0..6, 0..1);
    }

    #[allow(clippy::too_many_arguments)]
    fn draw_ios_badge<'a>(
        &'a self,
        queue: &wgpu::Queue,
        pass: &mut wgpu::RenderPass<'a>,
        x: f32,
        y: f32,
        w: f32,
        h: f32,
        screen_w: f32,
        screen_h: f32,
    ) {
        let index = self.ios_cursor.get();
        if index >= BADGE_CAPACITY {
            return;
        }
        self.ios_cursor.set(index + 1);
        let offset = index as u64 * UNIFORM_STRIDE;
        let proj = Mat4::orthographic_rh(0.0, screen_w, screen_h, 0.0, -1.0, 1.0);
        let model = Mat4::from_translation(glam::Vec3::new(x, y, 0.0))
            * Mat4::from_scale(glam::Vec3::new(w, h, 1.0));
        let u = UiUniform {
            view_proj: (proj * model).to_cols_array_2d(),
            tint: [1.0, 1.0, 1.0, 1.0],
            uv_rect: [0.0, 0.0, 1.0, 1.0],
        };
        queue.write_buffer(&self.ios_ub, offset, bytemuck::bytes_of(&u));
        pass.set_bind_group(0, &self.ios_bg, &[offset as u32]);
        pass.set_vertex_buffer(0, self.vb.slice(..));
        pass.draw(0..6, 0..1);
    }

    #[allow(clippy::too_many_arguments)]
    fn draw_glyph<'a>(
        &'a self,
        queue: &wgpu::Queue,
        pass: &mut wgpu::RenderPass<'a>,
        ch: char,
        x: f32,
        y: f32,
        scale: f32,
        screen_w: f32,
        screen_h: f32,
    ) {
        let Some((u0, v0, u1, v1)) = glyph_uv(ch) else {
            return;
        };
        let proj = Mat4::orthographic_rh(0.0, screen_w, screen_h, 0.0, -1.0, 1.0);
        let model = Mat4::from_translation(glam::Vec3::new(x, y, 0.0))
            * Mat4::from_scale(glam::Vec3::new(5.0 * scale, 7.0 * scale, 1.0));
        let u = UiUniform {
            view_proj: (proj * model).to_cols_array_2d(),
            tint: [1.0, 1.0, 1.0, 1.0],
            uv_rect: [u0, v0, u1, v1],
        };
        let index = self.glyph_cursor.get();
        if index >= GLYPH_CAPACITY {
            return;
        }
        self.glyph_cursor.set(index + 1);
        let offset = index as u64 * UNIFORM_STRIDE;
        queue.write_buffer(&self.glyph_ub, offset, bytemuck::bytes_of(&u));
        pass.set_bind_group(0, &self.glyph_bg, &[offset as u32]);
        pass.set_vertex_buffer(0, self.vb.slice(..));
        pass.draw(0..6, 0..1);
    }

    #[allow(clippy::too_many_arguments)]
    fn draw_text<'a>(
        &'a self,
        queue: &wgpu::Queue,
        pass: &mut wgpu::RenderPass<'a>,
        text: &str,
        mut x: f32,
        y: f32,
        scale: f32,
        screen_w: f32,
        screen_h: f32,
    ) -> f32 {
        for ch in text.chars() {
            self.draw_glyph(queue, pass, ch, x, y, scale, screen_w, screen_h);
            x += 6.0 * scale;
        }
        x
    }

    #[allow(clippy::too_many_arguments)]
    pub fn draw<'a>(
        &'a self,
        queue: &wgpu::Queue,
        pass: &mut wgpu::RenderPass<'a>,
        screen_w: f32,
        screen_h: f32,
        frame: &HudFrame<'_>,
    ) {
        pass.set_pipeline(&self.pipeline);
        self.glyph_cursor.set(0);
        self.badge_cursor.set(0);
        self.ios_cursor.set(0);

        let bar_h = 22.0f32;
        let bar_w = 220.0f32;
        let margin = 16.0 + frame.safe_inset;
        let cap_w = 12.0f32;
        let x0 = if frame.show_menu {
            MENU_X + frame.safe_inset + MENU_SIZE + 12.0
        } else {
            margin
        };
        let y0 = margin;

        // Background: left | center | right
        self.draw_sprite(
            queue,
            pass,
            &self.health_left,
            x0,
            y0,
            cap_w,
            bar_h,
            screen_w,
            screen_h,
            [1.0, 1.0, 1.0, 1.0],
        );
        self.draw_sprite(
            queue,
            pass,
            &self.health_center,
            x0 + cap_w,
            y0,
            bar_w - 2.0 * cap_w,
            bar_h,
            screen_w,
            screen_h,
            [1.0, 1.0, 1.0, 1.0],
        );
        self.draw_sprite(
            queue,
            pass,
            &self.health_right,
            x0 + bar_w - cap_w,
            y0,
            cap_w,
            bar_h,
            screen_w,
            screen_h,
            [1.0, 1.0, 1.0, 1.0],
        );

        // Fill inside bar (inset)
        let pad = 3.0;
        let fill_max = bar_w - 2.0 * pad;
        let fill_w = fill_max * self.health.clamp(0.0, 1.0);
        let t = self.health.clamp(0.0, 1.0);
        let fill_tint = [1.0 - t * 0.2, 0.25 + t * 0.75, 0.2, 0.95];
        if fill_w > 0.5 {
            self.draw_sprite(
                queue,
                pass,
                &self.fill,
                x0 + pad,
                y0 + pad,
                fill_w,
                bar_h - 2.0 * pad,
                screen_w,
                screen_h,
                fill_tint,
            );
        }

        // Backpack bottom-right
        let icon = 48.0;
        let bx = screen_w - margin - icon;
        let by = screen_h - margin - icon;
        self.draw_sprite(
            queue,
            pass,
            &self.backpack,
            bx,
            by,
            icon,
            icon,
            screen_w,
            screen_h,
            [1.0, 1.0, 1.0, 1.0],
        );

        if frame.show_menu {
            let menu_x = MENU_X + frame.safe_inset;
            let menu_y = MENU_Y + frame.safe_inset;
            self.draw_sprite(
                queue,
                pass,
                &self.circle,
                menu_x,
                menu_y,
                MENU_SIZE,
                MENU_SIZE,
                screen_w,
                screen_h,
                [1.0, 1.0, 1.0, 1.0],
            );
            self.draw_glyph(
                queue,
                pass,
                'S',
                menu_x + 14.5,
                menu_y + 11.5,
                3.0,
                screen_w,
                screen_h,
            );
            self.draw_text(
                queue,
                pass,
                "/",
                menu_x + MENU_SIZE + 10.0,
                menu_y + 12.0,
                2.4,
                screen_w,
                screen_h,
            );

            if frame.menu_open {
                let row_h = 28.0;
                let panel_w = 280.0;
                let panel_y = menu_y + MENU_SIZE + 8.0;
                let roster = frame.roster;
                let max_rows = (((screen_h - panel_y - 88.0) / row_h).floor() as usize).max(1);
                let start = frame.list_scroll.min(roster.len().saturating_sub(1));
                let remaining = roster.len().saturating_sub(start);
                let visible = remaining.min(max_rows);
                let hidden = remaining.saturating_sub(visible);
                let shown = match frame.menu_tab {
                    MenuTab::Players => {
                        if roster.is_empty() {
                            1
                        } else {
                            visible + usize::from(hidden > 0)
                        }
                    }
                    MenuTab::Settings | MenuTab::Controls => 4,
                };
                let panel_h = 64.0 + shown as f32 * row_h;
                self.draw_sprite(
                    queue,
                    pass,
                    &self.panel,
                    menu_x,
                    panel_y,
                    panel_w,
                    panel_h,
                    screen_w,
                    screen_h,
                    [1.0, 1.0, 1.0, 1.0],
                );
                self.draw_text(
                    queue,
                    pass,
                    "Players  Settings  Controls",
                    menu_x + 12.0,
                    panel_y + 10.0,
                    1.6,
                    screen_w,
                    screen_h,
                );
                match frame.menu_tab {
                    MenuTab::Players => {
                        if roster.is_empty() {
                            self.draw_text(
                                queue,
                                pass,
                                "Waiting",
                                menu_x + 12.0,
                                panel_y + 40.0,
                                2.0,
                                screen_w,
                                screen_h,
                            );
                        }
                        for (index, row) in roster.iter().skip(start).take(visible).enumerate() {
                            let y = panel_y + 40.0 + index as f32 * row_h;
                            let end = self.draw_text(
                                queue,
                                pass,
                                &row.username,
                                menu_x + 12.0,
                                y,
                                2.0,
                                screen_w,
                                screen_h,
                            );
                            match row.badge {
                                HudPlatformBadge::Windows => self.draw_badge(
                                    queue,
                                    pass,
                                    end + 6.0,
                                    y - 2.0,
                                    18.0,
                                    18.0,
                                    screen_w,
                                    screen_h,
                                ),
                                HudPlatformBadge::Ios => self.draw_ios_badge(
                                    queue,
                                    pass,
                                    end + 6.0,
                                    y - 2.0,
                                    18.0,
                                    18.0,
                                    screen_w,
                                    screen_h,
                                ),
                                HudPlatformBadge::None => {}
                            }
                        }
                        if hidden > 0 {
                            let label = format!("+{hidden}");
                            self.draw_text(
                                queue,
                                pass,
                                &label,
                                menu_x + 12.0,
                                panel_y + 40.0 + visible as f32 * row_h,
                                2.0,
                                screen_w,
                                screen_h,
                            );
                        }
                    }
                    MenuTab::Settings => {
                        let quality = format!("Quality {}", frame.quality_label);
                        let fps = format!("FPS {}", frame.fps_cap);
                        self.draw_text(
                            queue,
                            pass,
                            &quality,
                            menu_x + 12.0,
                            panel_y + 40.0,
                            2.0,
                            screen_w,
                            screen_h,
                        );
                        self.draw_text(
                            queue,
                            pass,
                            &fps,
                            menu_x + 12.0,
                            panel_y + 68.0,
                            2.0,
                            screen_w,
                            screen_h,
                        );
                        self.draw_text(
                            queue,
                            pass,
                            "Leave L  Reset R",
                            menu_x + 12.0,
                            panel_y + 96.0,
                            2.0,
                            screen_w,
                            screen_h,
                        );
                    }
                    MenuTab::Controls => {
                        let line = if frame.show_touch {
                            "Touch stick and Jump"
                        } else {
                            "WASD Space RMB wheel"
                        };
                        self.draw_text(
                            queue,
                            pass,
                            line,
                            menu_x + 12.0,
                            panel_y + 40.0,
                            2.0,
                            screen_w,
                            screen_h,
                        );
                    }
                }
            }

            if frame.chat_open {
                let chat_y = screen_h - 180.0 - frame.safe_inset;
                self.draw_sprite(
                    queue,
                    pass,
                    &self.panel,
                    menu_x,
                    chat_y,
                    360.0,
                    150.0,
                    screen_w,
                    screen_h,
                    [1.0, 1.0, 1.0, 0.85],
                );
                for (index, line) in frame.chat_lines.iter().rev().take(5).enumerate() {
                    self.draw_text(
                        queue,
                        pass,
                        line,
                        menu_x + 8.0,
                        chat_y + 8.0 + index as f32 * 20.0,
                        1.6,
                        screen_w,
                        screen_h,
                    );
                }
                let draft = format!("> {}", frame.chat_draft);
                self.draw_text(
                    queue,
                    pass,
                    &draft,
                    menu_x + 8.0,
                    chat_y + 120.0,
                    1.6,
                    screen_w,
                    screen_h,
                );
            }
        }

        if frame.show_touch {
            self.draw_sprite(
                queue,
                pass,
                &self.circle,
                28.0,
                screen_h - 148.0 - frame.safe_inset,
                96.0,
                96.0,
                screen_w,
                screen_h,
                [1.0, 1.0, 1.0, 0.7],
            );
            self.draw_sprite(
                queue,
                pass,
                &self.circle,
                screen_w - 124.0,
                screen_h - 148.0 - frame.safe_inset,
                80.0,
                80.0,
                screen_w,
                screen_h,
                [1.0, 1.0, 1.0, 0.7],
            );
            self.draw_text(
                queue,
                pass,
                "Jump",
                screen_w - 108.0,
                screen_h - 120.0 - frame.safe_inset,
                1.8,
                screen_w,
                screen_h,
            );
        }
    }
}

const FONT_CHARS: &str = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_abcdefghijklmnopqrstuvwxyz./:#>-";
const GLYPH_W: u32 = 6;
const GLYPH_H: u32 = 8;
const ATLAS_COLS: u32 = 16;

fn glyph_index(ch: char) -> Option<u32> {
    FONT_CHARS
        .chars()
        .position(|item| item == ch)
        .map(|index| index as u32)
}

fn glyph_uv(ch: char) -> Option<(f32, f32, f32, f32)> {
    let index = glyph_index(ch)?;
    let col = index % ATLAS_COLS;
    let row = index / ATLAS_COLS;
    let rows = FONT_CHARS.len().div_ceil(ATLAS_COLS as usize) as u32;
    let atlas_w = (ATLAS_COLS * GLYPH_W) as f32;
    let atlas_h = (rows * GLYPH_H) as f32;
    let u0 = (col * GLYPH_W) as f32 / atlas_w;
    let v0 = (row * GLYPH_H) as f32 / atlas_h;
    let u1 = (col * GLYPH_W + 5) as f32 / atlas_w;
    let v1 = (row * GLYPH_H + 7) as f32 / atlas_h;
    Some((u0, v0, u1, v1))
}

fn glyph_bits(ch: char) -> [u8; 7] {
    match ch {
        '0' => [0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E],
        '1' => [0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E],
        '2' => [0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F],
        '3' => [0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E],
        '4' => [0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02],
        '5' => [0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E],
        '6' => [0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E],
        '7' => [0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08],
        '8' => [0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E],
        '9' => [0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C],
        'A' => [0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11],
        'B' => [0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E],
        'C' => [0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E],
        'D' => [0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E],
        'E' => [0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F],
        'F' => [0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10],
        'G' => [0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F],
        'H' => [0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11],
        'I' => [0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E],
        'J' => [0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C],
        'K' => [0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11],
        'L' => [0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F],
        'M' => [0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11],
        'N' => [0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11],
        'O' => [0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E],
        'P' => [0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10],
        'Q' => [0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D],
        'R' => [0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11],
        'S' => [0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E],
        'T' => [0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04],
        'U' => [0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E],
        'V' => [0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04],
        'W' => [0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11],
        'X' => [0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11],
        'Y' => [0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04],
        'Z' => [0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F],
        'a' => [0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F],
        'b' => [0x10, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x1E],
        'c' => [0x00, 0x00, 0x0E, 0x11, 0x10, 0x11, 0x0E],
        'd' => [0x01, 0x01, 0x0F, 0x11, 0x11, 0x11, 0x0F],
        'e' => [0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E],
        'f' => [0x06, 0x08, 0x1C, 0x08, 0x08, 0x08, 0x08],
        'g' => [0x00, 0x0F, 0x11, 0x11, 0x0F, 0x01, 0x0E],
        'h' => [0x10, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x11],
        'i' => [0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E],
        'j' => [0x02, 0x00, 0x06, 0x02, 0x02, 0x12, 0x0C],
        'k' => [0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12],
        'l' => [0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E],
        'm' => [0x00, 0x00, 0x1A, 0x15, 0x15, 0x15, 0x15],
        'n' => [0x00, 0x00, 0x1E, 0x11, 0x11, 0x11, 0x11],
        'o' => [0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E],
        'p' => [0x00, 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10],
        'q' => [0x00, 0x0F, 0x11, 0x11, 0x0F, 0x01, 0x01],
        'r' => [0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10],
        's' => [0x00, 0x00, 0x0F, 0x10, 0x0E, 0x01, 0x1E],
        't' => [0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06],
        'u' => [0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D],
        'v' => [0x00, 0x00, 0x11, 0x11, 0x11, 0x0A, 0x04],
        'w' => [0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0A],
        'x' => [0x00, 0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11],
        'y' => [0x00, 0x11, 0x11, 0x11, 0x0F, 0x01, 0x0E],
        'z' => [0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F],
        '_' => [0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F],
        '.' => [0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C],
        '/' => [0x01, 0x02, 0x04, 0x04, 0x08, 0x10, 0x10],
        ':' => [0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00],
        '#' => [0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A],
        '>' => [0x10, 0x08, 0x04, 0x02, 0x04, 0x08, 0x10],
        '-' => [0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00],
        _ => [0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00],
    }
}

fn font_atlas() -> image::RgbaImage {
    let rows = FONT_CHARS.len().div_ceil(ATLAS_COLS as usize) as u32;
    let mut img = image::RgbaImage::new(ATLAS_COLS * GLYPH_W, rows * GLYPH_H);
    for (index, ch) in FONT_CHARS.chars().enumerate() {
        let bits = glyph_bits(ch);
        let col = (index as u32) % ATLAS_COLS;
        let row = (index as u32) / ATLAS_COLS;
        for (y, line) in bits.iter().enumerate() {
            for x in 0..5 {
                if line & (1 << (4 - x)) != 0 {
                    img.put_pixel(
                        col * GLYPH_W + x,
                        row * GLYPH_H + y as u32,
                        image::Rgba([255, 255, 255, 255]),
                    );
                }
            }
        }
    }
    img
}

fn circle_image() -> image::RgbaImage {
    let size = 64u32;
    let mut img = image::RgbaImage::new(size, size);
    let center = (size as f32 - 1.0) * 0.5;
    let radius = center - 1.0;
    for y in 0..size {
        for x in 0..size {
            let dx = x as f32 - center;
            let dy = y as f32 - center;
            let dist = (dx * dx + dy * dy).sqrt();
            let alpha = if dist <= radius - 1.0 {
                255
            } else if dist <= radius {
                ((radius - dist) * 255.0) as u8
            } else {
                0
            };
            img.put_pixel(x, y, image::Rgba([0, 0, 0, alpha]));
        }
    }
    img
}

fn ios_badge_image() -> image::RgbaImage {
    let mut img = image::RgbaImage::new(16, 16);
    for y in 1..15 {
        for x in 4..12 {
            img.put_pixel(x, y, image::Rgba([220, 220, 225, 255]));
        }
    }
    for y in 3..13 {
        for x in 5..11 {
            img.put_pixel(x, y, image::Rgba([40, 44, 52, 255]));
        }
    }
    img
}

fn windows_badge_image() -> image::RgbaImage {
    let mut img = image::RgbaImage::new(16, 16);
    let panes = [
        (1, 1, [70, 160, 230, 255]),
        (9, 1, [70, 160, 230, 255]),
        (1, 9, [70, 160, 230, 255]),
        (9, 9, [70, 160, 230, 255]),
    ];
    for (ox, oy, color) in panes {
        for y in 0..6 {
            for x in 0..6 {
                img.put_pixel(ox + x, oy + y, image::Rgba(color));
            }
        }
    }
    img
}

#[cfg(test)]
mod tests {
    use super::{glyph_uv, menu_button_contains_inset};

    #[test]
    fn menu_button_hit_uses_the_circle() {
        assert!(menu_button_contains_inset(38.0, 38.0, 0.0));
        assert!(!menu_button_contains_inset(8.0, 8.0, 0.0));
    }

    #[test]
    fn username_glyphs_are_in_the_atlas() {
        assert!(glyph_uv('S').is_some());
        assert!(glyph_uv('_').is_some());
        assert!(glyph_uv('9').is_some());
        assert!(glyph_uv('/').is_some());
        assert!(glyph_uv('#').is_some());
    }
}
