#include "Pillar/Renderer/DescriptorSet.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/StorageBuffer.h"
#include "Pillar/Renderer/UniformBuffer.h"
#include "Pillar/Logger.h"

#include <algorithm>
#include <tuple>

namespace Pillar {

    namespace {

        bool ValidStages(ShaderStage stages)
        {
            return stages != ShaderStage::None && static_cast<uint8_t>(stages) < 16;
        }

        bool ValidateWrite(DescriptorWrite& write, DescriptorType type)
        {
            if ((type == DescriptorType::RayScene) != (write.RaySource != nullptr))
                return false;
            if (type == DescriptorType::RayScene)
                return !write.Buffer && !write.Storage && !write.Texture && !write.FramebufferSource;
            if (type == DescriptorType::SampledTexture)
            {
                if (write.Buffer || write.Storage || write.Offset || write.Size)
                    return false;
                if (write.Texture)
                    return !write.FramebufferSource && !write.Depth;
                if (!write.FramebufferSource)
                    return false;
                const AttachmentFormats& formats = write.FramebufferSource->GetSpecification().Attachments;
                if (write.Compare && formats.Samples != 1)
                    return false;
                if (write.Depth)
                    return formats.DepthStencil != RenderFormat::None;
                if (formats.Color == RenderFormat::R32UInt)
                    PIL_CORE_ERROR("Shaders cannot sample an R32UInt framebuffer");
                return formats.Color != RenderFormat::None && formats.Color != RenderFormat::R32UInt;
            }

            const bool isStorage = type == DescriptorType::StorageBuffer;
            const uint32_t size = isStorage ? (write.Storage ? write.Storage->GetSize() : 0) : (write.Buffer ? write.Buffer->GetSize() : 0);
            if (!size || (isStorage ? write.Buffer != nullptr : write.Storage != nullptr) || write.Texture || write.FramebufferSource ||
                write.Depth || write.Offset % UniformBuffer::OffsetAlignment != 0 || write.Offset >= size)
                return false;
            const uint32_t remaining = size - write.Offset;
            if (write.Size == 0)
                write.Size = remaining;
            return write.Size <= remaining;
        }

    }

    DescriptorSetLayout::DescriptorSetLayout(std::initializer_list<DescriptorBinding> bindings)
        : DescriptorSetLayout(std::vector<DescriptorBinding>(bindings)) {}

    DescriptorSetLayout::DescriptorSetLayout(std::vector<DescriptorBinding> bindings)
        : m_Bindings(std::move(bindings))
    {
        std::sort(m_Bindings.begin(), m_Bindings.end(), [](const auto& a, const auto& b) {
            return a.Binding < b.Binding;
        });
    }

    bool DescriptorSetLayout::IsValid() const
    {
        for (size_t i = 0; i < m_Bindings.size(); ++i)
        {
            const auto& b = m_Bindings[i];
            if (!ValidStages(b.Stages) || !b.Count || (i && b.Binding == m_Bindings[i - 1].Binding))
                return false;
            if (b.Type != DescriptorType::SampledTexture && (b.Type > DescriptorType::RayScene || b.Count != 1))
                return false;
        }
        return true;
    }

    const DescriptorBinding* DescriptorSetLayout::Find(uint32_t binding) const
    {
        for (const auto& b : m_Bindings)
            if (b.Binding == binding)
                return &b;
        return nullptr;
    }

    bool PipelineLayout::IsValid() const
    {
        if (Sets.size() > MaxSets || PushConstants.Size > MaxPushConstantSize || PushConstants.Size % 4)
            return false;
        if (PushConstants.Size ? !ValidStages(PushConstants.Stages) : PushConstants.Stages != ShaderStage::None)
            return false;
        return std::all_of(Sets.begin(), Sets.end(), [](const auto& set) { return set.IsValid(); });
    }

