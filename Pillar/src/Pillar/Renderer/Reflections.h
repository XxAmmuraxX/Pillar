#pragma once

namespace Pillar {

    // Smooth surfaces show what is around them: mirrors, polished floors, wet streets, water and glass. Without this, they only mirror
    // the light from all around, without any shapes in it.
    //
    // Every pixel of a smooth surface sends one ray to where it mirrors. Rough surfaces blur what those rays have found, the more the
    // farther away it is. Small bulbs would get lost in that, so rough surfaces look at each lamp whose bulb has a material without
    // GivesLight. It needs a graphics card that can send rays, and Vulkan.
    //
    //   view.Mirrors.Strength = 1.0f;
    struct Reflections
    {
        float Strength = 0.0f;  // 1 is as much as there really would be, and 0 is off.
        float Roughest = 0.45f; // Surfaces that are rougher than this don't take part. They mirror hardly any shapes.
        float Reach = 150.0f;   // How far rays go, in metres. What is farther away counts as sky.
        float Spread = 1.0f;    // How much rough surfaces blur. 0 makes all of them perfect mirrors.

        bool IsOn() const { return Strength > 0.0f && Roughest > 0.0f && Reach > 0.0f; }
    };

}
