#pragma once

#include "PhysicsShowcases.h"
#include "Pillar/Renderer/Projection.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

// A place to play with the 3D physics: walls and towers to knock over, dominoes, a rain of shapes, and
// a scene for each special ability (see PhysicsShowcases.h).
class Physics3DDemoLayer : public Pillar::Layer
{
public:
	Physics3DDemoLayer() : Layer("Physics3DDemoLayer") {}

	void OnAttach() override
	{
		m_Materials.Create();
		Build(Setup::Wall);
	}

	void OnDetach() override
	{
		SetLooking(false);
		m_Showcase.reset();
		m_Stage.reset();
	}

	void OnUpdate(float dt) override
	{
		dt = std::min(dt, 0.1f);
		if (!ImGui::GetIO().WantTextInput)
			HandleKeys(dt);

		// Slow motion only makes less time pass. The physics still takes steps of the same length and
		// what is drawn lies between them, so it looks just as smooth.
		const float time = m_IsPaused ? 0.0f : m_IsSlow ? dt * 0.1f : dt;
		ApplySettings();
		MoveMachines(time);
		if (m_Showcase)
			m_Showcase->OnUpdate(*m_Stage, time);
		m_Stage->OnUpdate(time);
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
		Pillar::SceneRenderer::Render(m_Stage->Scene, view, pass);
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
			const char* names[] = { "1 Wall", "2 Pyramid", "3 Dominoes", "4 Rain", "5 Machines", "6 Thin walls", "7 Touches", "8 Lines", "9 Small steps", "0 Alongside" };
			for (int i = 0; i < static_cast<int>(Setup::Count); ++i)
			{
				if (i % 5 > 0)
					ImGui::SameLine(i % 5 * 112.0f);
				if (ImGui::RadioButton(names[i], m_Setup == static_cast<Setup>(i)))
					Build(static_cast<Setup>(i));
			}
			if (m_Showcase)
			{
				ImGui::Separator();
				m_Showcase->OnPanel(*m_Stage);
			}
			ImGui::Separator();
			const Pillar::PhysicsStats& stats = m_Stage->Physics.GetStats();
			m_Milliseconds = glm::mix(m_Milliseconds, stats.TotalMilliseconds, 0.05f);
			ImGui::Text("%u objects, %u awake. Holds a picture up for %.2f ms.", stats.Bodies, stats.AwakeBodies, m_Milliseconds);
			ImGui::Checkbox("Physics while the picture is drawn (K)", &m_RunsAlongside);
			ImGui::SliderInt("Small steps", &m_SmallSteps, 0, 10, m_SmallSteps ? "%d" : "off");
			ImGui::Separator();
			ImGui::Checkbox("Slow motion (T)", &m_IsSlow);
			ImGui::SameLine();
			ImGui::Checkbox("Pause (P)", &m_IsPaused);
			ImGui::SameLine();
			ImGui::Checkbox("Grey when asleep (G)", &m_ShowSleep);
			if (ImGui::TreeNode("More"))
			{
				if (ImGui::SliderFloat("Gravity", &m_Gravity, -20.0f, 5.0f, "%.1f"))
					ForBoth([&](PhysicsStage& stage) { stage.Physics.SetGravity({ 0.0f, m_Gravity, 0.0f }); });
				ImGui::SliderFloat("Shot speed", &m_ShotSpeed, 5.0f, 150.0f, "%.0f m/s");
				ImGui::SliderFloat("Shot weight", &m_ShotMass, 1.0f, 5000.0f, "%.0f kg", ImGuiSliderFlags_Logarithmic);
				ImGui::TreePop();
			}
			ImGui::Separator();
			ImGui::TextUnformatted("Left mouse button: shoot.  B: blast.  Space: 100 shapes\n"
				"Right mouse button: look around.  W A S D Q E: fly\n"
				"R: again.  F1: hide this.  Esc: close");
		}
		ImGui::End();
	}

