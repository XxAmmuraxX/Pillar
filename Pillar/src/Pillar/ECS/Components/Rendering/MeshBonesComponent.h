#pragma once

#include <entt/entt.hpp>

#include <cstdint>
#include <utility>
#include <vector>

namespace Pillar {

	// Which objects bend a mesh. SceneRenderer finds them by the names in the mesh, in the smallest
	// part of the hierarchy around the mesh that has them all. Nothing else should write this, and it
	// is never saved.
	struct MeshBonesComponent
	{
		std::vector<entt::entity> Bones; // In the order of the mesh's skin. Empty if one is missing: then the mesh is stiff.

		// For noticing changes
		uint32_t MeshNumber = 0;
		uint64_t HierarchyVersion = 0;
		uint32_t NextCheck = 0;
		// Every object between the bones or the mesh and the one that holds them all, with its parent
		std::vector<std::pair<entt::entity, entt::entity>> Family;
	};

} // namespace Pillar
