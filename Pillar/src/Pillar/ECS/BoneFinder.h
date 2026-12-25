#pragma once

#include "Pillar/ECS/Components/Rendering/MeshBonesComponent.h"
#include "Pillar/Renderer/Renderer3D.h"

#include <entt/entt.hpp>
#include <vector>

namespace Pillar {

	class Mesh;
	class Scene;

	// Finds the objects that bend a mesh, and notices when they change. Not part of the public API.
	class BoneFinder
	{
	public:
		explicit BoneFinder(Scene& scene);

		// Whether the mesh of any object bends, as far as is known yet.
		bool HasBones() const { return !m_Links.empty(); }

		enum class Result
		{
			Found,
			Missing, // Not all of them are there. The mesh stays as it was modelled.
			Unknown  // Find has to look for them first.
		};
		// Fills in where each bone is in the world. Several threads can ask at once for different objects.
		Result Get(entt::entity entity, const Mesh& mesh, std::vector<Renderer3D::Transform>& bones);
		// Looks for the bones again. Only for the main thread.
		void Find(entt::entity entity, const Mesh& mesh);

	private:
		bool IsUpToDate(MeshBonesComponent& link, const Mesh& mesh) const;

		Scene& m_Scene;
		entt::registry::storage_for_type<MeshBonesComponent>& m_Links;
	};

} // namespace Pillar
