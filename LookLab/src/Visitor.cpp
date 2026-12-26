#include "Visitor.h"

#include "Film.h"
#include "Place.h"
#include "Stage.h"

#include "Pillar.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/Renderer/Projection.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <imgui.h>

#include <algorithm>
#include <cmath>

using namespace Pillar;

namespace
{
	constexpr float Tall = 1.75f, Low = 1.05f, Wide = 0.27f, EyeHeight = 1.62f, LowEyeHeight = 0.88f;
	const glm::vec3 Up(0.0f, 1.0f, 0.0f);
}

void Visitor::Load(Stage& stage, Place& place)
{
	m_Stage = &stage;
	m_Body = stage.Level.CreateEntity("You");
	auto collider = Collider3DComponent::Standing(Wide, Tall);
	collider.CategoryBits = Stage::PlayerBit;
	m_Body.AddComponent<Collider3DComponent>(collider);
	auto& walker = m_Body.AddComponent<CharacterComponent>();
	walker.Acceleration = 14.0f;
	walker.JumpHeight = 0.45f;
	walker.IsEnabled = false;
	m_Body.GetComponent<TransformComponent>().Position = { 0.0f, -50.0f, 0.0f };

	m_Torch = stage.Level.CreateEntity("Your torch");
	m_Torch.AddComponent<LampComponent>().ShadowStart = 0.35f;
	place.AddLamp("torch", m_Torch);
	m_Flies = true;
}

void Visitor::LetGo()
{
	if (m_HasMouse)
		Input::SetCursorMode(CursorMode::Normal);
	m_HasMouse = m_Holds = false;
}

void Visitor::PutAt(const glm::vec3& eye, const glm::vec3& target)
{
	const glm::vec3 way = glm::normalize(target - eye);
	PutAt(eye, std::atan2(way.x, -way.z), std::asin(std::clamp(way.y, -1.0f, 1.0f)));
}

void Visitor::PutAt(const glm::vec3& eye, float yaw, float pitch)
{
	m_Eye = eye;
	m_Yaw = yaw;
	m_Pitch = std::clamp(pitch, -1.55f, 1.55f);
	m_Beam = GetAhead();
	if (!m_Flies)
		SetFlying(false); // The body has to come along.
}

void Visitor::SetFlying(bool flies)
{
	m_Flies = flies;
	auto& walker = m_Body.GetComponent<CharacterComponent>();
	walker.IsEnabled = !flies;
	walker.Velocity = glm::vec3(0.0f);
	walker.Move = glm::vec3(0.0f);
	auto& transform = m_Body.GetComponent<TransformComponent>();
	if (flies)
	{
		transform.Position = { 0.0f, -50.0f, 0.0f }; // Nobody should bump into it.
		return;
	}
	const auto ground = m_Stage->Physics.Raycast(m_Eye, m_Eye - Up * 60.0f, Stage::GroundBit);
	transform.Position = ground ? ground.Point + Up * 0.02f : m_Eye - Up * EyeHeight;
	m_Settles = 3;
}

glm::vec3 Visitor::GetAhead() const
{
	return { std::sin(m_Yaw) * std::cos(m_Pitch), std::sin(m_Pitch), -std::cos(m_Yaw) * std::cos(m_Pitch) };
}

void Visitor::Turn()
{
	// A click into the picture takes the mouse until Tab gives it back. The right button takes it only while it is down.
	const bool isFree = !ImGui::GetIO().WantCaptureMouse;
	if (!m_HasMouse && isFree && Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_RIGHT))
	{
		m_HasMouse = m_Holds = true;
		Input::SetCursorMode(CursorMode::Locked);
		return;
	}
	if (m_Holds && !Input::IsMouseButtonDown(PIL_MOUSE_BUTTON_RIGHT))
		LetGo();
	if (Keys::JustPressed(PIL_KEY_TAB))
	{
		if (m_HasMouse)
			LetGo();
		else
		{
			m_HasMouse = true;
			Input::SetCursorMode(CursorMode::Locked);
			return;
		}
	}
	if (m_HasMouse)
	{
		const auto [x, y] = Input::GetMouseDelta();
		m_Yaw += x * 0.0022f;
		m_Pitch = std::clamp(m_Pitch - y * 0.0022f, -1.55f, 1.55f);
	}
}

