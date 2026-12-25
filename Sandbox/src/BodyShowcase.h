#pragma once

#include "BigBody.h"
#include "CreatureShowcases.h"
#include "Pillar/ECS/Components/Creatures/BodyPartComponents.h"

#include <deque>

// A giant walks along a row of houses. Its head stays perfectly still while the body moves below it, and then
// glides on to the next place. Its hands feel for the walls, one holds its belly, and everything soft swings. At
// the tower it stops and examines a window, first from in front and then upside down.
class BodyShowcase final : public CreatureShowcase
{
public:
	void Build(CreatureStage& stage, DemoCamera& camera) override
	{
		using namespace Pillar;
		PhysicsStage& world = stage.World;
		const auto& colors = world.Materials.Colors;
		PhysicsStage::Transform(world.Sun).Rotation = glm::quat(glm::radians(glm::vec3(-42.0f, 62.0f, 0.0f)));

		// Houses that its left hands can reach. The others stand further away: its legs need the room.
		for (int i = 0; i < 12; ++i)
		{
			const float z = 26.0f - i * 8.0f, height = world.Random(10.5f, 14.5f);
			world.AddBox({ 7.0f, height, 7.4f }, { -11.2f + world.Random(-0.5f, 0.2f), height * 0.5f, z }, colors[4]);
			for (int window = 0; window < 6; ++window)
				world.AddPicture(BuiltinAssets::Cube, world.Materials.Glass, { -7.7f, 2.5f + window / 2 * 3.6f, z + (window % 2 ? 1.8f : -1.8f) }, { 0.12f, 1.8f, 1.3f }, false);
			if (i % 3 == 1)
				world.AddBox({ 8.0f, 7.0f, 9.0f }, { 40.0f, 3.5f, z }, colors[3]);
		}
		// The tower with the window that it is curious about
		world.AddBox({ 6.0f, 16.0f, 6.0f }, { -1.0f, 8.0f, Tower - 3.0f }, colors[4]);
		m_Window = world.AddPicture(BuiltinAssets::Cube, world.Materials.Hits[0], { 0.0f, 8.4f, Tower }, { 1.6f, 2.2f, 0.2f }, false);

		m_Giant = BigBody::Make(world.Scene, { 0.0f, 0.0f, Start }, [&](Entity bone, float length, float thickness, BigBody::Kind kind) { DressBone(bone, length, thickness, kind, world.Materials); });
		m_Giant.Body.GetComponent<Collider3DComponent>().CategoryBits = CreatureStage::CreatureBit;
		m_Giant.Body.GetComponent<CreatureComponent>().GroundMask = static_cast<uint16_t>(~CreatureStage::CreatureBit);
		stage.All.push_back(m_Giant.Body);
		m_Bones = m_Giant.Back;
		m_Bones.push_back(m_Giant.Hips);
		m_Built.clear();
		for (Entity bone : m_Bones)
			m_Built.push_back(PhysicsStage::Transform(bone));

		auto& neck = m_Giant.Head.AddComponent<NeckComponent>();
		neck.Parts = static_cast<uint32_t>(m_Giant.Neck.size());
		neck.HeadSize = 1.0f;
		for (size_t i = 0; i < m_Giant.Hands.size(); ++i)
			m_Giant.Hands[i].AddComponent<ArmComponent>().Parts = m_Giant.ArmParts[i];
		SetHands();
		for (Entity bone : m_Giant.Belly)
			bone.AddComponent<SoftComponent>();
		for (Entity bone : m_Giant.Folds)
			bone.AddComponent<SoftComponent>().Middle = { 0.0f, 0.7f, 0.0f };
		SetSoftness();

		// It goes along with the giant, and sees the window from the side when they get there.
		camera.Eye = { 21.0f, 9.5f, Start - 1.0f };
		camera.Yaw = -1.2f;
		camera.Pitch = -0.06f;
	}

