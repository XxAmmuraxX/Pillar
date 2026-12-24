#pragma once

#include "Pillar.h"
#include "Pillar/ECS/Systems/Physics3DSystem.h"
#include "Pillar/Renderer/Projection.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <memory>
#include <random>
#include <vector>

// A place to play with the 3D physics: walls and towers to knock over, dominoes, and a rain of shapes.
// Everything in it is made of ordinary components. Only the shots use the physics system directly.
class Physics3DDemoLayer : public Pillar::Layer
{
public:
	Physics3DDemoLayer() : Layer("Physics3DDemoLayer") {}

	void OnAttach() override
	{
		CreateMaterials();
		Build(Setup::Wall);
	}

	void OnDetach() override
	{
		SetLooking(false);
		m_Scene.reset();
	}

	void OnUpdate(float dt) override
	{
		dt = std::min(dt, 0.1f);
		if (!ImGui::GetIO().WantTextInput)
			HandleKeys(dt);

		// Slow motion only makes less time pass. The physics still takes steps of the same length and
		// what is drawn lies between them, so it looks just as smooth.
		const float time = m_IsPaused ? 0.0f : m_IsSlow ? dt * 0.1f : dt;
		MoveMachines(time);
		m_Physics->OnUpdate(time);
		CleanUp();
		if (m_ShowSleep || m_ShowedSleep)
			ColorSleepers();

		const uint32_t width = Pillar::Renderer::GetFrameWidth(), height = Pillar::Renderer::GetFrameHeight();
		if (width == 0 || height == 0)
			return;
		const Pillar::SceneView view{ glm::lookAt(m_Eye, m_Eye + GetForward(), glm::vec3(0.0f, 1.0f, 0.0f)),
			Pillar::PerspectiveProjection(glm::radians(60.0f), static_cast<float>(width) / height, 0.05f) };
		Pillar::RenderPassInfo pass;
		pass.Name = "Physics demo";
		pass.ClearColor = pass.ClearDepth = true;
		pass.ClearColorValue = { 0.55f, 0.68f, 0.82f, 1.0f };
		Pillar::SceneRenderer::Render(*m_Scene, view, pass);
	}

