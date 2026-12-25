#pragma once

#include "Pillar/Core.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Pillar {

    // A motion as plain numbers: how each bone lies at evenly spaced times. Motion::Create packs it.
    struct MotionSource
    {
        // Everything is relative to the bone's parent, like a TransformComponent. Each list is empty
        // if the motion doesn't say anything about it, has one entry if it never changes, and one for
        // each frame otherwise.
        struct Bone
        {
            std::string Name;
            std::vector<glm::vec3> Positions;
            std::vector<glm::quat> Rotations;
            std::vector<glm::vec3> Scales;
        };
        std::vector<Bone> Bones; // Parents before children. Each name once.
        uint32_t FrameCount = 1;
        float FramesPerSecond = 30.0f; // The first frame is at time 0, and the last one at the end.
        float MoveSpeed = 0.0f;        // See Motion::GetMoveSpeed.
    };

    // How the bones of a character move over a few seconds, such as one round of walking. The asset
    // has the ending .motion. It knows bones only by name, so every character whose bones have the same
    // names can use it.
    //
    // What never changes is stored once. The rest takes 6 bytes for each turn, position or scale in
    // each frame, and lies in memory frame after frame, because one pose needs two neighbouring frames.
    class PIL_API Motion
    {
    public:
        // Null if the lists have the wrong length or numbers that are no numbers.
        static std::shared_ptr<const Motion> Create(const MotionSource& source);

        struct Bone
        {
            std::string Name;
            bool HasPosition = false, HasRotation = false, HasScale = false; // What the motion says something about
        };
        const std::vector<Bone>& GetBones() const { return m_Bones; }

        float GetDuration() const { return static_cast<float>(m_FrameCount - 1) / m_FramesPerSecond; } // Seconds
        uint32_t GetFrameCount() const { return m_FrameCount; }
        float GetFramesPerSecond() const { return m_FramesPerSecond; }
        // How fast a character has to move with it so that its feet don't slide, in metres per second.
        // Import measures it. 0 if the character stays where it is.
        float GetMoveSpeed() const { return m_MoveSpeed; }

        // The first bone that changes its place, most often the hips, and how far it is from where it
        // began at the end. Relative to its parent. -1 if there is none.
        int GetTravellingBone() const { return m_TravellingBone; }
        const glm::vec3& GetTravel() const { return m_Travel; }

        // How the bones lie at a time in seconds, from between two frames. Before the start and after
        // the end, it is the first and the last frame.
        //
        // Bone i of the motion goes to pose[places[i]], or nowhere if that is Nowhere. Without places it
        // goes to pose[i]. What the motion says nothing about stays as it is.
        void Sample(float seconds, TransformComponent* pose, const uint16_t* places = nullptr) const;
        static constexpr uint16_t Nowhere = 0xffff;

        // Bytes that the motion takes in memory. The file is a little smaller.
        size_t GetSize() const;

    private:
        friend struct MotionFile;

        enum class Part : uint16_t { Position, Scale, Rotation };
        // Something that stays the same
        struct Constant
        {
            uint16_t Bone;
            Part What;
            glm::vec4 Value;
        };
        // Where a position or scale can be. Frames hold numbers from 0 to 65535 in between.
        struct Range
        {
            uint16_t Bone;
            Part What;
            glm::vec3 Low, Step;
        };

        void FindTravel();
        bool IsValid() const;

        std::vector<Bone> m_Bones;
        uint32_t m_FrameCount = 1;
        float m_FramesPerSecond = 30.0f;
        float m_MoveSpeed = 0.0f;
        int m_TravellingBone = -1;
        glm::vec3 m_Travel{ 0.0f };

        std::vector<Constant> m_Constants;
        std::vector<uint16_t> m_Turning; // The bones whose turns each frame begins with
        std::vector<Range> m_Ranges;     // The positions and scales that follow
        std::vector<uint16_t> m_Frames;  // Three numbers for each of them
    };

    // A turn in 48 bits. A turn is four numbers whose squares add up to 1, so the largest one can be
    // worked out from the others. Two bits say which one that is, and 15 go to each of the others.
    // Off by less than 0.01 degrees.
    PIL_API void PackRotation(const glm::quat& rotation, uint16_t* packed);
    PIL_API glm::quat UnpackRotation(const uint16_t* packed);

}
