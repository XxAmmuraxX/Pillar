#include "Pillar/Assets/MeshOptimizer.h"
#include <meshoptimizer.h>
#include <algorithm>
#include <cfloat>
#include <numeric>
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
    // With bones, there are three more numbers: where the bones of a vertex are, mixed by weight.
    // That changes all along an elbow, so its triangles stay, even if the arm is straight in the model.
    static constexpr float BoneNormalWeights[] = { 0.5f, 0.5f, 0.5f, 1.0f, 1.0f, 1.0f };
    struct BoneAttributes { glm::vec3 Normal, Place; };

    static std::vector<BoneAttributes> GetBoneAttributes(const std::vector<MeshVertex>& vertices, const MeshSkin& skin, float size)
    {
        std::vector<glm::vec3> places;
        for (const glm::mat4& fromMesh : skin.FromMesh)
            places.push_back(glm::vec3(glm::inverse(fromMesh)[3]) / size);
        std::vector<BoneAttributes> attributes;
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            glm::vec3 place(0.0f);
            for (int k = 0; k < 4; ++k)
                place += places[skin.Vertices[i].Bones[k]] * (skin.Vertices[i].Weights[k] / 255.0f);
            attributes.push_back({ vertices[i].Normal, glm::all(glm::lessThan(glm::abs(place), glm::vec3(1e6f))) ? place : glm::vec3(0.0f) });
        }
        return attributes;
    }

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

    static WorkLevel Simplify(const WorkLevel& level, const std::vector<MeshVertex>& vertices, const std::vector<BoneAttributes>& bones,
                              const std::vector<unsigned char>& flags, float maxError)
    {
        const float* attributes = bones.empty() ? &vertices[0].Normal.x : &bones[0].Normal.x;
        const size_t stride = bones.empty() ? sizeof(MeshVertex) : sizeof(BoneAttributes);
        const float* weights = bones.empty() ? NormalWeights : BoneNormalWeights;
        const size_t count = bones.empty() ? std::size(NormalWeights) : std::size(BoneNormalWeights);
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
                    attributes, stride, weights, count, flags.data(),
                    part.size() / 6 * 3, maxError - level.Error, options, &error));
            simpler.Parts.push_back(std::move(indices));
            simpler.Error = std::max(simpler.Error, error);
        }
        // Each level is made from the one before it, so the errors add up.
        simpler.Error += level.Error;
        return simpler;
    }

    // The separate pieces of a mesh, such as the blades of a tuft of grass. meshoptimizer weighs its
    // errors by area, so to it, a blade that vanishes is next to nothing, although everybody sees it.
    class Pieces
    {
    public:
        Pieces(const WorkLevel& full, const std::vector<MeshVertex>& vertices, const std::vector<uint32_t>& firstAtPosition)
            : m_Vertices(vertices), m_First(firstAtPosition), m_Piece(vertices.size())
        {
            std::iota(m_Piece.begin(), m_Piece.end(), 0u);
            for (const auto& part : full.Parts)
                for (size_t i = 0; i < part.size(); i += 3)
                    for (const uint32_t other : { part[i + 1], part[i + 2] })
                    {
                        const uint32_t a = Find(m_First[part[i]]), b = Find(m_First[other]);
                        m_Piece[std::max(a, b)] = std::min(a, b);
                    }
            for (uint32_t i = 0; i < m_Piece.size(); ++i)
                m_Piece[i] = Find(m_First[i]);
            m_Boxes = Measure(full);

            // How wide each piece looks: across its longest line, but no more than its area allows if that is bent.
            std::vector<glm::vec3> starts(m_Piece.size()), ends(m_Piece.size());
            std::vector<float> across(m_Piece.size(), 0.0f);
            const auto forEach = [&](const auto& use) {
                for (const auto& part : full.Parts)
                    for (const uint32_t index : part)
                        use(m_Piece[index], m_Vertices[index].Position);
            };
            const auto findFarthest = [&](const std::vector<glm::vec3>& from, std::vector<glm::vec3>& to) {
                to = from;
                forEach([&](uint32_t piece, const glm::vec3& place) {
                    if (glm::distance(place, from[piece]) > glm::distance(to[piece], from[piece]))
                        to[piece] = place;
                });
            };
            forEach([&](uint32_t piece, const glm::vec3& place) { ends[piece] = place; });
            findFarthest(ends, starts);
            findFarthest(starts, ends);
            forEach([&](uint32_t piece, const glm::vec3& place) {
                const glm::vec3 line = ends[piece] - starts[piece];
                const float length = glm::length(line);
                if (length > 0.0f)
                    across[piece] = std::max(across[piece], 2.0f * glm::length(glm::cross(line / length, place - starts[piece])));
            });
            const std::vector<float> area = MeasureArea(full);
            m_Area = std::accumulate(area.begin(), area.end(), 0.0f);
            m_Widths.resize(m_Piece.size());
            for (size_t i = 0; i < m_Widths.size(); ++i)
            {
                const float length = glm::distance(starts[i], ends[i]);
                m_Widths[i] = length > 0.0f ? std::min(across[i], area[i] / length) : 0.0f;
            }
        }

        // How far the ends of a piece have moved, or how wide it is if that is less, for the piece where
        // that is most. If only half of all surface is left, it has to look half as large before nobody
        // misses the rest, or a meadow would go bald all at once.
        float GetError(const WorkLevel& level) const
        {
            const std::vector<BoundingBox> boxes = Measure(level);
            float error = 0.0f;
            for (size_t i = 0; i < boxes.size(); ++i)
            {
                const BoundingBox &full = m_Boxes[i], &now = boxes[i];
                if (full.Min.x > full.Max.x) // No piece has this number.
                    continue;
                float moved = m_Widths[i];
                if (now.Min.x <= now.Max.x)
                {
                    const glm::vec3 low = glm::abs(now.Min - full.Min), high = glm::abs(full.Max - now.Max);
                    moved = std::min(moved, std::max({ low.x, low.y, low.z, high.x, high.y, high.z }));
                }
                error = std::max(error, moved);
            }
            const std::vector<float> area = MeasureArea(level);
            const float left = m_Area > 0.0f ? std::accumulate(area.begin(), area.end(), 0.0f) / m_Area : 1.0f;
            return error / std::clamp(left, 0.01f, 1.0f);
        }

    private:
        uint32_t Find(uint32_t i)
        {
            while (m_Piece[i] != i)
                i = m_Piece[i] = m_Piece[m_Piece[i]];
            return i;
        }

        std::vector<BoundingBox> Measure(const WorkLevel& level) const
        {
            std::vector<BoundingBox> boxes(m_Piece.size(), { glm::vec3(FLT_MAX), glm::vec3(-FLT_MAX) });
            for (const auto& part : level.Parts)
                for (const uint32_t index : part)
                {
                    BoundingBox& box = boxes[m_Piece[index]];
                    box.Min = glm::min(box.Min, m_Vertices[index].Position);
                    box.Max = glm::max(box.Max, m_Vertices[index].Position);
                }
            return boxes;
        }

        std::vector<float> MeasureArea(const WorkLevel& level) const
        {
            std::vector<float> area(m_Piece.size(), 0.0f);
            for (const auto& part : level.Parts)
                for (size_t i = 0; i < part.size(); i += 3)
                {
                    const glm::vec3 corner = m_Vertices[part[i]].Position;
                    area[m_Piece[part[i]]] += 0.5f * glm::length(glm::cross(m_Vertices[part[i + 1]].Position - corner, m_Vertices[part[i + 2]].Position - corner));
                }
            return area;
        }

        const std::vector<MeshVertex>& m_Vertices;
        const std::vector<uint32_t>& m_First; // The first vertex at the same position
        std::vector<uint32_t> m_Piece;        // By vertex. Each piece has the number of one of its vertices.
        std::vector<BoundingBox> m_Boxes;
        std::vector<float> m_Widths;
        float m_Area = 0.0f; // Of all of them
    };

    MeshData OptimizeMesh(const std::vector<MeshVertex>& vertices, const std::vector<uint32_t>& indices,
                          const std::vector<SubMesh>& subMeshes, const MeshSkin& skin)
    {
        // meshoptimizer trusts its input, so let Pack check it first.
        MeshData plain = MeshData::Pack(vertices, indices, subMeshes);
        const bool bends = !skin.IsEmpty();
        if (!plain.IsValid() || (bends && !plain.SetSkin(skin)))
            return {};

        std::vector<uint32_t> remap(vertices.size());
        const size_t uniqueCount = meshopt_generateVertexRemapCustom(
            remap.data(), indices.data(), indices.size(), &vertices[0].Position.x, vertices.size(), sizeof(MeshVertex),
            [&](unsigned int a, unsigned int b) {
                return vertices[a].Normal == vertices[b].Normal && vertices[a].TexCoord == vertices[b].TexCoord &&
                       (!bends || skin.Vertices[a] == skin.Vertices[b]);
            });
        std::vector<MeshVertex> unique(uniqueCount);
        meshopt_remapVertexBuffer(unique.data(), vertices.data(), vertices.size(), sizeof(MeshVertex), remap.data());

        MeshSkin uniqueSkin;
        if (bends)
        {
            uniqueSkin.Bones = skin.Bones;
            uniqueSkin.FromMesh = skin.FromMesh;
            uniqueSkin.Vertices.resize(uniqueCount);
            meshopt_remapVertexBuffer(uniqueSkin.Vertices.data(), skin.Vertices.data(), vertices.size(), sizeof(BoneWeights), remap.data());
        }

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
        const float longest = std::max({ size.x, size.y, size.z }), maxError = MaxLevelError * longest;
        const auto boneAttributes = bends ? GetBoneAttributes(unique, uniqueSkin, std::max(longest, 1e-6f)) : std::vector<BoneAttributes>();
        const Pieces pieces(levels[0], unique, firstAtPosition);
        std::vector<float> errors = { 0.0f };
        while (levels.back().CountIndices() >= 2 * MinLevelTriangles * 3 && levels.back().Error < maxError)
        {
            WorkLevel simpler = Simplify(levels.back(), unique, boneAttributes, flags, maxError);
            const size_t count = simpler.CountIndices();
            if (count == 0 || static_cast<float>(count) > MaxLevelShare * static_cast<float>(levels.back().CountIndices()))
                break;
            errors.push_back(std::max({ errors.back(), simpler.Error, pieces.GetError(simpler) }));
            levels.push_back(std::move(simpler));
        }

        // The simplest level comes first, so that its few vertices end up side by side in memory.
        std::vector<uint32_t> ordered;
        std::vector<MeshLevel> ranges(levels.size());
        for (size_t level = levels.size(); level-- > 0;)
        {
            ranges[level].Error = errors[level];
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
        if (bends)
        {
            // The same order that the vertices are about to get
            std::vector<uint32_t> order(uniqueCount);
            const size_t count = meshopt_optimizeVertexFetchRemap(order.data(), ordered.data(), ordered.size(), uniqueCount);
            meshopt_remapVertexBuffer(uniqueSkin.Vertices.data(), uniqueSkin.Vertices.data(), uniqueCount, sizeof(BoneWeights), order.data());
            uniqueSkin.Vertices.resize(count);
        }
        unique.resize(meshopt_optimizeVertexFetch(unique.data(), ordered.data(), ordered.size(), unique.data(),
                                                  uniqueCount, sizeof(MeshVertex)));

        MeshData mesh = MeshData::Pack(unique, std::move(ordered), ranges[0].SubMeshes);
        if (!mesh.IsValid() || (bends && !mesh.SetSkin(std::move(uniqueSkin))))
            return {};
        mesh.Levels = std::move(ranges);
        return mesh;
    }

}
