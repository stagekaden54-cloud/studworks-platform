#include "studworks/assets.hpp"

#include "studworks/json.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "../../external/stb/stb_image.h"
#include <webp/decode.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <utility>

namespace studworks {
namespace {

bool looks_like_script(const std::vector<std::uint8_t>& data) {
    const std::size_t n = std::min<std::size_t>(data.size(), 64);
    std::string prefix(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(n));
    for (char& c : prefix) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return prefix.find("<script") != std::string::npos || prefix.rfind("#!", 0) == 0 ||
           prefix.find("function(") != std::string::npos;
}

bool validate_mesh(const RuntimeMesh& mesh, AssetError& error) {
    if (mesh.positions.empty() || mesh.indices.empty()) {
        error.message = "mesh has no triangles";
        return false;
    }
    if (mesh.indices.size() / 3 > kMaxTriangles) {
        error.message = "mesh exceeds the triangle budget";
        return false;
    }
    const std::size_t vertex_count = mesh.positions.size() / 3;
    for (std::uint32_t index : mesh.indices) {
        if (index >= vertex_count) {
            error.message = "mesh index is out of range";
            return false;
        }
    }
    return true;
}

std::uint32_t read_u32(const std::vector<std::uint8_t>& data, std::size_t off) {
    return static_cast<std::uint32_t>(data[off]) | (static_cast<std::uint32_t>(data[off + 1]) << 8) |
           (static_cast<std::uint32_t>(data[off + 2]) << 16) | (static_cast<std::uint32_t>(data[off + 3]) << 24);
}

float read_f32(const std::uint8_t* data) {
    float value = 0;
    std::memcpy(&value, data, 4);
    return value;
}

bool parse_obj_index(const std::string& token, std::size_t count, std::uint32_t& out) {
    const auto slash = token.find('/');
    const std::string raw = slash == std::string::npos ? token : token.substr(0, slash);
    int index = 0;
    try {
        index = std::stoi(raw);
    } catch (...) {
        return false;
    }
    const int resolved = index < 0 ? static_cast<int>(count) + index : index - 1;
    if (resolved < 0 || static_cast<std::size_t>(resolved) >= count) {
        return false;
    }
    out = static_cast<std::uint32_t>(resolved);
    return true;
}

bool import_gltf_buffers(const Json& root, const std::vector<std::vector<std::uint8_t>>& buffers, RuntimeMesh& mesh,
                         AssetError& error) {
    const Json* meshes = root.get("meshes");
    if (!meshes || !meshes->is_array()) {
        error.message = "glTF has no meshes";
        return false;
    }
    const Json* accessors = root.get("accessors");
    const Json* views = root.get("bufferViews");
    if (!accessors || !views) {
        error.message = "glTF is missing accessors";
        return false;
    }
    auto accessor_bytes = [&](int accessor_index, int& count, int& component_type, int& stride_unused) -> const std::uint8_t* {
        stride_unused = 0;
        if (accessor_index < 0 || static_cast<std::size_t>(accessor_index) >= accessors->array.size()) {
            return nullptr;
        }
        const Json& accessor = accessors->array[static_cast<std::size_t>(accessor_index)];
        const int view_index = static_cast<int>(accessor.get("bufferView") ? accessor.get("bufferView")->as_number(-1) : -1);
        count = static_cast<int>(accessor.get("count") ? accessor.get("count")->as_number() : 0);
        component_type = static_cast<int>(accessor.get("componentType") ? accessor.get("componentType")->as_number() : 0);
        if (view_index < 0 || static_cast<std::size_t>(view_index) >= views->array.size()) {
            return nullptr;
        }
        const Json& view = views->array[static_cast<std::size_t>(view_index)];
        const int buffer_index = static_cast<int>(view.get("buffer") ? view.get("buffer")->as_number() : 0);
        const std::size_t view_offset =
            static_cast<std::size_t>(view.get("byteOffset") ? view.get("byteOffset")->as_number() : 0);
        const std::size_t accessor_offset =
            static_cast<std::size_t>(accessor.get("byteOffset") ? accessor.get("byteOffset")->as_number() : 0);
        if (buffer_index < 0 || static_cast<std::size_t>(buffer_index) >= buffers.size()) {
            return nullptr;
        }
        const auto& buffer = buffers[static_cast<std::size_t>(buffer_index)];
        const std::size_t offset = view_offset + accessor_offset;
        if (offset >= buffer.size()) {
            return nullptr;
        }
        return buffer.data() + offset;
    };

    for (const Json& gltf_mesh : meshes->array) {
        const Json* primitives = gltf_mesh.get("primitives");
        if (!primitives) {
            continue;
        }
        for (const Json& primitive : primitives->array) {
            const Json* attributes = primitive.get("attributes");
            if (!attributes || !attributes->get("POSITION")) {
                error.message = "mesh is missing POSITION";
                return false;
            }
            int count = 0;
            int component = 0;
            int unused = 0;
            const int position_accessor = static_cast<int>(attributes->get("POSITION")->as_number());
            const std::uint8_t* positions = accessor_bytes(position_accessor, count, component, unused);
            if (!positions || component != 5126) {
                error.message = "POSITION accessor is invalid";
                return false;
            }
            const std::uint32_t start = static_cast<std::uint32_t>(mesh.positions.size() / 3);
            for (int i = 0; i < count; ++i) {
                const float x = read_f32(positions + i * 12);
                const float y = read_f32(positions + i * 12 + 4);
                const float z = read_f32(positions + i * 12 + 8);
                if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
                    error.message = "non-finite vertex";
                    return false;
                }
                mesh.positions.insert(mesh.positions.end(), {x, y, z});
                mesh.normals.insert(mesh.normals.end(), {0, 1, 0});
            }
            if (attributes->get("NORMAL")) {
                int ncount = 0;
                const std::uint8_t* normals =
                    accessor_bytes(static_cast<int>(attributes->get("NORMAL")->as_number()), ncount, component, unused);
                if (normals && component == 5126) {
                    for (int i = 0; i < ncount && i < count; ++i) {
                        mesh.normals[(start + static_cast<std::uint32_t>(i)) * 3 + 0] = read_f32(normals + i * 12);
                        mesh.normals[(start + static_cast<std::uint32_t>(i)) * 3 + 1] = read_f32(normals + i * 12 + 4);
                        mesh.normals[(start + static_cast<std::uint32_t>(i)) * 3 + 2] = read_f32(normals + i * 12 + 8);
                    }
                }
            }
            if (primitive.get("indices")) {
                int icount = 0;
                const std::uint8_t* indices =
                    accessor_bytes(static_cast<int>(primitive.get("indices")->as_number()), icount, component, unused);
                if (!indices) {
                    error.message = "index accessor is invalid";
                    return false;
                }
                for (int i = 0; i < icount; ++i) {
                    std::uint32_t index = 0;
                    if (component == 5123) {
                        index = static_cast<std::uint32_t>(indices[i * 2] | (indices[i * 2 + 1] << 8));
                    } else if (component == 5125) {
                        index = read_u32(std::vector<std::uint8_t>(indices + i * 4, indices + i * 4 + 4), 0);
                    } else {
                        index = indices[i];
                    }
                    mesh.indices.push_back(start + index);
                }
            } else {
                for (int i = 0; i < count; ++i) {
                    mesh.indices.push_back(start + static_cast<std::uint32_t>(i));
                }
            }
        }
    }
    return validate_mesh(mesh, error);
}

std::string dirname_of(const std::string& path) {
    const auto slash = path.find_last_of("/\\");
    return slash == std::string::npos ? "." : path.substr(0, slash);
}

}  // namespace

