#include "PersonSchool.h"
#include "PersonMuscles.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include "Pillar/ECS/Components/Motion/FeetComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/MotionSystem.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <random>
#include <utility>
#include <vector>

namespace Pillar {

	namespace {

		constexpr float TurnSeconds = PersonMuscles::TurnSeconds;
		constexpr uint16_t OnlyPupils = 0x8000, OnlyGround = 0x0001; // They don't touch each other.
		constexpr float LongestTry = 14.0f; // Seconds. Then it starts again somewhere else.
		constexpr size_t PerThread = 16;
		constexpr float StepHeight = 0.16f, StepDepth = 0.32f;
		constexpr int StepsUp = 8; // Of each flight of stairs. Then they go down again.

		float Bell(float value, float width) { return std::exp(-(value * value) / (width * width)); }

	}

	struct PersonSchool::Class
	{
		enum class Ground { Flat, Bumps, Stairs };
		struct Pupil
		{
			Entity Person;
			PersonBody Body;
			PersonBody::Objects Objects;
			PersonReader Reader;
			PersonMuscles Muscles;
			Ground WalksOn = Ground::Flat;
			glm::vec2 Move{ 0.0f }; // To the right and back, compared to where they look
			float Turn = 0.0f, UntilWish = 0.0f, UntilPush = 0.0f, Age = 0.0f;
			std::array<glm::quat, 4> Arms; // What else the arms do, such as waving or carrying something
			bool UsesArms = false;
			bool HasExercise = false; // Does one of the extra motions
			float Crouch = 0.0f, WantedCrouch = 0.0f; // Bent low, up to 1
			float CrouchSpeed = 1.2f, Ahead = 0.0f, Leans = 1.0f, Back = 0.19f; // And how: how quickly, one foot ahead, how far forward, and where the hips are
			glm::vec3 Speed{ 0.0f }; // When it was put there
			int Shove = -1; // The one it got last
			float SinceShove = 0.0f;
		};

		PersonSchoolSettings Settings;
		std::string Problem;
		std::unique_ptr<Scene> Yard;
		std::unique_ptr<PhysicsSystem> Physics;
		std::vector<Pupil> Pupils;
		std::unique_ptr<BrainTrainer> Trainer;
		std::mt19937 Random;
		std::vector<float> Seen, Moves, Rewards;
		std::vector<uint8_t> Ended, Stopped;
		// How hard the shoves are for each way of moving and each direction. All start gently, and get as hard as they can
		// take. Otherwise nobody would notice that they never catch themselves to the back, as long as all the others go well.
		static constexpr int Ways = 8, Paces = 4; // Standing, walking, running, and crouching
		std::array<float, size_t(Ways * Paces)> Shoves{};
		std::array<float, 2> Deepest{ 0.4f, 0.4f }; // The deepest squat in one place and while they go, the same way
		float& DeepestFor(const Pupil& pupil) { return Deepest[pupil.Move == glm::vec2(0.0f) ? 0 : 1]; }
		bool Adapts = true;
		float Later = -1.0f; // How long the turn has been going on. Below 0: nobody moves.
		float Hardness = 0.0f;
		Report LastReport;
		float Falls = 0.0f, OwnFalls = 0.0f, SpeedOff = 0.0f, RewardSum = 0.0f, Turns = 0.0f; // Since the lesson began

		float Some(float from, float to) { return std::uniform_real_distribution<float>(from, to)(Random); }
		TransformComponent& TransformOf(entt::entity entity) { return Yard->GetRegistry().get<TransformComponent>(entity); }

