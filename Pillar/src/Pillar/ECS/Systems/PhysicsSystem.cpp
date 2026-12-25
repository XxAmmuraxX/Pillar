#include "Platform/Jolt/JoltRuntime.h"
#include "Platform/Jolt/JoltJoints.h"
#include "Platform/Jolt/JoltLayers.h"
#include "Platform/Jolt/JoltShapes.h"
#include "Platform/Jolt/JoltTouches.h"
#include "Platform/Jolt/JoltWalker.h"

#include "PhysicsSystem.h"
#include "BackgroundThread.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/Logger.h"

#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/EmptyShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <optional>
#include <variant>
#include <vector>

namespace Pillar {

	namespace {

		constexpr float StepSeconds = 1.0f / 60.0f;
		// After a hiccup, at most this much is caught up on. If the steps themselves are what is slow,
		// the world then runs in slow motion instead of grinding to a halt.
		constexpr float MostToCatchUp = 0.1f;
		// A kinematic object that moves faster than this is meant to jump there, not to hit things on the way.
		constexpr float FastestCarry = 200.0f; // Metres per second
		constexpr float FastestCarryTurn = 40.0f; // Radians per second

		using Pose = BodyPose;

		// Sits on every object that the physics looks after, and says which entry of the list is its own.
		// If the scene is filled anew, the new objects don't have it, even if they got the old handles.
		struct PhysicsLink
		{
			uint32_t Slot = 0;
		};

		// The same for an object whose collider is a part of a body above it: the entry of that one
		struct PartLink
		{
			uint32_t Slot = 0;
		};

		// The same for its joint
		struct JointLink
		{
			uint32_t Slot = 0;
		};

		constexpr uint32_t NoSlot = ~0u;

		bool IsFinite(const glm::vec3& v) { return std::isfinite(v.x + v.y + v.z); }

		Pose PoseOf(const TransformComponent& transform)
		{
			Pose pose;
			if (IsFinite(transform.Position))
				pose.Position = transform.Position;
			const float length = glm::length(transform.Rotation);
			if (std::isfinite(length) && length > 1e-6f)
				pose.Rotation = transform.Rotation / length;
			return pose;
		}

		Pose PoseOf(const JPH::Body& body) { return { FromJolt(body.GetPosition()), FromJolt(body.GetRotation()) }; }

		Pose Blend(const Pose& from, const Pose& to, float share)
		{
			// Turns between two steps are small, so a straight line between the two is close enough.
			const float direction = glm::dot(from.Rotation, to.Rotation) < 0.0f ? -1.0f : 1.0f;
			return { glm::mix(from.Position, to.Position, share), glm::normalize(from.Rotation * ((1.0f - share) * direction) + to.Rotation * share) };
		}

		float AngleBetween(const glm::quat& a, const glm::quat& b) { return 2.0f * std::acos(std::min(std::abs(glm::dot(a, b)), 1.0f)); }

		// The scale of a child comes out of a matrix, and wobbles in the last digits when its parent turns.
		bool IsSameScale(const glm::vec3& a, const glm::vec3& b)
		{
			for (int axis = 0; axis < 3; ++axis)
			{
				const bool isSame = a[axis] == b[axis] || std::abs(a[axis] - b[axis]) <= (std::abs(a[axis]) + std::abs(b[axis])) * 1e-4f;
				if (!isSame && !(std::isnan(a[axis]) && std::isnan(b[axis])))
					return false;
			}
			return true;
		}

		// Where an object is in the world. Of a flat one, only its place in the plane and its turn around Z.
		TransformComponent WorldTransform(Scene& scene, entt::entity entity, const TransformComponent& local, bool isFlat)
		{
			const bool isChild = scene.GetRegistry().all_of<HierarchyComponent>(entity);
			if (isFlat)
			{
				TransformComponent world(isChild ? glm::vec2(scene.GetWorldPosition(entity)) : local.GetPosition2D());
				world.SetRotationZ(isChild ? scene.GetWorldRotationZ(entity) : local.GetRotationZ());
				return world;
			}
			if (!isChild)
				return local;
			TransformComponent world = local; // Keeps the signs of the scale.
			world.SetFromMatrix(scene.ComputeWorldTransform(entity));
			return world;
		}

		// The settings and the collider that an object had when the physics last looked. Flat and 3D
		// objects have different ones.
		template <typename SettingsType, typename ColliderType>
		struct Parts
		{
			SettingsType Settings;
			ColliderType Collider;
			bool HasSettings = false, HasCollider = false;

			AssetID Mesh; // That the collider follows

			void Set(const SettingsType* settings, const ColliderType* collider)
			{
				HasSettings = settings != nullptr;
				HasCollider = collider != nullptr;
				Settings = settings ? *settings : SettingsType(BodyType::Static);
				Collider = collider ? *collider : ColliderType();
			}
			// A number that is not a number never equals itself. Without the second part, it would look
			// like a change in every frame.
			template<typename T> static bool IsSame(const T& now, const T& before) { return now == before || (now != now && before != before); }
			bool HasSameSettings(const SettingsType* settings) const { return HasSettings == (settings != nullptr) && (!settings || IsSame(*settings, Settings)); }
			bool HasSameCollider(const ColliderType* collider) const { return HasCollider == (collider != nullptr) && (!collider || IsSame(*collider, Collider)); }
			bool HasSameShape(const ColliderType* collider) const { return HasCollider == (collider != nullptr) && (!collider || collider->HasSameShape(Collider) || (!collider->HasSameShape(*collider) && !Collider.HasSameShape(Collider))); }
		};
		using SolidParts = Parts<Rigidbody3DComponent, Collider3DComponent>;
		using FlatParts = Parts<RigidbodyComponent, ColliderComponent>;

		// If only the rest changed, the body can stay.
		bool AskForSameBody(const Rigidbody3DComponent& a, const Rigidbody3DComponent& b)
		{
			return a.Type == b.Type && a.Mass == b.Mass && a.LockPosition == b.LockPosition && a.LockRotation == b.LockRotation && a.IsEnabled == b.IsEnabled;
		}
		bool AskForSameBody(const RigidbodyComponent& a, const RigidbodyComponent& b)
		{
			return a.BodyType == b.BodyType && a.FixedRotation == b.FixedRotation && a.IsEnabled == b.IsEnabled;
		}

		BodyType TypeOf(const Rigidbody3DComponent& settings) { return settings.Type; }
		BodyType TypeOf(const RigidbodyComponent& settings) { return settings.BodyType; }

		JPH::EAllowedDOFs FreeAxes(const Rigidbody3DComponent& settings)
		{
			int axes = static_cast<int>(JPH::EAllowedDOFs::All);
			for (int axis = 0; axis < 3; ++axis)
			{
				if (settings.LockPosition[axis])
					axes &= ~(static_cast<int>(JPH::EAllowedDOFs::TranslationX) << axis);
				if (settings.LockRotation[axis])
					axes &= ~(static_cast<int>(JPH::EAllowedDOFs::RotationX) << axis);
			}
			return static_cast<JPH::EAllowedDOFs>(axes);
		}
		JPH::EAllowedDOFs FreeAxes(const RigidbodyComponent& settings)
		{
			return settings.FixedRotation ? JPH::EAllowedDOFs::TranslationX | JPH::EAllowedDOFs::TranslationY : JPH::EAllowedDOFs::Plane2D;
		}

		JoltLayers::Rules RulesOf(const Collider3DComponent& collider) { return { collider.CategoryBits, collider.MaskBits, collider.GroupIndex }; }
		JoltLayers::Rules RulesOf(const ColliderComponent& collider) { return { collider.CategoryBits, collider.MaskBits, collider.GroupIndex }; }

		JPH::EMotionType ToJolt(BodyType type)
		{
			switch (type)
			{
			case BodyType::Static: return JPH::EMotionType::Static;
			case BodyType::Kinematic: return JPH::EMotionType::Kinematic;
			default: return JPH::EMotionType::Dynamic;
			}
		}

		// Numbers that make no sense would spread to everything they touch. They count as 0 instead.
		float Finite(float value) { return std::isfinite(value) ? value : 0.0f; }
		float Positive(float value) { return std::max(Finite(value), 0.0f); }

		float ResistanceOf(const Collider3DComponent& collider) { return Positive(collider.RollingResistance); }
		float ResistanceOf(const ColliderComponent&) { return 0.0f; }

		// Jolt takes the share off that is lost at the start of a step, which stops a strongly damped
		// thing dead. This gives the share at its end instead, so it never takes off everything.
		float Damping(float damping)
		{
			damping = Positive(damping);
			return damping / (1.0f + damping * StepSeconds);
		}

		using Clock = std::chrono::steady_clock;
		float MillisecondsSince(Clock::time_point start) { return std::chrono::duration<float, std::milli>(Clock::now() - start).count(); }

		template <typename Storage>
		auto* TryGet(const Storage& storage, entt::entity entity) { return storage.contains(entity) ? &storage.get(entity) : nullptr; }

		// Whether colliders below this object are parts of it
		bool HasBody(const entt::registry& registry, entt::entity entity)
		{
			return registry.all_of<Rigidbody3DComponent>(entity) || registry.all_of<CharacterComponent, Collider3DComponent>(entity);
		}

		template <typename Storage>
		AssetID MeshOf(const Storage& renderers, entt::entity entity, const Collider3DComponent* collider)
		{
			if (!collider || !collider->UsesMesh() || collider->MeshID)
				return collider && collider->UsesMesh() ? collider->MeshID : AssetID();
			const MeshRendererComponent* renderer = TryGet(renderers, entity);
			return renderer ? renderer->MeshID : AssetID();
		}

	}

	struct PhysicsSystem::World
	{
		// An object below another one whose collider is a part of that one's body
		struct Part
		{
			entt::entity Entity = entt::null;
			Collider3DComponent Collider; // As the physics last saw it, like everything here
			AssetID Mesh;
			glm::mat4 Place{ 1.0f }; // In the space of the object with the body, before that one's scale
		};

		// One object of the scene, and what the physics last knew about it. The scene can be changed by
		// anyone at any time, so each update compares the two.
		struct Object
		{
			entt::entity Entity = entt::null; // Null: this entry is free.
			JPH::BodyID Body;                 // Invalid while the object is switched off.
			BodyType Type = BodyType::Static;
			bool IsFlat = false;
			bool IsChild = false;
			bool IsUnchanged = false; // Since the last update
			bool IsCarried = false; // Kinematic, and on its way to where its transform is.
			bool IsHeard = false;   // It has a TouchComponent.
			bool IsAwake = false;   // After the last step
			uint32_t MovedInStep = 0;
			std::vector<uint32_t> Joints; // Those that hold its body now
			std::vector<Part> Below;      // What else its body is made of
			bool HasNewParts = false;     // Something below it has changed.
			std::variant<SolidParts, FlatParts> Parts;
			std::unique_ptr<JoltWalker> Walker; // Only for something with a CharacterComponent
			float WalkerMass = 0.0f;
			bool WasWalkerOff = false; // It may be somewhere else when it is switched on again.
			Pose WalkerDrawn; // After the last step
			TransformComponent SeenLocal, SeenWorld;
			Pose Previous, Current;     // After the last two steps. What is drawn lies in between.
			Pose CarryFrom, CarryTo;    // Where the transform was in the last update, and where it is now
			// After the last step. Only looked at while it has no body, or while the next step runs alongside.
			glm::vec3 LinearVelocity{ 0.0f }, AngularVelocity{ 0.0f };

			// Its place comes from the physics, not from the game. Its parent doesn't take it along.
			bool GoesItsOwnWay() const { return Type == BodyType::Dynamic || Walker; }
		};

		struct Joint
		{
			entt::entity Entity = entt::null; // Null: this entry is free.
			uint32_t Self = NoSlot, Other = NoSlot; // The two objects. No other one: it hangs from the world.
			JointComponent Seen;
			JPH::Ref<JPH::TwoBodyConstraint> Constraint; // None while one of the two has no body
			bool HasStarted = false;
			bool IsDone = false, WakesUp = false; // Only while all joints are gone through
			Pose Start; // Where the object was in the other one's space when the joint started
			glm::quat Zero{ 1.0f, 0.0f, 0.0f, 0.0f }; // How it is turned there when the angles are zero
		};

		struct Push
		{
			uint32_t Slot;
			entt::entity Entity;
			glm::vec3 Force, Torque;                                 // Asked for since the last update
			glm::vec3 Impulse{ 0.0f }, AngularImpulse{ 0.0f }; // What they add up to over time
		};

		// Something the game asked for while a step ran alongside. It is done before the next one.
		struct Wish
		{
			enum class Kind : uint8_t { SetLinear, SetAngular, Kick, WakeUp, Place };
			Kind What;
			uint32_t Slot;
			entt::entity Entity;
			glm::vec3 First{ 0.0f }, Second{ 0.0f }; // A velocity, a place, or an impulse and an angular impulse
			glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
		};

		// Where a step has taken a body. The step may run in the background, so it doesn't touch the objects.
		struct Result
		{
			JPH::BodyID Body;
			uint32_t Slot;
			bool WasAwake, IsAwake; // Before and after
			Pose Before, After;
			glm::vec3 LinearVelocity, AngularVelocity;
		};

		World(const glm::vec3& gravity, uint32_t maxBodies);

		void Synchronise(Scene& scene, float passed);
		void Write(Scene& scene, float share, bool isCompared);

		// A step has three parts. Only the middle one may run in the background.
		void Prepare(Scene& scene, float carryShare, float pushShare);
		void TakeStep();
		void Accept();

