#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Shader.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/CommandList.h"
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>
#include <string>

namespace Pillar {

    /**
     * @brief Post-processing effect base class
     * 
     * Effects process the rendered scene texture through a fullscreen quad
     * with custom shader effects. Multiple effects can be chained together.
     */
    class PIL_API PostProcessEffect
    {
    public:
        virtual ~PostProcessEffect() = default;

        /**
         * @brief Initialize effect resources (shaders, buffers, etc.)
         */
        virtual void Init() = 0;

        /**
         * @brief Record this effect's draw into the current render pass
         *
         * The stack begins the pass and binds the fullscreen quad buffers.
         * Bind the effect pipeline, then the supplied input at set 0, then draw.
         */
        virtual void Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input) = 0;

        /**
         * @brief Enable/disable this effect
         */
        void SetEnabled(bool enabled) { m_Enabled = enabled; }
        bool IsEnabled() const { return m_Enabled; }

        /**
         * @brief Set effect intensity (0.0 = off, 1.0 = full)
         */
        void SetIntensity(float intensity) { m_Intensity = glm::clamp(intensity, 0.0f, 1.0f); }
        float GetIntensity() const { return m_Intensity; }

    protected:
        // Pipeline matching the stack's fullscreen quad (vec2 position, vec2 uv).
        static std::shared_ptr<Pipeline> CreateFullscreenPipeline(const std::shared_ptr<Shader>& shader, const std::string& debugName,
                                                                  uint32_t pushConstantSize = 0);
        static void DrawFullscreen(CommandList& cmd) { cmd.DrawIndexed(6); }

