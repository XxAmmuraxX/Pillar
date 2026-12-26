#pragma once

#include <cstdint>

namespace Pillar {

    // Dust and fog throw back a little of the light that passes through them. So one sees the light of lamps and of the sun on its way:
    // a beam through a window, the cone below a street lamp, and the shadows of things in the middle of a room.
    //
    // It works with the shadow maps of the lamps, or with their rays, so a lamp needs SceneLamp::CastsShadows for beams with shapes. It
    // is worked out for a picture that is half as large as the real one.
    //
    //   view.Beams.Strength = 1.0f;
    struct LightBeams
    {
        float Strength = 0.0f; // 1 is about as much light as there really would be, and 0 is off.
        float Dust = 0.015f;   // How much of the light clear air throws back in each metre. That of SceneFog comes on top.
        float Forward = 0.5f;  // How much brighter it is when one looks towards the lamp, from 0 to 0.9. 0 is the same from everywhere.
        float Uneven = 0.3f;   // How much thicker and thinner the air is from place to place, from 0 to 1
        float Reach = 80.0f;   // How far to look, in metres
        float Sun = 1.0f;      // How much of the sun's light takes part. A sun without shadows doesn't.
        // How often each pixel looks at each lamp on its way. Sixteen neighbours share what they find, so 8 is as good as 128.
        uint32_t Steps = 8;
        float Time = 0.0f;     // Seconds, for air that moves

        bool IsOn() const { return Strength > 0.0f && Reach > 0.0f; }
    };

}
