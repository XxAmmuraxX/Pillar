#include "WalkingSchool.h"
#include "Muscles.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <vector>

namespace Pillar {

	namespace {

		constexpr float TurnSeconds = Muscles::TurnSeconds;
		constexpr uint16_t OnlyPupils = 0x8000, OnlyGround = 0x0001; // They don't touch each other.
		constexpr float LongestTry = 14.0f; // Seconds. Then it starts again somewhere else. Giants get more time.
		constexpr size_t PerThread = 16;

		template <typename... Components>
		void CopyComponents(Entity from, Entity to)
		{
			const auto copy = [&](auto* type)
			{
				using Component = std::remove_pointer_t<decltype(type)>;
				if (from.HasComponent<Component>())
					to.AddComponent<Component>(from.GetComponent<Component>());
			};
			(copy(static_cast<Components*>(nullptr)), ...);
		}

		// Only what matters for walking
		Entity CopyCreature(Entity from, Scene& scene)
		{
			Entity to = scene.CreateEntity("Pupil");
			to.GetComponent<TransformComponent>() = from.GetComponent<TransformComponent>();
			CopyComponents<CreatureComponent, LegComponent, Rigidbody3DComponent, Collider3DComponent, RigidbodyComponent, ColliderComponent>(from, to);
			for (Entity child : from.GetChildren())
				scene.SetParent(CopyCreature(child, scene), to, false);
			return to;
		}

		void FindFeet(Entity entity, std::vector<entt::entity>& feet)
		{
			if (entity.HasComponent<LegComponent>())
				feet.push_back(entity);
			for (Entity child : entity.GetChildren())
				FindFeet(child, feet);
		}

		float Bell(float value, float width) { return std::exp(-(value * value) / (width * width)); }

	}

	struct WalkingSchool::Class
	{
		struct Pupil
		{
			Entity Body;
			WalkPlan Plan;
			std::vector<LegChain> Chains;
			Muscles Muscle;
			glm::vec3 Move{ 0.0f };
			float Turn = 0.0f, UntilWish = 0.0f, UntilPush = 0.0f, Age = 0.0f;
			bool WalksOnBumps = false;
		};

		SchoolSettings Settings;
		std::string Problem;
		std::unique_ptr<Scene> Ground;
		std::unique_ptr<PhysicsSystem> Physics;
		std::vector<Pupil> Pupils;
		std::unique_ptr<BrainTrainer> Trainer;
		std::string Purpose;
		std::mt19937 Random;
		uint32_t Inputs = 0, Outputs = 0;
		std::vector<float> Seen, Moves, Rewards;
		std::vector<uint8_t> Ended, Stopped;
		float Slower = 1.0f; // How much more time everything takes for a giant than for a small animal
		float Later = -1.0f; // How long the turn has been going on. Below 0: nobody moves.
		Report LastReport;
		// Sums since the lesson began
		float Falls = 0.0f, SpeedOff = 0.0f, RewardSum = 0.0f, Turns = 0.0f;

		float Some(float from, float to) { return std::uniform_real_distribution<float>(from, to)(Random); }

