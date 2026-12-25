#include "ChildBody.h"

#include "Stage.h"

#include "Pillar/ECS/Components/Core/TransformComponent.h"

#include <algorithm>
#include <cmath>

using namespace Pillar;

bool ChildBody::Load(Scene& scene, const glm::vec3& place, float yaw, float size)
{
	*this = {};
	m_Size = size;
	if (!LoadModel(scene, "Child", place, yaw, size))
		return false;
	m_Belly = Remember("Belly");
	m_LidUp = -0.80f;
	m_LidDown = 0.60f;
	m_JawShut = 0.030f;
	m_JawOpen = 0.70f;
	m_BlinkSeconds = 0.28f;
	BreathsPerMinute = 21.0f;
	ShowPores(70.0f, 0.35f);
	return true;
}

const std::vector<std::string>& ChildBody::GetArmNames()
{
	static const std::vector<std::string> names{ "Hold", "Feel", "Tiny.L", "Tiny.R" };
	return names;
}

void ChildBody::Wake()
{
	if (!Body || Walker)
		return;
	Collider3DComponent trunk = Collider3DComponent::Capsule(0.42f * m_Size, 1.15f * m_Size);
	trunk.Offset = glm::vec3(0.0f, 0.10f, 0.0f);
	trunk.CategoryBits = Stage::ChildBit;
	AddWalker(trunk, 160.0f * m_Size * m_Size * m_Size);
	auto& walk = Walk();
	walk.GroundMask = Stage::GroundBit | Stage::LooseBit;
	walk.Firmness = 2.2f;
	walk.Bounce = 0.45f;
	walk.StepHeight = 0.16f;
	walk.FollowsGround = 0.5f;

	auto& leg = AddLeg("Leg.Foot", 0.26f, 4, 0.17f); // Hip, thigh, shin and foot
	leg.Share = 2.2f;
	leg.StepHeight = 0.10f;
	for (const char* side : { "L", "R" })
	{
		AddLeg(std::string("Arm.") + side + ".Hand", 0.22f, 4, 0.08f); // Shoulder, upper arm, forearm and hand
		AddLeg(std::string("Behind.") + side + ".Foot", 0.0f, 5, 0.05f);
	}

	auto& neck = Head.AddComponent<NeckComponent>();
	neck.Face = { 0.0f, 0.0f, 1.0f }; // The back of its bone. The face was built looking up a little.
	neck.Parts = 10;
	neck.HeadSize = 0.34f;
	neck.GroundMask = Stage::GroundBit | HouseBody::DoorBit;
	neck.Slack = 0.25f;

	for (const std::string& name : GetArmNames())
	{
		auto& arm = Bone(name + ".Hand").AddComponent<ArmComponent>();
		arm.Parts = 3;
		arm.TouchMask = Stage::GroundBit | Stage::LooseBit;
		arm.Mode = name[0] == 'T' ? ArmMode::Rests : ArmMode::Feels;
		arm.Restless = 1.4f;
	}

	for (const char* side : { "L", "R" }) // These two are legs until they are lifted.
	{
		auto& arm = Bone(std::string("Arm.") + side + ".Hand").AddComponent<ArmComponent>();
		arm.Parts = 3;
		arm.TouchMask = Stage::GroundBit | Stage::LooseBit;
		arm.Mode = ArmMode::Off;
	}

	// Now that it hangs on the walker
	m_Trunk = Remember("Body");
	m_Chest = Remember("Chest");

	AddSoft("Belly", 2.2f, 0.55f, 0.07f, 0.0f);
	for (int i = 1; i <= 3; ++i)
		AddSoft("Cord." + std::to_string(i), 1.6f, 0.6f, 0.20f, 0.12f);
}

void ChildBody::Lift(bool isLeft, const std::optional<glm::vec3>& target) const
{
	const std::string name = isLeft ? "Arm.L" : "Arm.R";
	auto& arm = Arm(name);
	Bone(name + ".Hand.Sole").GetComponent<LegComponent>().IsFree = target.has_value();
	arm.Mode = target ? ArmMode::Reaches : ArmMode::Off;
	if (target)
		arm.Target = *target;
}

glm::vec3 ChildBody::GetFootBelow() const
{
	return Root.GetScene()->GetWorldPosition(Bone("Leg.Foot.Sole"));
}

void ChildBody::Straighten(float share, const glm::vec2& lean, const glm::vec2& hips) const
{
	Entity trunk = m_Trunk.Entity, chest = m_Chest.Entity;
	if (!trunk || !chest || !Walker)
		return;
	const auto turned = [](const glm::vec2& way) { return glm::angleAxis(-way.x, glm::vec3(0.0f, 0.0f, 1.0f)) * glm::angleAxis(-way.y, glm::vec3(1.0f, 0.0f, 0.0f)); };
	Scene& scene = *Root.GetScene();
	const glm::vec3 foot = glm::inverse(scene.ComputeWorldTransform(Walker)) * glm::vec4(GetFootBelow(), 1.0f);
	const glm::quat turn = turned(lean * share);
	auto& body = trunk.GetComponent<TransformComponent>();
	body.Position = foot + turn * (m_Trunk.Position - foot);
	body.Rotation = turn * m_Trunk.Rotation;
	// Its back is bent forward by nature.
	chest.GetComponent<TransformComponent>().Rotation = m_Chest.Rotation * glm::angleAxis(0.47f * share, glm::vec3(1.0f, 0.0f, 0.0f)) * turned(hips * share);
}

void ChildBody::Update(float dt)
{
	if (!Body)
		return;
	const float breath = UpdateFace(dt, 0.030f);
	if (Entity belly = m_Belly.Entity)
		belly.GetComponent<TransformComponent>().Scale = glm::vec3(1.0f + 0.03f * breath);
}