	void OnImGuiRender() override
	{
		const ImVec2 middle = ImGui::GetMainViewport()->GetCenter();
		ImGui::GetBackgroundDrawList()->AddCircle(middle, 5.0f, IM_COL32(20, 20, 20, 160), 0, 2.0f);
		if (!m_ShowPanel)
			return;
		ImGui::SetNextWindowPos({ 12.0f, 12.0f }, ImGuiCond_FirstUseEver);
		if (ImGui::Begin("3D physics", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			const char* names[] = { "1 Wall", "2 Pyramid", "3 Dominoes", "4 Rain", "5 Machines" };
			for (int i = 0; i < static_cast<int>(Setup::Count); ++i)
			{
				if (i > 0)
					ImGui::SameLine();
				if (ImGui::RadioButton(names[i], m_Setup == static_cast<Setup>(i)))
					Build(static_cast<Setup>(i));
			}
			const Pillar::Physics3DStats& stats = m_Physics->GetStats();
			m_Milliseconds = glm::mix(m_Milliseconds, stats.TotalMilliseconds, 0.05f);
			ImGui::Text("%u objects, %u awake, %.2f ms per frame", stats.Bodies, stats.AwakeBodies, m_Milliseconds);
			ImGui::Separator();
			ImGui::Checkbox("Slow motion (T)", &m_IsSlow);
			ImGui::SameLine();
			ImGui::Checkbox("Pause (P)", &m_IsPaused);
			ImGui::SameLine();
			ImGui::Checkbox("Grey when asleep (G)", &m_ShowSleep);
			if (ImGui::SliderFloat("Gravity", &m_Gravity, -20.0f, 5.0f, "%.1f"))
				m_Physics->SetGravity({ 0.0f, m_Gravity, 0.0f });
			ImGui::SliderFloat("Shot speed", &m_ShotSpeed, 5.0f, 150.0f, "%.0f m/s");
			ImGui::SliderFloat("Shot weight", &m_ShotMass, 1.0f, 5000.0f, "%.0f kg", ImGuiSliderFlags_Logarithmic);
			ImGui::Separator();
			ImGui::TextUnformatted("Left mouse button: shoot.  Space: 100 more shapes.  R: again\n"
				"Hold the right mouse button to look around, W A S D Q E to fly, Shift is faster\n"
				"F1: hide this.  Esc: close");
		}
		ImGui::End();
	}

private:
	enum class Setup { Wall, Pyramid, Dominoes, Rain, Machines, Count };

	void CreateMaterials()
	{
		auto& assets = Pillar::AssetRegistry::Get();
		const auto add = [&](const glm::vec3& color, float roughness = 0.7f)
		{
			Pillar::MaterialData data;
			data.BaseColor = glm::vec4(color, 1.0f);
			data.Roughness = roughness;
			return assets.Add(Pillar::Material::Create(data));
		};
		m_Colors = { add({ 0.86f, 0.36f, 0.27f }), add({ 0.95f, 0.69f, 0.28f }), add({ 0.36f, 0.62f, 0.53f }), add({ 0.27f, 0.45f, 0.70f }), add({ 0.80f, 0.77f, 0.70f }) };
		m_Asleep = add({ 0.35f, 0.36f, 0.38f });
		m_Metal = add({ 0.12f, 0.13f, 0.15f }, 0.3f);

		// Squares of one metre, so that sizes and speeds can be seen.
		auto squares = Pillar::Texture2D::Create(2, 2);
		const uint32_t light = 0xFFD8D8D8, dark = 0xFFB4B4B4, pixels[] = { light, dark, dark, light };
		squares->SetData(pixels, sizeof(pixels));
		Pillar::MaterialData floor;
		floor.BaseColorTexture = assets.Add(squares);
		floor.TexCoordScale = glm::vec2(FloorSize * 0.5f);
		floor.Roughness = 0.9f;
		m_FloorMaterial = assets.Add(Pillar::Material::Create(floor));
	}

	// ---- Things ----

	Pillar::Entity Add(Pillar::AssetID mesh, Pillar::AssetID material, const Pillar::Collider3DComponent& collider, const glm::vec3& position, const glm::vec3& scale = glm::vec3(1.0f))
	{
		Pillar::Entity entity = m_Scene->CreateEntity("Thing");
		auto& transform = entity.GetComponent<Pillar::TransformComponent>();
		transform.Position = position;
		transform.Scale = scale;
		entity.AddComponent<Pillar::MeshRendererComponent>(mesh, material);
		entity.AddComponent<Pillar::Collider3DComponent>(collider);
		return entity;
	}

	Pillar::Entity AddBox(const glm::vec3& size, const glm::vec3& position, Pillar::AssetID material)
	{
		return Add(Pillar::BuiltinAssets::Cube, material, {}, position, size);
	}

	// With a Rigidbody3DComponent it falls. Without one it is scenery.
	Pillar::Entity Loosen(Pillar::Entity entity)
	{
		entity.AddComponent<Pillar::Rigidbody3DComponent>();
		m_Things.push_back({ entity, entity.GetComponent<Pillar::MeshRendererComponent>().MaterialIDs[0] });
		return entity;
	}

	Pillar::AssetID PickColor() { return m_Colors[m_Random() % m_Colors.size()]; }
	float Random(float from, float to) { return std::uniform_real_distribution<float>(from, to)(m_Random); }

	void DropShapes(int count, float radius, float height)
	{
		using Pillar::Collider3DComponent;
		for (int i = 0; i < count; ++i)
		{
			const glm::vec3 position(Random(-radius, radius), height + i * 0.05f, Random(-radius, radius));
			Pillar::Entity entity;
			switch (m_Random() % 4)
			{
			case 0: entity = AddBox({ Random(0.4f, 1.0f), Random(0.4f, 1.0f), Random(0.4f, 1.0f) }, position, PickColor()); break;
			case 1: entity = Add(Pillar::BuiltinAssets::Sphere, PickColor(), Collider3DComponent::Sphere(0.5f), position, glm::vec3(Random(0.4f, 1.0f))); break;
			case 2: entity = Add(Pillar::BuiltinAssets::Capsule, PickColor(), Collider3DComponent::Capsule(0.5f, 2.0f), position, glm::vec3(Random(0.3f, 0.6f))); break;
			default: entity = Add(Pillar::BuiltinAssets::Cylinder, PickColor(), Collider3DComponent::Cylinder(0.5f, 1.0f), position, glm::vec3(Random(0.4f, 1.0f))); break;
			}
			entity.GetComponent<Pillar::TransformComponent>().Rotation = glm::normalize(glm::quat(Random(-1, 1), Random(-1, 1), Random(-1, 1), Random(0.1f, 1)));
			Loosen(entity);
		}
	}

	void Shoot()
	{
		Pillar::Entity ball = Loosen(Add(Pillar::BuiltinAssets::Sphere, m_Metal, Pillar::Collider3DComponent::Sphere(0.5f), m_Eye + GetForward() * 1.0f, glm::vec3(0.6f)));
		auto& body = ball.GetComponent<Pillar::Rigidbody3DComponent>();
		body.Mass = m_ShotMass;
		body.IsBullet = true;
		m_Physics->SetLinearVelocity(ball, GetForward() * m_ShotSpeed);
		m_Shots.push_back(ball);
	}

	// ---- Scenes ----

	void Build(Setup setup)
	{
		m_Setup = setup;
		m_Things.clear();
		m_Shots.clear();
		m_Random.seed(7);
		m_Lift = m_Spinner = {};
		m_MachineTime = 0.0f;
		m_Scene = std::make_unique<Pillar::Scene>("Physics");
		m_Physics = std::make_unique<Pillar::Physics3DSystem>(glm::vec3(0.0f, m_Gravity, 0.0f));
		m_Physics->OnAttach(m_Scene.get());

		Pillar::Entity floor = m_Scene->CreateEntity("Floor");
		floor.GetComponent<Pillar::TransformComponent>().Scale = { FloorSize, 1.0f, FloorSize };
		floor.AddComponent<Pillar::MeshRendererComponent>(Pillar::BuiltinAssets::Plane, m_FloorMaterial);
		floor.AddComponent<Pillar::Collider3DComponent>(Pillar::Collider3DComponent::Around(Pillar::Collider3DType::Box, { -0.5f, 0.0f, -0.5f }, { 0.5f, 0.0f, 0.5f }));
		Pillar::Entity sun = m_Scene->CreateEntity("Sun");
		sun.GetComponent<Pillar::TransformComponent>().Rotation = glm::quat(glm::radians(glm::vec3(-48.0f, -35.0f, 0.0f)));
		sun.AddComponent<Pillar::DirectionalLightComponent>().ShadowDistance = 90.0f;

		m_Eye = { 0.0f, 4.0f, 18.0f };
		m_Yaw = 0.0f;
		m_Pitch = -0.08f;
		switch (setup)
		{
		case Setup::Wall:
			for (int row = 0; row < 12; ++row)
			{
				// Every other row starts and ends with half a brick.
				const bool isShifted = row % 2 == 1;
				for (int i = 0; i < 20 + isShifted; ++i)
				{
					const bool isHalf = isShifted && (i == 0 || i == 20);
					const float x = !isShifted ? i - 9.5f : i == 0 ? -9.75f : i == 20 ? 9.75f : i - 10.0f;
					Loosen(AddBox({ isHalf ? 0.49f : 0.99f, 0.5f, 0.5f }, { x, 0.25f + row * 0.5f, 0.0f }, m_Colors[(row + i / 3) % 2]));
				}
			}
			break;
		case Setup::Pyramid:
			for (int level = 0; level < 12; ++level)
				for (int i = 0; i < (12 - level) * (12 - level); ++i)
					Loosen(AddBox(glm::vec3(0.98f), { i % (12 - level) - (11 - level) * 0.5f, 0.49f + level * 0.98f, i / (12 - level) - (11 - level) * 0.5f }, m_Colors[level % m_Colors.size()]));
			m_Eye = { 0.0f, 7.0f, 25.0f };
			break;
		case Setup::Dominoes:
			BuildDominoes();
			break;
		case Setup::Rain:
			for (const float side : { -1.0f, 1.0f })
			{
				AddBox({ 0.5f, 3.0f, 17.0f }, { side * 8.0f, 1.5f, 0.0f }, m_Asleep);
				AddBox({ 17.0f, 3.0f, 0.5f }, { 0.0f, 1.5f, side * 8.0f }, m_Asleep);
			}
			DropShapes(1000, 6.0f, 4.0f);
			m_Eye = { 0.0f, 13.0f, 21.0f };
			m_Pitch = -0.5f;
			break;
		default:
			BuildMachines();
			break;
		}
	}

	// A snail shell of dominoes. The outermost one starts out leaning on the next.
	void BuildDominoes()
	{
		float angle = 0.0f;
		for (int i = 0; i < 420; ++i)
		{
			const float radius = 11.0f - angle * 0.42f;
			const glm::vec3 place(std::cos(angle) * radius, 0.5f, std::sin(angle) * radius);
			Pillar::Entity domino = Loosen(AddBox({ 0.12f, 1.0f, 0.5f }, place, m_Colors[(i / 12) % m_Colors.size()]));
			auto& transform = domino.GetComponent<Pillar::TransformComponent>();
			transform.Rotation = glm::angleAxis(-angle - glm::half_pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));
			if (i == 0)
			{
				transform.Rotation = transform.Rotation * glm::angleAxis(-0.35f, glm::vec3(0.0f, 0.0f, 1.0f));
				transform.Position.y += 0.02f;
			}
			angle += 0.45f / radius;
		}
		m_Eye = { 0.0f, 13.0f, 17.0f };
		m_Pitch = -0.68f;
	}

