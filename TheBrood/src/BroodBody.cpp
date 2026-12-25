#include "BroodBody.h"

#include "Stage.h"

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Utils/AssetManager.h"
#include "Pillar/Utils/Random.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_set>

using namespace Pillar;

float Bump(float t)
{
	const float s = std::sin(std::clamp(t, 0.0f, 1.0f) * glm::pi<float>());
	return s * s;
}

float Smooth(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

void BroodBody::Rest::Move(const glm::vec3& along) const
{
	if (Pillar::Entity bone = Entity)
		bone.GetComponent<TransformComponent>().Position = Position + Rotation * along;
}

void BroodBody::Rest::Turn(float angle, const glm::vec3& axis) const
{
	if (Pillar::Entity bone = Entity)
		bone.GetComponent<TransformComponent>().Rotation = Rotation * glm::angleAxis(angle, axis);
}

bool BroodBody::LoadModel(Scene& scene, const std::string& name, const glm::vec3& place, float yaw, float scale)
{
	const std::string file = AssetManager::GetAssetPath("models/" + name + "/" + name + ".prefab.json");
	Root = PrefabSerializer(&scene).DeserializeFromFile(file);
	if (!Root)
	{
		PIL_ERROR("Can't open {}. See Art/Brood/README.md for how it is made.", file);
		return false;
	}
	auto& transform = Root.GetComponent<TransformComponent>();
	transform.Position = place;
	transform.Rotation = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
	transform.Scale = glm::vec3(scale);
	for (Entity entity : scene.GetEntityAndDescendants(Root))
		m_Bones.emplace(entity.GetComponent<TagComponent>().Tag, entity);
	Body = Bone("Body");
	Head = Bone("Head");
	if (!Body || !Head)
		return false;
	m_BreathLeft = Remember("Breath.L");
	m_BreathRight = Remember("Breath.R");
	m_Jaw = Remember("Jaw");
	const char* lids[] = { "Lid.Upper.L", "Lid.Upper.R", "Lid.Lower.L", "Lid.Lower.R" };
	for (int i = 0; i < 4; ++i)
		m_Lids[i] = Remember(lids[i]);
	m_Breath = Random::Float(0.0f, 1.0f);
	// The head hangs from the end of the neck: its bone points down, and its back is the face.
	const glm::mat4 head = scene.ComputeWorldTransform(Head);
	const glm::vec3 eyes = GetEyes() - glm::vec3(head[3]);
	m_EyesDown = glm::dot(eyes, glm::normalize(glm::vec3(head[1])));
	m_EyesAhead = glm::dot(eyes, glm::normalize(glm::vec3(head[2])));
	return true;
}

namespace
{
	// Which way the top of a head points that looks this way
	glm::vec3 GetTop(const glm::vec3& way, float roll)
	{
		const glm::vec3 up = std::abs(way.y) < 0.999f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
		const glm::vec3 level = glm::normalize(up - way * glm::dot(way, up));
		return level * std::cos(roll) + glm::cross(way, level) * std::sin(roll);
	}
}

void BroodBody::AimEyes(const glm::vec3& target, float roll) const
{
	auto& neck = Neck();
	const glm::vec3 head = Root.GetScene()->GetWorldPosition(Head);
	neck.Looks = true;
	neck.LookAt = target;
	neck.LookFrom = glm::vec3(0.0f);
	neck.Roll = roll;
	for (int i = 0; i < 3; ++i) // The way depends a little on where that ends up.
		if (const glm::vec3 way = neck.LookAt - head; glm::length(way) > 0.1f)
			neck.LookAt = target + GetTop(glm::normalize(way), roll) * m_EyesDown;
}

void BroodBody::PlaceEyes(const glm::vec3& eyes, const glm::vec3& target, float roll) const
{
	auto& neck = Neck();
	const float distance = std::max(glm::distance(target, eyes), 0.01f);
	const glm::vec3 way = (target - eyes) / distance;
	neck.Looks = true;
	neck.LookAt = target + GetTop(way, roll) * m_EyesDown;
	neck.LookFrom = -way;
	neck.Distance = distance + m_EyesAhead;
	neck.Roll = roll;
}

void BroodBody::Show(bool visible) const
{
	for (Entity part : Root.GetScene()->GetEntityAndDescendants(Root))
		if (part.HasComponent<MeshRendererComponent>())
			part.GetComponent<MeshRendererComponent>().Visible = visible;
}

void BroodBody::PutAt(const glm::vec3& place, float yaw) const
{
	auto& transform = Entity(Root).GetComponent<TransformComponent>();
	transform.Position = place;
	transform.Rotation = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
}

Entity BroodBody::Bone(const std::string& name) const
{
	const auto found = m_Bones.find(name);
	if (found != m_Bones.end())
		return found->second;
	PIL_ERROR("There is no bone {}", name);
	return {};
}

BroodBody::Rest BroodBody::Remember(const std::string& name) const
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

void BroodBody::ShowPores(float scale, float strength) const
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
			data.DetailScale = scale;
			data.DetailStrength = strength;
			material->SetData(data);
		}
	}
}

