#include "Pillar/Renderer/Mesh.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Logger.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>

namespace Pillar {

    namespace {

        static_assert(sizeof(glm::i16vec4) + sizeof(MeshData::Attributes) == 16, "Mesh vertices take 16 bytes");

        // Indices 0 to 65,534. The last 16-bit value is left out because some APIs reserve it.
        constexpr size_t MaxVerticesFor16BitIndices = 65535;

        bool IsFinite(const MeshVertex& v)
        {
            const float sum = v.Position.x + v.Position.y + v.Position.z + v.Normal.x + v.Normal.y + v.Normal.z +
                              v.TexCoord.x + v.TexCoord.y;
            return std::isfinite(sum);
        }

        bool RangesFit(const std::vector<SubMesh>& subMeshes, size_t indexCount)
        {
            return std::all_of(subMeshes.begin(), subMeshes.end(), [indexCount](const SubMesh& part) {
                return part.IndexCount % 3 == 0 && uint64_t(part.FirstIndex) + part.IndexCount <= indexCount;
            });
        }

        // Adds a flat square of side 1 whose texture reads upright with `up` pointing up.
        void AddFace(std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& center,
                     const glm::vec3& right, const glm::vec3& up)
        {
            const auto first = static_cast<uint32_t>(vertices.size());
            for (const glm::vec2& uv : { glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(1, 1), glm::vec2(0, 1) })
                vertices.push_back({ center + (uv.x - 0.5f) * right + (uv.y - 0.5f) * up, glm::cross(right, up), uv });
            for (uint32_t corner : { 0u, 1u, 2u, 2u, 3u, 0u })
                indices.push_back(first + corner);
        }

    }

    MeshData MeshData::Pack(const std::vector<MeshVertex>& vertices, std::vector<uint32_t> indices,
                            std::vector<SubMesh> subMeshes)
    {
        const size_t vertexCount = vertices.size();
        if (vertices.empty() || indices.empty() || indices.size() % 3 || !RangesFit(subMeshes, indices.size()) ||
            !std::all_of(indices.begin(), indices.end(), [vertexCount](uint32_t index) { return index < vertexCount; }) ||
            !std::all_of(vertices.begin(), vertices.end(), IsFinite))
        {
            PIL_CORE_ERROR("Mesh data needs finite vertices, whole triangles and indices inside the vertex list");
            return {};
        }

        MeshData data;
        glm::vec3 min = vertices[0].Position, max = min;
        glm::vec2 uvMin(0.0f), uvMax(1.0f);
        for (const MeshVertex& v : vertices)
        {
            min = glm::min(min, v.Position);
            max = glm::max(max, v.Position);
            uvMin = glm::min(uvMin, v.TexCoord);
            uvMax = glm::max(uvMax, v.TexCoord);
        }
        data.Center = (min + max) * 0.5f;
        const glm::vec3 half = (max - min) * 0.5f;
        const float largest = std::max({ half.x, half.y, half.z });
        if (!std::isfinite(largest + uvMax.x - uvMin.x + uvMax.y - uvMin.y))
        {
            PIL_CORE_ERROR("Mesh data covers a range too large to pack");
            return {};
        }
        data.Scale = largest > 0.0f ? largest : 1.0f; // A single point has no size.
        data.TexCoordOffset = uvMin;
        data.TexCoordScale = uvMax - uvMin;

        data.PositionStream.reserve(vertexCount);
        data.AttributeStream.reserve(vertexCount);
        for (const MeshVertex& v : vertices)
        {
            const glm::vec3 position = glm::clamp((v.Position - data.Center) / data.Scale, -1.0f, 1.0f);
            data.PositionStream.emplace_back(glm::i16vec3(glm::round(position * 32767.0f)), int16_t(0));

            const float length = glm::length(v.Normal);
            const glm::vec3 normal = length > 0.0f ? v.Normal / length : glm::vec3(0.0f);
            const glm::vec2 uv = (v.TexCoord - data.TexCoordOffset) / data.TexCoordScale;
            data.AttributeStream.push_back({ glm::packSnorm3x10_1x2(glm::vec4(normal, 0.0f)),
                                             glm::u16vec2(glm::round(glm::clamp(uv, 0.0f, 1.0f) * 65535.0f)) });
        }

        // Measure the packed positions, which can round outwards, so that nothing is ever outside.
        data.Box = { glm::vec3(INFINITY), glm::vec3(-INFINITY) };
        for (uint32_t i = 0; i < vertexCount; ++i)
        {
            const glm::vec3 position = data.Unpack(i).Position;
            data.Box.Min = glm::min(data.Box.Min, position);
            data.Box.Max = glm::max(data.Box.Max, position);
        }
        data.Sphere.Center = (data.Box.Min + data.Box.Max) * 0.5f;
        for (uint32_t i = 0; i < vertexCount; ++i)
            data.Sphere.Radius = std::max(data.Sphere.Radius, glm::distance(data.Sphere.Center, data.Unpack(i).Position));

        if (subMeshes.empty())
            subMeshes.push_back({ 0, static_cast<uint32_t>(indices.size()) });
        data.Indices = std::move(indices);
        data.Levels.push_back({ std::move(subMeshes), 0.0f });
        return data;
    }

