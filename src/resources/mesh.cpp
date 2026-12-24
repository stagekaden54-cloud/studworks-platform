#include "studworks/mesh.hpp"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

namespace studworks {
namespace {

std::uint16_t read_u16(const std::vector<std::uint8_t>& data, std::size_t off) {
    return static_cast<std::uint16_t>(data[off] | (data[off + 1] << 8));
}

std::uint32_t read_u32(const std::vector<std::uint8_t>& data, std::size_t off) {
    return static_cast<std::uint32_t>(data[off]) | (static_cast<std::uint32_t>(data[off + 1]) << 8) |
           (static_cast<std::uint32_t>(data[off + 2]) << 16) | (static_cast<std::uint32_t>(data[off + 3]) << 24);
}

float read_f32(const std::vector<std::uint8_t>& data, std::size_t off) {
    const std::uint32_t bits = read_u32(data, off);
    float value = 0;
    static_assert(sizeof(float) == 4, "float must be 32-bit");
    std::memcpy(&value, &bits, 4);
    return value;
}

}  // namespace

bool load_mesh_file(const std::string& path, LoadedMesh& mesh, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "could not read mesh";
        return false;
    }
    std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const char magic[] = "version 2.00";
    if (data.size() < 13 || std::string(data.begin(), data.begin() + 12) != magic) {
        error = "not a version 2.00 mesh";
        return false;
    }
    std::size_t nl = 0;
    while (nl < data.size() && data[nl] != '\n') {
        ++nl;
    }
    if (nl >= data.size()) {
        error = "missing version newline";
        return false;
    }
    std::size_t off = nl + 1;
    if (off + 12 > data.size()) {
        error = "truncated header";
        return false;
    }
    const std::uint16_t cb_size = read_u16(data, off);
    const std::uint8_t cb_v = data[off + 2];
    const std::uint8_t cb_f = data[off + 3];
    const std::uint32_t num_vertices = read_u32(data, off + 4);
    const std::uint32_t num_faces = read_u32(data, off + 8);
    off += 12;
    if (cb_size != 12 || cb_v != 36 || cb_f != 12 || num_vertices == 0 || num_faces == 0) {
        error = "unexpected mesh header";
        return false;
    }
    const std::size_t v_bytes = static_cast<std::size_t>(num_vertices) * 36;
    const std::size_t f_bytes = static_cast<std::size_t>(num_faces) * 12;
    if (off + v_bytes + f_bytes > data.size()) {
        error = "truncated vertex/face data";
        return false;
    }
    mesh.vertices.clear();
    mesh.indices.clear();
    mesh.vertices.reserve(num_vertices);
    for (std::uint32_t i = 0; i < num_vertices; ++i) {
        const std::size_t base = off + static_cast<std::size_t>(i) * 36;
        LitVertex vertex{};
        vertex.position[0] = read_f32(data, base);
        vertex.position[1] = read_f32(data, base + 4);
        vertex.position[2] = read_f32(data, base + 8);
        float n[3] = {read_f32(data, base + 12), read_f32(data, base + 16), read_f32(data, base + 20)};
        const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len > 1e-6f) {
            vertex.normal[0] = n[0] / len;
            vertex.normal[1] = n[1] / len;
            vertex.normal[2] = n[2] / len;
        } else {
            vertex.normal[0] = 0;
            vertex.normal[1] = 1;
            vertex.normal[2] = 0;
        }
        mesh.vertices.push_back(vertex);
    }
    off += v_bytes;
    for (std::uint32_t i = 0; i < num_faces; ++i) {
        const std::size_t base = off + static_cast<std::size_t>(i) * 12;
        const std::uint32_t a = read_u32(data, base);
        const std::uint32_t b = read_u32(data, base + 4);
        const std::uint32_t c = read_u32(data, base + 8);
        if (a >= num_vertices || b >= num_vertices || c >= num_vertices) {
            error = "face index out of range";
            return false;
        }
        mesh.indices.push_back(a);
        mesh.indices.push_back(b);
        mesh.indices.push_back(c);
    }
    return true;
}

LoadedMesh unit_cube() {
    const float faces[][6] = {
        {1, -1, -1, 1, 0, 0},  {1, -1, 1, 1, 0, 0},   {1, 1, 1, 1, 0, 0},    {1, -1, -1, 1, 0, 0},
        {1, 1, 1, 1, 0, 0},    {1, 1, -1, 1, 0, 0},   {-1, -1, 1, -1, 0, 0}, {-1, -1, -1, -1, 0, 0},
        {-1, 1, -1, -1, 0, 0}, {-1, -1, 1, -1, 0, 0}, {-1, 1, -1, -1, 0, 0}, {-1, 1, 1, -1, 0, 0},
        {-1, 1, -1, 0, 1, 0},  {1, 1, -1, 0, 1, 0},   {1, 1, 1, 0, 1, 0},    {-1, 1, -1, 0, 1, 0},
        {1, 1, 1, 0, 1, 0},    {-1, 1, 1, 0, 1, 0},   {-1, -1, 1, 0, -1, 0}, {1, -1, 1, 0, -1, 0},
        {1, -1, -1, 0, -1, 0}, {-1, -1, 1, 0, -1, 0}, {1, -1, -1, 0, -1, 0}, {-1, -1, -1, 0, -1, 0},
        {1, -1, 1, 0, 0, 1},   {-1, -1, 1, 0, 0, 1},  {-1, 1, 1, 0, 0, 1},   {1, -1, 1, 0, 0, 1},
        {-1, 1, 1, 0, 0, 1},   {1, 1, 1, 0, 0, 1},    {-1, -1, -1, 0, 0, -1},{1, -1, -1, 0, 0, -1},
        {1, 1, -1, 0, 0, -1},  {-1, -1, -1, 0, 0, -1},{1, 1, -1, 0, 0, -1},  {-1, 1, -1, 0, 0, -1},
    };
    LoadedMesh mesh;
    for (const auto& face : faces) {
        LitVertex vertex{};
        vertex.position[0] = face[0];
        vertex.position[1] = face[1];
        vertex.position[2] = face[2];
        vertex.normal[0] = face[3];
        vertex.normal[1] = face[4];
        vertex.normal[2] = face[5];
        mesh.vertices.push_back(vertex);
        mesh.indices.push_back(static_cast<std::uint32_t>(mesh.indices.size()));
    }
    return mesh;
}

}  // namespace studworks
