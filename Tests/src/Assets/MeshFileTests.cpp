#include "AssetTestFolder.h"
// MeshFileTests: .mesh files bring back exactly what was saved, and damaged ones are refused.
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/MeshFile.h"
#include "Pillar/Utils/Hash.h"

#include <cstring>

using namespace Pillar;
using Bytes = std::vector<uint8_t>;

class MeshFileTests : public AssetTests::AssetFolderTest
{
protected:
    // Two submeshes, two levels and a repeating texture, so that no field has its default value.
    static MeshData MakeMesh()
    {
        const std::vector<MeshVertex> vertices{ { { 1, 2, 3 }, { 0, 0, 1 }, { -1, 0 } }, { { 5, 2, 3 }, { 0, 1, 0 }, { 2, 0 } },
                                                { { 1, 7, 3 }, { 1, 0, 0 }, { 0, 3 } }, { { 5, 7, 4 }, { 0, 0, 1 }, { 1, 1 } } };
        MeshData mesh = MeshData::Pack(vertices, { 0, 1, 2, 2, 1, 3 }, { { 0, 3 }, { 3, 3 } });
        mesh.Levels.push_back({ { { 3, 3 }, { 0, 0 } }, 0.25f });
        return mesh;
    }

    void WriteBytes(const std::string& path, const Bytes& bytes) const { Write(path, std::string(bytes.begin(), bytes.end())); }

    // Makes changed content pass the checksum, which covers everything from byte 16 on.
    static void FixChecksum(Bytes& file)
    {
        const uint64_t checksum = HashBytes(file.data() + 16, file.size() - 16);
        std::memcpy(file.data() + 8, &checksum, sizeof(checksum));
    }

    static void Put(Bytes& file, size_t offset, uint32_t value) { std::memcpy(file.data() + offset, &value, sizeof(value)); }
};

TEST_F(MeshFileTests, SavedMeshComesBackExactly)
{
    const MeshData mesh = MakeMesh();
    ASSERT_TRUE(mesh.IsValid());
    ASSERT_TRUE(SaveMesh(File("Žofie.mesh"), mesh));
    const MeshData loaded = LoadMesh(File("Žofie.mesh"));
    ASSERT_TRUE(loaded.IsValid());

    EXPECT_EQ(loaded.PositionStream, mesh.PositionStream);
    ASSERT_EQ(loaded.AttributeStream.size(), mesh.AttributeStream.size());
    for (size_t i = 0; i < mesh.AttributeStream.size(); ++i)
    {
        EXPECT_EQ(loaded.AttributeStream[i].Normal, mesh.AttributeStream[i].Normal);
        EXPECT_EQ(loaded.AttributeStream[i].TexCoord, mesh.AttributeStream[i].TexCoord);
    }
    EXPECT_EQ(loaded.Indices, mesh.Indices);
    ASSERT_EQ(loaded.Levels.size(), 2u);
    for (size_t level = 0; level < 2; ++level)
    {
        EXPECT_EQ(loaded.Levels[level].Error, mesh.Levels[level].Error);
        ASSERT_EQ(loaded.Levels[level].SubMeshes.size(), 2u);
        for (size_t part = 0; part < 2; ++part)
        {
            EXPECT_EQ(loaded.Levels[level].SubMeshes[part].FirstIndex, mesh.Levels[level].SubMeshes[part].FirstIndex);
            EXPECT_EQ(loaded.Levels[level].SubMeshes[part].IndexCount, mesh.Levels[level].SubMeshes[part].IndexCount);
        }
    }
    EXPECT_EQ(loaded.Center, mesh.Center);
    EXPECT_EQ(loaded.Scale, mesh.Scale);
    EXPECT_EQ(loaded.TexCoordOffset, mesh.TexCoordOffset);
    EXPECT_EQ(loaded.TexCoordScale, mesh.TexCoordScale);
    EXPECT_EQ(loaded.Box.Min, mesh.Box.Min);
    EXPECT_EQ(loaded.Box.Max, mesh.Box.Max);
    EXPECT_EQ(loaded.Sphere.Center, mesh.Sphere.Center);
    EXPECT_EQ(loaded.Sphere.Radius, mesh.Sphere.Radius);
}

TEST_F(MeshFileTests, CutShortOrChangedFilesAreRefused)
{
    const Bytes good = SerializeMesh(MakeMesh());
    std::vector<Bytes> damaged;
    for (size_t size = 0; size < good.size(); size += 13)
        damaged.emplace_back(good.begin(), good.begin() + size);
    damaged.push_back(good);
    damaged.back().push_back(0);
    for (size_t i = 0; i < good.size(); i += i < 16 ? 1 : 11)
    {
        damaged.push_back(good);
        damaged.back()[i] ^= 1;
    }
    for (const Bytes& content : damaged)
    {
        AssetTests::LogCapture log;
        WriteBytes("a.mesh", content);
        EXPECT_FALSE(LoadMesh(File("a.mesh")).IsValid());
        EXPECT_EQ(log.Count("a.mesh"), 1);
        EXPECT_EQ(log.CountProblems(), 1);
    }
}

TEST_F(MeshFileTests, ContentThatDoesNotFitTogetherIsRefused)
{
    // Each of these has a correct checksum. Offsets 16 to 28 hold the numbers of vertices,
    // indices, levels and submeshes.
    const Bytes good = SerializeMesh(MakeMesh());
    std::vector<Bytes> files;
    for (const size_t offset : { 16, 20, 24, 28 })
    {
        for (const uint32_t count : { 0u, 1u, 0x7fffffffu, 0xffffffffu })
        {
            files.push_back(good);
            Put(files.back(), offset, count);
        }
    }
    files.push_back(good);
    Put(files.back(), good.size() - 4, 4); // An index past the last vertex
    files.push_back(good);
    files.back().resize(good.size() + 4);

    for (Bytes& file : files)
    {
        AssetTests::LogCapture log;
        FixChecksum(file);
        WriteBytes("a.mesh", file);
        EXPECT_FALSE(LoadMesh(File("a.mesh")).IsValid());
        EXPECT_EQ(log.Count("does not fit together"), 1);
    }
}

TEST_F(MeshFileTests, EachProblemHasItsOwnMessage)
{
    LoadMesh(File("missing.mesh"));
    EXPECT_EQ(Log.Count("can't be read"), 1);

    Write("picture.mesh", std::string(200, 'x'));
    LoadMesh(File("picture.mesh"));
    EXPECT_EQ(Log.Count("not a mesh file"), 1);

    Bytes newer = SerializeMesh(MakeMesh());
    Put(newer, 4, 2);
    WriteBytes("newer.mesh", newer);
    LoadMesh(File("newer.mesh"));
    EXPECT_EQ(Log.Count("newer version"), 1);

    EXPECT_TRUE(SerializeMesh(MeshData()).empty());
    EXPECT_FALSE(SaveMesh(File("empty.mesh"), MeshData()));
    EXPECT_FALSE(Exists("empty.mesh"));
    EXPECT_FALSE(SaveMesh(File("no such folder/a.mesh"), MakeMesh()));
    EXPECT_EQ(Log.Count("Can't write"), 1);
}
