#include "Pillar/Assets/MeshOptimizer.h"
#include <meshoptimizer.h>
#include <algorithm>
#include <utility>

namespace Pillar {

    // One level of detail while it is being made: the triangles of each submesh.
    struct WorkLevel
    {
        std::vector<std::vector<uint32_t>> Parts;
        float Error = 0.0f;

        size_t CountIndices() const
        {
            size_t count = 0;
            for (const auto& part : Parts)
                count += part.size();
            return count;
        }
    };

    // A level with fewer triangles than this saves no time worth having.
    static constexpr size_t MinLevelTriangles = 64;
    // A level must have at most this share of the triangles of the one before it.
    static constexpr float MaxLevelShare = 0.8f;
    // Largest error, as a share of the mesh's longest side.
    static constexpr float MaxLevelError = 0.1f;

    // How much bent shading counts against moved surfaces when choosing what to leave out.
    static constexpr float NormalWeights[] = { 0.5f, 0.5f, 0.5f };

    // Flags for meshoptimizer that say which vertices need care.
    static std::vector<unsigned char> FindFixedVertices(const std::vector<MeshVertex>& vertices,
                                                        const std::vector<uint32_t>& firstAtPosition,
                                                        const std::vector<std::vector<uint32_t>>& parts)
    {
        constexpr uint32_t Nobody = UINT32_MAX, Several = UINT32_MAX - 1;
        std::vector<uint32_t> users(vertices.size(), Nobody); // The submesh that uses each position
        for (uint32_t part = 0; part < parts.size(); ++part)
        {
            for (const uint32_t index : parts[part])
            {
                uint32_t& user = users[firstAtPosition[index]];
                user = user == Nobody || user == part ? part : Several;
            }
        }

        std::vector<unsigned char> flags(vertices.size());
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            const uint32_t first = firstAtPosition[i];
            if (users[first] == Several) // Moving it would open a gap between two submeshes.
                flags[i] |= meshopt_SimplifyVertex_Lock;
            if (vertices[i].TexCoord != vertices[first].TexCoord) // Edge of a piece of the texture.
                flags[i] |= meshopt_SimplifyVertex_Protect;
        }
        return flags;
    }

    static WorkLevel Simplify(const WorkLevel& level, const std::vector<MeshVertex>& vertices,
                              const std::vector<unsigned char>& flags, float maxError)
    {
        // Permissive lets it simplify across hard edges, or it could do nothing with flat-shaded models.
        // Prune lets it drop small separate pieces, such as screws.
        constexpr unsigned int options = meshopt_SimplifyErrorAbsolute | meshopt_SimplifyErrorClamped |
                                         meshopt_SimplifySparse | meshopt_SimplifyPrune | meshopt_SimplifyPermissive;
        WorkLevel simpler;
        for (const auto& part : level.Parts)
        {
            std::vector<uint32_t> indices(part.size());
            float error = 0.0f;
            if (!part.empty())
                indices.resize(meshopt_simplifyWithAttributes(
                    indices.data(), part.data(), part.size(), &vertices[0].Position.x, vertices.size(), sizeof(MeshVertex),
                    &vertices[0].Normal.x, sizeof(MeshVertex), NormalWeights, std::size(NormalWeights), flags.data(),
                    part.size() / 6 * 3, maxError - level.Error, options, &error));
            simpler.Parts.push_back(std::move(indices));
            simpler.Error = std::max(simpler.Error, error);
        }
        // Each level is made from the one before it, so the errors add up.
        simpler.Error += level.Error;
        return simpler;
    }

    MeshData OptimizeMesh(const std::vector<MeshVertex>& vertices, const std::vector<uint32_t>& indices,
                          const std::vector<SubMesh>& subMeshes)
    {
        // meshoptimizer trusts its input, so let Pack check it first.
        const MeshData plain = MeshData::Pack(vertices, indices, subMeshes);
        if (!plain.IsValid())
            return {};

        std::vector<uint32_t> remap(vertices.size());
        const size_t uniqueCount = meshopt_generateVertexRemapCustom(
            remap.data(), indices.data(), indices.size(), &vertices[0].Position.x, vertices.size(), sizeof(MeshVertex),
            [&](unsigned int a, unsigned int b) {
                return vertices[a].Normal == vertices[b].Normal && vertices[a].TexCoord == vertices[b].TexCoord;
            });
        std::vector<MeshVertex> unique(uniqueCount);
        meshopt_remapVertexBuffer(unique.data(), vertices.data(), vertices.size(), sizeof(MeshVertex), remap.data());

        std::vector<uint32_t> firstAtPosition(uniqueCount);
        meshopt_generatePositionRemap(firstAtPosition.data(), &unique[0].Position.x, uniqueCount, sizeof(MeshVertex));

        std::vector<WorkLevel> levels(1);
        for (const SubMesh& range : plain.Levels[0].SubMeshes)
        {
            auto& part = levels[0].Parts.emplace_back();
            part.reserve(range.IndexCount);
            for (uint32_t i = range.FirstIndex; i < range.FirstIndex + range.IndexCount; i += 3)
            {
                const uint32_t corners[] = { remap[indices[i]], remap[indices[i + 1]], remap[indices[i + 2]] };
                const uint32_t a = firstAtPosition[corners[0]], b = firstAtPosition[corners[1]], c = firstAtPosition[corners[2]];
                if (a != b && b != c && c != a)
                    part.insert(part.end(), std::begin(corners), std::end(corners));
            }
        }

        const auto flags = FindFixedVertices(unique, firstAtPosition, levels[0].Parts);
        const glm::vec3 size = plain.Box.Max - plain.Box.Min;
        const float maxError = MaxLevelError * std::max({ size.x, size.y, size.z });
        while (levels.back().CountIndices() >= 2 * MinLevelTriangles * 3 && levels.back().Error < maxError)
        {
            WorkLevel simpler = Simplify(levels.back(), unique, flags, maxError);
            const size_t count = simpler.CountIndices();
            if (count == 0 || static_cast<float>(count) > MaxLevelShare * static_cast<float>(levels.back().CountIndices()))
                break;
            levels.push_back(std::move(simpler));
        }

        // The simplest level comes first, so that its few vertices end up side by side in memory.
        std::vector<uint32_t> ordered;
        std::vector<MeshLevel> ranges(levels.size());
        for (size_t level = levels.size(); level-- > 0;)
        {
            ranges[level].Error = levels[level].Error;
            for (auto& part : levels[level].Parts)
            {
                meshopt_optimizeVertexCache(part.data(), part.data(), part.size(), uniqueCount);
                // Accepts 5% more vertex work for drawing fewer hidden pixels.
                meshopt_optimizeOverdraw(part.data(), part.data(), part.size(), &unique[0].Position.x, uniqueCount,
                                         sizeof(MeshVertex), 1.05f);
                ranges[level].SubMeshes.push_back({ static_cast<uint32_t>(ordered.size()), static_cast<uint32_t>(part.size()) });
                ordered.insert(ordered.end(), part.begin(), part.end());
            }
        }
        unique.resize(meshopt_optimizeVertexFetch(unique.data(), ordered.data(), ordered.size(), unique.data(),
                                                  uniqueCount, sizeof(MeshVertex)));

        MeshData mesh = MeshData::Pack(unique, std::move(ordered), ranges[0].SubMeshes);
        if (mesh.IsValid())
            mesh.Levels = std::move(ranges);
        return mesh;
    }

}
