#include "VulkanRays.h"
#include "VulkanCommandList.h"
#include "VulkanShaderCompiler.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/Mesh.h"

#include <algorithm>
#include <cstring>

namespace Pillar::VK {

    // Boxes that nobody asked for in so many frames are thrown away. Making them again takes less than a frame.
    static constexpr uint64_t KeepFrames = 600;

    static void Wait(VkCommandBuffer commands, VkPipelineStageFlags before, VkAccessFlags written, VkPipelineStageFlags after, VkAccessFlags read)
    {
        VkMemoryBarrier barrier{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, written, read };
        vkCmdPipelineBarrier(commands, before, after, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    }

    Boxes::Boxes(Device& device, VkAccelerationStructureTypeKHR type, VkDeviceSize size)
        : GPU(device), Memory(device, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, static_cast<uint32_t>(size), Buffer::OnlyForGpu{})
    {
        VkAccelerationStructureCreateInfoKHR info{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR };
        info.buffer = Memory.Handle;
        info.size = size;
        info.type = type;
        Check(GPU.RayParts->Create(GPU.Handle, &info, nullptr, &Handle), "vkCreateAccelerationStructureKHR");
        VkAccelerationStructureDeviceAddressInfoKHR where{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR };
        where.accelerationStructure = Handle;
        Address = GPU.RayParts->GetAddress(GPU.Handle, &where);
    }

    Boxes::~Boxes()
    {
        // The members go after this, so the memory outlives what is in it.
        GPU.Retire([device = GPU.Handle, handle = Handle, destroy = GPU.RayDelete] { destroy(device, handle, nullptr); });
    }

    RayMeshes::RayMeshes(Device& device) : GPU(device)
    {
        const auto load = [&](auto& function, const char* name) {
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(vkGetDeviceProcAddr(GPU.Handle, name));
            if (!function)
                throw std::runtime_error(std::string("The graphics driver has no ") + name);
        };
        load(Create, "vkCreateAccelerationStructureKHR");
        load(Delete, "vkDestroyAccelerationStructureKHR");
        load(GetSizes, "vkGetAccelerationStructureBuildSizesKHR");
        load(GetAddress, "vkGetAccelerationStructureDeviceAddressKHR");
        load(Build, "vkCmdBuildAccelerationStructuresKHR");
        GPU.RayDelete = Delete;
    }

    RayMeshes::~RayMeshes()
    {
        vkDestroyPipeline(GPU.Handle, m_Bender, nullptr);
        vkDestroyPipelineLayout(GPU.Handle, m_BenderLayout, nullptr);
    }

    // The way a mesh gets bent for rays is the same as for drawing it, only that the result stays in a buffer.
    void RayMeshes::CreateBender()
    {
        const std::string prepared = PrepareShader(EmbeddedShaders::BendMeshCompute);
        std::vector<uint32_t> compiled;
        VkShaderModuleCreateInfo code{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
        if (const auto* shader = FindPrecompiledShader(ShaderKey(prepared, ShaderStage::Compute)))
        {
            code.codeSize = shader->WordCount * sizeof(uint32_t);
            code.pCode = shader->Code;
        }
        else
        {
            ++GPU.ShadersCompiled;
            std::string error;
            compiled = CompileShader(prepared, ShaderStage::Compute, error);
            if (compiled.empty())
                throw std::runtime_error("The shader that bends meshes for rays doesn't compile: " + error);
            code.codeSize = compiled.size() * sizeof(uint32_t);
            code.pCode = compiled.data();
        }
        VkShaderModule module{};
        Check(vkCreateShaderModule(GPU.Handle, &code, nullptr, &module), "vkCreateShaderModule");

        VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 40 };
        VkPipelineLayoutCreateInfo layout{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        layout.pushConstantRangeCount = 1;
        layout.pPushConstantRanges = &range;
        VkComputePipelineCreateInfo info{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
        info.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, module, "main", nullptr };
        VkResult result = vkCreatePipelineLayout(GPU.Handle, &layout, nullptr, &m_BenderLayout);
        info.layout = m_BenderLayout;
        if (result == VK_SUCCESS)
            result = vkCreateComputePipelines(GPU.Handle, GPU.Pipelines.Handle, 1, &info, nullptr, &m_Bender);
        vkDestroyShaderModule(GPU.Handle, module, nullptr);
        Check(result, "vkCreateComputePipelines");
    }

    void RayMeshes::AddShape(Job& job, const Mesh& mesh, uint32_t subMesh, uint32_t level, VkDeviceAddress positions, bool isBent, bool hasHoles) const
    {
        const SubMesh& part = mesh.GetLevels()[level].SubMeshes[subMesh];
        const auto& indices = static_cast<const Indices&>(mesh.GetIndexBuffer());
        VkAccelerationStructureGeometryKHR& shape = job.Shapes.emplace_back();
        shape = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR };
        shape.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        shape.flags = hasHoles ? 0 : VK_GEOMETRY_OPAQUE_BIT_KHR;
        auto& triangles = shape.geometry.triangles;
        triangles = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR };
        triangles.vertexFormat = isBent ? VK_FORMAT_R32G32B32_SFLOAT : VK_FORMAT_R16G16B16A16_SNORM;
        triangles.vertexStride = isBent ? sizeof(glm::vec3) : sizeof(glm::i16vec4);
        triangles.vertexData.deviceAddress = positions;
        triangles.maxVertex = mesh.GetPositions().GetSize() / sizeof(glm::i16vec4) - 1;
        triangles.indexType = indices.IndexSize == 2 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32;
        triangles.indexData.deviceAddress = indices.Data.GetAddress();
        job.Ranges.push_back({ part.IndexCount / 3, part.FirstIndex * indices.IndexSize, 0, 0 });
        job.Info.geometryCount = static_cast<uint32_t>(job.Shapes.size());
    }

