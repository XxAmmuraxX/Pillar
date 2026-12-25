#pragma once

#include "Pillar.h"
#include "Pillar/Renderer/Projection.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>

// The eye of a demo. The right mouse button looks around, and W A S D Q E fly.
struct DemoCamera
{
	glm::vec3 Eye{ 0.0f, 4.0f, 18.0f };
	float Yaw = 0.0f, Pitch = 0.0f;
	float FieldOfView = 60.0f; // From bottom to top, in degrees

	glm::vec3 GetForward() const { return { std::sin(Yaw) * std::cos(Pitch), std::sin(Pitch), -std::cos(Yaw) * std::cos(Pitch) }; }
	glm::vec3 GetRight() const { return { std::cos(Yaw), 0.0f, std::sin(Yaw) }; }
	bool IsLooking() const { return m_IsLooking; }

	Pillar::SceneView GetView() const
	{
		const float shape = static_cast<float>(Pillar::Renderer::GetFrameWidth()) / std::max(Pillar::Renderer::GetFrameHeight(), 1u);
		return { glm::lookAt(Eye, Eye + GetForward(), glm::vec3(0.0f, 1.0f, 0.0f)), Pillar::PerspectiveProjection(glm::radians(FieldOfView), shape, 0.05f) };
	}

	// Only turns it, for a camera that somebody else moves
	void LookAround()
	{
		using Pillar::Input;
		SetLooking(Input::IsMouseButtonDown(PIL_MOUSE_BUTTON_RIGHT) && (m_IsLooking || !ImGui::GetIO().WantCaptureMouse));
		if (m_IsLooking)
		{
			const auto [x, y] = Input::GetMouseDelta();
			Yaw += x * 0.0025f;
			Pitch = std::clamp(Pitch - y * 0.0025f, -1.5f, 1.5f);
		}
	}

	void OnUpdate(float dt)
	{
		using Pillar::Input;
		LookAround();
		const auto key = [](int positive, int negative) { return float(Input::IsKeyDown(positive)) - float(Input::IsKeyDown(negative)); };
		const float speed = Input::IsKeyDown(PIL_KEY_LEFT_SHIFT) ? 25.0f : 8.0f;
		Eye += (GetForward() * key(PIL_KEY_W, PIL_KEY_S) + GetRight() * key(PIL_KEY_D, PIL_KEY_A) + glm::vec3(0.0f, key(PIL_KEY_E, PIL_KEY_Q), 0.0f)) * speed * dt;
		Eye.y = std::max(Eye.y, 0.3f);
	}

	// Has to be let go before the demo ends, because it hides the mouse pointer.
	void SetLooking(bool looking)
	{
		if (looking != m_IsLooking)
			Pillar::Input::SetCursorMode(looking ? Pillar::CursorMode::Locked : Pillar::CursorMode::Normal);
		m_IsLooking = looking;
	}

	// Writes something at a place in the scene.
	void Write(const glm::vec3& place, const char* text) const
	{
		const Pillar::SceneView view = GetView();
		const glm::vec4 clip = view.Projection * view.View * glm::vec4(place, 1.0f);
		if (clip.w < 0.1f)
			return;
		const ImGuiViewport* window = ImGui::GetMainViewport();
		const ImVec2 size = ImGui::CalcTextSize(text);
		const ImVec2 at(window->Pos.x + (clip.x / clip.w * 0.5f + 0.5f) * window->Size.x - size.x * 0.5f, window->Pos.y + (0.5f - clip.y / clip.w * 0.5f) * window->Size.y - size.y);
		ImDrawList* list = ImGui::GetBackgroundDrawList();
		list->AddRectFilled({ at.x - 6.0f, at.y - 3.0f }, { at.x + size.x + 6.0f, at.y + size.y + 3.0f }, IM_COL32(20, 22, 26, 190), 4.0f);
		list->AddText(at, IM_COL32(240, 240, 235, 255), text);
	}

	// Draws a line of the scene over the picture. Returns whether any of it is in front of the camera.
	bool DrawLine(const glm::vec3& from, const glm::vec3& to, ImU32 color) const
	{
		const SceneViewOnScreen screen = GetScreen();
		glm::vec4 a = screen.ToClip * glm::vec4(from, 1.0f), b = screen.ToClip * glm::vec4(to, 1.0f);
		constexpr float nearest = 0.05f;
		if (a.w < nearest && b.w < nearest)
			return false;
		if (a.w < nearest)
			a = glm::mix(b, a, (b.w - nearest) / (b.w - a.w));
		else if (b.w < nearest)
			b = glm::mix(a, b, (a.w - nearest) / (a.w - b.w));
		const auto place = [&](const glm::vec4& clip) { return ImVec2(screen.Corner.x + (clip.x / clip.w * 0.5f + 0.5f) * screen.Size.x, screen.Corner.y + (0.5f - clip.y / clip.w * 0.5f) * screen.Size.y); };
		ImGui::GetBackgroundDrawList()->AddLine(place(a), place(b), color);
		return true;
	}

private:
	struct SceneViewOnScreen
	{
		glm::mat4 ToClip;
		ImVec2 Corner, Size;
	};
	SceneViewOnScreen GetScreen() const
	{
		const Pillar::SceneView view = GetView();
		const ImGuiViewport* window = ImGui::GetMainViewport();
		return { view.Projection * view.View, window->Pos, window->Size };
	}

	bool m_IsLooking = false;
};
