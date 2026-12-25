#include "CreatureSystem.h"
#include "PhysicsSystem.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/Creatures/CreatureLegs.h"
#include "Pillar/Creatures/Fingers.h"
#include "Pillar/Creatures/Grip.h"
#include "Pillar/Creatures/Handover.h"
#include "Pillar/Creatures/Muscles.h"
#include "Pillar/Creatures/WeightShift.h"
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
#include <limits>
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
			Dangling, // There is nothing to stand on.
			Reaching, // In the air, towards a place that is a little too far away. See LegComponent::Holds.
			Free      // The limb has something else to do. See LegComponent::IsFree.
		};

		// A bone between the body and its legs. The game may move it at any time.
		struct BackBone
		{
			entt::entity Entity = entt::null;
			int32_t Above = -1; // In the same list. -1: the body
			glm::mat4 Built{ 1.0f }, Unbuilt{ 1.0f }; // Seen from the body, and back
			glm::quat BuiltTurn{ 1.0f, 0.0f, 0.0f, 0.0f };
			TransformComponent Last;
			glm::mat4 Now{ 1.0f };
			glm::mat4 Shift{ 1.0f }; // Takes what hangs from it from where it was built to where it is now.
			bool HasMoved = true;
		};

		// A foot that keeps its angle to the ground, with everything that is stiff above the sole, and its toes
		struct Sole
		{
			std::array<glm::quat, 3> Turn{}; // In the world after the last three steps, compared to how it was built. The newest one first
			glm::quat From{ 1.0f, 0.0f, 0.0f, 0.0f }, To{ 1.0f, 0.0f, 0.0f, 0.0f };
			glm::quat OnGround{ 1.0f, 0.0f, 0.0f, 0.0f }; // In the space of what it stands on
			glm::vec3 Ahead{ 0.0f, 0.0f, -1.0f }; // Towards its toes, as it was built. Level
			float Front = 0.0f; // How far they reach from the middle of the sole, as built
			float ToeSize = 1.0f; // How much bigger things are for the body than for the toes
			Fingers Toes;
			std::array<glm::vec3, Fingers::Most> Tips{}; // Of the toes, seen from the sole as it was built
			std::array<float, Fingers::Most> Depth{};
			std::array<std::array<float, Fingers::Most>, 3> Bend{}; // Like Turn
			std::array<float, Fingers::Most> FitBefore{}, Fit{};    // What the ground asks for, before this step and after it
			glm::quat OldTo{ 1.0f, 0.0f, 0.0f, 0.0f };              // Like OldTo of its leg
			std::array<float, Fingers::Most> OldFit{};
			std::array<float, 3> Spread{};
			std::array<float, Fingers::Most + 1> Drawn{};
		};

		// What a limb needs while it has something else to do, and on its way back to being a leg
		struct Errand
		{
			float HipHeight = std::numeric_limits<float>::quiet_NaN(), Sinks = 0.0f; // Where its hip is in the world, and how fast that goes down
			Handover Before;               // How its bones were bent when it came back
			std::array<float, 3> IsOver{}; // How much of that is over after the last three steps, the newest one first
			glm::vec3 Around{ 0.0f };      // How far its way back bulges out, to stay clear of its hip
		};

		struct Leg : LegChain
		{
			uint32_t Number = 0; // Of its part in the plan
			int32_t Back = -1, Sole = -1; // Which one of the creature, if any
			float Share = 1.0f, StepHeight = 0.0f; // From its component
			glm::vec3 Home{ 0.0f }, Hip{ 0.0f }; // From the plan
			glm::vec3 NextHome{ 0.0f }; // Where the foot belongs from its next step on. The same, unless the spread has changed since the last one
			float Spread = 1.0f, NextSpread = 1.0f;
			bool IsStiff = false;       // The foot is, so the leg folds properly above it.
			float Length = 1.0f;
			Foot State = Foot::Dangling;
			bool IsFree = false;    // From its component
			bool ComesBack = false; // It was free, and hasn't stood since. Until then it doesn't count either.
			bool Drops = false;     // It comes down from above, without an arch.
			bool IsCalm = false;    // This step begins and ends slowly. For those that aren't part of a walk
			std::array<glm::vec3, 3> At{};          // In the world after the last three steps, the newest one first
			glm::vec3 Normal{ 0.0f, 1.0f, 0.0f };
			entt::entity Ground = entt::null;       // What it stands on or is about to
			bool GroundMoves = false;
			glm::vec3 OnGround{ 0.0f };             // Where, in the space of that object
			glm::vec3 From{ 0.0f }, To{ 0.0f }, ToNormal{ 0.0f, 1.0f, 0.0f };
			float Progress = 0.0f, SwingTime = 0.2f, Lift = 0.1f;
			glm::vec3 OldTo{ 0.0f };                // Where it was going before it changed its mind
			float ChangedAt = -1.0f;                // How far this step was then. Below 0: it hasn't.
			bool HasLookedTwice = false, HasPlace = false;
			float Floor = 0.0f;                     // How high the ground is where it stands or would like to stand
			int LastCycle = 0;
			float StoodFor = 0.0f; // Since its last step, in seconds
			float Load = 0.0f;     // Its part of the weight, from 0 to 1. Only known if the creature has some heft
			uint32_t MuscleNumber = 0; // Of the leg in the plan for the muscles, which also keeps those that are lost

			// While limp
			std::array<glm::quat, MostParts> LimpTurns{};

			std::shared_ptr<Errand> Away; // Hardly any limb has one.
			bool Holds = false;           // From its component
			std::shared_ptr<Grip> Hold;   // Only if it holds on to something, or is on its way there or back
			bool Counts() const { return State != Foot::Free && State != Foot::Reaching && !ComesBack; }
			// How much of the change is behind it: from 0 to 1, without a jerk
			float GetChange() const { return ChangedAt < 0.0f || Progress >= 1.0f ? 1.0f : GripWay::Smooth((Progress - ChangedAt) / (1.0f - ChangedAt)); }

			// Its foot belongs somewhere else now, and goes there with its next step.
			bool HasNewHome() const { return (Home.x != NextHome.x || Home.y != NextHome.y) && glm::distance(glm::vec2(Home), glm::vec2(NextHome)) > 0.03f * Length; }
			void TakeNewHome() { Home = NextHome; Spread = NextSpread; }
		};

		// How high the body goes when something hangs down below it. See CreatureComponent::Clearance.
		struct Ride
		{
			// It feels where its belly will be then. In seconds for something 10 metres high; small ones are quicker.
			static constexpr std::array<float, 8> Moments{ 0.0f, 0.6f, 1.3f, 2.1f, 3.0f, 4.1f, 5.4f, 6.9f };
			bool IsOn = false, IsNew = false;
			float Height = 0.0f, Speed = 0.0f; // Of the middle of the body, along Up. The springs of the legs follow this.
			float Floor = 0.0f;                // Where it stands, whichever feet are down
			float Stand = 0.0f;                // What the settings asked for in the last step
			float Pace = 1.0f;                 // It slows down if it can't get up in time.
			float Climbs = 0.0f;               // 1 while it rises or sinks as fast as it can
			std::array<float, Moments.size()> Tops{}; // How low the belly could hang there
			uint32_t Turn = 0;
			glm::vec3 Upright{ 0.0f, 1.0f, 0.0f };
		};

		// Its weight moves over the feet that carry it. See CreatureComponent::Heft.
		struct Shift
		{
			bool IsOn = false;
			glm::vec3 Away{ 0.0f };  // From where the body would be if it glided along
			glm::vec3 Speed{ 0.0f }, Gains{ 0.0f }; // How fast that changes, and how fast this does
			glm::vec3 Goal{ 0.0f };
			float Carried = 1.0f;    // Which share of its feet carries it now
			glm::vec3 Lacking{ 0.0f }; // Towards those that don't
		};

		struct Creature
		{
			entt::entity Entity = entt::null; // Null: this entry is free.
			WalkPlan Plan;
			bool IsDriven = false; // Its body is dynamic, so the legs move it.
			std::vector<Leg> Legs;
			std::vector<BackBone> Back; // Those further up come first
			std::vector<Sole> Soles;
			uint32_t BackVersion = 0, PosedBack = 0, NextCheck = 0;
			bool HasShares = false; // Its legs carry differently much.
			bool HasFree = false;   // One of its limbs is busy with something else, or on its way back.
			bool HasHolds = false;  // One of its feet holds on to a place that the game has picked, or is on its way there or back.
			uint32_t Counted = 0;   // How many legs it walks with, without those that are free
			glm::vec3 Scale{ 1.0f };
			float BuiltHeight = -1.0f, BuiltMaxSpeed = -1.0f, BuiltStepTime = -1.0f, BuiltSpread = 1.0f, BuiltHeft = 0.0f; // The settings that the plan was worked out with
			float BuiltClearance = 0.0f;
			std::array<float, 3> Folds{}; // 1 while it crouches or spreads its legs. After the last three steps, the newest one first

			float Clock = 0.0f;
			glm::vec3 Up{ 0.0f, 1.0f, 0.0f };
			glm::vec3 Place{ 0.0f }, Speed{ 0.0f }, Expected{ 0.0f }; // Expected: its speed if nothing hits it
			bool HasStarted = false, IsAsleep = false, IsPosed = false, IsLimp = false, IsRising = false; // Rising: it gets up after a fall.
			float LimpFor = 0.0f, Recovered = 1.0f;
			TransformComponent PosedAt;
			Ride Riding;
			Shift Shifting;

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
			float SinceLift = 0.0f; // How long ago it lifted a foot while it settles
			float SinceGrab = 1e6f; // And how long ago a foot left the ground to hold on to something

			// What Think wants, for the thread that may change things
			glm::vec3 Linear{ 0.0f }, Angular{ 0.0f }, Push{ 0.0f };
			bool WasHit = false, IsHeld = false, HasLostHold = false; // Held: a foot of it stands on something.
			uint32_t Looks = 0;
			std::vector<Footstep> Steps;

			// What this foot holds on to, if anything. Hardly any creature does that, so the others don't even look at their legs.
			Grip* GripOf(const Leg& leg) const { return HasHolds ? leg.Hold.get() : nullptr; }
		};

		struct Hold
		{
			bool IsThere = false;
			bool IsSeen = false; // There is ground, but it can't be used. Often it is too far down.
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
		void MeasureBack(Creature& creature);
		void MeasureSole(Creature& creature, Leg& leg, const LegComponent& own);
		void FollowBack(Creature& creature) const;
		void PlaceHips(Creature& creature) const;
		void ReadLeg(Creature& creature, size_t number) const;
		bool ReadHold(Leg& leg) const;
		void FindBusy();

		void TakeStep(float seconds, uint32_t& looks);
		void Think(Creature& creature, float seconds);
		void Start(Creature& creature, const CreatureComponent& settings, const Frame& frame);
		void RideOver(Creature& creature, const CreatureComponent& settings, const Frame& frame, const glm::vec3& course, float seconds);
		template <typename Aim>
		void ShiftWeight(Creature& creature, const CreatureComponent& settings, const Frame& frame, const glm::vec3& glides, float pace, bool isGoing, const Aim& aim, float seconds) const;
		void MoveBody(Creature& creature, const CreatureComponent& settings, const Frame& frame, const glm::vec3& wanted, const glm::vec3& base, float seconds);
		void Act(Creature& creature, float seconds);
		Frame FrameOf(const Creature& creature, const BodyPose& pose) const;
		Hold Look(Creature& creature, const CreatureComponent& settings, const Frame& frame, const Leg& leg, const glm::vec3& spot, const glm::vec3& hip, const glm::vec3& way);
		Hold LookOnce(Creature& creature, const CreatureComponent& settings, const Frame& frame, const Leg& leg, const glm::vec3& spot, const glm::vec3& hip);
		RaycastHit Cast(Creature& creature, const CreatureComponent& settings, const glm::vec3& from, const glm::vec3& to) const;
		glm::vec3 AnkleAbove(const Creature& creature, const Frame& frame, const Leg& leg) const;
		glm::quat LieOn(const Creature& creature, const Frame& frame, const Leg& leg, const glm::vec3& normal, float turned) const;
		bool FollowHold(Creature& creature, const CreatureComponent& settings, const Frame& frame, Leg& leg) const;
		float GetStretch(const Creature& creature, const Frame& frame, const Leg& leg) const;
		float GetHoldStretch(const Creature& creature, const Frame& frame, const Leg& leg, const glm::vec3& hip) const;
		static void MeasureHold(const Frame& frame, Leg& leg);
		void FindWay(Creature& creature, const CreatureComponent& settings, const Frame& frame, Leg& leg, const glm::vec3& drift) const;
		void ReachOut(Creature& creature, const Frame& frame, Leg& leg, float time, float seconds) const;
		void FitSole(Creature& creature, const CreatureComponent& settings, const Frame& frame, Leg& leg, float turned) const;
		void SwingSole(Creature& creature, Leg& leg, float lift) const;

		void GoLimp(Creature& creature);
		void GetUp(Creature& creature);
		void StartMuscles(Creature& creature, const CreatureComponent& settings, const MuscleComponent& muscles);
		void ChooseBrain(Creature& creature, const MuscleComponent& muscles);
		void UseMuscles(Creature& creature, const CreatureComponent& settings, float seconds);
		bool IsDriven(const Creature& creature) const;
		void Bend(Creature& creature, float share);
		static void BendToes(entt::registry& registry, Sole& sole, size_t newest, float share);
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
			Creatures[slot].NextCheck = slot;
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
			const entt::entity above = i > 0 ? leg.Parts[i - 1] : leg.Root;
			if (!relatives->contains(below) || relatives->get(below).Parent != above || !transforms->contains(below))
				return false;
			below = above;
		}
		for (int32_t i = leg.Back; i >= 0; i = creature.Back[i].Above)
		{
			const BackBone& bone = creature.Back[i];
			const entt::entity above = bone.Above >= 0 ? creature.Back[bone.Above].Entity : creature.Entity;
			if (!relatives->contains(bone.Entity) || relatives->get(bone.Entity).Parent != above || !transforms->contains(bone.Entity))
				return false;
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
			if (IsWhole(creature, leg))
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
			const LegComponent& own = registry.get<LegComponent>(tip);
			if (!MeasureLeg(Level, creature.Entity, tip, creature.Plan.Kind, leg, plan, isAbove ? 0 : own.FootParts))
			{
				registry.emplace_or_replace<LegLink>(tip, LegLink{ ~0u }); // Don't ask again.
				continue;
			}
			registry.emplace_or_replace<LegLink>(tip, LegLink{ slot });
			leg.IsStiff = own.FootParts > 0 && !isAbove;
			creature.Legs.push_back(leg);
			creature.Plan.Legs.push_back(plan);
			if ((own.LiesFlat || own.FootParts > 0) && !isAbove)
				MeasureSole(creature, creature.Legs.back(), own);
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
		std::vector<Sole> soles; // Without those of legs that are gone
		for (Leg& leg : creature.Legs)
			if (leg.Sole >= 0)
			{
				soles.push_back(std::move(creature.Soles[leg.Sole]));
				leg.Sole = static_cast<int32_t>(soles.size()) - 1;
			}
		creature.Soles = std::move(soles);
		MeasureBack(creature);
		for (size_t i = 0; i < creature.Legs.size(); ++i)
			ReadLeg(creature, i);
		creature.BuiltHeight = -1.0f;
		creature.IsPosed = false;
	}

	// The bones between the body and the legs. Those that were there before may have moved since, so they are
	// only measured once.
	void CreatureSystem::World::MeasureBack(Creature& creature)
	{
		const std::vector<BackBone> before = std::move(creature.Back);
		creature.Back.clear();
		const entt::registry& registry = Level.GetRegistry();
		const std::function<int32_t(entt::entity)> add = [&](entt::entity entity) -> int32_t
		{
			if (entity == creature.Entity || entity == entt::null)
				return -1;
			const auto isIt = [&](const BackBone& bone) { return bone.Entity == entity; };
			const auto there = std::find_if(creature.Back.begin(), creature.Back.end(), isIt);
			if (there != creature.Back.end())
				return static_cast<int32_t>(there - creature.Back.begin());
			const int32_t above = add(Level.GetParent(Entity(entity, &Level)));
			BackBone bone;
			const auto old = std::find_if(before.begin(), before.end(), isIt);
			if (old != before.end())
				bone = *old;
			else
			{
				const auto& local = registry.get<TransformComponent>(entity);
				bone.Entity = entity;
				bone.Built = (above >= 0 ? creature.Back[above].Built : glm::mat4(1.0f)) * local.GetTransform();
				bone.Unbuilt = glm::inverse(bone.Built);
				bone.BuiltTurn = glm::normalize((above >= 0 ? creature.Back[above].BuiltTurn : glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) * local.Rotation);
			}
			bone.Above = above;
			bone.Last.Scale = glm::vec3(0.0f); // Work out where it is.
			creature.Back.push_back(bone);
			return static_cast<int32_t>(creature.Back.size()) - 1;
		};
		for (Leg& leg : creature.Legs)
			leg.Back = add(leg.Root);
	}

	void CreatureSystem::World::MeasureSole(Creature& creature, Leg& leg, const LegComponent& own)
	{
		entt::registry& registry = Level.GetRegistry();
		const WalkPlan::Leg& plan = creature.Plan.Legs.back();
		Sole sole;

		// Toes hang below the ankle, or below the sole itself.
		entt::entity hand = own.FootParts > 0 ? leg.Parts[leg.Count - 1] : leg.Tip;
		sole.Toes.Find(Level, hand, leg.Tip);
		if (sole.Toes.GetCount() == 0 && hand != leg.Tip)
			sole.Toes.Find(Level, hand = leg.Tip);
		glm::mat4 matrix(1.0f);
		for (entt::entity above = hand; above != creature.Entity; above = registry.get<HierarchyComponent>(above).Parent)
			matrix = registry.get<TransformComponent>(above).GetTransform() * matrix;
		const glm::vec3 palm = glm::inverse(glm::mat3(matrix)) * glm::vec3(0.0f, -1.0f, 0.0f);
		sole.Toes.SetPalm(NormalOr(palm, { 0.0f, -1.0f, 0.0f }));
		glm::vec3 ahead(0.0f);
		for (uint32_t i = 0; i < sole.Toes.GetCount(); ++i)
		{
			sole.Tips[i] = glm::vec3(matrix * glm::vec4(sole.Toes.GetTip(i), 1.0f)) - plan.GetFoot();
			sole.Depth[i] = sole.Toes.GetDepth(i, 0.0f);
			ahead += sole.Tips[i];
		}
		sole.ToeSize = 1.0f / std::max(glm::length(palm), 1e-6f);
		if (sole.Toes.GetCount() == 0)
			ahead = plan.Sole;
		ahead.y = 0.0f;
		sole.Ahead = glm::length(ahead) > 0.02f * plan.Solver.GetLength() ? glm::normalize(ahead) : creature.Plan.Kind == Kind::Side ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, -1.0f);
		sole.Front = std::max(own.Thickness, 0.01f);
		for (uint32_t i = 0; i < sole.Toes.GetCount(); ++i)
			sole.Front = std::max(sole.Front, glm::dot(sole.Tips[i], sole.Ahead));
		leg.Sole = static_cast<int32_t>(creature.Soles.size());
		creature.Soles.push_back(std::move(sole));
	}

	// Where the bones of its back are now, seen from the body
	void CreatureSystem::World::FollowBack(Creature& creature) const
	{
		const entt::registry& registry = Level.GetRegistry();
		bool hasChanged = false;
		for (BackBone& bone : creature.Back)
		{
			const TransformComponent& local = registry.get<TransformComponent>(bone.Entity);
			bone.HasMoved = local != bone.Last || (bone.Above >= 0 && creature.Back[bone.Above].HasMoved);
			if (!bone.HasMoved)
				continue;
			hasChanged = true;
			bone.Last = local;
			bone.Now = bone.Above >= 0 ? creature.Back[bone.Above].Now * local.GetTransform() : local.GetTransform();
			bone.Shift = bone.Now * bone.Unbuilt;
		}
		creature.BackVersion += hasChanged;
	}

	// Legs go where their back takes them. The feet belong below their hips, and as low as ever.
	void CreatureSystem::World::PlaceHips(Creature& creature) const
	{
		for (Leg& leg : creature.Legs)
		{
			const WalkPlan::Leg& plan = creature.Plan.Legs[leg.Number];
			leg.NextSpread = plan.Spread;
			if (!creature.HasStarted || !leg.Counts())
				leg.Spread = plan.Spread;
			leg.Hip = plan.Hip;
			const auto homeAt = [&](float spread)
			{
				const glm::vec2 home = plan.Built * spread;
				if (leg.Back < 0)
					return glm::vec3(home, plan.Home.z);
				const glm::mat4& shift = creature.Back[leg.Back].Shift;
				glm::vec2 out = home - glm::vec2(plan.Hip);
				if (creature.Plan.Kind == Kind::Solid)
				{
					const glm::vec2 back(shift[2].x, shift[2].z); // Which way its back looks now, level
					if (glm::length(back) > 0.3f)
					{
						const glm::vec2 way = glm::normalize(back);
						out = { out.x * way.y + out.y * way.x, out.y * way.y - out.x * way.x };
					}
				}
				return glm::vec3(leg.Hip.x + out.x, leg.Hip.y + out.y, plan.Home.z);
			};
			if (leg.Back >= 0)
				leg.Hip = creature.Plan.ToPlan(glm::vec3(creature.Back[leg.Back].Shift * glm::vec4(plan.Solver.GetHip(), 1.0f)) * creature.Scale);
			leg.NextHome = homeAt(plan.Spread);
			leg.Home = leg.Spread == plan.Spread ? leg.NextHome : homeAt(leg.Spread);
		}
	}

	// What the component of a leg says now
	void CreatureSystem::World::ReadLeg(Creature& creature, size_t number) const
	{
		Leg& leg = creature.Legs[number];
		WalkPlan::Leg& plan = creature.Plan.Legs[number];
		const LegComponent& own = Level.GetRegistry().get<LegComponent>(leg.Tip);
		leg.StepHeight = own.StepHeight;
		const float share = own.Share > 0.0f ? own.Share : 1.0f;
		if (share != leg.Share)
		{
			leg.Share = share;
			creature.HasShares = std::any_of(creature.Legs.begin(), creature.Legs.end(), [](const Leg& one) { return one.Share != 1.0f; });
		}
		if (own.Rhythm != plan.WantedRhythm || own.StepTime != plan.WantedStepTime || own.LeastSpread != plan.LeastSpread)
		{
			plan.WantedRhythm = own.Rhythm;
			plan.WantedStepTime = own.StepTime;
			plan.LeastSpread = own.LeastSpread;
			creature.BuiltHeight = -1.0f; // Work the plan out again.
		}
		leg.IsFree = own.IsFree;
		if (own.IsFree != plan.IsFree)
		{
			plan.IsFree = own.IsFree;
			creature.BuiltHeight = -1.0f; // The rhythm is another one.
		}
	}

	// Hardly any limb is ever free, or holds on to something. So this looks at all of them in one go, and nobody else has to ask.
	void CreatureSystem::World::FindBusy()
	{
		const entt::registry& registry = Level.GetRegistry();
		const auto* legs = registry.storage<LegComponent>();
		if (!legs)
			return;
		for (const auto [foot, leg] : legs->each())
			if (const auto* link = leg.IsFree || leg.Holds ? registry.try_get<LegLink>(foot) : nullptr; link && link->Slot < Creatures.size())
				(leg.IsFree ? Creatures[link->Slot].HasFree : Creatures[link->Slot].HasHolds) = true;
	}

	// What the game wants a foot to hold on to. That may change at any time. Says whether it has.
	bool CreatureSystem::World::ReadHold(Leg& leg) const
	{
		const LegComponent& own = Level.GetRegistry().get<LegComponent>(leg.Tip);
		const bool holds = own.Holds && !own.IsFree && std::isfinite(glm::dot(own.HoldPlace, own.HoldPlace)) && std::isfinite(glm::dot(own.HoldNormal, own.HoldNormal));
		if (!holds && leg.Hold && leg.Hold->IsOver())
			leg.Hold.reset();
		bool isOther = holds != leg.Holds;
		leg.Holds = holds;
		if (!holds)
			return isOther;
		if (!leg.Hold)
			leg.Hold = std::make_shared<Grip>();
		Grip& grip = *leg.Hold;
		if (isOther || grip.Given != own.HoldPlace || grip.GivenNormal != own.HoldNormal)
		{
			grip.Given = own.HoldPlace;
			grip.GivenNormal = own.HoldNormal;
			grip.IsNew = isOther = true;
		}
		return isOther;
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
		const auto hold = [](const RaycastHit& hit) { return Hold{ true, true, hit.Point, hit.Normal, hit.Entity }; };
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

	// From the place where a foot stands to its ankle. A leg only has to reach that. It can be far above and behind
	// the sole of a stiff foot, and is the same place for all others.
	glm::vec3 CreatureSystem::World::AnkleAbove(const Creature& creature, const Frame& frame, const Leg& leg) const
	{
		return leg.Sole >= 0 ? frame.Pose.Position - frame.ToWorld(creature.Plan.ToPlan(creature.Plan.Legs[leg.Number].Sole * creature.Scale)) : glm::vec3(0.0f);
	}

	// The first look is nearly always good enough. If not, a few places around it are compared.
	Hold CreatureSystem::World::Look(Creature& creature, const CreatureComponent& settings, const Frame& frame, const Leg& leg, const glm::vec3& spot, const glm::vec3& hip, const glm::vec3& way)
	{
		// How high the ground should be
		const float usual = creature.Riding.IsOn ? creature.Riding.Floor : glm::dot(frame.Pose.Position, frame.Up) + leg.Home.z;
		const glm::vec3 level = spot - frame.Up * glm::dot(spot, frame.Up);
		if (creature.Plan.Kind == Kind::Above || !Physics)
			return { true, true, level + frame.Up * (creature.Plan.Kind == Kind::Above ? glm::dot(frame.Pose.Position, frame.Up) : usual), frame.Up, entt::null };

		const glm::vec3 raise = AnkleAbove(creature, frame, leg);
		// 0 is perfect. From 1 on it can't be used.
		const auto judge = [&](const Hold& hold, const glm::vec3& wanted)
		{
			if (!hold.IsThere)
				return 10.0f;
			const float steep = glm::dot(hold.Normal, frame.Up), height = glm::dot(hold.Point, frame.Up);
			float cost = 0.35f * glm::length(frame.Level(hold.Point - wanted)) / leg.Length;
			const float reach = glm::distance(hold.Point + raise, hip) / leg.Length;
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
		if (cost < 1.0f)
			return best;
		if (creature.Plan.Legs[leg.Number].IsStretched || creature.Riding.IsOn)
		{
			// All of these are too far away for a leg that is built this straight, or for a body that is this high up. It takes the
			// closest place that it can reach.
			const glm::vec3 below = hip - raise, out = frame.Level(spot - below);
			const float drop = glm::dot(below, frame.Up) - (best.IsThere ? glm::dot(best.Point, frame.Up) : usual);
			const float most = std::sqrt(std::max(0.95f * 0.95f * leg.Length * leg.Length - drop * drop, 0.0f)), away = glm::length(out);
			const glm::vec3 there = away > most ? out * (most / away) : out;
			for (const float share : { 1.0f, 0.6f, 0.25f })
			{
				const Hold hold = LookOnce(creature, settings, frame, leg, below + there * share, hip);
				if (judge(hold, spot) < 1.0f)
					return hold;
				if (!creature.Riding.IsOn)
					break;
			}
		}
		best.IsThere = false;
		return best;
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

	// The limb has something else to do.
	static void LetGo(Leg& leg)
	{
		leg.State = Foot::Free;
		leg.ComesBack = leg.Drops = leg.Holds = false;
		leg.Away = std::make_shared<Errand>();
		leg.Hold.reset();
	}

	void CreatureSystem::World::Start(Creature& creature, const CreatureComponent& settings, const Frame& frame)
	{
		creature.HasStarted = true;
		creature.IsPosed = false;
		creature.Riding.IsOn = false;
		creature.Riding.IsNew = true;
		creature.Shifting = Shift();
		creature.Expected = creature.Speed;
		for (Leg& leg : creature.Legs)
		{
			leg.TakeNewHome();
			leg.ComesBack = leg.Drops = false;
			if (leg.IsFree)
			{
				LetGo(leg);
				continue;
			}
			leg.Away.reset();
			const glm::vec3 home = frame.ToWorld(leg.Home), hip = frame.ToWorld(leg.Hip);
			bool holds = false; // It begins right there, and not with a step to it.
			if (leg.Hold)
			{
				leg.Hold->Now = Grip::Phase::None;
				leg.Hold->IsOnWay = false;
				if (leg.Holds)
				{
					FollowHold(creature, settings, frame, leg);
					holds = GetHoldStretch(creature, frame, leg, hip) < 0.97f;
				}
			}
			const Hold hold = holds ? Hold{ true, true, leg.Hold->Place, leg.Hold->Normal, leg.Hold->Ground } : Look(creature, settings, frame, leg, home, hip, frame.A);
			if (holds)
			{
				leg.Hold->Now = Grip::Phase::Holds;
				leg.Hold->Raised = glm::vec3(0.0f);
				leg.Hold->Folds.fill(1.0f);
				leg.To = hold.Point;
				leg.ToNormal = hold.Normal;
			}
			leg.State = hold.IsThere ? Foot::Planted : Foot::Dangling;
			leg.At.fill(hold.IsThere ? hold.Point : home);
			leg.Normal = hold.Normal;
			leg.Ground = hold.Ground;
			leg.Floor = glm::dot(hold.IsSeen ? hold.Point : home, frame.Up);
			if (holds)
			{
				leg.Hold->Floor = glm::dot(home, frame.Up);
				MeasureHold(frame, leg);
			}
			leg.LastCycle = static_cast<int>(std::floor(creature.Clock + creature.Plan.Legs[leg.Number].Rhythm));
			leg.GroundMoves = false;
			if (leg.Sole >= 0)
			{
				Sole& sole = creature.Soles[leg.Sole];
				leg.To = leg.At[0];
				leg.ToNormal = hold.Normal;
				leg.HasPlace = hold.IsThere;
				FitSole(creature, settings, frame, leg, 0.0f);
				if (holds)
					leg.Hold->Raised = leg.To - hold.Point;
				leg.At.fill(leg.To);
				sole.Turn.fill(sole.To);
				sole.Bend.fill(sole.Fit);
				sole.Spread.fill(0.0f);
				sole.OnGround = sole.To;
			}
			if (hold.Ground != entt::null)
			{
				const BodyPose ground = PoseOf(hold.Ground);
				leg.OnGround = glm::conjugate(ground.Rotation) * (leg.At[0] - ground.Position);
				if (leg.Sole >= 0)
					creature.Soles[leg.Sole].OnGround = glm::conjugate(ground.Rotation) * creature.Soles[leg.Sole].To;
			}
		}
	}

	// ------------------------------------------------------------------
	// Feet that lie flat

	// How a foot lies on a surface that faces this way, compared to how it was built. It looks where the body does, or where that
	// will look then.
	glm::quat CreatureSystem::World::LieOn(const Creature& creature, const Frame& frame, const Leg& leg, const glm::vec3& normal, float turned) const
	{
		glm::quat heading = glm::quat_cast(glm::mat3(frame.A, frame.Up, frame.B));
		if (leg.Back >= 0 && creature.Plan.Kind == Kind::Solid)
		{
			const glm::vec3 back = creature.Back[leg.Back].Shift[2];
			if (std::abs(back.x) + std::abs(back.z) > 0.3f)
				turned += std::atan2(back.x, back.z);
		}
		if (creature.Plan.Kind == Kind::Solid)
			heading = glm::angleAxis(turned, frame.Up) * heading;
		return glm::normalize(TurnBetween(frame.Up, normal) * heading);
	}

	// How the foot will lie on the ground that it is about to step on, and how far each toe has to bend to
	// reach the ground there. The body will have turned a little until then.
	void CreatureSystem::World::FitSole(Creature& creature, const CreatureComponent& settings, const Frame& frame, Leg& leg, float turned) const
	{
		Sole& sole = creature.Soles[leg.Sole];
		sole.To = LieOn(creature, frame, leg, leg.ToNormal, turned);
		sole.Fit.fill(0.0f);
		if (!Physics || creature.Plan.Kind != Kind::Solid || !leg.HasPlace)
			return;

		const float size = (creature.Scale.x + creature.Scale.y + creature.Scale.z) / 3.0f;
		const glm::vec3 up = leg.ToNormal;
		std::array<float, Fingers::Most> drops{};
		float highest = 0.0f;
		for (uint32_t i = 0; i < sole.Toes.GetCount(); ++i)
		{
			// Where the ground would be below this toe, if it was as flat as where the creature was built
			const glm::vec3 tip = sole.Tips[i] * creature.Scale;
			const glm::vec3 below = leg.To + sole.To * glm::vec3(tip.x, 0.0f, tip.z);
			const float length = sole.Toes.GetLength(i) * sole.ToeSize * size;
			const RaycastHit hit = Cast(creature, settings, below + up * 0.8f * length, below - up * 0.8f * length);
			drops[i] = hit ? glm::dot(below - hit.Point, up) : 0.8f * length;
			highest = std::max(highest, -drops[i] - 0.4f * length);
		}
		leg.To += up * highest; // Toes can't bend up any further, so the whole foot stands on what is below them.
		for (uint32_t i = 0; i < sole.Toes.GetCount(); ++i)
		{
			const float drop = drops[i] + highest, length = sole.Toes.GetLength(i) * sole.ToeSize * size;
			sole.Fit[i] = std::abs(drop) < 0.03f * length ? 0.0f : sole.Toes.Reach(i, sole.Depth[i] + drop / (sole.ToeSize * size));
		}
	}

	// A foot in the air: the heel comes up first, then the toes. It reaches for the ground with its front, and the
	// toes spread out before they touch it.
	void CreatureSystem::World::SwingSole(Creature& creature, Leg& leg, float lift) const
	{
		Sole& sole = creature.Soles[leg.Sole];
		const float t = leg.Progress, size = (creature.Scale.x + creature.Scale.y + creature.Scale.z) / 3.0f;
		const float room = 0.7f * lift / std::max(sole.Front * size, 0.03f * leg.Length); // Or its front would dip into the ground.
		const float droop = glm::clamp(glm::mix(0.5f, -0.22f, glm::smoothstep(0.3f, 0.8f, t)), -room, room);
		const float turned = Smooth(glm::clamp((t - 0.1f) / 0.8f, 0.0f, 1.0f)), change = leg.GetChange();
		glm::quat turn = glm::slerp(sole.From, sole.To, turned);
		if (change < 1.0f)
			turn = glm::slerp(glm::slerp(sole.From, sole.OldTo, turned), turn, change);
		sole.Turn[0] = glm::normalize(turn * glm::angleAxis(droop, glm::vec3(sole.Ahead.z, 0.0f, -sole.Ahead.x)));
		const float free = std::sin(Pi * t), push = std::max(droop, 0.0f) * (1.0f - glm::smoothstep(0.1f, 0.45f, t));
		const float relaxed = glm::mix(0.2f, -0.2f, glm::smoothstep(0.45f, 0.85f, t)) * free;
		for (uint32_t i = 0; i < sole.Toes.GetCount(); ++i)
			sole.Bend[0][i] = glm::mix(sole.FitBefore[i], change < 1.0f ? glm::mix(sole.OldFit[i], sole.Fit[i], change) : sole.Fit[i], Smooth(t)) + relaxed - push * 0.4f;
		sole.Spread[0] = 0.35f * free * glm::smoothstep(0.3f, 0.7f, t);
	}

	// ------------------------------------------------------------------
	// Feet that hold on to a place that the game has picked

	// Where that place is now. The thing may move, and the game may think of another place. Small changes are followed, so that the
	// game can move a foot along slowly. Says whether it is somewhere else, so that the foot has to take another step.
	bool CreatureSystem::World::FollowHold(Creature& creature, const CreatureComponent& settings, const Frame& frame, Leg& leg) const
	{
		Grip& grip = *leg.Hold;
		if (grip.Ground != entt::null && !Level.GetRegistry().valid(grip.Ground))
			grip.Ground = entt::null; // It is gone. The foot stays where it was.
		if (grip.Ground != entt::null)
		{
			const BodyPose ground = Physics->GetPose(grip.Ground);
			const glm::vec3 now = ground.Position + ground.Rotation * grip.OnGround;
			if (!grip.IsPartOfWalk()) // It carries the body along, also up and down.
			{
				grip.Floor += glm::dot(now - grip.Place, frame.Up);
				leg.Floor += glm::dot(now - grip.Place, frame.Up);
			}
			grip.Place = now;
			grip.Normal = ground.Rotation * grip.NormalOnGround;
		}
		if (!grip.IsNew || !leg.Holds)
			return false;
		grip.IsNew = false;

		glm::vec3 place = grip.Given, normal = NormalOr(grip.GivenNormal, glm::vec3(0.0f));
		const bool isGiven = normal != glm::vec3(0.0f);
		if (creature.Plan.Kind == Kind::Above)
			place += frame.Up * glm::dot(frame.Pose.Position - place, frame.Up);
		else if (creature.Plan.Kind == Kind::Side)
			place.z = frame.Pose.Position.z;
		entt::entity thing = entt::null;
		if (Physics && creature.Plan.Kind != Kind::Above)
		{
			// Which thing is there, and which way does it face? If the game doesn't know, it looks from its hip and from above.
			const float little = 0.12f * leg.Length;
			const glm::vec3 ways[] = { isGiven ? normal : NormalOr(frame.ToWorld(leg.Hip) - place, frame.Up), frame.Up };
			for (size_t i = 0; i < (isGiven ? 1u : 2u) && thing == entt::null; ++i)
				if (const RaycastHit hit = Cast(creature, settings, place + ways[i] * little, place - ways[i] * little); hit && glm::distance(hit.Point, place) < little)
				{
					thing = hit.Entity;
					normal = isGiven ? normal : hit.Normal;
				}
		}
		if (normal == glm::vec3(0.0f) || creature.Plan.Kind == Kind::Above)
			normal = frame.Up;

		const glm::vec3 shift = place - grip.Place;
		const bool isThere = grip.Now == Grip::Phase::Goes || grip.Now == Grip::Phase::Holds;
		const bool isSame = isThere && glm::length(shift) < 0.02f * leg.Length && glm::dot(normal, grip.Normal) > 0.995f;
		grip.Place = place;
		grip.Normal = normal;
		grip.Ground = thing;
		if (thing != entt::null)
		{
			const BodyPose ground = Physics->GetPose(thing);
			grip.OnGround = glm::conjugate(ground.Rotation) * (place - ground.Position);
			grip.NormalOnGround = glm::conjugate(ground.Rotation) * normal;
		}
		if (!isSame)
			return isThere;
		leg.Ground = thing;
		if (grip.Now == Grip::Phase::Holds)
		{
			leg.At[0] += shift;
			if (thing != entt::null)
			{
				const BodyPose ground = Physics->GetPose(thing);
				leg.OnGround = glm::conjugate(ground.Rotation) * (leg.At[0] - ground.Position);
				if (leg.Sole >= 0)
					creature.Soles[leg.Sole].OnGround = glm::conjugate(ground.Rotation) * creature.Soles[leg.Sole].Turn[0];
			}
		}
		return false;
	}

	// How far a leg is stretched. 1: as far as it goes. A stiff foot has its ankle well above the sole.
	float CreatureSystem::World::GetStretch(const Creature& creature, const Frame& frame, const Leg& leg) const
	{
		const glm::vec3 hip = frame.ToWorld(leg.Hip);
		return (leg.Sole < 0 ? glm::distance(leg.At[0], hip) : glm::distance(leg.At[0] - creature.Soles[leg.Sole].Turn[0] * (creature.Plan.Legs[leg.Number].Sole * creature.Scale), hip)) / leg.Length;
	}

	// The same for the place where it should hold on
	float CreatureSystem::World::GetHoldStretch(const Creature& creature, const Frame& frame, const Leg& leg, const glm::vec3& hip) const
	{
		const glm::vec3 ankle = leg.Sole >= 0 ? LieOn(creature, frame, leg, leg.Hold->Normal, 0.0f) * (creature.Plan.Legs[leg.Number].Sole * creature.Scale) : glm::vec3(0.0f);
		return glm::distance(leg.Hold->Place - ankle, hip) / leg.Length;
	}

	// How much the place where it is going counts as the ground below the body. A foot high up on a house shouldn't lift the body
	// the way a step up does, and one on a wall says nothing about the ground at all. For the body, these stay on the ground
	// where they were before.
	void CreatureSystem::World::MeasureHold(const Frame& frame, Leg& leg)
	{
		Grip& grip = *leg.Hold;
		const float there = glm::dot(leg.To, frame.Up), above = std::abs(there - grip.Floor) / leg.Length;
		grip.Stands = (1.0f - glm::smoothstep(0.08f, 0.2f, above)) * glm::smoothstep(0.5f, 0.8f, glm::dot(leg.ToNormal, frame.Up));
		leg.Floor = glm::mix(grip.Floor, there, grip.Stands);
	}

	// Picks the way of a foot to a wall or a roof, or back. If something is in between, it goes higher.
	void CreatureSystem::World::FindWay(Creature& creature, const CreatureComponent& settings, const Frame& frame, Leg& leg, const glm::vec3& drift) const
	{
		constexpr int Pieces = 10;
		Grip& grip = *leg.Hold;
		grip.IsOnWay = true;
		const float far = glm::clamp(2.0f * glm::distance(leg.From, leg.To) / leg.Length, 0.0f, 1.0f);
		const float lift = 0.6f * std::max(leg.StepHeight > 0.0f ? leg.StepHeight : settings.StepHeight, 0.02f) * leg.Length * (0.4f + 0.6f * far);
		const float size = std::max(Level.GetRegistry().get<LegComponent>(leg.Tip).Thickness * (creature.Scale.x + creature.Scale.y + creature.Scale.z) / 3.0f, 0.01f * leg.Length);
		int best = -1;
		for (int higher = 0; higher < 4 && best < Pieces; ++higher)
		{
			GripWay way;
			way.Off = leg.Normal * (lift * (1.0f + 0.8f * higher));
			way.Onto = leg.ToNormal * (lift * (1.0f + 0.8f * higher));
			way.Drift = drift * leg.SwingTime;
			way.Haste = 1.7f + 0.5f * higher;
			int clear = Pieces;
			if (Physics && creature.Plan.Kind != Kind::Above)
			{
				// A ball as thick as the foot goes along just above it.
				const auto ballAt = [&](float t) { return way.At(leg.From, leg.To, frame.Up, t) + NormalOr(glm::mix(leg.Normal, leg.ToNormal, t), frame.Up) * (1.3f * size); };
				glm::vec3 last = ballAt(0.0f);
				clear = 0;
				for (int i = 1; i <= Pieces; ++i)
				{
					const glm::vec3 next = ballAt(static_cast<float>(i) / Pieces);
					++creature.Looks;
					clear += !Physics->SweepSphere(last, next, size, settings.GroundMask, creature.Entity);
					last = next;
				}
			}
			if (clear > best)
			{
				best = clear;
				grip.Way = way;
			}
		}
	}

	// The place is a little too far away. The foot stays in the air and stretches towards it.
	void CreatureSystem::World::ReachOut(Creature& creature, const Frame& frame, Leg& leg, float time, float seconds) const
	{
		Grip& grip = *leg.Hold;
		const glm::vec3 hip = frame.ToWorld(leg.Hip), sole = creature.Plan.Legs[leg.Number].Sole * creature.Scale;
		const glm::quat flat = leg.Sole >= 0 ? LieOn(creature, frame, leg, grip.Normal, 0.0f) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		const glm::vec3 raise = leg.Sole >= 0 ? -(flat * sole) : glm::vec3(0.0f), way = grip.Place + raise - hip;
		const glm::vec3 goal = hip + way * std::min(0.95f * leg.Length / std::max(glm::length(way), 1e-4f), 1.0f) - raise + grip.Normal * (0.04f * leg.Length);
		grip.Speed += Spring(goal - leg.At[0], grip.Speed - creature.Speed, 4.5f / std::max(time, 0.05f), 1.0f, seconds);
		leg.At[0] += grip.Speed * seconds;
		leg.Normal = NormalOr(glm::mix(leg.Normal, grip.Normal, 0.1f), grip.Normal);
		glm::vec3 now(0.0f); // From the sole to the ankle
		if (leg.Sole >= 0) // It turns towards the place, and its toes spread out.
		{
			Sole& foot = creature.Soles[leg.Sole];
			const float share = 1.0f - std::exp(-3.0f * seconds / std::max(time, 0.05f));
			foot.Turn[0] = glm::normalize(glm::slerp(foot.Turn[0], flat, share));
			for (float& bend : foot.Bend[0])
				bend = glm::mix(bend, -0.1f, share);
			foot.Spread[0] = glm::mix(foot.Spread[0], 0.35f, share);
			now = -(foot.Turn[0] * sole);
		}
		const glm::vec3 leads = leg.At[0] + now - hip; // Its leg doesn't get any longer.
		if (const float length = glm::length(leads); length > 0.998f * leg.Length)
			leg.At[0] = hip + leads * (0.998f * leg.Length / length) - now;
	}

	// ------------------------------------------------------------------

	// May run on any thread, so it only changes the creature itself.
	void CreatureSystem::World::Think(Creature& creature, float seconds)
	{
		creature.Linear = creature.Angular = creature.Push = glm::vec3(0.0f);
		creature.Looks = 0;
		creature.HasLostHold = false;
		if (creature.Entity == entt::null || creature.Legs.empty())
			return;
		const entt::registry& registry = Level.GetRegistry();
		const CreatureComponent& settings = registry.get<CreatureComponent>(creature.Entity);
		// Now and then is enough, and not for all creatures in the same step. But a limb that has to catch a fall can't wait.
		const bool readsAll = creature.NextCheck++ % 16 == 0;
		if (readsAll || creature.HasFree)
		{
			creature.HasFree = false;
			for (size_t i = 0; i < creature.Legs.size(); ++i)
			{
				if (readsAll || registry.get<LegComponent>(creature.Legs[i].Tip).IsFree != creature.Legs[i].IsFree)
					ReadLeg(creature, i);
				creature.HasFree |= creature.Legs[i].IsFree || creature.Legs[i].Away;
			}
		}
		bool hasNewHold = false;
		if (creature.HasHolds) // The game may move such a place in every step.
		{
			creature.HasHolds = false;
			for (Leg& leg : creature.Legs)
			{
				hasNewHold |= ReadHold(leg);
				creature.HasHolds |= leg.Hold != nullptr;
			}
		}
		const bool isOther = creature.IsAsleep && (settings.Height != creature.BuiltHeight || settings.Clearance != creature.BuiltClearance || settings.Spread != creature.BuiltSpread || hasNewHold); // That wakes it up.
		creature.BuiltClearance = settings.Clearance;
		if (settings.Height != creature.BuiltHeight || settings.MaxSpeed != creature.BuiltMaxSpeed || settings.StepTime != creature.BuiltStepTime || settings.Spread != creature.BuiltSpread || std::min(settings.Heft, 1.0f) != creature.BuiltHeft)
		{
			creature.BuiltHeight = settings.Height;
			creature.BuiltMaxSpeed = settings.MaxSpeed;
			creature.BuiltStepTime = settings.StepTime;
			creature.BuiltSpread = settings.Spread;
			creature.BuiltHeft = std::min(settings.Heft, 1.0f);
			creature.Plan.WorkOut(creature.Scale, settings.Height, settings.MaxSpeed, settings.StepTime, false, glm::clamp(settings.Spread, 0.0f, 3.0f), settings.Heft);
			for (uint32_t i = 0; i < creature.Legs.size(); ++i)
			{
				creature.Legs[i].Number = i;
				creature.Legs[i].Length = creature.Plan.Legs[i].Length;
			}
			PlaceHips(creature);
		}
		creature.Folds[2] = creature.Folds[1];
		creature.Folds[1] = creature.Folds[0];
		const float folds = settings.Height != 1.0f || settings.Spread != 1.0f ? 1.0f : 0.0f;
		if (creature.Folds[0] != folds) // Its knees go over to that calmly.
			creature.Folds[0] = creature.HasStarted ? glm::clamp(folds, creature.Folds[0] - seconds / 0.6f, creature.Folds[0] + seconds / 0.6f) : folds;
		if (!creature.HasStarted)
			creature.Folds.fill(folds);
		if (!creature.Back.empty())
		{
			const uint32_t before = creature.BackVersion;
			FollowBack(creature);
			if (creature.BackVersion != before)
				PlaceHips(creature);
		}
		for (Leg& leg : creature.Legs)
		{
			leg.At[2] = leg.At[1];
			leg.At[1] = leg.At[0];
			if (creature.HasFree && leg.Away)
			{
				leg.Away->IsOver[2] = leg.Away->IsOver[1];
				leg.Away->IsOver[1] = leg.Away->IsOver[0];
			}
			if (Grip* grip = creature.GripOf(leg))
			{
				auto& now = grip->Folds;
				now[2] = now[1];
				now[1] = now[0];
				now[0] = glm::clamp(grip->IsPartOfWalk() ? 0.0f : 1.0f, now[0] - seconds / 0.6f, now[0] + seconds / 0.6f);
			}
		}
		for (Sole& sole : creature.Soles)
		{
			sole.Turn[2] = sole.Turn[1];
			sole.Turn[1] = sole.Turn[0];
			sole.Bend[2] = sole.Bend[1];
			sole.Bend[1] = sole.Bend[0];
			sole.Spread[2] = sole.Spread[1];
			sole.Spread[1] = sole.Spread[0];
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

		if (creature.HasFree) // Also in its sleep: how fast its shoulders sink, for when it has to catch itself
		{
			const Frame now = FrameOf(creature, pose);
			for (Leg& leg : creature.Legs)
				if (leg.State == Foot::Free)
				{
					Errand& away = *leg.Away;
					const float height = glm::dot(now.ToWorld(leg.Hip), now.Up);
					if (!std::isnan(away.HipHeight))
						away.Sinks += ((away.HipHeight - height) / seconds - away.Sinks) * 0.3f; // The game moves its back once per picture, and not once per step.
					away.HipHeight = height;
				}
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
		// It can breathe and look around in its sleep, but not lean so far that it has to step.
		const auto standsWell = [&]
		{
			if (creature.Back.empty())
				return true;
			const Frame frame = FrameOf(creature, pose);
			return std::all_of(creature.Legs.begin(), creature.Legs.end(), [&](const Leg& leg)
			{
				if (const Grip* grip = creature.GripOf(leg); grip && grip->Now == Grip::Phase::Holds)
					return GetStretch(creature, frame, leg) < 0.998f;
				return leg.Back < 0 || leg.IsFree || glm::length(frame.Level(leg.At[0] - frame.ToWorld(leg.Home))) < 0.12f * leg.Length;
			});
		};
		if (creature.IsAsleep && !isOther && wantsNothing && creature.HasStarted && !wasPut && !Physics->IsAwake(creature.Entity) && groundIsStill() && standsWell())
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
		float allShares = 0.0f, inTheAir = 0.0f, arriving = 0.0f; // Of the weight. Arriving: on feet that have only just landed
		uint32_t arrived = 0;
		bool onMoving = false, comesBack = false;
		bool settles = false; // Some feet are on their way to where another spread wants them, or back from where they held on.
		creature.Counted = 0;
		for (Leg& leg : creature.Legs)
		{
			if (leg.IsFree && leg.State != Foot::Free)
				LetGo(leg);
			comesBack |= !leg.IsFree && !leg.Counts();
			if (!leg.Counts())
				continue;
			++creature.Counted;
			swinging += leg.State == Foot::Swinging;
			allShares += leg.Share;
			inTheAir += leg.State != Foot::Planted ? leg.Share : 0.0f;
			if (leg.State == Foot::Planted && leg.StoodFor < creature.Plan.GetTransferTime(leg.Number))
			{
				arriving += leg.Share;
				++arrived;
			}
			if (leg.State != Foot::Planted)
				continue;
			if (leg.Ground != entt::null)
			{
				if (!registry.valid(leg.Ground)) // It is gone.
				{
					leg.State = Foot::Dangling;
					if (Grip* grip = creature.GripOf(leg))
						grip->Now = Grip::Phase::None;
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
				if (leg.Sole >= 0)
					creature.Soles[leg.Sole].Turn[0] = glm::normalize(ground.Rotation * creature.Soles[leg.Sole].OnGround);
			}
			++planted;
			if (Grip* grip = creature.GripOf(leg))
			{
				if (grip->Now == Grip::Phase::Holds && !leg.Holds)
					grip->Now = Grip::Phase::Leaves;
				if (grip->Now == Grip::Phase::Holds)
					leg.TakeNewHome(); // It goes there once it lets go.
				settles |= grip->Now == Grip::Phase::Leaves;
			}
			settles |= leg.HasNewHome();
		}
		if (planted > 0)
			base /= static_cast<float>(planted);

		// How fast it goes, and the rhythm that fits
		const glm::vec3 spin = creature.IsDriven ? Physics->GetAngularVelocity(creature.Entity) : glm::vec3(0.0f);
		const float turning = glm::dot(spin, frame.Up);
		glm::vec3 wanted = frame.Level(settings.Move), speed = frame.Level(creature.Speed - base);
		if (creature.Plan.Kind == Kind::Side)
			wanted.z = speed.z = 0.0f;
		// Its feet go by how it glides along, and not by how its weight moves to and fro meanwhile. Otherwise they would come down in
		// other places all the time.
		const glm::vec3 away = creature.Shifting.Away;
		speed -= creature.Shifting.Speed;
		wanted = creature.IsDriven ? AtMost(wanted, creature.Plan.GetTopSpeed()) : speed;
		if (settings.Clearance > 0.0f && creature.IsDriven && creature.Plan.Kind != Kind::Above && !settings.Climbs)
		{
			RideOver(creature, settings, frame, wanted * 0.5f + speed * 0.5f + base, seconds);
			wanted *= creature.Riding.Pace;
		}
		else
			creature.Riding.IsOn = creature.Riding.IsNew = false;
		const float pace = std::max(glm::length(speed), glm::length(wanted)) + std::abs(creature.IsDriven ? settings.Turn : turning) * creature.Plan.GetRadius();
		const bool isGoing = pace > 0.03f * creature.Plan.GetTopSpeed();
		const float stride = creature.Plan.GetStride(pace), stance = creature.Plan.GetStanceTime(pace);
		if (isGoing || settles) // To settle, it walks on the spot, as slowly as it can.
			creature.Clock += seconds / (stance + creature.Plan.GetStepTime());
		creature.SinceLift = settles ? creature.SinceLift + seconds : 1e6f;
		creature.SinceGrab = creature.HasHolds ? creature.SinceGrab + seconds : 1e6f;
		const glm::vec3 way = NormalOr(glm::length(wanted) > 1e-3f ? wanted : speed, creature.Plan.Kind == Kind::Solid ? -frame.B : frame.A);
		// Pushed too fast, the next foot has to land further out to catch it.
		const float fall = std::sqrt(std::max(creature.Plan.GetStandHeight(), 0.1f * creature.Plan.GetLegLength()) / 9.81f);
		const uint32_t count = creature.Counted, mostSwinging = std::max(count / 2, 1u);
		// Legs that carry differently much are weighed, and not counted.
		const auto canLift = [&](const Leg& leg, uint32_t most, float share) { return creature.HasShares ? inTheAir == 0.0f || inTheAir + leg.Share <= share * allShares + 1e-4f : swinging < most; };
		// Some legs take their own time.
		const auto swingOf = [&](const Leg& leg) { return creature.Plan.GetStepTime(leg.Number, pace); };
		const auto stretchOf = [&](const Leg& leg) { return GetStretch(creature, frame, leg); };
		// How fast a foot is that changes its mind in the air
		const auto driftOf = [&](const Leg& leg) { return leg.State == Foot::Planted ? glm::vec3(0.0f) : (leg.At[1] - leg.At[2]) / seconds; };

		// Where a foot has to land, so that it stands still under a moving body and is halfway through its
		// step when the body is right above
		const auto aim = [&](const Leg& leg, float timeLeft)
		{
			const glm::vec3 arm = glm::angleAxis(turning * timeLeft, frame.Up) * (frame.A * leg.NextHome.x + frame.B * leg.NextHome.y);
			glm::vec3 lead(0.0f);
			if (isGoing)
				lead = (speed * 0.5f + wanted * 0.5f + glm::cross(frame.Up * turning, arm)) * creature.Plan.GetStanceTime(leg.Number, pace) * 0.5f;
			lead += (speed - wanted) * fall * 0.6f;
			return pose.Position - away + frame.Up * leg.Home.z + (speed + base) * timeLeft + arm + AtMost(lead, creature.Plan.GetHalfStride());
		};
		if (settings.Heft > 0.0f && creature.IsDriven && creature.Plan.Kind != Kind::Above && planted > 0)
			ShiftWeight(creature, settings, frame, speed, pace, isGoing, aim, seconds);
		else if (creature.Shifting.IsOn)
			creature.Shifting = Shift();
		const auto send = [&](Leg& leg, float time, bool isCalm = false)
		{
			Grip* grip = creature.GripOf(leg);
			const bool comesOff = grip && !grip->IsPartOfWalk(); // Off a wall or a roof, or from its way there
			const bool hangs = leg.State == Foot::Dangling && !leg.ComesBack; // The body falls. There is no time to lose.
			const glm::vec3 drift = comesOff ? driftOf(leg) : glm::vec3(0.0f);
			leg.TakeNewHome();
			leg.IsCalm = isCalm;
			Hold hold = Look(creature, settings, frame, leg, aim(leg, time), frame.ToWorld(leg.Hip) + (speed + base) * time, way);
			if (hold.IsThere && !comesOff && leg.State == Foot::Planted)
				// Up onto a house or down from one takes longer than a usual step. The body will be further on then, so it looks again.
				if (const float high = std::abs(glm::dot(hold.Point - leg.At[0], frame.Up)) / leg.Length; high > 0.12f)
				{
					time *= std::min(1.0f + 3.0f * (high - 0.12f), 1.9f);
					hold = Look(creature, settings, frame, leg, aim(leg, time), frame.ToWorld(leg.Hip) + (speed + base) * time, way);
				}
			leg.HasPlace = hold.IsThere;
			leg.From = leg.At[0];
			leg.To = hold.IsThere ? hold.Point : frame.ToWorld(leg.Home * glm::vec3(1.0f, 1.0f, 0.8f)) + speed * time;
			leg.ToNormal = hold.Normal;
			leg.Ground = hold.Ground;
			if (hold.IsSeen)
				leg.Floor = hold.IsThere ? glm::dot(hold.Point, frame.Up) : std::min(leg.Floor, glm::dot(hold.Point, frame.Up));
			leg.SwingTime = time;
			leg.Progress = 0.0f;
			leg.ChangedAt = -1.0f;
			leg.HasLookedTwice = false;
			leg.State = Foot::Swinging;
			if (!leg.ComesBack)
			{
				inTheAir += leg.Share;
				++swinging;
			}
			if (leg.Sole >= 0)
			{
				Sole& sole = creature.Soles[leg.Sole];
				sole.From = sole.Turn[0];
				sole.FitBefore = sole.Bend[0];
				FitSole(creature, settings, frame, leg, turning * time);
			}
			const float climb = std::abs(glm::dot(leg.To - leg.From, frame.Up));
			leg.Lift = std::max(leg.StepHeight > 0.0f ? leg.StepHeight : settings.StepHeight, 0.02f) * leg.Length * (0.5f + 0.5f * glm::clamp(glm::distance(leg.From, leg.To) / (creature.Plan.GetHalfStride() + 1e-4f), 0.0f, 1.0f));
			if (isCalm) // Not as high as its hip, if it lies nearly on the ground.
				leg.Lift *= glm::clamp(creature.Plan.GetStandHeight() / std::max(creature.Plan.GetBuiltHeight(), 1e-3f), 0.25f, 1.0f);
			leg.Lift = hangs ? 0.2f * leg.Lift : leg.Lift + climb * 0.35f;
			if (grip)
				grip->IsOnWay = false;
			if (comesOff)
			{
				grip->Now = Grip::Phase::None;
				leg.HasLookedTwice = leg.HasPlace;
				leg.Drops = false;
				FindWay(creature, settings, frame, leg, drift);
				return;
			}
			leg.Drops = leg.ComesBack && glm::dot(leg.From - leg.To, frame.Up) > 0.0f;
			if (!leg.Drops)
				return;
			leg.Lift = std::max(leg.Lift - climb * 1.35f, 0.0f);
			const glm::vec3 shoulder = frame.ToWorld(leg.Hip), ankle = AnkleAbove(creature, frame, leg), fallen = leg.To - leg.From;
			const glm::vec3 down = frame.Up * glm::dot(fallen, frame.Up);
			const auto line = [&](float t) { return leg.From + ankle + (fallen - down) * Smooth(t) + down * (t * t); };
			// In front of its body and a little to its own side
			const glm::vec3 usual = creature.Plan.Kind == Kind::Solid ? glm::normalize(frame.A * (leg.Hip.x < 0.0f ? -0.6f : 0.6f) - frame.B) : frame.A;
			leg.Away->Around = GoAround(line, shoulder, 0.5f * leg.Length, usual);
		};
		// A limb that was busy is a leg again. Its foot begins where the limb was drawn last.
		const auto comeBack = [&](Leg& leg)
		{
			TransformComponent tip;
			tip.SetFromMatrix(Level.ComputeWorldTransform(leg.Tip));
			leg.At.fill(tip.Position);
			leg.Normal = frame.Up;
			leg.ComesBack = true;
			leg.Away->Before.Begin(registry, leg.Parts.data(), leg.Count, leg.Tip, leg.Sole >= 0 ? &creature.Soles[leg.Sole].Toes : nullptr);
			leg.Away->IsOver.fill(0.0f);
			for (uint32_t i = 0; i < leg.Count; ++i)
				leg.LimpTurns[i] = registry.get<TransformComponent>(leg.Parts[i]).Rotation;
			if (leg.Sole >= 0)
			{
				Sole& sole = creature.Soles[leg.Sole];
				sole.Turn.fill(glm::normalize(tip.Rotation * glm::conjugate(leg.BuiltTip)));
				sole.Bend.fill({});
				sole.Spread.fill(0.0f);
			}
			// One step, as always. A long way takes a little longer. But if its shoulder sinks quickly or nothing holds the
			// body, it has to catch that.
			const bool isUrgent = planted == 0 || leg.Away->Sinks + glm::dot(base, frame.Up) > 0.12f * std::sqrt(std::max(glm::length(Gravity), 1.0f) * leg.Length);
			const float away = glm::distance(leg.At[0], frame.ToWorld(leg.Home)) / leg.Length, usual = swingOf(leg);
			const bool isGiven = creature.Plan.Legs[leg.Number].WantedStepTime > 0.0f;
			send(leg, isGiven ? usual : usual * (isUrgent ? 0.8f : glm::clamp(std::sqrt(2.0f * away), 1.0f, 1.7f)));
		};
		// A foot that is in the air already starts a new step, and shouldn't be counted twice.
		const auto takeBack = [&](const Leg& leg)
		{
			if (leg.ComesBack)
				return;
			swinging -= leg.State == Foot::Swinging;
			inTheAir -= leg.State == Foot::Swinging || leg.State == Foot::Dangling ? leg.Share : 0.0f;
		};
		// Long ways up a house take longer than a step.
		const auto timeTo = [&](const Leg& leg, const glm::vec3& place) { return swingOf(leg) * glm::clamp(0.9f + 1.4f * glm::distance(leg.At[0], place) / leg.Length, 1.0f, 2.2f); };
		// One step to the place where it should hold on, from wherever the foot is now
		const auto grab = [&](Leg& leg, float time)
		{
			Grip& grip = *leg.Hold;
			const glm::vec3 drift = driftOf(leg);
			leg.TakeNewHome();
			leg.IsCalm = leg.Drops = false;
			leg.HasPlace = leg.HasLookedTwice = true;
			leg.From = leg.At[0];
			leg.To = grip.Place;
			leg.ToNormal = grip.Normal;
			leg.Ground = grip.Ground;
			leg.SwingTime = time;
			leg.Progress = 0.0f;
			leg.ChangedAt = -1.0f;
			leg.State = Foot::Swinging;
			if (!leg.ComesBack)
			{
				inTheAir += leg.Share;
				++swinging;
			}
			if (leg.Sole >= 0)
			{
				Sole& sole = creature.Soles[leg.Sole];
				sole.From = sole.Turn[0];
				sole.FitBefore = sole.Bend[0];
				FitSole(creature, settings, frame, leg, turning * time);
			}
			if (grip.IsPartOfWalk())
				grip.Floor = leg.Floor;
			grip.Now = Grip::Phase::Goes;
			grip.Raised = leg.To - grip.Place;
			MeasureHold(frame, leg);
			FindWay(creature, settings, frame, leg, drift);
		};
		// Looks after a foot that should hold on to a place. Says whether that is all for this step.
		const auto holdOn = [&](Leg& leg)
		{
			using Phase = Grip::Phase;
			Grip& grip = *leg.Hold;
			const bool isElsewhere = FollowHold(creature, settings, frame, leg);
			const float usual = swingOf(leg);
			if (!leg.Holds)
			{
				// Nobody wants that any more. If it is there, it waits for its turn to go back. In the air it does so at once.
				if (grip.Now == Phase::Goes || grip.Now == Phase::Reaches)
				{
					takeBack(leg);
					send(leg, timeTo(leg, frame.ToWorld(leg.NextHome)));
				}
				return false;
			}
			if (grip.Now == Phase::Goes && !isElsewhere)
			{
				leg.To = grip.Place + grip.Raised;
				return false;
			}
			if (grip.Now == Phase::Holds && isElsewhere)
				grip.Now = Phase::Leaves;
			else if (grip.Now == Phase::Holds && stretchOf(leg) < 0.998f)
				return true;

			// How far its leg would have to stretch when it gets there
			const float time = timeTo(leg, grip.Place);
			const float stretch = GetHoldStretch(creature, frame, leg, frame.ToWorld(leg.Hip) + (speed + base) * time);
			const bool isClose = stretch < 0.97f && grip.Now != Phase::Holds, isNear = stretch < (grip.Now == Phase::Reaches ? 1.3f : 1.25f);
			// While it reaches it carries nothing for a while, so the others have to.
			float everyone = 0.0f, others = 0.0f;
			for (const Leg& other : creature.Legs)
			{
				everyone += other.IsFree ? 0.0f : other.Share;
				others += other.State == Foot::Planted && &other != &leg ? other.Share : 0.0f;
			}
			const bool canWait = others >= 0.5f * everyone - 1e-4f;
			bool reaches = false;
			switch (leg.State)
			{
			case Foot::Planted:
				if (grip.Now == Phase::Holds) // The body has moved too far away.
				{
					reaches = planted > 1;
					if (!reaches)
						grip.Now = Phase::Leaves;
				}
				else if ((isClose || (isNear && canWait)) && creature.SinceGrab > 0.25f * usual && (isGoing || swinging < std::max(count * 3 / 8, 1u)) && canLift(leg, mostSwinging, 0.5f))
				{
					creature.SinceGrab = 0.0f;
					reaches = !isClose;
					if (isClose)
						grab(leg, time);
				}
				else
					return isNear && grip.Now == Phase::Leaves; // Its turn comes soon.
				planted -= leg.State != Foot::Planted || reaches;
				break;
			case Foot::Swinging:
				if (isClose && (grip.Now == Phase::Goes || leg.ComesBack || leg.Progress < 0.6f))
				{
					takeBack(leg);
					grab(leg, time);
				}
				else if (grip.Now == Phase::Goes) // The place has moved away.
				{
					takeBack(leg);
					reaches = isNear;
					if (!reaches)
						send(leg, timeTo(leg, frame.ToWorld(leg.NextHome)));
				}
				break;
			case Foot::Dangling:
				reaches = !isClose && isNear && canWait;
				if (isClose || reaches)
					takeBack(leg);
				if (isClose) // It may be falling.
					grab(leg, time * 0.5f);
				break;
			case Foot::Reaching:
				reaches = !isClose && isNear && planted > 0;
				if (isClose)
					grab(leg, time);
				else if (!reaches)
					send(leg, timeTo(leg, frame.ToWorld(leg.NextHome)));
				break;
			default:
				break;
			}
			if (!reaches)
				return false;
			if (leg.State != Foot::Reaching)
			{
				grip.Speed = driftOf(leg);
				if (grip.IsPartOfWalk())
					grip.Floor = leg.Floor;
				grip.Now = Phase::Reaches;
				grip.IsOnWay = false;
				leg.State = Foot::Reaching;
			}
			ReachOut(creature, frame, leg, usual, seconds);
			return true;
		};

		for (Leg& leg : creature.Legs)
		{
			if (leg.IsFree)
				continue;
			if (leg.State == Foot::Free)
				comeBack(leg);
			if (creature.HasFree && leg.Away)
				leg.Away->IsOver[0] = std::min(leg.Away->IsOver[0] + seconds / leg.SwingTime, 1.0f);
			Grip* const grip = creature.GripOf(leg);
			if (grip && holdOn(leg))
				continue;
			leg.StoodFor = leg.State == Foot::Planted ? leg.StoodFor + seconds : 0.0f;
			if (leg.State == Foot::Planted)
			{
				const float beat = creature.Clock + creature.Plan.GetRhythm(leg.Number, pace);
				const int cycle = static_cast<int>(std::floor(beat));
				const float stretch = stretchOf(leg);
				const float astray = glm::length(frame.Level(leg.At[0] - frame.ToWorld(leg.Home) + away));
				if (settles && leg.HasNewHome() && glm::length(frame.Level(leg.At[0] - frame.ToWorld(leg.NextHome) + away)) < 0.03f * leg.Length)
					leg.TakeNewHome(); // It stands there already.
				const bool leaves = grip && grip->Now == Grip::Phase::Leaves; // It doesn't hold on any more.
				const bool isAway = settles && (leg.HasNewHome() || leaves); // Its next step brings it to its new home. There is no hurry.
				// A leg that is only stretched because the body bobs up gains nothing from a step.
				const bool isTooFar = (leg.StoodFor > 0.25f * swingOf(leg) || stretch > 1.0f) && // It doesn't only tap the ground.
				                      ((!isAway && astray > creature.Plan.GetHalfStride() * 1.35f) || (stretch > 0.97f && (astray > 0.15f * leg.Length || creature.Riding.IsOn)));
				bool steps = false;
				if (cycle != leg.LastCycle && (isGoing || isAway))
				{
					// Its turn. But a foot that is still in a good place can stay there. While it stands, they go one after the other.
					const bool isNext = isGoing ? leg.StoodFor > 0.3f * creature.Plan.GetStanceTime(leg.Number, pace) : creature.SinceLift > 0.8f * creature.Plan.GetCycleTime(pace) / count && swinging < std::max(count * 3 / 8, 1u);
					if (Fraction(beat) < 0.5f && isNext && canLift(leg, std::max(mostSwinging, (count + 1) / 2), 0.55f))
						// Somebody heavy doesn't count on a foot before it carries. But a foot that is left behind can't wait for that.
						steps = (arrived == 0 || (creature.HasShares ? inTheAir + arriving + leg.Share <= 0.55f * allShares + 1e-4f : swinging + arrived < std::max(mostSwinging, (count + 1) / 2))) &&
						        (!isGoing || leaves || glm::length(frame.Level(aim(leg, swingOf(leg)) - leg.At[0])) > 0.2f * stride);
					if (steps || Fraction(beat) >= 0.5f)
						leg.LastCycle = cycle;
				}
				if (!steps && isTooFar)
					steps = canLift(leg, mostSwinging, 0.5f) || stretch > 1.15f;
				if (!steps && !isGoing && !isAway && astray > 0.12f * leg.Length) // Stand comfortably again.
					steps = canLift(leg, std::max(count / 4, 1u), 0.3f);
				if (steps)
				{
					const bool isCalm = isAway && !isGoing && !isTooFar;
					send(leg, leaves ? timeTo(leg, frame.ToWorld(leg.NextHome)) : swingOf(leg) * (isTooFar && !isGoing ? 0.8f : isCalm ? 1.3f : 1.0f), isCalm);
					creature.SinceLift = 0.0f;
					--planted;
				}
				else if (stretch > 1.1f) // The body has left the ground.
				{
					leg.State = Foot::Dangling;
					if (grip)
						grip->Now = Grip::Phase::None;
					--planted;
				}
			}
			else if (leg.State == Foot::Dangling)
			{
				// It hangs down, and grabs the first ground that comes within reach.
				leg.TakeNewHome();
				const glm::vec3 hip = frame.ToWorld(leg.Hip), home = frame.ToWorld(leg.Home);
				const Hold hold = Look(creature, settings, frame, leg, home, hip, way);
				if (hold.IsSeen)
					leg.Floor = hold.IsThere ? glm::dot(hold.Point, frame.Up) : std::min(leg.Floor, glm::dot(hold.Point, frame.Up));
				// A body that is as high as its legs allow bobs up and down a little, and the foot shouldn't let go again at once.
				if (hold.IsThere && glm::distance(hold.Point + AnkleAbove(creature, frame, leg), hip) < leg.Length * (creature.Riding.IsOn ? 0.955f : 1.0f))
				{
					if (!leg.ComesBack)
						inTheAir -= leg.Share;
					send(leg, creature.Plan.GetStepTime() * 0.4f);
				}
				else
				{
					leg.At[0] = glm::mix(leg.At[0] + creature.Speed * seconds, hip + (home - hip) * 0.9f, 0.15f);
					if (leg.Sole >= 0) // Its foot hangs loosely.
					{
						Sole& sole = creature.Soles[leg.Sole];
						const glm::quat turn = glm::quat_cast(glm::mat3(frame.A, frame.Up, frame.B)) * glm::angleAxis(0.6f, glm::vec3(sole.Ahead.z, 0.0f, -sole.Ahead.x));
						sole.Turn[0] = glm::normalize(glm::slerp(sole.Turn[0], turn, 0.1f));
						for (float& bend : sole.Bend[0])
							bend = glm::mix(bend, 0.15f, 0.1f);
					}
				}
			}

			if (leg.State != Foot::Swinging)
				continue;
			leg.Progress = std::min(leg.Progress + seconds / leg.SwingTime, 1.0f);
			leg.From += base * seconds;
			leg.OldTo += base * seconds;
			if (!grip || grip->Now != Grip::Phase::Goes)
				leg.To += base * seconds;
			if (leg.Progress >= 0.5f && !leg.HasLookedTwice && grip && grip->IsOnWay)
			{
				// It has come off a wall without knowing where to go. From here it may see more.
				const float time = std::max((1.0f - leg.Progress) * leg.SwingTime, 0.5f * swingOf(leg));
				grip->Now = Grip::Phase::Leaves;
				takeBack(leg);
				send(leg, time);
				leg.HasLookedTwice = true;
			}
			else if (leg.Progress >= 0.5f && !leg.HasLookedTwice)
			{
				// Halfway there. The body may have been pushed since, so look again.
				leg.HasLookedTwice = true;
				const float timeLeft = (1.0f - leg.Progress) * leg.SwingTime;
				const glm::vec3 spot = aim(leg, timeLeft);
				if (!leg.HasPlace || leg.HasNewHome() || glm::length(frame.Level(spot - leg.To)) > 0.08f * leg.Length)
				{
					const glm::vec3 hip = frame.ToWorld(leg.Hip) + (speed + base) * timeLeft;
					const Hold hold = Look(creature, settings, frame, leg, spot, hip, way);
					// It doesn't get up onto a house in half a step. If it still reaches the old place, that is for the next one.
					const bool isTooHigh = leg.HasPlace && !leg.HasNewHome() && glm::dot(hold.Point - leg.To, frame.Up) > 0.1f * leg.Length &&
					                       glm::distance(leg.To + AnkleAbove(creature, frame, leg), hip) < 0.95f * leg.Length;
					if (hold.IsThere && !isTooHigh)
					{
						// It carries on from where it is, and bends its way to the new place little by little.
						leg.OldTo = leg.To;
						leg.ChangedAt = leg.Progress;
						leg.TakeNewHome();
						leg.To = hold.Point;
						leg.ToNormal = hold.Normal;
						leg.Ground = hold.Ground;
						leg.Floor = glm::dot(hold.Point, frame.Up);
						leg.HasPlace = true;
						if (leg.Sole >= 0)
						{
							Sole& sole = creature.Soles[leg.Sole];
							sole.OldTo = sole.To;
							sole.OldFit = sole.Fit;
							FitSole(creature, settings, frame, leg, turning * timeLeft);
						}
					}
				}
			}

			// Up quickly, then forward, then down: that clears edges better than a simple arc. What drops gets faster and faster.
			const float t = leg.Progress;
			const auto wayTo = [&](const glm::vec3& place)
			{
				const float from = glm::dot(leg.From, frame.Up), to = glm::dot(place, frame.Up);
				const float rise = leg.Drops ? t * t : to > from ? Smooth(std::min(t * 1.7f, 1.0f)) : Smooth(glm::clamp((t - 0.35f) / 0.65f, 0.0f, 1.0f));
				return frame.Level(glm::mix(leg.From, place, Smooth(t))) + frame.Up * glm::mix(from, to, rise);
			};
			// In the first fifth it speeds up, or it would leave the ground with a jerk.
			const float early = t < 0.2f ? t * t * (15.18f - 41.4f * t) : std::pow(t, 0.8f);
			const float arch = leg.IsCalm ? 16.0f * t * t * (1.0f - t) * (1.0f - t) : std::sin(Pi * early);
			leg.At[0] = wayTo(leg.To);
			if (const float change = leg.GetChange(); change < 1.0f)
				leg.At[0] = glm::mix(wayTo(leg.OldTo), leg.At[0], change);
			leg.At[0] += frame.Up * (leg.Lift * arch);
			if (leg.Drops)
				leg.At[0] += leg.Away->Around * Bulge(t);
			const bool isOnWay = grip && grip->IsOnWay; // To a wall or a roof, or back from there
			if (isOnWay)
				leg.At[0] = grip->Way.At(leg.From, leg.To, frame.Up, t);
			leg.Normal = NormalOr(glm::mix(leg.Normal, leg.ToNormal, 0.2f), frame.Up);
			if (leg.Sole >= 0)
				SwingSole(creature, leg, isOnWay ? grip->Way.GetLift(t) : leg.Lift * arch);
			if (leg.Progress < 1.0f)
				continue;
			if (!leg.ComesBack)
			{
				--swinging;
				inTheAir -= leg.HasPlace ? leg.Share : 0.0f;
			}
			leg.State = leg.HasPlace ? Foot::Planted : Foot::Dangling;
			if (grip)
			{
				grip->IsOnWay = false;
				if (grip->Now == Grip::Phase::Goes)
					grip->Now = Grip::Phase::Holds;
			}
			if (!leg.HasPlace)
				continue;
			if (leg.ComesBack) // From now on it carries, and waits for its turn like the others.
			{
				leg.ComesBack = leg.Drops = false;
				leg.LastCycle = static_cast<int>(std::floor(creature.Clock + creature.Plan.GetRhythm(leg.Number, pace)));
				++creature.Counted;
			}
			leg.At[0] = leg.To;
			leg.Normal = leg.ToNormal;
			if (leg.Ground != entt::null && registry.valid(leg.Ground))
			{
				const BodyPose ground = Physics->GetPose(leg.Ground);
				leg.OnGround = glm::conjugate(ground.Rotation) * (leg.To - ground.Position);
				if (leg.Sole >= 0)
					creature.Soles[leg.Sole].OnGround = glm::conjugate(ground.Rotation) * creature.Soles[leg.Sole].To;
			}
			if (settings.OnStep)
				creature.Steps.push_back({ leg.Tip, leg.Ground, leg.To, leg.Normal });
		}
		creature.IsPosed = false;
		creature.HasLostHold = creature.IsHeld && planted == 0;
		creature.IsHeld = planted > 0;
		creature.Recovered = std::min(creature.Recovered + seconds / (0.45f * creature.Plan.GetSlowness()), 1.0f);
		creature.StandsFor = creature.Recovered >= 1.0f && planted * 2 >= creature.Counted ? creature.StandsFor + seconds : 0.0f;

		if (creature.IsDriven)
		{
			MoveBody(creature, settings, frame, wanted, base, seconds);
			creature.IsAsleep = wantsNothing && !isOther && !onMoving && !comesBack && !settles && planted == count && !Physics->IsAwake(creature.Entity);
			if (creature.IsAsleep)
			{
				creature.Linear = creature.Angular = glm::vec3(0.0f);
				creature.Shifting = Shift();
			}
		}
	}

	// How high the body goes when something hangs down below it. It feels the ground below its belly, now and where that
	// will be in the next seconds, and rises at a speed that suits its size. Which feet are down doesn't matter for this.
	void CreatureSystem::World::RideOver(Creature& creature, const CreatureComponent& settings, const Frame& frame, const glm::vec3& course, float seconds)
	{
		constexpr float Nothing = -1e9f;
		Ride& ride = creature.Riding;
		if (creature.Counted == 0) // All of its legs have something else to do.
		{
			ride.IsOn = false;
			return;
		}
		const float size = (std::abs(creature.Scale.x) + std::abs(creature.Scale.y) + std::abs(creature.Scale.z)) / 3.0f;
		const float hangs = settings.Clearance * size, room = 1.1f * hangs, belly = 0.45f * room; // A little more than it needs
		const float height = glm::dot(frame.Pose.Position, frame.Up), stand = creature.Plan.GetStandHeight(), built = std::max(creature.Plan.GetBuiltHeight(), 1e-3f);
		// The larger, the slower. But whoever runs has to get up quickly too.
		const float pull = std::max(glm::length(Gravity), 1.0f), pace = glm::length(frame.Level(course));
		const float fastest = std::max(0.042f * std::sqrt(pull * built), 0.3f * pace), eager = 2.2f * std::sqrt(pull / built), late = 2.0f / eager;
		const bool begins = !ride.IsOn, isNew = ride.IsNew;
		if (begins)
		{
			ride = Ride();
			ride.IsOn = true;
			ride.Height = height;
			ride.Speed = glm::clamp(glm::dot(creature.Speed, frame.Up), -fastest, fastest);
			ride.Upright = frame.Pose.Rotation * glm::vec3(0.0f, 1.0f, 0.0f);
		}
		if (std::none_of(creature.Legs.begin(), creature.Legs.end(), [](const Leg& leg) { return leg.State == Foot::Planted; }))
		{
			// It falls. When it lands, it goes on from there.
			ride.Height = height;
			ride.Speed = glm::clamp(glm::dot(creature.Speed, frame.Up), -fastest, fastest);
		}

		// Where it stands. Legs fold easily, but they can't get longer, so the lower feet count more.
		float floor = 0.0f, total = 0.0f;
		for (const Leg& leg : creature.Legs)
			floor += leg.Counts() ? leg.Floor / creature.Counted : 0.0f;
		for (int round = 0; round < 8; ++round)
		{
			float sum = total = 0.0f;
			for (const Leg& leg : creature.Legs)
			{
				if (!leg.Counts())
					continue;
				const float weight = leg.Floor > floor ? 0.2f : 0.8f;
				sum += leg.Floor * weight;
				total += weight;
			}
			const float next = sum / total;
			if (std::abs(next - floor) < 1e-4f * built)
				break;
			floor = next;
		}
		ride.Floor = floor;
		if (begins) // A new one takes up its height at once. One that got a belly only now does so calmly.
			ride.Stand = isNew ? height - floor : stand;

		// How high it can get: legs that carry more than half of it still have to reach the ground, stretched this much.
		const auto highest = [&](float stretch)
		{
			std::array<std::pair<float, float>, 64> reaches;
			size_t count = 0;
			float all = 0.0f, carried = 0.0f;
			for (const Leg& leg : creature.Legs)
			{
				if (count == reaches.size())
					break;
				if (!leg.Counts())
					continue;
				const glm::vec3 ankle = leg.Home - creature.Plan.ToPlan(creature.Plan.Legs[leg.Number].Sole * creature.Scale);
				const float away = glm::distance(glm::vec2(ankle), glm::vec2(leg.Hip)), longest = stretch * leg.Length;
				reaches[count++] = { leg.Floor + (ankle.z - leg.Home.z) + std::sqrt(std::max(longest * longest - away * away, 0.0f)) - leg.Hip.z, leg.Share };
				all += leg.Share;
			}
			std::sort(reaches.begin(), reaches.begin() + count, [](const auto& a, const auto& b) { return a.first > b.first; });
			for (size_t i = 0; i < count; ++i)
			{
				carried += reaches[i].second;
				if (carried > 0.6f * all)
					return std::min(floor + 1.2f * built, reaches[i].first);
			}
			return floor + 1.2f * built;
		};
		const float easily = highest(0.93f), most = std::max(highest(0.97f), easily);

		// In each step it lowers a ball of about the size of its belly, for another moment every time. A ball also finds wires
		// and posts, and feels a ridge coming little by little. Whoever runs looks less far, or there would be gaps in between.
		const float ahead = std::min(std::sqrt(built / pull), 1.7f * belly / std::max(pace * 1.5f, 1e-3f));
		const float above = 0.6f * built + belly, below = height - floor + 0.5f * built;
		for (size_t i = 0; i < (begins ? Ride::Moments.size() : 1u); ++i)
		{
			const size_t slot = ride.Turn++ % Ride::Moments.size();
			const glm::vec3 middle = frame.Pose.Position + frame.Level(course) * (Ride::Moments[slot] * ahead);
			++creature.Looks;
			const RaycastHit hit = Physics->SweepSphere(middle + frame.Up * above, middle - frame.Up * below, belly, settings.GroundMask, creature.Entity);
			ride.Tops[slot] = hit ? height + above - hit.Distance - belly : Nothing;
		}

		// It has to be up there when its belly is, and starts early enough to do that without haste.
		float need = Nothing, lacks = 0.0f;
		for (size_t i = 0; i < Ride::Moments.size(); ++i)
		{
			// Its legs only stretch for the belly itself, and not for the little more.
			const float there = std::max(std::min(ride.Tops[i] + room, easily), std::min(ride.Tops[i] + 1.04f * hangs, most));
			const float left = fastest * std::max(Ride::Moments[i] * ahead - late, 0.0f);
			if (ride.Tops[i] + 0.5f * room > most && i > 0) // It will never get over that.
				continue;
			need = std::max(need, there - 0.85f * left);
			lacks = std::max(lacks, there - left - ride.Height);
		}
		// What the game asks for with Height happens at once, as always. But it doesn't press the belly down onto something, and a
		// body that is higher up than that anyway comes down in its own time.
		const float base = floor + stand, asked = stand - ride.Stand;
		const float follows = glm::clamp(1.5f - (ride.Height - floor - ride.Stand) / (0.06f * built), 0.0f, 1.0f);
		ride.Stand = stand;
		ride.Height = asked < 0.0f ? std::max(ride.Height + asked * follows, std::min(ride.Height, need)) : std::min(ride.Height + asked, std::max(ride.Height, base));
		const float way = std::max(base, need) - ride.Height, farthest = 2.0f * fastest / eager;
		ride.Speed += Spring(glm::clamp(way, -0.8f * farthest, farthest), ride.Speed, eager, 1.0f, seconds);
		ride.Height += ride.Speed * seconds;
		ride.Height = glm::clamp(ride.Height, height - 0.35f * built, height + 0.35f * built); // Something may hold the body back.
		const float share = glm::clamp(1.0f - (lacks - 0.03f * room) / (0.12f * room), 0.1f, 1.0f);
		ride.Pace += (share - ride.Pace) * (1.0f - std::exp(-seconds * eager * 1.5f));
		ride.Climbs = std::min(std::abs(ride.Speed) / fastest, 1.0f);
	}

	// Looks ahead when each foot lifts and lands, and moves the weight to where it will be needed.
	template <typename Aim>
	void CreatureSystem::World::ShiftWeight(Creature& creature, const CreatureComponent& settings, const Frame& frame, const glm::vec3& glides, float pace, bool isGoing, const Aim& aim, float seconds) const
	{
		Shift& shift = creature.Shifting;
		std::array<WeightShift::Foot, WeightShift::Most> feet;
		std::array<Leg*, WeightShift::Most> whose{};
		size_t count = 0;
		const float cycle = creature.Plan.GetCycleTime(pace);
		const auto seen = [&](const glm::vec3& place) { return glm::vec2(frame.ToPlan(place - frame.Pose.Position + shift.Away)); };
		for (Leg& leg : creature.Legs)
		{
			leg.Load = 0.0f;
			if (count == feet.size() || !leg.Counts() || leg.State == Foot::Dangling || (leg.State == Foot::Swinging && !leg.HasPlace))
				continue;
			WeightShift::Foot foot;
			foot.Share = leg.Share;
			foot.Air = creature.Plan.GetStepTime(leg.Number, pace);
			if (leg.State == Foot::Planted)
			{
				foot.Place = seen(leg.At[0]);
				foot.Stood = leg.StoodFor;
				const Grip* grip = creature.GripOf(leg);
				if (isGoing && (!grip || grip->IsPartOfWalk()))
				{
					const float beat = creature.Clock + creature.Plan.GetRhythm(leg.Number, pace), part = Fraction(beat);
					const bool isDue = static_cast<int>(std::floor(beat)) != leg.LastCycle && part < 0.5f; // It only waits for its turn.
					foot.Lifts = isDue ? 0.0f : (1.0f - part) * cycle;
				}
			}
			else
			{
				foot.Place = seen(leg.To);
				foot.Stood = 0.0f;
				foot.Lands = std::max((1.0f - leg.Progress) * leg.SwingTime, 1e-3f);
				if (isGoing)
					foot.Lifts = foot.Lands + creature.Plan.GetStanceTime(leg.Number, pace);
			}
			whose[count] = &leg;
			feet[count++] = foot;
		}
		// A foot whose turn it is still waits if too many are in the air, just as in a real step. The first one goes first.
		std::array<uint32_t, WeightShift::Most> order{};
		float shares = 0.0f;
		for (uint32_t i = 0; i < count; ++i)
		{
			order[i] = i;
			shares += feet[i].Share;
		}
		std::sort(order.begin(), order.begin() + count, [&](uint32_t a, uint32_t b) { return feet[a].Lifts != feet[b].Lifts ? feet[a].Lifts < feet[b].Lifts : a < b; });
		const float most = creature.HasShares ? 0.55f * shares + 1e-4f : static_cast<float>(std::max((count + 1) / 2, size_t(1)));
		for (uint32_t i = 0; i < count; ++i)
		{
			WeightShift::Foot& foot = feet[order[i]];
			if (foot.Lifts >= WeightShift::Never)
				break;
			for (uint32_t tries = 0; tries < count; ++tries)
			{
				float inTheAir = 0.0f, next = WeightShift::Never;
				const auto counts = [&](float share, float lands) { inTheAir += share, next = std::min(next, lands); };
				for (uint32_t j = 0; j < count; ++j)
				{
					const WeightShift::Foot& other = feet[order[j]];
					const float waits = creature.Plan.GetTransferTime(whose[order[j]]->Number), carries = (other.Lands > 0.0f ? other.Lands : -other.Stood) + waits;
					if (j != i && carries > foot.Lifts)
						counts(other.Share, carries);
					else if (j < i && other.Lifts <= foot.Lifts && other.Lifts + other.Air + waits > foot.Lifts)
						counts(other.Share, other.Lifts + other.Air + waits);
				}
				if (inTheAir == 0.0f || inTheAir + foot.Share <= most)
					break;
				foot.Lifts = next;
			}
			const float lands = foot.Lifts + foot.Air;
			foot.Next = seen(aim(*whose[order[i]], lands) - glides * lands);
		}

		WeightShift::Walk walk;
		walk.Velocity = glm::vec2(frame.ToPlan(glides));
		walk.Cycle = cycle;
		walk.IsGoing = isGoing;
		walk.Height = creature.Plan.GetStandHeight();
		walk.Gravity = std::max(glm::length(Gravity), 0.1f);
		walk.Size = creature.Plan.GetLegLength();
		walk.Amount = glm::clamp(settings.Heft, 0.0f, 5.0f) * std::max(-glm::dot(frame.Up, Gravity) / walk.Gravity, 0.0f); // Nothing of that on a wall
		const WeightShift::Result result = WeightShift::WorkOut(feet.data(), count, walk);
		for (size_t i = 0; i < count; ++i)
			whose[i]->Load = feet[i].Load;

		// Feet sometimes come down later than expected, or somewhere else. The body shouldn't get a jerk from that.
		const float calmly = 1.0f - std::exp(-seconds * result.PerSecond / 0.12f);
		shift.IsOn = true;
		shift.Goal += (frame.A * result.Goal.x + frame.B * result.Goal.y - shift.Goal) * calmly;
		shift.Carried += (result.Carried - shift.Carried) * calmly;
		shift.Lacking += (frame.A * result.Lacking.x + frame.B * result.Lacking.y - shift.Lacking) * calmly;
		const glm::vec3 speed = (shift.Goal - shift.Away) * result.PerSecond;
		shift.Gains = (speed - shift.Speed) / seconds;
		shift.Speed = speed;
		shift.Away += speed * seconds;
	}

	// The plane through all feet as they belong below the body: how high it is at the middle of the body, and how much it
	// rises to the right and to the back
	static glm::vec3 PlaneOfHomes(const Creature& creature)
	{
		float weight = 0.0f;
		glm::vec3 middle(0.0f);
		for (const Leg& leg : creature.Legs)
		{
			weight += leg.Share;
			middle += leg.Home * leg.Share;
		}
		middle /= weight;
		// A little stiffer than it would have to be, like the plane that it is compared with
		float aa = 0.02f * creature.Plan.GetLegLength() * creature.Plan.GetLegLength() * weight, bb = aa, ab = 0.0f, ay = 0.0f, by = 0.0f;
		for (const Leg& leg : creature.Legs)
		{
			const glm::vec3 off = leg.Home - middle;
			aa += off.x * off.x * leg.Share;
			bb += off.y * off.y * leg.Share;
			ab += off.x * off.y * leg.Share;
			ay += off.x * off.z * leg.Share;
			by += off.y * off.z * leg.Share;
		}
		const float determinant = aa * bb - ab * ab;
		const float slopeA = (ay * bb - by * ab) / determinant, slopeB = (by * aa - ay * ab) / determinant;
		return { middle.z - slopeA * middle.x - slopeB * middle.y, slopeA, slopeB };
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
		float planted = 0.0f, all = 0.0f, holding = 0.0f; // By how much each leg carries
		glm::vec3 lean(0.0f), normals(0.0f);
		// If some of its limbs are busy, it stays as high and as level as if it stood on all of them.
		const bool isShort = creature.Counted < creature.Legs.size();
		// How high the ground below a foot is, compared to the middle of the body
		const float height = glm::dot(frame.Pose.Position, frame.Up);
		const auto holdsOn = [&](const Leg& leg) { const Grip* grip = creature.GripOf(leg); return grip && !grip->IsPartOfWalk(); }; // Or is about to
		const auto groundOf = [&](const Leg& leg) { return holdsOn(leg) ? leg.Floor - height : glm::dot((leg.State == Foot::Planted ? leg.At[0] : leg.To) - frame.Pose.Position, frame.Up); };
		const glm::vec3 rest = isShort ? PlaneOfHomes(creature) : glm::vec3(0.0f);
		for (const Leg& leg : creature.Legs)
		{
			if (!leg.Counts())
				continue;
			all += leg.Share;
			if (leg.State == Foot::Dangling || (leg.State == Foot::Swinging && !leg.HasPlace))
				continue;
			const bool isPlanted = leg.State == Foot::Planted;
			planted += isPlanted ? leg.Share : 0.0f;
			if (const Grip* grip = creature.GripOf(leg); grip && grip->Now == Grip::Phase::Holds)
				holding += leg.Share;
			const float off = groundOf(leg) - (isShort ? 0.0f : leg.Home.z);
			weight += leg.Share;
			sum += off * leg.Share;
			sumA += leg.Home.x * leg.Share;
			sumB += leg.Home.y * leg.Share;
			normals += leg.Normal * leg.Share;
			if (!isPlanted)
			{
				// It gives way a little on the side of a foot that is in the air.
				const float high = std::sin(Pi * leg.Progress) * leg.Share;
				lifted += high;
				lean += (frame.A * leg.Home.x + frame.B * leg.Home.y) * (high * 0.035f / std::max(creature.Plan.GetRadius(), 0.05f));
			}
		}
		if (planted == 0.0f || weight == 0.0f)
			return;
		if (creature.HasShares) // A leg that carries nearly everything would make it roll like a ship.
			lean = AtMost(lean * (creature.Counted / all), 0.05f);
		const Shift& shift = creature.Shifting;
		if (shift.IsOn) // The fewer feet carry it on one side, the more it sinks there.
			lean = AtMost(lean + shift.Lacking * (0.10f * std::min(settings.Heft, 5.0f) / std::max(creature.Plan.GetRadius(), 0.05f)), 0.05f + 0.04f * std::min(settings.Heft, 5.0f));
		const float meanA = sumA / weight, meanB = sumB / weight, mean = sum / weight;
		float aa = 0.02f * creature.Plan.GetLegLength() * creature.Plan.GetLegLength() * weight, bb = aa, ab = 0.0f, ay = 0.0f, by = 0.0f, rough = 0.0f;
		for (const Leg& leg : creature.Legs)
		{
			if (!leg.Counts() || leg.State == Foot::Dangling || (leg.State == Foot::Swinging && !leg.HasPlace))
				continue;
			const float a = leg.Home.x - meanA, b = leg.Home.y - meanB;
			const float y = groundOf(leg) - (isShort ? 0.0f : leg.Home.z) - mean;
			aa += a * a * leg.Share;
			bb += b * b * leg.Share;
			ab += a * b * leg.Share;
			ay += a * y * leg.Share;
			by += b * y * leg.Share;
			rough = std::max(rough, std::abs(y));
		}
		const float determinant = aa * bb - ab * ab;
		const float groundA = (ay * bb - by * ab) / determinant, groundB = (by * aa - ay * ab) / determinant;
		const float slopeA = groundA - rest.y, slopeB = groundB - rest.z;
		const glm::vec3 across = glm::normalize(frame.Up - frame.A * slopeA - frame.B * slopeB); // Square to that plane
		float away = mean - groundA * meanA - groundB * meanB - rest.x, rises = 0.0f;
		if (holding > 0.0f)
		{
			// Feet that hold on high above count as if they still stood where they were before. As long as most of the others walk, that
			// follows the ground below those. A body that only hangs stays as high as it was.
			const float walks = std::max(all - holding, 0.0f) / all, share = 1.0f - std::exp(-1.5f * walks * walks * seconds);
			for (Leg& leg : creature.Legs)
				if (holdsOn(leg) && leg.Counts())
				{
					const float below = height + mean + groundA * (leg.Home.x - meanA) + groundB * (leg.Home.y - meanB) + (isShort ? 0.0f : leg.Home.z);
					const float moves = (below - leg.Hold->Floor) * share;
					leg.Hold->Floor += moves;
					leg.Floor += moves * (1.0f - leg.Hold->Stands);
				}
		}
		Ride& ride = creature.Riding;
		if (ride.IsOn)
		{
			away = ride.Height - glm::dot(frame.Pose.Position, frame.Up);
			rises = ride.Speed;
		}
		else if (settings.Climbs || std::abs(slopeA) + std::abs(slopeB) > 0.1f || rough > 0.1f * creature.Plan.GetLegLength())
		{
			// The feet may stand on both sides of a ridge or a corner. The body has to stay clear of it.
			const float stand = creature.Plan.GetStandHeight();
			if (const RaycastHit below = Cast(creature, settings, frame.Pose.Position, frame.Pose.Position - frame.Up * stand))
				away = std::max(away, (stand - below.Distance) * 0.9f);
		}
		// It dips when it lifts a leg. Less so while it climbs, or the two would add up to a jolt.
		away -= 0.02f * creature.Plan.GetLegLength() * lifted / all * (1.0f + settings.Bounce) * (ride.IsOn ? 1.0f - 0.65f * ride.Climbs : 1.0f);
		if (shift.IsOn) // And the fewer there are at all, the more they give way.
			away -= 0.022f * creature.Plan.GetLegLength() * std::min(settings.Heft, 5.0f) * (1.0f / std::max(shift.Carried, 0.35f) - 1.0f) * (ride.IsOn ? 1.0f - 0.65f * ride.Climbs : 1.0f);

		// Half of the feet can carry everything. Those that hold on are twice as strong.
		const float held = std::min((planted + holding) / std::max(all * 0.5f, all / creature.Counted), 1.0f);
		const float pull = std::max(glm::length(gravity), 1.0f), most = std::max(settings.Strength, 0.0f) * pull * seconds;
		const float beats = 2.0f * Pi * glm::clamp(settings.Firmness, 0.1f, 15.0f), damping = 1.0f - glm::clamp(settings.Bounce, 0.0f, 1.0f);
		const float now = glm::dot(speed - base, frame.Up) - rises, rise = Spring(away, now, beats, damping, seconds);
		if (std::abs(now) > 0.5f) // It doesn't stand yet. Muscles that take over now would let it fly on.
			creature.StandsFor = 0.0f;
		creature.IsRising = creature.IsRising && creature.StandsFor < 0.3f;
		if (settings.Climbs) // It clings to what it walks on.
			creature.Linear = (-gravity * seconds + frame.Up * glm::clamp(rise, -most, most)) * held;
		else
		{
			// Feet push, but they can't pull. So on the way up they stop pushing in time, or it would jump.
			const float falls = -glm::dot(gravity, frame.Up) * seconds;
			float fastest = std::sqrt(2.0f * pull * std::max(away + 0.03f * creature.Plan.GetLegLength() * settings.Bounce, 0.0f));
			if (creature.IsRising) // A giant has a long way up, and would come to a speed that throws it into the air.
				fastest = std::min(fastest, 4.0f);
			creature.Linear = frame.Up * (glm::clamp(std::min(rise, fastest - now) + falls, 0.0f, most) * held);
		}
		// Its legs take a moment to change its speed, so they begin earlier with what is known before.
		const glm::vec3 missing = frame.Level(wanted + shift.Speed + shift.Gains * 0.12f + base - speed) * (seconds / (0.12f + seconds));
		creature.Linear += AtMost(missing, 1.3f * std::max(pull, creature.Plan.GetTopSpeed() * 3.0f) * seconds * held);
		creature.Push = creature.Linear;

		const glm::vec3 up = frame.Pose.Rotation * glm::vec3(0.0f, 1.0f, 0.0f);
		glm::vec3 upright = glm::normalize(glm::mix(frame.Up, across, settings.Climbs ? 1.0f : glm::clamp(settings.FollowsGround, 0.0f, 1.0f)) + lean);
		if (ride.IsOn) // It leans as calmly as it rises.
			upright = ride.Upright = NormalOr(glm::mix(ride.Upright, upright, 1.0f - std::exp(-seconds * 1.5f * std::sqrt(pull / std::max(creature.Plan.GetBuiltHeight(), 1e-3f)))), upright);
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
		if (creature.HasLostHold) // Or it would go on sleeping in the air.
			Physics->WakeUp(creature.Entity);
		Physics->AddVelocity(creature.Entity, creature.Linear, creature.Angular);
		if (creature.Push == glm::vec3(0.0f))
			return;
		// What pushes the body up pushes the ground down. A plank bends towards a creature that walks on it.
		float planted = 0.0f;
		for (const Leg& leg : creature.Legs)
			planted += leg.State == Foot::Planted ? leg.Share : 0.0f;
		const entt::registry& registry = Level.GetRegistry();
		float mass = -1.0f;
		for (const Leg& leg : creature.Legs)
		{
			if (leg.State != Foot::Planted || leg.Ground == entt::null || !registry.valid(leg.Ground) || !registry.any_of<Rigidbody3DComponent, RigidbodyComponent>(leg.Ground))
				continue;
			if (mass < 0.0f)
				mass = Physics->GetMass(creature.Entity);
			Physics->AddImpulse(leg.Ground, creature.Push * (-mass * leg.Share / planted), leg.At[0]);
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
		FindBusy();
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
		creature.Shifting = Shift();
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
		creature.IsLimp = creature.HasMuscles = creature.IsAsleep = creature.Riding.IsOn = false;
		creature.HasStarted = true;
		creature.IsRising = true;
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
			leg.TakeNewHome();
			leg.ComesBack = leg.Drops = false;
			if (leg.IsFree)
			{
				LetGo(leg);
				continue;
			}
			leg.Away.reset();
			if (leg.Hold)
			{
				leg.Hold->Now = Grip::Phase::None;
				leg.Hold->IsOnWay = false;
				leg.Hold->Folds.fill(0.0f);
			}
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
			if (leg.Sole >= 0)
			{
				Sole& sole = creature.Soles[leg.Sole];
				TransformComponent world;
				world.SetFromMatrix(Level.ComputeWorldTransform(leg.Tip));
				sole.From = glm::normalize(world.Rotation * glm::conjugate(leg.BuiltTip));
				sole.Turn.fill(sole.From);
				sole.FitBefore = sole.Bend[0];
				FitSole(creature, registry.get<CreatureComponent>(creature.Entity), frame, leg, 0.0f);
			}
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
			{
				plan.Legs[i].IsFree = false; // They have learned to walk on all of them.
				creature.Legs[i].MuscleNumber = i;
			}
		}
		plan.WorkOut(creature.Scale, settings.Height, settings.MaxSpeed, settings.StepTime, true, 1.0f, settings.Heft);
		std::vector<LegChain*> chains(plan.Legs.size(), nullptr);
		for (Leg& leg : creature.Legs)
			chains[leg.MuscleNumber] = &leg;
		Muscles::Settings needs;
		needs.GroundMask = settings.GroundMask;
		needs.StepHeight = settings.StepHeight;
		needs.Strength = std::max(muscles.Strength, 0.0f);
		needs.Heft = std::max(settings.Heft, 0.0f);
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

	void CreatureSystem::World::Bend(Creature& creature, float share)
	{
		entt::registry& registry = Level.GetRegistry();
		const TransformComponent& body = registry.get<TransformComponent>(creature.Entity);
		if (!creature.Back.empty())
			FollowBack(creature);
		if (creature.IsPosed && body == creature.PosedAt && creature.BackVersion == creature.PosedBack)
			return; // Nothing has moved since.
		creature.PosedAt = body;
		creature.PosedBack = creature.BackVersion;
		creature.IsPosed = creature.IsAsleep;

		const glm::mat4 toWorld = registry.all_of<HierarchyComponent>(creature.Entity) ? Level.ComputeWorldTransform(creature.Entity) : body.GetTransform();
		const glm::mat4 toBody = glm::inverse(toWorld);
		if (!std::isfinite(toBody[3].x))
			return;
		// The body is one step behind while the physics runs alongside, so the feet are too.
		const size_t newest = Physics && Physics->RunsAlongside() ? 1 : 0;
		const float folds = glm::mix(creature.Folds[newest + 1], creature.Folds[newest], share);
		for (Leg& leg : creature.Legs)
		{
			if (creature.HasFree && leg.State != Foot::Free && registry.get<LegComponent>(leg.Tip).IsFree) // It lets go right now, also if there is no step in this picture.
				LetGo(leg);
			if (leg.State == Foot::Free) // Somebody else bends it.
				continue;
			if (leg.Away && leg.Sole >= 0)
				creature.Soles[leg.Sole].Drawn.fill(std::numeric_limits<float>::quiet_NaN()); // Write all toes. They are mixed below.
			glm::vec3 foot = glm::mix(leg.At[newest + 1], leg.At[newest], share);
			if (creature.Plan.Kind != Kind::Solid)
				foot.z = toWorld[3].z; // Its depth is only for drawing.
			const WalkPlan::Leg& plan = creature.Plan.Legs[leg.Number];
			// The leg is bent in the space in which it was built. Its back may have carried that away from the body.
			const BackBone* back = leg.Back >= 0 ? &creature.Back[leg.Back] : nullptr;
			const glm::mat4 toLeg = back ? glm::inverse(toWorld * back->Shift) : toBody;
			glm::quat flat(1.0f, 0.0f, 0.0f, 0.0f), above = back ? back->BuiltTurn : flat;
			if (leg.Sole >= 0)
			{
				Sole& sole = creature.Soles[leg.Sole];
				const glm::quat turn = sole.Turn[newest + 1] == sole.Turn[newest] ? sole.Turn[newest] : glm::slerp(sole.Turn[newest + 1], sole.Turn[newest], share);
				foot -= turn * (plan.Sole * creature.Scale); // To the ankle
				TransformComponent space;
				space.SetFromMatrix(back ? toWorld * back->Shift : toWorld);
				flat = glm::normalize(glm::conjugate(space.Rotation) * turn);
				BendToes(registry, sole, newest, share);
			}
			LegSolver::Pose pose;
			const Grip* grip = creature.GripOf(leg);
			const float holds = grip ? glm::mix(grip->Folds[newest + 1], grip->Folds[newest], share) : 0.0f;
			plan.Solver.Solve(toLeg * glm::vec4(foot, 1.0f), pose, leg.IsStiff ? 1.0f : std::max(folds, holds));
			const uint32_t bending = plan.Solver.GetPartCount(); // The rest is the stiff foot.
			for (uint32_t i = 0; i < leg.Count; ++i)
			{
				const glm::quat turn = (i < bending ? pose.Turns[i] : flat) * leg.BuiltTurns[i];
				glm::quat local = glm::normalize(glm::conjugate(above) * turn);
				if (creature.Recovered < 1.0f)
					local = glm::slerp(leg.LimpTurns[i], local, Smooth(creature.Recovered));
				if (creature.Plan.Kind != Kind::Solid) // Flat things don't tilt, not even in the last digit.
					local = glm::normalize(glm::quat(local.w, 0.0f, 0.0f, local.z));
				registry.get<TransformComponent>(leg.Parts[i]).Rotation = local;
				above = turn;
			}
			if (leg.Sole >= 0)
			{
				glm::quat tip = glm::normalize(glm::conjugate(above) * flat * leg.BuiltTip);
				if (creature.Plan.Kind != Kind::Solid)
					tip = glm::normalize(glm::quat(tip.w, 0.0f, 0.0f, tip.z));
				registry.get<TransformComponent>(leg.Tip).Rotation = tip;
			}
			if (leg.Away)
			{
				// Whoever had this limb may have moved more than the leg does. All of that goes back to how it was built.
				for (uint32_t i = 0; i < leg.Count; ++i)
					registry.get<TransformComponent>(leg.Parts[i]).Position = leg.BuiltPlaces[i];
				TransformComponent& tip = registry.get<TransformComponent>(leg.Tip);
				tip.Position = leg.BuiltTipPlace;
				if (leg.Sole < 0)
					tip.Rotation = glm::normalize(glm::conjugate(leg.BuiltTurns[leg.Count - 1]) * leg.BuiltTip);
				const float over = glm::mix(leg.Away->IsOver[newest + 1], leg.Away->IsOver[newest], share);
				leg.Away->Before.Mix(registry, Smooth(over));
				if (over >= 1.0f && !leg.ComesBack)
					leg.Away.reset();
			}
		}
	}

	// Only toes that move are written.
	void CreatureSystem::World::BendToes(entt::registry& registry, Sole& sole, size_t newest, float share)
	{
		const float spread = glm::mix(sole.Spread[newest + 1], sole.Spread[newest], share);
		const bool isSpread = spread != sole.Drawn[Fingers::Most];
		sole.Drawn[Fingers::Most] = spread;
		for (uint32_t i = 0; i < sole.Toes.GetCount(); ++i)
		{
			const float bend = glm::mix(sole.Bend[newest + 1][i], sole.Bend[newest][i], share);
			if (bend == sole.Drawn[i] && !isSpread)
				continue;
			sole.Drawn[i] = bend;
			sole.Toes.Bend(registry, i, bend, spread);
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
		world.FindBusy();
		ParallelForRanges(world.Creatures.size(), PerThread, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
			{
				Creature& creature = world.Creatures[i];
				if (isThere(creature) && !creature.IsLimp && !creature.HasMuscles && (creature.IsAsleep || world.IsWhole(creature)))
					world.Bend(creature, share);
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
		for (const Leg& leg : creature.Legs)
			state.Legs += creature.HasMuscles || !leg.IsFree;
		for (const Leg& leg : creature.Legs)
			state.Planted += !creature.IsLimp && (creature.HasMuscles ? creature.Muscle.IsPlanted(leg.MuscleNumber) : leg.State == Foot::Planted);
		state.HasMuscles = creature.HasMuscles;
		state.HasBrain = creature.HasMuscles && creature.Mind;
		state.IsLimp = creature.IsLimp;
		state.IsAsleep = creature.IsAsleep;
		state.TopSpeed = creature.HasMuscles ? creature.MusclePlan.GetTopSpeed() : creature.Plan.GetTopSpeed();
		state.Up = creature.Up;
		state.Shift = creature.Shifting.Away;
		return state;
	}

	glm::vec3 CreatureSystem::GetFootPosition(entt::entity foot) const
	{
		const auto* link = m_World && m_Scene->GetRegistry().valid(foot) ? m_Scene->GetRegistry().try_get<LegLink>(foot) : nullptr;
		if (link && link->Slot < m_World->Creatures.size() && !m_World->Creatures[link->Slot].IsLimp && !m_World->Creatures[link->Slot].HasMuscles)
		{
			for (const Leg& leg : m_World->Creatures[link->Slot].Legs)
				if (leg.Tip == foot && leg.State != Foot::Free)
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

	float CreatureSystem::GetLoad(entt::entity foot) const
	{
		const auto* link = m_World && m_Scene->GetRegistry().valid(foot) ? m_Scene->GetRegistry().try_get<LegLink>(foot) : nullptr;
		if (!link || link->Slot >= m_World->Creatures.size() || m_World->Creatures[link->Slot].IsLimp)
			return 0.0f;
		const Creature& creature = m_World->Creatures[link->Slot];
		float own = 0.0f, all = 0.0f;
		if (creature.HasMuscles) // By how hard they push
		{
			for (const Leg& leg : creature.Legs)
			{
				const float push = creature.Muscle.IsPlanted(leg.MuscleNumber) ? std::max(-glm::dot(creature.Muscle.GetForce(leg.MuscleNumber), m_World->Gravity), 0.0f) : 0.0f;
				all += push;
				own += leg.Tip == foot ? push : 0.0f;
			}
			return own > 0.0f ? own / all : 0.0f;
		}
		for (const Leg& leg : creature.Legs)
		{
			const bool stands = leg.State == Foot::Planted;
			if (leg.Tip == foot && creature.Shifting.IsOn)
				return leg.Load;
			all += stands ? leg.Share : 0.0f;
			own += stands && leg.Tip == foot ? leg.Share : 0.0f;
		}
		return own > 0.0f ? own / all : 0.0f;
	}

	bool CreatureSystem::IsHolding(entt::entity foot) const
	{
		const auto* link = m_World && m_Scene->GetRegistry().valid(foot) ? m_Scene->GetRegistry().try_get<LegLink>(foot) : nullptr;
		if (!link || link->Slot >= m_World->Creatures.size() || m_World->Creatures[link->Slot].IsLimp || m_World->Creatures[link->Slot].HasMuscles)
			return false;
		for (const Leg& leg : m_World->Creatures[link->Slot].Legs)
			if (leg.Tip == foot)
				return leg.State == Foot::Planted && leg.Hold && leg.Hold->Now == Grip::Phase::Holds;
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
