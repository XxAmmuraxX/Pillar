#include "Player.h"

#include "BroodBody.h"
#include "Film.h"

#include "Pillar.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Creatures/BodyPartComponents.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/Renderer/Projection.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

using namespace Pillar;

namespace
{
	constexpr float Tall = 1.75f, Low = 1.05f, Wide = 0.27f;
}

void Player::Load(Stage& stage, const glm::vec3& feet, float yaw)
{
	*this = {};
	m_Stage = &stage;
	m_Body = stage.Level.CreateEntity("Player");
	auto collider = Collider3DComponent::Standing(Wide, Tall);
	collider.CategoryBits = Stage::PlayerBit;
	m_Body.AddComponent<Collider3DComponent>(collider);
	auto& walker = m_Body.AddComponent<CharacterComponent>();
	walker.Acceleration = 14.0f;
	walker.JumpHeight = 0.45f;
	walker.Strength = 350.0f;

	m_Torch = stage.Level.CreateEntity("Torch");
	auto& lamp = m_Torch.AddComponent<LampComponent>();
	lamp.Shape = LampShape::Spot;
	lamp.Color = { 1.0f, 0.90f, 0.72f };
	lamp.Intensity = 0.0f;
	lamp.Range = 34.0f;
	lamp.InnerAngle = 0.13f;
	lamp.OuterAngle = 0.44f;
	lamp.Size = 0.5f;
	lamp.CastsShadows = true;
	lamp.ShadowStart = 0.35f;
	const LampComponent torch = lamp; // Adding another one moves it.
	// The glass spreads a little of the light to all sides, and walls throw some of it back.
	m_SideLight = stage.Level.CreateEntity("Torch, to the sides");
	auto& side = m_SideLight.AddComponent<LampComponent>(torch);
	side.InnerAngle = 0.35f;
	side.OuterAngle = 1.25f;
	side.Range = 7.0f;
	side.CastsShadows = false;
	m_Bounce = stage.Level.CreateEntity("Torch, from the wall");
	auto& bounce = m_Bounce.AddComponent<LampComponent>(torch);
	bounce.Shape = LampShape::Point;
	bounce.Range = 4.5f;
	bounce.Size = 0.8f;
	bounce.CastsShadows = false;
	PutAt(feet, yaw);
}

void Player::PutBody(const glm::vec3& feet)
{
	m_Body.GetComponent<TransformComponent>().Position = feet;
}

void Player::PutAt(const glm::vec3& feet, float yaw, float eyeHeight)
{
	PutBody(feet);
	if (eyeHeight > 0.0f)
		m_EyeHeight = eyeHeight;
	m_Eyes = feet + glm::vec3(0.0f, m_EyeHeight, 0.0f);
	m_Yaw = yaw;
	m_Pitch = 0.0f;
	m_Beam = GetAhead();
}

void Player::LookTo(const glm::vec3& place, float share)
{
	const glm::vec3 way = glm::normalize(place - m_Eyes);
	share = std::clamp(share, 0.0f, 1.0f);
	m_Yaw += std::remainder(std::atan2(way.x, -way.z) - m_Yaw, glm::two_pi<float>()) * share;
	m_Pitch += (std::asin(std::clamp(way.y, -1.0f, 1.0f)) - m_Pitch) * share;
}

glm::vec3 Player::GetVelocity() const
{
	return m_Body && HasHands ? Entity(m_Body).GetComponent<CharacterComponent>().Velocity : glm::vec3(0.0f);
}

glm::vec3 Player::GetFeet() const
{
	return m_Body ? Entity(m_Body).GetComponent<TransformComponent>().Position : glm::vec3(0.0f);
}

glm::vec3 Player::GetAhead() const
{
	return { std::sin(m_Yaw) * std::cos(m_Pitch), std::sin(m_Pitch), -std::cos(m_Yaw) * std::cos(m_Pitch) };
}