		// Runs a step in the background. Until Finish, the bodies and everything else of Jolt are out of
		// bounds, and the objects are the way they were after the last step.
		void StartAlongside();
		void WaitForBodies(); // The step is done, but its results are still to be accepted.
		float Finish();       // Accepts them. Returns the milliseconds that it had to wait.
		void MakeMissingBodies(Scene& scene);
		void GrantWishes();

		void SynchroniseJoints(Scene& scene);
		uint32_t FindPartner(Scene& scene, entt::entity entity, const JointComponent& joint);
		void Connect(uint32_t number);
		void Disconnect(uint32_t number);
		void MarkAsJoined(uint32_t slot);
		const Joint* FindJoint(Scene& scene, entt::entity entity);
		glm::quat TurnOf(const Joint& joint);

		Object* Find(Scene& scene, entt::entity entity);
		Object* FindWithBody(Scene& scene, entt::entity entity);
		JPH::Body* FindBody(const Object* object);
		uint32_t SlotOf(const Object& object) const { return static_cast<uint32_t>(&object - Objects.data()); }
		glm::vec3 CenterOf(const Object& object, const JPH::Body& body) const;
		Pose NowOf(const Object& object); // After the last step that was accepted
		void Kick(Object& object, const glm::vec3& impulse, const glm::vec3* point);
		void AddPush(Scene& scene, entt::entity entity, const glm::vec3& force, const glm::vec3& torque, const glm::vec3* point);

		static entt::entity FindBodyAbove(Scene& scene, entt::entity entity);
		static std::optional<glm::mat4> FindPlaceIn(Scene& scene, entt::entity entity, entt::entity body);
		static const Rigidbody3DComponent* SettingsOf(Scene& scene, entt::entity entity);
		void SynchroniseWalker(Scene& scene, uint32_t slot, const Pose& pose);
		void Walk(Scene& scene, uint32_t slot);
		bool BelongsHere(Scene& scene, entt::entity entity, const Rigidbody3DComponent* settings, const Collider3DComponent* collider);
		void CompareParts(Scene& scene);
		void CollectParts(Scene& scene, uint32_t slot);
		void ReleaseParts(Scene& scene, Object& object, uint32_t slot);
		JPH::RefConst<JPH::Shape> MakeShape(const Object& object, const SolidParts& parts);
		std::vector<JoltTouches::Surface> SurfacesOf(const Object& object) const;
		JoltBodyData DataOf(uint32_t slot) const;
		template <typename Settings, typename Collider>
		void Compare(Scene& scene, uint32_t slot, const TransformComponent& local, const Settings* settings, const Collider* collider, float passed);
		void Add(Scene& scene, const std::vector<entt::entity>& entities);
		void PrepareMeshes(Scene& scene, const std::vector<entt::entity>& entities);
		void AddBodies();
		bool CreateBody(Scene& scene, uint32_t slot, const Pose& pose);
		template <typename Settings, typename Collider>
		JPH::BodyCreationSettings Describe(uint32_t slot, const Parts<Settings, Collider>& parts, const Pose& pose);
		void DestroyBody(Object& object);
		void Teleport(Object& object, const Pose& pose);
		void Carry(float share);
		void WakeAround(JPH::AABox box);
		void WriteChild(Scene& scene, Object& object, float share);
		std::vector<entt::entity> FindIn(Scene& scene, const JPH::Shape& shape, const glm::vec3& middle, const glm::quat& rotation, uint16_t mask);

		std::shared_ptr<JoltRuntime> Runtime = JoltRuntime::Get();
		JoltShapes Shapes;
		JoltLayers::Groups Groups;
		JoltLayers::GroupFilter GroupFilter;
		JoltLayers::PairFilter PairFilter;
		JoltLayers::FullFilter FullFilter;
		JoltTouches Touches;
		JPH::TempAllocatorImplWithMallocFallback Scratch;
		JPH::PhysicsSystem Physics;
		JPH::BodyInterface& Bodies = Physics.GetBodyInterfaceNoLock(); // Pillar only calls it between steps.

		std::vector<Object> Objects;
		std::vector<uint32_t> Free;
		std::vector<Joint> Joints;
		std::vector<uint32_t> FreeJoints;
		std::vector<uint32_t> Moving, Settled; // Moved in the last step, and come to rest since the last update
		std::vector<uint32_t> Carried, Children, Walkers;
		std::vector<uint32_t> WithParts; // Objects whose Below isn't empty
		std::vector<Push> Pushes;
		std::vector<Wish> Wishes;
		std::vector<Touch> News;
		std::vector<entt::entity> New;
		std::vector<JPH::BodyID> NewBodies;
		std::vector<uint32_t> MissingBodies; // Objects that were added while a step ran alongside
		float Waiting = 0.0f; // Time that is not enough for a step yet
		float WaitedThen = 0.0f, Passed = 0.0f; // The same when scene and physics were last compared, and the time since then
		uint32_t StepNumber = 0;

		// Belong to the step, wherever it runs.
		std::vector<Result> Results;
		std::vector<uint32_t> AwakeInStep; // By the index of the body: the last step in which it was awake
		uint32_t TakenSteps = 0;
		float StepMilliseconds = 0.0f;

		bool IsAlongside = false; // A step is running, or waits to be accepted.
		bool ReportedFull = false, ReportedBoth = false, ReportedTouches = false; // Each warning comes once.
		BackgroundThread Background; // Last, so that it finishes before anything else goes.
	};

	// ------------------------------------------------------------------
	// Keeping the scene and the physics in step

	// Pairs of objects that can touch at once. Room is set aside for all of them, but memory that is
	// never used costs nothing.
	static uint32_t MostTouches(uint32_t maxBodies) { return std::clamp<uint32_t>(maxBodies, 1024, 65536); }

	PhysicsSystem::World::World(const glm::vec3& gravity, uint32_t maxBodies)
		: Touches(maxBodies, StepSeconds), Scratch(MostTouches(maxBodies) * (JPH::ContactConstraintManager::cMaxConstraintSize + 32) + 8 * 1024 * 1024)
	{
		Physics.Init(maxBodies, 0, MostTouches(maxBodies) * 2, MostTouches(maxBodies), Groups, GroupFilter, PairFilter);
		Physics.SetGravity(ToJolt(gravity));
		Physics.SetContactListener(&Touches);
		AwakeInStep.resize(maxBodies);
	}

	entt::entity PhysicsSystem::World::FindBodyAbove(Scene& scene, entt::entity entity)
	{
		const entt::registry& registry = scene.GetRegistry();
		if (!registry.all_of<HierarchyComponent>(entity))
			return entt::null;
		for (Entity above = scene.GetParent(Entity(entity, &scene)); above; above = above.GetParent())
			if (HasBody(registry, above))
				return above;
		return entt::null;
	}

	// How an object lies inside the one whose body it belongs to. Nothing if it doesn't belong to that one.
	std::optional<glm::mat4> PhysicsSystem::World::FindPlaceIn(Scene& scene, entt::entity entity, entt::entity body)
	{
		const entt::registry& registry = scene.GetRegistry();
		glm::mat4 place(1.0f);
		for (Entity here(entity, &scene); here; here = here.GetParent())
		{
			if (here == Entity(body, &scene))
				return place;
			if (HasBody(registry, here))
				return std::nullopt;
			if (const auto* transform = registry.try_get<TransformComponent>(here))
				place = transform->GetTransform() * place;
		}
		return std::nullopt;
	}

	// Usually its component. A character doesn't need one, and neither does a sensor on a moving object:
	// it goes along with it.
	const Rigidbody3DComponent* PhysicsSystem::World::SettingsOf(Scene& scene, entt::entity entity)
	{
		static const Rigidbody3DComponent goesAlong(BodyType::Kinematic);
		static const Rigidbody3DComponent isAway = [] { Rigidbody3DComponent away(BodyType::Kinematic); away.IsEnabled = false; return away; }();
		const entt::registry& registry = scene.GetRegistry();
		if (const auto* character = registry.try_get<CharacterComponent>(entity); character && registry.all_of<Collider3DComponent>(entity))
			return character->IsEnabled ? &goesAlong : &isAway;
		if (const auto* settings = registry.try_get<Rigidbody3DComponent>(entity))
			return settings;
		const auto* collider = registry.try_get<Collider3DComponent>(entity);
		return collider && collider->IsSensor && FindBodyAbove(scene, entity) != entt::null ? &goesAlong : nullptr;
	}

	// A collider that hangs from a moving object is a part of that one, not a wall in the way. Only
	// sensors keep a body of their own, because a body can't be solid in one place and open in another.
	bool PhysicsSystem::World::BelongsHere(Scene& scene, entt::entity entity, const Rigidbody3DComponent* settings, const Collider3DComponent* collider)
	{
		if (settings || !collider)
			return settings != nullptr;
		return collider->IsSensor || FindBodyAbove(scene, entity) == entt::null;
	}

	// Finds the bodies of which a part has changed, moved, come or gone.
	void PhysicsSystem::World::CompareParts(Scene& scene)
	{
		entt::registry& registry = scene.GetRegistry();
		const auto& colliders = registry.storage<Collider3DComponent>();
		const auto& transforms = registry.storage<TransformComponent>();
		const auto& renderers = registry.storage<MeshRendererComponent>();

		const auto isSame = [&](const Object& object, const Part& part)
		{
			if (!colliders.contains(part.Entity) || !transforms.contains(part.Entity) || HasBody(registry, part.Entity))
				return false;
			const Collider3DComponent& collider = colliders.get(part.Entity);
			if ((collider != part.Collider && collider == collider) || MeshOf(renderers, part.Entity, &collider) != part.Mesh)
				return false;
			const auto place = FindPlaceIn(scene, part.Entity, object.Entity);
			return place && *place == part.Place;
		};
		for (const uint32_t slot : WithParts)
		{
			Object& object = Objects[slot];
			object.HasNewParts |= !std::all_of(object.Below.begin(), object.Below.end(), [&](const Part& part) { return isSame(object, part); });
		}

		for (const entt::entity entity : registry.view<Collider3DComponent, HierarchyComponent, TransformComponent>(entt::exclude<PhysicsLink, PartLink, Rigidbody3DComponent, CharacterComponent>))
		{
			if (colliders.get(entity).IsSensor)
				continue;
			const entt::entity above = FindBodyAbove(scene, entity);
			const auto* link = above != entt::null ? registry.try_get<PhysicsLink>(above) : nullptr;
			if (link && Objects[link->Slot].Entity == above)
				Objects[link->Slot].HasNewParts = true;
		}
	}

	void PhysicsSystem::World::ReleaseParts(Scene& scene, Object& object, uint32_t slot)
	{
		entt::registry& registry = scene.GetRegistry();
		for (const Part& part : object.Below)
		{
			const auto* link = registry.valid(part.Entity) ? registry.try_get<PartLink>(part.Entity) : nullptr;
			if (link && link->Slot == slot)
				registry.remove<PartLink>(part.Entity);
		}
		if (!object.Below.empty())
			WithParts.erase(std::remove(WithParts.begin(), WithParts.end(), slot), WithParts.end());
		object.Below.clear();
	}

	void PhysicsSystem::World::CollectParts(Scene& scene, uint32_t slot)
	{
		Object& object = Objects[slot];
		ReleaseParts(scene, object, slot);
		object.HasNewParts = false;
		entt::registry& registry = scene.GetRegistry();
		if (object.IsFlat || !HasBody(registry, object.Entity))
			return;

		const auto& renderers = registry.storage<MeshRendererComponent>();
		const std::function<void(Entity)> search = [&](Entity above)
		{
			for (const Entity below : scene.GetChildren(above))
			{
				if (HasBody(registry, below) || registry.all_of<RigidbodyComponent>(below))
					continue; // It goes its own way.
				const auto* collider = registry.try_get<Collider3DComponent>(below);
				if (collider && registry.all_of<TransformComponent>(below) && !collider->IsSensor)
				{
					object.Below.push_back({ below, *collider, MeshOf(renderers, below, collider), FindPlaceIn(scene, below, object.Entity).value_or(glm::mat4(1.0f)) });
					registry.emplace_or_replace<PartLink>(below, PartLink{ slot });
				}
				search(below);
			}
		};
		search(Entity(object.Entity, &scene));
		if (!object.Below.empty())
			WithParts.push_back(slot);
	}

