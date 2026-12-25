#include "CreatureLegs.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/ColliderComponent.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/Logger.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace Pillar {

	glm::quat TurnBetween(const glm::vec3& from, const glm::vec3& to)
	{
		const float cosine = glm::dot(from, to);
		if (cosine < -0.9999f)
			return glm::angleAxis(glm::pi<float>(), NormalOr(glm::cross(from, glm::vec3(1.0f, 0.0f, 0.0f)), { 0.0f, 0.0f, 1.0f }));
		const glm::vec3 axis = glm::cross(from, to);
		return glm::normalize(glm::quat(1.0f + cosine, axis.x, axis.y, axis.z));
	}

	WalkFrame::WalkFrame(WalkKind kind, const BodyPose& pose, const glm::vec3& up)
		: Pose(pose)
		, Up(up)
	{
		if (kind == WalkKind::Solid)
		{
			const glm::vec3 levelBack = Level(pose.Rotation * glm::vec3(0.0f, 0.0f, 1.0f)), levelRight = Level(pose.Rotation * glm::vec3(1.0f, 0.0f, 0.0f));
			// When it stands on its head, its right side still says where its back is.
			B = glm::length(levelBack) > 0.3f ? glm::normalize(levelBack) : NormalOr(glm::cross(levelRight, Up), { 0.0f, 0.0f, 1.0f });
			A = glm::cross(Up, B);
		}
		else if (kind == WalkKind::Above)
		{
			Up = { 0.0f, 0.0f, 1.0f };
			A = pose.Rotation * glm::vec3(1.0f, 0.0f, 0.0f);
			B = pose.Rotation * glm::vec3(0.0f, 1.0f, 0.0f);
		}
		else
		{
			A = { Up.y, -Up.x, 0.0f };
			B = { 0.0f, 0.0f, 1.0f };
		}
	}

	bool MeasureLeg(Scene& scene, entt::entity body, entt::entity tip, WalkKind kind, LegChain& chain, WalkPlan::Leg& plan, uint32_t footParts)
	{
		entt::registry& registry = scene.GetRegistry();
		const LegComponent& own = registry.get<LegComponent>(tip);
		std::vector<entt::entity> parts;
		for (Entity above = scene.GetParent(Entity(tip, &scene)); above && above != Entity(body, &scene); above = above.GetParent())
			parts.push_back(above);
		std::reverse(parts.begin(), parts.end());
		// The bones between the body and the leg are its back.
		const size_t back = own.Parts > 0 && own.Parts < parts.size() ? parts.size() - own.Parts : 0;
		glm::mat4 matrix(1.0f);
		glm::quat turn(1.0f, 0.0f, 0.0f, 0.0f);
		for (size_t i = 0; i < back; ++i)
		{
			const auto& local = registry.get<TransformComponent>(parts[i]);
			matrix = matrix * local.GetTransform();
			turn = glm::normalize(turn * local.Rotation);
		}
		chain.Root = back > 0 ? parts[back - 1] : body;
		parts.erase(parts.begin(), parts.begin() + back);
		if (parts.empty() || parts.size() > LegSolver::MostParts)
		{
			PIL_CORE_WARN("A creature's leg needs 1 to {} parts between the body and the foot, but one has {}. It is left out. For a leg that begins at a bone of the back, LegComponent::Parts says how many parts it has.", LegSolver::MostParts, parts.size());
			return false;
		}

		chain.Tip = tip;
		chain.Count = static_cast<uint32_t>(parts.size());
		std::array<glm::vec3, LegSolver::MostParts + 1> points;
		for (uint32_t i = 0; i <= chain.Count; ++i)
		{
			const auto& local = registry.get<TransformComponent>(i < chain.Count ? parts[i] : tip);
			matrix = matrix * local.GetTransform();
			turn = glm::normalize(turn * local.Rotation);
			points[i] = matrix[3];
			if (i == chain.Count)
			{
				chain.BuiltTip = turn;
				chain.BuiltTipPlace = local.Position;
				break;
			}
			chain.Parts[i] = parts[i];
			chain.BuiltPlaces[i] = local.Position;
			chain.BuiltTurns[i] = turn;
		}
		const uint32_t bending = chain.Count - std::min(footParts, chain.Count - 1);
		plan.Solver = LegSolver(points.data(), bending + 1, { 0.0f, 1.0f, 0.0f }, kind != WalkKind::Solid);
		plan.Sole = points[chain.Count] - points[bending];
		plan.WantedRhythm = own.Rhythm;
		plan.WantedStepTime = own.StepTime;
		return true;
	}

	void AddLegBodies(Scene& scene, PhysicsSystem& physics, entt::entity creature, LegChain& chain, WalkKind kind, float size, float partMass, bool hasMuscles)
	{
		entt::registry& registry = scene.GetRegistry();
		const auto* bodyCollider = registry.try_get<Collider3DComponent>(creature);
		const auto* flatCollider = registry.try_get<ColliderComponent>(creature);
		const glm::vec3 speed = physics.GetLinearVelocity(creature), spin = physics.GetAngularVelocity(creature), middle = physics.GetCenterOfMass(creature);
		const float thickness = std::max(registry.get<LegComponent>(chain.Tip).Thickness, 0.01f);
		// Muscles hold up a heavy body with these parts, and thin rods tremble then. They turn as slowly as thicker ones would.
		float whole = 0.0f;
		for (uint32_t i = 0; i < chain.Count; ++i)
			whole += size * glm::length(registry.get<TransformComponent>(i + 1 < chain.Count ? chain.Parts[i + 1] : chain.Tip).Position);
		const float bulk = !hasMuscles ? 0.0f : 0.035f * whole * glm::smoothstep(0.025f, 0.015f, thickness / std::max(whole, 1e-4f));
		// A foot that lies flat has to tilt to all sides. And the legs of a model that has such feet are often a little crooked, so
		// their knees don't turn around one axis only. Muscles hold them, so all of their joints may turn to all sides.
		const bool isCrooked = hasMuscles && kind == WalkKind::Solid && registry.get<LegComponent>(chain.Tip).FootParts > 0;
		chain.AddedBodies = 0;
		chain.BackTurn = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		for (Entity bone(chain.Root, &scene); bone && bone != Entity(creature, &scene); bone = bone.GetParent())
			chain.BackTurn = glm::normalize(registry.get<TransformComponent>(bone).Rotation * chain.BackTurn);
		for (uint32_t i = 0; i < chain.Count; ++i)
		{
			const entt::entity part = chain.Parts[i];
			chain.StartTurns[i] = registry.get<TransformComponent>(part).Rotation;
			if (i == 0 && chain.Root != creature)
				chain.StartTurns[i] = glm::normalize(chain.BackTurn * chain.StartTurns[i]);
			const glm::vec3 bone = registry.get<TransformComponent>(i + 1 < chain.Count ? chain.Parts[i + 1] : chain.Tip).Position;
			const float length = glm::length(bone);
			if (length < 1e-4f || registry.any_of<Rigidbody3DComponent, RigidbodyComponent, Collider3DComponent, ColliderComponent, JointComponent>(part))
				continue;
			const glm::vec3 along = bone / length;
			chain.AddedBodies |= 1u << i;

			// How far the knee is bent now, so that it can't bend the wrong way
			JointComponent joint;
			if (i == 0 || isCrooked)
			{
				joint = JointComponent::Ball(along, 1.0f, 0.4f);
				if (kind == WalkKind::Side)
					joint = JointComponent::Hinge().Between(-1.4f, 1.4f);
			}
			else
			{
				const auto& local = registry.get<TransformComponent>(part);
				const glm::vec3 before = glm::conjugate(local.Rotation) * NormalOr(local.Position, along); // The part above, as this one sees it
				const glm::vec3 across = glm::cross(before, along);
				// Bones in one line don't say which way they bend.
				const glm::vec3 axis = glm::length(across) > 0.02f ? glm::normalize(across) : NormalOr(glm::cross(along, std::abs(along.z) < 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f)), { 0.0f, 0.0f, 1.0f });
				const float bent = std::atan2(glm::length(across), glm::dot(before, along));
				joint = JointComponent::Hinge(axis).Between(std::min(0.05f - bent, 0.0f), std::max(2.5f - bent, 0.0f));
				if (kind == WalkKind::Side)
				{
					if (axis.z < 0.0f) // Flat hinges always turn around Z.
						joint.Between(-joint.UpperLimit, -joint.LowerLimit);
					joint.Axis = { 0.0f, 0.0f, 1.0f };
				}
			}
			joint.Friction = partMass * 9.81f * length * size * 0.4f;
			if (kind == WalkKind::Solid)
			{
				Collider3DComponent collider = Collider3DComponent::Capsule(thickness / size, length + 0.5f * thickness / size);
				collider.Offset = bone * 0.5f;
				collider.Rotation = TurnBetween({ 0.0f, 1.0f, 0.0f }, along);
				collider.Friction = 0.8f;
				if (bodyCollider)
				{
					collider.CategoryBits = bodyCollider->CategoryBits;
					collider.MaskBits = bodyCollider->MaskBits;
				}
				Rigidbody3DComponent body;
				body.Mass = partMass;
				body.Bulk = bulk;
				body.AngularDamping = 0.6f;
				registry.emplace<Collider3DComponent>(part, collider);
				registry.emplace<Rigidbody3DComponent>(part, body);
			}
			else
			{
				// Flat colliders don't grow with the object.
				const glm::vec2 end = glm::vec2(bone) * size, side = glm::vec2(-along.y, along.x) * thickness;
				ColliderComponent collider = ColliderComponent::Polygon({ side, -side, end - side, end + side });
				collider.Density = partMass / std::max(2.0f * thickness * length * size, 1e-6f);
				collider.Friction = 0.8f;
				if (flatCollider)
				{
					collider.CategoryBits = flatCollider->CategoryBits;
					collider.MaskBits = flatCollider->MaskBits;
					collider.GroupIndex = flatCollider->GroupIndex;
				}
				registry.emplace<ColliderComponent>(part, collider);
				registry.emplace<RigidbodyComponent>(part).AngularDamping = 0.6f;
			}
			registry.emplace<JointComponent>(part, joint);
			// It keeps flying the way the creature did.
			physics.SetLinearVelocity(part, speed + glm::cross(spin, scene.GetWorldPosition(part) - middle));
			physics.SetAngularVelocity(part, spin);
		}
	}

	void RemoveLegBodies(Scene& scene, LegChain& chain)
	{
		entt::registry& registry = scene.GetRegistry();
		for (uint32_t i = 0; i < chain.Count; ++i)
			if (chain.AddedBodies & (1u << i))
			{
				registry.get<TransformComponent>(chain.Parts[i]).Position = chain.BuiltPlaces[i];
				registry.remove<Rigidbody3DComponent, RigidbodyComponent, Collider3DComponent, ColliderComponent, JointComponent>(chain.Parts[i]);
			}
		chain.AddedBodies = 0;
	}

} // namespace Pillar
