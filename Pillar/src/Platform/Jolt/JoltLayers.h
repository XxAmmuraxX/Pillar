#pragma once

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <cstdint>

// Who can touch whom. Jolt gives every body one number for this. Pillar packs three things into it:
// the category (15 bits), whether the body can move at all (1 bit), and the mask (15 bits).
//
// 64 bits would leave room for more, but then a body no longer fits into two cache lines.
namespace Pillar::JoltLayers {

	static_assert(sizeof(JPH::ObjectLayer) == 4, "Set OBJECT_LAYER_BITS to 32 in cmake/Jolt.cmake");

	inline JPH::ObjectLayer Pack(uint16_t category, uint16_t mask, bool moves)
	{
		return JPH::ObjectLayer(category & 0x7FFF) | JPH::ObjectLayer(moves) << 15 | JPH::ObjectLayer(mask & 0x7FFF) << 16;
	}
	inline JPH::ObjectLayer Category(JPH::ObjectLayer layer) { return layer & 0x7FFF; }
	inline JPH::ObjectLayer Mask(JPH::ObjectLayer layer) { return layer >> 16; }
	inline bool Moves(JPH::ObjectLayer layer) { return (layer & 0x8000) != 0; }

	struct PairFilter final : JPH::ObjectLayerPairFilter
	{
		bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override
		{
			return (Category(a) & Mask(b)) != 0 && (Category(b) & Mask(a)) != 0 && (Moves(a) || Moves(b));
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
