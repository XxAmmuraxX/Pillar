#pragma once

#include "SunsetBackdrop.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/PostProcessing.h"
#include "Pillar/Renderer/Renderer.h"

#include <imgui.h>

#include <algorithm>
#include <cstdint>
#include <memory>

// Draws a scene with the effects that are switched on, and has a panel for them.
class ScreenEffects
{
public:
    // Everything is off at first. This is the only thing to call before the first picture.
    void Init()
    {
        m_Stack.Init(16, 16); // It takes the size of the picture later.
        for (const std::shared_ptr<Pillar::PostProcessEffect>& effect :
             std::initializer_list<std::shared_ptr<Pillar::PostProcessEffect>>{ Backdrop, InkLines, Gradient, Stipple, Threshold, Grayscale, Fringes, Vignette })
        {
            m_Stack.AddEffect(effect);
            effect->SetEnabled(false);
        }
    }

    void Render(Pillar::Scene& scene, const Pillar::SceneView& view, const glm::vec4& background)
    {
        using namespace Pillar;
        const uint32_t width = Renderer::GetFrameWidth(), height = Renderer::GetFrameHeight();
        if (width == 0 || height == 0)
            return;

        RenderPassInfo pass;
        pass.Name = "Scene";
        pass.ClearColor = pass.ClearDepth = true;
        pass.ClearColorValue = Backdrop->IsEnabled() ? glm::vec4(0.0f) : background;
        const auto& effects = m_Stack.GetEffects();
        if (!Output && std::none_of(effects.begin(), effects.end(), [](const auto& effect) { return effect->IsEnabled(); }))
        {
            SceneRenderer::Render(scene, view, pass); // Straight to the window
            return;
        }

        if (!m_Picture)
            m_Picture = Framebuffer::Create({ width, height });
        else if (m_Picture->GetWidth() != width || m_Picture->GetHeight() != height)
            m_Picture->Resize(width, height);
        if (!m_Picture)
            return;
        pass.Target = m_Picture.get();
        SceneRenderer::Render(scene, view, pass);
        InkLines->SetView(view);
        if (Output && (Output->GetWidth() != width || Output->GetHeight() != height))
            Output->Resize(width, height);
        m_Stack.Process(m_Picture, Output);
    }

    std::shared_ptr<Pillar::Framebuffer> Output; // Where the finished picture goes. Null: to the window

    // Switches one of the two prints on or off. One over the other would only show the last one.
    void SwitchPrint(const Pillar::PostProcessEffect& print)
    {
        const bool stipple = &print == Stipple.get() && !Stipple->IsEnabled();
        const bool gradient = &print == Gradient.get() && !Gradient->IsEnabled();
        Stipple->SetEnabled(stipple);
        Gradient->SetEnabled(gradient);
    }

