#pragma once

#include <glm/glm.hpp>
#include <cmath>

namespace Pillar {

    // Image files and colour pickers store sRGB, which spaces dark shades more closely than bright
    // ones. Amounts of light are linear, and only those can be added or averaged.
    // Both run from 0 to 1. Alpha is never sRGB.
    inline float SrgbToLinear(float value)
    {
        return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
    }

    inline float LinearToSrgb(float value)
    {
        // As double, because as float 1 would come out just below 1.
        return value <= 0.0031308f ? value * 12.92f : static_cast<float>(1.055 * std::pow(double(value), 1.0 / 2.4) - 0.055);
    }

    inline glm::vec3 SrgbToLinear(const glm::vec3& color)
    {
        return { SrgbToLinear(color.r), SrgbToLinear(color.g), SrgbToLinear(color.b) };
    }

    inline glm::vec3 LinearToSrgb(const glm::vec3& color)
    {
        return { LinearToSrgb(color.r), LinearToSrgb(color.g), LinearToSrgb(color.b) };
    }

}
