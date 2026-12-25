#include "PhysicsFixture.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/Creatures/PersonBody.h"
#include "Pillar/Creatures/PersonMuscles.h"
#include "Pillar/Creatures/PersonSchool.h"
#include "Pillar/ECS/Components.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Systems/MotionSystem.h"
#include "Pillar/ECS/Systems/PersonSystem.h"

#include <gtest/gtest.h>
#include <filesystem>
#include <iostream>
#include <numeric>
#include <random>

using namespace Pillar;

namespace {

	const std::filesystem::path Assets = std::filesystem::path(PILLAR_TEST_DATA) / "../../Sandbox/assets";

	class PersonMuscleTests : public ::testing::Test, public PhysicsWorld
	{
	protected:
		void SetUp() override { ASSERT_TRUE(AssetRegistry::Get().Open(Assets)); }
		void TearDown() override { AssetRegistry::Get().Close(); }

		static AssetID Find(const std::string& path) { return AssetRegistry::Get().FindByPath(path); }
		static Entity Load(Scene& scene) { return PrefabSerializer(&scene).DeserializeFromFile((Assets / "models/Person/Person.prefab.json").u8string()); }
	};

	TEST_F(PersonMuscleTests, FindsABodyInTheBones)
	{
		Entity person = Load(*Level);
		const auto rest = [&](entt::entity bone) { return Level->GetRegistry().get<TransformComponent>(bone); };
		PersonBody body;
		PersonBody::Objects objects;
		ASSERT_EQ(body.Measure(*Level, person, rest, 0.0f, objects), "");
		EXPECT_NEAR(body.Height, 1.78f, 0.05f);
		EXPECT_NEAR(body.Mass, 75.0f, 5.0f);
		float mass = 0.0f;
		for (uint32_t i = 0; i < PersonBody::PartCount; ++i)
		{
			const PersonBody::Part &part = body.Parts[i], &twin = body.Parts[PersonBody::GetTwin(i)];
			mass += part.Mass;
			EXPECT_LT(glm::distance(part.Place * glm::vec3(-1.0f, 1.0f, 1.0f), twin.Place), 1e-3f) << i;
			EXPECT_FLOAT_EQ(part.Mass, twin.Mass);
			EXPECT_EQ(part.IsHinge, twin.IsHinge);
		}
		EXPECT_NEAR(mass, body.Mass, 0.1f);

		// Twice as tall is eight times as heavy.
		person.GetComponent<TransformComponent>().Scale = glm::vec3(2.0f);
		PersonBody giant;
		ASSERT_EQ(giant.Measure(*Level, person, rest, 0.0f, objects), "");
		EXPECT_NEAR(giant.Height, body.Height * 2.0f, 0.01f);
		EXPECT_NEAR(giant.Mass, body.Mass * 8.0f, 1.0f);

		Entity box = Level->CreateEntity("Box");
		EXPECT_NE(body.Measure(*Level, box, rest, 0.0f, objects).find("not a person"), std::string::npos);
	}

	// A person in a mirror has to look exactly like the mirror image of what the brain sees. Otherwise it would
	// learn half of everything wrong.
	TEST_F(PersonMuscleTests, SeesMirrorImagesAsMirrored)
	{
		MakeFloor();
		Entity person = Load(*Level);
		PersonBody body;
		PersonBody::Objects objects;
		ASSERT_EQ(body.Measure(*Level, person, [&](entt::entity bone) { return Level->GetRegistry().get<TransformComponent>(bone); }, 0.0f, objects), "");
		AddPersonBodies(*Level, body, objects, 0x0001, 0xFFFF, -1);
		Physics.SetGravity({ 0.0f, -9.81f, 0.0f });
		Physics.OnUpdate(0.0f);

		enum : uint32_t { count = PersonBody::PartCount };
		std::mt19937 random(7);
		const auto some = [&](float most) { return std::uniform_real_distribution<float>(-most, most)(random); };
		const auto turned = [](const glm::vec3& way) { const float angle = glm::length(way); return angle > 1e-6f ? glm::angleAxis(angle, way / angle) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f); };
		struct State
		{
			std::array<glm::quat, count> Turns, Wanted, WantedBefore; // Compared to the rest, in the space of the person
			std::array<glm::vec3, count> Places, Speeds, Spins;
			glm::vec3 Move;
			float Turn;
		} own;
		for (uint32_t i = 0; i < count; ++i)
		{
			own.Turns[i] = turned({ some(0.4f), some(0.4f), some(0.4f) });
			own.Wanted[i] = turned({ some(0.4f), some(0.4f), some(0.4f) });
			own.WantedBefore[i] = glm::normalize(own.Wanted[i] * turned({ some(0.05f), some(0.05f), some(0.05f) }));
			own.Places[i] = body.Parts[i].Place + glm::vec3(some(0.03f), some(0.03f), some(0.03f));
			own.Speeds[i] = { some(1.0f), some(1.0f), some(1.0f) };
			own.Spins[i] = { some(3.0f), some(3.0f), some(3.0f) };
		}
		own.Move = { 0.7f, 0.0f, -1.3f };
		own.Turn = 0.8f;
		const glm::vec3 flip(-1.0f, 1.0f, 1.0f);
		const auto flipTurn = [](const glm::quat& turn) { return glm::quat(turn.w, turn.x, -turn.y, -turn.z); };
		State mirrored;
		for (uint32_t i = 0; i < count; ++i)
		{
			const uint32_t twin = PersonBody::GetTwin(i);
			mirrored.Turns[twin] = flipTurn(own.Turns[i]);
			mirrored.Wanted[twin] = flipTurn(own.Wanted[i]);
			mirrored.WantedBefore[twin] = flipTurn(own.WantedBefore[i]);
			mirrored.Places[twin] = own.Places[i] * flip;
			mirrored.Speeds[twin] = own.Speeds[i] * flip;
			mirrored.Spins[twin] = own.Spins[i] * glm::vec3(1.0f, -1.0f, -1.0f);
		}
		mirrored.Move = own.Move * flip;
		mirrored.Turn = -own.Turn;

