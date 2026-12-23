#include "AssetTestFolder.h"
// ImportFolderTests: importing a model again keeps names, IDs and settings, and never harms other files.
#include "GltfFile.h"
#include "Pillar/Assets/AssetFiles.h"
#include "Pillar/Assets/ImportFolder.h"
#include "Pillar/Assets/MeshFile.h"

using namespace Pillar;

class ImportFolderTests : public AssetTests::AssetFolderTest
{
protected:
    std::vector<std::string> Warnings; // Of the last import

    struct Part
    {
        std::string Name, Extension, Content;
        TextureImportSettings Texture;
    };

    // One import of a model that consists of these parts.
    std::vector<AssetID> Import(const std::vector<Part>& parts, const std::string& model = "ship.glb")
    {
        ImportFolder folder(Root / "ship", model);
        std::vector<AssetID> ids;
        for (const Part& part : parts)
            ids.push_back(folder.Write(part.Name, part.Extension, { part.Content.begin(), part.Content.end() }, part.Texture));
        Warnings = folder.GetWarnings();
        return ids;
    }

    AssetID ImportOne(const std::string& content, const std::string& model = "ship.glb")
    {
        return Import({ { "Hull", ".mesh", content, {} } }, model)[0];
    }
};

TEST_F(ImportFolderTests, ImportingAgainKeepsIDs)
{
    const AssetID id = ImportOne("one");
    EXPECT_TRUE(id);
    EXPECT_EQ(Read("ship/Hull.mesh"), "one");
    EXPECT_EQ(MetaID("ship/Hull.mesh"), id);
    EXPECT_EQ(LoadAssetMeta(File("ship/Hull.mesh"))->Type, AssetType::Mesh);

    const std::string before = Snapshot();
    EXPECT_EQ(ImportOne("one"), id);
    EXPECT_EQ(Snapshot(), before);

    EXPECT_EQ(ImportOne("two"), id);
    EXPECT_EQ(Read("ship/Hull.mesh"), "two");
    EXPECT_EQ(ImportOne("three"), id);
    EXPECT_EQ(Read("ship/Hull.mesh"), "three");
    EXPECT_TRUE(Warnings.empty());
    EXPECT_EQ(Log.CountProblems(), 0);
}

TEST_F(ImportFolderTests, SettingsAndUnknownFieldsAreKept)
{
    TextureImportSettings settings;
    settings.Usage = TextureUsage::NormalMap;
    settings.Style = TextureStyle::Smooth;
    settings.Compress = true;
    const AssetID id = Import({ { "Bumps", ".png", "one", settings } })[0];
    AssetMeta meta = *LoadAssetMeta(File("ship/Bumps.png"));
    EXPECT_EQ(meta.Texture.Usage, TextureUsage::NormalMap);
    EXPECT_EQ(meta.Texture.Style, TextureStyle::Smooth);
    EXPECT_TRUE(meta.Texture.Compress);

    meta.Texture.Compress = false;
    meta.Json["fromTheFuture"] = 5;
    ASSERT_TRUE(SaveAssetMeta(File("ship/Bumps.png"), meta));
    EXPECT_EQ(Import({ { "Bumps", ".png", "two", settings } })[0], id);
    meta = *LoadAssetMeta(File("ship/Bumps.png"));
    EXPECT_FALSE(meta.Texture.Compress);
    EXPECT_EQ(meta.Json["fromTheFuture"], 5);
    EXPECT_EQ(Read("ship/Bumps.png"), "two");
}

TEST_F(ImportFolderTests, RenamedAndDeletedFilesKeepTheirID)
{
    const AssetID id = ImportOne("one");
    ASSERT_TRUE(Registry.Open(Root));
    ASSERT_TRUE(Registry.Move("ship/Hull.mesh", "ship/Body.mesh"));
    EXPECT_EQ(ImportOne("two"), id);
    EXPECT_EQ(Read("ship/Body.mesh"), "two");
    EXPECT_FALSE(Exists("ship/Hull.mesh"));

    // Its .meta file is still there.
    std::filesystem::remove(File("ship/Body.mesh"));
    EXPECT_EQ(ImportOne("two"), id);
    EXPECT_EQ(Read("ship/Body.mesh"), "two");
}

