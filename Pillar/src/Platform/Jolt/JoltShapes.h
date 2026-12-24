#pragma once

#include <Jolt/Jolt.h>

#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <array>
#include <cstdint>
#include <unordered_map>

namespace Pillar {

	// Turns colliders into Jolt's shapes. Objects of the same kind and size share one shape, so a
	// thousand equal crates cost the memory of one.
	class JoltShapes
	{
	public:
		JPH::RefConst<JPH::Shape> Get(const Collider3DComponent& collider, const glm::vec3& scale);
		size_t GetCount() const { return m_Shapes.size(); }

	private:
		// The kind, three sizes, the offset and the density.
		using Key = std::array<float, 8>;
		struct KeyHash { size_t operator()(const Key& key) const; };

		std::unordered_map<Key, JPH::RefConst<JPH::Shape>, KeyHash> m_Shapes;
		size_t m_TidyAt = 256; // Shapes that nothing uses any more go once there are this many.
	};

} // namespace Pillar
