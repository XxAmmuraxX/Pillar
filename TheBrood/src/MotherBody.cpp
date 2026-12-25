#include "MotherBody.h"

#include "Stage.h"

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/Utils/Random.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <functional>

using namespace Pillar;

bool MotherBody::Load(Scene& scene, const glm::vec3& place, float yaw)
{
	*this = {};
	if (!LoadModel(scene, "Mother", place, yaw, 1.0f))
		return false;
	m_Belly = Remember("Belly");
	m_Chest = Remember("Chest");
	m_Hips = Remember("Hips");
	for (int i = 1; Has("Young" + std::to_string(i) + ".Body"); ++i)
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
	for (int i = 1; Has("Push." + std::to_string(i)); ++i)
	{
		m_Pushes.push_back(Remember("Push." + std::to_string(i)));
		m_PushTimes.push_back({ 2.0f, Random::Float(2.0f, 9.0f) });
	}
	ShowPores(90.0f, 0.55f);

	// Whatever comes close to her belly is lit by it.
	const glm::vec3 skin = scene.GetWorldPosition(Bone("Hold.Cradle.A")), middle = scene.GetWorldPosition(m_Belly.Entity);
	Entity light = scene.CreateEntity("Light of her belly");
	light.GetComponent<TransformComponent>().Position = skin + glm::normalize(glm::vec3(skin.x - middle.x, 0.0f, skin.z - middle.z)) * 1.3f;
	scene.SetParent(light, m_Belly.Entity, true);
	auto& lamp = light.AddComponent<LampComponent>();
	lamp.Color = { 1.0f, 0.60f, 0.25f };
	lamp.Intensity = 16.0f;
	lamp.Range = 15.0f;
	lamp.Size = 1.8f;
	return true;
}

const std::vector<std::string>& MotherBody::GetArmNames()
{
	static const std::vector<std::string> names{ "Cradle.A", "Cradle.B", "Vestige", "Dorsal", "Eave", "Feeler", "Small1", "Small2", "Small3", "Small4" };
	return names;
}

void MotherBody::Wake(bool hasMuscles)
{
	if (!Body || Walker)
		return;
	m_HasMuscles = hasMuscles;
	// Only her trunk is solid. The rest finds its way by itself.
	Collider3DComponent trunk = Collider3DComponent::Capsule(2.2f, 10.5f);
	trunk.Rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f));
	trunk.Offset = { 0.0f, 0.9f, -0.4f };
	trunk.CategoryBits = Stage::MotherBit;
	if (hasMuscles) // Her legs are solid then, and so thick that they would get stuck on her own belly.
		trunk.MaskBits = static_cast<uint16_t>(~Stage::MotherBit);
	AddWalker(trunk, 20000.0f);
	auto& walk = Walk();
	walk.GroundMask = Stage::GroundBit;
	walk.Firmness = 0.9f;
	walk.Bounce = 0.30f;
	walk.StepHeight = 0.13f;
	walk.FollowsGround = 0.45f;
	walk.Clearance = BellyDepth; // Up in good time, and never with her belly in a roof

	// The two huge limbs carry most of her, and are slow. The thin ones step lightly in between.
	// Hip, thigh, two parts below the knee, and the foot itself. With muscles, the short hip is a part of her back.
	const uint32_t parts = hasMuscles ? 4 : 5;
	auto& hand = AddLeg("Giant.Hand", 1.3f, parts, 0.6f);
	hand.StepTime = 1.55f;
	hand.StepHeight = 0.10f;
	hand.Share = 3.5f;
	hand.LeastSpread = 0.7f; // These two stand right beside her belly.
	auto& foot = AddLeg("Giant.Foot", 0.25f, parts, 1.0f);
	foot.StepTime = 1.80f;
	foot.StepHeight = 0.09f;
	foot.Share = 4.5f;
	foot.LeastSpread = 0.93f;
	for (int i = 1; i <= 6; ++i)
		AddLeg("Stilt" + std::to_string(i) + ".Foot", 0.0f, parts, 0.16f);
	if (hasMuscles) // What a brain has learned only fits a body that stays the same.
	{
		walk.Clearance = 0.0f;
		walk.Height = 0.88f;
		walk.StepTime = 1.05f;
		walk.Heft = 1.0f; // So does the example that she follows.
		SetGiantSteps(1.42f, 0.10f);
		Walker.AddComponent<MuscleComponent>().BrainID = AssetRegistry::Get().FindByPath("brains/matriarch.brain");
	}

	auto& neck = Head.AddComponent<NeckComponent>();
	neck.Face = { 0.0f, 0.0f, 1.0f }; // The back of its bone. The face was built looking up a little.
	neck.Parts = 12;
	neck.HeadSize = 1.5f;
	neck.GroundMask = Stage::GroundBit;

	for (const std::string& name : GetArmNames())
	{
		auto& arm = Bone(name + ".Hand").AddComponent<ArmComponent>();
		arm.Parts = 3; // Shoulder, upper arm, forearm
		arm.TouchMask = Stage::GroundBit | Stage::LooseBit | Stage::WireBit;
		arm.Mode = name == "Vestige" ? ArmMode::Rests : ArmMode::Feels;
	}
	HoldBelly(true);

	// What swings: how quickly, how it bounces, how far, and how far down its weight hangs
	AddSoft("Belly", 0.75f, 0.45f, 0.45f, 0.0f);
	AddSoft("Belly.Low", 0.95f, 0.50f, 0.35f, 0.0f);
	AddSoft("Lip", 1.3f, 0.45f, 0.20f, 0.8f);
	AddSoft("Curtain", 1.1f, 0.45f, 0.22f, 1.2f);
	AddSoft("Fold.1", 1.1f, 0.50f, 0.35f, 1.6f);
	AddSoft("Fold.2", 1.1f, 0.50f, 0.35f, 1.6f);
	AddSoft("Breast.L", 1.25f, 0.50f, 0.35f, 1.5f);
	AddSoft("Breast.R", 1.25f, 0.50f, 0.35f, 1.4f);
	AddSoft("Dewlap.1", 1.3f, 0.50f, 0.28f, 1.1f);
	AddSoft("Dewlap.2", 1.5f, 0.50f, 0.25f, 0.9f);
	AddSoft("Dewlap.3", 1.7f, 0.50f, 0.20f, 0.7f);

	// Bones point along Y, and capsules stand along Y.
	AddPusher("Giant.Hand", Collider3DComponent::Box({ 1.35f, 1.7f, 0.55f }), { 0.0f, 1.2f, 0.0f });
	AddPusher("Giant.Arm.Wrist", Collider3DComponent::Capsule(0.75f, 3.0f), { 0.0f, 0.6f, 0.0f });
	AddPusher("Giant.Foot", Collider3DComponent::Capsule(1.35f, 3.4f), { 0.0f, 0.5f, 0.0f });
	for (int i = 1; i <= 6; ++i)
		AddPusher("Stilt" + std::to_string(i) + ".Foot", Collider3DComponent::Capsule(0.24f, 2.4f), { 0.0f, 0.0f, 0.0f });
	MovePushers();
}

