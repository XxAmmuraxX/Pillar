#include "JoltTouches.h"
#include "JoltShapes.h"

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <algorithm>
#include <cmath>
#include <functional>

namespace Pillar {

	namespace {

		constexpr int MostInATower = 3;   // The one below, the one above, and one that leans against it.
		constexpr int LowTower = 5;       // Up to here, the usual number of passes is enough.
		constexpr int PassesPerFloor = 3; // More didn't help more in Physics3DSpeed.

		template <typename T, typename Better>
		void Improve(std::atomic<T>& best, T value, Better better)
		{
			T now = best.load(std::memory_order_relaxed);
			while (better(value, now) && !best.compare_exchange_weak(now, value, std::memory_order_relaxed)) {}
		}

	}

	JoltBodyData JoltBodyData::Of(const JPH::Body& body)
	{
		JoltBodyData data;
		const uint64_t packed = body.GetUserData();
		std::memcpy(&data, &packed, sizeof(data));
		return data;
	}

	JPH::ValidateResult JoltTouches::OnContactValidate(const JPH::Body& a, const JPH::Body& b, JPH::RVec3Arg origin, const JPH::CollideShapeResult& touch)
	{
		const JoltBodyData dataA = JoltBodyData::Of(a), dataB = JoltBodyData::Of(b);
		if (dataA.IsJoined && dataB.IsJoined && m_Apart.count(PairOf(a.GetID(), b.GetID())))
			return JPH::ValidateResult::RejectAllContactsForThisBodyPair;
		if (dataA.IsFlat != dataB.IsFlat)
		{
			const float depth = static_cast<float>(origin.GetZ()) + (touch.mContactPointOn1.GetZ() + touch.mContactPointOn2.GetZ()) * 0.5f;
			if (std::abs(depth) > FlatHalfDepth + 0.01f)
				return JPH::ValidateResult::RejectContact;
		}
		return JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
	}

	uint64_t JoltTouches::PairOf(JPH::BodyID a, JPH::BodyID b)
	{
		const uint32_t first = a.GetIndexAndSequenceNumber(), second = b.GetIndexAndSequenceNumber();
		return static_cast<uint64_t>(std::min(first, second)) << 32 | std::max(first, second);
	}

	void JoltTouches::KeepApart(JPH::BodyID a, JPH::BodyID b, bool isApart)
	{
		const uint64_t pair = PairOf(a, b);
		if (isApart)
			m_Apart.insert(pair);
		else if (const auto known = m_Apart.find(pair); known != m_Apart.end())
			m_Apart.erase(known);
	}

	void JoltTouches::SetSurfaces(uint32_t slot, std::vector<Surface> surfaces)
	{
		if (surfaces.empty())
			m_Surfaces.erase(slot);
		else
			m_Surfaces[slot] = std::move(surfaces);
	}

	JoltTouches::Surface JoltTouches::SurfaceOf(const JPH::Body& body, const JoltBodyData& data, JPH::SubShapeID place) const
	{
		if (data.HasParts)
		{
			const auto surfaces = m_Surfaces.find(data.Slot);
			const uint32_t part = JoltShapes::PartOf(*body.GetShape(), place);
			if (surfaces != m_Surfaces.end() && part < surfaces->second.size())
				return surfaces->second[part];
		}
		return { body.GetFriction(), body.GetRestitution(), data.RollingResistance };
	}

	void JoltTouches::Note(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold, JPH::ContactSettings& settings)
	{
		JoltBodyData dataA = JoltBodyData::Of(a), dataB = JoltBodyData::Of(b);
		if (dataA.HasParts || dataB.HasParts)
		{
			const Surface onA = SurfaceOf(a, dataA, manifold.mSubShapeID1), onB = SurfaceOf(b, dataB, manifold.mSubShapeID2);
			settings.mCombinedFriction = std::sqrt(onA.Friction * onB.Friction); // As Jolt does it
			settings.mCombinedRestitution = std::max(onA.Restitution, onB.Restitution);
			dataA.RollingResistance = onA.RollingResistance;
			dataB.RollingResistance = onB.RollingResistance;
		}
		if (dataA.IsHeard || dataB.IsHeard)
			Log.Add(a, b, manifold, settings);
		if (settings.mIsSensor)
			return;
		const float resistance = std::max(dataA.RollingResistance, dataB.RollingResistance);
		Note(a, b, resistance);
		Note(b, a, resistance);
	}

