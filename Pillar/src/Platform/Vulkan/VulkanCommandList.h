#pragma once

#include "VulkanPipeline.h"
#include "VulkanResources.h"
#include "Pillar/Renderer/CommandList.h"
#include <cstdint>

namespace Pillar::VK {

    class VulkanCommandList final : public CommandList
    {
    public:
        explicit VulkanCommandList(Device& device) : CommandList(device), GPU(device) {}
        void SetScissor(int32_t x, int32_t y, uint32_t width, uint32_t height) override;
        void ResetScissor() override;
        void SetStencilReference(uint32_t reference) override;
        void ClearStencil(uint32_t value) override;
        void ClearDepth(float value) override;
        void BindIndexBuffer(const IndexBuffer& buffer) override;
        VkCommandBuffer Handle{};

    private:
        void BeginRecording() override;
        void EndRecording() override;
        void BeginPass(const RenderPassInfo& pass) override;
        void EndPass() override;
        bool ApplyPipeline(const Pipeline& pipeline) override;
        bool ApplyDescriptors(uint32_t set, const DescriptorSet& descriptors) override;
        void ApplyPushConstants(const void* data, uint32_t size) override;
        void ApplyVertexBuffer(const VertexBuffer& buffer, uint32_t slot) override;
        void WriteTimestamp(uint32_t index) override;
        void CopyPixels(const Framebuffer& source, uint32_t x, uint32_t y, std::shared_ptr<PixelReadback> result) override;
        void DrawImpl(uint32_t count, uint32_t first) override;
        void DrawIndexedImpl(uint32_t count, uint32_t first, int32_t base, uint32_t instances, uint32_t firstInstance) override;

        Device& GPU;
        // What a pass leaves behind waits here for the next pass, so that both need only one barrier.
        Transitions Pending;
        VkImage Color{};
        const Image* Depth = nullptr;
        bool DiscardDepth = false;
        AttachmentFormats Formats;
        bool WindowPass = false;
        Extent2D Size;
        VkRect2D Scissor{};
        const GraphicsPipeline* Bound = nullptr;
        bool Indexed = false;
        std::vector<Descriptor> Contents; // Of the set being bound.
    };

}