std::vector<std::uint8_t> read_file_bytes(const std::string& path, AssetError& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error.message = "could not read file";
        return {};
    }
    std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (data.size() > kMaxFileBytes) {
        error.message = "file is too large";
        return {};
    }
    return data;
}

bool import_obj_bytes(const std::vector<std::uint8_t>& data, RuntimeMesh& mesh, AssetError& error) {
    if (data.size() > kMaxFileBytes) {
        error.message = "file is too large";
        return false;
    }
    if (looks_like_script(data)) {
        error.message = "imported content must not execute scripts";
        return false;
    }
    std::string text(data.begin(), data.end());
    std::istringstream stream(text);
    std::string line;
    mesh = {};
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::istringstream parts(line);
        std::string directive;
        if (!(parts >> directive) || directive[0] == '#') {
            continue;
        }
        if (directive == "v") {
            float x = 0, y = 0, z = 0;
            if (!(parts >> x >> y >> z) || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
                error.message = "invalid OBJ vertex";
                return false;
            }
            mesh.positions.insert(mesh.positions.end(), {x, y, z});
        } else if (directive == "f") {
            std::vector<std::uint32_t> verts;
            std::string token;
            while (parts >> token) {
                std::uint32_t index = 0;
                if (!parse_obj_index(token, mesh.positions.size() / 3, index)) {
                    error.message = "bad OBJ index";
                    return false;
                }
                verts.push_back(index);
            }
            if (verts.size() < 3) {
                error.message = "face has fewer than 3 vertices";
                return false;
            }
            for (std::size_t i = 1; i + 1 < verts.size(); ++i) {
                mesh.indices.push_back(verts[0]);
                mesh.indices.push_back(verts[i]);
                mesh.indices.push_back(verts[i + 1]);
            }
        } else if (directive == "o" || directive == "g" || directive == "s" || directive == "vn" || directive == "vt" ||
                   directive == "usemtl" || directive == "mtllib") {
            continue;
        } else {
            error.message = "unsupported OBJ directive";
            return false;
        }
    }
    mesh.normals.assign(mesh.positions.size(), 0.0f);
    for (std::size_t i = 0; i + 2 < mesh.normals.size(); i += 3) {
        mesh.normals[i + 1] = 1.0f;
    }
    return validate_mesh(mesh, error);
}

