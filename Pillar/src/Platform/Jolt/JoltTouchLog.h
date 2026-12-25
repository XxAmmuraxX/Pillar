#pragma once

#include <Jolt/Jolt.h>

#include "Pillar/ECS/Components/Physics/TouchComponent.h"
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <array>
#include <cstdint>
#include <functional>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace Pillar {

	// Turns what Jolt says about touches into news: who started and who stopped touching. It only hears
	// of pairs of which at least one has a TouchComponent.
	//
	// In each step, Jolt reports all pairs that are close to each other. Two things need care:
	//
	// Being close is not touching. Jolt already reports things that are 2 cm apart. They count from the
	// moment they are about to meet, until Jolt no longer reports them.
	//
	// Jolt goes silent about things that sleep, as if they had come apart. So a pair only ends if one of
	// the two was awake, or is gone.
	class JoltTouchLog
	{
	public:
		explicit JoltTouchLog(float stepSeconds) : m_StepSeconds(stepSeconds) {}

		// Called by Jolt in the middle of a step, from several threads at once.
		void Add(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold, const JPH::ContactSettings& settings);

		// A touch that Jolt doesn't report, because one of the two is a walking character. Between two steps
		void Add(JPH::BodyID a, JPH::BodyID b, const glm::vec3& point, const glm::vec3& normalToA, float speed, float impulse);

		// To be called after each step. Adds to the news, in the same order in every run.
		// entityOf gives null for a body that is gone.
		void FinishStep(const std::function<entt::entity(JPH::BodyID)>& entityOf, const std::function<bool(JPH::BodyID)>& wasAwake, std::vector<Touch>& news);

		// Tells once more what already touches this one, because it has only started to listen.
		void Repeat(entt::entity entity);

	private:
		struct Contact
		{
			JPH::BodyID A, B;
			entt::entity EntityA, EntityB;
			glm::vec3 Point, Normal;
			float Speed, Impulse;
			bool IsSensor, IsMeeting;
		};
		struct Pair
		{
			JPH::BodyID A, B;
			bool IsSensor, IsTold;
			uint32_t SeenInStep;
		};
		// Several lists, so that the threads seldom wait for each other
		struct alignas(64) List
		{
			std::mutex Mutex;
			std::vector<Contact> Contacts;
		};

		float m_StepSeconds;
		uint32_t m_Step = 0;
		std::array<List, 16> m_Lists;
		std::vector<Contact> m_Contacts;
		std::unordered_map<uint64_t, Pair> m_Pairs; // By the two entities, because a body is replaced when its object changes its shape.
		std::vector<uint64_t> m_Ended;
	};

}
