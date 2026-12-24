#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace studworks {

struct LitVertex {
    float position[3];
    float normal[3];
};

struct LoadedMesh {
    std::vector<LitVertex> vertices;
    std::vector<std::uint32_t> indices;
};

bool load_mesh_file(const std::string& path, LoadedMesh& mesh, std::string& error);
LoadedMesh unit_cube();

}  // namespace studworks
