#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/DescriptorSet.h"
#include "Pillar/Renderer/PixelReadback.h"
#include "Pillar/Renderer/RenderFormat.h"

#include <glm/glm.hpp>
#include <cstdint>
#include <memory>
#include <type_traits>

namespace Pillar {

    class GraphicsDevice;
    class Framebuffer;
    class Pipeline;
    class VertexBuffer;
    class IndexBuffer;
    enum class PrimitiveTopology;

    // Coordinate conventions shared by every backend:
    // - Clip space is X right, Y up, with reversed depth: 1 is nearest and 0 is farthest
    //   (see Projection.h). A backend whose native clip space differs (e.g. Vulkan's Y-down)
    //   flips it internally.
    // - Textures and render targets store row 0 at the bottom, so UV (0, 0) samples the
    //   bottom-left texel and scissor rectangles use a bottom-left origin.
    // - ImGui draws images top-down: show a framebuffer upright with uv0 = (0, 1), uv1 = (1, 0).
    struct RenderPassInfo
    {
        // At frame start, nullptr requests the window. In subsequent passes it
        // selects the frame's main target. The target supplies the pixel extent.
        Framebuffer* Target = nullptr;

        bool ClearColor = false;
        glm::vec4 ClearColorValue{ 0.0f, 0.0f, 0.0f, 1.0f };
        uint32_t ClearIntegerValue = 0; // Used instead when the colour format is R32UInt.
        bool ClearDepth = false;
        float ClearDepthValue = 0.0f; // Farthest: depth is reversed.
        bool ClearStencil = false;
        uint32_t ClearStencilValue = 0;

        // Set this if nothing after the pass needs its depth and stencil, which saves writing
        // them to memory. Their contents are lost: a later pass must clear both before using them,
        // and the depth cannot be sampled.
        bool DiscardDepth = false;

        // Labels the pass in FrameStats. Copied when the pass begins.
        const char* Name = "Pass";
    };

    // Records GPU work in explicit render passes using pre-baked pipelines.
    // Shaped after Vulkan command buffers so rendering code built on it ports
    // to explicit APIs; the OpenGL backend executes commands immediately.
    //
    // Usage:
    //   cmd->Begin();
    //   cmd->BeginRenderPass(pass);
    //   cmd->BindPipeline(*pipeline);        // after BeginRenderPass
    //   cmd->BindDescriptorSet(0, material); // if required by the layout
    //   cmd->BindVertexBuffer(*vbo);
    //   cmd->BindIndexBuffer(*ibo);
    //   cmd->SetPushConstants(params);
    //   cmd->DrawIndexed(6);
    //   cmd->EndRenderPass();
    //   cmd->End();
    //   Renderer::Submit(*cmd);
    class PIL_API CommandList
    {
    public:
        // Shaders declare push constants with `PIL_PUSH_CONSTANTS Name { ... };` (see ShaderSource.h).
        static constexpr uint32_t MaxPushConstantSize = PipelineLayout::MaxPushConstantSize;

        virtual ~CommandList() = default;

        // End closes recording. The owner submits the list through Renderer::Submit.
        bool Begin();
        void End();
        bool IsRecording() const { return m_Recording; }
        // What a pipeline bound in the current render pass must be made for.
        AttachmentFormats GetTargetFormats() const;

        void BeginRenderPass(const RenderPassInfo& info);
        void EndRenderPass();

        // Name work that is not a render pass, so that FrameStats shows how long it takes. It must be between passes.
        void BeginWork(const char* name);
        void EndWork();

        void BindPipeline(const Pipeline& pipeline);

        // Scissor rect in framebuffer pixels with a bottom-left origin.
        virtual void SetScissor(int32_t x, int32_t y, uint32_t width, uint32_t height) = 0;
        virtual void ResetScissor() = 0;

        virtual void SetStencilReference(uint32_t reference) = 0;
        // Clears the stencil attachment within the active scissor rect.
        virtual void ClearStencil(uint32_t value = 0) = 0;
        // The same for the depth.
        virtual void ClearDepth(float value = 0.0f) = 0;

