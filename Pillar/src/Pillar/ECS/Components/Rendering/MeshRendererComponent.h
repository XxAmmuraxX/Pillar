#pragma once

#include "Pillar/Assets/AssetID.h"

#include <vector>

namespace Pillar {

	// Draws a mesh where the object's TransformComponent puts it.
	struct MeshRendererComponent
	{
		AssetID MeshID;
		// One for each part of the mesh. A mesh with more parts uses the last one for the rest,
		// and the default material if there is none.
		std::vector<AssetID> MaterialIDs;
		bool Visible = true;
		bool CastsShadows = true;

		MeshRendererComponent() = default;
		MeshRendererComponent(const MeshRendererComponent&) = default;
		explicit MeshRendererComponent(AssetID mesh, AssetID material = {})
			: MeshID(mesh)
		{
			if (material)
				MaterialIDs.push_back(material);
		}

		AssetID GetMaterial(size_t part) const
		{
			const AssetID id = MaterialIDs.empty() ? AssetID() : MaterialIDs[part < MaterialIDs.size() ? part : MaterialIDs.size() - 1];
			return id ? id : BuiltinAssets::DefaultMaterial;
		}
	};

} // namespace Pillar
