#pragma once

#include "Pillar/Renderer/GraphicsDevice.h"
#include "Platform/OpenGL/OpenGLDynamicBuffer.h"
#include "Platform/OpenGL/OpenGLSwapchain.h"
#include "Platform/OpenGL/OpenGLTimestamps.h"
#include "Platform/OpenGL/OpenGLPixelReads.h"

#include <array>
#include <cstdint>

namespace Pillar {

    class OpenGLGraphicsDevice final : public GraphicsDevice
    {
    public:
        // How many frames the CPU can be ahead of the GPU, including the one being recorded.
        static constexpr uint32_t FramesInFlight = 2;

        explicit OpenGLGraphicsDevice(Window& window);
        ~OpenGLGraphicsDevice() override;

        RendererAPI GetAPI() const override { return RendererAPI::OpenGL; }
        const std::string& GetAdapterName() const override { return m_AdapterName; }
        Swapchain& GetSwapchain() override { return m_Swapchain; }
        bool BeginFrame() override;
        bool EndFrame() override;
        // The default framebuffer has no acquired image to release.
        void AbortFrame() override;
        void WaitIdle() override;
        bool PollTimestamps(GpuTimestamps& result) override { return m_Timestamps.Poll(result); }
        VideoMemory QueryVideoMemory() const override;
        void WriteTimestamp(uint32_t index) { m_Timestamps.Write(index); }
        OpenGLPixelReads& GetPixelReads() { return m_PixelReads; }
        // The part of every dynamic buffer that belongs to the current frame.
        uint32_t GetFramePart() const { return m_FramePart; }
        // Makes a depth texture answer comparisons, see DescriptorWrite::ShadowMap.
        uint32_t GetCompareSampler();
        // Gives the following draws their push constants.
        void BindPushConstants(const void* data, uint32_t size);

        std::shared_ptr<VertexBuffer> CreateVertexBuffer(const void* vertices, uint32_t size) override;
        std::shared_ptr<VertexBuffer> CreateVertexBuffer(uint32_t size) override;
        std::shared_ptr<IndexBuffer> CreateIndexBuffer(const uint32_t* indices, uint32_t count) override;
        std::shared_ptr<IndexBuffer> CreateIndexBuffer(const uint16_t* indices, uint32_t count) override;
        std::shared_ptr<UniformBuffer> CreateUniformBuffer(uint32_t size) override;
        std::shared_ptr<StorageBuffer> CreateStorageBuffer(uint32_t size) override;
        std::shared_ptr<Texture2D> CreateTexture2D(uint32_t width, uint32_t height, const TextureSettings& settings) override;
        std::shared_ptr<Shader> CreateShader(const std::string& vertexSrc, const std::string& fragmentSrc) override;
        std::unique_ptr<CommandList> CreateCommandList() override;

    private:
        OpenGLSwapchain m_Swapchain;
        // These need the context that the swapchain activates.
        OpenGLTimestamps m_Timestamps;
        OpenGLPixelReads m_PixelReads;
        std::string m_AdapterName;

        void MarkFrameEnd();
        uint32_t m_FramePart = 0;
        std::array<__GLsync*, FramesInFlight> m_FrameEnds{};
        // Every set of push constants in a frame has its own place, one after the other.
        std::unique_ptr<OpenGLDynamicBuffer> m_PushConstants;
        uint32_t m_PushConstantsUsed = 0;
        // Holds one set at a time, without RendererOptions::MappedBuffers.
        uint32_t m_OnePushConstants = 0;
        uint32_t m_CompareSampler = 0;

        // OpenGL already issued this list in order during recording.
        bool Submit(CommandList&) override { return true; }
        std::shared_ptr<Pipeline> CreatePipelineImpl(const PipelineSpecification& spec) override;
        std::shared_ptr<Framebuffer> CreateFramebufferImpl(const FramebufferSpecification& spec) override;
        std::shared_ptr<Texture2D> CreateTextureImpl(const TextureImage& image, const TextureSettings& settings) override;
    };

}