    VkAccelerationStructureBuildSizesInfoKHR RayMeshes::Measure(const Job& job) const
    {
        std::vector<uint32_t> counts;
        for (const auto& range : job.Ranges)
            counts.push_back(range.primitiveCount);
        VkAccelerationStructureBuildGeometryInfoKHR info = job.Info;
        info.pGeometries = job.Shapes.data();
        VkAccelerationStructureBuildSizesInfoKHR sizes{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR };
        GetSizes(GPU.Handle, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &info, counts.data(), &sizes);
        return sizes;
    }

    void RayMeshes::Run(VkCommandBuffer commands, std::vector<Job>& jobs)
    {
        if (jobs.empty())
            return;
        constexpr VkDeviceSize usual = 32 * 1024 * 1024;
        const VkDeviceSize alignment = GPU.RayScratchAlignment;
        const auto padded = [&](VkDeviceSize size) { return (size + alignment - 1) & ~(alignment - 1); };
        VkDeviceSize sum = 0, largest = 0;
        for (const Job& job : jobs)
        {
            sum += padded(job.Scratch);
            largest = std::max(largest, padded(job.Scratch));
        }
        const VkDeviceSize room = std::max(largest, std::min(sum, usual));
        if (!m_Scratch || m_Scratch->Size < room + alignment)
            m_Scratch = std::make_unique<Buffer>(GPU, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, static_cast<uint32_t>(room + alignment), Buffer::OnlyForGpu{});
        const VkDeviceAddress start = padded(m_Scratch->GetAddress());
        const VkDeviceSize available = m_Scratch->Size - alignment;

        std::vector<VkAccelerationStructureBuildGeometryInfoKHR> infos;
        std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> ranges;
        for (size_t first = 0; first < jobs.size();)
        {
            infos.clear();
            ranges.clear();
            VkDeviceSize used = 0;
            size_t end = first;
            for (; end < jobs.size() && used + padded(jobs[end].Scratch) <= available; ++end)
            {
                Job& job = jobs[end];
                job.Info.pGeometries = job.Shapes.data();
                job.Info.scratchData.deviceAddress = start + used;
                used += padded(job.Scratch);
                infos.push_back(job.Info);
                ranges.push_back(job.Ranges.data());
            }
            // The next ones use the same memory. So did those of the picture before.
            Wait(commands, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                 VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR | VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                 VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR | VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR);
            Build(commands, static_cast<uint32_t>(infos.size()), infos.data(), ranges.data());
            first = end;
        }
    }

    void RayMeshes::Forget()
    {
        if (GPU.Submissions < m_LastLook + KeepFrames / 4)
            return;
        m_LastLook = GPU.Submissions;
        const auto isOld = [&](uint64_t lastUse) { return lastUse + KeepFrames < GPU.Submissions; };
        for (auto item = m_Stiff.begin(); item != m_Stiff.end();)
            item = isOld(item->second.LastUse) ? m_Stiff.erase(item) : std::next(item);
        for (auto item = m_Bent.begin(); item != m_Bent.end();)
        {
            auto& list = item->second;
            while (!list.empty() && isOld(list.back().LastUse))
                list.pop_back();
            item = list.empty() ? m_Bent.erase(item) : std::next(item);
        }
    }

