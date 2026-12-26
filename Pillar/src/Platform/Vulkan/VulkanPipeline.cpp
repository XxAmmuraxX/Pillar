#include "VulkanPipeline.h"
#include "VulkanResources.h"
#include "VulkanShaderCompiler.h"
#include "Pillar/Logger.h"
#include <spirv_reflect.h>
#include <algorithm>
#include <utility>

namespace Pillar::VK {

    VkShaderStageFlags StageFlags(ShaderStage stages)
    {
        VkShaderStageFlags flags = 0;
        if (stages == ShaderStage::Vertex || stages == ShaderStage::AllGraphics)
            flags |= VK_SHADER_STAGE_VERTEX_BIT;
        if (stages == ShaderStage::Fragment || stages == ShaderStage::AllGraphics)
            flags |= VK_SHADER_STAGE_FRAGMENT_BIT;
        return flags;
    }

    VkDescriptorType DescriptorKind(DescriptorType type)
    {
        return type == DescriptorType::UniformBuffer ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER :
               type == DescriptorType::StorageBuffer ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER :
                                                       VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    }

    bool Program::Compile(const std::string& code, ShaderStage stage)
    {
        VkShaderModuleCreateInfo info{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
        const std::string prepared = PrepareShader(code);
        std::vector<uint32_t> compiled;
        if (const auto* shader = FindPrecompiledShader(ShaderKey(prepared, stage)))
        {
            info.codeSize = shader->WordCount * sizeof(uint32_t);
            info.pCode = shader->Code;
        }
        else
        {
            ++GPU.ShadersCompiled;
            std::string error;
            compiled = CompileShader(prepared, stage, error);
            if (compiled.empty())
            {
                PIL_CORE_ERROR("Vulkan shader compilation failed: {}", error);
                return false;
            }
            info.codeSize = compiled.size() * sizeof(uint32_t);
            info.pCode = compiled.data();
        }
        SpvReflectShaderModule module{};
        if (spvReflectCreateShaderModule(info.codeSize, info.pCode, &module) != SPV_REFLECT_RESULT_SUCCESS)
            return false;
        for (uint32_t i = 0; i < module.descriptor_binding_count; ++i)
        {
            const auto& b = module.descriptor_bindings[i];
            Resources.push_back({ b.set, b.binding, b.count, b.block.padded_size,
                                  static_cast<VkDescriptorType>(b.descriptor_type), stage });
        }
        if (module.push_constant_block_count)
        {
            Push.Size = std::max(Push.Size, module.push_constant_blocks[0].size);
            Push.Stages = Push.Stages == ShaderStage::None ? stage : ShaderStage::AllGraphics;
        }
        spvReflectDestroyShaderModule(&module);
        Check(vkCreateShaderModule(GPU.Handle, &info, nullptr, stage == ShaderStage::Vertex ? &Vertex : &Fragment), "vkCreateShaderModule");
        return true;
    }

    Program::~Program()
    {
        vkDestroyShaderModule(GPU.Handle, Vertex, nullptr);
        vkDestroyShaderModule(GPU.Handle, Fragment, nullptr);
    }

    bool Program::Matches(const PipelineLayout& layout) const
    {
        if (Push.Size > layout.PushConstants.Size || (StageFlags(Push.Stages) & ~StageFlags(layout.PushConstants.Stages)))
            return false;
        for (const auto& r : Resources)
        {
            if (r.Set >= layout.Sets.size())
                return false;
            const auto* b = layout.Sets[r.Set].Find(r.Binding);
            if (!b || !r.Count || b->Count < r.Count || DescriptorKind(b->Type) != r.Type ||
                !(StageFlags(b->Stages) & StageFlags(r.Stage)))
                return false;
        }
        return true;
    }

    uint32_t Program::BlockSize(uint32_t set, uint32_t binding) const
    {
        uint32_t size = 0;
        for (const auto& r : Resources)
            if (r.Set == set && r.Binding == binding)
                size = std::max(size, r.Size);
        return size;
    }

    std::shared_ptr<Shader> Device::CreateShader(const std::string& vertex, const std::string& fragment)
    {
        auto program = std::make_shared<Program>(*this);
        if (!program->Compile(vertex, ShaderStage::Vertex) || !program->Compile(fragment, ShaderStage::Fragment))
            return nullptr;
        return program;
    }

    // A layout may expose more descriptors than the shader actually references.
    // Count the whole layout before handing it to the driver, including unused bindings.
    static bool FitsLimits(const PipelineLayout& layout, const VkPhysicalDeviceLimits& limits)
    {
        struct Counts
        {
            uint64_t Textures = 0, Buffers = 0, Lists = 0;

            void Add(const DescriptorBinding& b)
            {
                if (b.Type == DescriptorType::UniformBuffer)
                    Buffers += b.Count;
                else if (b.Type == DescriptorType::StorageBuffer)
                    Lists += b.Count;
                else
                    Textures += b.Count;
            }
        };
        Counts total, vertex, fragment;
        for (const auto& set : layout.Sets)
        {
            for (const auto& b : set.GetBindings())
            {
                total.Add(b);
                if (StageFlags(b.Stages) & VK_SHADER_STAGE_VERTEX_BIT)
                    vertex.Add(b);
                if (StageFlags(b.Stages) & VK_SHADER_STAGE_FRAGMENT_BIT)
                    fragment.Add(b);
            }
        }
        auto fitsStage = [&](const Counts& stage) {
            return stage.Textures <= limits.maxPerStageDescriptorSamplers &&
                   stage.Textures <= limits.maxPerStageDescriptorSampledImages &&
                   stage.Buffers <= limits.maxPerStageDescriptorUniformBuffers &&
                   stage.Lists <= limits.maxPerStageDescriptorStorageBuffers &&
                   stage.Textures + stage.Buffers + stage.Lists <= limits.maxPerStageResources;
        };
        return total.Textures <= limits.maxDescriptorSetSamplers &&
               total.Textures <= limits.maxDescriptorSetSampledImages &&
               total.Buffers <= limits.maxDescriptorSetUniformBuffers &&
               total.Lists <= limits.maxDescriptorSetStorageBuffers &&
               fitsStage(vertex) && fitsStage(fragment);
    }

    std::shared_ptr<Pipeline> Device::CreatePipelineImpl(const PipelineSpecification& spec)
    {
        auto* program = dynamic_cast<const Program*>(spec.ShaderProgram.get());
        if (!program || &program->GPU != this || !program->Matches(spec.Layout))
        {
            PIL_CORE_ERROR("Vulkan pipeline '{}' does not match the shader interface", spec.DebugName);
            return nullptr;
        }
        if (!FitsLimits(spec.Layout, Limits))
        {
            PIL_CORE_ERROR("Vulkan pipeline '{}' exceeds device descriptor limits", spec.DebugName);
            return nullptr;
        }
        auto pipeline = std::make_shared<GraphicsPipeline>(*this, spec);
        pipeline->Init();
        return pipeline;
    }

    void GraphicsPipeline::Init()
    {
        for (const auto& set : Spec.Layout.Sets)
            Sets.push_back(GPU.Descriptors.GetLayout(set));

        const auto& push = Spec.Layout.PushConstants;
        VkPushConstantRange range{ StageFlags(push.Stages), 0, push.Size };
        VkPipelineLayoutCreateInfo info{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        info.setLayoutCount = static_cast<uint32_t>(Sets.size());
        info.pSetLayouts = Sets.data();
        info.pushConstantRangeCount = push.Size ? 1 : 0;
        info.pPushConstantRanges = &range;
        Check(vkCreatePipelineLayout(GPU.Handle, &info, nullptr, &Layout), "vkCreatePipelineLayout");

        Offscreen = Build(GPU.FormatOf(Spec.Attachments.Color), false);
        if (Spec.Attachments == GPU.Chain->GetFormats())
            WindowOutput = Build(GPU.Chain->Format, true);
    }

    GraphicsPipeline::~GraphicsPipeline()
    {
        GPU.Retire([device = GPU.Handle, offscreen = Offscreen, window = WindowOutput, layout = Layout] {
            vkDestroyPipeline(device, offscreen, nullptr);
            vkDestroyPipeline(device, window, nullptr);
            vkDestroyPipelineLayout(device, layout, nullptr);
        });
    }

    void GraphicsPipeline::Exchange(Pipeline& other)
    {
        auto& pipeline = static_cast<GraphicsPipeline&>(other);
        std::swap(Spec, pipeline.Spec);
        std::swap(Layout, pipeline.Layout);
        std::swap(Sets, pipeline.Sets);
        std::swap(Offscreen, pipeline.Offscreen);
        std::swap(WindowOutput, pipeline.WindowOutput);
    }

    static VkFormat VertexFormat(ShaderDataType type, bool normalized)
    {
        switch (type)
        {
            case ShaderDataType::Byte4: return normalized ? VK_FORMAT_R8G8B8A8_SNORM : VK_FORMAT_R8G8B8A8_SINT;
            case ShaderDataType::UByte4: return normalized ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8G8B8A8_UINT;
            case ShaderDataType::Short4: return normalized ? VK_FORMAT_R16G16B16A16_SNORM : VK_FORMAT_R16G16B16A16_SINT;
            case ShaderDataType::UShort2: return normalized ? VK_FORMAT_R16G16_UNORM : VK_FORMAT_R16G16_UINT;
            case ShaderDataType::UShort4: return normalized ? VK_FORMAT_R16G16B16A16_UNORM : VK_FORMAT_R16G16B16A16_UINT;
            case ShaderDataType::Half2: return VK_FORMAT_R16G16_SFLOAT;
            case ShaderDataType::Half4: return VK_FORMAT_R16G16B16A16_SFLOAT;
            case ShaderDataType::Packed10_10_10_2: return VK_FORMAT_A2B10G10R10_SNORM_PACK32;
            case ShaderDataType::Float: return VK_FORMAT_R32_SFLOAT;
            case ShaderDataType::Float2: return VK_FORMAT_R32G32_SFLOAT;
            case ShaderDataType::Mat3:
            case ShaderDataType::Float3: return VK_FORMAT_R32G32B32_SFLOAT;
            case ShaderDataType::Mat4:
            case ShaderDataType::Float4: return VK_FORMAT_R32G32B32A32_SFLOAT;
            case ShaderDataType::Int: return VK_FORMAT_R32_SINT;
            case ShaderDataType::Int2: return VK_FORMAT_R32G32_SINT;
            case ShaderDataType::Int3: return VK_FORMAT_R32G32B32_SINT;
            case ShaderDataType::Int4: return VK_FORMAT_R32G32B32A32_SINT;
            case ShaderDataType::Bool: return VK_FORMAT_R8_UINT;
            default: throw std::invalid_argument("Unsupported Vulkan vertex attribute");
        }
    }

    static VkCompareOp Compare(CompareOp op)
    {
        switch (op)
        {
            case CompareOp::Less: return VK_COMPARE_OP_LESS;
            case CompareOp::LessOrEqual: return VK_COMPARE_OP_LESS_OR_EQUAL;
            case CompareOp::Greater: return VK_COMPARE_OP_GREATER;
            case CompareOp::GreaterOrEqual: return VK_COMPARE_OP_GREATER_OR_EQUAL;
            case CompareOp::Equal: return VK_COMPARE_OP_EQUAL;
            case CompareOp::NotEqual: return VK_COMPARE_OP_NOT_EQUAL;
            case CompareOp::Always: return VK_COMPARE_OP_ALWAYS;
            default: return VK_COMPARE_OP_NEVER;
        }
    }

    static VkStencilOp Stencil(StencilOp op)
    {
        switch (op)
        {
            case StencilOp::Zero: return VK_STENCIL_OP_ZERO;
            case StencilOp::Replace: return VK_STENCIL_OP_REPLACE;
            case StencilOp::IncrementClamp: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
            case StencilOp::DecrementClamp: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
            case StencilOp::Invert: return VK_STENCIL_OP_INVERT;
            case StencilOp::IncrementWrap: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
            case StencilOp::DecrementWrap: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
            default: return VK_STENCIL_OP_KEEP;
        }
    }

    VkPipeline GraphicsPipeline::Build(VkFormat color, bool window)
    {
        VkPipelineShaderStageCreateInfo stages[2]{};
        for (int i = 0; i < 2; ++i)
        {
            stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
            stages[i].module = i ? Shaders().Fragment : Shaders().Vertex;
            stages[i].pName = "main";
        }

        std::vector<VkVertexInputBindingDescription> bindings;
        std::vector<VkVertexInputAttributeDescription> attributes;
        for (uint32_t slot = 0; slot < Spec.GetVertexBufferCount(); ++slot)
        {
            const auto& layout = Spec.GetVertexLayout(slot);
            if (!layout.GetStride())
                continue;
            bindings.push_back({ slot, layout.GetStride(), layout.GetRate() == VertexRate::PerInstance ?
                                 VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX });
            for (auto& element : layout)
            {
                const uint32_t columns = element.Type == ShaderDataType::Mat4 ? 4 : element.Type == ShaderDataType::Mat3 ? 3 : 1;
                for (uint32_t i = 0; i < columns; ++i)
                    attributes.push_back({ static_cast<uint32_t>(attributes.size()), slot,
                                           VertexFormat(element.Type, element.Normalized),
                                           element.Offset + i * (element.Size / columns) });
            }
        }
        VkPipelineVertexInputStateCreateInfo vertex{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        vertex.vertexBindingDescriptionCount = static_cast<uint32_t>(bindings.size());
        vertex.pVertexBindingDescriptions = bindings.data();
        vertex.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
        vertex.pVertexAttributeDescriptions = attributes.data();

        VkPipelineInputAssemblyStateCreateInfo assembly{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
        assembly.topology = Spec.Topology == PrimitiveTopology::Lines ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST :
            Spec.Topology == PrimitiveTopology::TriangleStrip ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewport{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
        viewport.viewportCount = viewport.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        raster.cullMode = Spec.Cull == CullMode::Back ? VK_CULL_MODE_BACK_BIT :
                          Spec.Cull == CullMode::Front ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_NONE;
        raster.frontFace = window ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE;
        raster.lineWidth = 1.0f;
        raster.depthBiasEnable = Spec.DepthBiasSlope != 0.0f;
        raster.depthBiasSlopeFactor = Spec.DepthBiasSlope;
        VkPipelineMultisampleStateCreateInfo samples{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
        samples.rasterizationSamples = static_cast<VkSampleCountFlagBits>(Spec.Attachments.Samples);

        VkPipelineDepthStencilStateCreateInfo depth{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        depth.depthTestEnable = Spec.DepthTest;
        depth.depthWriteEnable = Spec.DepthWrite;
        depth.depthCompareOp = Compare(Spec.DepthCompare);
        const auto& stencil = Spec.Stencil;
        depth.stencilTestEnable = stencil.Enabled;
        depth.front = depth.back = { Stencil(stencil.FailOp), Stencil(stencil.PassOp), Stencil(stencil.DepthFailOp),
                                     Compare(stencil.Compare), stencil.ReadMask, stencil.WriteMask, 0 };
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = Spec.ColorWrite ? 0xf : 0;
        blend.blendEnable = Spec.Blend != BlendMode::None;
        blend.srcColorBlendFactor = Spec.Blend == BlendMode::Alpha ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE;
        // Alpha itself is added in full, so that the target ends up with the area covered.
        blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blend.dstColorBlendFactor = blend.dstAlphaBlendFactor = Spec.Blend == BlendMode::Additive ?
            VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        VkPipelineColorBlendStateCreateInfo colors{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        colors.attachmentCount = color == VK_FORMAT_UNDEFINED ? 0 : 1;
        colors.pAttachments = &blend;

        const VkDynamicState states[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_STENCIL_REFERENCE };
        VkPipelineDynamicStateCreateInfo dynamic{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
        dynamic.dynamicStateCount = 3;
        dynamic.pDynamicStates = states;
        VkPipelineRenderingCreateInfo rendering{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        rendering.colorAttachmentCount = colors.attachmentCount;
        rendering.pColorAttachmentFormats = &color;
        rendering.depthAttachmentFormat = GPU.FormatOf(Spec.Attachments.DepthStencil);
        if (Spec.Attachments.DepthStencil == RenderFormat::DepthStencil)
            rendering.stencilAttachmentFormat = rendering.depthAttachmentFormat;
        VkGraphicsPipelineCreateInfo info{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rendering };
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &vertex;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &samples;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &colors;
        info.pDynamicState = &dynamic;
        info.layout = Layout;
        VkPipeline pipeline{};
        Check(vkCreateGraphicsPipelines(GPU.Handle, GPU.Pipelines.Handle, 1, &info, nullptr, &pipeline), "vkCreateGraphicsPipelines");
        return pipeline;
    }
}
