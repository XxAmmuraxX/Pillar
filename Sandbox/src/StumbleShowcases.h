#pragma once

#include "PeopleShowcases.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/ECS/Components/Creatures/PersonComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Systems/PersonSystem.h"
#include "Platform/Environment.h"

#include <filesystem>

// People with weight and muscles: a push makes them stumble and catch themselves, and a hard one knocks
// them down. Each is moved by motions as long as nothing happens.
class StumbleShowcase : public PeopleShowcase
{
public:
	StumbleShowcase()
	{
		if (const std::string file = Pillar::ReadEnvironmentVariable("PILLAR_BRAIN"); !file.empty()) // To look at one that is still learning
			m_Mind = Pillar::Brain::Load(std::filesystem::u8path(file));
	}

protected:
	// Walks by itself towards a place, with a capsule and all. The person takes over when it gets hit.
	struct Walker
	{
		Pillar::Entity Person;
		std::vector<glm::vec3> Route;
		size_t Next = 0;
		float Speed = 1.3f;
		float Waits = 0.0f;
	};
	std::vector<Walker> m_Walkers;
	float m_Strength = 1.0f, m_HitAt = 0.35f;
	bool m_IsAlwaysReal = false, m_HasBrain = true, m_ShowsState = true;
	std::shared_ptr<const Pillar::Brain> m_Mind;

	Walker& AddWalker(PeopleStage& stage, const glm::vec3& place, float yaw = 0.0f)
	{
		using namespace Pillar;
		Entity person = stage.Add(place, yaw);
		if (!person)
			return m_Walkers.emplace_back();
		if (!person.HasComponent<CharacterComponent>()) // The first one. All others are copies.
		{
			person.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.27f, 1.78f));
			person.AddComponent<CharacterComponent>().TurnSpeed = 7.0f;
			auto& real = person.AddComponent<PersonComponent>();
			real.GetUpFromBackID = stage.GetUpFromBack;
			real.GetUpFromFrontID = stage.GetUpFromFront;
			real.BrainID = AssetRegistry::Get().FindByPath("brains/person.brain");
			real.Mind = m_Mind;
		}
		Walker& walker = m_Walkers.emplace_back();
		walker.Person = person;
		return walker;
	}

	void Walk(PeopleStage& stage, float time)
	{
		using namespace Pillar;
		for (Walker& walker : m_Walkers)
		{
			if (!walker.Person)
				continue;
			auto& character = walker.Person.GetComponent<CharacterComponent>();
			auto& animator = walker.Person.GetComponent<AnimatorComponent>();
			const auto& real = walker.Person.GetComponent<PersonComponent>();
			const glm::vec3 place = PhysicsStage::Transform(walker.Person).Position;
			glm::vec3 way(0.0f);
			if ((walker.Waits -= time) <= 0.0f && !walker.Route.empty())
			{
				way = walker.Route[walker.Next] - place;
				way.y = 0.0f;
				if (glm::length(way) < 0.8f)
					walker.Next = (walker.Next + 1) % walker.Route.size();
			}
			character.Move = glm::length(way) > 1e-3f ? glm::normalize(way) * walker.Speed : glm::vec3(0.0f);
			if (real.State == PersonState::Acting)
			{
				const float speed = glm::length(glm::vec2(character.Velocity.x, character.Velocity.z));
				animator.MoveSpeed += (speed - animator.MoveSpeed) * std::min(time * 8.0f, 1.0f);
			}
			auto& feet = walker.Person.GetComponent<FeetComponent>();
			const float share = real.State == PersonState::Acting || real.State == PersonState::Balancing ? 1.0f : 0.0f;
			feet.Share += std::clamp(share - feet.Share, -time * 4.0f, time * 4.0f);
		}
		(void)stage;
	}

	void DrawSettings(PeopleStage& stage)
	{
		using namespace Pillar;
		bool changes = ImGui::Checkbox("Always a real body", &m_IsAlwaysReal);
		ImGui::SameLine();
		changes |= ImGui::Checkbox("With a brain", &m_HasBrain);
		ImGui::SameLine();
		ImGui::Checkbox("Labels", &m_ShowsState);
		ImGui::SetNextItemWidth(170.0f);
		changes |= ImGui::SliderFloat("Muscles", &m_Strength, 0.0f, 2.0f, "%.2f");
		ImGui::SetNextItemWidth(170.0f);
		changes |= ImGui::SliderFloat("Minds hits from", &m_HitAt, 0.05f, 2.0f, "%.2f m/s");
		if (changes)
			for (Walker& walker : m_Walkers)
			{
				auto& real = walker.Person.GetComponent<PersonComponent>();
				real.IsAlwaysReal = m_IsAlwaysReal;
				real.HitAt = m_HitAt;
				real.Strength = m_Strength;
				real.BrainID = m_HasBrain ? AssetRegistry::Get().FindByPath("brains/person.brain") : AssetID();
				real.Mind = m_HasBrain ? m_Mind : nullptr;
			}
		const PersonStats& stats = stage.Persons.GetStats();
		ImGui::Text("%u of %u with a real body: %.2f ms.  Physics: %.2f ms", stats.Real, stats.People, stats.Milliseconds, stage.World.Physics.GetStats().StepMilliseconds);
	}

	void OnLabels(PeopleStage& stage, const DemoCamera& camera) override
	{
		if (!m_ShowsState || m_Walkers.size() > 40)
			return;
		const char* names[] = { "", "balancing", "fallen", "getting up" };
		for (const Walker& walker : m_Walkers)
			if (walker.Person)
				if (const auto state = walker.Person.GetComponent<Pillar::PersonComponent>().State; state != Pillar::PersonState::Acting)
					camera.Write(PhysicsStage::Transform(walker.Person).Position + glm::vec3(0.0f, 2.05f, 0.0f), names[static_cast<int>(state)]);
		(void)stage;
	}
};

