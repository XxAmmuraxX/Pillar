#pragma once

#include "Pillar.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"

#include <algorithm>
#include <array>
#include <deque>
#include <random>
#include <vector>

// What the things in the physics demo are painted with
struct PhysicsDemoMaterials
{
	static constexpr float FloorSize = 120.0f;

	std::array<Pillar::AssetID, 5> Colors;
	std::array<Pillar::AssetID, 3> Hits; // From a tap to a hard hit. They glow.
	Pillar::AssetID Asleep, Metal, Floor, Glass, Beam, Blast, On, Off;

	void Create()
	{
		auto& assets = Pillar::AssetRegistry::Get();
		const auto add = [&](const glm::vec3& color, float roughness = 0.7f, float glow = 0.0f, float alpha = 1.0f)
		{
			Pillar::MaterialData data;
			data.BaseColor = glm::vec4(color, alpha);
			data.Roughness = roughness;
			data.Emissive = color;
			data.EmissiveStrength = glow;
			if (alpha < 1.0f)
				data.Surface = Pillar::MaterialSurface::SeeThrough;
			return assets.Add(Pillar::Material::Create(data));
		};
		Colors = { add({ 0.86f, 0.36f, 0.27f }), add({ 0.95f, 0.69f, 0.28f }), add({ 0.36f, 0.62f, 0.53f }), add({ 0.27f, 0.45f, 0.70f }), add({ 0.80f, 0.77f, 0.70f }) };
		Hits = { add({ 1.0f, 0.95f, 0.55f }, 0.7f, 0.6f), add({ 1.0f, 0.55f, 0.1f }, 0.7f, 0.9f), add({ 1.0f, 0.08f, 0.05f }, 0.7f, 1.2f) };
		Asleep = add({ 0.35f, 0.36f, 0.38f });
		Metal = add({ 0.12f, 0.13f, 0.15f }, 0.3f);
		Glass = add({ 0.55f, 0.8f, 0.95f }, 0.1f, 0.0f, 0.35f);
		Beam = add({ 1.0f, 0.1f, 0.1f }, 1.0f, 2.0f);
		Blast = add({ 1.0f, 0.6f, 0.2f }, 1.0f, 1.5f, 0.3f);
		On = add({ 0.2f, 0.85f, 0.3f }, 0.6f, 0.5f);
		Off = add({ 0.8f, 0.15f, 0.12f }, 0.6f, 0.2f);

		// Squares of one metre, so that sizes and speeds can be seen.
		auto squares = Pillar::Texture2D::Create(2, 2);
		const uint32_t light = 0xFFD8D8D8, dark = 0xFFB4B4B4, pixels[] = { light, dark, dark, light };
		squares->SetData(pixels, sizeof(pixels));
		Pillar::MaterialData floor;
		floor.BaseColorTexture = assets.Add(squares);
		floor.TexCoordScale = glm::vec2(FloorSize * 0.5f);
		floor.Roughness = 0.9f;
		Floor = assets.Add(Pillar::Material::Create(floor));
	}
};

// A scene with physics and a floor, and short ways to put things on it. Everything is made of ordinary
// components.
class PhysicsStage
{
public:
	struct Thing
	{
		Pillar::Entity Object;
		Pillar::AssetID Color;
	};

	const PhysicsDemoMaterials& Materials;
	Pillar::PhysicsSystem Physics;
	Pillar::Scene Scene{ "Physics" }; // Goes first, and tells the physics.
	std::vector<Thing> Things; // All that can move
	Pillar::Entity Floor, Sun;

	PhysicsStage(const PhysicsDemoMaterials& materials, float gravity)
		: Materials(materials)
		, Physics(glm::vec3(0.0f, gravity, 0.0f))
	{
		Physics.OnAttach(&Scene);
		Floor = AddPicture(Pillar::BuiltinAssets::Plane, materials.Floor, glm::vec3(0.0f), { PhysicsDemoMaterials::FloorSize, 1.0f, PhysicsDemoMaterials::FloorSize });
		Floor.AddComponent<Pillar::Collider3DComponent>(Pillar::Collider3DComponent::Around(Pillar::Collider3DType::Box, { -0.5f, 0.0f, -0.5f }, { 0.5f, 0.0f, 0.5f }));
		Sun = Scene.CreateEntity("Sun");
		Sun.GetComponent<Pillar::TransformComponent>().Rotation = glm::quat(glm::radians(glm::vec3(-48.0f, -35.0f, 0.0f)));
		Sun.AddComponent<Pillar::DirectionalLightComponent>().ShadowDistance = 90.0f;
	}

	static Pillar::TransformComponent& Transform(Pillar::Entity entity) { return entity.GetComponent<Pillar::TransformComponent>(); }
	static void Paint(Pillar::Entity entity, Pillar::AssetID material) { entity.GetComponent<Pillar::MeshRendererComponent>().MaterialIDs[0] = material; }

	// Something to look at. The physics doesn't know it.
	Pillar::Entity AddPicture(Pillar::AssetID mesh, Pillar::AssetID material, const glm::vec3& position, const glm::vec3& scale, bool castsShadows = true)
	{
		Pillar::Entity entity = Scene.CreateEntity("Thing");
		auto& transform = Transform(entity);
		transform.Position = position;
		transform.Scale = scale;
		entity.AddComponent<Pillar::MeshRendererComponent>(mesh, material).CastsShadows = castsShadows;
		return entity;
	}

