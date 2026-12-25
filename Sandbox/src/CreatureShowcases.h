#pragma once

#include "DemoCamera.h"
#include "DemoCreatures.h"
#include "PhysicsStage.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Systems/BodySystem.h"
#include "Pillar/ECS/Systems/CreatureSystem.h"
#include "Pillar/Utils/AssetManager.h"

#include <glm/gtx/quaternion.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Something to look at, below an object that moves
inline Pillar::Entity Dress(Pillar::Entity parent, Pillar::AssetID mesh, Pillar::AssetID material, const glm::vec3& place, const glm::vec3& scale)
{
	Pillar::Scene& scene = *parent.GetScene();
	Pillar::Entity entity = scene.CreateEntity("Shape");
	scene.SetParent(entity, parent, false);
	PhysicsStage::Transform(entity).Position = place;
	PhysicsStage::Transform(entity).Scale = scale;
	entity.AddComponent<Pillar::MeshRendererComponent>(mesh, material);
	return entity;
}

// A world with creatures in it
class CreatureStage
{
public:
	static constexpr uint16_t CreatureBit = 0x0002; // Creatures don't step on each other.

	PhysicsStage World;
	Pillar::CreatureSystem Creatures;
	Pillar::BodySystem Bodies; // Necks, arms and soft parts
	std::vector<Pillar::Entity> All;
	glm::vec3 Way{ 0.0f }; // What the player asks for with the arrow keys, as seen by the camera

	explicit CreatureStage(const PhysicsDemoMaterials& materials)
		: World(materials, -9.81f)
		, Creatures(&World.Physics)
		, Bodies(&World.Physics)
	{
		Creatures.OnAttach(&World.Scene);
		Bodies.OnAttach(&World.Scene);
	}
	~CreatureStage()
	{
		Bodies.OnDetach();
		Creatures.OnDetach();
	}

	Pillar::Entity Add(DemoCreature kind, const glm::vec3& position, Pillar::AssetID color, float yaw = 0.0f)
	{
		Pillar::Entity creature = MakeDemoCreature(World.Scene, kind, position, World.Materials, color);
		PhysicsStage::Transform(creature).Rotation = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
		creature.GetComponent<Pillar::Collider3DComponent>().CategoryBits = CreatureBit;
		creature.GetComponent<Pillar::CreatureComponent>().GroundMask = static_cast<uint16_t>(~CreatureBit);
		All.push_back(creature);
		return creature;
	}

	void Remove(Pillar::Entity creature)
	{
		All.erase(std::remove(All.begin(), All.end(), creature), All.end());
		World.Scene.DestroyEntity(creature);
	}

	void Tear(Pillar::Entity foot)
	{
		const entt::entity leg = Creatures.TearOff(foot);
		if (leg != entt::null)
			m_LooseLegs.emplace_back(leg, &World.Scene);
	}
	void ClearLegs()
	{
		for (Pillar::Entity leg : m_LooseLegs)
			World.Scene.DestroyEntity(leg);
		m_LooseLegs.clear();
	}

	// Walks this way and turns to look there.
	static void Steer(Pillar::Entity creature, glm::vec3 way, float speed)
	{
		auto& settings = creature.GetComponent<Pillar::CreatureComponent>();
		way.y = 0.0f;
		const float length = glm::length(way);
		if (length < 1e-3f || speed <= 0.0f)
		{
			settings.Move = glm::vec3(0.0f);
			settings.Turn = 0.0f;
			return;
		}
		way /= length;
		const glm::vec3 looks = PhysicsStage::Transform(creature).Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
		const float off = std::atan2(glm::cross(looks, way).y, glm::dot(looks, way));
		settings.Turn = std::clamp(off * 3.0f, -2.0f, 2.0f);
		settings.Move = way * speed * std::max(std::cos(off), 0.25f); // Slower, until it looks where it goes.
	}

	// The same for one that climbs. The way is still meant as on flat ground: into a wall is up that wall.
	static void SteerAlongGround(Pillar::Entity creature, glm::vec3 way, float speed)
	{
		const glm::quat turned = PhysicsStage::Transform(creature).Rotation;
		const glm::vec3 up = turned * glm::vec3(0.0f, 1.0f, 0.0f);
		const glm::quat lean = up.y > -0.99f ? glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f), up) : glm::quat(0.0f, 1.0f, 0.0f, 0.0f);
		auto& settings = creature.GetComponent<Pillar::CreatureComponent>();
		way.y = 0.0f;
		const float length = glm::length(way);
		if (length < 1e-3f || speed <= 0.0f)
		{
			settings.Move = glm::vec3(0.0f);
			settings.Turn = 0.0f;
			return;
		}
		way /= length;
		const glm::vec3 looks = glm::inverse(lean) * turned * glm::vec3(0.0f, 0.0f, -1.0f);
		const float off = std::atan2(glm::cross(looks, way).y, glm::dot(looks, way));
		settings.Turn = std::clamp(off * 3.0f, -2.0f, 2.0f);
		settings.Move = lean * way * speed * std::max(std::cos(off), 0.25f);
	}

	void OnUpdate(float time)
	{
		World.OnUpdate(time);
		Creatures.OnUpdate(time);
		Bodies.OnUpdate(time);
	}

private:
	std::vector<Pillar::Entity> m_LooseLegs;
};

// One scene of the creature demo
class CreatureShowcase
{
public:
	virtual ~CreatureShowcase() = default;

	virtual void Build(CreatureStage& stage, DemoCamera& camera) = 0;
	virtual void OnUpdate(CreatureStage&, float /*time*/) {} // Before the physics
	virtual void OnPanel(CreatureStage&) {}
	virtual void OnLabels(CreatureStage&, const DemoCamera&) {}
	virtual void OnTear(CreatureStage&) {} // The player wants to see a leg come off.
	virtual bool OnRender(CreatureStage&, const Pillar::SceneView&) { return false; } // Draws the picture itself, or not
	virtual Pillar::Entity GetHero() { return {}; } // The camera goes along with this one.
};