	void BuildMachines()
	{
		using Pillar::Collider3DComponent;
		// How much things bounce, from nothing to nearly everything
		for (int i = 0; i < 5; ++i)
		{
			Pillar::Entity ball = Add(Pillar::BuiltinAssets::Sphere, m_Colors[i], Collider3DComponent::Sphere(0.5f), { -11.0f + i * 1.3f, 6.0f, 0.0f });
			ball.GetComponent<Collider3DComponent>().Restitution = i * 0.23f;
			Loosen(ball);
		}
		// How well things grip, on a slope of 20 degrees
		Pillar::Entity slope = AddBox({ 8.0f, 0.3f, 7.0f }, { 0.0f, 1.8f, 0.0f }, m_Metal);
		slope.GetComponent<Pillar::TransformComponent>().Rotation = glm::angleAxis(glm::radians(20.0f), glm::vec3(1.0f, 0.0f, 0.0f));
		for (int i = 0; i < 5; ++i)
		{
			Pillar::Entity box = AddBox(glm::vec3(0.9f), { -3.0f + i * 1.5f, 3.65f, -2.7f }, m_Colors[i]);
			box.GetComponent<Pillar::TransformComponent>().Rotation = slope.GetComponent<Pillar::TransformComponent>().Rotation;
			box.GetComponent<Collider3DComponent>().Friction = i * 0.25f;
			Loosen(box);
		}
		// Kinematic objects: a lift that is moved by its transform, and a bar that was given a speed
		m_Lift = AddBox({ 3.0f, 0.3f, 3.0f }, { 7.0f, 0.2f, 0.0f }, m_Metal);
		m_Lift.AddComponent<Pillar::Rigidbody3DComponent>(Pillar::BodyType3D::Kinematic);
		for (int i = 0; i < 4; ++i)
			Loosen(AddBox(glm::vec3(0.8f), { 6.5f + i % 2, 0.8f + (i / 2) * 0.85f, 0.0f }, m_Colors[i]));
		m_Spinner = AddBox({ 6.0f, 0.4f, 0.4f }, { 13.0f, 0.5f, 0.0f }, m_Metal);
		m_Spinner.AddComponent<Pillar::Rigidbody3DComponent>(Pillar::BodyType3D::Kinematic);
		m_Physics->SetAngularVelocity(m_Spinner, { 0.0f, 2.0f, 0.0f });
		for (int i = 0; i < 12; ++i)
			Loosen(Add(Pillar::BuiltinAssets::Capsule, m_Colors[i % 5], Collider3DComponent::Capsule(0.5f, 2.0f), { 11.0f + (i % 4) * 1.3f, 3.0f + i * 0.5f, (i / 4) - 1.0f }, glm::vec3(0.5f)));
		m_Eye = { 1.0f, 5.0f, 17.0f };
		m_Pitch = -0.2f;
	}

