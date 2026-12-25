#include "JoltShapes.h"
#include "JoltRuntime.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/ECS/Physics/SolidMesh.h"
#include "Pillar/Logger.h"

#include <Jolt/Core/HashCombine.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace Pillar {

	namespace {

		// Jolt rounds the edges of boxes and cylinders a little, which makes touching faster and
		// steadier. Small shapes get less of it, or it would show.
		float RoundEdges(float thinnestSide) { return std::min(JPH::cDefaultConvexRadius, thinnestSide * 0.2f); }

		// The kinds of flat shapes, after those of Collider3DType
		constexpr float FlatCircle = 100.0f, FlatBox = 101.0f;

		float FlatSize(float half) { return std::isfinite(half) ? std::max(std::abs(half), 0.01f) : 0.01f; }
		float FlatDensity(const ColliderComponent& collider) { return std::isfinite(collider.Density) && collider.Density > 0.0f ? collider.Density : 1.0f; }
		glm::vec3 FlatOffset(const ColliderComponent& collider)
		{
			const glm::vec2 offset = collider.Offset;
			return std::isfinite(offset.x + offset.y) ? glm::vec3(offset, 0.0f) : glm::vec3(0.0f);
		}

	}

	size_t JoltShapes::KeyHash::operator()(const Key& key) const
	{
		return static_cast<size_t>(JPH::HashBytes(key.data(), static_cast<JPH::uint>(sizeof(key))));
	}

	JoltShapes::Key JoltShapes::MakeKey(float kind, const glm::vec3& size, const glm::vec3& offset, const glm::quat& rotation, float density, AssetID mesh)
	{
		// Adding 0 turns -0 into 0.
		const float numbers[12] = { kind, size.x + 0.0f, size.y + 0.0f, size.z + 0.0f, offset.x + 0.0f, offset.y + 0.0f, offset.z + 0.0f, rotation.x + 0.0f, rotation.y + 0.0f, rotation.z + 0.0f, rotation.w + 0.0f, density };
		Key key;
		static_assert(sizeof(numbers) + sizeof(uint64_t) == sizeof(key));
		std::memcpy(key.data(), numbers, sizeof(numbers));
		const uint64_t number = mesh.GetValue();
		std::memcpy(key.data() + 12, &number, sizeof(number));
		return key;
	}

	JPH::RefConst<JPH::Shape> JoltShapes::Get(const Collider3DComponent& collider, const glm::vec3& scale, AssetID mesh, bool canBeExact)
	{
		if (collider.UsesMesh())
		{
			Collider3DComponent final = collider.Scaled(scale);
			glm::vec3 size = scale; // A negative one mirrors it.
			for (int axis = 0; axis < 3; ++axis)
				size[axis] = !std::isfinite(size[axis]) ? 1.0f : std::abs(size[axis]) < 0.0001f ? 0.0001f : size[axis];
			const bool isExact = collider.Type == Collider3DType::Mesh && canBeExact;
			const float density = isExact ? 0.0f : final.Density;
			const Key key = MakeKey(static_cast<float>(isExact ? Collider3DType::Mesh : Collider3DType::Hull), size, final.Offset, final.Rotation, density, mesh);
			if (const auto* known = Find(key))
				return *known;
			if (const auto shape = isExact ? MakeExact(mesh, size) : MakeHull(mesh, size, density))
				return Keep(key, shape, final.Offset, final.Rotation);
			if (m_Reported.insert(mesh).second)
				PIL_CORE_ERROR("A collider can't take the shape of its mesh ({}). It is a box instead.", mesh ? AssetRegistry::Get().GetPath(mesh) : "it has none");
			final = collider;
			final.Type = Collider3DType::Box;
			return Get(final, scale);
		}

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
		const glm::vec3 offset = final.Offset;
		const glm::quat turn = final.Type == Collider3DType::Sphere ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f) : final.Rotation;
		const Key key = MakeKey(static_cast<float>(final.Type), size, offset, turn, final.Density);
		if (const auto* known = Find(key))
			return *known;

		switch (final.Type)
		{
		case Collider3DType::Sphere: return Add(key, new JPH::SphereShape(size.x), final.Density, offset);
		case Collider3DType::Capsule: return Add(key, new JPH::CapsuleShape(size.y, size.x), final.Density, offset, turn);
		case Collider3DType::Cylinder: return Add(key, new JPH::CylinderShape(size.y, size.x, RoundEdges(std::min(size.x, size.y))), final.Density, offset, turn);
		default: return Add(key, new JPH::BoxShape(ToJolt(size), RoundEdges(std::min({ size.x, size.y, size.z }))), final.Density, offset, turn);
		}
	}

	JPH::RefConst<JPH::Shape> JoltShapes::Get(const ColliderComponent& collider)
	{
		if (collider.Type == ColliderType::Polygon)
			return MakePolygon(collider);

		const glm::vec3 offset = FlatOffset(collider);
		// One metre deep, so that kilograms per square metre are the same as per cubic metre.
		static_assert(FlatHalfDepth == 0.5f);
		const float density = FlatDensity(collider);
		const glm::quat upright(1.0f, 0.0f, 0.0f, 0.0f);
		if (collider.Type == ColliderType::Circle)
		{
			const float radius = FlatSize(collider.Radius);
			const Key key = MakeKey(FlatCircle, { radius, 0.0f, 0.0f }, offset, upright, density);
			const auto* known = Find(key);
			return known ? *known : Add(key, new JPH::SphereShape(radius), density, offset);
		}
		const glm::vec3 size(FlatSize(collider.HalfExtents.x), FlatSize(collider.HalfExtents.y), FlatHalfDepth);
		const Key key = MakeKey(FlatBox, size, offset, upright, density);
		const auto* known = Find(key);
		return known ? *known : Add(key, new JPH::BoxShape(ToJolt(size), RoundEdges(std::min({ size.x, size.y, size.z }))), density, offset);
	}

	JPH::MassProperties JoltShapes::FlatDisc(const ColliderComponent& circle)
	{
		const float radius = FlatSize(circle.Radius);
		JPH::MassProperties disc;
		disc.mMass = FlatDensity(circle) * JPH::JPH_PI * radius * radius;
		disc.mInertia = JPH::Mat44::sScale(0.5f * disc.mMass * radius * radius);
		return disc;
	}

	// Not shared, because polygons are rarely the same, and comparing them all takes time.
	JPH::RefConst<JPH::Shape> JoltShapes::MakePolygon(const ColliderComponent& collider)
	{
		std::vector<glm::vec2> corners;
		for (const glm::vec2& corner : collider.Vertices)
		{
			if (std::isfinite(corner.x + corner.y) && corners.size() < ColliderComponent::MaxVertices)
				corners.push_back(corner);
		}
		if (corners.size() < collider.Vertices.size())
			PIL_CORE_WARN("A polygon collider has {} corners. {} of them are used.", collider.Vertices.size(), corners.size());

		const glm::vec2 offset = FlatOffset(collider);
		const auto make = [&]() -> JPH::RefConst<JPH::Shape>
		{
			JPH::ConvexHullShapeSettings settings;
			for (const glm::vec2& corner : corners)
			{
				settings.mPoints.push_back(JPH::Vec3(corner.x + offset.x, corner.y + offset.y, -FlatHalfDepth));
				settings.mPoints.push_back(JPH::Vec3(corner.x + offset.x, corner.y + offset.y, FlatHalfDepth));
			}
			settings.mMaxConvexRadius = JPH::cDefaultConvexRadius;
			settings.SetDensity(FlatDensity(collider));
			const JPH::ShapeSettings::ShapeResult result = settings.Create();
			// Corners in one line give a sheet without a mass, not an error. The depth is one metre, so
			// this is the area too.
			return result.IsValid() && result.Get()->GetVolume() > 1e-5f ? JPH::RefConst<JPH::Shape>(result.Get()) : nullptr;
		};

		JPH::RefConst<JPH::Shape> shape = corners.size() >= 3 ? make() : nullptr;
		if (!shape)
		{
			PIL_CORE_WARN("A polygon collider needs at least three corners that are not in a line. It gets a small triangle instead.");
			corners = { { 0.0f, 0.5f }, { -0.43f, -0.25f }, { 0.43f, -0.25f } };
			shape = make();
		}
		return shape;
	}

	const JPH::RefConst<JPH::Shape>* JoltShapes::Find(const Key& key)
	{
		const auto known = m_Shapes.find(key);
		return known != m_Shapes.end() ? &known->second : nullptr;
	}

	void JoltShapes::Prepare(const std::vector<Wanted>& meshes)
	{
		struct Work { Wanted What; std::shared_ptr<const MeshData> Data; JPH::RefConst<JPH::Shape> Exact; std::vector<glm::vec3> Wrap; };
		std::vector<Work> work;
		std::unordered_set<AssetID> added[2];
		for (const Wanted& wanted : meshes)
		{
			if ((wanted.IsExact ? m_Exact.count(wanted.Mesh) : m_Wraps.count(wanted.Mesh)) || !added[wanted.IsExact].insert(wanted.Mesh).second)
				continue;
			if (auto data = AssetRegistry::Get().GetMeshData(wanted.Mesh)) // Only this thread may read files.
				work.push_back({ wanted, std::move(data), nullptr, {} });
		}
		ParallelFor(work.size(), [&](size_t i)
		{
			if (work[i].What.IsExact)
				work[i].Exact = MakeTree(*work[i].Data);
			else
				work[i].Wrap = MakeSolidWrap(MakeSolidMesh(*work[i].Data)).Corners;
		});
		for (Work& done : work)
		{
			if (done.What.IsExact)
				m_Exact[done.What.Mesh] = done.Exact;
			else
				m_Wraps[done.What.Mesh] = std::move(done.Wrap);
		}
	}

	JPH::RefConst<JPH::Shape> JoltShapes::MakeTree(const MeshData& mesh)
	{
		const SolidMesh solid = MakeSolidMesh(mesh);
		JPH::VertexList corners;
		corners.reserve(solid.Corners.size());
		for (const glm::vec3& corner : solid.Corners)
			corners.push_back({ corner.x, corner.y, corner.z });
		JPH::IndexedTriangleList triangles;
		triangles.reserve(solid.Triangles.size() / 3);
		for (size_t i = 0; i + 2 < solid.Triangles.size(); i += 3)
			triangles.push_back(JPH::IndexedTriangle(solid.Triangles[i], solid.Triangles[i + 1], solid.Triangles[i + 2]));
		const JPH::ShapeSettings::ShapeResult result = JPH::MeshShapeSettings(std::move(corners), std::move(triangles)).Create();
		return result.IsValid() ? result.Get() : JPH::Ref<JPH::Shape>();
	}

	JPH::RefConst<JPH::Shape> JoltShapes::MakeExact(AssetID mesh, const glm::vec3& scale)
	{
		const auto [known, isNew] = m_Exact.try_emplace(mesh);
		if (isNew)
			if (const auto data = AssetRegistry::Get().GetMeshData(mesh))
				known->second = MakeTree(*data);
		if (!known->second || scale == glm::vec3(1.0f))
			return known->second;
		return new JPH::ScaledShape(known->second, ToJolt(scale));
	}

	JPH::RefConst<JPH::Shape> JoltShapes::MakeHull(AssetID mesh, const glm::vec3& scale, float density)
	{
		const auto [known, isNew] = m_Wraps.try_emplace(mesh);
		if (isNew)
			if (const auto data = AssetRegistry::Get().GetMeshData(mesh))
				known->second = MakeSolidWrap(MakeSolidMesh(*data)).Corners;
		if (known->second.empty())
			return nullptr;

		// The scale is worked into the corners, which is faster than scaling them at every touch.
		std::vector<glm::vec3> corners = known->second;
		glm::vec3 min(INFINITY), max(-INFINITY);
		for (glm::vec3& corner : corners)
		{
			corner *= scale;
			min = glm::min(min, corner);
			max = glm::max(max, corner);
		}
		const float size = glm::length(max - min);

		// Something flat gets a thickness of a centimetre, because things fall through what has none.
		glm::vec3 across(0.0f);
		for (size_t i = 1; i + 1 < corners.size(); ++i)
		{
			const glm::vec3 candidate = glm::cross(corners[i] - corners[0], corners[i + 1] - corners[0]);
			if (glm::dot(candidate, candidate) > glm::dot(across, across))
				across = candidate;
		}
		const float length = glm::length(across);
		if (!(length > 0.0f))
			return nullptr;
		across /= length;
		float above = 0.0f, below = 0.0f;
		for (const glm::vec3& corner : corners)
		{
			above = std::max(above, glm::dot(corner - corners[0], across));
			below = std::min(below, glm::dot(corner - corners[0], across));
		}
		if (above - below < 0.01f)
		{
			const size_t count = corners.size();
			for (size_t i = 0; i < count; ++i)
			{
				corners.push_back(corners[i] + across * 0.005f);
				corners[i] -= across * 0.005f;
			}
		}

		JPH::ConvexHullShapeSettings settings;
		for (const glm::vec3& corner : corners)
			settings.mPoints.push_back(ToJolt(corner));
		const float thinnest = std::max(std::min({ max.x - min.x, max.y - min.y, max.z - min.z }), 0.01f) * 0.5f;
		settings.mMaxConvexRadius = RoundEdges(thinnest);
		settings.mMaxErrorConvexRadius = std::min(0.02f, thinnest * 0.1f);
		settings.mHullTolerance = std::max(size * 1e-4f, 1e-5f);
		settings.SetDensity(density);
		const JPH::ShapeSettings::ShapeResult result = settings.Create();
		return result.IsValid() ? JPH::RefConst<JPH::Shape>(result.Get()) : nullptr;
	}

	JPH::RefConst<JPH::Shape> JoltShapes::Join(const std::vector<Part>& parts)
	{
		if (parts.size() == 1)
		{
			const Part& part = parts[0];
			if (part.Position == glm::vec3(0.0f) && part.Rotation == glm::quat(1.0f, 0.0f, 0.0f, 0.0f))
				return part.Shape;
			return new JPH::RotatedTranslatedShape(ToJolt(part.Position), ToJolt(part.Rotation), part.Shape);
		}
		JPH::StaticCompoundShapeSettings settings;
		for (const Part& part : parts)
			settings.AddShape(ToJolt(part.Position), ToJolt(part.Rotation), part.Shape);
		const JPH::ShapeSettings::ShapeResult result = settings.Create();
		return result.IsValid() ? JPH::RefConst<JPH::Shape>(result.Get()) : nullptr;
	}

	uint32_t JoltShapes::PartOf(const JPH::Shape& joined, JPH::SubShapeID place)
	{
		JPH::SubShapeID inside;
		return joined.GetSubType() == JPH::EShapeSubType::StaticCompound ? static_cast<const JPH::StaticCompoundShape&>(joined).GetSubShapeIndexFromID(place, inside) : 0;
	}

	JPH::RefConst<JPH::Shape> JoltShapes::Add(const Key& key, JPH::ConvexShape* shape, float density, const glm::vec3& offset, const glm::quat& rotation)
	{
		shape->SetDensity(density);
		return Keep(key, shape, offset, rotation);
	}

	JPH::RefConst<JPH::Shape> JoltShapes::Keep(const Key& key, JPH::RefConst<JPH::Shape> shape, const glm::vec3& offset, const glm::quat& rotation)
	{
		if (m_Shapes.size() >= m_TidyAt)
		{
			for (auto known = m_Shapes.begin(); known != m_Shapes.end();)
				known = known->second->GetRefCount() == 1 ? m_Shapes.erase(known) : std::next(known);
			m_TidyAt = std::max<size_t>(256, m_Shapes.size() * 2);
		}

		JPH::RefConst<JPH::Shape> result = shape;
		if (offset != glm::vec3(0.0f) || rotation != glm::quat(1.0f, 0.0f, 0.0f, 0.0f))
			result = new JPH::RotatedTranslatedShape(ToJolt(offset), ToJolt(rotation), shape);
		m_Shapes.emplace(key, result);
		return result;
	}

} // namespace Pillar