	void PhysicsSystem::World::Synchronise(Scene& scene, float passed)
	{
		MakeMissingBodies(scene);
		CompareParts(scene);
		entt::registry& registry = scene.GetRegistry();
		Carried.clear();
		Children.clear();
		Walkers.clear();

		const auto& links = registry.storage<PhysicsLink>();
		const auto& transforms = registry.storage<TransformComponent>();
		const auto& solidSettings = registry.storage<Rigidbody3DComponent>();
		const auto& solidColliders = registry.storage<Collider3DComponent>();
		const auto& flatSettings = registry.storage<RigidbodyComponent>();
		const auto& flatColliders = registry.storage<ColliderComponent>();
		const auto& hierarchy = registry.storage<HierarchyComponent>();
		const auto& heard = registry.storage<TouchComponent>();
		const auto& renderers = registry.storage<MeshRendererComponent>();
		const auto& characters = registry.storage<CharacterComponent>();

		// A body that hangs below others goes its own way, whatever they do, unless one of them has grown.
		scene.GetHierarchyVersion(); // Links the parents, so that the threads only read them.
		const auto isSameSize = [&](const Object& object)
		{
			glm::vec3 scale = object.SeenLocal.Scale;
			for (entt::entity above = hierarchy.get(object.Entity).Parent; above != entt::null; above = hierarchy.contains(above) ? hierarchy.get(above).Parent : entt::entity(entt::null))
			{
				if (!transforms.contains(above))
					continue;
				const glm::vec3& grows = transforms.get(above).Scale;
				if (grows.x != grows.y || grows.x != grows.z)
					return false; // Stretched in one direction only: that takes the long way.
				scale *= grows;
			}
			return IsSameScale(scale, object.SeenWorld.Scale);
		};

		// Most objects are as they were. Finding that out only reads, so threads can share it.
		ParallelForRanges(Objects.size(), 1024, [&](size_t begin, size_t end)
		{
			for (size_t slot = begin; slot < end; ++slot)
			{
				Object& object = Objects[slot];
				const entt::entity entity = object.Entity;
				object.IsUnchanged = entity == entt::null || (!object.Walker && !characters.contains(entity) && !object.IsCarried && !object.HasNewParts
					&& links.contains(entity) && links.get(entity).Slot == slot && hierarchy.contains(entity) == object.IsChild
					&& (!object.IsChild || (object.Type == BodyType::Dynamic && !object.IsFlat))
					&& transforms.contains(entity) && transforms.get(entity) == object.SeenLocal && heard.contains(entity) == object.IsHeard);
				if (!object.IsUnchanged || entity == entt::null)
					continue;
				const auto* settings = TryGet(solidSettings, entity);
				const auto* collider = TryGet(solidColliders, entity);
				if (const auto* flat = std::get_if<FlatParts>(&object.Parts))
					object.IsUnchanged = !settings && !collider && flat->HasSameSettings(TryGet(flatSettings, entity)) && flat->HasSameCollider(TryGet(flatColliders, entity));
				else
				{
					const SolidParts& solid = std::get<SolidParts>(object.Parts);
					object.IsUnchanged = solid.HasSameSettings(settings) && solid.HasSameCollider(collider) && MeshOf(renderers, entity, collider) == solid.Mesh && (!object.IsChild || (settings && isSameSize(object)));
				}
			}
		});

		for (uint32_t slot = 0; slot < Objects.size(); ++slot)
		{
			if (Objects[slot].IsUnchanged)
			{
				if (Objects[slot].IsChild)
					Children.push_back(slot);
				continue;
			}
			const entt::entity entity = Objects[slot].Entity;
			const bool isKnown = links.contains(entity) && links.get(entity).Slot == slot;
			if (isKnown && transforms.contains(entity))
			{
				const TransformComponent& local = transforms.get(entity);
				const auto* settings = SettingsOf(scene, entity);
				const auto* collider = TryGet(solidColliders, entity);
				if (Objects[slot].IsFlat && !settings && !collider && flatSettings.contains(entity))
				{
					Compare(scene, slot, local, &flatSettings.get(entity), TryGet(flatColliders, entity), passed);
					continue;
				}
				if (!Objects[slot].IsFlat && BelongsHere(scene, entity, settings, collider))
				{
					Compare(scene, slot, local, settings, collider, passed);
					continue;
				}
			}

			if (isKnown)
				registry.remove<PhysicsLink>(entity);
			DestroyBody(Objects[slot]);
			ReleaseParts(scene, Objects[slot], slot);
			Objects[slot] = Object();
			Free.push_back(slot);
		}

		New.clear();
		for (const entt::entity entity : registry.view<Collider3DComponent, TransformComponent>(entt::exclude<PhysicsLink, PartLink>))
			New.push_back(entity);
		for (const entt::entity entity : registry.view<Rigidbody3DComponent, TransformComponent>(entt::exclude<PhysicsLink, Collider3DComponent>))
			New.push_back(entity);
		for (const entt::entity entity : registry.view<RigidbodyComponent, TransformComponent>(entt::exclude<PhysicsLink, Collider3DComponent, Rigidbody3DComponent>))
			New.push_back(entity);
		if (!New.empty())
			Add(scene, New);
	}

	template <typename Settings, typename Collider>
	void PhysicsSystem::World::Compare(Scene& scene, uint32_t slot, const TransformComponent& local, const Settings* settings, const Collider* collider, float passed)
	{
		Object& object = Objects[slot];
		auto& parts = std::get<Parts<Settings, Collider>>(object.Parts);
		const bool wasChild = object.IsChild;
		object.IsChild = scene.GetRegistry().all_of<HierarchyComponent>(object.Entity);
		const bool isHeard = scene.GetRegistry().all_of<TouchComponent>(object.Entity), sameHearing = isHeard == object.IsHeard;
		const bool sameSettings = parts.HasSameSettings(settings), sameCollider = parts.HasSameCollider(collider);
		if (isHeard && !sameHearing)
			Touches.Log.Repeat(object.Entity);
		object.IsHeard = isHeard;
		if (object.IsCarried) // If it doesn't move on, only the rest of the way is left.
			object.CarryFrom = object.CarryTo;
		bool sameParts = !object.HasNewParts;
		if constexpr (std::is_same_v<Collider, Collider3DComponent>)
		{
			const AssetID mesh = MeshOf(scene.GetRegistry().storage<MeshRendererComponent>(), object.Entity, collider);
			sameParts = sameParts && mesh == parts.Mesh;
			parts.Mesh = mesh;
		}

		const bool wasWalker = static_cast<bool>(object.Walker), isWalker = !object.IsFlat && collider && scene.GetRegistry().all_of<CharacterComponent>(object.Entity);
		if (object.IsChild || wasChild || !sameSettings || !sameCollider || !sameParts || !sameHearing || wasWalker != isWalker || local != object.SeenLocal)
		{
			const TransformComponent world = WorldTransform(scene, object.Entity, local, object.IsFlat);
			// A dynamic object goes its own way when its parent moves. Everything else goes along.
			const bool goesAlong = !object.GoesItsOwnWay() && (object.IsChild || wasChild);
			const TransformComponent& now = goesAlong ? world : local;
			const TransformComponent& before = goesAlong ? object.SeenWorld : object.SeenLocal;
			// The depth of a flat object is not the physics' business.
			const bool wasShifted = object.IsFlat ? now.GetPosition2D() != before.GetPosition2D() : now.Position != before.Position;
			const bool wasTurned = now.Rotation != before.Rotation, wasMoved = wasShifted || wasTurned;

			// A sensor that is made solid can take another shape.
			const bool sameShape = sameParts && parts.HasSameShape(collider) && IsSameScale(world.Scale, object.SeenWorld.Scale)
				&& (!collider || !parts.HasCollider || collider->IsSensor == parts.Collider.IsSensor);
			const bool sameKind = sameSettings || (settings && parts.HasSettings && AskForSameBody(*settings, parts.Settings));

			const Pose carryFrom = PoseOf(object.SeenWorld);
			Pose pose = PoseOf(world);
			if (object.GoesItsOwnWay() && !object.Body.IsInvalid())
			{
				// The transform is a little behind the physics, because it is drawn between two steps. So
				// whatever the game left alone stays as the physics has it. Otherwise something that is
				// only turned in every frame would be held back.
				pose.Position = wasShifted ? pose.Position : object.Current.Position;
				pose.Rotation = wasTurned ? pose.Rotation : object.Current.Rotation;
			}
			parts.Set(settings, collider);
			object.Type = TypeOf(parts.Settings);
			object.SeenLocal = local;
			object.SeenWorld = world;
			if constexpr (std::is_same_v<Collider, Collider3DComponent>)
				SynchroniseWalker(scene, slot, pose);

			if (!sameShape || !sameKind || wasWalker != isWalker)
			{
				const Pose place = wasMoved || object.Body.IsInvalid() ? pose : object.Current;
				DestroyBody(object);
				if (CreateBody(scene, slot, place))
				{
					Bodies.AddBody(object.Body, JPH::EActivation::Activate);
					WakeAround(FindBody(&object)->GetWorldSpaceBounds());
				}
			}
			else if (!object.Body.IsInvalid())
			{
				if (!sameSettings || !sameCollider || !sameHearing)
				{
					JPH::Body& body = *FindBody(&object);
					const JoltLayers::Rules rules = RulesOf(parts.Collider);
					body.SetFriction(Positive(parts.Collider.Friction));
					body.SetRestitution(Positive(parts.Collider.Restitution));
					body.SetUserData(DataOf(slot).Pack());
					Touches.SetSurfaces(slot, SurfacesOf(object));
					body.SetIsSensor(parts.Collider.IsSensor);
					body.SetCollideKinematicVsNonDynamic(parts.Collider.IsSensor);
					body.SetCollisionGroup(FullFilter.GroupFor(rules));
					Bodies.SetObjectLayer(object.Body, JoltLayers::Pack(rules, !body.IsStatic()));
					if (JPH::MotionProperties* motion = body.GetMotionPropertiesUnchecked())
					{
						motion->SetGravityFactor(Finite(parts.Settings.GravityScale));
						motion->SetLinearDamping(Damping(parts.Settings.LinearDamping));
						motion->SetAngularDamping(Damping(parts.Settings.AngularDamping));
					}
					WakeAround(body.GetWorldSpaceBounds());
				}

				if (wasMoved && object.Type == BodyType::Kinematic && !object.Walker)
				{
					const float time = std::max(passed, StepSeconds);
					if (glm::distance(carryFrom.Position, pose.Position) > FastestCarry * time || AngleBetween(carryFrom.Rotation, pose.Rotation) > FastestCarryTurn * time)
						Teleport(object, pose);
					else
					{
						object.IsCarried = true;
						object.CarryFrom = carryFrom;
						object.CarryTo = pose;
					}
				}
				else if (wasMoved)
					Teleport(object, pose);
			}
		}
		else if constexpr (std::is_same_v<Collider, Collider3DComponent>)
			SynchroniseWalker(scene, slot, object.Current);

		if (object.IsCarried)
			Carried.push_back(slot);
		if (object.IsChild && object.GoesItsOwnWay())
			Children.push_back(slot);
		if (object.Walker && !object.Body.IsInvalid())
			Walkers.push_back(slot);
	}

	// Gives a character what it walks with, and takes it away again.
	void PhysicsSystem::World::SynchroniseWalker(Scene& scene, uint32_t slot, const Pose& pose)
	{
		Object& object = Objects[slot];
		const auto& parts = std::get<SolidParts>(object.Parts);
		const auto* character = scene.GetRegistry().try_get<CharacterComponent>(object.Entity);
		if (!character || !parts.HasCollider)
		{
			object.Walker.reset();
			return;
		}
		object.WalkerMass = std::max(Positive(character->Mass), 0.001f);
		const JPH::RefConst<JPH::Shape> shape = Shapes.Get(parts.Collider, object.SeenWorld.Scale, parts.Mesh, false);
		const bool comesBack = object.WasWalkerOff && parts.Settings.IsEnabled;
		object.WasWalkerOff = !parts.Settings.IsEnabled;
		if (object.Walker && !comesBack)
			object.Walker->SetShape(*shape);
		else
		{
			object.Walker = std::make_unique<JoltWalker>(Physics, *shape, pose.Position, pose.Rotation);
			object.Walker->SetVelocity(comesBack && IsFinite(character->Velocity) ? character->Velocity : object.LinearVelocity);
		}
	}

	// The shapes of many meshes at once, on several threads. Otherwise each one is made when it is needed.
	void PhysicsSystem::World::PrepareMeshes(Scene& scene, const std::vector<entt::entity>& entities)
	{
		const entt::registry& registry = scene.GetRegistry();
		const auto& renderers = scene.GetRegistry().storage<MeshRendererComponent>();
		std::vector<JoltShapes::Wanted> wanted;
		for (const entt::entity entity : entities)
		{
			const auto* collider = registry.try_get<Collider3DComponent>(entity);
			if (!collider || !collider->UsesMesh())
				continue;
			const auto* settings = SettingsOf(scene, entity);
			const entt::entity body = settings ? entity : FindBodyAbove(scene, entity);
			const BodyType type = settings ? settings->Type : body != entt::null ? registry.get<Rigidbody3DComponent>(body).Type : BodyType::Static;
			wanted.push_back({ MeshOf(renderers, entity, collider), collider->Type == Collider3DType::Mesh && type != BodyType::Dynamic && !collider->IsSensor });
		}
		Shapes.Prepare(wanted);
	}

	void PhysicsSystem::World::Add(Scene& scene, const std::vector<entt::entity>& entities)
	{
		entt::registry& registry = scene.GetRegistry();
		NewBodies.clear();
		if (entities.size() > 1)
			PrepareMeshes(scene, entities);
		for (const entt::entity entity : entities)
		{
			const auto* settings = SettingsOf(scene, entity);
			const auto* collider = registry.try_get<Collider3DComponent>(entity);
			const auto* flatSettings = registry.try_get<RigidbodyComponent>(entity);
			const bool isFlat = flatSettings && !settings && !collider;
			if (!isFlat && !BelongsHere(scene, entity, settings, collider))
				continue;
			if (flatSettings && !isFlat && !ReportedBoth)
			{
				PIL_CORE_WARN("An object has both flat and 3D physics components. Only the 3D ones count.");
				ReportedBoth = true;
			}

			if (Free.empty())
			{
				Free.push_back(static_cast<uint32_t>(Objects.size()));
				Objects.emplace_back();
			}
			const uint32_t slot = Free.back();
			Free.pop_back();
			registry.emplace<PhysicsLink>(entity, PhysicsLink{ slot });

			Object& object = Objects[slot];
			object.Entity = entity;
			object.IsFlat = isFlat;
			object.IsChild = registry.all_of<HierarchyComponent>(entity);
			object.IsHeard = registry.all_of<TouchComponent>(entity);
			if (isFlat)
				object.Parts.emplace<FlatParts>().Set(flatSettings, registry.try_get<ColliderComponent>(entity));
			else
			{
				SolidParts& parts = object.Parts.emplace<SolidParts>();
				parts.Set(settings, collider);
				parts.Mesh = MeshOf(registry.storage<MeshRendererComponent>(), entity, collider);
			}
			object.Type = std::visit([](const auto& parts) { return TypeOf(parts.Settings); }, object.Parts);
			object.SeenLocal = registry.get<TransformComponent>(entity);
			object.SeenWorld = WorldTransform(scene, entity, object.SeenLocal, isFlat);
			if (!isFlat)
				SynchroniseWalker(scene, slot, PoseOf(object.SeenWorld));
			if (object.IsChild && object.GoesItsOwnWay())
				Children.push_back(slot);
			if (object.Walker)
				Walkers.push_back(slot);
			if (IsAlongside)
			{
				object.Previous = object.Current = PoseOf(object.SeenWorld);
				MissingBodies.push_back(slot);
			}
			else if (CreateBody(scene, slot, PoseOf(object.SeenWorld)))
				NewBodies.push_back(object.Body);
		}
		AddBodies();
	}