	void OnUpdate(CreatureStage& stage, float time) override
	{
		using namespace Pillar;
		m_Time += time;
		// The game moves the back as it likes: here it sways and breathes.
		for (size_t i = 0; i < m_Bones.size(); ++i)
		{
			const glm::vec3 turn(std::sin(m_Time * 1.3f + i), 0.7f * std::sin(m_Time * 0.9f + 2.0f * i), 0.5f * std::sin(m_Time * 1.7f + 3.0f * i));
			auto& transform = PhysicsStage::Transform(m_Bones[i]);
			transform.Rotation = glm::normalize(m_Built[i].Rotation * glm::quat(turn * (0.05f * m_Sway)));
			transform.Position = m_Built[i].Position + glm::vec3(0.0f, 0.12f * m_Sway * std::sin(m_Time * 1.1f), 0.0f);
		}
		for (size_t i = 0; i < m_Giant.Belly.size(); ++i)
			PhysicsStage::Transform(m_Giant.Belly[i]).Scale = glm::vec3(1.0f + 0.04f * m_Sway * std::sin(m_Time * 1.1f + 0.4f));

		auto& walk = m_Giant.Body.GetComponent<CreatureComponent>();
		auto& neck = m_Giant.Head.GetComponent<NeckComponent>();
		const float z = PhysicsStage::Transform(m_Giant.Body).Position.z;
		m_Idle = glm::length(stage.Way) > 0.0f ? 0.0f : m_Idle + time;
		if (m_Idle < 3.0f)
			stage.Steer(m_Giant.Body, stage.Way, 1.0f);
		else if (m_ByItself)
		{
			m_Waited += time;
			walk.Turn = 0.0f;
			if (m_Goes > 0) // On its way
			{
				walk.Move = { 0.0f, 0.0f, -1.0f };
				if (z < Tower + 11.5f)
					m_Goes = 0, m_Waited = 0.0f;
			}
			else if (m_Goes < 0) // And back again
			{
				walk.Move = { 0.0f, 0.0f, 1.0f };
				if (z > Start - 1.0f)
					m_Goes = 1;
			}
			else
			{
				walk.Move = glm::vec3(0.0f);
				neck.Looks = m_Waited > 1.0f && m_Waited < 21.0f;
				neck.Reach = m_Waited > 3.5f && m_Waited < 19.0f ? 1.0f : 0.0f;
				neck.Roll = m_Waited > 8.0f && m_Waited < 15.0f ? glm::pi<float>() : 0.0f;
				if (m_Waited > 23.0f)
					m_Goes = -1;
			}
		}
		neck.LookAtUUID = m_Window.GetUUID();
		neck.LookFrom = { 0.0f, 0.0f, 1.0f };
		neck.Distance = 2.2f;
	}

	void OnPanel(CreatureStage& stage) override
	{
		auto& neck = m_Giant.Head.GetComponent<Pillar::NeckComponent>();
		const Pillar::NeckState state = stage.Bodies.GetNeck(m_Giant.Head);
		ImGui::Text("The head %s", state.IsGliding ? "glides to its next place." : "is perfectly still.");
		ImGui::Checkbox("It decides by itself", &m_ByItself);
		if (!m_ByItself)
		{
			auto& walk = m_Giant.Body.GetComponent<Pillar::CreatureComponent>();
			float speed = -walk.Move.z;
			if (ImGui::SliderFloat("Walks", &speed, -1.0f, 1.0f, "%.1f m/s"))
				walk.Move = { 0.0f, 0.0f, -speed };
			ImGui::Checkbox("Looks at the window", &neck.Looks);
			ImGui::SliderFloat("Reaches for it", &neck.Reach, 0.0f, 1.0f, "%.2f");
			ImGui::SliderAngle("Rolls its head", &neck.Roll, -180.0f, 180.0f);
		}
		ImGui::SliderFloat("Stillness", &neck.Stillness, 0.0f, 1.0f, "%.2f");
		ImGui::SliderFloat("Slack", &neck.Slack, 0.0f, 0.5f, "%.2f");
		ImGui::SliderFloat("Sways", &m_Sway, 0.0f, 2.0f, "%.1f");
		const char* modes[] = { "rest", "feel around", "reach for the window" };
		if (ImGui::Combo("Its hands", &m_Hands, modes, 3))
			SetHands();
		if (ImGui::SliderFloat("Soft parts swing", &m_Firmness, 0.3f, 4.0f, "%.1f times a second") | ImGui::SliderFloat("and bounce", &m_Bounce, 0.0f, 0.95f, "%.2f"))
			SetSoftness();
		const auto& stats = stage.Bodies.GetStats();
		ImGui::Text("%u arms and %u soft parts: %.3f ms", stats.Arms, stats.SoftParts, stats.ThinkMilliseconds + stats.PoseMilliseconds);
	}

