#include "Platform/OpenAL/OpenALSource.h"
#include "Platform/OpenAL/OpenALContext.h"
#include "Pillar/Logger.h"
#include <AL/efx.h>
#include <algorithm>
#include <cmath>

namespace Pillar {

    namespace
    {
        // The extension of OpenAL that can filter sounds. Its functions have to be asked for.
        struct Filters
        {
            LPALGENFILTERS Generate = nullptr;
            LPALDELETEFILTERS Delete = nullptr;
            LPALFILTERI SetInteger = nullptr;
            LPALFILTERF SetNumber = nullptr;

            explicit operator bool() const { return Generate && Delete && SetInteger && SetNumber; }
        };

        const Filters& GetFilters()
        {
            static const Filters filters = [] {
                Filters found;
                if (alcIsExtensionPresent(OpenALContext::GetDevice(), "ALC_EXT_EFX") == ALC_TRUE)
                {
                    found.Generate = reinterpret_cast<LPALGENFILTERS>(alGetProcAddress("alGenFilters"));
                    found.Delete = reinterpret_cast<LPALDELETEFILTERS>(alGetProcAddress("alDeleteFilters"));
                    found.SetInteger = reinterpret_cast<LPALFILTERI>(alGetProcAddress("alFilteri"));
                    found.SetNumber = reinterpret_cast<LPALFILTERF>(alGetProcAddress("alFilterf"));
                }
                return found;
            }();
            return filters;
        }
    }

    OpenALSource::OpenALSource()
    {
        m_ContextGeneration = OpenALContext::GetGeneration();
        OpenALContext::ClearError();
        // Generate OpenAL source
        alGenSources(1, &m_SourceID);
        if (!OpenALContext::CheckError("alGenSources"))
        {
            PIL_CORE_ERROR("OpenALSource: Failed to generate source");
            m_SourceID = 0;
            return;
        }

        OpenALContext::ClearError();
        // Set default properties
        alSourcef(m_SourceID, AL_GAIN, m_Volume);
        alSourcef(m_SourceID, AL_PITCH, m_Pitch);
        alSourcei(m_SourceID, AL_LOOPING, m_Looping ? AL_TRUE : AL_FALSE);
        alSource3f(m_SourceID, AL_POSITION, m_Position.x, m_Position.y, m_Position.z);
        alSource3f(m_SourceID, AL_VELOCITY, m_Velocity.x, m_Velocity.y, m_Velocity.z);
        alSourcef(m_SourceID, AL_REFERENCE_DISTANCE, m_MinDistance);
        alSourcef(m_SourceID, AL_MAX_DISTANCE, m_MaxDistance);
        alSourcef(m_SourceID, AL_ROLLOFF_FACTOR, m_RolloffFactor);
        OpenALContext::CheckError("initialize source properties");

        PIL_CORE_TRACE("OpenALSource: Created source ID {0}", m_SourceID);
    }

    OpenALSource::~OpenALSource()
    {
        if (HasValidContext())
        {
            OpenALContext::ClearError();
            // Stop playback before deleting
            alSourceStop(m_SourceID);
            alSourcei(m_SourceID, AL_BUFFER, 0); // Detach buffer
            alDeleteSources(1, &m_SourceID);
            if (m_Filter)
                GetFilters().Delete(1, &m_Filter);
            OpenALContext::CheckError("alDeleteSources");
        }
    }

    bool OpenALSource::HasValidContext() const
    {
        return m_SourceID != 0 && OpenALContext::IsGenerationCurrent(m_ContextGeneration);
    }

    void OpenALSource::SetBuffer(const std::shared_ptr<AudioBuffer>& buffer)
    {
        m_Buffer = buffer;
        
        if (!HasValidContext())
            return;

        if (buffer)
        {
            OpenALContext::ClearError();
            alSourcei(m_SourceID, AL_BUFFER, static_cast<ALint>(buffer->GetBufferID()));
            OpenALContext::CheckError("SetBuffer");
        }
        else
        {
            // Detach buffer
            OpenALContext::ClearError();
            alSourcei(m_SourceID, AL_BUFFER, 0);
            OpenALContext::CheckError("detach buffer");
        }
    }

    void OpenALSource::Play()
    {
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSourcePlay(m_SourceID);
        OpenALContext::CheckError("alSourcePlay");
    }

    void OpenALSource::Pause()
    {
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSourcePause(m_SourceID);
        OpenALContext::CheckError("alSourcePause");
    }

    void OpenALSource::Stop()
    {
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSourceStop(m_SourceID);
        OpenALContext::CheckError("alSourceStop");
    }

    void OpenALSource::Rewind()
    {
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSourceRewind(m_SourceID);
        OpenALContext::CheckError("alSourceRewind");
    }

    AudioState OpenALSource::GetState() const
    {
        if (!HasValidContext())
            return AudioState::Stopped;

        ALint state;
        OpenALContext::ClearError();
        alGetSourcei(m_SourceID, AL_SOURCE_STATE, &state);
        if (!OpenALContext::CheckError("alGetSourcei"))
            return AudioState::Stopped;

        switch (state)
        {
            case AL_PLAYING: return AudioState::Playing;
            case AL_PAUSED:  return AudioState::Paused;
            default:         return AudioState::Stopped;
        }
    }

