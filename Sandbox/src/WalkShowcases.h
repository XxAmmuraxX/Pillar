#pragma once

#include "CreatureShowcases.h"
#include "MatriarchStreet.h"
#include "ScreenEffects.h"
#include "Pillar/ECS/Components/Creatures/PersonComponent.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include "Pillar/ECS/Components/Motion/FeetComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Systems/MotionSystem.h"
#include "Pillar/ECS/Systems/PersonSystem.h"
#include "Pillar/Utils/AssetManager.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

// A world with somebody to steer in it. The people are the model in Sandbox/assets/models/Person: a
// CharacterComponent moves them, motions move their bones, and when something hits them, their real body
// takes over.
class WalkStage
{
public:
	static constexpr uint16_t PersonBit = 0x0004;
	static constexpr float Tall = 1.8f, Small = 1.15f, Wide = 0.3f;

	struct Person
	{
		Pillar::Entity Body, Look;
		bool IsDown = false, IsInAir = false;
	};

	PhysicsStage World;
	Pillar::MotionSystem Motions;
	Pillar::PersonSystem Persons{ &World.Physics };
	Pillar::Entity Player;
	std::vector<Person> People;

	explicit WalkStage(const PhysicsDemoMaterials& materials) : World(materials, -9.81f)
	{
		Motions.OnAttach(&World.Scene);
		Persons.OnAttach(&World.Scene);
	}
	~WalkStage()
	{
		Persons.OnDetach();
		Motions.OnDetach();
	}

	Pillar::Entity AddPerson(const glm::vec3& position, Pillar::AssetID color)
	{
		using namespace Pillar;
		Entity person;
		if (People.empty())
		{
			person = PrefabSerializer(&World.Scene).DeserializeFromFile(AssetManager::GetAssetPath("models/Person/Person.prefab.json"));
			if (!person)
			{
				person = World.Scene.CreateEntity("Person"); // The model is missing. A capsule can walk too.
				Dress(person, BuiltinAssets::Capsule, color, { 0.0f, 0.9f, 0.0f }, { 0.5f, 0.9f, 0.5f });
				person.AddComponent<AnimatorComponent>();
			}
			person.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(Wide, Tall)).CategoryBits = PersonBit;
			person.AddComponent<CharacterComponent>().TurnSpeed = 12.0f;
			person.AddComponent<FeetComponent>().GroundMask = static_cast<uint16_t>(~PersonBit);
			auto& real = person.AddComponent<PersonComponent>();
			real.CategoryBits = PersonBit;
			real.BrainID = AssetRegistry::Get().FindByPath("brains/person.brain");
			real.GetUpFromBackID = Load("GetUpFromBack");
			real.GetUpFromFrontID = Load("GetUpFromFront");
			m_Jump = Load("Jump");
			m_Upright = person.GetComponent<AnimatorComponent>().BySpeed;
			m_Low = { { Load("Crouch"), 0.0f }, { Load("CrouchWalk"), 1.1f } };
		}
		else
			person = World.Scene.DuplicateEntity(People.front().Body); // Much faster than reading the file again
		PhysicsStage::Transform(person).Position = position;
		person.GetComponent<AnimatorComponent>().StartsAt = World.Random(0.0f, 1.0f); // A crowd doesn't march in step.
		Entity look;
		for (Entity below : World.Scene.GetEntityAndDescendants(person))
			if (below.HasComponent<MeshRendererComponent>())
				look = below;
		const AssetID shirt = AssetRegistry::Get().FindByPath("models/Person/Shirt.material.json");
		for (AssetID& material : look.GetComponent<MeshRendererComponent>().MaterialIDs)
			if (material == shirt || (!People.empty() && material == m_FirstShirt))
				material = color;
		if (People.empty())
			m_FirstShirt = color;
		People.push_back({ person, look });
		return person;
	}

	// The capsule shrinks at once, and the motions take a moment. It gets up as soon as there is room.
	static void Crouch(Pillar::Entity person, bool isDown)
	{
		auto& collider = person.GetComponent<Pillar::Collider3DComponent>();
		if (const float height = isDown ? Small : Tall; collider.Height != height)
			collider.SetHeight(height);
	}
	void OnUpdate(float time)
	{
		using namespace Pillar;
		Persons.OnUpdate(time);
		World.OnUpdate(time);
		for (Person& person : People)
		{
			const auto& character = person.Body.GetComponent<CharacterComponent>();
			const PersonState state = person.Body.GetComponent<PersonComponent>().State;
			auto& animator = person.Body.GetComponent<AnimatorComponent>();
			if (state == PersonState::Acting)
			{
				// Who stands on a lift moves, but doesn't walk.
				const float speed = glm::length(character.Move) > 0.05f ? glm::length(glm::vec2(character.Velocity.x, character.Velocity.z)) : 0.0f;
				animator.MoveSpeed += (speed - animator.MoveSpeed) * std::min(time * 9.0f, 1.0f);
			}

			const bool isDown = person.Body.GetComponent<Collider3DComponent>().Height < Tall || !character.HasRoom;
			if (isDown != person.IsDown && m_Low[0].MotionID)
				animator.BySpeed = isDown ? m_Low : m_Upright;
			person.IsDown = isDown;

			const bool isInAir = state == PersonState::Acting && !character.IsOnGround && (character.Velocity.y > 1.0f || character.AirTime > 0.2f);
			if (isInAir && !person.IsInAir)
			{
				animator.Play(m_Jump, false);
				animator.StaysAtEnd = true; // For a long way down
			}
			else if (!isInAir && person.IsInAir)
			{
				animator.StaysAtEnd = false;
				if (animator.MotionID == m_Jump)
					animator.Stop();
			}
			person.IsInAir = isInAir;

			auto& feet = person.Body.GetComponent<FeetComponent>();
			const float share = !isInAir && (state == PersonState::Acting || state == PersonState::Balancing) ? 1.0f : 0.0f;
			feet.Share += std::clamp(share - feet.Share, -time * 8.0f, time * 8.0f);
		}
		Motions.OnUpdate(time);
	}