		Class(const std::function<Entity(Scene&)>& make, const SchoolSettings& settings)
			: Settings(settings)
			, Random(settings.Seed)
		{
			Settings.Pupils = std::max(settings.Pupils, 1u);
			Ground = std::make_unique<Scene>("Walking school");
			Physics = std::make_unique<PhysicsSystem>();
			Physics->OnAttach(Ground.get());
			Physics->AddStepWork([this](float seconds)
			{
				if (Later < 0.0f)
					return;
				ParallelForRanges(Pupils.size(), PerThread, [&](size_t begin, size_t end)
				{
					for (size_t i = begin; i < end; ++i)
						Pupils[i].Muscle.Pull(*Ground, Later);
				});
				Later += seconds;
			});
			Pupils.resize(Settings.Pupils);
			for (uint32_t i = 0; i < Pupils.size(); ++i)
			{
				Enrol(Pupils[i], make(*Ground), i);
				if (!Problem.empty())
					return;
			}
			Slower = Pupils[0].Plan.GetSlowness();
			BuildGround();
			Physics->OnUpdate(0.0f); // So that every body exists
			for (Pupil& pupil : Pupils)
				StartMuscles(pupil);
			Physics->OnUpdate(1.0f / 60.0f);

			Inputs = Muscles::GetInputCount(Pupils[0].Plan);
			Outputs = Muscles::GetOutputCount(Pupils[0].Plan);
			Purpose = Muscles::GetPurpose(Pupils[0].Plan);
			Seen.resize(size_t(Inputs) * Pupils.size());
			Moves.assign(size_t(Outputs) * Pupils.size(), 0.0f);
			Rewards.resize(Pupils.size());
			Ended.resize(Pupils.size());
			Stopped.resize(Pupils.size());
			// Whoever is slow has to look further ahead: it takes longer until a mistake makes it fall.
			TrainingSettings learning = settings.Learning;
			learning.Foresight = 1.0f - (1.0f - learning.Foresight) / Slower;
			learning.Trust = 1.0f - (1.0f - learning.Trust) / Slower;
			Trainer = std::make_unique<BrainTrainer>(Inputs, Outputs, Settings.Pupils, learning, settings.Seed);
			Trainer->UseMirror(Muscles::GetMirror(Pupils[0].Plan));
			for (Pupil& pupil : Pupils)
			{
				Place(pupil);
				pupil.Age = Some(0.0f, LongestTry * Slower); // Not all at the same time
			}
			Physics->OnUpdate(1.0f / 60.0f);
			Look();
		}

		~Class()
		{
			Physics->OnDetach();
		}

		void Enrol(Pupil& pupil, Entity body, uint32_t number)
		{
			entt::registry& registry = Ground->GetRegistry();
			pupil.Body = body;
			const auto* solid = body ? registry.try_get<Rigidbody3DComponent>(body) : nullptr;
			const auto* flat = body ? registry.try_get<RigidbodyComponent>(body) : nullptr;
			if (!body || !body.HasComponent<CreatureComponent>())
				Problem = "This is not a creature. Its body needs a CreatureComponent.";
			else if (!(solid && solid->Type == BodyType::Dynamic) && !(flat && flat->BodyType == BodyType::Dynamic))
				Problem = "Its body needs dynamic physics and a collider, so that it can fall.";
			else if (body.GetComponent<CreatureComponent>().SeenFromAbove)
				Problem = "Seen from above, nothing can fall, so there is nothing to learn.";
			if (!Problem.empty())
				return;
			// All of them are copied upright, wherever the original is.
			auto& transform = body.GetComponent<TransformComponent>();
			transform.Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

			std::vector<entt::entity> feet;
			FindFeet(body, feet);
			pupil.Plan.Kind = solid ? WalkKind::Solid : WalkKind::Side;
			std::vector<LegChain> chains;
			WalkPlan measured = pupil.Plan;
			for (const entt::entity foot : feet)
			{
				LegChain chain;
				WalkPlan::Leg leg;
				if (MeasureLeg(*Ground, body, foot, pupil.Plan.Kind, chain, leg, registry.get<LegComponent>(foot).FootParts))
				{
					chains.push_back(chain);
					measured.Legs.push_back(leg);
				}
			}
			for (const uint32_t i : measured.GetLegOrder()) // The same as in the game
			{
				pupil.Chains.push_back(chains[i]);
				pupil.Plan.Legs.push_back(measured.Legs[i]);
			}
			if (pupil.Plan.Legs.empty())
			{
				Problem = "It has no legs. Every foot needs a LegComponent.";
				return;
			}
			const auto& creature = body.GetComponent<CreatureComponent>();
			pupil.Plan.WorkOut(transform.Scale, creature.Height, creature.MaxSpeed, creature.StepTime, true, 1.0f, creature.Heft);
			pupil.WalksOnBumps = number % 2 == 1;

			// Some do without a leg. Everyone who misses one needs enough others.
			if (pupil.Plan.Legs.size() > 2 && number < Settings.LostLegs * Settings.Pupils)
			{
				const uint32_t count = static_cast<uint32_t>(pupil.Chains.size()), round = number / count;
				const auto lose = [&](LegChain& lost)
				{
					Ground->DestroyEntity(Entity(lost.Parts[0], Ground.get()));
					lost.Tip = entt::null;
				};
				lose(pupil.Chains[number % count]);
				if (count > 4 && round % 3 == 0) // Two are gone. Which two is different in every round.
					lose(pupil.Chains[(number + 1 + round / 3 % (count - 1)) % count]);
			}
			for (auto entity : { solid ? body : Entity() })
				if (entity)
				{
					entity.GetComponent<Collider3DComponent>().CategoryBits = OnlyPupils;
					entity.GetComponent<Collider3DComponent>().MaskBits = OnlyGround;
				}
			if (!solid && body.HasComponent<ColliderComponent>())
			{
				body.GetComponent<ColliderComponent>().CategoryBits = OnlyPupils;
				body.GetComponent<ColliderComponent>().MaskBits = OnlyGround;
			}
		}

