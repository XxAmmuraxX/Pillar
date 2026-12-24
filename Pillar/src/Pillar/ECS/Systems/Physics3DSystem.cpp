#include "Platform/Jolt/JoltRuntime.h"
#include "Platform/Jolt/JoltLayers.h"
#include "Platform/Jolt/JoltShapes.h"
#include "Platform/Jolt/JoltTouches.h"

#include "Physics3DSystem.h"
#include "Pillar/Assets/ParallelFor.h"
#include "Pillar/ECS/Components/Core/HierarchyComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/Logger.h"

#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/EmptyShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <algorithm>
#include <chrono>
#include <cmath>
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

		struct Pose
		{
			glm::vec3 Position{ 0.0f };
			glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
		};

		// Sits on every object that the physics looks after, and says which entry of the list is its own.
		// If the scene is filled anew, the new objects don't have it, even if they got the old handles.
		struct Physics3DLink
		{
			uint32_t Slot = 0;
		};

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
			const glm::vec3 difference = glm::abs(a - b), size = glm::abs(a) + glm::abs(b);
			return difference.x <= size.x * 1e-4f && difference.y <= size.y * 1e-4f && difference.z <= size.z * 1e-4f;
		}

		TransformComponent WorldTransform(Scene& scene, entt::entity entity, const TransformComponent& local)
		{
			if (!scene.GetRegistry().all_of<HierarchyComponent>(entity))
				return local;
			TransformComponent world = local; // Keeps the signs of the scale.
			world.SetFromMatrix(scene.ComputeWorldTransform(entity));
			return world;
		}

		JPH::EMotionType ToJolt(BodyType3D type)
		{
			switch (type)
			{
			case BodyType3D::Static: return JPH::EMotionType::Static;
			case BodyType3D::Kinematic: return JPH::EMotionType::Kinematic;
			default: return JPH::EMotionType::Dynamic;
			}
		}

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

	}

	struct Physics3DSystem::World
	{
		// One object of the scene, and what the physics last knew about it. The scene can be changed by
		// anyone at any time, so each update compares the two.
		struct Object
		{
			entt::entity Entity = entt::null; // Null: this entry is free.
			JPH::BodyID Body;                 // Invalid while the object is switched off.
			bool HasSettings = false;
			bool HasCollider = false;
			bool IsChild = false;
			bool IsUnchanged = false; // Since the last update
			bool IsCarried = false; // Kinematic, and on its way to where its transform is.
			uint32_t SeenInStep = 0;
			Rigidbody3DComponent Settings;
			Collider3DComponent Collider;
			TransformComponent SeenLocal, SeenWorld;
			Pose Previous, Current;     // After the last two steps. What is drawn lies in between.
			Pose CarryFrom, CarryTo;    // Where the transform was in the last update, and where it is now
			glm::vec3 LinearVelocity{ 0.0f }, AngularVelocity{ 0.0f }; // Kept while it has no body

			BodyType3D GetType() const { return HasSettings ? Settings.Type : BodyType3D::Static; }
		};

		struct Push
		{
			uint32_t Slot;
			entt::entity Entity;
			glm::vec3 Force, Torque;                                 // Asked for since the last update
			glm::vec3 Impulse{ 0.0f }, AngularImpulse{ 0.0f }; // What they add up to over time
		};

		World(const glm::vec3& gravity, uint32_t maxBodies);

		void Synchronise(Scene& scene, float passed);
		void Step(int count, float waitedBefore, float passed);
		void Write(Scene& scene, float share);

		Object* Find(Scene& scene, entt::entity entity);
		JPH::Body* FindBody(const Object* object);
		void AddPush(Scene& scene, entt::entity entity, const glm::vec3& force, const glm::vec3& torque, const glm::vec3* point);

		bool BelongsHere(Scene& scene, entt::entity entity, bool hasSettings, bool hasCollider);
		void Compare(Scene& scene, uint32_t slot, const TransformComponent& local, const Rigidbody3DComponent* settings, const Collider3DComponent* collider, float passed);
		void Add(Scene& scene, const std::vector<entt::entity>& entities);
		bool CreateBody(uint32_t slot, const Pose& pose);
		void DestroyBody(Object& object);
		void Teleport(Object& object, const Pose& pose);
		void Carry(float share);
		void WakeAround(JPH::AABox box);
		void WriteChild(Scene& scene, Object& object, float share);

		std::shared_ptr<JoltRuntime> Runtime = JoltRuntime::Get();
		JoltShapes Shapes;
		JoltLayers::Groups Groups;
		JoltLayers::GroupFilter GroupFilter;
		JoltLayers::PairFilter PairFilter;
		JoltTouches Touches;
		JPH::TempAllocatorImplWithMallocFallback Scratch;
		JPH::PhysicsSystem Physics;
		JPH::BodyInterface& Bodies = Physics.GetBodyInterfaceNoLock(); // Pillar only calls it between steps.

		std::vector<Object> Objects;
		std::vector<uint32_t> Free;
		std::vector<uint32_t> Moving, Settled; // Awake, and fallen asleep since the last update
		std::vector<uint32_t> Carried, Children;
		std::vector<Push> Pushes;
		std::vector<entt::entity> New;
		std::vector<JPH::BodyID> NewBodies;
		float Waiting = 0.0f; // Time that is not enough for a step yet
		uint32_t StepNumber = 0;
		bool ReportedFull = false, ReportedPart = false, ReportedTouches = false; // Each warning comes once.
	};

	// ------------------------------------------------------------------
	// Keeping the scene and the physics in step

	// Pairs of objects that can touch at once. Room is set aside for all of them, but memory that is
	// never used costs nothing.
	static uint32_t MostTouches(uint32_t maxBodies) { return std::clamp<uint32_t>(maxBodies, 1024, 65536); }

	Physics3DSystem::World::World(const glm::vec3& gravity, uint32_t maxBodies)
		: Touches(maxBodies), Scratch(MostTouches(maxBodies) * (JPH::ContactConstraintManager::cMaxConstraintSize + 32) + 8 * 1024 * 1024)
	{
		Physics.Init(maxBodies, 0, MostTouches(maxBodies) * 2, MostTouches(maxBodies), Groups, GroupFilter, PairFilter);
		Physics.SetGravity(ToJolt(gravity));
		Physics.SetContactListener(&Touches);
	}

	// Scenery that hangs from a moving object is part of it, not a wall in the way.
	bool Physics3DSystem::World::BelongsHere(Scene& scene, entt::entity entity, bool hasSettings, bool hasCollider)
	{
		if (hasSettings || !hasCollider)
			return hasSettings;
		const entt::registry& registry = scene.GetRegistry();
		if (!registry.all_of<HierarchyComponent>(entity))
			return true;
		for (Entity above = scene.GetParent(Entity(entity, &scene)); above; above = above.GetParent())
		{
			if (!registry.all_of<Rigidbody3DComponent>(above))
				continue;
			if (!ReportedPart)
				PIL_CORE_WARN("A Collider3DComponent below an object with a Rigidbody3DComponent does nothing yet. Give the upper object one collider of its own.");
			ReportedPart = true;
			return false;
		}
		return true;
	}

	void Physics3DSystem::World::Synchronise(Scene& scene, float passed)
	{
		entt::registry& registry = scene.GetRegistry();
		Carried.clear();
		Children.clear();

		const auto& links = registry.storage<Physics3DLink>();
		const auto& transforms = registry.storage<TransformComponent>();
		const auto& settings = registry.storage<Rigidbody3DComponent>();
		const auto& colliders = registry.storage<Collider3DComponent>();
		const auto& hierarchy = registry.storage<HierarchyComponent>();

		// Most objects are as they were. Finding that out only reads, so threads can share it.
		ParallelForRanges(Objects.size(), 1024, [&](size_t begin, size_t end)
		{
			for (size_t slot = begin; slot < end; ++slot)
			{
				Object& object = Objects[slot];
				const entt::entity entity = object.Entity;
				object.IsUnchanged = entity == entt::null || (!object.IsChild && !object.IsCarried
					&& links.contains(entity) && links.get(entity).Slot == slot && !hierarchy.contains(entity)
					&& transforms.contains(entity) && transforms.get(entity) == object.SeenLocal
					&& settings.contains(entity) == object.HasSettings && (!object.HasSettings || settings.get(entity) == object.Settings)
					&& colliders.contains(entity) == object.HasCollider && (!object.HasCollider || colliders.get(entity) == object.Collider));
			}
		});

		for (uint32_t slot = 0; slot < Objects.size(); ++slot)
		{
			if (Objects[slot].IsUnchanged)
				continue;
			const entt::entity entity = Objects[slot].Entity;

			const bool isKnown = links.contains(entity) && links.get(entity).Slot == slot;
			const bool hasSettings = isKnown && settings.contains(entity), hasCollider = isKnown && colliders.contains(entity);
			if (isKnown && transforms.contains(entity) && BelongsHere(scene, entity, hasSettings, hasCollider))
			{
				Compare(scene, slot, transforms.get(entity), hasSettings ? &settings.get(entity) : nullptr, hasCollider ? &colliders.get(entity) : nullptr, passed);
				continue;
			}

			if (isKnown)
				registry.remove<Physics3DLink>(entity);
			DestroyBody(Objects[slot]);
			Objects[slot] = Object();
			Free.push_back(slot);
		}

		New.clear();
		for (const entt::entity entity : registry.view<Collider3DComponent, TransformComponent>(entt::exclude<Physics3DLink>))
			New.push_back(entity);
		for (const entt::entity entity : registry.view<Rigidbody3DComponent, TransformComponent>(entt::exclude<Physics3DLink, Collider3DComponent>))
			New.push_back(entity);
		if (!New.empty())
			Add(scene, New);
	}

	void Physics3DSystem::World::Compare(Scene& scene, uint32_t slot, const TransformComponent& local, const Rigidbody3DComponent* settings, const Collider3DComponent* collider, float passed)
	{
		Object& object = Objects[slot];
		object.IsChild = scene.GetRegistry().all_of<HierarchyComponent>(object.Entity);
		const bool sameSettings = object.HasSettings == (settings != nullptr) && (!settings || *settings == object.Settings);
		const bool sameCollider = object.HasCollider == (collider != nullptr) && (!collider || *collider == object.Collider);
		if (object.IsCarried) // If it doesn't move on, only the rest of the way is left.
			object.CarryFrom = object.CarryTo;

		if (object.IsChild || !sameSettings || !sameCollider || local != object.SeenLocal)
		{
			const TransformComponent world = WorldTransform(scene, object.Entity, local);
			// A dynamic object goes its own way when its parent moves. Everything else goes along.
			const TransformComponent& now = object.GetType() == BodyType3D::Dynamic ? local : world;
			const TransformComponent& before = object.GetType() == BodyType3D::Dynamic ? object.SeenLocal : object.SeenWorld;
			const bool wasMoved = now.Position != before.Position || now.Rotation != before.Rotation;

			const bool sameShape = object.HasCollider == (collider != nullptr) && (!collider || collider->HasSameShape(object.Collider)) && IsSameScale(world.Scale, object.SeenWorld.Scale);
			const bool sameKind = sameSettings || (settings && object.HasSettings && settings->Type == object.Settings.Type && settings->Mass == object.Settings.Mass
				&& settings->LockPosition == object.Settings.LockPosition && settings->LockRotation == object.Settings.LockRotation && settings->IsEnabled == object.Settings.IsEnabled);

			const Pose carryFrom = PoseOf(object.SeenWorld), pose = PoseOf(world);
			object.HasSettings = settings != nullptr;
			object.HasCollider = collider != nullptr;
			object.Settings = settings ? *settings : Rigidbody3DComponent(BodyType3D::Static);
			object.Collider = collider ? *collider : Collider3DComponent();
			object.SeenLocal = local;
			object.SeenWorld = world;

			if (!sameShape || !sameKind)
			{
				const Pose place = wasMoved || object.Body.IsInvalid() ? pose : object.Current;
				DestroyBody(object);
				if (CreateBody(slot, place))
				{
					Bodies.AddBody(object.Body, JPH::EActivation::Activate);
					WakeAround(FindBody(&object)->GetWorldSpaceBounds());
				}
			}
			else if (!object.Body.IsInvalid())
			{
				if (!sameSettings || !sameCollider)
				{
					JPH::Body& body = *FindBody(&object);
					body.SetFriction(object.Collider.Friction);
					body.SetRestitution(object.Collider.Restitution);
					body.SetUserData(JoltBodyData{ slot, object.Collider.RollingResistance }.Pack());
					body.SetIsSensor(object.Collider.IsSensor);
					Bodies.SetObjectLayer(object.Body, JoltLayers::Pack(object.Collider.CategoryBits, object.Collider.MaskBits, object.GetType() != BodyType3D::Static));
					if (JPH::MotionProperties* motion = body.GetMotionPropertiesUnchecked())
					{
						motion->SetGravityFactor(object.Settings.GravityScale);
						motion->SetLinearDamping(std::max(object.Settings.LinearDamping, 0.0f));
						motion->SetAngularDamping(std::max(object.Settings.AngularDamping, 0.0f));
						Bodies.SetMotionQuality(object.Body, object.Settings.IsBullet ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete);
					}
					WakeAround(body.GetWorldSpaceBounds());
				}

				if (wasMoved && object.GetType() == BodyType3D::Kinematic)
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

		if (object.IsCarried)
			Carried.push_back(slot);
		if (object.IsChild && object.GetType() == BodyType3D::Dynamic)
			Children.push_back(slot);
	}

	void Physics3DSystem::World::Add(Scene& scene, const std::vector<entt::entity>& entities)
	{
		entt::registry& registry = scene.GetRegistry();
		NewBodies.clear();
		for (const entt::entity entity : entities)
		{
			const auto* settings = registry.try_get<Rigidbody3DComponent>(entity);
			const auto* collider = registry.try_get<Collider3DComponent>(entity);
			if (!BelongsHere(scene, entity, settings != nullptr, collider != nullptr))
				continue;

			if (Free.empty())
			{
				Free.push_back(static_cast<uint32_t>(Objects.size()));
				Objects.emplace_back();
			}
			const uint32_t slot = Free.back();
			Free.pop_back();
			registry.emplace<Physics3DLink>(entity, Physics3DLink{ slot });

			Object& object = Objects[slot];
			object.Entity = entity;
			object.HasSettings = settings != nullptr;
			object.HasCollider = collider != nullptr;
			object.IsChild = registry.all_of<HierarchyComponent>(entity);
			object.Settings = settings ? *settings : Rigidbody3DComponent(BodyType3D::Static);
			if (collider)
				object.Collider = *collider;
			object.SeenLocal = registry.get<TransformComponent>(entity);
			object.SeenWorld = WorldTransform(scene, entity, object.SeenLocal);
			if (object.IsChild && object.GetType() == BodyType3D::Dynamic)
				Children.push_back(slot);
			if (CreateBody(slot, PoseOf(object.SeenWorld)))
				NewBodies.push_back(object.Body);
		}
		if (NewBodies.empty())
			return;

		// All at once: Jolt then sorts them into its search tree properly.
		const int count = static_cast<int>(NewBodies.size());
		const JPH::BodyInterface::AddState state = Bodies.AddBodiesPrepare(NewBodies.data(), count);
		Bodies.AddBodiesFinalize(NewBodies.data(), count, state, JPH::EActivation::Activate);
	}

	bool Physics3DSystem::World::CreateBody(uint32_t slot, const Pose& pose)
	{
		Object& object = Objects[slot];
		object.Previous = object.Current = pose;
		object.IsCarried = false;
		if (!object.Settings.IsEnabled)
			return false;

		const Rigidbody3DComponent& from = object.Settings;
		const Collider3DComponent& collider = object.Collider;
		const JPH::EAllowedDOFs axes = FreeAxes(from);
		JPH::EMotionType type = ToJolt(object.GetType());
		if (type == JPH::EMotionType::Dynamic && axes == JPH::EAllowedDOFs::None)
			type = JPH::EMotionType::Static; // Locked all round. Jolt can't handle a body that is free to do nothing.

		const JPH::RefConst<JPH::Shape> shape = object.HasCollider ? Shapes.Get(collider, object.SeenWorld.Scale) : JPH::RefConst<JPH::Shape>(new JPH::EmptyShape());
		JPH::BodyCreationSettings settings(shape, ToJolt(pose.Position), ToJolt(pose.Rotation), type, JoltLayers::Pack(collider.CategoryBits, collider.MaskBits, type != JPH::EMotionType::Static));
		settings.mUserData = JoltBodyData{ slot, collider.RollingResistance }.Pack();
		settings.mFriction = collider.Friction;
		settings.mRestitution = collider.Restitution;
		settings.mIsSensor = collider.IsSensor;
		if (type != JPH::EMotionType::Static)
		{
			settings.mLinearDamping = std::max(from.LinearDamping, 0.0f);
			settings.mAngularDamping = std::max(from.AngularDamping, 0.0f);
			settings.mGravityFactor = from.GravityScale;
			settings.mMotionQuality = from.IsBullet ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
			settings.mLinearVelocity = ToJolt(object.LinearVelocity);
			settings.mAngularVelocity = ToJolt(object.AngularVelocity);
		}
		if (type == JPH::EMotionType::Dynamic)
		{
			settings.mAllowedDOFs = axes;
			if (!object.HasCollider) // Nothing to work a mass out from: a ball one metre wide.
			{
				settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
				settings.mMassPropertiesOverride.mMass = from.Mass > 0.0f ? from.Mass : 1.0f;
				settings.mMassPropertiesOverride.mInertia = JPH::Mat44::sScale(0.1f * settings.mMassPropertiesOverride.mMass);
			}
			else if (from.Mass > 0.0f)
			{
				settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
				settings.mMassPropertiesOverride.mMass = from.Mass;
			}
		}

		const JPH::Body* body = Bodies.CreateBody(settings);
		if (!body)
		{
			if (!ReportedFull)
				PIL_CORE_ERROR("The 3D physics is full: only {} objects take part. Pass a higher number to Physics3DSystem.", Physics.GetMaxBodies());
			ReportedFull = true;
			return false;
		}
		object.Body = body->GetID();
		return true;
	}

	void Physics3DSystem::World::DestroyBody(Object& object)
	{
		if (object.Body.IsInvalid())
			return;
		const JPH::Body& body = *FindBody(&object);
		const JPH::AABox box = body.GetWorldSpaceBounds();
		if (!body.IsStatic())
		{
			object.LinearVelocity = FromJolt(body.GetLinearVelocity());
			object.AngularVelocity = FromJolt(body.GetAngularVelocity());
		}
		Bodies.RemoveBody(object.Body);
		Bodies.DestroyBody(object.Body);
		object.Body = JPH::BodyID();
		WakeAround(box); // What rested on it has to fall.
	}

	void Physics3DSystem::World::Teleport(Object& object, const Pose& pose)
	{
		const JPH::AABox before = FindBody(&object)->GetWorldSpaceBounds();
		Bodies.SetPositionAndRotation(object.Body, ToJolt(pose.Position), ToJolt(pose.Rotation), JPH::EActivation::Activate);
		object.Previous = object.Current = pose;
		if (object.GetType() == BodyType3D::Kinematic) // The game has taken over, so its old speed is no longer wanted.
			Bodies.SetLinearAndAngularVelocity(object.Body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
		object.IsCarried = false;
		WakeAround(before);
		WakeAround(FindBody(&object)->GetWorldSpaceBounds());
	}

	void Physics3DSystem::World::WakeAround(JPH::AABox box)
	{
		box.ExpandBy(JPH::Vec3::sReplicate(0.05f));
		Bodies.ActivateBodiesInAABox(box, JPH::BroadPhaseLayerFilter(), JPH::ObjectLayerFilter());
	}

	Physics3DSystem::World::Object* Physics3DSystem::World::Find(Scene& scene, entt::entity entity)
	{
		entt::registry& registry = scene.GetRegistry();
		if (!registry.valid(entity) || !registry.all_of<Rigidbody3DComponent, TransformComponent>(entity))
			return nullptr;
		if (!registry.all_of<Physics3DLink>(entity))
			Add(scene, { entity });
		const auto* link = registry.try_get<Physics3DLink>(entity);
		return link ? &Objects[link->Slot] : nullptr;
	}

	JPH::Body* Physics3DSystem::World::FindBody(const Object* object)
	{
		return object && !object->Body.IsInvalid() ? Physics.GetBodyLockInterfaceNoLock().TryGetBody(object->Body) : nullptr;
	}

	// ------------------------------------------------------------------
	// Taking the steps

	void Physics3DSystem::World::Step(int count, float waitedBefore, float passed)
	{
		if (count == 0)
			return;
		Settled.clear();

		for (int step = 0; step < count; ++step)
		{
			// The transforms are at the end of this update, and the steps lie somewhere on the way there.
			Carry(passed > 0.0f ? std::clamp(((step + 1) * StepSeconds - waitedBefore) / passed, 0.0f, 1.0f) : 1.0f);

			const float share = 1.0f / (count * StepSeconds);
			for (const Push& push : Pushes)
			{
				const Object& object = Objects[push.Slot];
				if (object.Entity == push.Entity && !object.Body.IsInvalid() && object.GetType() == BodyType3D::Dynamic)
					Bodies.AddForceAndTorque(object.Body, ToJolt(push.Impulse * share), ToJolt(push.AngularImpulse * share));
			}

			const bool isLast = step == count - 1;
			StepNumber += isLast;
			const float gravity = Physics.GetGravity().Length();
			const JPH::BodyID* awake = Physics.GetActiveBodiesUnsafe(JPH::EBodyType::RigidBody);
			ParallelForRanges(Physics.GetNumActiveBodies(JPH::EBodyType::RigidBody), 1024, [&](size_t begin, size_t end)
			{
				for (size_t i = begin; i < end; ++i)
				{
					JPH::Body& body = *Physics.GetBodyLockInterfaceNoLock().TryGetBody(awake[i]);
					Touches.Prepare(body, gravity, StepSeconds);
					if (!isLast)
						continue;
					Object& object = Objects[JoltBodyData::Of(body).Slot];
					object.Previous = PoseOf(body);
					object.SeenInStep = StepNumber;
				}
			});
			if (isLast)
			{
				for (const uint32_t slot : Moving)
				{
					if (Objects[slot].SeenInStep == StepNumber)
						continue;
					Objects[slot].Previous = Objects[slot].Current; // Fell asleep in the last update.
					Settled.push_back(slot);
				}
			}

			const JPH::EPhysicsUpdateError problems = Physics.Update(StepSeconds, 1, &Scratch, &Runtime->GetJobs());
			if (problems != JPH::EPhysicsUpdateError::None && !ReportedTouches)
			{
				ReportedTouches = true;
				PIL_CORE_WARN("Too many 3D objects touch each other at once. Some go through each other.");
			}
		}
		Pushes.clear();

		const JPH::BodyID* awake = Physics.GetActiveBodiesUnsafe(JPH::EBodyType::RigidBody);
		Moving.resize(Physics.GetNumActiveBodies(JPH::EBodyType::RigidBody));
		ParallelForRanges(Moving.size(), 1024, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
			{
				const JPH::Body& body = *Physics.GetBodyLockInterfaceNoLock().TryGetBody(awake[i]);
				Moving[i] = JoltBodyData::Of(body).Slot;
				Object& object = Objects[Moving[i]];
				if (object.SeenInStep != StepNumber)
					object.Previous = object.Current; // Something woke it up in this step.
				object.Current = PoseOf(body);
			}
		});
	}

	void Physics3DSystem::World::Carry(float share)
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

	void Physics3DSystem::World::Write(Scene& scene, float share)
	{
		entt::registry& registry = scene.GetRegistry();
		auto& transforms = registry.storage<TransformComponent>();
		const auto isWritten = [](const Object& object)
		{
			return object.Entity != entt::null && !object.Body.IsInvalid() && object.GetType() != BodyType3D::Static && !object.IsCarried;
		};
		Moving.insert(Moving.end(), Settled.begin(), Settled.end()); // One last time
		ParallelForRanges(Moving.size(), 1024, [&](size_t begin, size_t end)
		{
			for (size_t i = begin; i < end; ++i)
			{
				Object& object = Objects[Moving[i]];
				if (!isWritten(object) || object.IsChild)
					continue;
				TransformComponent& transform = transforms.get(object.Entity);
				const Pose pose = Blend(object.Previous, object.Current, share);
				transform.Position = pose.Position;
				transform.Rotation = pose.Rotation;
				object.SeenLocal = object.SeenWorld = transform;
			}
		});
		for (const uint32_t slot : Moving) // The dynamic children are in the list already.
		{
			if (Objects[slot].IsChild && Objects[slot].GetType() == BodyType3D::Kinematic && isWritten(Objects[slot]))
				Children.push_back(slot);
		}
		Moving.resize(Moving.size() - Settled.size());
		Settled.clear();

		// A child is stored relative to its parent, so the parent has to be in its new place first.
		if (Children.empty())
			return;
		const auto& hierarchy = registry.storage<HierarchyComponent>();
		Children.erase(std::remove_if(Children.begin(), Children.end(), [&](uint32_t slot) { return Objects[slot].Entity == entt::null || !hierarchy.contains(Objects[slot].Entity); }), Children.end());
		std::stable_sort(Children.begin(), Children.end(), [&](uint32_t a, uint32_t b) { return hierarchy.get(Objects[a].Entity).Level < hierarchy.get(Objects[b].Entity).Level; });
		for (const uint32_t slot : Children)
			WriteChild(scene, Objects[slot], share);
	}

	void Physics3DSystem::World::WriteChild(Scene& scene, Object& object, float share)
	{
		if (object.Body.IsInvalid())
			return;
		TransformComponent& transform = scene.GetRegistry().get<TransformComponent>(object.Entity);
		const glm::mat4 parent = scene.ComputeParentTransform(object.Entity);
		if (std::abs(glm::determinant(glm::mat3(parent))) < 1e-12f)
			return; // Squashed flat: no place inside it leads to where the object is.

		TransformComponent parentParts;
		parentParts.SetFromMatrix(parent);
		const Pose pose = Blend(object.Previous, object.Current, share);
		transform.Position = glm::vec3(glm::inverse(parent) * glm::vec4(pose.Position, 1.0f));
		transform.Rotation = glm::normalize(glm::conjugate(parentParts.Rotation) * pose.Rotation);
		object.SeenLocal = transform;
		object.SeenWorld = WorldTransform(scene, object.Entity, transform);
	}

	void Physics3DSystem::World::AddPush(Scene& scene, entt::entity entity, const glm::vec3& force, const glm::vec3& torque, const glm::vec3* point)
	{
		Object* object = Find(scene, entity);
		const JPH::Body* body = FindBody(object);
		if (!body || !body->IsDynamic() || !IsFinite(force) || !IsFinite(torque) || (point && !IsFinite(*point)))
			return;
		glm::vec3 turn = torque;
		if (point)
			turn += glm::cross(*point - FromJolt(body->GetCenterOfMassPosition()), force);
		Pushes.push_back({ JoltBodyData::Of(*body).Slot, entity, force, turn });
	}

	// ------------------------------------------------------------------
	// The system

	Physics3DSystem::Physics3DSystem(const glm::vec3& gravity, uint32_t maxBodies)
		: m_Gravity(gravity)
		, m_MaxBodies(std::max(maxBodies, 1u))
	{
	}

	Physics3DSystem::~Physics3DSystem()
	{
		if (m_Scene)
			OnDetach();
	}

	Physics3DSystem::World& Physics3DSystem::GetWorld() const
	{
		if (!m_World)
			m_World = std::make_unique<World>(m_Gravity, m_MaxBodies);
		return *m_World;
	}

	void Physics3DSystem::OnAttach(Scene* scene)
	{
		if (m_Scene)
			OnDetach();
		System::OnAttach(scene);
		scene->SetPhysics3DSystem(this);
	}

	void Physics3DSystem::OnDetach()
	{
		if (m_Scene)
		{
			m_Scene->GetRegistry().clear<Physics3DLink>();
			if (m_Scene->GetPhysics3DSystem() == this)
				m_Scene->SetPhysics3DSystem(nullptr);
		}
		m_World.reset();
		m_Stats = {};
		System::OnDetach();
	}

	void Physics3DSystem::OnUpdate(float deltaTime)
	{
		if (!m_Scene)
			return;
		if (!m_World)
		{
			auto& registry = m_Scene->GetRegistry();
			if (registry.storage<Rigidbody3DComponent>().empty() && registry.storage<Collider3DComponent>().empty())
				return;
		}

		using Clock = std::chrono::steady_clock;
		const auto milliseconds = [](Clock::duration time) { return std::chrono::duration<float, std::milli>(time).count(); };
		const Clock::time_point start = Clock::now();

		World& world = GetWorld();
		const float waitedBefore = world.Waiting;
		world.Waiting = std::min(world.Waiting + (deltaTime > 0.0f ? deltaTime : 0.0f), MostToCatchUp);
		const float passed = world.Waiting - waitedBefore;
		const int steps = static_cast<int>(world.Waiting / StepSeconds + 1e-4f);
		world.Waiting = std::max(world.Waiting - steps * StepSeconds, 0.0f);

		world.Synchronise(*m_Scene, passed);
		for (World::Push& push : world.Pushes)
		{
			push.Impulse += push.Force * passed;
			push.AngularImpulse += push.Torque * passed;
			push.Force = push.Torque = glm::vec3(0.0f);
		}

		const Clock::time_point beforeSteps = Clock::now();
		world.Step(steps, waitedBefore, passed);
		m_Stats.StepMilliseconds = milliseconds(Clock::now() - beforeSteps);

		world.Write(*m_Scene, world.Waiting / StepSeconds);

		m_Stats.Bodies = world.Physics.GetNumBodies();
		m_Stats.AwakeBodies = world.Physics.GetNumActiveBodies(JPH::EBodyType::RigidBody);
		m_Stats.Steps = static_cast<uint32_t>(steps);
		m_Stats.TotalMilliseconds = milliseconds(Clock::now() - start);
	}

	void Physics3DSystem::SetGravity(const glm::vec3& gravity)
	{
		m_Gravity = gravity;
		if (!m_World)
			return;
		m_World->Physics.SetGravity(ToJolt(gravity));
		for (const World::Object& object : m_World->Objects)
		{
			if (!object.Body.IsInvalid() && object.GetType() == BodyType3D::Dynamic)
				m_World->Bodies.ActivateBody(object.Body);
		}
	}

	void Physics3DSystem::SetLinearVelocity(entt::entity entity, const glm::vec3& velocity)
	{
		World::Object* object = m_Scene ? GetWorld().Find(*m_Scene, entity) : nullptr;
		if (!object || !IsFinite(velocity))
			return;
		object->LinearVelocity = velocity;
		object->IsCarried = false;
		if (!object->Body.IsInvalid())
			m_World->Bodies.SetLinearVelocity(object->Body, ToJolt(velocity));
	}

	glm::vec3 Physics3DSystem::GetLinearVelocity(entt::entity entity) const
	{
		const World::Object* object = m_Scene ? GetWorld().Find(*m_Scene, entity) : nullptr;
		if (!object)
			return glm::vec3(0.0f);
		return object->Body.IsInvalid() ? object->LinearVelocity : FromJolt(m_World->Bodies.GetLinearVelocity(object->Body));
	}

	void Physics3DSystem::SetAngularVelocity(entt::entity entity, const glm::vec3& velocity)
	{
		World::Object* object = m_Scene ? GetWorld().Find(*m_Scene, entity) : nullptr;
		if (!object || !IsFinite(velocity))
			return;
		object->AngularVelocity = velocity;
		object->IsCarried = false;
		if (!object->Body.IsInvalid())
			m_World->Bodies.SetAngularVelocity(object->Body, ToJolt(velocity));
	}

	glm::vec3 Physics3DSystem::GetAngularVelocity(entt::entity entity) const
	{
		const World::Object* object = m_Scene ? GetWorld().Find(*m_Scene, entity) : nullptr;
		if (!object)
			return glm::vec3(0.0f);
		return object->Body.IsInvalid() ? object->AngularVelocity : FromJolt(m_World->Bodies.GetAngularVelocity(object->Body));
	}

	void Physics3DSystem::AddForce(entt::entity entity, const glm::vec3& force)
	{
		if (m_Scene)
			GetWorld().AddPush(*m_Scene, entity, force, glm::vec3(0.0f), nullptr);
	}

	void Physics3DSystem::AddForce(entt::entity entity, const glm::vec3& force, const glm::vec3& point)
	{
		if (m_Scene)
			GetWorld().AddPush(*m_Scene, entity, force, glm::vec3(0.0f), &point);
	}

	void Physics3DSystem::AddTorque(entt::entity entity, const glm::vec3& torque)
	{
		if (m_Scene)
			GetWorld().AddPush(*m_Scene, entity, glm::vec3(0.0f), torque, nullptr);
	}

	void Physics3DSystem::AddImpulse(entt::entity entity, const glm::vec3& impulse)
	{
		const JPH::Body* body = m_Scene ? GetWorld().FindBody(m_World->Find(*m_Scene, entity)) : nullptr;
		if (body && body->IsDynamic() && IsFinite(impulse))
			m_World->Bodies.AddImpulse(body->GetID(), ToJolt(impulse));
	}

	void Physics3DSystem::AddImpulse(entt::entity entity, const glm::vec3& impulse, const glm::vec3& point)
	{
		const JPH::Body* body = m_Scene ? GetWorld().FindBody(m_World->Find(*m_Scene, entity)) : nullptr;
		if (body && body->IsDynamic() && IsFinite(impulse) && IsFinite(point))
			m_World->Bodies.AddImpulse(body->GetID(), ToJolt(impulse), ToJolt(point));
	}

	float Physics3DSystem::GetMass(entt::entity entity) const
	{
		const JPH::Body* body = m_Scene ? GetWorld().FindBody(m_World->Find(*m_Scene, entity)) : nullptr;
		const float inverse = body && body->IsDynamic() ? body->GetMotionProperties()->GetInverseMassUnchecked() : 0.0f;
		return inverse > 0.0f ? 1.0f / inverse : 0.0f;
	}

	bool Physics3DSystem::IsAwake(entt::entity entity) const
	{
		const JPH::Body* body = m_Scene ? GetWorld().FindBody(m_World->Find(*m_Scene, entity)) : nullptr;
		return body && body->IsActive();
	}

	void Physics3DSystem::WakeUp(entt::entity entity)
	{
		const JPH::Body* body = m_Scene ? GetWorld().FindBody(m_World->Find(*m_Scene, entity)) : nullptr;
		if (body && !body->IsStatic())
			m_World->Bodies.ActivateBody(body->GetID());
	}

} // namespace Pillar