bool import_image_bytes(const std::vector<std::uint8_t>& data, ImageAsset& image, AssetError& error) {
    if (data.size() > kMaxFileBytes) {
        error.message = "file is too large";
        return false;
    }
    if (looks_like_script(data)) {
        error.message = "imported content must not execute scripts";
        return false;
    }
    if (data.size() >= 8 && data[0] == 0x89 && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') {
        image.format = ImageFormat::Png;
    } else if (data.size() > 3 && data[0] == 0xFF && data[1] == 0xD8) {
        image.format = ImageFormat::Jpeg;
    } else if (data.size() > 12 && data[0] == 'R' && data[1] == 'I' && data[2] == 'F' && data[3] == 'F' &&
               data[8] == 'W' && data[9] == 'E' && data[10] == 'B' && data[11] == 'P') {
        image.format = ImageFormat::WebP;
        int width = 0;
        int height = 0;
        if (!WebPGetInfo(data.data(), data.size(), &width, &height) || width <= 0 || height <= 0) {
            error.message = "image payload is invalid";
            return false;
        }
        if (static_cast<std::uint32_t>(width) > kMaxTextureEdge || static_cast<std::uint32_t>(height) > kMaxTextureEdge) {
            error.message = "texture exceeds the size budget";
            return false;
        }
        unsigned char* pixels = WebPDecodeRGBA(data.data(), data.size(), &width, &height);
        if (!pixels) {
            error.message = "image payload is invalid";
            return false;
        }
        image.width = static_cast<std::uint32_t>(width);
        image.height = static_cast<std::uint32_t>(height);
        image.rgba.assign(pixels, pixels + static_cast<std::size_t>(width * height * 4));
        WebPFree(pixels);
        return true;
    } else {
        error.message = "image must be PNG, JPEG, or WebP";
        return false;
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char* pixels =
        stbi_load_from_memory(data.data(), static_cast<int>(data.size()), &width, &height, &channels, 4);
    if (!pixels) {
        error.message = "image payload is invalid";
        return false;
    }
    if (width <= 0 || height <= 0 || static_cast<std::uint32_t>(width) > kMaxTextureEdge ||
        static_cast<std::uint32_t>(height) > kMaxTextureEdge) {
        stbi_image_free(pixels);
        error.message = "texture exceeds the size budget";
        return false;
    }
    image.width = static_cast<std::uint32_t>(width);
    image.height = static_cast<std::uint32_t>(height);
    image.rgba.assign(pixels, pixels + static_cast<std::size_t>(width * height * 4));
    stbi_image_free(pixels);
    return true;
}

bool load_rgba_file(const std::string& path, ImageAsset& image, AssetError& error) {
    auto data = read_file_bytes(path, error);
    if (data.empty() && !error.message.empty()) {
        return false;
    }
    return import_image_bytes(data, image, error);
}

bool import_gltf_path(const std::string& path, RuntimeMesh& mesh, AssetError& error) {
    auto data = read_file_bytes(path, error);
    if (data.empty() && !error.message.empty()) {
        return false;
    }
    if (looks_like_script(data)) {
        error.message = "imported content must not execute scripts";
        return false;
    }
    std::string json_text;
    std::vector<std::uint8_t> bin;
    if (data.size() >= 12 && data[0] == 'g' && data[1] == 'l' && data[2] == 'T' && data[3] == 'F') {
        const std::uint32_t json_length = read_u32(data, 12);
        if (20 + json_length > data.size()) {
            error.message = "truncated GLB";
            return false;
        }
        json_text.assign(data.begin() + 20, data.begin() + 20 + static_cast<std::ptrdiff_t>(json_length));
        std::size_t offset = 20 + json_length;
        if (offset + 8 <= data.size()) {
            const std::uint32_t bin_length = read_u32(data, offset);
            offset += 8;
            if (offset + bin_length <= data.size()) {
                bin.assign(data.begin() + static_cast<std::ptrdiff_t>(offset),
                           data.begin() + static_cast<std::ptrdiff_t>(offset + bin_length));
            }
        }
    } else {
        json_text.assign(data.begin(), data.end());
    }
    std::string parse_error;
    Json root = Json::parse(json_text, &parse_error);
    if (!parse_error.empty()) {
        error.message = parse_error;
        return false;
    }
    std::vector<std::vector<std::uint8_t>> buffers;
    if (const Json* buffer_list = root.get("buffers")) {
        for (const Json& buffer : buffer_list->array) {
            if (buffer.get("uri")) {
                const std::string uri = buffer.get("uri")->as_string();
                if (uri.rfind("data:", 0) == 0) {
                    error.message = "data URI buffers are not supported";
                    return false;
                }
                AssetError nested;
                auto bytes = read_file_bytes(dirname_of(path) + "/" + uri, nested);
                if (!nested.message.empty() && bytes.empty()) {
                    error = nested;
                    return false;
                }
                buffers.push_back(std::move(bytes));
            } else {
                buffers.push_back(bin);
            }
        }
    } else if (!bin.empty()) {
        buffers.push_back(bin);
    }
    mesh = {};
    return import_gltf_buffers(root, buffers, mesh, error);
}

}  // namespace studworks
