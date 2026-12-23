#include "AssetTestFolder.h"
// AssetMetaTests: what .meta files hold, and that loading or saving one never loses anything.

#include <windows.h>

using namespace Pillar;
using AssetMetaTests = AssetTests::AssetFolderTest;

TEST_F(AssetMetaTests, NewTextureIsUncompressedPixelArtColour)
{
    Add("hero.png", 0x1234);
    EXPECT_EQ(Read("hero.png.meta"),
              "{\n"
              "  \"formatVersion\": 1,\n"
              "  \"id\": \"0000000000001234\",\n"
              "  \"type\": \"texture\",\n"
              "  \"texture\": {\n"
              "    \"usage\": \"color\",\n"
              "    \"filter\": \"pixelArt\",\n"
              "    \"compress\": false\n"
              "  }\n"
              "}\n");
}

TEST_F(AssetMetaTests, OnlyTexturesHaveTextureSettings)
{
    Add("step.wav", 1);
    EXPECT_EQ(Read("step.wav.meta").find("filter"), std::string::npos);
}

TEST_F(AssetMetaTests, SettingsSurviveSavingAndLoading)
{
    AssetMeta meta;
    meta.ID = AssetID(7);
    meta.Type = AssetType::Texture;
    meta.Texture = { TextureUsage::Data, TextureStyle::Smooth, true };
    ASSERT_TRUE(SaveAssetMeta(File("a.png"), meta));

    const auto loaded = LoadAssetMeta(File("a.png"));
    ASSERT_TRUE(loaded);
    EXPECT_EQ(loaded->ID, AssetID(7));
    EXPECT_EQ(loaded->Type, AssetType::Texture);
    EXPECT_EQ(loaded->Texture.Usage, TextureUsage::Data);
    EXPECT_EQ(loaded->Texture.Style, TextureStyle::Smooth);
    EXPECT_TRUE(loaded->Texture.Compress);
}

TEST_F(AssetMetaTests, MissingSettingsUseTheDefaults)
{
    Write("a.png.meta", R"({ "id": "00000000000000aa" })");
    const auto meta = LoadAssetMeta(File("a.png"));
    ASSERT_TRUE(meta);
    EXPECT_EQ(meta->Type, AssetType::Texture);
    EXPECT_EQ(meta->Texture.Style, TextureStyle::PixelArt);
    EXPECT_FALSE(meta->Texture.Compress);
}

TEST_F(AssetMetaTests, FieldsFromANewerVersionAreKept)
{
    Write("a.png.meta", R"({
        "formatVersion": 9,
        "id": "00000000000000aa",
        "type": "texture",
        "author": { "name": "Žofie", "tags": [1, 2] },
        "texture": { "usage": "normalMap", "filter": "smooth", "compress": "bc7", "mips": 4 }
    })");
    auto meta = LoadAssetMeta(File("a.png"));
    ASSERT_TRUE(meta);
    EXPECT_EQ(meta->Texture.Usage, TextureUsage::Color); // Unknown here, so read as the default

    meta->Texture.Style = TextureStyle::PixelArt;
    ASSERT_TRUE(SaveAssetMeta(File("a.png"), *meta));

    const auto json = nlohmann::ordered_json::parse(Read("a.png.meta"));
    EXPECT_EQ(json["formatVersion"], 9);
    EXPECT_EQ(json["author"]["name"], "Žofie");
    EXPECT_EQ(json["author"]["tags"].dump(), "[1,2]");
    EXPECT_EQ(json["texture"]["mips"], 4);
    EXPECT_EQ(json["texture"]["filter"], "pixelArt");  // Changed
    EXPECT_EQ(json["texture"]["usage"], "normalMap");  // Not changed, so not replaced by a default
    EXPECT_EQ(json["texture"]["compress"], "bc7");

    meta->Texture.Usage = TextureUsage::Data;
    ASSERT_TRUE(SaveAssetMeta(File("a.png"), *meta));
    EXPECT_EQ(nlohmann::ordered_json::parse(Read("a.png.meta"))["texture"]["usage"], "data");
}

