//! Asset importing and processing for Studworks.
//!
//! Imported scripts never execute. Every accepted file is validated against
//! size, geometry, and texture budgets before it becomes a runtime asset.

use std::fs;
use std::path::Path;

use gltf::Gltf;

/// Maximum accepted source file size.
pub const MAX_FILE_BYTES: usize = 16 * 1024 * 1024;
/// Maximum triangles in one imported mesh.
pub const MAX_TRIANGLES: usize = 20_000;
/// Maximum texture edge length.
pub const MAX_TEXTURE_EDGE: u32 = 2048;

/// Runtime mesh produced by the asset pipeline.
#[derive(Clone, Debug, PartialEq)]
pub struct RuntimeMesh {
    pub positions: Vec<[f32; 3]>,
    pub normals: Vec<[f32; 3]>,
    pub indices: Vec<u32>,
}

/// Validated image metadata.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ImageAsset {
    pub width: u32,
    pub height: u32,
    pub format: ImageFormat,
}

/// Accepted creator image formats.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ImageFormat {
    Png,
    Jpeg,
    WebP,
}

/// Asset validation or import failure.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum AssetError {
    Io(String),
    TooLarge(usize),
    Unsupported(String),
    Malformed(String),
    Budget(String),
    ScriptRejected,
}

impl std::fmt::Display for AssetError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::Io(message)
            | Self::Unsupported(message)
            | Self::Malformed(message)
            | Self::Budget(message) => f.write_str(message),
            Self::TooLarge(size) => write!(f, "file is too large: {size} bytes"),
            Self::ScriptRejected => f.write_str("imported content must not execute scripts"),
        }
    }
}

impl std::error::Error for AssetError {}

/// Read a file after enforcing the source-size budget.
pub fn read_source(path: &Path) -> Result<Vec<u8>, AssetError> {
    let metadata = fs::metadata(path).map_err(|error| AssetError::Io(error.to_string()))?;
    if metadata.len() > MAX_FILE_BYTES as u64 {
        return Err(AssetError::TooLarge(metadata.len() as usize));
    }
    let data = fs::read(path).map_err(|error| AssetError::Io(error.to_string()))?;
    validate_size(&data)?;
    Ok(data)
}

fn validate_size(data: &[u8]) -> Result<(), AssetError> {
    if data.len() > MAX_FILE_BYTES {
        Err(AssetError::TooLarge(data.len()))
    } else {
        Ok(())
    }
}

fn looks_like_script(data: &[u8]) -> bool {
    let prefix = String::from_utf8_lossy(&data[..data.len().min(64)]).to_ascii_lowercase();
    prefix.contains("<script") || prefix.starts_with("#!") || prefix.contains("function(")
}

/// Import a GLB or glTF document into a runtime mesh.
pub fn import_gltf_bytes(data: &[u8]) -> Result<RuntimeMesh, AssetError> {
    validate_size(data)?;
    if looks_like_script(data) {
        return Err(AssetError::ScriptRejected);
    }
    let gltf = Gltf::from_slice(data).map_err(|error| AssetError::Malformed(error.to_string()))?;
    let blob = gltf.blob.clone().unwrap_or_default();
    let mut mesh = RuntimeMesh {
        positions: Vec::new(),
        normals: Vec::new(),
        indices: Vec::new(),
    };

    for gltf_mesh in gltf.meshes() {
        for primitive in gltf_mesh.primitives() {
            let reader = primitive.reader(|buffer| {
                if buffer.index() == 0 && !blob.is_empty() {
                    Some(blob.as_slice())
                } else {
                    gltf.blob.as_deref()
                }
            });
            let positions = reader
                .read_positions()
                .ok_or_else(|| AssetError::Malformed("mesh is missing POSITION".into()))?;
            let start = mesh.positions.len() as u32;
            for position in positions {
                if !position.iter().all(|value| value.is_finite()) {
                    return Err(AssetError::Malformed("non-finite vertex".into()));
                }
                mesh.positions.push(position);
                mesh.normals.push([0.0, 1.0, 0.0]);
            }
            if let Some(normals) = reader.read_normals() {
                let offset = start as usize;
                for (index, normal) in normals.enumerate() {
                    if let Some(slot) = mesh.normals.get_mut(offset + index) {
                        *slot = normal;
                    }
                }
            }
            if let Some(indices) = reader.read_indices() {
                for index in indices.into_u32() {
                    mesh.indices.push(start + index);
                }
            } else {
                for index in 0..(mesh.positions.len() as u32 - start) {
                    mesh.indices.push(start + index);
                }
            }
        }
    }

    validate_mesh(&mesh)?;
    Ok(mesh)
}