private:
	static Pillar::AssetID Load(const char* name) { return Pillar::AssetRegistry::Get().FindByPath(std::string("models/Person/") + name + ".motion"); }

	Pillar::AssetID m_Jump, m_FirstShirt;
	std::vector<Pillar::AnimatorComponent::SpeedMotion> m_Upright, m_Low;
};

// One scene of the walking demo
class WalkScene
{
public:
	// A place on the way of whoever walks by themself
	struct Stop
	{
		glm::vec3 Place;
		bool Jumps = false, Crouches = false;
		std::function<bool()> IsReady; // It waits until this says yes, for instance for a lift.
	};

	virtual ~WalkScene() = default;
	virtual void Build(WalkStage& stage, DemoCamera& camera) = 0;
	virtual void OnUpdate(WalkStage&, float /*time*/) {} // Before the physics
	virtual bool OnRender(WalkStage&, const Pillar::SceneView&) { return false; }
	virtual void OnPanel(WalkStage&) {}

	std::vector<Stop> Route;
	size_t Next = 0;
	glm::vec3 Start{ 0.0f };
};

// Everything that is hard for somebody on two feet
class PlaygroundShowcase final : public WalkScene
{
public:
	void Build(WalkStage& stage, DemoCamera& camera) override
	{
		using namespace Pillar;
		PhysicsStage& world = stage.World;
		const PhysicsDemoMaterials& paint = world.Materials;
		const auto turned = [](Entity entity, float degrees, const glm::vec3& axis) { PhysicsStage::Transform(entity).Rotation = glm::angleAxis(glm::radians(degrees), axis); return entity; };

		// Stairs of 18 cm, and a platform at the top
		for (int i = 0; i < 20; ++i)
			world.AddBox({ 3.0f, 0.18f * (i + 1), 0.36f }, { -9.0f, 0.09f * (i + 1), 2.0f - i * 0.36f }, paint.Colors[i % 2 ? 4 : 1]);
		world.AddBox({ 5.0f, 3.6f, 5.0f }, { -9.0f, 1.8f, -7.52f }, paint.Colors[4]);
		// A way down for wheelchairs, and one that is too steep to stand on
		const float slope = glm::degrees(std::atan2(3.6f, 9.0f));
		turned(world.AddBox({ 9.7f, 0.2f, 2.4f }, { -2.04f, 1.71f, -6.4f }, paint.Colors[2]), -slope, { 0.0f, 0.0f, 1.0f });
		turned(world.AddBox({ 4.2f, 0.2f, 4.0f }, { -12.6f, 1.75f, -7.5f }, paint.Off), 60.0f, { 0.0f, 0.0f, 1.0f });

		// A lift from there to a rope bridge
		m_Lift = world.AddBox({ 2.4f, 0.2f, 2.4f }, { -9.0f, 3.5f, -11.3f }, paint.Metal);
		m_Lift.AddComponent<Rigidbody3DComponent>(BodyType::Kinematic);
		world.AddBox({ 3.0f, 7.2f, 3.0f }, { -9.0f, 3.6f, -14.1f }, paint.Colors[3]);
		world.AddBox({ 3.0f, 7.2f, 3.0f }, { 4.5f, 3.6f, -14.1f }, paint.Colors[3]);
		MakeBridge(stage, { -7.5f, 7.2f, -14.1f }, { 3.0f, 7.2f, -14.1f });

		// Winding stairs down
		const glm::vec3 middle(8.3f, 0.0f, -14.1f);
		world.Add(BuiltinAssets::Cylinder, paint.Metal, Collider3DComponent::Cylinder(0.5f, 1.0f), middle + glm::vec3(0.0f, 3.7f, 0.0f), { 0.9f, 7.4f, 0.9f });
		for (int i = 0; i < 40; ++i)
		{
			const float angle = 180.0f + i * 15.0f;
			const glm::vec3 out(std::cos(glm::radians(angle)), 0.0f, -std::sin(glm::radians(angle)));
			turned(world.AddBox({ 1.9f, 0.18f, 0.75f }, middle + out * 1.35f + glm::vec3(0.0f, 7.11f - i * 0.18f, 0.0f), paint.Colors[i % 2 ? 4 : 1]), angle, { 0.0f, 1.0f, 0.0f });
		}

		// A roundabout, and plates that go to and fro
		m_Roundabout = world.Add(BuiltinAssets::Cylinder, paint.Colors[0], Collider3DComponent::Cylinder(0.5f, 1.0f), { 11.0f, 0.12f, -4.0f }, { 6.0f, 0.24f, 6.0f });
		m_Roundabout.AddComponent<Rigidbody3DComponent>(BodyType::Kinematic);
		for (int i = 0; i < 3; ++i)
		{
			m_Plates[i] = world.AddBox({ 1.7f, 0.2f, 1.7f }, { 11.0f, 0.4f + i * 0.35f, 2.0f + i * 2.6f }, paint.Colors[3]);
			m_Plates[i].AddComponent<Rigidbody3DComponent>(BodyType::Kinematic);
		}
		world.AddBox({ 3.0f, 1.3f, 3.0f }, { 11.0f, 0.65f, 10.1f }, paint.Colors[4]);

		// A tunnel to duck through
		world.AddBox({ 5.0f, 0.3f, 2.2f }, { 4.5f, 1.35f, 10.1f }, paint.Colors[2]);
		for (const float side : { -1.0f, 1.0f })
			world.AddBox({ 5.0f, 1.2f, 0.3f }, { 4.5f, 0.6f, 10.1f + side * 0.95f }, paint.Colors[2]);

		// Boxes to run into: light ones, one that moves slowly, and one that doesn't care
		for (int row = 0; row < 4; ++row)
			for (int i = 0; i < 5 - row; ++i)
				world.Loosen(world.AddBox(glm::vec3(0.5f), { -1.6f, 0.25f + row * 0.5f, 9.05f + (i + row * 0.5f) * 0.52f }, world.PickColor()), 4.0f);
		world.Loosen(world.AddBox(glm::vec3(1.0f), { -1.5f, 0.5f, 3.0f }, paint.Colors[1]), 60.0f);
		world.Loosen(world.AddBox(glm::vec3(1.4f), { -1.5f, 0.7f, 0.0f }, paint.Metal), 2000.0f);

		// A seesaw. The near side is a little longer, so that it comes down again for the next one.
		m_Seesaw = world.AddBox({ 5.0f, 0.12f, 1.2f }, { -6.8f, 0.55f, 6.5f }, paint.Colors[0]);
		world.Loosen(m_Seesaw, 60.0f);
		m_Seesaw.AddComponent<JointComponent>(JointComponent::Hinge({ 0.0f, 0.0f, 1.0f }, { -0.04f, 0.0f, 0.0f })).Friction = 20.0f;
		turned(world.Add(BuiltinAssets::Cylinder, paint.Metal, Collider3DComponent::Cylinder(0.5f, 1.0f), { -7.0f, 0.3f, 6.5f }, { 0.36f, 1.3f, 0.36f }), 90.0f, { 1.0f, 0.0f, 0.0f });

		const auto lift = [this](float height) { return [this, height] { return std::abs(PhysicsStage::Transform(m_Lift).Position.y - height) < 0.02f; }; };
		const auto plate = [this](int i) { return [this, i] { return std::abs(PhysicsStage::Transform(m_Plates[i]).Position.x - 11.0f) < 0.5f; }; };
		Route = {
			{ { -9.0f, 0.0f, 3.6f } }, { { -9.0f, 3.6f, -8.8f } }, { { -9.0f, 3.6f, -11.3f }, false, false, lift(3.5f) },
			{ { -9.0f, 7.2f, -13.8f }, false, false, lift(7.1f) }, { { -7.0f, 7.2f, -14.1f } }, { { 5.0f, 7.2f, -14.1f } } };
		for (int i = 1; i < 40; i += 2)
		{
			const float angle = glm::radians(180.0f + i * 15.0f);
			Route.push_back({ middle + glm::vec3(std::cos(angle) * 1.45f, 7.2f - i * 0.18f, -std::sin(angle) * 1.45f) });
		}
		for (const Stop& stop : std::vector<Stop>{ { { 11.0f, 0.0f, -8.5f } }, { { 11.0f, 0.2f, -4.0f } }, { { 11.0f, 0.0f, 0.2f } },
				{ { 11.0f, 0.5f, 2.0f }, true, false, plate(0) }, { { 11.0f, 0.9f, 4.6f }, true, false, plate(1) }, { { 11.0f, 1.2f, 7.2f }, true, false, plate(2) }, { { 11.0f, 1.3f, 10.1f }, true },
				{ { 8.4f, 0.0f, 10.1f } }, { { 1.3f, 0.0f, 10.1f }, false, true }, { { -3.8f, 0.0f, 10.1f } }, { { -3.4f, 0.0f, 6.6f } }, { { -10.6f, 0.0f, 6.5f } } })
			Route.push_back(stop);

		Start = { -11.5f, 0.0f, 8.5f };
		stage.Player = stage.AddPerson(Start, paint.Colors[0]);
		camera.Yaw = 0.5f;
		camera.Pitch = -0.32f;
	}