    uint32_t RayMeshes::Prepare(VkCommandBuffer commands, const std::vector<RayScene::Thing>& things, const StorageBuffer* bones,
                                std::vector<VkDeviceAddress>& addresses, std::vector<VkDeviceAddress>& places)
    {
        Forget();
        addresses.assign(things.size(), 0);
        places.assign(things.size(), 0);
        std::vector<Job> jobs;
        std::unordered_map<uint32_t, uint32_t> bentCount; // How many objects with this mesh there were so far
        bool hasWaited = false, isBending = false;
        uint32_t sorted = 0;
        const auto waitForUploads = [&] {
            if (!hasWaited) // New meshes may still be on their way, in commands before these.
                Wait(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
            hasWaited = true;
        };
        const auto finish = [&](Job&& job, std::unique_ptr<Boxes>& tree) {
            const auto sizes = Measure(job);
            if (!tree || tree->Memory.Size < sizes.accelerationStructureSize)
                tree = std::make_unique<Boxes>(GPU, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, sizes.accelerationStructureSize);
            job.Info.dstAccelerationStructure = tree->Handle;
            job.Scratch = sizes.buildScratchSize;
            for (const auto& range : job.Ranges)
                sorted += range.primitiveCount;
            jobs.push_back(std::move(job));
        };

        for (size_t i = 0; i < things.size(); ++i)
        {
            const RayScene::Thing& thing = things[i];
            const Mesh& mesh = *thing.MeshData;
            const auto& positions = static_cast<const Vertices&>(mesh.GetPositions()).Data;
            if (!thing.Bends)
            {
                Stiff& stiff = m_Stiff[{ mesh.GetNumber(), thing.SubMesh, thing.Level }];
                stiff.LastUse = GPU.Submissions;
                if (!stiff.Tree)
                {
                    waitForUploads();
                    Job job;
                    job.Info.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
                    job.Info.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
                    AddShape(job, mesh, thing.SubMesh, thing.Level, positions.GetAddress(), false, false); // Its holes are up to the object.
                    finish(std::move(job), stiff.Tree);
                }
                addresses[i] = stiff.Tree->Address;
                places[i] = positions.GetAddress();
                continue;
            }

            // All parts of one object
            size_t end = i + 1;
            while (end < things.size() && things[end].Bends && things[end].MeshData == &mesh && things[end].Rows[0].x == thing.Rows[0].x)
                ++end;
            auto& list = m_Bent[mesh.GetNumber()];
            const uint32_t number = bentCount[mesh.GetNumber()]++;
            if (number == list.size())
                list.emplace_back();
            Bent& bent = list[number];
            std::vector<std::array<uint32_t, 3>> parts;
            for (size_t part = i; part < end; ++part)
                parts.push_back({ things[part].SubMesh, things[part].Level, things[part].HasHoles });
            if (!bent.Tree || thing.Pose == 0 || bent.Pose != thing.Pose || bent.Parts != parts)
            {
                waitForUploads();
                const uint32_t count = mesh.GetPositions().GetSize() / static_cast<uint32_t>(sizeof(glm::i16vec4));
                if (!bent.Positions)
                    bent.Positions = std::make_unique<Buffer>(GPU, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, count * static_cast<uint32_t>(sizeof(glm::vec3)), Buffer::OnlyForGpu{});
                if (!m_Bender)
                    CreateBender();
                if (!isBending)
                {
                    // The boxes of the picture before were made of the same buffers, and its rays may still read them.
                    Wait(commands, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0);
                    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, m_Bender);
                    isBending = true;
                }
                const auto& matrices = static_cast<const Storage&>(*bones).Data;
                const struct
                {
                    VkDeviceAddress Positions, Weights, Bones, Result;
                    uint32_t Count, FirstBone;
                } constants{ positions.GetAddress(), static_cast<const Vertices&>(*mesh.GetWeights()).Data.GetAddress(), matrices.GetAddress() + matrices.Offset(),
                             bent.Positions->GetAddress(), count, static_cast<uint32_t>(thing.Rows[0].x) };
                static_assert(sizeof(constants) == 40);
                vkCmdPushConstants(commands, m_BenderLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(constants), &constants);
                vkCmdDispatch(commands, (count + 63) / 64, 1, 1);

                Job job;
                job.Info.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
                job.Info.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR;
                for (const auto& [subMesh, level, hasHoles] : parts)
                    AddShape(job, mesh, subMesh, level, bent.Positions->GetAddress(), true, hasHoles);
                finish(std::move(job), bent.Tree);
                bent.Parts = std::move(parts);
                bent.Pose = thing.Pose;
            }
            bent.LastUse = GPU.Submissions;
            addresses[i] = bent.Tree->Address;
            std::fill(places.begin() + i, places.begin() + end, bent.Positions->GetAddress());
            i = end - 1;
        }
        if (isBending)
            Wait(commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                 VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        // Rays of the picture before may still be in those that are made again.
        if (!jobs.empty())
            Wait(commands, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR);
        Run(commands, jobs);
        return sorted;
    }

    void Rays::Build(CommandList& commandList, const std::vector<Thing>& things, const StorageBuffer* bones)
    {
        const VkCommandBuffer commands = static_cast<VulkanCommandList&>(commandList).Handle;
        m_Sorted = GPU.RayParts->Prepare(commands, things, bones, m_Addresses, m_Positions);

        m_List.clear();
        m_PartList.clear();
        const uint32_t normals = Mesh::GetAttributeLayout().GetElements()[0].Type == ShaderDataType::Packed10_10_10_2 ? 0 : Part::ByteNormals;
        for (size_t i = 0; i < things.size(); ++i)
        {
            if (!m_Addresses[i])
                continue;
            // The parts of an object that bends share its boxes. If one has holes or a look, there is an entry for each.
            size_t end = i + 1;
            while (end < things.size() && !m_Addresses[end])
                ++end;
            const bool hasHoles = std::any_of(things.begin() + i, things.begin() + end, [](const Thing& thing) { return thing.HasHoles; });
            VkAccelerationStructureInstanceKHR& object = m_List.emplace_back();
            object = {};
            const glm::mat3x4 rows = things[i].Bends ? glm::mat3x4(1.0f) : things[i].Rows;
            static_assert(sizeof(object.transform) == sizeof(rows));
            std::memcpy(&object.transform, &rows, sizeof(rows));
            object.mask = things[i].IsGlass ? 4 : things[i].BlocksLight ? 3 : 2; // The same marks as in the shaders (PIL_FIND_THING)
            object.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR |
                           (!hasHoles ? VK_GEOMETRY_INSTANCE_FORCE_OPAQUE_BIT_KHR : things[i].Bends ? 0 : VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR);
            object.accelerationStructureReference = m_Addresses[i];
            if (!hasHoles && !things[i].HasLook)
                continue;
            object.instanceCustomIndex = static_cast<uint32_t>(m_PartList.size());
            for (size_t part = i; part < end; ++part)
            {
                const Thing& thing = things[part];
                const auto& indices = static_cast<const Indices&>(thing.MeshData->GetIndexBuffer());
                m_PartList.push_back({ indices.Data.GetAddress(), static_cast<const Vertices&>(thing.MeshData->GetAttributes()).Data.GetAddress(), m_Positions[part],
                                       thing.MeshData->GetLevels()[thing.Level].SubMeshes[thing.SubMesh].FirstIndex, indices.IndexSize, thing.Texture,
                                       (thing.Bends ? Part::Floats : 0u) | (thing.TwoSided ? Part::TwoSided : 0u) | normals | (thing.GivesLight ? 0u : Part::HasLamp),
                                       thing.Alpha, thing.Cutoff, thing.TexCoord, thing.Color, thing.Glow, thing.ColorTexture, thing.GlowTexture, thing.GetsWet, 0.0f });
            }
        }
        if (const auto size = static_cast<uint32_t>(m_PartList.size() * sizeof(Part)))
        {
            if (!m_Parts || m_Parts->Size < size)
                m_Parts = std::make_unique<Buffer>(GPU, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, size * 2);
            m_Parts->Write(m_PartList.data(), size, 0);
        }
        const auto count = static_cast<uint32_t>(m_List.size());

        std::vector<RayMeshes::Job> jobs(1);
        RayMeshes::Job& job = jobs[0];
        job.Info.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        job.Info.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        job.Info.geometryCount = 1;
        VkAccelerationStructureGeometryKHR& shape = job.Shapes.emplace_back();
        shape = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR };
        shape.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        shape.geometry.instances = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR };
        if (!m_Tree || count > m_Capacity)
        {
            m_Capacity = std::max({ 256u, m_Capacity * 2, count });
            job.Ranges = { { m_Capacity, 0, 0, 0 } };
            m_Objects = std::make_unique<Buffer>(GPU, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, m_Capacity * static_cast<uint32_t>(sizeof(m_List[0])));
            m_Tree = std::make_unique<Boxes>(GPU, VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, GPU.RayParts->Measure(job).accelerationStructureSize);
        }
        job.Ranges = { { m_Capacity, 0, 0, 0 } };
        job.Scratch = GPU.RayParts->Measure(job).buildScratchSize;
        job.Ranges = { { count, 0, 0, 0 } };
        if (count)
            m_Objects->Write(m_List.data(), count * static_cast<uint32_t>(sizeof(m_List[0])), 0);
        shape.geometry.instances.data.deviceAddress = m_Objects->GetAddress() + m_Objects->Offset();
        job.Info.dstAccelerationStructure = m_Tree->Handle;
        Wait(commands, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR);
        GPU.RayParts->Run(commands, jobs);
        Wait(commands, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
             VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR);
    }

    std::shared_ptr<RayScene> Device::CreateRayScene()
    {
        return RayParts ? std::make_shared<Rays>(*this) : nullptr;
    }

}
