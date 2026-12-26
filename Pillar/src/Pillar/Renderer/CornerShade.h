#pragma once

namespace Pillar {

    // Darkens corners, creases and the ground right below things, where little of the light from all around gets to. It is found
    // out from the finished picture's depth, so it works everywhere, but knows nothing of what the camera can't see.
    //
    //   view.Corners.Strength = 1.0f;
    struct CornerShade
    {
        float Strength = 0.0f;   // 1 is about as much as there really would be, and 0 is off. More is darker.
        float Radius = 0.6f;     // How far away something can be and still darken a place, in metres
        // How thick things are behind what one sees of them. Light gets past behind thin ones. In metres
        float Thickness = 0.25f;
        // Light that comes straight from a lamp or the sun isn't darkened, because its shadows know better. This much of it is
        // anyway, from 0 to 1. It isn't right, but looks good where lamps have no shadows.
        float Lamps = 0.0f;

        bool IsOn() const { return Strength > 0.0f && Radius > 0.0f; }
    };

}