// One person, and everything that can be thrown at them
class HitShowcase final : public StumbleShowcase
{
public:
	void Build(PeopleStage& stage, DemoCamera& camera) override
	{
		auto& walker = AddWalker(stage, { 0.0f, 0.0f, 0.0f });
		if (!walker.Person)
			return;
		for (int i = 0; i < 12; ++i)
			walker.Route.push_back(glm::vec3(std::cos(i * 0.5236f), 0.0f, std::sin(i * 0.5236f)) * 3.5f);
		for (int i = 0; i < 5; ++i) // Low steps to trip over
			stage.World.AddBox({ 1.6f, 0.08f + 0.03f * i, 0.7f }, glm::vec3(std::cos(i * 1.2566f), 0.0f, std::sin(i * 1.2566f)) * 3.5f, stage.World.Materials.Colors[4]);
		camera.Eye = { 0.0f, 2.2f, 7.5f };
		camera.Pitch = -0.17f;
	}

	Pillar::Entity GetHero() override { return !m_Walkers.empty() ? m_Walkers[0].Person : Pillar::Entity(); }

	void OnUpdate(PeopleStage& stage, float time) override
	{
		if (m_Walkers.empty() || !m_Walkers[0].Person)
			return;
		using Pillar::Input;
		Walker& hero = m_Walkers[0];
		hero.Speed = m_Speed;
		Walk(stage, time);
		if (glm::length(stage.Way) > 0.01f)
			hero.Person.GetComponent<Pillar::CharacterComponent>().Move = glm::normalize(stage.Way) * m_Speed;
		if (!ImGui::GetIO().WantTextInput)
		{
			if (Input::IsKeyJustPressed(PIL_KEY_SPACE))
				Throw(stage, stage.World.Random(0.0f, 6.283f));
			if (Input::IsKeyJustPressed(PIL_KEY_H))
				Punch(stage, stage.World.Random(0.0f, 6.283f));
			if (Input::IsKeyJustPressed(PIL_KEY_L))
				hero.Person.GetComponent<Pillar::PersonComponent>().IsLimp ^= true;
		}
		if (m_ThrowsByItself && (m_UntilThrow -= time) <= 0.0f)
		{
			m_UntilThrow = 3.5f;
			Throw(stage, stage.World.Random(0.0f, 6.283f));
		}
	}

