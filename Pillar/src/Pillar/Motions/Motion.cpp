#include "Pillar/Motions/Motion.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace Pillar {

    namespace {

        // The other three numbers are never larger than this.
        constexpr float MostOfOthers = 0.70710678f;
        constexpr float Steps15 = 32767.0f, Steps16 = 65535.0f;
        // What changes less than this doesn't change.
        constexpr float SameTurn = 1e-4f, SamePlace = 1e-5f;

        bool IsFinite(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

    }

    void PackRotation(const glm::quat& rotation, uint16_t* packed)
    {
        const float parts[4] = { rotation.x, rotation.y, rotation.z, rotation.w };
        int largest = 0;
        for (int i = 1; i < 4; ++i)
            if (std::abs(parts[i]) > std::abs(parts[largest]))
                largest = i;
        // All four negated are the same turn. So the largest can always be positive.
        const float sign = parts[largest] < 0.0f ? -1.0f : 1.0f;
        for (int i = 0, k = 0; i < 4; ++i)
        {
            if (i == largest)
                continue;
            const float share = (parts[i] * sign / MostOfOthers + 1.0f) * 0.5f;
            packed[k++] = static_cast<uint16_t>(std::clamp(share, 0.0f, 1.0f) * Steps15 + 0.5f);
        }
        packed[0] |= static_cast<uint16_t>((largest & 1) << 15);
        packed[1] |= static_cast<uint16_t>((largest >> 1) << 15);
    }

    glm::quat UnpackRotation(const uint16_t* packed)
    {
        constexpr float step = 2.0f * MostOfOthers / Steps15;
        const float a = (packed[0] & 0x7fff) * step - MostOfOthers;
        const float b = (packed[1] & 0x7fff) * step - MostOfOthers;
        const float c = (packed[2] & 0x7fff) * step - MostOfOthers;
        const float largest = std::sqrt(std::max(1.0f - a * a - b * b - c * c, 0.0f));
        switch (packed[0] >> 15 | packed[1] >> 15 << 1)
        {
            case 0:  return glm::quat(c, largest, a, b); // W comes first here.
            case 1:  return glm::quat(c, a, largest, b);
            case 2:  return glm::quat(c, a, b, largest);
            default: return glm::quat(largest, a, b, c);
        }
    }

    std::shared_ptr<const Motion> Motion::Create(const MotionSource& source)
    {
        auto motion = std::make_shared<Motion>();
        motion->m_FrameCount = source.FrameCount;
        motion->m_FramesPerSecond = source.FramesPerSecond;
        motion->m_MoveSpeed = source.MoveSpeed;
        const size_t frames = source.FrameCount;
        const auto fits = [frames](size_t count) { return count <= 1 || count == frames; };

        std::vector<const std::vector<glm::quat>*> turns;
        std::vector<const std::vector<glm::vec3>*> places;
        for (const MotionSource::Bone& bone : source.Bones)
        {
            const auto number = static_cast<uint16_t>(motion->m_Bones.size());
            if (motion->m_Bones.size() >= Nowhere || !fits(bone.Positions.size()) || !fits(bone.Rotations.size()) || !fits(bone.Scales.size()))
                return nullptr;
            motion->m_Bones.push_back({ bone.Name, !bone.Positions.empty(), !bone.Rotations.empty(), !bone.Scales.empty() });

            if (!bone.Rotations.empty())
            {
                const glm::quat first = bone.Rotations[0];
                bool changes = false;
                for (const glm::quat& turn : bone.Rotations)
                {
                    const float length = glm::length(turn);
                    if (!(length > 0.5f && length < 2.0f)) // Also catches what isn't a number.
                        return nullptr;
                    const float side = glm::dot(turn, first) < 0.0f ? -1.0f : 1.0f;
                    changes |= glm::length(turn * side - first) > SameTurn;
                }
                const glm::quat turn = glm::normalize(first);
                if (changes)
                {
                    motion->m_Turning.push_back(number);
                    turns.push_back(&bone.Rotations);
                }
                else
                    motion->m_Constants.push_back({ number, Part::Rotation, { turn.x, turn.y, turn.z, turn.w } });
            }
            for (const Part part : { Part::Position, Part::Scale })
            {
                const std::vector<glm::vec3>& list = part == Part::Position ? bone.Positions : bone.Scales;
                if (list.empty())
                    continue;
                glm::vec3 low = list[0], high = list[0];
                for (const glm::vec3& value : list)
                {
                    if (!IsFinite(value))
                        return nullptr;
                    low = glm::min(low, value);
                    high = glm::max(high, value);
                }
                const glm::vec3 size = high - low, largest = glm::max(glm::abs(low), glm::abs(high));
                if (!IsFinite(size))
                    return nullptr;
                if (std::max({ size.x, size.y, size.z }) <= SamePlace * std::max({ largest.x, largest.y, largest.z, 0.01f }))
                {
                    motion->m_Constants.push_back({ number, part, glm::vec4(list[0], 0.0f) });
                    continue;
                }
                motion->m_Ranges.push_back({ number, part, low, size / Steps16 });
                places.push_back(&list);
            }
        }

        // A motion in which nothing moves needs no frames, but it still takes its time.
        motion->m_Frames.resize(frames * (turns.size() + places.size()) * 3);
        uint16_t* next = motion->m_Frames.data();
        for (size_t frame = 0; frame < frames; ++frame)
        {
            for (const auto* list : turns)
            {
                PackRotation(glm::normalize((*list)[frame]), next);
                next += 3;
            }
            for (size_t i = 0; i < places.size(); ++i)
            {
                const Range& range = motion->m_Ranges[i];
                for (int axis = 0; axis < 3; ++axis)
                {
                    const float share = range.Step[axis] > 0.0f ? ((*places[i])[frame][axis] - range.Low[axis]) / range.Step[axis] : 0.0f;
                    *next++ = static_cast<uint16_t>(std::clamp(share + 0.5f, 0.0f, Steps16));
                }
            }
        }
        if (!motion->IsValid())
            return nullptr;
        motion->FindTravel();
        return motion;
    }

    // Everything that Sample trusts
    bool Motion::IsValid() const
    {
        const size_t stride = (m_Turning.size() + m_Ranges.size()) * 3;
        const auto isBone = [this](uint16_t bone) { return bone < m_Bones.size(); };
        std::set<std::string> names;
        for (const Bone& bone : m_Bones)
            if (bone.Name.empty() || !names.insert(bone.Name).second)
                return false;
        return m_FrameCount > 0 && m_FramesPerSecond > 0.0f && std::isfinite(m_FramesPerSecond) && std::isfinite(GetDuration()) &&
               std::isfinite(m_MoveSpeed) && m_Bones.size() < Nowhere && m_Frames.size() / m_FrameCount == stride && m_Frames.size() % m_FrameCount == 0 &&
               std::all_of(m_Turning.begin(), m_Turning.end(), isBone) &&
               std::all_of(m_Constants.begin(), m_Constants.end(), [&](const Constant& constant) {
                   return isBone(constant.Bone) && constant.What <= Part::Rotation && IsFinite(constant.Value) && std::isfinite(constant.Value.w) &&
                          (constant.What != Part::Rotation || std::abs(glm::length(constant.Value) - 1.0f) < 0.01f); }) &&
               std::all_of(m_Ranges.begin(), m_Ranges.end(), [&](const Range& range) {
                   return isBone(range.Bone) && range.What <= Part::Scale && IsFinite(range.Low) && IsFinite(range.Low + range.Step * Steps16); });
    }

    void Motion::FindTravel()
    {
        for (size_t i = 0; i < m_Ranges.size() && m_TravellingBone < 0; ++i)
        {
            if (m_Ranges[i].What != Part::Position)
                continue;
            m_TravellingBone = m_Ranges[i].Bone;
            const size_t stride = (m_Turning.size() + m_Ranges.size()) * 3;
            const uint16_t* first = m_Frames.data() + (m_Turning.size() + i) * 3;
            const uint16_t* last = first + (m_FrameCount - 1) * stride;
            m_Travel = m_Ranges[i].Step * glm::vec3(float(last[0]) - first[0], float(last[1]) - first[1], float(last[2]) - first[2]);
        }
    }

    void Motion::Sample(float seconds, TransformComponent* pose, const uint16_t* places) const
    {
        const auto find = [&](uint16_t bone) -> TransformComponent* {
            const uint16_t place = places ? places[bone] : bone;
            return place == Nowhere ? nullptr : &pose[place];
        };
        for (const Constant& constant : m_Constants)
        {
            TransformComponent* target = find(constant.Bone);
            if (!target)
                continue;
            if (constant.What == Part::Rotation)
                target->Rotation = glm::quat(constant.Value.w, constant.Value.x, constant.Value.y, constant.Value.z);
            else
                (constant.What == Part::Position ? target->Position : target->Scale) = constant.Value;
        }
        if (m_Frames.empty())
            return;

        const float last = static_cast<float>(m_FrameCount - 1);
        const float place = seconds > 0.0f ? std::min(seconds * m_FramesPerSecond, last) : 0.0f; // 0 also if it isn't a number.
        const uint32_t frame = static_cast<uint32_t>(place);
        const float share = place - static_cast<float>(frame);
        const size_t stride = (m_Turning.size() + m_Ranges.size()) * 3;
        const uint16_t* before = m_Frames.data() + frame * stride;
        const uint16_t* after = frame + 1 < m_FrameCount ? before + stride : before;

        for (const uint16_t bone : m_Turning)
        {
            if (TransformComponent* target = find(bone))
            {
                // Neighbouring frames are so close that a straight line is as good as an arc.
                const glm::quat a = UnpackRotation(before), b = UnpackRotation(after);
                const float cosine = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
                const float toB = cosine < 0.0f ? -share : share, toA = 1.0f - share;
                const glm::vec4 sum(a.x * toA + b.x * toB, a.y * toA + b.y * toB, a.z * toA + b.z * toB, a.w * toA + b.w * toB);
                const float shorten = 1.0f / std::sqrt(sum.x * sum.x + sum.y * sum.y + sum.z * sum.z + sum.w * sum.w);
                target->Rotation = glm::quat(sum.w * shorten, sum.x * shorten, sum.y * shorten, sum.z * shorten);
            }
            before += 3;
            after += 3;
        }
        for (const Range& range : m_Ranges)
        {
            if (TransformComponent* target = find(range.Bone))
            {
                const glm::vec3 a(before[0], before[1], before[2]), b(after[0], after[1], after[2]);
                (range.What == Part::Position ? target->Position : target->Scale) = range.Low + (a + (b - a) * share) * range.Step;
            }
            before += 3;
            after += 3;
        }
    }

    size_t Motion::GetSize() const
    {
        size_t size = sizeof(Motion) + m_Constants.size() * sizeof(Constant) + m_Turning.size() * sizeof(uint16_t) +
                      m_Ranges.size() * sizeof(Range) + m_Frames.size() * sizeof(uint16_t);
        for (const Bone& bone : m_Bones)
            size += sizeof(Bone) + bone.Name.size();
        return size;
    }

}
