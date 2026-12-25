#pragma once

#include "Platform/Jolt/JoltHull.h"
#include "Pillar/Renderer/Mesh.h"
#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

// The part of a mesh that the physics needs. Only used inside the engine.
namespace Pillar {

	struct SolidMesh
	{
		std::vector<glm::vec3> Corners;
		std::vector<uint32_t> Triangles;
	};

	// Drawing needs a vertex several times where the surface has an edge. Here each place is there once, so
	// that the physics knows which triangles are neighbours and doesn't let things stumble in between.
	// It takes a simpler version of the mesh if nobody could feel the difference.
	inline SolidMesh MakeSolidMesh(const MeshData& mesh)
	{
		const float unnoticed = std::min(mesh.Sphere.Radius * 0.001f, 0.003f);
		size_t level = 0;
		while (level + 1 < mesh.Levels.size() && mesh.Levels[level + 1].Error <= unnoticed)
			++level;

		SolidMesh solid;
		std::unordered_map<uint64_t, uint32_t> places;
		std::vector<uint32_t> numbers(mesh.PositionStream.size(), UINT32_MAX);
		for (const SubMesh& part : mesh.Levels[level].SubMeshes)
		{
			for (uint32_t i = part.FirstIndex; i + 2 < part.FirstIndex + part.IndexCount; i += 3)
			{
				uint32_t corners[3];
				for (int k = 0; k < 3; ++k)
				{
					const uint32_t vertex = mesh.Indices[i + k];
					if (numbers[vertex] == UINT32_MAX)
					{
						const glm::i16vec4& packed = mesh.PositionStream[vertex];
						const uint64_t place = uint64_t(uint16_t(packed.x)) << 32 | uint64_t(uint16_t(packed.y)) << 16 | uint16_t(packed.z);
						const auto [known, isNew] = places.try_emplace(place, static_cast<uint32_t>(solid.Corners.size()));
						if (isNew)
							solid.Corners.push_back(mesh.Unpack(vertex).Position);
						numbers[vertex] = known->second;
					}
					corners[k] = numbers[vertex];
				}
				if (corners[0] != corners[1] && corners[1] != corners[2] && corners[2] != corners[0])
					solid.Triangles.insert(solid.Triangles.end(), corners, corners + 3);
			}
		}
		return solid;
	}

	// As the physics uses it: at most 64 corners, because each of them costs time whenever it touches something.
	inline ShrinkWrap MakeSolidWrap(const SolidMesh& solid)
	{
		glm::vec3 min(INFINITY), max(-INFINITY);
		for (const glm::vec3& corner : solid.Corners)
		{
			min = glm::min(min, corner);
			max = glm::max(max, corner);
		}
		return solid.Corners.empty() ? ShrinkWrap() : MakeShrinkWrap(solid.Corners, glm::length(max - min) * 0.0015f, 64);
	}

} // namespace Pillar
