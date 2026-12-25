#include "CreatureMaker.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Scene.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Pillar {

	namespace {

		const glm::quat Straight(1.0f, 0.0f, 0.0f, 0.0f);

		Entity Hang(Entity parent, const char* name, const glm::vec3& place)
		{
			Scene& scene = *parent.GetScene();
			Entity entity = scene.CreateEntity(name);
			scene.SetParent(entity, parent, false);
			entity.GetComponent<TransformComponent>().Position = place;
			return entity;
		}

		// Something to look at, below an object that turns
		void Dress(Entity parent, AssetID mesh, AssetID material, const glm::vec3& place, const glm::vec3& scale, const glm::quat& turn = Straight)
		{
			Entity entity = Hang(parent, "Shape", place);
			auto& transform = entity.GetComponent<TransformComponent>();
			transform.Scale = scale;
			transform.Rotation = turn;
			if (material)
				entity.AddComponent<MeshRendererComponent>(mesh, material);
			else
				entity.AddComponent<MeshRendererComponent>(mesh);
		}

		glm::quat TurnUpTo(const glm::vec3& way)
		{
			const glm::vec3 up(0.0f, 1.0f, 0.0f), axis = glm::cross(up, way);
			const float sine = glm::length(axis);
			if (sine < 1e-5f)
				return glm::dot(up, way) < 0.0f ? glm::angleAxis(glm::pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f)) : Straight;
			return glm::angleAxis(std::atan2(sine, glm::dot(up, way)), axis / sine);
		}

		void CollectFeet(Entity entity, std::vector<Entity>& feet)
		{
			if (entity.HasComponent<LegComponent>())
				feet.push_back(entity);
			for (Entity child : entity.GetChildren())
				CollectFeet(child, feet);
		}

	}

	std::vector<Entity> FindFeet(Entity creature)
	{
		std::vector<Entity> feet;
		if (!creature)
			return feet;
		CollectFeet(creature, feet);
		// By the place of the hip, which never changes. The order in which a scene lists its objects does.
		const auto hip = [&](Entity foot)
		{
			Entity part = foot;
			for (Entity above = foot.GetParent(); above && above != creature; above = above.GetParent())
				part = above;
			const glm::vec3 place = part.GetComponent<TransformComponent>().Position;
			return std::array<long, 2>{ std::lround(place.z * 1000.0f), std::lround(place.x * 1000.0f) };
		};
		std::stable_sort(feet.begin(), feet.end(), [&](Entity a, Entity b) { return hip(a) < hip(b); });
		return feet;
	}

	Entity AddCreatureLeg(Entity body, const std::vector<glm::vec3>& joints, float thickness, const CreatureLook& look, float depth)
	{
		const glm::vec3 shift(0.0f, 0.0f, depth);
		Entity above = body;
		glm::vec3 before(0.0f);
		for (size_t i = 0; i < joints.size(); ++i)
		{
			const bool isFoot = i + 1 == joints.size();
			Entity part = Hang(above, isFoot ? "Foot" : i == 0 ? "Hip" : i == 1 ? "Knee" : "Ankle", joints[i] - before);
			if (i > 0)
			{
				// The bone hangs below the joint that turns it.
				const glm::vec3 along = joints[i] - before;
				const float length = std::max(glm::length(along), 1e-4f), width = thickness * (isFoot ? 1.3f : 2.0f);
				Dress(above, BuiltinAssets::Cylinder, look.Bones, along * 0.5f + shift, { width, length, width }, TurnUpTo(along / length));
				Dress(above, BuiltinAssets::Sphere, look.Body, shift, glm::vec3(thickness * 2.9f));
			}
			before = joints[i];
			above = part;
		}
		Dress(above, BuiltinAssets::Sphere, look.Body, shift, glm::vec3(thickness * 2.0f));
		above.AddComponent<LegComponent>().Thickness = thickness;
		return above;
	}

	Entity MakeCreature(Scene& scene, CreatureShape shape, const glm::vec3& position, const CreatureLook& look)
	{
		const char* names[] = { "Spider", "Crab", "Dog", "Strider" };
		Entity body = scene.CreateEntity(names[static_cast<int>(shape)]);
		body.AddComponent<CreatureComponent>();
		const auto finish = [&](float height, const glm::vec3& half, float mass)
		{
			body.GetComponent<TransformComponent>().Position = position + glm::vec3(0.0f, height, 0.0f);
			body.AddComponent<Collider3DComponent>(Collider3DComponent::Box(half));
			body.AddComponent<Rigidbody3DComponent>().Mass = mass;
			return body;
		};
		const glm::vec3 ahead(1.0f, 0.0f, 0.0f); // Turning around this tips something upright over to the front.

		if (shape == CreatureShape::Dog)
		{
			Dress(body, BuiltinAssets::Capsule, look.Body, glm::vec3(0.0f), { 0.34f, 0.44f, 0.34f }, glm::angleAxis(glm::half_pi<float>(), ahead));
			Dress(body, BuiltinAssets::Cube, look.Body, { 0.0f, 0.22f, -0.55f }, { 0.22f, 0.22f, 0.3f });
			Dress(body, BuiltinAssets::Cube, look.Bones, { 0.0f, 0.18f, -0.74f }, { 0.13f, 0.12f, 0.14f });
			for (const float side : { -1.0f, 1.0f })
			{
				Dress(body, BuiltinAssets::Cube, look.Bones, { side * 0.09f, 0.38f, -0.46f }, { 0.05f, 0.14f, 0.08f });
				Dress(body, BuiltinAssets::Sphere, look.Eyes, { side * 0.07f, 0.27f, -0.7f }, glm::vec3(0.05f));
			}
			Dress(body, BuiltinAssets::Cylinder, look.Body, { 0.0f, 0.24f, 0.56f }, { 0.06f, 0.34f, 0.06f }, glm::angleAxis(0.7f, ahead));
			for (const float side : { -1.0f, 1.0f })
				for (const float front : { -1.0f, 1.0f })
					AddCreatureLeg(body, { { side * 0.18f, 0.0f, front * 0.35f }, { side * 0.18f, -0.33f, front * 0.35f + 0.08f * front }, { side * 0.18f, -0.62f, front * 0.35f } }, 0.05f, look);
			return finish(0.62f, { 0.15f, 0.15f, 0.4f }, 20.0f);
		}
		if (shape == CreatureShape::Strider)
		{
			Dress(body, BuiltinAssets::Sphere, look.Body, { 0.0f, 0.1f, 0.0f }, { 0.75f, 0.6f, 0.9f });
			Dress(body, BuiltinAssets::Sphere, look.Eyes, { 0.0f, 0.2f, -0.38f }, glm::vec3(0.22f));
			for (const float side : { -1.0f, 1.0f })
				AddCreatureLeg(body, { { side * 0.25f, 0.0f, 0.0f }, { side * 0.3f, -0.62f, 0.22f }, { side * 0.3f, -1.3f, 0.0f } }, 0.06f, look);
			return finish(1.3f, { 0.3f, 0.25f, 0.35f }, 25.0f);
		}

		// Knees up, feet far out
		const bool isCrab = shape == CreatureShape::Crab;
		Dress(body, BuiltinAssets::Sphere, look.Body, { 0.0f, 0.04f, isCrab ? 0.08f : 0.18f }, isCrab ? glm::vec3(0.95f, 0.34f, 0.7f) : glm::vec3(0.6f, 0.46f, 0.74f));
		Dress(body, BuiltinAssets::Sphere, look.Bones, { 0.0f, 0.02f, -0.3f }, isCrab ? glm::vec3(0.6f, 0.26f, 0.4f) : glm::vec3(0.36f, 0.28f, 0.36f));
		for (const float side : { -1.0f, 1.0f })
			for (const float up : { 0.0f, 1.0f })
				Dress(body, BuiltinAssets::Sphere, look.Eyes, { side * (0.05f + 0.05f * up), 0.05f + 0.07f * up, -0.46f + 0.03f * up }, glm::vec3(0.06f));
		const int legsPerSide = isCrab ? 4 : 3;
		for (const float side : { -1.0f, 1.0f })
			for (int i = 0; i < legsPerSide; ++i)
			{
				const float z = i / (legsPerSide - 1.0f) - 0.5f;
				if (isCrab)
					AddCreatureLeg(body, { { side * 0.35f, 0.0f, z * 0.6f }, { side * 0.75f, 0.22f, z * 1.1f }, { side * 1.0f, -0.35f, z * 1.5f } }, 0.045f, look);
				else
					AddCreatureLeg(body, { { side * 0.25f, 0.0f, z * 0.7f }, { side * 0.65f, 0.35f, z * 1.1f }, { side * 0.95f, -0.5f, z * 1.5f } }, 0.05f, look);
			}
		return isCrab ? finish(0.35f, { 0.4f, 0.12f, 0.35f }, 12.0f) : finish(0.5f, { 0.25f, 0.15f, 0.45f }, 10.0f);
	}

} // namespace Pillar
