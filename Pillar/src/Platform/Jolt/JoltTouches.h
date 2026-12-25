#pragma once

#include <Jolt/Jolt.h>

#include "JoltTouchLog.h"
#include <Jolt/Physics/Collision/ContactListener.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Pillar {

	// What Pillar keeps on each body, in the 64 bits that Jolt sets aside for it.
	struct JoltBodyData
	{
		uint32_t Slot : 28; // Its entry in PhysicsSystem
		uint32_t HasParts : 1; // Its shape is made of several colliders. See JoltTouches::SetSurfaces.
		uint32_t IsFlat : 1;
		uint32_t IsHeard : 1; // It has a TouchComponent.
		uint32_t IsJoined : 1; // It hangs at a joint.
		float RollingResistance = 0.0f;

		JoltBodyData() : Slot(0), HasParts(0), IsFlat(0), IsHeard(0), IsJoined(0) {}
		JoltBodyData(uint32_t slot, bool hasParts, bool isFlat, bool isHeard, bool isJoined, float rollingResistance)
			: Slot(slot), HasParts(hasParts), IsFlat(isFlat), IsHeard(isHeard), IsJoined(isJoined), RollingResistance(rollingResistance) {}

		static JoltBodyData Of(const JPH::Body& body);
		uint64_t Pack() const
		{
			uint64_t packed;
			static_assert(sizeof(packed) == sizeof(*this));
			std::memcpy(&packed, this, sizeof(packed));
			return packed;
		}
	};

	// Hears from Jolt about everything that touches. Passes it on for touch messages, and adds two things
	// that Jolt leaves out:
	//
	// Rolling and spinning things come to rest. In Jolt a ball rolls on for ever, and because everything
	// it touches has to wait for it, a single one can keep a whole pile from falling asleep.
	//
	// Towers stand. Jolt goes through all touching pairs 10 times per step to push them apart. That is
	// too little for a tall tower of single things: it sways, and falls over in the end. So a tower gets
	// more, the higher it is. Everything else keeps the 10: heaps and walls hold each other, and more
	// would only make them slower. With small steps (see patches/jolt), a tower gets more of those instead.
	//
	// Each part of a body can have a surface of its own, such as rubber feet below a slippery table.
	//
	// It also keeps flat things flat. A large flat circle is a ball inside, and would touch 3D things that
	// are far away from the plane that flat things live in.
	class JoltTouches final : public JPH::ContactListener
	{
	public:
		JoltTouches(uint32_t maxBodies, float stepSeconds) : Log(stepSeconds), m_Touched(std::make_unique<Touched[]>(maxBodies)) {}

		JoltTouchLog Log;

		// The two bodies of a joint go through each other. Only to be changed between steps.
		void KeepApart(JPH::BodyID a, JPH::BodyID b, bool isApart);

		// How the parts of a body feel. Only to be changed between steps. None: it has no parts.
		struct Surface { float Friction, Restitution, RollingResistance; };
		void SetSurfaces(uint32_t slot, std::vector<Surface> surfaces);

		// Before each step, for every body that is awake. Different bodies can be done at the same time.
		void Prepare(JPH::Body& body, float gravity, float seconds);

		JPH::ValidateResult OnContactValidate(const JPH::Body& a, const JPH::Body& b, JPH::RVec3Arg origin, const JPH::CollideShapeResult& touch) override;
		void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold, JPH::ContactSettings& settings) override { Note(a, b, manifold, settings); }
		void OnContactPersisted(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold, JPH::ContactSettings& settings) override { Note(a, b, manifold, settings); }

	private:
		static constexpr uint8_t Far = 25;

		// What a body touched in the last step. Jolt reports touches from several threads at once.
		struct Touched
		{
			std::atomic<float> Resistance{ 0.0f }; // The strongest one
			std::atomic<uint8_t> Count{ 0 };
			std::atomic<uint8_t> NearestGround{ Far }, NearestHeap{ Far }; // The smallest among them

			// How many things away the ground is, and the nearest thing that is in the middle of a heap.
			// Each body only asks its neighbours, so news travels one body per step.
			uint8_t ToGround = Far, ToHeap = Far;
		};

		void Note(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold, JPH::ContactSettings& settings);
		Surface SurfaceOf(const JPH::Body& body, const JoltBodyData& data, JPH::SubShapeID place) const;
		void Note(const JPH::Body& body, const JPH::Body& other, float resistance);
		static uint64_t PairOf(JPH::BodyID a, JPH::BodyID b);
		static void SlowDown(JPH::Body& body, float resistance, float gravity, float seconds);

		std::unique_ptr<Touched[]> m_Touched;
		std::unordered_multiset<uint64_t> m_Apart; // Two bodies can share more than one joint.
		std::unordered_map<uint32_t, std::vector<Surface>> m_Surfaces;
	};

}