	void MoveMachines(float time)
	{
		m_MachineTime += time;
		if (m_Lift)
			m_Lift.GetComponent<Pillar::TransformComponent>().Position.y = 2.2f - 2.0f * std::cos(m_MachineTime * 0.8f);
	}

	void CleanUp()
	{
		while (m_Shots.size() > 60)
		{
			Remove(m_Shots.front());
			m_Shots.pop_front();
		}
		for (size_t i = m_Things.size(); i-- > 0;)
		{
			if (m_Things[i].Object.GetComponent<Pillar::TransformComponent>().Position.y < -40.0f)
			{
				m_Shots.erase(std::remove(m_Shots.begin(), m_Shots.end(), m_Things[i].Object), m_Shots.end());
				Remove(m_Things[i].Object);
			}
		}
	}

	void Remove(Pillar::Entity entity)
	{
		m_Things.erase(std::find_if(m_Things.begin(), m_Things.end(), [&](const Thing& thing) { return thing.Object == entity; }));
		m_Scene->DestroyEntity(entity);
	}

	// Shows how much of the scene costs nothing at the moment.
	void ColorSleepers()
	{
		for (Thing& thing : m_Things)
			thing.Object.GetComponent<Pillar::MeshRendererComponent>().MaterialIDs[0] = m_ShowSleep && !m_Physics->IsAwake(thing.Object) ? m_Asleep : thing.Color;
		m_ShowedSleep = m_ShowSleep;
	}

