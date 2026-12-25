#pragma once

#include "DemoCamera.h"
#include "PhysicsStage.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include "Pillar/ECS/Components/Motion/FeetComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Systems/MotionSystem.h"
#include "Pillar/ECS/Systems/PersonSystem.h"
#include "Pillar/Utils/AssetManager.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>
#include <vector>

// A world with people in it. They are the model in Sandbox/assets/models/Person.
class PeopleStage
{
public:
	PhysicsStage World;
	Pillar::MotionSystem Motions;
	Pillar::PersonSystem Persons{ &World.Physics };
	std::vector<Pillar::Entity> People;
	glm::vec3 Way{ 0.0f }; // What the player asks for with the arrow keys, as seen by the camera

	explicit PeopleStage(const PhysicsDemoMaterials& materials)
		: World(materials, -9.81f)
	{
		Motions.OnAttach(&World.Scene);
		Persons.OnAttach(&World.Scene);
		const auto load = [](const char* name) { return Pillar::AssetRegistry::Get().FindByPath(std::string("models/Person/") + name + ".motion"); };
		Idle = load("Idle"), Walk = load("Walk"), Run = load("Run"), Jump = load("Jump"), Wave = load("Wave");
		Crouch = load("Crouch"), CrouchWalk = load("CrouchWalk");
		GetUpFromBack = load("GetUpFromBack"), GetUpFromFront = load("GetUpFromFront");
		// The same shirt in other colours. People with the same one are drawn together.
		const auto shirt = Pillar::AssetRegistry::Get().GetMaterial(Pillar::AssetRegistry::Get().FindByPath("models/Person/Shirt.material.json"));
		Pillar::MaterialData data = shirt ? shirt->GetData() : Pillar::MaterialData();
		for (const glm::vec3& color : { glm::vec3(0.86f, 0.36f, 0.27f), glm::vec3(0.95f, 0.72f, 0.30f), glm::vec3(0.15f, 0.58f, 0.62f), glm::vec3(0.88f, 0.86f, 0.80f),
			glm::vec3(0.42f, 0.33f, 0.62f), glm::vec3(0.36f, 0.62f, 0.33f) })
		{
			data.BaseColor = glm::vec4(color, 1.0f);
			m_Shirts.push_back(Pillar::AssetRegistry::Get().Add(Pillar::Material::Create(data)));
		}
	}
	~PeopleStage()
	{
		Persons.OnDetach();
		Motions.OnDetach();
	}

	Pillar::AssetID Idle, Walk, Run, Jump, Wave, Crouch, CrouchWalk, GetUpFromBack, GetUpFromFront;

	// Stands there and breathes until its AnimatorComponent is told something else.
	Pillar::Entity Add(const glm::vec3& place, float yaw = 0.0f)
	{
		using namespace Pillar;
		Entity person;
		if (People.empty())
		{
			person = PrefabSerializer(&World.Scene).DeserializeFromFile(AssetManager::GetAssetPath("models/Person/Person.prefab.json"));
			if (!person)
				return {};
			person.AddComponent<FeetComponent>();
		}
		else
			person = World.Scene.DuplicateEntity(People.front()); // Much faster than reading the file again
		auto& transform = PhysicsStage::Transform(person);
		transform.Position = place;
		transform.Rotation = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
		auto& renderer = Find(person, "PersonMesh").GetComponent<MeshRendererComponent>();
		for (AssetID& material : renderer.MaterialIDs)
			if (material == AssetRegistry::Get().FindByPath("models/Person/Shirt.material.json") || std::count(m_Shirts.begin(), m_Shirts.end(), material))
				material = m_Shirts[People.size() % m_Shirts.size()];
		People.push_back(person);
		return person;
	}

	Pillar::Entity Find(Pillar::Entity person, const std::string& name)
	{
		for (Pillar::Entity entity : World.Scene.GetEntityAndDescendants(person))
			if (entity.GetComponent<Pillar::TagComponent>().Tag == name)
				return entity;
		return person;
	}

	// How high the ground is below a point, looking from a little above it. Moving stands on what was there.
	float FindGround(const glm::vec3& place) const
	{
		const Pillar::RaycastHit hit = World.Physics.Raycast(place + glm::vec3(0.0f, 0.6f, 0.0f), place - glm::vec3(0.0f, 1.5f, 0.0f));
		return hit ? hit.Point.y : place.y;
	}