		Class(const std::function<Entity(Scene&)>& make, const PersonSchoolSettings& settings)
			: Settings(settings)
			, Random(settings.Seed)
		{
			Settings.Pupils = std::max(settings.Pupils, 1u);
			Yard = std::make_unique<Scene>("School for people");
			Physics = std::make_unique<PhysicsSystem>();
			Physics->OnAttach(Yard.get());
			Physics->AddStepWork([this](float seconds)
			{
				if (Later < 0.0f)
					return;
				ForAll([&](size_t i) { Pupils[i].Muscles.Pull(*Yard, Later); });
				Later += seconds;
			});
			BuildYard();
			Pupils.resize(Settings.Pupils);
			for (uint32_t i = 0; i < Pupils.size(); ++i)
			{
				Enrol(Pupils[i], make(*Yard), i);
				if (!Problem.empty())
					return;
			}
			for (int i = 0; i < 2; ++i) // The second time, it is known how fast everything moves.
			{
				MotionSystem::Update(*Yard, TurnSeconds);
				ForAll([&](size_t k) { Pupils[k].Muscles.Want(Pupils[k].Reader.Read(*Yard), TurnSeconds); });
			}
			for (Pupil& pupil : Pupils)
			{
				pupil.Reader.Apply(*Yard);
				AddPersonBodies(*Yard, pupil.Body, pupil.Objects, OnlyPupils, OnlyGround);
				pupil.Muscles.Relax(*Yard, 1.0f);
				Place(pupil);
				pupil.Age = Some(0.0f, LongestTry); // Not all at the same time
			}
			Physics->OnUpdate(1.0f / 60.0f);

			Seen.resize(size_t(PersonMuscles::InputCount) * Pupils.size());
			Moves.assign(size_t(PersonMuscles::OutputCount) * Pupils.size(), 0.0f);
			Rewards.resize(Pupils.size());
			Ended.resize(Pupils.size());
			Stopped.resize(Pupils.size());
			Trainer = std::make_unique<BrainTrainer>(PersonMuscles::InputCount, PersonMuscles::OutputCount, Settings.Pupils, settings.Learning, settings.Seed);
			Trainer->UseMirror(PersonMuscles::GetMirror());
			Look();
		}

		~Class() { Physics->OnDetach(); }

		template <typename Function>
		void ForAll(const Function& work)
		{
			ParallelForRanges(Pupils.size(), PerThread, [&](size_t begin, size_t end)
			{
				for (size_t i = begin; i < end; ++i)
					work(i);
			});
		}

		void Enrol(Pupil& pupil, Entity person, uint32_t number)
		{
			if (!person || !person.HasComponent<AnimatorComponent>())
			{
				Problem = "A person needs an AnimatorComponent with motions for standing and walking.";
				return;
			}
			pupil.Person = person;
			auto& transform = person.GetComponent<TransformComponent>();
			transform.Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
			transform.Scale = glm::vec3(number == 0 ? 1.0f : Some(0.88f, 1.12f)); // People aren't all alike.
			if (person.HasComponent<CharacterComponent>())
				person.RemoveComponent<CharacterComponent>();
			if (person.HasComponent<Collider3DComponent>())
				person.RemoveComponent<Collider3DComponent>();
			for (Entity below : Yard->GetEntityAndDescendants(person))
				if (below.HasComponent<MeshRendererComponent>()) // Nobody looks.
					below.RemoveComponent<MeshRendererComponent>();
			Problem = pupil.Body.Measure(*Yard, person, [&](entt::entity bone) { return TransformOf(bone); }, 0.0f, pupil.Objects);
			if (!Problem.empty())
				return;
			pupil.WalksOn = number % 4 < 2 ? Ground::Flat : number % 4 == 2 ? Ground::Bumps : Ground::Stairs;
			auto& animator = person.GetComponent<AnimatorComponent>();
			animator.StartsAt = Some(0.0f, 1.0f);
			animator.MoveSpeed = Some(0.0f, 1.5f);
			if (pupil.WalksOn != Ground::Flat)
				person.GetOrAddComponent<FeetComponent>().GroundMask = OnlyGround;
			else if (person.HasComponent<FeetComponent>())
				person.RemoveComponent<FeetComponent>();
			pupil.Reader.Start(*Yard, person, pupil.Objects);
			PersonMuscles::Settings needs;
			needs.GroundMask = OnlyGround;
			needs.Strength = number == 0 ? 1.0f : Some(0.85f, 1.25f);
			pupil.Muscles.Start(*Yard, pupil.Body, pupil.Objects, needs);
		}

