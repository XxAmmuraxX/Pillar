#include "Fingers.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"

#include <algorithm>
#include <cmath>

namespace Pillar {

	static glm::vec3 NormalOrZero(const glm::vec3& v)
	{
		const float length = glm::length(v);
		return length > 1e-6f && std::isfinite(length) ? v / length : glm::vec3(0.0f);
	}

	void Fingers::Find(Scene& scene, entt::entity hand, entt::entity leftOut)
	{
		m_Fingers.clear();
		const auto isBone = [&](Entity object) { return object != Entity(leftOut, &scene) && object.HasComponent<TransformComponent>() && !object.HasComponent<MeshRendererComponent>(); };
		for (Entity first : scene.GetChildren(Entity(hand, &scene)))
		{
			if (!isBone(first) || m_Fingers.size() == Most)
				continue;
			Finger finger;
			glm::mat4 matrix(1.0f);
			glm::quat turn(1.0f, 0.0f, 0.0f, 0.0f);
			glm::vec3 last(0.0f); // From the bone before, as that one sees it
			for (Entity bone = first; bone && finger.Count < MostBones;)
			{
				const auto& local = bone.GetComponent<TransformComponent>();
				matrix = matrix * local.GetTransform();
				turn = glm::normalize(turn * local.Rotation);
				finger.Bones[finger.Count] = bone;
				finger.Built[finger.Count] = local.Rotation;
				finger.Turns[finger.Count] = turn;
				finger.Places[finger.Count] = matrix[3];
				if (finger.Count > 0)
					finger.Length += glm::distance(finger.Places[finger.Count], finger.Places[finger.Count - 1]);
				last = local.Position;
				++finger.Count;
				const auto below = scene.GetChildren(bone);
				const auto next = std::find_if(below.begin(), below.end(), isBone);
				bone = next != below.end() ? *next : Entity();
			}
			if (finger.Count < 2 || finger.Length < 1e-5f)
				continue;
			// Nothing says where the last bone ends. Usually it goes on the way the one before did.
			finger.Places[finger.Count] = matrix * glm::vec4(last * 0.9f, 1.0f);
			finger.Length += glm::distance(finger.Places[finger.Count], finger.Places[finger.Count - 1]);
			m_Fingers.push_back(finger);
		}
	}

	glm::vec3 Fingers::GuessWay() const
	{
		glm::vec3 way(0.0f);
		for (uint32_t i = 0; i < GetCount(); ++i)
			way += GetTip(i) + GetKnuckle(i);
		return NormalOrZero(way);
	}

	// The middle of a bent finger is further away from the palm than its ends.
	glm::vec3 Fingers::GuessPalm() const
	{
		glm::vec3 palm(0.0f);
		float length = 0.0f;
		for (const Finger& finger : m_Fingers)
		{
			const glm::vec3 from = finger.Places[0], way = NormalOrZero(finger.Places[finger.Count] - from);
			for (uint32_t i = 1; i < finger.Count; ++i)
			{
				const glm::vec3 joint = finger.Places[i] - from;
				palm -= joint - way * glm::dot(joint, way);
			}
			length += finger.Length;
		}
		return glm::length(palm) > 0.02f * length ? NormalOrZero(palm) : glm::vec3(0.0f);
	}

	void Fingers::SetPalm(const glm::vec3& palm)
	{
		m_Palm = palm;
		glm::vec3 middle(0.0f);
		for (const Finger& finger : m_Fingers)
			middle += NormalOrZero(finger.Places[finger.Count] - finger.Places[0]);
		middle = NormalOrZero(middle - palm * glm::dot(middle, palm));
		for (Finger& finger : m_Fingers)
		{
			const glm::vec3 way = NormalOrZero(finger.Places[finger.Count] - finger.Places[0]);
			finger.Across = NormalOrZero(glm::cross(way, palm));
			for (uint32_t i = 0; i < finger.Count; ++i)
				finger.Axes[i] = glm::conjugate(finger.Turns[i]) * finger.Across;
			finger.SpreadAxis = glm::conjugate(finger.Turns[0]) * palm;
			const glm::vec3 flat = NormalOrZero(way - palm * glm::dot(way, palm));
			finger.Side = glm::clamp(std::atan2(glm::dot(glm::cross(middle, flat), palm), glm::dot(middle, flat)), -1.0f, 1.0f);
		}
	}

	float Fingers::GetDepth(uint32_t number, float bend) const
	{
		const Finger& finger = m_Fingers[number];
		glm::vec3 place = finger.Places[0];
		float angle = 0.0f;
		for (uint32_t i = 0; i < finger.Count; ++i)
		{
			angle += bend * ShareOf(finger, i);
			place += glm::angleAxis(angle, finger.Across) * (finger.Places[i + 1] - finger.Places[i]);
		}
		return glm::dot(place, m_Palm);
	}

	float Fingers::Reach(uint32_t finger, float depth) const
	{
		// More than this would bend it backwards further than it can, or roll it up so that the tip comes back.
		float low = -0.45f, high = 0.75f;
		if (GetDepth(finger, low) >= depth)
			return low;
		if (GetDepth(finger, high) <= depth)
			return high;
		for (int round = 0; round < 10; ++round)
		{
			const float middle = 0.5f * (low + high);
			(GetDepth(finger, middle) < depth ? low : high) = middle;
		}
		return 0.5f * (low + high);
	}

	void Fingers::AddBones(std::vector<entt::entity>& bones) const
	{
		for (const Finger& finger : m_Fingers)
			bones.insert(bones.end(), finger.Bones.begin(), finger.Bones.begin() + finger.Count);
	}

	void Fingers::Bend(entt::registry& registry, uint32_t number, float bend, float spread) const
	{
		const Finger& finger = m_Fingers[number];
		for (uint32_t i = 0; i < finger.Count; ++i)
		{
			auto* transform = registry.valid(finger.Bones[i]) ? registry.try_get<TransformComponent>(finger.Bones[i]) : nullptr;
			if (!transform)
				return;
			const float half = 0.5f * bend * ShareOf(finger, i), sine = std::sin(half);
			glm::quat turn(std::cos(half), finger.Axes[i].x * sine, finger.Axes[i].y * sine, finger.Axes[i].z * sine);
			if (i == 0 && spread != 0.0f)
				turn = glm::angleAxis(finger.Side * spread, finger.SpreadAxis) * turn;
			transform->Rotation = glm::normalize(finger.Built[i] * turn);
		}
	}

} // namespace Pillar