// A path with stairs, a seesaw, a lift and rubble. Nobody has animated any of these steps.
class PathShowcase final : public CreatureShowcase
{
public:
	void Build(CreatureStage& stage, DemoCamera& camera) override
	{
		using namespace Pillar;
		PhysicsStage& world = stage.World;
		const auto& materials = world.Materials;
		// Up the stairs, over a landing, and down a slope
		for (int i = 0; i < 6; ++i)
			world.AddBox({ 4.0f, 0.12f * (i + 1), 0.45f }, { 0.0f, 0.06f * (i + 1), -3.0f - i * 0.45f }, materials.Colors[4]);
		world.AddBox({ 4.0f, 0.72f, 3.0f }, { 0.0f, 0.36f, -6.975f }, materials.Colors[4]);
		Entity slope = world.AddBox({ 4.0f, 0.2f, 3.2f }, { 0.0f, 0.27f, -9.95f }, materials.Colors[4]);
		PhysicsStage::Transform(slope).Rotation = glm::angleAxis(glm::radians(-13.2f), glm::vec3(1.0f, 0.0f, 0.0f));

		// Rubble. The large pieces can be pushed away.
		for (int i = 0; i < 90; ++i)
		{
			const float size = world.Random(0.15f, 0.55f), height = world.Random(0.06f, 0.24f);
			Entity stone = world.AddBox({ size, height, world.Random(0.2f, 0.55f) }, { world.Random(5.5f, 10.5f), height * 0.45f, world.Random(-12.5f, -7.0f) }, materials.Colors[i % 3 + 2]);
			PhysicsStage::Transform(stone).Rotation = glm::angleAxis(world.Random(0.0f, 3.0f), glm::vec3(0.0f, 1.0f, 0.0f));
		}

		// A seesaw: a plank on a hinge
		Entity plank = world.Loosen(world.AddBox({ 2.0f, 0.12f, 5.0f }, { 8.0f, 0.5f, -2.5f }, materials.Colors[1]), 40.0f);
		auto& hinge = plank.AddComponent<JointComponent>(JointComponent::Hinge({ 1.0f, 0.0f, 0.0f }).Between(-0.19f, 0.19f));
		hinge.Friction = 40.0f;
		Entity foot = world.AddPicture(BuiltinAssets::Cylinder, materials.Metal, { 8.0f, 0.24f, -2.5f }, { 0.4f, 1.9f, 0.4f });
		PhysicsStage::Transform(foot).Rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f));

		// A lift that never waits
		m_Lift = world.AddBox({ 3.5f, 0.3f, 3.5f }, { 4.0f, 0.0f, 4.0f }, materials.Metal);
		m_Lift.AddComponent<Rigidbody3DComponent>(BodyType::Kinematic);
		m_Lift.GetComponent<Collider3DComponent>().Friction = 0.9f;

		m_Route = { { 0.0f, 0.0f, -2.0f }, { 0.0f, 0.0f, -7.0f }, { 0.0f, 0.0f, -12.5f }, { 4.0f, 0.0f, -12.0f }, { 8.0f, 0.0f, -10.0f }, { 8.0f, 0.0f, -5.8f }, { 8.0f, 0.0f, 1.2f }, { 6.8f, 0.0f, 4.0f }, { 4.0f, 0.0f, 4.0f }, { 0.0f, 0.0f, 3.0f } };
		SetKind(stage, m_Kind);
		camera.Eye = { -5.5f, 3.2f, 6.0f };
		camera.Yaw = 0.55f;
		camera.Pitch = -0.3f;
	}

	void OnUpdate(CreatureStage& stage, float time) override
	{
		m_Time += time;
		PhysicsStage::Transform(m_Lift).Position = { 4.0f + std::sin(m_Time * 0.6f) * 0.8f, 0.05f - std::cos(m_Time * 0.8f) * 0.13f, 4.0f };
		const glm::vec3 place = PhysicsStage::Transform(m_Hero).Position;
		m_Idle = glm::length(stage.Way) > 0.0f ? 0.0f : m_Idle + time;
		if (m_Idle < 3.0f) // The player steers, and gets a moment to think.
		{
			stage.Steer(m_Hero, stage.Way, m_Speed);
			return;
		}
		const glm::vec3 way = m_Route[m_Next] - place;
		if (glm::length(glm::vec2(way.x, way.z)) < 0.7f)
			m_Next = (m_Next + 1) % m_Route.size();
		stage.Steer(m_Hero, way, m_Speed);
	}

	void OnPanel(CreatureStage& stage) override
	{
		ImGui::TextUnformatted("The arrow keys steer it. Left alone, it walks its round.\n"
			"No animation was made for this: Pillar works out where each\n"
			"foot goes, and the legs bend to reach it.");
		const char* names[] = { "Spider", "Crab", "Dog", "Strider" };
		for (int i = 0; i < 4; ++i)
		{
			if (i > 0)
				ImGui::SameLine();
			if (ImGui::RadioButton(names[i], m_Kind == static_cast<DemoCreature>(i)))
				SetKind(stage, static_cast<DemoCreature>(i));
		}
		auto& settings = m_Hero.GetComponent<Pillar::CreatureComponent>();
		ImGui::SliderFloat("Speed", &m_Speed, 0.2f, std::max(stage.Creatures.GetState(m_Hero).TopSpeed, 0.5f), "%.1f m/s");
		ImGui::SliderFloat("Height", &settings.Height, 0.5f, 1.2f, "%.2f");
		ImGui::SliderFloat("Step height", &settings.StepHeight, 0.05f, 0.5f, "%.2f");
		ImGui::SliderFloat("Bounce", &settings.Bounce, 0.0f, 0.9f, "%.2f");
		ImGui::SliderFloat("Firmness", &settings.Firmness, 1.0f, 6.0f, "%.1f");
	}

	void OnTear(CreatureStage& stage) override
	{
		const auto feet = FindFeet(m_Hero);
		if (feet.size() > 2)
			stage.Tear(feet[feet.size() / 2]);
	}

	Pillar::Entity GetHero() override { return m_Hero; }