	void JoltTouches::Note(const JPH::Body& body, const JPH::Body& other, float resistance)
	{
		if (!body.IsDynamic())
			return;
		Touched& touched = m_Touched[body.GetID().GetIndex()];
		Improve(touched.Resistance, resistance, std::greater<float>());
		if (touched.Count.load(std::memory_order_relaxed) <= MostInATower) // It can't count for ever.
			touched.Count.fetch_add(1, std::memory_order_relaxed);
		if (other.IsDynamic())
		{
			const Touched& neighbour = m_Touched[other.GetID().GetIndex()];
			Improve(touched.NearestGround, neighbour.ToGround, std::less<uint8_t>());
			Improve(touched.NearestHeap, neighbour.ToHeap, std::less<uint8_t>());
		}
		else
			Improve(touched.NearestGround, uint8_t(0), std::less<uint8_t>());
	}

	void JoltTouches::Prepare(JPH::Body& body, float gravity, float seconds)
	{
		if (!body.IsDynamic())
			return;
		Touched& touched = m_Touched[body.GetID().GetIndex()];
		const bool isInAHeap = touched.Count.load(std::memory_order_relaxed) > MostInATower;
		const auto next = [](const std::atomic<uint8_t>& nearest) { return static_cast<uint8_t>(std::min<int>(nearest.load(std::memory_order_relaxed) + 1, Far)); };
		touched.ToGround = next(touched.NearestGround);
		touched.ToHeap = isInAHeap ? 0 : next(touched.NearestHeap);
		const float resistance = touched.Resistance.load(std::memory_order_relaxed);
		touched.Count.store(0, std::memory_order_relaxed);
		touched.NearestGround.store(Far, std::memory_order_relaxed);
		touched.NearestHeap.store(Far, std::memory_order_relaxed);
		touched.Resistance.store(0.0f, std::memory_order_relaxed);

		// Jolt gives a whole group of touching things as many passes as the one that wants the most.
		const bool isInATower = touched.ToHeap == Far && touched.ToGround > LowTower && touched.ToGround < Far;
		body.GetMotionPropertiesUnchecked()->SetNumVelocityStepsOverride(isInATower ? touched.ToGround * PassesPerFloor : 0); // 0 is the usual number.
		if (resistance > 0.0f)
			SlowDown(body, resistance, gravity, seconds);
	}

	// The ground gives way a little below a ball, so it always climbs out of a tiny dent. That brakes it
	// with the same force at any speed, which is why it stops in the end instead of only getting slower.
	void JoltTouches::SlowDown(JPH::Body& body, float resistance, float gravity, float seconds)
	{
		const JPH::MotionProperties& motion = *body.GetMotionPropertiesUnchecked();
		const JPH::Vec3 turning = body.GetAngularVelocity();
		const float speed = turning.Length(), inverseMass = motion.GetInverseMassUnchecked();
		if (speed == 0.0f || inverseMass == 0.0f)
			return;

		// Its weight, on a lever that is as long as the dent is deep in front of it
		const JPH::Vec3 axis = turning / speed;
		const float brake = resistance * body.GetShape()->GetInnerRadius() * gravity * std::abs(motion.GetGravityFactor()) / inverseMass;
		const float slower = brake * axis.Dot(motion.MultiplyWorldSpaceInverseInertiaByVector(body.GetRotation(), axis)) * seconds;
		body.SetAngularVelocity(slower < speed ? turning - axis * slower : JPH::Vec3::sZero());
	}

}
