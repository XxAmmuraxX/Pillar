#pragma once

#include "VulkanDevice.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/StorageBuffer.h"
#include "Pillar/Renderer/UniformBuffer.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Texture.h"
#include <cstdint>

namespace Pillar::VK {

    VkImageAspectFlags AspectOf(VkFormat format);
    VkImageView CreateView(Device& gpu, VkImage image, VkFormat format, VkImageAspectFlags aspect);

    // Collects layout changes, to make them with one barrier.
    class Transitions
    {
    public:
        // Makes work that uses the image in its new layout wait for work that used the old one.
        // Without keepContents the GPU may skip preserving pixels that are about to be cleared.
        // Changing the same levels again skips the layout in between.
        void Add(VkImage image, VkImageAspectFlags aspect, VkImageLayout before, VkImageLayout after,
                 uint32_t firstLevel = 0, uint32_t levels = VK_REMAINING_MIP_LEVELS, bool keepContents = true);
        void Record(VkCommandBuffer cmd);

    private:
        struct Change
        {
            VkImage Image;
            VkImageSubresourceRange Range;
            VkImageLayout Before, After;
            bool KeepContents;
        };
        std::vector<Change> Changes;
        std::vector<VkImageMemoryBarrier> Barriers;
    };

    void Transition(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect, VkImageLayout before, VkImageLayout after,
                    uint32_t firstLevel = 0, uint32_t levels = VK_REMAINING_MIP_LEVELS);

    struct Buffer
    {
        Device& GPU;
        const uint64_t Id = GPU.NewResourceId();
        VkBuffer Handle{};
        VmaAllocation_T* Allocation{};
        uint32_t Size;
        VkDeviceSize FrameStride = 0;
        VkDeviceSize Offset() const { return GPU.FrameIndex() * FrameStride; }
        uint64_t Frame = 0;
        uint32_t Written = 0;

        Buffer(Device& device, VkBufferUsageFlags usage, uint32_t size, const void* data = nullptr);
        // Nothing comes from the processor or goes to it.
        struct OnlyForGpu {};
        Buffer(Device& device, VkBufferUsageFlags usage, uint32_t size, OnlyForGpu);
        ~Buffer();
        void Write(const void* data, uint32_t size, uint32_t offset);
        void Read(void* data, uint32_t size) const;
        // Where shaders and rays find it. Only if the device supports rays.
        VkDeviceAddress GetAddress() const;
        Buffer(const Buffer&) = delete;
        Buffer& operator=(const Buffer&) = delete;
    };

    class Vertices final : public VertexBuffer
    {
    public:
        Vertices(Device& gpu, uint32_t size, const void* data)
            : Data(gpu, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, size, data), Dynamic(!data) {}
        uint32_t GetSize() const override { return Data.Size; }
        bool IsDynamic() const override { return Dynamic; }
        void SetData(const void* data, uint32_t size, uint32_t offset) override;
        Buffer Data;
        bool Dynamic;
    };

    class Indices final : public IndexBuffer
    {
    public:
        Indices(Device& gpu, uint32_t count, uint32_t indexSize, const void* data)
            : Data(gpu, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, count * indexSize, data), IndexSize(indexSize) {}
        uint32_t GetCount() const override { return Data.Size / IndexSize; }
        uint32_t GetIndexSize() const override { return IndexSize; }
        Buffer Data;
        uint32_t IndexSize;
    };

    class Uniforms final : public UniformBuffer
    {
    public:
        Uniforms(Device& gpu, uint32_t size) : Data(gpu, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, size) {}
        void SetData(const void* data, uint32_t size, uint32_t offset) override { Data.Write(data, size, offset); }
        uint32_t GetSize() const override { return Data.Size; }
        Buffer Data;
    };

    class Storage final : public StorageBuffer
    {
    public:
        Storage(Device& gpu, uint32_t size) : Data(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, size) {}
        void SetData(const void* data, uint32_t size, uint32_t offset) override { Data.Write(data, size, offset); }
        uint32_t GetSize() const override { return Data.Size; }
        Buffer Data;
    };

    struct Image
    {
        Device& GPU;
        const uint64_t Id = GPU.NewResourceId();
        VkImage Handle{};
        VmaAllocation_T* Allocation{};
        VkImageView View{};
        VkImageView ShaderView{}; // View without stencil, which shaders cannot read.
        VkFormat Format;
        Extent2D Extent;
        uint32_t Levels;
        VkSampler Sampler; // Used wherever a shader reads this image. Null if none does.
        VkImageLayout Layout; // Between passes and uploads.
        Image(Device& device, Extent2D extent, VkFormat format, VkImageUsageFlags usage, VkSampler sampler, uint32_t levels = 1,
              uint32_t samples = 1);
        ~Image();
        Image(const Image&) = delete;
        Image& operator=(const Image&) = delete;
    };

    class SampledImage final : public Texture2D
    {
    public:
        SampledImage(Device& gpu, Extent2D size, const TextureSettings& settings, TextureFormat format = TextureFormat::RGBA8);
        uint32_t GetWidth() const override { return Data->Extent.Width; }
        uint32_t GetHeight() const override { return Data->Extent.Height; }
        uintptr_t GetImGuiTextureID() const override { return Data->GPU.ImGuiTexture(ForRead().View); }
        void SetData(const void* data, uint32_t size) override;
        // Fills a new texture that nothing has drawn yet.
        void SetLevels(const std::vector<std::vector<uint8_t>>& levels);
        const Image& ForRead() const;

    private:
        std::unique_ptr<Image> Data;
        mutable uint64_t LastBoundFrame = 0;
    };

    class Target final : public Framebuffer
    {
    public:
        Target(Device& device, const FramebufferSpecification& spec);
        void Resize(uint32_t width, uint32_t height) override;
        uintptr_t GetColorAttachmentImGuiTextureID() const override { return Color && Spec.Attachments.Samples == 1 ? GPU.ImGuiTexture(Color->View) : 0; }
        const FramebufferSpecification& GetSpecification() const override { return Spec; }
        uint32_t GetWidth() const override { return Spec.Width; }
        uint32_t GetHeight() const override { return Spec.Height; }

        std::unique_ptr<Image> Color, Depth;

    private:
        Device& GPU;
        FramebufferSpecification Spec;
    };

}
