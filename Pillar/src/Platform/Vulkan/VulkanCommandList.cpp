#include "VulkanCommandList.h"
#include "VulkanRays.h"
#include "Pillar/Logger.h"
#include <algorithm>

namespace Pillar::VK {

    std::unique_ptr<CommandList> Device::CreateCommandList()
    {
        return std::make_unique<VulkanCommandList>(*this);
    }

    void VulkanCommandList::BeginRecording()
    {
        Handle = GPU.Commands();
        VkCommandBufferBeginInfo begin{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        Check(vkBeginCommandBuffer(Handle, &begin), "vkBeginCommandBuffer");
        Indexed = false;
    }

    void VulkanCommandList::EndRecording()
    {
        Pending.Record(Handle);
        Check(vkEndCommandBuffer(Handle), "vkEndCommandBuffer");
    }

    void VulkanCommandList::BeginPass(const RenderPassInfo& pass)
    {
        auto* target = static_cast<Target*>(pass.Target);
        auto& chain = *GPU.Chain;
        WindowPass = !target;
        Formats = target ? target->GetSpecification().Attachments : chain.GetFormats();
        Size = target ? Extent2D{ target->GetWidth(), target->GetHeight() } : chain.GetExtent();
        Depth = target ? target->Depth.get() : chain.Depth[chain.Index].get();
        DiscardDepth = pass.DiscardDepth;

        VkRenderingInfo rendering{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        rendering.renderArea.extent = { Size.Width, Size.Height };
        rendering.layerCount = 1;
        VkRenderingAttachmentInfo color{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        Color = VK_NULL_HANDLE;
        if (Formats.Color != RenderFormat::None)
        {
            Color = target ? target->Color->Handle : chain.Images[chain.Index];
            color.imageView = target ? target->Color->View : chain.Views[chain.Index];
            color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            color.loadOp = pass.ClearColor ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
            color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            auto& c = pass.ClearColorValue;
            color.clearValue.color = { { c.r, c.g, c.b, c.a } };
            if (Formats.Color == RenderFormat::R32UInt)
                color.clearValue.color.uint32[0] = pass.ClearIntegerValue;
            // A window image has no contents until this frame's first pass.
            const bool keepColor = !pass.ClearColor && !(WindowPass && chain.FirstPass);
            if (WindowPass)
                chain.FirstPass = false;
            Pending.Add(Color, VK_IMAGE_ASPECT_COLOR_BIT,
                        WindowPass ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        color.imageLayout, 0, 1, keepColor);
            rendering.colorAttachmentCount = 1;
            rendering.pColorAttachments = &color;
        }

        VkRenderingAttachmentInfo depth{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        VkRenderingAttachmentInfo stencil{};
        if (Depth)
        {
            depth.imageView = Depth->View;
            depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depth.loadOp = pass.ClearDepth ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
            depth.storeOp = pass.DiscardDepth ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
            depth.clearValue.depthStencil = { pass.ClearDepthValue, pass.ClearStencilValue };
            stencil = depth;
            stencil.loadOp = pass.ClearStencil ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
            // Depth and stencil share an image, so its contents are only useless if both are cleared.
            const auto aspect = AspectOf(Depth->Format);
            const bool hasStencil = aspect & VK_IMAGE_ASPECT_STENCIL_BIT;
            const bool keepDepth = !pass.ClearDepth || (hasStencil && !pass.ClearStencil);
            Pending.Add(Depth->Handle, aspect, Depth->Layout, depth.imageLayout, 0, 1, keepDepth);
            rendering.pDepthAttachment = &depth;
            if (hasStencil)
                rendering.pStencilAttachment = &stencil;
        }
        Pending.Record(Handle);
        vkCmdBeginRendering(Handle, &rendering);

        // Row zero represents the bottom of a texture, but the top of a presented image.
        float h = static_cast<float>(Size.Height);
        VkViewport viewport{ 0, WindowPass ? h : 0, static_cast<float>(Size.Width), WindowPass ? -h : h, 0, 1 };
        vkCmdSetViewport(Handle, 0, 1, &viewport);
        ResetScissor();
        SetStencilReference(0);
    }

    void VulkanCommandList::EndPass()
    {
        vkCmdEndRendering(Handle);
        if (Color)
            Pending.Add(Color, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        WindowPass ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
        // The window's depth is never sampled, so it stays as it is.
        constexpr auto drawn = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        if (Depth && Depth->Layout != drawn)
            Pending.Add(Depth->Handle, AspectOf(Depth->Format), drawn, Depth->Layout, 0, 1, !DiscardDepth);
        Bound = nullptr;
    }

    void VulkanCommandList::SetScissor(int32_t x, int32_t y, uint32_t width, uint32_t height)
    {
        auto clamp = [](int64_t coordinate, uint32_t limit) {
            return static_cast<int32_t>(std::clamp<int64_t>(coordinate, 0, limit));
        };
        int32_t left = clamp(x, Size.Width), bottom = clamp(y, Size.Height);
        int32_t right = clamp(int64_t(x) + width, Size.Width), top = clamp(int64_t(y) + height, Size.Height);
        Scissor.offset = { left, WindowPass ? static_cast<int32_t>(Size.Height) - top : bottom };
        Scissor.extent = { static_cast<uint32_t>(right - left), static_cast<uint32_t>(top - bottom) };
        vkCmdSetScissor(Handle, 0, 1, &Scissor);
    }

    void VulkanCommandList::ResetScissor() { SetScissor(0, 0, Size.Width, Size.Height); }

    void VulkanCommandList::SetStencilReference(uint32_t reference)
    {
        vkCmdSetStencilReference(Handle, VK_STENCIL_FACE_FRONT_AND_BACK, reference);
    }

    void VulkanCommandList::ClearStencil(uint32_t value)
    {
        if (Formats.DepthStencil != RenderFormat::DepthStencil || !Scissor.extent.width || !Scissor.extent.height)
            return;
        VkClearAttachment clear{};
        clear.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
        clear.clearValue.depthStencil.stencil = value;
        VkClearRect rect{ Scissor, 0, 1 };
        vkCmdClearAttachments(Handle, 1, &clear, 1, &rect);
    }

    void VulkanCommandList::ClearDepth(float value)
    {
        if (Formats.DepthStencil == RenderFormat::None || !Scissor.extent.width || !Scissor.extent.height)
            return;
        VkClearAttachment clear{};
        clear.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        clear.clearValue.depthStencil.depth = value;
        VkClearRect rect{ Scissor, 0, 1 };
        vkCmdClearAttachments(Handle, 1, &clear, 1, &rect);
    }

    void VulkanCommandList::ApplyVertexBuffer(const VertexBuffer& buffer, uint32_t slot)
    {
        const auto& data = static_cast<const Vertices&>(buffer).Data;
        VkDeviceSize offset = data.Offset();
        vkCmdBindVertexBuffers(Handle, slot, 1, &data.Handle, &offset);
    }

    void VulkanCommandList::BindIndexBuffer(const IndexBuffer& buffer)
    {
        const auto& data = static_cast<const Indices&>(buffer).Data;
        vkCmdBindIndexBuffer(Handle, data.Handle, 0, buffer.GetIndexSize() == 2 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);
        Indexed = true;
    }

    bool VulkanCommandList::ApplyPipeline(const Pipeline& pipeline)
    {
        Bound = dynamic_cast<const GraphicsPipeline*>(&pipeline);
        if (!Bound || &Bound->GPU != &GPU || !pipeline.IsCompatibleWith(Formats))
        {
            PIL_CORE_ERROR("Vulkan pipeline incompatible with device or render pass");
            return false;
        }
        vkCmdBindPipeline(Handle, VK_PIPELINE_BIND_POINT_GRAPHICS, WindowPass ? Bound->WindowOutput : Bound->Offscreen);
        return true;
    }

    bool VulkanCommandList::ApplyDescriptors(uint32_t index, const DescriptorSet& descriptors)
    {
        Contents.clear();
        for (const auto& write : descriptors.GetWrites())
        {
            Descriptor descriptor;
            descriptor.Binding = write.Binding;
            descriptor.Element = write.Element;
            if (write.Buffer)
            {
                auto* uniform = dynamic_cast<const Uniforms*>(write.Buffer.get());
                if (!uniform || &uniform->Data.GPU != &GPU || write.Size > GPU.Limits.maxUniformBufferRange ||
                    write.Size < Bound->Shaders().BlockSize(index, write.Binding))
                {
                    PIL_CORE_ERROR("Invalid Vulkan uniform buffer range at set {}, binding {}", index, write.Binding);
                    return false;
                }
                descriptor.Resource = uniform->Data.Id;
                descriptor.Buffer = { uniform->Data.Handle, uniform->Data.Offset() + write.Offset, write.Size };
            }
            else if (write.Storage)
            {
                auto* list = dynamic_cast<const Storage*>(write.Storage.get());
                if (!list || &list->Data.GPU != &GPU || write.Size > GPU.Limits.maxStorageBufferRange)
                {
                    PIL_CORE_ERROR("Invalid Vulkan storage buffer range at set {}, binding {}", index, write.Binding);
                    return false;
                }
                descriptor.Resource = list->Data.Id;
                descriptor.Buffer = { list->Data.Handle, list->Data.Offset() + write.Offset, write.Size };
                descriptor.Storage = true;
            }
            else if (write.RaySource)
            {
                auto* rays = dynamic_cast<const Rays*>(write.RaySource.get());
                if (!rays || &rays->GPU != &GPU || !rays->GetTree())
                {
                    PIL_CORE_ERROR("The ray scene at set {}, binding {} was not built", index, write.Binding);
                    return false;
                }
                descriptor.Resource = rays->GetTree()->Id;
                descriptor.Rays = rays->GetTree()->Handle;
            }
            else
            {
                auto* texture = dynamic_cast<const SampledImage*>(write.Texture.get());
                auto* source = dynamic_cast<const Target*>(write.FramebufferSource.get());
                auto* image = texture ? &texture->ForRead() :
                              source ? (write.Depth ? source->Depth.get() : source->Color.get()) : nullptr;
                if (!image || &image->GPU != &GPU)
                    return false;
                descriptor.Resource = image->Id;
                descriptor.Image = { write.Compare ? GPU.GetCompareSampler() : image->Sampler, image->ShaderView, image->Layout };
                descriptor.Compare = write.Compare;
            }
            Contents.push_back(descriptor);
        }
        auto set = GPU.Descriptors.GetSet(Bound->Sets[index], Contents);
        vkCmdBindDescriptorSets(Handle, VK_PIPELINE_BIND_POINT_GRAPHICS, Bound->Layout, index, 1, &set, 0, nullptr);
        return true;
    }

    void VulkanCommandList::ApplyPushConstants(const void* data, uint32_t size)
    {
        vkCmdPushConstants(Handle, Bound->Layout, StageFlags(Bound->Spec.Layout.PushConstants.Stages), 0, size, data);
    }

    void VulkanCommandList::WriteTimestamp(uint32_t index) { GPU.WriteTimestamp(Handle, index); }

    void VulkanCommandList::CopyPixels(const Framebuffer& source, uint32_t x, uint32_t y, std::shared_ptr<PixelReadback> result)
    {
        const Image& image = *static_cast<const Target&>(source).Color;
        const auto [width, height] = result->Size;
        auto memory = std::make_unique<Buffer>(GPU, VK_BUFFER_USAGE_TRANSFER_DST_BIT, width * height * BytesPerPixel(result->Format));

        Pending.Add(image.Handle, VK_IMAGE_ASPECT_COLOR_BIT, image.Layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, 1);
        Pending.Record(Handle);
        VkBufferImageCopy copy{};
        copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        copy.imageOffset = { static_cast<int32_t>(x), static_cast<int32_t>(y), 0 };
        copy.imageExtent = { width, height, 1 };
        vkCmdCopyImageToBuffer(Handle, image.Handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, memory->Handle, 1, &copy);
        Pending.Add(image.Handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image.Layout, 0, 1);

        VkMemoryBarrier toHost{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT };
        vkCmdPipelineBarrier(Handle, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &toHost, 0, nullptr, 0, nullptr);
        GPU.ReadAfterFrame(std::move(memory), std::move(result));
    }

    void VulkanCommandList::DrawImpl(uint32_t count, uint32_t first)
    {
        vkCmdDraw(Handle, count, 1, first, 0);
    }

    void VulkanCommandList::DrawIndexedImpl(uint32_t count, uint32_t first, int32_t base, uint32_t instances, uint32_t firstInstance)
    {
        if (Indexed)
            vkCmdDrawIndexed(Handle, count, instances, first, base, firstInstance);
    }
}
