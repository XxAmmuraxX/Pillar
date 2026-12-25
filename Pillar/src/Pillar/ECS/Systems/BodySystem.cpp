#include "BodySystem.h"
#include "PhysicsSystem.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/Creatures/CreatureLegs.h"
#include "Pillar/Creatures/Fingers.h"
#include "Pillar/Creatures/Glide.h"
#include "Pillar/Creatures/Handover.h"
#include "Pillar/Creatures/LegSolver.h"
#include "Pillar/Creatures/NeckSolver.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/Logger.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Pillar {

	namespace {

		constexpr float StepSeconds = 1.0f / 60.0f; // As in the physics
		constexpr float Pi = glm::pi<float>();
		constexpr uint32_t PerThread = 8; // Bodies that are worth waking a thread for
		const glm::quat Straight(1.0f, 0.0f, 0.0f, 0.0f);
		const glm::vec3 BuiltAhead(0.0f, 0.0f, -1.0f), BuiltUp(0.0f, 1.0f, 0.0f);

		// Sit on the heads, hands and soft bones, and say where the system keeps them.
		struct NeckLink { uint32_t Body = ~0u, Number = 0; };
		struct ArmLink { uint32_t Body = ~0u, Number = 0; };
		struct SoftLink { uint32_t Body = ~0u, Number = 0; };

		// An object that carries parts of a body, or stands above one that does
		struct Holder
		{
			entt::entity Entity = entt::null;
			int32_t Above = -1; // In the same list
			TransformComponent Last;
			glm::mat4 Matrix{ 1.0f }; // To the world, worked out just as the renderer does it
			glm::quat Turn{ 1.0f, 0.0f, 0.0f, 0.0f };
			float Size = 1.0f;
			uint32_t Version = 0, VersionAbove = 0; // The version counts how often it has moved.
			uint32_t Picture = 0; // When it was looked at
		};

		// What a neck or an arm hangs from, and how that was built. The body is where "built" is seen from.
		struct Root
		{
			int32_t Number = -1; // Of the holder
			glm::mat4 Unbuilt{ 1.0f };
			glm::quat BuiltTurn{ 1.0f, 0.0f, 0.0f, 0.0f };
			float BuiltSize = 1.0f;
		};

		// Where something is on the whole, and where it is going. A body that sways isn't going anywhere.
		struct Tracker
		{
			glm::vec3 Place{ 0.0f }, Speed{ 0.0f };

			void Start(const glm::vec3& at)
			{
				Place = at;
				Speed = glm::vec3(0.0f);
			}
			void Follow(const glm::vec3& at, float seconds, float time)
			{
				const float fade = std::exp(-seconds / time);
				Place += Speed * seconds;
				const glm::vec3 off = at - Place;
				Place += off * (1.0f - fade * fade);
				Speed += off * ((1.0f - fade) * (1.0f - fade) / seconds);
			}
		};

		// The surface next to a joint of a neck
		struct Wall
		{
			bool IsThere = false, IsKnown = false; // What has just been there still counts for a moment, so that nothing jumps.
			glm::vec3 Normal{ 0.0f, 1.0f, 0.0f };
			float Height = 0.0f; // The joint belongs above that, along the normal.
			float Give = 0.0f;   // How far below it may be for now. Nobody is thrown out of a wall.
		};

		// What the game asks a neck for, in the world
		struct NeckWish
		{
			bool HasTarget = false;
			uint64_t Number = 0;
			glm::vec3 Target{ 0.0f }, From{ 0.0f };
			float Reach = 0.0f, Distance = 0.0f, Roll = 0.0f, Stillness = 1.0f;

			bool operator==(const NeckWish& other) const
			{
				return HasTarget == other.HasTarget && Number == other.Number && Target == other.Target && From == other.From && Reach == other.Reach
					&& Distance == other.Distance && Roll == other.Roll && Stillness == other.Stillness;
			}
		};

		struct Neck
		{
			entt::entity Head = entt::null;
			Root From;
			uint32_t Count = 0;
			std::array<entt::entity, NeckSolver::MostParts> Bones{};
			std::array<glm::quat, NeckSolver::MostParts> BuiltTurns{}; // Seen from the body
			glm::quat BuiltHead{ 1.0f, 0.0f, 0.0f, 0.0f };
			glm::vec3 First{ 0.0f }, BuiltPlace{ 0.0f }; // The first joint and the head, seen from the body
			glm::vec3 GivenFace{ 0.0f }, Face{ 0.0f, 0.0f, -1.0f }; // The second one seen from the body, as it was built
			glm::quat Unface{ 1.0f, 0.0f, 0.0f, 0.0f };
			NeckSolver Solver;
			NeckSolver::Pose Pose;
			NeckWish Asked;
			bool HasStarted = false, IsPosed = false;

			// In the world. The spot and the gaze only change when a glide begins. That is all it takes to be still.
			glm::vec3 Spot{ 0.0f };
			glm::quat Gaze{ 1.0f, 0.0f, 0.0f, 0.0f }; // For when it looks at nothing. All turns are compared to how it was built.
			glm::vec3 Level{ 0.0f, 0.0f, -1.0f };     // Where ahead was then
			Glide Move, Turn;                         // To the spot, and to where it should look
			Glide Twist;                              // To the roll that it was asked for, as x
			bool TurnsNow = false, EasesNow = false;  // What it was asked for has jumped, and it has to glide there.
			bool IsAsked = false;
			float TurnTime = 0.0f;
			// If the body is too fast for it to be still, it goes along: 0 does that, 1 is held in the world.
			bool Rides = false;
			float Held = 1.0f;
			Glide Ease; // The same as Move while it goes along

			// How things were in the last picture
			float Size = 1.0f, Length = 1.0f, HeadSize = 0.1f;
			glm::vec3 Joint{ 0.0f }, Usual{ 0.0f }; // Where the neck begins, and where the head would be as it was built
			glm::vec3 Up{ 0.0f, 1.0f, 0.0f }, Ahead{ 0.0f, 0.0f, -1.0f };
			Tracker Middle;                         // The second one without the sway
			glm::vec3 Pace{ 0.0f };                 // How fast the first one has been in the last moment
			float Yaw = 0.0f;                       // How fast the body turns, smoothed
			glm::vec3 Place{ 0.0f }, Still{ 0.0f }, StillSpeed{ 0.0f }, Riding{ 0.0f };
			glm::quat Wanted{ 1.0f, 0.0f, 0.0f, 0.0f }, Base{ 1.0f, 0.0f, 0.0f, 0.0f }; // How the head should be turned, and how it was, both without the roll
			glm::vec3 Spin{ 0.0f }, Way{ 0.0f, 0.0f, -1.0f }, Top{ 0.0f, 1.0f, 0.0f };
			float Roll = 0.0f, RollSpeed = 0.0f, GivenRoll = 0.0f;
			uint32_t Version = 0;
			TransformComponent PosedHead;
			std::array<glm::quat, NeckSolver::MostParts> Posed{}; // What it has made of its bones. Animations may have changed them since.

			float StillFor = 0.0f, Waits = 0.0f, StrainedFor = 0.0f;
			std::array<Wall, NeckSolver::MostParts + 1> Walls{}; // One per joint, and the last one for the head
			uint32_t NextWall = 0;
			bool HasWalls = false;
		};

		// Numbers that look random and are the same in every run
		struct Dice
		{
			uint32_t State = 1;
			float Roll(float from, float to)
			{
				State ^= State << 13;
				State ^= State >> 17;
				State ^= State << 5;
				return from + (to - from) * ((State >> 8) * (1.0f / 16777216.0f));
			}
			glm::vec3 Direction()
			{
				const float up = Roll(-1.0f, 1.0f), around = Roll(0.0f, 2.0f * Pi), out = std::sqrt(std::max(1.0f - up * up, 0.0f));
				return { out * std::cos(around), up, out * std::sin(around) };
			}
		};

		// Goes from one value to the next, waits there, and goes on. That looks more alive than waves.
		struct Wandering
		{
			glm::vec3 From{ 0.0f }, To{ 0.0f };
			float Time = 0.0f, Travel = 1.0f, Rest = 0.0f;

			glm::vec3 Get() const
			{
				const float t = std::min(Time / Travel, 1.0f);
				return glm::mix(From, To, t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f));
			}
			bool Advance(float seconds) { return (Time += seconds) >= Travel + Rest; }
			void Next(const glm::vec3& to, float travel, float rest)
			{
				From = To;
				To = to;
				Time = 0.0f;
				Travel = std::max(travel, 0.05f);
				Rest = rest;
			}
		};

		enum class Hand : uint8_t
		{
			Wanders,
			Touches, // Lies on something that it has found, or is on its way there
			Obeys    // Goes where the game wants it
		};

		struct Arm
		{
			entt::entity Entity = entt::null;
			Root From;
			uint32_t Count = 0;
			std::array<entt::entity, LegSolver::MostParts> Parts{};
			std::array<glm::quat, LegSolver::MostParts> BuiltTurns{}; // Seen from the body
			glm::quat BuiltHand{ 1.0f, 0.0f, 0.0f, 0.0f };
			glm::vec3 BuiltLocal{ 0.0f };
			glm::vec3 Shoulder{ 0.0f }, BuiltPlace{ 0.0f }; // Seen from the body
			LegSolver Solver;
			Fingers Bones;
			glm::vec3 GivenPalm{ 0.0f };
			float GivenThickness = 0.0f;
			glm::vec3 Way{ 0.0f, 1.0f, 0.0f }, Palm{ 0.0f, 0.0f, 1.0f }, Middle{ 0.0f }; // Seen from the hand: where the fingers point, where the palm looks, and the middle of the palm
			float HandLength = 0.0f, Thickness = 0.0f, HandSize = 1.0f; // The first two in the hand's own size. The last one is how much bigger the body is.
			Dice Luck;
			bool HasStarted = false;

			// Somebody else may have the limb for a while
			entt::entity Leg = entt::null;     // The foot of the leg that this limb is as well, if any
			bool IsOff = false, HasWarned = false;
			std::shared_ptr<Handover> WasBent; // How its bones were when it was switched on
			float Since = 0.0f;                // How long ago that was

			// While it wanders
			Wandering Drift, DriftTurn;
			std::array<Wandering, 2> Curl; // Each value moves one finger.
			float Pause = 0.0f;            // Before it feels for the next thing
			glm::vec3 Push{ 0.0f }, WantedPush{ 0.0f }; // Keeps it on this side of a wall

			// Where the hand belongs: on a spot of an object, or in the world
			Hand Does = Hand::Wanders;
			entt::entity Holds = entt::null;
			glm::vec3 Point{ 0.0f }, Normal{ 0.0f }, Along{ 0.0f }; // Seen from that object. The fingers point along the last one.
			glm::vec3 Grasp{ 0.0f };   // What lies on the point, seen from the hand
			bool HasNormal = false;    // If not, it points at it.
			bool IsLate = false;       // It holds something that has to be moved first.
			float StaysFor = 0.0f;
			bool HasTold = false;
			std::array<glm::vec3, 2> Before{}; // Where it has been last, in the world
			std::array<float, Fingers::Most> Fit{}, Bend{};

			// On its way there
			Glide Move;
			bool Leaves = false; // Now
			float LeaveTime = 0.0f;
			glm::vec3 Arch{ 0.0f }, LeaveArch{ 0.0f };

			// How things were in the last picture, in the world
			glm::vec3 Place{ 0.0f }, Speed{ 0.0f }, Spin{ 0.0f }, ShoulderAt{ 0.0f }, ShoulderSpeed{ 0.0f }, Rest{ 0.0f };
			glm::quat Turned{ 1.0f, 0.0f, 0.0f, 0.0f }, Carry{ 1.0f, 0.0f, 0.0f, 0.0f };
			float Size = 1.0f;
			bool IsTooShort = false;

			// What it was asked for
			ArmMode Mode = ArmMode::Rests;
			glm::vec3 Target{ 0.0f }, TargetNormal{ 0.0f };

			// What it has found so far
			struct Find
			{
				entt::entity Entity = entt::null;
				glm::vec3 Point{ 0.0f }, Normal{ 0.0f }, Along{ 0.0f };
				float Cost = 1e9f;
			} Best;
			int Looked = 0;
			uint32_t NextLook = 0;
			std::vector<HandTouch> News;
		};

		struct Soft
		{
			entt::entity Bone = entt::null;
			int32_t Above = -1; // The holder that it hangs from
			TransformComponent Built, Posed;
			glm::vec3 BuiltDown{ 0.0f, -1.0f, 0.0f }; // Which way was down when it was built, seen from what it hangs from

			bool HasStarted = false, IsAsleep = false;
			glm::vec3 At{ 0.0f }, Moved{ 0.0f }; // Where its weight belongs in the world, and how fast that moves
			glm::vec3 Away{ 0.0f }, Speed{ 0.0f };
			uint32_t Version = 0;
			SoftComponent Settings;
		};

		enum class Part : uint8_t { Soft, Neck, Arm };
		struct Task
		{
			uint32_t Level = 0; // Of what it hangs from. Those further up come first.
			Part Kind = Part::Soft;
			uint32_t Number = 0;
			int32_t Arm = -1;   // That it hangs from, if it does
		};

		struct Body
		{
			entt::entity Entity = entt::null; // Null: this entry is free.
			std::vector<Holder> Holders;
			std::vector<Neck> Necks;
			std::vector<Arm> Arms;
			std::vector<Soft> Softs;
			std::vector<Task> Order;
			int32_t Self = -1; // The body among the holders
			uint32_t Picture = 0;
			uint32_t Looks = 0;
			bool HasChanged = false, IsLimp = false, HasLate = false;
		};

		float Smooth(float t) { return t * t * (3.0f - 2.0f * t); }
		float Fades(float seconds, float time) { return 1.0f - std::exp(-seconds / time); } // The share of the way in this time
		glm::vec3 AtMost(const glm::vec3& v, float length)
		{
			const float now = glm::length(v);
			return now > length ? v * (length / now) : v;
		}
		glm::vec3 Across(const glm::vec3& v, const glm::vec3& way) { return v - way * glm::dot(v, way); }
		glm::quat Rotated(const glm::vec3& vector) { return NeckSolver::FromVector(vector); }
		glm::vec3 AsVector(const glm::quat& turn) { return NeckSolver::ToVector(turn); }

		// The turn that makes -Z look one way and Y as far up as it can
		glm::quat Look(const glm::vec3& way, const glm::vec3& up)
		{
			glm::vec3 right = glm::cross(way, up);
			if (glm::length(right) < 1e-4f)
				right = glm::cross(way, std::abs(way.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f));
			right = glm::normalize(right);
			return glm::normalize(glm::quat_cast(glm::mat3(right, glm::cross(right, way), -way)));
		}

		// Puts an object somewhere in the world to the last digit. The renderer multiplies floats, and rounds
		// differently for every place of what is above it. So this looks at what will come out, and corrects it.
		void PutExactly(const glm::mat4& above, const glm::vec3& place, const glm::quat& turn, TransformComponent& local)
		{
			const glm::dmat3 matrix(above);
			const glm::dmat3 back = glm::inverse(matrix);
			const glm::dmat3 pure(glm::normalize(matrix[0]), glm::normalize(matrix[1]), glm::normalize(matrix[2]));
			local.Rotation = glm::quat(glm::normalize(glm::conjugate(glm::quat_cast(pure)) * glm::dquat(turn)));
			local.Position = glm::vec3(back * (glm::dvec3(place) - glm::dvec3(above[3])));
			for (int round = 0; round < 4; ++round)
			{
				const glm::vec3 drawn = (above * local.GetTransform())[3];
				if (drawn == place)
					break;
				local.Position += glm::vec3(back * (glm::dvec3(place) - glm::dvec3(drawn)));
			}
		}

		// Rounded to a quarter of a millimetre. Numbers like that come out of a long row of bones without a change.
		glm::vec3 Settled(const glm::vec3& place) { return glm::round(place * 4096.0f) / 4096.0f; }
		// Comes to a stop softly between two limits, instead of all at once at the second one
		float Limited(float value, float from, float to) { return value <= from ? value : to - (to - from) * std::exp((from - value) / (to - from)); }

		using Clock = std::chrono::steady_clock;
		float MillisecondsSince(Clock::time_point start) { return std::chrono::duration<float, std::milli>(Clock::now() - start).count(); }

	}

	struct BodySystem::World
	{
		Scene& Level;
		PhysicsSystem* Physics;
		std::vector<Body> Bodies;
		std::unordered_map<entt::entity, uint32_t> Places; // Of the bodies in that list
		std::vector<uint32_t> Free;
		size_t NeckCount = 0, ArmCount = 0, SoftCount = 0, LegCount = 0;
		entt::entity LastLeg = entt::null; // Of the list of all legs. With the number, that shows any change of it.
		// Necks and arms that couldn't be measured. They get another chance when something about them has changed.
		struct Failure { entt::entity Entity; uint32_t Parts; bool IsNeck, IsWaiting; };
		std::vector<Failure> Failures;
		uint64_t Hierarchy = 0;
		float Waiting = 0.0f; // Only used without physics
		glm::vec3 Up{ 0.0f, 1.0f, 0.0f }, Gravity{ 0.0f, -9.81f, 0.0f };

		// Finding parts and measuring them
		void Synchronise();
		entt::entity FindBody(entt::entity part);
		Body& BodyOf(entt::entity part, uint32_t& slot);
		bool IsWhole(const Body& body, entt::entity end, const entt::entity* parts, uint32_t count, const Root& root) const;
		int32_t AddHolder(Body& body, entt::entity entity);
		bool MeasureRoot(Body& body, entt::entity end, uint32_t wanted, uint32_t most, std::vector<entt::entity>& parts, Root& root);
		bool MeasureNeck(Body& body, Neck& neck);
		bool MeasureArm(Body& body, Arm& arm);
		void MeasureSoft(Body& body, Soft& soft);
		void ReadFace(Neck& neck, const NeckComponent& wish) const;
		void ReadPalm(Arm& arm, const ArmComponent& wish) const;
		void PutInOrder(Body& body);
		void FindLegs();
		const Holder& Follow(Body& body, int32_t number) const;

		// Deciding where things go, 60 times a second. Only this looks at the physics.
		void TakeStep(float seconds, uint32_t& looks);
		void Think(Body& body, Neck& neck, float seconds);
		void LookForWalls(Body& body, Neck& neck, uint16_t mask) const;
		glm::vec3 FindSpot(Body& body, const Neck& neck, const glm::vec3& wanted, const glm::vec3& joint, uint16_t mask) const;
		void Think(Body& body, Arm& arm, float seconds);
		bool Feel(Body& body, Arm& arm, const ArmComponent& wish);
		void FitFingers(Body& body, Arm& arm, uint16_t mask) const;
		void LetGo(Arm& arm, float restless) const;
		RaycastHit Cast(Body& body, const glm::vec3& from, const glm::vec3& to, uint16_t mask, float radius = 0.0f) const;

		// Bending, once per picture
		void Update(float seconds);
		void Ask(Body& body, Neck& neck, float seconds);
		void Ask(Body& body, Arm& arm);
		void Pose(Body& body, float seconds, bool isLate) const;
		void Pose(Body& body, Neck& neck, float seconds) const;
		void Pose(Body& body, Arm& arm, float seconds) const;
		void Watch(const Holder& holder, Arm& arm, float seconds, bool isNew) const;
		void Pose(Body& body, Soft& soft, float seconds) const;
		glm::vec3 GetWanted(const Neck& neck, const glm::vec3& joint, const glm::vec3& usual, float* reaches = nullptr) const;
		glm::quat Facing(Neck& neck, const glm::vec3& place) const;
		glm::vec3 UpFor(const glm::quat& trunk) const;
		bool Belongs(const Arm& arm, glm::vec3& place, glm::quat& turn) const;
		glm::mat4 MatrixOf(entt::entity entity) const;
	};

	// ------------------------------------------------------------------
	// Finding parts and measuring them

	void BodySystem::World::Synchronise()
	{
		entt::registry& registry = Level.GetRegistry();
		const uint64_t version = Level.GetHierarchyVersion();
		const bool hasMoved = version != Hierarchy;
		Hierarchy = version;
		bool hasLost = false, hasNew = false;
		for (size_t i = Failures.size(); i-- > 0;)
		{
			Failure& failure = Failures[i];
			const auto* neck = failure.IsNeck && registry.valid(failure.Entity) ? registry.try_get<NeckComponent>(failure.Entity) : nullptr;
			const auto* arm = !failure.IsNeck && registry.valid(failure.Entity) ? registry.try_get<ArmComponent>(failure.Entity) : nullptr;
			const uint32_t parts = neck ? neck->Parts : arm ? arm->Parts : 0;
			if ((neck || arm) && !hasMoved && parts == failure.Parts)
				continue;
			if (registry.valid(failure.Entity))
				failure.IsNeck ? registry.remove<NeckLink>(failure.Entity) : registry.remove<ArmLink>(failure.Entity);
			hasLost = true;
			if (neck || arm)
				failure.IsWaiting = false;
			else
				Failures.erase(Failures.begin() + i);
		}
		// Says so once, and remembers it.
		const auto fail = [&](entt::entity entity, bool isNeck, uint32_t parts)
		{
			const auto known = std::find_if(Failures.begin(), Failures.end(), [&](const Failure& failure) { return failure.Entity == entity && failure.IsNeck == isNeck; });
			if (known != Failures.end())
				*known = { entity, parts, isNeck, true };
			else
			{
				Failures.push_back({ entity, parts, isNeck, true });
				PIL_CORE_WARN("{} needs 1 to {} objects above it that belong to it. '{}' has more or less, so it is left out. Its Parts say how many there are.",
					isNeck ? "A neck" : "An arm", isNeck ? NeckSolver::MostParts : LegSolver::MostParts, Entity(entity, &Level).Name());
			}
		};
		// Parts that are gone, or hang somewhere else now. Those are measured again.
		for (uint32_t slot = 0; slot < Bodies.size(); ++slot)
		{
			Body& body = Bodies[slot];
			if (body.Entity == entt::null)
				continue;
			const auto prune = [&](auto& parts, auto&& isThere, auto&& unlink)
			{
				for (size_t i = parts.size(); i-- > 0;)
				{
					if (isThere(parts[i]))
						continue;
					unlink(parts[i]);
					parts.erase(parts.begin() + i);
					body.HasChanged = hasLost = true;
				}
			};
			const bool isValid = registry.valid(body.Entity);
			prune(body.Necks, [&](const Neck& neck) { return isValid && registry.valid(neck.Head) && registry.all_of<NeckComponent, NeckLink>(neck.Head) && (!hasMoved || IsWhole(body, neck.Head, neck.Bones.data(), neck.Count, neck.From)); },
				[&](const Neck& neck) { if (registry.valid(neck.Head)) registry.remove<NeckLink>(neck.Head); --NeckCount; });
			prune(body.Arms, [&](const Arm& arm) { return isValid && registry.valid(arm.Entity) && registry.all_of<ArmComponent, ArmLink>(arm.Entity) && (!hasMoved || IsWhole(body, arm.Entity, arm.Parts.data(), arm.Count, arm.From)); },
				[&](const Arm& arm) { if (registry.valid(arm.Entity)) registry.remove<ArmLink>(arm.Entity); --ArmCount; });
			prune(body.Softs, [&](const Soft& soft) { return isValid && registry.valid(soft.Bone) && registry.all_of<SoftComponent, SoftLink>(soft.Bone) && (!hasMoved || IsWhole(body, soft.Bone, nullptr, 0, Root{ soft.Above })); },
				[&](const Soft& soft) { if (registry.valid(soft.Bone)) registry.remove<SoftLink>(soft.Bone); --SoftCount; });
		}

		if (hasLost || registry.storage<NeckComponent>().size() != NeckCount || registry.storage<ArmComponent>().size() != ArmCount || registry.storage<SoftComponent>().size() != SoftCount)
		{
			std::vector<entt::entity> added;
			const auto collect = [&](auto view)
			{
				added.assign(view.begin(), view.end());
				std::sort(added.begin(), added.end()); // The same in every run
			};
			uint32_t slot = 0;
			collect(registry.view<NeckComponent, TransformComponent>(entt::exclude<NeckLink>));
			for (const entt::entity entity : added)
			{
				Body& body = BodyOf(entity, slot);
				Neck neck;
				neck.Head = entity;
				registry.emplace<NeckLink>(entity);
				if (MeasureNeck(body, neck))
				{
					body.Necks.push_back(std::move(neck));
					body.HasChanged = true;
				}
				else
					fail(entity, true, registry.get<NeckComponent>(entity).Parts);
			}
			collect(registry.view<ArmComponent, TransformComponent>(entt::exclude<ArmLink>));
			for (const entt::entity entity : added)
			{
				Body& body = BodyOf(entity, slot);
				Arm arm;
				arm.Entity = entity;
				arm.Luck.State = 2166136261u ^ static_cast<uint32_t>(entt::to_integral(entity) * 2654435761u) ^ (slot * 40503u);
				arm.Luck.State += arm.Luck.State == 0;
				registry.emplace<ArmLink>(entity);
				if (MeasureArm(body, arm))
				{
					body.Arms.push_back(std::move(arm));
					body.HasChanged = hasNew = true;
				}
				else
					fail(entity, false, registry.get<ArmComponent>(entity).Parts);
			}
			collect(registry.view<SoftComponent, TransformComponent>(entt::exclude<SoftLink>));
			for (const entt::entity entity : added)
			{
				Body& body = BodyOf(entity, slot);
				Soft soft;
				soft.Bone = entity;
				registry.emplace<SoftLink>(entity);
				MeasureSoft(body, soft);
				body.Softs.push_back(soft);
				body.HasChanged = true;
			}
			Failures.erase(std::remove_if(Failures.begin(), Failures.end(), [](const Failure& failure) { return !failure.IsWaiting; }), Failures.end()); // It has worked this time.
			NeckCount = registry.storage<NeckComponent>().size();
			ArmCount = registry.storage<ArmComponent>().size();
			SoftCount = registry.storage<SoftComponent>().size();
		}

		for (uint32_t slot = 0; slot < Bodies.size(); ++slot)
		{
			Body& body = Bodies[slot];
			if (body.Entity == entt::null || !body.HasChanged)
				continue;
			body.HasChanged = false;
			PutInOrder(body);
			for (uint32_t i = 0; i < body.Necks.size(); ++i)
				registry.get<NeckLink>(body.Necks[i].Head) = { slot, i };
			for (uint32_t i = 0; i < body.Arms.size(); ++i)
				registry.get<ArmLink>(body.Arms[i].Entity) = { slot, i };
			for (uint32_t i = 0; i < body.Softs.size(); ++i)
				registry.get<SoftLink>(body.Softs[i].Bone) = { slot, i };
			if (body.Order.empty())
			{
				Places.erase(body.Entity);
				body = Body();
				Free.push_back(slot);
			}
		}
		const auto& legs = registry.storage<LegComponent>();
		const entt::entity last = legs.empty() ? entt::entity(entt::null) : legs.data()[legs.size() - 1];
		if (ArmCount > 0 && (hasNew || legs.size() != LegCount || last != LastLeg))
			FindLegs();
		LegCount = legs.size();
		LastLeg = last;
	}

	// Which arms are legs as well: their hand is somewhere between the body and a foot.
	void BodySystem::World::FindLegs()
	{
		const entt::registry& registry = Level.GetRegistry();
		for (Body& body : Bodies)
			for (Arm& arm : body.Arms)
				arm.Leg = entt::null;
		for (const entt::entity foot : registry.view<LegComponent>())
		{
			uint32_t left = registry.get<LegComponent>(foot).Parts;
			left = left == 0 ? LegSolver::MostParts : std::min(left, LegSolver::MostParts);
			for (entt::entity above = foot; registry.valid(above) && !registry.all_of<CreatureComponent>(above);)
			{
				const auto* link = registry.try_get<ArmLink>(above);
				if (link && link->Body < Bodies.size() && link->Number < Bodies[link->Body].Arms.size())
				{
					Bodies[link->Body].Arms[link->Number].Leg = foot;
					break;
				}
				const auto* relatives = registry.try_get<HierarchyComponent>(above);
				if (!relatives || left-- == 0)
					break;
				above = relatives->Parent;
			}
		}
	}

	// The closest creature or character above it. Without one: the furthest thing above it that has a body in the
	// physics, or that is above everything.
	entt::entity BodySystem::World::FindBody(entt::entity part)
	{
		const entt::registry& registry = Level.GetRegistry();
		entt::entity solid = entt::null, top = entt::null;
		for (Entity above = Level.GetParent(Entity(part, &Level)); above; above = above.GetParent())
		{
			if (registry.any_of<CreatureComponent, CharacterComponent>(above))
				return above;
			if (registry.all_of<Rigidbody3DComponent>(above))
				solid = above;
			top = above;
		}
		return solid != entt::null ? solid : top != entt::null ? top : part;
	}

	Body& BodySystem::World::BodyOf(entt::entity part, uint32_t& slot)
	{
		const entt::entity entity = FindBody(part);
		const auto [place, isNew] = Places.try_emplace(entity, 0u);
		if (isNew)
		{
			if (Free.empty())
			{
				Free.push_back(static_cast<uint32_t>(Bodies.size()));
				Bodies.emplace_back();
			}
			place->second = Free.back();
			Free.pop_back();
			Bodies[place->second].Entity = entity;
			Bodies[place->second].HasChanged = true;
		}
		slot = place->second;
		return Bodies[slot];
	}

	bool BodySystem::World::IsWhole(const Body& body, entt::entity end, const entt::entity* parts, uint32_t count, const Root& root) const
	{
		const entt::registry& registry = Level.GetRegistry();
		const auto hangs = [&](entt::entity below, entt::entity above)
		{
			const auto* link = registry.valid(below) ? registry.try_get<HierarchyComponent>(below) : nullptr;
			return link ? link->Parent == above : registry.valid(below) && above == entt::null;
		};
		entt::entity below = end;
		for (uint32_t i = count; i-- > 0; below = parts[i])
			if (!hangs(below, parts[i]))
				return false;
		for (int32_t i = root.Number; i >= 0; i = body.Holders[i].Above)
		{
			if (!hangs(below, body.Holders[i].Entity))
				return false;
			below = body.Holders[i].Entity;
		}
		return hangs(below, entt::null);
	}

	int32_t BodySystem::World::AddHolder(Body& body, entt::entity entity)
	{
		if (entity == entt::null)
			return -1;
		for (size_t i = 0; i < body.Holders.size(); ++i)
			if (body.Holders[i].Entity == entity)
				return static_cast<int32_t>(i);
		Holder holder;
		holder.Entity = entity;
		holder.Above = AddHolder(body, Level.GetParent(Entity(entity, &Level)));
		body.Holders.push_back(holder);
		return static_cast<int32_t>(body.Holders.size()) - 1;
	}

	bool BodySystem::World::MeasureRoot(Body& body, entt::entity end, uint32_t wanted, uint32_t most, std::vector<entt::entity>& parts, Root& root)
	{
		for (Entity above = Level.GetParent(Entity(end, &Level)); above && static_cast<entt::entity>(above) != body.Entity && (wanted == 0 || parts.size() < wanted); above = above.GetParent())
			parts.push_back(above);
		std::reverse(parts.begin(), parts.end());
		if (parts.empty() || parts.size() > most)
			return false;
		const entt::registry& registry = Level.GetRegistry();
		const entt::entity above = Level.GetParent(Entity(parts.front(), &Level));
		glm::mat4 built(1.0f);
		for (Entity one(above, &Level); one && static_cast<entt::entity>(one) != body.Entity; one = one.GetParent())
		{
			const auto& local = registry.get<TransformComponent>(one);
			built = local.GetTransform() * built;
			root.BuiltTurn = glm::normalize(local.Rotation * root.BuiltTurn);
			root.BuiltSize *= (std::abs(local.Scale.x) + std::abs(local.Scale.y) + std::abs(local.Scale.z)) / 3.0f;
		}
		root.Unbuilt = glm::inverse(built);
		root.Number = AddHolder(body, above);
		return true;
	}

	bool BodySystem::World::MeasureNeck(Body& body, Neck& neck)
	{
		const entt::registry& registry = Level.GetRegistry();
		const NeckComponent& wish = registry.get<NeckComponent>(neck.Head);
		std::vector<entt::entity> parts;
		if (!MeasureRoot(body, neck.Head, wish.Parts, NeckSolver::MostParts, parts, neck.From))
			return false;
		neck.Count = static_cast<uint32_t>(parts.size());
		glm::mat4 matrix = glm::inverse(neck.From.Unbuilt);
		glm::quat turn = neck.From.BuiltTurn;
		std::array<glm::vec3, NeckSolver::MostParts + 1> points;
		for (uint32_t i = 0; i <= neck.Count; ++i)
		{
			const auto& local = registry.get<TransformComponent>(i < neck.Count ? parts[i] : neck.Head);
			matrix = matrix * local.GetTransform();
			turn = glm::normalize(turn * local.Rotation);
			points[i] = matrix[3];
			if (i == neck.Count)
				break;
			neck.Bones[i] = parts[i];
			neck.BuiltTurns[i] = turn;
		}
		neck.BuiltHead = turn;
		neck.First = points[0];
		neck.BuiltPlace = points[neck.Count];
		neck.Solver = NeckSolver(points.data(), neck.Count + 1);
		ReadFace(neck, wish);
		return true;
	}

	void BodySystem::World::ReadFace(Neck& neck, const NeckComponent& wish) const
	{
		neck.GivenFace = wish.Face;
		neck.Face = glm::length(wish.Face) > 1e-4f ? glm::normalize(neck.BuiltHead * wish.Face) : BuiltAhead;
		neck.Unface = glm::conjugate(Look(neck.Face, std::abs(neck.Face.y) < 0.95f ? BuiltUp : BuiltAhead));
	}

	bool BodySystem::World::MeasureArm(Body& body, Arm& arm)
	{
		const entt::registry& registry = Level.GetRegistry();
		const ArmComponent& wish = registry.get<ArmComponent>(arm.Entity);
		std::vector<entt::entity> parts;
		if (!MeasureRoot(body, arm.Entity, wish.Parts, LegSolver::MostParts, parts, arm.From))
			return false;
		arm.Count = static_cast<uint32_t>(parts.size());
		glm::mat4 matrix = glm::inverse(arm.From.Unbuilt);
		glm::quat turn = arm.From.BuiltTurn;
		std::array<glm::vec3, LegSolver::MostParts + 1> points;
		for (uint32_t i = 0; i <= arm.Count; ++i)
		{
			const auto& local = registry.get<TransformComponent>(i < arm.Count ? parts[i] : arm.Entity);
			matrix = matrix * local.GetTransform();
			turn = glm::normalize(turn * local.Rotation);
			points[i] = matrix[3];
			if (i == arm.Count)
				break;
			arm.Parts[i] = parts[i];
			arm.BuiltTurns[i] = turn;
		}
		arm.BuiltHand = turn;
		arm.BuiltLocal = registry.get<TransformComponent>(arm.Entity).Position;
		arm.Shoulder = points[0];
		arm.BuiltPlace = points[arm.Count];
		arm.HandSize = glm::length(glm::vec3(matrix[1]));
		arm.Solver = LegSolver(points.data(), arm.Count + 1, BuiltUp, false);
		arm.Bones.Find(Level, arm.Entity);
		arm.Bend.fill(0.0f);
		ReadPalm(arm, wish);
		return true;
	}

	// Where the fingers and the palm are, as the hand sees them
	void BodySystem::World::ReadPalm(Arm& arm, const ArmComponent& wish) const
	{
		arm.GivenPalm = wish.Palm;
		arm.GivenThickness = wish.Thickness;
		const glm::quat toHand = glm::conjugate(arm.BuiltHand);
		// A hand without fingers points the way the lower arm does.
		const glm::vec3 last = NormalOr(arm.BuiltTurns[arm.Count - 1] * arm.BuiltLocal, NormalOr(arm.BuiltPlace - arm.Shoulder, BuiltUp));
		arm.Way = NormalOr(arm.Bones.GuessWay(), toHand * last);
		const auto sideOf = [](const glm::vec3& way) { return glm::normalize(glm::cross(way, std::abs(way.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f))); };
		if (glm::length(wish.Palm) > 1e-4f)
		{
			arm.Palm = glm::normalize(wish.Palm);
			arm.Way = NormalOr(Across(arm.Way, arm.Palm), sideOf(arm.Palm));
		}
		else
		{
			// Fingers bend towards the palm. Those that are straight don't say anything, but most palms look down.
			glm::vec3 palm = Across(arm.Bones.GuessPalm(), arm.Way);
			for (const glm::vec3& other : { glm::vec3(0.0f, -1.0f, 0.0f), BuiltAhead })
				if (glm::length(palm) < 0.1f)
					palm = Across(toHand * other, arm.Way);
			arm.Palm = NormalOr(palm, sideOf(arm.Way));
		}
		arm.Bones.SetPalm(arm.Palm);

		float knuckles = 0.0f, tips = 0.0f;
		for (uint32_t i = 0; i < arm.Bones.GetCount(); ++i)
		{
			knuckles += glm::dot(arm.Bones.GetKnuckle(i), arm.Way) / arm.Bones.GetCount();
			tips = std::max(tips, glm::dot(arm.Bones.GetTip(i), arm.Way));
		}
		arm.HandLength = tips > 0.0f ? tips : 0.12f * arm.Solver.GetLength() / arm.HandSize;
		arm.Thickness = wish.Thickness > 0.0f ? wish.Thickness / arm.HandSize : 0.12f * arm.HandLength;
		arm.Middle = arm.Way * (tips > 0.0f ? 0.7f * std::max(knuckles, 0.0f) : 0.0f) + arm.Palm * arm.Thickness;
	}

	void BodySystem::World::MeasureSoft(Body& body, Soft& soft)
	{
		const entt::registry& registry = Level.GetRegistry();
		soft.Built = registry.get<TransformComponent>(soft.Bone);
		const entt::entity above = Level.GetParent(Entity(soft.Bone, &Level));
		soft.Above = AddHolder(body, above);
		glm::quat turn = Straight; // Of what it hangs from, seen from the body
		for (Entity one(above, &Level); one && static_cast<entt::entity>(one) != body.Entity; one = one.GetParent())
			turn = glm::normalize(registry.get<TransformComponent>(one).Rotation * turn);
		soft.BuiltDown = glm::conjugate(turn) * glm::vec3(0.0f, -1.0f, 0.0f);
	}

	void BodySystem::World::PutInOrder(Body& body)
	{
		// Only what still carries something
		std::vector<Holder> before = std::move(body.Holders);
		body.Holders.clear();
		const auto keep = [&](int32_t number) { return AddHolder(body, number >= 0 ? before[number].Entity : entt::entity(entt::null)); };
		for (Neck& neck : body.Necks)
			neck.From.Number = keep(neck.From.Number);
		for (Arm& arm : body.Arms)
			arm.From.Number = keep(arm.From.Number);
		for (Soft& soft : body.Softs)
			soft.Above = keep(soft.Above);
		// Their places in that list are new, so nothing may be left out in the next picture.
		for (Neck& neck : body.Necks)
			neck.IsPosed = false;
		for (Soft& soft : body.Softs)
			soft.IsAsleep = false;
		body.Self = -1;
		for (size_t i = 0; i < body.Holders.size(); ++i)
			if (body.Holders[i].Entity == body.Entity)
				body.Self = static_cast<int32_t>(i);

		const auto levelOf = [&](int32_t number) { uint32_t level = 0; for (; number >= 0; number = body.Holders[number].Above) ++level; return level; };
		const auto armOf = [&](int32_t number)
		{
			for (; number >= 0; number = body.Holders[number].Above)
				for (size_t i = 0; i < body.Arms.size(); ++i)
				{
					const Arm& arm = body.Arms[i];
					if (arm.Entity == body.Holders[number].Entity || std::find(arm.Parts.begin(), arm.Parts.begin() + arm.Count, body.Holders[number].Entity) != arm.Parts.begin() + arm.Count)
						return static_cast<int32_t>(i);
				}
			return -1;
		};
		body.Order.clear();
		const auto add = [&](Part kind, uint32_t number, int32_t holder) { body.Order.push_back({ levelOf(holder), kind, number, armOf(holder) }); };
		for (uint32_t i = 0; i < body.Softs.size(); ++i)
			add(Part::Soft, i, body.Softs[i].Above);
		for (uint32_t i = 0; i < body.Necks.size(); ++i)
			add(Part::Neck, i, body.Necks[i].From.Number);
		for (uint32_t i = 0; i < body.Arms.size(); ++i)
			add(Part::Arm, i, body.Arms[i].From.Number);
		std::stable_sort(body.Order.begin(), body.Order.end(), [](const Task& a, const Task& b) { return a.Level != b.Level ? a.Level < b.Level : a.Kind < b.Kind; });
	}

	// Where a holder is in this picture. What stands above it is only worked out once, and only if it has moved.
	const Holder& BodySystem::World::Follow(Body& body, int32_t number) const
	{
		static const Holder nothing;
		if (number < 0)
			return nothing;
		Holder& holder = body.Holders[number];
		if (holder.Picture == body.Picture)
			return holder;
		const Holder& above = Follow(body, holder.Above);
		const TransformComponent& local = Level.GetRegistry().get<TransformComponent>(holder.Entity);
		if (holder.Version == 0 || local != holder.Last || above.Version != holder.VersionAbove)
		{
			holder.Last = local;
			holder.VersionAbove = above.Version;
			++holder.Version;
			holder.Matrix = holder.Above >= 0 ? above.Matrix * local.GetTransform() : local.GetTransform();
			holder.Turn = glm::normalize(above.Turn * local.Rotation);
			holder.Size = above.Size * (std::abs(local.Scale.x) + std::abs(local.Scale.y) + std::abs(local.Scale.z)) / 3.0f;
		}
		holder.Picture = body.Picture;
		return holder;
	}

	// The world matrix of any object, multiplied in the same order as the renderer does it
	glm::mat4 BodySystem::World::MatrixOf(entt::entity entity) const
	{
		const entt::registry& registry = Level.GetRegistry();
		const auto* local = registry.try_get<TransformComponent>(entity);
		const auto* link = registry.try_get<HierarchyComponent>(entity);
		const glm::mat4 own = local ? local->GetTransform() : glm::mat4(1.0f);
		return link && registry.valid(link->Parent) ? MatrixOf(link->Parent) * own : own;
	}

	// What a line or a ball meets first that isn't part of this body
	RaycastHit BodySystem::World::Cast(Body& body, const glm::vec3& from, const glm::vec3& to, uint16_t mask, float radius) const
	{
		if (!Physics || !(glm::distance(from, to) > 1e-5f))
			return {};
		++body.Looks;
		const RaycastHit hit = radius > 0.0f ? Physics->SweepSphere(from, to, radius, mask, body.Entity) : Physics->Raycast(from, to, mask, body.Entity);
		// A leg with muscles is a body of its own, but it still belongs to it.
		const entt::registry& registry = Level.GetRegistry();
		for (entt::entity one = hit.Entity; registry.valid(one);)
		{
			if (one == body.Entity)
				return {};
			const auto* link = registry.try_get<HierarchyComponent>(one);
			one = link ? link->Parent : entt::entity(entt::null);
		}
		return hit;
	}

	// Which way is up for a head: away from the ground, or, on a wall, the way its body has it
	glm::vec3 BodySystem::World::UpFor(const glm::quat& trunk) const
	{
		const glm::vec3 own = trunk * BuiltUp;
		return NormalOr(glm::mix(own, Up, glm::smoothstep(0.5f, 0.85f, glm::dot(own, Up))), own);
	}

	// ------------------------------------------------------------------
	// Necks

	static float GlideTimeOf(float length, const NeckComponent& wish)
	{
		return std::max(wish.GlideTime > 0.0f ? wish.GlideTime : 0.25f * std::sqrt(length), 0.03f);
	}

	// What the game wants, where that is now. This looks at other objects, so it comes before anything bends.
	void BodySystem::World::Ask(Body& body, Neck& neck, float seconds)
	{
		entt::registry& registry = Level.GetRegistry();
		const NeckComponent& wish = registry.get<NeckComponent>(neck.Head);
		NeckWish asked;
		asked.Stillness = body.IsLimp ? 0.0f : glm::clamp(wish.Stillness, 0.0f, 1.0f);
		asked.Roll = body.IsLimp ? 0.0f : wish.Roll;
		asked.HasTarget = wish.Looks && !body.IsLimp;
		if (asked.HasTarget)
		{
			glm::mat4 matrix(1.0f);
			if (wish.LookAtUUID != 0)
			{
				const entt::entity other = Level.FindEntityByUUID(wish.LookAtUUID);
				asked.HasTarget = registry.valid(other) && registry.all_of<TransformComponent>(other);
				if (asked.HasTarget)
					matrix = MatrixOf(other);
			}
			asked.Number = wish.LookAtUUID;
			asked.Target = matrix * glm::vec4(wish.LookAt, 1.0f);
			asked.From = NormalOr(glm::mat3(matrix) * wish.LookFrom, glm::vec3(0.0f));
			asked.Reach = glm::clamp(wish.Reach, 0.0f, 1.0f);
			asked.Distance = wish.Distance;
			asked.HasTarget &= std::isfinite(glm::dot(asked.Target, glm::vec3(1.0f)));
		}
		if (!asked.HasTarget)
			asked.Number = 0, asked.Target = asked.From = glm::vec3(0.0f), asked.Reach = asked.Distance = 0.0f;
		if (asked == neck.Asked)
			return;
		const NeckWish& before = neck.Asked;
		if (neck.HasStarted)
		{
			// Something else to look at, or the same thing in another place. What only moves is followed.
			const bool isOther = asked.HasTarget != before.HasTarget || asked.Number != before.Number;
			const bool jumps = isOther || std::abs(asked.Reach - before.Reach) > 0.03f || std::abs(asked.Distance - before.Distance) * neck.Size > 0.03f * neck.Length
				|| glm::distance(asked.From, before.From) > 0.2f || glm::distance(asked.Target, before.Target) > 0.05f * neck.Length + 10.0f * seconds;
			neck.TurnsNow |= isOther;
			neck.EasesNow |= jumps;
			neck.IsAsked |= jumps;
		}
		neck.Asked = asked;
		neck.IsPosed = false;
	}

	// Where the head would like to be when its neck begins there and the body is there. The last value says how much
	// of that is up to what it looks at: 0 if that is out of reach.
	glm::vec3 BodySystem::World::GetWanted(const Neck& neck, const glm::vec3& joint, const glm::vec3& usual, float* reaches) const
	{
		const NeckWish& asked = neck.Asked;
		glm::vec3 place = usual;
		if (asked.HasTarget && asked.Reach > 0.0f)
		{
			// It comes from the side where it is, but rather from in front than from above. That is how one looks at things.
			glm::vec3 side = asked.From;
			if (side == glm::vec3(0.0f))
			{
				side = usual - asked.Target;
				side = NormalOr(side - neck.Up * (0.6f * glm::dot(side, neck.Up)), -neck.Ahead);
			}
			const float distance = asked.Distance > 0.0f ? asked.Distance * neck.Size : 2.0f * neck.HeadSize;
			place = glm::mix(place, asked.Target + side * distance, asked.Reach);
		}
		const glm::vec3 way = place - joint;
		const float away = glm::length(way) / neck.Length;
		if (reaches)
			*reaches = asked.Reach * (1.0f - glm::smoothstep(0.85f, 1.0f, away));
		const float least = std::min(0.35f, 0.9f * glm::distance(usual, joint) / neck.Length); // Any closer, and the neck would be all knots.
		if (away < least)
			return joint + NormalOr(way, NormalOr(usual - joint, neck.Ahead)) * (least * neck.Length);
		// A neck that is stretched out can't make up for anything.
		return joint + AtMost(way, (asked.Stillness > 0.0f ? 0.88f : 1.0f) * neck.Length);
	}

	// How the head has to be turned to look at its target from there, compared to how it was built
	glm::quat BodySystem::World::Facing(Neck& neck, const glm::vec3& place) const
	{
		const glm::vec3 across = neck.Asked.Target - place;
		if (glm::length(across) > 0.01f * neck.Length)
			neck.Way = glm::normalize(across);
		glm::vec3 top = Across(neck.Up, neck.Way);
		const float level = glm::length(top);
		if (level < 0.17f) // Straight up or down, its top goes on pointing where it did.
		{
			const glm::vec3 last = NormalOr(Across(neck.Top, neck.Way), NormalOr(Across(neck.Ahead, neck.Way), BuiltUp));
			top = glm::mix(last, NormalOr(top, last), glm::smoothstep(0.05f, 0.17f, level));
		}
		neck.Top = NormalOr(top, neck.Top);
		return glm::normalize(Look(neck.Way, neck.Top) * neck.Unface);
	}

	void BodySystem::World::Pose(Body& body, Neck& neck, float seconds) const
	{
		entt::registry& registry = Level.GetRegistry();
		const NeckComponent& wish = registry.get<NeckComponent>(neck.Head);
		const NeckWish& asked = neck.Asked;
		TransformComponent& head = registry.get<TransformComponent>(neck.Head);
		const Holder& holder = Follow(body, neck.From.Number);
		if (wish.Face != neck.GivenFace)
		{
			ReadFace(neck, wish);
			neck.IsPosed = false;
		}
		const float held = neck.Rides || asked.Stillness <= 0.0f ? 0.0f : 1.0f;
		const bool isGoing = neck.Move.IsGoing() || neck.Turn.IsGoing() || neck.Twist.IsGoing() || neck.Ease.IsGoing() || neck.TurnsNow || neck.HasWalls || neck.Held != held;
		bool isUntouched = neck.IsPosed && !isGoing && holder.Version == neck.Version && head == neck.PosedHead;
		for (uint32_t i = 0; isUntouched && i < neck.Count; ++i)
			isUntouched = registry.get<TransformComponent>(neck.Bones[i]).Rotation == neck.Posed[i];
		if (isUntouched)
		{
			neck.Middle.Start(neck.Usual);
			neck.Pace = neck.StillSpeed = neck.Spin = glm::vec3(0.0f);
			neck.Yaw = neck.RollSpeed = 0.0f;
			return;
		}

		// Where the trunk has taken it
		neck.Size = holder.Size / neck.From.BuiltSize;
		neck.Length = neck.Solver.GetLength() * neck.Size;
		neck.HeadSize = wish.HeadSize > 0.0f ? wish.HeadSize * neck.Size : 0.07f * neck.Length;
		const glm::quat trunk = glm::normalize(holder.Turn * glm::conjugate(neck.From.BuiltTurn));
		const glm::mat4 carry = holder.Matrix * neck.From.Unbuilt;
		const glm::vec3 usualBefore = neck.Usual, aheadBefore = neck.Ahead, jointBefore = neck.Joint;
		neck.Joint = carry * glm::vec4(neck.First, 1.0f);
		neck.Usual = carry * glm::vec4(neck.BuiltPlace, 1.0f);
		neck.Up = UpFor(trunk);
		neck.Ahead = NormalOr(Across(trunk * BuiltAhead, neck.Up), trunk * BuiltAhead);
		const float usualTime = GlideTimeOf(neck.Length, wish);
		// Somebody has put it somewhere else: there it starts again, above its body. It knows no other place that is free.
		const bool isNew = !neck.HasStarted || glm::distance(neck.Usual, usualBefore) > std::max(neck.Length, 80.0f * seconds);
		const glm::vec3 wanted = GetWanted(neck, neck.Joint, neck.Usual);
		if (isNew)
		{
			neck.HasStarted = true;
			neck.Spot = Settled(neck.Joint + AtMost(neck.Usual - neck.Joint, (asked.Stillness > 0.0f ? 0.88f : 1.0f) * neck.Length));
			neck.Level = neck.Ahead;
			neck.Gaze = Look(neck.Ahead, neck.Up);
			neck.Top = neck.Gaze * BuiltUp;
			neck.Way = neck.Gaze * neck.Face;
			neck.Move.Stop();
			neck.Turn.Stop();
			neck.Twist.Stop();
			neck.Ease.Stop();
			neck.TurnsNow = false;
			neck.Riding = neck.Spot;
			neck.IsAsked = neck.EasesNow = asked.Reach > 0.0f;
			neck.Held = held;
			neck.Middle.Start(neck.Usual);
			neck.Pace = neck.StillSpeed = neck.Spin = glm::vec3(0.0f);
			neck.Yaw = neck.RollSpeed = 0.0f;
			neck.Walls.fill(Wall());
			neck.HasWalls = false;
		}
		else if (seconds > 0.0f)
		{
			const float time = glm::clamp(0.6f * std::sqrt(neck.Length), 0.15f, 2.0f);
			neck.Middle.Follow(neck.Usual, seconds, time);
			neck.Pace += ((neck.Joint - jointBefore) / seconds - neck.Pace) * Fades(seconds, 0.25f * time);
			neck.Yaw += (std::atan2(glm::dot(glm::cross(aheadBefore, neck.Ahead), neck.Up), glm::dot(aheadBefore, neck.Ahead)) / seconds - neck.Yaw) * Fades(seconds, 0.5f * time);
		}

		// The place: held in the world, or going along with the body, or something between the two
		neck.Held = held > neck.Held ? std::min(neck.Held + seconds / usualTime, held) : std::max(neck.Held - seconds / usualTime, held);
		const float share = Smooth(neck.Held) * asked.Stillness;
		if (neck.EasesNow)
			neck.Ease = Glide{ neck.Riding - wanted, glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f), 0.0f, usualTime };
		neck.EasesNow = false;
		neck.Ease.Advance(seconds);
		neck.Move.Advance(seconds);
		neck.Riding = wanted + neck.Ease.GetAway();
		glm::vec3 still = neck.Spot + neck.Move.GetAway();
		glm::vec3 place = share >= 1.0f ? still : share <= 0.0f ? neck.Riding : glm::mix(neck.Riding, still, share);
		if (const Wall& wall = neck.Walls[neck.Count]; share < 1.0f && wall.IsKnown) // Nobody has looked whether that way is free.
			place += wall.Normal * std::max(wall.Height - wall.Give - glm::dot(wall.Normal, place), 0.0f);
		const float away = glm::distance(place, neck.Joint) / neck.Length;
		if (away > 0.95f) // As far as it goes. From here on, the body drags the head along.
			place = neck.Joint + (place - neck.Joint) * ((asked.Stillness > 0.0f ? Limited(away, 0.95f, 0.985f) : std::min(away, 1.0f)) / away);

		// The look: at the target, or ahead
		glm::quat look;
		if (asked.HasTarget)
			look = Facing(neck, place);
		else
		{
			const glm::quat level = Look(neck.Ahead, neck.Up), rides = asked.Stillness >= 1.0f ? level : glm::normalize(glm::slerp(trunk, level, asked.Stillness));
			look = share >= 1.0f ? neck.Gaze : share <= 0.0f ? rides : glm::normalize(glm::slerp(rides, neck.Gaze, share));
			neck.Way = look * neck.Face;
			neck.Top = look * BuiltUp;
		}
		if (!isNew && (neck.TurnsNow || glm::length(AsVector(look * glm::conjugate(neck.Wanted))) > 0.02f + 4.0f * seconds))
		{
			const glm::vec3 off = AsVector(neck.Base * glm::conjugate(look));
			const float time = wish.GlideTime > 0.0f ? usualTime : neck.TurnTime > 0.0f ? neck.TurnTime : usualTime * glm::clamp(std::sqrt(glm::length(off) / 0.8f), 0.5f, 2.2f);
			neck.Turn = Glide{ glm::vec3(0.0f), glm::vec3(0.0f), off, neck.Spin, 0.0f, time };
		}
		neck.TurnsNow = false;
		neck.TurnTime = 0.0f;
		neck.Wanted = look;
		neck.Turn.Advance(seconds);
		const glm::quat base = neck.Turn.IsGoing() ? glm::normalize(Rotated(neck.Turn.GetTurned()) * look) : look;

		// The roll has a glide of its own. So it goes the way round that it was asked for, also when that is half a turn.
		if (isNew)
			neck.Roll = neck.GivenRoll = asked.Roll;
		else if (std::abs(asked.Roll - neck.GivenRoll) > 0.02f + 4.0f * seconds)
		{
			const float off = neck.Roll - asked.Roll;
			neck.Twist = Glide{ { off, 0.0f, 0.0f }, { neck.RollSpeed, 0.0f, 0.0f }, glm::vec3(0.0f), glm::vec3(0.0f), 0.0f, wish.GlideTime > 0.0f ? usualTime : usualTime * glm::clamp(std::sqrt(std::abs(off) / 0.8f), 0.5f, 2.5f) };
		}
		neck.GivenRoll = asked.Roll;
		neck.Twist.Advance(seconds);
		const float roll = asked.Roll + neck.Twist.GetAway().x;
		const glm::quat turn = roll != 0.0f ? glm::normalize(glm::angleAxis(roll, base * neck.Face) * base) : base;

		// Those joints that are closest to a wall
		std::array<NeckSolver::Wall, NeckSolver::MostWalls> walls;
		uint32_t wallCount = 0;
		if (neck.HasWalls)
		{
			neck.HasWalls = false;
			std::array<std::pair<float, uint32_t>, NeckSolver::MostParts> close;
			uint32_t closeCount = 0;
			for (uint32_t joint = 1; joint <= neck.Count; ++joint)
			{
				Wall& wall = neck.Walls[joint];
				if (!wall.IsKnown)
					continue;
				const float height = glm::dot(wall.Normal, joint < neck.Count ? neck.Joint + neck.Pose.Points[joint] : place);
				if (wall.IsThere)
					wall.Give *= 1.0f - Fades(seconds, 0.12f);
				else
				{
					wall.Give += 4.0f * neck.HeadSize * seconds;
					if (height > wall.Height - wall.Give + 0.1f * neck.HeadSize || wall.Give > 4.0f * neck.HeadSize)
					{
						wall = Wall();
						continue;
					}
				}
				neck.HasWalls = true;
				if (joint < neck.Count)
					close[closeCount++] = { height - wall.Height + wall.Give, joint };
			}
			std::sort(close.begin(), close.begin() + closeCount);
			for (; wallCount < std::min(closeCount, NeckSolver::MostWalls); ++wallCount)
			{
				const uint32_t joint = close[wallCount].second;
				const Wall& wall = neck.Walls[joint];
				walls[wallCount] = { joint, wall.Normal, wall.Height - wall.Give - glm::dot(wall.Normal, neck.Joint) };
			}
		}

		// The bones between the trunk and the head
		const glm::vec3 end = place - neck.Joint;
		if (asked.Stillness <= 0.0f && !asked.HasTarget && turn == trunk && !neck.Ease.IsGoing())
		{
			neck.Pose.Turns.fill(trunk); // Just as it was built
			neck.Solver.Solve(trunk, turn, end, neck.Size, neck.Pose, nullptr, 0, 0);
		}
		else
		{
			if (isNew)
				neck.Solver.Start(trunk, turn, neck.Pose);
			float off = neck.Solver.Solve(trunk, turn, end, neck.Size, neck.Pose, walls.data(), wallCount, isNew ? 12 : 2);
			for (int more = 0; more < 4 && off > 2e-4f * neck.Length; ++more)
				off = neck.Solver.Solve(trunk, turn, end, neck.Size, neck.Pose, walls.data(), wallCount, 3);
			if (wallCount > 0 && !(off < 0.005f * neck.Length))
			{
				// It can't get around them. The head counts more than they do.
				for (uint32_t i = 0; i < wallCount; ++i)
					neck.Walls[walls[i].Joint].Give += 0.02f * neck.Length;
				off = neck.Solver.Solve(trunk, turn, end, neck.Size, neck.Pose, nullptr, 0, 8);
			}
			if (!(off < 0.02f * neck.Length))
			{
				neck.Solver.Start(trunk, turn, neck.Pose);
				neck.Solver.Solve(trunk, turn, end, neck.Size, neck.Pose, nullptr, 0, 16);
			}
			// Twisted too far, it takes the other way round: the head turns once around itself, and is where it was.
			const float winding = glm::length(neck.Pose.Winding);
			if (winding > 1.35f * Pi && !neck.Turn.IsGoing() && !neck.Twist.IsGoing())
				neck.Turn = Glide{ glm::vec3(0.0f), glm::vec3(0.0f), neck.Pose.Winding * (2.0f * Pi / winding), glm::vec3(0.0f), 0.0f, 2.5f * usualTime };
		}

		glm::mat4 matrix = holder.Matrix;
		glm::quat above = holder.Turn;
		for (uint32_t i = 0; i < neck.Count; ++i)
		{
			TransformComponent& bone = registry.get<TransformComponent>(neck.Bones[i]);
			const glm::quat now = glm::normalize(neck.Pose.Turns[i] * neck.BuiltTurns[i]);
			bone.Rotation = neck.Posed[i] = glm::normalize(glm::conjugate(above) * now);
			matrix = matrix * bone.GetTransform();
			above = now;
		}
		PutExactly(matrix, place, glm::normalize(turn * neck.BuiltHead), head);

		if (away > 0.95f && share >= 1.0f)
			still = place; // The next glide begins where it has been dragged to.
		if (seconds > 0.0f && !isNew)
		{
			neck.StillSpeed = (still - neck.Still) / seconds;
			neck.Spin = AsVector(base * glm::conjugate(neck.Base)) / seconds;
			neck.RollSpeed = (roll - neck.Roll) / seconds;
		}
		neck.Still = still;
		neck.Place = place;
		neck.Base = base;
		neck.Roll = roll;
		neck.Version = holder.Version;
		neck.PosedHead = head;
		neck.IsPosed = true;
	}

	// Whether the head has to go somewhere else
	void BodySystem::World::Think(Body& body, Neck& neck, float seconds)
	{
		if (!neck.HasStarted)
			return;
		const NeckComponent& wish = Level.GetRegistry().get<NeckComponent>(neck.Head);
		const NeckWish& asked = neck.Asked;
		LookForWalls(body, neck, wish.GroundMask);

		const float usualTime = GlideTimeOf(neck.Length, wish), slackOfBody = std::max(wish.Slack, 0.0f) * neck.Length;
		// How fast it goes on the whole, but not if it has just stopped
		const glm::vec3 drift = neck.Middle.Speed * glm::clamp(glm::dot(neck.Pace, neck.Middle.Speed) / std::max(glm::dot(neck.Middle.Speed, neck.Middle.Speed), 1e-8f), 0.0f, 1.0f);
		const float speed = glm::length(drift);
		const bool wasRiding = neck.Rides;
		// Someone who runs can't keep the head still. It would have to leave again as soon as it arrives.
		neck.Rides = asked.Stillness <= 0.0f || speed * usualTime > (wasRiding ? 2.5f : 4.0f) * slackOfBody;
		if (neck.Rides)
		{
			neck.IsAsked = false;
			neck.StillFor = 0.0f;
			return;
		}
		const bool isGoing = neck.Move.IsGoing();
		neck.StillFor = isGoing ? 0.0f : neck.StillFor + seconds;
		neck.Waits = std::max(neck.Waits - seconds, 0.0f);
		neck.StrainedFor = neck.Pose.Strain > 3.0f / std::sqrt(static_cast<float>(neck.Count)) ? neck.StrainedFor + seconds : 0.0f;

		// What it reaches for doesn't move with the body, and it should get close to that.
		const float left = isGoing ? neck.Move.Duration - neck.Move.Time : 0.0f;
		float reaches = 0.0f;
		const glm::vec3 wanted = GetWanted(neck, neck.Joint + drift * left, neck.Middle.Place + drift * left, &reaches);
		const float slack = slackOfBody * glm::mix(1.0f, 0.2f, reaches);
		const float off = glm::distance(neck.Spot, wanted);
		const float stretched = glm::distance(neck.Spot, neck.Joint + drift * left) / neck.Length;
		const bool looksAway = !asked.HasTarget && glm::dot(neck.Level, neck.Ahead) < 0.77f && neck.StillFor > 0.1f;
		const bool isTold = wasRiding || (neck.IsAsked && off > 0.1f * slack);
		neck.IsAsked = false;
		if (!isTold)
		{
			if (isGoing ? neck.Move.Time < 0.1f || (off < 1.6f * slack && stretched < 0.97f) : off < slack && stretched < 0.95f && !looksAway && (neck.StrainedFor < 0.4f || off < 0.3f * slack))
				return;
			if (neck.Waits > 0.0f)
				return;
		}

		// A bit ahead of the body, so that it can be still for as long as possible
		const glm::vec3 lead = drift * usualTime + AtMost(drift * 2.5f, 0.8f * slack), joint = neck.Joint + drift * usualTime;
		glm::vec3 spot = GetWanted(neck, joint, neck.Middle.Place + lead);
		spot = Settled(FindSpot(body, neck, spot, joint, wish.GroundMask));
		neck.StrainedFor = 0.0f;
		if (!wasRiding && !looksAway && glm::distance(spot, neck.Spot) < 0.1f * slack)
		{
			neck.Waits = 0.25f; // Something is in the way.
			return;
		}
		const float way = glm::distance(spot, neck.Still);
		const float time = wish.GlideTime > 0.0f ? usualTime : usualTime * glm::clamp(std::sqrt(way / (1.6f * std::max(slackOfBody, 0.05f * neck.Length))), 0.6f, 2.2f);
		neck.Spot = spot;
		if (wasRiding)
			neck.Move.Stop(); // It gets there by letting go of the body.
		else
			neck.Move = Glide{ neck.Still - spot, neck.StillSpeed, glm::vec3(0.0f), glm::vec3(0.0f), 0.0f, time };
		neck.Level = glm::angleAxis(neck.Yaw * time + glm::clamp(neck.Yaw, -0.35f, 0.35f), neck.Up) * neck.Ahead;
		neck.Gaze = Look(neck.Level, neck.Up);
		if (!asked.HasTarget)
		{
			neck.TurnsNow = true;
			neck.TurnTime = time;
		}
	}

	// The way there has to be free. If it isn't, the head slides along what is in the way.
	glm::vec3 BodySystem::World::FindSpot(Body& body, const Neck& neck, const glm::vec3& wanted, const glm::vec3& joint, uint16_t mask) const
	{
		glm::vec3 from = neck.Place, spot = joint + AtMost(wanted - joint, 0.88f * neck.Length);
		const float margin = 0.05f * neck.HeadSize;
		if (const Wall& wall = neck.Walls[neck.Count]; wall.IsThere) // Something has come too close. What a ball is in doesn't stop it.
			from += wall.Normal * std::max(wall.Height + margin - glm::dot(wall.Normal, from), 0.0f);
		for (int round = 0; round < 3; ++round)
		{
			const RaycastHit hit = Cast(body, from, spot, mask, neck.HeadSize);
			if (!hit)
				break;
			from += NormalOr(spot - from, glm::vec3(0.0f)) * std::max(hit.Distance - margin, 0.0f);
			const glm::vec3 rest = spot - from;
			spot = round < 2 ? from + rest + hit.Normal * (margin - std::min(glm::dot(rest, hit.Normal), 0.0f)) : from;
		}
		return spot;
	}

	// Looks at a few joints at a time. What one of them has found is remembered, or else the neck would fall back
	// as soon as it has given way.
	void BodySystem::World::LookForWalls(Body& body, Neck& neck, uint16_t mask) const
	{
		if (!Physics)
			return;
		const uint32_t joints = neck.Count;
		for (uint32_t i = 0; i < std::min(joints, neck.Move.IsGoing() || neck.HasWalls ? 4u : 1u); ++i)
		{
			neck.NextWall = neck.NextWall % joints + 1;
			const uint32_t joint = neck.NextWall;
			const float thickness = (joint < joints ? 0.5f : 1.0f) * neck.HeadSize;
			Wall& wall = neck.Walls[joint];
			const glm::vec3 at = joint < joints ? neck.Joint + neck.Pose.Points[joint] : neck.Place, before = neck.Joint + neck.Pose.Points[joint - 1];
			RaycastHit hit;
			for (const Wall* known : { &wall, &neck.Walls[joint - 1], &neck.Walls[std::min(joint + 1, joints)] })
			{
				if (hit || !known->IsThere)
					continue;
				const glm::vec3 side = known->Normal;
				hit = Cast(body, at + side * (std::max(known->Height - glm::dot(side, at), 0.0f) + thickness), at - side * (2.5f * thickness), mask);
				if (hit && glm::dot(hit.Normal, side) < 0.5f)
					hit = {};
			}
			if (!hit)
				hit = Cast(body, before, at + NormalOr(at - before, glm::vec3(0.0f)) * thickness, mask, thickness);
			if (!hit)
			{
				wall.IsThere = false;
				continue;
			}
			// It starts from where the joint is now, and is then pushed to where it belongs.
			const float height = glm::dot(hit.Normal, hit.Point) + thickness, now = glm::dot(hit.Normal, at);
			const float clearance = wall.IsKnown ? glm::dot(wall.Normal, at) - wall.Height + wall.Give : 0.0f;
			wall.Give = wall.IsKnown ? height - now + clearance : std::max(height - now, 0.0f);
			wall.Normal = hit.Normal;
			wall.Height = height;
			wall.IsThere = wall.IsKnown = neck.HasWalls = true;
		}
	}

	// ------------------------------------------------------------------
	// Arms

	// How the hand has to be turned to lie on a surface, with its fingers along this way
	static glm::quat LayPalm(const Arm& arm, const glm::vec3& normal, const glm::vec3& along)
	{
		const glm::vec3 down = -normal;
		const glm::vec3 way = NormalOr(Across(along, down), NormalOr(glm::cross(down, std::abs(down.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f)), down));
		const glm::mat3 there(way, down, glm::cross(way, down)), here(arm.Way, arm.Palm, glm::cross(arm.Way, arm.Palm));
		return glm::normalize(glm::quat_cast(there * glm::transpose(here)));
	}

	// Where a free hand wanders, seen from the body. One that feels around without finding anything gropes far
	// through the air, but never behind its shoulder.
	static glm::vec3 GetDrift(const Arm& arm, ArmMode mode, float restless)
	{
		const float length = arm.Solver.GetLength();
		if (mode != ArmMode::Feels || restless <= 0.0f)
			return arm.BuiltPlace + arm.Drift.Get() * (0.08f * restless * length);
		const glm::vec3 usual = arm.BuiltPlace - arm.Shoulder, ahead = NormalOr(usual, -BuiltUp);
		glm::vec3 way = usual + arm.Drift.Get() * (0.4f * std::min(restless, 1.5f) * length);
		const float behind = 0.45f * length - glm::dot(way, ahead);
		if (behind > 0.0f)
			way += ahead * (behind - Limited(behind, 0.0f, 0.15f * length));
		const float away = std::max(glm::length(way) / length, 1e-3f);
		return arm.Shoulder + way * (Limited(away, 0.75f, 0.92f) / away);
	}

	// Where the hand should be, and how it should be turned. False: it is free.
	bool BodySystem::World::Belongs(const Arm& arm, glm::vec3& place, glm::quat& turn) const
	{
		if (arm.Does == Hand::Wanders)
			return false;
		const glm::mat4 matrix = arm.Holds != entt::null ? MatrixOf(arm.Holds) : glm::mat4(1.0f);
		const glm::vec3 point = matrix * glm::vec4(arm.Point, 1.0f);
		if (arm.HasNormal)
			turn = LayPalm(arm, NormalOr(glm::mat3(matrix) * arm.Normal, BuiltUp), glm::mat3(matrix) * arm.Along);
		else
		{
			const glm::vec3 along = NormalOr(point - arm.ShoulderAt, arm.Carry * arm.BuiltHand * arm.Way);
			turn = LayPalm(arm, -NormalOr(Across(arm.Carry * arm.BuiltHand * arm.Palm, along), glm::vec3(0.0f, -1.0f, 0.0f)), along);
		}
		place = point - turn * arm.Grasp * (arm.HandSize * arm.Size);
		return true;
	}

	// The game's wishes. What a hand holds may be gone, or be part of a body that has to be bent first.
	void BodySystem::World::Ask(Body& body, Arm& arm)
	{
		entt::registry& registry = Level.GetRegistry();
		const ArmComponent& wish = registry.get<ArmComponent>(arm.Entity);
		if (wish.Palm != arm.GivenPalm || wish.Thickness != arm.GivenThickness)
			ReadPalm(arm, wish);

		// The physics moves the limbs of whoever is limp. And a leg has to stand, whatever else it is asked for.
		const auto* leg = registry.valid(arm.Leg) ? registry.try_get<LegComponent>(arm.Leg) : nullptr;
		const auto* solid = registry.try_get<Rigidbody3DComponent>(arm.Parts[0]);
		const auto* flat = registry.try_get<RigidbodyComponent>(arm.Parts[0]);
		const bool isLoose = (solid && solid->Type == BodyType::Dynamic && solid->IsEnabled) || (flat && flat->BodyType == BodyType::Dynamic && flat->IsEnabled);
		const bool isLeg = leg && !leg->IsFree;
		if (isLeg && !isLoose && wish.Mode != ArmMode::Off && !arm.HasWarned)
		{
			arm.HasWarned = true;
			PIL_CORE_WARN("'{}' is asked to be an arm while its limb is a leg. The leg wins. Set LegComponent::IsFree to use it as an arm, and ArmMode::Off while it is a leg.", Entity(arm.Entity, &Level).Name());
		}
		const bool wasOff = arm.IsOff;
		arm.IsOff = isLoose || isLeg || wish.Mode == ArmMode::Off;
		if (arm.IsOff)
		{
			if (!wasOff)
			{
				LetGo(arm, wish.Restless);
				arm.Leaves = arm.IsLate = arm.IsTooShort = false;
				arm.Move.Stop();
				arm.WasBent.reset();
				arm.Push = arm.WantedPush = glm::vec3(0.0f);
				if (!isLoose && !isLeg && arm.HasStarted) // Its place is corrected in the last digits. A leg takes care of that itself.
					registry.get<TransformComponent>(arm.Entity).Position = arm.BuiltLocal;
			}
			return;
		}
		if (wasOff && arm.HasStarted) // It goes on from where the hand is, however its bones are bent.
		{
			arm.WasBent = std::make_shared<Handover>();
			arm.WasBent->Begin(registry, arm.Parts.data(), arm.Count, arm.Entity, &arm.Bones);
			arm.Since = 0.0f;
			arm.Leaves = true;
			arm.LeaveTime = 0.0f;
			arm.LeaveArch = glm::vec3(0.0f);
		}

		bool obeys = !body.IsLimp && (wish.Mode == ArmMode::Holds || wish.Mode == ArmMode::Reaches);
		entt::entity target = entt::null;
		if (obeys && wish.TargetUUID != 0)
		{
			target = Level.FindEntityByUUID(wish.TargetUUID);
			obeys = registry.valid(target) && registry.all_of<TransformComponent>(target);
		}
		if (obeys)
		{
			const bool isOther = arm.Does != Hand::Obeys || arm.Mode != wish.Mode || arm.Holds != target || arm.TargetNormal != wish.TargetNormal;
			if (isOther || arm.Target != wish.Target)
			{
				const float size = target != entt::null ? glm::length(glm::vec3(MatrixOf(target)[0])) : 1.0f;
				arm.Leaves |= isOther || glm::distance(arm.Target, wish.Target) * size > 0.05f * arm.Solver.GetLength() * arm.Size;
				arm.Does = Hand::Obeys;
				arm.Mode = wish.Mode;
				arm.Holds = target;
				arm.Point = arm.Target = wish.Target;
				arm.TargetNormal = wish.TargetNormal;
				arm.Grasp = wish.Mode == ArmMode::Reaches ? arm.Way * arm.HandLength + arm.Palm * (0.3f * arm.Thickness) : arm.Middle;
				if (isOther)
				{
					arm.HasNormal = glm::length(wish.TargetNormal) > 1e-4f;
					arm.Normal = NormalOr(wish.TargetNormal, BuiltUp);
					arm.Along = glm::vec3(0.0f); // Found when the shoulder is in its place
					arm.LeaveArch = glm::vec3(0.0f);
					arm.Fit.fill(0.12f);
				}
			}
		}
		else if (arm.Does == Hand::Obeys || (arm.Does == Hand::Touches && (wish.Mode != ArmMode::Feels || body.IsLimp)) || (arm.Holds != entt::null && !registry.valid(arm.Holds)))
			LetGo(arm, wish.Restless);

		arm.IsLate = false;
		for (entt::entity one = arm.Holds; !arm.IsLate && registry.valid(one);)
		{
			if (one == body.Entity)
				break;
			arm.IsLate = Places.count(one) > 0;
			const auto* link = registry.try_get<HierarchyComponent>(one);
			one = link ? link->Parent : entt::entity(entt::null);
		}
		body.HasLate |= arm.IsLate;
	}

	void BodySystem::World::LetGo(Arm& arm, float restless) const
	{
		const glm::vec3 up = -(arm.Turned * arm.Palm);
		arm.LeaveArch = arm.Does == Hand::Touches ? up * (0.5f * arm.HandLength * arm.HandSize * arm.Size) : glm::vec3(0.0f);
		arm.Does = Hand::Wanders;
		arm.Holds = entt::null;
		arm.Leaves = true;
		arm.LeaveTime = 0.0f;
		arm.Pause = arm.Luck.Roll(0.2f, 1.2f) / std::max(restless, 0.2f);
		arm.Best = {};
		arm.Looked = 0;
	}

	void BodySystem::World::Pose(Body& body, Arm& arm, float seconds) const
	{
		entt::registry& registry = Level.GetRegistry();
		const ArmComponent& wish = registry.get<ArmComponent>(arm.Entity);
		const Holder& holder = Follow(body, arm.From.Number);
		arm.Size = holder.Size / arm.From.BuiltSize;
		arm.Carry = glm::normalize(holder.Turn * glm::conjugate(arm.From.BuiltTurn));
		const glm::mat4 carry = holder.Matrix * arm.From.Unbuilt;
		const glm::vec3 shoulder = carry * glm::vec4(arm.Shoulder, 1.0f);
		const float length = arm.Solver.GetLength() * arm.Size, restless = body.IsLimp ? 0.0f : glm::clamp(wish.Restless, 0.0f, 4.0f);
		const bool isNew = !arm.HasStarted || glm::distance(shoulder, arm.ShoulderAt) > std::max(length, 80.0f * seconds);
		if (isNew)
			arm.ShoulderSpeed = glm::vec3(0.0f);
		else if (seconds > 0.0f)
			arm.ShoulderSpeed += ((shoulder - arm.ShoulderAt) / seconds - arm.ShoulderSpeed) * Fades(seconds, 0.15f);
		arm.ShoulderAt = shoulder;
		arm.Rest = carry * glm::vec4(arm.BuiltPlace, 1.0f);
		if (arm.IsOff)
		{
			Watch(holder, arm, seconds, isNew);
			return;
		}

		// Every hand wanders at its own pace, so no two of them ever keep step.
		const float slow = glm::clamp(std::sqrt(length), 0.5f, 2.5f);
		if (restless > 0.0f)
		{
			if (arm.Drift.Advance(isNew ? 100.0f : seconds))
				arm.Drift.Next(arm.Luck.Direction() * arm.Luck.Roll(0.3f, 1.0f), arm.Luck.Roll(0.8f, 2.0f) * slow, arm.Luck.Roll(0.0f, 1.2f));
			if (arm.DriftTurn.Advance(isNew ? 100.0f : seconds))
				arm.DriftTurn.Next(arm.Luck.Direction() * arm.Luck.Roll(0.2f, 1.0f), arm.Luck.Roll(0.6f, 1.6f) * slow, arm.Luck.Roll(0.0f, 1.0f));
			for (Wandering& curl : arm.Curl)
				if (curl.Advance(isNew ? 100.0f : seconds))
					curl.Next({ arm.Luck.Roll(-0.6f, 1.0f), arm.Luck.Roll(-0.6f, 1.0f), arm.Luck.Roll(-0.6f, 1.0f) }, arm.Luck.Roll(0.3f, 0.9f) * slow, arm.Luck.Roll(0.0f, 0.8f));
		}

		// Where it belongs
		glm::vec3 place;
		glm::quat turn = Straight;
		if (arm.Does == Hand::Obeys && arm.Along == glm::vec3(0.0f) && (arm.HasNormal || arm.Mode == ArmMode::Holds))
		{
			// The hand comes the way the arm does, and from then on keeps its angle to what it holds.
			const glm::mat4 matrix = arm.Holds != entt::null ? MatrixOf(arm.Holds) : glm::mat4(1.0f);
			const glm::mat3 back = glm::inverse(glm::mat3(matrix));
			glm::vec3 along = NormalOr(glm::vec3(matrix * glm::vec4(arm.Point, 1.0f)) - shoulder, arm.Carry * arm.BuiltHand * arm.Way);
			if (!arm.HasNormal)
				arm.Normal = back * -NormalOr(Across(arm.Carry * arm.BuiltHand * arm.Palm, along), glm::vec3(0.0f, -1.0f, 0.0f));
			const glm::vec3 normal = NormalOr(glm::mat3(matrix) * arm.Normal, BuiltUp);
			if (glm::length(Across(along, normal)) < 0.3f)
				along = arm.Carry * arm.BuiltHand * arm.Way + along * 0.01f;
			arm.Along = back * NormalOr(Across(along, normal), arm.Carry * BuiltUp);
			arm.HasNormal = true;
		}
		const bool isFixed = Belongs(arm, place, turn);
		if (!isFixed)
		{
			arm.Push += (arm.WantedPush - arm.Push) * Fades(seconds, 0.15f);
			place = glm::vec3(carry * glm::vec4(GetDrift(arm, wish.Mode, restless), 1.0f)) + arm.Push;
		}
		const bool leaves = arm.Leaves && !isNew;
		if (leaves)
		{
			const float way = glm::distance(arm.Place, place), usual = 0.45f * std::sqrt(length);
			arm.Move.Away = arm.Place - place;
			arm.Move.Speed = arm.Speed - (isFixed ? glm::vec3(0.0f) : arm.ShoulderSpeed);
			arm.Move.Time = 0.0f;
			arm.Move.Duration = arm.LeaveTime > 0.0f ? arm.LeaveTime : std::max(wish.MoveTime > 0.0f ? wish.MoveTime : usual * glm::clamp(std::sqrt(way / (0.5f * length)), 0.6f, 1.7f), 0.03f);
			const auto line = [&](float t)
			{
				Glide then = arm.Move;
				then.Time = t * then.Duration;
				return place + then.GetAway();
			};
			const glm::vec3 side = arm.Shoulder * glm::vec3(1.0f, 0.0f, 0.0f), outwards = NormalOr(side, glm::vec3(0.0f));
			arm.Arch = arm.LeaveArch + GoAround(line, shoulder, 0.5f * length, glm::normalize(arm.Carry * (BuiltAhead + 0.6f * outwards)));
		}
		else if (isNew)
			arm.Move.Stop();
		arm.Move.Advance(seconds);
		const float t = arm.Move.GetShare();
		glm::vec3 drawn = place;
		if (arm.Move.IsGoing())
			drawn += arm.Move.GetAway() + arm.Arch * Bulge(t);
		arm.IsTooShort = isFixed && glm::distance(place, shoulder) > 0.97f * length;
		const float away = glm::distance(drawn, shoulder) / length;
		if (away > 0.97f)
			drawn = shoulder + (drawn - shoulder) * (Limited(away, 0.97f, 0.995f) / away);

		// The bones are bent where they were built, and then carried to where the body is now.
		LegSolver::Pose pose;
		const glm::vec3 there = arm.Shoulder + glm::conjugate(arm.Carry) * (drawn - shoulder) / arm.Size;
		arm.Solver.Solve(there, pose);
		if (!isFixed)
			turn = glm::normalize(arm.Carry * pose.Turns[arm.Count - 1] * arm.BuiltHand * Rotated(arm.DriftTurn.Get() * (0.25f * restless)));
		if (leaves)
		{
			arm.Move.Turned = AsVector(arm.Turned * glm::conjugate(turn));
			arm.Move.Spin = arm.Spin;
		}
		const glm::quat drawnTurn = arm.Move.IsGoing() ? glm::normalize(Rotated(arm.Move.GetTurned()) * turn) : turn;
		glm::mat4 matrix = holder.Matrix;
		glm::quat above = holder.Turn;
		for (uint32_t i = 0; i < arm.Count; ++i)
		{
			TransformComponent& part = registry.get<TransformComponent>(arm.Parts[i]);
			const glm::quat now = glm::normalize(arm.Carry * pose.Turns[i] * arm.BuiltTurns[i]);
			part.Rotation = glm::normalize(glm::conjugate(above) * now);
			matrix = matrix * part.GetTransform();
			above = now;
		}
		TransformComponent& hand = registry.get<TransformComponent>(arm.Entity);
		if (glm::distance(pose.Points[arm.Count], there) < 2e-3f * arm.Solver.GetLength())
			PutExactly(matrix, drawn, drawnTurn, hand);
		else // It can't fold up that far.
		{
			hand.Position = arm.BuiltLocal;
			hand.Rotation = glm::normalize(glm::conjugate(above) * drawnTurn);
		}

		// Fingers open on the way, and close around what they reach.
		const float closes = isFixed ? glm::smoothstep(0.5f, 0.95f, t) : 1.0f, grip = glm::clamp(wish.Grip, 0.0f, 1.0f);
		for (uint32_t i = 0; i < arm.Bones.GetCount(); ++i)
		{
			const float curl = arm.Curl[i / 3].Get()[i % 3] * restless;
			float bend = 0.2f * curl;
			if (arm.Does == Hand::Touches)
				bend = arm.Fit[i] + 0.25f * std::min(curl, 0.0f); // They tap.
			else if (arm.Does == Hand::Obeys)
				bend = arm.Mode == ArmMode::Reaches ? 0.06f * curl - 0.08f : arm.Fit[i];
			bend = glm::mix(bend, 0.7f, grip);
			bend = glm::mix(-0.12f, bend, closes);
			arm.Bend[i] = isNew ? bend : arm.Bend[i] + (bend - arm.Bend[i]) * Fades(seconds, 0.08f);
			arm.Bones.Bend(registry, i, arm.Bend[i], 0.0f);
		}
		if (arm.WasBent)
		{
			const float share = std::min((arm.Since += seconds) / (0.25f * slow), 1.0f);
			arm.WasBent->Mix(registry, Smooth(share));
			if (share >= 1.0f)
				arm.WasBent.reset();
		}

		if (seconds > 0.0f && !isNew)
		{
			arm.Speed = (drawn - arm.Place) / seconds;
			arm.Spin = AsVector(drawnTurn * glm::conjugate(arm.Turned)) / seconds;
		}
		else if (isNew)
			arm.Speed = arm.Spin = glm::vec3(0.0f);
		arm.Place = drawn;
		arm.Turned = drawnTurn;
		arm.HasStarted = true;
		arm.Leaves = false;
	}

	// While somebody else bends the arm, it only remembers where the hand is and how it moves, to go on from there.
	void BodySystem::World::Watch(const Holder& holder, Arm& arm, float seconds, bool isNew) const
	{
		const entt::registry& registry = Level.GetRegistry();
		glm::mat4 matrix = holder.Matrix;
		glm::quat turn = holder.Turn;
		for (uint32_t i = 0; i <= arm.Count; ++i)
		{
			const TransformComponent& part = registry.get<TransformComponent>(i < arm.Count ? arm.Parts[i] : arm.Entity);
			matrix = matrix * part.GetTransform();
			turn = turn * part.Rotation;
		}
		const glm::vec3 place = matrix[3];
		turn = glm::normalize(turn);
		if (isNew)
			arm.Speed = arm.Spin = glm::vec3(0.0f);
		else if (seconds > 0.0f)
		{
			arm.Speed = (place - arm.Place) / seconds;
			arm.Spin = AsVector(turn * glm::conjugate(arm.Turned)) / seconds;
		}
		arm.Place = place;
		arm.Turned = turn;
		arm.HasStarted = true;
	}

	void BodySystem::World::Think(Body& body, Arm& arm, float seconds)
	{
		if (!arm.HasStarted || !Physics || arm.IsOff)
			return;
		const ArmComponent& wish = Level.GetRegistry().get<ArmComponent>(arm.Entity);
		const float restless = body.IsLimp ? 0.0f : std::max(wish.Restless, 0.0f), length = arm.Solver.GetLength() * arm.Size, hand = arm.HandLength * arm.HandSize * arm.Size;
		if (arm.Does == Hand::Wanders)
		{
			// Walls between the shoulder and the place where the hand would like to be
			if (arm.NextLook++ % 4 == 0)
			{
				const glm::vec3 wanted = arm.ShoulderAt + arm.Carry * (GetDrift(arm, wish.Mode, restless) - arm.Shoulder) * arm.Size, way = NormalOr(wanted - arm.ShoulderAt, BuiltUp);
				const RaycastHit hit = Cast(body, arm.ShoulderAt, wanted + way * hand, wish.TouchMask, 0.25f * hand);
				arm.WantedPush = hit ? hit.Normal * std::max(0.6f * hand - glm::dot(wanted - hit.Point, hit.Normal), 0.0f) : glm::vec3(0.0f);
			}
			if (wish.Mode != ArmMode::Feels || restless <= 0.0f || arm.Move.IsGoing() || arm.Leaves)
				return;
			arm.Pause -= seconds * restless;
			if (arm.Pause <= 0.0f)
				Feel(body, arm, wish);
		}
		else if (arm.Does == Hand::Touches)
		{
			if (!arm.Move.IsGoing() && !arm.Leaves)
			{
				if (!arm.HasTold)
				{
					const glm::vec3 palm = arm.Turned * arm.Palm;
					arm.News.push_back({ arm.Entity, arm.Holds, arm.Place + arm.Turned * arm.Middle * (arm.HandSize * arm.Size), -palm });
					arm.HasTold = true;
				}
				arm.StaysFor -= seconds * restless;
			}
			glm::vec3 place;
			glm::quat turn;
			if (!Level.GetRegistry().valid(arm.Holds) || !Belongs(arm, place, turn))
				return;
			const float away = glm::distance(place, arm.ShoulderAt) / length;
			if (away > 0.965f || away < 0.2f)
				LetGo(arm, restless);
			else if (arm.StaysFor <= 0.0f && !Feel(body, arm, wish)) // From one place straight to the next
				LetGo(arm, restless);
		}
	}

	// Looks around from the shoulder, two lines at a time, for a good place to put the hand. False: there is none.
	bool BodySystem::World::Feel(Body& body, Arm& arm, const ArmComponent& wish)
	{
		const entt::registry& registry = Level.GetRegistry();
		const float length = arm.Solver.GetLength() * arm.Size, scale = arm.HandSize * arm.Size, hand = arm.HandLength * scale;
		const glm::vec3 shoulder = arm.ShoulderAt, ahead = arm.ShoulderSpeed * 0.8f; // By then, the shoulder will be there.
		const glm::vec3 usual = NormalOr(arm.Rest - shoulder, BuiltUp);
		for (int i = 0; i < 2; ++i)
		{
			++arm.Looked;
			const glm::vec3 way = NormalOr(usual * 0.6f + arm.Luck.Direction(), usual);
			const RaycastHit hit = Cast(body, shoulder, shoulder + way * (length + 0.5f * hand), wish.TouchMask);
			const float facing = hit ? -glm::dot(hit.Normal, way) : 0.0f;
			if (facing < 0.2f)
				continue;
			glm::vec3 along = Across(way, hit.Normal);
			if (glm::length(along) < 0.3f)
				along = Across(arm.Turned * arm.Way, hit.Normal) + along * 0.01f;
			along = NormalOr(along, NormalOr(Across(Up, hit.Normal), Across(BuiltAhead, hit.Normal)));
			const glm::vec3 wrist = hit.Point - LayPalm(arm, hit.Normal, along) * arm.Middle * scale;
			const float now = glm::distance(wrist, shoulder) / length, soon = glm::distance(wrist, shoulder + ahead) / length;
			if (std::max(now, soon) > 0.92f || std::min(now, soon) < 0.3f)
				continue;
			float cost = std::abs(soon - 0.7f) + 0.5f * (1.0f - facing) + 0.4f * glm::distance(wrist, arm.Rest) / length + arm.Luck.Roll(0.0f, 0.5f);
			for (const glm::vec3& before : arm.Before)
				cost += std::max(1.0f - glm::distance(before, hit.Point) / (0.3f * length), 0.0f);
			bool isTaken = false;
			for (const Arm& other : body.Arms)
				if (other.Entity != arm.Entity && other.HasStarted && other.Does == Hand::Touches)
					isTaken |= glm::distance(other.Before[0], hit.Point) < 1.2f * std::max(hand, other.HandLength * other.HandSize * other.Size);
			if (!isTaken && cost < arm.Best.Cost)
				arm.Best = { hit.Entity, hit.Point, hit.Normal, along, cost };
		}
		if (arm.Looked < (registry.valid(arm.Best.Entity) ? 8 : 16))
			return true;
		const Arm::Find best = arm.Best;
		arm.Best = {};
		arm.Looked = 0;
		if (!registry.valid(best.Entity))
		{
			arm.Pause = arm.Luck.Roll(0.2f, 0.6f); // Nothing here
			return false;
		}
		// The way there: to a place in front of it, and then straight down
		const glm::vec3 wrist = best.Point - LayPalm(arm, best.Normal, best.Along) * arm.Middle * scale, before = wrist + best.Normal * (0.5f * hand);
		if (Cast(body, arm.Place, before, wish.TouchMask, 0.2f * hand) || Cast(body, before, wrist + best.Normal * (0.05f * hand), wish.TouchMask))
		{
			arm.Pause = arm.Luck.Roll(0.0f, 0.2f);
			return false;
		}
		// It stays on what it has found, wherever that goes. The physics is ahead of what is drawn.
		glm::mat4 matrix = MatrixOf(best.Entity);
		if (registry.all_of<Rigidbody3DComponent>(best.Entity))
		{
			TransformComponent now;
			now.SetFromMatrix(matrix);
			const BodyPose pose = Physics->GetPose(best.Entity);
			now.Position = pose.Position;
			now.Rotation = pose.Rotation;
			matrix = now.GetTransform();
		}
		const glm::mat3 back = glm::inverse(glm::mat3(matrix));
		const glm::vec3 lifts = arm.Does == Hand::Touches ? -(arm.Turned * arm.Palm) : glm::vec3(0.0f); // Off what it lies on now
		arm.Does = Hand::Touches;
		arm.Holds = best.Entity;
		arm.Point = glm::inverse(matrix) * glm::vec4(best.Point, 1.0f);
		arm.Normal = back * best.Normal;
		arm.Along = back * best.Along;
		arm.Grasp = arm.Middle;
		arm.HasNormal = true;
		arm.HasTold = false;
		arm.StaysFor = arm.Luck.Roll(0.8f, 3.5f);
		arm.Before = { best.Point, arm.Before[0] };
		arm.Leaves = true;
		arm.LeaveTime = 0.0f;
		arm.LeaveArch = NormalOr(best.Normal + lifts, best.Normal) * std::min(0.6f * hand, 0.35f * glm::distance(arm.Place, wrist));
		arm.WantedPush = glm::vec3(0.0f);
		FitFingers(body, arm, wish.TouchMask);
		return true;
	}

	// Looks below each fingertip for the surface, and bends the finger until it gets there.
	void BodySystem::World::FitFingers(Body& body, Arm& arm, uint16_t mask) const
	{
		glm::vec3 place;
		glm::quat turn;
		if (!Belongs(arm, place, turn))
			return;
		const float scale = arm.HandSize * arm.Size;
		const glm::vec3 palm = turn * arm.Palm;
		for (uint32_t i = 0; i < arm.Bones.GetCount(); ++i)
		{
			const glm::vec3 tip = place + turn * arm.Bones.GetTip(i) * scale;
			const float reach = arm.Bones.GetLength(i) * scale;
			const RaycastHit hit = Cast(body, tip - palm * (0.9f * reach), tip + palm * (0.9f * reach), mask);
			// Where there is nothing, it bends down over the edge.
			arm.Fit[i] = hit ? arm.Bones.Reach(i, glm::dot(hit.Point - place, palm) / scale - 0.5f * arm.Thickness) : 0.35f;
		}
	}

	// ------------------------------------------------------------------
	// Soft parts

	// A weight on a spring. Its place moves in straight lines from picture to picture, and between two of them the
	// swing is worked out exactly. So it can't get out of hand, and looks the same at any frame rate.
	void BodySystem::World::Pose(Body& body, Soft& soft, float seconds) const
	{
		entt::registry& registry = Level.GetRegistry();
		const SoftComponent& settings = registry.get<SoftComponent>(soft.Bone);
		TransformComponent& local = registry.get<TransformComponent>(soft.Bone);
		const Holder& above = Follow(body, soft.Above);
		const bool isSame = settings.Firmness == soft.Settings.Firmness && settings.Bounce == soft.Settings.Bounce && settings.Limit == soft.Settings.Limit && settings.Middle == soft.Settings.Middle;
		if (soft.IsAsleep && isSame && above.Version == soft.Version && local.Position == soft.Posed.Position && local.Rotation == soft.Posed.Rotation)
			return;
		if (settings.Middle != soft.Settings.Middle)
			soft.HasStarted = false;
		soft.Settings = settings;
		const float size = Follow(body, body.Self).Size, limit = std::max(settings.Limit, 0.0f) * size;
		const bool hangs = settings.Middle != glm::vec3(0.0f);
		const glm::vec3 joint = above.Matrix * glm::vec4(soft.Built.Position, 1.0f);
		const glm::vec3 at = hangs ? glm::vec3(above.Matrix * (soft.Built.GetTransform() * glm::vec4(settings.Middle, 1.0f))) : joint;

		const float speed = 2.0f * Pi * glm::clamp(settings.Firmness, 0.05f, 50.0f), damping = 1.0f - glm::clamp(settings.Bounce, 0.0f, 1.0f);
		// Its own weight is already in the way it was built. Only what is different now pulls at it.
		const glm::vec3 sag = (Gravity - above.Turn * soft.BuiltDown * glm::length(Gravity)) / (speed * speed);
		if (!soft.HasStarted || glm::distance(at, soft.At) > std::max(size, 80.0f * seconds))
		{
			soft.HasStarted = true;
			soft.Moved = soft.Speed = glm::vec3(0.0f);
			soft.Away = sag;
		}
		else if (seconds > 0.0f)
		{
			const glm::vec3 moved = (at - soft.At) / seconds;
			const glm::vec3 from = soft.Away - sag, start = soft.Speed - (moved - soft.Moved); // It stays behind.
			soft.Moved = moved;
			const float fade = std::exp(-damping * speed * seconds);
			if (damping < 0.999f)
			{
				const float pace = speed * std::sqrt(1.0f - damping * damping), c = std::cos(pace * seconds), s = std::sin(pace * seconds) / pace;
				soft.Away = sag + (from * c + (start + from * (damping * speed)) * s) * fade;
				soft.Speed = (start * c - (from * (speed * speed) + start * (damping * speed)) * s) * fade;
			}
			else
			{
				const glm::vec3 push = start + from * speed;
				soft.Away = sag + (from + push * seconds) * fade;
				soft.Speed = (start - push * (speed * seconds)) * fade;
			}
			// Far beyond the limit there is nothing more to see. It should come back from there soon.
			const float most = 3.0f * limit, away = glm::length(soft.Away);
			if (away > most)
			{
				const glm::vec3 way = soft.Away / away;
				soft.Away = way * most;
				soft.Speed -= way * std::max(glm::dot(soft.Speed, way), 0.0f);
			}
			soft.IsAsleep = above.Version == soft.Version && glm::length(soft.Speed) < 1e-3f * size && glm::distance(soft.Away, sag) < 2e-4f * size;
			if (soft.IsAsleep)
			{
				soft.Away = AtMost(sag, most);
				soft.Speed = soft.Moved = glm::vec3(0.0f);
			}
		}
		soft.At = at;
		soft.Version = above.Version;

		const glm::vec3 off = limit > 0.0f ? soft.Away * (limit / std::sqrt(limit * limit + glm::dot(soft.Away, soft.Away))) : glm::vec3(0.0f);
		if (hangs)
		{
			const glm::vec3 way = NormalOr(at - joint, BuiltUp);
			const glm::quat swing = TurnBetween(way, NormalOr(at + off - joint, way));
			local.Rotation = glm::normalize(glm::conjugate(above.Turn) * swing * above.Turn * soft.Built.Rotation);
		}
		else
			local.Position = soft.Built.Position + glm::inverse(glm::mat3(above.Matrix)) * off;
		soft.Posed = local;
	}

	// ------------------------------------------------------------------
	// Everything together

	void BodySystem::World::TakeStep(float seconds, uint32_t& looks)
	{
		if (Physics)
			Gravity = Physics->GetGravity();
		Up = NormalOr(-Gravity, BuiltUp);
		Synchronise();
		ParallelForRanges(Bodies.size(), PerThread, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
			{
				Body& body = Bodies[i];
				for (Neck& neck : body.Necks)
					Think(body, neck, seconds);
				for (Arm& arm : body.Arms)
					Think(body, arm, seconds);
			}
		});
		for (Body& body : Bodies)
		{
			looks += body.Looks;
			body.Looks = 0;
		}
	}

	void BodySystem::World::Update(float seconds)
	{
		Synchronise();
		const entt::registry& registry = Level.GetRegistry();
		bool hasLate = false;
		for (Body& body : Bodies)
		{
			if (body.Entity == entt::null)
				continue;
			const auto* creature = registry.try_get<CreatureComponent>(body.Entity);
			body.IsLimp = creature && creature->IsLimp;
			body.HasLate = false;
			++body.Picture;
			for (Neck& neck : body.Necks)
				Ask(body, neck, seconds);
			for (Arm& arm : body.Arms)
				Ask(body, arm);
			hasLate |= body.HasLate;
		}
		ParallelForRanges(Bodies.size(), PerThread, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
				if (Bodies[i].Entity != entt::null)
					Pose(Bodies[i], seconds, false);
		});
		if (hasLate)
			for (Body& body : Bodies)
				if (body.Entity != entt::null && body.HasLate)
					Pose(body, seconds, true);
	}

	// What holds something comes after everything else: its own belly has to be in its place by then. What holds a
	// part of another body comes even later, when all bodies are done.
	void BodySystem::World::Pose(Body& body, float seconds, bool isLate) const
	{
		const auto pose = [&](const Task& task)
		{
			if (task.Kind == Part::Soft)
				Pose(body, body.Softs[task.Number], seconds);
			else if (task.Kind == Part::Neck)
				Pose(body, body.Necks[task.Number], seconds);
			else
				Pose(body, body.Arms[task.Number], seconds);
		};
		enum { First, Second, Late };
		const auto turnOf = [&](const Task& task)
		{
			int turn = First;
			const auto ask = [&](const Arm& arm) { turn = std::max(turn, static_cast<int>(arm.IsLate ? Late : arm.Holds != entt::null ? Second : First)); };
			if (task.Kind == Part::Arm)
				ask(body.Arms[task.Number]);
			for (int32_t arm = task.Arm; arm >= 0;)
			{
				ask(body.Arms[arm]);
				const auto above = std::find_if(body.Order.begin(), body.Order.end(), [&](const Task& other) { return other.Kind == Part::Arm && other.Number == static_cast<uint32_t>(arm); });
				arm = above != body.Order.end() ? above->Arm : -1;
			}
			return turn;
		};
		if (isLate)
		{
			for (const Task& task : body.Order)
				if (turnOf(task) == Late)
					pose(task);
			return;
		}
		bool hasSecond = false;
		for (const Task& task : body.Order)
		{
			const int turn = body.Arms.empty() ? First : turnOf(task);
			hasSecond |= turn == Second;
			if (turn == First)
				pose(task);
		}
		if (hasSecond)
			for (const Task& task : body.Order)
				if (turnOf(task) == Second)
					pose(task);
	}

	// ------------------------------------------------------------------

	BodySystem::BodySystem(PhysicsSystem* physics)
		: m_Physics(physics)
	{
	}

	BodySystem::~BodySystem() { OnDetach(); }

	void BodySystem::OnAttach(Scene* scene)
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

	void BodySystem::OnDetach()
	{
		if (m_Physics && m_StepWork != 0)
			m_Physics->RemoveStepWork(m_StepWork);
		m_StepWork = 0;
		if (m_Scene)
		{
			m_Scene->GetRegistry().clear<NeckLink>();
			m_Scene->GetRegistry().clear<ArmLink>();
			m_Scene->GetRegistry().clear<SoftLink>();
		}
		m_World.reset();
		m_Stats = {};
		System::OnDetach();
	}

	void BodySystem::OnUpdate(float deltaTime)
	{
		if (!m_World)
			return;
		World& world = *m_World;
		const float seconds = std::isfinite(deltaTime) ? glm::clamp(deltaTime, 0.0f, 0.25f) : 0.0f;
		if (!m_Physics)
		{
			world.Waiting = std::min(world.Waiting + seconds, 0.1f);
			for (; world.Waiting >= StepSeconds - 1e-5f; world.Waiting -= StepSeconds)
				world.TakeStep(StepSeconds, m_Stats.Looks);
		}

		const Clock::time_point start = Clock::now();
		world.Update(seconds);
		const entt::registry& registry = m_Scene->GetRegistry();
		BodyStats stats;
		std::vector<HandTouch> touches;
		std::vector<std::function<void(const HandTouch&)>> listeners;
		for (Body& body : world.Bodies)
		{
			stats.Necks += static_cast<uint32_t>(body.Necks.size());
			stats.Arms += static_cast<uint32_t>(body.Arms.size());
			stats.SoftParts += static_cast<uint32_t>(body.Softs.size());
			for (const Soft& soft : body.Softs)
				stats.Asleep += soft.IsAsleep;
			for (Arm& arm : body.Arms)
			{
				for (const HandTouch& touch : arm.News)
				{
					touches.push_back(touch);
					listeners.push_back(registry.get<ArmComponent>(arm.Entity).OnTouch);
				}
				arm.News.clear();
			}
		}
		stats.PoseMilliseconds = MillisecondsSince(start);
		stats.ThinkMilliseconds = m_Stats.ThinkMilliseconds;
		stats.Looks = m_Stats.Looks;
		m_Stats = stats;
		m_IsRead = true;
		for (size_t i = 0; i < touches.size(); ++i) // They may do anything, so this comes last.
			if (listeners[i])
				listeners[i](touches[i]);
	}

	NeckState BodySystem::GetNeck(entt::entity head) const
	{
		NeckState state;
		const auto* link = m_World && m_Scene->GetRegistry().valid(head) ? m_Scene->GetRegistry().try_get<NeckLink>(head) : nullptr;
		if (!link || link->Body >= m_World->Bodies.size() || link->Number >= m_World->Bodies[link->Body].Necks.size())
			return state;
		const Neck& neck = m_World->Bodies[link->Body].Necks[link->Number];
		state.IsGliding = neck.Move.IsGoing() || neck.Turn.IsGoing() || neck.Twist.IsGoing() || neck.Rides;
		state.HasArrived = neck.HasStarted && neck.Asked.HasTarget && !state.IsGliding && !neck.IsAsked && !neck.TurnsNow;
		state.Strain = neck.Pose.Strain * std::sqrt(static_cast<float>(neck.Count)) / 3.0f;
		state.Position = neck.Place;
		return state;
	}

	ArmState BodySystem::GetArm(entt::entity hand) const
	{
		ArmState state;
		const auto* link = m_World && m_Scene->GetRegistry().valid(hand) ? m_Scene->GetRegistry().try_get<ArmLink>(hand) : nullptr;
		if (!link || link->Body >= m_World->Bodies.size() || link->Number >= m_World->Bodies[link->Body].Arms.size())
			return state;
		const Arm& arm = m_World->Bodies[link->Body].Arms[link->Number];
		state.IsTouching = arm.Does == Hand::Touches && !arm.Move.IsGoing();
		state.HasArrived = arm.Does == Hand::Obeys && !arm.Move.IsGoing() && !arm.IsTooShort && arm.HasStarted;
		state.IsTooShort = arm.IsTooShort;
		state.IsOff = arm.IsOff;
		state.Touched = arm.Does != Hand::Wanders && !arm.Move.IsGoing() ? arm.Holds : entt::entity(entt::null);
		state.Position = arm.Place + arm.Turned * arm.Middle * (arm.HandSize * arm.Size);
		return state;
	}

} // namespace Pillar