TEST_F(AssetMetaTests, UnknownTypeIsKept)
{
    Write("ship.gltf.meta", R"({ "id": "00000000000000aa", "type": "model", "model": { "scale": 2 } })");
    const auto meta = LoadAssetMeta(File("ship.gltf"));
    ASSERT_TRUE(meta);
    EXPECT_EQ(meta->Type, AssetType::Unknown);
    ASSERT_TRUE(SaveAssetMeta(File("ship.gltf"), *meta));
    const auto json = nlohmann::ordered_json::parse(Read("ship.gltf.meta"));
    EXPECT_EQ(json["type"], "model");
    EXPECT_EQ(json["model"]["scale"], 2);
}

TEST_F(AssetMetaTests, DamagedFilesAreRefusedAndLogged)
{
    const char* damaged[] = {
        "", "{", "null", "[1, 2]", "not json", R"({ "type": "texture" })",
        R"({ "id": 12345 })", R"({ "id": "12345" })", R"({ "id": "0000000000000000" })",
        "<<<<<<< HEAD\n{ \"id\": \"00000000000000aa\" }\n=======\n",
    };
    for (const char* text : damaged)
    {
        AssetTests::LogCapture log;
        Write("a.png.meta", text);
        EXPECT_FALSE(LoadAssetMeta(File("a.png"))) << text;
        EXPECT_EQ(log.Count("a.png.meta"), 1) << text;
        EXPECT_EQ(Read("a.png.meta"), text);
    }
}

TEST_F(AssetMetaTests, WrongSettingTypesUseTheDefaults)
{
    Write("a.png.meta", R"({ "id": "00000000000000aa", "formatVersion": "x", "type": 3, "texture": [1] })");
    const auto meta = LoadAssetMeta(File("a.png"));
    ASSERT_TRUE(meta);
    EXPECT_EQ(meta->Texture.Usage, TextureUsage::Color);
    ASSERT_TRUE(SaveAssetMeta(File("a.png"), *meta));
    EXPECT_TRUE(LoadAssetMeta(File("a.png")));
}

TEST_F(AssetMetaTests, FailedSaveLeavesTheOldFile)
{
    Add("a.png", 1);
    const std::string before = Snapshot();
    AssetMeta meta;
    meta.ID = AssetID(2);

    SetReadOnly("a.png.meta", true);
    EXPECT_FALSE(SaveAssetMeta(File("a.png"), meta));
    EXPECT_EQ(Snapshot(), before);
    SetReadOnly("a.png.meta", false);

    // Open in another program that allows reading only
    const HANDLE lock = CreateFileW(File("a.png.meta").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    ASSERT_NE(lock, INVALID_HANDLE_VALUE);
    EXPECT_FALSE(SaveAssetMeta(File("a.png"), meta));
    EXPECT_EQ(Snapshot(), before);
    CloseHandle(lock);

    EXPECT_FALSE(SaveAssetMeta(File("no such folder/a.png"), meta));
    EXPECT_TRUE(SaveAssetMeta(File("a.png"), meta));
    EXPECT_EQ(MetaID("a.png"), AssetID(2));
}

TEST_F(AssetMetaTests, InterruptedSaveIsReplacedByTheNextOne)
{
    Add("a.png", 1);
    Write("a.png.meta.tmp", "{ \"id\": \"00000");
    EXPECT_EQ(MetaID("a.png"), AssetID(1));
    Add("a.png", 2);
    EXPECT_EQ(MetaID("a.png"), AssetID(2));
    EXPECT_FALSE(Exists("a.png.meta.tmp"));
}

TEST_F(AssetMetaTests, TypeComesFromTheName)
{
    EXPECT_EQ(GetAssetTypeFromName("a/Hero.PNG"), AssetType::Texture);
    EXPECT_EQ(GetAssetTypeFromName("hero.jpeg"), AssetType::Texture);
    EXPECT_EQ(GetAssetTypeFromName("step.wav"), AssetType::Audio);
    EXPECT_EQ(GetAssetTypeFromName("walk.anim.json"), AssetType::Animation);
    for (const char* name : { "level.scene.json", "sheet.spritesheet.json", "hero.png.meta", ".png", "png", "" })
        EXPECT_EQ(GetAssetTypeFromName(name), AssetType::Unknown) << name;
}