	void OnUpdate(WalkStage&, float time) override
	{
		m_Time += time;
		// Four seconds up, a rest, four seconds down and a rest
		const float turn = std::fmod(m_Time, 14.0f), up = turn < 3.0f ? 0.0f : turn < 7.0f ? (turn - 3.0f) / 4.0f : turn < 10.0f ? 1.0f : 1.0f - (turn - 10.0f) / 4.0f;
		PhysicsStage::Transform(m_Lift).Position.y = 3.5f + 3.6f * glm::smoothstep(0.0f, 1.0f, up);
		PhysicsStage::Transform(m_Roundabout).Rotation = glm::angleAxis(m_Time * 0.6f, glm::vec3(0.0f, 1.0f, 0.0f));
		for (int i = 0; i < 3; ++i)
			PhysicsStage::Transform(m_Plates[i]).Position.x = 11.0f + std::sin(m_Time * 0.9f + i * 1.3f) * 1.6f;
	}

	void OnPanel(WalkStage& stage) override
	{
		auto& it = stage.Player.GetComponent<Pillar::CharacterComponent>();
		ImGui::TextUnformatted("Stairs, a ramp, a slope that is too steep, a lift, a rope\nbridge, a roundabout, plates to jump on, a low tunnel,\nboxes to push and a seesaw.");
		ImGui::SetNextItemWidth(160.0f);
		ImGui::SliderFloat("Highest step", &it.StepHeight, 0.0f, 0.6f, "%.2f m");
		ImGui::SetNextItemWidth(160.0f);
		ImGui::SliderAngle("Steepest slope", &it.MaxSlope, 10.0f, 80.0f);
		ImGui::SetNextItemWidth(160.0f);
		ImGui::SliderFloat("Jumps", &it.JumpHeight, 0.2f, 3.0f, "%.1f m high");
		ImGui::SetNextItemWidth(160.0f);
		ImGui::SliderFloat("Pushes with", &it.Strength, 0.0f, 3000.0f, "%.0f N");
	}

private:
	// Planks that hang on each other. Its weight makes the bridge sway.
	static void MakeBridge(WalkStage& stage, const glm::vec3& from, const glm::vec3& to)
	{
		using namespace Pillar;
		PhysicsStage& world = stage.World;
		constexpr int count = 21;
		const float length = (to.x - from.x) / count;
		Entity before;
		for (int i = 0; i < count; ++i)
		{
			Entity plank = world.AddBox({ length * 0.92f, 0.08f, 1.8f }, { from.x + length * (i + 0.5f), from.y - 0.04f, from.z }, world.Materials.Colors[1]);
			world.Loosen(plank, 25.0f);
			plank.GetComponent<Rigidbody3DComponent>().AngularDamping = 1.0f;
			auto& joint = plank.AddComponent<JointComponent>(JointComponent::Hinge({ 0.0f, 0.0f, 1.0f }, { -0.5f / 0.92f, 0.0f, 0.0f }));
			joint.OtherUUID = before ? before.GetUUID() : 0;
			before = plank;
		}
		// The last one also hangs on the other side. An object has one joint, so this one sits on a post.
		Entity post = world.Scene.CreateEntity("Post of the bridge");
		PhysicsStage::Transform(post).Position = { to.x, to.y - 0.04f, to.z };
		post.AddComponent<Rigidbody3DComponent>(BodyType::Static);
		post.AddComponent<JointComponent>(JointComponent::Hinge({ 0.0f, 0.0f, 1.0f })).OtherUUID = before.GetUUID();
	}

