#pragma once

#include "VulkanDescriptorCache.h"
#include "VulkanPipelineCache.h"
#include <vulkan/vulkan.h>
#include "Pillar/Renderer/GraphicsDevice.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <vector>

struct VmaAllocator_T;
struct VmaAllocation_T;

namespace Pillar {
    class ImGuiRendererBackend;
    struct PixelReadback;
}

namespace Pillar::VK {

    inline void Check(VkResult result, const char* operation)
    {
        if (result != VK_SUCCESS)
            throw std::runtime_error(std::string(operation) + " failed (VkResult " + std::to_string(result) + ")");
    }

    inline constexpr uint32_t FramesInFlight = 2;

    class Device;
    class RayMeshes;
    struct Buffer;
    struct Image;

    struct UploadSlice
    {
        VkBuffer Source;
        VkDeviceSize Offset;
    };

    // The most precise formats a GPU can draw depth into, or VK_FORMAT_UNDEFINED if there are none.
    // No single depth-stencil format exists everywhere: AMD's Windows driver has no 24-bit one.
    struct DepthFormats
    {
        VkFormat Depth;
        VkFormat DepthStencil;
    };
    DepthFormats ChooseDepthFormats(const std::function<bool(VkFormat)>& supported);

    struct MemoryStats
    {
        uint32_t Blocks;
        uint32_t Allocations;
    };
    std::unique_ptr<ImGuiRendererBackend> CreateImGui(Window& window);

    class WindowChain final : public Swapchain
    {
    public:
        WindowChain(Device& device, Window& window);
        ~WindowChain() override;
        FrameResult Acquire() override;
        FrameResult Present() override;
        PresentMode GetPresentMode() const override;
        Extent2D GetExtent() const override { return Extent; }
        AttachmentFormats GetFormats() const override { return WindowAttachmentFormats; }
        void Abort();

        VkFormat Format = VK_FORMAT_UNDEFINED;
        std::array<VkSemaphore, FramesInFlight> Available{};
        std::vector<VkSemaphore> Finished;
        std::vector<VkImage> Images;
        std::vector<VkImageView> Views;
        std::vector<std::unique_ptr<Image>> Depth;
        uint32_t Index = 0;
        bool Acquired = false;
        bool FirstPass = true;
        uint32_t MinImages = 2;

    private:
        bool Rebuild();
        void Release();
        Device& GPU;
        Window& Host;
        VkSwapchainKHR Handle = VK_NULL_HANDLE;
        VkColorSpaceKHR ColorSpace{};
        Extent2D Extent;
        VkPresentModeKHR Mode = VK_PRESENT_MODE_FIFO_KHR;
        // The settings that Mode was chosen for.
        bool VSync = false;
        bool Uncapped = false;
        bool Dirty = true;
    };

    class Device final : public GraphicsDevice
    {
    public:
        explicit Device(Window& window);
        ~Device() override;

        RendererAPI GetAPI() const override { return RendererAPI::Vulkan; }
        const std::string& GetAdapterName() const override { return AdapterName; }
        Swapchain& GetSwapchain() override { return *Chain; }
        bool BeginFrame() override;
        bool EndFrame() override;
        void AbortFrame() override;
        void WaitIdle() override;
        bool PollTimestamps(GpuTimestamps& result) override;

        VideoMemory QueryVideoMemory() const override;
        bool SupportsVertexType(ShaderDataType type) const override
        {
            return type != ShaderDataType::Packed10_10_10_2 || PackedNormals;
        }
        bool SupportsTextureFormat(TextureFormat format) const override
        {
            return format == TextureFormat::RGBA8 || CompressedTextures;
        }
        std::shared_ptr<VertexBuffer> CreateVertexBuffer(const void* vertices, uint32_t size) override;
        std::shared_ptr<VertexBuffer> CreateVertexBuffer(uint32_t size) override;
        std::shared_ptr<IndexBuffer> CreateIndexBuffer(const uint32_t* indices, uint32_t count) override;
        std::shared_ptr<IndexBuffer> CreateIndexBuffer(const uint16_t* indices, uint32_t count) override;
        std::shared_ptr<UniformBuffer> CreateUniformBuffer(uint32_t size) override;
        std::shared_ptr<StorageBuffer> CreateStorageBuffer(uint32_t size) override;
        std::shared_ptr<Texture2D> CreateTexture2D(uint32_t width, uint32_t height, const TextureSettings& settings) override;
        std::shared_ptr<Shader> CreateShader(const ShaderText& text) override;
        bool SupportsTessellation() const override { return Tessellation; }
        bool SupportsRays() const override { return RayTracing; }
        std::shared_ptr<RayScene> CreateRayScene() override;
        std::unique_ptr<CommandList> CreateCommandList() override;