	void OnPanel(PeopleStage& stage) override
	{
		if (m_Walkers.empty() || !m_Walkers[0].Person)
		{
			ImGui::TextUnformatted("The model in Sandbox/assets/models/Person can't be read.");
			return;
		}
		auto& person = m_Walkers[0].Person.GetComponent<Pillar::PersonComponent>();
		if (ImGui::Button("Throw a ball (Space)"))
			Throw(stage, stage.World.Random(0.0f, 6.283f));
		ImGui::SameLine();
		if (ImGui::Button("Push (H)"))
			Punch(stage, stage.World.Random(0.0f, 6.283f));
		ImGui::SameLine();
		ImGui::Checkbox("Knocked out (L)", &person.IsLimp);
		ImGui::Checkbox("Balls come by themselves", &m_ThrowsByItself);
		ImGui::SetNextItemWidth(170.0f);
		ImGui::SliderFloat("Ball", &m_Mass, 1.0f, 30.0f, "%.0f kg");
		ImGui::SetNextItemWidth(170.0f);
		ImGui::SliderFloat("Push", &m_Push, 0.2f, 6.0f, "%.1f m/s");
		ImGui::SetNextItemWidth(170.0f);
		ImGui::SliderFloat("Walks", &m_Speed, 0.0f, 3.8f, "%.1f m/s");
		DrawSettings(stage);
		ImGui::TextUnformatted("Arrow keys: walk where you like");
	}

private:
	void Throw(PeopleStage& stage, float angle)
	{
		const glm::vec3 chest = stage.World.Scene.GetWorldPosition(stage.Find(m_Walkers[0].Person, "Chest"));
		const glm::vec3 from = chest + glm::vec3(std::cos(angle), 0.25f, std::sin(angle)) * 4.5f;
		const float time = 0.45f;
		const glm::vec3 goes = stage.Persons.GetVelocity(m_Walkers[0].Person);
		Pillar::Entity ball = stage.World.Loosen(stage.World.AddBall(0.12f + 0.09f * std::cbrt(m_Mass), from, stage.World.Materials.Colors[0]), m_Mass);
		stage.World.Physics.SetLinearVelocity(ball, (chest + glm::vec3(goes.x, 0.0f, goes.z) * time - from) / time + glm::vec3(0.0f, 9.81f * time * 0.5f, 0.0f));
		m_Balls.push_back(ball);
		if (m_Balls.size() > 12) // They would be in the way.
		{
			auto& things = stage.World.Things;
			things.erase(std::remove_if(things.begin(), things.end(), [&](const PhysicsStage::Thing& thing) { return thing.Object == m_Balls.front(); }), things.end());
			stage.World.Scene.DestroyEntity(m_Balls.front());
			m_Balls.erase(m_Balls.begin());
		}
	}
	void Punch(PeopleStage& stage, float angle)
	{
		const glm::vec3 chest = stage.World.Scene.GetWorldPosition(stage.Find(m_Walkers[0].Person, "Chest"));
		stage.Persons.Hit(m_Walkers[0].Person, glm::vec3(std::cos(angle), 0.0f, std::sin(angle)) * m_Push * 75.0f, chest + glm::vec3(0.0f, 0.12f, 0.0f));
	}

	float m_Mass = 8.0f, m_Push = 1.2f, m_Speed = 1.3f, m_UntilThrow = 2.0f;
	bool m_ThrowsByItself = true;
	std::vector<Pillar::Entity> m_Balls;
};

// A way between heavy bags that swing on ropes
class BagsShowcase final : public StumbleShowcase
{
public:
	void Build(PeopleStage& stage, DemoCamera& camera) override
	{
		using namespace Pillar;
		PhysicsStage& world = stage.World;
		constexpr int rows = 7;
		for (int row = 0; row < rows; ++row)
		{
			const float z = 6.0f - row * 2.0f;
			for (const float side : { -1.0f, 1.0f })
				world.AddBox({ 0.2f, 3.6f, 0.2f }, { side * 4.0f, 1.8f, z }, world.Materials.Metal);
			Entity beam = world.AddBox({ 8.2f, 0.2f, 0.2f }, { 0.0f, 3.7f, z }, world.Materials.Metal);
			for (const float x : { -2.0f, 0.0f, 2.0f })
			{
				const float angle = (row % 2 ? 0.9f : -0.9f) * (x == 0.0f ? -1.0f : 1.0f);
				const glm::vec3 hook(x, 3.6f, z), hangs(std::sin(angle), -std::cos(angle), 0.0f);
				Entity bag = world.Loosen(world.Add(BuiltinAssets::Cylinder, world.Materials.Colors[(row + int(x)) % 3 ? 0 : 3], Collider3DComponent::Cylinder(0.5f, 1.0f), hook + hangs * 2.3f, { 0.42f, 1.0f, 0.42f }), 24.0f);
				PhysicsStage::Transform(bag).Rotation = glm::angleAxis(angle, glm::vec3(0.0f, 0.0f, 1.0f));
				auto& rope = bag.AddComponent<JointComponent>(JointComponent::Hinge({ 0.0f, 0.0f, 1.0f }));
				rope.Anchor = { 0.0f, 2.3f, 0.0f };
				rope.OtherUUID = beam.GetComponent<UUIDComponent>().UUID;
				bag.GetComponent<Rigidbody3DComponent>().AngularDamping = 0.0f;
				m_Bags.push_back({ bag, angle });
			}
		}
		for (int i = 0; i < 9; ++i)
		{
			const float x = (i % 3 - 1) * 2.0f + 1.0f * (i / 3 % 2);
			auto& walker = AddWalker(stage, { x, 0.0f, 9.0f + i * 0.9f });
			walker.Route = { { x, 0.0f, -9.0f }, { 6.0f, 0.0f, -10.0f }, { 6.0f, 0.0f, 9.5f }, { x, 0.0f, 9.5f } };
			walker.Speed = 1.1f + 0.1f * (i % 4);
		}
		camera.Eye = { 7.5f, 4.2f, 12.0f };
		camera.Yaw = -0.62f;
		camera.Pitch = -0.27f;
	}