    MeshData MeshData::CreateCube()
    {
        std::vector<MeshVertex> vertices;
        std::vector<uint32_t> indices;
        const glm::vec3 x(1, 0, 0), y(0, 1, 0), z(0, 0, 1);
        AddFace(vertices, indices,  z * 0.5f,  x,  y);
        AddFace(vertices, indices, -z * 0.5f, -x,  y);
        AddFace(vertices, indices,  x * 0.5f, -z,  y);
        AddFace(vertices, indices, -x * 0.5f,  z,  y);
        AddFace(vertices, indices,  y * 0.5f,  x, -z);
        AddFace(vertices, indices, -y * 0.5f,  x,  z);
        return Pack(vertices, std::move(indices));
    }

    MeshData MeshData::CreatePlane()
    {
        std::vector<MeshVertex> vertices;
        std::vector<uint32_t> indices;
        AddFace(vertices, indices, glm::vec3(0.0f), { 1, 0, 0 }, { 0, 0, -1 });
        return Pack(vertices, std::move(indices));
    }

    namespace {

        // One ring of a shape that is round all the way up, such as a bottle.
        struct Ring
        {
            float Radius, Height;
            float NormalOut, NormalUp;
        };

        // Rings run from the bottom to the top. The first and last column share a place but not a
        // texture coordinate. The middle of the texture faces +Z.
        MeshData TurnAroundY(const std::vector<Ring>& rings, uint32_t segments)
        {
            segments = std::max(segments, 3u);
            std::vector<float> along(1, 0.0f);
            for (size_t row = 1; row < rings.size(); ++row)
                along.push_back(along.back() + glm::length(glm::vec2(rings[row].Radius - rings[row - 1].Radius, rings[row].Height - rings[row - 1].Height)));

            std::vector<MeshVertex> vertices;
            for (size_t row = 0; row < rings.size(); ++row)
            {
                const Ring& ring = rings[row];
                for (uint32_t column = 0; column <= segments; ++column)
                {
                    const float u = static_cast<float>(column) / segments, around = u * glm::two_pi<float>();
                    const float x = -std::sin(around), z = -std::cos(around);
                    vertices.push_back({ { x * ring.Radius, ring.Height, z * ring.Radius }, { x * ring.NormalOut, ring.NormalUp, z * ring.NormalOut }, { u, along[row] / along.back() } });
                }
            }

            std::vector<uint32_t> indices;
            constexpr float point = 1e-6f; // Where a ring has no size, one of the two triangles has no area.
            for (uint32_t row = 0; row + 1 < rings.size(); ++row)
            {
                if (along[row + 1] - along[row] < point)
                    continue; // A sharp edge: the same place twice, with different normals.
                for (uint32_t column = 0; column < segments; ++column)
                {
                    const uint32_t left = row * (segments + 1) + column, right = left + 1;
                    const uint32_t aboveLeft = left + segments + 1, aboveRight = aboveLeft + 1;
                    if (rings[row].Radius > point)
                        indices.insert(indices.end(), { left, right, aboveRight });
                    if (rings[row + 1].Radius > point)
                        indices.insert(indices.end(), { aboveRight, aboveLeft, left });
                }
            }
            return MeshData::Pack(vertices, std::move(indices));
        }

    }