TEST_F(ImportFolderTests, OtherFilesAreLeftAlone)
{
    Write("ship/Hull.mesh", "by hand");
    Add("ship/Hull 2.mesh", 7, "with an ID");
    Write("ship/hull 3.mesh.meta", "{}"); // Of a file that is gone for now
    const std::string before = Snapshot();
    const AssetID id = ImportOne("one");
    EXPECT_EQ(Read("ship/Hull 4.mesh"), "one");
    EXPECT_EQ(ImportOne("two"), id);
    EXPECT_EQ(Read("ship/Hull 4.mesh"), "two");

    const AssetID other = ImportOne("other", "boat.glb");
    EXPECT_NE(other, id);
    EXPECT_EQ(Read("ship/Hull 5.mesh"), "other");
    EXPECT_EQ(Read("ship/Hull 4.mesh"), "two");

    for (const char* file : { "ship/Hull 4.mesh", "ship/Hull 4.mesh.meta", "ship/Hull 5.mesh", "ship/Hull 5.mesh.meta" })
        std::filesystem::remove(File(file));
    EXPECT_EQ(Snapshot(), before);
}

TEST_F(ImportFolderTests, OtherLineEndingsAreNoChange)
{
    const auto import = [this](const std::string& content) {
        return Import({ { "Paint", ".material.json", content, {} }, { "Hull", ".mesh", content, {} } });
    };
    const auto ids = import("{\n}\n");
    Write("ship/Paint.material.json", "{\r\n}\r\n");
    EXPECT_EQ(import("{\n}\n"), ids);
    EXPECT_TRUE(Warnings.empty());
    EXPECT_EQ(import("{\n\n}\n"), ids);
    EXPECT_TRUE(Warnings.empty());
    EXPECT_EQ(Read("ship/Paint.material.json"), "{\n\n}\n");

    // In a file that isn't text, every byte counts.
    Write("ship/Hull.mesh", "{\r\n\r\n}\r\n");
    EXPECT_EQ(import("{\n\n}\n"), ids);
    EXPECT_EQ(Warnings.size(), 1u);
}

TEST_F(ImportFolderTests, FilesChangedByHandAreKept)
{
    const AssetID id = ImportOne("one");
    Write("ship/Hull.mesh", "better");
    for (const char* content : { "one", "two" })
    {
        EXPECT_EQ(ImportOne(content), id);
        EXPECT_EQ(Read("ship/Hull.mesh"), "better");
        ASSERT_EQ(Warnings.size(), 1u);
        EXPECT_NE(Warnings[0].find("'Hull.mesh' was changed"), std::string::npos);
    }

    // The same change made in the model too ends the difference.
    EXPECT_EQ(ImportOne("better"), id);
    EXPECT_EQ(ImportOne("three"), id);
    EXPECT_EQ(Read("ship/Hull.mesh"), "three");
    EXPECT_TRUE(Warnings.empty());

    // As the warning says
    Write("ship/Hull.mesh", "worse");
    std::filesystem::remove(File("ship/Hull.mesh"));
    EXPECT_EQ(ImportOne("three"), id);
    EXPECT_EQ(Read("ship/Hull.mesh"), "three");
}

TEST_F(ImportFolderTests, CopiesAreNotTakenForTheOriginal)
{
    const AssetID id = ImportOne("one");
    std::filesystem::copy(File("ship/Hull.mesh"), File("ship/Hull - Copy.mesh"));
    std::filesystem::copy(File("ship/Hull.mesh.meta"), File("ship/Hull - Copy.mesh.meta"));
    EXPECT_EQ(ImportOne("two"), id);
    EXPECT_EQ(Read("ship/Hull.mesh"), "two");
    EXPECT_EQ(Read("ship/Hull - Copy.mesh"), "one");

    // Once it has its own ID, not even by its shorter name.
    ASSERT_TRUE(Registry.Open(Root));
    ASSERT_EQ(Registry.AssignMissingIDs(), 1u);
    ASSERT_TRUE(Registry.Move("ship/Hull - Copy.mesh", "ship/A.mesh"));
    EXPECT_EQ(ImportOne("three"), id);
    EXPECT_EQ(Read("ship/Hull.mesh"), "three");
    EXPECT_EQ(Read("ship/A.mesh"), "one");
}

TEST_F(ImportFolderTests, PartsWithTheSameNameStayApart)
{
    TextureImportSettings color, data;
    data.Usage = TextureUsage::Data;
    const std::vector<Part> parts{ { "Cube", ".mesh", "a", {} }, { "cube", ".mesh", "b", {} }, { "Cube", ".mesh", "c", {} },
                                   { "Wood", ".png", "d", color }, { "Wood", ".png", "d", data } };
    const auto ids = Import(parts);
    for (size_t i = 0; i < ids.size(); ++i)
        EXPECT_EQ(std::count(ids.begin(), ids.end(), ids[i]), 1);
    EXPECT_EQ(Read("ship/Cube.mesh"), "a");
    EXPECT_EQ(Read("ship/cube 2.mesh"), "b");
    EXPECT_EQ(Read("ship/Cube 3.mesh"), "c");
    EXPECT_EQ(LoadAssetMeta(File("ship/Wood.png"))->Texture.Usage, TextureUsage::Color);
    EXPECT_EQ(LoadAssetMeta(File("ship/Wood 2.png"))->Texture.Usage, TextureUsage::Data);

    EXPECT_EQ(Import(parts), ids);
    const auto swapped = Import({ parts[4], parts[3] });
    EXPECT_EQ(swapped, (std::vector<AssetID>{ ids[4], ids[3] }));
}

