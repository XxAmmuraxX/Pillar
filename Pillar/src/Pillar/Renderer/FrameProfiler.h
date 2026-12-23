#pragma once

#include "Pillar/Core.h"
#include "Pillar/Renderer/FrameStats.h"

#include <deque>

namespace Pillar {

    struct GpuTimestamps;

    // Collects FrameStats for the renderer and pairs late GPU results with the frame they belong to.
    class PIL_API FrameProfiler
    {
    public:
        // The frame being built. Uploads between frames count towards the next one.
        FrameStats Current;

        void Close();
        void Discard() { Current = {}; }

        // Completes the last closed frame once the next one starts. Later calls keep the first value.
        void SetFrameTime(float milliseconds);
        void Resolve(const GpuTimestamps& result);

        const FrameStats& Latest() const { return m_Latest; }

    private:
        void PublishOldest();

        std::deque<FrameStats> m_Pending;
        FrameStats m_Latest;
    };

}
