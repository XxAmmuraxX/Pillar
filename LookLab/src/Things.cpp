#include "Things.h"

#include "ChildMind.h"
#include "MotherMind.h"
#include "Place.h"
#include "Stage.h"
#include "Visitor.h"

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Motion/FeetComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Utils/AssetManager.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

using namespace Pillar;
using nlohmann::json;

struct Things::Creature
{
	std::unique_ptr<ChildBody> Child;
	std::unique_ptr<ChildMind> ChildsMind;
	std::unique_ptr<MotherBody> Mother;
	std::unique_ptr<MotherMind> MothersMind;
};

const std::vector<Things::Kind>& Things::GetKinds()
{
	static const std::vector<Kind> kinds = {
		{ "Person", "Person", "1.75 m tall. For how large everything is, and for skin and cloth" },
		{ "Child", "Child", "One of the Matriarch's. It runs about." },
		{ "Matriarch", "Matriarch", "She needs a lot of room." },
		{ "Crate", "Crate", "Half a metre. It falls." },
		{ "Balls", "Four balls", "Grey, white and shiny, a mirror, and skin. They show what the light does without anything in the way." },
		{ "Colors", "Colour card", "White, grey and black, and six colours. For judging whether the light has a tint" },
		{ "Bulb", "Lamp", "Shines all around. Its settings are those of the lamps called bulb." },
		{ "Beam", "Spotlight", "Shines down from three metres, with shadows. Its settings are those of the lamps called beam." },
	};
	return kinds;
}

Things::Things(Stage& stage, Place& place) : m_Stage(stage), m_Place(place), m_People(&stage.Physics)
{
	m_Motions.OnAttach(&stage.Level);
	m_People.OnAttach(&stage.Level);
}

Things::~Things()
{
	m_All.clear();
	m_People.OnDetach();
	m_Motions.OnDetach();
}

AssetID Things::Paint(const glm::vec3& color, float roughness, float metallic)
{
	MaterialData data;
	data.BaseColor = glm::vec4(color, 1.0f);
	data.Roughness = roughness;
	data.Metallic = metallic;
	return AssetRegistry::Get().Add(Material::Create(data));
}

Entity Things::Shape(const char* name, AssetID mesh, AssetID material, const glm::vec3& place, const glm::vec3& size, Entity parent)
{
	Entity entity = m_Stage.Level.CreateEntity(name);
	if (parent)
		m_Stage.Level.SetParent(entity, parent, false);
	auto& transform = entity.GetComponent<TransformComponent>();
	transform.Position = place;
	transform.Scale = size;
	entity.AddComponent<MeshRendererComponent>(mesh, material);
	return entity;
}