	// Lines from bone to bone, over the picture
	void DrawBones(const DemoCamera& camera)
	{
		const Pillar::SceneView view = camera.GetView();
		const ImGuiViewport* window = ImGui::GetMainViewport();
		ImDrawList* list = ImGui::GetBackgroundDrawList();
		const auto toScreen = [&](const glm::vec3& place, ImVec2& at) {
			const glm::vec4 clip = view.Projection * view.View * glm::vec4(place, 1.0f);
			if (clip.w < 0.1f)
				return false;
			at = { window->Pos.x + (clip.x / clip.w * 0.5f + 0.5f) * window->Size.x, window->Pos.y + (0.5f - clip.y / clip.w * 0.5f) * window->Size.y };
			return true;
		};
		for (Pillar::Entity person : People)
			for (const entt::entity handle : Pillar::MotionSystem::GetBones(World.Scene, person))
			{
				const Pillar::Entity bone(handle, &World.Scene), parent = World.Scene.GetParent(bone);
				ImVec2 from, to;
				if (!toScreen(World.Scene.GetWorldPosition(bone), to))
					continue;
				list->AddCircleFilled(to, 3.0f, IM_COL32(255, 235, 120, 255));
				if (Pillar::MotionSystem::GetWantedPose(World.Scene, parent) && toScreen(World.Scene.GetWorldPosition(parent), from))
					list->AddLine(from, to, IM_COL32(255, 200, 60, 230), 2.0f);
			}
	}

private:
	std::vector<Pillar::AssetID> m_Shirts;
};

// One scene of the people demo
class PeopleShowcase
{
public:
	virtual ~PeopleShowcase() = default;

	virtual void Build(PeopleStage& stage, DemoCamera& camera) = 0;
	virtual void OnUpdate(PeopleStage&, float /*time*/) {} // After the physics and before the motions
	virtual void OnPanel(PeopleStage&) {}
	virtual void OnLabels(PeopleStage&, const DemoCamera&) {}
	virtual Pillar::Entity GetHero() { return {}; } // The camera goes along with this one.
};

// Someone who walks a round over stairs, a slope and stones. Only level steps were ever animated.
class WalkShowcase final : public PeopleShowcase
{
public:
	void Build(PeopleStage& stage, DemoCamera& camera) override
	{
		using namespace Pillar;
		PhysicsStage& world = stage.World;
		const auto& materials = world.Materials;
		// Up the stairs, over a landing, and down a slope
		constexpr float rise = 0.17f, tread = 0.32f;
		for (int i = 0; i < 6; ++i)
			world.AddBox({ 3.0f, rise * (i + 1), tread }, { 0.0f, rise * (i + 1) * 0.5f, -2.0f - i * tread }, materials.Colors[4]);
		const float top = rise * 6.0f, edge = -2.0f - 5.5f * tread, slope = std::atan(top / 5.0f);
		world.AddBox({ 3.0f, top, 2.0f }, { 0.0f, top * 0.5f, edge - 1.0f }, materials.Colors[4]);
		Entity ramp = world.AddBox({ 3.0f, 0.2f, 5.0f / std::cos(slope) }, glm::vec3(0.0f, top * 0.5f - 0.1f / std::cos(slope), edge - 4.5f), materials.Colors[4]);
		PhysicsStage::Transform(ramp).Rotation = glm::angleAxis(-slope, glm::vec3(1.0f, 0.0f, 0.0f));
		// Stones on the way back
		for (int i = 0; i < 90; ++i)
		{
			const glm::vec3 size(world.Random(0.25f, 0.7f), world.Random(0.05f, 0.2f), world.Random(0.25f, 0.7f));
			Entity stone = world.AddBox(size, { 6.0f + world.Random(-1.1f, 1.1f), size.y * 0.3f, world.Random(-10.0f, -0.5f) }, i % 3 ? materials.Colors[4] : materials.Asleep);
			PhysicsStage::Transform(stone).Rotation = glm::quat(glm::vec3(world.Random(-0.15f, 0.15f), world.Random(0.0f, 3.0f), world.Random(-0.15f, 0.15f)));
		}
		m_Hero = stage.Add({ 0.0f, 0.0f, 2.0f });
		camera.Eye = { 4.2f, 1.9f, 3.6f };
		camera.Yaw = -1.2f;
		camera.Pitch = -0.15f;
		Hold(stage);
	}