private:
	void SetKind(CreatureStage& stage, DemoCreature kind)
	{
		glm::vec3 place(0.0f);
		float yaw = 0.0f;
		if (m_Hero)
		{
			const auto& transform = PhysicsStage::Transform(m_Hero);
			const glm::vec3 looks = transform.Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
			place = transform.Position;
			yaw = std::atan2(-looks.x, -looks.z);
			stage.Remove(m_Hero);
			stage.ClearLegs();
		}
		m_Kind = kind;
		m_Hero = stage.Add(kind, place, stage.World.Materials.Colors[static_cast<int>(kind)], yaw);
	}

	Pillar::Entity m_Hero, m_Lift;
	DemoCreature m_Kind = DemoCreature::Spider;
	std::vector<glm::vec3> m_Route;
	size_t m_Next = 0;
	float m_Time = 0.0f, m_Idle = 10.0f, m_Speed = 1.6f;
};

// Hundreds of them, each with feet of its own
class CrowdShowcase final : public CreatureShowcase
{
public:
	void Build(CreatureStage& stage, DemoCamera& camera) override
	{
		PhysicsStage& world = stage.World;
		for (int i = 0; i < 160; ++i)
		{
			const float angle = world.Random(0.0f, 6.28f), distance = world.Random(5.0f, 32.0f), height = world.Random(0.1f, 0.35f);
			Pillar::Entity stone = world.AddBox({ world.Random(0.6f, 2.5f), height, world.Random(0.6f, 2.5f) }, { std::cos(angle) * distance, height * 0.5f, std::sin(angle) * distance }, world.Materials.Colors[4]);
			PhysicsStage::Transform(stone).Rotation = glm::angleAxis(angle * 5.0f, glm::vec3(0.0f, 1.0f, 0.0f));
		}
		SetCount(stage, m_Count);
		camera.Eye = { 0.0f, 9.0f, 26.0f };
		camera.Pitch = -0.36f;
	}

	void OnUpdate(CreatureStage& stage, float) override
	{
		for (size_t i = 0; i < stage.All.size(); ++i)
		{
			// Round and round, each in its own lane
			const glm::vec3 place = PhysicsStage::Transform(stage.All[i]).Position;
			const float lane = 4.0f + (i % 24) * 1.15f, distance = std::max(glm::length(glm::vec2(place.x, place.z)), 0.1f);
			const glm::vec3 out(place.x / distance, 0.0f, place.z / distance);
			stage.Steer(stage.All[i], glm::vec3(out.z, 0.0f, -out.x) + out * std::clamp((lane - distance) * 0.6f, -1.0f, 1.0f), 1.2f + (i * 37 % 10) * 0.08f);
		}
	}

	void OnPanel(CreatureStage& stage) override
	{
		const Pillar::CreatureStats& stats = stage.Creatures.GetStats();
		m_Think = glm::mix(m_Think, stats.ThinkMilliseconds, 0.05f);
		m_Bend = glm::mix(m_Bend, stats.PoseMilliseconds, 0.05f);
		if (ImGui::SliderInt("Spiders", &m_Count, 10, 1000))
			SetCount(stage, m_Count);
		ImGui::Text("%d legs. Thinking takes %.2f ms, bending the legs %.2f ms.", m_Count * 6, m_Think, m_Bend);
		ImGui::TextUnformatted("One picture has 16.7 ms at 60 pictures a second.");
	}

private:
	void SetCount(CreatureStage& stage, int count)
	{
		while (static_cast<int>(stage.All.size()) > count)
			stage.Remove(stage.All.back());
		while (static_cast<int>(stage.All.size()) < count)
		{
			const int i = static_cast<int>(stage.All.size());
			const float distance = 4.0f + (i % 24) * 1.15f, angle = i * 2.39996f;
			stage.Add(DemoCreature::Spider, { std::cos(angle) * distance, 0.35f, std::sin(angle) * distance }, stage.World.Materials.Colors[i % 5], -angle);
		}
	}

	int m_Count = 200;
	float m_Think = 0.0f, m_Bend = 0.0f;
};

// Up a wall, over the top, and down the other side
class ClimbShowcase final : public CreatureShowcase
{
public:
	void Build(CreatureStage& stage, DemoCamera& camera) override
	{
		PhysicsStage& world = stage.World;
		world.AddBox({ 9.0f, 4.0f, 4.0f }, { 0.0f, 2.0f, -3.0f }, world.Materials.Colors[4]);
		world.AddBox({ 3.0f, 1.5f, 4.0f }, { 3.0f, 4.75f, -3.0f }, world.Materials.Colors[2]);
		for (int i = 0; i < 5; ++i)
		{
			Pillar::Entity spider = stage.Add(DemoCreature::Spider, { -3.6f + i * 1.8f, 0.0f, 2.5f + (i % 2) * 1.6f }, world.Materials.Colors[i == 4 ? 0 : i]);
			spider.GetComponent<Pillar::CreatureComponent>().Climbs = true;
		}
		camera.Eye = { -8.5f, 5.0f, 8.0f };
		camera.Yaw = 0.68f;
		camera.Pitch = -0.17f;
	}