		void StartMuscles(Pupil& pupil)
		{
			std::vector<LegChain*> chains;
			for (LegChain& chain : pupil.Chains)
				chains.push_back(chain.Tip != entt::null ? &chain : nullptr);
			Muscles::Settings settings;
			settings.GroundMask = OnlyGround;
			settings.StepHeight = pupil.Body.GetComponent<CreatureComponent>().StepHeight;
			settings.Heft = pupil.Body.GetComponent<CreatureComponent>().Heft;
			pupil.Muscle.Start(*Ground, *Physics, pupil.Body, pupil.Plan, chains, settings);
		}

		static constexpr int Tiles = 48;
		void BuildGround()
		{
			const float length = Pupils[0].Plan.GetLegLength(), tile = length * 1.3f;
			const bool isFlat = Pupils[0].Plan.Kind == WalkKind::Side;
			const auto add = [&](const glm::vec3& middle, const glm::vec3& half)
			{
				Entity box = Ground->CreateEntity("Ground");
				box.GetComponent<TransformComponent>().Position = middle;
				if (isFlat)
				{
					box.AddComponent<ColliderComponent>(ColliderComponent::Box(glm::vec2(half)));
					box.AddComponent<RigidbodyComponent>().BodyType = BodyType::Static;
				}
				else
					box.AddComponent<Collider3DComponent>(Collider3DComponent::Box(half));
			};
			add({ 0.0f, -length, 0.0f }, glm::vec3(4000.0f, 1.0f, 4000.0f) * glm::vec3(1.0f, length, 1.0f));
			for (int x = 0; x < Tiles * (isFlat ? 8 : 1); ++x)
				for (int z = 0; z < (isFlat ? 1 : Tiles); ++z)
				{
					const float height = Some(0.0f, std::max(Settings.Bumps, 0.0f)) * length;
					if (height > 0.01f * length)
						add({ length * 8.0f + (x + 0.5f) * tile, height * 0.5f, isFlat ? 0.0f : (z + 0.5f - Tiles * 0.5f) * tile }, { tile * 0.5f, height * 0.5f, isFlat ? 0.5f : tile * 0.5f });
				}
		}

		// Puts a pupil down somewhere, standing.
		void Place(Pupil& pupil)
		{
			entt::registry& registry = Ground->GetRegistry();
			const float length = pupil.Plan.GetLegLength(), width = Tiles * length * 1.3f;
			const bool isFlat = pupil.Plan.Kind == WalkKind::Side;
			auto& transform = registry.get<TransformComponent>(pupil.Body);
			const float x = pupil.WalksOnBumps ? length * 8.0f + Some(0.1f, 0.9f) * width * (isFlat ? 8.0f : 1.0f) : -length * 8.0f - Some(0.1f, 0.9f) * width;
			// Its legs are as they were built, also if it stands lower than that later. Otherwise its feet would begin in the ground.
			transform.Position = { x, std::max(pupil.Plan.GetStandHeight(), pupil.Plan.GetBuiltHeight()) + (pupil.WalksOnBumps ? Settings.Bumps * length : 0.0f) + 0.02f * length, isFlat ? 0.0f : Some(-0.4f, 0.4f) * width };
			transform.Rotation = isFlat ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f) : glm::angleAxis(Some(-glm::pi<float>(), glm::pi<float>()), glm::vec3(0.0f, 1.0f, 0.0f));
			Physics->SetLinearVelocity(pupil.Body, glm::vec3(0.0f));
			Physics->SetAngularVelocity(pupil.Body, glm::vec3(0.0f));
			for (const LegChain& chain : pupil.Chains)
				for (uint32_t i = 0; chain.Tip != entt::null && i < chain.Count; ++i)
				{
					auto& local = registry.get<TransformComponent>(chain.Parts[i]);
					local.Position = chain.BuiltPlaces[i];
					local.Rotation = i == 0 ? glm::conjugate(chain.BackTurn) * chain.StartTurns[i] : chain.StartTurns[i];
					Physics->SetLinearVelocity(chain.Parts[i], glm::vec3(0.0f));
					Physics->SetAngularVelocity(chain.Parts[i], glm::vec3(0.0f));
				}
			pupil.Muscle.Forget();
			pupil.Muscle.SetClock(Some(0.0f, 1.0f));
			pupil.Age = 0.0f;
			pupil.UntilPush = Some(1.0f, 4.0f) * Slower;
			MakeWish(pupil);
		}

