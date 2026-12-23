// How scenes, prefabs and animations refer to assets: by ID, with the path beside it.

#include "AssetTestFolder.h"

#include "Pillar/ECS/Components/Audio/AudioSourceComponent.h"
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneSerializer.h"
#include "Pillar/Utils/AnimationLoader.h"

#include <nlohmann/json.hpp>

using namespace Pillar;

namespace {

    const char* const OldAnimation = "{\r\n  \"frames\": [\r\n    {\r\n      \"duration\": 0.5,\r\n"
                                     "      \"texturePath\": \"textures/hero.png\"\r\n    },\r\n"
                                     "    { \"texturePath\": \"nowhere.png\" }\r\n  ],\r\n  \"name\": \"walk\"\r\n}";

    class AssetReferenceTests : public AssetTests::AssetFolderTest
    {
    protected:
        std::string SaveScene(AssetID texture, AssetID audio)
        {
            Scene scene;
            Entity entity = scene.CreateEntity("Hero");
            entity.AddComponent<SpriteComponent>().TextureID = texture;
            entity.AddComponent<AudioSourceComponent>(audio);
            return SceneSerializer(&scene).SerializeToString();
        }

        // The assets of the only entity that has both components.
        std::pair<AssetID, AssetID> LoadScene(const std::string& text)
        {
            Scene scene;
            EXPECT_TRUE(SceneSerializer(&scene).DeserializeFromString(text));
            const auto view = scene.GetRegistry().view<SpriteComponent, AudioSourceComponent>();
            const auto entity = view.front();
            EXPECT_TRUE(entity != entt::null);
            if (entity == entt::null)
                return {};
            return { view.get<SpriteComponent>(entity).TextureID, view.get<AudioSourceComponent>(entity).AudioID };
        }
    };

}

TEST_F(AssetReferenceTests, SceneSurvivesARename)
{
    const AssetID image = Add("textures/hero.png", 1), sound = Add("audio/hit.wav", 2);
    ASSERT_TRUE(Registry.Open(Root));
    const std::string saved = SaveScene(image, sound);
    EXPECT_NE(saved.find("\"" + image.ToString() + "\""), std::string::npos);
    EXPECT_NE(saved.find("\"textures/hero.png\""), std::string::npos);

    ASSERT_TRUE(Registry.Move("textures/hero.png", "textures/knight.png"));
    ASSERT_TRUE(Registry.Move("audio", "sounds"));
    ASSERT_TRUE(Registry.Open(Root)); // As after a restart
    EXPECT_EQ(LoadScene(saved), std::pair(image, sound));
    EXPECT_EQ(Registry.GetPath(image), "textures/knight.png");
    EXPECT_EQ(Registry.GetPath(sound), "sounds/hit.wav");
    // Saving again writes the new path.
    EXPECT_NE(SaveScene(image, sound).find("textures/knight.png"), std::string::npos);
    EXPECT_EQ(Log.CountProblems(), 0) << Log.GetText();
}

TEST_F(AssetReferenceTests, SceneSavedBeforeIDsFindsItsFilesByPath)
{
    const AssetID image = Add("textures/hero.png", 1), sound = Add("audio/sfx/hit.wav", 2);
    ASSERT_TRUE(Registry.Open(Root));
    auto old = nlohmann::json::parse(SaveScene(AssetID(), AssetID()));
    for (auto& entity : old["entities"])
    {
        auto& components = entity.contains("components") ? entity["components"] : entity;
        for (auto& [name, component] : components.items())
        {
            if (!component.is_object())
                continue;
            if (component.erase("texture"))
                component["texturePath"] = "hero.png";
            if (component.erase("audio"))
                component["audioFile"] = "hit.wav";
        }
    }
    EXPECT_EQ(LoadScene(old.dump()), std::pair(image, sound));
}

TEST_F(AssetReferenceTests, PrefabSurvivesARename)
{
    const AssetID image = Add("hero.png", 1);
    ASSERT_TRUE(Registry.Open(Root));
    Scene scene;
    Entity entity = scene.CreateEntity("Hero");
    entity.AddComponent<SpriteComponent>().TextureID = image;
    const std::string file = File("hero.prefab.json").u8string();
    ASSERT_TRUE(PrefabSerializer(&scene).SerializeToFile(entity, file));

    ASSERT_TRUE(Registry.Move("hero.png", "knight.png"));
    Scene other;
    Entity loaded = PrefabSerializer(&other).DeserializeFromFile(file);
    ASSERT_TRUE(loaded);
    EXPECT_EQ(loaded.GetComponent<SpriteComponent>().TextureID, image);
}