    // Inside a window of ImGui. The backdrop is up to the caller.
    void DrawControls()
    {
        using namespace Pillar;
        if (Toggle("Ink lines (L)", *InkLines))
        {
            float thickness = InkLines->GetThickness(), distance = InkLines->GetHalfDistance();
            float folds = InkLines->GetFolds(), unevenness = InkLines->GetUnevenness();
            glm::vec3 color = InkLines->GetColor();
            if (ImGui::SliderFloat("Thickness", &thickness, 0.5f, 10.0f, "%.1f pixels"))
                InkLines->SetThickness(thickness);
            if (ImGui::SliderFloat("Half as thick", &distance, 2.0f, 300.0f, "%.0f m away", ImGuiSliderFlags_Logarithmic))
                InkLines->SetHalfDistance(distance);
            if (ImGui::SliderFloat("Folds", &folds, 0.0f, 1.0f, "%.2f"))
                InkLines->SetFolds(folds);
            if (ImGui::SliderFloat("Unevenness", &unevenness, 0.0f, 1.0f, "%.2f"))
                InkLines->SetUnevenness(unevenness);
            if (ImGui::ColorEdit3("Ink", &color.x, ImGuiColorEditFlags_DisplayHex))
                InkLines->SetColor(color);
        }
        const bool stippled = Stipple->IsEnabled(), printed = Gradient->IsEnabled();
        if (Toggle("Print in dots (P)", *Stipple))
        {
            StippleLook look = Stipple->GetLook();
            bool changed = false;
            const auto inks = [&](const char* name, glm::vec3 StippleLook::Ink::* ink) {
                ImGui::PushID(name);
                for (size_t i = 0; i < look.Inks.size(); ++i)
                {
                    ImGui::PushID(static_cast<int>(i));
                    changed |= ImGui::ColorEdit3("##ink", &(look.Inks[i].*ink).x, ImGuiColorEditFlags_NoInputs);
                    ImGui::PopID();
                    ImGui::SameLine();
                }
                ImGui::PopID();
                ImGui::TextUnformatted(name);
            };
            inks("cool", &StippleLook::Ink::Cool);
            inks("grey", &StippleLook::Ink::Neutral);
            inks("warm", &StippleLook::Ink::Warm);
            changed |= ImGui::SliderFloat("Brightness", &look.Exposure, 0.4f, 1.8f, "%.2f");
            changed |= ImGui::SliderFloat("Contrast", &look.Contrast, 0.0f, 2.0f, "%.2f");
            changed |= ImGui::SliderFloat("Dots", &look.Dots, 0.0f, 2.0f, "%.2f");
            changed |= ImGui::SliderFloat("Size of the dots", &look.DotSize, 0.5f, 4.0f, "%.1f");
            changed |= ImGui::DragFloatRange2("Cool to warm", &look.Cool, &look.Warm, 0.01f, -1.0f, 1.0f, "%.2f");
            if (changed)
                Stipple->SetLook(look);
        }
        if (Toggle("Print in a few inks (G)", *Gradient))
        {
            GrainGradientPalette palette = Gradient->GetPalette();
            bool changed = false;
            for (size_t i = 0; i < palette.Stops.size(); ++i)
            {
                if (i > 0)
                    ImGui::SameLine();
                ImGui::PushID(static_cast<int>(i));
                changed |= ImGui::ColorEdit3("##ink", &palette.Stops[i].x, ImGuiColorEditFlags_NoInputs);
                ImGui::PopID();
            }
            ImGui::SameLine();
            ImGui::TextUnformatted("dark to bright");
            if (changed)
                Gradient->SetPalette(palette);
            float grain = Gradient->GetGrain(), size = Gradient->GetGrainSize(), exposure = Gradient->GetExposure();
            if (ImGui::SliderFloat("Grain", &grain, 0.0f, 1.0f, "%.2f"))
                Gradient->SetGrain(grain);
            if (ImGui::SliderFloat("Grain size", &size, 1.0f, 5.0f, "%.1f pixels"))
                Gradient->SetGrainSize(size);
            if (ImGui::SliderFloat("Brightness##gradient", &exposure, 0.4f, 1.8f, "%.2f"))
                Gradient->SetExposure(exposure);
        }
        if (stippled && Gradient->IsEnabled())
            Stipple->SetEnabled(false);
        else if (printed && Stipple->IsEnabled())
            Gradient->SetEnabled(false);
        if (Toggle("Three colours (T)", *Threshold))
        {
            ThresholdPalette colors = Threshold->GetPalette();
            bool changed = ImGui::ColorEdit3("Dark", &colors.Shadows.x, ImGuiColorEditFlags_DisplayHex);
            changed |= ImGui::ColorEdit3("Middle", &colors.Midtones.x, ImGuiColorEditFlags_DisplayHex);
            changed |= ImGui::ColorEdit3("Bright", &colors.Highlights.x, ImGuiColorEditFlags_DisplayHex);
            if (changed)
                Threshold->SetPalette(colors);
            // Pushing one limit past the other takes that one along. Equal ones leave the middle out.
            glm::vec2 limits = Threshold->GetThresholds();
            if (ImGui::SliderFloat("Middle from", &limits.x, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp))
                Threshold->SetThresholds(limits.x, std::max(limits.x, limits.y));
            if (ImGui::SliderFloat("Middle to", &limits.y, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp))
                Threshold->SetThresholds(std::min(limits.x, limits.y), limits.y);
            DrawBands(colors, Threshold->GetThresholds());
        }
        Toggle("Grey", *Grayscale);
        Toggle("Colour fringes", *Fringes);
        Toggle("Dark corners", *Vignette);
    }