		// Somewhere new to go to
		void MakeWish(Pupil& pupil)
		{
			const bool isFlat = pupil.Plan.Kind == WalkKind::Side;
			pupil.UntilWish = Some(2.0f, 5.0f) * Slower;
			const float kind = Some(0.0f, 1.0f), pace = Some(0.15f, 1.0f) * Settings.Hurry * pupil.Plan.GetTopSpeed();
			pupil.Turn = 0.0f;
			pupil.Move = glm::vec3(0.0f);
			if (kind < 0.12f) // Stand still.
				return;
			if (isFlat)
			{
				pupil.Move.x = Some(0.0f, 1.0f) < 0.5f ? pace : -pace;
				return;
			}
			// Mostly forward, as in games, but every direction happens. Seen from the body; it turns with it.
			const float way = kind < 0.6f ? Some(-0.4f, 0.4f) : Some(-glm::pi<float>(), glm::pi<float>());
			pupil.Move = { std::sin(way) * pace, 0.0f, -std::cos(way) * pace };
			if (Some(0.0f, 1.0f) < 0.5f)
				pupil.Turn = Some(-1.0f, 1.0f) * std::min(1.8f, 0.5f * pupil.Plan.GetTopSpeed() / std::max(pupil.Plan.GetRadius(), 0.05f));
		}

		void Look()
		{
			ParallelForRanges(Pupils.size(), PerThread, [&](size_t begin, size_t end)
			{
				for (size_t i = begin; i < end; ++i)
				{
					Pupil& pupil = Pupils[i];
					glm::vec3 move = pupil.Move;
					if (pupil.Plan.Kind == WalkKind::Solid)
					{
						const WalkFrame frame(WalkKind::Solid, Physics->GetPose(pupil.Body), { 0.0f, 1.0f, 0.0f });
						move = frame.A * pupil.Move.x + frame.B * pupil.Move.z;
					}
					pupil.Muscle.See(*Physics, move, pupil.Turn, &Seen[i * Inputs]);
				}
			});
		}

		static float RewardFor(const Muscles::Judgement& it)
		{
			// Whoever is slow has to be more exact. Otherwise it would get its points for standing still.
			const float good = 0.34f * Bell(it.SpeedOff, std::min(0.14f, 0.4f * it.TopSpeed)) + 0.14f * Bell(it.TurnOff, 0.25f) + 0.26f * std::exp(-it.FeetOff / (0.13f * 0.13f))
				+ 0.14f * Bell(it.Tilt, 0.16f) + 0.12f * Bell(it.HeightOff, 0.1f);
			const float bad = 0.010f * it.Effort + 0.030f * it.Haste + 0.05f * std::min(it.Slip, 1.0f) + 0.04f * std::min(it.Wobble, 2.0f);
			return good - bad;
		}