        uint32_t FrameIndex() const { return Current; }
        VkFormat FormatOf(RenderFormat format) const;
        // One sampler per distinct combination, kept until shutdown.
        VkSampler GetSampler(const TextureSettings& settings);
        // For images that passes draw into: one level, clamped at the edges.
        VkSampler GetTargetSampler(VkFilter filter);
        // See DescriptorWrite::ShadowMap.
        VkSampler GetCompareSampler();
        void WriteTimestamp(VkCommandBuffer commands, uint32_t index);
        MemoryStats GetMemoryStats() const;
        VkCommandBuffer UploadCommands();
        UploadSlice Stage(const void* data, uint32_t size);
        void WaitForFrames();
        VkCommandBuffer Commands();
        // Identifies a buffer or image for as long as the device lives. Never repeats.
        uint64_t NewResourceId() { return ++LastResourceId; }
        void Retire(std::function<void()> destroy);
        // Moves what the frame being recorded writes into the buffer to the result, once it is done.
        void ReadAfterFrame(std::unique_ptr<Buffer> memory, std::shared_ptr<PixelReadback> result);
        uintptr_t ImGuiTexture(VkImageView view);
        void RemoveImGuiTexture(VkImageView view);

        VmaAllocator_T* Allocator{};
        VkInstance Instance{};
        VkSurfaceKHR Surface{};
        VkPhysicalDevice Physical{};
        VkPhysicalDeviceLimits Limits{};
        VkDevice Handle{};
        uint32_t Family{};
        VkQueue Queue{};
        bool PackedNormals = false; // Signed 10-10-10-2 vertex data is optional in Vulkan.
        bool MemoryBudget = false; // The driver knows how much memory programs use.
        bool Tessellation = false; // As are shaders that cut triangles into smaller ones.
        bool RayTracing = false; // And shaders that ask what lies between two places.
        VkDeviceSize RayScratchAlignment = 256;
        std::unique_ptr<RayMeshes> RayParts; // Null without RayTracing
        PFN_vkDestroyAccelerationStructureKHR RayDelete{};
        bool CompressedTextures = false; // So are BC4, BC5 and BC7, all three together.
        PipelineCache Pipelines;
        DescriptorCache Descriptors{ *this };
        // Frames handed to the GPU. While one is recorded, all but the last FramesInFlight are done.
        uint64_t Submissions = 0;
        std::unique_ptr<WindowChain> Chain;
        std::function<void()> AfterSubmit;
        uint32_t ShadersCompiled = 0; // For tests: those that the build had not compiled.
        bool ImGuiActive = false;
        std::unordered_map<VkImageView, VkDescriptorSet> GuiTextures;
        static inline std::atomic_uint ValidationErrors{0};

    private:
        void Initialize(Window& window);
        void Destroy();
        void CreateAllocator();
        void DestroyAllocator();
        VkCommandBuffer FinishUploads();
        bool Submit(CommandList& commands) override;
        std::shared_ptr<Pipeline> CreatePipelineImpl(const PipelineSpecification& spec) override;
        std::shared_ptr<Framebuffer> CreateFramebufferImpl(const FramebufferSpecification& spec) override;
        std::shared_ptr<Texture2D> CreateTextureImpl(const TextureImage& image, const TextureSettings& settings) override;

        VkDebugUtilsMessengerEXT Debug{};
        struct PixelRead
        {
            std::unique_ptr<Buffer> Memory;
            std::shared_ptr<PixelReadback> Result;
        };
        struct Frame
        {
            VkCommandPool Pool{};
            VkFence Fence{};
            bool Pending = false;
            std::vector<VkCommandBuffer> Commands;
            size_t NextCommand = 0;
            std::vector<std::function<void()>> Retired;
            std::vector<PixelRead> PixelReads;
            VkQueryPool Timestamps{};
            uint32_t TimestampCount = 0; // In the frame being recorded.
            // The submitted frame whose timestamps are still unread, or 0.
            uint64_t TimedFrame = 0;
            uint32_t TimedCount = 0;
        };
        void Complete(Frame& frame);
        void Finish(Frame& frame);

        std::array<Frame, FramesInFlight> Frames;
        uint32_t Current = 0;
        uint64_t LastResourceId = 0;
        bool Recording = false;
        std::vector<VkCommandBuffer> Submitted;
        std::vector<std::function<void()>> PendingRetired;
        std::vector<PixelRead> PendingPixelReads;

        // Uploads can be recorded before BeginFrame, even while both slots are busy.
        VkCommandPool UploadPool{};
        std::map<std::tuple<TextureFilter, bool, uint32_t>, VkSampler> Samplers;
        std::map<VkFilter, VkSampler> TargetSamplers;
        VkSampler CompareSampler{};
        bool Anisotropy = false;
        DepthFormats Depths{};
        std::string AdapterName;
        uint32_t TimestampBits = 0;
        VkCommandBuffer Upload{};
        std::unique_ptr<Buffer> Page;
        uint32_t PageUsed = 0;
    };

}