	Pillar::Entity Add(Pillar::AssetID mesh, Pillar::AssetID material, const Pillar::Collider3DComponent& collider, const glm::vec3& position, const glm::vec3& scale = glm::vec3(1.0f))
	{
		Pillar::Entity entity = AddPicture(mesh, material, position, scale);
		entity.AddComponent<Pillar::Collider3DComponent>(collider);
		return entity;
	}

	Pillar::Entity AddBox(const glm::vec3& size, const glm::vec3& position, Pillar::AssetID material) { return Add(Pillar::BuiltinAssets::Cube, material, {}, position, size); }
	Pillar::Entity AddBall(float size, const glm::vec3& position, Pillar::AssetID material) { return Add(Pillar::BuiltinAssets::Sphere, material, Pillar::Collider3DComponent::Sphere(0.5f), position, glm::vec3(size)); }

	// With a Rigidbody3DComponent it falls. Without one it is scenery.
	Pillar::Entity Loosen(Pillar::Entity entity, float mass = 0.0f)
	{
		entity.AddComponent<Pillar::Rigidbody3DComponent>().Mass = mass;
		Things.push_back({ entity, entity.GetComponent<Pillar::MeshRendererComponent>().MaterialIDs[0] });
		return entity;
	}

	Pillar::AssetID PickColor() { return Materials.Colors[m_Random() % Materials.Colors.size()]; }
	float Random(float from, float to) { return std::uniform_real_distribution<float>(from, to)(m_Random); }

	Pillar::Entity AddShape(const glm::vec3& position)
	{
		using Pillar::Collider3DComponent;
		Pillar::Entity entity;
		switch (m_Random() % 4)
		{
		case 0: entity = AddBox({ Random(0.4f, 1.0f), Random(0.4f, 1.0f), Random(0.4f, 1.0f) }, position, PickColor()); break;
		case 1: entity = AddBall(Random(0.4f, 1.0f), position, PickColor()); break;
		case 2: entity = Add(Pillar::BuiltinAssets::Capsule, PickColor(), Collider3DComponent::Capsule(0.5f, 2.0f), position, glm::vec3(Random(0.3f, 0.6f))); break;
		default: entity = Add(Pillar::BuiltinAssets::Cylinder, PickColor(), Collider3DComponent::Cylinder(0.5f, 1.0f), position, glm::vec3(Random(0.4f, 1.0f))); break;
		}
		Transform(entity).Rotation = glm::normalize(glm::quat(Random(-1, 1), Random(-1, 1), Random(-1, 1), Random(0.1f, 1)));
		return Loosen(entity);
	}

	void DropShapes(int count, float radius, float height)
	{
		for (int i = 0; i < count; ++i)
			AddShape({ Random(-radius, radius), height + i * 0.05f, Random(-radius, radius) });
	}

	// The oldest shots make room for new ones.
	Pillar::Entity Shoot(const glm::vec3& from, const glm::vec3& velocity, float size, float mass)
	{
		Pillar::Entity ball = Loosen(AddBall(size, from, Materials.Metal), mass);
		Physics.SetLinearVelocity(ball, velocity);
		m_Shots.push_back(ball);
		if (m_Shots.size() > 60)
			Remove(m_Shots.front());
		return ball;
	}

	// Pushes everything within reach away: first look who is there, then give each a kick.
	void Blast(const glm::vec3& middle, float reach, float speed)
	{
		for (const entt::entity found : Physics.FindInSphere(middle, reach))
		{
			const glm::vec3 way = Physics.GetCenterOfMass(found) - middle + glm::vec3(0.0f, 0.3f, 0.0f);
			const float distance = glm::length(way);
			if (distance > 1e-3f)
				Physics.AddImpulse(found, way / distance * speed * std::max(1.0f - distance / (reach + 1.0f), 0.0f) * Physics.GetMass(found));
		}
		m_Blasts.push_back({ AddPicture(Pillar::BuiltinAssets::Sphere, Materials.Blast, middle, glm::vec3(0.1f), false), reach, 0.0f });
	}

	void Remove(Pillar::Entity entity)
	{
		m_Shots.erase(std::remove(m_Shots.begin(), m_Shots.end(), entity), m_Shots.end());
		Things.erase(std::find_if(Things.begin(), Things.end(), [&](const Thing& thing) { return thing.Object == entity; }));
		Scene.DestroyEntity(entity);
	}

	void OnUpdate(float time)
	{
		Physics.OnUpdate(time);
		for (size_t i = Things.size(); i-- > 0;)
			if (Transform(Things[i].Object).Position.y < -40.0f)
				Remove(Things[i].Object);
		for (size_t i = m_Blasts.size(); i-- > 0;)
		{
			Flash& blast = m_Blasts[i];
			blast.Age += time;
			Transform(blast.Picture).Scale = glm::vec3(blast.Reach * 2.0f * std::min(std::sqrt(blast.Age / 0.25f), 1.0f));
			if (blast.Age < 0.25f)
				continue;
			Scene.DestroyEntity(blast.Picture);
			m_Blasts.erase(m_Blasts.begin() + i);
		}
	}

private:
	struct Flash
	{
		Pillar::Entity Picture;
		float Reach, Age;
	};

	std::deque<Pillar::Entity> m_Shots;
	std::vector<Flash> m_Blasts;
	std::mt19937 m_Random{ 7 };
};
