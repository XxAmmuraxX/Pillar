#include "CreatureSystem.h"
#include "PhysicsSystem.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/Creatures/CreatureLegs.h"
#include "Pillar/Creatures/Muscles.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/Logger.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <vector>

namespace Pillar {

	namespace {

		constexpr float StepSeconds = 1.0f / 60.0f; // As in the physics
		constexpr float Pi = glm::pi<float>();
		constexpr uint32_t MostParts = LegSolver::MostParts;
		constexpr uint32_t PerThread = 32; // Creatures that are worth waking a thread for

		// Sit on the body and on the feet, and say which entry of the list is theirs.
		struct CreatureLink { uint32_t Slot = 0; };
		struct LegLink { uint32_t Slot = 0; };

		using Kind = WalkKind;

		enum class Foot : uint8_t
		{
			Planted,  // Stays where it is, and carries
			Swinging, // On its way to a place
			Dangling  // There is nothing to stand on.
		};

		struct Leg : LegChain
		{
			uint32_t Number = 0; // Of its part in the plan
			glm::vec3 Home{ 0.0f }, Hip{ 0.0f }; // From the plan
			float Length = 1.0f;
			Foot State = Foot::Dangling;
			std::array<glm::vec3, 3> At{};          // In the world after the last three steps, the newest one first
			glm::vec3 Normal{ 0.0f, 1.0f, 0.0f };
			entt::entity Ground = entt::null;       // What it stands on or is about to
			bool GroundMoves = false;
			glm::vec3 OnGround{ 0.0f };             // Where, in the space of that object
			glm::vec3 From{ 0.0f }, To{ 0.0f }, ToNormal{ 0.0f, 1.0f, 0.0f };
			float Progress = 0.0f, SwingTime = 0.2f, Lift = 0.1f;
			bool HasLookedTwice = false, HasPlace = false;
			int LastCycle = 0;
			uint32_t MuscleNumber = 0; // Of the leg in the plan for the muscles, which also keeps those that are lost

			// While limp
			std::array<glm::quat, MostParts> LimpTurns{};
		};

		struct Creature
		{
			entt::entity Entity = entt::null; // Null: this entry is free.
			WalkPlan Plan;
			bool IsDriven = false; // Its body is dynamic, so the legs move it.
			std::vector<Leg> Legs;
			glm::vec3 Scale{ 1.0f };
			float BuiltHeight = -1.0f, BuiltMaxSpeed = -1.0f, BuiltStepTime = -1.0f; // The settings that the next line was worked out with

			float Clock = 0.0f;
			glm::vec3 Up{ 0.0f, 1.0f, 0.0f };
			glm::vec3 Place{ 0.0f }, Speed{ 0.0f }, Expected{ 0.0f }; // Expected: its speed if nothing hits it
			bool HasStarted = false, IsAsleep = false, IsPosed = false, IsLimp = false;
			float LimpFor = 0.0f, Recovered = 1.0f;
			TransformComponent PosedAt;

			// With muscles. They have a plan of their own, with every leg that it ever had, because that is what
			// the brain has practised with.
			bool HasMuscles = false;
			Muscles Muscle;
			WalkPlan MusclePlan;
			std::shared_ptr<const Brain> Mind;
			std::shared_ptr<const Brain> GivenMind; // What the component held when it was chosen
			AssetID GivenBrain;
			std::vector<float> Seen, Moves;
			int MuscleStep = 0;       // Of the two in a turn
			float DownFor = 0.0f, StillFor = 0.0f, StandsFor = 0.0f;

			// What Think wants, for the thread that may change things
			glm::vec3 Linear{ 0.0f }, Angular{ 0.0f }, Push{ 0.0f };
			bool WasHit = false;
			uint32_t Looks = 0;
			std::vector<Footstep> Steps;
		};

		struct Hold
		{
			bool IsThere = false;
			glm::vec3 Point{ 0.0f }, Normal{ 0.0f, 1.0f, 0.0f };
			entt::entity Ground = entt::null;
		};

		using Frame = WalkFrame;

		float Fraction(float value) { return value - std::floor(value); }
		float Smooth(float t) { return t * t * (3.0f - 2.0f * t); }
		glm::vec3 AtMost(const glm::vec3& v, float length)
		{
			const float now = glm::length(v);
			return now > length ? v * (length / now) : v;
		}
		// The change of speed that a spring causes in one step. Works at the end of the step, so that it
		// can't fly apart, however stiff it is.
		template <typename T>
		T Spring(const T& away, const T& speed, float perSecond, float damping, float seconds)
		{
			const float stiffness = perSecond * perSecond, brake = 2.0f * damping * perSecond;
			return (away * stiffness - speed * brake) * (seconds / (1.0f + brake * seconds + stiffness * seconds * seconds));
		}

		using Clock = std::chrono::steady_clock;
		float MillisecondsSince(Clock::time_point start) { return std::chrono::duration<float, std::milli>(Clock::now() - start).count(); }

	}

	struct CreatureSystem::World
	{
		Scene& Level;
		PhysicsSystem* Physics;
		std::vector<Creature> Creatures;
		std::vector<uint32_t> Free;
		float Waiting = 0.0f; // Only used without physics
		glm::vec3 Gravity{ 0.0f, -9.81f, 0.0f };

		void Synchronise();
		void Measure(Creature& creature, uint32_t slot, const std::vector<entt::entity>& feet);
		bool IsWhole(const Creature& creature) const;
		bool IsWhole(const Creature& creature, const Leg& leg) const;

		void TakeStep(float seconds, uint32_t& looks);
		void Think(Creature& creature, float seconds);
		void Start(Creature& creature, const CreatureComponent& settings, const Frame& frame);
		void MoveBody(Creature& creature, const CreatureComponent& settings, const Frame& frame, const glm::vec3& wanted, const glm::vec3& base, float seconds);
		void Act(Creature& creature, float seconds);
		Frame FrameOf(const Creature& creature, const BodyPose& pose) const;
		Hold Look(Creature& creature, const CreatureComponent& settings, const Frame& frame, const Leg& leg, const glm::vec3& spot, const glm::vec3& hip, const glm::vec3& way);
		Hold LookOnce(Creature& creature, const CreatureComponent& settings, const Frame& frame, const Leg& leg, const glm::vec3& spot, const glm::vec3& hip);
		RaycastHit Cast(Creature& creature, const CreatureComponent& settings, const glm::vec3& from, const glm::vec3& to) const;

		void GoLimp(Creature& creature);
		void GetUp(Creature& creature);
		void StartMuscles(Creature& creature, const CreatureComponent& settings, const MuscleComponent& muscles);
		void ChooseBrain(Creature& creature, const MuscleComponent& muscles);
		void UseMuscles(Creature& creature, const CreatureComponent& settings, float seconds);
		bool IsDriven(const Creature& creature) const;
		void Bend(Creature& creature, const CreatureComponent& settings, float share);
		BodyPose PoseOf(entt::entity entity) const;
	};

	// ------------------------------------------------------------------
	// Finding creatures and measuring them

