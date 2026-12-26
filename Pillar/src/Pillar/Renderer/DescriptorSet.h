#pragma once

#include "Pillar/Core.h"

#include <cstdint>
#include <initializer_list>
#include <memory>
#include <vector>

namespace Pillar {

    class GraphicsDevice;
    class UniformBuffer;
    class StorageBuffer;
    class Texture2D;
    class Framebuffer;
    class RayScene;

    // Control and Evaluation cut each triangle into smaller ones, for shaders that bend straight things: the first says
    // into how many, and the second where the new corners are. Few pipelines need them, so AllGraphics leaves them out.
    // Compute is for the engine's own shaders that draw nothing.
    enum class ShaderStage : uint8_t { None = 0, Vertex = 1, Fragment = 2, AllGraphics = 3, Control = 4, Evaluation = 8, Compute = 16 };
    constexpr ShaderStage operator|(ShaderStage a, ShaderStage b) { return static_cast<ShaderStage>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b)); }
    enum class DescriptorType : uint8_t { UniformBuffer, SampledTexture, StorageBuffer, RayScene };

    struct DescriptorBinding
    {
        uint32_t Binding;
        DescriptorType Type;
        ShaderStage Stages;
        uint32_t Count = 1; // Sampled texture arrays occupy a single binding.

        bool operator==(const DescriptorBinding& other) const
        {
            return Binding == other.Binding && Type == other.Type && Stages == other.Stages && Count == other.Count;
        }
    };

    // Value type. Binding order does not affect compatibility.
    class PIL_API DescriptorSetLayout
    {
    public:
        DescriptorSetLayout() = default;
        DescriptorSetLayout(std::initializer_list<DescriptorBinding> bindings);
        explicit DescriptorSetLayout(std::vector<DescriptorBinding> bindings);

        bool IsValid() const;
        const std::vector<DescriptorBinding>& GetBindings() const { return m_Bindings; }
        const DescriptorBinding* Find(uint32_t binding) const;
        bool operator==(const DescriptorSetLayout& other) const { return m_Bindings == other.m_Bindings; }

    private:
        std::vector<DescriptorBinding> m_Bindings;
    };

    struct PushConstantRange
    {
        uint32_t Size = 0;
        ShaderStage Stages = ShaderStage::None;
    };

    struct PIL_API PipelineLayout
    {
        static constexpr uint32_t MaxSets = 4;
        static constexpr uint32_t MaxPushConstantSize = 128;

        // Vector index is the shader set number. Empty entries can skip set numbers.
        std::vector<DescriptorSetLayout> Sets;
        PushConstantRange PushConstants;

        bool IsValid() const;
    };

    struct PIL_API DescriptorWrite
    {
        uint32_t Binding = 0;
        uint32_t Element = 0;
        std::shared_ptr<const UniformBuffer> Buffer;
        std::shared_ptr<const StorageBuffer> Storage;
        uint32_t Offset = 0; // In either kind of buffer
        uint32_t Size = 0;
        std::shared_ptr<const Texture2D> Texture;
        std::shared_ptr<const Framebuffer> FramebufferSource;
        std::shared_ptr<const RayScene> RaySource;
        bool Depth = false; // Selects the framebuffer's depth instead of its colour.
        bool Compare = false;

        // Size zero selects the rest of the buffer.
        static DescriptorWrite Uniform(uint32_t binding, std::shared_ptr<const UniformBuffer> buffer,
                                       uint32_t offset = 0, uint32_t size = 0);
        static DescriptorWrite StorageRange(uint32_t binding, std::shared_ptr<const StorageBuffer> buffer,
                                            uint32_t offset = 0, uint32_t size = 0);
        static DescriptorWrite Sampled(uint32_t binding, std::shared_ptr<const Texture2D> texture, uint32_t element = 0);
        static DescriptorWrite ColorAttachment(uint32_t binding, std::shared_ptr<const Framebuffer> target, uint32_t element = 0);
        // The shader reads the depth from .r of an ordinary sampler2D, without filtering. The last
        // pass into the framebuffer must have kept it (see RenderPassInfo::DiscardDepth).
        static DescriptorWrite DepthAttachment(uint32_t binding, std::shared_ptr<const Framebuffer> target, uint32_t element = 0);
        // For a sampler2DShadow. Reading it gives the part of the four nearest pixels whose depth
        // is not nearer than the given one: 1 where nothing is in front, 0 in full shadow.
        static DescriptorWrite ShadowMap(uint32_t binding, std::shared_ptr<const Framebuffer> target, uint32_t element = 0);
        // It must have been built before a pass uses it.
        static DescriptorWrite Rays(uint32_t binding, std::shared_ptr<const RayScene> scene);
    };

    // Immutable snapshot. A set owns its resources, including the framebuffer
    // object rather than a native attachment that goes stale on resize.
    class PIL_API DescriptorSet final
    {
    public:
        static std::shared_ptr<const DescriptorSet> Create(const DescriptorSetLayout& layout,
                                                           std::vector<DescriptorWrite> writes);
        const DescriptorSetLayout& GetLayout() const { return m_Layout; }
        const std::vector<DescriptorWrite>& GetWrites() const { return m_Writes; }

    private:
        friend class GraphicsDevice;
        friend class CommandList;
        DescriptorSet(const DescriptorSet&) = delete;
        DescriptorSet& operator=(const DescriptorSet&) = delete;
        DescriptorSet(const GraphicsDevice& device, const DescriptorSetLayout& layout, std::vector<DescriptorWrite> writes);

        const GraphicsDevice* m_Device;
        DescriptorSetLayout m_Layout;
        std::vector<DescriptorWrite> m_Writes;
    };

}