		static constexpr int Tiles = 44;
		static constexpr float Tile = 0.8f, Edge = 6.0f, Width = Tiles * Tile;
		static constexpr float Flight = StepsUp * 2 * StepDepth + 2.4f; // Up, a landing, down and a landing
		void BuildYard()
		{
			const auto add = [&](const glm::vec3& middle, const glm::vec3& half)
			{
				Entity box = Yard->CreateEntity("Ground");
				box.GetComponent<TransformComponent>().Position = middle;
				box.AddComponent<Collider3DComponent>(Collider3DComponent::Box(half)).Friction = 0.8f;
			};
			add({ 0.0f, -1.0f, 0.0f }, { 4000.0f, 1.0f, 4000.0f });
			for (int x = 0; x < Tiles; ++x)
				for (int z = 0; z < Tiles; ++z)
				{
					const float height = Some(0.0f, std::max(Settings.Bumps, 0.0f));
					if (height > 0.01f)
						add({ Edge + (x + 0.5f) * Tile, height * 0.5f, (z + 0.5f - Tiles * 0.5f) * Tile }, { Tile * 0.5f, height * 0.5f, Tile * 0.5f });
				}
			for (int flight = 0; flight < 6; ++flight)
				for (int step = 0; step < StepsUp; ++step) // Each one is a slab from here to the same step on the way down.
				{
					const float start = Edge * 2.0f + Width + flight * Flight + step * StepDepth, end = Edge * 2.0f + Width + flight * Flight + (StepsUp * 2 - step) * StepDepth + 1.2f;
					add({ (start + end) * 0.5f, (step + 0.5f) * StepHeight, 0.0f }, { (end - start) * 0.5f, StepHeight * 0.5f, Width * 0.5f });
				}
		}

		// Puts a pupil down somewhere, in the middle of the motion.
		void Place(Pupil& pupil)
		{
			auto& transform = TransformOf(pupil.Person);
			glm::vec3 place(0.0f, 0.0f, Some(-0.4f, 0.4f) * Width);
			float look = Some(-glm::pi<float>(), glm::pi<float>());
			if (pupil.WalksOn == Ground::Flat)
				place.x = -Edge - Some(0.1f, 0.9f) * Width;
			else if (pupil.WalksOn == Ground::Bumps)
				place.x = Edge + Some(0.1f, 0.9f) * Width;
			else
			{
				// On a landing, looking along the stairs
				place.x = Edge * 2.0f + Width + std::floor(Some(0.0f, 5.99f)) * Flight - 0.6f;
				look = (Some(0.0f, 1.0f) < 0.5f ? 0.5f : -0.5f) * glm::pi<float>() + Some(-0.3f, 0.3f);
			}
			const RaycastHit below = Physics->Raycast(place + glm::vec3(0.0f, 5.0f, 0.0f), place - glm::vec3(0.0f, 1.0f, 0.0f), OnlyGround);
			place.y = (below ? below.Point.y : 0.0f) + (pupil.WalksOn == Ground::Bumps ? Settings.Bumps * 0.6f : 0.01f);
			transform.Position = place;
			transform.Rotation = glm::angleAxis(look, glm::vec3(0.0f, 1.0f, 0.0f));
			pupil.Speed = transform.Rotation * glm::vec3(0.0f, 0.0f, -pupil.Person.GetComponent<AnimatorComponent>().MoveSpeed);
			// Some begin in the middle of a stumble.
			glm::quat tilt(1.0f, 0.0f, 0.0f, 0.0f);
			glm::vec3 off(0.0f);
			if (Some(0.0f, 1.0f) < 0.35f)
			{
				const float way = Some(0.0f, glm::two_pi<float>()), much = 0.1f + 0.9f * Hardness;
				tilt = glm::angleAxis(Some(0.0f, 0.3f) * much, glm::vec3(std::cos(way), 0.0f, std::sin(way)));
				off = glm::vec3(Some(-1.0f, 1.0f), 0.0f, Some(-1.0f, 1.0f)) * much;
			}
			pupil.Muscles.Launch(*Physics, tilt * transform.Rotation, pupil.Speed + off, &place);
			pupil.Age = -1.0f; // Its muscles have to look round first.
			pupil.UntilPush = Some(1.0f, 4.0f);
			pupil.Shove = -1;
			MakeWish(pupil);
		}
		void Begin(Pupil& pupil)
		{
			pupil.Age = 0.0f;
			pupil.Muscles.Forget(*Physics, pupil.Speed);
		}

