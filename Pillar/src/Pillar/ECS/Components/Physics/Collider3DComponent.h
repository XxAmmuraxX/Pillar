#pragma once

#include "Pillar/Assets/AssetID.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Pillar {

	enum class Collider3DType : uint8_t
	{
		Box,
		Sphere,
		Capsule, // A cylinder with round ends, standing up along Y. Good for characters.
		Cylinder, // Stands up along Y
		Mesh, // The mesh itself, with every hole and dent. For scenery, and for lifts and doors that the
		      // game moves. What falls needs an inside, so it gets a shrink-wrap instead, as below.
		Hull  // A shrink-wrap around the mesh: solid, fast, and without holes or dents
	};

	// The solid shape of an object in the 3D physics. It fits the engine's own cube and sphere as it
	// is, and grows with the object's scale. A sphere stays round, so it takes the largest of the three.
	//
	// With a Rigidbody3DComponent the object moves. Without one it is scenery, fixed in place, unless
	// there is an object with a Rigidbody3DComponent above it in the hierarchy. Then it is a part of that
	// one, and its shape too. So a table can be a plate and four legs that fall as one thing. A sensor
	// stays on its own and goes along.
	struct Collider3DComponent
	{
		Collider3DType Type = Collider3DType::Box;
		glm::vec3 HalfExtents{ 0.5f }; // Of a box: from the middle to each side
		float Radius = 0.5f;           // Of everything but a box
		float Height = 2.0f;           // Of a capsule or cylinder, from end to end
		glm::vec3 Offset{ 0.0f };      // Moves the shape away from the middle of the object
		glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f }; // Turns the shape inside the object, such as a capsule that lies down
		AssetID MeshID; // Of a mesh or hull. None: the one that the object shows

		float Friction = 0.5f;     // 0 slides like ice, 1 grips like rubber
		float Restitution = 0.0f;  // 0 doesn't bounce, 1 bounces back as high as it fell from
		// How soon a ball that rolls on this or is made of this comes to rest: 0 never, 0.02 on a hard
		// floor, 0.1 on grass. The higher one of the two that touch counts.
		float RollingResistance = 0.02f;
		float Density = 1000.0f;   // Kilograms per cubic metre. Water is 1000, wood about 600, steel 7800.

		// Two objects touch if each one's category is in the other one's mask.
		uint16_t CategoryBits = 0x0001;
		uint16_t MaskBits = 0xFFFF;
		// Two colliders with the same number here don't ask for categories: above 0 they always touch,
		// below 0 they never do. For example for all parts of one machine.
		int16_t GroupIndex = 0;
		bool IsSensor = false; // Notices touches, but lets everything through

		Collider3DComponent() = default;

		static Collider3DComponent Box(const glm::vec3& halfExtents)
		{
			Collider3DComponent collider;
			collider.HalfExtents = halfExtents;
			return collider;
		}
		static Collider3DComponent Sphere(float radius)
		{
			Collider3DComponent collider;
			collider.Type = Collider3DType::Sphere;
			collider.Radius = radius;
			return collider;
		}
		static Collider3DComponent Capsule(float radius, float height)
		{
			Collider3DComponent collider;
			collider.Type = Collider3DType::Capsule;
			collider.Radius = radius;
			collider.Height = height;
			return collider;
		}
		// A capsule for someone whose object is between the feet, as people usually are modelled
		static Collider3DComponent Standing(float radius, float height)
		{
			Collider3DComponent collider = Capsule(radius, height);
			collider.Offset.y = height * 0.5f;
			return collider;
		}
		static Collider3DComponent Cylinder(float radius, float height)
		{
			Collider3DComponent collider = Capsule(radius, height);
			collider.Type = Collider3DType::Cylinder;
			return collider;
		}
		static Collider3DComponent Mesh(AssetID mesh = {})
		{
			Collider3DComponent collider;
			collider.Type = Collider3DType::Mesh;
			collider.MeshID = mesh;
			return collider;
		}
		static Collider3DComponent Hull(AssetID mesh = {})
		{
			Collider3DComponent collider = Mesh(mesh);
			collider.Type = Collider3DType::Hull;
			return collider;
		}

		// A collider that fits around a box, such as the one around a mesh. Something flat becomes a
		// slab with its top in the same place, because things fall through what has no thickness.
		static Collider3DComponent Around(Collider3DType type, glm::vec3 min, const glm::vec3& max)
		{
			if (max.y - min.y < 0.01f)
				min.y = max.y - 0.2f;
			const glm::vec3 half = (max - min) * 0.5f;
			Collider3DComponent collider;
			collider.Type = type;
			collider.HalfExtents = half;
			collider.Radius = type == Collider3DType::Sphere ? std::max({ half.x, half.y, half.z }) : std::max(half.x, half.z);
			collider.Height = half.y * 2.0f;
			collider.Offset = (min + max) * 0.5f;
			return collider;
		}

		// Makes a capsule or cylinder taller or shorter, and leaves its lower end where it is. For crouching.
		void SetHeight(float height)
		{
			Offset += Rotation * glm::vec3(0.0f, (height - Height) * 0.5f, 0.0f);
			Height = height;
		}

		bool UsesMesh() const { return Type == Collider3DType::Mesh || Type == Collider3DType::Hull; }

		// The same collider with the scale of its object worked in: the sizes that the physics uses.
		// Never thinner than a centimetre, and a capsule without a straight part is a sphere. Meshes and
		// hulls have no sizes of their own.
		Collider3DComponent Scaled(const glm::vec3& scale) const
		{
			const auto atLeast = [](float value, float least) { return std::isfinite(value) ? std::max(std::abs(value), least) : least; };
			constexpr float thinnest = 0.005f;
			const float widest = std::max(std::abs(scale.x), std::abs(scale.z));

			Collider3DComponent result = *this;
			for (int axis = 0; axis < 3; ++axis)
				result.HalfExtents[axis] = atLeast(HalfExtents[axis] * scale[axis], thinnest);
			result.Radius = atLeast(Radius * (Type == Collider3DType::Sphere ? std::max(widest, std::abs(scale.y)) : widest), thinnest);
			result.Height = atLeast(Height * scale.y, thinnest * 2.0f);
			if (Type == Collider3DType::Capsule && result.Height < (result.Radius + thinnest) * 2.0f)
				result.Type = Collider3DType::Sphere;
			result.Offset = Offset * scale;
			if (!std::isfinite(result.Offset.x + result.Offset.y + result.Offset.z))
				result.Offset = glm::vec3(0.0f);
			const float length = glm::length(Rotation);
			result.Rotation = std::isfinite(length) && length > 1e-6f ? Rotation / length : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
			result.Density = atLeast(Density, 0.001f);
			return result;
		}

		bool HasSameShape(const Collider3DComponent& other) const
		{
			return Type == other.Type && HalfExtents == other.HalfExtents && Radius == other.Radius
				&& Height == other.Height && Offset == other.Offset && Rotation == other.Rotation && MeshID == other.MeshID && Density == other.Density;
		}
		bool operator==(const Collider3DComponent& other) const
		{
			return HasSameShape(other) && Friction == other.Friction && Restitution == other.Restitution && RollingResistance == other.RollingResistance
				&& CategoryBits == other.CategoryBits && MaskBits == other.MaskBits && GroupIndex == other.GroupIndex && IsSensor == other.IsSensor;
		}
		bool operator!=(const Collider3DComponent& other) const { return !(*this == other); }
	};

} // namespace Pillar
