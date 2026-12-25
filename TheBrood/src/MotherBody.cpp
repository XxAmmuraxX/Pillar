#include "MotherBody.h"

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Utils/AssetManager.h"
#include "Pillar/Utils/Random.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_set>

using namespace Pillar;

namespace {

	constexpr float kPi = 3.14159265f;

	// From 0 to 1 and back, slower in and out
	float Bump(float t)
	{
		const float s = std::sin(std::clamp(t, 0.0f, 1.0f) * kPi);
		return s * s;
	}

	float Smooth(float t)
	{
		t = std::clamp(t, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

}

bool MotherBody::Load(Scene& scene, const glm::vec3& place, float yaw)
{
	*this = {};
	const std::string file = AssetManager::GetAssetPath("models/Mother/Mother.prefab.json");
	Root = PrefabSerializer(&scene).DeserializeFromFile(file);
	if (!Root)
	{
		PIL_ERROR("Can't open {}. See Art/Brood/README.md for how it is made.", file);
		return false;
	}
	auto& transform = Root.GetComponent<TransformComponent>();
	transform.Position = place;
	transform.Rotation = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
	for (Entity entity : scene.GetEntityAndDescendants(Root))
		m_Bones.emplace(entity.GetComponent<TagComponent>().Tag, entity);
	Body = Bone("Body");
	if (!Body)
		return false;

	m_BreathLeft = Remember("Breath.L");
	m_BreathRight = Remember("Breath.R");
	m_Belly = Remember("Belly");
	m_Jaw = Remember("Jaw");
	const char* lids[] = { "Lid.Upper.L", "Lid.Upper.R", "Lid.Lower.L", "Lid.Lower.R" };
	for (int i = 0; i < 4; ++i)
		m_Lids[i] = Remember(lids[i]);
	for (int i = 1; m_Bones.count("Young" + std::to_string(i) + ".Body"); ++i)
	{
		const std::string name = "Young" + std::to_string(i) + ".";
		Young young;
		young.Body = Remember(name + "Body");
		young.Head = Remember(name + "Head");
		for (const char* side : { "L", "R" })
			for (int limb = 1; limb <= 3; ++limb)
				young.Limbs.push_back(Remember(name + "Limb." + side + std::to_string(limb)));
		young.Phase = Random::Float(0.0f, 6.28f);
		young.NextTwitch = Random::Float(0.5f, 4.0f);
		m_Young.push_back(young);
	}
	for (int i = 1; m_Bones.count("Push." + std::to_string(i)); ++i)
	{
		m_Pushes.push_back(Remember("Push." + std::to_string(i)));
		m_PushTimes.push_back({ 2.0f, Random::Float(2.0f, 9.0f) });
	}
	ShowPores();
	return true;
}

Entity MotherBody::Bone(const std::string& name) const
{
	const auto found = m_Bones.find(name);
	if (found != m_Bones.end())
		return found->second;
	PIL_ERROR("The Matriarch has no bone {}", name);
	return {};
}

MotherBody::Rest MotherBody::Remember(const std::string& name) const
{
	Rest rest;
	rest.Entity = Bone(name);
	if (rest.Entity)
	{
		const auto& transform = rest.Entity.GetComponent<TransformComponent>();
		rest.Position = transform.Position;
		rest.Rotation = transform.Rotation;
	}
	return rest;
}

// Skin seen from close by has pores. They are a small picture that repeats, on top of the large ones.
void MotherBody::ShowPores() const
{
	AssetRegistry& assets = AssetRegistry::Get();
	const AssetID pores = assets.FindByPath("models/Mother/Skin_Pores.png");
	if (!pores)
		return;
	std::unordered_set<AssetID> done;
	for (const auto& [name, entity] : m_Bones)
	{
		Entity part = entity;
		if (!part.HasComponent<MeshRendererComponent>())
			continue;
		for (const AssetID id : part.GetComponent<MeshRendererComponent>().MaterialIDs)
		{
			if (!done.insert(id).second)
				continue;
			const std::shared_ptr<Material> material = assets.GetMaterial(id);
			if (!material || !material->GetData().NormalTexture || material->GetData().Surface != MaterialSurface::Solid)
				continue;
			MaterialData data = material->GetData();
			data.DetailNormalTexture = pores;
			data.DetailScale = 90.0f;
			data.DetailStrength = 0.55f;
			material->SetData(data);
		}
	}
}

void MotherBody::Update(float dt)
{
	if (!Body)
		return;
	m_Time += dt;

	// Breathing: in quickly, out slowly, and a short rest before the next breath
	m_Breath = std::fmod(m_Breath + dt * BreathsPerMinute / 60.0f, 1.0f);
	const float breath = (m_Breath < 0.38f ? Smooth(m_Breath / 0.38f) : 1.0f - Smooth((m_Breath - 0.38f) / 0.50f)) * BreathDepth;
	const auto move = [](const Rest& rest, const glm::vec3& along) {
		if (Entity entity = rest.Entity)
			entity.GetComponent<TransformComponent>().Position = rest.Position + rest.Rotation * along;
	};
	const auto turn = [](const Rest& rest, float angle, const glm::vec3& axis) {
		if (Entity entity = rest.Entity)
			entity.GetComponent<TransformComponent>().Rotation = rest.Rotation * glm::angleAxis(angle, axis);
	};
	// The bones of her sides point outwards along Y.
	move(m_BreathLeft, { 0.0f, 0.13f * breath, 0.0f });
	move(m_BreathRight, { 0.0f, 0.17f * breath, 0.0f });
	move(m_Belly, { 0.0f, 0.06f * breath, 0.0f });

	// Blinking, slowly, the way big animals do. The upper lid does most of it.
	m_NextBlink -= dt;
	if (m_NextBlink < 0.0f)
	{
		m_NextBlink = Random::Float(3.5f, 11.0f);
		m_Blink = 1.0f;
	}
	m_Blink = std::max(m_Blink - dt / 0.55f, 0.0f);
	const float closed = std::clamp(1.0f - EyesOpen * (1.0f - Bump(1.0f - m_Blink) * (m_Blink > 0.0f ? 1.0f : 0.0f)), 0.0f, 1.0f);
	for (int i = 0; i < 4; ++i)
		turn(m_Lids[i], closed * (i < 2 ? -0.95f : 0.42f), { 1.0f, 0.0f, 0.0f });
	// She was modelled with her mouth a little open. Turning the jaw up closes it.
	turn(m_Jaw, 0.070f - MouthOpen * 0.64f, { 1.0f, 0.0f, 0.0f });

	// The young float, and twitch now and then.
	for (Young& young : m_Young)
	{
		young.NextTwitch -= dt * YoungRestless;
		if (young.NextTwitch < 0.0f)
		{
			young.NextTwitch = Random::Float(1.2f, 7.0f);
			young.Twitch = 1.0f;
		}
		young.Twitch = std::max(young.Twitch - dt * 1.6f, 0.0f);
		const float slow = m_Time * 0.5f + young.Phase, kick = Bump(young.Twitch);
		turn(young.Body, 0.16f * std::sin(slow) + 0.10f * kick, { 1.0f, 0.0f, 0.0f });
		turn(young.Head, 0.12f * std::sin(slow * 1.3f + 1.0f) - 0.22f * kick, { 1.0f, 0.0f, 0.0f });
		for (size_t i = 0; i < young.Limbs.size(); ++i)
			turn(young.Limbs[i], 0.14f * std::sin(slow * 1.7f + 1.3f * i) + 0.5f * kick * std::sin(2.1f * i + young.Phase), { 0.0f, 0.0f, 1.0f });
	}
	// Something presses against the membrane from the inside.
	for (size_t i = 0; i < m_Pushes.size(); ++i)
	{
		glm::vec2& time = m_PushTimes[i];
		time.y -= dt * YoungRestless;
		if (time.y < 0.0f)
			time = { 0.0f, Random::Float(5.0f, 16.0f) };
		time.x += dt / 1.8f;
		const float out = time.x < 1.0f ? Bump(time.x) * (0.82f + 0.18f * std::sin(time.x * 40.0f)) : 0.0f;
		move(m_Pushes[i], { 0.0f, 0.34f * out, 0.0f });
	}
}