		// Somewhere new to go to
		void MakeWish(Pupil& pupil)
		{
			pupil.UntilWish = Some(2.0f, 6.0f);
			if ((pupil.UsesArms = Some(0.0f, 1.0f) < 0.3f))
				for (glm::quat& arm : pupil.Arms)
				{
					const glm::vec3 way(Some(-1.0f, 1.0f), Some(-1.0f, 1.0f), Some(-1.0f, 1.0f));
					arm = glm::angleAxis(Some(0.0f, 1.0f), way / std::max(glm::length(way), 0.1f));
				}
			const float kind = Some(0.0f, 1.0f) * 1.1f - 0.1f, top = glm::mix(1.6f, Settings.TopSpeed, Hardness);
			if (Adapts && pupil.WantedCrouch > 0.0f && pupil.Age >= 0.0f) // It got through the last one.
				DeepestFor(pupil) = std::min(DeepestFor(pupil) + 0.004f, 1.1f);
			auto& animator = pupil.Person.GetComponent<AnimatorComponent>();
			pupil.HasExercise = !Settings.Exercises.empty() && pupil.WalksOn != Ground::Stairs && Some(0.0f, 1.0f) < 0.2f;
			if (pupil.HasExercise)
			{
				const auto& exercise = Settings.Exercises[std::uniform_int_distribution<size_t>(0, Settings.Exercises.size() - 1)(Random)];
				animator.FadeTime = Some(0.15f, 0.6f);
				animator.Play(exercise.MotionID);
				pupil.UsesArms = false;
				pupil.WantedCrouch = pupil.Turn = 0.0f;
				pupil.Move = { 0.0f, -exercise.MoveSpeed * pupil.Person.GetComponent<TransformComponent>().Scale.y };
				return;
			}
			animator.Stop();
			pupil.WantedCrouch = Some(0.0f, 1.0f) < 0.2f ? Some(0.3f, 1.0f) : 0.0f;
			if (pupil.WantedCrouch > 0.0f)
			{
				pupil.CrouchSpeed = Some(0.0f, 1.0f) < 0.5f ? Some(0.8f, 2.0f) : Some(2.0f, 6.0f); // Animators can be very quick.
				pupil.Ahead = Some(-1.0f, 1.0f);
				pupil.Leans = Some(0.5f, 1.25f);
				pupil.Back = 0.13f + 0.06f * pupil.Leans + Some(-0.13f, 0.05f); // The weight is anywhere from the heels to the toes.
				if ((pupil.UsesArms = Some(0.0f, 1.0f) < 0.6f)) // Mostly in front
				{
					const float forward = Some(-0.2f, 1.4f), bends = Some(0.0f, 0.9f);
					for (uint32_t arm = 0; arm < 4; ++arm)
					{
						const PersonBody::Part& part = pupil.Body.Parts[PersonBody::UpperArmL + arm];
						const glm::vec3 axis = part.IsHinge ? part.Axis : glm::conjugate(part.Turn) * glm::vec3(1.0f, 0.0f, 0.0f);
						pupil.Arms[arm] = glm::angleAxis((part.IsHinge ? bends : forward) + Some(-0.15f, 0.15f), glm::normalize(axis));
					}
				}
			}
			pupil.Turn = 0.0f;
			pupil.Move = glm::vec2(0.0f);
			if (kind < (pupil.WantedCrouch > 0.0f ? 0.5f : 0.25f)) // Stand still, or squat in one place.
			{
				pupil.WantedCrouch *= Deepest[0];
				return;
			}
			pupil.WantedCrouch *= Deepest[1];
			const float pace = pupil.WalksOn == Ground::Stairs ? Some(0.6f, std::min(top, 2.2f)) : pupil.WantedCrouch > 0.0f ? Some(0.4f, 1.4f) : Some(0.4f, top);
			pupil.Move = { 0.0f, -pace };
			if (kind > 0.85f) // A few steps to the side or back
				pupil.Move = { Some(-0.9f, 0.9f), Some(-0.2f, 0.9f) };
			if (pupil.WalksOn != Ground::Stairs && Some(0.0f, 1.0f) < 0.5f)
				pupil.Turn = Some(-1.0f, 1.0f) * 2.2f / std::max(pace, 1.0f);
		}