    private:
        bool m_Enabled = true;
        float m_Intensity = 1.0f;
    };

    /**
     * @brief Simple grayscale post-processing effect
     */
    class PIL_API GrayscaleEffect : public PostProcessEffect
    {
    public:
        ~GrayscaleEffect() override;
        void Init() override;
        void Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input) override;

    private:
        std::shared_ptr<Pipeline> m_Pipeline;
    };

    // The colours of GrainGradientEffect, from the darkest parts of the picture to the brightest.
    // 0 to 1, as a colour picker gives them.
    struct GrainGradientPalette
    {
        std::array<glm::vec3, 7> Stops{
            glm::vec3(10, 6, 28) / 255.0f, glm::vec3(42, 23, 78) / 255.0f,
            glm::vec3(13, 83, 179) / 255.0f, glm::vec3(91, 61, 138) / 255.0f,
            glm::vec3(238, 94, 54) / 255.0f, glm::vec3(255, 164, 24) / 255.0f,
            glm::vec3(255, 248, 192) / 255.0f
        };
    };

    // Looks like a grainy print in a few inks: replaces each colour by one of the palette that fits
    // its brightness. The grain is part of the paper, so it stays still when the camera moves.
    class PIL_API GrainGradientEffect : public PostProcessEffect
    {
    public:
        ~GrainGradientEffect() override;
        void Init() override;
        void Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input) override;

        void SetGrain(float amount) { m_Grain = glm::clamp(amount, 0.0f, 1.0f); }
        float GetGrain() const { return m_Grain; }
        void SetGrainSize(float pixels) { m_GrainSize = glm::clamp(pixels, 1.0f, 8.0f); }
        float GetGrainSize() const { return m_GrainSize; }
        // Makes the picture brighter or darker before its colours are replaced.
        void SetExposure(float scale) { m_Exposure = glm::clamp(scale, 0.0f, 4.0f); }
        float GetExposure() const { return m_Exposure; }
        void SetPalette(const GrainGradientPalette& palette) { m_Palette = palette; }
        const GrainGradientPalette& GetPalette() const { return m_Palette; }

    private:
        std::shared_ptr<Pipeline> m_Pipeline;
        float m_Grain = 0.76f;
        float m_GrainSize = 1.0f;
        float m_Exposure = 1.0f;
        GrainGradientPalette m_Palette;
    };

    struct ThresholdPalette
    {
        glm::vec3 Shadows = glm::vec3(16, 12, 49) / 255.0f;
        glm::vec3 Midtones = glm::vec3(13, 83, 179) / 255.0f;
        glm::vec3 Highlights = glm::vec3(255, 181, 43) / 255.0f;
    };

    // Leaves only three colours: one for the dark, one for the middle and one for the bright parts.
    // After a GrainGradientEffect, its grain makes the borders between them rough.
    class PIL_API ThresholdEffect : public PostProcessEffect
    {
    public:
        ~ThresholdEffect() override;
        void Init() override;
        void Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input) override;

        // The brightness where the middle colour starts and ends. Two equal numbers leave it out.
        void SetThresholds(float low, float high)
        {
            m_Cutoffs = glm::clamp(glm::vec2(glm::min(low, high), glm::max(low, high)), 0.0f, 1.0f);
        }
        glm::vec2 GetThresholds() const { return m_Cutoffs; }
        void SetPalette(const ThresholdPalette& palette) { m_Palette = palette; }
        const ThresholdPalette& GetPalette() const { return m_Palette; }

    private:
        std::shared_ptr<Pipeline> m_Pipeline;
        glm::vec2 m_Cutoffs{ 0.18f, 0.45f };
        ThresholdPalette m_Palette;
    };

    /**
     * @brief Vignette effect (darkens edges)
     */
    class PIL_API VignetteEffect : public PostProcessEffect
    {
    public:
        ~VignetteEffect() override;
        void Init() override;
        void Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input) override;

        void SetRadius(float radius) { m_Radius = radius; }
        void SetSoftness(float softness) { m_Softness = softness; }

    private:
        std::shared_ptr<Pipeline> m_Pipeline;
        float m_Radius = 0.75f;
        float m_Softness = 0.45f;
    };

    /**
     * @brief Bloom effect (glowing bright areas)
     */
    class PIL_API BloomEffect : public PostProcessEffect
    {
    public:
        ~BloomEffect() override;
        void Init() override;
        void Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input) override;

        void SetThreshold(float threshold) { m_Threshold = threshold; }
        void SetBlurPasses(int passes) { m_BlurPasses = passes; }

    private:
        std::shared_ptr<Shader> m_ExtractBrightShader = nullptr;
        std::shared_ptr<Shader> m_BlurShader = nullptr;
        std::shared_ptr<Shader> m_CompositeShader = nullptr;
        std::shared_ptr<Framebuffer> m_BrightFB;
        std::shared_ptr<Framebuffer> m_BlurFB1;
        std::shared_ptr<Framebuffer> m_BlurFB2;
        
        float m_Threshold = 1.0f;
        int m_BlurPasses = 2;
    };

    /**
     * @brief Chromatic aberration effect (color fringing)
     */
    class PIL_API ChromaticAberrationEffect : public PostProcessEffect
    {
    public:
        ~ChromaticAberrationEffect() override;
        void Init() override;
        void Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input) override;

        void SetOffset(float offset) { m_Offset = offset; }

    private:
        std::shared_ptr<Pipeline> m_Pipeline;
        float m_Offset = 0.01f;
    };

    /**
     * @brief Post-processing stack for chaining multiple effects
     * 
     * Usage:
     * ```cpp
     * PostProcessStack stack;
     * stack.Init(1920, 1080);
     * stack.AddEffect(std::make_shared<VignetteEffect>());
     * stack.AddEffect(std::make_shared<BloomEffect>());
     * 
     * // In render loop:
     * RenderPassInfo pass;
     * pass.Target = sceneFramebuffer.get();
     * pass.ClearColor = true;
     * SceneRenderer::Render(scene, view, pass);
     *
     * stack.Process(sceneFramebuffer);
     * ```
     */
    class PIL_API PostProcessStack
    {
    public:
        /**
         * @brief Initialize post-processing stack
         * @param width Framebuffer width
         * @param height Framebuffer height
         */
        void Init(uint32_t width, uint32_t height);

        /**
         * @brief Shutdown and clean up resources
         */
        void Shutdown();

        /**
         * @brief Add an effect to the stack
         */
        void AddEffect(std::shared_ptr<PostProcessEffect> effect);

        /**
         * @brief Remove an effect from the stack
         */
        void RemoveEffect(std::shared_ptr<PostProcessEffect> effect);

        /**
         * @brief Clear all effects
         */
        void ClearEffects();

        /**
         * @brief Process a framebuffer's color attachment through all enabled effects
         *
         * The last enabled effect renders to the frame's main target. With every effect off, the
         * picture gets there as it is. The input may have any size, also a new one each time.
         */
        void Process(const std::shared_ptr<Framebuffer>& input);

        /**
         * @brief Resize framebuffers
         */
        void Resize(uint32_t width, uint32_t height);

        /**
         * @brief Enable/disable entire stack
         */
        void SetEnabled(bool enabled) { m_Enabled = enabled; }
        bool IsEnabled() const { return m_Enabled; }

        /**
         * @brief Get all effects in stack
         */
        const std::vector<std::shared_ptr<PostProcessEffect>>& GetEffects() const { return m_Effects; }

    private:
        void ProcessInternal(const std::shared_ptr<Framebuffer>& inputFramebuffer);

        std::vector<std::shared_ptr<PostProcessEffect>> m_Effects;
        std::array<std::shared_ptr<Framebuffer>, 2> m_PingPongFB; // For multi-pass effects
        bool m_Enabled = true;
        uint32_t m_Width = 1920;
        uint32_t m_Height = 1080;
        
        std::shared_ptr<PostProcessEffect> m_Copy; // For when every effect is off
        std::unique_ptr<CommandList> m_Commands;
        std::shared_ptr<VertexBuffer> m_QuadVertices;
        std::shared_ptr<IndexBuffer> m_QuadIndices;
    };

}
