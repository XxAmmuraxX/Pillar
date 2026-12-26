#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/DescriptorSet.h"
#include "Pillar/Renderer/Shader.h"
#include "Pillar/Renderer/Texture.h"
#include "Pillar/Renderer/Swapchain.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Pillar {

    class Window;
    class CommandList;
    class Framebuffer;
    class IndexBuffer;
    class Pipeline;
    class RayScene;
    class Texture2D;
    class UniformBuffer;
    class StorageBuffer;
    class VertexBuffer;
    struct FramebufferSpecification;
    struct PipelineSpecification;

    enum class RendererAPI
    {
        None = 0,
        OpenGL = 1,
        Vulkan = 2
    };

    // GPU clock readings from one finished frame, in milliseconds since its first one.
    struct GpuTimestamps
    {
        uint64_t Frame = 0;
        std::vector<double> Milliseconds;
    };

    // The GPU's own memory, in bytes. On GPUs without any it is the part of the computer's memory
    // that they use. Zero means unknown.
    struct VideoMemory
    {
        uint64_t Used = 0;   // Vulkan: by this program. OpenGL: by all programs.
        uint64_t Budget = 0; // How far Used can grow before things get slow or fail.
    };

    // Renderer owns one device. The static resource factories delegate to it.
    // Asset path resolution, image decoding and shader file IO stay above the device.
    class PIL_API GraphicsDevice
    {
    public:
        static constexpr RendererAPI DefaultAPI = RendererAPI::OpenGL;
        // What PILLAR_RENDERER asks for: Vulkan if it is "vulkan", otherwise DefaultAPI.
        static RendererAPI GetLaunchAPI();
        static std::unique_ptr<GraphicsDevice> Create(Window& window);
        // Reports compiled backends. Runtime support also depends on the driver.
        static bool IsBackendBuilt(RendererAPI api);
        // True when PILLAR_GPU=integrated asks for the power-saving GPU. The default is the fastest.
        static bool PrefersIntegratedGpu();

        virtual ~GraphicsDevice() = default;
        virtual RendererAPI GetAPI() const = 0;
        // Name of the GPU doing the work, as the driver reports it.
        virtual const std::string& GetAdapterName() const = 0;
        virtual Swapchain& GetSwapchain() = 0;

        // Prepare the frame slot before acquisition, including for offscreen-only frames.
        virtual bool BeginFrame() = 0;
        // Finalize queued work before presentation. Abort releases any acquired image.
        virtual bool EndFrame() = 0;
        virtual void AbortFrame() = 0;
        virtual void WaitIdle() = 0;

        // Timestamps a frame can record, two per render pass.
        static constexpr uint32_t MaxTimestamps = 256;
        // Returns the next finished frame's timestamps, oldest first. Never waits for the GPU.
        virtual bool PollTimestamps(GpuTimestamps& result) = 0;

        // Asks the driver, so not for every frame. OpenGL only knows the answer on NVIDIA GPUs.
        virtual VideoMemory QueryVideoMemory() const = 0;

        // Every type works everywhere except Packed10_10_10_2, which some Vulkan devices cannot
        // read. Normalized Byte4 holds the same values in the same space with less precision.
        virtual bool SupportsVertexType(ShaderDataType) const { return true; }

        // Vulkan GPUs need not support the compressed formats, though every desktop GPU does.
        virtual bool SupportsTextureFormat(TextureFormat) const { return true; }

        // Initial data is copied during creation. Sizes are bytes except for index count.
        virtual std::shared_ptr<VertexBuffer> CreateVertexBuffer(const void* vertices, uint32_t size) = 0;
        virtual std::shared_ptr<VertexBuffer> CreateVertexBuffer(uint32_t size) = 0;
        virtual std::shared_ptr<IndexBuffer> CreateIndexBuffer(const uint32_t* indices, uint32_t count) = 0;
        virtual std::shared_ptr<IndexBuffer> CreateIndexBuffer(const uint16_t* indices, uint32_t count) = 0;
        virtual std::shared_ptr<UniformBuffer> CreateUniformBuffer(uint32_t size) = 0;
        virtual std::shared_ptr<StorageBuffer> CreateStorageBuffer(uint32_t size) = 0;
        virtual std::shared_ptr<Texture2D> CreateTexture2D(uint32_t width, uint32_t height, const TextureSettings& settings) = 0;
        virtual std::shared_ptr<Shader> CreateShader(const ShaderText& text) = 0;
        std::shared_ptr<Shader> CreateShader(const std::string& vertexSrc, const std::string& fragmentSrc) { return CreateShader(ShaderText{ vertexSrc, {}, {}, fragmentSrc }); }
        // Whether shaders can cut triangles into smaller ones (ShaderStage::Control)
        virtual bool SupportsTessellation() const { return true; }
        // Null if shaders can't ask what lies between two places (see RayScene).
        virtual bool SupportsRays() const { return false; }
        virtual std::shared_ptr<RayScene> CreateRayScene() { return nullptr; }
        virtual std::unique_ptr<CommandList> CreateCommandList() = 0;

        // Applies common validation. See Texture2D::Create.
        std::shared_ptr<Texture2D> CreateTexture2D(const TextureImage& image, const TextureSettings& settings);

        // Device-independent snapshots. Backends materialize native descriptors at bind time.
        std::shared_ptr<const DescriptorSet> CreateDescriptorSet(const DescriptorSetLayout& layout,
                                                                 std::vector<DescriptorWrite> writes);

        // Apply common validation even when callers use the device directly.
        std::shared_ptr<Pipeline> CreatePipeline(const PipelineSpecification& spec);
        std::shared_ptr<Framebuffer> CreateFramebuffer(const FramebufferSpecification& spec);

    private:
        friend class Renderer;
        // Renderer validates ownership and recording state. Consume or retain the
        // native work in order before returning. The caller can reuse the list.
        virtual bool Submit(CommandList& commands) = 0;
        virtual std::shared_ptr<Pipeline> CreatePipelineImpl(const PipelineSpecification& spec) = 0;
        virtual std::shared_ptr<Framebuffer> CreateFramebufferImpl(const FramebufferSpecification& spec) = 0;
        // The image is valid, and settings.Mipmaps says whether it has all levels or one.
        virtual std::shared_ptr<Texture2D> CreateTextureImpl(const TextureImage& image, const TextureSettings& settings) = 0;
    };

}