		// The motions go on, and everyone looks round.
		void Look()
		{
			for (Pupil& pupil : Pupils)
			{
				auto& animator = pupil.Person.GetComponent<AnimatorComponent>();
				animator.MoveSpeed = pupil.Muscles.GetMotionSpeed();
				if (pupil.Age < 0.0f)
					continue;
				auto& transform = pupil.Person.GetComponent<TransformComponent>();
				transform.Position = pupil.Muscles.GetPlace();
				transform.Rotation = pupil.Muscles.GetHeading();
			}
			MotionSystem::Update(*Yard, TurnSeconds);
			ForAll([&](size_t i)
			{
				Pupil& pupil = Pupils[i];
				PersonPose pose = pupil.Reader.Read(*Yard);
				if (pupil.UsesArms)
					for (uint32_t arm = 0; arm < 4; ++arm)
						pose.Turns[PersonBody::UpperArmL + arm] = pose.Turns[PersonBody::UpperArmL + arm] * pupil.Arms[arm];
				pupil.Crouch += glm::clamp(pupil.WantedCrouch - pupil.Crouch, -pupil.CrouchSpeed * TurnSeconds, pupil.CrouchSpeed * TurnSeconds);
				if (pupil.Crouch > 0.0f)
					BendLow(pupil, pose);
				pupil.Muscles.Want(pose, TurnSeconds);
				if (pupil.Age < 0.0f)
					Begin(pupil);
				const glm::quat base = pupil.Muscles.GetHeading();
				pupil.Muscles.See(*Physics, base * glm::vec3(pupil.Move.x, 0.0f, pupil.Move.y), pupil.Turn, &Seen[i * PersonMuscles::InputCount]);
			});
		}

		// No motion that every person has shows it, so the school does.
		static void BendLow(const Pupil& pupil, PersonPose& pose)
		{
			const PersonBody& body = pupil.Body;
			const float much = pupil.Crouch, length = body.LegLength, stands = 1.0f - std::min(glm::length(pupil.Move) / 0.8f, 1.0f);
			std::array<glm::vec3, 2> feet;
			std::array<glm::quat, 2> soles;
			const auto turnOf = [&](uint32_t upper) { return pose.Turns[PersonBody::Hips] * pose.Turns[upper] * pose.Turns[upper + 1]; };
			for (uint32_t k = 0; k < 2; ++k)
			{
				const uint32_t upper = PersonBody::UpperLegL + k * 3;
				feet[k] = body.GetFoot(pose, upper) + glm::vec3(0.0f, 0.46f, -pupil.Back + (k == 0 ? 0.15f : -0.15f) * pupil.Ahead * stands) * (much * length);
				soles[k] = turnOf(upper) * pose.Turns[upper + 2];
			}
			const glm::vec3 right(1.0f, 0.0f, 0.0f);
			const glm::quat chest = pose.Turns[PersonBody::Hips] * pose.Turns[PersonBody::Belly];
			pose.Turns[PersonBody::Hips] = glm::angleAxis(-0.7f * much * pupil.Leans, right) * pose.Turns[PersonBody::Hips];
			pose.Turns[PersonBody::Belly] = glm::normalize(glm::conjugate(pose.Turns[PersonBody::Hips]) * glm::angleAxis(-1.1f * much * pupil.Leans, right) * chest);
			pose.HipsHeight -= 0.46f * much * length;
			for (uint32_t k = 0; k < 2; ++k)
			{
				const uint32_t upper = PersonBody::UpperLegL + k * 3;
				body.PutFoot(pose, upper, feet[k]);
				pose.Turns[upper + 2] = glm::normalize(glm::conjugate(turnOf(upper)) * soles[k]);
			}
		}