void Player::Update(float dt)
{
	if (!m_Body)
		return;
	m_Time += dt;
	m_Quiet += dt;
	auto& walker = m_Body.GetComponent<CharacterComponent>();
	walker.IsEnabled = HasHands;
	if (Input::GetCursorMode() == CursorMode::Locked)
	{
		const auto [x, y] = Input::GetMouseDelta();
		m_Yaw += x * 0.0022f;
		m_Pitch -= y * 0.0022f;
	}
	const auto key = [](int positive, int negative) { return float(Keys::Down(positive)) - float(Keys::Down(negative)); };
	m_Yaw += key(PIL_KEY_RIGHT, PIL_KEY_LEFT) * 1.8f * dt;
	m_Pitch = std::clamp(m_Pitch + key(PIL_KEY_UP, PIL_KEY_DOWN) * 1.2f * dt, -1.45f, 1.45f);
	if (!HasHands)
	{
		if (Turns > 0.0f)
		{
			const float yaw = std::atan2(Toward.x, -Toward.z), pitch = std::asin(std::clamp(Toward.y, -1.0f, 1.0f));
			m_Yaw = yaw + std::clamp(std::remainder(m_Yaw - yaw, glm::two_pi<float>()), -Turns, Turns);
			m_Pitch = std::clamp(m_Pitch, pitch - Turns * 0.7f, pitch + Turns * 0.7f);
		}
		return;
	}

	if (HasTorch && (Keys::JustPressed(PIL_KEY_T) || Input::IsMouseButtonJustPressed(PIL_MOUSE_BUTTON_RIGHT)))
	{
		m_HasLight = !m_HasLight;
		m_Stage->Sounds.PlayInside("torch_click", 0.5f);
		Write(m_HasLight ? Deed::LightOn : Deed::LightOff);
	}
	if (Keys::JustPressed(PIL_KEY_G))
		Cough();

	const bool wasLow = m_WantsLow;
	m_WantsLow = Keys::Down(PIL_KEY_LEFT_CONTROL) || Keys::Down(PIL_KEY_C);
	if (m_WantsLow != wasLow)
	{
		Write(m_WantsLow ? Deed::Crouches : Deed::Rises);
		m_Stage->Sounds.PlayInside("player_cloth", 0.25f);
	}
	const bool isLow = m_WantsLow || !walker.HasRoom; // Something may be above it.
	auto& collider = m_Body.GetComponent<Collider3DComponent>();
	const auto standing = Collider3DComponent::Standing(Wide, isLow ? Low : Tall);
	collider.Height = standing.Height;
	collider.Offset = standing.Offset;
	m_Crouch += ((isLow ? 1.0f : 0.0f) - m_Crouch) * (1.0f - std::exp(-dt * 7.0f));

	const glm::vec3 ahead(std::sin(m_Yaw), 0.0f, -std::cos(m_Yaw)), right(-ahead.z, 0.0f, ahead.x);
	glm::vec3 way = IsFree ? ahead * key(PIL_KEY_W, PIL_KEY_S) + right * key(PIL_KEY_D, PIL_KEY_A) : glm::vec3(0.0f);
	const float length = glm::length(way);
	if (length > 1.0f)
		way /= length;
	const bool runs = Keys::Down(PIL_KEY_LEFT_SHIFT) && !isLow && length > 0.0f && glm::dot(way, ahead) > 0.3f && m_Breath < 1.0f;
	if (runs && !m_WasRunning)
		Write(Deed::Runs);
	m_WasRunning = runs;
	m_Breath = std::clamp(m_Breath + (runs ? dt / 9.0f : -dt / 12.0f), 0.0f, 1.2f);
	walker.Move = way * (runs ? 5.2f : isLow ? 1.1f : 2.2f);
	if (IsFree && Keys::JustPressed(PIL_KEY_SPACE) && !isLow)
	{
		walker.Jump = true;
		Write(Deed::Jumps);
	}

	// Around a corner, but not through a wall
	float lean = key(PIL_KEY_E, PIL_KEY_Q);
	if (lean != 0.0f)
		if (const auto wall = m_Stage->Physics.Raycast(GetFeet() + glm::vec3(0.0f, m_EyeHeight, 0.0f), GetFeet() + glm::vec3(0.0f, m_EyeHeight, 0.0f) + right * lean * 0.75f, Stage::GroundBit))
			lean *= std::max(wall.Distance - 0.25f, 0.0f) / 0.5f;
	m_Lean += (std::clamp(lean, -1.0f, 1.0f) - m_Lean) * (1.0f - std::exp(-dt * 6.0f));
}