	void OnUpdate(CreatureStage& stage, float) override
	{
		for (Pillar::Entity spider : stage.All)
		{
			// Straight on, whatever that is at the moment. Far away from the block it turns round.
			const auto& transform = PhysicsStage::Transform(spider);
			auto& settings = spider.GetComponent<Pillar::CreatureComponent>();
			settings.Move = transform.Rotation * glm::vec3(0.0f, 0.0f, -m_Speed);
			settings.Turn = 0.0f;
			const glm::vec3 back = glm::vec3(0.0f, 0.0f, -3.0f) - transform.Position;
			const glm::vec3 looks = transform.Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
			if (transform.Position.y < 0.8f && glm::length(glm::vec2(back.x, back.z)) > 6.5f)
				settings.Turn = std::clamp(std::atan2(glm::cross(looks, back).y, glm::dot(looks, back)) * 3.0f, -1.5f, 1.5f);
		}
	}

	void OnPanel(CreatureStage&) override
	{
		ImGui::TextUnformatted("Their feet also look for hold in front of them and around\n"
			"the edge, and the body turns with what the feet stand on.\n"
			"One switch does this: Climbs.");
		ImGui::SliderFloat("Speed", &m_Speed, 0.0f, 2.5f, "%.1f m/s");
	}

private:
	float m_Speed = 1.2f;
};

// A hard hit knocks them over. They fall like rag dolls, and get up again.
class KnockShowcase final : public CreatureShowcase
{
public:
	void Build(CreatureStage& stage, DemoCamera& camera) override
	{
		for (int i = 0; i < 12; ++i)
		{
			const float angle = i * glm::two_pi<float>() / 12.0f;
			Pillar::Entity creature = stage.Add(static_cast<DemoCreature>(i % 4), { std::cos(angle) * 5.0f, 0.0f, std::sin(angle) * 5.0f }, stage.World.Materials.Colors[i % 5], -angle);
			auto& settings = creature.GetComponent<Pillar::CreatureComponent>();
			settings.LimpAt = 3.0f;
			settings.LimpTime = 2.0f;
		}
		camera.Eye = { 0.0f, 4.5f, 12.0f };
		camera.Pitch = -0.3f;
	}

	void OnUpdate(CreatureStage& stage, float time) override
	{
		m_Waiting -= time;
		if (m_Waiting < 0.0f && m_Shoots)
		{
			m_Waiting = 2.5f;
			const glm::vec3 from(0.0f, 0.8f, 0.0f), to = PhysicsStage::Transform(stage.All[m_Shots++ * 5 % stage.All.size()]).Position;
			stage.World.Shoot(from, glm::normalize(to - from) * 22.0f, 0.45f, 12.0f);
		}
		m_Down = 0;
		for (size_t i = 0; i < stage.All.size(); ++i)
		{
			const glm::vec3 place = PhysicsStage::Transform(stage.All[i]).Position;
			const float distance = std::max(glm::length(glm::vec2(place.x, place.z)), 0.1f);
			const glm::vec3 out(place.x / distance, 0.0f, place.z / distance);
			stage.Steer(stage.All[i], glm::vec3(out.z, 0.0f, -out.x) + out * std::clamp(5.0f - distance, -1.0f, 1.0f), 1.1f);
			m_Down += stage.Creatures.GetState(stage.All[i]).IsLimp;
		}
	}

	void OnPanel(CreatureStage& stage) override
	{
		ImGui::Text("Shoot them with the left mouse button, or press B for a blast.\n"
			"A hit of 3 m/s or more knocks one over. %d of %d are down.", m_Down, static_cast<int>(stage.All.size()));
		ImGui::Checkbox("Shoot by itself", &m_Shoots);
	}

private:
	float m_Waiting = 2.0f;
	uint32_t m_Shots = 0;
	int m_Down = 0;
	bool m_Shoots = true;
};

// The same feet in flat games: from the side, and from above
class FlatShowcase final : public CreatureShowcase
{
public:
	void Build(CreatureStage& stage, DemoCamera& camera) override
	{
		using namespace Pillar;
		PhysicsStage& world = stage.World;
		// From the side: hills of boxes. A flat creature also walks on 3D things, where they cross its plane.
		const float heights[] = { 0.4f, 0.55f, 0.75f, 0.95f, 0.85f, 0.6f, 0.4f, 0.4f, 0.65f, 0.9f, 0.7f, 0.4f };
		for (int i = 0; i < 12; ++i)
			world.AddBox({ 0.98f, heights[i], 1.0f }, { -12.0f + i, heights[i] * 0.5f, 0.0f }, world.Materials.Colors[i % 2 ? 2 : 4]);
		for (const float end : { -12.75f, -0.25f })
			world.AddBox({ 0.5f, 4.0f, 1.0f }, { end, 2.0f, 0.0f }, world.Materials.Metal);
		m_Strider = MakeFlat(stage, { -8.0f, 2.0f }, 2, false, world.Materials.Colors[0]);
		m_Beetle = MakeFlat(stage, { -5.0f, 1.8f }, 4, false, world.Materials.Colors[3]);

		// From above: the floor of the game stands upright in this scene.
		world.AddPicture(BuiltinAssets::Cube, world.Materials.Colors[4], { 6.0f, 5.0f, -0.6f }, { 11.0f, 8.6f, 0.2f });
		for (int i = 0; i < 9; ++i)
			m_Swarm.push_back(MakeFlat(stage, { 3.0f + i % 3 * 2.0f, 3.0f + i / 3 * 2.0f }, 6, true, world.Materials.Colors[i % 4]));
		m_Prey = world.AddPicture(BuiltinAssets::Sphere, world.Materials.Hits[1], { 6.0f, 5.0f, 0.2f }, glm::vec3(0.35f), false);
		camera.Eye = { -0.5f, 4.2f, 14.0f };
		camera.Pitch = -0.03f;
	}

