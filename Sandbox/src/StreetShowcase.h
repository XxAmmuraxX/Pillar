#pragma once

#include "CreatureShowcases.h"
#include "MatriarchStreet.h"
#include "ScreenEffects.h"
#include "Pillar/ECS/Physics/SolidShapes.h"

#include <chrono>
#include <map>
#include <utility>

// A spider walks through the street of the Matriarch, over the car and up the houses, and crates fall on
// the roofs. The models came from Blender without any physics: MakeSolid picks a shape for each part.
class StreetShowcase final : public CreatureShowcase
{
public:
	void Build(CreatureStage& stage, DemoCamera& camera) override
	{
		using namespace Pillar;
		PhysicsStage& world = stage.World;
		m_IsReady = m_Street.Load(world.Scene);
		if (!m_IsReady)
			return;

		// The street has a sun and a road of its own. The floor of the demo stays below it, unseen.
		world.Scene.DestroyEntity(world.Sun);
		world.Floor.RemoveComponent<MeshRendererComponent>();
		PhysicsStage::Transform(world.Floor).Scale = { 400.0f, 1.0f, 400.0f };

		const auto start = std::chrono::steady_clock::now();
		m_Solid = m_Street.MakeSolid();
		m_Milliseconds = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();

		m_Hero = stage.Add(DemoCreature::Spider, { 1.5f, 0.0f, 9.0f }, world.Materials.Colors[1]);
		m_Hero.GetComponent<CreatureComponent>().Climbs = true;
		m_Route = { { 1.5f, 0.0f, 0.0f }, { 1.0f, 0.0f, -4.5f }, { -7.0f, 0.0f, -4.5f }, { -7.0f, 0.0f, -1.0f }, { -17.0f, 0.0f, -1.0f }, { -7.0f, 0.0f, -1.0f }, { -8.0f, 0.0f, -12.0f }, { 0.0f, 0.0f, -14.0f }, { 3.0f, 0.0f, -4.0f }, { 1.5f, 0.0f, 9.0f } };

		m_Effects.Init();
		m_Effects.Backdrop->SetEnabled(true);
		camera.Eye = { 4.5f, 2.6f, 13.5f };
		camera.Yaw = -0.42f;
		camera.Pitch = -0.22f;
	}

	void OnUpdate(CreatureStage& stage, float time) override
	{
		if (!m_IsReady)
			return;
		m_Idle = glm::length(stage.Way) > 0.0f ? 0.0f : m_Idle + time;
		if (m_Idle < 3.0f)
			stage.SteerAlongGround(m_Hero, stage.Way, m_Speed);
		else
		{
			const glm::vec3 way = m_Route[m_Next] - PhysicsStage::Transform(m_Hero).Position;
			// The point behind the house wall can't be reached: it climbs up to the roof, and turns back.
			m_Trying += time;
			if (glm::length(glm::vec2(way.x, way.z)) < 0.8f || m_Trying > 10.0f)
			{
				m_Next = (m_Next + 1) % m_Route.size();
				m_Trying = 0.0f;
			}
			stage.SteerAlongGround(m_Hero, way, m_Speed);
		}

		m_Waiting -= time;
		if (!m_Rains || m_Waiting > 0.0f)
			return;
		m_Waiting = 0.35f;
		PhysicsStage& world = stage.World;
		// Over the roofs on both sides, and now and then over the car
		const int turn = m_Drops++ % 5;
		const glm::vec3 place = turn == 4 ? glm::vec3(world.Random(-4.5f, -1.5f), 7.0f, world.Random(-6.5f, -2.5f))
			: glm::vec3((turn % 2 ? 1.0f : -1.0f) * world.Random(9.0f, 15.0f), 16.0f, world.Random(-32.0f, 4.0f));
		m_Crates.push_back(world.AddShape(place));
		m_Crates.back().GetComponent<Pillar::Collider3DComponent>().Density = 100.0f; // Like boxes full of paper, so that the spider can push them
		if (m_Crates.size() > 150)
		{
			// Shapes that fell out of the world are gone already.
			if (world.Scene.GetRegistry().valid(m_Crates.front()))
				world.Remove(m_Crates.front());
			m_Crates.erase(m_Crates.begin());
		}
	}