		static float RewardFor(const PersonMuscles::Judgement& it)
		{
			// The pose counts most. With less, they soon went about with their arms spread like somebody on a tightrope,
			// because that is safest.
			// The speed counts twice: roughly, so that they find the way, and exactly, or they would creep along forever.
			const float good = 0.34f * std::exp(-it.PoseOff * 9.0f) + 0.06f * std::exp(-it.MotionOff * 0.06f) + 0.14f * std::exp(-it.FeetOff / (0.15f * 0.15f))
				+ 0.09f * Bell(it.HipsOff, 0.35f) + 0.07f * Bell(it.HeightOff, 0.08f) + 0.14f * Bell(it.SpeedOff, 0.16f) + 0.10f * Bell(it.SpeedOff, 0.05f) + 0.06f * Bell(it.TurnOff, 0.4f);
			const float bad = 0.035f * it.Effort + 0.020f * it.Haste + 0.05f * std::min(it.Slip, 1.0f);
			return good - bad;
		}

		void Push(Pupil& pupil)
		{
			pupil.UntilPush = Some(1.5f, 6.0f);
			if (pupil.Crouch > 0.0f && DeepestFor(pupil) < 0.7f)
				return; // One thing after the other
			const float speed = glm::length(pupil.Move);
			const int pace = pupil.WantedCrouch > 0.0f || pupil.HasExercise ? 3 : speed < 0.3f ? 0 : speed < 2.2f ? 1 : 2;
			// More often in the direction in which they aren't good yet
			int way = 0;
			float all = 0.0f;
			for (int i = 0; i < Ways; ++i)
			{
				const float weight = 1.3f - Shoves[pace * Ways + i];
				all += weight;
				if (Some(0.0f, all) < weight)
					way = i;
			}
			pupil.Shove = pace * Ways + way;
			pupil.SinceShove = 0.0f;
			// Mostly against the upper body, as punches, balls and shoulders do
			constexpr uint32_t targets[] = { PersonBody::Chest, PersonBody::Chest, PersonBody::Chest, PersonBody::Belly, PersonBody::Hips, PersonBody::Head, PersonBody::UpperArmL, PersonBody::UpperArmR, PersonBody::UpperLegL, PersonBody::UpperLegR, PersonBody::LowerLegL, PersonBody::LowerLegR };
			const uint32_t target = targets[static_cast<size_t>(Some(0.0f, 11.99f))];
			const float hard = (0.15f + 1.85f * Shoves[pupil.Shove] * Some(0.4f, 1.0f)) * Settings.Pushes * pupil.Body.Mass * (target >= PersonBody::UpperLegL ? 0.5f : target == PersonBody::Head ? 0.35f : target >= PersonBody::UpperArmL ? 0.6f : 1.0f);
			const float angle = (way + Some(-0.5f, 0.5f)) * glm::two_pi<float>() / Ways;
			const glm::vec3 point = Physics->GetCenterOfMass(pupil.Objects[target]) + glm::vec3(Some(-0.08f, 0.08f), Some(-0.08f, 0.08f), Some(-0.08f, 0.08f));
			pupil.Muscles.Hit(*Physics, target, pupil.Muscles.GetHeading() * glm::vec3(std::sin(angle), Some(-0.2f, 0.2f), -std::cos(angle)) * hard, point);
		}