	void CreatureSystem::World::Synchronise()
	{
		entt::registry& registry = Level.GetRegistry();
		const auto& links = registry.storage<CreatureLink>();
		std::vector<uint32_t> changed;
		for (uint32_t slot = 0; slot < Creatures.size(); ++slot)
		{
			Creature& creature = Creatures[slot];
			if (creature.Entity == entt::null)
				continue;
			if (!links.contains(creature.Entity) || links.get(creature.Entity).Slot != slot || !registry.all_of<CreatureComponent, TransformComponent>(creature.Entity))
			{
				if (registry.valid(creature.Entity) && links.contains(creature.Entity) && links.get(creature.Entity).Slot == slot)
					registry.remove<CreatureLink>(creature.Entity);
				if (creature.HasMuscles)
					creature.Muscle.Relax(Level);
				if (Physics && registry.valid(creature.Entity)) // Nothing holds it up any more.
					Physics->WakeUp(creature.Entity);
				creature = Creature();
				Free.push_back(slot);
			}
			else if (!IsWhole(creature))
				changed.push_back(slot);
		}

		std::vector<entt::entity> added;
		for (const entt::entity entity : registry.view<CreatureComponent, TransformComponent>(entt::exclude<CreatureLink>))
			added.push_back(entity);
		std::sort(added.begin(), added.end());
		for (const entt::entity entity : added)
		{
			if (Free.empty())
			{
				Free.push_back(static_cast<uint32_t>(Creatures.size()));
				Creatures.emplace_back();
			}
			const uint32_t slot = Free.back();
			Free.pop_back();
			registry.emplace<CreatureLink>(entity, CreatureLink{ slot });
			Creatures[slot] = Creature();
			Creatures[slot].Entity = entity;
			Creatures[slot].Clock = Fraction(slot * 0.618f); // So that they don't all step at the same moment.
			changed.push_back(slot);
		}

		// New feet belong to the closest creature above them.
		std::vector<std::vector<entt::entity>> feet;
		std::vector<entt::entity> tips;
		for (const entt::entity tip : registry.view<LegComponent, TransformComponent>(entt::exclude<LegLink>))
			tips.push_back(tip);
		std::sort(tips.begin(), tips.end());
		for (const entt::entity tip : tips)
		{
			for (Entity above = Level.GetParent(Entity(tip, &Level)); above; above = above.GetParent())
			{
				const auto* link = registry.try_get<CreatureLink>(above);
				if (!link)
					continue;
				feet.resize(Creatures.size());
				feet[link->Slot].push_back(tip);
				if (std::find(changed.begin(), changed.end(), link->Slot) == changed.end())
					changed.push_back(link->Slot);
				break;
			}
		}
		for (const uint32_t slot : changed)
			Measure(Creatures[slot], slot, slot < feet.size() ? feet[slot] : std::vector<entt::entity>());
	}

	bool CreatureSystem::World::IsWhole(const Creature& creature) const
	{
		return std::all_of(creature.Legs.begin(), creature.Legs.end(), [&](const Leg& leg) { return IsWhole(creature, leg); });
	}

	bool CreatureSystem::World::IsWhole(const Creature& creature, const Leg& leg) const
	{
		const entt::registry& registry = Level.GetRegistry();
		const auto* transforms = registry.storage<TransformComponent>();
		const auto* relatives = registry.storage<HierarchyComponent>();
		const auto* legs = registry.storage<LegComponent>();
		if (!legs || !relatives || !legs->contains(leg.Tip))
			return false;
		entt::entity below = leg.Tip;
		for (uint32_t i = leg.Count + 1; i-- > 0;)
		{
			const entt::entity above = i > 0 ? leg.Parts[i - 1] : creature.Entity;
			if (!relatives->contains(below) || relatives->get(below).Parent != above || !transforms->contains(below))
				return false;
			below = above;
		}
		return true;
	}

	void CreatureSystem::World::Measure(Creature& creature, uint32_t slot, const std::vector<entt::entity>& feet)
	{
		entt::registry& registry = Level.GetRegistry();
		const bool isFlat = registry.all_of<RigidbodyComponent>(creature.Entity) && !registry.any_of<Rigidbody3DComponent>(creature.Entity);
		const bool isAbove = registry.get<CreatureComponent>(creature.Entity).SeenFromAbove;
		creature.Plan.Kind = isAbove ? Kind::Above : isFlat ? Kind::Side : Kind::Solid;

		// Legs that are still there keep going. They are only measured once, because they bend from then on.
		std::vector<Leg> kept;
		std::vector<WalkPlan::Leg> plans;
		for (size_t i = 0; i < creature.Legs.size(); ++i)
		{
			const Leg& leg = creature.Legs[i];
			Creature alone;
			alone.Entity = creature.Entity;
			alone.Legs.push_back(leg);
			if (IsWhole(alone))
			{
				kept.push_back(leg);
				plans.push_back(creature.Plan.Legs[i]);
			}
			else
			{
				if (leg.MuscleNumber < creature.MusclePlan.Legs.size() && creature.HasMuscles)
					creature.Muscle.LoseLeg(leg.MuscleNumber);
				if (registry.valid(leg.Tip) && registry.all_of<LegLink>(leg.Tip))
					registry.remove<LegLink>(leg.Tip);
			}
		}
		creature.Legs = std::move(kept);
		creature.Plan.Legs = std::move(plans);
		for (const entt::entity tip : feet)
		{
			Leg leg;
			WalkPlan::Leg plan;
			if (!MeasureLeg(Level, creature.Entity, tip, creature.Plan.Kind, leg, plan))
			{
				registry.emplace_or_replace<LegLink>(tip, LegLink{ ~0u }); // Don't ask again.
				continue;
			}
			registry.emplace_or_replace<LegLink>(tip, LegLink{ slot });
			creature.Legs.push_back(leg);
			creature.Plan.Legs.push_back(plan);
			creature.HasStarted = false;
			creature.MusclePlan.Legs.clear(); // Another body: everything about it has to be worked out again.
		}
		if (creature.MusclePlan.Legs.empty())
		{
			std::vector<Leg> legs;
			std::vector<WalkPlan::Leg> planned;
			for (const uint32_t i : creature.Plan.GetLegOrder())
			{
				legs.push_back(creature.Legs[i]);
				planned.push_back(creature.Plan.Legs[i]);
			}
			creature.Legs = std::move(legs);
			creature.Plan.Legs = std::move(planned);
		}
		creature.BuiltHeight = -1.0f;
		creature.IsPosed = false;
	}

	// ------------------------------------------------------------------
	// Looking for ground

	RaycastHit CreatureSystem::World::Cast(Creature& creature, const CreatureComponent& settings, const glm::vec3& from, const glm::vec3& to) const
	{
		++creature.Looks;
		return Physics->Raycast(from, to, settings.GroundMask, creature.Entity);
	}

	Hold CreatureSystem::World::LookOnce(Creature& creature, const CreatureComponent& settings, const Frame& frame, const Leg& leg, const glm::vec3& spot, const glm::vec3& hip)
	{
		const auto hold = [](const RaycastHit& hit) { return Hold{ true, hit.Point, hit.Normal, hit.Entity }; };
		const glm::vec3& up = frame.Up;
		const float body = glm::dot(frame.Pose.Position, up);
		const glm::vec3 level = spot - up * glm::dot(spot, up);
		const glm::vec3 top = level + up * (body + leg.Hip.z + (settings.Climbs ? 0.0f : 0.3f * leg.Length));
		const glm::vec3 bottom = level + up * (body + leg.Home.z - 0.7f * leg.Length);

		if (settings.Climbs) // A wall in front of it is a good place too.
		{
			const glm::vec3 out = top - hip;
			if (glm::length(out) > 1e-3f)
				if (const RaycastHit wall = Cast(creature, settings, hip, top + glm::normalize(out) * 0.1f * leg.Length))
					return hold(wall);
		}
		if (const RaycastHit ground = Cast(creature, settings, top, bottom))
			return hold(ground);
		if (settings.Climbs) // Around the edge: back towards the body, from below
		{
			const glm::vec3 under = level + up * (body + leg.Home.z - 0.35f * leg.Length);
			const glm::vec3 inwards = frame.Level(frame.Pose.Position - under);
			if (const RaycastHit edge = Cast(creature, settings, under, under + inwards))
				return hold(edge);
		}
		return {};
	}

