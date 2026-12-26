#include "Pillar/Renderer/Eye.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/PixelReadback.h"

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace Pillar {

    float Eye::GetExposure() const
    {
        return std::exp2(m_Stops);
    }

    void Eye::Forget()
    {
        m_Seen.clear();
        m_IsNew = true;
    }

    float Eye::Measure(const PixelReadback& picture, float exposure)
    {
        if (!picture.IsReady() || picture.Format != RenderFormat::R11G11B10F || !(exposure > 0.0f))
            return 0.0f;
        // Counts how many pixels are about equally bright, in steps of a fifth of a stop. Black ones don't count at all:
        // there is nothing to see in them.
        constexpr float Lowest = -16.0f, Steps = 5.0f;
        std::array<uint32_t, 160> counts{};
        uint32_t count = 0;
        for (uint32_t y = 0; y < picture.Size.Height; ++y)
            for (uint32_t x = 0; x < picture.Size.Width; ++x)
            {
                const float brightness = glm::dot(glm::unpackF2x11_1x10(picture.At<uint32_t>(x, y)), glm::vec3(0.2126f, 0.7152f, 0.0722f)) / exposure;
                if (!(brightness > 0.0f) || std::isinf(brightness))
                    continue;
                const float step = (std::log2(brightness) - Lowest) * Steps;
                ++counts[static_cast<size_t>(std::clamp(step, 0.0f, float(counts.size() - 1)))];
                ++count;
            }
        if (count == 0)
            return 0.0f;

        const float from = 0.5f * count, to = 0.95f * count;
        float passed = 0.0f, sum = 0.0f, taken = 0.0f;
        for (size_t i = 0; i < counts.size(); ++i)
        {
            const float part = std::max(std::min(passed + counts[i], to) - std::max(passed, from), 0.0f);
            sum += part * (Lowest + (i + 0.5f) / Steps);
            taken += part;
            passed += counts[i];
        }
        return std::exp2(sum / taken);
    }

    void Eye::Look(CommandList& commands, const Framebuffer& picture, float exposure)
    {
        // If nobody updates it, it must not collect pictures forever.
        if (m_Seen.size() >= 8)
            m_Seen.pop_front();
        m_Seen.push_back({ commands.ReadPixels(picture, 0, 0, picture.GetWidth(), picture.GetHeight()), exposure });
    }

    void Eye::Update(float seconds, const Settings& settings)
    {
        while (!m_Seen.empty() && (!m_Seen.front().Picture || m_Seen.front().Picture->IsReady()))
        {
            if (m_Seen.front().Picture)
                if (const float brightness = Measure(*m_Seen.front().Picture, m_Seen.front().Exposure); brightness > 0.0f)
                    m_Brightness = brightness;
            m_Seen.pop_front();
        }
        if (m_Brightness <= 0.0f)
            return;
        const float limit = std::max(settings.Limit, 0.0f);
        const float wanted = std::clamp(std::log2(std::max(settings.Normal, 1e-6f) / m_Brightness) * settings.Strength, -limit, limit);
        // More light than it is used to: it has to close.
        const float speed = wanted < m_Stops ? settings.ToBright : settings.ToDark;
        m_Stops = m_IsNew ? wanted : m_Stops + (wanted - m_Stops) * (1.0f - std::exp(-std::max(speed, 0.0f) * std::max(seconds, 0.0f)));
        m_IsNew = false;
    }

}