	bool OnRender(CreatureStage& stage, const Pillar::SceneView& view) override
	{
		if (!m_IsReady)
			return false;
		m_Effects.Backdrop->SetView(view, true);
		m_Effects.Render(stage.World.Scene, view, glm::vec4(0.0f));
		return true;
	}

	void OnPanel(CreatureStage& stage) override
	{
		if (!m_IsReady)
		{
			ImGui::TextUnformatted("The models of the Matriarch are missing. See the log.");
			return;
		}
		ImGui::Text("Nobody gave this street any physics. Pillar looked at each part\n"
			"and picked a shape for it: %d parts in %.0f ms.", static_cast<int>(m_Solid), m_Milliseconds);
		ImGui::SliderFloat("Speed", &m_Speed, 0.2f, 2.5f, "%.1f m/s");
		ImGui::Checkbox("Crates fall on the roofs", &m_Rains);
		ImGui::Checkbox("Show what the physics sees", &m_ShowsShapes);
		ImGui::Text("%d crates and balls. Awake, with the creature: %d", static_cast<int>(stage.World.Things.size()), static_cast<int>(stage.World.Physics.GetStats().AwakeBodies));
	}

	void OnLabels(CreatureStage& stage, const DemoCamera& camera) override
	{
		if (!m_IsReady || !m_ShowsShapes)
			return;
		using namespace Pillar;
		size_t drawn = 0;
		for (auto [handle, collider] : stage.World.Scene.GetRegistry().view<Collider3DComponent>().each())
		{
			const Entity part(handle, &stage.World.Scene);
			const AssetID mesh = FindColliderMesh(part);
			if (!mesh)
				continue;
			const auto type = IsColliderExact(part) ? Collider3DType::Mesh : Collider3DType::Hull;
			auto [edges, isNew] = m_Edges.try_emplace({ mesh.GetValue(), type });
			if (isNew)
				if (const auto data = AssetRegistry::Get().GetMeshData(mesh))
					edges->second = GetColliderEdges(*data, type);
			const glm::mat4 world = stage.World.Scene.ComputeWorldTransform(handle);
			for (size_t i = 0; i + 1 < edges->second.size() && drawn < 25000; i += 2)
			{
				const glm::vec3 from = world * glm::vec4(edges->second[i], 1.0f), to = world * glm::vec4(edges->second[i + 1], 1.0f);
				const glm::vec3 away = (from + to) * 0.5f - camera.Eye, along = to - from;
				const float distance = glm::dot(away, away);
				if (distance < 45.0f * 45.0f && glm::dot(along, along) > distance * 0.00025f) // Nothing far away, and nothing tiny
					drawn += camera.DrawLine(from, to, collider.Type == Collider3DType::Mesh ? IM_COL32(90, 220, 255, 150) : IM_COL32(255, 190, 70, 200));
			}
		}
	}

	void OnTear(CreatureStage& stage) override
	{
		const auto feet = m_IsReady ? FindFeet(m_Hero) : std::vector<Pillar::Entity>();
		if (feet.size() > 2)
			stage.Tear(feet[feet.size() / 2]);
	}

	Pillar::Entity GetHero() override { return m_Hero; }

private:
	MatriarchStreet m_Street;
	ScreenEffects m_Effects;
	Pillar::Entity m_Hero;
	std::vector<Pillar::Entity> m_Crates;
	std::vector<glm::vec3> m_Route;
	std::map<std::pair<uint64_t, Pillar::Collider3DType>, std::vector<glm::vec3>> m_Edges;
	size_t m_Next = 0, m_Solid = 0;
	int m_Drops = 0;
	float m_Milliseconds = 0.0f, m_Idle = 10.0f, m_Trying = 0.0f, m_Speed = 1.3f, m_Waiting = 1.0f;
	bool m_IsReady = false, m_Rains = true, m_ShowsShapes = false;
};
