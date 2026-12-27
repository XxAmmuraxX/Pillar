#include "Pillar/Renderer/ReflectionPainter.h"
#include "Pillar/Renderer/BounceLight.h"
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

        constexpr AttachmentFormats Lights{ RenderFormat::RGBA16F, RenderFormat::None };
        constexpr uint32_t Levels = 5; // Smaller pictures, each half as large as the one before

        // Numbers for GetTarget, which no other step uses
        enum Which : uint32_t { SurfacesTarget = 10, ResultTarget = 12, RaysTarget = 14, SmallerTarget = 16, BulbsTarget = 17 };

        DescriptorSetLayout Textures(uint32_t count)
        {
            std::vector<DescriptorBinding> bindings;
            for (uint32_t i = 0; i < count; ++i)
                bindings.push_back({ i, DescriptorType::SampledTexture, ShaderStage::Fragment });
            return DescriptorSetLayout(std::move(bindings));
        }

    }

    bool ReflectionPainter::IsReady(const DescriptorSetLayout& rayLayout)
    {
        if (!m_HasTried)
        {
            m_HasTried = true;
            namespace S = EmbeddedShaders;
            const auto create = [&](Step step, const char* name, const char* fragment, std::vector<DescriptorSetLayout> sets, const AttachmentFormats& formats) {
                PipelineSpecification spec;
                spec.DebugName = name;
                spec.ShaderProgram = Shader::Create(S::MirrorVertex, fragment);
                spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
                spec.Layout.Sets = std::move(sets);
                if (step == Depth)
                {
                    spec.DepthTest = spec.DepthWrite = true;
                    spec.DepthCompare = CompareOp::Always;
                }
                else
                    spec.Layout.PushConstants = { sizeof(Constants), ShaderStage::Fragment };
                spec.Attachments = formats;
                m_Pipelines[step] = spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
            };
            create(Depth, "Mirrors, depth", S::MirrorDepthFragment, { Textures(1) }, SurfaceFormats);
            create(Rays, "Mirrors, rays", S::MirrorRaysFragment, { rayLayout, BounceLight::GetWorkLayout(), Textures(2) }, Lights);
            create(Bulbs, "Mirrors, bulbs", S::MirrorBulbsFragment, { rayLayout, BounceLight::GetWorkLayout(), Textures(2) }, Lights);
            create(Shrink, "Mirrors, smaller", S::MirrorShrinkFragment, { Textures(1) }, Lights);
            create(Spread, "Mirrors, spread", S::MirrorSpreadFragment, { Textures(3 + Levels) }, Lights);
        }
        return std::all_of(std::begin(m_Pipelines), std::end(m_Pipelines), [](const auto& pipeline) { return pipeline != nullptr; });
    }

    std::shared_ptr<Framebuffer> ReflectionPainter::GetSurfaces(const GetTarget& getTarget, Extent2D size, bool isGlass)
    {
        return getTarget(size, SurfaceFormats, SurfacesTarget + isGlass);
    }

    std::shared_ptr<Framebuffer> ReflectionPainter::GetResult(const GetTarget& getTarget, Extent2D size, bool isGlass)
    {
        return getTarget(size, Lights, ResultTarget + isGlass);
    }

    void ReflectionPainter::DrawDepth(CommandList& commands, const std::shared_ptr<Framebuffer>& solid, const VertexBuffer& triangle)
    {
        commands.BindPipeline(*m_Pipelines[Depth]);
        commands.BindDescriptorSet(0, DescriptorSet::Create(m_Pipelines[Depth]->GetSpecification().Layout.Sets[0], { DescriptorWrite::DepthAttachment(0, solid) }));
        commands.BindVertexBuffer(triangle);
        commands.Draw(3);
    }

    bool ReflectionPainter::Draw(CommandList& commands, const Scene& scene, const std::shared_ptr<Framebuffer>& surfaces, bool isGlass, const Area& area, const GetTarget& getTarget)
    {
        const Extent2D size{ surfaces->GetWidth(), surfaces->GetHeight() };
        const auto rays = getTarget(size, Lights, RaysTarget + isGlass), result = GetResult(getTarget, size, isGlass);
        const glm::mat4& lens = scene.Projection;
        const float pixels = std::abs(lens[1][1]) * 0.5f * size.Height, spread = std::max(scene.Look.Spread, 0.0f);
        // Glass is so smooth that it hardly needs any smaller pictures. The same formula as at the end of MirrorSpreadFragment
        const float widest = 3.0f * area.Roughest * area.Roughest * spread * pixels;
        const uint32_t levels = std::min(static_cast<uint32_t>(std::log2(std::max(widest * 0.42f, 1.0f)) + 0.5f), Levels);
        std::array<std::shared_ptr<Framebuffer>, Levels> smaller;
        Extent2D half = size;
        for (uint32_t i = 0; i < levels; ++i)
        {
            half = { std::max(half.Width / 2, 1u), std::max(half.Height / 2, 1u) };
            smaller[i] = getTarget(half, Lights, SmallerTarget);
            if (!smaller[i])
                return false;
        }
        // Only what isn't smooth needs them. In a mirror, one sees the bulb itself.
        const auto bulbs = scene.HasBulbs && area.Roughest > 0.05f ? getTarget(size, Lights, BulbsTarget) : rays;
        if (!rays || !result || !bulbs)
            return false;

        const bool isPerspective = lens[2][3] != 0.0f;
        Constants constants{ scene.Sky[0], scene.Sky[1], scene.Sky[2], scene.Sky[3], scene.Sky[4], scene.Sky[5] };
        // Depth to distance: w / (depth + z), or without perspective (depth + z) * w
        const glm::vec2 toDistance = isPerspective ? glm::vec2(lens[2][2], lens[3][2]) : glm::vec2(-lens[3][2], -1.0f / lens[2][2]);
        constants.Lens = { toDistance, pixels, (scene.HasSky ? 1.0f : 0.0f) + (scene.HasGlass ? 2.0f : 0.0f) + (scene.SunHasShadows ? 4.0f : 0.0f) + (bulbs != rays ? 8.0f : 0.0f) };
        constants.Mirror = { scene.Look.Roughest, scene.Look.Reach, spread, 0.0f };

        // Times is how much smaller than the picture this one is, as a power of 2.
        const auto draw = [&](Step step, const char* name, const std::shared_ptr<Framebuffer>& to, uint32_t times, float nothing, std::vector<DescriptorWrite> from) {
            RenderPassInfo pass;
            pass.Name = name;
            pass.Target = to.get();
            pass.ClearColor = true;
            pass.ClearColorValue = { 0.0f, 0.0f, 0.0f, nothing };
            commands.BeginRenderPass(pass);
            const glm::ivec2 low = glm::max((area.Low >> static_cast<int>(times)) - 1, 0), high = (area.High >> static_cast<int>(times)) + 2;
            commands.SetScissor(low.x, low.y, std::min<uint32_t>(high.x, to->GetWidth()) - std::min<uint32_t>(low.x, to->GetWidth()),
                                std::min<uint32_t>(high.y, to->GetHeight()) - std::min<uint32_t>(low.y, to->GetHeight()));
            const auto& sets = m_Pipelines[step]->GetSpecification().Layout.Sets;
            commands.BindPipeline(*m_Pipelines[step]);
            if (step == Rays || step == Bulbs)
            {
                commands.BindDescriptorSet(0, scene.RaySet);
                commands.BindDescriptorSet(1, scene.WorkSet);
            }
            commands.BindDescriptorSet(static_cast<uint32_t>(sets.size() - 1), DescriptorSet::Create(sets.back(), std::move(from)));
            commands.SetPushConstants(constants);
            commands.BindVertexBuffer(scene.Triangle);
            commands.Draw(3);
            commands.EndRenderPass();
        };
        draw(Rays, "Mirrors: rays", rays, 0, -1.0f, { DescriptorWrite::ColorAttachment(0, surfaces), DescriptorWrite::DepthAttachment(1, surfaces) });
        for (uint32_t i = 0; i < levels; ++i)
        {
            constants.Mirror.w = static_cast<float>(i);
            draw(Shrink, "Mirrors: spread", smaller[i], i + 1, 0.0f, { DescriptorWrite::ColorAttachment(0, i == 0 ? rays : smaller[i - 1]) });
        }
        std::vector<DescriptorWrite> all{ DescriptorWrite::ColorAttachment(0, surfaces), DescriptorWrite::ColorAttachment(1, rays) };
        for (uint32_t i = 0; i < Levels; ++i)
            all.push_back(DescriptorWrite::ColorAttachment(2 + i, i < levels ? smaller[i] : rays));
        all.push_back(DescriptorWrite::ColorAttachment(2 + Levels, bulbs));
        if (bulbs != rays)
            draw(Bulbs, "Mirrors: bulbs", bulbs, 0, 0.0f, { DescriptorWrite::ColorAttachment(0, surfaces), DescriptorWrite::DepthAttachment(1, surfaces) });
        draw(Spread, "Mirrors: spread", result, 0, 0.0f, std::move(all));
        return true;
    }

}