		// Everyone does what the moves say, for two steps of the physics.
		void Move()
		{
			ForAll([&](size_t i) { Pupils[i].Muscles.Decide(&Moves[i * PersonMuscles::OutputCount]); });
			Later = 0.0f;
			Physics->OnUpdate(TurnSeconds);
			Later = -1.0f;
			Look();

			bool hasMoved = false;
			for (size_t i = 0; i < Pupils.size(); ++i)
			{
				Pupil& pupil = Pupils[i];
				const PersonMuscles::Judgement& judgement = pupil.Muscles.Judge();
				Rewards[i] = RewardFor(judgement);
				Ended[i] = judgement.IsDown;
				pupil.Age += TurnSeconds;
				Stopped[i] = !judgement.IsDown && pupil.Age >= LongestTry;
				SpeedOff += judgement.SpeedOff * std::sqrt(9.81f * pupil.Body.LegLength);
				RewardSum += Rewards[i];
				Falls += judgement.IsDown;
				Turns += 1.0f;
				if (pupil.Shove >= 0) // Three out of four should catch themselves.
				{
					const bool isOver = pupil.SinceShove > 2.5f;
					if (Adapts && (isOver || judgement.IsDown))
						Shoves[pupil.Shove] = glm::clamp(Shoves[pupil.Shove] + (isOver ? 0.004f : -0.012f), 0.0f, 1.0f);
					if (isOver || judgement.IsDown)
						pupil.Shove = -1;
					pupil.SinceShove += TurnSeconds;
				}
				else if (pupil.Crouch <= 0.0f && !pupil.HasExercise)
					OwnFalls += judgement.IsDown;
				else if (Adapts && judgement.IsDown && !pupil.HasExercise)
					DeepestFor(pupil) = std::max(DeepestFor(pupil) - 0.008f, 0.2f);

				pupil.UntilWish -= TurnSeconds;
				pupil.UntilPush -= TurnSeconds;
				if (Ended[i] || Stopped[i])
				{
					Place(pupil);
					hasMoved = true;
				}
				else if (pupil.UntilWish <= 0.0f)
					MakeWish(pupil);
				else if (pupil.UntilPush <= 0.0f)
					Push(pupil);
			}
			if (!hasMoved)
				return;
			ForAll([&](size_t i)
			{
				Pupil& pupil = Pupils[i];
				if (pupil.Age >= 0.0f)
					return;
				Begin(pupil);
				pupil.Muscles.See(*Physics, pupil.Muscles.GetHeading() * glm::vec3(pupil.Move.x, 0.0f, pupil.Move.y), pupil.Turn, &Seen[i * PersonMuscles::InputCount]);
			});
		}

		void Think(const Brain* brain)
		{
			ForAll([&](size_t i)
			{
				if (brain)
					brain->Think(&Seen[i * PersonMuscles::InputCount], &Moves[i * PersonMuscles::OutputCount]);
				else
					std::fill_n(&Moves[i * PersonMuscles::OutputCount], PersonMuscles::OutputCount, 0.0f);
			});
		}

		void StartCounting() { OwnFalls = Falls = SpeedOff = RewardSum = Turns = 0.0f; }
		void Count(Report& report) const
		{
			const float turns = std::max(Turns, 1.0f);
			report.Reward = RewardSum / turns;
			report.Falls = Falls / (turns * TurnSeconds / 60.0f);
			report.SpeedOff = SpeedOff / turns;
		}
	};

	PersonSchool::PersonSchool(const std::function<Entity(Scene&)>& make, const PersonSchoolSettings& settings)
		: m_Class(std::make_unique<Class>(make, settings))
	{
	}

	PersonSchool::~PersonSchool() = default;

	const std::string& PersonSchool::GetProblem() const { return m_Class->Problem; }
	const PersonSchool::Report& PersonSchool::GetReport() const { return m_Class->LastReport; }
	float PersonSchool::GetHardness() const { return m_Class->Hardness; }
	void PersonSchool::SetHardness(float hardness)
	{
		m_Class->Hardness = glm::clamp(hardness, 0.0f, 1.0f);
		m_Class->Shoves.fill(m_Class->Hardness);
	}

	bool PersonSchool::StartFrom(const Brain& brain)
	{
		return m_Class->Trainer && brain.Purpose == PersonMuscles::GetPurpose() && m_Class->Trainer->StartFrom(brain);
	}

	void PersonSchool::TeachLesson()
	{
		Class& all = *m_Class;
		if (!all.Trainer)
			return;
		const auto start = std::chrono::steady_clock::now();
		all.StartCounting();
		while (!all.Trainer->IsLessonFull())
		{
			all.Trainer->Choose(all.Seen.data(), all.Moves.data());
			all.Move();
			all.Trainer->Reward(all.Rewards.data(), all.Ended.data(), all.Stopped.data());
		}
		all.Trainer->Learn(all.Seen.data());
		all.Count(all.LastReport);
		all.LastReport.Lessons = all.Trainer->GetProgress().Lessons;
		all.LastReport.Wildness = all.Trainer->GetProgress().Noise;
		all.LastReport.Practice = all.Trainer->GetProgress().Turns * TurnSeconds / 3600.0f;
		all.LastReport.Seconds += std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
		// Whoever rarely falls without a shove can go faster, over higher bumps, and begin in worse stumbles.
		const float own = all.OwnFalls / (std::max(all.Turns, 1.0f) * TurnSeconds / 60.0f);
		all.Hardness = glm::clamp(all.Hardness + (own < 1.5f ? 0.004f : own > 4.0f ? -0.004f : 0.0f), 0.0f, 1.0f);
	}

