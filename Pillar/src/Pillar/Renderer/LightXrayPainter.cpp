#include "Pillar/Renderer/LightXrayPainter.h"
#include "Pillar/Renderer/BounceLight.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/LampGrid.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Renderer/UniformBuffer.h"

#include <algorithm>
#include <cmath>

namespace Pillar {

    namespace {

        // As in the shaders
        constexpr uint32_t SunRays = 256, PathEnds = 6, MaxPaths = 2048, SpotSize = 16 + LampGrid::MaxLamps;
        constexpr uint32_t SpotLines = LampGrid::MaxLamps + 34, LampLines = 96, LampsWithReach = 8;
        enum Lines { Ways, SpotWays, Reaches, PointWays };
        enum Balls { LampBalls, PointBalls };

        constexpr AttachmentFormats Traced{ RenderFormat::RGBA16F, RenderFormat::None };

        // The block Xray of the shaders
        struct Constants
        {
            glm::vec4 Rays, Look, Eye, Spot, Way;
            glm::uvec4 Lamps[LampGrid::MaxLamps / 4];
        };

        const DescriptorSetLayout OwnLayout{ { 0, DescriptorType::UniformBuffer, ShaderStage::Fragment } };
        const DescriptorSetLayout BoxLayout{ { 0, DescriptorType::UniformBuffer, ShaderStage::AllGraphics },
                                             { 9, DescriptorType::UniformBuffer, ShaderStage::AllGraphics } };
        const DescriptorSetLayout DrawLayout{ { 0, DescriptorType::UniformBuffer, ShaderStage::AllGraphics }, { 1, DescriptorType::UniformBuffer, ShaderStage::AllGraphics },
                                              { 2, DescriptorType::UniformBuffer, ShaderStage::AllGraphics }, { 3, DescriptorType::SampledTexture, ShaderStage::AllGraphics },
                                              { 4, DescriptorType::SampledTexture, ShaderStage::AllGraphics }, { 5, DescriptorType::SampledTexture, ShaderStage::AllGraphics },
                                              { 6, DescriptorType::SampledTexture, ShaderStage::AllGraphics }, { 7, DescriptorType::SampledTexture, ShaderStage::AllGraphics } };

        std::shared_ptr<Pipeline> CreateTrace(const char* name, const char* fragment, const DescriptorSetLayout& rays)
        {
            PipelineSpecification spec;
            spec.DebugName = name;
            spec.ShaderProgram = Shader::Create(EmbeddedShaders::MeshCompositeVertex, fragment);
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            spec.Layout.Sets = { rays, BounceLight::GetWorkLayout(), OwnLayout };
            spec.Attachments = Traced;
            return spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
        }

    }

    uint32_t LightXrayPainter::GetSize() { return sizeof(Constants); }