/// Import a GLB or glTF file, including external `.bin` buffers and data URIs.
pub fn import_gltf_path(path: &Path) -> Result<RuntimeMesh, AssetError> {
    let data = read_source(path)?;
    if looks_like_script(&data) {
        return Err(AssetError::ScriptRejected);
    }
    let (document, buffers, _images) =
        gltf::import(path).map_err(|error| AssetError::Malformed(error.to_string()))?;
    let mut mesh = RuntimeMesh {
        positions: Vec::new(),
        normals: Vec::new(),
        indices: Vec::new(),
    };
    for gltf_mesh in document.meshes() {
        for primitive in gltf_mesh.primitives() {
            let reader = primitive
                .reader(|buffer| buffers.get(buffer.index()).map(|data| data.0.as_slice()));
            let positions = reader
                .read_positions()
                .ok_or_else(|| AssetError::Malformed("mesh is missing POSITION".into()))?;
            let start = mesh.positions.len() as u32;
            for position in positions {
                if !position.iter().all(|value| value.is_finite()) {
                    return Err(AssetError::Malformed("non-finite vertex".into()));
                }
                mesh.positions.push(position);
                mesh.normals.push([0.0, 1.0, 0.0]);
            }
            if let Some(normals) = reader.read_normals() {
                let offset = start as usize;
                for (index, normal) in normals.enumerate() {
                    if let Some(slot) = mesh.normals.get_mut(offset + index) {
                        *slot = normal;
                    }
                }
            }
            if let Some(indices) = reader.read_indices() {
                for index in indices.into_u32() {
                    mesh.indices.push(start + index);
                }
            } else {
                for index in 0..(mesh.positions.len() as u32 - start) {
                    mesh.indices.push(start + index);
                }
            }
        }
    }
    validate_mesh(&mesh)?;
    Ok(mesh)
}

/// Import a Wavefront OBJ mesh. Materials and scripts are ignored.
pub fn import_obj_bytes(data: &[u8]) -> Result<RuntimeMesh, AssetError> {
    validate_size(data)?;
    if looks_like_script(data) {
        return Err(AssetError::ScriptRejected);
    }
    let text =
        std::str::from_utf8(data).map_err(|_| AssetError::Malformed("OBJ is not UTF-8".into()))?;
    let mut positions = Vec::new();
    let mut indices = Vec::new();
    for (line_no, raw) in text.lines().enumerate() {
        let line = raw.trim();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let mut parts = line.split_whitespace();
        match parts.next() {
            Some("v") => {
                let x = parse_f32(parts.next(), line_no)?;
                let y = parse_f32(parts.next(), line_no)?;
                let z = parse_f32(parts.next(), line_no)?;
                positions.push([x, y, z]);
            }
            Some("f") => {
                let verts: Result<Vec<u32>, AssetError> = parts
                    .map(|token| parse_obj_index(token, positions.len(), line_no))
                    .collect();
                let verts = verts?;
                if verts.len() < 3 {
                    return Err(AssetError::Malformed(format!(
                        "face on line {} has fewer than 3 vertices",
                        line_no + 1
                    )));
                }
                for corner in 1..verts.len() - 1 {
                    indices.push(verts[0]);
                    indices.push(verts[corner]);
                    indices.push(verts[corner + 1]);
                }
            }
            Some("o") | Some("g") | Some("s") | Some("vn") | Some("vt") | Some("usemtl")
            | Some("mtllib") => {}
            Some(other) => {
                return Err(AssetError::Unsupported(format!(
                    "unsupported OBJ directive {other}"
                )));
            }
            None => {}
        }
    }
    let normals = vec![[0.0, 1.0, 0.0]; positions.len()];
    let mesh = RuntimeMesh {
        positions,
        normals,
        indices,
    };
    validate_mesh(&mesh)?;
    Ok(mesh)
}