    DescriptorWrite DescriptorWrite::Uniform(uint32_t binding, std::shared_ptr<const UniformBuffer> buffer,
                                             uint32_t offset, uint32_t size)
    {
        DescriptorWrite write;
        write.Binding = binding;
        write.Buffer = std::move(buffer);
        write.Offset = offset;
        write.Size = size;
        return write;
    }

    DescriptorWrite DescriptorWrite::StorageRange(uint32_t binding, std::shared_ptr<const StorageBuffer> buffer,
                                                  uint32_t offset, uint32_t size)
    {
        DescriptorWrite write;
        write.Binding = binding;
        write.Storage = std::move(buffer);
        write.Offset = offset;
        write.Size = size;
        return write;
    }

    DescriptorWrite DescriptorWrite::Sampled(uint32_t binding, std::shared_ptr<const Texture2D> texture, uint32_t element)
    {
        DescriptorWrite write;
        write.Binding = binding;
        write.Element = element;
        write.Texture = std::move(texture);
        return write;
    }

    DescriptorWrite DescriptorWrite::ColorAttachment(uint32_t binding, std::shared_ptr<const Framebuffer> target, uint32_t element)
    {
        DescriptorWrite write;
        write.Binding = binding;
        write.Element = element;
        write.FramebufferSource = std::move(target);
        return write;
    }

    DescriptorWrite DescriptorWrite::DepthAttachment(uint32_t binding, std::shared_ptr<const Framebuffer> target, uint32_t element)
    {
        DescriptorWrite write = ColorAttachment(binding, std::move(target), element);
        write.Depth = true;
        return write;
    }

    DescriptorWrite DescriptorWrite::ShadowMap(uint32_t binding, std::shared_ptr<const Framebuffer> target, uint32_t element)
    {
        DescriptorWrite write = DepthAttachment(binding, std::move(target), element);
        write.Compare = true;
        return write;
    }

    DescriptorWrite DescriptorWrite::Rays(uint32_t binding, std::shared_ptr<const RayScene> scene)
    {
        DescriptorWrite write;
        write.Binding = binding;
        write.RaySource = std::move(scene);
        return write;
    }

    DescriptorSet::DescriptorSet(const GraphicsDevice& device, const DescriptorSetLayout& layout,
                                 std::vector<DescriptorWrite> writes)
        : m_Device(&device), m_Layout(layout), m_Writes(std::move(writes)) {}

    std::shared_ptr<const DescriptorSet> DescriptorSet::Create(const DescriptorSetLayout& layout,
                                                               std::vector<DescriptorWrite> writes)
    {
        auto* device = Renderer::GetDevice();
        return device ? device->CreateDescriptorSet(layout, std::move(writes)) : nullptr;
    }

    std::shared_ptr<const DescriptorSet> GraphicsDevice::CreateDescriptorSet(const DescriptorSetLayout& layout,
                                                                            std::vector<DescriptorWrite> writes)
    {
        if (!layout.IsValid() || layout.GetBindings().empty())
        {
            PIL_CORE_ERROR("Invalid or empty descriptor set layout");
            return nullptr;
        }

        std::sort(writes.begin(), writes.end(), [](const auto& a, const auto& b) {
            return std::tie(a.Binding, a.Element) < std::tie(b.Binding, b.Element);
        });
        size_t index = 0;
        for (const auto& binding : layout.GetBindings())
        {
            for (uint32_t element = 0; element < binding.Count; ++element, ++index)
            {
                if (index >= writes.size() || writes[index].Binding != binding.Binding ||
                    writes[index].Element != element || !ValidateWrite(writes[index], binding.Type))
                {
                    PIL_CORE_ERROR("Missing or invalid descriptor at binding {} element {}", binding.Binding, element);
                    return nullptr;
                }
            }
        }
        if (index != writes.size())
        {
            PIL_CORE_ERROR("Unexpected or duplicate descriptor write");
            return nullptr;
        }
        return std::shared_ptr<const DescriptorSet>(new DescriptorSet(*this, layout, std::move(writes)));
    }

}