    void LightXrayPainter::Prepare(CommandList& commands, const Scene& scene)
    {
        Forget();
        m_Look = scene.Look;
        if (!scene.RaySet || !scene.WorkSet)
            m_Look.Rays = m_Look.Spot = m_Look.Points = m_Look.PointRays = false;
        if (!scene.Bounces)
            m_Look.Points = m_Look.PointRays = false;
        const bool needsSpot = m_Look.Spot || m_Look.PointRays;
        if ((m_Look.Rays || needsSpot) && !m_HasTried)
        {
            m_HasTried = true;
            m_TracePaths = CreateTrace("Light X-ray, ways", EmbeddedShaders::XrayPathsFragment, scene.RayLayout);
            m_TraceSpot = CreateTrace("Light X-ray, spot", EmbeddedShaders::XraySpotFragment, scene.RayLayout);
            m_Paths = Framebuffer::Create({ PathEnds * 2, MaxPaths, Traced });
            m_Spot = Framebuffer::Create({ SpotSize, 1, Traced });
        }
        if ((m_Look.Rays || needsSpot) && (!m_TracePaths || !m_TraceSpot || !m_Paths || !m_Spot))
            m_Look.Rays = m_Look.Spot = m_Look.PointRays = false;

        // The closest lamps send rays. Of all of them, the one that the camera looks at is the most interesting.
        std::vector<std::pair<float, uint32_t>> lamps;
        for (uint32_t i = 0; i < scene.AllLamps.size(); ++i)
            if (scene.AllLamps[i].HasPlace)
                lamps.push_back({ glm::distance(scene.AllLamps[i].Position, scene.Eye), i });
        std::sort(lamps.begin(), lamps.end());
        Constants constants{};
        uint32_t ahead = 0;
        float best = 0.9f; // At most this far from the middle, as a cosine
        for (uint32_t i = 0; i < lamps.size(); ++i)
        {
            constants.Lamps[i / 4][i % 4] = lamps[i].second;
            const float facing = glm::dot(scene.AllLamps[lamps[i].second].Position - scene.Eye, scene.Forward) / std::max(lamps[i].first, 1e-3f);
            if (facing > best)
                best = facing, ahead = i;
        }
        const uint32_t each = std::clamp(m_Look.RaysPerLamp, 1u, 256u), sending = std::min<uint32_t>(static_cast<uint32_t>(lamps.size()), (MaxPaths - SunRays) / each);
        m_LampCount = static_cast<uint32_t>(scene.AllLamps.size());
        m_PathCount = SunRays + sending * each;
        m_RayCount = scene.Bounces ? scene.Bounces->GetRayCount() : 0;
        m_BoxCount = scene.Bounces ? static_cast<uint32_t>(scene.Bounces->GetConstants().Info.x) : 0;
        constants.Rays = { each, std::min(m_Look.RayBounces, PathEnds - 2), sending, std::max(m_Look.SunRaysApart, 0.01f) };
        constants.Look = { scene.Size.Width, scene.Size.Height, std::fmod(m_Look.Time, 1000.0f), scene.Exposure };
        constants.Eye = glm::vec4(scene.Eye, m_Look.Box < 0 ? -1.0f : static_cast<float>(m_Look.Box));
        constants.Spot = glm::vec4(m_Look.SpotEye, needsSpot ? 1.0f : 0.0f);
        const float length = glm::length(m_Look.SpotWay);
        constants.Way = glm::vec4(length > 0.0f ? m_Look.SpotWay / length : scene.Forward, static_cast<float>(ahead));
        scene.Own->SetData(&constants, sizeof(constants));

        const auto trace = [&](const char* name, const std::shared_ptr<Pipeline>& pipeline, const std::shared_ptr<Framebuffer>& target, uint32_t rows) {
            RenderPassInfo pass;
            pass.Name = name;
            pass.Target = target.get();
            commands.BeginRenderPass(pass);
            commands.BindPipeline(*pipeline);
            commands.BindDescriptorSet(0, scene.RaySet);
            commands.BindDescriptorSet(1, scene.WorkSet);
            commands.BindDescriptorSet(2, DescriptorSet::Create(OwnLayout, { DescriptorWrite::Uniform(0, scene.Own) }));
            commands.BindVertexBuffer(scene.Triangle);
            commands.SetScissor(0, 0, target->GetWidth(), rows);
            commands.Draw(3);
            commands.EndRenderPass();
        };
        if (m_Look.Rays)
            trace("Light X-ray: ways", m_TracePaths, m_Paths, m_PathCount);
        if (needsSpot)
            trace("Light X-ray: spot", m_TraceSpot, m_Spot, 1);

        const auto image = [&](uint32_t binding, bool isUsed, const std::shared_ptr<Framebuffer>& target) {
            return isUsed ? DescriptorWrite::ColorAttachment(binding, target) : DescriptorWrite::Sampled(binding, scene.White);
        };
        const bool hasPoints = m_Look.Points || m_Look.PointRays;
        const std::shared_ptr<Framebuffer> none;
        m_BoxSet = DescriptorSet::Create(BoxLayout, { DescriptorWrite::Uniform(0, scene.Constants), DescriptorWrite::Uniform(9, scene.Boxes) });
        m_Set = DescriptorSet::Create(DrawLayout, { DescriptorWrite::Uniform(0, scene.Own), DescriptorWrite::Uniform(1, scene.Lamps), DescriptorWrite::Uniform(2, scene.Work),
                                                    image(3, m_Look.Rays, m_Paths), image(4, needsSpot, m_Spot),
                                                    image(5, hasPoints, hasPoints ? scene.Bounces->GetRays() : none),
                                                    image(6, hasPoints, hasPoints ? scene.Bounces->GetLight() : none),
                                                    image(7, hasPoints, hasPoints ? scene.Bounces->GetPlaces() : none) });
    }