		// Everyone does what the moves say, for two steps of the physics.
		void Move()
		{
			ParallelForRanges(Pupils.size(), PerThread, [&](size_t begin, size_t end)
			{
				for (size_t i = begin; i < end; ++i)
					Pupils[i].Muscle.Decide(&Moves[i * Outputs]);
			});
			Later = 0.0f;
			Physics->OnUpdate(TurnSeconds);
			Later = -1.0f;
			Look();

			bool hasMoved = false;
			for (size_t i = 0; i < Pupils.size(); ++i)
			{
				Pupil& pupil = Pupils[i];
				const Muscles::Judgement& judgement = pupil.Muscle.Judge();
				Rewards[i] = RewardFor(judgement);
				Ended[i] = judgement.IsDown;
				pupil.Age += TurnSeconds;
				Stopped[i] = !judgement.IsDown && pupil.Age >= LongestTry * Slower;
				SpeedOff += judgement.SpeedOff * std::sqrt(9.81f * pupil.Plan.GetLegLength());
				RewardSum += Rewards[i];
				Falls += judgement.IsDown;
				Turns += 1.0f;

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
				{
					pupil.UntilPush = Some(2.0f, 6.0f) * Slower;
					const float fast = std::sqrt(9.81f * pupil.Plan.GetLegLength()) * 0.3f * Settings.Pushes * Some(0.2f, 1.0f), way = Some(0.0f, glm::two_pi<float>());
					const bool isFlat = pupil.Plan.Kind == WalkKind::Side;
					Physics->AddVelocity(pupil.Body, { std::cos(way) * fast, 0.0f, isFlat ? 0.0f : std::sin(way) * fast }, isFlat ? glm::vec3(0.0f) : glm::vec3(0.0f, Some(-1.0f, 1.0f) * fast, 0.0f));
				}
			}
			if (hasMoved)
			{
				Physics->OnUpdate(0.0f); // So that they are seen where they are now
				Look();
			}
		}

		void StartCounting() { Falls = SpeedOff = RewardSum = Turns = 0.0f; }
		void Count(Report& report) const
		{
			const float turns = std::max(Turns, 1.0f);
			report.Reward = RewardSum / turns;
			report.Falls = Falls / (turns * TurnSeconds / 60.0f);
			report.SpeedOff = SpeedOff / turns;
		}
	};

	WalkingSchool::WalkingSchool(Entity creature, const SchoolSettings& settings)
		: WalkingSchool([&](Scene& scene) { return creature ? CopyCreature(creature, scene) : Entity(); }, settings)
	{
	}

	WalkingSchool::WalkingSchool(const std::function<Entity(Scene&)>& make, const SchoolSettings& settings)
		: m_Class(std::make_unique<Class>(make, settings))
	{
	}

	WalkingSchool::~WalkingSchool() = default;

	const std::string& WalkingSchool::GetProblem() const { return m_Class->Problem; }
	const WalkingSchool::Report& WalkingSchool::GetReport() const { return m_Class->LastReport; }

	bool WalkingSchool::StartFrom(const Brain& brain)
	{
		return m_Class->Trainer && brain.Purpose == m_Class->Purpose && m_Class->Trainer->StartFrom(brain);
	}

	void WalkingSchool::TeachLesson()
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
	}

	std::shared_ptr<Brain> WalkingSchool::GetBrain() const
	{
		if (!m_Class->Trainer)
			return nullptr;
		auto brain = std::make_shared<Brain>(m_Class->Trainer->GetBrain());
		brain->Purpose = m_Class->Purpose;
		return brain;
	}

	WalkingSchool::Report WalkingSchool::Examine(const Brain* brain, float seconds)
	{
		Class& all = *m_Class;
		Report report;
		if (!all.Trainer || (brain && (brain->GetInputCount() != all.Inputs || brain->GetOutputCount() != all.Outputs)))
			return report;
		for (Class::Pupil& pupil : all.Pupils)
			all.Place(pupil);
		all.Physics->OnUpdate(0.0f);
		all.Look();
		all.StartCounting();
		for (int turn = 0, count = static_cast<int>(seconds / TurnSeconds); turn < count; ++turn)
		{
			ParallelForRanges(all.Pupils.size(), PerThread, [&](size_t begin, size_t end)
			{
				for (size_t i = begin; i < end; ++i)
					if (brain)
						brain->Think(&all.Seen[i * all.Inputs], &all.Moves[i * all.Outputs]);
					else
						std::fill_n(&all.Moves[i * all.Outputs], all.Outputs, 0.0f);
			});
			all.Move();
		}
		all.Count(report);
		return report;
	}

} // namespace Pillar
