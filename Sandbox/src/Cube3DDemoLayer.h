#pragma once

#include "Pillar.h"
#include "CubeScene.h"

#include <imgui.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

// Two overlapping textured cubes, drawn to the window and to an offscreen view.
class Cube3DDemoLayer : public Pillar::Layer
{
public:
	Cube3DDemoLayer() : Layer("Cube3DDemoLayer") {}

	void OnAttach() override
	{
		m_Ready = m_Scene.Init();
		m_Offscreen = Pillar::Framebuffer::Create({ m_Width, m_Height });
		m_Commands = Pillar::CommandList::Create();
		if (!m_Ready || !m_Offscreen || !m_Commands)
		{
			PIL_ERROR("Cube3DDemoLayer could not create its GPU resources");
			m_Ready = false;
		}
	}

	void OnDetach() override
	{
		m_Commands.reset();
		m_Offscreen.reset();
		m_Scene = {};
		m_Ready = false;
	}

	void OnUpdate(float dt) override
	{
		if (!m_Ready)
			return;

		using Pillar::Input;
		m_Yaw += dt * 1.5f * (Input::IsKeyPressed(PIL_KEY_RIGHT) - Input::IsKeyPressed(PIL_KEY_LEFT));
		m_Pitch += dt * 1.5f * (Input::IsKeyPressed(PIL_KEY_UP) - Input::IsKeyPressed(PIL_KEY_DOWN));
		m_Pitch = std::clamp(m_Pitch, -1.4f, 1.4f);
		m_Distance += dt * 3.0f * (Input::IsKeyPressed(PIL_KEY_S) - Input::IsKeyPressed(PIL_KEY_W));
		m_Distance = std::clamp(m_Distance, 2.0f, 12.0f);
		if (m_Spin)
			m_Angle += dt * 0.6f;

		// Resize before recording so ImGui never refers to a replaced attachment.
		if (m_Width != m_Offscreen->GetWidth() || m_Height != m_Offscreen->GetHeight())
			m_Offscreen->Resize(m_Width, m_Height);

		const glm::vec3 eye = m_Distance * glm::vec3(std::sin(m_Yaw) * std::cos(m_Pitch), std::sin(m_Pitch),
		                                             std::cos(m_Yaw) * std::cos(m_Pitch));
		const std::vector<CubeScene::Cube> cubes = BuildCubes();

		if (!m_Commands->Begin())
			return;

		Pillar::RenderPassInfo offscreen;
		offscreen.Name = "Offscreen cubes";
		offscreen.Target = m_Offscreen.get();
		offscreen.ClearColor = true;
		offscreen.ClearColorValue = { 0.05f, 0.08f, 0.12f, 1.0f };
		offscreen.ClearDepth = true;
		// The offscreen view looks from above to show it is an independent camera.
		DrawView(offscreen, 0, static_cast<float>(m_Width) / m_Height, glm::vec3(0.0f, 4.0f, 2.5f), cubes);

		Pillar::RenderPassInfo window;
		window.Name = "Window cubes";
		window.ClearDepth = true;
		const uint32_t height = Pillar::Renderer::GetFrameHeight();
		if (height > 0)
			DrawView(window, 1, static_cast<float>(Pillar::Renderer::GetFrameWidth()) / height, eye, cubes);

		m_Commands->End();
		Pillar::Renderer::Submit(*m_Commands);
	}

	void OnImGuiRender() override
	{
		if (!m_Ready)
			return;

		ImGui::SetNextWindowSize({ 380.0f, 520.0f }, ImGuiCond_FirstUseEver);
		ImGui::Begin("3D Cube Demo");
		ImGui::Text("Backend: %s", Pillar::Renderer::GetAPI() == Pillar::RendererAPI::Vulkan ? "Vulkan" : "OpenGL");
		ImGui::TextUnformatted("Arrows: orbit   W/S: zoom");
		ImGui::Checkbox("Spin cubes", &m_Spin);
		DrawStats();
		ImGui::TextUnformatted("Offscreen view");
		const ImVec2 available = ImGui::GetContentRegionAvail();
		if (available.x >= 1.0f && available.y >= 1.0f)
		{
			m_Width = static_cast<uint32_t>(available.x);
			m_Height = static_cast<uint32_t>(available.y);
			ImGui::Image((ImTextureID)m_Offscreen->GetColorAttachmentImGuiTextureID(), available, { 0, 1 }, { 1, 0 });
		}
		ImGui::End();
	}

private:
	static void DrawStats()
	{
		if (!ImGui::CollapsingHeader("Frame cost", ImGuiTreeNodeFlags_DefaultOpen))
			return;
		const Pillar::FrameStats& stats = Pillar::Renderer::GetStats();
		ImGui::TextUnformatted(Pillar::Renderer::GetDevice()->GetAdapterName().c_str());
		ImGui::Text("Frame %.2f ms = CPU %.2f + waiting %.2f + other", stats.FrameMs, stats.CpuMs, stats.WaitMs);
		if (stats.HasGpuTimes)
			ImGui::Text("GPU %.3f ms", stats.GpuMs);
		for (const Pillar::PassStats& pass : stats.Passes)
			ImGui::BulletText("%s: %.3f ms", pass.Name.c_str(), pass.GpuMs);
		ImGui::Text("%u draws, %llu triangles, %llu bytes uploaded", stats.DrawCalls,
			static_cast<unsigned long long>(stats.Triangles), static_cast<unsigned long long>(stats.UploadedBytes));
	}

	std::vector<CubeScene::Cube> BuildCubes() const
	{
		const glm::mat4 spin = glm::rotate(glm::mat4(1.0f), m_Angle, glm::normalize(glm::vec3(0.3f, 1.0f, 0.0f)));
		return {
			{ glm::translate(glm::mat4(1.0f), { -0.35f, 0.0f, 0.0f }) * spin, 0 },
			{ glm::translate(glm::mat4(1.0f), { 0.45f, 0.25f, -0.5f }) * glm::transpose(spin), 1 },
		};
	}

	void DrawView(const Pillar::RenderPassInfo& pass, uint32_t view, float aspect, const glm::vec3& eye,
	              const std::vector<CubeScene::Cube>& cubes)
	{
		m_Camera.SetAspectRatio(aspect);
		m_Camera.LookAt(eye, glm::vec3(0.0f));
		m_Commands->BeginRenderPass(pass);
		m_Scene.Draw(*m_Commands, view, m_Camera, cubes);
		m_Commands->EndRenderPass();
	}

	CubeScene m_Scene;
	Pillar::PerspectiveCamera m_Camera{ glm::radians(60.0f), 16.0f / 9.0f };
	std::shared_ptr<Pillar::Framebuffer> m_Offscreen;
	std::unique_ptr<Pillar::CommandList> m_Commands;
	uint32_t m_Width = 320;
	uint32_t m_Height = 200;
	float m_Yaw = 0.4f;
	float m_Pitch = 0.35f;
	float m_Distance = 3.5f;
	float m_Angle = 0.5f;
	bool m_Spin = true;
	bool m_Ready = false;
};