        // The slot selects one of the pipeline's vertex layouts. Bindings survive pipeline changes.
        void BindVertexBuffer(const VertexBuffer& buffer, uint32_t slot = 0);
        virtual void BindIndexBuffer(const IndexBuffer& buffer) = 0;
        // Bind a complete set after the pipeline. A pipeline switch resets all sets.
        bool BindDescriptorSet(uint32_t set, const std::shared_ptr<const DescriptorSet>& descriptors);
        bool PushConstants(const void* data, uint32_t size);

        template<typename T>
        bool SetPushConstants(const T& data)
        {
            static_assert(std::is_trivially_copyable_v<T>, "Push constants must be trivially copyable");
            static_assert(sizeof(T) <= MaxPushConstantSize, "Push constants exceed MaxPushConstantSize");
            return PushConstants(&data, static_cast<uint32_t>(sizeof(T)));
        }

        void Draw(uint32_t vertexCount, uint32_t firstVertex = 0);
        // vertexOffset is added to every index before fetching vertices (Vulkan's vertexOffset).
        // Each instance reads its own entry of the per-instance vertex buffers, from firstInstance on.
        // Shaders should use that data, not gl_InstanceID or gl_InstanceIndex: only the Vulkan one
        // includes firstInstance.
        void DrawIndexed(uint32_t indexCount, uint32_t firstIndex = 0, int32_t vertexOffset = 0,
                         uint32_t instanceCount = 1, uint32_t firstInstance = 0);

        // Copies part of a framebuffer's colour to the CPU without waiting for the GPU. Call this
        // between passes, after the one that drew the pixels. The rectangle has a bottom-left origin
        // and must lie inside the framebuffer, which may be resized or destroyed right after this
        // call. Returns null on error.
        std::shared_ptr<const PixelReadback> ReadPixels(const Framebuffer& source, uint32_t x, uint32_t y,
                                                        uint32_t width = 1, uint32_t height = 1);

        static std::unique_ptr<CommandList> Create();

    protected:
        explicit CommandList(GraphicsDevice& device) : m_Device(device) {}
        virtual void BeginRecording() = 0;
        virtual void EndRecording() = 0;
        virtual void BeginPass(const RenderPassInfo& info) = 0;
        virtual void EndPass() = 0;
        virtual bool ApplyPipeline(const Pipeline& pipeline) = 0;
        virtual bool ApplyDescriptors(uint32_t set, const DescriptorSet& descriptors) = 0;
        virtual void ApplyPushConstants(const void* data, uint32_t size) = 0;
        virtual void ApplyVertexBuffer(const VertexBuffer& buffer, uint32_t slot) = 0;
        // Records the GPU clock once all work recorded so far has finished. Called between passes.
        virtual void WriteTimestamp(uint32_t index) = 0;
        virtual void DrawImpl(uint32_t vertexCount, uint32_t firstVertex) = 0;
        virtual void DrawIndexedImpl(uint32_t indexCount, uint32_t firstIndex, int32_t vertexOffset,
                                     uint32_t instanceCount, uint32_t firstInstance) = 0;
        // Copies result->Size pixels and fills in result->Data once the GPU is done.
        virtual void CopyPixels(const Framebuffer& source, uint32_t x, uint32_t y, std::shared_ptr<PixelReadback> result) = 0;
        GraphicsDevice& m_Device;

    private:
        friend class Renderer;
        bool ResourcesReady() const;
        void CountDraw(uint32_t vertexCount, uint32_t instanceCount) const;
        const PipelineLayout* m_Layout = nullptr;
        PrimitiveTopology m_Topology{};
        Framebuffer* m_Target = nullptr;
        uint32_t m_MissingSets = 0;
        uint32_t m_VertexSlotsUsed = 0;
        uint32_t m_VertexSlotsBound = 0;
        bool m_MissingPushConstants = false;
        bool m_InPass = false;
        uint32_t m_PassTimestamp = 0;
        uint64_t m_Frame = 0;
        bool m_Recording = false;
        uint32_t m_Sequence = 0;
    };

}
