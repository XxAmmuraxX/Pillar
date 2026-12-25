#include "Birth.h"

#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/Logger.h"
#include "Pillar/Utils/AssetManager.h"
#include "Pillar/Utils/Random.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include <algorithm>
#include <cmath>

using namespace Pillar;

namespace
{
	constexpr float BagHeight = 2.5f, BagMiddle = 1.25f;
}

bool Birth::Load(Stage& stage, MotherBody& mother, float childSize)
{
	*this = {};
	m_Stage = &stage;
	m_Mother = &mother;
	const std::string file = AssetManager::GetAssetPath("models/Sac/Sac.prefab.json");
	m_Root = PrefabSerializer(&stage.Level).DeserializeFromFile(file);
	if (!m_Root)
	{
		PIL_ERROR("Can't open {}. See Art/Brood/README.md for how it is made.", file);
		return false;
	}
	for (Entity part : stage.Level.GetEntityAndDescendants(m_Root))
	{
		const std::string& name = part.GetComponent<TagComponent>().Tag;
		if (part.HasComponent<MeshRendererComponent>())
			m_Meshes.push_back(part);
		else if (name == "Sac.Middle")
			m_Middle = part;
		else if (name == "Sac.Top")
			m_Top = part;
		else if (name == "Sac.Low")
			m_Low = part;
		else if (name == "Rag")
			m_Rag = part;
		else if (name == "Pool")
			m_Pool = part;
		else if (name.rfind("Cord.", 0) == 0)
			m_Cord[std::clamp(name.back() - '1', 0, 7)] = part;
	}
	for (const char* mesh : { "Sac Skin", "Sac Cord", "Sac Rag", "Sac Pool" })
		Show(mesh, false);
	m_Light = stage.Level.CreateEntity("Light in the bag");
	auto& lamp = m_Light.AddComponent<LampComponent>();
	lamp.Color = { 1.0f, 0.60f, 0.24f };
	lamp.Intensity = 0.0f;
	lamp.Range = 11.0f;
	lamp.Size = 0.9f;
	if (!Child.Load(stage.Level, glm::vec3(0.0f), 0.0f, childSize))
		return false;
	Child.Show(false);
	return true;
}

void Birth::Show(const char* mesh, bool visible)
{
	for (Entity part : m_Meshes)
		if (part.GetComponent<TagComponent>().Tag == mesh)
			part.GetComponent<MeshRendererComponent>().Visible = visible;
}

glm::vec3 Birth::GetLip() const
{
	return m_Stage->Level.GetWorldPosition(m_Mother->Bone("Lip"));
}

void Birth::Begin()
{
	if (!m_Root || m_Part != Part::Waits)
		return;
	const glm::vec3 lip = GetLip();
	m_LastLip = { lip.x, lip.z };
	// Her small arms carry it a little to the front and away from her belly, where there is room for it.
	const glm::vec3 ahead = m_Mother->GetForward(), left(ahead.z, 0.0f, -ahead.x), there = lip + ahead * 2.9f + left * 2.5f;
	const auto ground = m_Stage->Physics.Raycast(there, there - glm::vec3(0.0f, 30.0f, 0.0f), Stage::GroundBit);
	m_Ground = ground ? ground.Point : glm::vec3(there.x, 0.0f, there.z);
	Show("Sac Skin", true);
	Show("Sac Cord", true);
	Next(Part::Comes);
}

void Birth::Tear()
{
	if (m_Part != Part::Hangs)
		return;
	Next(Part::Lies);
	Show("Sac Rag", true);
	Show("Sac Pool", true);
	m_Mother->HideYoung(0);
	// It stands in the bag for a moment, and then nothing holds it any more.
	Child.PutAt(glm::vec3(m_Place.x, m_Ground.y, m_Place.z), std::atan2(-m_Mother->GetForward().x, -m_Mother->GetForward().z));
	Child.Show(true);
	Child.Wake();
	Child.Walk().IsLimp = true;
	Child.EyesOpen = 0.0f;
	auto& sounds = m_Stage->Sounds;
	sounds.Play("membrane_tear", m_Place, { 1.0f, 1.0f, 60.0f });
	sounds.Play("birth_fluid", m_Ground, { 0.9f, 1.0f, 50.0f });
	sounds.Play("wet_drop", m_Ground, { 1.0f, 0.9f, 60.0f });
}