	// The first look is nearly always good enough. If not, a few places around it are compared.
	Hold CreatureSystem::World::Look(Creature& creature, const CreatureComponent& settings, const Frame& frame, const Leg& leg, const glm::vec3& spot, const glm::vec3& hip, const glm::vec3& way)
	{
		const float usual = glm::dot(frame.Pose.Position, frame.Up) + leg.Home.z; // How high the ground should be
		const glm::vec3 level = spot - frame.Up * glm::dot(spot, frame.Up);
		if (creature.Plan.Kind == Kind::Above || !Physics)
			return { true, level + frame.Up * (creature.Plan.Kind == Kind::Above ? glm::dot(frame.Pose.Position, frame.Up) : usual), frame.Up, entt::null };

		// 0 is perfect. From 1 on it can't be used.
		const auto judge = [&](const Hold& hold, const glm::vec3& wanted)
		{
			if (!hold.IsThere)
				return 10.0f;
			const float steep = glm::dot(hold.Normal, frame.Up), height = glm::dot(hold.Point, frame.Up);
			float cost = 0.35f * glm::length(frame.Level(hold.Point - wanted)) / leg.Length;
			const float reach = glm::distance(hold.Point, hip) / leg.Length;
			if (reach > 0.97f)
				cost += 1.0f + reach;
			if (settings.Climbs)
				return cost;
			if (steep < 0.55f)
				cost += 1.0f + (1.0f - steep);
			cost += 0.4f * (1.0f - steep);
			if (height > glm::dot(hip, frame.Up)) // Higher than the hip
				cost += 1.0f;
			else if (std::abs(height - usual) > 0.12f * leg.Length)
			{
				// A step. Stay clear of its edge, and don't reach through what is in between.
				const glm::vec3 ahead = hold.Point + way * 0.12f * leg.Length;
				const RaycastHit next = Cast(creature, settings, ahead + frame.Up * 0.25f * leg.Length, ahead - frame.Up * 0.12f * leg.Length);
				if (!next)
					cost += 0.3f;
				if (Cast(creature, settings, hip, hold.Point + (hip - hold.Point) * 0.05f))
					cost += 1.0f;
			}
			return cost;
		};

		Hold best = LookOnce(creature, settings, frame, leg, spot, hip);
		float cost = judge(best, spot);
		if (cost < 0.25f)
			return best;

		const glm::vec3 home = frame.ToWorld(leg.Home), side = glm::cross(frame.Up, way);
		const float little = 0.35f * creature.Plan.GetHalfStride();
		const glm::vec3 others[] = { spot - way * little, spot + way * little, glm::mix(spot, home, 0.5f), spot + side * little, spot - side * little, home };
		for (size_t i = 0; i < std::size(others); ++i)
		{
			if (creature.Plan.Kind == Kind::Side && (i == 3 || i == 4))
				continue; // There is no sideways.
			const Hold hold = LookOnce(creature, settings, frame, leg, others[i], hip);
			const float now = judge(hold, spot);
			if (now < cost)
			{
				cost = now;
				best = hold;
			}
			if (cost < 0.2f)
				break;
		}
		return cost < 1.0f ? best : Hold();
	}

	// ------------------------------------------------------------------
	// Walking

	BodyPose CreatureSystem::World::PoseOf(entt::entity entity) const
	{
		if (Physics)
			return Physics->GetPose(entity);
		BodyPose pose;
		const glm::mat4 matrix = Level.ComputeWorldTransform(entity);
		pose.Position = matrix[3];
		TransformComponent parts;
		parts.SetFromMatrix(matrix);
		pose.Rotation = parts.Rotation;
		return pose;
	}

	Frame CreatureSystem::World::FrameOf(const Creature& creature, const BodyPose& pose) const { return Frame(creature.Plan.Kind, pose, creature.Up); }

	void CreatureSystem::World::Start(Creature& creature, const CreatureComponent& settings, const Frame& frame)
	{
		creature.HasStarted = true;
		creature.IsPosed = false;
		creature.Expected = creature.Speed;
		for (Leg& leg : creature.Legs)
		{
			const glm::vec3 home = frame.ToWorld(leg.Home);
			const Hold hold = Look(creature, settings, frame, leg, home, frame.ToWorld(leg.Hip), frame.A);
			leg.State = hold.IsThere ? Foot::Planted : Foot::Dangling;
			leg.At.fill(hold.IsThere ? hold.Point : home);
			leg.Normal = hold.Normal;
			leg.Ground = hold.Ground;
			leg.LastCycle = static_cast<int>(std::floor(creature.Clock + creature.Plan.Legs[leg.Number].Rhythm));
			leg.GroundMoves = false;
			if (hold.Ground != entt::null)
			{
				const BodyPose ground = PoseOf(hold.Ground);
				leg.OnGround = glm::conjugate(ground.Rotation) * (hold.Point - ground.Position);
			}
		}
	}

