#pragma once

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/CollisionGroup.h>
#include <Jolt/Physics/Collision/GroupFilter.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <cstdint>

// Who can touch whom. Jolt gives every body one number for this, its layer. Pillar packs four things
// into it: 15 categories (15 bits), whether the body can move at all (1 bit), the mask for those
// categories (15 bits), and whether that is not enough to decide (1 bit).
//
// It is not enough for the 16th category and for groups. Then Jolt asks again with the CollisionGroup
// of the two bodies, which holds all of it. That is slower, so only few bodies should need it.
//
// A 64-bit layer would have room for everything, but then a body no longer fits into two cache lines.
namespace Pillar::JoltLayers {

	static_assert(sizeof(JPH::ObjectLayer) == 4, "Set OBJECT_LAYER_BITS to 32 in cmake/Jolt.cmake");

	struct Rules
	{
		uint16_t Category = 0x0001;
		uint16_t Mask = 0xFFFF;
		int16_t Group = 0; // Two bodies of the same group: always if positive, never if negative.
	};

	inline JPH::ObjectLayer Pack(const Rules& rules, bool moves)
	{
		const bool asks = rules.Group != 0 || (rules.Category & 0x8000) != 0;
		return JPH::ObjectLayer(rules.Category & 0x7FFF) | JPH::ObjectLayer(moves) << 15 | JPH::ObjectLayer(rules.Mask & 0x7FFF) << 16 | JPH::ObjectLayer(asks) << 31;
	}
	inline JPH::ObjectLayer Category(JPH::ObjectLayer layer) { return layer & 0x7FFF; }
	inline JPH::ObjectLayer Mask(JPH::ObjectLayer layer) { return (layer >> 16) & 0x7FFF; }
	inline bool Moves(JPH::ObjectLayer layer) { return (layer & 0x8000) != 0; }
	inline bool Asks(JPH::ObjectLayer layer) { return (layer & 0x80000000u) != 0; }

	struct PairFilter final : JPH::ObjectLayerPairFilter
	{
		bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override
		{
			return (Moves(a) || Moves(b)) && (Asks(a) || Asks(b) || ((Category(a) & Mask(b)) != 0 && (Category(b) & Mask(a)) != 0));
		}
	};

	// Every body has a group with its full rules. Only those that ask bring the filter along.
	struct FullFilter final : JPH::GroupFilter
	{
		FullFilter() { SetEmbedded(); }

		static uint16_t Category(const JPH::CollisionGroup& group) { return static_cast<uint16_t>(group.GetGroupID()); }

		bool CanCollide(const JPH::CollisionGroup& a, const JPH::CollisionGroup& b) const override
		{
			if (a.GetSubGroupID() == b.GetSubGroupID() && a.GetSubGroupID() != 0)
				return static_cast<int32_t>(a.GetSubGroupID()) > 0;
			return (Category(a) & (b.GetGroupID() >> 16)) != 0 && (Category(b) & (a.GetGroupID() >> 16)) != 0;
		}

		JPH::CollisionGroup GroupFor(const Rules& rules) const
		{
			const bool asks = Asks(Pack(rules, false));
			return { asks ? this : nullptr, JPH::CollisionGroup::GroupID(rules.Category) | JPH::CollisionGroup::GroupID(rules.Mask) << 16, static_cast<JPH::CollisionGroup::SubGroupID>(static_cast<int32_t>(rules.Group)) };
		}
	};

	// Jolt searches scenery and moving things separately: 0 is scenery, 1 is what moves.
	struct Groups final : JPH::BroadPhaseLayerInterface
	{
		JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
		JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override { return JPH::BroadPhaseLayer(Moves(layer) ? 1 : 0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
		const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override { return layer.GetValue() ? "Moving" : "Scenery"; }
#endif
	};

	struct GroupFilter final : JPH::ObjectVsBroadPhaseLayerFilter
	{
		bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer group) const override { return Moves(layer) || group.GetValue() == 1; }
	};

} // namespace Pillar::JoltLayers