bool Things::Put(const std::string& kind, const glm::vec3& place, float yaw)
{
	Scene& scene = m_Stage.Level;
	Thing thing{ kind, {}, place, yaw, {} };
	const glm::quat turned = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
	const auto stand = [&](const char* name) {
		Entity root = scene.CreateEntity(name);
		root.GetComponent<TransformComponent>().Position = place;
		root.GetComponent<TransformComponent>().Rotation = turned;
		return root;
	};
	if (kind == "Person")
	{
		thing.Root = PrefabSerializer(&scene).DeserializeFromFile(AssetManager::GetAssetPath("models/Person/Person.prefab.json"));
		if (!thing.Root)
			return false;
		thing.Root.AddComponent<FeetComponent>();
		thing.Root.GetComponent<TransformComponent>().Position = place;
		thing.Root.GetComponent<TransformComponent>().Rotation = turned;
	}
	else if (kind == "Child")
	{
		thing.Alive = std::make_shared<Creature>();
		thing.Alive->Child = std::make_unique<ChildBody>();
		if (!thing.Alive->Child->Load(scene, place, yaw))
			return false;
		thing.Alive->Child->Wake();
		thing.Alive->ChildsMind = std::make_unique<ChildMind>();
		thing.Alive->ChildsMind->Wake(m_Stage, *thing.Alive->Child, static_cast<uint32_t>(m_All.size() + 1));
		thing.Alive->ChildsMind->PlayAround(place, 3.0f);
		thing.Root = thing.Alive->Child->Root;
	}
	else if (kind == "Matriarch")
	{
		thing.Alive = std::make_shared<Creature>();
		thing.Alive->Mother = std::make_unique<MotherBody>();
		if (!thing.Alive->Mother->Load(scene, place, yaw))
			return false;
		thing.Alive->Mother->Wake();
		thing.Alive->MothersMind = std::make_unique<MotherMind>();
		thing.Alive->MothersMind->Wake(m_Stage, *thing.Alive->Mother);
		thing.Alive->MothersMind->Stand();
		thing.Root = thing.Alive->Mother->Root;
	}
	else if (kind == "Crate")
	{
		static const AssetID wood = Paint({ 0.55f, 0.42f, 0.29f }, 0.75f);
		thing.Root = Shape("Crate", BuiltinAssets::Cube, wood, place + glm::vec3(0.0f, 0.27f, 0.0f), glm::vec3(0.5f));
		thing.Root.GetComponent<TransformComponent>().Rotation = turned;
		auto& collider = thing.Root.AddComponent<Collider3DComponent>(Collider3DComponent::Box(glm::vec3(0.5f)));
		collider.CategoryBits = Stage::LooseBit;
		thing.Root.AddComponent<Rigidbody3DComponent>().Mass = 20.0f;
	}
	else if (kind == "Balls")
	{
		static const AssetID grey = Paint({ 0.461f, 0.461f, 0.461f }, 1.0f), shiny = Paint({ 0.85f, 0.85f, 0.85f }, 0.18f), mirror = Paint({ 0.95f, 0.95f, 0.95f }, 0.03f, 1.0f), stick = Paint({ 0.1f, 0.1f, 0.1f }, 0.6f);
		static const AssetID skin = [] {
			MaterialData data;
			data.BaseColor = { 0.80f, 0.60f, 0.50f, 1.0f };
			data.Roughness = 0.48f;
			data.Translucency = 0.8f;
			data.TranslucencyColor = { 0.85f, 0.32f, 0.22f };
			data.Thinness = 0.35f;
			return AssetRegistry::Get().Add(Material::Create(data));
		}();
		thing.Root = stand("Four balls");
		const AssetID all[] = { grey, shiny, mirror, skin };
		for (int i = 0; i < 4; ++i)
		{
			const float x = (static_cast<float>(i) - 1.5f) * 0.36f;
			Shape("Ball", BuiltinAssets::Sphere, all[i], { x, 1.25f, 0.0f }, glm::vec3(0.30f), thing.Root);
			Shape("Stick", BuiltinAssets::Cube, stick, { x, 0.55f, 0.0f }, { 0.015f, 1.10f, 0.015f }, thing.Root);
		}
	}
	else if (kind == "Colors")
	{
		thing.Root = stand("Colour card");
		static const std::vector<AssetID> paints = [&] {
			std::vector<AssetID> result;
			for (const glm::vec3& color : { glm::vec3(0.95f), glm::vec3(0.461f), glm::vec3(0.12f), glm::vec3(0.69f, 0.19f, 0.23f), glm::vec3(0.27f, 0.58f, 0.29f), glm::vec3(0.22f, 0.24f, 0.59f),
			                                glm::vec3(0.93f, 0.78f, 0.12f), glm::vec3(0.73f, 0.34f, 0.59f), glm::vec3(0.03f, 0.52f, 0.64f) })
				result.push_back(Paint(color, 0.9f));
			return result;
		}();
		static const AssetID board = Paint({ 0.05f, 0.05f, 0.05f }, 0.9f);
		Shape("Board", BuiltinAssets::Cube, board, { 0.0f, 1.30f, 0.0f }, { 0.66f, 0.66f, 0.02f }, thing.Root);
		Shape("Stick", BuiltinAssets::Cube, board, { 0.0f, 0.5f, 0.02f }, { 0.02f, 1.0f, 0.02f }, thing.Root);
		for (int i = 0; i < 9; ++i)
			Shape("Patch", BuiltinAssets::Cube, paints[i], { (i % 3 - 1) * 0.20f, 1.30f + (1 - i / 3) * 0.20f, -0.012f }, { 0.18f, 0.18f, 0.012f }, thing.Root);
	}
	else if (kind == "Bulb" || kind == "Beam")
	{
		const bool isBeam = kind == "Beam";
		static const AssetID glow = [] {
			MaterialData data;
			data.BaseColor = { 0.0f, 0.0f, 0.0f, 1.0f };
			data.Emissive = { 1.0f, 0.86f, 0.66f };
			data.EmissiveStrength = 6.0f;
			return AssetRegistry::Get().Add(Material::Create(data));
		}();
		thing.Root = Shape(isBeam ? "Spotlight" : "Lamp", BuiltinAssets::Sphere, glow, place + glm::vec3(0.0f, isBeam ? 2.8f : 1.6f, 0.0f), glm::vec3(0.07f));
		thing.Root.GetComponent<MeshRendererComponent>().CastsShadows = false;
		if (isBeam)
			thing.Root.GetComponent<TransformComponent>().Rotation = glm::angleAxis(-glm::half_pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f)); // Down
		thing.Root.AddComponent<LampComponent>();
		m_Place.AddLamp(isBeam ? "beam" : "bulb", thing.Root);
	}
	else
		return false;
	m_All.push_back(std::move(thing));
	return true;
}

bool Things::PutAhead(const std::string& kind, const Visitor& visitor)
{
	const bool isHuge = kind == "Matriarch";
	const glm::vec3 eye = visitor.GetEye(), way = visitor.GetAhead(), flat = glm::normalize(glm::vec3(way.x, 0.0f, way.z) + glm::vec3(1e-5f, 0.0f, 0.0f));
	const auto hit = m_Stage.Physics.Raycast(eye, eye + way * (isHuge ? 80.0f : 12.0f), Stage::GroundBit);
	glm::vec3 place = hit ? hit.Point - way * 0.35f : eye + way * 3.0f;
	if (isHuge && glm::length(glm::vec2(place.x - eye.x, place.z - eye.z)) < 22.0f)
		place = eye + flat * 22.0f;
	if (const auto ground = m_Stage.Physics.Raycast(place + glm::vec3(0.0f, 0.2f, 0.0f), place - glm::vec3(0.0f, 60.0f, 0.0f), Stage::GroundBit))
		place = ground.Point;
	return Put(kind, place, std::atan2(way.x, way.z)); // It looks at you.
}