	void OnUpdate(CreatureStage& stage, float time) override
	{
		m_Time += time;
		if (std::abs(stage.Way.x) > 0.0f)
			m_Side = stage.Way.x > 0.0f ? 1.0f : -1.0f;
		for (Pillar::Entity walker : { m_Strider, m_Beetle })
		{
			const float x = PhysicsStage::Transform(walker).Position.x;
			float& side = walker == m_Strider ? m_Side : m_OtherSide;
			side = x > -1.6f ? -1.0f : x < -11.4f ? 1.0f : side;
			walker.GetComponent<Pillar::CreatureComponent>().Move = { side * (walker == m_Strider ? 1.3f : 0.9f), 0.0f, 0.0f };
		}
		const glm::vec2 prey(6.0f + std::cos(m_Time * 0.5f) * 4.0f, 5.0f + std::sin(m_Time * 0.8f) * 3.0f);
		PhysicsStage::Transform(m_Prey).Position = { prey, 0.2f };
		for (Pillar::Entity beast : m_Swarm)
		{
			const auto& transform = PhysicsStage::Transform(beast);
			const glm::vec2 way = prey - glm::vec2(transform.Position);
			const float off = std::remainder(std::atan2(way.y, way.x) - transform.GetRotationZ(), glm::two_pi<float>());
			auto& settings = beast.GetComponent<Pillar::CreatureComponent>();
			const float distance = glm::length(way);
			settings.Move = glm::vec3(way / std::max(distance, 0.01f) * (distance > 0.9f ? 1.8f : 0.0f), 0.0f);
			settings.Turn = std::clamp(off * 4.0f, -4.0f, 4.0f);
		}
	}

	void OnPanel(CreatureStage&) override
	{
		ImGui::TextUnformatted("Left: seen from the side, on hills. Left and right arrow turn\n"
			"the red one round. Right: seen from above, as in Swarm Slayer.\n"
			"The physics here is flat. Only the picture has depth.");
	}

private:
	static Pillar::Entity MakeFlat(CreatureStage& stage, const glm::vec2& place, int legs, bool isFromAbove, Pillar::AssetID color)
	{
		using namespace Pillar;
		Scene& scene = stage.World.Scene;
		const AssetID dark = stage.World.Materials.Metal;
		const CreatureLook look{ color, dark, {} };
		Entity body = scene.CreateEntity("Flat creature");
		body.GetComponent<TransformComponent>().Position = glm::vec3(place, 0.0f);
		auto& settings = body.AddComponent<CreatureComponent>();
		settings.GroundMask = static_cast<uint16_t>(~CreatureStage::CreatureBit);
		settings.SeenFromAbove = isFromAbove;
		auto& collider = body.AddComponent<ColliderComponent>(isFromAbove ? ColliderComponent::Circle(0.35f) : ColliderComponent::Box({ legs > 2 ? 0.5f : 0.3f, 0.2f }));
		collider.CategoryBits = CreatureStage::CreatureBit;
		if (!isFromAbove)
			collider.MaskBits = static_cast<uint16_t>(~CreatureStage::CreatureBit); // They walk past each other.
		body.AddComponent<RigidbodyComponent>().GravityScale = isFromAbove ? 0.0f : 1.0f;
		if (isFromAbove)
		{
			Dress(body, BuiltinAssets::Sphere, color, { -0.12f, 0.0f, 0.0f }, { 0.75f, 0.55f, 0.4f });
			Dress(body, BuiltinAssets::Sphere, dark, { 0.32f, 0.0f, 0.0f }, { 0.32f, 0.34f, 0.3f });
			for (const float side : { -1.0f, 1.0f })
				for (int i = 0; i < legs / 2; ++i)
				{
					const float x = (i / (legs / 2 - 1.0f) - 0.5f) * 0.6f;
					AddCreatureLeg(body, { { x, side * 0.15f, 0.0f }, { x * 1.8f, side * 0.55f, 0.0f }, { x * 2.2f, side * 0.85f, 0.0f } }, 0.035f, look);
				}
			return body;
		}
		const bool isBeetle = legs > 2;
		Dress(body, BuiltinAssets::Sphere, color, { 0.0f, 0.08f, 0.0f }, { isBeetle ? 1.15f : 0.8f, 0.55f, 0.6f });
		Dress(body, BuiltinAssets::Sphere, dark, { isBeetle ? 0.5f : 0.3f, 0.2f, 0.16f }, glm::vec3(0.16f));
		for (int i = 0; i < legs; ++i)
		{
			// Every other leg is on the far side.
			const float x = isBeetle ? (i / 2 - 0.5f) * 0.7f : 0.0f, depth = i % 2 ? -0.22f : 0.22f;
			if (isBeetle)
				AddCreatureLeg(body, { { x, 0.0f, 0.0f }, { x * 1.8f, -0.25f, 0.0f }, { x * 1.9f, -0.65f, 0.0f } }, 0.045f, look, depth);
			else
				AddCreatureLeg(body, { { x, 0.0f, 0.0f }, { x - 0.2f, -0.55f, 0.0f }, { x + 0.02f, -1.1f, 0.0f } }, 0.05f, look, depth);
		}
		return body;
	}

	Pillar::Entity m_Strider, m_Beetle, m_Prey;
	std::vector<Pillar::Entity> m_Swarm;
	float m_Time = 0.0f, m_Side = 1.0f, m_OtherSide = -1.0f;
};