void MotherBody::AddPusher(const std::string& bone, const Collider3DComponent& shape, const glm::vec3& along, const glm::quat& turned)
{
	Entity object = Root.GetScene()->CreateEntity(bone + ".Pusher");
	auto& collider = object.AddComponent<Collider3DComponent>(shape);
	collider.CategoryBits = Stage::MotherBit;
	collider.MaskBits = Stage::LooseBit | Stage::PlayerBit;
	collider.Friction = 0.7f;
	object.AddComponent<Rigidbody3DComponent>(BodyType::Kinematic);
	m_Pushers.push_back({ object, Bone(bone), glm::translate(glm::mat4(1.0f), along) * glm::mat4_cast(turned) });
}

void MotherBody::MovePushers()
{
	Scene& scene = *Root.GetScene();
	for (const Pusher& pusher : m_Pushers)
	{
		Entity object = pusher.Object;
		object.GetComponent<TransformComponent>().SetFromMatrix(scene.ComputeWorldTransform(pusher.Bone) * pusher.FromBone);
	}
}

void MotherBody::SetGiantSteps(float seconds, float height) const
{
	for (size_t i = 0; i < 2 && i < Soles.size(); ++i)
	{
		auto& leg = Entity(Soles[i]).GetComponent<LegComponent>();
		leg.StepTime = seconds * (i == 0 ? 0.95f : 1.05f);
		leg.StepHeight = height;
	}
}

bool MotherBody::SaveLegs(const std::string& file) const
{
	if (!m_HasMuscles)
		return false;
	Scene only("Her legs");
	const std::function<bool(Entity)> leads = [&](Entity part) {
		if (part.HasComponent<LegComponent>())
			return true;
		const auto children = part.GetChildren();
		return std::any_of(children.begin(), children.end(), leads);
	};
	const std::function<Entity(Entity)> copy = [&](Entity from) {
		Entity to = only.CreateEntity(from.GetComponent<TagComponent>().Tag);
		to.GetComponent<TransformComponent>() = from.GetComponent<TransformComponent>();
		if (from.HasComponent<LegComponent>())
			to.AddComponent<LegComponent>(from.GetComponent<LegComponent>());
		for (Entity child : from.GetChildren())
			if (leads(child))
				only.SetParent(copy(child), to, false);
		return to;
	};
	Entity trunk = copy(Walker);
	trunk.GetComponent<TransformComponent>().Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
	trunk.AddComponent<Collider3DComponent>(Walker.GetComponent<Collider3DComponent>());
	trunk.AddComponent<Rigidbody3DComponent>(Walker.GetComponent<Rigidbody3DComponent>());
	trunk.AddComponent<CreatureComponent>(Walker.GetComponent<CreatureComponent>());
	return PrefabSerializer(&only).SerializeToFile(trunk, file);
}