	// Where the head has been, and where the chest has been
	void OnLabels(CreatureStage& stage, const DemoCamera& camera) override
	{
		const Pillar::NeckState state = stage.Bodies.GetNeck(m_Giant.Head);
		m_Heads.push_back(state.Position);
		m_Chests.push_back(stage.World.Scene.GetWorldPosition(m_Giant.Chest));
		if (m_Heads.size() > 900)
		{
			m_Heads.pop_front();
			m_Chests.pop_front();
		}
		for (size_t i = 6; i < m_Heads.size(); i += 6)
		{
			camera.DrawLine(m_Heads[i - 6], m_Heads[i], IM_COL32(255, 210, 60, 220));
			camera.DrawLine(m_Chests[i - 6], m_Chests[i], IM_COL32(120, 200, 255, 160));
		}
		m_StillFor = state.IsGliding ? 0.0f : m_StillFor + ImGui::GetIO().DeltaTime;
		char text[64];
		std::snprintf(text, sizeof(text), state.IsGliding ? "glides" : "still for %.1f s", m_StillFor);
		camera.Write(state.Position + glm::vec3(0.0f, 1.6f, 0.0f), text);
	}

	Pillar::Entity GetHero() override { return m_Giant.Body; }

private:
	static constexpr float Start = 2.0f, Tower = -26.0f;

	static void DressBone(Pillar::Entity bone, float length, float thickness, BigBody::Kind kind, const PhysicsDemoMaterials& materials)
	{
		using namespace Pillar;
		using Kind = BigBody::Kind;
		if (thickness <= 0.0f)
			return;
		const glm::vec3 middle(0.0f, length * 0.5f, 0.0f);
		if (kind == Kind::Belly && thickness > 1.0f)
		{
			Dress(bone, BuiltinAssets::Sphere, materials.Colors[0], middle, glm::vec3(thickness * 2.0f, thickness * 1.9f, thickness * 2.2f));
			return;
		}
		const AssetID color = kind == Kind::Back || kind == Kind::BigLeg ? materials.Colors[2] : kind == Kind::Neck || kind == Kind::Head ? materials.Colors[1] : kind == Kind::Belly ? materials.Colors[0] : materials.Metal;
		Dress(bone, BuiltinAssets::Capsule, color, middle, { thickness * 2.0f, (length + thickness * 1.6f) * 0.5f, (kind == Kind::Belly ? 3.0f : 2.0f) * thickness });
		if (kind == Kind::Head)
		{
			// Its Y points out of the face, and its Z is somewhere across. Both eyes look forward.
			for (const float side : { -0.32f, 0.32f })
				Dress(bone, BuiltinAssets::Sphere, materials.Hits[0], { side, length + 0.1f, -0.3f }, glm::vec3(0.26f));
			Dress(bone, BuiltinAssets::Cube, materials.Metal, { 0.0f, length + 0.4f, 0.18f }, { 0.6f, 0.14f, 0.1f });
		}
	}

	void SetHands()
	{
		using namespace Pillar;
		for (size_t i = 0; i < m_Giant.Hands.size(); ++i)
		{
			auto& arm = m_Giant.Hands[i].GetComponent<ArmComponent>();
			if (i == 5) // The small one lies on the belly, wherever that swings.
			{
				arm.Mode = ArmMode::Holds;
				arm.TargetUUID = m_Giant.Belly[1].GetUUID();
				arm.Target = { 1.0f, 0.8f, 1.2f };
				arm.TargetNormal = { 0.64f, 0.0f, 0.77f };
				continue;
			}
			arm.Mode = m_Hands == 0 ? ArmMode::Rests : m_Hands == 1 ? ArmMode::Feels : ArmMode::Reaches;
			arm.TargetUUID = m_Hands == 2 ? static_cast<uint64_t>(m_Window.GetUUID()) : 0;
			arm.Target = glm::vec3(0.0f);
		}
	}

	void SetSoftness()
	{
		for (Pillar::Entity bone : m_Giant.Belly)
		{
			auto& soft = bone.GetComponent<Pillar::SoftComponent>();
			soft.Firmness = m_Firmness * 0.6f;
			soft.Bounce = m_Bounce;
			soft.Limit = 0.7f;
		}
		for (Pillar::Entity bone : m_Giant.Folds)
		{
			auto& soft = bone.GetComponent<Pillar::SoftComponent>();
			soft.Firmness = m_Firmness;
			soft.Bounce = m_Bounce;
			soft.Limit = 0.5f;
		}
	}

	BigBody m_Giant;
	Pillar::Entity m_Window;
	std::vector<Pillar::Entity> m_Bones;
	std::vector<Pillar::TransformComponent> m_Built;
	std::deque<glm::vec3> m_Heads, m_Chests;
	float m_Time = 0.0f, m_Sway = 1.0f, m_Idle = 10.0f, m_Waited = 0.0f, m_StillFor = 0.0f, m_Firmness = 1.2f, m_Bounce = 0.75f;
	int m_Goes = 1, m_Hands = 1;
	bool m_ByItself = true;
};