void Player::Follow(float dt)
{
	if (!m_Body)
		return;
	const auto& walker = m_Body.GetComponent<CharacterComponent>();
	const glm::vec3 right(std::cos(m_Yaw), 0.0f, std::sin(m_Yaw));
	const glm::vec2 speed(walker.Velocity.x, walker.Velocity.z);
	m_Speed = HasHands ? glm::length(speed) : 0.0f;
	const float height = glm::mix(s_Standing, s_Crouching, m_Crouch);
	m_EyeHeight += (height - m_EyeHeight) * (1.0f - std::exp(-dt * 9.0f));

	// The head goes up and down with the steps, and a little from side to side.
	const float stride = m_Crouch > 0.5f ? 0.55f : m_Speed > 3.5f ? 1.15f : 0.76f;
	if (walker.IsOnGround && m_Speed > 0.3f && HasHands)
	{
		m_Swing = std::min(m_Swing + dt * 4.0f, 1.0f);
		m_Walked += m_Speed * dt;
		if (m_Walked > stride)
		{
			m_Walked -= stride;
			Step();
		}
	}
	else
		m_Swing = std::max(m_Swing - dt * 4.0f, 0.0f);
	const float phase = m_Walked / stride * glm::pi<float>();
	const float bob = std::sin(phase) * m_Swing * (m_Speed > 3.5f ? 0.055f : 0.028f);

	const auto tremble = [&](float rate, float shift) { return std::sin(m_Time * rate + shift) * std::sin(m_Time * rate * 0.73f + shift * 2.1f); };

	const glm::vec3 feet = GetFeet();
	m_Eyes = HasHands ? feet + glm::vec3(0.0f, m_EyeHeight + bob, 0.0f) + right * (m_Lean * 0.45f) : Carried;

	// The torch is in the right hand. It follows a moment later, and shakes when you are afraid.
	const glm::vec3 looks = GetAhead();
	m_Beam = glm::normalize(glm::mix(m_Beam, looks, 1.0f - std::exp(-dt * 11.0f)));
	const glm::vec3 beam = glm::normalize(m_Beam + right * (tremble(9.0f, 0.0f) * 0.02f * Fear + bob * 0.25f) + glm::vec3(0.0f, tremble(11.0f, 0.8f) * 0.02f * Fear + bob * 0.4f, 0.0f));
	auto& torch = m_Torch.GetComponent<TransformComponent>();
	torch.Position = m_Eyes + right * 0.20f - glm::vec3(0.0f, 0.24f, 0.0f) + looks * 0.05f;
	torch.Rotation = glm::quatLookAt(beam, glm::vec3(0.0f, 1.0f, 0.0f));
	// In a room it would blind you. Your eyes get used to it.
	const float inside = m_Stage->GetInside(), quickly = 1.0f - std::exp(-dt * 30.0f);
	const auto glow = [&](Entity light, float strength) {
		auto& lamp = light.GetComponent<LampComponent>();
		lamp.Intensity += ((m_HasLight ? strength : 0.0f) - lamp.Intensity) * quickly;
	};
	// Pale skin close by throws a lot more of it back than an old wallpaper does.
	float nearest = 100.0f;
	const auto shinesOn = [&](entt::entity part, float size) {
		const glm::vec3 way = m_Stage->Level.GetWorldPosition(part) - torch.Position;
		if (const float away = glm::length(way); glm::dot(way, looks) > 0.82f * away)
			nearest = std::min(nearest, std::max(away - size, 0.4f));
	};
	if (m_HasLight && inside > 0.01f)
	{
		for (const entt::entity head : m_Stage->Level.GetRegistry().view<NeckComponent>())
			shinesOn(head, 0.2f);
		for (const entt::entity body : m_Stage->Level.GetRegistry().view<CreatureComponent>())
			shinesOn(body, 0.6f);
	}
	m_Blinded += (std::clamp(nearest * nearest / 65.0f, 0.03f, 1.0f) - m_Blinded) * (1.0f - std::exp(-dt * 6.0f));
	const float used = glm::mix(1.0f, m_Blinded, inside);
	glow(m_Torch, glm::mix(95.0f, 9.0f, inside) * used);
	auto& side = m_SideLight.GetComponent<TransformComponent>();
	side.Position = torch.Position;
	side.Rotation = torch.Rotation;
	glow(m_SideLight, 1.2f * inside * used);
	const auto wall = m_HasLight && inside > 0.01f ? m_Stage->Physics.Raycast(torch.Position, torch.Position + beam * 12.0f, Stage::GroundBit | HouseBody::DoorBit) : RaycastHit();
	if (wall)
		m_Bounce.GetComponent<TransformComponent>().Position = wall.Point - beam * std::min(0.45f, wall.Distance * 0.5f);
	glow(m_Bounce, wall ? inside * 1.1f / (1.0f + 0.10f * wall.Distance * wall.Distance) : 0.0f);

	// Breath and heart
	const float tired = std::clamp((m_Breath - 0.45f) / 0.55f, 0.0f, 1.0f), scared = std::max(tired, std::clamp((Fear - 0.35f) / 0.5f, 0.0f, 1.0f));
	if (scared > 0.05f)
		m_Stage->Sounds.KeepInside("player_breath_scared", 0.30f * scared, 0.95f + 0.1f * scared);
	if (scared < 0.6f && m_Quiet > 3.0f)
		m_Stage->Sounds.KeepInside("player_breath_calm", 0.10f * (1.0f - scared));
	if (Fear > 0.3f)
		m_Stage->Sounds.KeepInside("heartbeat", 0.55f * (Fear - 0.3f) / 0.7f, 0.85f + 0.4f * Fear);
}

