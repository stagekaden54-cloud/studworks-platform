#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace studworks {

constexpr std::size_t kMaxFileBytes = 16 * 1024 * 1024;
constexpr std::size_t kMaxTriangles = 20000;
constexpr std::uint32_t kMaxTextureEdge = 2048;

struct RuntimeMesh {
    std::vector<float> positions;  // xyz packed
    std::vector<float> normals;
    std::vector<std::uint32_t> indices;
};

enum class ImageFormat { Png, Jpeg, WebP };

struct ImageAsset {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    ImageFormat format = ImageFormat::Png;
    std::vector<std::uint8_t> rgba;
};

struct AssetError {
    std::string message;
};

bool import_obj_bytes(const std::vector<std::uint8_t>& data, RuntimeMesh& mesh, AssetError& error);
bool import_image_bytes(const std::vector<std::uint8_t>& data, ImageAsset& image, AssetError& error);
bool import_gltf_path(const std::string& path, RuntimeMesh& mesh, AssetError& error);
bool load_rgba_file(const std::string& path, ImageAsset& image, AssetError& error);
std::vector<std::uint8_t> read_file_bytes(const std::string& path, AssetError& error);

}  // namespace studworks
