#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/Buffer.h"

#include <glm/glm.hpp>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Pillar {

    class CommandList;

    struct BoundingBox
    {
        glm::vec3 Min{ 0.0f };
        glm::vec3 Max{ 0.0f };
    };

    struct BoundingSphere
    {
        glm::vec3 Center{ 0.0f };
        float Radius = 0.0f;
    };

    // One vertex as an importer or a generator has it, before packing.
    struct MeshVertex
    {
        glm::vec3 Position{ 0.0f };
        glm::vec3 Normal{ 0.0f, 1.0f, 0.0f };
        glm::vec2 TexCoord{ 0.0f }; // (0, 0) is the bottom-left corner of the texture.
    };

    // A range of the index buffer that is drawn with one material.
    struct SubMesh
    {
        uint32_t FirstIndex = 0;
        uint32_t IndexCount = 0;
    };

    // One level of detail. Every level reads the same vertices through its own indices and has
    // the same submeshes in the same order.
    struct MeshLevel
    {
        std::vector<SubMesh> SubMeshes;
        // Farthest distance between this level's surface and the full model's, in mesh units.
        float Error = 0.0f;
    };

    // Which bones a vertex follows, and how much. The weights add up to 255.
    struct BoneWeights
    {
        glm::u8vec4 Bones{ 0 };
        glm::u8vec4 Weights{ 255, 0, 0, 0 };

        // From any number of bones. Keeps the four that pull the most. Without any, the vertex
        // follows the first bone.
        static PIL_API BoneWeights Pick(const std::vector<std::pair<uint32_t, float>>& bones);
        bool operator==(const BoneWeights& other) const { return Bones == other.Bones && Weights == other.Weights; }
    };

    // Lets a mesh bend with bones. The bones themselves are objects in the scene, found by name.
    struct MeshSkin
    {
        static constexpr uint32_t MaxBones = 256;

        std::vector<BoneWeights> Vertices; // One per vertex. Empty: the mesh doesn't bend.
        std::vector<std::string> Bones;    // Their names. BoneWeights counts in this list.
        std::vector<glm::mat4> FromMesh;   // For each bone: from the mesh as it was modelled to the bone's own space.
        // For each bone, a ball in its space around everything that follows it. Wherever the bones
        // are, the bent mesh lies inside the smallest shape around these balls.
        std::vector<BoundingSphere> Balls;

        bool IsEmpty() const { return Vertices.empty(); }
    };

    // A mesh on the CPU, in the exact form the GPU reads: 16 bytes per vertex in two streams, and 8
    // more in a third one if it has bones.
    //
    // Positions are 16-bit values from -1 to 1 around the mesh's centre, with one scale for all
    // axes so that normals keep their direction. Multiply an object's matrix by
    // GetUnpackTransform() to apply both. On a 10 metre object the steps are 0.15 mm, so separate
    // meshes that must meet exactly can show hairline gaps.
    struct PIL_API MeshData
    {
        struct Attributes
        {
            uint32_t Normal;       // Packed10_10_10_2; w is spare.
            glm::u16vec2 TexCoord; // 0 to 1 across the range given by TexCoordOffset and TexCoordScale.
        };

        std::vector<glm::i16vec4> PositionStream; // w is spare.
        std::vector<Attributes> AttributeStream;
        std::vector<uint32_t> Indices; // Triangles, counter-clockwise seen from outside.
        std::vector<MeshLevel> Levels; // Level 0 is the full model.

        glm::vec3 Center{ 0.0f };
        float Scale = 1.0f;
        // A shader computes TexCoordOffset + a_TexCoord * TexCoordScale. This is 0 and 1 unless
        // the texture repeats, in which case the coordinates leave the 0 to 1 range.
        glm::vec2 TexCoordOffset{ 0.0f };
        glm::vec2 TexCoordScale{ 1.0f };

        BoundingBox Box;
        BoundingSphere Sphere;
        MeshSkin Skin;

        // Adds bones, and works out their balls if they are not there yet. False, and nothing
        // changes, if the skin doesn't fit.
        bool SetSkin(MeshSkin skin);

        // Packs plain triangles into one level of detail. Without submeshes, one covers everything.
        // Returns empty data (IsValid() is false) if an index or a number is out of range.
        static MeshData Pack(const std::vector<MeshVertex>& vertices, std::vector<uint32_t> indices,
                             std::vector<SubMesh> subMeshes = {});

        // Shapes one unit in size, centred on the origin. The plane faces +Y.
        static MeshData CreateCube();
        static MeshData CreatePlane();
        static MeshData CreateSphere(uint32_t segments = 32, uint32_t rings = 16);
        // Standing up along Y and centred on the origin. The height is from end to end.
        static MeshData CreateCapsule(float radius = 0.5f, float height = 2.0f, uint32_t segments = 32, uint32_t rings = 16);
        static MeshData CreateCylinder(float radius = 0.5f, float height = 1.0f, uint32_t segments = 32);

        bool IsValid() const;
        // Centre and scale as a matrix.
        glm::mat4 GetUnpackTransform() const;
        MeshVertex Unpack(uint32_t vertex) const;
    };

    // A mesh on the GPU. Several materials, levels and instances share its buffers.
    //
    // Usage:
    //   auto mesh = Mesh::Create(MeshData::CreateCube());
    //   spec.VertexLayout = Mesh::GetPositionLayout();
    //   spec.ExtraVertexLayouts = { Mesh::GetAttributeLayout() };
    //   ...
    //   mesh->Bind(*commands);
    //   commands->SetPushConstants(model * mesh->GetUnpackTransform());
    //   mesh->Draw(*commands, 0);
    class PIL_API Mesh
    {
    public:
        // Null if the data is not valid.
        static std::shared_ptr<Mesh> Create(const MeshData& data);

        // Shader inputs: `in vec3 a_Position` at location 0. A pass that only draws depth needs no more.
        static BufferLayout GetPositionLayout();
        // `in vec3 a_Normal` at location 1 and `in vec2 a_TexCoord` at location 2.
        static BufferLayout GetAttributeLayout();

        // `in uvec4 a_Bones` and `in vec4 a_Weights`, for slot 3.
        static BufferLayout GetBoneLayout();

        // Binds vertex buffer slots 0 and 1 and the index buffer, and slot 3 if the mesh has bones.
        // Per-instance data can use slot 2.
        void Bind(CommandList& commands) const;
        // Without the attributes, for shaders that only need to know where the surface is.
        void BindPositions(CommandList& commands) const;
        // Draws one submesh of a level. Bind the mesh first.
        void Draw(CommandList& commands, uint32_t subMesh, uint32_t level = 0,
                  uint32_t instanceCount = 1, uint32_t firstInstance = 0) const;

        const std::vector<MeshLevel>& GetLevels() const { return m_Levels; }
        const BoundingBox& GetBox() const { return m_Box; }
        const BoundingSphere& GetSphere() const { return m_Sphere; }
        const glm::mat4& GetUnpackTransform() const { return m_UnpackTransform; }
        const glm::vec2& GetTexCoordOffset() const { return m_TexCoordOffset; }
        const glm::vec2& GetTexCoordScale() const { return m_TexCoordScale; }
        const IndexBuffer& GetIndexBuffer() const { return *m_Indices; }
        const VertexBuffer& GetPositions() const { return *m_Positions; }
        const VertexBuffer& GetAttributes() const { return *m_Attributes; }
        const VertexBuffer* GetWeights() const { return m_Weights.get(); } // Of the bones. Null if it is stiff
        // The bones that bend it, without the list for each vertex. Null if it is stiff.
        const MeshSkin* GetSkin() const { return m_Weights ? &m_Skin : nullptr; }
        // From the numbers in the vertex buffer to the space of a bone, as the top three rows.
        const std::vector<glm::mat3x4>& GetBoneUnpackRows() const { return m_BoneUnpackRows; }

        // Where the surface of a submesh is, for drawing see-through ones from far to near. All of it
        // is in the numbers of the vertex buffer.
        struct Place
        {
            // The middle of the surface is the sum of these, each taken along by its bone. Without
            // bones there is only one.
            std::vector<std::pair<uint32_t, glm::vec4>> Pulls;
            float Radius = 0.0f; // Of a ball around the middle that everything fits into
            // How much closer to a viewer the side is that faces them: 0 for a pane, 2/3 of the
            // radius for a ball. It is half the average thickness.
            float Front = 0.0f;
        };
        const Place& GetPlace(uint32_t subMesh) const { return m_Places[subMesh]; }
        // Different for every mesh, so that draws can be sorted by it.
        uint32_t GetNumber() const { return m_Number; }

    private:
        Mesh() = default;

        std::shared_ptr<VertexBuffer> m_Positions;
        std::shared_ptr<VertexBuffer> m_Attributes;
        std::shared_ptr<VertexBuffer> m_Weights; // Null without bones
        std::shared_ptr<IndexBuffer> m_Indices;
        std::vector<MeshLevel> m_Levels;
        BoundingBox m_Box;
        BoundingSphere m_Sphere;
        glm::mat4 m_UnpackTransform{ 1.0f };
        glm::vec2 m_TexCoordOffset{ 0.0f };
        glm::vec2 m_TexCoordScale{ 1.0f };
        MeshSkin m_Skin;
        std::vector<glm::mat3x4> m_BoneUnpackRows;
        std::vector<Place> m_Places; // One per submesh
        uint32_t m_Number = 0;
    };

}
