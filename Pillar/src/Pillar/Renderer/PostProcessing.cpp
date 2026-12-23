#include "PostProcessing.h"
#include "Pillar/Renderer/Renderer.h"
#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Logger.h"
#include <algorithm>

namespace Pillar {

    namespace {

        const DescriptorSetLayout InputLayout{ { 0, DescriptorType::SampledTexture, ShaderStage::Fragment } };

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

    }

    std::shared_ptr<Pipeline> PostProcessEffect::CreateFullscreenPipeline(const std::shared_ptr<Shader>& shader, const std::string& debugName,
                                                                          uint32_t pushConstantSize)
    {
        if (!shader)
        {
            PIL_CORE_ERROR("PostProcessing: Failed to create {} shader!", debugName);
            return nullptr;
        }

        PipelineSpecification spec;
        spec.DebugName = debugName;
        spec.ShaderProgram = shader;
        spec.Layout.Sets = { InputLayout };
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

    void PostProcessStack::Process(const std::shared_ptr<Framebuffer>& input)
    {
        ProcessInternal(input);
    }

    void PostProcessStack::ProcessInternal(const std::shared_ptr<Framebuffer>& inputFramebuffer)
    {
        if (!inputFramebuffer || !m_Enabled || !m_Commands)
            return;

        std::vector<PostProcessEffect*> effects;
        for (const auto& effect : m_Effects)
            if (effect->IsEnabled())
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
            // The last effect renders to the frame's main target. Earlier effects ping-pong offscreen.
            const bool isLastEffect = i + 1 == effects.size();
            auto outputFB = isLastEffect ? nullptr : m_PingPongFB[pingPong ? 1 : 0];

            RenderPassInfo pass;
            pass.Name = "Post-processing";
            pass.Target = outputFB.get();
            pass.ClearColor = outputFB != nullptr;
            pass.ClearColorValue = { 0.0f, 0.0f, 0.0f, 0.0f };
            pass.ClearDepth = pass.ClearStencil = pass.DiscardDepth = outputFB != nullptr;
            cmd.BeginRenderPass(pass);

            auto input = DescriptorSet::Create(InputLayout, { DescriptorWrite::ColorAttachment(0, currentInput) });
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
