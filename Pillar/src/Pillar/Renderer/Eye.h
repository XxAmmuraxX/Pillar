#pragma once

#include "Pillar/Core.h"

#include <cstdint>
#include <deque>
#include <memory>

namespace Pillar {

    class CommandList;
    class Framebuffer;
    struct PixelReadback;

    // An eye that gets used to how bright a place is, as yours does when you leave a dark house. Every camera needs one of
    // its own, because each of them remembers what it has seen.
    //
    //   view.Adapts = &eye;                 // Renderer3D measures the picture, and uses the eye's exposure for the next ones.
    //   eye.Update(seconds, settings);      // Once per picture
    class PIL_API Eye
    {
    public:
        struct Settings
        {
            // 1 makes every place equally bright, also those that should be dark. 0 never adjusts.
            float Strength = 0.6f;
            // The brightness that needs no adjusting: what GetBrightness says where the light looks right as it is.
            float Normal = 0.18f;
            float Limit = 1.5f;   // How far it goes at most, in both directions. 1 doubles or halves the light.
            float ToBright = 3.0f; // How fast it adjusts to a brighter place, per second,
            float ToDark = 1.0f;   // and to a darker one. Eyes take longer for that.

            bool operator==(const Settings& other) const
            {
                return Strength == other.Strength && Normal == other.Normal && Limit == other.Limit && ToBright == other.ToBright && ToDark == other.ToDark;
            }
            bool operator!=(const Settings& other) const { return !(*this == other); }
        };

        // What to multiply the light with. 1 until something has been measured.
        float GetExposure() const;
        // How bright the lit part of what it sees is, before any exposure. 0 until something has been measured.
        float GetBrightness() const { return m_Brightness; }

        void Update(float seconds, const Settings& settings);
        // After a jump to somewhere else: the next thing it sees counts at once, as if it had been there for a while.
        void Forget();

        // Renderer3D shows it a small copy of the picture. The number is the exposure that is in there already.
        void Look(CommandList& commands, const Framebuffer& picture, float exposure);

        // How bright the part of a picture is that matters, given how much of the light it shows. The darker half doesn't
        // count, or a dark hallway would be turned up until it isn't dark any more. Nor do the brightest few, which are lamps.
        static float Measure(const PixelReadback& picture, float exposure);

    private:
        struct Seen
        {
            std::shared_ptr<const PixelReadback> Picture; // Arrives some pictures later
            float Exposure;
        };
        std::deque<Seen> m_Seen;
        float m_Brightness = 0.0f;
        float m_Stops = 0.0f; // How far it has adjusted: 1 doubles the light.
        bool m_IsNew = true;  // Nothing has been seen since it was made or forgot everything.
    };

}
