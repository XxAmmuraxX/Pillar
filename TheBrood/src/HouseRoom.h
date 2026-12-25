#pragma once

#include "DemoCamera.h"
#include "HouseBody.h"
#include "MatriarchStreet.h"
#include "ScreenEffects.h"

#include "Pillar.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"

#include <imgui.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

// Walk or fly through the house of the children: TheBrood --house
class HouseRoom : public Pillar::Layer
{
public:
	HouseRoom() : Layer("HouseRoom") {}

	void OnAttach() override
	{
		using namespace Pillar;
		m_Scene = std::make_unique<Scene>("House");
		m_Physics = std::make_unique<PhysicsSystem>();
		m_Physics->OnAttach(m_Scene.get());
		glm::vec3 place(0.0f);
		if (m_Street.Load(*m_Scene))
		{
			place = HouseBody::PlaceInStreet();
			for (Entity entity : m_Scene->GetEntityAndDescendants(m_Street.Models[0]))
				if (entity.HasComponent<MeshRendererComponent>())
					entity.GetComponent<MeshRendererComponent>().Visible = false; // The old model of the Matriarch
			if (Entity old = m_Scene->FindEntityByName("West | House 01"))
				old.GetComponent<MeshRendererComponent>().Visible = false;
			m_Street.MakeSolid();
			m_Sun = m_Street.Sun;
			// Made for the roof of the old house. It would shine right on the wall of this one.
			if (Entity glint = m_Scene->FindEntityByName("Roof glint"))
				m_Scene->DestroyEntity(glint);
		}
		else
		{
			m_Sun = m_Scene->CreateEntity("Last light");
			auto& light = m_Sun.AddComponent<DirectionalLightComponent>();
			light.Color = { 1.0f, 0.875f, 0.685f };
			light.Intensity = 1.95f;
			light.AmbientColor = { 0.76f, 0.8f, 1.0f };
			light.AmbientIntensity = 0.2f;
			m_Sun.GetComponent<TransformComponent>().LookAt(glm::vec3(0.81f, -0.55f, -0.23f));
		}
		m_House.Load(*m_Scene, place);
		m_House.OnSound = [this](const HouseBody::Door& door, HouseBody::DoorSound sound) {
			static const char* names[] = { "handle", "creak", "stop", "shut", "SLAM" };
			m_Heard = door.Name + ": " + names[static_cast<int>(sound)];
		};
		for (const entt::entity handle : m_Scene->GetRegistry().view<LampComponent>())
			if (Entity lamp(handle, m_Scene.get()); lamp.GetComponent<TagComponent>().Tag.rfind("Beam of", 0) != 0 && lamp.GetComponent<TagComponent>().Tag.rfind("Glow of", 0) != 0)
				m_StreetLamps.push_back({ lamp, lamp.GetComponent<LampComponent>().Intensity });
		m_SkyLight = m_Sun.GetComponent<DirectionalLightComponent>().AmbientIntensity;

		Entity ground = m_Scene->CreateEntity("Ground");
		ground.AddComponent<Collider3DComponent>(Collider3DComponent::Box({ 60.0f, 0.5f, 60.0f })).Offset.y = -0.5f;
		m_Person = m_Scene->CreateEntity("Person");
		m_Person.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.3f, Tall));
		m_Person.AddComponent<CharacterComponent>().IsEnabled = false;
		m_Torch = m_Scene->CreateEntity("Torch");
		auto& beam = m_Torch.AddComponent<LampComponent>();
		beam.Shape = LampShape::Spot;
		beam.Color = { 1.0f, 0.80f, 0.52f };
		beam.Range = 16.0f;
		beam.InnerAngle = 0.10f;
		beam.OuterAngle = 0.55f;
		m_Spill = m_Scene->CreateEntity("Light beside the torch's beam");
		auto& spill = m_Spill.AddComponent<LampComponent>();
		spill.Shape = LampShape::Spot;
		spill.Color = { 1.0f, 0.74f, 0.46f };
		spill.Range = 7.0f;
		spill.InnerAngle = 0.35f;
		spill.OuterAngle = 1.25f;
		m_Bounce = m_Scene->CreateEntity("Light that the torch's spot throws back");
		auto& bounce = m_Bounce.AddComponent<LampComponent>();
		bounce.Color = { 1.0f, 0.66f, 0.40f };
		bounce.Range = 5.0f;
		bounce.Intensity = 0.0f;

		m_Effects.Init();
		m_Effects.Backdrop->SetEnabled(true);
		Look(0);
		PIL_INFO("0 to 9 and F1 to F8 views, V walk or fly, W A S D and the right mouse button, SPACE up or jump, C down or crouch, E a door (with SHIFT: slams it), O all doors, L lamps, F torch, G print, H street, TAB marks");
	}

	void OnUpdate(float dt) override
	{
		using namespace Pillar;
		dt = std::min(dt, 0.1f);
		if (Input::IsKeyJustPressed(PIL_KEY_ESCAPE))
			Application::Get().Close();
		for (int i = 0; i < 9; ++i)
			if (Input::IsKeyJustPressed(PIL_KEY_1 + i))
				Look(i);
		if (Input::IsKeyJustPressed(PIL_KEY_0))
			Look(9);
		for (int i = 0; i < 8; ++i)
			if (Input::IsKeyJustPressed(PIL_KEY_F1 + i))
				Look(10 + i);
		if (Input::IsKeyJustPressed(PIL_KEY_G))
			m_Effects.Gradient->SetEnabled(!m_Effects.Gradient->IsEnabled());
		if (Input::IsKeyJustPressed(PIL_KEY_H))
			m_Street.ShowStreet(m_ShowStreet = !m_ShowStreet);
		if (Input::IsKeyJustPressed(PIL_KEY_F))
			m_HasTorch = !m_HasTorch;
		if (Input::IsKeyJustPressed(PIL_KEY_TAB))
			m_ShowMarks = !m_ShowMarks;
		if (Input::IsKeyJustPressed(PIL_KEY_V))
			SetWalking(!m_IsWalking);
		if (!m_House)
			return;

		const glm::vec3 reach = m_Camera.Eye + m_Camera.GetForward() * 0.9f;
		m_NearDoor = m_House.FindDoorNear(reach, 1.3f);
		m_NearLamp = m_House.FindLampNear(reach);
		const bool isShift = Input::IsKeyDown(PIL_KEY_LEFT_SHIFT);
		if (Input::IsKeyJustPressed(PIL_KEY_E) && m_NearDoor >= 0)
			m_House.Open(m_NearDoor, !m_House.GetDoors()[m_NearDoor].IsOpen, isShift ? 0.25f : 1.6f);
		if (Input::IsKeyJustPressed(PIL_KEY_O)) // All of them
		{
			m_AreDoorsOpen = !m_AreDoorsOpen;
			for (size_t i = 0; i < m_House.GetDoors().size(); ++i)
				m_House.Open(i, m_AreDoorsOpen, isShift ? 0.25f : 1.6f);
		}
		if (Input::IsKeyJustPressed(PIL_KEY_L))
		{
			if (m_NearLamp >= 0)
				m_House.Switch(m_NearLamp, !m_House.GetLamps()[m_NearLamp].IsOn);
			else // All of them
				for (size_t i = 0; i < m_House.GetLamps().size(); ++i)
					m_House.Switch(i, !m_AreAllOn);
			if (m_NearLamp < 0)
				m_AreAllOn = !m_AreAllOn;
		}

		Move(dt);
		m_House.Update(dt);
		m_Physics->OnUpdate(dt);
		m_Scene->OnUpdate(dt);
		if (m_IsWalking)
			m_Camera.Eye = m_Person.GetComponent<TransformComponent>().Position + glm::vec3(0.0f, m_EyeHeight, 0.0f);

		m_House.SetEye(m_Camera.Eye);

		// Little of the sky's light, and none of the street's lamps, gets into a house. The renderer doesn't
		// know that, so it is turned down for whoever is inside.
		m_Inside += (float(m_House.IsInside(m_Camera.Eye)) - m_Inside) * std::min(dt * 4.0f, 1.0f);
		m_Sun.GetComponent<DirectionalLightComponent>().AmbientIntensity = m_SkyLight * glm::mix(1.0f, m_SkyShare, m_Inside);
		for (auto& [lamp, strength] : m_StreetLamps)
			lamp.GetComponent<LampComponent>().Intensity = strength * (1.0f - m_Inside);

		auto& torch = m_Torch.GetComponent<TransformComponent>();
		torch.Position = m_Camera.Eye + m_Camera.GetRight() * 0.22f - glm::vec3(0.0f, 0.20f, 0.0f);
		torch.LookAt(m_Camera.Eye + m_Camera.GetForward() * 5.0f + m_Camera.GetRight() * m_TorchAim.x + glm::vec3(0.0f, m_TorchAim.y, 0.0f));
		constexpr float torchStrength = 8.0f;
		m_Torch.GetComponent<LampComponent>().Intensity = m_HasTorch ? torchStrength : 0.0f;
		m_Spill.GetComponent<TransformComponent>().Position = torch.Position;
		m_Spill.GetComponent<TransformComponent>().Rotation = torch.Rotation;
		m_Spill.GetComponent<LampComponent>().Intensity = m_HasTorch ? m_SpillStrength : 0.0f;
		// Where its spot is, the wall lights the room.
		const glm::vec3 beam = torch.GetForward();
		const RaycastHit spot = m_Physics->Raycast(torch.Position, torch.Position + beam * 12.0f, static_cast<uint16_t>(~HouseBody::GlassBit), m_Person);
		const float distance = spot.Entity != entt::null ? spot.Distance : 12.0f;
		m_Bounce.GetComponent<TransformComponent>().Position = torch.Position + beam * std::max(distance - 0.5f, 0.2f);
		m_Bounce.GetComponent<LampComponent>().Intensity = m_HasTorch ? 1.1f / (1.0f + distance * distance * 0.10f) : 0.0f;

		SceneView view = m_Camera.GetView();
		const float shape = static_cast<float>(Renderer::GetFrameWidth()) / std::max(Renderer::GetFrameHeight(), 1u);
		view.Projection = PerspectiveProjection(glm::radians(m_ViewAngle), shape, 0.03f);
		m_ToClip = view.Projection * view.View;
		// Eyes get used to the dark. The print has only few colours, so it needs this more.
		m_Effects.Gradient->SetExposure(glm::mix(1.0f, m_Exposure, m_Inside));
		m_Effects.Backdrop->SetView(view, m_ShowStreet);
		m_Effects.Render(*m_Scene, view, glm::vec4(0.0f));
	}

	void OnImGuiRender() override
	{
		if (!m_House)
			return;
		if (m_NearDoor >= 0 && (m_IsWalking || m_ShowMarks))
		{
			const auto& door = m_House.GetDoors()[m_NearDoor];
			Write(m_House.GetHandle(m_NearDoor), ("E: " + door.Name + (door.IsBlocked ? " (blocked)" : "")).c_str());
		}
		if (m_NearLamp >= 0 && (m_IsWalking || m_ShowMarks))
			Write(m_House.GetLamps()[m_NearLamp].Switch, ("L: " + m_House.GetLamps()[m_NearLamp].Name).c_str());
		if (!m_ShowMarks)
			return;
		for (const auto& door : m_House.GetDoors())
		{
			Write(door.Front, "front");
			Write(door.Behind, "behind");
			Write(door.Middle + glm::vec3(0.0f, 1.2f, 0.0f), door.Name.c_str());
		}
		for (const auto& window : m_House.GetWindows())
		{
			Write(window.Middle, ("Window: " + window.Name).c_str());
			DrawLine(window.Middle, window.Middle + window.Normal, IM_COL32(90, 200, 255, 255));
		}
		for (const auto& hiding : m_House.GetHidingPlaces())
		{
			Write(hiding.Eyes, ("Hide: " + hiding.Name).c_str());
			DrawLine(hiding.Eyes, hiding.Eyes + hiding.Look, IM_COL32(120, 255, 120, 255));
			DrawLine(hiding.Place, hiding.Enter, IM_COL32(255, 220, 90, 255));
		}
		ImGui::Begin("House");
		const int room = m_House.FindRoomAt(m_Camera.Eye);
		ImGui::Text("In: %s", room < 0 ? "outside" : m_House.GetRooms()[room].Name.c_str());
		ImGui::Text("Heard: %s", m_Heard.c_str());
		ImGui::Text("%.0f pictures per second", ImGui::GetIO().Framerate);
		ImGui::SliderFloat("View angle", &m_ViewAngle, 40.0f, 95.0f);
		ImGui::SliderFloat2("Torch aim", &m_TorchAim.x, -2.0f, 2.0f);
		ImGui::SliderFloat("Light beside its beam", &m_SpillStrength, 0.0f, 2.0f);
		ImGui::SliderFloat("Print brightness inside", &m_Exposure, 0.5f, 3.0f);
		ImGui::SliderFloat("Sky light inside", &m_SkyShare, 0.0f, 1.0f);
		m_Effects.DrawControls();
		ImGui::End();
	}

	void OnDetach() override
	{
		m_Camera.SetLooking(false);
		m_StreetLamps.clear();
		m_House = {};
		m_Street = {};
		m_Physics->OnDetach();
		m_Scene.reset();
		m_Physics.reset();
	}