void MotherBody::BendBack(const glm::vec2& loads, const glm::vec2& ahead, float amount, float dt)
{
	// What they carry on average. Without any, the limb hangs.
	const glm::vec2 lacks = glm::clamp(1.0f - loads / glm::vec2(0.20f, 0.27f), -0.7f, 1.0f), reaches = glm::clamp(ahead / 1.8f, -1.0f, 1.0f);
	const glm::vec4 wanted = glm::vec4(0.14f * lacks.x, 0.11f * lacks.y, 0.035f * reaches.x, 0.030f * reaches.y) * amount;
	// Like something heavy on a spring: it arrives a moment later, and goes a little too far.
	constexpr float beats = 2.0f * glm::pi<float>() * 0.55f, damping = 0.55f;
	for (float left = std::min(dt, 0.1f); left > 0.0f; left -= 1.0f / 120.0f)
	{
		const float step = std::min(left, 1.0f / 120.0f);
		m_BendSpeed += ((wanted - m_Bend) * beats * beats - m_BendSpeed * (2.0f * damping * beats)) * step;
		m_Bend += m_BendSpeed * step;
	}
	// Both hang on her left. Her chest points ahead along Y with X to the right, and her hips point back.
	const auto turn = [](const Rest& bone, float side, float around) {
		if (Pillar::Entity entity = bone.Entity)
			entity.GetComponent<TransformComponent>().Rotation = bone.Rotation * glm::angleAxis(side, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(around, glm::vec3(0.0f, 0.0f, 1.0f));
	};
	turn(m_Chest, -m_Bend.x, -m_Bend.z);
	turn(m_Hips, m_Bend.y, -m_Bend.w);
}

void MotherBody::HoldBelly(bool holds) const
{
	for (const char* name : { "Cradle.A", "Cradle.B" })
	{
		auto& arm = Arm(name);
		arm.Mode = holds ? ArmMode::Holds : ArmMode::Feels;
		arm.TargetUUID = holds ? Bone(std::string("Hold.") + name).GetUUID() : 0;
		arm.Target = glm::vec3(0.0f);
		arm.TargetNormal = holds ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(0.0f); // Bones that mark a place point away from the skin.
		arm.Restless = holds ? 0.4f : 1.0f;
	}
}

void MotherBody::CarryYoung(size_t number, const glm::vec3& place, const glm::quat& turn, float share, float size) const
{
	if (number >= m_Young.size())
		return;
	const Rest& rest = m_Young[number].Body;
	Entity body = rest.Entity;
	Scene& scene = *body.GetScene();
	const glm::mat4 fromWorld = glm::inverse(scene.ComputeWorldTransform(body.GetParent()));
	auto& transform = body.GetComponent<TransformComponent>();
	transform.Position = glm::mix(rest.Position, glm::vec3(fromWorld * glm::vec4(place, 1.0f)), share);
	transform.Rotation = glm::slerp(transform.Rotation, glm::quat_cast(glm::mat3(fromWorld)) * turn * glm::angleAxis(glm::pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f)), share);
	transform.Scale = glm::vec3(glm::mix(1.0f, size, share));
}

void MotherBody::HideYoung(size_t number)
{
	if (number >= m_Young.size())
		return;
	m_Young[number].IsGone = true;
	Entity body = m_Young[number].Body.Entity;
	body.GetComponent<TransformComponent>().Position = m_Young[number].Body.Position;
	body.GetComponent<TransformComponent>().Scale = glm::vec3(1e-3f);
}

void MotherBody::Update(float dt)
{
	if (!Body)
		return;
	MovePushers();
	m_Time += dt;
	const float breath = UpdateFace(dt, 0.15f);
	if (!Walker)
		m_Belly.Move({ 0.0f, 0.06f * breath, 0.0f });
	else if (Entity belly = m_Belly.Entity) // It swings by itself, so only its size is left to change.
		belly.GetComponent<TransformComponent>().Scale = glm::vec3(1.0f + 0.018f * breath, 1.0f + 0.012f * breath, 1.0f + 0.010f * breath);

	// The young float, and twitch now and then.
	for (Young& young : m_Young)
	{
		if (young.IsGone)
			continue;
		young.NextTwitch -= dt * YoungRestless;
		if (young.NextTwitch < 0.0f)
		{
			young.NextTwitch = Random::Float(1.2f, 7.0f);
			young.Twitch = 1.0f;
		}
		young.Twitch = std::max(young.Twitch - dt * 1.6f, 0.0f);
		const float slow = m_Time * 0.5f + young.Phase, kick = Bump(young.Twitch);
		const glm::vec3 across(1.0f, 0.0f, 0.0f);
		young.Body.Turn(0.16f * std::sin(slow) + 0.10f * kick, across);
		young.Head.Turn(0.12f * std::sin(slow * 1.3f + 1.0f) - 0.22f * kick, across);
		for (size_t i = 0; i < young.Limbs.size(); ++i)
			young.Limbs[i].Turn(0.14f * std::sin(slow * 1.7f + 1.3f * i) + 0.5f * kick * std::sin(2.1f * i + young.Phase), { 0.0f, 0.0f, 1.0f });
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
		m_Pushes[i].Move({ 0.0f, 0.34f * out, 0.0f });
	}
}