// Joints and what their motors can do
class MotorsShowcase final : public CreatureShowcase
{
public:
	void Build(CreatureStage& stage, DemoCamera& camera) override
	{
		using namespace Pillar;
		m_World = &stage.World;
		const auto& materials = m_World->Materials;
		const glm::vec3 side(1.0f, 0.0f, 0.0f), up(0.0f, 1.0f, 0.0f), front(0.0f, 0.0f, 1.0f);

		// A car: its wheels turn by motor, and it drives between two walls.
		m_Car = AddPart({}, { -5.0f, 0.55f, 6.0f }, Collider3DComponent::Box({ 1.0f, 0.18f, 0.5f }), materials.Colors[0], 60.0f);
		Dress(m_Car, BuiltinAssets::Cube, materials.Glass, { -0.1f, 0.35f, 0.0f }, { 0.9f, 0.4f, 0.8f });
		for (const float x : { -0.65f, 0.65f })
			for (const float z : { -0.62f, 0.62f })
			{
				Entity wheel = AddPart(m_Car, { -5.0f + x, 0.35f, 6.0f + z }, Collider3DComponent::Cylinder(0.32f, 0.2f), materials.Metal, 6.0f, glm::angleAxis(glm::half_pi<float>(), side));
				Dress(wheel, BuiltinAssets::Cube, materials.Colors[4], glm::vec3(0.0f), { 0.5f, 0.21f, 0.09f });
				wheel.GetComponent<Collider3DComponent>().Friction = 1.2f;
				auto& axle = wheel.AddComponent<JointComponent>(JointComponent::Hinge(up));
				axle.Motor = JointMotor::Runs;
				axle.Strength = 30.0f;
				m_Wheels.push_back(wheel);
			}
		for (const float x : { -9.0f, 9.0f })
			m_World->AddBox({ 0.3f, 1.0f, 2.0f }, { x, 0.5f, 6.0f }, materials.Colors[4]);

		// A door that shuts by itself. The car drives through it.
		for (const float z : { 4.75f, 7.25f })
			m_World->AddBox({ 0.25f, 2.4f, 0.25f }, { -1.5f, 1.2f, z }, materials.Colors[4]);
		m_Door = AddPart({}, { -1.5f, 1.15f, 6.0f }, Collider3DComponent::Box({ 0.05f, 1.05f, 1.08f }), materials.Colors[1], 12.0f);
		m_Door.AddComponent<JointComponent>(JointComponent::Hinge(up, { 0.0f, 0.0f, -1.1f }).Between(-1.9f, 1.9f)).Hold(60.0f, 0.6f);

		// A crane: it turns, its trolley slides, and the load hangs on a rope.
		Entity mast = AddPart({}, { -6.5f, 2.5f, -3.0f }, Collider3DComponent::Box({ 0.2f, 2.5f, 0.2f }), materials.Colors[1], 0.0f);
		mast.GetComponent<Rigidbody3DComponent>().Type = BodyType::Static;
		m_Arm = AddPart(mast, { -4.7f, 5.1f, -3.0f }, Collider3DComponent::Box({ 2.4f, 0.1f, 0.14f }), materials.Colors[1], 40.0f);
		m_Arm.AddComponent<JointComponent>(JointComponent::Hinge(up, { -1.8f, 0.0f, 0.0f })).Hold(3000.0f, 0.8f);
		m_Trolley = AddPart(m_Arm, { -4.0f, 4.88f, -3.0f }, Collider3DComponent::Box({ 0.22f, 0.08f, 0.22f }), materials.Metal, 10.0f);
		m_Trolley.AddComponent<JointComponent>(JointComponent::Slider(side).Between(-1.3f, 1.4f)).Hold(3000.0f, 0.8f);
		Entity load = AddPart(m_Trolley, { -4.0f, 1.6f, -3.0f }, Collider3DComponent::Box({ 0.45f, 0.45f, 0.45f }), materials.Colors[3], 80.0f);
		load.AddComponent<JointComponent>(JointComponent::Rope(2.8f, { 0.0f, 0.45f, 0.0f }));
		m_Load = load;
		m_Rope = m_World->AddPicture(BuiltinAssets::Cylinder, materials.Metal, glm::vec3(0.0f), glm::vec3(0.05f));

		// An arm with three joints that waves
		Entity stand = AddPart({}, { 1.2f, 0.15f, -3.0f }, Collider3DComponent::Cylinder(0.5f, 0.3f), materials.Metal, 0.0f);
		stand.GetComponent<Rigidbody3DComponent>().Type = BodyType::Static;
		Entity before = stand;
		float height = 0.3f;
		for (int i = 0; i < 3; ++i)
		{
			const float length = 1.1f - i * 0.2f;
			Entity part = AddPart(before, { 1.2f, height + length * 0.5f, -3.0f }, Collider3DComponent::Capsule(0.13f - i * 0.02f, length), materials.Colors[i], 8.0f - i * 2.0f);
			Dress(part, BuiltinAssets::Sphere, materials.Metal, { 0.0f, -length * 0.5f, 0.0f }, glm::vec3(0.32f - i * 0.04f));
			part.AddComponent<JointComponent>(JointComponent::Hinge(front, { 0.0f, -length * 0.5f, 0.0f }).Between(-1.6f, 1.6f)).Hold(900.0f, 4.0f);
			m_Waving.push_back(part);
			before = part;
			height += length;
		}

		MakeDoll({ 4.8f, 0.0f, -3.0f }, true);
		MakeDoll({ 7.5f, 0.0f, -3.0f }, false);
		camera.Eye = { 0.0f, 4.6f, 15.0f };
		camera.Pitch = -0.17f;
	}

