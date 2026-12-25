#include "PostProcessing.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/Renderer3D.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/Texture.h"
#include "Pillar/Logger.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>

namespace Pillar {

    namespace {

        const DescriptorSetLayout InputLayout{ { 0, DescriptorType::SampledTexture, ShaderStage::Fragment } };
        const DescriptorSetLayout InputAndDepthLayout{ { 0, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                                       { 1, DescriptorType::SampledTexture, ShaderStage::Fragment } };

        // Push-constant structs mirror the std140 parameter blocks in EmbeddedShaders.h.
        struct alignas(16) GrayscaleParams
        {
            float Intensity;
        };

        struct alignas(16) GrainGradientParams
        {
            float Intensity;
            float Grain;
            float GrainSize;
            float Exposure;
            std::array<glm::vec4, 7> Stops;
        };

        struct alignas(16) StippleParams
        {
            float Intensity;
            float Exposure;
            float Contrast;
            float Strength;
            float DotSize;
            float Cool;
            float Warm;
        };

        struct alignas(16) InkLinesParams
        {
            glm::mat4 ToWorld;
            glm::vec4 Camera;
            glm::vec4 Lines;
            glm::vec4 Ink;
            glm::vec4 World;
        };

        struct alignas(16) ThresholdParams
        {
            glm::vec4 ShadowsLow;
            glm::vec4 MidtonesHigh;
            glm::vec4 HighlightsIntensity;
        };

        struct alignas(16) VignetteParams
        {
            float Intensity;
            float Radius;
            float Softness;
        };

        struct alignas(16) ChromaticAberrationParams
        {
            float Intensity;
            float Offset;
        };

        const DescriptorSetLayout StippleLayout{ { 0, DescriptorType::SampledTexture, ShaderStage::Fragment },
                                                 { 1, DescriptorType::SampledTexture, ShaderStage::Fragment } };
        constexpr int DotPixels = 256; // On a side

        // Each pixel becomes the average of those around it. What leaves on one side comes back on the
        // other, so that the image can be repeated.
        std::vector<float> Blur(const std::vector<float>& image, float radius)
        {
            const int reach = static_cast<int>(std::ceil(3.0f * radius));
            std::vector<float> weights;
            for (int i = -reach; i <= reach; ++i)
                weights.push_back(std::exp(-0.5f * i * i / (radius * radius)));
            const float sum = std::accumulate(weights.begin(), weights.end(), 0.0f);
            std::vector<float> rows(image.size()), result(image.size());
            for (const bool down : { false, true })
                for (int y = 0; y < DotPixels; ++y)
                    for (int x = 0; x < DotPixels; ++x)
                    {
                        float value = 0.0f;
                        for (int i = -reach; i <= reach; ++i)
                            value += weights[i + reach] * (down ? rows[((y + i) & (DotPixels - 1)) * DotPixels + x] : image[y * DotPixels + ((x + i) & (DotPixels - 1))]);
                        (down ? result : rows)[y * DotPixels + x] = value / sum;
                    }
            return result;
        }

        // Noise of which only the details of one size are left, which look like short worms. Then every
        // value from 0 to 255 gets as many pixels as any other.
        std::vector<uint32_t> CreateDots()
        {
            std::mt19937 random(3); // The same numbers on every computer
            std::vector<float> dots(DotPixels * DotPixels);
            for (float& dot : dots)
                dot = static_cast<float>(random() / 4294967295.0 - 0.5);
            for (int round = 0; round < 2; ++round)
            {
                const auto fine = Blur(dots, 0.75f), coarse = Blur(dots, 2.0f);
                float squares = 0.0f;
                for (size_t i = 0; i < dots.size(); ++i)
                {
                    dots[i] = fine[i] - coarse[i];
                    squares += dots[i] * dots[i];
                }
                // Between the rounds, strong dots become weaker. That spreads them more evenly.
                if (round == 0)
                    for (float& dot : dots)
                        dot = std::tanh(1.2f * dot / std::sqrt(squares / dots.size()));
            }
            std::vector<uint32_t> order(dots.size()), pixels(dots.size());
            std::iota(order.begin(), order.end(), 0u);
            std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return dots[a] < dots[b]; });
            for (size_t i = 0; i < order.size(); ++i)
                pixels[order[i]] = 0xff000000u | static_cast<uint32_t>(i * 256 / order.size()) * 0x010101u;
            return pixels;
        }

    }

    std::shared_ptr<Pipeline> PostProcessEffect::CreateFullscreenPipeline(const std::shared_ptr<Shader>& shader, const std::string& debugName,
                                                                          uint32_t pushConstantSize, bool usesDepth, const DescriptorSetLayout& own)
    {
        if (!shader)
        {
            PIL_CORE_ERROR("PostProcessing: Failed to create {} shader!", debugName);
            return nullptr;
        }

        PipelineSpecification spec;
        spec.DebugName = debugName;
        spec.ShaderProgram = shader;
        spec.Layout.Sets = { usesDepth ? InputAndDepthLayout : InputLayout };
        if (!own.GetBindings().empty())
            spec.Layout.Sets.push_back(own);
        if (pushConstantSize)
            spec.Layout.PushConstants = { pushConstantSize, ShaderStage::Fragment };
        spec.VertexLayout = {
            { ShaderDataType::Float2, "a_Position" },
            { ShaderDataType::Float2, "a_TexCoord" }
        };
        return Pipeline::Create(spec);
    }

    // ========================================================================
    // GrayscaleEffect
    // ========================================================================

    GrayscaleEffect::~GrayscaleEffect() = default;

    void GrayscaleEffect::Init()
    {
        // Use embedded shaders for SDK distribution (no file dependencies)
        m_Pipeline = CreateFullscreenPipeline(
            Shader::Create(EmbeddedShaders::FullscreenVertex, EmbeddedShaders::GrayscaleFragment),
            "GrayscaleEffect", sizeof(GrayscaleParams));

        if (m_Pipeline)
            PIL_CORE_INFO("PostProcessing: GrayscaleEffect initialized");
    }

    void GrayscaleEffect::Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input)
    {
        if (!IsEnabled() || !m_Pipeline)
            return;

        cmd.BindPipeline(*m_Pipeline);
        cmd.BindDescriptorSet(0, input);
        cmd.SetPushConstants(GrayscaleParams{ GetIntensity() });
        DrawFullscreen(cmd);
    }

    // ========================================================================
    // GrainGradientEffect
    // ========================================================================

    GrainGradientEffect::~GrainGradientEffect() = default;

    void GrainGradientEffect::Init()
    {
        m_Pipeline = CreateFullscreenPipeline(
            Shader::Create(EmbeddedShaders::FullscreenVertex, EmbeddedShaders::GrainGradientFragment),
            "GrainGradientEffect", sizeof(GrainGradientParams));

        if (m_Pipeline)
            PIL_CORE_INFO("PostProcessing: GrainGradientEffect initialized");
    }

    void GrainGradientEffect::Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input)
    {
        if (!IsEnabled() || !m_Pipeline)
            return;

        cmd.BindPipeline(*m_Pipeline);
        cmd.BindDescriptorSet(0, input);
        GrainGradientParams params{ GetIntensity(), m_Grain, m_GrainSize, m_Exposure, {} };
        for (size_t i = 0; i < params.Stops.size(); ++i)
            params.Stops[i] = glm::vec4(m_Palette.Stops[i], 1.0f);
        cmd.SetPushConstants(params);
        DrawFullscreen(cmd);
    }

    // ========================================================================
    // InkLinesEffect
    // ========================================================================

    InkLinesEffect::~InkLinesEffect() = default;

    void InkLinesEffect::Init()
    {
        m_Pipeline = CreateFullscreenPipeline(
            Shader::Create(EmbeddedShaders::FullscreenVertex, EmbeddedShaders::InkLinesFragment),
            "InkLinesEffect", sizeof(InkLinesParams), true);

        if (m_Pipeline)
            PIL_CORE_INFO("PostProcessing: InkLinesEffect initialized");
    }

    void InkLinesEffect::SetView(const SceneView& view)
    {
        const glm::mat4& projection = view.Projection;
        const float height = 2.0f / std::abs(projection[1][1]); // Of what the camera sees, at a distance of 1
        const bool perspective = view.IsPerspective();
        m_ToWorld = glm::inverse(view.GetViewProjection());
        m_Camera = perspective ? glm::vec4(1.0f / projection[3][2], projection[2][2] / projection[3][2], height, 0.0f)
                               : glm::vec4(1.0f, 0.0f, 0.0f, std::abs(projection[2][2]) * height);
        m_World = { height, perspective, 0.0f, 0.0f };
    }

    void InkLinesEffect::Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input)
    {
        if (!IsEnabled() || !m_Pipeline)
            return;

        cmd.BindPipeline(*m_Pipeline);
        cmd.BindDescriptorSet(0, input);
        cmd.SetPushConstants(InkLinesParams{ m_ToWorld, m_Camera,
            glm::vec4(m_Thickness, m_World.y / m_HalfDistance, m_Folds, m_Unevenness), glm::vec4(m_Color, GetIntensity()), m_World });
        DrawFullscreen(cmd);
    }

    // ========================================================================
    // StippleEffect
    // ========================================================================

    StippleLook StippleLook::Sundown()
    {
        const auto color = [](int red, int green, int blue) { return glm::vec3(red, green, blue) / 255.0f; };
        StippleLook look;
        look.Inks = { { { 0.0f, color(27, 12, 56), color(26, 13, 52), color(23, 10, 48) },
                        { 0.13f, color(48, 40, 135), color(62, 34, 102), color(64, 34, 80) },
                        { 0.27f, color(18, 88, 220), color(98, 60, 156), color(134, 58, 90) },
                        { 0.39f, color(92, 104, 205), color(152, 86, 156), color(194, 78, 68) },
                        { 0.51f, color(176, 126, 150), color(224, 112, 104), color(238, 110, 26) },
                        { 0.66f, color(236, 164, 92), color(248, 158, 52), color(255, 162, 10) },
                        { 0.92f, color(254, 240, 175), color(254, 240, 168), color(254, 240, 160) } } };
        look.Contrast = 0.7f;
        return look;
    }

    StippleEffect::~StippleEffect() = default;

    void StippleEffect::Init()
    {
        m_Pipeline = CreateFullscreenPipeline(
            Shader::Create(EmbeddedShaders::FullscreenVertex, EmbeddedShaders::StippleFragment),
            "StippleEffect", sizeof(StippleParams), false, StippleLayout);
        if (!m_Pipeline)
            return;

        static const std::vector<uint32_t> dots = CreateDots();
        TextureSettings settings;
        settings.Magnification = TextureFilter::Linear;
        m_Dots = Texture2D::Create(DotPixels, DotPixels, settings);
        if (m_Dots)
            m_Dots->SetData(dots.data(), static_cast<uint32_t>(dots.size() * sizeof(uint32_t)));
        MixInks();
        PIL_CORE_INFO("PostProcessing: StippleEffect initialized");
    }

    void StippleEffect::SetLook(const StippleLook& look)
    {
        // So that a game can fade the exposure without a new texture for every picture
        const bool sameInks = std::equal(look.Inks.begin(), look.Inks.end(), m_Look.Inks.begin(), [](const StippleLook::Ink& a, const StippleLook::Ink& b) {
            return a.Brightness == b.Brightness && a.Cool == b.Cool && a.Neutral == b.Neutral && a.Warm == b.Warm;
        });
        m_Look = look;
        if (!sameInks)
            MixInks();
    }

    // Puts the inks into a texture, so that the shader finds the right mixture in one step.
    void StippleEffect::MixInks()
    {
        if (!m_Pipeline)
            return;
        constexpr int width = 256;
        std::vector<uint8_t> pixels;
        for (const auto ink : { &StippleLook::Ink::Cool, &StippleLook::Ink::Neutral, &StippleLook::Ink::Warm })
            for (int x = 0; x < width; ++x)
            {
                const float brightness = x / float(width - 1);
                size_t next = 0;
                while (next < m_Look.Inks.size() && m_Look.Inks[next].Brightness <= brightness)
                    ++next;
                const auto &from = m_Look.Inks[next > 0 ? next - 1 : 0], &to = m_Look.Inks[std::min(next, m_Look.Inks.size() - 1)];
                const float length = to.Brightness - from.Brightness;
                const glm::vec3 color = glm::mix(from.*ink, to.*ink, length > 0.0f ? (brightness - from.Brightness) / length : 0.0f);
                for (int i = 0; i < 3; ++i)
                    pixels.push_back(static_cast<uint8_t>(glm::clamp(color[i], 0.0f, 1.0f) * 255.0f + 0.5f));
                pixels.push_back(255);
            }
        TextureSettings settings;
        settings.Magnification = TextureFilter::Linear;
        // A new one each time, because the GPU may still be reading the last one.
        const auto inks = Texture2D::Create(width, 3, settings);
        if (!inks || !m_Dots)
            return;
        inks->SetData(pixels.data(), static_cast<uint32_t>(pixels.size()));
        m_Textures = DescriptorSet::Create(StippleLayout, { DescriptorWrite::Sampled(0, m_Dots), DescriptorWrite::Sampled(1, inks) });
    }

    void StippleEffect::Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input)
    {
        if (!IsEnabled() || !m_Pipeline || !m_Textures)
            return;

        cmd.BindPipeline(*m_Pipeline);
        cmd.BindDescriptorSet(0, input);
        cmd.BindDescriptorSet(1, m_Textures);
        cmd.SetPushConstants(StippleParams{ GetIntensity(), m_Look.Exposure, m_Look.Contrast, m_Look.Dots,
                                            std::max(m_Look.DotSize, 0.01f), m_Look.Cool, std::max(m_Look.Warm, m_Look.Cool + 0.001f) });
        DrawFullscreen(cmd);
    }

    // ========================================================================
    // ThresholdEffect
    // ========================================================================

    ThresholdEffect::~ThresholdEffect() = default;

    void ThresholdEffect::Init()
    {
        m_Pipeline = CreateFullscreenPipeline(
            Shader::Create(EmbeddedShaders::FullscreenVertex, EmbeddedShaders::ThresholdFragment),
            "ThresholdEffect", sizeof(ThresholdParams));

        if (m_Pipeline)
            PIL_CORE_INFO("PostProcessing: ThresholdEffect initialized");
    }

    void ThresholdEffect::Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input)
    {
        if (!IsEnabled() || !m_Pipeline)
            return;

        cmd.BindPipeline(*m_Pipeline);
        cmd.BindDescriptorSet(0, input);
        cmd.SetPushConstants(ThresholdParams{
            glm::vec4(m_Palette.Shadows, m_Cutoffs.x),
            glm::vec4(m_Palette.Midtones, m_Cutoffs.y),
            glm::vec4(m_Palette.Highlights, GetIntensity()) });
        DrawFullscreen(cmd);
    }

    // ========================================================================
    // VignetteEffect
    // ========================================================================

    VignetteEffect::~VignetteEffect() = default;

    void VignetteEffect::Init()
    {
        m_Pipeline = CreateFullscreenPipeline(
            Shader::Create(EmbeddedShaders::FullscreenVertex, EmbeddedShaders::VignetteFragment),
            "VignetteEffect", sizeof(VignetteParams));

        if (m_Pipeline)
            PIL_CORE_INFO("PostProcessing: VignetteEffect initialized");
    }

    void VignetteEffect::Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input)
    {
        if (!IsEnabled() || !m_Pipeline)
            return;

        cmd.BindPipeline(*m_Pipeline);
        cmd.BindDescriptorSet(0, input);
        cmd.SetPushConstants(VignetteParams{ GetIntensity(), m_Radius, m_Softness });
        DrawFullscreen(cmd);
    }

    // ========================================================================
    // BloomEffect (Stubbed - Complex Implementation)
    // ========================================================================

    BloomEffect::~BloomEffect() = default;

    void BloomEffect::Init()
    {
        PIL_CORE_WARN("PostProcessing: BloomEffect::Init() - NOT IMPLEMENTED (requires multi-pass rendering)");
        // TODO: Implement bloom effect with:
        // 1. Extract bright pixels (threshold)
        // 2. Gaussian blur (multiple passes)
        // 3. Composite with original
    }

    void BloomEffect::Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input)
    {
        PIL_CORE_WARN("PostProcessing: BloomEffect::Apply() - NOT IMPLEMENTED");
    }

    // ========================================================================
    // ChromaticAberrationEffect
    // ========================================================================

    ChromaticAberrationEffect::~ChromaticAberrationEffect() = default;

    void ChromaticAberrationEffect::Init()
    {
        m_Pipeline = CreateFullscreenPipeline(
            Shader::Create(EmbeddedShaders::FullscreenVertex, EmbeddedShaders::ChromaticAberrationFragment),
            "ChromaticAberrationEffect", sizeof(ChromaticAberrationParams));

        if (m_Pipeline)
            PIL_CORE_INFO("PostProcessing: ChromaticAberrationEffect initialized");
    }

    void ChromaticAberrationEffect::Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input)
    {
        if (!IsEnabled() || !m_Pipeline)
            return;

        cmd.BindPipeline(*m_Pipeline);
        cmd.BindDescriptorSet(0, input);
        cmd.SetPushConstants(ChromaticAberrationParams{ GetIntensity(), m_Offset });
        DrawFullscreen(cmd);
    }

    // ========================================================================
    // PostProcessStack
    // ========================================================================

    void PostProcessStack::Init(uint32_t width, uint32_t height)
    {
        m_Width = width;
        m_Height = height;

        // Create ping-pong framebuffers for multi-pass effects
        FramebufferSpecification spec;
        spec.Width = width;
        spec.Height = height;

        m_PingPongFB[0] = Framebuffer::Create(spec);
        m_PingPongFB[1] = Framebuffer::Create(spec);

        float quadVertices[] = {
            // Positions    // TexCoords
            -1.0f,  1.0f,   0.0f, 1.0f,
            -1.0f, -1.0f,   0.0f, 0.0f,
             1.0f, -1.0f,   1.0f, 0.0f,
             1.0f,  1.0f,   1.0f, 1.0f
        };
        uint32_t quadIndices[] = { 0, 1, 2, 0, 2, 3 };

        m_QuadVertices = VertexBuffer::Create(quadVertices, sizeof(quadVertices));
        m_QuadIndices = IndexBuffer::Create(quadIndices, 6);
        m_Commands = CommandList::Create();

        m_Copy = std::make_shared<GrayscaleEffect>();
        m_Copy->SetIntensity(0.0f);
        m_Copy->Init();

        PIL_CORE_INFO("PostProcessStack: Initialized ({}x{})", width, height);
    }

    void PostProcessStack::Shutdown()
    {
        m_Copy.reset();
        m_Commands.reset();
        m_QuadVertices.reset();
        m_QuadIndices.reset();

        m_PingPongFB[0].reset();
        m_PingPongFB[1].reset();
        m_Effects.clear();
    }

    void PostProcessStack::AddEffect(std::shared_ptr<PostProcessEffect> effect)
    {
        if (effect)
        {
            effect->Init();
            m_Effects.push_back(effect);
        }
    }

    void PostProcessStack::RemoveEffect(std::shared_ptr<PostProcessEffect> effect)
    {
        auto it = std::find(m_Effects.begin(), m_Effects.end(), effect);
        if (it != m_Effects.end())
            m_Effects.erase(it);
    }

    void PostProcessStack::ClearEffects()
    {
        m_Effects.clear();
    }

    void PostProcessStack::Process(const std::shared_ptr<Framebuffer>& input, const std::shared_ptr<Framebuffer>& output)
    {
        ProcessInternal(input, output);
    }

    void PostProcessStack::ProcessInternal(const std::shared_ptr<Framebuffer>& inputFramebuffer, const std::shared_ptr<Framebuffer>& output)
    {
        if (!inputFramebuffer || !m_Enabled || !m_Commands)
            return;

        const bool hasDepth = inputFramebuffer->GetSpecification().Attachments.DepthStencil != RenderFormat::None;
        std::vector<PostProcessEffect*> effects;
        for (const auto& effect : m_Effects)
            if (effect->IsEnabled() && (hasDepth || !effect->UsesDepth()))
                effects.push_back(effect.get());
        if (effects.empty())
            effects.push_back(m_Copy.get());

        if (inputFramebuffer->GetWidth() != m_Width || inputFramebuffer->GetHeight() != m_Height)
            Resize(inputFramebuffer->GetWidth(), inputFramebuffer->GetHeight());

        CommandList& cmd = *m_Commands;
        if (!cmd.Begin())
            return;

        auto currentInput = inputFramebuffer;
        bool pingPong = false;

        for (size_t i = 0; i < effects.size(); ++i)
        {
            // The last effect renders to where the picture is wanted. Earlier effects ping-pong offscreen.
            const bool isLastEffect = i + 1 == effects.size();
            auto outputFB = isLastEffect ? output : m_PingPongFB[pingPong ? 1 : 0];

            RenderPassInfo pass;
            pass.Name = "Post-processing";
            pass.Target = outputFB.get();
            pass.ClearColor = outputFB != nullptr;
            pass.ClearColorValue = { 0.0f, 0.0f, 0.0f, 0.0f };
            pass.ClearDepth = pass.ClearStencil = pass.DiscardDepth = outputFB != nullptr;
            cmd.BeginRenderPass(pass);

            std::vector<DescriptorWrite> writes{ DescriptorWrite::ColorAttachment(0, currentInput) };
            if (effects[i]->UsesDepth())
                writes.push_back(DescriptorWrite::DepthAttachment(1, inputFramebuffer));
            auto input = DescriptorSet::Create(effects[i]->UsesDepth() ? InputAndDepthLayout : InputLayout, std::move(writes));
            cmd.BindVertexBuffer(*m_QuadVertices);
            cmd.BindIndexBuffer(*m_QuadIndices);

            effects[i]->Apply(cmd, input);

            cmd.EndRenderPass();

            if (outputFB)
                currentInput = outputFB;

            pingPong = !pingPong;
        }

        cmd.End();
        Renderer::Submit(cmd);
    }

    void PostProcessStack::Resize(uint32_t width, uint32_t height)
    {
        m_Width = width;
        m_Height = height;

        if (m_PingPongFB[0])
            m_PingPongFB[0]->Resize(width, height);
        if (m_PingPongFB[1])
            m_PingPongFB[1]->Resize(width, height);
    }

}