TEST_F(ImportFolderTests, NamesAreMadeSafe)
{
    const std::string longName = std::string(99, 'x') + "\xC3\xA9" + std::string(300, 'y'); // An accented e at the limit
    const std::pair<std::string, std::string> names[] = {
        { "a<b>c:d\"e/f\\g|h?i*j\nk", "a_b_c_d_e_f_g_h_i_j_k" }, { "../../up", ".._.._up" }, { "  ends. . ", "ends" },
        { "con", "_con" }, { "COM1.old", "_COM1.old" }, { "nul .x", "_nul .x" }, { "Console", "Console" }, { "", "_" }, { "...", "_" },
        { "\xC5\xBDofie \xF0\x9F\x9A\x80", "\xC5\xBDofie \xF0\x9F\x9A\x80" }, { "bad\xFF", "bad\xEF\xBF\xBD" }, { longName, std::string(99, 'x') } };
    std::vector<Part> parts;
    for (const auto& name : names)
        parts.push_back({ name.first, ".mesh", "content of " + std::to_string(parts.size()), {} });
    const auto ids = Import(parts);
    ASSERT_TRUE(Registry.Open(Root));
    size_t number = 0;
    for (const auto& [name, file] : names)
    {
        EXPECT_EQ(Registry.GetPath(ids[number]), "ship/" + file + (number == 8 ? " 2" : "") + ".mesh") << name;
        ++number;
    }
    EXPECT_EQ(std::distance(std::filesystem::recursive_directory_iterator(Base), {}), std::ptrdiff_t(2 + 2 * std::size(names)));
    EXPECT_EQ(Import(parts), ids);
}

TEST_F(ImportFolderTests, FailedWritesAreReported)
{
    const AssetID id = ImportOne("one");
    SetReadOnly("ship/Hull.mesh", true);
    EXPECT_FALSE(ImportOne("two"));
    EXPECT_EQ(Log.Count("Can't write"), 1);
    SetReadOnly("ship/Hull.mesh", false);
    EXPECT_EQ(ImportOne("two"), id);
    EXPECT_EQ(Read("ship/Hull.mesh"), "two");
}

TEST_F(ImportFolderTests, WritesMeshesAndImagesOfAModel)
{
    using AssetTests::GltfFile;
    const std::string png = AssetTests::MakePng(1, 1, { 1, 2, 3, 255 });
    GltfFile file;
    file.Add("images", { { "name", "paint" }, { "bufferView", file.AddView(png.data(), png.size()) } });
    file.Add("textures", { { "source", 0 } });
    file.Add("materials", { { "pbrMetallicRoughness", { { "baseColorTexture", { { "index", 0 } } } } } });
    file.AddMesh({ file.MakeSquare() }, "Sail");
    file.AddMesh({ file.MakeSquare() }, "Flag");
    Write("source.glb", file.ToGlb());

    std::string error;
    const auto model = ImportModel(File("source.glb"), error);
    ASSERT_TRUE(model) << error;
    ImportFolder folder(Root / "ship", model->FileName);
    const ImportedAssets assets = WriteMeshesAndImages(*model, folder);
    ASSERT_TRUE(Registry.Open(Root));
    ASSERT_EQ(assets.Meshes.size(), 2u);
    ASSERT_EQ(assets.Images.size(), 1u);
    EXPECT_EQ(Registry.GetPath(assets.Meshes[0]), "ship/Sail.mesh");
    EXPECT_EQ(Registry.GetPath(assets.Meshes[1]), "ship/Flag.mesh");
    EXPECT_EQ(Registry.GetPath(assets.Images[0]), "ship/paint.png");
    EXPECT_EQ(Read("ship/paint.png"), png);
    const MeshData mesh = LoadMesh(File("ship/Sail.mesh"));
    EXPECT_TRUE(mesh.IsValid());
    EXPECT_EQ(mesh.Indices, model->Meshes[0].Data.Indices);
}

TEST_F(ImportFolderTests, TheRecordDoesNotChangeTheCookedFile)
{
    ImportOne("one");
    const AssetMeta meta = *LoadAssetMeta(File("ship/Hull.mesh"));
    AssetMeta plain;
    plain.ID = meta.ID;
    plain.Type = meta.Type;
    EXPECT_TRUE(meta.Json.contains("importedFrom"));
    EXPECT_EQ(GetImportSettingsText(meta), GetImportSettingsText(plain));
}
