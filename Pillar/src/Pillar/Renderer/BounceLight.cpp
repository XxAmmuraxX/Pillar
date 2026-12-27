#include "Pillar/Renderer/BounceLight.h"
#include "Pillar/Logger.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/LampGrid.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/RayScene.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Renderer/UniformBuffer.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace Pillar {

    namespace {

        // How large the small pictures of a point are, as in the shaders
        constexpr uint32_t LightSize = 8, DistanceSize = 16;
        constexpr uint32_t Columns = 16 * 8, Rows = 16; // Points in the images, for each box
        constexpr uint32_t NearRows = 24;
        constexpr float FarAway = 1000.0f;

        constexpr AttachmentFormats Format{ RenderFormat::RGBA16F, RenderFormat::None }, TwoNumbers{ RenderFormat::RG16F, RenderFormat::None };

        // Both are blocks of the shaders.
        struct Work
        {
            uint64_t Parts = 0, Unused = 0;
            glm::uvec4 New[BounceLight::MaxBoxes]{};
            glm::vec4 Info{ 0.0f }; // Lamps, the number of the picture, rays of a point, and how far they go
            glm::vec4 Ways[BounceLight::MaxRays]{};
        };
        struct WorkLamps
        {
            struct Lamp
            {
                LampGrid::Constants::Lamp Light;
                glm::vec4 Shadow;
                glm::vec4 Bulb;
            };
            Lamp Lamps[LampGrid::MaxLamps];
        };

        const DescriptorSetLayout WorkLayout{ { 0, DescriptorType::UniformBuffer, ShaderStage::Fragment },
                                              { 1, DescriptorType::UniformBuffer, ShaderStage::Fragment },
                                              { 2, DescriptorType::SampledTexture, ShaderStage::Fragment } };
        const DescriptorSetLayout BoxLayout{ { 9, DescriptorType::UniformBuffer, ShaderStage::Fragment } };
        const DescriptorSetLayout SumLayout{ { 0, DescriptorType::UniformBuffer, ShaderStage::Fragment },
                                             { 1, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                             { 2, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                             { 3, DescriptorType::SampledTexture, ShaderStage::Fragment } };

        std::shared_ptr<Pipeline> CreatePass(const char* name, const char* fragment, std::vector<DescriptorSetLayout> sets, uint32_t constants, const AttachmentFormats& format = Format)
        {
            PipelineSpecification spec;
            spec.DebugName = name;
            spec.ShaderProgram = Shader::Create(EmbeddedShaders::MeshCompositeVertex, fragment);
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            spec.Layout.Sets = std::move(sets);
            if (constants)
                spec.Layout.PushConstants = { constants, ShaderStage::Fragment };
            spec.Attachments = format;
            return spec.ShaderProgram ? Pipeline::Create(spec) : nullptr;
        }

    }

    BounceLight::BounceLight() = default;
    BounceLight::~BounceLight() = default;
    BounceLight::BounceLight(BounceLight&&) noexcept = default;
    BounceLight& BounceLight::operator=(BounceLight&&) noexcept = default;

    bool BounceLight::IsSupported() { return RayScene::IsSupported(); }
    uint32_t BounceLight::GetWorkSize() { return sizeof(Work); }
    uint32_t BounceLight::GetLampsSize() { return sizeof(WorkLamps); }
    const DescriptorSetLayout& BounceLight::GetWorkLayout() { return WorkLayout; }

    std::vector<SceneLamp> BounceLight::FindLamps(const BounceLight* bounces, const std::vector<SceneLamp>& all, std::vector<uint32_t>* numbers)
    {
        std::vector<SceneLamp> result;
        for (const SceneLamp& lamp : all)
            if (result.size() < LampGrid::MaxLamps && lamp.Intensity > 0.0f && (!lamp.HasPlace || (lamp.Range > 0.0f && (!bounces || bounces->Touches(lamp.Position, lamp.Range)))))
            {
                result.push_back(lamp);
                if (numbers)
                    numbers->push_back(static_cast<uint32_t>(&lamp - all.data()));
            }
        return result;
    }

    void BounceLight::Upload(const BounceLight* bounces, const std::vector<SceneLamp>& all, const std::vector<glm::vec2>& maps, const std::vector<glm::vec4>& bulbs, uint64_t parts, UniformBuffer& workBuffer, UniformBuffer& lampBuffer)
    {
        WorkLamps lamps;
        for (size_t i = 0; i < all.size(); ++i)
            lamps.Lamps[i] = { LampGrid::Pack(all[i]), glm::vec4(all[i].CastsShadows && all[i].HasPlace ? std::max(all[i].ShadowStart, 0.0f) : -1.0f, i < maps.size() ? maps[i] : glm::vec2(-1.0f, 0.0f), std::max(all[i].InAir, 0.0f)),
                               i < bulbs.size() ? bulbs[i] : glm::vec4(0.0f) };
        lampBuffer.SetData(&lamps, static_cast<uint32_t>(std::max<size_t>(all.size(), 1) * sizeof(WorkLamps::Lamp)));
        Work work;
        work.Parts = parts;
        work.Info = glm::vec4(all.size(), 0.0f, 0.0f, FarAway);
        if (bounces)
        {
            for (uint32_t i = 0; i < bounces->m_BoxCount; ++i)
                work.New[i] = glm::uvec4(bounces->m_Boxes[i].New, 0u);
            work.Info.y = static_cast<float>(bounces->m_Picture % 256);
            work.Info.z = static_cast<float>(bounces->m_RayCount);
            for (uint32_t i = 0; i < bounces->m_RayCount; ++i)
                work.Ways[i] = glm::vec4(GetWay(i, bounces->m_RayCount), 0.0f);
        }
        workBuffer.SetData(&work, sizeof(work));
    }

    void BounceLight::Forget()
    {
        for (Box& box : m_Boxes)
            box.IsPlaced = false;
    }

    glm::vec3 BounceLight::GetWay(uint32_t ray, uint32_t count)
    {
        // Points on a spiral from pole to pole, each 137.5 degrees farther round, cover a ball evenly. Taking them in large steps
        // makes the ones of each round cover it evenly as well. These steps do it best.
        const uint32_t number = ray * (count == 128 ? 45 : count == 256 ? 187 : 401) % count;
        const float height = 1.0f - (2.0f * number + 1.0f) / count, side = std::sqrt(std::max(1.0f - height * height, 0.0f));
        const float turn = glm::two_pi<float>() * glm::fract(number * 0.61803398875f);
        return { std::cos(turn) * side, height, std::sin(turn) * side };
    }

    bool BounceLight::Begin(const glm::vec3& eye)
    {
        m_Sent = 0;
        m_BoxCount = std::clamp(Use.Boxes, 1u, MaxBoxes);
        const uint32_t rays = (Use.Rays <= 16 ? 16 : Use.Rays <= 32 ? 32 : 64) * Rounds;
        if (!m_Rays || rays != m_RayCount)
        {
            const auto create = [](uint32_t width, uint32_t height, const AttachmentFormats& format = Format) { return Framebuffer::Create({ width, height, format }); };
            m_RayCount = rays;
            m_Rays = create(MaxBoxes * rays, PointsPerBox);
            m_Light = create(Columns * LightSize, MaxBoxes * Rows * LightSize);
            m_Distances = create(Columns * DistanceSize, MaxBoxes * Rows * DistanceSize, TwoNumbers);
            m_Near = create(DistanceSize * DistanceSize, NearRows);
            m_Places = create(Columns, MaxBoxes * Rows);
            m_IsEmpty = true;
            Forget();
        }
        if (!m_Rays || !m_Light || !m_Distances || !m_Places || !m_Near)
            return false;

        ++m_Picture;
        m_Eye = eye;
        const float spacing = std::clamp(Use.Spacing, 0.1f, 20.0f);
        for (uint32_t i = 0; i < m_BoxCount; ++i)
        {
            Box& box = m_Boxes[i];
            const float apart = spacing * static_cast<float>(1u << i);
            if (box.Spacing != apart)
                box.IsPlaced = false;
            const glm::vec3 wanted = eye / apart - glm::vec3(Points - 1) * 0.5f;
            const glm::ivec3 low(glm::floor(wanted + 0.5f));
            const glm::ivec3 before = box.Low;
            const bool isFar = !box.IsPlaced || glm::any(glm::greaterThanEqual(glm::abs(low - before), Points));
            for (int axis = 0; axis < 3; ++axis)
            {
                // Only moves when it is clearly time for it. Somebody who stands still at an edge won't make it go back and forth.
                if (!isFar && std::abs(wanted[axis] - static_cast<float>(before[axis])) < 0.75f)
                    continue;
                box.Low[axis] = low[axis];
                for (int point = low[axis]; point < low[axis] + Points[axis]; ++point)
                    if (isFar || point < before[axis] || point >= before[axis] + Points[axis])
                        box.New[axis] |= 1u << (point & (Points[axis] - 1));
            }
            if (isFar)
                box.Hurry = 5; // The light has to bounce a few times before it is right.
            box.Spacing = apart;
            box.IsPlaced = true;
        }
        return true;
    }

    bool BounceLight::Touches(const glm::vec3& center, float radius) const
    {
        const Box& box = m_Boxes[m_BoxCount - 1];
        // Rays go farther than the points themselves.
        const glm::vec3 half = glm::vec3(Points) * box.Spacing;
        return glm::all(glm::lessThan(glm::abs(center - m_Eye), half + radius));
    }

    BounceLight::Constants BounceLight::GetConstants() const
    {
        Constants result;
        result.Info = { m_BoxCount, std::max(Use.Strength, 0.0f), std::max(Use.Flat, 0.0f), m_RayCount };
        for (uint32_t i = 0; i < m_BoxCount; ++i)
            result.Boxes[i] = glm::vec4(glm::vec3(m_Boxes[i].Low), m_Boxes[i].Spacing);
        return result;
    }

    bool BounceLight::Update(CommandList& commands, Tools& tools, const Scene& scene, const DescriptorSetLayout& sceneLayout)
    {
        if (!tools.AreMade)
        {
            tools.AreMade = true;
            tools.Places = CreatePass("Bounced light, places", EmbeddedShaders::BouncePlacesFragment, { sceneLayout, WorkLayout }, 0);
            tools.Rays = CreatePass("Bounced light, rays", EmbeddedShaders::BounceRaysFragment, { sceneLayout, WorkLayout }, sizeof(glm::ivec4));
            tools.Light = CreatePass("Bounced light, sum", EmbeddedShaders::BounceLightFragment, { BoxLayout, SumLayout }, 0);
            tools.Distances = CreatePass("Bounced light, distances", EmbeddedShaders::BounceDistancesFragment, { BoxLayout, SumLayout }, 0, TwoNumbers);
            tools.Near = CreatePass("Bounced light, near rays", EmbeddedShaders::BounceNearFragment, { BoxLayout, SumLayout }, 0);
        }
        if (!tools.Places || !tools.Rays || !tools.Light || !tools.Distances || !tools.Near)
            return false;

        // Which boxes get rays for this picture: the first one always, and the others take turns.
        struct Turn { uint32_t Box, First, Count, Row, Rows; bool HasNew; };
        std::vector<Turn> turns;
        const uint32_t next = m_BoxCount > 1 ? 1 + m_Picture % (m_BoxCount - 1) : 0;
        for (uint32_t i = 0; i < m_BoxCount; ++i)
        {
            Box& box = m_Boxes[i];
            const bool hasNew = box.New != glm::uvec3(0);
            if (i != 0 && i != next && !hasNew && box.Hurry == 0)
                continue;
            // Only an eighth of what a point knows is new each time. So half of them add it up now, and the others the next time.
            Turn turn{ i, box.Round * m_RayCount / Rounds, m_RayCount / Rounds, box.Round % 2 * Rows / 2, Rows / 2, hasNew };
            if (hasNew || box.Hurry > 0)
                turn.Row = 0, turn.Rows = Rows;
            if (box.Hurry > 0)
            {
                --box.Hurry;
                turn.First = 0;
                turn.Count = m_RayCount;
            }
            box.Round = (box.Round + 1) % Rounds;
            turns.push_back(turn);
        }

        const auto begin = [&](const char* name, const std::shared_ptr<Framebuffer>& target) {
            RenderPassInfo pass;
            pass.Name = name;
            pass.Target = target.get();
            commands.BeginRenderPass(pass);
        };
        const bool isEmpty = std::exchange(m_IsEmpty, false);
        if (isEmpty)
            for (const auto& target : { m_Rays, m_Light, m_Distances, m_Places, m_Near })
            {
                RenderPassInfo pass;
                pass.Name = "Bounced light";
                pass.Target = target.get();
                pass.ClearColor = true;
                pass.ClearColorValue = glm::vec4(0.0f);
                commands.BeginRenderPass(pass);
                commands.EndRenderPass();
            }

        if (isEmpty)
        {
            begin("Bounced light", m_Near);
            commands.BindPipeline(*tools.Near);
            // It only needs the first one, and can't read itself.
            commands.BindDescriptorSet(0, DescriptorSet::Create(BoxLayout, { DescriptorWrite::Uniform(9, scene.Boxes) }));
            commands.BindDescriptorSet(1, DescriptorSet::Create(SumLayout, { DescriptorWrite::Uniform(0, scene.Work), DescriptorWrite::ColorAttachment(1, m_Rays),
                                                                             DescriptorWrite::ColorAttachment(2, m_Places), DescriptorWrite::ColorAttachment(3, m_Rays) }));
            commands.BindVertexBuffer(scene.Triangle);
            commands.Draw(3);
            commands.EndRenderPass();
        }

        const auto use = [&](const std::shared_ptr<Pipeline>& pipeline, const std::shared_ptr<const DescriptorSet>& all) {
            commands.BindPipeline(*pipeline);
            commands.BindDescriptorSet(0, all);
            commands.BindDescriptorSet(1, scene.WorkSet);
            commands.BindVertexBuffer(scene.Triangle);
        };
        // Nobody can read an image while drawing into it. The places don't need it.
        auto others = scene.Set->GetWrites();
        for (DescriptorWrite& write : others)
            if (write.FramebufferSource == m_Places || write.FramebufferSource == m_Light || write.FramebufferSource == m_Distances)
                write.FramebufferSource = scene.Averages;
        begin("Bounced light: places", m_Places);
        use(tools.Places, DescriptorSet::Create(sceneLayout, std::move(others)));
        commands.Draw(3);
        commands.EndRenderPass();

        begin("Bounced light: rays", m_Rays);
        use(tools.Rays, scene.Set);
        for (const Turn& turn : turns)
        {
            // Those that have been there send some of their rays, and new ones all at once.
            commands.SetScissor(turn.Box * m_RayCount + turn.First, 0, turn.Count, PointsPerBox);
            commands.SetPushConstants(glm::ivec4(0));
            commands.Draw(3);
            m_Sent += turn.Count * PointsPerBox;
            if (turn.HasNew)
            {
                commands.SetScissor(turn.Box * m_RayCount, 0, m_RayCount, PointsPerBox);
                commands.SetPushConstants(glm::ivec4(1));
                commands.Draw(3);
            }
        }
        commands.EndRenderPass();

        const auto sum = [&](const char* name, const std::shared_ptr<Pipeline>& pipeline, const std::shared_ptr<Framebuffer>& target, uint32_t size) {
            begin(name, target);
            commands.BindPipeline(*pipeline);
            commands.BindDescriptorSet(0, DescriptorSet::Create(BoxLayout, { DescriptorWrite::Uniform(9, scene.Boxes) }));
            commands.BindDescriptorSet(1, DescriptorSet::Create(SumLayout, { DescriptorWrite::Uniform(0, scene.Work), DescriptorWrite::ColorAttachment(1, m_Rays),
                                                                             DescriptorWrite::ColorAttachment(2, m_Places), DescriptorWrite::ColorAttachment(3, m_Near) }));
            commands.BindVertexBuffer(scene.Triangle);
            for (const Turn& turn : turns)
            {
                commands.SetScissor(0, (turn.Box * Rows + turn.Row) * size, Columns * size, turn.Rows * size);
                commands.Draw(3);
            }
            commands.EndRenderPass();
        };
        sum("Bounced light: sum", tools.Light, m_Light, LightSize);
        sum("Bounced light: distances", tools.Distances, m_Distances, DistanceSize);
        for (const Turn& turn : turns)
            m_Boxes[turn.Box].New = glm::uvec3(0);
        return true;
    }

}