	void OnUpdate(PeopleStage& stage, float time) override
	{
		if (!m_Hero)
			return;
		using Pillar::Input;
		auto& animator = m_Hero.GetComponent<Pillar::AnimatorComponent>();
		auto& feet = m_Hero.GetComponent<Pillar::FeetComponent>();
		auto& transform = PhysicsStage::Transform(m_Hero);
		if (!ImGui::GetIO().WantTextInput)
		{
			if (Input::IsKeyJustPressed(PIL_KEY_SPACE))
				Jump(stage);
			if (Input::IsKeyJustPressed(PIL_KEY_V))
				m_Waves = !m_Waves;
			if (Input::IsKeyJustPressed(PIL_KEY_G))
				LieDown(stage);
			if (Input::IsKeyJustPressed(PIL_KEY_H))
			{
				m_Holds = !m_Holds;
				Hold(stage);
			}
		}

		// Where to: what the player wants, or round the course
		const bool lies = animator.MotionID == stage.GetUpFromBack || animator.MotionID == stage.GetUpFromFront;
		static const glm::vec3 course[] = { { 0, 0, -0.5f }, { 0, 0, -6 }, { 0, 0, -10.5f }, { 2.5f, 0, -12.5f }, { 5.2f, 0, -12 }, { 6, 0, -9.5f }, { 6, 0, -5 }, { 6, 0, 0 }, { 4.5f, 0, 2.2f }, { 1.5f, 0, 2 } };
		glm::vec3 way = stage.Way;
		if (glm::dot(way, way) < 0.01f && m_GoesRound)
		{
			way = course[m_Next] - transform.Position;
			way.y = 0.0f;
			if (glm::length(way) < 1.0f)
				m_Next = (m_Next + 1) % std::size(course);
		}
		const float length = glm::length(way);
		float speed = lies || length < 1e-3f ? 0.0f : m_Speed;
		if (length > 1e-3f && !lies)
		{
			const glm::vec3 looks = transform.Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
			const float off = std::atan2(glm::cross(looks, way).y, glm::dot(looks, way));
			transform.Rotation = glm::normalize(glm::angleAxis(std::clamp(off * 4.0f, -3.5f, 3.5f) * time, glm::vec3(0.0f, 1.0f, 0.0f)) * transform.Rotation);
			speed *= std::max(std::cos(off), 0.2f);
		}
		m_Now += (speed - m_Now) * std::min(time * 5.0f, 1.0f);
		transform.Position += transform.Rotation * glm::vec3(0.0f, 0.0f, -1.0f) * m_Now * time;
		animator.MoveSpeed = m_Now;

		// The object goes along with the ground below its middle. The feet find theirs by themselves.
		const float ground = stage.FindGround(transform.Position);
		if (m_InAir)
		{
			m_Fall -= 9.81f * time;
			transform.Position.y += m_Fall * time;
			if (m_Fall < 0.0f && transform.Position.y <= ground)
			{
				m_InAir = false;
				animator.Stop();
			}
		}
		else
			transform.Position.y += (ground - transform.Position.y) * std::min(time * 9.0f, 1.0f);
		const float share = m_Feet && !m_InAir && !lies ? 1.0f : 0.0f;
		feet.Share += std::clamp(share - feet.Share, -time * 8.0f, time * 8.0f);

		if (m_Waves != m_IsWaving)
			(m_IsWaving = m_Waves) ? animator.PlayOn("Shoulder.R", stage.Wave) : animator.StopOn("Shoulder.R");
	}

	void OnPanel(PeopleStage& stage) override
	{
		if (!m_Hero)
		{
			ImGui::TextUnformatted("The model in Sandbox/assets/models/Person can't be read.");
			return;
		}
		ImGui::SetNextItemWidth(240.0f);
		ImGui::SliderFloat("Speed", &m_Speed, 0.0f, 4.0f, "%.1f m/s");
		ImGui::Checkbox("Walks the round. Arrow keys: steer", &m_GoesRound);
		ImGui::Checkbox("Feet find the ground", &m_Feet);
		ImGui::Checkbox("Wave (V)", &m_Waves);
		ImGui::SameLine();
		if (ImGui::Checkbox("Lantern (H)", &m_Holds))
			Hold(stage);
		if (ImGui::Button("Jump (Space)"))
			Jump(stage);
		ImGui::SameLine();
		if (ImGui::Button("Lie down and get up (G)"))
			LieDown(stage);
	}

	Pillar::Entity GetHero() override { return m_Hero; }

private:
	void Jump(PeopleStage& stage)
	{
		if (m_InAir)
			return;
		m_InAir = true;
		m_Fall = 3.2f;
		auto& animator = m_Hero.GetComponent<Pillar::AnimatorComponent>();
		animator.FadeTime = 0.2f;
		animator.Play(stage.Jump);
	}

