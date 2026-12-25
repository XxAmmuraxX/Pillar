#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>
#include <cmath>

namespace Pillar {

	enum class ColliderType
	{
		Circle,
		Box,
		Polygon
	};

	// The solid shape of a flat object, for 2D games. It needs a RigidbodyComponent to do anything.
	//
	// Sizes are in world units: unlike a Collider3DComponent, it doesn't grow with the object's scale.
	struct ColliderComponent
	{
		ColliderType Type = ColliderType::Circle;

		// Shape parameters
		glm::vec2 Offset = { 0.0f, 0.0f };      // Local offset from body origin
		union {
			float Radius;                        // For Circle
			glm::vec2 HalfExtents;              // For Box
		};
		// For Polygon: 3 to MaxVertices corners, in any order. Dents are filled in.
		std::vector<glm::vec2> Vertices;
		static constexpr size_t MaxVertices = 128;

		// Material
		float Density = 1.0f;                   // Kilograms per square metre
		float Friction = 0.3f;
		float Restitution = 0.0f;               // Bounciness

		// Collision filtering
		uint16_t CategoryBits = 0x0001;         // What am I?
		uint16_t MaskBits = 0xFFFF;             // What do I collide with?
		// Two objects of the same group always touch if it is positive, and never if it is negative.
		// The categories only count for the rest.
		int16_t GroupIndex = 0;

		// Sensor flag
		bool IsSensor = false;                  // Trigger collisions only (no physics response)

		ColliderComponent() : Radius(0.5f) {}
		ColliderComponent(const ColliderComponent&) = default;

		// Convenience constructors
		static ColliderComponent Circle(float radius)
		{
			ColliderComponent c;
			c.Type = ColliderType::Circle;
			c.Radius = radius;
			return c;
		}

		static ColliderComponent Box(glm::vec2 halfExtents)
		{
			ColliderComponent c;
			c.Type = ColliderType::Box;
			c.HalfExtents = halfExtents;
			return c;
		}

		static ColliderComponent Polygon(const std::vector<glm::vec2>& vertices)
		{
			ColliderComponent c;
			c.Type = ColliderType::Polygon;
			c.Vertices = vertices;
			return c;
		}

		// Helper: Create regular polygon (e.g., triangle, pentagon, hexagon)
		static ColliderComponent RegularPolygon(int sides, float radius)
		{
			ColliderComponent c;
			c.Type = ColliderType::Polygon;
			c.Vertices.clear();

			for (int i = 0; i < sides; ++i)
			{
				float angle = (2.0f * 3.14159265f * i) / sides;
				c.Vertices.push_back({
					radius * cosf(angle),
					radius * sinf(angle)
				});
			}

			return c;
		}

		bool HasSameShape(const ColliderComponent& other) const
		{
			if (Type != other.Type || Offset != other.Offset || Density != other.Density)
				return false;
			switch (Type)
			{
			case ColliderType::Circle: return Radius == other.Radius;
			case ColliderType::Box: return HalfExtents == other.HalfExtents;
			default: return Vertices == other.Vertices;
			}
		}
		bool operator==(const ColliderComponent& other) const
		{
			return HasSameShape(other) && Friction == other.Friction && Restitution == other.Restitution
				&& CategoryBits == other.CategoryBits && MaskBits == other.MaskBits && GroupIndex == other.GroupIndex && IsSensor == other.IsSensor;
		}
		bool operator!=(const ColliderComponent& other) const { return !(*this == other); }
	};

} // namespace Pillar
