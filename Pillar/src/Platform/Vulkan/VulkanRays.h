#pragma once

#include "VulkanResources.h"
#include "Pillar/Renderer/RayScene.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace Pillar::VK {

    // Triangles or whole objects, sorted into boxes inside boxes
    struct Boxes
    {
        Device& GPU;
        const uint64_t Id = GPU.NewResourceId();
        VkAccelerationStructureKHR Handle{};
        Buffer Memory;
        VkDeviceAddress Address = 0;

        Boxes(Device& device, VkAccelerationStructureTypeKHR type, VkDeviceSize size);
        ~Boxes();
        Boxes(const Boxes&) = delete;
        Boxes& operator=(const Boxes&) = delete;
    };

    // What all ray scenes of a device share: the boxes of every mesh, and the shader that bends meshes.
    class RayMeshes
    {
    public:
        explicit RayMeshes(Device& device);
        ~RayMeshes();

        PFN_vkCreateAccelerationStructureKHR Create{};
        PFN_vkDestroyAccelerationStructureKHR Delete{};
        PFN_vkGetAccelerationStructureBuildSizesKHR GetSizes{};
        PFN_vkGetAccelerationStructureDeviceAddressKHR GetAddress{};
        PFN_vkCmdBuildAccelerationStructuresKHR Build{};

        // Finds the boxes of every thing, and records the commands that make those that are missing. Returns how
        // many triangles that sorts. Addresses gets one for each thing, or 0 for a part of a bent object that is
        // in the boxes of the part before. Positions gets where the corners of each thing are.
        uint32_t Prepare(VkCommandBuffer commands, const std::vector<RayScene::Thing>& things, const StorageBuffer* bones,
                         std::vector<VkDeviceAddress>& addresses, std::vector<VkDeviceAddress>& positions);

        // Sorts several at once, as many as fit into the memory for that. It must not grow much larger than it has to.
        struct Job
        {
            VkAccelerationStructureBuildGeometryInfoKHR Info{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR };
            std::vector<VkAccelerationStructureGeometryKHR> Shapes;
            std::vector<VkAccelerationStructureBuildRangeInfoKHR> Ranges;
            VkDeviceSize Scratch = 0;
        };
        void Run(VkCommandBuffer commands, std::vector<Job>& jobs);
        // The memory that a job needs, for its boxes and while it runs
        VkAccelerationStructureBuildSizesInfoKHR Measure(const Job& job) const;

    private:
        struct Stiff
        {
            std::unique_ptr<Boxes> Tree;
            uint64_t LastUse = 0;
        };
        // One object that bends has its own.
        struct Bent
        {
            std::unique_ptr<Buffer> Positions;
            std::unique_ptr<Boxes> Tree;
            std::vector<std::array<uint32_t, 3>> Parts; // Submeshes, their levels, and whether they have holes
            uint64_t Pose = 0, LastUse = 0;
        };
        void AddShape(Job& job, const Mesh& mesh, uint32_t subMesh, uint32_t level, VkDeviceAddress positions, bool isBent, bool hasHoles) const;
        void CreateBender();
        void Forget();

        Device& GPU;
        // By Mesh::GetNumber, which never repeats, so meshes don't have to say when they are gone.
        std::map<std::tuple<uint32_t, uint32_t, uint32_t>, Stiff> m_Stiff;
        std::unordered_map<uint32_t, std::vector<Bent>> m_Bent;
        std::unique_ptr<Buffer> m_Scratch;
        VkPipelineLayout m_BenderLayout{};
        VkPipeline m_Bender{};
        uint64_t m_LastLook = 0;
    };

    class Rays final : public RayScene
    {
    public:
        explicit Rays(Device& device) : GPU(device) {}
        void Build(CommandList& commands, const std::vector<Thing>& things, const StorageBuffer* bones) override;
        uint32_t GetSortedTriangles() const override { return m_Sorted; }
        uint64_t GetParts() const override { return m_Parts ? m_Parts->GetAddress() + m_Parts->Offset() : 0; }
        const Boxes* GetTree() const { return m_Tree.get(); }

        Device& GPU;

    private:
        std::unique_ptr<Boxes> m_Tree;
        std::unique_ptr<Buffer> m_Objects; // One VkAccelerationStructureInstanceKHR for each
        // What a shader can find out about a part. The same as in the shaders (PIL_PARTS)
        struct Part
        {
            // Its corners are three plain numbers each. / Its back looks like its front. / Its normals are bytes. / A lamp stands for its glow.
            enum : uint32_t { Floats = 1, TwoSided = 2, ByteNormals = 4, HasLamp = 8 };
            VkDeviceAddress Indices, Corners, Positions;
            uint32_t FirstIndex, IndexSize, Texture, Flags;
            float Alpha, Cutoff;
            glm::vec4 TexCoord, Color, Glow;
            uint32_t ColorTexture, GlowTexture;
            float GetsWet, Unused;
        };
        static_assert(sizeof(Part) == 112);
        std::unique_ptr<Buffer> m_Parts;
        std::vector<Part> m_PartList;
        uint32_t m_Capacity = 0, m_Sorted = 0;
        std::vector<VkDeviceAddress> m_Addresses, m_Positions;
        std::vector<VkAccelerationStructureInstanceKHR> m_List;
    };

}
