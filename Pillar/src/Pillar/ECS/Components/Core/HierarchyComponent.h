#pragma once

#include <cstdint>
#include <entt/entt.hpp>

namespace Pillar {

	// Which object this one hangs from. Its TransformComponent is relative to that parent.
	// An object without a parent doesn't need this component.
	//
	// Change parents with Entity::SetParent. Writing ParentUUID by hand only works straight
	// after adding the component.
	struct HierarchyComponent
	{
		uint64_t ParentUUID = 0; // The only part that is saved.

		// Scene works these out from ParentUUID, so following a parent needs no search.
		entt::entity Parent = entt::null;
		uint32_t Level = 0; // How many parents are above.

		HierarchyComponent() = default;
		HierarchyComponent(const HierarchyComponent&) = default;
		HierarchyComponent& operator=(const HierarchyComponent&) = default;
		HierarchyComponent(uint64_t parent)
			: ParentUUID(parent) {}
	};

} // namespace Pillar
