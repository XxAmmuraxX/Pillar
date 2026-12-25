#pragma once

#include "PeopleShowcases.h"
#include "StumbleShowcases.h"

#include <imgui.h>

#include <algorithm>
#include <memory>

// People whose bones move: walking at any speed, feet that find the ground, motions on top of each
// other, and a crowd (see PeopleShowcases.h for the scenes)
class PeopleDemoLayer : public Pillar::Layer
{
public:
	PeopleDemoLayer() : Layer("PeopleDemoLayer") {}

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
		{
			m_Stage->Persons.OnUpdate(time);
			m_Stage->World.OnUpdate(time); // The physics first, so that everything finds the ground where it is now
			m_Showcase->OnUpdate(*m_Stage, time);
			m_Stage->Motions.OnUpdate(time);
		}
		if (Pillar::Entity hero = m_Showcase->GetHero(); hero && m_Follows)
		{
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
		Pillar::RenderPassInfo pass;
		pass.Name = "People demo";
		pass.ClearColor = pass.ClearDepth = true;
		pass.ClearColorValue = { 0.55f, 0.68f, 0.82f, 1.0f };
		Pillar::SceneRenderer::Render(m_Stage->World.Scene, m_Camera.GetView(), pass);
	}

	void OnImGuiRender() override
	{
		if (m_ShowBones)
			m_Stage->DrawBones(m_Camera);
		if (!m_ShowPanel)
			return;
		m_Showcase->OnLabels(*m_Stage, m_Camera);
		ImGui::SetNextWindowPos({ 12.0f, 12.0f }, ImGuiCond_FirstUseEver);
		if (ImGui::Begin("People", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			const char* names[] = { "1 Walk", "2 Motions", "3 Crowd", "4 Hits", "5 Bags", "6 Skittles" };
			for (int i = 0; i < Count; ++i)
			{
				if (i % 3 > 0)
					ImGui::SameLine(i % 3 * 115.0f);
				if (ImGui::RadioButton(names[i], m_Current == i))
					Build(i);
			}
			ImGui::Separator();
			m_Showcase->OnPanel(*m_Stage);
			ImGui::Separator();
			const Pillar::MotionStats& stats = m_Stage->Motions.GetStats();
			const Pillar::FrameStats& frame = Pillar::Renderer::GetStats();
			const auto& meshes = Pillar::Renderer3D::GetStats();
			ImGui::Text("%u people, %u bones: %.2f ms", stats.Animators, stats.Bones, stats.Milliseconds);
			ImGui::Text("Processor %.1f ms, graphics card %.1f ms", frame.CpuMs, frame.GpuMs);
			ImGui::Text("%u draw calls, %u for shadows, %.2f million triangles", meshes.DrawCalls, meshes.ShadowDrawCalls, frame.Triangles / 1.0e6);
			ImGui::Separator();
			ImGui::Checkbox("Slow motion (T)", &m_IsSlow);
			ImGui::SameLine();
			ImGui::Checkbox("Pause (P)", &m_IsPaused);
			ImGui::SameLine();
			ImGui::Checkbox("Bones (B)", &m_ShowBones);
			if (m_Showcase->GetHero())
			{
				ImGui::SameLine();
				ImGui::Checkbox("Follow (F)", &m_Follows);
			}
			ImGui::TextUnformatted("Right mouse button: look around.  W A S D Q E: fly\nR: again.  F1: hide this.  Esc: close");
		}
		ImGui::End();
	}

private:
	static constexpr int Count = 6;

	void Build(int scene)
	{
		m_Current = scene;
		m_Showcase.reset();
		m_Stage = std::make_unique<PeopleStage>(m_Materials);
		switch (scene)
		{
		case 0: m_Showcase = std::make_unique<WalkShowcase>(); break;
		case 1: m_Showcase = std::make_unique<MotionsShowcase>(); break;
		case 2: m_Showcase = std::make_unique<PlazaShowcase>(); break;
		case 3: m_Showcase = std::make_unique<HitShowcase>(); break;
		case 4: m_Showcase = std::make_unique<BagsShowcase>(); break;
		default: m_Showcase = std::make_unique<SkittlesShowcase>(); break;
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
		if (Input::IsKeyJustPressed(PIL_KEY_B))
			m_ShowBones = !m_ShowBones;
		if (Input::IsKeyJustPressed(PIL_KEY_F))
			m_Follows = !m_Follows;
		if (Input::IsKeyJustPressed(PIL_KEY_F1))
			m_ShowPanel = !m_ShowPanel;

		// Up is away from the camera.
		const auto key = [](int positive, int negative) { return float(Input::IsKeyDown(positive)) - float(Input::IsKeyDown(negative)); };
		const glm::vec3 ahead(std::sin(m_Camera.Yaw), 0.0f, -std::cos(m_Camera.Yaw));
		m_Stage->Way = ahead * key(PIL_KEY_UP, PIL_KEY_DOWN) + m_Camera.GetRight() * key(PIL_KEY_RIGHT, PIL_KEY_LEFT);
		m_Camera.OnUpdate(dt);
	}

	PhysicsDemoMaterials m_Materials;
	std::unique_ptr<PeopleStage> m_Stage;
	std::unique_ptr<PeopleShowcase> m_Showcase;
	DemoCamera m_Camera;
	Pillar::Entity m_Followed;
	glm::vec3 m_Seen{ 0.0f };
	int m_Current = 0;
	bool m_IsSlow = false, m_IsPaused = false, m_ShowBones = false, m_Follows = true, m_ShowPanel = true;
};
