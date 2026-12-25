#include "JoltTouchLog.h"
#include "JoltRuntime.h"

#include <Jolt/Physics/Body/Body.h>
#include <algorithm>

namespace Pillar {

	namespace {

		uint64_t KeyOf(entt::entity a, entt::entity b) { return uint64_t(entt::to_integral(a)) << 32 | entt::to_integral(b); }
		entt::entity FirstOf(uint64_t key) { return entt::entity(static_cast<uint32_t>(key >> 32)); }
		entt::entity SecondOf(uint64_t key) { return entt::entity(static_cast<uint32_t>(key)); }

		// One of the two at the place where they touch
		struct Side
		{
			JPH::Vec3 Velocity;
			float Lightness = 0.0f; // How much a push along the normal changes the speed there

			Side(const JPH::Body& body, JPH::RVec3Arg point, JPH::Vec3Arg normal)
			{
				// A fast thing is still on its way there. How it is turned when it arrives is not known,
				// so its turning doesn't count.
				JPH::AABox around = body.GetWorldSpaceBounds();
				around.ExpandBy(JPH::Vec3::sReplicate(0.05f));
				const bool isThere = around.Contains(point);
				Velocity = isThere ? body.GetPointVelocity(point) : body.GetLinearVelocity();
				if (!body.IsDynamic())
					return;
				Lightness = body.GetMotionPropertiesUnchecked()->GetInverseMassUnchecked();
				if (!isThere)
					return;
				const JPH::Vec3 lever = JPH::Vec3(point - body.GetCenterOfMassPosition()).Cross(normal);
				Lightness += lever.Dot(body.GetInverseInertia().Multiply3x3(lever));
			}
		};

	}

	void JoltTouchLog::Add(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold, const JPH::ContactSettings& settings)
	{
		JPH::Vec3 middle = JPH::Vec3::sZero();
		for (const JPH::Vec3 point : manifold.mRelativeContactPointsOn1)
			middle += point;
		if (!manifold.mRelativeContactPointsOn1.empty())
			middle /= static_cast<float>(manifold.mRelativeContactPointsOn1.size());
		const JPH::RVec3 point = manifold.mBaseOffset + middle;
		const JPH::Vec3 normal = manifold.mWorldSpaceNormal; // From a to b
		const Side sideA(a, point, normal), sideB(b, point, normal);
		const float speed = std::max((sideA.Velocity - sideB.Velocity).Dot(normal), 0.0f);
		const float gap = -manifold.mPenetrationDepth, lightness = sideA.Lightness + sideB.Lightness;

		Contact contact{};
		contact.A = a.GetID();
		contact.B = b.GetID();
		contact.Point = FromJolt(JPH::Vec3(point));
		contact.Normal = FromJolt(-normal);
		contact.Speed = speed;
		contact.IsSensor = settings.mIsSensor;
		contact.Impulse = contact.IsSensor || lightness <= 0.0f ? 0.0f : speed / lightness;
		contact.IsMeeting = gap <= (contact.IsSensor ? 0.0f : speed * m_StepSeconds + 0.001f);

		List& list = m_Lists[contact.A.GetIndex() % m_Lists.size()];
		const std::lock_guard lock(list.Mutex);
		list.Contacts.push_back(contact);
	}

	void JoltTouchLog::Add(JPH::BodyID a, JPH::BodyID b, const glm::vec3& point, const glm::vec3& normalToA, float speed, float impulse)
	{
		Contact contact{};
		contact.A = a;
		contact.B = b;
		contact.Point = point;
		contact.Normal = normalToA;
		contact.Speed = speed;
		contact.Impulse = impulse;
		contact.IsMeeting = true;
		m_Lists[0].Contacts.push_back(contact);
	}

	void JoltTouchLog::FinishStep(const std::function<entt::entity(JPH::BodyID)>& entityOf, const std::function<bool(JPH::BodyID)>& wasAwake, std::vector<Touch>& news)
	{
		++m_Step;
		m_Contacts.clear();
		for (List& list : m_Lists)
		{
			m_Contacts.insert(m_Contacts.end(), list.Contacts.begin(), list.Contacts.end());
			list.Contacts.clear();
		}
		if (m_Contacts.empty() && m_Pairs.empty())
			return;

		for (Contact& contact : m_Contacts)
		{
			contact.EntityA = entityOf(contact.A);
			contact.EntityB = entityOf(contact.B);
			if (contact.EntityA < contact.EntityB)
				continue;
			std::swap(contact.A, contact.B);
			std::swap(contact.EntityA, contact.EntityB);
			contact.Normal = -contact.Normal;
		}

		// The threads left them in any order. A pair can touch in several places. Then the hardest hit counts.
		std::sort(m_Contacts.begin(), m_Contacts.end(), [](const Contact& a, const Contact& b)
		{
			const auto rank = [](const Contact& c) { return std::make_tuple(KeyOf(c.EntityA, c.EntityB), !c.IsMeeting, -c.Speed, c.Point.x, c.Point.y, c.Point.z); };
			return rank(a) < rank(b);
		});
		for (const Contact& contact : m_Contacts)
		{
			const uint64_t key = KeyOf(contact.EntityA, contact.EntityB);
			auto known = m_Pairs.find(key);
			if (known == m_Pairs.end())
			{
				if (!contact.IsMeeting)
					continue;
				known = m_Pairs.emplace(key, Pair{}).first;
			}
			Pair& pair = known->second;
			if (pair.SeenInStep == m_Step)
				continue;
			pair.A = contact.A;
			pair.B = contact.B;
			pair.IsSensor = contact.IsSensor;
			pair.SeenInStep = m_Step;
			if (!pair.IsTold)
				news.push_back({ contact.EntityA, contact.EntityB, true, contact.IsSensor, contact.Point, contact.Normal, contact.Speed, contact.Impulse });
			pair.IsTold = true;
		}

		m_Ended.clear();
		for (const auto& [key, pair] : m_Pairs)
		{
			if (pair.SeenInStep != m_Step && (entityOf(pair.A) == entt::null || entityOf(pair.B) == entt::null || wasAwake(pair.A) || wasAwake(pair.B)))
				m_Ended.push_back(key);
		}
		std::sort(m_Ended.begin(), m_Ended.end());
		for (const uint64_t key : m_Ended)
		{
			Touch touch;
			touch.Self = FirstOf(key);
			touch.Other = SecondOf(key);
			touch.Began = false;
			touch.IsSensor = m_Pairs.at(key).IsSensor;
			news.push_back(touch);
			m_Pairs.erase(key);
		}
	}

	void JoltTouchLog::Repeat(entt::entity entity)
	{
		for (auto& [key, pair] : m_Pairs)
		{
			if (FirstOf(key) == entity || SecondOf(key) == entity)
				pair.IsTold = false;
		}
	}

}
