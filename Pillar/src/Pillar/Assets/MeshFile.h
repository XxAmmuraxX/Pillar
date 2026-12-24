#pragma once

#include "Pillar/Renderer/Mesh.h"
#include <cstdint>
#include <filesystem>
#include <vector>

namespace Pillar {

    // A .mesh file holds MeshData exactly as it is, detail levels included, so loading converts
    // nothing. These functions can run on any thread.

    // The content of a .mesh file. Empty if the mesh is not valid.
    std::vector<uint8_t> SerializeMesh(const MeshData& mesh);

    // Both log what went wrong. The mesh is not valid (see MeshData::IsValid) if the file is
    // missing, damaged or written by a newer version of the engine.
    bool SaveMesh(const std::filesystem::path& file, const MeshData& mesh);
    MeshData LoadMesh(const std::filesystem::path& file);

}
