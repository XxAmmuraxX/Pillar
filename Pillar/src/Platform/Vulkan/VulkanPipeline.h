#pragma once

#include "VulkanDevice.h"
#include "Pillar/Renderer/Pipeline.h"
#include <cstdint>

namespace Pillar::VK {

    VkShaderStageFlags StageFlags(ShaderStage stages);
    VkDescriptorType DescriptorKind(DescriptorType type);

    class Program final : public Shader
    {
    public:
        explicit Program(Device& gpu) : GPU(gpu) {}
        ~Program() override;
        bool Compile(const std::string& code, ShaderStage stage);
        bool Matches(const PipelineLayout& layout) const;
        uint32_t BlockSize(uint32_t set, uint32_t binding) const;

        Device& GPU;
        struct Stage { VkShaderStageFlagBits Kind; VkShaderModule Module; };
        std::vector<Stage> Stages;

    private:
        struct Resource
        {
            uint32_t Set, Binding, Count, Size;
            VkDescriptorType Type;
            ShaderStage Stage;
        };
        std::vector<Resource> Resources;
        PushConstantRange Push;
    };

    class GraphicsPipeline final : public Pipeline
    {
    public:
        GraphicsPipeline(Device& device, const PipelineSpecification& spec) : GPU(device), Spec(spec) {}
        ~GraphicsPipeline() override;
        void Init();
        const PipelineSpecification& GetSpecification() const override { return Spec; }
        void Exchange(Pipeline& other) override;
        const Program& Shaders() const { return static_cast<const Program&>(*Spec.ShaderProgram); }

        Device& GPU;
        PipelineSpecification Spec;
        VkPipelineLayout Layout{};
        std::vector<VkDescriptorSetLayout> Sets; // Owned by the device's DescriptorCache.
        VkPipeline Offscreen{}, WindowOutput{};

    private:
        VkPipeline Build(VkFormat color, bool window);
    };

}