    MeshData MeshData::CreateSphere(uint32_t segments, uint32_t rings)
    {
        rings = std::max(rings, 2u);
        std::vector<Ring> shape;
        for (uint32_t row = 0; row <= rings; ++row)
        {
            const float up = static_cast<float>(row) / rings * glm::pi<float>();
            shape.push_back({ std::sin(up) * 0.5f, -std::cos(up) * 0.5f, std::sin(up), -std::cos(up) });
        }
        return TurnAroundY(shape, segments);
    }

    MeshData MeshData::CreateCapsule(float radius, float height, uint32_t segments, uint32_t rings)
    {
        rings = std::max(rings / 2, 1u); // For each end
        const float straight = std::max(height * 0.5f - radius, 0.0f);
        std::vector<Ring> shape;
        for (uint32_t row = 0; row <= rings * 2 + 1; ++row)
        {
            const bool isTop = row > rings;
            const float up = static_cast<float>(isTop ? row - 1 : row) / (rings * 2) * glm::pi<float>();
            shape.push_back({ std::sin(up) * radius, -std::cos(up) * radius + (isTop ? straight : -straight), std::sin(up), -std::cos(up) });
        }
        return TurnAroundY(shape, segments);
    }

    MeshData MeshData::CreateCylinder(float radius, float height, uint32_t segments)
    {
        const float half = height * 0.5f;
        return TurnAroundY({ { 0.0f, -half, 0.0f, -1.0f }, { radius, -half, 0.0f, -1.0f }, { radius, -half, 1.0f, 0.0f },
                             { radius, half, 1.0f, 0.0f }, { radius, half, 0.0f, 1.0f }, { 0.0f, half, 0.0f, 1.0f } }, segments);
    }

    bool MeshData::IsValid() const
    {
        const size_t vertexCount = PositionStream.size();
        if (!vertexCount || vertexCount != AttributeStream.size() || vertexCount > UINT32_MAX / 8 ||
            Indices.empty() || Indices.size() > UINT32_MAX / 4 || Levels.empty() ||
            !std::all_of(Indices.begin(), Indices.end(), [vertexCount](uint32_t index) { return index < vertexCount; }))
            return false;
        return std::all_of(Levels.begin(), Levels.end(), [this](const MeshLevel& level) {
            return !level.SubMeshes.empty() && level.SubMeshes.size() == Levels[0].SubMeshes.size() &&
                   RangesFit(level.SubMeshes, Indices.size());
        });
    }

    glm::mat4 MeshData::GetUnpackTransform() const
    {
        return glm::scale(glm::translate(glm::mat4(1.0f), Center), glm::vec3(Scale));
    }

    MeshVertex MeshData::Unpack(uint32_t vertex) const
    {
        const glm::vec3 position = glm::max(glm::vec3(PositionStream[vertex]) / 32767.0f, glm::vec3(-1.0f));
        const Attributes& attributes = AttributeStream[vertex];
        return { Center + Scale * position, glm::vec3(glm::unpackSnorm3x10_1x2(attributes.Normal)),
                 TexCoordOffset + TexCoordScale * (glm::vec2(attributes.TexCoord) / 65535.0f) };
    }

