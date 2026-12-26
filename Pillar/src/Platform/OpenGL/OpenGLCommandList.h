#pragma once

#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Pipeline.h"

#include <array>
#include <cstdint>

namespace Pillar {

    class OpenGLGraphicsDevice;
    class OpenGLPipeline;

    // Immediate-mode OpenGL implementation of CommandList.
    class OpenGLCommandList : public CommandList
    {
    public:
        explicit OpenGLCommandList(OpenGLGraphicsDevice& device);

        void SetScissor(int32_t x, int32_t y, uint32_t width, uint32_t height) override;
        void ResetScissor() override;

        void SetStencilReference(uint32_t reference) override;
        void ClearStencil(uint32_t value = 0) override;
        void ClearDepth(float value) override;

        void BindIndexBuffer(const IndexBuffer& buffer) override;

    private:
        struct TextureState
        {
            int32_t Texture = 0;
            int32_t Sampler = 0;
        };

        struct UniformState
        {
            int32_t Buffer = 0;
            int64_t Offset = 0;
            int64_t Size = 0;
        };

        struct StateSnapshot
        {
            int32_t Framebuffer = 0;
            std::array<int32_t, 4> Viewport{};
            std::array<int32_t, 4> ScissorBox{};
            bool BlendEnabled = false;
            bool DepthTestEnabled = false;
            bool ScissorEnabled = false;
            bool StencilEnabled = false;
            bool CullEnabled = false;
            bool DepthBiasEnabled = false;
            float DepthBiasSlope = 0.0f;
            float DepthBiasUnits = 0.0f;

            int32_t BlendSrcRGB = 0;
            int32_t BlendDstRGB = 0;
            int32_t BlendSrcAlpha = 0;
            int32_t BlendDstAlpha = 0;
            int32_t BlendEqRGB = 0;
            int32_t BlendEqAlpha = 0;
            std::array<uint8_t, 4> ColorMask{ 1, 1, 1, 1 };

            uint8_t DepthWriteMask = 1;
            int32_t DepthFunc = 0;
            int32_t CullFaceMode = 0;

            int32_t StencilFunc = 0;
            int32_t StencilRef = 0;
            int32_t StencilValueMask = 0;
            int32_t StencilWriteMask = 0;
            int32_t StencilFail = 0;
            int32_t StencilPassDepthFail = 0;
            int32_t StencilPassDepthPass = 0;

            int32_t CurrentProgram = 0;
            int32_t VertexArrayBinding = 0;
            int32_t ArrayBufferBinding = 0;
            int32_t ElementArrayBufferBinding = 0;

            int32_t ActiveTexture = 0;
            int32_t UniformBuffer = 0;
            std::vector<TextureState> Textures;
            std::vector<UniformState> Uniforms;
        };

        void BeginRecording() override;
        void EndRecording() override;
        void BeginPass(const RenderPassInfo& info) override;
        void EndPass() override;
        bool ApplyPipeline(const Pipeline& pipeline) override;
        bool ApplyDescriptors(uint32_t set, const DescriptorSet& descriptors) override;
        void ApplyPushConstants(const void* data, uint32_t size) override;
        void ApplyVertexBuffer(const VertexBuffer& buffer, uint32_t slot) override;
        void SaveTextureUnit(uint32_t unit);
        void SaveUniformBinding(uint32_t slot);
        void CaptureState();
        void RestoreState() const;
        void PrepareDraw();
        void WriteTimestamp(uint32_t index) override;
        void CopyPixels(const Framebuffer& source, uint32_t x, uint32_t y, std::shared_ptr<PixelReadback> result) override;
        void DrawImpl(uint32_t vertexCount, uint32_t firstVertex) override;
        void DrawIndexedImpl(uint32_t indexCount, uint32_t firstIndex, int32_t vertexOffset,
                             uint32_t instanceCount, uint32_t firstInstance) override;

        struct VertexSource
        {
            uint32_t Buffer = 0;
            uint32_t Offset = 0;
        };

        OpenGLGraphicsDevice& m_OpenGL;
        // With RendererOptions::StateCache off, the state from before the list, put back after it.
        bool m_KeepsState = false;
        StateSnapshot m_Saved;

        const OpenGLPipeline* m_Pipeline = nullptr;
        AttachmentFormats m_PassFormats;
        uint32_t m_StencilReference = 0;
        std::array<VertexSource, PipelineSpecification::MaxVertexBuffers> m_VertexSources{};
        uint32_t m_IndexBufferID = 0;
        uint32_t m_PassFramebufferID = 0;
        bool m_DiscardDepth = false;
        uint32_t m_IndexSize = 4;
    };

}
