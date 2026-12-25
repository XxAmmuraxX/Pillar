#include "MeshPieces.h"

#include <array>
#include <map>

using namespace Pillar;

Pieces FindPieces(const MeshData& mesh)
{
	// Vertices in the same place belong together, and so does what a triangle connects.
	std::map<std::array<int, 3>, uint32_t> places;
	Pieces pieces;
	std::vector<uint32_t>& group = pieces.Of;
	group.resize(mesh.PositionStream.size());
	std::vector<glm::vec3> positions(group.size());
	for (uint32_t i = 0; i < group.size(); ++i)
	{
		positions[i] = mesh.Unpack(i).Position;
		const glm::ivec3 rounded(glm::round(positions[i] * 1000.0f));
		group[i] = places.try_emplace({ rounded.x, rounded.y, rounded.z }, i).first->second;
	}
	const auto find = [&](uint32_t i) {
		while (group[i] != i)
			i = group[i] = group[group[i]];
		return i;
	};
	for (const SubMesh& part : mesh.Levels[0].SubMeshes)
		for (uint32_t i = part.FirstIndex; i + 2 < part.FirstIndex + part.IndexCount; i += 3)
			for (const uint32_t other : { mesh.Indices[i + 1], mesh.Indices[i + 2] })
				group[find(other)] = find(mesh.Indices[i]);
	for (uint32_t i = 0; i < group.size(); ++i)
		group[i] = find(i);
	for (uint32_t i = 0; i < group.size(); ++i)
	{
		auto [box, isNew] = pieces.Boxes.try_emplace(group[i], positions[i], positions[i]);
		box->second = { glm::min(box->second.first, positions[i]), glm::max(box->second.second, positions[i]) };
	}
	return pieces;
}

MeshData WithoutPieces(const MeshData& mesh, const std::function<bool(const glm::vec3& low, const glm::vec3& high)>& isGone)
{
	Pieces pieces = FindPieces(mesh);
	const std::vector<SubMesh>& parts = mesh.Levels[0].SubMeshes;
	std::vector<MeshVertex> vertices;
	std::vector<uint32_t> indices;
	std::vector<SubMesh> subMeshes;
	std::unordered_map<uint32_t, uint32_t> kept;
	for (const SubMesh& part : parts)
	{
		SubMesh left{ static_cast<uint32_t>(indices.size()), 0 };
		for (uint32_t i = part.FirstIndex; i + 2 < part.FirstIndex + part.IndexCount; i += 3)
		{
			const auto& box = pieces.Boxes[pieces.Of[mesh.Indices[i]]];
			if (isGone(box.first, box.second))
				continue;
			for (int corner = 0; corner < 3; ++corner)
			{
				const uint32_t old = mesh.Indices[i + corner];
				const auto [index, isNew] = kept.try_emplace(old, static_cast<uint32_t>(vertices.size()));
				if (isNew)
					vertices.push_back(mesh.Unpack(old));
				indices.push_back(index->second);
			}
		}
		left.IndexCount = static_cast<uint32_t>(indices.size()) - left.FirstIndex;
		subMeshes.push_back(left);
	}
	return MeshData::Pack(vertices, std::move(indices), std::move(subMeshes));
}