void Visitor::Update(float dt)
{
	if (!m_Body)
		return;
	Turn();
	if (ImGui::GetIO().WantTextInput) // Somebody writes a name.
		return;
	const auto key = [](int positive, int negative) { return float(Keys::Down(positive)) - float(Keys::Down(negative)); };
	m_Yaw += key(PIL_KEY_RIGHT, PIL_KEY_LEFT) * 1.6f * dt;
	m_Pitch = std::clamp(m_Pitch + key(PIL_KEY_UP, PIL_KEY_DOWN) * 1.0f * dt, -1.55f, 1.55f);
	const bool isQuick = Keys::Down(PIL_KEY_LEFT_SHIFT);
	const glm::vec3 ahead(std::sin(m_Yaw), 0.0f, -std::cos(m_Yaw)), right(-ahead.z, 0.0f, ahead.x);
	if (m_Flies)
	{
		const float speed = Pace * (isQuick ? 12.0f : 3.0f) * (Keys::Down(PIL_KEY_LEFT_CONTROL) ? 0.25f : 1.0f);
		m_Eye += (GetAhead() * key(PIL_KEY_W, PIL_KEY_S) + right * key(PIL_KEY_D, PIL_KEY_A) + Up * key(PIL_KEY_E, PIL_KEY_Q)) * speed * dt;
		return;
	}
	auto& walker = m_Body.GetComponent<CharacterComponent>();
	const bool isLow = Keys::Down(PIL_KEY_LEFT_CONTROL) || !walker.HasRoom;
	auto& collider = m_Body.GetComponent<Collider3DComponent>();
	const auto standing = Collider3DComponent::Standing(Wide, isLow ? Low : Tall);
	collider.Height = standing.Height;
	collider.Offset = standing.Offset;
	m_Low += ((isLow ? 1.0f : 0.0f) - m_Low) * (1.0f - std::exp(-dt * 8.0f));
	glm::vec3 way = ahead * key(PIL_KEY_W, PIL_KEY_S) + right * key(PIL_KEY_D, PIL_KEY_A);
	if (const float length = glm::length(way); length > 1.0f)
		way /= length;
	walker.Move = way * (isLow ? 1.1f : isQuick ? 4.8f : 2.0f);
	if (Keys::JustPressed(PIL_KEY_SPACE))
		walker.Jump = true;
}

void Visitor::Follow(float dt)
{
	if (!m_Body)
		return;
	if (!m_Flies)
	{
		const auto& walker = m_Body.GetComponent<CharacterComponent>();
		const float speed = glm::length(glm::vec2(walker.Velocity.x, walker.Velocity.z)), stride = speed > 3.0f ? 1.15f : 0.76f;
		const bool walks = walker.IsOnGround && speed > 0.3f;
		m_Swing = std::clamp(m_Swing + (walks ? 4.0f : -4.0f) * dt, 0.0f, 1.0f);
		m_Walked = walks ? std::fmod(m_Walked + speed * dt, stride) : m_Walked;
		const float bob = std::sin(m_Walked / stride * glm::pi<float>()) * m_Swing * 0.022f;
		m_Eye = m_Body.GetComponent<TransformComponent>().Position + Up * (glm::mix(EyeHeight, LowEyeHeight, m_Low) + bob);
		m_Settles = std::max(m_Settles - 1, 0);
		if (m_Eye.y < -30.0f) // Through a hole in the ground
			SetFlying(true), m_Eye.y = 3.0f;
	}
	const glm::vec3 right(std::cos(m_Yaw), 0.0f, std::sin(m_Yaw));
	m_Beam = glm::normalize(glm::mix(m_Beam, GetAhead(), 1.0f - std::exp(-dt * 14.0f)));
	auto& torch = m_Torch.GetComponent<TransformComponent>();
	torch.Position = m_Eye + right * 0.18f - Up * 0.20f + GetAhead() * 0.05f;
	torch.Rotation = glm::quatLookAt(m_Beam, std::abs(m_Beam.y) > 0.999f ? glm::vec3(0.0f, 0.0f, 1.0f) : Up);
}

SceneView Visitor::GetView(float shape) const
{
	return { glm::lookAt(m_Eye, m_Eye + GetAhead(), Up), PerspectiveProjection(glm::radians(FieldOfView), shape, 0.04f) };
}