    // The colours and sliders, not which effects are on.
    void ResetLook()
    {
        const Pillar::InkLinesEffect lines;
        InkLines->SetThickness(lines.GetThickness());
        InkLines->SetHalfDistance(lines.GetHalfDistance());
        InkLines->SetFolds(lines.GetFolds());
        InkLines->SetUnevenness(lines.GetUnevenness());
        InkLines->SetColor(lines.GetColor());
        Stipple->SetLook(Pillar::StippleLook::Sundown());
        const Pillar::GrainGradientEffect gradient;
        Gradient->SetPalette(gradient.GetPalette());
        Gradient->SetGrain(gradient.GetGrain());
        Gradient->SetGrainSize(gradient.GetGrainSize());
        Gradient->SetExposure(gradient.GetExposure());
        const Pillar::ThresholdEffect threshold;
        Threshold->SetPalette(threshold.GetPalette());
        Threshold->SetThresholds(threshold.GetThresholds().x, threshold.GetThresholds().y);
        for (const auto& effect : m_Stack.GetEffects())
            effect->SetIntensity(1.0f);
    }

    // In the order they are applied.
    const std::shared_ptr<SunsetBackdrop> Backdrop = std::make_shared<SunsetBackdrop>();
    const std::shared_ptr<Pillar::InkLinesEffect> InkLines = std::make_shared<Pillar::InkLinesEffect>();
    const std::shared_ptr<Pillar::GrainGradientEffect> Gradient = std::make_shared<Pillar::GrainGradientEffect>();
    const std::shared_ptr<Pillar::StippleEffect> Stipple = std::make_shared<Pillar::StippleEffect>();
    const std::shared_ptr<Pillar::ThresholdEffect> Threshold = std::make_shared<Pillar::ThresholdEffect>();
    const std::shared_ptr<Pillar::GrayscaleEffect> Grayscale = std::make_shared<Pillar::GrayscaleEffect>();
    const std::shared_ptr<Pillar::ChromaticAberrationEffect> Fringes = std::make_shared<Pillar::ChromaticAberrationEffect>();
    const std::shared_ptr<Pillar::VignetteEffect> Vignette = std::make_shared<Pillar::VignetteEffect>();

private:
    // A switch, and how strong the effect is. Returns whether it is on.
    static bool Toggle(const char* name, Pillar::PostProcessEffect& effect)
    {
        bool on = effect.IsEnabled();
        if (ImGui::Checkbox(name, &on))
            effect.SetEnabled(on);
        if (!on)
            return false;
        ImGui::PushID(name);
        float strength = effect.GetIntensity();
        if (ImGui::SliderFloat("Strength", &strength, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp))
            effect.SetIntensity(strength);
        ImGui::PopID();
        return true;
    }

    // Shows which brightness gets which colour, on the same scale as the sliders above it.
    static void DrawBands(const Pillar::ThresholdPalette& colors, const glm::vec2& limits)
    {
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float width = ImGui::CalcItemWidth(), height = ImGui::GetFrameHeight();
        const auto band = [&](float from, float to, const glm::vec3& color) {
            ImGui::GetWindowDrawList()->AddRectFilled({ origin.x + width * from, origin.y }, { origin.x + width * to, origin.y + height },
                                                      ImGui::GetColorU32(ImVec4(color.r, color.g, color.b, 1.0f)));
        };
        band(0.0f, limits.x, colors.Shadows);
        band(limits.x, limits.y, colors.Midtones);
        band(limits.y, 1.0f, colors.Highlights);
        ImGui::Dummy({ width, height });
        ImGui::SameLine();
        ImGui::TextUnformatted("dark to bright");
    }

    Pillar::PostProcessStack m_Stack;
    std::shared_ptr<Pillar::Framebuffer> m_Picture;
};