TEST_F(AssetReferenceTests, AnimationSurvivesARename)
{
    const AssetID image = Add("textures/hero.png", 1);
    Write("walk.anim.json", OldAnimation);
    ASSERT_TRUE(Registry.Open(Root));
    const std::string file = File("walk.anim.json").u8string();
    AnimationClip clip = AnimationLoader::LoadFromJSON(file);
    ASSERT_EQ(clip.Frames.size(), 2u);
    EXPECT_EQ(clip.Frames[0].TextureID, image);
    ASSERT_TRUE(AnimationLoader::SaveToJSON(clip, file));

    ASSERT_TRUE(Registry.Move("textures/hero.png", "textures/knight.png"));
    clip = AnimationLoader::LoadFromJSON(file);
    EXPECT_EQ(clip.Frames[0].TextureID, image);
    // A file that was never found is kept as it was written.
    EXPECT_EQ(Registry.GetPath(clip.Frames[1].TextureID), "nowhere.png");
}

TEST_F(AssetReferenceTests, LostMetaFileFallsBackToThePath)
{
    const AssetID image = Add("hero.png", 1), replacement(2);
    ASSERT_TRUE(Registry.Open(Root));
    const std::string saved = SaveScene(image, AssetID());
    std::filesystem::remove(File("hero.png.meta"));
    Add("hero.png", replacement.GetValue());
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(LoadScene(saved).first, replacement);
    EXPECT_EQ(Log.Count("warning No asset has the ID"), 1) << Log.GetText();
}

TEST_F(AssetReferenceTests, MissingFileIsNotForgotten)
{
    const AssetID image = Add("hero.png", 1);
    ASSERT_TRUE(Registry.Open(Root));
    const std::string saved = SaveScene(image, AssetID());

    std::filesystem::remove(File("hero.png"));
    std::filesystem::remove(File("hero.png.meta"));
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(LoadScene(saved).first, image);
    EXPECT_EQ(Registry.GetPath(image), "hero.png");
    const std::string again = SaveScene(image, AssetID());
    EXPECT_NE(again.find("\"" + image.ToString() + "\""), std::string::npos);
    EXPECT_NE(again.find("\"hero.png\""), std::string::npos);

    // It works again when the file returns, with or without its .meta file.
    Write("hero.png", "content");
    ASSERT_TRUE(Registry.Scan());
    EXPECT_EQ(Registry.AssignMissingIDs(), 1);
    EXPECT_EQ(LoadScene(saved).first, Registry.FindByPath("hero.png"));
}

TEST_F(AssetReferenceTests, SamePathGivesTheSameID)
{
    // With no folder open, as in a tool or a test
    const AssetID first = Registry.Resolve("hero.png");
    ASSERT_TRUE(first);
    EXPECT_EQ(Registry.Resolve("hero.png"), first);
    EXPECT_NE(Registry.Resolve("other.png"), first);
    EXPECT_EQ(Registry.GetPath(first), "hero.png");
    EXPECT_EQ(Registry.GetType(first), AssetType::Unknown);
    EXPECT_FALSE(Registry.Resolve(""));

    // Opening the folder afterwards gives the real asset.
    const AssetID image = Add("hero.png", 1);
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Registry.Resolve("hero.png"), image);
    EXPECT_EQ(Registry.GetPath(first), "hero.png");
}

TEST_F(AssetReferenceTests, ListHoldsUsableAssetsOfOneKind)
{
    const AssetID b = Add("b.png", 1), a = Add("a.png", 2);
    const AssetID gone = Add("gone.png", 3);
    Add("sound.wav", 4);
    Write("new.png", "no ID yet");
    std::filesystem::remove(File("gone.png"));
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Registry.List(AssetType::Texture), (std::vector<AssetID>{ a, b }));
    EXPECT_EQ(Registry.GetPath(gone), "gone.png");
}

TEST_F(AssetReferenceTests, IDsAreAddedToOldFilesOnce)
{
    const AssetID image = Add("textures/hero.png", 1);
    Write("walk.anim.json", OldAnimation);
    ASSERT_TRUE(Registry.Open(Root));

    EXPECT_EQ(Registry.AddIDsToFile(File("walk.anim.json")), 1);
    std::string expected = OldAnimation;
    const std::string path = "\r\n      \"texturePath\"";
    expected.insert(expected.find(path), "\r\n      \"texture\": \"" + image.ToString() + "\",");
    EXPECT_EQ(Read("walk.anim.json"), expected); // Everything else keeps its place

    EXPECT_EQ(Registry.AddIDsToFile(File("walk.anim.json")), 0);
    EXPECT_EQ(Read("walk.anim.json"), expected);
    EXPECT_EQ(Registry.AddIDsToFile(File("missing.json")), 0);
    EXPECT_EQ(Log.CountProblems(), 0) << Log.GetText();
}

TEST_F(AssetReferenceTests, OnlyFilesInsideTheFolderCanBeDeleted)
{
    Add("a.png", 1);
    ASSERT_TRUE(Registry.Open(Root));
    const std::string before = Snapshot();
    for (const auto& path : { std::filesystem::path("a.png.meta"), std::filesystem::path(), Root, Base })
        EXPECT_FALSE(Registry.Recycle(path)) << path;
    EXPECT_EQ(Snapshot(), before);
}