	void OnUpdate(CreatureStage&, float time) override
	{
		using Pillar::JointComponent;
		m_Time += time;
		const float x = PhysicsStage::Transform(m_Car).Position.x;
		m_Drive = x > 7.0f ? -1.0f : x < -7.0f ? 1.0f : m_Drive;
		for (Pillar::Entity wheel : m_Wheels)
			wheel.GetComponent<JointComponent>().Target = -m_Drive * 9.0f;
		m_Arm.GetComponent<JointComponent>().Target = std::sin(m_Time * 0.5f) * 0.9f;
		m_Trolley.GetComponent<JointComponent>().Target = std::sin(m_Time * 0.8f) * 1.1f;
		for (size_t i = 0; i < m_Waving.size(); ++i)
			m_Waving[i].GetComponent<JointComponent>().Target = std::sin(m_Time * 1.7f - i * 0.9f) * 0.7f;

		const glm::vec3 from = m_World->Scene.GetWorldPosition(m_Trolley), to = m_World->Scene.GetWorldPosition(m_Load) + glm::vec3(0.0f, 0.45f, 0.0f);
		auto& rope = PhysicsStage::Transform(m_Rope);
		rope.Position = (from + to) * 0.5f;
		rope.Scale.y = glm::distance(from, to);
		const glm::vec3 down = (from - to) / std::max(rope.Scale.y, 0.01f), axis = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), down);
		rope.Rotation = glm::normalize(glm::quat(1.0f + down.y, axis));

		// Both dolls are thrown up now and then.
		m_NextThrow -= time;
		if (m_NextThrow < 0.0f)
		{
			m_NextThrow = 5.0f;
			for (Pillar::Entity chest : m_Chests)
				m_World->Physics.AddVelocity(chest, { 0.0f, 9.0f, 0.0f }, { 1.5f, 0.5f, 2.5f });
		}
	}

	void OnPanel(CreatureStage&) override
	{
		ImGui::TextUnformatted("Joints tie two things together. A motor in a joint holds a\n"
			"position, like a muscle, or keeps turning, like a wheel.\n"
			"The car pushes the door open, and the motor shuts it again.");
	}

	void OnLabels(CreatureStage& stage, const DemoCamera& camera) override
	{
		const auto write = [&](Pillar::Entity entity, float above, const char* text) { camera.Write(stage.World.Scene.GetWorldPosition(entity) + glm::vec3(0.0f, above, 0.0f), text); };
		write(m_Car, 1.0f, "wheels that run");
		write(m_Door, 1.5f, "a door that shuts by itself");
		write(m_Arm, 0.7f, "turns, slides, and a rope");
		write(m_Waving.back(), 0.8f, "three motors");
		write(m_Chests[0], 1.1f, "muscles hold it");
		write(m_Chests[1], 1.1f, "limp");
	}

private:
	// The object has no scale of its own, so that its children don't get it. The picture hangs below it.
	Pillar::Entity AddPart(Pillar::Entity parent, const glm::vec3& position, const Pillar::Collider3DComponent& collider, Pillar::AssetID material, float mass, const glm::quat& turn = { 1.0f, 0.0f, 0.0f, 0.0f })
	{
		using namespace Pillar;
		Entity part = m_World->Scene.CreateEntity("Part");
		auto& transform = PhysicsStage::Transform(part);
		transform.Position = position;
		transform.Rotation = turn;
		if (parent)
			m_World->Scene.SetParent(part, parent, true);
		part.AddComponent<Collider3DComponent>(collider);
		part.AddComponent<Rigidbody3DComponent>().Mass = mass;
		const float wide = collider.Radius * 2.0f;
		switch (collider.Type)
		{
		case Collider3DType::Box: Dress(part, BuiltinAssets::Cube, material, glm::vec3(0.0f), collider.HalfExtents * 2.0f); break;
		case Collider3DType::Sphere: Dress(part, BuiltinAssets::Sphere, material, glm::vec3(0.0f), glm::vec3(wide)); break;
		case Collider3DType::Capsule: Dress(part, BuiltinAssets::Capsule, material, glm::vec3(0.0f), { wide, collider.Height * 0.5f, wide }); break;
		default: Dress(part, BuiltinAssets::Cylinder, material, glm::vec3(0.0f), { wide, collider.Height, wide }); break;
		}
		return part;
	}

	// Its arms stick out, so that one can see whether it holds them there.
	void MakeDoll(const glm::vec3& feet, bool hasMuscles)
	{
		using namespace Pillar;
		const auto& materials = m_World->Materials;
		const AssetID skin = materials.Colors[1], shirt = materials.Colors[hasMuscles ? 2 : 0];
		const glm::vec3 up(0.0f, 1.0f, 0.0f), side(1.0f, 0.0f, 0.0f);
		const auto finish = [&](Entity part, JointComponent joint, float strength)
		{
			if (hasMuscles)
				joint.Hold(strength, 4.0f);
			else
				joint.Friction = strength * 0.01f;
			part.AddComponent<JointComponent>(joint);
		};
		Entity chest = AddPart({}, feet + glm::vec3(0.0f, 1.3f, 0.0f), Collider3DComponent::Box({ 0.2f, 0.28f, 0.12f }), shirt, 25.0f);
		m_Chests.push_back(chest);
		finish(AddPart(chest, feet + glm::vec3(0.0f, 1.75f, 0.0f), Collider3DComponent::Sphere(0.14f), skin, 5.0f), JointComponent::Ball(up, 0.6f, 0.6f, { 0.0f, -0.15f, 0.0f }), 80.0f);
		const glm::quat sideways = glm::angleAxis(glm::half_pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f));
		for (const float at : { -1.0f, 1.0f })
		{
			// Seen from a part that lies on its side, its length is still along Y.
			Entity arm = AddPart(chest, feet + glm::vec3(at * 0.38f, 1.5f, 0.0f), Collider3DComponent::Capsule(0.055f, 0.34f), shirt, 3.0f, sideways);
			finish(arm, JointComponent::Ball(up, 1.4f, 0.6f, { 0.0f, -at * 0.17f, 0.0f }), 120.0f);
			finish(AddPart(arm, feet + glm::vec3(at * 0.7f, 1.5f, 0.0f), Collider3DComponent::Capsule(0.045f, 0.32f), skin, 2.0f, sideways), JointComponent::Hinge(side, { 0.0f, -at * 0.16f, 0.0f }).Between(-2.2f, 2.2f), 70.0f);
			Entity thigh = AddPart(chest, feet + glm::vec3(at * 0.11f, 0.78f, 0.0f), Collider3DComponent::Capsule(0.08f, 0.46f), materials.Colors[3], 8.0f);
			finish(thigh, JointComponent::Ball(up, 1.2f, 0.4f, { 0.0f, 0.23f, 0.0f }), 250.0f);
			finish(AddPart(thigh, feet + glm::vec3(at * 0.11f, 0.3f, 0.0f), Collider3DComponent::Capsule(0.065f, 0.5f), materials.Colors[3], 5.0f), JointComponent::Hinge(side, { 0.0f, 0.25f, 0.0f }).Between(-2.2f, 0.05f), 200.0f);
		}
	}

	PhysicsStage* m_World = nullptr;
	Pillar::Entity m_Car, m_Door, m_Arm, m_Trolley, m_Load, m_Rope;
	std::vector<Pillar::Entity> m_Wheels, m_Waving, m_Chests;
	float m_Time = 0.0f, m_Drive = 1.0f, m_NextThrow = 4.0f;
};