	void LieDown(PeopleStage& stage)
	{
		auto& animator = m_Hero.GetComponent<Pillar::AnimatorComponent>();
		animator.FadeTime = 0.45f;
		animator.Play((m_OnBack = !m_OnBack) ? stage.GetUpFromBack : stage.GetUpFromFront, false); // Then it goes back to walking by itself.
	}

	// Bones are ordinary objects, so whatever hangs from a hand goes along with it.
	void Hold(PeopleStage& stage)
	{
		using namespace Pillar;
		if (m_Lantern)
			stage.World.Scene.DestroyEntity(m_Lantern);
		m_Lantern = {};
		if (!m_Holds || !m_Hero)
			return;
		m_Lantern = stage.World.Scene.CreateEntity("Lantern");
		m_Lantern.SetParent(stage.Find(m_Hero, "Hand.L"), false);
		PhysicsStage::Transform(m_Lantern).Position = { 0.0f, 0.12f, 0.0f }; // In a hand, Y points along the fingers.
		const auto add = [&](AssetID mesh, AssetID material, float along, const glm::vec3& size) {
			Entity part = stage.World.AddPicture(mesh, material, { 0.0f, along, 0.0f }, size, false);
			part.SetParent(m_Lantern, false);
			return part;
		};
		const auto& materials = stage.World.Materials;
		add(BuiltinAssets::Cylinder, materials.Metal, 0.05f, { 0.012f, 0.10f, 0.012f });
		add(BuiltinAssets::Cylinder, materials.Metal, 0.11f, { 0.11f, 0.025f, 0.11f });
		add(BuiltinAssets::Cylinder, materials.Hits[0], 0.18f, { 0.075f, 0.12f, 0.075f });
		add(BuiltinAssets::Cylinder, materials.Metal, 0.25f, { 0.11f, 0.025f, 0.11f });
		Entity light = stage.World.Scene.CreateEntity("Light");
		light.SetParent(m_Lantern, false);
		PhysicsStage::Transform(light).Position = { 0.0f, 0.18f, 0.0f };
		auto& lamp = light.AddComponent<LampComponent>();
		lamp.Intensity = 0.6f;
		lamp.Range = 3.0f;
	}

	Pillar::Entity m_Hero, m_Lantern;
	size_t m_Next = 0;
	float m_Speed = 1.4f, m_Now = 0.0f, m_Fall = 0.0f;
	bool m_GoesRound = true, m_Feet = true, m_Waves = false, m_IsWaving = false, m_Holds = true, m_InAir = false, m_OnBack = false;
};

// Each motion of the model on its own
class MotionsShowcase final : public PeopleShowcase
{
public:
	void Build(PeopleStage& stage, DemoCamera& camera) override
	{
		const std::pair<const char*, Pillar::AssetID> motions[] = { { "Idle", stage.Idle }, { "Walk", stage.Walk }, { "Run", stage.Run }, { "Jump", stage.Jump },
			{ "Wave", stage.Wave }, { "Crouch", stage.Crouch }, { "CrouchWalk", stage.CrouchWalk }, { "GetUpFromBack", stage.GetUpFromBack }, { "GetUpFromFront", stage.GetUpFromFront } };
		for (size_t i = 0; i < std::size(motions); ++i)
		{
			Pillar::Entity person = stage.Add({ (i - 4.0f) * 1.3f, i == 3 ? 0.25f : 0.0f, 0.0f }, glm::radians(150.0f));
			if (!person)
				return;
			person.GetComponent<Pillar::FeetComponent>().Share = 0.0f;
			auto& animator = person.GetComponent<Pillar::AnimatorComponent>();
			animator.StaysAtEnd = true;
			animator.FadeTime = 0.4f;
			animator.Play(motions[i].second, i < 7);
			m_All.push_back({ person, motions[i].first, 0.0f });
		}
		camera.Eye = { 0.0f, 1.9f, 6.9f };
		camera.Pitch = -0.17f;
	}

	void OnUpdate(PeopleStage& stage, float time) override
	{
		for (One& one : m_All)
			if (Pillar::MotionSystem::HasEnded(stage.World.Scene, one.Person) && (one.Waited += time) > 1.2f)
			{
				one.Waited = 0.0f;
				auto& animator = one.Person.GetComponent<Pillar::AnimatorComponent>();
				animator.Play(animator.MotionID, false);
			}
	}

	void OnLabels(PeopleStage& stage, const DemoCamera& camera) override
	{
		for (const One& one : m_All)
			camera.Write(stage.World.Scene.GetWorldPosition(one.Person) + glm::vec3(0.0f, -0.12f, 0.25f), one.Name);
	}