	// May run on any thread, so it only changes the creature itself.
	void CreatureSystem::World::Think(Creature& creature, float seconds)
	{
		creature.Linear = creature.Angular = creature.Push = glm::vec3(0.0f);
		creature.Looks = 0;
		if (creature.Entity == entt::null || creature.Legs.empty())
			return;
		const entt::registry& registry = Level.GetRegistry();
		const CreatureComponent& settings = registry.get<CreatureComponent>(creature.Entity);
		if (settings.Height != creature.BuiltHeight || settings.MaxSpeed != creature.BuiltMaxSpeed || settings.StepTime != creature.BuiltStepTime)
		{
			creature.BuiltHeight = settings.Height;
			creature.BuiltMaxSpeed = settings.MaxSpeed;
			creature.BuiltStepTime = settings.StepTime;
			creature.Plan.WorkOut(creature.Scale, settings.Height, settings.MaxSpeed, settings.StepTime);
			for (uint32_t i = 0; i < creature.Legs.size(); ++i)
			{
				creature.Legs[i].Number = i;
				creature.Legs[i].Home = creature.Plan.Legs[i].Home;
				creature.Legs[i].Hip = creature.Plan.Legs[i].Hip;
				creature.Legs[i].Length = creature.Plan.Legs[i].Length;
			}
		}
		for (Leg& leg : creature.Legs)
		{
			leg.At[2] = leg.At[1];
			leg.At[1] = leg.At[0];
		}

		const BodyPose pose = PoseOf(creature.Entity);
		if (creature.IsDriven)
			creature.Speed = Physics->GetLinearVelocity(creature.Entity);
		else if (creature.HasStarted)
		{
			const glm::vec3 moved = pose.Position - creature.Place;
			if (glm::length(moved) > 3.0f * creature.Plan.GetLegLength()) // Put somewhere else
			{
				creature.HasStarted = false;
				creature.Speed = glm::vec3(0.0f);
			}
			else // The game may move it once per picture, which is not once per step.
				creature.Speed = glm::mix(creature.Speed, moved / seconds, 0.2f);
		}
		const bool wasPut = creature.IsDriven && creature.HasStarted && glm::distance(pose.Position, creature.Place) > glm::length(creature.Speed) * seconds * 2.0f + 2.0f * creature.Plan.GetLegLength();
		creature.Place = pose.Position;
		if (creature.IsLimp)
			return;
		if (creature.HasMuscles)
		{
			UseMuscles(creature, settings, seconds);
			return;
		}

		const bool wantsNothing = glm::length(settings.Move) < 1e-3f && std::abs(settings.Turn) < 1e-3f;
		const auto groundIsStill = [&]
		{
			for (const Leg& leg : creature.Legs)
			{
				if (leg.State != Foot::Planted || leg.Ground == entt::null)
					continue;
				if (!registry.valid(leg.Ground))
					return false;
				const BodyPose ground = Physics->GetPose(leg.Ground);
				if (glm::distance(ground.Position + ground.Rotation * leg.OnGround, leg.At[0]) > 1e-4f)
					return false;
			}
			return true;
		};
		if (creature.IsAsleep && wantsNothing && creature.HasStarted && !wasPut && !Physics->IsAwake(creature.Entity) && groundIsStill())
			return;
		creature.IsAsleep = false;

		if (creature.Plan.Kind == Kind::Above)
			creature.Up = { 0.0f, 0.0f, 1.0f };
		else if (!settings.Climbs || !creature.HasStarted)
		{
			const glm::vec3 up = NormalOr(-Gravity, { 0.0f, 1.0f, 0.0f });
			creature.Up = settings.Climbs ? NormalOr(pose.Rotation * glm::vec3(0.0f, 1.0f, 0.0f), up) : up;
		}
		Frame frame = FrameOf(creature, pose);
		if (!creature.HasStarted || wasPut)
			Start(creature, settings, frame);

		// What it stands on may move.
		glm::vec3 base(0.0f);
		uint32_t planted = 0, swinging = 0;
		bool onMoving = false;
		for (Leg& leg : creature.Legs)
		{
			swinging += leg.State == Foot::Swinging;
			if (leg.State != Foot::Planted)
				continue;
			if (leg.Ground != entt::null)
			{
				if (!registry.valid(leg.Ground)) // It is gone.
				{
					leg.State = Foot::Dangling;
					continue;
				}
				const BodyPose ground = Physics->GetPose(leg.Ground);
				const glm::vec3 now = ground.Position + ground.Rotation * leg.OnGround;
				leg.GroundMoves = glm::distance(now, leg.At[0]) > 1e-5f;
				if (leg.GroundMoves)
				{
					base += (now - leg.At[0]) / seconds;
					leg.At[0] = now;
					onMoving = true;
				}
			}
			++planted;
		}
		if (planted > 0)
			base /= static_cast<float>(planted);

		// How fast it goes, and the rhythm that fits
		const glm::vec3 spin = creature.IsDriven ? Physics->GetAngularVelocity(creature.Entity) : glm::vec3(0.0f);
		const float turning = glm::dot(spin, frame.Up);
		glm::vec3 wanted = frame.Level(settings.Move), speed = frame.Level(creature.Speed - base);
		if (creature.Plan.Kind == Kind::Side)
			wanted.z = speed.z = 0.0f;
		wanted = creature.IsDriven ? AtMost(wanted, creature.Plan.GetTopSpeed()) : speed;
		const float pace = std::max(glm::length(speed), glm::length(wanted)) + std::abs(creature.IsDriven ? settings.Turn : turning) * creature.Plan.GetRadius();
		const bool isGoing = pace > 0.03f * creature.Plan.GetTopSpeed();
		const float stride = creature.Plan.GetStride(pace), stance = creature.Plan.GetStanceTime(pace);
		if (isGoing)
			creature.Clock += seconds / (stance + creature.Plan.GetStepTime());
		const glm::vec3 way = NormalOr(glm::length(wanted) > 1e-3f ? wanted : speed, creature.Plan.Kind == Kind::Solid ? -frame.B : frame.A);
		// Pushed too fast, the next foot has to land further out to catch it.
		const float fall = std::sqrt(std::max(creature.Plan.GetStandHeight(), 0.1f * creature.Plan.GetLegLength()) / 9.81f);
		const uint32_t count = static_cast<uint32_t>(creature.Legs.size()), mostSwinging = std::max(count / 2, 1u);

		// Where a foot has to land, so that it stands still under a moving body and is halfway through its
		// step when the body is right above
		const auto aim = [&](const Leg& leg, float timeLeft)
		{
			const glm::vec3 arm = glm::angleAxis(turning * timeLeft, frame.Up) * (frame.A * leg.Home.x + frame.B * leg.Home.y);
			glm::vec3 lead(0.0f);
			if (isGoing)
				lead = (speed * 0.5f + wanted * 0.5f + glm::cross(frame.Up * turning, arm)) * stance * 0.5f;
			lead += (speed - wanted) * fall * 0.6f;
			return pose.Position + frame.Up * leg.Home.z + (speed + base) * timeLeft + arm + AtMost(lead, creature.Plan.GetHalfStride());
		};
		const auto send = [&](Leg& leg, float time)
		{
			const glm::vec3 hip = frame.ToWorld(leg.Hip) + (speed + base) * time;
			const Hold hold = Look(creature, settings, frame, leg, aim(leg, time), hip, way);
			leg.HasPlace = hold.IsThere;
			leg.From = leg.At[0];
			leg.To = hold.IsThere ? hold.Point : frame.ToWorld(leg.Home * glm::vec3(1.0f, 1.0f, 0.8f)) + speed * time;
			leg.ToNormal = hold.Normal;
			leg.Ground = hold.Ground;
			leg.SwingTime = time;
			leg.Progress = 0.0f;
			leg.HasLookedTwice = false;
			leg.State = Foot::Swinging;
			const float climb = std::abs(glm::dot(leg.To - leg.From, frame.Up));
			leg.Lift = std::max(settings.StepHeight, 0.02f) * leg.Length * (0.5f + 0.5f * glm::clamp(glm::distance(leg.From, leg.To) / (creature.Plan.GetHalfStride() + 1e-4f), 0.0f, 1.0f)) + climb * 0.35f;
			++swinging;
		};

		for (Leg& leg : creature.Legs)
		{
			if (leg.State == Foot::Planted)
			{
				const float beat = creature.Clock + creature.Plan.GetRhythm(leg.Number, pace);
				const int cycle = static_cast<int>(std::floor(beat));
				const float stretch = glm::distance(leg.At[0], frame.ToWorld(leg.Hip)) / leg.Length;
				const float astray = glm::length(frame.Level(leg.At[0] - frame.ToWorld(leg.Home)));
				// A leg that is only stretched because the body bobs up gains nothing from a step.
				const bool isTooFar = astray > creature.Plan.GetHalfStride() * 1.35f || (stretch > 0.97f && astray > 0.15f * leg.Length);
				bool steps = false;
				if (cycle != leg.LastCycle && isGoing)
				{
					// Its turn. But a foot that is still in a good place can stay there.
					if (Fraction(beat) < 0.5f && swinging < std::max(mostSwinging, (count + 1) / 2))
						steps = glm::length(frame.Level(aim(leg, creature.Plan.GetStepTime()) - leg.At[0])) > 0.2f * stride;
					if (steps || Fraction(beat) >= 0.5f)
						leg.LastCycle = cycle;
				}
				if (!steps && isTooFar)
					steps = swinging < mostSwinging || stretch > 1.15f;
				if (!steps && !isGoing && astray > 0.12f * leg.Length) // Stand comfortably again.
					steps = swinging < std::max(count / 4, 1u);
				if (steps)
				{
					send(leg, creature.Plan.GetStepTime() * (isTooFar && !isGoing ? 0.8f : 1.0f));
					--planted;
				}
				else if (stretch > 1.1f) // The body has left the ground.
				{
					leg.State = Foot::Dangling;
					--planted;
				}
			}
			else if (leg.State == Foot::Dangling)
			{
				// It hangs down, and grabs the first ground that comes within reach.
				const glm::vec3 hip = frame.ToWorld(leg.Hip), home = frame.ToWorld(leg.Home);
				const Hold hold = Look(creature, settings, frame, leg, home, hip, way);
				if (hold.IsThere && glm::distance(hold.Point, hip) < leg.Length)
					send(leg, creature.Plan.GetStepTime() * 0.4f);
				else
					leg.At[0] = glm::mix(leg.At[0] + creature.Speed * seconds, hip + (home - hip) * 0.9f, 0.15f);
			}

			if (leg.State != Foot::Swinging)
				continue;
			leg.Progress = std::min(leg.Progress + seconds / leg.SwingTime, 1.0f);
			leg.From += base * seconds;
			leg.To += base * seconds;
			if (leg.Progress >= 0.5f && !leg.HasLookedTwice)
			{
				// Halfway there. The body may have been pushed since, so look again.
				leg.HasLookedTwice = true;
				const float timeLeft = (1.0f - leg.Progress) * leg.SwingTime;
				const glm::vec3 spot = aim(leg, timeLeft);
				if (!leg.HasPlace || glm::length(frame.Level(spot - leg.To)) > 0.08f * leg.Length)
				{
					const Hold hold = Look(creature, settings, frame, leg, spot, frame.ToWorld(leg.Hip) + (speed + base) * timeLeft, way);
					if (hold.IsThere)
					{
						const float done = Smooth(leg.Progress);
						const glm::vec3 now = glm::mix(leg.From, leg.To, done);
						leg.From = done < 0.95f ? (now - hold.Point * done) / (1.0f - done) : leg.From; // It carries on from where it is.
						leg.To = hold.Point;
						leg.ToNormal = hold.Normal;
						leg.Ground = hold.Ground;
						leg.HasPlace = true;
					}
				}
			}

			// Up quickly, then forward, then down: that clears edges better than a simple arc.
			const float t = leg.Progress, forward = Smooth(t);
			const float from = glm::dot(leg.From, frame.Up), to = glm::dot(leg.To, frame.Up);
			const float rise = to > from ? Smooth(std::min(t * 1.7f, 1.0f)) : Smooth(glm::clamp((t - 0.35f) / 0.65f, 0.0f, 1.0f));
			const float arch = std::sin(Pi * std::pow(t, 0.8f));
			leg.At[0] = frame.Level(glm::mix(leg.From, leg.To, forward)) + frame.Up * (glm::mix(from, to, rise) + leg.Lift * arch);
			leg.Normal = NormalOr(glm::mix(leg.Normal, leg.ToNormal, 0.2f), frame.Up);
			if (leg.Progress < 1.0f)
				continue;
			--swinging;
			leg.State = leg.HasPlace ? Foot::Planted : Foot::Dangling;
			if (!leg.HasPlace)
				continue;
			leg.At[0] = leg.To;
			leg.Normal = leg.ToNormal;
			if (leg.Ground != entt::null && registry.valid(leg.Ground))
			{
				const BodyPose ground = Physics->GetPose(leg.Ground);
				leg.OnGround = glm::conjugate(ground.Rotation) * (leg.To - ground.Position);
			}
			if (settings.OnStep)
				creature.Steps.push_back({ leg.Tip, leg.Ground, leg.To, leg.Normal });
		}
		creature.IsPosed = false;
		creature.Recovered = std::min(creature.Recovered + seconds / 0.45f, 1.0f);
		creature.StandsFor = creature.Recovered >= 1.0f && planted * 2 >= creature.Legs.size() ? creature.StandsFor + seconds : 0.0f;

		if (creature.IsDriven)
		{
			MoveBody(creature, settings, frame, wanted, base, seconds);
			creature.IsAsleep = wantsNothing && !onMoving && planted == count && !Physics->IsAwake(creature.Entity);
			if (creature.IsAsleep)
				creature.Linear = creature.Angular = glm::vec3(0.0f);
		}
	}