/// Validate PNG, JPEG, or WebP bytes and return dimensions.
pub fn import_image_bytes(data: &[u8]) -> Result<ImageAsset, AssetError> {
    validate_size(data)?;
    if looks_like_script(data) {
        return Err(AssetError::ScriptRejected);
    }
    let format = detect_image(data)?;
    let decoded = image::load_from_memory(data)
        .map_err(|error| AssetError::Malformed(format!("image payload is invalid: {error}")))?;
    let width = decoded.width();
    let height = decoded.height();
    if width == 0 || height == 0 || width > MAX_TEXTURE_EDGE || height > MAX_TEXTURE_EDGE {
        return Err(AssetError::Budget(format!(
            "texture {width}x{height} exceeds the {MAX_TEXTURE_EDGE}px budget"
        )));
    }
    Ok(ImageAsset {
        width,
        height,
        format,
    })
}

fn detect_image(data: &[u8]) -> Result<ImageFormat, AssetError> {
    if data.starts_with(&[0x89, b'P', b'N', b'G']) {
        Ok(ImageFormat::Png)
    } else if data.len() > 3 && data[0] == 0xFF && data[1] == 0xD8 {
        Ok(ImageFormat::Jpeg)
    } else if data.len() > 12 && &data[0..4] == b"RIFF" && &data[8..12] == b"WEBP" {
        Ok(ImageFormat::WebP)
    } else {
        Err(AssetError::Unsupported(
            "image must be PNG, JPEG, or WebP".into(),
        ))
    }
}

fn validate_mesh(mesh: &RuntimeMesh) -> Result<(), AssetError> {
    if mesh.positions.is_empty() || mesh.indices.is_empty() {
        return Err(AssetError::Malformed("mesh has no triangles".into()));
    }
    if mesh.indices.len() / 3 > MAX_TRIANGLES {
        return Err(AssetError::Budget(
            "mesh exceeds the triangle budget".into(),
        ));
    }
    if mesh
        .indices
        .iter()
        .any(|index| *index as usize >= mesh.positions.len())
    {
        return Err(AssetError::Malformed("mesh index is out of range".into()));
    }
    Ok(())
}

fn parse_f32(value: Option<&str>, line_no: usize) -> Result<f32, AssetError> {
    let parsed = value
        .ok_or_else(|| AssetError::Malformed(format!("missing number on line {}", line_no + 1)))?
        .parse::<f32>()
        .map_err(|_| AssetError::Malformed(format!("invalid number on line {}", line_no + 1)))?;
    if parsed.is_finite() {
        Ok(parsed)
    } else {
        Err(AssetError::Malformed(format!(
            "non-finite number on line {}",
            line_no + 1
        )))
    }
}

fn parse_obj_index(token: &str, count: usize, line_no: usize) -> Result<u32, AssetError> {
    let raw = token
        .split('/')
        .next()
        .ok_or_else(|| AssetError::Malformed(format!("bad face on line {}", line_no + 1)))?;
    let index: i32 = raw
        .parse()
        .map_err(|_| AssetError::Malformed(format!("bad index on line {}", line_no + 1)))?;
    let resolved = if index < 0 {
        count as i32 + index
    } else {
        index - 1
    };
    if resolved < 0 || resolved as usize >= count {
        Err(AssetError::Malformed(format!(
            "OBJ index out of range on line {}",
            line_no + 1
        )))
    } else {
        Ok(resolved as u32)
    }
}