		const auto look = [&](const State& state, const glm::vec3& shove = glm::vec3(0.0f), const std::vector<float>& moves = std::vector<float>(PersonMuscles::OutputCount, 0.0f))
		{
			for (uint32_t i = 0; i < count; ++i)
			{
				Physics.SetPose(objects[i], { state.Places[i], state.Turns[i] * body.Parts[i].Turn });
				Physics.SetLinearVelocity(objects[i], state.Speeds[i]);
				Physics.SetAngularVelocity(objects[i], state.Spins[i]);
			}
			const auto poseOf = [&](const std::array<glm::quat, count>& turns)
			{
				PersonPose pose;
				for (uint32_t i = 0; i < count; ++i)
					pose.Turns[i] = i == 0 ? turns[0] * body.Parts[0].Turn : glm::conjugate(turns[body.Parts[i].Parent] * body.Parts[body.Parts[i].Parent].Turn) * turns[i] * body.Parts[i].Turn;
				pose.HipsHeight = 0.9f;
				return pose;
			};
			PersonMuscles muscles;
			muscles.Start(*Level, body, objects, {});
			muscles.Want(poseOf(state.WantedBefore), 0.0f);
			muscles.Want(poseOf(state.Wanted), 0.05f);
			std::vector<float> seen(PersonMuscles::InputCount);
			muscles.See(Physics, state.Move, state.Turn, seen.data());
			muscles.Forget(Physics, muscles.GetSpeed() - shove); // Whoever is faster than they were has been shoved.
			muscles.See(Physics, state.Move, state.Turn, seen.data());
			EXPECT_EQ(muscles.Yields(), glm::length(shove) > 0.0f);
			muscles.Decide(moves.data());
			muscles.See(Physics, state.Move, state.Turn, seen.data());
			return seen;
		};
		const std::vector<float> seen = look(own), there = look(mirrored);
		const BrainMirror mirror = PersonMuscles::GetMirror();
		ASSERT_EQ(mirror.InputFrom.size(), size_t(PersonMuscles::InputCount));
		ASSERT_EQ(mirror.OutputFrom.size(), size_t(PersonMuscles::OutputCount));
		float most = 0.0f;
		for (uint32_t i = 0; i < PersonMuscles::InputCount; ++i)
		{
			EXPECT_NEAR(there[i], seen[mirror.InputFrom[i]] * mirror.InputSign[i], 2e-3f) << "input " << i;
			most = std::max(most, std::abs(seen[i]));
		}
		EXPECT_GT(most, 0.5f);
		// Shoves to the left and to the right look the same to the brain, and it does the same about them.
		std::vector<float> moves(PersonMuscles::OutputCount);
		for (float& move : moves)
			move = some(1.0f);
		const std::vector<float> toTheRight = look(own, { 0.8f, 0.0f, 0.2f }, moves), toTheLeft = look(mirrored, { -0.8f, 0.0f, 0.2f }, moves);
		for (uint32_t i = 0; i < PersonMuscles::InputCount; ++i)
			EXPECT_NEAR(toTheRight[i], toTheLeft[i], 2e-3f) << "input " << i;
		for (uint32_t i = 0; i < PersonMuscles::OutputCount; ++i) // Twice mirrored is as before.
		{
			EXPECT_EQ(mirror.OutputFrom[mirror.OutputFrom[i]], i);
			EXPECT_EQ(mirror.OutputSign[mirror.OutputFrom[i]], mirror.OutputSign[i]);
		}
	}

	// The whole of it, as in a game
	class PersonTests : public PersonMuscleTests
	{
	protected:
		PersonSystem People{ &Physics };
		MotionSystem Motions;
		Entity Person;

		void SetUp() override
		{
			PersonMuscleTests::SetUp();
			People.OnAttach(Level.get());
			Motions.OnAttach(Level.get());
			MakeFloor();
			Person = Load(*Level);
			auto& person = Person.AddComponent<PersonComponent>();
			person.GetUpFromBackID = Find("models/Person/GetUpFromBack.motion");
			person.GetUpFromFrontID = Find("models/Person/GetUpFromFront.motion");
			person.BrainID = Find("brains/person.brain");
			Play(0.1f);
		}
		void TearDown() override
		{
			Motions.OnDetach();
			People.OnDetach();
			PersonMuscleTests::TearDown();
		}

		void Play(float seconds)
		{
			for (int i = 0, count = static_cast<int>(std::lround(seconds / Frame)); i < count; ++i)
			{
				People.OnUpdate(Frame);
				Physics.OnUpdate(Frame);
				Motions.OnUpdate(Frame);
			}
		}
		// Plays until they are in this state, for at most this many seconds, and tells how long it took.
		float PlayUntil(PersonState state, float most)
		{
			for (float time = 0.0f; time < most; time += Frame)
			{
				if (StateOf() == state)
					return time;
				Play(Frame);
			}
			return StateOf() == state ? most : 1e9f;
		}
		PersonState StateOf() { return Person.GetComponent<PersonComponent>().State; }
		glm::vec3 Bone(const std::string& name)
		{
			for (Entity bone : Level->GetEntityAndDescendants(Person))
				if (bone.GetComponent<TagComponent>().Tag == name)
					return Level->GetWorldPosition(bone);
			ADD_FAILURE() << name;
			return glm::vec3(0.0f);
		}
		// So many people do this motion with their real bodies, each beginning at another moment. How many don't fall?
		int HowManyStay(const std::string& name, float speed, size_t count)
		{
			while (Group.size() < count)
				Group.push_back(Group.empty() ? Person : Level->DuplicateEntity(Person));
			for (size_t i = 0; i < count; ++i)
			{
				Transform(Group[i]).Position = { (i % 8) * 5.0f - 17.5f, 0.0f, (i / 8) * 5.0f - 17.5f };
				Transform(Group[i]).Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
				Group[i].GetComponent<AnimatorComponent>().Play(Find("models/Person/Idle.motion"));
				Group[i].GetComponent<PersonComponent>().Move = glm::vec3(0.0f);
				Group[i].GetComponent<PersonComponent>().IsAlwaysReal = false;
			}
			Play(6.0f); // Whoever lies on the ground gets up first.
			for (Entity one : Group)
				one.GetComponent<PersonComponent>().IsAlwaysReal = true;
			std::vector<int> fell(count);
			for (int frame = 0; frame < 420; ++frame)
			{
				for (size_t i = 0; i < count; ++i)
				{
					if (frame == 30 + static_cast<int>(i))
					{
						Group[i].GetComponent<AnimatorComponent>().Play(Find("models/Person/" + name + ".motion"));
						Group[i].GetComponent<PersonComponent>().Move = { 0.0f, 0.0f, -speed };
					}
					fell[i] |= Group[i].GetComponent<PersonComponent>().State == PersonState::Fallen;
				}
				Play(Frame);
			}
			return static_cast<int>(count) - std::accumulate(fell.begin(), fell.end(), 0);
		}
		std::vector<Entity> Group;
		Entity Throw(float mass, const glm::vec3& from, const glm::vec3& speed)
		{
			Entity ball = Make(Collider3DComponent::Sphere(0.15f), from, BodyType::Dynamic, mass);
			Physics.SetLinearVelocity(ball, speed);
			return ball;
		}
	};

	TEST_F(PersonTests, HasNoBodyUntilItMatters)
	{
		Play(1.0f);
		EXPECT_EQ(StateOf(), PersonState::Acting);
		EXPECT_EQ(Physics.GetStats().Bodies, 1u);
		EXPECT_EQ(People.GetStats().People, 1u);
		EXPECT_EQ(People.GetStats().Real, 0u);

		Throw(0.2f, { 3.0f, 1.2f, 0.0f }, { -8.0f, 1.0f, 0.0f }); // A light ball
		Play(1.0f);
		EXPECT_EQ(StateOf(), PersonState::Acting);
		Throw(20.0f, { 3.0f, 1.2f, 2.0f }, { -8.0f, 1.0f, 0.0f }); // A heavy one that flies past
		Play(1.0f);
		EXPECT_EQ(StateOf(), PersonState::Acting);
	}

	TEST_F(PersonTests, DoesntStumbleOverWhatItWalksInto)
	{
		Person.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.27f, 1.78f));
		auto& character = Person.AddComponent<CharacterComponent>();
		character.TurnSpeed = 8.0f;
		character.Move = { 2.5f, 0.0f, 0.0f };
		Entity crate = Make(Collider3DComponent::Box(glm::vec3(0.4f)), { 1.8f, 0.4f, 0.0f }, BodyType::Dynamic, 25.0f);
		Play(1.5f);
		EXPECT_EQ(StateOf(), PersonState::Acting);
		EXPECT_GT(Place(crate).x, 2.2f); // Pushed along
	}

	// What moves below the feet, and what can be stepped over, is no danger.
	TEST_F(PersonTests, WalksOverPlanksThatMove)
	{
		Entity plank = Make(Collider3DComponent::Box({ 1.5f, 0.05f, 0.5f }), { 0.0f, 0.05f, 0.7f }, BodyType::Kinematic);
		Physics.SetLinearVelocity(plank, { 0.0f, 0.0f, -2.0f });
		Entity log = Make(Collider3DComponent::Cylinder(0.08f, 2.0f), { 1.5f, 0.08f, 0.0f }, BodyType::Dynamic, 15.0f);
		Transform(log).Rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f));
		Physics.SetLinearVelocity(log, { -3.0f, 0.0f, 0.0f });
		Play(0.6f);
		EXPECT_EQ(StateOf(), PersonState::Acting);

		// The same plank at the height of the hips is one.
		Entity bar = Make(Collider3DComponent::Box({ 1.5f, 0.05f, 0.2f }), { 0.0f, 1.0f, 3.0f }, BodyType::Kinematic);
		Physics.SetLinearVelocity(bar, { 0.0f, 0.0f, -3.0f });
		EXPECT_LT(PlayUntil(PersonState::Balancing, 2.0f), 1.0f);
	}

	TEST_F(PersonTests, HasABodyBeforeTheBallIsThere)
	{
		Entity ball = Throw(12.0f, { 3.0f, 1.3f, 0.0f }, { -9.0f, 1.5f, 0.0f });
		ASSERT_LT(PlayUntil(PersonState::Balancing, 1.0f), 0.5f);
		EXPECT_GT(Place(ball).x, 0.3f); // It hasn't touched yet.
		EXPECT_LT(glm::distance(Bone("Head"), glm::vec3(0.0f, 1.55f, 0.0f)), 0.12f);
		Play(0.25f);
		EXPECT_LT(Physics.GetLinearVelocity(ball).x, 9.0f);
		EXPECT_LT(People.GetVelocity(Person).x, -0.4f); // Pushed by the real ball
	}

	// A push from any side that would topple a puppet
	TEST_F(PersonTests, CatchesThemselves)
	{
		int caught = 0, puppets = 0;
		for (const bool hasBrain : { true, false })
			for (int i = 0; i < 8; ++i)
			{
				if (hasBrain)
					Person.GetComponent<PersonComponent>().BrainID = Find("brains/person.brain");
				else
					Person.GetComponent<PersonComponent>().BrainID = AssetID();
				Play(0.7f); // They still settle a little after the last one.
				const float angle = i * glm::quarter_pi<float>();
				People.Hit(Person, glm::vec3(std::cos(angle), 0.0f, std::sin(angle)) * 0.7f * 75.0f, Bone("Chest"));
				Play(3.0f * Frame); // Until it has its body
				EXPECT_NE(StateOf(), PersonState::Acting);
				bool stands = true;
				for (float time = 0.0f; time < 4.0f && StateOf() != PersonState::Acting; time += Frame)
				{
					Play(Frame);
					stands &= StateOf() != PersonState::Fallen;
				}
				(hasBrain ? caught : puppets) += stands;
				ASSERT_LT(PlayUntil(PersonState::Acting, 12.0f), 12.0f);
			}
		EXPECT_GE(caught, 7);
		EXPECT_LE(puppets, 1);
	}

	TEST_F(PersonTests, WalksWithARealBody)
	{
		auto& person = Person.GetComponent<PersonComponent>();
		person.IsAlwaysReal = true;
		Play(0.5f);
		EXPECT_EQ(StateOf(), PersonState::Balancing);
		const glm::vec3 from = Bone("Hips");
		person.Move = { 0.0f, 0.0f, -1.4f }; // Where they look
		Person.GetComponent<AnimatorComponent>().MoveSpeed = 1.4f;
		Play(5.0f);
		EXPECT_EQ(StateOf(), PersonState::Balancing);
		const glm::vec3 way = Bone("Hips") - from;
		EXPECT_LT(way.z, -4.0f);
		EXPECT_GT(way.z, -9.0f);
		EXPECT_LT(std::abs(way.x), 1.5f);
		EXPECT_NEAR(Bone("Hips").y, 0.93f, 0.12f);
		// The object goes along with its body.
		EXPECT_LT(glm::distance(glm::vec2(Transform(Person).Position.x, Transform(Person).Position.z), glm::vec2(Bone("Hips").x, Bone("Hips").z)), 0.5f);
	}

	// Spreading the arms like somebody on a tightrope is safe, but nobody walks through a town like that.
	TEST_F(PersonTests, LooksLikeTheMotion)
	{
		Person.GetComponent<PersonComponent>().IsAlwaysReal = true;
		Play(2.0f);
		for (const float speed : { 0.0f, 1.4f, 3.0f })
		{
			Person.GetComponent<PersonComponent>().Move = { 0.0f, 0.0f, -speed };
			Play(2.0f);
			for (const char* name : { "UpperArm.L", "UpperArm.R", "LowerArm.L", "LowerArm.R", "Chest", "Neck", "UpperLeg.L", "UpperLeg.R" })
			{
				Entity bone;
				for (Entity it : Level->GetEntityAndDescendants(Person))
					if (it.GetComponent<TagComponent>().Tag == name)
						bone = it;
				ASSERT_TRUE(bone) << name;
				float off = 0.0f;
				for (int i = 0; i < 60; ++i)
				{
					Play(Frame);
					const TransformComponent* wanted = MotionSystem::GetWantedPose(*Level, bone);
					ASSERT_NE(wanted, nullptr);
					off += 2.0f * std::acos(std::min(std::abs(glm::dot(glm::normalize(wanted->Rotation), glm::normalize(Transform(bone).Rotation))), 1.0f)) / 60.0f;
				}
				EXPECT_LT(off, 0.5f) << name << " at " << speed << " m/s";
			}
			EXPECT_EQ(StateOf(), PersonState::Balancing);
		}
	}

	// One brain for everybody. Its pupils were between 0.88 and 1.12 times as tall as this one.
	TEST_F(PersonTests, WorksForChildrenAndGiants)
	{
		for (const float size : { 0.7f, 0.85f, 1.2f, 1.5f })
		{
			Entity other = Level->DuplicateEntity(Person);
			Transform(other).Scale = glm::vec3(size);
			Transform(other).Position = { 4.0f * size, 0.0f, 0.0f };
			other.GetComponent<PersonComponent>().IsAlwaysReal = true;
			other.GetComponent<AnimatorComponent>().Speed = 1.0f / std::sqrt(size); // Long legs swing more slowly, but take longer steps.
			Play(1.0f);
			other.GetComponent<PersonComponent>().Move = { 0.0f, 0.0f, -1.4f * std::sqrt(size) };
			int fallen = 0;
			for (int i = 0; i < 360; ++i)
			{
				Play(Frame);
				fallen += other.GetComponent<PersonComponent>().State == PersonState::Fallen;
			}
			EXPECT_EQ(fallen, 0) << size;
			EXPECT_LT(Transform(other).Position.z, -4.0f * std::sqrt(size)) << size;
			Level->DestroyEntity(other);
		}
	}

	// One of them could be lucky, so it takes a group.
	TEST_F(PersonTests, KeepsTheBalanceInOtherMotions)
	{
		EXPECT_EQ(HowManyStay("Wave", 0.0f, 12), 12);
		EXPECT_EQ(HowManyStay("Crouch", 0.0f, 12), 12);
		EXPECT_LT(Bone("Head").y, 1.3f) << "it does crouch";
		EXPECT_GE(HowManyStay("CrouchWalk", 1.1f, 12), 11);
		EXPECT_LT(Bone("Head").z, Transform(Person).Position.z + 1.0f);
	}

	// The brain sees its speed compared to what it stands on. So a train is as good as a street.
	TEST_F(PersonTests, StandsOnATrain)
	{
		Entity train = Make(Collider3DComponent::Box({ 3.0f, 0.1f, 3.0f }), { 0.0f, 3.0f, 0.0f }, BodyType::Kinematic);
		Transform(Person).Position = { 0.0f, 3.1f, 0.0f };
		Person.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.27f, 1.78f));
		Person.AddComponent<CharacterComponent>(); // Goes along with the train, and hands its speed to the body
		Physics.SetLinearVelocity(train, { 6.0f, 0.0f, 0.0f });
		Play(1.0f);
		Person.GetComponent<PersonComponent>().IsAlwaysReal = true;
		int fallen = 0;
		for (int i = 0; i < 180; ++i)
		{
			Play(Frame);
			fallen += StateOf() == PersonState::Fallen;
		}
		EXPECT_EQ(fallen, 0);
		EXPECT_NEAR(Bone("Hips").y, 4.05f, 0.12f);
		EXPECT_LT(std::abs(Bone("Hips").x - Place(train).x), 1.5f);
	}

	TEST_F(PersonTests, CopiesOfSomebodyRealAreComplete)
	{
		Person.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.27f, 1.78f));
		Person.AddComponent<CharacterComponent>();
		Person.GetComponent<PersonComponent>().IsAlwaysReal = true;
		Play(0.5f);
		ASSERT_EQ(StateOf(), PersonState::Balancing);
		const uint32_t bodies = Physics.GetStats().Bodies;

		Entity copy = Level->DuplicateEntity(Person);
		Transform(copy).Position.x += 3.0f;
		copy.GetComponent<PersonComponent>().IsAlwaysReal = false;
		Play(0.5f);
		EXPECT_EQ(copy.GetComponent<PersonComponent>().State, PersonState::Acting);
		EXPECT_TRUE(copy.GetComponent<CharacterComponent>().IsEnabled);
		EXPECT_EQ(Physics.GetStats().Bodies, bodies + 1) << "only the character, and no parts without a master";
		EXPECT_EQ(StateOf(), PersonState::Balancing) << "nothing happens to the first one";

		People.Hit(copy, { 0.0f, 0.0f, -30.0f }, Level->GetWorldPosition(copy) + glm::vec3(0.0f, 1.3f, 0.0f));
		Play(3.0f * Frame);
		EXPECT_EQ(copy.GetComponent<PersonComponent>().State, PersonState::Balancing) << "it can get a body of its own";
		Play(4.0f);
		EXPECT_EQ(copy.GetComponent<PersonComponent>().State, PersonState::Acting);
	}

	TEST_F(PersonTests, HandsBackToTheCharacter)
	{
		Person.AddComponent<Collider3DComponent>(Collider3DComponent::Standing(0.27f, 1.78f));
		auto& character = Person.AddComponent<CharacterComponent>();
		character.TurnSpeed = 8.0f;
		character.Move = { 0.0f, 0.0f, -1.4f };
		Person.GetComponent<AnimatorComponent>().MoveSpeed = 1.4f;
		Play(1.0f);
		EXPECT_EQ(Physics.GetStats().Bodies, 2u);
		People.Hit(Person, { 35.0f, 0.0f, 0.0f }, Bone("Chest"));
		Play(0.2f);
		EXPECT_EQ(StateOf(), PersonState::Balancing);
		EXPECT_FALSE(character.IsEnabled); // Or its capsule would push the parts of the body away.
		ASSERT_LT(PlayUntil(PersonState::Acting, 10.0f), 10.0f);
		EXPECT_TRUE(character.IsEnabled);
		const glm::vec3 from = Bone("Hips");
		Play(1.0f);
		EXPECT_NEAR(Bone("Hips").z - from.z, -1.4f, 0.25f); // Walks on as before
		EXPECT_TRUE(character.IsOnGround);
		EXPECT_EQ(Physics.GetStats().Bodies, 2u);
	}

	// Motions only show steps to the front. For the others, the feet have to swing the way the person goes.
	TEST_F(PersonMuscleTests, StepsGoWhereThePersonGoes)
	{
		MakeFloor();
		Entity person = Load(*Level);
		PersonBody body;
		PersonBody::Objects objects;
		ASSERT_EQ(body.Measure(*Level, person, [&](entt::entity bone) { return Level->GetRegistry().get<TransformComponent>(bone); }, 0.0f, objects), "");
		PersonReader reader;
		reader.Start(*Level, person, objects);
		AddPersonBodies(*Level, body, objects, 0x0001, 0xFFFF, -1);
		Physics.OnUpdate(0.0f);
		PersonMuscles muscles;
		muscles.Start(*Level, body, objects, {});
		std::vector<float> seen(PersonMuscles::InputCount);
		const auto footWanted = [&](int foot) // The last 18 numbers are about the feet.
		{
			const bool isMirrored = muscles.SeesMirrored();
			const float* at = &seen[PersonMuscles::InputCount - 18 + (isMirrored ? 1 - foot : foot) * 9 + 5];
			return glm::vec3(isMirrored ? -at[0] : at[0], at[1], at[2]) * body.LegLength;
		};
		const auto push = [&](const glm::vec3& speed)
		{
			for (const entt::entity part : objects)
				Physics.SetLinearVelocity(part, speed);
		};
		const auto swings = [&](const glm::vec3& move)
		{
			muscles.Forget(Physics, move);
			person.GetComponent<AnimatorComponent>().MoveSpeed = muscles.GetMotionSpeed();
			std::array<glm::vec3, 2> least, most;
			least.fill(glm::vec3(1e9f));
			most.fill(glm::vec3(-1e9f));
			push(move);
			for (int i = 0; i < 60; ++i)
			{
				MotionSystem::Update(*Level, PersonMuscles::TurnSeconds);
				muscles.Want(reader.Read(*Level), PersonMuscles::TurnSeconds);
				muscles.Forget(Physics, move);
				muscles.See(Physics, move, 0.0f, seen.data());
				for (int foot = 0; i >= 15 && foot < 2; ++foot) // The first moments still mix with standing.
				{
					least[foot] = glm::min(least[foot], footWanted(foot));
					most[foot] = glm::max(most[foot], footWanted(foot));
				}
			}
			return std::make_pair(least, most);
		};
		const auto front = swings({ 0.0f, 0.0f, -1.2f }), right = swings({ 1.2f, 0.0f, 0.0f }), left = swings({ -1.2f, 0.0f, 0.0f }), back = swings({ 0.0f, 0.0f, 1.2f }), slant = swings({ 0.85f, 0.0f, -0.85f });
		(void)back; (void)slant;
		for (int foot = 0; foot < 2; ++foot)
		{
			const float side = foot == 0 ? -1.0f : 1.0f;
			EXPECT_GT(front.second[foot].z - front.first[foot].z, 0.4f);
			for (const auto& aside : { right, left })
			{
				EXPECT_GT(aside.second[foot].x - aside.first[foot].x, 0.15f);
				EXPECT_LT(aside.second[foot].z - aside.first[foot].z, 0.1f);
				EXPECT_GT((side > 0.0f ? aside.first[foot].x : -aside.second[foot].x), 0.03f) << "the legs don't cross";
				EXPECT_NEAR(aside.second[foot].y, front.second[foot].y, 0.03f);
				EXPECT_NEAR(aside.first[foot].y, front.first[foot].y, 0.03f);
			}
		}
		// Somebody who stands gets shoved, and slows down as they are asked to.
		for (const glm::vec2& shove : { glm::vec2(0.8f, 0.0f), glm::vec2(-0.8f, 0.0f), glm::vec2(0.0f, 0.8f), glm::vec2(0.0f, -0.8f) })
		{
			push(glm::vec3(0.0f));
			muscles.Forget(Physics);
			std::array<glm::vec3, 2> start, now;
			int first = -1;
			float farthest = 0.0f;
			for (int i = 0; i < 90; ++i)
			{
				person.GetComponent<AnimatorComponent>().MoveSpeed = muscles.GetMotionSpeed();
				MotionSystem::Update(*Level, PersonMuscles::TurnSeconds);
				muscles.Want(reader.Read(*Level), PersonMuscles::TurnSeconds);
				if (i == 10)
					push({ shove.x, 0.0f, shove.y });
				else if (i > 10)
					push({ muscles.GetAsked().x, 0.0f, muscles.GetAsked().y });
				muscles.See(Physics, glm::vec3(0.0f), 0.0f, seen.data());
				now = { footWanted(0), footWanted(1) };
				if (i == 10)
					start = now;
				for (int foot = 0; i > 10 && foot < 2; ++foot)
				{
					const glm::vec3 step = now[foot] - start[foot];
					if (first < 0 && now[foot].y - now[1 - foot].y > 0.03f)
						first = foot;
					farthest = std::max(farthest, glm::dot(glm::vec2(step.x, step.z), glm::normalize(shove)));
				}
				EXPECT_GT(now[1].x - now[0].x, 0.05f) << "the legs don't cross";
				if (i <= 10 || i >= 60) // Two seconds are enough.
					EXPECT_EQ(muscles.Yields(), i == 10) << i;
			}
			EXPECT_GT(farthest, 0.12f);
			EXPECT_LT(farthest, 0.35f);
			EXPECT_NE(first, -1);
			if (shove.x != 0.0f) // The foot on that side goes first.
				EXPECT_EQ(first, shove.x > 0.0f ? 1 : 0);
			for (int foot = 0; foot < 2; ++foot)
				EXPECT_LT(glm::distance(now[foot], start[foot]), 0.04f) << "they stand again";
			EXPECT_LT(glm::length(muscles.GetAsked()), 0.01f);
		}
		// To the left looks like to the right in a mirror.
		EXPECT_NEAR(left.first[0].x, -right.second[1].x, 0.03f);
		EXPECT_NEAR(left.second[0].x, -right.first[1].x, 0.03f);
	}

	// Motions can do what no body can: drop in no time, stand with the weight beside the feet, or have a foot somewhere
	// else from one moment to the next.
	TEST_F(PersonMuscleTests, AsksOnlyForWhatABodyCanDo)
	{
		MakeFloor();
		Entity person = Load(*Level);
		PersonBody body;
		PersonBody::Objects objects;
		ASSERT_EQ(body.Measure(*Level, person, [&](entt::entity bone) { return Level->GetRegistry().get<TransformComponent>(bone); }, 0.0f, objects), "");
		PersonReader reader;
		reader.Start(*Level, person, objects);
		const auto poseOf = [&](const char* name)
		{
			auto& animator = person.GetComponent<AnimatorComponent>();
			animator.FadeTime = 0.0f;
			animator.Play(Find(std::string("models/Person/") + name + ".motion"));
			for (int i = 0; i < 5; ++i)
				MotionSystem::Update(*Level, PersonMuscles::TurnSeconds);
			return reader.Read(*Level);
		};
		const PersonPose low = poseOf("Crouch"), stands = poseOf("Idle");
		ASSERT_LT(low.HipsHeight, stands.HipsHeight - 0.3f);
		AddPersonBodies(*Level, body, objects, 0x0001, 0xFFFF, -1);
		Physics.OnUpdate(0.0f);
		PersonMuscles muscles;
		muscles.Start(*Level, body, objects, {});

		// All parts go down together, and not faster than one falls.
		constexpr float turn = PersonMuscles::TurnSeconds;
		const auto wait = [&](const PersonPose& pose, float seconds) { for (float time = 0.0f; time < seconds; time += turn) muscles.Want(pose, turn); };
		wait(stands, 0.5f);
		float took = 0.0f;
		for (float before = muscles.GetWanted().HipsHeight; before > low.HipsHeight + 0.01f && took < 2.0f; took += turn)
		{
			muscles.Want(low, turn);
			const float now = muscles.GetWanted().HipsHeight, way = (stands.HipsHeight - now) / (stands.HipsHeight - low.HipsHeight);
			EXPECT_LT(before - now, 1.0f * turn);
			const float turned = glm::angle(glm::normalize(glm::conjugate(stands.Turns[PersonBody::Hips]) * muscles.GetWanted().Turns[PersonBody::Hips])), all = glm::angle(glm::normalize(glm::conjugate(stands.Turns[PersonBody::Hips]) * low.Turns[PersonBody::Hips]));
			EXPECT_NEAR(turned / all, way, 0.1f);
			before = now;
		}
		EXPECT_GT(took, 0.3f);
		EXPECT_LT(took, 0.7f);

		// Wherever the motion has the weight, it ends up above the feet.
		const auto weightOf = [&](const PersonPose& pose, float onLeft = 0.5f)
		{
			std::array<glm::quat, PersonBody::PartCount> turns;
			std::array<glm::vec3, PersonBody::PartCount> places;
			glm::vec3 all(0.0f), feet(0.0f);
			for (uint32_t i = 0; i < PersonBody::PartCount; ++i)
			{
				const auto& part = body.Parts[i];
				turns[i] = i == 0 ? pose.Turns[0] : turns[part.Parent] * pose.Turns[i];
				places[i] = i == 0 ? glm::vec3(0.0f) : places[part.Parent] + turns[part.Parent] * part.Offset;
				all += (places[i] + turns[i] * part.Middle) * (part.Mass / body.Mass);
				if (i == PersonBody::FootL || i == PersonBody::FootR)
					feet += (places[i] + turns[i] * part.Middle) * (i == PersonBody::FootL ? onLeft : 1.0f - onLeft);
			}
			return glm::length(glm::vec2(all.x - feet.x, all.z - feet.z));
		};
		for (const glm::vec3& aside : { glm::vec3(0.0f, 0.0f, 0.05f), glm::vec3(0.0f, 0.0f, -0.12f), glm::vec3(0.08f, 0.0f, 0.0f) })
		{
			PersonPose tilted = low;
			for (const uint32_t upper : { PersonBody::UpperLegL, PersonBody::UpperLegR })
				body.PutFoot(tilted, upper, body.GetFoot(tilted, upper) + aside);
			wait(tilted, 2.0f);
			EXPECT_LT(weightOf(muscles.GetWanted()), 0.04f); // Moving the legs moves some of the weight too.
			for (const uint32_t upper : { PersonBody::UpperLegL, PersonBody::UpperLegR })
				EXPECT_NEAR(body.GetFoot(muscles.GetWanted(), upper).y, body.GetFoot(tilted, upper).y, 0.01f) << "the feet stay on the ground";
		}

		PersonPose kicks = stands;
		body.PutFoot(kicks, PersonBody::UpperLegL, body.GetFoot(kicks, PersonBody::UpperLegL) + glm::vec3(0.0f, 0.3f, -0.35f));
		EXPECT_GT(weightOf(kicks, 0.0f), 0.1f);
		wait(kicks, 2.0f);
		EXPECT_LT(weightOf(muscles.GetWanted(), 0.0f), 0.05f) << "above the foot that stands";

		// The body stands with its feet side by side. For a motion with one foot ahead, that one has to step there.
		PersonPose apart = stands;
		body.PutFoot(apart, PersonBody::UpperLegL, body.GetFoot(apart, PersonBody::UpperLegL) + glm::vec3(0.0f, 0.03f, -0.17f));
		body.PutFoot(apart, PersonBody::UpperLegR, body.GetFoot(apart, PersonBody::UpperLegR) + glm::vec3(0.0f, 0.03f, 0.17f));
		std::vector<float> seen(PersonMuscles::InputCount);
		const auto live = [&](const PersonPose& pose) { muscles.Want(pose, turn); muscles.See(Physics, glm::vec3(0.0f), 0.0f, seen.data()); };
		muscles.Forget(Physics);
		for (int i = 0; i < 10; ++i)
			live(stands);
		EXPECT_FALSE(muscles.Yields());
		const std::array<glm::vec3, 2> from = { body.GetFoot(muscles.GetWanted(), PersonBody::UpperLegL), body.GetFoot(muscles.GetWanted(), PersonBody::UpperLegR) };
		live(apart);
		EXPECT_TRUE(muscles.Yields());
		float high = 0.0f, nearest = 1e9f;
		for (int i = 0; i < 20; ++i)
		{
			live(apart);
			const glm::vec3 left = body.GetFoot(muscles.GetWanted(), PersonBody::UpperLegL), right = body.GetFoot(muscles.GetWanted(), PersonBody::UpperLegR);
			if (i == 0) // It begins where the feet are.
				EXPECT_LT(std::max(glm::distance(glm::vec2(left.x, left.z), glm::vec2(from[0].x, from[0].z)), glm::distance(glm::vec2(right.x, right.z), glm::vec2(from[1].x, from[1].z))), 0.06f);
			high = std::max(high, std::abs(left.y - right.y));
			nearest = std::min(nearest, std::abs(right.z - left.z - 0.34f));
		}
		EXPECT_GT(high, 0.05f) << "one foot is in the air";
		EXPECT_LT(nearest, 0.1f);
	}

	TEST_F(PersonMuscleTests, PractisesMotionsOfYourOwn)
	{
		std::vector<Entity> pupils;
		PersonSchoolSettings settings;
		settings.Pupils = 24;
		settings.Learning.HiddenLayers = { 8 };
		const AssetID crouch = Find("models/Person/Crouch.motion"), creep = Find("models/Person/CrouchWalk.motion");
		settings.Exercises = { { crouch, 0.0f }, { creep, 1.1f } };
		PersonSchool school([&](Scene& scene) { pupils.push_back(pupils.empty() ? Load(scene) : scene.DuplicateEntity(pupils[0])); return pupils.back(); }, settings);
		ASSERT_EQ(school.GetProblem(), "");
		int crouches = 0, creeps = 0, usual = 0;
		for (int i = 0; i < 8; ++i)
		{
			school.TeachLesson();
			for (Entity pupil : pupils)
			{
				const AssetID plays = pupil.GetComponent<AnimatorComponent>().MotionID;
				crouches += plays == crouch;
				creeps += plays == creep;
				usual += !plays;
			}
		}
		EXPECT_GT(crouches, 0);
		EXPECT_GT(creeps, 0);
		EXPECT_GT(usual, 2 * (crouches + creeps)) << "most of the time they stand, walk and run";
	}

	TEST_F(PersonTests, FallsAndGetsUpAgain)
	{
		for (const glm::vec3& way : { glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(1.0f, 0.0f, 0.2f) })
		{
			People.Hit(Person, way * 500.0f, Bone("Chest"));
			ASSERT_LT(PlayUntil(PersonState::Fallen, 3.0f), 3.0f);
			Play(0.8f);
			EXPECT_LT(Bone("Hips").y, 0.5f);
			ASSERT_LT(PlayUntil(PersonState::GettingUp, 8.0f), 8.0f);
			const glm::vec3 lay = Bone("Hips");
			Play(2.0f * Frame);
			EXPECT_LT(glm::distance(lay, Bone("Hips")), 0.08f); // Nothing jumps.
			ASSERT_LT(PlayUntil(PersonState::Acting, 6.0f), 6.0f);
			Play(0.6f);
			EXPECT_EQ(StateOf(), PersonState::Acting);
			EXPECT_NEAR(Bone("Hips").y, 0.95f, 0.06f);
			EXPECT_LT(glm::distance(glm::vec2(lay.x, lay.z), glm::vec2(Bone("Hips").x, Bone("Hips").z)), 1.2f);
			EXPECT_EQ(Physics.GetStats().Bodies, 1u);
		}
	}

	TEST_F(PersonTests, StaysDownWhileLimp)
	{
		Person.GetComponent<PersonComponent>().IsLimp = true;
		Play(6.0f);
		EXPECT_EQ(StateOf(), PersonState::Fallen);
		EXPECT_LT(Bone("Hips").y, 0.35f);
		EXPECT_LT(Bone("Head").y, 0.45f);
		Person.GetComponent<PersonComponent>().IsLimp = false;
		ASSERT_LT(PlayUntil(PersonState::Acting, 8.0f), 8.0f);
		EXPECT_EQ(Physics.GetStats().Bodies, 1u);
	}

	TEST_F(PersonTests, ComingAndGoingLeavesNothingBehind)
	{
		People.MakeReal(Person);
		Play(0.2f);
		EXPECT_EQ(Physics.GetStats().Bodies, 1u + PersonBody::PartCount);
		Person.RemoveComponent<PersonComponent>();
		Play(0.1f);
		EXPECT_EQ(Physics.GetStats().Bodies, 1u);
		EXPECT_EQ(People.GetStats().People, 0u);

		Person.AddComponent<PersonComponent>();
		People.MakeReal(Person);
		Play(0.2f);
		Level->DestroyEntity(Person);
		Play(0.1f);
		EXPECT_EQ(Physics.GetStats().Bodies, 1u);

		Entity box = Level->CreateEntity("Not a person");
		box.AddComponent<AnimatorComponent>();
		box.AddComponent<PersonComponent>();
		People.Hit(box, { 100.0f, 0.0f, 0.0f }, glm::vec3(0.0f));
		Play(0.1f);
		EXPECT_EQ(People.GetStats().People, 0u);
	}

	TEST_F(PersonTests, IsSavedAndCopied)
	{
		auto& person = Person.GetComponent<PersonComponent>();
		person.HitAt = 0.7f;
		person.Strength = 1.2f;
		person.DownTime = 3.0f;
		person.State = PersonState::Fallen;
		Entity copy = Level->DuplicateEntity(Person);
		const auto& own = copy.GetComponent<PersonComponent>();
		EXPECT_EQ(own.HitAt, 0.7f);
		EXPECT_EQ(own.Strength, 1.2f);
		EXPECT_EQ(own.DownTime, 3.0f);
		EXPECT_EQ(own.GetUpFromBackID, person.GetUpFromBackID);
		EXPECT_EQ(own.State, PersonState::Acting);
	}

	// How long people take, for one picture of 60 a second: those who are moved by motions, and those with a real body
	TEST_F(PersonTests, DISABLED_HowLongPeopleTake)
	{
		Entity crate = Make(Collider3DComponent::Box(glm::vec3(0.1f)), { 500.0f, 0.1f, 0.0f }, BodyType::Dynamic);
		std::vector<Entity> all = { Person };
		const auto placeOf = [](size_t i) { return glm::vec3((i % 32) * 3.0f - 46.5f, 0.0f, 46.5f - (i / 32) * 3.0f); }; // All of them on the floor
		Transform(Person).Position = placeOf(0);
		for (const size_t count : { 1, 20, 100, 1000 })
		{
			for (size_t i = all.size(); i < count; ++i)
			{
				all.push_back(Level->DuplicateEntity(Person));
				Transform(all.back()).Position = placeOf(i);
			}
			for (const bool isReal : { false, true })
			{
				if (isReal && count > 100)
					break;
				for (Entity person : all)
				{
					person.GetComponent<PersonComponent>().IsAlwaysReal = isReal;
					person.GetComponent<PersonComponent>().Move = isReal ? glm::vec3(0.0f, 0.0f, -1.4f) : glm::vec3(0.0f);
					person.GetComponent<AnimatorComponent>().MoveSpeed = 1.4f;
				}
				Play(2.0f);
				float own = 0.0f, steps = 0.0f, motions = 0.0f;
				for (int i = 0; i < 300; ++i)
				{
					Play(Frame);
					own += People.GetStats().Milliseconds / 300.0f;
					steps += Physics.GetStats().TotalMilliseconds / 300.0f;
					motions += Motions.GetStats().Milliseconds / 300.0f;
				}
				std::cout << count << (isReal ? " with a real body" : " moved by motions") << ": people " << own << " ms, physics " << steps << " ms, motions " << motions << " ms, " << People.GetStats().Real << " real" << std::endl;
			}
			for (Entity person : all) // Back to the motions
				person.GetComponent<PersonComponent>().IsAlwaysReal = false;
			Play(3.0f);
		}
	}

	TEST_F(PersonTests, DISABLED_WhoKeepsTheBalance)
	{
		for (const auto& [name, speed] : { std::pair("Idle", 0.0f), std::pair("Wave", 0.0f), std::pair("Crouch", 0.0f), std::pair("CrouchWalk", 1.1f) })
			std::cout << name << ": " << HowManyStay(name, speed, 64) << " of 64 stay on their feet" << std::endl;
	}

	std::shared_ptr<const Brain> GetExamined()
	{
		if (const char* file = std::getenv("PILLAR_BRAIN"))
			return Brain::Load(std::filesystem::u8path(file));
		return AssetRegistry::Get().GetBrain(AssetRegistry::Get().FindByPath("brains/person.brain"));
	}

	// How good the brain in the Sandbox is, or another one: set PILLAR_BRAIN=lesson_01000.brain
	TEST_F(PersonMuscleTests, DISABLED_ExamineTheBrain)
	{
		const auto brain = GetExamined();
		ASSERT_NE(brain, nullptr);
		for (const float hardness : { 0.0f, 0.5f, 1.0f })
		{
			Entity first;
			PersonSchoolSettings settings;
			settings.Pupils = 512;
			PersonSchool school([&](Scene& scene) { return first = first ? scene.DuplicateEntity(first) : Load(scene); }, settings);
			ASSERT_EQ(school.GetProblem(), "");
			school.SetHardness(hardness);
			for (const Brain* one : { static_cast<const Brain*>(nullptr), brain.get() })
			{
				const auto report = school.Examine(one, 20.0f);
				std::cout << (one ? "With the brain" : "Without a brain") << ", pushes " << hardness << ": score " << report.Reward << ", " << report.Falls << " falls a minute, speed off by " << report.SpeedOff << std::endl;
			}
		}
	}

	// The same shove for everybody, from all sides
	TEST_F(PersonMuscleTests, DISABLED_WhoCatchesThemselves)
	{
		const auto brain = GetExamined();
		ASSERT_NE(brain, nullptr);
		Entity first;
		PersonSchoolSettings settings;
		settings.Pupils = 400;
		PersonSchool school([&](Scene& scene) { return first = first ? scene.DuplicateEntity(first) : Load(scene); }, settings);
		ASSERT_EQ(school.GetProblem(), "");
		for (const float speed : { 0.0f, 1.4f, 3.0f })
			for (const float shove : { 0.4f, 0.8f, 1.2f, 1.6f })
			{
				const auto share = school.TryShoves(brain.get(), speed, shove);
				float sum = 0.0f;
				std::cout << "At " << speed << " m/s, shoved by " << shove << " m/s to the front, and on to the right:";
				for (const float it : share)
				{
					std::cout << ' ' << std::lround(it * 100.0f) << '%';
					sum += it / share.size();
				}
				std::cout << ". All: " << std::lround(sum * 100.0f) << '%' << std::endl;
			}
	}

} // namespace