private:
	enum class Setup { Wall, Pyramid, Dominoes, Rain, Machines, ThinWalls, Touches, Lines, SmallSteps, Alongside, Count };

	// Some scenes have a second world for comparing. What the player does, happens in both.
	template <typename Do>
	void ForBoth(Do&& action)
	{
		action(*m_Stage);
		if (PhysicsStage* other = m_Showcase ? m_Showcase->GetOther() : nullptr)
			action(*other);
	}

	void ApplySettings()
	{
		ForBoth([&](PhysicsStage& stage)
		{
			stage.Physics.SetRunsAlongside(m_RunsAlongside);
			stage.Physics.SetSmallSteps(m_SmallSteps);
		});
		if (PhysicsStage* other = m_Showcase ? m_Showcase->GetOther() : nullptr)
		{
			m_Stage->Physics.SetSmallSteps(0);
			other->Physics.SetSmallSteps(m_SmallSteps ? m_SmallSteps : SmallStepsShowcase::Best);
		}
	}

	// Where the player looks at, in the first of the two worlds
	glm::vec3 GetShift() const
	{
		const float offset = m_Showcase ? m_Showcase->GetOtherOffset() : 0.0f;
		const glm::vec3 forward = GetForward();
		const float x = forward.z < -0.1f ? m_Eye.x - forward.x * m_Eye.z / forward.z : m_Eye.x;
		return { x > 0.0f ? -offset : 0.0f, 0.0f, 0.0f };
	}

	void Shoot()
	{
		ForBoth([&](PhysicsStage& stage) { stage.Shoot(m_Eye + GetForward() + GetShift(), GetForward() * m_ShotSpeed, 0.6f, m_ShotMass); });
	}

	void Blast()
	{
		const glm::vec3 from = m_Eye + GetShift();
		if (const Pillar::RaycastHit hit = m_Stage->Physics.Raycast(from, from + GetForward() * 200.0f))
			ForBoth([&](PhysicsStage& stage) { stage.Blast(hit.Point, 4.0f, 14.0f); });
	}

	// ---- Scenes ----

	void Build(Setup setup)
	{
		m_Setup = setup;
		m_Lift = m_Spinner = {};
		m_MachineTime = 0.0f;
		m_Showcase.reset();
		m_Stage = std::make_unique<PhysicsStage>(m_Materials, m_Gravity);
		PhysicsStage& stage = *m_Stage;
		const auto& colors = m_Materials.Colors;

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
					stage.Loosen(stage.AddBox({ isHalf ? 0.49f : 0.99f, 0.5f, 0.5f }, { x, 0.25f + row * 0.5f, 0.0f }, colors[(row + i / 3) % 2]));
				}
			}
			break;
		case Setup::Pyramid:
			for (int level = 0; level < 12; ++level)
				for (int i = 0; i < (12 - level) * (12 - level); ++i)
					stage.Loosen(stage.AddBox(glm::vec3(0.98f), { i % (12 - level) - (11 - level) * 0.5f, 0.49f + level * 0.98f, i / (12 - level) - (11 - level) * 0.5f }, colors[level % colors.size()]));
			m_Eye = { 0.0f, 7.0f, 25.0f };
			break;
		case Setup::Dominoes:
			BuildDominoes();
			break;
		case Setup::Rain:
			for (const float side : { -1.0f, 1.0f })
			{
				stage.AddBox({ 0.5f, 3.0f, 17.0f }, { side * 8.0f, 1.5f, 0.0f }, m_Materials.Asleep);
				stage.AddBox({ 17.0f, 3.0f, 0.5f }, { 0.0f, 1.5f, side * 8.0f }, m_Materials.Asleep);
			}
			stage.DropShapes(1000, 6.0f, 4.0f);
			m_Eye = { 0.0f, 13.0f, 21.0f };
			m_Pitch = -0.5f;
			break;
		case Setup::Machines:
			BuildMachines();
			break;
		case Setup::ThinWalls: m_Showcase = std::make_unique<ThinWallsShowcase>(); break;
		case Setup::Touches: m_Showcase = std::make_unique<TouchesShowcase>(); break;
		case Setup::Lines: m_Showcase = std::make_unique<LinesShowcase>(); break;
		case Setup::SmallSteps: m_Showcase = std::make_unique<SmallStepsShowcase>(); break;
		default: m_Showcase = std::make_unique<AlongsideShowcase>(); break;
		}
		if (m_Showcase)
			m_Showcase->Build(stage, m_Eye, m_Pitch);
	}

	// A snail shell of dominoes. The outermost one starts out leaning on the next.
	void BuildDominoes()
	{
		PhysicsStage& stage = *m_Stage;
		const auto& colors = m_Materials.Colors;
		float angle = 0.0f;
		for (int i = 0; i < 420; ++i)
		{
			const float radius = 11.0f - angle * 0.42f;
			const glm::vec3 place(std::cos(angle) * radius, 0.5f, std::sin(angle) * radius);
			Pillar::Entity domino = stage.Loosen(stage.AddBox({ 0.12f, 1.0f, 0.5f }, place, colors[(i / 12) % colors.size()]));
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
		PhysicsStage& stage = *m_Stage;
		const auto& colors = m_Materials.Colors;
		// How much things bounce, from nothing to nearly everything
		for (int i = 0; i < 5; ++i)
		{
			Pillar::Entity ball = stage.Add(Pillar::BuiltinAssets::Sphere, colors[i], Collider3DComponent::Sphere(0.5f), { -11.0f + i * 1.3f, 6.0f, 0.0f });
			ball.GetComponent<Collider3DComponent>().Restitution = i * 0.23f;
			stage.Loosen(ball);
		}
		// How well things grip, on a slope of 20 degrees
		Pillar::Entity slope = stage.AddBox({ 8.0f, 0.3f, 7.0f }, { 0.0f, 1.8f, 0.0f }, m_Materials.Metal);
		slope.GetComponent<Pillar::TransformComponent>().Rotation = glm::angleAxis(glm::radians(20.0f), glm::vec3(1.0f, 0.0f, 0.0f));
		for (int i = 0; i < 5; ++i)
		{
			Pillar::Entity box = stage.AddBox(glm::vec3(0.9f), { -3.0f + i * 1.5f, 3.65f, -2.7f }, colors[i]);
			box.GetComponent<Pillar::TransformComponent>().Rotation = slope.GetComponent<Pillar::TransformComponent>().Rotation;
			box.GetComponent<Collider3DComponent>().Friction = i * 0.25f;
			stage.Loosen(box);
		}
		// Kinematic objects: a lift that is moved by its transform, and a bar that was given a speed
		m_Lift = stage.AddBox({ 3.0f, 0.3f, 3.0f }, { 7.0f, 0.2f, 0.0f }, m_Materials.Metal);
		m_Lift.AddComponent<Pillar::Rigidbody3DComponent>(Pillar::BodyType::Kinematic);
		for (int i = 0; i < 4; ++i)
			stage.Loosen(stage.AddBox(glm::vec3(0.8f), { 6.5f + i % 2, 0.8f + (i / 2) * 0.85f, 0.0f }, colors[i]));
		m_Spinner = stage.AddBox({ 6.0f, 0.4f, 0.4f }, { 13.0f, 0.5f, 0.0f }, m_Materials.Metal);
		m_Spinner.AddComponent<Pillar::Rigidbody3DComponent>(Pillar::BodyType::Kinematic);
		stage.Physics.SetAngularVelocity(m_Spinner, { 0.0f, 2.0f, 0.0f });
		for (int i = 0; i < 12; ++i)
			stage.Loosen(stage.Add(Pillar::BuiltinAssets::Capsule, colors[i % 5], Collider3DComponent::Capsule(0.5f, 2.0f), { 11.0f + (i % 4) * 1.3f, 3.0f + i * 0.5f, (i / 4) - 1.0f }, glm::vec3(0.5f)));
		m_Eye = { 1.0f, 5.0f, 17.0f };
		m_Pitch = -0.2f;
	}

	void MoveMachines(float time)
	{
		m_MachineTime += time;
		if (m_Lift)
			m_Lift.GetComponent<Pillar::TransformComponent>().Position.y = 2.2f - 2.0f * std::cos(m_MachineTime * 0.8f);
	}

	// Shows how much of the scene costs nothing at the moment.
	void ColorSleepers()
	{
		ForBoth([&](PhysicsStage& stage)
		{
			for (const PhysicsStage::Thing& thing : stage.Things)
				PhysicsStage::Paint(thing.Object, m_ShowSleep && !stage.Physics.IsAwake(thing.Object) ? m_Materials.Asleep : thing.Color);
		});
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
			if (Input::IsKeyJustPressed(i < 9 ? PIL_KEY_1 + i : PIL_KEY_0))
				Build(static_cast<Setup>(i));
		if (Input::IsKeyJustPressed(PIL_KEY_R))
			Build(m_Setup);
		if (Input::IsKeyJustPressed(PIL_KEY_SPACE))
			ForBoth([](PhysicsStage& stage) { stage.DropShapes(100, 5.0f, 12.0f); });
		if (Input::IsKeyJustPressed(PIL_KEY_B))
			Blast();
		if (Input::IsKeyJustPressed(PIL_KEY_K))
			m_RunsAlongside = !m_RunsAlongside;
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

	PhysicsDemoMaterials m_Materials;
	std::unique_ptr<PhysicsStage> m_Stage;
	std::unique_ptr<PhysicsShowcase> m_Showcase;
	Pillar::Entity m_Lift, m_Spinner;

	Setup m_Setup = Setup::Wall;
	glm::vec3 m_Eye{ 0.0f };
	float m_Yaw = 0.0f, m_Pitch = 0.0f;
	float m_Gravity = -9.81f, m_ShotSpeed = 40.0f, m_ShotMass = 300.0f;
	float m_MachineTime = 0.0f, m_Milliseconds = 0.0f;
	bool m_IsLooking = false, m_IsSlow = false, m_IsPaused = false;
	int m_SmallSteps = 0;
	bool m_RunsAlongside = false;
	bool m_ShowSleep = false, m_ShowedSleep = false, m_ShowPanel = true;
};
