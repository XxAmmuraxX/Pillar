#include "Pillar/Renderer/BeamPainter.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/DescriptorSet.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/LampGrid.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/RayScene.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Pillar {

    namespace {

        constexpr AttachmentFormats Lights{ RenderFormat::RGBA16F, RenderFormat::None }, Distances{ RenderFormat::R32F, RenderFormat::None };

        // Numbers for GetTarget, which no other step uses
        enum Which : uint32_t { ResultTarget = 20, RoughTarget, DistancesTarget };

        // The block Beams of the shaders
        struct Constants
        {
            glm::vec4 Right, Up, Ahead, Eye, Air, Lamp;
        };
        static_assert(sizeof(Constants) <= 128, "All graphics cards allow this much, and some no more.");

        DescriptorSetLayout Textures(uint32_t count)
        {
            std::vector<DescriptorBinding> bindings;
            for (uint32_t i = 0; i < count; ++i)
                bindings.push_back({ i, DescriptorType::SampledTexture, ShaderStage::Fragment });
            return DescriptorSetLayout(std::move(bindings));
        }

        Extent2D Halve(Extent2D size) { return { (size.Width + 1) / 2, (size.Height + 1) / 2 }; }

    }

    bool BeamPainter::IsReady(const DescriptorSetLayout& layout, const DescriptorSetLayout& rayLayout)
    {
        if (!m_HasTried)
        {
            m_HasTried = true;
            namespace S = EmbeddedShaders;
            const auto create = [&](Step step, const char* name, const char* fragment, std::vector<DescriptorSetLayout> sets, const AttachmentFormats& formats, BlendMode blend = BlendMode::None) {
                PipelineSpecification spec;
                spec.DebugName = name;
                spec.ShaderProgram = Shader::Create(S::MirrorVertex, fragment);
                spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
                spec.Layout.Sets = std::move(sets);
                spec.Layout.PushConstants = { sizeof(Constants), ShaderStage::Fragment };
                spec.Blend = blend;
                spec.Attachments = formats;
                m_Pipelines[step] = spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
            };
            create(PickSample, "Beams, distances", S::BeamDistancesSamplesFragment, { Textures(1) }, Distances);
            create(PickOnly, "Beams, distances", S::BeamDistancesFragment, { Textures(1) }, Distances);
            create(Lamp, "Beams, lamp", S::BeamLampFragment, { layout, Textures(1) }, Lights, BlendMode::Additive);
            create(Sun, "Beams, sun", S::BeamSunFragment, { layout, Textures(1) }, Lights, BlendMode::Additive);
            create(Smooth, "Beams, smooth", S::BeamSmoothFragment, { Textures(2) }, Lights);
            if (RayScene::IsSupported())
                create(LampRays, "Beams, lamp with rays", S::BeamLampRaysFragment, { rayLayout, Textures(1) }, Lights, BlendMode::Additive);
        }
        for (int i = 0; i < StepCount; ++i)
            if (!m_Pipelines[i] && (i != LampRays || RayScene::IsSupported()))
                return false;
        return true;
    }

    std::shared_ptr<Framebuffer> BeamPainter::GetResult(const GetTarget& getTarget, Extent2D size) { return getTarget(Halve(size), Lights, ResultTarget); }
    std::shared_ptr<Framebuffer> BeamPainter::GetDistances(const GetTarget& getTarget, Extent2D size) { return getTarget(Halve(size), Distances, DistancesTarget); }

    uint32_t BeamPainter::Draw(CommandList& commands, const Scene& scene, const std::shared_ptr<Framebuffer>& depth, const GetTarget& getTarget)
    {
        const Extent2D size{ depth->GetWidth(), depth->GetHeight() }, half = Halve(size);
        const auto distances = GetDistances(getTarget, size), rough = getTarget(half, Lights, RoughTarget), result = GetResult(getTarget, size);
        if (!distances || !rough || !result)
            return 0;

        const LightBeams& look = scene.Look;
        const glm::mat4& lens = scene.Projection;
        // Depth to distance: w / (depth + z), or without perspective (depth + z) * w
        const glm::vec2 toDistance = lens[2][3] != 0.0f ? glm::vec2(lens[2][2], lens[3][2]) : glm::vec2(-lens[3][2], -1.0f / lens[2][2]);
        Constants constants;
        constants.Right = glm::vec4(glm::vec3(scene.Right), look.Strength);
        constants.Up = glm::vec4(glm::vec3(scene.Up), std::clamp(look.Forward, 0.0f, 0.95f));
        constants.Ahead = scene.Ahead;
        constants.Eye = glm::vec4(scene.Eye, look.Reach);
        constants.Air = { std::max(look.Dust, 0.0f), std::clamp(look.Uneven, 0.0f, 1.0f), look.Time, std::clamp(look.Steps, 1u, 64u) };
        constants.Lamp = { 0.0f, scene.ShadowCount, toDistance };

        const auto begin = [&](const char* name, const std::shared_ptr<Framebuffer>& to, bool clears) {
            RenderPassInfo pass;
            pass.Name = name;
            pass.Target = to.get();
            pass.ClearColor = clears;
            pass.ClearColorValue = glm::vec4(0.0f);
            commands.BeginRenderPass(pass);
        };
        const auto bind = [&](Step step, std::vector<DescriptorWrite> from) {
            const auto& sets = m_Pipelines[step]->GetSpecification().Layout.Sets;
            commands.BindPipeline(*m_Pipelines[step]);
            if (sets.size() > 1)
                commands.BindDescriptorSet(0, scene.Set);
            commands.BindDescriptorSet(static_cast<uint32_t>(sets.size() - 1), DescriptorSet::Create(sets.back(), std::move(from)));
            commands.SetPushConstants(constants);
            commands.BindVertexBuffer(scene.Triangle);
        };

        begin("Beams: distances", distances, false);
        bind(depth->GetSpecification().Attachments.Samples > 1 ? PickSample : PickOnly, { DescriptorWrite::DepthAttachment(0, depth) });
        commands.Draw(3);
        commands.EndRenderPass();

        uint32_t count = 0;
        begin("Beams: light", rough, true);
        if (scene.SunShines && look.Sun > 0.0f)
        {
            constants.Lamp.x = look.Sun;
            bind(Sun, { DescriptorWrite::ColorAttachment(0, distances) });
            commands.Draw(3);
            ++count;
        }
        bool isBound = false;
        for (uint32_t i = 0; i < scene.Lamps.GetCount(); ++i)
        {
            const glm::uvec4& tiles = scene.Lamps.GetTiles(i); // Only there the camera can see any of its light.
            if (scene.Lamps.GetConstants().Lamps[i].Place.w < 0.0f || scene.Lamps.GetInAir(i) <= 0.0f || tiles.x >= tiles.z || tiles.y >= tiles.w)
                continue;
            if (!isBound)
                bind(scene.LampsSendRays ? LampRays : Lamp, { DescriptorWrite::ColorAttachment(0, distances) });
            isBound = true;
            const auto place = [](uint32_t tile, uint32_t all, uint32_t pixels, int more) {
                return static_cast<uint32_t>(std::clamp(static_cast<int>(static_cast<uint64_t>(tile) * pixels / all) + more, 0, static_cast<int>(pixels)));
            };
            const uint32_t left = place(tiles.x, LampGrid::Columns, half.Width, -1), right = place(tiles.z, LampGrid::Columns, half.Width, 2);
            const uint32_t bottom = place(tiles.y, LampGrid::Rows, half.Height, -1), top = place(tiles.w, LampGrid::Rows, half.Height, 2);
            commands.SetScissor(left, bottom, right - left, top - bottom);
            constants.Lamp.x = static_cast<float>(i);
            constants.Right.w = look.Strength * scene.Lamps.GetInAir(i);
            commands.SetPushConstants(constants);
            commands.Draw(3);
            ++count;
        }
        commands.EndRenderPass();

        begin("Beams: smooth", result, false);
        bind(Smooth, { DescriptorWrite::ColorAttachment(0, rough), DescriptorWrite::ColorAttachment(1, distances) });
        commands.Draw(3);
        commands.EndRenderPass();
        return count;
    }

}