	// The feet hold the body up like springs. All forces come from feet that stand on something.
	void CreatureSystem::World::MoveBody(Creature& creature, const CreatureComponent& settings, const Frame& frame, const glm::vec3& wanted, const glm::vec3& base, float seconds)
	{
		const entt::registry& registry = Level.GetRegistry();
		const auto* solid = registry.try_get<Rigidbody3DComponent>(creature.Entity);
		const auto* flat = registry.try_get<RigidbodyComponent>(creature.Entity);
		const glm::vec3 gravity = Gravity * (solid ? solid->GravityScale : flat ? flat->GravityScale : 1.0f);
		const glm::vec3 speed = creature.Speed, spin = Physics->GetAngularVelocity(creature.Entity);

		if (settings.LimpAt > 0.0f && creature.Recovered >= 1.0f && glm::distance(speed, creature.Expected) > settings.LimpAt)
			creature.WasHit = true;
		creature.Expected = speed + gravity * seconds;

		if (creature.Plan.Kind == Kind::Above)
		{
			const glm::vec3 missing = frame.Level(wanted + base - speed) * (seconds / (0.1f + seconds));
			creature.Linear = AtMost(missing, creature.Plan.GetTopSpeed() / 0.15f * seconds);
			creature.Angular = frame.Up * ((settings.Turn - glm::dot(spin, frame.Up)) * (seconds / (0.08f + seconds)));
			creature.Expected = speed + creature.Linear;
			return;
		}

		// How far the ground under the feet is from where it should be, and how it leans. That is a plane
		// through all feet, also through the places that swinging ones are heading for.
		float weight = 0.0f, sum = 0.0f, sumA = 0.0f, sumB = 0.0f, lifted = 0.0f;
		uint32_t planted = 0;
		glm::vec3 lean(0.0f), normals(0.0f);
		for (const Leg& leg : creature.Legs)
		{
			if (leg.State == Foot::Dangling || (leg.State == Foot::Swinging && !leg.HasPlace))
				continue;
			const bool isPlanted = leg.State == Foot::Planted;
			planted += isPlanted;
			const float off = glm::dot((isPlanted ? leg.At[0] : leg.To) - frame.Pose.Position, frame.Up) - leg.Home.z;
			weight += 1.0f;
			sum += off;
			sumA += leg.Home.x;
			sumB += leg.Home.y;
			normals += leg.Normal;
			if (!isPlanted)
			{
				// It gives way a little on the side of a foot that is in the air.
				const float high = std::sin(Pi * leg.Progress);
				lifted += high;
				lean += (frame.A * leg.Home.x + frame.B * leg.Home.y) * (high * 0.035f / std::max(creature.Plan.GetRadius(), 0.05f));
			}
		}
		if (planted == 0 || weight == 0.0f)
			return;
		const float meanA = sumA / weight, meanB = sumB / weight, mean = sum / weight;
		float aa = 0.02f * creature.Plan.GetLegLength() * creature.Plan.GetLegLength() * weight, bb = aa, ab = 0.0f, ay = 0.0f, by = 0.0f, rough = 0.0f;
		for (const Leg& leg : creature.Legs)
		{
			if (leg.State == Foot::Dangling || (leg.State == Foot::Swinging && !leg.HasPlace))
				continue;
			const float a = leg.Home.x - meanA, b = leg.Home.y - meanB;
			const float y = glm::dot((leg.State == Foot::Planted ? leg.At[0] : leg.To) - frame.Pose.Position, frame.Up) - leg.Home.z - mean;
			aa += a * a;
			bb += b * b;
			ab += a * b;
			ay += a * y;
			by += b * y;
			rough = std::max(rough, std::abs(y));
		}
		const float determinant = aa * bb - ab * ab;
		const float slopeA = (ay * bb - by * ab) / determinant, slopeB = (by * aa - ay * ab) / determinant;
		const glm::vec3 across = glm::normalize(frame.Up - frame.A * slopeA - frame.B * slopeB); // Square to that plane
		float away = mean - slopeA * meanA - slopeB * meanB;
		if (settings.Climbs || std::abs(slopeA) + std::abs(slopeB) > 0.1f || rough > 0.1f * creature.Plan.GetLegLength())
		{
			// The feet may stand on both sides of a ridge or a corner. The body has to stay clear of it.
			const float stand = creature.Plan.GetStandHeight();
			if (const RaycastHit below = Cast(creature, settings, frame.Pose.Position, frame.Pose.Position - frame.Up * stand))
				away = std::max(away, (stand - below.Distance) * 0.9f);
		}
		away -= 0.02f * creature.Plan.GetLegLength() * lifted / creature.Legs.size() * (1.0f + settings.Bounce);

		// Half of the feet can carry everything.
		const float held = std::min(planted / std::max(creature.Legs.size() * 0.5f, 1.0f), 1.0f);
		const float pull = std::max(glm::length(gravity), 1.0f), most = std::max(settings.Strength, 0.0f) * pull * seconds;
		const float beats = 2.0f * Pi * glm::clamp(settings.Firmness, 0.1f, 15.0f), damping = 1.0f - glm::clamp(settings.Bounce, 0.0f, 1.0f);
		const float rise = Spring(away, glm::dot(speed - base, frame.Up), beats, damping, seconds);
		if (settings.Climbs) // It clings to what it walks on.
			creature.Linear = (-gravity * seconds + frame.Up * glm::clamp(rise, -most, most)) * held;
		else
		{
			// Feet push, but they can't pull. So on the way up they stop pushing in time, or it would jump.
			const float falls = -glm::dot(gravity, frame.Up) * seconds, now = glm::dot(speed - base, frame.Up);
			const float fastest = std::sqrt(2.0f * pull * std::max(away + 0.03f * creature.Plan.GetLegLength() * settings.Bounce, 0.0f));
			creature.Linear = frame.Up * (glm::clamp(std::min(rise, fastest - now) + falls, 0.0f, most) * held);
		}
		const glm::vec3 missing = frame.Level(wanted + base - speed) * (seconds / (0.12f + seconds));
		creature.Linear += AtMost(missing, 1.3f * std::max(pull, creature.Plan.GetTopSpeed() * 3.0f) * seconds * held);
		creature.Push = creature.Linear;

		const glm::vec3 up = frame.Pose.Rotation * glm::vec3(0.0f, 1.0f, 0.0f);
		const glm::vec3 upright = glm::normalize(glm::mix(frame.Up, across, settings.Climbs ? 1.0f : glm::clamp(settings.FollowsGround, 0.0f, 1.0f)) + lean);
		glm::vec3 axis = glm::cross(up, upright);
		const float sine = glm::length(axis), angle = std::atan2(sine, glm::dot(up, upright));
		axis = sine > 1e-4f ? axis / sine : angle > 1.0f ? (creature.Plan.Kind == Kind::Solid ? frame.B : glm::vec3(0.0f, 0.0f, 1.0f)) : glm::vec3(0.0f);
		const glm::vec3 tilting = frame.Level(spin);
		if (creature.Plan.Kind == Kind::Solid)
		{
			creature.Angular = AtMost(Spring(axis * angle, tilting, beats * 1.3f, damping, seconds), 150.0f * seconds) * held;
			creature.Angular += frame.Up * ((settings.Turn - glm::dot(spin, frame.Up)) * (seconds / (0.1f + seconds)) * held);
		}
		else
			creature.Angular = AtMost(Spring(axis * angle, spin, beats * 1.3f, damping, seconds), 150.0f * seconds) * held;
		creature.Expected = speed + creature.Linear + gravity * seconds;

		if (settings.Climbs)
		{
			// Up is wherever the feet say it is.
			const glm::vec3 now = NormalOr(across + NormalOr(normals, across), frame.Up);
			creature.Up = NormalOr(glm::mix(creature.Up, now, 1.0f - std::exp(-seconds * creature.Plan.GetTopSpeed() / creature.Plan.GetLegLength() * 1.5f - seconds * 2.0f)), now);
		}
	}