void BroodBody::AddWalker(const Collider3DComponent& collider, float mass)
{
	Scene& scene = *Root.GetScene();
	Walker = scene.CreateEntity("Walker");
	scene.SetParent(Walker, Root, false);
	Walker.GetComponent<TransformComponent>().Position = glm::vec3((glm::inverse(scene.ComputeWorldTransform(Root)) * scene.ComputeWorldTransform(Body))[3]);
	scene.SetParent(Body, Walker, true);
	Walker.AddComponent<Collider3DComponent>(collider);
	Walker.AddComponent<Rigidbody3DComponent>().Mass = mass;
	Walker.AddComponent<CreatureComponent>();
}

Entity BroodBody::AddSole(const std::string& foot, float ahead)
{
	Scene& scene = *Root.GetScene();
	Entity bone = Bone(foot), sole = scene.CreateEntity(foot + ".Sole");
	const glm::mat4 fromModel = glm::inverse(scene.ComputeWorldTransform(Root)) * scene.ComputeWorldTransform(bone);
	glm::vec3 way = fromModel[1];
	way.y = 0.0f;
	glm::vec3 place = glm::vec3(fromModel[3]) + (glm::length(way) > 1e-3f ? glm::normalize(way) * ahead : glm::vec3(0.0f));
	place.y = 0.0f;
	scene.SetParent(sole, bone, false);
	// It stands upright, however the bone is turned.
	sole.GetComponent<TransformComponent>().SetFromMatrix(glm::inverse(fromModel) * glm::translate(glm::mat4(1.0f), place));
	m_Bones.emplace(foot + ".Sole", sole);
	Soles.push_back(sole);
	return sole;
}

LegComponent& BroodBody::AddLeg(const std::string& foot, float ahead, uint32_t parts, float thickness)
{
	auto& leg = AddSole(foot, ahead).AddComponent<LegComponent>();
	leg.Parts = parts;
	leg.FootParts = 1;
	leg.LiesFlat = true;
	leg.Thickness = thickness;
	return leg;
}

void BroodBody::AddSoft(const std::string& name, float firmness, float bounce, float limit, float down)
{
	if (Entity bone = Bone(name))
		bone.AddComponent<SoftComponent>(SoftComponent{ firmness, bounce, limit, { 0.0f, down, 0.0f } });
}

glm::vec3 BroodBody::GetForward() const
{
	Entity from = Walker ? Walker : Root;
	return glm::normalize(glm::vec3(glm::mat3(from.GetScene()->ComputeWorldTransform(from)) * glm::vec3(0.0f, 0.0f, -1.0f)));
}