	std::shared_ptr<Brain> PersonSchool::GetBrain() const
	{
		if (!m_Class->Trainer)
			return nullptr;
		auto brain = std::make_shared<Brain>(m_Class->Trainer->GetBrain());
		brain->Purpose = PersonMuscles::GetPurpose();
		return brain;
	}

	PersonSchool::Report PersonSchool::Examine(const Brain* brain, float seconds)
	{
		Class& all = *m_Class;
		Report report;
		if (!all.Trainer || (brain && (brain->GetInputCount() != PersonMuscles::InputCount || brain->GetOutputCount() != PersonMuscles::OutputCount)))
			return report;
		for (Class::Pupil& pupil : all.Pupils)
			all.Place(pupil);
		all.Look();
		all.StartCounting();
		all.Adapts = false;
		for (int turn = 0, count = static_cast<int>(seconds / TurnSeconds); turn < count; ++turn)
		{
			all.Think(brain);
			all.Move();
		}
		all.Adapts = true;
		all.Count(report);
		return report;
	}

	std::array<float, 8> PersonSchool::TryShoves(const Brain* brain, float speed, float shove)
	{
		Class& all = *m_Class;
		std::array<float, 8> share{};
		if (!all.Trainer || (brain && (brain->GetInputCount() != PersonMuscles::InputCount || brain->GetOutputCount() != PersonMuscles::OutputCount)))
			return share;
		const float hardness = std::exchange(all.Hardness, 0.0f);
		for (Class::Pupil& pupil : all.Pupils)
		{
			pupil.WalksOn = Class::Ground::Flat;
			if (pupil.Person.HasComponent<FeetComponent>())
				pupil.Person.RemoveComponent<FeetComponent>();
			pupil.Person.GetComponent<AnimatorComponent>().MoveSpeed = speed;
			all.Place(pupil);
			pupil.Move = { 0.0f, -speed };
			pupil.Turn = 0.0f;
			pupil.UsesArms = false;
			pupil.Crouch = pupil.WantedCrouch = 0.0f;
			pupil.Age = std::min(pupil.Age, 0.0f);
			pupil.UntilWish = pupil.UntilPush = 1e9f;
		}
		all.Adapts = false;
		all.Look();
		const size_t count = all.Pupils.size();
		std::vector<uint8_t> wasFirm(count, 1), fell(count, 0);
		const int before = static_cast<int>(1.5f / TurnSeconds), after = static_cast<int>(3.5f / TurnSeconds);
		for (int turn = 0; turn < before + after; ++turn)
		{
			all.Think(brain);
			if (turn == before)
				for (size_t i = 0; i < count; ++i)
				{
					Class::Pupil& pupil = all.Pupils[i];
					const float angle = i * glm::two_pi<float>() / count;
					const glm::vec3 way = pupil.Muscles.GetHeading() * glm::vec3(std::sin(angle), 0.0f, -std::cos(angle));
					pupil.Muscles.Hit(*all.Physics, PersonBody::Chest, way * shove * pupil.Body.Mass, all.Physics->GetCenterOfMass(pupil.Objects[PersonBody::Chest]));
				}
			all.Move();
			for (size_t i = 0; i < count; ++i)
				if (all.Ended[i])
					(turn < before ? wasFirm[i] : fell[i]) = turn < before ? 0 : 1;
		}
		std::array<float, 8> tried{};
		for (size_t i = 0; i < count; ++i)
			if (wasFirm[i]) // Some never got over how they began.
			{
				const size_t way = static_cast<size_t>(i * 8.0f / count + 0.5f) % 8;
				tried[way] += 1.0f;
				const float off = all.Pupils[i].Muscles.Judge().SpeedOff * std::sqrt(9.81f * all.Pupils[i].Body.LegLength);
				share[way] += fell[i] || off > 0.6f ? 0.0f : 1.0f;
			}
		for (size_t way = 0; way < 8; ++way)
			share[way] /= std::max(tried[way], 1.0f);
		all.Adapts = true;
		all.Hardness = hardness;
		return share;
	}

} // namespace Pillar