	// ---- The player ----

	glm::vec3 GetForward() const { return { std::sin(m_Yaw) * std::cos(m_Pitch), std::sin(m_Pitch), -std::cos(m_Yaw) * std::cos(m_Pitch) }; }

	void SetLooking(bool looking)
	{
		if (looking != m_IsLooking)
			Pillar::Input::SetCursorMode(looking ? Pillar::CursorMode::Locked : Pillar::CursorMode::Normal);
		m_IsLooking = looking;
	}

	void HandleKeys(float dt)
	{
		using Pillar::Input;
		if (Input::IsKeyJustPressed(PIL_KEY_ESCAPE))
			Pillar::Application::Get().Close();
		for (int i = 0; i < static_cast<int>(Setup::Count); ++i)
			if (Input::IsKeyJustPressed(PIL_KEY_1 + i))
				Build(static_cast<Setup>(i));
		if (Input::IsKeyJustPressed(PIL_KEY_R))
			Build(m_Setup);
		if (Input::IsKeyJustPressed(PIL_KEY_SPACE))
			DropShapes(100, 5.0f, 12.0f);
		if (Input::IsKeyJustPressed(PIL_KEY_T))
			m_IsSlow = !m_IsSlow;
		if (Input::IsKeyJustPressed(PIL_KEY_P))
			m_IsPaused = !m_IsPaused;
		if (Input::IsKeyJustPressed(PIL_KEY_G))
			m_ShowSleep = !m_ShowSleep;
		if (Input::IsKeyJustPressed(PIL_KEY_F1))
			m_ShowPanel = !m_ShowPanel;

		const bool isOverPanel = ImGui::GetIO().WantCaptureMouse && !m_IsLooking;
		SetLooking(Input::IsMouseButtonDown(PIL_MOUSE_BUTTON_RIGHT) && !isOverPanel);
		if (m_IsLooking)
		{
			const auto [x, y] = Input::GetMouseDelta();
			m_Yaw += x * 0.0025f;
			m_Pitch = std::clamp(m_Pitch - y * 0.0025f, -1.5f, 1.5f);
		}
		if (Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_LEFT) && !isOverPanel)
			Shoot();

		const auto key = [](int positive, int negative) { return float(Input::IsKeyDown(positive)) - float(Input::IsKeyDown(negative)); };
		const float speed = Input::IsKeyDown(PIL_KEY_LEFT_SHIFT) ? 25.0f : 8.0f;
		const glm::vec3 right(std::cos(m_Yaw), 0.0f, std::sin(m_Yaw));
		m_Eye += (GetForward() * key(PIL_KEY_W, PIL_KEY_S) + right * key(PIL_KEY_D, PIL_KEY_A) + glm::vec3(0.0f, key(PIL_KEY_E, PIL_KEY_Q), 0.0f)) * speed * dt;
		m_Eye.y = std::max(m_Eye.y, 0.3f);
	}

	static constexpr float FloorSize = 120.0f;

	struct Thing
	{
		Pillar::Entity Object;
		Pillar::AssetID Color;
	};

	std::unique_ptr<Pillar::Physics3DSystem> m_Physics;
	std::unique_ptr<Pillar::Scene> m_Scene; // Goes first, and tells the physics.
	std::vector<Thing> m_Things;
	std::deque<Pillar::Entity> m_Shots;
	Pillar::Entity m_Lift, m_Spinner;
	std::array<Pillar::AssetID, 5> m_Colors;
	Pillar::AssetID m_Asleep, m_Metal, m_FloorMaterial;
	std::mt19937 m_Random{ 7 };

	Setup m_Setup = Setup::Wall;
	glm::vec3 m_Eye{ 0.0f };
	float m_Yaw = 0.0f, m_Pitch = 0.0f;
	float m_Gravity = -9.81f, m_ShotSpeed = 40.0f, m_ShotMass = 300.0f;
	float m_MachineTime = 0.0f, m_Milliseconds = 0.0f;
	bool m_IsLooking = false, m_IsSlow = false, m_IsPaused = false;
	bool m_ShowSleep = false, m_ShowedSleep = false, m_ShowPanel = true;
};
