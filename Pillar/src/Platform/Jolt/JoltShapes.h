#pragma once

#include <Jolt/Jolt.h>

#include "Pillar/Assets/AssetID.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include <Jolt/Physics/Collision/Shape/ConvexShape.h>
#include <array>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Pillar {

	struct MeshData;

	// Flat things reach this far in front of and behind the plane Z = 0, in metres.
	constexpr float FlatHalfDepth = 0.5f;

	// Turns colliders into Jolt's shapes. Objects of the same kind and size share one shape, so a
	// thousand equal crates cost the memory of one.
	class JoltShapes
	{
	public:
		// The mesh only counts for colliders that use one. If it moves freely, a mesh becomes a hull. A
		// hull or mesh that can't be made is a box, with an error the first time.
		JPH::RefConst<JPH::Shape> Get(const Collider3DComponent& collider, const glm::vec3& scale, AssetID mesh = {}, bool canBeExact = false);

		// Makes what these meshes need on several threads at once, for when a whole level is loaded.
		struct Wanted { AssetID Mesh; bool IsExact; };
		void Prepare(const std::vector<Wanted>& meshes);

		// Several shapes that move as one. The number of each part is its place in the list.
		struct Part
		{
			JPH::RefConst<JPH::Shape> Shape;
			glm::vec3 Position{ 0.0f };
			glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
		};
		static JPH::RefConst<JPH::Shape> Join(const std::vector<Part>& parts);
		static uint32_t PartOf(const JPH::Shape& joined, JPH::SubShapeID place);

		// Boxes and polygons become slabs. A circle becomes a ball, which touches everything in the plane
		// in the same places as a disc would and is much faster. Its mass is that of the ball: see FlatDisc.
		JPH::RefConst<JPH::Shape> Get(const ColliderComponent& collider);
		// Mass and turning resistance of a circle
		static JPH::MassProperties FlatDisc(const ColliderComponent& circle);
		size_t GetCount() const { return m_Shapes.size(); }

	private:
		// The bits of: the kind, three sizes, the offset, the rotation, the density and the mesh.
		using Key = std::array<uint32_t, 14>;
		struct KeyHash { size_t operator()(const Key& key) const; };
		static Key MakeKey(float kind, const glm::vec3& size, const glm::vec3& offset, const glm::quat& rotation, float density, AssetID mesh = {});

		const JPH::RefConst<JPH::Shape>* Find(const Key& key);
		JPH::RefConst<JPH::Shape> Add(const Key& key, JPH::ConvexShape* shape, float density, const glm::vec3& offset, const glm::quat& rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
		JPH::RefConst<JPH::Shape> Keep(const Key& key, JPH::RefConst<JPH::Shape> shape, const glm::vec3& offset, const glm::quat& rotation);
		static JPH::RefConst<JPH::Shape> MakeTree(const MeshData& mesh);
		JPH::RefConst<JPH::Shape> MakeExact(AssetID mesh, const glm::vec3& scale);
		JPH::RefConst<JPH::Shape> MakeHull(AssetID mesh, const glm::vec3& scale, float density);
		static JPH::RefConst<JPH::Shape> MakePolygon(const ColliderComponent& collider);

		std::unordered_map<Key, JPH::RefConst<JPH::Shape>, KeyHash> m_Shapes;
		// Of each mesh, before any scale
		std::unordered_map<AssetID, JPH::RefConst<JPH::Shape>> m_Exact;
		std::unordered_map<AssetID, std::vector<glm::vec3>> m_Wraps; // The corners of the shrink-wrap
		std::unordered_set<AssetID> m_Reported;
		size_t m_TidyAt = 256; // Shapes that nothing uses any more go once there are this many.
	};

} // namespace Pillar
