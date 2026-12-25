#pragma once

#include "PhysicsFixture.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Systems/CreatureSystem.h"
#include <vector>

// A world with creatures in it
struct CreatureWorld : PhysicsWorld
{
	struct Walker
	{
		Pillar::Entity Body;
		std::vector<Pillar::Entity> Hips, Feet;
		Pillar::CreatureComponent& Settings() { return Body.GetComponent<Pillar::CreatureComponent>(); }
	};

	CreatureWorld() { Creatures.OnAttach(Level.get()); }
	~CreatureWorld() { Creatures.OnDetach(); }

	Pillar::Entity Hang(Pillar::Entity parent, const glm::vec3& place)
	{
		Pillar::Entity entity = Level->CreateEntity("Part");
		Level->SetParent(entity, parent, false);
		Transform(entity).Position = place;
		return entity;
	}
	// A leg whose joints are at these places, seen from the body. The last one is the foot.
	void AddLeg(Walker& walker, const std::vector<glm::vec3>& places)
	{
		Pillar::Entity above = walker.Body;
		glm::vec3 before(0.0f);
		for (const glm::vec3& place : places)
		{
			above = Hang(above, place - before);
			if (before == glm::vec3(0.0f))
				walker.Hips.push_back(above);
			before = place;
		}
		above.AddComponent<Pillar::LegComponent>();
		walker.Feet.push_back(above);
	}

	// Knees up, feet far out. Stands half a metre high.
	Walker MakeSpider(const glm::vec3& position, int legsPerSide = 3, float mass = 10.0f)
	{
		Walker walker;
		walker.Body = Make(Pillar::Collider3DComponent::Box({ 0.25f, 0.15f, 0.45f }), position, Pillar::BodyType::Dynamic, mass);
		walker.Body.AddComponent<Pillar::CreatureComponent>();
		for (const float side : { -1.0f, 1.0f })
			for (int i = 0; i < legsPerSide; ++i)
			{
				const float z = legsPerSide > 1 ? (i / (legsPerSide - 1.0f) - 0.5f) : 0.0f;
				AddLeg(walker, { { side * 0.25f, 0.0f, z * 0.7f }, { side * 0.65f, 0.35f, z * 1.1f }, { side * 0.95f, -0.5f, z * 1.5f } });
			}
		return walker;
	}
	// Four legs straight below it. Front knees bend forward, back knees bend backwards.
	Walker MakeDog(const glm::vec3& position)
	{
		Walker walker;
		walker.Body = Make(Pillar::Collider3DComponent::Box({ 0.15f, 0.15f, 0.4f }), position, Pillar::BodyType::Dynamic, 20.0f);
		walker.Body.AddComponent<Pillar::CreatureComponent>();
		for (const float side : { -1.0f, 1.0f })
			for (const float front : { -1.0f, 1.0f })
				AddLeg(walker, { { side * 0.18f, 0.0f, front * 0.35f }, { side * 0.18f, -0.33f, front * 0.35f + front * 0.08f }, { side * 0.18f, -0.62f, front * 0.35f } });
		return walker;
	}
	// Two legs, seen from the side
	Walker MakeFlatBird(const glm::vec2& position)
	{
		Walker walker;
		walker.Body = MakeFlat(Pillar::ColliderComponent::Box({ 0.3f, 0.2f }), position);
		walker.Body.AddComponent<Pillar::CreatureComponent>();
		for (int i = 0; i < 2; ++i)
			AddLeg(walker, { { 0.0f, 0.0f, 0.0f }, { -0.15f, -0.4f, 0.0f }, { 0.02f, -0.78f, 0.0f } });
		return walker;
	}

	void Play(float seconds, float frame = Frame)
	{
		for (int i = 0, count = static_cast<int>(std::lround(seconds / frame)); i < count; ++i)
			Advance(frame);
	}
	void Advance(float frame = Frame)
	{
		Physics.OnUpdate(frame);
		Creatures.OnUpdate(frame);
	}

	Pillar::CreatureSystem Creatures{ &Physics };
};
