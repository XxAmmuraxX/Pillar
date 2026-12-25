#pragma once

#include "CreatureLegs.h"
#include "Fingers.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cstdint>
#include <vector>

// Only used inside the engine.
namespace Pillar {

	// One limb can be a leg and an arm in turns. Both of them get the hand to the same place, but they don't bend
	// every bone the same way. This remembers how all of them were, and lets the new way fade in.
	class Handover
	{
	public:
		void Begin(const entt::registry& registry, const entt::entity* parts, uint32_t count, entt::entity hand, const Fingers* fingers)
		{
			std::vector<entt::entity> all(parts, parts + count);
			all.push_back(hand);
			if (fingers)
				fingers->AddBones(all);
			m_Bones.clear();
			for (const entt::entity entity : all)
				if (const auto* local = registry.valid(entity) ? registry.try_get<TransformComponent>(entity) : nullptr)
					m_Bones.push_back({ entity, local->Position, local->Rotation });
		}

		// Comes after everything has been bent the new way. 0 is how it was, 1 is the new way.
		void Mix(entt::registry& registry, float share) const
		{
			for (const Bone& bone : m_Bones)
				if (auto* local = registry.valid(bone.Entity) ? registry.try_get<TransformComponent>(bone.Entity) : nullptr)
				{
					if (local->Position != bone.Position) // Most bones only turn, and rounding would move them bit by bit.
						local->Position = glm::mix(bone.Position, local->Position, share);
					local->Rotation = glm::normalize(glm::slerp(bone.Rotation, local->Rotation, share));
				}
		}

	private:
		struct Bone
		{
			entt::entity Entity = entt::null;
			glm::vec3 Position{ 0.0f };
			glm::quat Rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
		};
		std::vector<Bone> m_Bones;
	};

	// How far a way is bent out of its line at a time from 0 to 1. Begins and ends softly, and is 1 in the middle.
	inline float Bulge(float t) { return 16.0f * t * t * (1.0f - t) * (1.0f - t); }

	// A hand that comes down from above its shoulder would pass right by it, and its elbow would whip around. So the way
	// goes around the shoulder: this is how far it has to bulge out to stay that clear of it, or as clear as at its ends. If
	// it goes right through it, it takes the usual side.
	template <typename Way>
	glm::vec3 GoAround(const Way& way, const glm::vec3& shoulder, float clear, const glm::vec3& usual)
	{
		clear = std::min({ clear, glm::distance(way(0.0f), shoulder), glm::distance(way(1.0f), shoulder) });
		float closest = clear, when = 0.5f;
		for (float t = 0.0625f; t < 1.0f; t += 0.0625f)
			if (const float away = glm::distance(way(t), shoulder); away < closest)
			{
				closest = away;
				when = t;
			}
		if (closest >= clear)
			return glm::vec3(0.0f);
		const glm::vec3 along = NormalOr(way(when + 0.03f) - way(when - 0.03f), glm::vec3(0.0f));
		glm::vec3 out = way(when) - shoulder + usual * (clear - closest);
		out -= along * glm::dot(out, along);
		return NormalOr(out, usual) * ((clear - closest) / std::max(Bulge(when), 0.3f));
	}

} // namespace Pillar