void Player::Step()
{
	const glm::vec3 feet = GetFeet();
	const bool isInside = m_Stage->IsInside(feet), isGrass = !isInside && std::abs(feet.x) > 10.8f;
	const float hurry = m_Speed > 3.5f ? 1.0f : m_Crouch > 0.5f ? 0.0f : 0.45f;
	m_Stage->Sounds.PlayInside(isInside ? "player_step_wood" : isGrass ? "player_step_grass" : "player_step_street", 0.10f + 0.34f * hurry, 0.94f + 0.10f * hurry);
	if (hurry > 0.8f)
		m_Stage->Sounds.PlayInside("player_cloth", 0.10f);
	// How far others can hear it
	m_Stage->MakeNoise(feet, (hurry > 0.8f ? 18.0f : hurry > 0.0f ? 6.0f : 1.5f) * (isGrass ? 0.7f : 1.0f), Noise::Kind::Step);
	m_Quiet = 0.0f;
}

void Player::Cough()
{
	m_Stage->Sounds.PlayInside("player_cough", 0.6f);
	m_Stage->MakeNoise(m_Eyes, 25.0f, Noise::Kind::Voice);
	Write(Deed::Coughs);
}

SceneView Player::GetView() const
{
	const float shape = static_cast<float>(Renderer::GetFrameWidth()) / std::max(Renderer::GetFrameHeight(), 1u);
	const float roll = m_Lean * 0.16f;
	const glm::vec3 ahead = GetAhead(), right(std::cos(m_Yaw), 0.0f, std::sin(m_Yaw));
	const glm::vec3 up = glm::normalize(glm::cross(right, ahead) + right * std::tan(roll));
	return { glm::lookAt(m_Eyes, m_Eyes + ahead, up), PerspectiveProjection(glm::radians(66.0f), shape, 0.05f) };
}