	Pillar::Entity m_Lift, m_Roundabout, m_Seesaw;
	Pillar::Entity m_Plates[3];
	float m_Time = 0.0f;
};

// A walk through the street of the Matriarch. Its models came from Blender without any physics.
class WalkStreetShowcase final : public WalkScene
{
public:
	void Build(WalkStage& stage, DemoCamera& camera) override
	{
		using namespace Pillar;
		PhysicsStage& world = stage.World;
		m_IsReady = m_Street.Load(world.Scene);
		Start = { 2.0f, 0.1f, 9.0f };
		stage.Player = stage.AddPerson(Start, world.Materials.Colors[0]);
		camera.Yaw = -0.3f;
		camera.Pitch = -0.12f;
		if (!m_IsReady)
			return;
		world.Scene.DestroyEntity(world.Sun);
		world.Floor.RemoveComponent<MeshRendererComponent>();
		PhysicsStage::Transform(world.Floor).Scale = { 400.0f, 1.0f, 400.0f };
		m_Solid = m_Street.MakeSolid();
		Route = { { { 1.5f, 0.0f, 1.0f } }, { { 0.5f, 0.0f, -4.0f }, true }, { { -3.0f, 1.5f, -4.5f }, true }, { { -6.5f, 0.0f, -2.5f } }, { { -7.2f, 0.0f, -9.0f } }, { { -3.0f, 0.0f, -13.0f } }, { { 3.0f, 0.0f, -13.0f } }, { { 6.8f, 0.0f, -8.0f } }, { { 6.8f, 0.0f, 3.0f } }, { { 2.0f, 0.0f, 9.0f } } };
		m_Effects.Init();
		m_Effects.Backdrop->SetEnabled(true);
	}

