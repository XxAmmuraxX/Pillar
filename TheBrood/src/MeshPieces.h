#pragma once

#include "Pillar/Renderer/Mesh.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

// The loose pieces that a mesh is made of, such as the boards of a fence or the panes of a window. Models are often one
// large mesh, and only a part of it breaks or is looked for.
struct Pieces
{
	std::vector<uint32_t> Of; // Which piece each vertex belongs to
	std::unordered_map<uint32_t, std::pair<glm::vec3, glm::vec3>> Boxes; // The smallest and the largest corner of each
};
Pieces FindPieces(const Pillar::MeshData& mesh);

// The mesh without some of its pieces. Each is asked for with its smallest and its largest corner.
Pillar::MeshData WithoutPieces(const Pillar::MeshData& mesh, const std::function<bool(const glm::vec3& low, const glm::vec3& high)>& isGone);
