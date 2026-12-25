#pragma once

#include "Pillar/Core.h"
#include "Pillar/Assets/AssetID.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include <glm/glm.hpp>
#include <cstddef>
#include <functional>
#include <vector>

namespace Pillar {

	class Entity;
	struct MeshData;

	// The solid shape that suits a mesh. The simplest one that fits: a box, ball, cylinder or capsule if
	// the mesh looks like one, else a shrink-wrap if it has no holes or dents, else the mesh itself.
	PIL_API Collider3DComponent SuggestCollider(const MeshData& mesh);

	// Gives everything that is drawn in an object, and in all below it, the collider that suits it. Those
	// that have one keep it. The filter can leave some out, such as leaves. Returns how many got one.
	//
	// Without a Rigidbody3DComponent, that makes scenery. With one on the object, all parts together
	// become one body that falls.
	PIL_API size_t MakeSolid(Entity object, const std::function<bool(Entity)>& filter = {});

	// The mesh that a collider follows: its own, or the one that the object shows
	PIL_API AssetID FindColliderMesh(Entity object);

	// Whether the physics takes a mesh collider as it is. What falls, and what only senses, gets a
	// shrink-wrap instead.
	PIL_API bool IsColliderExact(Entity object);

	// The edges of a mesh or hull collider, two points for each, in the space of the mesh. For drawing.
	// Of a mesh, only those where its surface has a corner.
	PIL_API std::vector<glm::vec3> GetColliderEdges(const MeshData& mesh, Collider3DType type);

} // namespace Pillar