    std::shared_ptr<Mesh> Mesh::Create(const MeshData& data)
    {
        auto* device = Renderer::GetDevice();
        if (!device)
            return nullptr;
        if (!data.IsValid())
        {
            PIL_CORE_ERROR("Mesh::Create requires matching vertex streams and index ranges that fit them");
            return nullptr;
        }

        auto mesh = std::shared_ptr<Mesh>(new Mesh());
        static std::atomic<uint32_t> nextNumber{ 0 };
        mesh->m_Number = nextNumber++;
        const auto bytes = [](const auto& items) { return static_cast<uint32_t>(items.size() * sizeof(items[0])); };
        mesh->m_Positions = VertexBuffer::Create(data.PositionStream.data(), bytes(data.PositionStream));
        if (device->SupportsVertexType(ShaderDataType::Packed10_10_10_2))
            mesh->m_Attributes = VertexBuffer::Create(data.AttributeStream.data(), bytes(data.AttributeStream));
        else
        {
            auto attributes = data.AttributeStream;
            for (auto& vertex : attributes)
                vertex.Normal = glm::packSnorm4x8(glm::unpackSnorm3x10_1x2(vertex.Normal));
            mesh->m_Attributes = VertexBuffer::Create(attributes.data(), bytes(attributes));
        }

        const auto indexCount = static_cast<uint32_t>(data.Indices.size());
        if (data.PositionStream.size() <= MaxVerticesFor16BitIndices)
        {
            std::vector<uint16_t> indices(indexCount);
            std::transform(data.Indices.begin(), data.Indices.end(), indices.begin(),
                [](uint32_t index) { return static_cast<uint16_t>(index); });
            mesh->m_Indices = IndexBuffer::Create(indices.data(), indexCount);
        }
        else
            mesh->m_Indices = IndexBuffer::Create(data.Indices.data(), indexCount);
        if (!mesh->m_Positions || !mesh->m_Attributes || !mesh->m_Indices)
            return nullptr;

        mesh->m_Levels = data.Levels;
        mesh->m_Box = data.Box;
        mesh->m_Sphere = data.Sphere;
        mesh->m_UnpackTransform = data.GetUnpackTransform();
        mesh->m_TexCoordOffset = data.TexCoordOffset;
        mesh->m_TexCoordScale = data.TexCoordScale;
        return mesh;
    }

    BufferLayout Mesh::GetPositionLayout()
    {
        return { { ShaderDataType::Short4, "a_Position", true } };
    }

    BufferLayout Mesh::GetAttributeLayout()
    {
        auto* device = Renderer::GetDevice();
        const bool packed = !device || device->SupportsVertexType(ShaderDataType::Packed10_10_10_2);
        return { { packed ? ShaderDataType::Packed10_10_10_2 : ShaderDataType::Byte4, "a_Normal", true },
                 { ShaderDataType::UShort2, "a_TexCoord", true } };
    }

    void Mesh::Bind(CommandList& commands) const
    {
        commands.BindVertexBuffer(*m_Positions, 0);
        commands.BindVertexBuffer(*m_Attributes, 1);
        commands.BindIndexBuffer(*m_Indices);
    }

    void Mesh::BindPositions(CommandList& commands) const
    {
        commands.BindVertexBuffer(*m_Positions, 0);
        commands.BindIndexBuffer(*m_Indices);
    }

    void Mesh::Draw(CommandList& commands, uint32_t subMesh, uint32_t level, uint32_t instanceCount, uint32_t firstInstance) const
    {
        if (level >= m_Levels.size() || subMesh >= m_Levels[level].SubMeshes.size())
        {
            PIL_CORE_ERROR("Mesh has no submesh {} at level {}", subMesh, level);
            return;
        }
        const SubMesh& part = m_Levels[level].SubMeshes[subMesh];
        commands.DrawIndexed(part.IndexCount, part.FirstIndex, 0, instanceCount, firstInstance);
    }

}