/// Import a file by extension. Scripts are never executed.
pub fn import_path(path: &Path) -> Result<ImportedAsset, AssetError> {
    let data = read_source(path)?;
    match path
        .extension()
        .and_then(|ext| ext.to_str())
        .map(|ext| ext.to_ascii_lowercase())
        .as_deref()
    {
        Some("glb") | Some("gltf") => Ok(ImportedAsset::Mesh(import_gltf_path(path)?)),
        Some("obj") => Ok(ImportedAsset::Mesh(import_obj_bytes(&data)?)),
        Some("png") | Some("jpg") | Some("jpeg") | Some("webp") => {
            Ok(ImportedAsset::Image(import_image_bytes(&data)?))
        }
        Some("lua") | Some("luau") | Some("js") => Err(AssetError::ScriptRejected),
        _ => Err(AssetError::Unsupported("unsupported asset type".into())),
    }
}

/// Imported runtime asset.
#[derive(Clone, Debug, PartialEq)]
pub enum ImportedAsset {
    Mesh(RuntimeMesh),
    Image(ImageAsset),
}

#[cfg(test)]
mod tests {
    use super::*;

    const TRIANGLE_OBJ: &str = "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";

    #[test]
    fn imports_a_simple_obj_triangle() {
        let mesh = import_obj_bytes(TRIANGLE_OBJ.as_bytes()).unwrap();
        assert_eq!(mesh.positions.len(), 3);
        assert_eq!(mesh.indices, vec![0, 1, 2]);
    }

    #[test]
    fn rejects_script_files() {
        assert_eq!(
            import_obj_bytes(b"#!/usr/bin/env lua\nprint(1)\n").unwrap_err(),
            AssetError::ScriptRejected
        );
    }

    fn encode_png(width: u32, height: u32) -> Vec<u8> {
        let image = image::RgbaImage::from_pixel(width, height, image::Rgba([20, 40, 60, 255]));
        let mut bytes = Vec::new();
        image
            .write_to(
                &mut std::io::Cursor::new(&mut bytes),
                image::ImageOutputFormat::Png,
            )
            .unwrap();
        bytes
    }

    #[test]
    fn reads_png_dimensions() {
        let png = encode_png(32, 16);
        let image = import_image_bytes(&png).unwrap();
        assert_eq!((image.width, image.height), (32, 16));
        assert_eq!(image.format, ImageFormat::Png);
    }

    #[test]
    fn rejects_truncated_png_payloads() {
        let mut png = encode_png(8, 8);
        png.truncate(32);
        assert!(import_image_bytes(&png).is_err());
    }

    #[test]
    fn rejects_oversized_textures() {
        let png = encode_png(MAX_TEXTURE_EDGE + 1, 8);
        assert!(import_image_bytes(&png).is_err());
    }

    #[test]
    fn imports_gltf_with_an_external_buffer() {
        let dir = std::env::temp_dir().join("studworks-gltf-import");
        let _ = std::fs::create_dir_all(&dir);
        let bin = dir.join("tri.bin");
        let gltf = dir.join("tri.gltf");
        let mut blob = Vec::new();
        for value in [0.0f32, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0] {
            blob.extend_from_slice(&value.to_le_bytes());
        }
        std::fs::write(&bin, &blob).unwrap();
        std::fs::write(
            &gltf,
            r#"{
              "asset": {"version": "2.0"},
              "buffers": [{"uri": "tri.bin", "byteLength": 36}],
              "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 36}],
              "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0.0, 0.0, 0.0], "max": [1.0, 1.0, 0.0]}],
              "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
              "nodes": [{"mesh": 0}],
              "scenes": [{"nodes": [0]}],
              "scene": 0
            }"#,
        )
        .unwrap();
        let mesh = import_gltf_path(&gltf).unwrap();
        assert_eq!(mesh.positions.len(), 3);
        let _ = std::fs::remove_dir_all(&dir);
    }
}