	void PhysicsSystem::World::MakeMissingBodies(Scene& scene)
	{
		NewBodies.clear();
		for (const uint32_t slot : MissingBodies)
		{
			if (Objects[slot].Body.IsInvalid() && CreateBody(scene, slot, Objects[slot].Current))
				NewBodies.push_back(Objects[slot].Body);
		}
		MissingBodies.clear();
		AddBodies();
	}

	void PhysicsSystem::World::AddBodies()
	{
		if (NewBodies.empty())
			return;

		// All at once: Jolt then sorts them into its search tree properly.
		const int count = static_cast<int>(NewBodies.size());
		const JPH::BodyInterface::AddState state = Bodies.AddBodiesPrepare(NewBodies.data(), count);
		Bodies.AddBodiesFinalize(NewBodies.data(), count, state, JPH::EActivation::Activate);
	}

	bool PhysicsSystem::World::CreateBody(Scene& scene, uint32_t slot, const Pose& pose)
	{
		CollectParts(scene, slot);
		Object& object = Objects[slot];
		object.Previous = object.Current = object.WalkerDrawn = pose;
		object.IsCarried = false;
		if (!std::visit([](const auto& parts) { return parts.Settings.IsEnabled; }, object.Parts))
			return false;

		const JPH::BodyCreationSettings settings = std::visit([&](const auto& parts) { return Describe(slot, parts, pose); }, object.Parts);
		JPH::Body* body = Bodies.CreateBody(settings);
		if (!body)
		{
			if (!ReportedFull)
				PIL_CORE_ERROR("The physics is full: only {} objects take part. Pass a higher number to PhysicsSystem.", Physics.GetMaxBodies());
			ReportedFull = true;
			return false;
		}
		object.Body = body->GetID();
		object.IsAwake = !body->IsStatic();
		Touches.SetSurfaces(slot, SurfacesOf(object));

		// Flat things are a thousand times lighter than 3D ones of the same size. Jolt takes the turning
		// resistance of the small ones for a mistake, and puts a far larger one in its place.
		if (object.IsFlat && body->IsDynamic() && settings.mAllowedDOFs == JPH::EAllowedDOFs::Plane2D)
			body->GetMotionProperties()->SetInverseInertia(JPH::Vec3(0.0f, 0.0f, 1.0f / settings.mMassPropertiesOverride.mInertia(2, 2)), JPH::Quat::sIdentity());
		return true;
	}

	// Its own collider, joined with those of the parts below it
	JPH::RefConst<JPH::Shape> PhysicsSystem::World::MakeShape(const Object& object, const SolidParts& parts)
	{
		const bool canBeExact = !object.GoesItsOwnWay() && !parts.Collider.IsSensor;
		if (object.Below.empty())
			return Shapes.Get(parts.Collider, object.SeenWorld.Scale, parts.Mesh, canBeExact);
		std::vector<JoltShapes::Part> all;
		if (parts.HasCollider)
			all.push_back({ Shapes.Get(parts.Collider, object.SeenWorld.Scale, parts.Mesh, canBeExact) });
		const glm::mat4 scale = glm::scale(glm::mat4(1.0f), object.SeenWorld.Scale);
		for (const Part& part : object.Below)
		{
			TransformComponent place;
			place.SetFromMatrix(scale * part.Place);
			const Pose pose = PoseOf(place);
			all.push_back({ Shapes.Get(part.Collider, place.Scale, part.Mesh, canBeExact), pose.Position, pose.Rotation });
		}
		return JoltShapes::Join(all);
	}

	std::vector<JoltTouches::Surface> PhysicsSystem::World::SurfacesOf(const Object& object) const
	{
		std::vector<JoltTouches::Surface> surfaces;
		const auto* parts = std::get_if<SolidParts>(&object.Parts);
		if (!parts || object.Below.empty())
			return surfaces;
		const auto add = [&](const Collider3DComponent& collider) { surfaces.push_back({ Positive(collider.Friction), Positive(collider.Restitution), ResistanceOf(collider) }); };
		if (parts->HasCollider)
			add(parts->Collider);
		for (const Part& part : object.Below)
			add(part.Collider);
		return surfaces;
	}

	JoltBodyData PhysicsSystem::World::DataOf(uint32_t slot) const
	{
		const Object& object = Objects[slot];
		const float resistance = std::visit([](const auto& parts) { return ResistanceOf(parts.Collider); }, object.Parts);
		return { slot, !object.Below.empty(), object.IsFlat, object.IsHeard, !object.Joints.empty(), resistance };
	}

	template <typename Settings, typename Collider>
	JPH::BodyCreationSettings PhysicsSystem::World::Describe(uint32_t slot, const Parts<Settings, Collider>& parts, const Pose& pose)
	{
		static constexpr bool isFlat = std::is_same_v<Settings, RigidbodyComponent>;
		const Object& object = Objects[slot];
		const Settings& from = parts.Settings;
		// Who it touches is one answer for the whole body. If it has no collider, its first part decides.
		const bool hasCollider = parts.HasCollider || !object.Below.empty();
		const Collider& collider = [&]() -> const Collider&
		{
			if constexpr (!isFlat)
				if (!parts.HasCollider && !object.Below.empty())
					return object.Below[0].Collider;
			return parts.Collider;
		}();
		const JPH::EAllowedDOFs axes = FreeAxes(from);
		JPH::EMotionType type = ToJolt(object.Type);
		if (type == JPH::EMotionType::Dynamic && axes == JPH::EAllowedDOFs::None)
			type = JPH::EMotionType::Static; // Locked all round. Jolt can't handle a body that is free to do nothing.

		JPH::RefConst<JPH::Shape> shape;
		if (!hasCollider)
			shape = new JPH::EmptyShape();
		else if constexpr (isFlat)
			shape = Shapes.Get(collider);
		else
			shape = MakeShape(object, parts);

		const JoltLayers::Rules rules = RulesOf(collider);
		JPH::BodyCreationSettings settings(shape, ToJolt(pose.Position), ToJolt(pose.Rotation), type, JoltLayers::Pack(rules, type != JPH::EMotionType::Static));
		settings.mCollisionGroup = FullFilter.GroupFor(rules);
		settings.mUserData = DataOf(slot).Pack();
		settings.mFriction = Positive(collider.Friction);
		settings.mRestitution = Positive(collider.Restitution);
		settings.mIsSensor = collider.IsSensor;
		settings.mCollideKinematicVsNonDynamic = collider.IsSensor; // It also notices a player that the game moves itself.
		if (type == JPH::EMotionType::Static)
			return settings;

		settings.mLinearDamping = Damping(from.LinearDamping);
		settings.mAngularDamping = Damping(from.AngularDamping);
		settings.mGravityFactor = Finite(from.GravityScale);
		settings.mLinearVelocity = ToJolt(object.LinearVelocity);
		settings.mAngularVelocity = ToJolt(object.AngularVelocity);
		if constexpr (isFlat)
			settings.mAllowedDOFs = JPH::EAllowedDOFs::Plane2D;
		if (type == JPH::EMotionType::Kinematic)
		{
			// Nothing can push it, so its mass doesn't matter. Jolt can't work out that of a mesh.
			settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
			settings.mMassPropertiesOverride.mMass = 1.0f;
			settings.mMassPropertiesOverride.mInertia = JPH::Mat44::sIdentity();
			settings.mAllowSleeping = !object.Walker; // It may walk on at any time.
			return settings;
		}

		settings.mAllowedDOFs = axes;
		// Look for walls along the whole way of a step, not only at its end, or fast things jump through
		// thin ones. Jolt only does it for what moves far enough, so slow things cost nothing extra.
		// Without a collider there is nothing to look with, and nothing that could hit a wall.
		if (hasCollider)
			settings.mMotionQuality = JPH::EMotionQuality::LinearCast;

		float mass = 0.0f;
		if constexpr (!isFlat)
			mass = Positive(from.Mass);
		JPH::MassProperties& given = settings.mMassPropertiesOverride;
		if (!hasCollider) // Nothing to work a mass out from: a ball one metre wide.
		{
			settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
			given.mMass = mass > 0.0f ? mass : 1.0f;
			given.mInertia = JPH::Mat44::sScale(0.1f * given.mMass);
		}
		else if constexpr (isFlat)
		{
			settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
			given = collider.Type == ColliderType::Circle ? JoltShapes::FlatDisc(collider) : shape->GetMassProperties();
		}
		else if (mass > 0.0f)
		{
			settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
			given.mMass = mass;
		}
		if constexpr (!isFlat)
			if (const float bulk = Positive(from.Bulk); bulk > 0.0f && hasCollider)
			{
				given = shape->GetMassProperties();
				if (mass > 0.0f)
					given.ScaleToMass(mass);
				settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
				given.mInertia += JPH::Mat44::sScale(given.mMass * bulk * bulk);
				given.mInertia.SetColumn4(3, JPH::Vec4(0.0f, 0.0f, 0.0f, 1.0f));
			}
		return settings;
	}

	void PhysicsSystem::World::DestroyBody(Object& object)
	{
		if (object.Body.IsInvalid())
			return;
		while (!object.Joints.empty()) // They come back as soon as there is a body again.
			Disconnect(object.Joints.back());
		const JPH::Body& body = *FindBody(&object);
		const JPH::AABox box = body.GetWorldSpaceBounds();
		if (!body.IsStatic() && !object.Walker)
		{
			object.LinearVelocity = FromJolt(body.GetLinearVelocity());
			object.AngularVelocity = FromJolt(body.GetAngularVelocity());
		}
		Bodies.RemoveBody(object.Body);
		Bodies.DestroyBody(object.Body);
		object.Body = JPH::BodyID();
		WakeAround(box); // What rested on it has to fall.
	}

