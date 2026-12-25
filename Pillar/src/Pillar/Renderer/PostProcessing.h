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

    struct SceneView;
    class Texture2D;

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

        // Whether the shader also reads how far things are away, from a sampler2D at binding 1 of set
        // 0. It is the depth of the picture that the stack was given, also after other effects. The
        // stack leaves the effect out if that picture has none.
        virtual bool UsesDepth() const { return false; }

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
        // Pipeline matching the stack's fullscreen quad (vec2 position, vec2 uv). Set 0 is what the
        // stack gives to Apply. Set 1 is for textures and buffers of the effect's own.
        static std::shared_ptr<Pipeline> CreateFullscreenPipeline(const std::shared_ptr<Shader>& shader, const std::string& debugName,
                                                                  uint32_t pushConstantSize = 0, bool usesDepth = false,
                                                                  const DescriptorSetLayout& own = {});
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

    // Draws dark lines as if with a pen: around everything that stands in front of something else, and in
    // deep folds. They come from the depth of the picture. Put this effect before those that change the
    // colours, so that the lines become part of the print.
    class PIL_API InkLinesEffect : public PostProcessEffect
    {
    public:
        ~InkLinesEffect() override;
        void Init() override;
        void Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input) override;
        bool UsesDepth() const override { return true; }

        // What the picture was drawn with. Call this for every picture.
        void SetView(const SceneView& view);

        // Of the lines right in front of the camera, in pixels of a picture that is 1080 high.
        void SetThickness(float pixels) { m_Thickness = glm::clamp(pixels, 0.0f, 10.0f); }
        float GetThickness() const { return m_Thickness; }
        // How far away lines are half as thick, in metres.
        void SetHalfDistance(float distance) { m_HalfDistance = glm::max(distance, 0.01f); }
        float GetHalfDistance() const { return m_HalfDistance; }
        // 0 only goes around things. The closer to 1, the shallower the folds and steps that get a line.
        void SetFolds(float amount) { m_Folds = glm::clamp(amount, 0.0f, 1.0f); }
        float GetFolds() const { return m_Folds; }
        // 0 is as even as a machine draws. More makes lines thicker and thinner, like a hand does.
        void SetUnevenness(float amount) { m_Unevenness = glm::clamp(amount, 0.0f, 1.0f); }
        float GetUnevenness() const { return m_Unevenness; }
        void SetColor(const glm::vec3& color) { m_Color = color; }
        const glm::vec3& GetColor() const { return m_Color; }

    private:
        std::shared_ptr<Pipeline> m_Pipeline;
        glm::mat4 m_ToWorld{ 1.0f };
        glm::vec4 m_Camera{ 1.0f, 0.0f, 0.0f, 2.0f }, m_World{ 2.0f, 0.0f, 0.0f, 0.0f }; // See the shader
        float m_Thickness = 3.2f;
        float m_HalfDistance = 80.0f;
        float m_Folds = 0.6f;
        float m_Unevenness = 0.35f;
        glm::vec3 m_Color = glm::vec3(10, 6, 28) / 255.0f;
    };

    // How StippleEffect prints.
    struct PIL_API StippleLook
    {
        // What a part of the picture turns into that is this bright: one ink for cool colours such as
        // the light of the sky, one for greys, and one for warm colours. In between, they mix.
        struct Ink
        {
            float Brightness;
            glm::vec3 Cool, Neutral, Warm; // 0 to 1, as a colour picker gives them
        };
        std::array<Ink, 7> Inks; // From dark to bright
        // Makes the picture brighter or darker before it is printed.
        float Exposure = 1.0f;
        // 0 leaves the brightness as it is. More makes what is dark darker, and what is bright a little
        // brighter.
        float Contrast = 0.0f;
        // How much the dots differ from what is around them.
        float Dots = 1.0f;
        // 1 makes them about 3 pixels wide in a picture that is 1080 high.
        float DotSize = 1.0f;
        // Which colours are cool and which are warm: red minus blue, divided by the strongest of red,
        // green and blue. -1 is pure blue, 0 grey, and 1 pure red, orange or yellow. The neutral inks are
        // for the middle between the two.
        float Cool = -0.6f, Warm = 0.5f;

        // After a hot day: deep indigo shadows, blue and violet halftones, orange, and cream highlights.
        static StippleLook Sundown();
    };

    // Looks like a drawing in dots, printed with a few inks. The dots are short and curved like worms, and
    // evenly spread. In the lights there are bright ones on orange, and in the dark a few on indigo. They
    // are part of the paper, so they stay still when the camera moves.
    class PIL_API StippleEffect : public PostProcessEffect
    {
    public:
        ~StippleEffect() override;
        void Init() override;
        void Apply(CommandList& cmd, const std::shared_ptr<const DescriptorSet>& input) override;

        void SetLook(const StippleLook& look);
        const StippleLook& GetLook() const { return m_Look; }

    private:
        void MixInks();

        std::shared_ptr<Pipeline> m_Pipeline;
        std::shared_ptr<Texture2D> m_Dots;
        std::shared_ptr<const DescriptorSet> m_Textures;
        StippleLook m_Look = StippleLook::Sundown();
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
         * The last enabled effect renders to the output, or to the frame's main target if that is
         * null. With every effect off, the picture gets there as it is. The input may have any size,
         * also a new one each time. An output has to be as large as the input, with the same format
         * for its colours as the window.
         */
        void Process(const std::shared_ptr<Framebuffer>& input, const std::shared_ptr<Framebuffer>& output = nullptr);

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
        void ProcessInternal(const std::shared_ptr<Framebuffer>& inputFramebuffer, const std::shared_ptr<Framebuffer>& output);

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