// Three bodies, the same and asked for the same: springy feet, muscles alone, and muscles with a brain
class MusclesShowcase final : public CreatureShowcase
{
public:
	void Build(CreatureStage& stage, DemoCamera& camera) override
	{
		Fill(stage);
		camera.Eye = { -1.4f, 2.4f, 4.3f }; // To the left, because the panel is there.
		camera.Pitch = -0.33f;
	}

	void OnUpdate(CreatureStage& stage, float time) override
	{
		m_Time += time;
		m_Idle = glm::length(stage.Way) > 0.0f ? 0.0f : m_Idle + time;
		// Walks up and down, with a rest at each end.
		const float round = std::fmod(m_Time, 13.0f);
		const glm::vec3 own = round < 5.0f ? glm::vec3(0.0f, 0.0f, -1.0f) : round < 6.5f ? glm::vec3(0.0f) : round < 11.5f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f);
		for (size_t i = 0; i < stage.All.size(); ++i)
		{
			glm::vec3 way = m_Idle < 3.0f ? stage.Way : own;
			if (m_Idle >= 3.0f && glm::length(own) > 0.0f)
			{
				const glm::vec3& place = PhysicsStage::Transform(stage.All[i]).Position;
				way.x = std::clamp((GetLane(i) - place.x) * 0.6f, -0.5f, 0.5f); // Back to its own lane
				if (way.z > 0.0f)
					way.z = std::clamp(Start - place.z, 0.0f, 1.0f); // Not past the camera
			}
			stage.Steer(stage.All[i], way, m_Speed);
		}
	}

	void OnPanel(CreatureStage& stage) override
	{
		ImGui::TextUnformatted("Three times the same body. Springy feet are worked out, and\n"
			"never fall. The other two have real muscles and nothing else\n"
			"holds them up. The brain has practised to keep its balance.\n"
			"L tears off a leg of each. B pushes them. The arrows steer.");
		bool isNew = ImGui::RadioButton("Spiders", &m_Kind, static_cast<int>(DemoCreature::Spider));
		ImGui::SameLine();
		isNew |= ImGui::RadioButton("Dogs", &m_Kind, static_cast<int>(DemoCreature::Dog));
		if (isNew)
			Fill(stage);
		ImGui::SliderFloat("Speed", &m_Speed, 0.2f, 2.0f, "%.1f m/s");
		if (ImGui::Button("Tear off a leg (L)"))
			OnTear(stage);
		ImGui::SameLine();
		if (ImGui::Button("Whole again"))
			Fill(stage);
		if (!m_HasBrain)
			ImGui::TextUnformatted("The file with the brain is missing, so the third one has none.");
	}

	void OnLabels(CreatureStage& stage, const DemoCamera& camera) override
	{
		const char* names[] = { "springy feet", "muscles", "muscles and a trained brain" };
		for (size_t i = 0; i < stage.All.size() && i < 3; ++i)
			camera.Write(PhysicsStage::Transform(stage.All[i]).Position + glm::vec3(0.0f, 0.8f, 0.0f), i == 2 && !m_HasBrain ? "no brain found" : names[i]);
	}

	void OnTear(CreatureStage& stage) override
	{
		for (Pillar::Entity creature : stage.All)
		{
			const auto feet = FindFeet(creature);
			if (feet.size() > 3)
				stage.Tear(feet[(m_Torn * 2 + 1) % feet.size()]);
		}
		++m_Torn;
	}

private:
	static constexpr float Start = -1.5f; // So near to the camera that all three are in the picture
	static float GetLane(size_t i) { return (static_cast<float>(i) - 1.0f) * 2.6f; }

	void Fill(CreatureStage& stage)
	{
		while (!stage.All.empty())
			stage.Remove(stage.All.back());
		stage.ClearLegs();
		m_Torn = 0;
		m_Time = 0.0f;
		const auto brain = Pillar::Brain::Load(Pillar::AssetManager::GetAssetPath(m_Kind == static_cast<int>(DemoCreature::Dog) ? "brains/dog.brain" : "brains/spider.brain"));
		m_HasBrain = brain != nullptr;
		for (size_t i = 0; i < 3; ++i)
		{
			Pillar::Entity creature = stage.Add(static_cast<DemoCreature>(m_Kind), { GetLane(i), 0.0f, Start }, stage.World.Materials.Colors[i]);
			if (i > 0)
				creature.AddComponent<Pillar::MuscleComponent>().Mind = i == 2 ? brain : nullptr;
		}
	}

	float m_Time = 0.0f, m_Idle = 10.0f, m_Speed = 1.0f;
	int m_Kind = static_cast<int>(DemoCreature::Spider);
	uint32_t m_Torn = 0;
	bool m_HasBrain = false;
};