glm::vec3 BroodBody::GetPlace() const
{
	Entity from = Walker ? Walker : Body;
	return from.GetScene()->GetWorldPosition(from);
}

glm::vec3 BroodBody::GetFace() const
{
	return glm::mix(GetEyes(), Root.GetScene()->GetWorldPosition(m_Jaw.Entity), 0.6f);
}

glm::vec3 BroodBody::GetEyes() const
{
	// The bones of the lids turn around the eyes.
	Scene& scene = *Root.GetScene();
	return (scene.GetWorldPosition(m_Lids[0].Entity) + scene.GetWorldPosition(m_Lids[1].Entity)) * 0.5f;
}

glm::vec3 BroodBody::GetEyesApart() const
{
	Scene& scene = *Root.GetScene();
	return (scene.GetWorldPosition(m_Lids[0].Entity) - scene.GetWorldPosition(m_Lids[1].Entity)) * 0.5f;
}

glm::vec3 BroodBody::GetGaze() const
{
	// The head hangs from the end of the neck, so its bone points down and its back is the face.
	return glm::normalize(glm::vec3(Root.GetScene()->ComputeWorldTransform(Head)[2]));
}

void BroodBody::TurnTo(const glm::vec3& way, float turnSpeed) const
{
	const glm::vec3 looks = GetForward();
	const float off = std::atan2(glm::cross(looks, way).y, glm::dot(looks, way));
	Walk().Move = glm::vec3(0.0f);
	Walk().Turn = std::abs(off) < 0.03f ? 0.0f : std::clamp(off * 1.5f, -turnSpeed, turnSpeed);
}

void BroodBody::Steer(glm::vec3 way, float speed, float turnSpeed) const
{
	auto& walk = Walk();
	way.y = 0.0f;
	const float length = glm::length(way);
	if (length < 1e-3f || speed <= 0.0f)
	{
		walk.Move = glm::vec3(0.0f);
		walk.Turn = 0.0f;
		return;
	}
	way /= length;
	const glm::vec3 looks = GetForward();
	const float off = std::atan2(glm::cross(looks, way).y, glm::dot(looks, way));
	walk.Turn = std::clamp(off * 2.0f * turnSpeed, -turnSpeed, turnSpeed);
	walk.Move = way * speed * std::max(std::cos(off), 0.2f); // Slower, until it looks where it goes
}

float BroodBody::UpdateFace(float dt, float sides)
{
	// Breathing: in quickly, out slowly, and a short rest before the next breath
	m_Breath = std::fmod(m_Breath + dt * BreathsPerMinute / 60.0f, 1.0f);
	const float breath = (m_Breath < 0.38f ? Smooth(m_Breath / 0.38f) : 1.0f - Smooth((m_Breath - 0.38f) / 0.50f)) * BreathDepth;
	// The bones of the sides point outwards along Y.
	m_BreathLeft.Move({ 0.0f, sides * breath, 0.0f });
	m_BreathRight.Move({ 0.0f, sides * breath, 0.0f });

	// Blinking. The upper lid does most of it.
	m_NextBlink -= dt;
	if (m_NextBlink < 0.0f)
	{
		m_NextBlink = Random::Float(3.5f, 11.0f);
		m_Blink = 1.0f;
	}
	m_Blink = std::max(m_Blink - dt / m_BlinkSeconds, 0.0f);
	const float closed = std::clamp(1.0f - EyesOpen * (1.0f - (m_Blink > 0.0f ? Bump(1.0f - m_Blink) : 0.0f)), 0.0f, 1.0f);
	for (int i = 0; i < 4; ++i)
		m_Lids[i].Turn(closed * (i < 2 ? m_LidUp : m_LidDown), { 1.0f, 0.0f, 0.0f });
	// They were modelled with their mouths a little open. Turning the jaw up closes it.
	m_Jaw.Turn(m_JawShut - MouthOpen * m_JawOpen, { 1.0f, 0.0f, 0.0f });
	return breath;
}