	bool OnRender(WalkStage& stage, const Pillar::SceneView& view) override
	{
		if (!m_IsReady)
			return false;
		m_Effects.Backdrop->SetView(view, true);
		m_Effects.Render(stage.World.Scene, view, glm::vec4(0.0f));
		return true;
	}

	void OnPanel(WalkStage&) override
	{
		if (m_IsReady)
			ImGui::Text("Pillar found a shape for each of the %d solid parts by\nitself. Jump on the car, or look under the Matriarch.", static_cast<int>(m_Solid));
		else
			ImGui::TextUnformatted("The models of the Matriarch are missing. See the log.");
	}

private:
	MatriarchStreet m_Street;
	ScreenEffects m_Effects;
	size_t m_Solid = 0;
	bool m_IsReady = false;
};

// Many of them, to see what they cost
class WalkCrowdShowcase final : public WalkScene
{
public:
	void Build(WalkStage& stage, DemoCamera& camera) override
	{
		using namespace Pillar;
		PhysicsStage& world = stage.World;
		Start = { 0.0f, 0.0f, 14.0f };
		for (int i = 0; i < 160; ++i)
		{
			// Heaps of slabs, like small pyramids
			const glm::vec3 place(world.Random(-28.0f, 28.0f), 0.0f, world.Random(-34.0f, 10.0f));
			const float size = world.Random(1.5f, 4.0f);
			for (int layer = 0; layer < i % 4 + 1; ++layer)
				world.AddBox({ size - layer * 0.35f, 0.25f, size - layer * 0.35f }, place + glm::vec3(0.0f, 0.125f + layer * 0.25f, 0.0f), world.Materials.Colors[(i + layer) % 5]);
		}
		stage.Player = stage.AddPerson(Start, world.Materials.Colors[0]);
		for (int i = 0; i < 300; ++i)
			stage.AddPerson({ (i % 25 - 12) * 2.2f, 2.0f, -30.0f + i / 25 * 3.0f }, world.PickColor());
		for (auto& person : stage.People)
			person.Body.GetComponent<Pillar::PersonComponent>().HitAt = 1.0f; // In a crowd nobody minds an elbow, or they would all go down.
		m_Goals.resize(stage.People.size());
		Route = { { { 0.0f, 0.0f, -12.0f } }, { { 12.0f, 0.0f, -12.0f } }, { { 0.0f, 0.0f, 13.0f } } };
		camera.Pitch = -0.35f;
	}