    const LightXrayPainter::Set* LightXrayPainter::GetPipelines(const AttachmentFormats& formats)
    {
        const auto known = std::find_if(m_Pipelines.begin(), m_Pipelines.end(), [&](const Set& set) { return set.Formats == formats; });
        if (known != m_Pipelines.end())
            return &*known;
        Set set;
        set.Formats = formats;
        const bool hasDepth = formats.DepthStencil != RenderFormat::None;
        const auto lines = Shader::Create(EmbeddedShaders::XrayLinesVertex, EmbeddedShaders::XrayLinesFragment);
        const auto balls = Shader::Create(EmbeddedShaders::XrayBallsVertex, EmbeddedShaders::XrayBallsFragment);
        const auto dim = Shader::Create(EmbeddedShaders::MeshCompositeVertex, EmbeddedShaders::XrayDimFragment);
        for (int kind = 0; kind < KindCount; ++kind)
        {
            PipelineSpecification spec;
            spec.DebugName = "Light X-ray";
            spec.Blend = BlendMode::Alpha;
            spec.Attachments = formats;
            spec.Layout.PushConstants = { sizeof(glm::vec4), kind == Dim ? ShaderStage::Fragment : ShaderStage::AllGraphics };
            if (kind == Dim)
            {
                spec.ShaderProgram = dim;
                spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            }
            else
            {
                spec.ShaderProgram = kind == LinesBehind || kind == LinesInFront ? lines : balls;
                spec.Layout.Sets = { BoxLayout, DrawLayout };
                spec.DepthTest = hasDepth;
                spec.DepthCompare = kind == LinesBehind || kind == BallsBehind ? CompareOp::Less : CompareOp::GreaterOrEqual;
                spec.DepthWrite = hasDepth && kind == BallsInFront;
            }
            set.Pipelines[kind] = spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
        }
        m_Pipelines.push_back(std::move(set));
        return &m_Pipelines.back();
    }

    void LightXrayPainter::Draw(CommandList& commands, const VertexBuffer& triangle)
    {
        if (!m_Set || !m_BoxSet)
            return;
        const AttachmentFormats formats = commands.GetTargetFormats();
        const Set& set = *GetPipelines(formats);
        if (std::any_of(set.Pipelines.begin(), set.Pipelines.end(), [](const auto& pipeline) { return !pipeline; }))
            return;
        const auto use = [&](Kind kind) {
            commands.BindPipeline(*set.Pipelines[kind]);
            commands.BindDescriptorSet(0, m_BoxSet);
            commands.BindDescriptorSet(1, m_Set);
        };
        if (m_Look.Dims > 0.0f)
        {
            commands.BindPipeline(*set.Pipelines[Dim]);
            commands.SetPushConstants(glm::vec4(std::min(m_Look.Dims, 1.0f), 0.0f, 0.0f, 0.0f));
            commands.BindVertexBuffer(triangle);
            commands.Draw(3);
        }
        const auto lines = [&](Kind kind, float shows) {
            use(kind);
            const auto draw = [&](Lines which, bool isOn, uint32_t count, float hidden = 0.0f) {
                if (!isOn || !count)
                    return;
                commands.SetPushConstants(glm::vec4(which, shows, hidden, 0.0f));
                commands.Draw(count * 6);
            };
            draw(Reaches, m_Look.Lamps, std::min(m_LampCount, LampsWithReach) * LampLines, m_Look.Rays ? 0.6f : 0.0f); // Rays matter more.
            draw(PointWays, m_Look.PointRays, m_RayCount);
            // Where hundreds of them cross each other, each one is a little fainter.
            draw(Ways, m_Look.Rays, m_PathCount * (PathEnds - 1), 1.0f - std::clamp(std::sqrt(400.0f / std::max(m_PathCount - SunRays, 1u)), 0.4f, 1.0f));
            draw(SpotWays, m_Look.Spot, SpotLines);
        };
        const auto balls = [&](Kind kind, float shows) {
            use(kind);
            const auto draw = [&](Balls which, bool isOn, uint32_t count) {
                if (!isOn || !count)
                    return;
                commands.SetPushConstants(glm::vec4(which, shows, 0.0f, 0.0f));
                commands.Draw(count * 6);
            };
            draw(PointBalls, m_Look.Points, m_BoxCount * BounceLight::PointsPerBox);
            draw(LampBalls, m_Look.Lamps, m_LampCount);
        };
        const float through = std::clamp(m_Look.ThroughWalls, 0.0f, 1.0f);
        if (through > 0.0f && formats.DepthStencil != RenderFormat::None)
        {
            lines(LinesBehind, through);
            balls(BallsBehind, through);
        }
        balls(BallsInFront, 1.0f);
        lines(LinesInFront, 1.0f);
    }

}