	void OnUpdate(PeopleStage& stage, float time) override
	{
		Walk(stage, time);
		// A little push at the lowest point, or they would hang still after a while.
		for (Bag& bag : m_Bags)
		{
			const float now = stage.World.Physics.GetJointPosition(bag.Object), turns = stage.World.Physics.GetAngularVelocity(bag.Object).z;
			const float wants = m_Swing * std::sqrt(2.0f * 9.81f / 2.3f * (1.0f - std::cos(0.9f)));
			if (std::abs(now + bag.Start) < 0.25f && std::abs(turns) < wants)
				stage.World.Physics.AddVelocity(bag.Object, glm::vec3(0.0f), { 0.0f, 0.0f, (turns < 0.0f ? -1.0f : 1.0f) * std::min(time * 3.0f, wants - std::abs(turns)) });
		}
	}

	void OnPanel(PeopleStage& stage) override
	{
		ImGui::TextUnformatted("Bags of 24 kilograms on ropes");
		ImGui::SetNextItemWidth(170.0f);
		ImGui::SliderFloat("Swing", &m_Swing, 0.0f, 1.5f, "%.2f");
		DrawSettings(stage);
	}

private:
	struct Bag
	{
		Pillar::Entity Object;
		float Start;
	};
	std::vector<Bag> m_Bags;
	float m_Swing = 0.8f;
};

// Many people who stand together, until something comes along
class SkittlesShowcase final : public StumbleShowcase
{
public:
	void Build(PeopleStage& stage, DemoCamera& camera) override
	{
		int number = 0;
		for (int row = 0; row < 7; ++row)
			for (int i = 0; i <= row; ++i, ++number)
				AddWalker(stage, { (i - row * 0.5f) * 1.15f, 0.0f, -row * 1.05f }, glm::pi<float>() + stage.World.Random(-0.4f, 0.4f)).Person.GetComponent<Pillar::AnimatorComponent>().StartsAt = stage.World.Random(0.0f, 1.0f);
		for (const float side : { -1.0f, 1.0f })
			stage.World.AddBox({ 0.4f, 0.5f, 30.0f }, { side * 6.0f, 0.25f, 0.0f }, stage.World.Materials.Colors[4]);
		camera.Eye = { 6.0f, 4.2f, 5.5f };
		camera.Yaw = -0.62f;
		camera.Pitch = -0.36f;
		m_ShowsState = false; // One label would cover the other.
		m_Until = 2.0f;
	}

	void OnUpdate(PeopleStage& stage, float time) override
	{
		Walk(stage, time);
		if (!ImGui::GetIO().WantTextInput && Pillar::Input::IsKeyJustPressed(PIL_KEY_SPACE))
			Roll(stage);
		if (m_Until > 0.0f && (m_Until -= time) <= 0.0f)
			Roll(stage);
	}

	void OnPanel(PeopleStage& stage) override
	{
		if (ImGui::Button("Roll the ball (Space)"))
			Roll(stage);
		ImGui::SetNextItemWidth(170.0f);
		ImGui::SliderFloat("Ball", &m_Mass, 50.0f, 8000.0f, "%.0f kg");
		ImGui::SetNextItemWidth(170.0f);
		ImGui::SliderFloat("Speed", &m_Speed, 2.0f, 15.0f, "%.0f m/s");
		DrawSettings(stage);
	}

private:
	void Roll(PeopleStage& stage)
	{
		if (!m_Ball)
			m_Ball = stage.World.Loosen(stage.World.AddBall(2.0f, { 0.0f, 1.0f, 12.0f }, stage.World.Materials.Colors[0]), m_Mass);
		m_Ball.GetComponent<Pillar::Rigidbody3DComponent>().Mass = m_Mass;
		PhysicsStage::Transform(m_Ball).Position = { stage.World.Random(-0.8f, 0.8f), 1.01f, 12.0f };
		stage.World.Physics.SetLinearVelocity(m_Ball, { 0.0f, 0.0f, -m_Speed });
		stage.World.Physics.SetAngularVelocity(m_Ball, { -m_Speed / 1.0f, 0.0f, 0.0f });
	}

	Pillar::Entity m_Ball;
	float m_Mass = 3000.0f, m_Speed = 7.0f, m_Until = 0.0f;
};
