#pragma once

#include <glm/glm.hpp>

#include <cstdint>

namespace Pillar {

    // Shows how light gets to where it is, over the finished picture. It is for finding out why something looks the way it does,
    // and for learning. Everything is off at first. All that needs rays only works where RayScene::IsSupported.
    //
    //   view.Xray.Lamps = view.Xray.Rays = true;
    struct LightXray
    {
        enum class Light : uint8_t
        {
            All,
            Straight, // Only what comes from lamps and the sun without touching anything on its way
            Bounced,  // Only what comes from everything else
            Corners,  // Not light at all, but how much of it CornerShade lets through: white is all of it
            Mirrored, // Only what smooth surfaces show of what is around them (see Reflections)
            Air       // Only what dust and fog throw back of the light that passes through them (see LightBeams)
        };
        Light Shows = Light::All;
        bool WhiteWalls = false; // As if everything was painted white. Then one only sees the light.

        bool Lamps = false; // A ball where each lamp is, and lines around all that it can reach
        bool Rays = false;  // Light on its way: it leaves the lamps, bounces, and takes the colours of the walls with it.
        uint32_t RaysPerLamp = 32; // From 1 to 256
        uint32_t RayBounces = 3;   // From 0 to 4
        float SunRaysApart = 0.5f; // In metres

        // Where one spot gets its light from: a line to each lamp, red and only up to what is in the way if it can't be seen
        // from there, and one to each measuring point that it asks (see BounceLight).
        bool Spot = false;
        glm::vec3 SpotEye{ 0.0f }, SpotWay{ 0.0f, 0.0f, -1.0f }; // The spot is the first thing along this way.

        bool Points = false;    // The measuring points, as balls that show how much light comes to them from each side
        int Box = 0;            // Of which box. Below 0: of all
        bool PointRays = false; // All rays of the one that matters most for the spot

        float Dims = 0.35f;         // How much darker the picture gets behind all that, from 0 to 1
        float ThroughWalls = 0.2f;  // How well one sees what is behind something, from 0 to 1
        float Time = 0.0f;          // Seconds, for light that moves

        bool Draws() const { return Lamps || Rays || Spot || Points || PointRays; }
        bool NeedsRays() const { return Rays || Spot || Points || PointRays; }
    };

}
