#pragma once

#include <cstdint>

namespace Pillar {

    // How light becomes what a screen can show. A lamp is easily a hundred times brighter than the brightest screen.
    enum class ToneCurve : uint8_t
    {
        Clear, // Everything a screen can show stays exactly as it is. Only what is brighter gets squeezed.
        Film   // Squeezes from middle grey on, and bright colours get paler. So very bright things stay apart from each other.
    };

    // The last steps of a picture, in the order in which light goes through an eye. Without any of them, it stays as it is.
    struct SceneFinish
    {
        // This share of all light spreads around where it comes from. So lamps glow. 0.05 is about right, and 0 is off.
        // A bulb has to be a lot brighter than the wall behind it for that, as real ones are: see EmissiveStrength.
        float Glow = 0.0f;
        float GlowWidth = 0.7f;    // How far, from 0 to 1
        ToneCurve Curve = ToneCurve::Clear;
        float FilmContrast = 1.15f, FilmColor = 1.1f; // Only for ToneCurve::Film. 1 is flat, and a bit pale.
        bool HideSteps = false;    // A little noise, so that dark walls show no stripes. Only for targets with 8 bits per colour
    };

}