	void OnPanel(PeopleStage&) override
	{
		ImGui::TextUnformatted("All motions of Sandbox/assets/models/Person. Nobody recorded them: formulas\nsay where the feet and hands go, see Art/Person.");
	}

private:
	struct One
	{
		Pillar::Entity Person;
		const char* Name;
		float Waited;
	};
	std::vector<One> m_All;
};

// Many people on a round square. Each has bones of its own, and feet that find the low steps.
class PlazaShowcase final : public PeopleShowcase
{
public:
	void Build(PeopleStage& stage, DemoCamera& camera) override
	{
		for (int i = 0; i < 5; ++i)
		{
			const float angle = glm::two_pi<float>() * i / 5;
			Pillar::Entity step = stage.World.AddBox({ 26.0f, 0.3f, 2.4f }, glm::vec3(std::cos(angle), 0.0f, -std::sin(angle)) * 17.5f, stage.World.Materials.Colors[4]);
			PhysicsStage::Transform(step).Rotation = glm::angleAxis(angle, glm::vec3(0.0f, 1.0f, 0.0f));
		}
		camera.Eye = { 0.0f, 7.0f, 27.0f };
		camera.Pitch = -0.28f;
		SetCount(stage, m_Count);
	}

	void OnUpdate(PeopleStage& stage, float time) override
	{
		if (m_Wanted != m_Count)
			SetCount(stage, m_Wanted);
		for (Walker& walker : m_Walkers)
		{
			auto& animator = walker.Person.GetComponent<Pillar::AnimatorComponent>();
			auto& transform = PhysicsStage::Transform(walker.Person);
			walker.Angle += walker.Speed * time / walker.Radius;
			animator.MoveSpeed = std::abs(walker.Speed);
			const float height = stage.FindGround(transform.Position);
			transform.Position = { std::cos(walker.Angle) * walker.Radius, transform.Position.y + (height - transform.Position.y) * std::min(time * 9.0f, 1.0f), -std::sin(walker.Angle) * walker.Radius };
			transform.Rotation = glm::angleAxis(walker.Angle + (walker.Speed < 0.0f ? glm::pi<float>() : 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
		}
	}

	void OnPanel(PeopleStage& stage) override
	{
		ImGui::SetNextItemWidth(240.0f);
		ImGui::SliderInt("People", &m_Wanted, 50, 2000);
		if (ImGui::Checkbox("Feet find the ground", &m_Feet))
			for (Pillar::Entity person : stage.People)
				person.GetComponent<Pillar::FeetComponent>().Share = m_Feet ? 1.0f : 0.0f;
	}

private:
	struct Walker
	{
		Pillar::Entity Person;
		float Radius, Angle, Speed;
	};

	// Everybody on one ring is equally fast, so nobody runs into anybody.
	void SetCount(PeopleStage& stage, int count)
	{
		for (Pillar::Entity person : stage.People)
			stage.World.Scene.DestroyEntity(person);
		stage.People.clear();
		m_Walkers.clear();
		m_Count = m_Wanted = count;
		for (int ring = 0; count > 0; ++ring)
		{
			const float radius = 4.0f + 1.25f * ring;
			const int places = std::min(static_cast<int>(glm::two_pi<float>() * radius / 1.7f), count);
			const float speed = (ring % 2 ? -1.0f : 1.0f) * (ring % 5 == 4 ? stage.World.Random(2.6f, 3.4f) : stage.World.Random(0.8f, 1.7f));
			for (int i = 0; i < places; ++i, --count)
			{
				Pillar::Entity person = stage.Add({ 0.0f, 0.0f, 0.0f });
				if (!person)
					return;
				PhysicsStage::Transform(person).SetScale(stage.World.Random(0.92f, 1.06f));
				auto& animator = person.GetComponent<Pillar::AnimatorComponent>();
				animator.StartsAt = stage.World.Random(0.0f, 1.0f);
				animator.MoveSpeed = std::abs(speed);
				animator.Layers.clear();
				if (stage.World.Random(0.0f, 1.0f) < 0.06f)
					animator.PlayOn("Shoulder.R", stage.Wave);
				person.GetComponent<Pillar::FeetComponent>().Share = m_Feet ? 1.0f : 0.0f;
				m_Walkers.push_back({ person, radius, glm::two_pi<float>() * i / places + stage.World.Random(-0.2f, 0.2f) / radius, speed });
			}
		}
	}

	std::vector<Walker> m_Walkers;
	int m_Count = 1000, m_Wanted = 1000;
	bool m_Feet = true;
};