int Things::Find(const Visitor& visitor) const
{
	int best = -1;
	float least = 0.35f; // In radians
	for (size_t i = 0; i < m_All.size(); ++i)
	{
		glm::vec3 middle = m_Stage.Level.GetWorldPosition(m_All[i].Root);
		if (m_All[i].Alive)
			middle = m_All[i].Alive->Mother ? m_All[i].Alive->Mother->GetPlace() : m_All[i].Alive->Child->GetPlace();
		else if (m_All[i].Kind == "Person" || m_All[i].Kind == "Balls" || m_All[i].Kind == "Colors")
			middle.y += 1.1f;
		const glm::vec3 way = middle - visitor.GetEye();
		const float angle = std::acos(std::clamp(glm::dot(glm::normalize(way), visitor.GetAhead()), -1.0f, 1.0f));
		if (angle < least)
			least = angle, best = static_cast<int>(i);
	}
	return best;
}

bool Things::Remove(const Visitor& visitor)
{
	if (m_All.empty())
		return false;
	const int found = Find(visitor);
	const auto thing = m_All.begin() + (found >= 0 ? found : static_cast<int>(m_All.size()) - 1);
	const bool isAlive = thing->Alive != nullptr;
	if (!isAlive)
	{
		m_Place.ForgetLamp(thing->Root);
		m_Stage.Level.DestroyEntity(thing->Root);
	}
	m_All.erase(thing);
	m_Held = -1;
	return isAlive;
}

void Things::Grab(const Visitor& visitor)
{
	if (m_Held >= 0)
	{
		m_Held = -1;
		return;
	}
	m_Held = Find(visitor);
	if (m_Held >= 0 && m_All[m_Held].Alive)
		m_Held = -1; // They come when they are called.
	if (m_Held >= 0)
		m_HeldAt = std::clamp(glm::distance(m_Stage.Level.GetWorldPosition(m_All[m_Held].Root), visitor.GetEye()), 0.8f, 20.0f);
}

void Things::Carry(const Visitor& visitor)
{
	if (m_Held < 0)
		return;
	Thing& thing = m_All[m_Held];
	glm::vec3 place = visitor.GetEye() + visitor.GetAhead() * m_HeldAt;
	const bool stands = thing.Kind != "Bulb" && thing.Kind != "Beam" && thing.Kind != "Crate";
	if (stands)
	{
		const auto hit = m_Stage.Physics.Raycast(visitor.GetEye(), visitor.GetEye() + visitor.GetAhead() * 20.0f, Stage::GroundBit);
		place = hit ? hit.Point : place;
		if (const auto ground = m_Stage.Physics.Raycast(place + glm::vec3(0.0f, 0.3f, 0.0f), place - glm::vec3(0.0f, 30.0f, 0.0f), Stage::GroundBit))
			place = ground.Point;
	}
	thing.Root.GetComponent<TransformComponent>().Position = place;
	if (thing.Kind == "Crate")
		m_Stage.Physics.SetLinearVelocity(thing.Root, glm::vec3(0.0f));
	thing.Place = place;
}

void Things::ComeHere(const glm::vec3& place)
{
	for (Thing& thing : m_All)
		if (thing.Alive && thing.Alive->Mother)
			thing.Alive->MothersMind->GoTo(place);
		else if (thing.Alive)
			thing.Alive->ChildsMind->PlayAround(place, 2.5f);
}

void Things::Update(float dt)
{
	m_People.OnUpdate(dt);
	for (Thing& thing : m_All)
		if (thing.Alive && thing.Alive->Mother)
		{
			thing.Alive->MothersMind->Update(dt);
			thing.Alive->Mother->Update(dt);
		}
		else if (thing.Alive)
		{
			thing.Alive->ChildsMind->Update(dt);
			thing.Alive->Child->Update(dt);
		}
}

void Things::Follow(float dt)
{
	m_Motions.OnUpdate(dt);
}

json Things::ToJson() const
{
	json list = json::array();
	for (const Thing& thing : m_All)
	{
		glm::vec3 place = thing.Place;
		if (thing.Alive)
		{
			place = thing.Alive->Mother ? thing.Alive->Mother->GetPlace() : thing.Alive->Child->GetPlace();
			place.y = thing.Place.y;
		}
		list.push_back({ { "kind", thing.Kind }, { "at", { place.x, place.y, place.z } }, { "yaw", thing.Yaw } });
	}
	return list;
}

void Things::FromJson(const json& list)
{
	if (!list.is_array())
		return;
	for (const json& one : list)
	{
		const json at = one.value("at", json::array());
		if (at.is_array() && at.size() == 3)
			Put(one.value("kind", std::string()), { at[0].get<float>(), at[1].get<float>(), at[2].get<float>() }, one.value("yaw", 0.0f));
	}
}