	void PhysicsSystem::World::Teleport(Object& object, const Pose& pose)
	{
		if (object.Walker)
		{
			// Games turn their characters in every frame. That must not hold them up.
			object.Walker->Turn(pose.Rotation);
			object.Previous.Rotation = object.Current.Rotation = object.WalkerDrawn.Rotation = pose.Rotation;
			if (pose.Position == object.Current.Position)
				return;
			object.WalkerDrawn = pose;
			object.Walker->Place(pose.Position);
		}
		const JPH::AABox before = FindBody(&object)->GetWorldSpaceBounds();
		Bodies.SetPositionAndRotation(object.Body, ToJolt(pose.Position), ToJolt(pose.Rotation), JPH::EActivation::Activate);
		// Something that was only turned keeps moving smoothly, and the other way round.
		if (object.Type != BodyType::Dynamic || pose.Position != object.Current.Position)
			object.Previous.Position = pose.Position;
		if (object.Type != BodyType::Dynamic || pose.Rotation != object.Current.Rotation)
			object.Previous.Rotation = pose.Rotation;
		object.Current = pose;
		if (object.Type == BodyType::Kinematic) // The game has taken over, so its old speed is no longer wanted.
			Bodies.SetLinearAndAngularVelocity(object.Body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
		object.IsCarried = false;
		WakeAround(before);
		WakeAround(FindBody(&object)->GetWorldSpaceBounds());
	}

	void PhysicsSystem::World::WakeAround(JPH::AABox box)
	{
		box.ExpandBy(JPH::Vec3::sReplicate(0.05f));
		Bodies.ActivateBodiesInAABox(box, JPH::BroadPhaseLayerFilter(), JPH::ObjectLayerFilter());
	}

	PhysicsSystem::World::Object* PhysicsSystem::World::Find(Scene& scene, entt::entity entity)
	{
		entt::registry& registry = scene.GetRegistry();
		if (!registry.valid(entity) || !registry.all_of<TransformComponent>(entity) || !(HasBody(registry, entity) || registry.all_of<RigidbodyComponent>(entity)))
			return nullptr;
		if (!registry.all_of<PhysicsLink>(entity))
			Add(scene, { entity });
		const auto* link = registry.try_get<PhysicsLink>(entity);
		return link ? &Objects[link->Slot] : nullptr;
	}

	// Of an object that was made while a step runs alongside, it waits for that step to end.
	PhysicsSystem::World::Object* PhysicsSystem::World::FindWithBody(Scene& scene, entt::entity entity)
	{
		Object* object = Find(scene, entity);
		if (object && object->Body.IsInvalid() && !MissingBodies.empty())
		{
			WaitForBodies();
			MakeMissingBodies(scene);
		}
		return object;
	}

	JPH::Body* PhysicsSystem::World::FindBody(const Object* object)
	{
		return object && !object->Body.IsInvalid() ? Physics.GetBodyLockInterfaceNoLock().TryGetBody(object->Body) : nullptr;
	}

	// ------------------------------------------------------------------
	// Joints

	// Before every step, so that whoever steers a motor sees it move right away.
	void PhysicsSystem::World::SynchroniseJoints(Scene& scene)
	{
		entt::registry& registry = scene.GetRegistry();
		const auto& components = registry.storage<JointComponent>();
		if (components.empty() && Joints.size() == FreeJoints.size())
			return;
		const auto& links = registry.storage<PhysicsLink>();
		const auto& jointLinks = registry.storage<JointLink>();

		// Most joints are the same ones as before, and only their motors get something new to do. Each thread
		// takes care of its own.
		scene.GetHierarchyVersion(); // Links the parents, so that the threads only read them.
		registry.storage<HierarchyComponent>();
		ParallelForRanges(Joints.size(), 128, [&](size_t begin, size_t end)
		{
			for (size_t number = begin; number < end; ++number)
			{
				Joint& joint = Joints[number];
				joint.IsDone = joint.Entity == entt::null;
				if (joint.IsDone || !joint.Constraint || !joint.HasStarted || !jointLinks.contains(joint.Entity) || jointLinks.get(joint.Entity).Slot != number
					|| !components.contains(joint.Entity) || !links.contains(joint.Entity) || links.get(joint.Entity).Slot != joint.Self)
					continue;
				const JointComponent& now = components.get(joint.Entity);
				if (!now.AsksForSameJoint(joint.Seen) || FindPartner(scene, joint.Entity, now) != joint.Other)
					continue;
				joint.IsDone = true;
				if (now.HasSameMotor(joint.Seen))
					continue;
				joint.Seen = now;
				JoltJoints::SetMotor(*joint.Constraint, now, joint.Zero);
				// Waking somebody up is not for threads.
				joint.IsDone = now.Motor == JointMotor::Off || Objects[joint.Self].IsAwake;
				joint.WakesUp = !joint.IsDone;
			}
		});

		for (uint32_t number = 0; number < Joints.size(); ++number)
		{
			Joint& joint = Joints[number];
			if (joint.IsDone)
				continue;
			if (joint.WakesUp)
			{
				joint.WakesUp = false;
				Bodies.ActivateConstraint(joint.Constraint);
				continue;
			}
			const bool isKnown = jointLinks.contains(joint.Entity) && jointLinks.get(joint.Entity).Slot == number;
			if (!isKnown || !components.contains(joint.Entity) || !links.contains(joint.Entity))
			{
				Disconnect(number);
				if (isKnown)
					registry.remove<JointLink>(joint.Entity);
				joint = Joint();
				FreeJoints.push_back(number);
				continue;
			}

			const JointComponent& now = components.get(joint.Entity);
			const uint32_t self = links.get(joint.Entity).Slot, other = FindPartner(scene, joint.Entity, now);
			const bool isSame = joint.HasStarted && self == joint.Self && other == joint.Other && now.AsksForSameJoint(joint.Seen);
			if (!isSame)
			{
				Disconnect(number);
				if (other != joint.Other || now.IsEnabled != joint.Seen.IsEnabled)
					joint.HasStarted = false; // Joined the way the two are now
			}
			if (!isSame || !now.HasSameMotor(joint.Seen))
			{
				joint.Self = self;
				joint.Other = other;
				joint.Seen = now;
				if (joint.Constraint)
				{
					JoltJoints::SetMotor(*joint.Constraint, now, joint.Zero);
					if (now.Motor != JointMotor::Off)
						Bodies.ActivateConstraint(joint.Constraint);
				}
			}
			if (!joint.Constraint)
				Connect(number);
		}

		std::vector<entt::entity> added;
		for (const entt::entity entity : registry.view<JointComponent, PhysicsLink>(entt::exclude<JointLink>))
			added.push_back(entity);
		std::sort(added.begin(), added.end()); // The same order every time, so that a scene always plays out the same way.
		for (const entt::entity entity : added)
		{
			if (FreeJoints.empty())
			{
				FreeJoints.push_back(static_cast<uint32_t>(Joints.size()));
				Joints.emplace_back();
			}
			const uint32_t number = FreeJoints.back();
			FreeJoints.pop_back();
			registry.emplace<JointLink>(entity, JointLink{ number });
			Joint& joint = Joints[number];
			joint.Entity = entity;
			joint.Self = links.get(entity).Slot;
			joint.Seen = registry.get<JointComponent>(entity);
			joint.Other = FindPartner(scene, entity, joint.Seen);
			Connect(number);
		}
	}

	uint32_t PhysicsSystem::World::FindPartner(Scene& scene, entt::entity entity, const JointComponent& joint)
	{
		const entt::registry& registry = scene.GetRegistry();
		if (joint.OtherUUID != 0)
		{
			const Entity other = scene.FindEntityByUUID(joint.OtherUUID);
			const auto* link = other && other != Entity(entity, &scene) ? registry.try_get<PhysicsLink>(other) : nullptr;
			return link ? link->Slot : NoSlot;
		}
		if (!registry.all_of<HierarchyComponent>(entity))
			return NoSlot;
		for (Entity above = scene.GetParent(Entity(entity, &scene)); above; above = above.GetParent())
		{
			if (const auto* link = registry.try_get<PhysicsLink>(above))
				return link->Slot;
		}
		return NoSlot;
	}

	void PhysicsSystem::World::Connect(uint32_t number)
	{
		Joint& joint = Joints[number];
		if (!joint.Seen.IsEnabled || (joint.Seen.OtherUUID != 0 && joint.Other == NoSlot))
			return;
		const Object& self = Objects[joint.Self];
		const Object* other = joint.Other != NoSlot ? &Objects[joint.Other] : nullptr;
		JPH::Body* selfBody = FindBody(&self);
		JPH::Body* otherBody = other ? FindBody(other) : &JPH::Body::sFixedToWorld;
		if (!selfBody || !otherBody || (!selfBody->IsDynamic() && !otherBody->IsDynamic()))
			return;

		if (!joint.HasStarted)
		{
			const Pose there = other ? PoseOf(*otherBody) : Pose(), here = PoseOf(*selfBody);
			const glm::quat back = glm::conjugate(there.Rotation);
			joint.Start = { back * (here.Position - there.Position), glm::normalize(back * here.Rotation) };
			joint.HasStarted = true;
		}
		const float rest = glm::length(joint.Seen.Rest);
		joint.Zero = joint.Seen.HasRest && std::isfinite(rest) && rest > 1e-6f ? joint.Seen.Rest / rest : joint.Start.Rotation;

		JointComponent settings = joint.Seen;
		const auto toPoint = [](const glm::vec3& point, const glm::vec3& scale) { return IsFinite(point * scale) ? point * scale : glm::vec3(0.0f); };
		JoltJoints::Frame onSelf, onOther;
		onSelf.Point = toPoint(settings.Anchor, self.SeenWorld.Scale);
		const float length = glm::length(settings.Axis);
		onSelf.Axis = std::isfinite(length) && length > 1e-6f ? settings.Axis / length : glm::vec3(0.0f, 0.0f, 1.0f);
		if (self.IsFlat && settings.Type == JointType::Ball) // On a plane that is a hinge.
		{
			settings.Type = JointType::Hinge;
			settings.Between(-settings.SwingLimit, settings.SwingLimit);
		}
		if (self.IsFlat && settings.Type == JointType::Hinge)
			onSelf.Axis = { 0.0f, 0.0f, 1.0f };
		onSelf.Side = JoltJoints::AnySideOf(onSelf.Axis);
		onOther.Point = settings.Type == JointType::Rope ? toPoint(settings.OtherAnchor, other ? other->SeenWorld.Scale : glm::vec3(1.0f)) : joint.Start.Position + joint.Start.Rotation * onSelf.Point;
		onOther.Axis = joint.Zero * onSelf.Axis;
		onOther.Side = joint.Zero * onSelf.Side;

		joint.Constraint = JoltJoints::Make(settings, *otherBody, onOther, *selfBody, onSelf);
		JoltJoints::SetMotor(*joint.Constraint, settings, joint.Zero);
		Physics.AddConstraint(joint.Constraint);
		Objects[joint.Self].Joints.push_back(number);
		if (other)
			Objects[joint.Other].Joints.push_back(number);
		if (other && !settings.Collides)
			Touches.KeepApart(self.Body, other->Body, true);
		MarkAsJoined(joint.Self);
		if (other)
			MarkAsJoined(joint.Other);
		Bodies.ActivateConstraint(joint.Constraint);
	}

	void PhysicsSystem::World::Disconnect(uint32_t number)
	{
		Joint& joint = Joints[number];
		if (!joint.Constraint)
			return;
		Physics.RemoveConstraint(joint.Constraint);
		joint.Constraint = nullptr;
		if (joint.Other != NoSlot && !joint.Seen.Collides)
			Touches.KeepApart(Objects[joint.Self].Body, Objects[joint.Other].Body, false);
		for (const uint32_t slot : { joint.Self, joint.Other })
		{
			if (slot == NoSlot)
				continue;
			std::vector<uint32_t>& joints = Objects[slot].Joints;
			joints.erase(std::remove(joints.begin(), joints.end(), number), joints.end());
			MarkAsJoined(slot);
			if (!FindBody(&Objects[slot])->IsStatic())
				Bodies.ActivateBody(Objects[slot].Body);
		}
	}

	// Jolt remembers who touches whom, so it has to look again.
	void PhysicsSystem::World::MarkAsJoined(uint32_t slot)
	{
		JPH::Body& body = *FindBody(&Objects[slot]);
		JoltBodyData data = JoltBodyData::Of(body);
		data.IsJoined = !Objects[slot].Joints.empty();
		body.SetUserData(data.Pack());
		Bodies.InvalidateContactCache(Objects[slot].Body);
	}

	const PhysicsSystem::World::Joint* PhysicsSystem::World::FindJoint(Scene& scene, entt::entity entity)
	{
		const entt::registry& registry = scene.GetRegistry();
		const auto* link = registry.valid(entity) ? registry.try_get<JointLink>(entity) : nullptr;
		return link && Joints[link->Slot].Entity == entity && Joints[link->Slot].HasStarted ? &Joints[link->Slot] : nullptr;
	}

	// How the object is turned now, compared to how it was when the joint started
	glm::quat PhysicsSystem::World::TurnOf(const Joint& joint)
	{
		const glm::quat other = joint.Other != NoSlot ? NowOf(Objects[joint.Other]).Rotation : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		return glm::normalize(glm::conjugate(other * joint.Zero) * NowOf(Objects[joint.Self]).Rotation);
	}

	// ------------------------------------------------------------------
	// Taking the steps

	void PhysicsSystem::World::Prepare(Scene& scene, float carryShare, float pushShare)
	{
		Carry(carryShare);
		for (const Push& push : Pushes)
		{
			const Object& object = Objects[push.Slot];
			const JPH::Body* body = object.Entity == push.Entity ? FindBody(&object) : nullptr;
			if (body && body->IsDynamic())
				Bodies.AddForceAndTorque(object.Body, ToJolt(push.Impulse * pushShare), ToJolt(push.AngularImpulse * pushShare));
			else if (body && object.Walker)
				object.Walker->SetVelocity(object.Walker->GetVelocity() + push.Impulse * pushShare * StepSeconds / object.WalkerMass);
		}
		for (const uint32_t slot : Walkers)
			Walk(scene, slot);
	}

	// Moves a character to where it is after the step that comes now, and its body with it.
	void PhysicsSystem::World::Walk(Scene& scene, uint32_t slot)
	{
		Object& object = Objects[slot];
		entt::registry& registry = scene.GetRegistry();
		auto* character = registry.valid(object.Entity) ? registry.try_get<CharacterComponent>(object.Entity) : nullptr;
		if (!character || !object.Walker || object.Body.IsInvalid())
			return;

		std::vector<JPH::BodyID> ignored = { object.Body };
		if (!registry.storage<HierarchyComponent>().empty())
			for (const Entity below : scene.GetEntityAndDescendants(Entity(object.Entity, &scene)))
				if (const auto* link = registry.try_get<PhysicsLink>(below); link && link->Slot != slot && !Objects[link->Slot].Body.IsInvalid())
					ignored.push_back(Objects[link->Slot].Body);

		JoltWalker& walker = *object.Walker;
		walker.Step(*character, { Physics, Scratch, GroupFilter, PairFilter, FullFilter, RulesOf(std::get<SolidParts>(object.Parts).Collider), ignored }, StepSeconds);

		const JPH::BodyLockInterface& bodies = Physics.GetBodyLockInterfaceNoLock();
		const auto ownerOf = [&](JPH::BodyID id) -> const Object*
		{
			const JPH::Body* body = bodies.TryGetBody(id);
			return body ? &Objects[JoltBodyData::Of(*body).Slot] : nullptr;
		};
		const Object* ground = character->IsOnGround ? ownerOf(walker.GetGround()) : nullptr;
		character->Ground = ground ? ground->Entity : entt::entity(entt::null);
		for (const JoltWalker::Contact& contact : walker.GetContacts())
			if (const Object* other = ownerOf(contact.Other); other && (object.IsHeard || other->IsHeard))
				Touches.Log.Add(object.Body, contact.Other, contact.Point, contact.Normal, contact.Speed, contact.Speed * object.WalkerMass);

		// It has no speed of its own, because Jolt would push with all the force in the world. The walker has done the pushing.
		Bodies.SetPositionAndRotation(object.Body, ToJolt(walker.GetBodyPosition()), ToJolt(walker.GetRotation()), JPH::EActivation::Activate);
	}

	// May run in the background, so it only uses Jolt and the results.
	void PhysicsSystem::World::TakeStep()
	{
		const Clock::time_point start = Clock::now();
		const JPH::BodyLockInterface& bodies = Physics.GetBodyLockInterfaceNoLock();
		const float gravity = Physics.GetGravity().Length();
		const uint32_t step = ++TakenSteps;

		const JPH::BodyID* awake = Physics.GetActiveBodiesUnsafe(JPH::EBodyType::RigidBody);
		const size_t before = Physics.GetNumActiveBodies(JPH::EBodyType::RigidBody);
		Results.resize(before);
		ParallelForRanges(before, 1024, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
			{
				JPH::Body& body = *bodies.TryGetBody(awake[i]);
				Touches.Prepare(body, gravity, StepSeconds);
				AwakeInStep[body.GetID().GetIndex()] = step;
				Result& result = Results[i];
				result.Body = body.GetID();
				result.Slot = JoltBodyData::Of(body).Slot;
				result.WasAwake = true;
				result.Before = PoseOf(body);
			}
		});

		const JPH::EPhysicsUpdateError problems = Physics.Update(StepSeconds, 1, &Scratch, &Runtime->GetJobs());
		if (problems != JPH::EPhysicsUpdateError::None && !ReportedTouches)
		{
			ReportedTouches = true;
			PIL_CORE_WARN("Too many objects touch each other at once. Some go through each other.");
		}

		// Some were woken up in this step.
		awake = Physics.GetActiveBodiesUnsafe(JPH::EBodyType::RigidBody);
		for (size_t i = 0, count = Physics.GetNumActiveBodies(JPH::EBodyType::RigidBody); i < count; ++i)
		{
			uint32_t& last = AwakeInStep[awake[i].GetIndex()];
			if (last == step)
				continue;
			last = step;
			Result result{};
			result.Body = awake[i];
			result.Slot = JoltBodyData::Of(*bodies.TryGetBody(awake[i])).Slot;
			Results.push_back(result);
		}
		ParallelForRanges(Results.size(), 1024, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
			{
				Result& result = Results[i];
				const JPH::Body& body = *bodies.TryGetBody(result.Body);
				result.IsAwake = body.IsActive();
				result.After = PoseOf(body);
				result.LinearVelocity = FromJolt(body.GetLinearVelocity());
				result.AngularVelocity = FromJolt(body.GetAngularVelocity());
			}
		});
		StepMilliseconds = MillisecondsSince(start);
	}

	void PhysicsSystem::World::Accept()
	{
		++StepNumber;
		ParallelForRanges(Results.size(), 1024, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
			{
				const Result& result = Results[i];
				Object& object = Objects[result.Slot];
				object.MovedInStep = StepNumber;
				object.Previous = result.WasAwake ? result.Before : object.Current;
				object.Current = result.After;
				object.LinearVelocity = result.LinearVelocity;
				object.AngularVelocity = result.AngularVelocity;
				object.IsAwake = result.IsAwake;
			}
		});
		// What the step says about the body of a character is only that it stood still.
		for (const uint32_t slot : Walkers)
		{
			Object& object = Objects[slot];
			if (!object.Walker || object.MovedInStep != StepNumber)
				continue;
			object.Previous = object.WalkerDrawn;
			object.Current = object.WalkerDrawn = { object.Walker->GetPosition() - object.Walker->GetLag(), object.Walker->GetRotation() };
			object.LinearVelocity = object.Walker->GetVelocity();
			object.AngularVelocity = glm::vec3(0.0f);
		}
		for (const uint32_t slot : Moving)
		{
			if (Objects[slot].MovedInStep == StepNumber)
				continue;
			Objects[slot].Previous = Objects[slot].Current; // Fell asleep in the step before.
			Settled.push_back(slot);
		}
		Moving.resize(Results.size());
		for (size_t i = 0; i < Results.size(); ++i)
			Moving[i] = Results[i].Slot;

		const JPH::BodyLockInterface& bodies = Physics.GetBodyLockInterfaceNoLock();
		Touches.Log.FinishStep([&](JPH::BodyID id)
		{
			const JPH::Body* body = bodies.TryGetBody(id);
			return body ? Objects[JoltBodyData::Of(*body).Slot].Entity : entt::entity(entt::null);
		}, [&](JPH::BodyID id) { return AwakeInStep[id.GetIndex()] == TakenSteps; }, News);
	}

	void PhysicsSystem::World::StartAlongside()
	{
		IsAlongside = true;
		Background.Start([this] { TakeStep(); });
	}

	void PhysicsSystem::World::WaitForBodies()
	{
		if (IsAlongside)
			Background.Wait();
	}

	float PhysicsSystem::World::Finish()
	{
		const Clock::time_point start = Clock::now();
		WaitForBodies();
		const float waited = MillisecondsSince(start);
		IsAlongside = false;
		Accept();
		return waited;
	}

	void PhysicsSystem::World::GrantWishes()
	{
		for (const Wish& wish : Wishes)
		{
			Object& object = Objects[wish.Slot];
			if (object.Entity != wish.Entity || object.Body.IsInvalid() || FindBody(&object)->IsStatic() || (object.Walker && wish.What != Wish::Kind::Place))
				continue;
			switch (wish.What)
			{
			case Wish::Kind::Place: Teleport(object, { wish.First, wish.Rotation }); continue;
			case Wish::Kind::SetLinear: Bodies.SetLinearVelocity(object.Body, ToJolt(wish.First)); break;
			case Wish::Kind::SetAngular: Bodies.SetAngularVelocity(object.Body, ToJolt(wish.First)); break;
			case Wish::Kind::WakeUp: Bodies.ActivateBody(object.Body); break;
			case Wish::Kind::Kick:
				Bodies.AddImpulse(object.Body, ToJolt(wish.First));
				Bodies.AddAngularImpulse(object.Body, ToJolt(wish.Second));
				break;
			}
			const JPH::Body& body = *FindBody(&object);
			object.LinearVelocity = FromJolt(body.GetLinearVelocity());
			object.AngularVelocity = FromJolt(body.GetAngularVelocity());
			object.IsAwake = body.IsActive();
		}
		Wishes.clear();
	}

	void PhysicsSystem::World::Carry(float share)
	{
		for (const uint32_t slot : Carried)
		{
			Object& object = Objects[slot];
			JPH::Body* body = FindBody(&object);
			if (!body || !object.IsCarried)
				continue;

			const Pose target = Blend(object.CarryFrom, object.CarryTo, share), place = PoseOf(*body);
			const bool isThere = glm::distance(target.Position, place.Position) < 1e-5f && AngleBetween(target.Rotation, place.Rotation) < 1e-3f;
			if (isThere && object.CarryFrom.Position == object.CarryTo.Position && object.CarryFrom.Rotation == object.CarryTo.Rotation)
			{
				body->SetLinearVelocity(JPH::Vec3::sZero());
				body->SetAngularVelocity(JPH::Vec3::sZero());
				object.IsCarried = false;
			}
			else
				Bodies.MoveKinematic(object.Body, ToJolt(target.Position), ToJolt(target.Rotation), StepSeconds);
		}
	}

	void PhysicsSystem::World::Write(Scene& scene, float share, bool isCompared)
	{
		entt::registry& registry = scene.GetRegistry();
		auto& transforms = registry.storage<TransformComponent>();
		const auto& links = registry.storage<PhysicsLink>();
		const auto& hierarchy = registry.storage<HierarchyComponent>();
		const auto& solidSettings = registry.storage<Rigidbody3DComponent>();
		const auto& flatSettings = registry.storage<RigidbodyComponent>();
		const auto& characters = registry.storage<CharacterComponent>();
		const auto isWritten = [&](uint32_t slot)
		{
			const Object& object = Objects[slot];
			if (object.Entity == entt::null || object.Body.IsInvalid() || object.Type == BodyType::Static || object.IsCarried)
				return false;
			// While a step runs alongside, the game may have changed or deleted objects, and the physics
			// hasn't looked yet. What the game did counts, so those are left alone.
			return isCompared || (links.contains(object.Entity) && links.get(object.Entity).Slot == slot && hierarchy.contains(object.Entity) == object.IsChild
				&& (object.IsFlat ? flatSettings.contains(object.Entity) : solidSettings.contains(object.Entity) || (object.Walker && characters.contains(object.Entity)))
				&& transforms.contains(object.Entity) && transforms.get(object.Entity) == object.SeenLocal);
		};
		Moving.insert(Moving.end(), Settled.begin(), Settled.end()); // One last time
		ParallelForRanges(Moving.size(), 1024, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
			{
				Object& object = Objects[Moving[i]];
				if (object.IsChild || !isWritten(Moving[i]))
					continue;
				TransformComponent& transform = transforms.get(object.Entity);
				const Pose pose = Blend(object.Previous, object.Current, share);
				if (object.IsFlat) // Depth and tilt are not the physics' to change.
				{
					transform.SetPosition(glm::vec2(pose.Position));
					if (transform.Rotation.x == 0.0f && transform.Rotation.y == 0.0f)
						transform.Rotation = pose.Rotation;
					else
						transform.SetRotationZ(2.0f * std::atan2(pose.Rotation.z, pose.Rotation.w));
					object.SeenLocal = transform;
					object.SeenWorld.Position = pose.Position;
					object.SeenWorld.Rotation = pose.Rotation;
					continue;
				}
				transform.Position = pose.Position;
				transform.Rotation = pose.Rotation;
				object.SeenLocal = object.SeenWorld = transform;
			}
		});
		const size_t dynamicChildren = Children.size(); // They are always written, because their parents may have moved.
		for (const uint32_t slot : Moving)
		{
			// One that has no speed of its own goes along with its parent.
			const Object& object = Objects[slot];
			if (object.IsChild && object.Type == BodyType::Kinematic && !object.Walker && (object.Previous.Position != object.Current.Position || object.Previous.Rotation != object.Current.Rotation))
				Children.push_back(slot);
		}
		Moving.resize(Moving.size() - Settled.size());
		Settled.clear();

		// A child is stored relative to its parent, so the parent has to be in its new place first.
		if (Children.empty())
			return;
		std::vector<uint32_t> written;
		std::copy_if(Children.begin(), Children.end(), std::back_inserter(written), isWritten);
		Children.resize(dynamicChildren);
		scene.GetHierarchyVersion(); // Links the parents, so that the threads only read them.
		std::vector<std::vector<uint32_t>> levels;
		for (const uint32_t slot : written)
		{
			const uint32_t level = hierarchy.get(Objects[slot].Entity).Level;
			if (level >= levels.size())
				levels.resize(level + 1);
			levels[level].push_back(slot);
		}
		for (const std::vector<uint32_t>& level : levels) // Those at the same level have nothing to do with each other.
			ParallelForRanges(level.size(), 64, [&](size_t begin, size_t end)
			{
				for (size_t i = begin; i < end; ++i)
					WriteChild(scene, Objects[level[i]], share);
			});
	}

	void PhysicsSystem::World::WriteChild(Scene& scene, Object& object, float share)
	{
		TransformComponent& transform = scene.GetRegistry().get<TransformComponent>(object.Entity);
		const Pose pose = Blend(object.Previous, object.Current, share);
		if (object.IsFlat)
		{
			scene.SetWorldPosition(object.Entity, glm::vec2(pose.Position));
			scene.SetWorldRotationZ(object.Entity, 2.0f * std::atan2(pose.Rotation.z, pose.Rotation.w));
		}
		else
		{
			const glm::mat4 parent = scene.ComputeParentTransform(object.Entity);
			if (std::abs(glm::determinant(glm::mat3(parent))) < 1e-12f)
				return; // Squashed flat: no place inside it leads to where the object is.
			TransformComponent parentParts;
			parentParts.SetFromMatrix(parent);
			transform.Position = glm::vec3(glm::inverse(parent) * glm::vec4(pose.Position, 1.0f));
			transform.Rotation = glm::normalize(glm::conjugate(parentParts.Rotation) * pose.Rotation);
			object.SeenLocal = object.SeenWorld = transform; // Keeps the signs of the scale.
			object.SeenWorld.SetFromMatrix(parent * transform.GetTransform());
			return;
		}
		object.SeenLocal = transform;
		object.SeenWorld = WorldTransform(scene, object.Entity, transform, object.IsFlat);
	}

	void PhysicsSystem::World::AddPush(Scene& scene, entt::entity entity, const glm::vec3& force, const glm::vec3& torque, const glm::vec3* point)
	{
		const Object* object = point ? FindWithBody(scene, entity) : Find(scene, entity);
		if (!object || !object->GoesItsOwnWay() || !IsFinite(force) || !IsFinite(torque) || (point && !IsFinite(*point)))
			return;
		glm::vec3 turn = torque;
		if (const JPH::Body* body = point ? FindBody(object) : nullptr)
			turn += glm::cross(*point - CenterOf(*object, *body), force);
		Pushes.push_back({ SlotOf(*object), entity, force, turn });
	}

	// Doesn't ask the body for its place, because a step may be moving it right now.
	glm::vec3 PhysicsSystem::World::CenterOf(const Object& object, const JPH::Body& body) const
	{
		const Pose place = IsAlongside ? object.Current : PoseOf(body);
		return place.Position + place.Rotation * FromJolt(body.GetShape()->GetCenterOfMass());
	}

	BodyPose PhysicsSystem::World::NowOf(const Object& object)
	{
		if (object.Walker)
			return { object.Current.Position, object.Current.Rotation };
		const JPH::Body* body = IsAlongside ? nullptr : FindBody(&object);
		return body ? PoseOf(*body) : object.Current;
	}

	void PhysicsSystem::World::Kick(Object& object, const glm::vec3& impulse, const glm::vec3* point)
	{
		if (!object.GoesItsOwnWay() || !IsFinite(impulse) || (point && !IsFinite(*point)))
			return;
		if (object.Walker) // The next step picks it up, wherever that runs.
		{
			object.LinearVelocity = object.Walker->GetVelocity() + impulse / object.WalkerMass;
			object.Walker->SetVelocity(object.LinearVelocity);
			return;
		}
		if (IsAlongside && object.Body.IsInvalid() && !point) // It was made just now.
		{
			Wishes.push_back({ Wish::Kind::Kick, SlotOf(object), object.Entity, impulse });
			return;
		}
		const JPH::Body* body = FindBody(&object);
		if (!body || !body->IsDynamic())
			return;
		if (!IsAlongside)
		{
			if (point)
				Bodies.AddImpulse(object.Body, ToJolt(impulse), ToJolt(*point));
			else
				Bodies.AddImpulse(object.Body, ToJolt(impulse));
			return;
		}
		const glm::vec3 turn = point ? glm::cross(*point - CenterOf(object, *body), impulse) : glm::vec3(0.0f);
		Wishes.push_back({ Wish::Kind::Kick, SlotOf(object), object.Entity, impulse, turn });
		// Whoever asks for the speed now should already see what comes out.
		const JPH::MotionProperties& motion = *body->GetMotionProperties();
		object.LinearVelocity += FromJolt(motion.LockTranslation(motion.GetInverseMassUnchecked() * ToJolt(impulse)));
		object.AngularVelocity += FromJolt(motion.MultiplyWorldSpaceInverseInertiaByVector(ToJolt(object.Current.Rotation), ToJolt(turn)));
		object.IsAwake = true;
	}

	// ------------------------------------------------------------------
	// The system

	PhysicsSystem::PhysicsSystem(const glm::vec3& gravity, uint32_t maxBodies)
		: m_Gravity(gravity)
		, m_MaxBodies(std::max(maxBodies, 1u))
	{
	}

	PhysicsSystem::~PhysicsSystem()
	{
		if (m_Scene)
			OnDetach();
	}

	PhysicsSystem::World& PhysicsSystem::GetWorld() const
	{
		if (!m_World)
			m_World = std::make_unique<World>(m_Gravity, m_MaxBodies);
		return *m_World;
	}

	void PhysicsSystem::OnAttach(Scene* scene)
	{
		if (m_Scene)
			OnDetach();
		System::OnAttach(scene);
		scene->SetPhysicsSystem(this);
	}

	void PhysicsSystem::OnDetach()
	{
		if (m_Scene)
		{
			m_Scene->GetRegistry().clear<PhysicsLink>();
			m_Scene->GetRegistry().clear<PartLink>();
			m_Scene->GetRegistry().clear<JointLink>();
			if (m_Scene->GetPhysicsSystem() == this)
				m_Scene->SetPhysicsSystem(nullptr);
		}
		m_World.reset();
		m_Stats = {};
		System::OnDetach();
	}

	void PhysicsSystem::OnUpdate(float deltaTime)
	{
		m_Touches.clear();
		if (!m_Scene)
			return;
		if (!m_World)
		{
			auto& registry = m_Scene->GetRegistry();
			if (registry.storage<Rigidbody3DComponent>().empty() && registry.storage<Collider3DComponent>().empty() && registry.storage<RigidbodyComponent>().empty() && m_StepWork.empty())
				return;
		}
		const Clock::time_point start = Clock::now();

		World& world = GetWorld();
		const float before = world.Waiting;
		world.Waiting = std::min(world.Waiting + (deltaTime > 0.0f ? deltaTime : 0.0f), MostToCatchUp);
		const float passed = world.Waiting - before;
		const int due = static_cast<int>(world.Waiting / StepSeconds + 1e-4f);
		world.Waiting = std::max(world.Waiting - due * StepSeconds, 0.0f);
		world.Passed += passed;
		for (World::Push& push : world.Pushes)
		{
			push.Impulse += push.Force * passed;
			push.AngularImpulse += push.Torque * passed;
			push.Force = push.Torque = glm::vec3(0.0f);
		}

		m_Stats.Steps = static_cast<uint32_t>(due);
		m_Stats.StepMilliseconds = m_Stats.WaitedMilliseconds = 0.0f;

		// While a step runs alongside and the next one is not due yet, only the drawing moves on. That
		// doesn't depend on how long the step takes, so a game always plays out the same way.
		const bool isCompared = due > 0 || !world.IsAlongside;
		if (isCompared)
		{
			int now = due;
			if (world.IsAlongside)
			{
				m_Stats.WaitedMilliseconds = world.Finish();
				m_Stats.StepMilliseconds = world.StepMilliseconds;
				--now;
			}
			const int count = now + (m_RunsAlongside && due > 0 ? 1 : 0);

			JPH::PhysicsSettings settings = world.Physics.GetPhysicsSettings();
			settings.mNumSmallSteps = m_SmallSteps;
			world.Physics.SetPhysicsSettings(settings);
			world.Synchronise(*m_Scene, world.Passed);
			world.GrantWishes();
			for (int step = 0; step < count; ++step)
			{
				// The transforms are at the end of this update, and the steps lie somewhere on the way there.
				const float carryShare = world.Passed > 0.0f ? std::clamp(((step + 1) * StepSeconds - world.WaitedThen) / world.Passed, 0.0f, 1.0f) : 1.0f;
				for (size_t i = 0; i < m_StepWork.size(); ++i)
					m_StepWork[i].second(StepSeconds);
				world.SynchroniseJoints(*m_Scene);
				world.Prepare(*m_Scene, carryShare, 1.0f / (count * StepSeconds));
				if (step < now)
				{
					world.TakeStep();
					world.Accept();
					m_Stats.StepMilliseconds += world.StepMilliseconds;
				}
			}
			world.Passed = 0.0f;
			world.WaitedThen = world.Waiting;
			if (count > 0)
				world.Pushes.clear();
			m_Stats.Bodies = world.Physics.GetNumBodies();
			m_Stats.AwakeBodies = world.Physics.GetNumActiveBodies(JPH::EBodyType::RigidBody);
			if (count > now)
				world.StartAlongside();
		}

		world.Write(*m_Scene, world.Waiting / StepSeconds, isCompared && m_StepWork.empty()); // Such work may have changed objects.
		m_Stats.TotalMilliseconds = MillisecondsSince(start);

		m_Touches.swap(world.News);
		world.News.clear();
		// A sensor on an object always touches that object. That is no news.
		const auto isOnIt = [&](entt::entity sensor, entt::entity body)
		{
			const entt::registry& registry = m_Scene->GetRegistry();
			const auto* collider = registry.valid(sensor) ? registry.try_get<Collider3DComponent>(sensor) : nullptr;
			return collider && collider->IsSensor && !HasBody(registry, sensor) && World::FindBodyAbove(*m_Scene, sensor) == body;
		};
		m_Touches.erase(std::remove_if(m_Touches.begin(), m_Touches.end(), [&](const Touch& touch) { return isOnIt(touch.Self, touch.Other) || isOnIt(touch.Other, touch.Self); }), m_Touches.end());
		const std::vector<Touch> touches = m_Touches; // The functions may do anything.
		for (const Touch& touch : touches)
		{
			Tell(touch);
			Tell(touch.Turned());
		}
	}

	void PhysicsSystem::Tell(const Touch& touch)
	{
		if (!m_Scene)
			return;
		entt::registry& registry = m_Scene->GetRegistry();
		TouchComponent* listener = registry.valid(touch.Self) ? registry.try_get<TouchComponent>(touch.Self) : nullptr;
		if (!listener || (touch.Began && !registry.valid(touch.Other))) // An earlier message had it deleted.
			return;

		// It knows already if the other one has only started to listen now.
		const auto known = std::find(listener->Touching.begin(), listener->Touching.end(), touch.Other);
		if (touch.Began == (known != listener->Touching.end()))
			return;
		if (touch.Began)
			listener->Touching.push_back(touch.Other);
		else
			listener->Touching.erase(known);
		const std::function<void(const Touch&)> function = touch.Began ? listener->OnBegin : listener->OnEnd; // A copy, because it may delete the object.
		if (function)
			function(touch);
	}

	void PhysicsSystem::SetGravity(const glm::vec3& gravity)
	{
		m_Gravity = gravity;
		if (!m_World)
			return;
		m_World->WaitForBodies();
		m_World->Physics.SetGravity(ToJolt(gravity));
		for (const World::Object& object : m_World->Objects)
		{
			if (!object.Body.IsInvalid() && object.Type == BodyType::Dynamic)
				m_World->Bodies.ActivateBody(object.Body);
		}
	}

	void PhysicsSystem::SetLinearVelocity(entt::entity entity, const glm::vec3& velocity)
	{
		World::Object* object = m_Scene ? GetWorld().Find(*m_Scene, entity) : nullptr;
		if (!object || !IsFinite(velocity))
			return;
		object->LinearVelocity = velocity;
		object->IsCarried = false;
		if (object->Walker)
			object->Walker->SetVelocity(velocity);
		else if (m_World->IsAlongside)
			m_World->Wishes.push_back({ World::Wish::Kind::SetLinear, m_World->SlotOf(*object), entity, velocity });
		else if (!object->Body.IsInvalid())
			m_World->Bodies.SetLinearVelocity(object->Body, ToJolt(velocity));
	}

	glm::vec3 PhysicsSystem::GetLinearVelocity(entt::entity entity) const
	{
		const World::Object* object = m_Scene ? GetWorld().Find(*m_Scene, entity) : nullptr;
		if (!object)
			return glm::vec3(0.0f);
		return object->Body.IsInvalid() || object->Walker || m_World->IsAlongside ? object->LinearVelocity : FromJolt(m_World->Bodies.GetLinearVelocity(object->Body));
	}

	void PhysicsSystem::SetAngularVelocity(entt::entity entity, const glm::vec3& velocity)
	{
		World::Object* object = m_Scene ? GetWorld().Find(*m_Scene, entity) : nullptr;
		if (!object || !IsFinite(velocity))
			return;
		if (object->Walker) // It turns when the game turns it.
			return;
		object->AngularVelocity = velocity;
		object->IsCarried = false;
		if (m_World->IsAlongside)
			m_World->Wishes.push_back({ World::Wish::Kind::SetAngular, m_World->SlotOf(*object), entity, velocity });
		else if (!object->Body.IsInvalid())
			m_World->Bodies.SetAngularVelocity(object->Body, ToJolt(velocity));
	}

	glm::vec3 PhysicsSystem::GetAngularVelocity(entt::entity entity) const
	{
		const World::Object* object = m_Scene ? GetWorld().Find(*m_Scene, entity) : nullptr;
		if (!object)
			return glm::vec3(0.0f);
		return object->Body.IsInvalid() || m_World->IsAlongside ? object->AngularVelocity : FromJolt(m_World->Bodies.GetAngularVelocity(object->Body));
	}

	void PhysicsSystem::AddForce(entt::entity entity, const glm::vec3& force)
	{
		if (m_Scene)
			GetWorld().AddPush(*m_Scene, entity, force, glm::vec3(0.0f), nullptr);
	}

	void PhysicsSystem::AddForce(entt::entity entity, const glm::vec3& force, const glm::vec3& point)
	{
		if (m_Scene)
			GetWorld().AddPush(*m_Scene, entity, force, glm::vec3(0.0f), &point);
	}

	void PhysicsSystem::AddTorque(entt::entity entity, const glm::vec3& torque)
	{
		if (m_Scene)
			GetWorld().AddPush(*m_Scene, entity, glm::vec3(0.0f), torque, nullptr);
	}

	void PhysicsSystem::AddImpulse(entt::entity entity, const glm::vec3& impulse)
	{
		if (World::Object* object = m_Scene ? GetWorld().Find(*m_Scene, entity) : nullptr)
			m_World->Kick(*object, impulse, nullptr);
	}

	void PhysicsSystem::AddImpulse(entt::entity entity, const glm::vec3& impulse, const glm::vec3& point)
	{
		if (World::Object* object = m_Scene ? GetWorld().FindWithBody(*m_Scene, entity) : nullptr)
			m_World->Kick(*object, impulse, &point);
	}

	void PhysicsSystem::AddVelocity(entt::entity entity, const glm::vec3& linear, const glm::vec3& angular)
	{
		if (linear != glm::vec3(0.0f))
			SetLinearVelocity(entity, GetLinearVelocity(entity) + linear);
		if (angular != glm::vec3(0.0f))
			SetAngularVelocity(entity, GetAngularVelocity(entity) + angular);
	}

	BodyPose PhysicsSystem::GetPose(entt::entity entity) const
	{
		const entt::registry* registry = m_Scene ? &m_Scene->GetRegistry() : nullptr;
		if (!registry || !registry->valid(entity))
			return {};
		if (const auto* link = m_World ? registry->try_get<PhysicsLink>(entity) : nullptr)
			return m_World->NowOf(m_World->Objects[link->Slot]);
		const auto* transform = registry->try_get<TransformComponent>(entity);
		return transform ? PoseOf(WorldTransform(*m_Scene, entity, *transform, registry->all_of<RigidbodyComponent>(entity))) : BodyPose();
	}

	BodyBox PhysicsSystem::GetBox(entt::entity entity) const
	{
		const World::Object* object = m_Scene ? GetWorld().FindWithBody(*m_Scene, entity) : nullptr;
		const JPH::Body* body = object ? m_World->FindBody(object) : nullptr;
		if (!body)
			return { GetPose(entity) };
		const JPH::AABox bounds = body->GetShape()->GetLocalBounds(); // Seen from its centre of mass
		const Pose pose = m_World->NowOf(*object);
		const glm::vec3 middle = FromJolt(bounds.GetCenter() + body->GetShape()->GetCenterOfMass());
		return { { pose.Position + pose.Rotation * middle, pose.Rotation }, FromJolt(bounds.GetExtent()) };
	}

	void PhysicsSystem::SetPose(entt::entity entity, const BodyPose& pose)
	{
		World::Object* object = m_Scene ? GetWorld().FindWithBody(*m_Scene, entity) : nullptr;
		const float length = glm::length(pose.Rotation);
		if (!object || !IsFinite(pose.Position) || !std::isfinite(length) || length < 1e-6f)
			return;
		const Pose place{ pose.Position, pose.Rotation / length };
		TransformComponent& transform = m_Scene->GetRegistry().get<TransformComponent>(entity);
		if (!object->GoesItsOwnWay() || object->IsFlat || object->Body.IsInvalid())
		{
			// The next update sees it from the transform.
			const glm::mat4 parent = m_Scene->ComputeParentTransform(entity);
			if (std::abs(glm::determinant(glm::mat3(parent))) < 1e-12f)
				return;
			TransformComponent parentParts;
			parentParts.SetFromMatrix(parent);
			transform.Position = glm::vec3(glm::inverse(parent) * glm::vec4(place.Position, 1.0f));
			transform.Rotation = glm::normalize(glm::conjugate(parentParts.Rotation) * place.Rotation);
			return;
		}
		if (m_World->IsAlongside)
		{
			object->Previous = object->Current = place;
			World::Wish wish{ World::Wish::Kind::Place, m_World->SlotOf(*object), entity, place.Position };
			wish.Rotation = place.Rotation;
			m_World->Wishes.push_back(wish);
		}
		else
			m_World->Teleport(*object, place);
		transform = object->SeenLocal; // What the game did with it before this no longer counts.
		const uint32_t slot = m_World->SlotOf(*object);
		if (!object->IsChild && std::find(m_World->Settled.begin(), m_World->Settled.end(), slot) == m_World->Settled.end() && object->MovedInStep != m_World->StepNumber)
			m_World->Settled.push_back(slot); // The next update writes where it is now.
	}

	float PhysicsSystem::GetJointPosition(entt::entity entity) const
	{
		const World::Joint* joint = m_Scene && m_World ? m_World->FindJoint(*m_Scene, entity) : nullptr;
		if (!joint)
			return 0.0f;
		const World::Object& self = m_World->Objects[joint->Self];
		glm::vec3 axis = self.IsFlat && joint->Seen.Type != JointType::Slider ? glm::vec3(0.0f, 0.0f, 1.0f) : joint->Seen.Axis;
		axis /= std::max(glm::length(axis), 1e-6f);
		if (joint->Seen.Type == JointType::Slider)
		{
			const BodyPose here = m_World->NowOf(self), there = joint->Other != NoSlot ? m_World->NowOf(m_World->Objects[joint->Other]) : BodyPose();
			return glm::dot(joint->Start.Rotation * axis, glm::conjugate(there.Rotation) * (here.Position - there.Position) - joint->Start.Position);
		}
		const glm::quat turn = m_World->TurnOf(*joint);
		return std::remainder(2.0f * std::atan2(turn.x * axis.x + turn.y * axis.y + turn.z * axis.z, turn.w), glm::two_pi<float>());
	}

	glm::quat PhysicsSystem::GetJointRotation(entt::entity entity) const
	{
		const World::Joint* joint = m_Scene && m_World ? m_World->FindJoint(*m_Scene, entity) : nullptr;
		return joint ? m_World->TurnOf(*joint) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
	}

	entt::entity PhysicsSystem::GetJointPartner(entt::entity entity) const
	{
		const World::Joint* joint = m_Scene && m_World ? m_World->FindJoint(*m_Scene, entity) : nullptr;
		return joint && joint->Other != NoSlot ? m_World->Objects[joint->Other].Entity : entt::entity(entt::null);
	}

	int PhysicsSystem::AddStepWork(std::function<void(float)> work)
	{
		m_StepWork.emplace_back(m_NextWork, std::move(work));
		return m_NextWork++;
	}

	void PhysicsSystem::RemoveStepWork(int number)
	{
		m_StepWork.erase(std::remove_if(m_StepWork.begin(), m_StepWork.end(), [&](const auto& work) { return work.first == number; }), m_StepWork.end());
	}

	float PhysicsSystem::GetShareOfStep() const { return m_World ? m_World->Waiting / StepSeconds : 1.0f; }

	float PhysicsSystem::GetMass(entt::entity entity) const
	{
		const World::Object* object = m_Scene ? GetWorld().FindWithBody(*m_Scene, entity) : nullptr;
		if (object && object->Walker)
			return object->WalkerMass;
		const JPH::Body* body = object ? m_World->FindBody(object) : nullptr;
		const float inverse = body && body->IsDynamic() ? body->GetMotionProperties()->GetInverseMassUnchecked() : 0.0f;
		return inverse > 0.0f ? 1.0f / inverse : 0.0f;
	}

	glm::vec3 PhysicsSystem::GetCenterOfMass(entt::entity entity) const
	{
		const World::Object* object = m_Scene ? GetWorld().FindWithBody(*m_Scene, entity) : nullptr;
		const JPH::Body* body = object ? m_World->FindBody(object) : nullptr;
		return body ? m_World->CenterOf(*object, *body) : glm::vec3(0.0f);
	}

	bool PhysicsSystem::IsAwake(entt::entity entity) const
	{
		const World::Object* object = m_Scene ? GetWorld().Find(*m_Scene, entity) : nullptr;
		if (!object)
			return false;
		const JPH::Body* body = m_World->FindBody(object);
		return m_World->IsAlongside ? object->IsAwake : body && body->IsActive();
	}

	void PhysicsSystem::WakeUp(entt::entity entity)
	{
		World::Object* object = m_Scene ? GetWorld().Find(*m_Scene, entity) : nullptr;
		if (!object || object->Type == BodyType::Static)
			return;
		if (m_World->IsAlongside)
		{
			m_World->Wishes.push_back({ World::Wish::Kind::WakeUp, m_World->SlotOf(*object), entity });
			object->IsAwake = true;
		}
		else if (!object->Body.IsInvalid())
			m_World->Bodies.ActivateBody(object->Body);
	}

	namespace {

		// What Raycast and the Find functions leave out
		struct QueryFilter final : JPH::BodyFilter
		{
			uint16_t Mask = 0;
			std::function<bool(const JPH::Body&)> IsStillThere;

			bool ShouldCollideLocked(const JPH::Body& body) const override { return !body.IsSensor() && (JoltLayers::FullFilter::Category(body.GetCollisionGroup()) & Mask) != 0 && IsStillThere(body); }
		};

	}

	PhysicsSystem::World& PhysicsSystem::GetWorldToLookAt() const
	{
		if (!m_World) // Asked before the first update
			GetWorld().Synchronise(*m_Scene, 0.0f);
		m_World->WaitForBodies();
		return *m_World;
	}

	RaycastHit PhysicsSystem::Raycast(const glm::vec3& from, const glm::vec3& to, uint16_t mask, entt::entity ignored) const
	{
		return Cast(from, to, 0.0f, mask, &ignored, ignored == entt::null ? 0 : 1);
	}

	RaycastHit PhysicsSystem::Raycast(const glm::vec3& from, const glm::vec3& to, uint16_t mask, const std::vector<entt::entity>& ignored) const
	{
		return Cast(from, to, 0.0f, mask, ignored.data(), ignored.size());
	}

	RaycastHit PhysicsSystem::SweepSphere(const glm::vec3& from, const glm::vec3& to, float radius, uint16_t mask, entt::entity ignored) const
	{
		return std::isfinite(radius) ? Cast(from, to, std::max(radius, 0.0f), mask, &ignored, ignored == entt::null ? 0 : 1) : RaycastHit();
	}

	RaycastHit PhysicsSystem::Cast(const glm::vec3& from, const glm::vec3& to, float radius, uint16_t mask, const entt::entity* ignored, size_t ignoredCount) const
	{
		if (!m_Scene || !IsFinite(from) || !IsFinite(to) || from == to)
			return {};
		GetWorldToLookAt();

		const entt::registry& registry = m_Scene->GetRegistry();
		QueryFilter filter;
		filter.Mask = mask;
		filter.IsStillThere = [&](const JPH::Body& body)
		{
			const entt::entity entity = m_World->Objects[JoltBodyData::Of(body).Slot].Entity;
			return registry.valid(entity) && std::find(ignored, ignored + ignoredCount, entity) == ignored + ignoredCount;
		};

		const JPH::RRayCast ray(ToJolt(from), ToJolt(to - from));
		JPH::BodyID found;
		JPH::SubShapeID part;
		JPH::RVec3 point;
		JPH::Vec3 normal;
		float share = 0.0f;
		if (radius > 0.0f)
		{
			// The first thing on its way that it doesn't touch at the start already
			struct FirstAhead final : JPH::CastShapeCollector
			{
				JPH::ShapeCastResult Hit;
				bool HadHit = false;
				void AddHit(const JPH::ShapeCastResult& hit) override
				{
					if (hit.mFraction <= 0.0f || hit.mFraction >= GetEarlyOutFraction())
						return;
					Hit = hit;
					HadHit = true;
					UpdateEarlyOutFraction(hit.mFraction);
				}
			} first;
			JPH::SphereShape ball(radius);
			ball.SetEmbedded();
			JPH::ShapeCastSettings settings;
			settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
			m_World->Physics.GetNarrowPhaseQueryNoLock().CastShape(JPH::RShapeCast(&ball, JPH::Vec3::sOne(), JPH::RMat44::sTranslation(ray.mOrigin), ray.mDirection), settings, ray.mOrigin, first, {}, {}, filter);
			if (!first.HadHit)
				return {};
			found = first.Hit.mBodyID2;
			part = first.Hit.mSubShapeID2;
			point = ray.mOrigin + first.Hit.mContactPointOn2;
			normal = -first.Hit.mPenetrationAxis.NormalizedOr(ray.mDirection.Normalized());
			share = first.Hit.mFraction;
		}
		else
		{
			JPH::RayCastSettings settings;
			settings.mTreatConvexAsSolid = false; // A line that starts inside something doesn't hit it.
			JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> closest;
			m_World->Physics.GetNarrowPhaseQueryNoLock().CastRay(ray, settings, closest, {}, {}, filter);
			if (!closest.HadHit())
				return {};
			found = closest.mHit.mBodyID;
			part = closest.mHit.mSubShapeID2;
			share = closest.mHit.mFraction;
			point = ray.GetPointOnRay(share);
			normal = m_World->Physics.GetBodyLockInterfaceNoLock().TryGetBody(found)->GetWorldSpaceSurfaceNormal(part, point);
		}

		const JPH::Body& body = *m_World->Physics.GetBodyLockInterfaceNoLock().TryGetBody(found);
		const JoltBodyData data = JoltBodyData::Of(body);
		const World::Object& object = m_World->Objects[data.Slot];
		RaycastHit hit;
		hit.Entity = hit.Part = object.Entity;
		if (data.HasParts)
		{
			const auto* parts = std::get_if<SolidParts>(&object.Parts);
			const uint32_t own = parts && parts->HasCollider ? 1 : 0, number = JoltShapes::PartOf(*body.GetShape(), part);
			if (number >= own && number - own < object.Below.size())
				hit.Part = object.Below[number - own].Entity;
		}
		hit.Point = FromJolt(point);
		hit.Normal = FromJolt(normal);
		hit.Distance = share * glm::distance(from, to);
		return hit;
	}

	std::vector<entt::entity> PhysicsSystem::FindInSphere(const glm::vec3& middle, float radius, uint16_t mask) const
	{
		if (!m_Scene || !IsFinite(middle) || !(radius > 0.0f) || !std::isfinite(radius))
			return {};
		const JPH::RefConst<JPH::Shape> ball = new JPH::SphereShape(radius);
		return GetWorldToLookAt().FindIn(*m_Scene, *ball, middle, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), mask);
	}

	std::vector<entt::entity> PhysicsSystem::FindInBox(const glm::vec3& middle, const glm::vec3& halfExtents, uint16_t mask, const glm::quat& rotation) const
	{
		const float length = glm::length(rotation);
		if (!m_Scene || !IsFinite(middle) || !IsFinite(halfExtents) || !std::isfinite(length) || length < 1e-6f)
			return {};
		const JPH::RefConst<JPH::Shape> box = new JPH::BoxShape(ToJolt(glm::max(glm::abs(halfExtents), 0.001f)), 0.0f);
		return GetWorldToLookAt().FindIn(*m_Scene, *box, middle, rotation / length, mask);
	}

	std::vector<entt::entity> PhysicsSystem::World::FindIn(Scene& scene, const JPH::Shape& shape, const glm::vec3& middle, const glm::quat& rotation, uint16_t mask)
	{
		const entt::registry& registry = scene.GetRegistry();
		QueryFilter filter;
		filter.Mask = mask;
		filter.IsStillThere = [&](const JPH::Body& body) { return registry.valid(Objects[JoltBodyData::Of(body).Slot].Entity); };

		struct Collector final : JPH::CollideShapeCollector
		{
			std::vector<JPH::BodyID> Found;
			void AddHit(const JPH::CollideShapeResult& hit) override
			{
				if (Found.empty() || Found.back() != hit.mBodyID2)
					Found.push_back(hit.mBodyID2);
			}
		} collector;
		const JPH::RVec3 origin = ToJolt(middle); // The numbers stay small if they count from there.
		Physics.GetNarrowPhaseQueryNoLock().CollideShape(&shape, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sRotationTranslation(ToJolt(rotation), origin), JPH::CollideShapeSettings(), origin, collector, {}, {}, filter);

		std::vector<entt::entity> found;
		for (const JPH::BodyID id : collector.Found)
			found.push_back(Objects[JoltBodyData::Of(*Physics.GetBodyLockInterfaceNoLock().TryGetBody(id)).Slot].Entity);
		std::sort(found.begin(), found.end());
		found.erase(std::unique(found.begin(), found.end()), found.end());
		return found;
	}

} // namespace Pillar