void Birth::PlaceCord(const glm::vec3& low, const glm::vec3& high)
{
	const glm::vec3 way = high - low;
	const float length = glm::length(way), slack = 0.10f * length;
	const glm::vec3 side = glm::normalize(glm::vec3(way.z, 0.0f, -way.x) + glm::vec3(0.3f, 0.0f, 0.1f));
	const auto at = [&](float t) { return low + way * t + side * (slack * std::sin(t * glm::pi<float>()) * (1.0f - 0.6f * t)); };
	for (size_t i = 0; i < m_Cord.size(); ++i)
	{
		const float t = static_cast<float>(i) / m_Cord.size(), next = static_cast<float>(i + 1) / m_Cord.size();
		const glm::vec3 from = at(t), along = at(next) - from;
		const float piece = std::max(glm::length(along), 1e-3f);
		auto& bone = m_Cord[i].GetComponent<TransformComponent>();
		bone.Position = from;
		bone.Rotation = glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f), along / piece);
		bone.Scale = { 1.0f, piece / 0.5f, 1.0f };
	}
}

void Birth::Update(float dt)
{
	if (!m_Root || m_Part == Part::Waits)
		return;
	m_Time += dt;
	const glm::vec3 lip = GetLip();
	m_Effort = 0.0f;
	float size = 1.0f, flat = 0.0f, glow = 1.0f;

	// It hangs like a heavy bag, and swings after her.
	const glm::vec2 now(lip.x, lip.z), moved = now - m_LastLip;
	m_LastLip = now;
	const float high = std::max(lip.y - m_Place.y, 0.5f), pull = 9.81f / high;
	m_SwingSpeed += (-m_Swing * pull - m_SwingSpeed * 0.7f) * dt;
	m_Swing = glm::clamp(m_Swing + m_SwingSpeed * dt - moved * 0.8f, -0.8f, 0.8f);

	if (m_Part == Part::Comes)
	{
		// Three times she presses, and rests. Each time a bit more of it comes out.
		constexpr float each = 4.2f;
		const float turn = std::min(m_Time / each, 3.0f), whole = std::floor(turn), part = turn - whole;
		m_Out = std::min((whole + Smooth((part - 0.15f) / 0.6f)) / 3.0f, 1.0f);
		m_Effort = Bump((part - 0.05f) / 0.8f);
		size = glm::mix(0.34f, 1.0f, Smooth(m_Out * 1.15f));
		if (m_Time > 3.0f * each)
			Next(Part::Hangs);
	}
	if (m_Part == Part::Hangs)
		m_Out = 1.0f;

	if (m_Part != Part::Lies)
	{
		// The bag's lowest point goes from inside of her to the ground.
		const float inside = lip.y - 0.35f * BagHeight * size, down = m_Ground.y + 0.02f;
		const float low = glm::mix(inside, down, Smooth(m_Out)), onGround = Smooth(1.0f - (low - down) / 0.3f);
		m_Swing *= 1.0f - onGround * std::min(dt * 3.0f, 1.0f);
		const glm::vec2 carried = glm::mix(glm::vec2(lip.x, lip.z), glm::vec2(m_Ground.x, m_Ground.z), Smooth(m_Out * 1.1f - 0.1f));
		const glm::vec3 foot(carried.x + m_Swing.x, low, carried.y + m_Swing.y);
		m_Size = size;
		m_Place = foot + glm::vec3(0.0f, BagMiddle * size, 0.0f);

		// What is in it is alive.
		m_NextKick -= dt;
		if (m_NextKick < 0.0f)
			m_NextKick = Random::Float(0.6f, 2.6f), m_Kick = 1.0f;
		m_Kick = std::max(m_Kick - dt * 1.7f, 0.0f);
		const float kick = Bump(m_Kick), breath = std::sin(m_Time * 1.7f);
		auto& middle = m_Middle.GetComponent<TransformComponent>();
		middle.Position = m_Place;
		const glm::vec3 up = glm::normalize(glm::mix(lip - m_Place, glm::vec3(0.0f, 1.0f, 0.0f), 0.75f * onGround) + glm::vec3(0.0f, 1.0f, 0.0f));
		middle.Rotation = glm::rotation(glm::vec3(0.0f, 1.0f, 0.0f), up);
		// Standing on the ground, it sags and gets wider.
		const float sag = 0.12f * onGround;
		middle.Scale = size * glm::vec3(1.0f + sag + 0.02f * breath + 0.05f * kick, 1.0f - sag, 1.0f + sag - 0.02f * breath - 0.03f * kick);
		m_Low.GetComponent<TransformComponent>().Scale = glm::vec3(1.0f + 0.10f * onGround, 1.0f, 1.0f + 0.10f * onGround);
		m_Mother->CarryYoung(0, m_Place - glm::vec3(0.0f, 0.10f * size, 0.0f), glm::angleAxis(0.5f * std::sin(m_Time * 0.6f) + 0.5f * kick, glm::vec3(0.0f, 1.0f, 0.0f)), Smooth(m_Time * 0.7f + (m_Part == Part::Hangs ? 1.0f : 0.0f)), glm::mix(1.0f, 1.35f, Smooth(m_Out)));
		PlaceCord(m_Place + up * (BagMiddle * size * (1.0f - sag) - 0.05f), lip + glm::vec3(0.0f, 0.4f, 0.0f));
		glow = Smooth(m_Out * 2.0f) * (0.9f + 0.12f * breath);
	}
	else
	{
		// Everything goes at once.
		flat = Smooth(m_Time / 0.45f);
		auto& middle = m_Middle.GetComponent<TransformComponent>();
		middle.Scale = glm::vec3(1.0f + 0.5f * flat, std::max(1.0f - flat, 0.02f), 1.0f + 0.5f * flat);
		middle.Position = glm::vec3(m_Place.x, m_Ground.y + BagMiddle * std::max(1.0f - flat, 0.03f), m_Place.z);
		if (flat >= 1.0f)
			Show("Sac Skin", false);
		const float spread = 1.0f - std::exp(-m_Time * 3.2f), flows = 1.0f - std::exp(-m_Time * 0.9f);
		const glm::vec3 below(m_Place.x, m_Ground.y, m_Place.z);
		m_Rag.GetComponent<TransformComponent>().Position = below + glm::vec3(0.0f, 0.012f, 0.0f);
		m_Rag.GetComponent<TransformComponent>().Scale = glm::vec3(0.35f + 0.65f * spread, 1.0f + 5.0f * (1.0f - spread), 0.35f + 0.65f * spread);
		m_Pool.GetComponent<TransformComponent>().Position = below + glm::vec3(0.0f, 0.006f, 0.0f);
		m_Pool.GetComponent<TransformComponent>().Scale = glm::vec3(0.15f + 0.85f * flows, 1.0f, 0.15f + 0.85f * flows);
		// The cord still holds on to it for a while. Then it slips back into her.
		m_Loose = Smooth((m_Time - 7.0f) / 1.4f);
		if (m_Loose < 1.0f)
			PlaceCord(glm::mix(m_Stage->Level.GetWorldPosition(Child.Bone("Cord.1")), lip, m_Loose), lip + glm::vec3(0.0f, 0.4f, 0.0f));
		else
			Show("Sac Cord", false);
		glow = std::exp(-m_Time * 1.3f);
	}
	m_Light.GetComponent<TransformComponent>().Position = m_Place;
	m_Light.GetComponent<LampComponent>().Intensity = 13.0f * glow;
}
