#pragma once

#include "Pillar/Renderer/Mesh.h"
#include <cstdint>
#include <vector>

namespace Pillar {

    // Turns plain triangles into a mesh that draws fast. Identical vertices become one, triangles
    // without area are dropped, everything is put in the order the GPU reads best, and simpler
    // levels of detail are added for drawing the mesh small. How it looks at level 0 stays the same.
    //
    // Submeshes stay apart, and places where two of them touch are the same in every level. A small
    // submesh can have no triangles left in the simpler levels.
    //
    // A skin has one entry for each vertex. Simpler levels keep what is needed to bend well.
    //
    // Takes what MeshData::Pack takes, and fails like it does.
    MeshData OptimizeMesh(const std::vector<MeshVertex>& vertices, const std::vector<uint32_t>& indices,
                          const std::vector<SubMesh>& subMeshes = {}, const MeshSkin& skin = {});

}
