#include "Pillar/Assets/MeshFile.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Logger.h"
#include "Pillar/Utils/Hash.h"
#include <cstddef>
#include <cstring>

namespace Pillar {

    // Followed by the error of each level, the submeshes of each level, both vertex streams and
    // the indices. Everything is little-endian, as on every platform the engine supports.
    struct MeshFileHeader
    {
        char Magic[4] = { 'P', 'I', 'L', 'M' };
        uint32_t FormatVersion = 1;
        uint64_t Checksum = 0; // Of everything after it
        uint32_t VertexCount = 0;
        uint32_t IndexCount = 0;
        uint32_t LevelCount = 0;
        uint32_t SubMeshCount = 0; // In each level
        glm::vec3 Center{ 0.0f };
        float Scale = 1.0f;
        glm::vec2 TexCoordOffset{ 0.0f };
        glm::vec2 TexCoordScale{ 1.0f };
        BoundingBox Box;
        BoundingSphere Sphere;
    };
    static_assert(sizeof(MeshFileHeader) == 104, "The header is written as is, so it can't have gaps");

    static constexpr size_t ChecksumStart = offsetof(MeshFileHeader, VertexCount);

    static uint64_t GetChecksum(const std::vector<uint8_t>& file)
    {
        return HashBytes(file.data() + ChecksumStart, file.size() - ChecksumStart);
    }

    std::vector<uint8_t> SerializeMesh(const MeshData& mesh)
    {
        if (!mesh.IsValid())
        {
            PIL_CORE_ERROR("Only valid mesh data can be saved");
            return {};
        }

        MeshFileHeader header;
        header.VertexCount = static_cast<uint32_t>(mesh.PositionStream.size());
        header.IndexCount = static_cast<uint32_t>(mesh.Indices.size());
        header.LevelCount = static_cast<uint32_t>(mesh.Levels.size());
        header.SubMeshCount = static_cast<uint32_t>(mesh.Levels[0].SubMeshes.size());
        header.Center = mesh.Center;
        header.Scale = mesh.Scale;
        header.TexCoordOffset = mesh.TexCoordOffset;
        header.TexCoordScale = mesh.TexCoordScale;
        header.Box = mesh.Box;
        header.Sphere = mesh.Sphere;

        std::vector<uint8_t> file;
        AssetFiles::Append(file, &header, 1);
        for (const MeshLevel& level : mesh.Levels)
            AssetFiles::Append(file, &level.Error, 1);
        for (const MeshLevel& level : mesh.Levels)
            AssetFiles::Append(file, level.SubMeshes.data(), level.SubMeshes.size());
        AssetFiles::Append(file, mesh.PositionStream.data(), mesh.PositionStream.size());
        AssetFiles::Append(file, mesh.AttributeStream.data(), mesh.AttributeStream.size());
        AssetFiles::Append(file, mesh.Indices.data(), mesh.Indices.size());

        header.Checksum = GetChecksum(file);
        std::memcpy(file.data(), &header, sizeof(header));
        return file;
    }

    bool SaveMesh(const std::filesystem::path& file, const MeshData& mesh)
    {
        const std::vector<uint8_t> bytes = SerializeMesh(mesh);
        if (bytes.empty())
            return false;
        if (AssetFiles::WriteAtomic(file, bytes.data(), bytes.size()))
            return true;
        PIL_CORE_ERROR("Can't write '{}'", AssetFiles::ToUtf8(file));
        return false;
    }

    MeshData LoadMesh(const std::filesystem::path& file)
    {
        const auto fail = [&file](const char* reason) {
            PIL_CORE_ERROR("Can't load mesh '{}': {}", AssetFiles::ToUtf8(file), reason);
            return MeshData();
        };

        const auto bytes = AssetFiles::Read(file);
        if (!bytes)
            return fail("the file can't be read");

        AssetFiles::ByteReader reader(*bytes);
        MeshFileHeader header;
        const MeshFileHeader expected;
        if (!reader.Read(&header, 1) || std::memcmp(header.Magic, expected.Magic, sizeof(header.Magic)) != 0)
            return fail("it is not a mesh file");
        if (header.FormatVersion > expected.FormatVersion)
            return fail("it was written by a newer version of the engine");
        if (header.FormatVersion != expected.FormatVersion || header.Checksum != GetChecksum(*bytes))
            return fail("the file is damaged. Import the model again");

        MeshData mesh;
        mesh.Center = header.Center;
        mesh.Scale = header.Scale;
        mesh.TexCoordOffset = header.TexCoordOffset;
        mesh.TexCoordScale = header.TexCoordScale;
        mesh.Box = header.Box;
        mesh.Sphere = header.Sphere;

        std::vector<float> errors;
        bool complete = reader.Read(errors, header.LevelCount);
        for (const float error : errors)
        {
            mesh.Levels.push_back({ {}, error });
            complete = complete && reader.Read(mesh.Levels.back().SubMeshes, header.SubMeshCount);
        }
        complete = complete && reader.Read(mesh.PositionStream, header.VertexCount) &&
                   reader.Read(mesh.AttributeStream, header.VertexCount) && reader.Read(mesh.Indices, header.IndexCount);
        if (!complete || reader.GetRemaining() != 0 || !mesh.IsValid())
            return fail("its content does not fit together");
        return mesh;
    }

}