	// Only one thread at a time may change the physics.
	void CreatureSystem::World::Act(Creature& creature, float seconds)
	{
		if (creature.Entity == entt::null || !creature.IsDriven || creature.IsLimp || creature.IsAsleep || creature.HasMuscles)
			return;
		Physics->AddVelocity(creature.Entity, creature.Linear, creature.Angular);
		if (creature.Push == glm::vec3(0.0f))
			return;
		// What pushes the body up pushes the ground down. A plank bends towards a creature that walks on it.
		uint32_t planted = 0;
		for (const Leg& leg : creature.Legs)
			planted += leg.State == Foot::Planted;
		const entt::registry& registry = Level.GetRegistry();
		float mass = -1.0f;
		for (const Leg& leg : creature.Legs)
		{
			if (leg.State != Foot::Planted || leg.Ground == entt::null || !registry.valid(leg.Ground) || !registry.any_of<Rigidbody3DComponent, RigidbodyComponent>(leg.Ground))
				continue;
			if (mass < 0.0f)
				mass = Physics->GetMass(creature.Entity);
			Physics->AddImpulse(leg.Ground, creature.Push * (-mass / planted), leg.At[0]);
		}
	}

	void CreatureSystem::World::TakeStep(float seconds, uint32_t& looks)
	{
		Synchronise();
		entt::registry& registry = Level.GetRegistry();
		if (Physics)
			Gravity = Physics->GetGravity();
		for (Creature& creature : Creatures)
		{
			if (creature.Entity == entt::null)
				continue;
			const CreatureComponent& settings = registry.get<CreatureComponent>(creature.Entity);
			const glm::vec3 scale = registry.all_of<HierarchyComponent>(creature.Entity) ? [&] { TransformComponent world = registry.get<TransformComponent>(creature.Entity); world.SetFromMatrix(Level.ComputeWorldTransform(creature.Entity)); return world.Scale; }() : registry.get<TransformComponent>(creature.Entity).Scale;
			if (glm::distance(scale, creature.Scale) > 1e-4f * glm::length(scale))
			{
				creature.Scale = scale;
				creature.BuiltHeight = -1.0f;
			}
			if (creature.WasHit)
				creature.LimpFor = settings.LimpTime;
			creature.WasHit = false;
			creature.LimpFor = std::max(creature.LimpFor - seconds, 0.0f);
			creature.IsDriven = IsDriven(creature);
			const bool isLimp = creature.IsDriven && creature.Plan.Kind != Kind::Above && (settings.IsLimp || creature.LimpFor > 0.0f);
			if (isLimp && !creature.IsLimp)
				GoLimp(creature);
			else if (!isLimp && creature.IsLimp)
				GetUp(creature);

			// Muscles start in the pose in which it was built, or once it stands on springy feet.
			const auto* muscles = creature.IsDriven && creature.Plan.Kind != Kind::Above && !creature.Legs.empty() ? registry.try_get<MuscleComponent>(creature.Entity) : nullptr;
			if (muscles && !creature.HasMuscles && !isLimp && (!creature.HasStarted || creature.StandsFor > 0.3f))
				StartMuscles(creature, settings, *muscles);
			else if (muscles && creature.HasMuscles && (muscles->Mind != creature.GivenMind || muscles->BrainID != creature.GivenBrain))
				ChooseBrain(creature, *muscles);
			else if (!muscles && creature.HasMuscles)
				GetUp(creature);
			if (creature.HasMuscles && creature.DownFor > 0.4f)
			{
				creature.DownFor = 0.0f;
				if (muscles->GetsUp)
					creature.LimpFor = std::max(settings.LimpTime * 0.5f, 0.5f);
			}
		}
		ParallelForRanges(Creatures.size(), PerThread, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
				Think(Creatures[i], seconds);
		});
		for (Creature& creature : Creatures)
		{
			Act(creature, seconds);
			looks += creature.Looks;
		}
	}

	// ------------------------------------------------------------------
	// Limp: every part of the legs becomes a thing of its own that hangs from the one before.

	void CreatureSystem::World::GoLimp(Creature& creature)
	{
		creature.IsLimp = true;
		if (creature.HasMuscles)
		{
			creature.HasMuscles = creature.IsAsleep = false;
			creature.Muscle.Relax(Level); // Its legs are bodies already.
			return;
		}
		creature.IsAsleep = false;
		entt::registry& registry = Level.GetRegistry();
		size_t parts = 0;
		for (const Leg& leg : creature.Legs)
			parts += leg.Count;
		if (parts == 0)
			return;
		const float mass = std::max(Physics->GetMass(creature.Entity) * 0.3f / parts, 0.001f);
		for (Leg& leg : creature.Legs)
			AddLegBodies(Level, *Physics, creature.Entity, leg, creature.Plan.Kind, leg.Length / creature.Plan.Legs[leg.Number].Solver.GetLength(), mass);
	}

	void CreatureSystem::World::GetUp(Creature& creature)
	{
		creature.IsLimp = creature.HasMuscles = creature.IsAsleep = false;
		creature.HasStarted = true;
		creature.Recovered = creature.StandsFor = 0.0f;
		entt::registry& registry = Level.GetRegistry();
		const Frame frame = FrameOf(creature, PoseOf(creature.Entity));
		creature.Expected = creature.Speed;
		for (Leg& leg : creature.Legs)
		{
			leg.At.fill(Level.GetWorldPosition(leg.Tip));
			for (uint32_t i = 0; i < leg.Count; ++i)
				leg.LimpTurns[i] = registry.get<TransformComponent>(leg.Parts[i]).Rotation;
			RemoveLegBodies(Level, leg);
			// It looks for ground halfway there. Right now, its own legs are still in the way.
			leg.State = Foot::Swinging;
			leg.HasPlace = false;
			leg.From = leg.At[0];
			leg.To = frame.ToWorld(leg.Home);
			leg.ToNormal = frame.Up;
			leg.Ground = entt::null;
			leg.Progress = 0.0f;
			leg.SwingTime = creature.Plan.GetStepTime() * 1.5f;
			leg.Lift = 0.1f * leg.Length;
			leg.HasLookedTwice = false;
		}
	}

	// ------------------------------------------------------------------
	// Muscles

	bool CreatureSystem::World::IsDriven(const Creature& creature) const
	{
		const entt::registry& registry = Level.GetRegistry();
		const auto* solid = registry.try_get<Rigidbody3DComponent>(creature.Entity);
		const auto* flat = registry.try_get<RigidbodyComponent>(creature.Entity);
		return Physics && (solid ? solid->Type == BodyType::Dynamic && solid->IsEnabled : flat && flat->BodyType == BodyType::Dynamic && flat->IsEnabled);
	}

	void CreatureSystem::World::StartMuscles(Creature& creature, const CreatureComponent& settings, const MuscleComponent& muscles)
	{
		WalkPlan& plan = creature.MusclePlan;
		if (plan.Legs.empty())
		{
			plan = creature.Plan;
			for (uint32_t i = 0; i < creature.Legs.size(); ++i)
				creature.Legs[i].MuscleNumber = i;
		}
		plan.WorkOut(creature.Scale, settings.Height, settings.MaxSpeed, settings.StepTime, true);
		std::vector<LegChain*> chains(plan.Legs.size(), nullptr);
		for (Leg& leg : creature.Legs)
			chains[leg.MuscleNumber] = &leg;
		Muscles::Settings needs;
		needs.GroundMask = settings.GroundMask;
		needs.StepHeight = settings.StepHeight;
		needs.Strength = std::max(muscles.Strength, 0.0f);
		creature.Muscle.Start(Level, *Physics, creature.Entity, plan, chains, needs);
		creature.Muscle.SetClock(creature.Clock);
		creature.Muscle.SetKeepsUp(true);
		creature.HasMuscles = creature.HasStarted = true;
		creature.IsAsleep = false;
		creature.MuscleStep = 0;
		creature.DownFor = creature.StillFor = 0.0f;
		creature.Expected = creature.Speed;

		ChooseBrain(creature, muscles);
		creature.Seen.assign(Muscles::GetInputCount(plan), 0.0f);
	}

	void CreatureSystem::World::ChooseBrain(Creature& creature, const MuscleComponent& muscles)
	{
		const WalkPlan& plan = creature.MusclePlan;
		creature.GivenMind = muscles.Mind;
		creature.GivenBrain = muscles.BrainID;
		creature.Mind = muscles.Mind ? muscles.Mind : AssetRegistry::Get().GetBrain(muscles.BrainID);
		if (creature.Mind && (creature.Mind->Purpose != Muscles::GetPurpose(plan) || creature.Mind->GetInputCount() != Muscles::GetInputCount(plan) || creature.Mind->GetOutputCount() != Muscles::GetOutputCount(plan)))
		{
			PIL_CORE_WARN("This brain was made for another body ({}), and this one is: {}. The creature walks without it.", creature.Mind->Purpose, Muscles::GetPurpose(plan));
			creature.Mind = nullptr;
		}
		creature.Moves.assign(Muscles::GetOutputCount(plan), 0.0f);
	}

	void CreatureSystem::World::UseMuscles(Creature& creature, const CreatureComponent& settings, float seconds)
	{
		if (settings.LimpAt > 0.0f && glm::distance(creature.Speed, creature.Expected) > settings.LimpAt)
			creature.WasHit = true;
		creature.Expected = creature.Speed;

		// It rests once it stands still. The motors hold it.
		const bool isStill = glm::length(settings.Move) < 1e-3f && std::abs(settings.Turn) < 1e-3f && glm::length(creature.Speed) < 0.05f * creature.Plan.GetTopSpeed();
		creature.StillFor = isStill ? creature.StillFor + seconds : 0.0f;
		creature.IsAsleep = creature.StillFor > 1.5f && creature.DownFor == 0.0f && creature.MuscleStep == 0;
		if (creature.IsAsleep)
			return;

		if (creature.MuscleStep == 0)
		{
			std::array<bool, 64> touched{};
			for (const Leg& leg : creature.Legs)
				touched[leg.MuscleNumber % 64] = creature.Muscle.IsPlanted(leg.MuscleNumber);
			creature.Muscle.See(*Physics, settings.Move, settings.Turn, creature.Seen.data());
			creature.Looks += static_cast<uint32_t>(creature.Legs.size()) * 2;
			if (creature.Mind)
				creature.Mind->Think(creature.Seen.data(), creature.Moves.data());
			creature.Muscle.Decide(creature.Moves.data());
			for (const Leg& leg : creature.Legs)
				if (settings.OnStep && creature.Muscle.IsPlanted(leg.MuscleNumber) && !touched[leg.MuscleNumber % 64])
					creature.Steps.push_back({ leg.Tip, creature.Muscle.GetGround(leg.MuscleNumber), creature.Muscle.GetFoot(leg.MuscleNumber), creature.Muscle.GetNormal(leg.MuscleNumber) });
			creature.DownFor = creature.Muscle.Judge().IsDown ? creature.DownFor + Muscles::TurnSeconds : 0.0f;
		}
		creature.Muscle.Pull(Level, creature.MuscleStep * seconds);
		creature.MuscleStep = 1 - creature.MuscleStep;
	}

	// ------------------------------------------------------------------
	// Bending the legs to where the feet are. Once per picture, on any thread

	void CreatureSystem::World::Bend(Creature& creature, const CreatureComponent& settings, float share)
	{
		entt::registry& registry = Level.GetRegistry();
		const TransformComponent& body = registry.get<TransformComponent>(creature.Entity);
		if (creature.IsPosed && body == creature.PosedAt)
			return; // Nothing has moved since.
		creature.PosedAt = body;
		creature.IsPosed = creature.IsAsleep;

		const glm::mat4 toWorld = registry.all_of<HierarchyComponent>(creature.Entity) ? Level.ComputeWorldTransform(creature.Entity) : body.GetTransform();
		const glm::mat4 toBody = glm::inverse(toWorld);
		if (!std::isfinite(toBody[3].x))
			return;
		// The body is one step behind while the physics runs alongside, so the feet are too.
		const size_t newest = Physics && Physics->RunsAlongside() ? 1 : 0;
		for (Leg& leg : creature.Legs)
		{
			glm::vec3 foot = glm::mix(leg.At[newest + 1], leg.At[newest], share);
			if (creature.Plan.Kind != Kind::Solid)
				foot.z = toWorld[3].z; // Its depth is only for drawing.
			LegSolver::Pose pose;
			creature.Plan.Legs[leg.Number].Solver.Solve(toBody * glm::vec4(foot, 1.0f), pose);
			glm::quat above(1.0f, 0.0f, 0.0f, 0.0f);
			for (uint32_t i = 0; i < leg.Count; ++i)
			{
				const glm::quat turn = pose.Turns[i] * leg.BuiltTurns[i];
				glm::quat local = glm::normalize(glm::conjugate(above) * turn);
				if (creature.Recovered < 1.0f)
					local = glm::slerp(leg.LimpTurns[i], local, Smooth(creature.Recovered));
				if (creature.Plan.Kind != Kind::Solid) // Flat things don't tilt, not even in the last digit.
					local = glm::normalize(glm::quat(local.w, 0.0f, 0.0f, local.z));
				registry.get<TransformComponent>(leg.Parts[i]).Rotation = local;
				above = turn;
			}
			if (registry.get<LegComponent>(leg.Tip).LiesFlat && creature.Plan.Kind != Kind::Above)
			{
				const glm::vec3 normal = NormalOr(glm::vec3(toBody * glm::vec4(leg.Normal, 0.0f)), { 0.0f, 1.0f, 0.0f });
				registry.get<TransformComponent>(leg.Tip).Rotation = glm::normalize(glm::conjugate(above) * TurnBetween({ 0.0f, 1.0f, 0.0f }, normal) * leg.BuiltTip);
			}
		}
	}

	// ------------------------------------------------------------------
	// The system

	CreatureSystem::CreatureSystem(PhysicsSystem* physics)
		: m_Physics(physics)
	{
	}

	CreatureSystem::~CreatureSystem() { OnDetach(); }

	void CreatureSystem::OnAttach(Scene* scene)
	{
		OnDetach();
		System::OnAttach(scene);
		m_World = std::make_unique<World>(World{ *scene, m_Physics });
		if (m_Physics)
			m_StepWork = m_Physics->AddStepWork([this](float seconds)
			{
				if (m_IsRead) // The first step since the last update
				{
					m_IsRead = false;
					m_Stats.ThinkMilliseconds = 0.0f;
					m_Stats.Looks = 0;
				}
				const Clock::time_point start = Clock::now();
				m_World->TakeStep(seconds, m_Stats.Looks);
				m_Stats.ThinkMilliseconds += MillisecondsSince(start);
			});
	}

	void CreatureSystem::OnDetach()
	{
		if (m_Physics && m_StepWork != 0)
			m_Physics->RemoveStepWork(m_StepWork);
		m_StepWork = 0;
		if (m_Scene)
		{
			m_Scene->GetRegistry().clear<CreatureLink>();
			m_Scene->GetRegistry().clear<LegLink>();
		}
		m_World.reset();
		m_Stats = {};
		System::OnDetach();
	}

	void CreatureSystem::OnUpdate(float deltaTime)
	{
		if (!m_World)
			return;
		World& world = *m_World;
		float share = 1.0f;
		if (m_Physics)
			share = m_Physics->GetShareOfStep();
		else
		{
			world.Waiting = std::min(world.Waiting + std::max(deltaTime, 0.0f), 0.1f);
			for (; world.Waiting >= StepSeconds - 1e-5f; world.Waiting -= StepSeconds)
				world.TakeStep(StepSeconds, m_Stats.Looks);
			share = glm::clamp(world.Waiting / StepSeconds, 0.0f, 1.0f);
		}

		const Clock::time_point start = Clock::now();
		const entt::registry& registry = m_Scene->GetRegistry();
		const auto isThere = [&](const Creature& creature) { return creature.Entity != entt::null && registry.valid(creature.Entity) && registry.all_of<CreatureComponent, TransformComponent, CreatureLink>(creature.Entity) && creature.HasStarted; };
		CreatureStats stats;
		std::vector<Footstep> steps;
		std::vector<std::function<void(const Footstep&)>> listeners;
		ParallelForRanges(world.Creatures.size(), PerThread, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
			{
				Creature& creature = world.Creatures[i];
				if (isThere(creature) && !creature.IsLimp && !creature.HasMuscles && (creature.IsAsleep || world.IsWhole(creature)))
					world.Bend(creature, registry.get<CreatureComponent>(creature.Entity), share);
			}
		});
		for (Creature& creature : world.Creatures)
		{
			if (!isThere(creature))
				continue;
			++stats.Creatures;
			stats.Asleep += creature.IsAsleep;
			for (const Footstep& step : creature.Steps)
			{
				steps.push_back(step);
				listeners.push_back(registry.get<CreatureComponent>(creature.Entity).OnStep);
			}
			creature.Steps.clear();
		}
		stats.PoseMilliseconds = MillisecondsSince(start);
		stats.ThinkMilliseconds = m_Stats.ThinkMilliseconds;
		stats.Looks = m_Stats.Looks;
		m_Stats = stats;
		m_IsRead = true;
		for (size_t i = 0; i < steps.size(); ++i) // They may do anything, so this comes last.
			if (listeners[i])
				listeners[i](steps[i]);
	}

	CreatureState CreatureSystem::GetState(entt::entity entity) const
	{
		CreatureState state;
		const auto* link = m_World && m_Scene->GetRegistry().valid(entity) ? m_Scene->GetRegistry().try_get<CreatureLink>(entity) : nullptr;
		if (!link)
			return state;
		const Creature& creature = m_World->Creatures[link->Slot];
		state.Legs = static_cast<uint32_t>(creature.Legs.size());
		for (const Leg& leg : creature.Legs)
			state.Planted += !creature.IsLimp && (creature.HasMuscles ? creature.Muscle.IsPlanted(leg.MuscleNumber) : leg.State == Foot::Planted);
		state.HasMuscles = creature.HasMuscles;
		state.HasBrain = creature.HasMuscles && creature.Mind;
		state.IsLimp = creature.IsLimp;
		state.IsAsleep = creature.IsAsleep;
		state.TopSpeed = creature.HasMuscles ? creature.MusclePlan.GetTopSpeed() : creature.Plan.GetTopSpeed();
		state.Up = creature.Up;
		return state;
	}

	glm::vec3 CreatureSystem::GetFootPosition(entt::entity foot) const
	{
		const auto* link = m_World && m_Scene->GetRegistry().valid(foot) ? m_Scene->GetRegistry().try_get<LegLink>(foot) : nullptr;
		if (link && link->Slot < m_World->Creatures.size() && !m_World->Creatures[link->Slot].IsLimp && !m_World->Creatures[link->Slot].HasMuscles)
		{
			for (const Leg& leg : m_World->Creatures[link->Slot].Legs)
				if (leg.Tip == foot)
					return leg.At[0];
		}
		return m_Scene ? m_Scene->GetWorldPosition(foot) : glm::vec3(0.0f);
	}

	bool CreatureSystem::IsPlanted(entt::entity foot) const
	{
		const auto* link = m_World && m_Scene->GetRegistry().valid(foot) ? m_Scene->GetRegistry().try_get<LegLink>(foot) : nullptr;
		if (!link || link->Slot >= m_World->Creatures.size() || m_World->Creatures[link->Slot].IsLimp)
			return false;
		for (const Leg& leg : m_World->Creatures[link->Slot].Legs)
			if (leg.Tip == foot)
				return m_World->Creatures[link->Slot].HasMuscles ? m_World->Creatures[link->Slot].Muscle.IsPlanted(leg.MuscleNumber) : leg.State == Foot::Planted;
		return false;
	}

	entt::entity CreatureSystem::TearOff(entt::entity foot)
	{
		entt::registry* registry = m_World ? &m_Scene->GetRegistry() : nullptr;
		const auto* link = registry && registry->valid(foot) ? registry->try_get<LegLink>(foot) : nullptr;
		if (!link || link->Slot >= m_World->Creatures.size())
			return entt::null;
		Creature& creature = m_World->Creatures[link->Slot];
		const auto leg = std::find_if(creature.Legs.begin(), creature.Legs.end(), [&](const Leg& one) { return one.Tip == foot; });
		if (leg == creature.Legs.end() || !m_World->IsWhole(creature, *leg)) // Others may have gone in the same moment.
			return entt::null;

		// Without physics of its own the leg can't fall.
		LegChain chain = *leg;
		if (creature.IsDriven && creature.Plan.Kind != Kind::Above)
		{
			if (chain.AddedBodies == 0)
				AddLegBodies(*m_Scene, *m_Physics, creature.Entity, chain, creature.Plan.Kind, leg->Length / creature.Plan.Legs[leg->Number].Solver.GetLength(), std::max(m_Physics->GetMass(creature.Entity) * 0.05f / chain.Count, 0.001f));
			registry->remove<JointComponent>(chain.Parts[0]);
			for (uint32_t i = 1; i < chain.Count; ++i)
				if (auto* joint = registry->try_get<JointComponent>(chain.Parts[i]))
					joint->Motor = JointMotor::Off;
			creature.IsAsleep = false;
			creature.StillFor = 0.0f;
			m_Physics->WakeUp(creature.Entity);
			// A little jump to the side, or it might stay leaning against the body.
			const glm::vec3 up = NormalOr(-m_Physics->GetGravity(), { 0.0f, 1.0f, 0.0f });
			glm::vec3 away = m_Scene->GetWorldPosition(Entity(foot, m_Scene)) - m_Scene->GetWorldPosition(Entity(creature.Entity, m_Scene));
			away = (NormalOr(away - up * glm::dot(away, up), glm::vec3(0.0f)) + up * 0.7f) * std::sqrt(leg->Length) * 1.5f;
			for (uint32_t i = 0; i < chain.Count; ++i)
				m_Physics->AddVelocity(chain.Parts[i], away);
		}
		m_Scene->SetParent(Entity(chain.Parts[0], m_Scene), Entity(), true);
		registry->remove<LegComponent>(foot);
		return chain.Parts[0];
	}

} // namespace Pillar