    bool OpenALSource::IsPlaying() const
    {
        return GetState() == AudioState::Playing;
    }

    bool OpenALSource::IsPaused() const
    {
        return GetState() == AudioState::Paused;
    }

    bool OpenALSource::IsStopped() const
    {
        return GetState() == AudioState::Stopped;
    }

    void OpenALSource::SetVolume(float volume)
    {
        m_Volume = std::clamp(volume, 0.0f, 1.0f);
        
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        ApplyVolume();
        OpenALContext::CheckError("SetVolume");
    }

    void OpenALSource::ApplyVolume()
    {
        alSourcef(m_SourceID, AL_GAIN, m_Volume * (1.0f - 0.35f * m_Muffled));
    }

    void OpenALSource::SetMuffled(float amount)
    {
        amount = std::clamp(amount, 0.0f, 1.0f);
        if (amount == m_Muffled)
            return;
        m_Muffled = amount;

        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        ApplyVolume();
        if (const Filters& filters = GetFilters())
        {
            if (!m_Filter && amount > 0.0f)
            {
                filters.Generate(1, &m_Filter);
                filters.SetInteger(m_Filter, AL_FILTER_TYPE, AL_FILTER_LOWPASS);
            }
            if (m_Filter)
            {
                // How much of the high tones is left. People hear in steps of loudness, so this is a power.
                filters.SetNumber(m_Filter, AL_LOWPASS_GAINHF, std::max(std::pow(0.02f, amount), AL_LOWPASS_MIN_GAINHF));
                // The source copies the filter, so it has to be given again after every change.
                alSourcei(m_SourceID, AL_DIRECT_FILTER, amount > 0.0f ? static_cast<ALint>(m_Filter) : AL_FILTER_NULL);
            }
        }
        OpenALContext::CheckError("SetMuffled");
    }

    void OpenALSource::SetPitch(float pitch)
    {
        m_Pitch = std::clamp(pitch, 0.5f, 2.0f);
        
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSourcef(m_SourceID, AL_PITCH, m_Pitch);
        OpenALContext::CheckError("SetPitch");
    }

    void OpenALSource::SetLooping(bool loop)
    {
        m_Looping = loop;
        
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSourcei(m_SourceID, AL_LOOPING, loop ? AL_TRUE : AL_FALSE);
        OpenALContext::CheckError("SetLooping");
    }

    void OpenALSource::SetPosition(const glm::vec3& position)
    {
        m_Position = position;
        
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSource3f(m_SourceID, AL_POSITION, position.x, position.y, position.z);
        OpenALContext::CheckError("SetPosition");
    }

    void OpenALSource::SetVelocity(const glm::vec3& velocity)
    {
        m_Velocity = velocity;
        
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSource3f(m_SourceID, AL_VELOCITY, velocity.x, velocity.y, velocity.z);
        OpenALContext::CheckError("SetVelocity");
    }

    void OpenALSource::SetDirection(const glm::vec3& direction)
    {
        m_Direction = direction;
        
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSource3f(m_SourceID, AL_DIRECTION, direction.x, direction.y, direction.z);
        OpenALContext::CheckError("SetDirection");
    }

    void OpenALSource::SetMinDistance(float distance)
    {
        m_MinDistance = std::max(0.0f, distance);
        
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSourcef(m_SourceID, AL_REFERENCE_DISTANCE, m_MinDistance);
        OpenALContext::CheckError("SetMinDistance");
    }

    void OpenALSource::SetMaxDistance(float distance)
    {
        m_MaxDistance = std::max(0.0f, distance);
        
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSourcef(m_SourceID, AL_MAX_DISTANCE, m_MaxDistance);
        OpenALContext::CheckError("SetMaxDistance");
    }

    void OpenALSource::SetRolloffFactor(float factor)
    {
        m_RolloffFactor = std::max(0.0f, factor);
        
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSourcef(m_SourceID, AL_ROLLOFF_FACTOR, m_RolloffFactor);
        OpenALContext::CheckError("SetRolloffFactor");
    }

    void OpenALSource::SetPlaybackPosition(float seconds)
    {
        if (!HasValidContext())
            return;

        OpenALContext::ClearError();
        alSourcef(m_SourceID, AL_SEC_OFFSET, std::max(0.0f, seconds));
        OpenALContext::CheckError("SetPlaybackPosition");
    }

    float OpenALSource::GetPlaybackPosition() const
    {
        if (!HasValidContext())
            return 0.0f;

        ALfloat seconds = 0.0f;
        OpenALContext::ClearError();
        alGetSourcef(m_SourceID, AL_SEC_OFFSET, &seconds);
        if (!OpenALContext::CheckError("alGetSourcef"))
            return 0.0f;
        return seconds;
    }

}