private:
	static constexpr float Tall = 1.8f, Small = 0.76f;

	// The camera's own ones think of another view angle.
	glm::vec2 ToWindow(const glm::vec4& clip) const
	{
		const ImGuiViewport* window = ImGui::GetMainViewport();
		return { window->Pos.x + (clip.x / clip.w * 0.5f + 0.5f) * window->Size.x, window->Pos.y + (0.5f - clip.y / clip.w * 0.5f) * window->Size.y };
	}
	void Write(const glm::vec3& place, const char* text) const
	{
		const glm::vec4 clip = m_ToClip * glm::vec4(place, 1.0f);
		if (clip.w < 0.1f)
			return;
		const ImVec2 size = ImGui::CalcTextSize(text);
		const glm::vec2 at = ToWindow(clip) - glm::vec2(size.x * 0.5f, size.y);
		ImDrawList* list = ImGui::GetBackgroundDrawList();
		list->AddRectFilled({ at.x - 6.0f, at.y - 3.0f }, { at.x + size.x + 6.0f, at.y + size.y + 3.0f }, IM_COL32(20, 22, 26, 190), 4.0f);
		list->AddText({ at.x, at.y }, IM_COL32(240, 240, 235, 255), text);
	}
	void DrawLine(const glm::vec3& from, const glm::vec3& to, ImU32 color) const
	{
		const glm::vec4 a = m_ToClip * glm::vec4(from, 1.0f), b = m_ToClip * glm::vec4(to, 1.0f);
		if (a.w < 0.05f || b.w < 0.05f)
			return;
		const glm::vec2 start = ToWindow(a), end = ToWindow(b);
		ImGui::GetBackgroundDrawList()->AddLine({ start.x, start.y }, { end.x, end.y }, color, 2.0f);
	}

	void SetWalking(bool walks)
	{
		m_IsWalking = walks;
		auto& character = m_Person.GetComponent<Pillar::CharacterComponent>();
		character.IsEnabled = walks;
		if (walks)
			m_Person.GetComponent<Pillar::TransformComponent>().Position = m_Camera.Eye - glm::vec3(0.0f, std::min(m_EyeHeight, m_Camera.Eye.y), 0.0f);
	}

	void Move(float dt)
	{
		using Pillar::Input;
		m_Camera.LookAround();
		const auto key = [](int positive, int negative) { return float(Input::IsKeyDown(positive)) - float(Input::IsKeyDown(negative)); };
		const bool isShift = Input::IsKeyDown(PIL_KEY_LEFT_SHIFT), isLow = Input::IsKeyDown(PIL_KEY_C);
		const glm::vec3 forward = m_Camera.GetForward(), right = m_Camera.GetRight();
		if (!m_IsWalking)
		{
			m_Camera.Eye += (forward * key(PIL_KEY_W, PIL_KEY_S) + right * key(PIL_KEY_D, PIL_KEY_A) + glm::vec3(0.0f, key(PIL_KEY_SPACE, PIL_KEY_C), 0.0f)) * (isShift ? 9.0f : 2.6f) * dt;
			return;
		}
		auto& person = m_Person.GetComponent<Pillar::CharacterComponent>();
		auto& body = m_Person.GetComponent<Pillar::Collider3DComponent>();
		if (const float height = isLow ? Small : Tall; body.Height != height)
			body.SetHeight(height);
		const bool isDown = body.Height < Tall || !person.HasRoom;
		glm::vec3 way = glm::normalize(glm::vec3(forward.x, 0.0f, forward.z)) * key(PIL_KEY_W, PIL_KEY_S) + right * key(PIL_KEY_D, PIL_KEY_A);
		if (glm::length(way) > 1.0f)
			way = glm::normalize(way);
		person.Move = way * (isDown ? 1.0f : isShift ? 3.8f : 1.9f);
		person.Jump = person.Jump || Input::IsKeyJustPressed(PIL_KEY_SPACE);
		m_EyeHeight += ((isDown ? 0.62f : 1.64f) - m_EyeHeight) * std::min(dt * 9.0f, 1.0f);
	}

	void Look(int number)
	{
		struct Place
		{
			glm::vec3 Eye, At;
			float Angle = 62.0f;
			bool HasTorch = false;
			glm::vec2 Aim{ 0.0f };
		};
		// Relative to the house, whose front looks along +X. The first one is the view of the picture.
		static const Place places[] = {
			{ { 4.00f, 4.50f, -2.05f }, { -4.25f, 5.57f, -2.18f }, 74.0f, true, { 0.25f, -1.05f } },
			{ { -3.7f, 5.1f, -1.6f }, { 4.2f, 4.6f, -2.1f } },
			{ { 3.9f, 2.0f, -1.6f }, { -4.2f, 1.7f, -2.3f }, 66.0f, true },
			{ { -0.05f, 2.05f, -0.55f }, { 3.4f, 1.0f, 3.2f }, 70.0f },
			{ { -0.8f, 2.1f, -0.5f }, { -3.8f, 1.2f, 3.6f }, 70.0f },
			{ { 1.9f, 5.1f, -0.25f }, { 3.7f, 4.5f, 3.4f }, 70.0f },
			{ { 0.6f, 5.1f, -0.3f }, { -1.0f, 4.3f, 3.6f }, 70.0f },
			{ { -2.4f, 5.1f, -0.3f }, { -3.9f, 4.2f, 2.0f }, 72.0f },
			{ { 16.5f, 2.6f, -7.5f }, { 0.0f, 4.4f, 0.0f }, 50.0f },
			{ { -13.0f, 9.5f, 13.0f }, { 0.0f, 3.8f, 0.0f }, 50.0f },
			{ { 8.5f, 1.75f, -2.5f }, { 4.0f, 1.8f, -1.7f }, 62.0f },
			{ { -4.0f, 2.0f, -1.5f }, { -0.5f, 2.6f, -4.2f }, 70.0f, true },
			{ { 1.3f, 5.1f, -4.2f }, { -3.0f, 2.2f, -3.95f }, 72.0f, true },
			{ { 1.9f, 0.95f, 1.6f }, { 1.75f, 1.12f, -1.0f }, 74.0f },
			{ { 3.9f, 2.0f, -3.6f }, { 1.0f, 1.4f, -4.1f }, 74.0f, true },
			{ { -2.35f, 5.1f, 2.62f }, { -4.1f, 4.5f, 4.3f }, 74.0f, true },
			{ { 13.0f, 11.0f, 3.5f }, { 2.0f, 5.0f, 1.0f }, 50.0f },
			{ { 6.6f, 5.0f, 1.95f }, { 1.6f, 4.5f, 1.6f }, 60.0f },
		};
		const Place& place = places[number];
		const glm::vec3 middle = m_House ? m_House.Root.GetComponent<Pillar::TransformComponent>().Position : glm::vec3(0.0f);
		m_Camera.Eye = middle + m_House.Turn * place.Eye;
		const glm::vec3 way = glm::normalize(m_House.Turn * (place.At - place.Eye));
		m_Camera.Yaw = std::atan2(way.x, -way.z);
		m_Camera.Pitch = std::asin(way.y);
		m_ViewAngle = place.Angle;
		m_HasTorch = place.HasTorch;
		m_TorchAim = place.Aim;
		m_Inside = m_House.IsInside(m_Camera.Eye) ? 1.0f : 0.0f;
		if (m_IsWalking)
			SetWalking(true);
	}

	std::unique_ptr<Pillar::PhysicsSystem> m_Physics;
	std::unique_ptr<Pillar::Scene> m_Scene;
	MatriarchStreet m_Street;
	HouseBody m_House;
	ScreenEffects m_Effects;
	DemoCamera m_Camera;
	Pillar::Entity m_Sun, m_Person, m_Torch, m_Spill, m_Bounce;
	std::vector<std::pair<Pillar::Entity, float>> m_StreetLamps;
	std::string m_Heard = "nothing";
	int m_NearDoor = -1, m_NearLamp = -1;
	glm::mat4 m_ToClip{ 1.0f };
	float m_ViewAngle = 62.0f, m_EyeHeight = 1.64f, m_Inside = 1.0f, m_SkyLight = 0.2f, m_SkyShare = 0.5f, m_Exposure = 2.1f, m_SpillStrength = 1.2f;
	glm::vec2 m_TorchAim{ 0.0f };
	bool m_IsWalking = false, m_HasTorch = false, m_ShowMarks = false, m_ShowStreet = true, m_AreAllOn = false, m_AreDoorsOpen = false;
};
