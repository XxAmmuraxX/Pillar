#include "Pillar/Assets/MotionFile.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Logger.h"
#include "Pillar/Utils/Hash.h"
#include <algorithm>
#include <cstddef>
#include <cstring>

namespace Pillar {

    // Followed by one byte for each bone that says what it has, their names, each with a 0 at its end,
    // and the lists of the motion. Everything is little-endian, as on every platform the engine supports.
    struct MotionFileHeader
    {
        char Magic[4] = { 'P', 'I', 'L', 'A' };
        uint32_t FormatVersion = 1;
        uint64_t Checksum = 0; // Of everything after it
        uint32_t FrameCount = 0;
        float FramesPerSecond = 0.0f;
        float MoveSpeed = 0.0f;
        uint32_t BoneCount = 0;
        uint32_t NameBytes = 0;
        uint32_t ConstantCount = 0;
        uint32_t TurningCount = 0;
        uint32_t RangeCount = 0;
    };
    static_assert(sizeof(MotionFileHeader) == 48, "The header is written as is, so it can't have gaps");

    static constexpr size_t ChecksumStart = offsetof(MotionFileHeader, FrameCount);

    static uint64_t GetChecksum(const std::vector<uint8_t>& file)
    {
        return HashBytes(file.data() + ChecksumStart, file.size() - ChecksumStart);
    }

    std::vector<uint8_t> MotionFile::Serialize(const Motion& motion)
    {
        static_assert(sizeof(Motion::Constant) == 20 && sizeof(Motion::Range) == 28, "These are written as they are, so they can't have gaps");

        std::string names;
        std::vector<uint8_t> parts;
        for (const Motion::Bone& bone : motion.m_Bones)
        {
            names.append(bone.Name.c_str(), std::strlen(bone.Name.c_str()) + 1);
            parts.push_back(static_cast<uint8_t>((bone.HasPosition ? 1 : 0) | (bone.HasRotation ? 2 : 0) | (bone.HasScale ? 4 : 0)));
        }

        MotionFileHeader header;
        header.FrameCount = motion.m_FrameCount;
        header.FramesPerSecond = motion.m_FramesPerSecond;
        header.MoveSpeed = motion.m_MoveSpeed;
        header.BoneCount = static_cast<uint32_t>(motion.m_Bones.size());
        header.NameBytes = static_cast<uint32_t>(names.size());
        header.ConstantCount = static_cast<uint32_t>(motion.m_Constants.size());
        header.TurningCount = static_cast<uint32_t>(motion.m_Turning.size());
        header.RangeCount = static_cast<uint32_t>(motion.m_Ranges.size());

        std::vector<uint8_t> file;
        AssetFiles::Append(file, &header, 1);
        AssetFiles::Append(file, parts.data(), parts.size());
        AssetFiles::Append(file, names.data(), names.size());
        AssetFiles::Append(file, motion.m_Constants.data(), motion.m_Constants.size());
        AssetFiles::Append(file, motion.m_Turning.data(), motion.m_Turning.size());
        AssetFiles::Append(file, motion.m_Ranges.data(), motion.m_Ranges.size());
        AssetFiles::Append(file, motion.m_Frames.data(), motion.m_Frames.size());
        header.Checksum = GetChecksum(file);
        std::memcpy(file.data(), &header, sizeof(header));
        return file;
    }

    bool MotionFile::Save(const std::filesystem::path& file, const Motion& motion)
    {
        const std::vector<uint8_t> bytes = Serialize(motion);
        if (AssetFiles::WriteAtomic(file, bytes.data(), bytes.size()))
            return true;
        PIL_CORE_ERROR("Can't write '{}'", AssetFiles::ToUtf8(file));
        return false;
    }

    std::shared_ptr<const Motion> MotionFile::Load(const std::filesystem::path& file)
    {
        const auto fail = [&file](const char* reason) -> std::shared_ptr<const Motion> {
            PIL_CORE_ERROR("Can't load motion '{}': {}", AssetFiles::ToUtf8(file), reason);
            return nullptr;
        };

        const auto bytes = AssetFiles::Read(file);
        if (!bytes)
            return fail("the file can't be read");

        AssetFiles::ByteReader reader(*bytes);
        MotionFileHeader header;
        const MotionFileHeader expected;
        if (!reader.Read(&header, 1) || std::memcmp(header.Magic, expected.Magic, sizeof(header.Magic)) != 0)
            return fail("it is not a motion file");
        if (header.FormatVersion > expected.FormatVersion)
            return fail("it was written by a newer version of the engine");
        if (header.FormatVersion != expected.FormatVersion || header.Checksum != GetChecksum(*bytes))
            return fail("the file is damaged. Import the model again");

        auto motion = std::make_shared<Motion>();
        motion->m_FrameCount = header.FrameCount;
        motion->m_FramesPerSecond = header.FramesPerSecond;
        motion->m_MoveSpeed = header.MoveSpeed;
        std::vector<uint8_t> parts;
        std::vector<char> names;
        const bool complete = reader.Read(parts, header.BoneCount) && reader.Read(names, header.NameBytes) &&
                              reader.Read(motion->m_Constants, header.ConstantCount) && reader.Read(motion->m_Turning, header.TurningCount) &&
                              reader.Read(motion->m_Ranges, header.RangeCount) &&
                              reader.Read(motion->m_Frames, reader.GetRemaining() / sizeof(uint16_t));
        auto name = names.begin();
        for (const uint8_t part : parts)
        {
            const auto end = std::find(name, names.end(), '\0');
            motion->m_Bones.push_back({ std::string(name, end), (part & 1) != 0, (part & 2) != 0, (part & 4) != 0 });
            name = end == names.end() ? end : end + 1;
        }
        if (!complete || reader.GetRemaining() != 0 || name != names.end() || !motion->IsValid())
            return fail("its content does not fit together");
        motion->FindTravel();
        return motion;
    }

}
