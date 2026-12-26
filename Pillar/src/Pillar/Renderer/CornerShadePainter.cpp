#include "Pillar/Renderer/CornerShadePainter.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/DescriptorSet.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Pipeline.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Pillar {

    namespace {

        constexpr AttachmentFormats Distances{ RenderFormat::R32F, RenderFormat::None }, Shades{ RenderFormat::RG16F, RenderFormat::None };

        // The block Corners of the shaders
        struct Constants
        {
            glm::vec4 Lens, Size, Reach;
        };

    }

    bool CornerShadePainter::IsReady()
    {
        if (!m_HasTried)
        {
            m_HasTried = true;
            namespace S = EmbeddedShaders;
            constexpr struct { const char *Name, *Fragment; uint32_t Textures; } steps[StepCount] = {
                { "Corners, distances", S::CornerDistancesSamplesFragment, 1 }, { "Corners, distances", S::CornerDistancesFragment, 1 },
                { "Corners, smaller", S::CornerShrinkFragment, 1 }, { "Corners, shade", S::CornerShadeFragment, 2 }, { "Corners, smooth", S::CornerSmoothFragment, 1 } };
            for (int i = 0; i < StepCount; ++i)
            {
                PipelineSpecification spec;
                spec.DebugName = steps[i].Name;
                spec.ShaderProgram = Shader::Create(S::MeshCompositeVertex, steps[i].Fragment);
                spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
                std::vector<DescriptorBinding> bindings;
                for (uint32_t texture = 0; texture < steps[i].Textures; ++texture)
                    bindings.push_back({ texture, DescriptorType::SampledTexture, ShaderStage::Fragment });
                spec.Layout.Sets = { DescriptorSetLayout(std::move(bindings)) };
                spec.Layout.PushConstants = { sizeof(Constants), ShaderStage::Fragment };
                spec.Attachments = i >= Shade ? Shades : Distances;
                m_Pipelines[i] = spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
            }
        }
        return std::all_of(std::begin(m_Pipelines), std::end(m_Pipelines), [](const auto& pipeline) { return pipeline != nullptr; });
    }

    std::shared_ptr<Framebuffer> CornerShadePainter::GetResult(const GetTarget& getTarget, Extent2D size) { return getTarget(size, Shades, 0); }

    void CornerShadePainter::Draw(CommandList& commands, const CornerShade& look, const glm::mat4& projection, const std::shared_ptr<Framebuffer>& depth,
                                  const GetTarget& getTarget, const VertexBuffer& triangle)
    {
        const Extent2D size{ depth->GetWidth(), depth->GetHeight() };
        // Half as large, and right of it even smaller ones. Things farther beside a pixel are looked up there, which is a
        // lot faster than jumping around in the large picture.
        const auto distances = getTarget(size, Distances, 1), smaller = getTarget({ std::max(size.Width / 2 + size.Width / 4, 1u), std::max(size.Height / 2, 1u) }, Distances, 2);
        const auto rough = getTarget(size, Shades, 3), result = GetResult(getTarget, size);
        if (!IsReady() || !distances || !smaller || !rough || !result)
            return;

        const bool isPerspective = projection[2][3] != 0.0f;
        const glm::vec2 pixel = glm::vec2(2.0f / size.Width, 2.0f / size.Height) / glm::abs(glm::vec2(projection[0][0], projection[1][1]));
        Constants constants;
        // Depth to distance: w / (depth + z), or without perspective (depth + z) * w
        constants.Lens = isPerspective ? glm::vec4(pixel, projection[2][2], projection[3][2]) : glm::vec4(pixel, -projection[3][2], -1.0f / projection[2][2]);
        const float radius = std::max(look.Radius, 1e-3f);
        constants.Size = { size.Width, size.Height, isPerspective, radius / pixel.y };
        constants.Reach = { radius, std::max(look.Thickness, 1e-3f), 0.3f * size.Height, 0.0f };

        const auto draw = [&](Step step, const std::shared_ptr<Framebuffer>& to, std::vector<DescriptorWrite> from) {
            RenderPassInfo pass;
            pass.Name = "Dark corners";
            pass.Target = to.get();
            commands.BeginRenderPass(pass);
            commands.BindPipeline(*m_Pipelines[step]);
            commands.BindDescriptorSet(0, DescriptorSet::Create(m_Pipelines[step]->GetSpecification().Layout.Sets[0], std::move(from)));
            commands.SetPushConstants(constants);
            commands.BindVertexBuffer(triangle);
            commands.Draw(3);
            commands.EndRenderPass();
        };
        draw(depth->GetSpecification().Attachments.Samples > 1 ? PickSample : PickOnly, distances, { DescriptorWrite::DepthAttachment(0, depth) });
        draw(Shrink, smaller, { DescriptorWrite::ColorAttachment(0, distances) });
        draw(Shade, rough, { DescriptorWrite::ColorAttachment(0, distances), DescriptorWrite::ColorAttachment(1, smaller) });
        draw(Smooth, result, { DescriptorWrite::ColorAttachment(0, rough) });
    }

}
