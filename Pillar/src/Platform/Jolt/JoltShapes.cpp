#include "JoltShapes.h"
#include "JoltRuntime.h"

#include <Jolt/Core/HashCombine.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/EmptyShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <algorithm>

namespace Pillar {

	namespace {

		// Jolt rounds the edges of boxes and cylinders a little, which makes touching faster and
		// steadier. Small shapes get less of it, or it would show.
		float RoundEdges(float thinnestSide) { return std::min(JPH::cDefaultConvexRadius, thinnestSide * 0.2f); }

	}

	size_t JoltShapes::KeyHash::operator()(const Key& key) const
	{
		return static_cast<size_t>(JPH::HashBytes(key.data(), static_cast<JPH::uint>(sizeof(key))));
	}

	JPH::RefConst<JPH::Shape> JoltShapes::Get(const Collider3DComponent& collider, const glm::vec3& scale)
	{
		// Work out the final sizes first, so that a cube of 2 and a cube of 1 at scale 2 are the same.
		const Collider3DComponent final = collider.Scaled(scale);
		const float halfHeight = final.Height * 0.5f;
		glm::vec3 size(0.0f);
		switch (final.Type)
		{
		case Collider3DType::Box: size = final.HalfExtents; break;
		case Collider3DType::Sphere: size.x = final.Radius; break;
		case Collider3DType::Capsule: size = { final.Radius, halfHeight - final.Radius, 0.0f }; break; // Jolt wants the straight part only.
		case Collider3DType::Cylinder: size = { final.Radius, halfHeight, 0.0f }; break;
		}
		const glm::vec3 offset = final.Offset + 0.0f; // Adding 0 turns -0 into 0.

		const Key key = { static_cast<float>(final.Type), size.x, size.y, size.z, offset.x, offset.y, offset.z, final.Density };
		if (const auto known = m_Shapes.find(key); known != m_Shapes.end())
			return known->second;

		if (m_Shapes.size() >= m_TidyAt)
		{
			for (auto shape = m_Shapes.begin(); shape != m_Shapes.end();)
				shape = shape->second->GetRefCount() == 1 ? m_Shapes.erase(shape) : std::next(shape);
			m_TidyAt = std::max<size_t>(256, m_Shapes.size() * 2);
		}

		JPH::Ref<JPH::ConvexShape> shape;
		switch (final.Type)
		{
		case Collider3DType::Box: shape = new JPH::BoxShape(ToJolt(size), RoundEdges(std::min({ size.x, size.y, size.z }))); break;
		case Collider3DType::Sphere: shape = new JPH::SphereShape(size.x); break;
		case Collider3DType::Capsule: shape = new JPH::CapsuleShape(size.y, size.x); break;
		case Collider3DType::Cylinder: shape = new JPH::CylinderShape(size.y, size.x, RoundEdges(std::min(size.x, size.y))); break;
		}
		shape->SetDensity(final.Density);

		JPH::RefConst<JPH::Shape> result = shape.GetPtr();
		if (offset != glm::vec3(0.0f))
			result = new JPH::RotatedTranslatedShape(ToJolt(offset), JPH::Quat::sIdentity(), shape);
		m_Shapes.emplace(key, result);
		return result;
	}

} // namespace Pillar
