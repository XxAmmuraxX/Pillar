#include "VulkanResources.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Logger.h"
#include <algorithm>

// Keep the allocator implementation and its headers private to the Vulkan backend.
#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>

namespace Pillar::VK {

    VkFormat Device::FormatOf(RenderFormat format) const
    {
        switch (format)
        {
            case RenderFormat::RGBA8: return VK_FORMAT_R8G8B8A8_UNORM;
            case RenderFormat::RGBA16F: return VK_FORMAT_R16G16B16A16_SFLOAT;
            case RenderFormat::RG16F: return VK_FORMAT_R16G16_SFLOAT;
            case RenderFormat::R32F: return VK_FORMAT_R32_SFLOAT;
            case RenderFormat::R11G11B10F: return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
            case RenderFormat::R32UInt: return VK_FORMAT_R32_UINT;
            case RenderFormat::Depth: return Depths.Depth;
            case RenderFormat::DepthStencil: return Depths.DepthStencil;
            default: return VK_FORMAT_UNDEFINED;
        }
    }

    VkSampler Device::GetSampler(const TextureSettings& settings)
    {
        const float anisotropy = std::min(static_cast<float>(settings.MaxAnisotropy), Limits.maxSamplerAnisotropy);
        const bool anisotropic = Anisotropy && settings.IsAnisotropic();
        VkSampler& handle = Samplers[{ settings.Magnification, settings.Mipmaps, anisotropic ? static_cast<uint32_t>(anisotropy) : 1 }];
        if (!handle)
        {
            VkSamplerCreateInfo info{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
            info.minFilter = VK_FILTER_LINEAR;
            info.magFilter = settings.Magnification == TextureFilter::Linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
            info.mipmapMode = settings.Mipmaps ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
            // Vulkan picks minFilter only for levels above 0. A quarter still rounds to the one
            // level there is, and makes shrunken textures smooth as on OpenGL.
            info.maxLod = settings.Mipmaps ? VK_LOD_CLAMP_NONE : 0.25f;
            info.anisotropyEnable = anisotropic;
            info.maxAnisotropy = anisotropy;
            Check(vkCreateSampler(Handle, &info, nullptr, &handle), "vkCreateSampler");
        }
        return handle;
    }

    VkSampler Device::GetTargetSampler(VkFilter filter)
    {
        VkSampler& handle = TargetSamplers[filter];
        if (!handle)
        {
            VkSamplerCreateInfo info{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
            info.minFilter = info.magFilter = filter;
            info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            Check(vkCreateSampler(Handle, &info, nullptr, &handle), "vkCreateSampler");
        }
        return handle;
    }

    VkSampler Device::GetCompareSampler()
    {
        if (!CompareSampler)
        {
            // Blending between comparisons is optional for depth formats, though every desktop GPU can.
            VkFormatProperties properties{};
            vkGetPhysicalDeviceFormatProperties(Physical, Depths.Depth, &properties);
            const bool smooth = properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
            VkSamplerCreateInfo info{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
            info.minFilter = info.magFilter = smooth ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
            info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            info.compareEnable = VK_TRUE;
            info.compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
            Check(vkCreateSampler(Handle, &info, nullptr, &CompareSampler), "vkCreateSampler");
        }
        return CompareSampler;
    }

    VkImageAspectFlags AspectOf(VkFormat format)
    {
        switch (format)
        {
            case VK_FORMAT_D32_SFLOAT:
            case VK_FORMAT_X8_D24_UNORM_PACK32: return VK_IMAGE_ASPECT_DEPTH_BIT;
            case VK_FORMAT_D32_SFLOAT_S8_UINT:
            case VK_FORMAT_D24_UNORM_S8_UINT: return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
            default: return VK_IMAGE_ASPECT_COLOR_BIT;
        }
    }

    VkImageView CreateView(Device& gpu, VkImage image, VkFormat format, VkImageAspectFlags aspect)
    {
        VkImageViewCreateInfo info{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        info.image = image;
        info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        info.format = format;
        info.subresourceRange = { aspect, 0, VK_REMAINING_MIP_LEVELS, 0, 1 };
        VkImageView view{};
        Check(vkCreateImageView(gpu.Handle, &info, nullptr, &view), "vkCreateImageView");
        return view;
    }

    // Everything that touches an image while it is in a layout.
    struct LayoutUse
    {
        VkPipelineStageFlags Stages;
        VkAccessFlags Access;
    };

    static LayoutUse UseOf(VkImageLayout layout)
    {
        switch (layout)
        {
            case VK_IMAGE_LAYOUT_UNDEFINED: return { VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0 };
            case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
                return { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT };
            case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
                return { VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                         VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT };
            case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
                return { VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT };
            case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL: return { VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT };
            case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: return { VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT };
            // The stage where EndFrame waits for the acquired image. Presenting itself waits on a semaphore.
            case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR: return { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0 };
            default: return { VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT };
        }
    }

    void Transitions::Add(VkImage image, VkImageAspectFlags aspect, VkImageLayout before, VkImageLayout after,
                          uint32_t firstLevel, uint32_t levels, bool keepContents)
    {
        for (Change& change : Changes)
        {
            if (change.Image == image && change.Range.baseMipLevel == firstLevel)
            {
                change.After = after;
                change.KeepContents = change.KeepContents && keepContents;
                return;
            }
        }
        Changes.push_back({ image, { aspect, firstLevel, levels, 0, 1 }, before, after, keepContents });
    }

    void Transitions::Record(VkCommandBuffer cmd)
    {
        if (Changes.empty())
            return;

        // Only what was written has to be made visible.
        constexpr VkAccessFlags writes = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                                         VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        VkPipelineStageFlags earlierStages = 0, laterStages = 0;
        for (const Change& change : Changes)
        {
            const LayoutUse earlier = UseOf(change.Before), later = UseOf(change.After);
            earlierStages |= earlier.Stages;
            laterStages |= later.Stages;
            VkImageMemoryBarrier barrier{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
            barrier.srcAccessMask = earlier.Access & writes;
            barrier.dstAccessMask = later.Access;
            barrier.oldLayout = change.KeepContents ? change.Before : VK_IMAGE_LAYOUT_UNDEFINED;
            barrier.newLayout = change.After;
            barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = change.Image;
            barrier.subresourceRange = change.Range;
            Barriers.push_back(barrier);
        }
        vkCmdPipelineBarrier(cmd, earlierStages, laterStages, 0, 0, nullptr, 0, nullptr,
                             static_cast<uint32_t>(Barriers.size()), Barriers.data());
        Changes.clear();
        Barriers.clear();
    }

    void Transition(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect, VkImageLayout before, VkImageLayout after,
                    uint32_t firstLevel, uint32_t levels)
    {
        Transitions change;
        change.Add(image, aspect, before, after, firstLevel, levels);
        change.Record(cmd);
    }

    void Device::CreateAllocator()
    {
        VmaAllocatorCreateInfo info{};
        info.instance = Instance;
        info.physicalDevice = Physical;
        info.device = Handle;
        info.vulkanApiVersion = VK_API_VERSION_1_3;
        if (MemoryBudget)
            info.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
        if (RayTracing)
            info.flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
        Check(vmaCreateAllocator(&info, &Allocator), "vmaCreateAllocator");
    }

    void Device::DestroyAllocator()
    {
        if (Allocator)
            vmaDestroyAllocator(Allocator);
    }

    MemoryStats Device::GetMemoryStats() const
    {
        VmaTotalStatistics stats{};
        vmaCalculateStatistics(Allocator, &stats);
        return { stats.total.statistics.blockCount, stats.total.statistics.allocationCount };
    }

    VideoMemory Device::QueryVideoMemory() const
    {
        // Makes VMA ask the driver again instead of estimating from its last answer.
        vmaSetCurrentFrameIndex(Allocator, static_cast<uint32_t>(Renderer::GetFrameIndex()));
        VmaBudget heaps[VK_MAX_MEMORY_HEAPS]{};
        vmaGetHeapBudgets(Allocator, heaps);
        const VkPhysicalDeviceMemoryProperties* memory = nullptr;
        vmaGetMemoryProperties(Allocator, &memory);
        VideoMemory result;
        for (uint32_t i = 0; i < memory->memoryHeapCount; ++i)
        {
            if (!(memory->memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT))
                continue;
            result.Used += heaps[i].usage;
            // Without the driver's help VMA only guesses the budget.
            result.Budget += MemoryBudget ? heaps[i].budget : 0;
        }
        return result;
    }

    UploadSlice Device::Stage(const void* data, uint32_t size)
    {
        // Copies share one persistently mapped page until it fills. Larger uploads
        // get a page of their own. Retire keeps full pages alive until submission completes.
        constexpr uint32_t pageSize = 4 * 1024 * 1024;
        // Copies into compressed images must start at a multiple of the block size, at most 16 bytes.
        constexpr VkDeviceSize alignment = 16;
        UploadCommands();
        const VkDeviceSize offset = (VkDeviceSize(PageUsed) + alignment - 1) & ~(alignment - 1);
        if (!Page || offset + size > Page->Size)
        {
            Page = std::make_unique<Buffer>(*this, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, std::max(pageSize, size));
            PageUsed = 0;
        }
        else
            PageUsed = static_cast<uint32_t>(offset);
        UploadSlice slice{ Page->Handle, PageUsed };
        Page->Write(data, size, PageUsed);
        PageUsed += size;
        return slice;
    }

    // Rays read meshes and bones straight from memory.
    static VkBufferUsageFlags WithRays(const Device& gpu, VkBufferUsageFlags usage)
    {
        constexpr VkBufferUsageFlags kinds = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        if (gpu.RayTracing && (usage & kinds))
            usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
        if (usage & VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR)
            usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        return usage;
    }

    Buffer::Buffer(Device& gpu, VkBufferUsageFlags usage, uint32_t size, OnlyForGpu) : GPU(gpu), Size(size)
    {
        VkBufferCreateInfo info{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        info.size = size;
        info.usage = WithRays(GPU, usage);
        VmaAllocationCreateInfo alloc{};
        alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        Check(vmaCreateBuffer(GPU.Allocator, &info, &alloc, &Handle, &Allocation, nullptr), "vmaCreateBuffer");
    }

    VkDeviceAddress Buffer::GetAddress() const
    {
        VkBufferDeviceAddressInfo info{ VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO };
        info.buffer = Handle;
        return vkGetBufferDeviceAddress(GPU.Handle, &info);
    }

    Buffer::Buffer(Device& gpu, VkBufferUsageFlags usage, uint32_t size, const void* data)
        : GPU(gpu), Size(size)
    {
        const bool dynamic = !data && (usage & (VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT));
        if (dynamic)
        {
            // Different frames must never share a non-coherent cache atom.
            auto alignment = std::max({ GPU.Limits.nonCoherentAtomSize, GPU.Limits.minUniformBufferOffsetAlignment, GPU.Limits.minStorageBufferOffsetAlignment });
            FrameStride = (size + alignment - 1) & ~(alignment - 1);
        }

        VkBufferCreateInfo info{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        info.size = dynamic ? FrameStride * FramesInFlight : size;
        info.usage = WithRays(GPU, usage);
        VmaAllocationCreateInfo alloc{};
        if (data)
        {
            info.usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        }
        else
        {
            alloc.usage = VMA_MEMORY_USAGE_AUTO;
            alloc.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT |
                (usage == VK_BUFFER_USAGE_TRANSFER_DST_BIT ? VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT :
                                                           VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT);
        }
        Check(vmaCreateBuffer(GPU.Allocator, &info, &alloc, &Handle, &Allocation, nullptr), "vmaCreateBuffer");
        if (data)
        {
            try
            {
                auto src = GPU.Stage(data, size);
                auto cmd = GPU.UploadCommands();
                VkBufferCopy copy{ src.Offset, 0, size };
                vkCmdCopyBuffer(cmd, src.Source, Handle, 1, &copy);
                VkMemoryBarrier barrier{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
                barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
                vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                                     0, 1, &barrier, 0, nullptr, 0, nullptr);
            }
            catch (...)
            {
                vmaDestroyBuffer(GPU.Allocator, Handle, Allocation);
                throw;
            }
        }
    }

    Buffer::~Buffer()
    {
        GPU.Retire([allocator = GPU.Allocator, buffer = Handle, allocation = Allocation] {
            vmaDestroyBuffer(allocator, buffer, allocation);
        });
    }

    void Buffer::Read(void* data, uint32_t size) const
    {
        Check(vmaCopyAllocationToMemory(GPU.Allocator, Allocation, 0, data, size), "read Vulkan buffer");
    }

    void Buffer::Write(const void* data, uint32_t size, uint32_t offset)
    {
        if (!data || !size || offset >= Size || size > Size - offset)
        {
            PIL_CORE_ERROR("Vulkan buffer write out of range");
            return;
        }

        auto write = [&](VkDeviceSize base) {
            // VMA flushes the written range on non-coherent heaps.
            Check(vmaCopyMemoryToAllocation(GPU.Allocator, data, Allocation, base + offset, size), "write Vulkan buffer");
            Renderer::CountUpload(size);
        };
        if (FrameStride && !Renderer::IsFrameActive())
        {
            // Out-of-frame initialization applies to every slot. The public buffer
            // contract also permits overwriting a range between frames.
            GPU.WaitForFrames();
            for (uint32_t slot = 0; slot < FramesInFlight; ++slot)
                write(slot * FrameStride);
            return;
        }
        if (FrameStride)
        {
            if (Frame == Renderer::GetFrameIndex() && offset < Written)
            {
                PIL_CORE_ERROR("Vulkan dynamic buffer writes must append during a frame");
                return;
            }
            Frame = Renderer::GetFrameIndex();
            Written = offset + size;
        }
        write(Offset());
    }

    void Vertices::SetData(const void* data, uint32_t size, uint32_t offset)
    {
        if (Dynamic)
            Data.Write(data, size, offset);
        else
            PIL_CORE_ERROR("Cannot update an immutable vertex buffer");
    }

    Image::Image(Device& gpu, Extent2D size, VkFormat format, VkImageUsageFlags usage, VkSampler sampler, uint32_t levels, uint32_t samples)
        : GPU(gpu), Format(format), Extent(size), Levels(levels), Sampler(sampler),
          Layout(usage & VK_IMAGE_USAGE_SAMPLED_BIT ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL :
                                                      VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL)
    {
        const VkImageAspectFlags aspect = AspectOf(format);
        VkImageCreateInfo info{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = format;
        info.extent = { size.Width, size.Height, 1 };
        info.mipLevels = Levels;
        info.arrayLayers = 1;
        info.samples = static_cast<VkSampleCountFlagBits>(samples);
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = usage;
        if (Levels > 1)
            info.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT; // Each level is shrunk from the one above.
        VmaAllocationCreateInfo alloc{};
        alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        Check(vmaCreateImage(GPU.Allocator, &info, &alloc, &Handle, &Allocation, nullptr), "vmaCreateImage");
        try
        {
            View = ShaderView = CreateView(GPU, Handle, format, aspect);
            if (aspect & VK_IMAGE_ASPECT_STENCIL_BIT)
                ShaderView = CreateView(GPU, Handle, format, VK_IMAGE_ASPECT_DEPTH_BIT);
            Transition(GPU.UploadCommands(), Handle, aspect, VK_IMAGE_LAYOUT_UNDEFINED, Layout);
        }
        catch (...)
        {
            if (ShaderView != View)
                vkDestroyImageView(GPU.Handle, ShaderView, nullptr);
            vkDestroyImageView(GPU.Handle, View, nullptr);
            vmaDestroyImage(GPU.Allocator, Handle, Allocation);
            throw;
        }
    }

    Image::~Image()
    {
        GPU.Retire([gpu = &GPU, image = Handle, allocation = Allocation, view = View, shaderView = ShaderView] {
            gpu->RemoveImGuiTexture(view);
            if (shaderView != view)
                vkDestroyImageView(gpu->Handle, shaderView, nullptr);
            vkDestroyImageView(gpu->Handle, view, nullptr);
            vmaDestroyImage(gpu->Allocator, image, allocation);
        });
    }

    static VkFormat FormatOf(TextureFormat format)
    {
        switch (format)
        {
            case TextureFormat::BC4: return VK_FORMAT_BC4_UNORM_BLOCK;
            case TextureFormat::BC5: return VK_FORMAT_BC5_UNORM_BLOCK;
            case TextureFormat::BC7: return VK_FORMAT_BC7_UNORM_BLOCK;
            default: return VK_FORMAT_R8G8B8A8_UNORM;
        }
    }

    static std::unique_ptr<Image> CreateTextureImage(Device& gpu, Extent2D size, VkFormat format, VkSampler sampler, uint32_t levels)
    {
        return std::make_unique<Image>(gpu, size, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, sampler, levels);
    }

    SampledImage::SampledImage(Device& gpu, Extent2D size, const TextureSettings& settings, TextureFormat format)
        : Data(CreateTextureImage(gpu, size, FormatOf(format), gpu.GetSampler(settings),
                                  settings.Mipmaps ? MipLevelCount(size.Width, size.Height) : 1)) {}

    const Image& SampledImage::ForRead() const
    {
        if (Renderer::IsFrameActive())
            LastBoundFrame = Renderer::GetFrameIndex();
        return *Data;
    }

    void SampledImage::SetData(const void* data, uint32_t size)
    {
        if (!data || Data->Format != VK_FORMAT_R8G8B8A8_UNORM || size != static_cast<uint64_t>(GetWidth()) * GetHeight() * 4)
        {
            PIL_CORE_ERROR("Texture2D::SetData requires an RGBA8 texture and its complete image");
            return;
        }
        // Transfers run before the frame's draws. Preserve an earlier binding in
        // this same frame by giving the replacement pixels a new image.
        if (Renderer::IsFrameActive() && LastBoundFrame == Renderer::GetFrameIndex())
        {
            Data = CreateTextureImage(Data->GPU, Data->Extent, Data->Format, Data->Sampler, Data->Levels);
            LastBoundFrame = 0;
        }
        auto src = Data->GPU.Stage(data, size);
        auto cmd = Data->GPU.UploadCommands();
        Transition(cmd, Data->Handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy copy{};
        copy.bufferOffset = src.Offset;
        copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        copy.imageExtent = { GetWidth(), GetHeight(), 1 };
        vkCmdCopyBufferToImage(cmd, src.Source, Data->Handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

        auto width = static_cast<int32_t>(GetWidth()), height = static_cast<int32_t>(GetHeight());
        for (uint32_t level = 1; level < Data->Levels; ++level)
        {
            Transition(cmd, Data->Handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, level - 1, 1);
            VkImageBlit blit{};
            blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1 };
            blit.srcOffsets[1] = { width, height, 1 };
            width = std::max(width / 2, 1);
            height = std::max(height / 2, 1);
            blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 };
            blit.dstOffsets[1] = { width, height, 1 };
            vkCmdBlitImage(cmd, Data->Handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, Data->Handle,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
        }
        const uint32_t last = Data->Levels - 1;
        Transitions toRead;
        if (last)
            toRead.Add(Data->Handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, last);
        toRead.Add(Data->Handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, last, 1);
        toRead.Record(cmd);
    }

    void SampledImage::SetLevels(const std::vector<std::vector<uint8_t>>& levels)
    {
        auto cmd = Data->GPU.UploadCommands();
        Transition(cmd, Data->Handle, VK_IMAGE_ASPECT_COLOR_BIT, Data->Layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        for (uint32_t level = 0; level < Data->Levels; ++level)
        {
            const auto src = Data->GPU.Stage(levels[level].data(), static_cast<uint32_t>(levels[level].size()));
            VkBufferImageCopy copy{};
            copy.bufferOffset = src.Offset;
            copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 };
            copy.imageExtent = { std::max(GetWidth() >> level, 1u), std::max(GetHeight() >> level, 1u), 1 };
            vkCmdCopyBufferToImage(cmd, src.Source, Data->Handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        }
        Transition(cmd, Data->Handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, Data->Layout);
    }

    Target::Target(Device& device, const FramebufferSpecification& spec) : GPU(device), Spec(spec)
    {
        Resize(spec.Width, spec.Height);
    }

    void Target::Resize(uint32_t width, uint32_t height)
    {
        if (!width || !height || width > MaxSize || height > MaxSize ||
            ((Color || Depth) && width == Spec.Width && height == Spec.Height))
            return;

        Extent2D size{ width, height };
        std::unique_ptr<Image> color, depth;
        if (Spec.Attachments.Color != RenderFormat::None)
            color = std::make_unique<Image>(GPU, size, GPU.FormatOf(Spec.Attachments.Color),
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                GPU.GetTargetSampler(VK_FILTER_LINEAR), 1, Spec.Attachments.Samples);
        if (Spec.Attachments.DepthStencil != RenderFormat::None)
            depth = std::make_unique<Image>(GPU, size, GPU.FormatOf(Spec.Attachments.DepthStencil),
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, GPU.GetTargetSampler(VK_FILTER_NEAREST),
                1, Spec.Attachments.Samples);
        Color = std::move(color);
        Depth = std::move(depth);
        m_DepthReadable = false;
        Spec.Width = width;
        Spec.Height = height;
    }

    std::shared_ptr<VertexBuffer> Device::CreateVertexBuffer(const void* vertices, uint32_t size)
    {
        return size && vertices ? std::make_shared<Vertices>(*this, size, vertices) : nullptr;
    }

    std::shared_ptr<VertexBuffer> Device::CreateVertexBuffer(uint32_t size)
    {
        return size ? std::make_shared<Vertices>(*this, size, nullptr) : nullptr;
    }

    std::shared_ptr<IndexBuffer> Device::CreateIndexBuffer(const uint32_t* indices, uint32_t count)
    {
        return indices && count && count <= UINT32_MAX / 4 ? std::make_shared<Indices>(*this, count, 4, indices) : nullptr;
    }

    std::shared_ptr<IndexBuffer> Device::CreateIndexBuffer(const uint16_t* indices, uint32_t count)
    {
        return indices && count && count <= UINT32_MAX / 2 ? std::make_shared<Indices>(*this, count, 2, indices) : nullptr;
    }

    std::shared_ptr<UniformBuffer> Device::CreateUniformBuffer(uint32_t size)
    {
        return size ? std::make_shared<Uniforms>(*this, size) : nullptr;
    }

    std::shared_ptr<StorageBuffer> Device::CreateStorageBuffer(uint32_t size)
    {
        return size ? std::make_shared<Storage>(*this, size) : nullptr;
    }

    std::shared_ptr<Texture2D> Device::CreateTexture2D(uint32_t width, uint32_t height, const TextureSettings& settings)
    {
        if (!width || !height || width > 8192 || height > 8192)
            return nullptr;
        return std::make_shared<SampledImage>(*this, Extent2D{ width, height }, settings);
    }

    std::shared_ptr<Texture2D> Device::CreateTextureImpl(const TextureImage& image, const TextureSettings& settings)
    {
        auto texture = std::make_shared<SampledImage>(*this, Extent2D{ image.Width, image.Height }, settings, image.Format);
        texture->SetLevels(image.Levels);
        return texture;
    }

    std::shared_ptr<Framebuffer> Device::CreateFramebufferImpl(const FramebufferSpecification& spec)
    {
        return std::make_shared<Target>(*this, spec);
    }

}