	void OnUpdate(WalkStage& stage, float time) override
	{
		for (size_t i = 1; i < stage.People.size(); ++i)
		{
			m_Goals[i].w -= time;
			const glm::vec3 at = PhysicsStage::Transform(stage.People[i].Body).Position, way = glm::vec3(m_Goals[i]) - at;
			if (m_Goals[i].w < 0.0f || glm::length(glm::vec2(way.x, way.z)) < 0.5f)
				m_Goals[i] = { stage.World.Random(-28.0f, 28.0f), 0.0f, stage.World.Random(-34.0f, 10.0f), stage.World.Random(3.0f, 12.0f) };
			auto& it = stage.People[i].Body.GetComponent<Pillar::CharacterComponent>();
			const float length = glm::length(glm::vec2(way.x, way.z));
			it.Move = length > 0.1f ? glm::vec3(way.x, 0.0f, way.z) / length * (1.2f + i % 5 * 0.4f) : glm::vec3(0.0f);
		}
	}

	void OnPanel(WalkStage& stage) override
	{
		const float used = stage.World.Physics.GetStats().TotalMilliseconds;
		m_Average += (used - m_Average) * 0.05f;
		ImGui::Text("%d people. All the physics takes %.2f ms a picture.", static_cast<int>(stage.People.size()), m_Average);
		ImGui::Text("%u of them have a real body right now.", stage.Persons.GetStats().Real);
	}

private:
	std::vector<glm::vec4> m_Goals; // And how long until it changes its mind
	float m_Average = 0.0f;
};
