#include "Pillar/Renderer/FrameProfiler.h"
#include "Pillar/Renderer/GraphicsDevice.h"

#include <algorithm>

namespace Pillar {

    void FrameProfiler::Close()
    {
        m_Pending.push_back(std::move(Current));
        Current = {};

        // GPU results normally arrive within a few frames. Without them, still report the rest.
        constexpr size_t maxPending = 8;
        if (m_Pending.size() > maxPending)
            PublishOldest();
    }

    void FrameProfiler::SetFrameTime(float milliseconds)
    {
        if (!m_Pending.empty() && m_Pending.back().FrameMs == 0.0f)
            m_Pending.back().FrameMs = milliseconds;
    }

    void FrameProfiler::Resolve(const GpuTimestamps& result)
    {
        // Results arrive in order, so anything older was dropped by the backend.
        while (!m_Pending.empty() && m_Pending.front().Frame < result.Frame)
            m_Pending.pop_front();
        if (m_Pending.empty() || m_Pending.front().Frame != result.Frame)
            return;

        // Each pass wrote one timestamp at its start and one at its end.
        FrameStats& stats = m_Pending.front();
        double end = 0.0;
        for (size_t i = 0; i < stats.Passes.size() && 2 * i + 1 < result.Milliseconds.size(); ++i)
        {
            const double passEnd = result.Milliseconds[2 * i + 1];
            stats.Passes[i].GpuMs = static_cast<float>(passEnd - result.Milliseconds[2 * i]);
            end = std::max(end, passEnd);
        }
        stats.GpuMs = static_cast<float>(end);
        stats.HasGpuTimes = true;
        PublishOldest();
    }

    void FrameProfiler::PublishOldest()
    {
        m_Latest = std::move(m_Pending.front());
        m_Pending.pop_front();
    }

}
