#include "Platform/OpenGL/OpenGLTimestamps.h"

#include <glad/gl.h>

#include <algorithm>

namespace Pillar {

    OpenGLTimestamps::OpenGLTimestamps()
    {
        GLint bits = 0;
        glGetQueryiv(GL_TIMESTAMP, GL_QUERY_COUNTER_BITS, &bits);
        m_Supported = bits > 0;
        for (auto& slot : m_Slots)
            glCreateQueries(GL_TIMESTAMP, static_cast<GLsizei>(slot.Queries.size()), slot.Queries.data());
    }

    OpenGLTimestamps::~OpenGLTimestamps()
    {
        for (auto& slot : m_Slots)
            glDeleteQueries(static_cast<GLsizei>(slot.Queries.size()), slot.Queries.data());
    }

    void OpenGLTimestamps::Write(uint32_t index)
    {
        if (!m_Supported)
            return;
        auto& slot = m_Slots[m_Current];
        // If the GPU is this far behind, drop the old results instead of waiting for them.
        if (slot.Frame)
            slot.Frame = slot.Count = 0;

        glQueryCounter(slot.Queries[index], GL_TIMESTAMP);
        slot.Count = std::max(slot.Count, index + 1);
        slot.Last = index;
    }

    void OpenGLTimestamps::EndFrame(uint64_t frame)
    {
        auto& slot = m_Slots[m_Current];
        if (!slot.Count)
            return;
        slot.Frame = frame;
        m_Current = (m_Current + 1) % m_Slots.size();
    }

    void OpenGLTimestamps::AbortFrame()
    {
        auto& slot = m_Slots[m_Current];
        if (!slot.Frame)
            slot.Count = 0;
    }

    bool OpenGLTimestamps::Poll(GpuTimestamps& result)
    {
        // The slot to be written next holds the oldest results.
        for (size_t i = 0; i < m_Slots.size(); ++i)
        {
            auto& slot = m_Slots[(m_Current + i) % m_Slots.size()];
            if (!slot.Frame)
                continue;

            GLuint ready = GL_FALSE;
            glGetQueryObjectuiv(slot.Queries[slot.Last], GL_QUERY_RESULT_AVAILABLE, &ready);
            if (!ready)
                return false;

            result.Frame = slot.Frame;
            result.Milliseconds.resize(slot.Count);
            GLuint64 first = 0;
            for (uint32_t query = 0; query < slot.Count; ++query)
            {
                GLuint64 nanoseconds = 0;
                glGetQueryObjectui64v(slot.Queries[query], GL_QUERY_RESULT, &nanoseconds);
                if (query == 0)
                    first = nanoseconds;
                result.Milliseconds[query] = static_cast<double>(nanoseconds - first) * 1e-6;
            }
            slot.Frame = slot.Count = 0;
            return true;
        }
        return false;
    }

}
