#pragma once

#include "BodyShowcase.h"
#include "CreatureShowcases.h"
#include "StreetShowcase.h"

#include <imgui.h>

#include <algorithm>
#include <memory>

// Creatures that work out their own steps, joints with motors, muscles with a trained brain, and a body with
// a still head, feeling hands and a soft belly
// (see CreatureShowcases.h for the scenes)
class CreatureDemoLayer : public Pillar::Layer
{
public:
	CreatureDemoLayer() : Layer("CreatureDemoLayer") {}

	void OnAttach() override
	{
		m_Materials.Create();
		Build(0);
	}

	void OnDetach() override
	{
		m_Camera.SetLooking(false);
		m_Showcase.reset();
		m_Stage.reset();
	}

	void OnUpdate(float dt) override
	{
		dt = std::min(dt, 0.1f);
		if (!ImGui::GetIO().WantTextInput)
			HandleKeys(dt);
		const float time = m_IsPaused ? 0.0f : m_IsSlow ? dt * 0.15f : dt;
		if (time > 0.0f)
			m_Showcase->OnUpdate(*m_Stage, time);
		const Pillar::Entity hero = m_Showcase->GetHero();
		m_Stage->OnUpdate(time);
		if (hero && m_Follows)
		{
			// Only the way over the ground, and softly, so that a bumpy walk doesn't shake the picture.
			const glm::vec3 place = PhysicsStage::Transform(hero).Position;
			if (hero != m_Followed)
				m_Seen = place;
			m_Followed = hero;
			const glm::vec3 step = (place - m_Seen) * std::min(dt * 4.0f, 1.0f);
			m_Seen += step;
			m_Camera.Eye += step;
		}

		if (Pillar::Renderer::GetFrameWidth() == 0 || Pillar::Renderer::GetFrameHeight() == 0)
			return;
		if (m_Showcase->OnRender(*m_Stage, m_Camera.GetView()))
			return;
		Pillar::RenderPassInfo pass;
		pass.Name = "Creature demo";
		pass.ClearColor = pass.ClearDepth = true;
		pass.ClearColorValue = { 0.55f, 0.68f, 0.82f, 1.0f };
		Pillar::SceneRenderer::Render(m_Stage->World.Scene, m_Camera.GetView(), pass);
	}

	void OnImGuiRender() override
	{
		if (m_ShowPanel)
			m_Showcase->OnLabels(*m_Stage, m_Camera);
		if (!m_ShowPanel)
			return;
		ImGui::SetNextWindowPos({ 12.0f, 12.0f }, ImGuiCond_FirstUseEver);
		if (ImGui::Begin("Creatures", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			const char* names[] = { "1 Path", "2 Crowd", "3 Climbing", "4 Knock over", "5 Flat games", "6 Motors", "7 Muscles", "8 Street", "9 Body" };
			for (int i = 0; i < Count; ++i)
			{
				if (i % 4 > 0)
					ImGui::SameLine(i % 4 * 115.0f);
				if (ImGui::RadioButton(names[i], m_Current == i))
					Build(i);
			}
			ImGui::Separator();
			m_Showcase->OnPanel(*m_Stage);
			ImGui::Separator();
			ImGui::Checkbox("Slow motion (T)", &m_IsSlow);
			ImGui::SameLine();
			ImGui::Checkbox("Pause (P)", &m_IsPaused);
			if (m_Showcase->GetHero())
			{
				ImGui::SameLine();
				ImGui::Checkbox("Follow it (F)", &m_Follows);
			}
			ImGui::TextUnformatted("Arrow keys: steer.  L: tear off a leg.  B: blast\n"
				"Left mouse button: shoot.  Right: look around.  W A S D Q E: fly\n"
				"R: again.  F1: hide this.  Esc: close");
		}
		ImGui::End();
	}

private:
	static constexpr int Count = 9;

	void Build(int scene)
	{
		m_Current = scene;
		m_Showcase.reset();
		m_Stage = std::make_unique<CreatureStage>(m_Materials);
		switch (scene)
		{
		case 0: m_Showcase = std::make_unique<PathShowcase>(); break;
		case 1: m_Showcase = std::make_unique<CrowdShowcase>(); break;
		case 2: m_Showcase = std::make_unique<ClimbShowcase>(); break;
		case 3: m_Showcase = std::make_unique<KnockShowcase>(); break;
		case 4: m_Showcase = std::make_unique<FlatShowcase>(); break;
		case 5: m_Showcase = std::make_unique<MotorsShowcase>(); break;
		case 6: m_Showcase = std::make_unique<MusclesShowcase>(); break;
		case 7: m_Showcase = std::make_unique<StreetShowcase>(); break;
		default: m_Showcase = std::make_unique<BodyShowcase>(); break;
		}
		m_Camera.Yaw = m_Camera.Pitch = 0.0f;
		m_Followed = {};
		m_Showcase->Build(*m_Stage, m_Camera);
	}

	void HandleKeys(float dt)
	{
		using Pillar::Input;
		if (Input::IsKeyJustPressed(PIL_KEY_ESCAPE))
			Pillar::Application::Get().Close();
		for (int i = 0; i < Count; ++i)
			if (Input::IsKeyJustPressed(PIL_KEY_1 + i))
				Build(i);
		if (Input::IsKeyJustPressed(PIL_KEY_R))
			Build(m_Current);
		if (Input::IsKeyJustPressed(PIL_KEY_T))
			m_IsSlow = !m_IsSlow;
		if (Input::IsKeyJustPressed(PIL_KEY_P))
			m_IsPaused = !m_IsPaused;
		if (Input::IsKeyJustPressed(PIL_KEY_F))
			m_Follows = !m_Follows;
		if (Input::IsKeyJustPressed(PIL_KEY_F1))
			m_ShowPanel = !m_ShowPanel;
		if (Input::IsKeyJustPressed(PIL_KEY_L))
			m_Showcase->OnTear(*m_Stage);
		if (Input::IsKeyJustPressed(PIL_KEY_B))
			if (const Pillar::RaycastHit hit = m_Stage->World.Physics.Raycast(m_Camera.Eye, m_Camera.Eye + m_Camera.GetForward() * 200.0f))
				m_Stage->World.Blast(hit.Point, 4.0f, 9.0f);

		// Up is away from the camera.
		const auto key = [](int positive, int negative) { return float(Input::IsKeyDown(positive)) - float(Input::IsKeyDown(negative)); };
		const glm::vec3 ahead(std::sin(m_Camera.Yaw), 0.0f, -std::cos(m_Camera.Yaw));
		m_Stage->Way = ahead * key(PIL_KEY_UP, PIL_KEY_DOWN) + m_Camera.GetRight() * key(PIL_KEY_RIGHT, PIL_KEY_LEFT);

		m_Camera.OnUpdate(dt);
		if (Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_LEFT) && (m_Camera.IsLooking() || !ImGui::GetIO().WantCaptureMouse))
			m_Stage->World.Shoot(m_Camera.Eye + m_Camera.GetForward(), m_Camera.GetForward() * 30.0f, 0.4f, 12.0f);
	}

	PhysicsDemoMaterials m_Materials;
	std::unique_ptr<CreatureStage> m_Stage;
	std::unique_ptr<CreatureShowcase> m_Showcase;
	DemoCamera m_Camera;
	Pillar::Entity m_Followed;
	glm::vec3 m_Seen{ 0.0f };
	int m_Current = 0;
	bool m_IsSlow = false, m_IsPaused = false, m_Follows = true, m_ShowPanel = true;
};
