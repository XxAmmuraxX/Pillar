#pragma once

#include "WalkShowcases.h"

#include <imgui.h>

#include <algorithm>
#include <memory>

// Somebody on two feet: steer them over stairs, slopes and lifts, or let them find the way themself
// (see WalkShowcases.h for the scenes)
class WalkDemoLayer : public Pillar::Layer
{
public:
	WalkDemoLayer() : Layer("WalkDemoLayer") {}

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
			if (m_Idle > 4.0f)
				WalkAlone(time);
			m_Showcase->OnUpdate(*m_Stage, time);
			m_Stage->OnUpdate(time);
		}
		PlaceCamera(dt);

		if (Pillar::Renderer::GetFrameWidth() == 0 || Pillar::Renderer::GetFrameHeight() == 0)
			return;
		if (m_Showcase->OnRender(*m_Stage, m_Camera.GetView()))
			return;
		Pillar::RenderPassInfo pass;
		pass.Name = "Walk demo";
		pass.ClearColor = pass.ClearDepth = true;
		pass.ClearColorValue = { 0.55f, 0.68f, 0.82f, 1.0f };
		Pillar::SceneRenderer::Render(m_Stage->World.Scene, m_Camera.GetView(), pass);
	}

	void OnImGuiRender() override
	{
		if (!m_ShowPanel)
			return;
		ImGui::SetNextWindowPos({ 12.0f, 12.0f }, ImGuiCond_FirstUseEver);
		if (ImGui::Begin("Walking", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			const char* names[] = { "1 Playground", "2 Street", "3 Crowd" };
			for (int i = 0; i < Count; ++i)
			{
				if (i > 0)
					ImGui::SameLine();
				if (ImGui::RadioButton(names[i], m_Current == i))
					Build(i);
			}
			ImGui::Separator();
			m_Showcase->OnPanel(*m_Stage);
			const auto& it = m_Stage->Player.GetComponent<Pillar::CharacterComponent>();
			const char* states[] = { it.IsOnGround ? "On the ground" : "In the air", "Keeps the balance", "Fell down", "Gets up" };
			ImGui::TextDisabled("%s, %.1f m/s%s", states[static_cast<int>(m_Stage->Player.GetComponent<Pillar::PersonComponent>().State)], glm::length(it.Velocity), m_Idle > 4.0f ? ". Finds the way alone" : "");
			ImGui::Separator();
			ImGui::Checkbox("Slow motion (T)", &m_IsSlow);
			ImGui::SameLine();
			ImGui::Checkbox("Pause (P)", &m_IsPaused);
			ImGui::SameLine();
			ImGui::Checkbox("Own eyes (V)", &m_OwnEyes);
			ImGui::TextUnformatted("W A S D or arrow keys: walk.  Shift: run.  Space: jump\n"
				"C: crouch.  Right mouse button: look around.  Wheel: closer\n"
				"Left: throw a ball.  B: blast.  R: again.  F1: hide this.  Esc: close");
		}
		ImGui::End();
	}

private:
	static constexpr int Count = 3;

	void Build(int scene)
	{
		m_Current = scene;
		m_Showcase.reset();
		m_Stage = std::make_unique<WalkStage>(m_Materials);
		if (scene == 0)
			m_Showcase = std::make_unique<PlaygroundShowcase>();
		else if (scene == 1)
			m_Showcase = std::make_unique<WalkStreetShowcase>();
		else
			m_Showcase = std::make_unique<WalkCrowdShowcase>();
		m_Camera.Yaw = m_Camera.Pitch = 0.0f;
		m_Showcase->Build(*m_Stage, m_Camera);
		m_Free = m_Distance;
		m_Trying = 0.0f;
	}

	Pillar::CharacterComponent& It() { return m_Stage->Player.GetComponent<Pillar::CharacterComponent>(); }
	glm::vec3 At() const { return PhysicsStage::Transform(m_Stage->Player).Position; }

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
		if (Input::IsKeyJustPressed(PIL_KEY_V))
			m_OwnEyes = !m_OwnEyes;
		if (Input::IsKeyJustPressed(PIL_KEY_F1))
			m_ShowPanel = !m_ShowPanel;
		if (Input::IsKeyJustPressed(PIL_KEY_B))
			if (const Pillar::RaycastHit hit = m_Stage->World.Physics.Raycast(m_Camera.Eye, m_Camera.Eye + m_Camera.GetForward() * 100.0f, 0xFFFF, m_Stage->Player))
				m_Stage->World.Blast(hit.Point, 4.0f, 9.0f);

		// Up is away from the camera.
		const auto down = [](int key, int other) { return Input::IsKeyDown(key) || Input::IsKeyDown(other); };
		const glm::vec3 ahead(std::sin(m_Camera.Yaw), 0.0f, -std::cos(m_Camera.Yaw));
		glm::vec3 way = ahead * (float(down(PIL_KEY_W, PIL_KEY_UP)) - float(down(PIL_KEY_S, PIL_KEY_DOWN))) + m_Camera.GetRight() * (float(down(PIL_KEY_D, PIL_KEY_RIGHT)) - float(down(PIL_KEY_A, PIL_KEY_LEFT)));
		if (glm::length(way) > 0.0f)
			way = glm::normalize(way);
		const bool jumps = Input::IsKeyJustPressed(PIL_KEY_SPACE), crouches = Input::IsKeyDown(PIL_KEY_C);
		m_Idle = way != glm::vec3(0.0f) || jumps || crouches ? 0.0f : m_Idle + dt;
		if (m_Idle <= 4.0f)
		{
			It().Move = way * (crouches ? 1.5f : Input::IsKeyDown(PIL_KEY_LEFT_SHIFT) ? 6.0f : 3.0f);
			It().Jump |= jumps;
			WalkStage::Crouch(m_Stage->Player, crouches);
			m_Trying = 0.0f;
			m_IsLost = true;
		}
		m_Camera.LookAround();
		if (!ImGui::GetIO().WantCaptureMouse)
			m_Distance = std::clamp(m_Distance * std::pow(0.88f, Input::GetScrollDelta().second), 1.5f, 15.0f);
		if (Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_LEFT) && (m_Camera.IsLooking() || !ImGui::GetIO().WantCaptureMouse))
			m_Stage->World.Shoot(m_Camera.Eye + m_Camera.GetForward(), m_Camera.GetForward() * 25.0f, 0.3f, 5.0f);
	}

	// From stop to stop along the route of the scene
	void WalkAlone(float time)
	{
		auto& route = m_Showcase->Route;
		if (route.empty())
			return;
		size_t& next = m_Showcase->Next;
		if (m_IsLost)
		{
			// The game has moved it. It goes on from the beginning, the only stop that can be reached from everywhere.
			next = 0;
			m_IsLost = false;
		}
		const WalkScene::Stop& stop = route[next];
		auto& it = It();
		const glm::vec3 way = stop.Place - At();
		const float length = glm::length(glm::vec2(way.x, way.z));
		m_Trying += time;
		const bool waits = stop.IsReady && length > 1.0f && !stop.IsReady();
		if (length < 0.35f && std::abs(way.y) < 1.0f)
		{
			next = (next + 1) % route.size();
			m_Trying = 0.0f;
		}
		else if (m_Trying > 25.0f)
		{
			// It doesn't get any further. Back to the start
			PhysicsStage::Transform(m_Stage->Player).Position = m_Showcase->Start;
			next = 0;
			m_Trying = 0.0f;
		}
		it.Move = waits || length < 0.05f ? glm::vec3(0.0f) : glm::vec3(way.x, 0.0f, way.z) / length * (stop.Jumps ? 3.6f : 2.6f);
		if (stop.Jumps && !waits && it.IsOnGround && length < 2.6f && way.y > 0.2f)
			it.Jump = true;
		WalkStage::Crouch(m_Stage->Player, stop.Crouches);

		// The camera slowly swings behind it.
		if (!m_Camera.IsLooking() && glm::length(glm::vec2(it.Velocity.x, it.Velocity.z)) > 1.0f)
		{
			const float wanted = std::atan2(it.Velocity.x, -it.Velocity.z), off = std::remainder(wanted - m_Camera.Yaw, glm::two_pi<float>());
			m_Camera.Yaw += off * std::min(time * 0.9f, 1.0f);
		}
	}

	// Behind its shoulders, but never in a wall
	void PlaceCamera(float dt)
	{
		const auto& collider = m_Stage->Player.GetComponent<Pillar::Collider3DComponent>();
		const float head = (collider.Height < WalkStage::Tall ? collider.Height : WalkStage::Tall) - 0.2f;
		m_Head += (head - m_Head) * std::min(dt * 12.0f, 1.0f);
		const glm::vec3 eyes = At() + glm::vec3(0.0f, m_Head, 0.0f);
		m_Stage->People[0].Look.GetComponent<Pillar::MeshRendererComponent>().Visible = !m_OwnEyes && m_Free > 0.8f; // Nobody sees their own head.
		if (m_OwnEyes)
		{
			m_Camera.Eye = eyes;
			return;
		}
		const glm::vec3 back = m_Camera.GetForward() * -m_Distance;
		const Pillar::RaycastHit wall = m_Stage->World.Physics.SweepSphere(eyes, eyes + back, 0.2f, static_cast<uint16_t>(~WalkStage::PersonBit), m_Stage->Player);
		const float free = wall ? wall.Distance : m_Distance;
		m_Free = free < m_Free ? free : m_Free + (free - m_Free) * std::min(dt * 4.0f, 1.0f); // Closer at once, and back again softly
		m_Camera.Eye = eyes + back * (m_Free / m_Distance);
	}

	PhysicsDemoMaterials m_Materials;
	std::unique_ptr<WalkStage> m_Stage;
	std::unique_ptr<WalkScene> m_Showcase;
	DemoCamera m_Camera;
	int m_Current = 0;
	float m_Distance = 5.0f, m_Free = 5.0f, m_Head = 1.6f, m_Idle = 10.0f, m_Trying = 0.0f;
	bool m_IsSlow = false, m_IsPaused = false, m_OwnEyes = false, m_ShowPanel = true, m_IsLost = false;
};
