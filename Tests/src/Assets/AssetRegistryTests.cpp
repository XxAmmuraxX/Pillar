#include "AssetTestFolder.h"
// AssetRegistryTests: finding assets by ID and by path, giving out IDs, and moving files.
#include "Pillar/Utils/AssetManager.h"

#include <windows.h>

using namespace Pillar;

class AssetRegistryTests : public AssetTests::AssetFolderTest
{
protected:
    // Keeps a file open the way a program that shares nothing would.
    struct Lock
    {
        HANDLE File;
        explicit Lock(const std::filesystem::path& path)
            : File(CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr))
        {
            EXPECT_NE(File, INVALID_HANDLE_VALUE);
        }
        ~Lock() { CloseHandle(File); }
    };

    // The registry in memory and a fresh look at the folder must agree.
    void ExpectScanAgrees(std::initializer_list<AssetID> ids)
    {
        std::vector<std::string> before;
        for (const AssetID id : ids)
            before.push_back(Registry.GetPath(id));
        ASSERT_TRUE(Registry.Open(Root));
        size_t i = 0;
        for (const AssetID id : ids)
            EXPECT_EQ(Registry.GetPath(id), before[i++]);
    }
};

TEST_F(AssetRegistryTests, OpenMapsIDsAndPaths)
{
    const AssetID hero = Add("textures/enemies/Hero.png", 1);
    const AssetID step = Add("audio/step.wav", 2);
    const AssetID walk = Add("animations/walk.anim.json", 3);
    ASSERT_TRUE(Registry.Open(Root));

    EXPECT_EQ(Registry.GetPath(hero), "textures/enemies/Hero.png");
    EXPECT_EQ(Registry.GetType(hero), AssetType::Texture);
    EXPECT_EQ(Registry.GetType(step), AssetType::Audio);
    EXPECT_EQ(Registry.GetType(walk), AssetType::Animation);
    EXPECT_EQ(Registry.FindByPath("textures/enemies/Hero.png"), hero);

    EXPECT_EQ(Registry.GetPath(AssetID(99)), "");
    EXPECT_EQ(Registry.GetType(AssetID(99)), AssetType::Unknown);
    EXPECT_FALSE(Registry.FindByPath("textures/none.png"));
    EXPECT_FALSE(Registry.FindByPath(""));
    EXPECT_FALSE(Registry.FindByPath("textures"));
    EXPECT_EQ(Log.CountProblems(), 0) << Log.GetText();
}

TEST_F(AssetRegistryTests, OpenNeedsAFolder)
{
    EXPECT_FALSE(Registry.Open(Base / "nothing here"));
    Write("file.txt", "");
    EXPECT_FALSE(Registry.Open(File("file.txt")));
    EXPECT_TRUE(Registry.GetRoot().empty());
    EXPECT_FALSE(Registry.FindByPath("file.txt"));
    EXPECT_FALSE(Registry.Move("a", "b"));
}

TEST_F(AssetRegistryTests, PathsIgnoreCaseAndSlashDirection)
{
    const AssetID hero = Add("Textures/Hero.png", 1);
    const AssetID street = Add(u8"Textures/Žluťoučký Straße 猫.png", 2);
    ASSERT_TRUE(Registry.Open(Root));

    for (const char* path : { "textures/hero.PNG", "TEXTURES\\HERO.PNG", "./textures//hero.png", "textures/../Textures/hero.png",
                              "textures/hero.png." /* Windows drops a dot at the end */ })
        EXPECT_EQ(Registry.FindByPath(path), hero) << path;
    EXPECT_EQ(Registry.GetPath(hero), "Textures/Hero.png");

    EXPECT_EQ(Registry.FindByPath(std::filesystem::u8path(u8"textures/žLUŤOUČKÝ straße 猫.png")), street);
    EXPECT_EQ(Registry.GetPath(street), u8"Textures/Žluťoučký Straße 猫.png");

    // Absolute, with the whole path in another case
    std::string upper = File("textures/hero.png").string();
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return char(std::toupper(c)); });
    EXPECT_EQ(Registry.FindByPath(upper), hero);
    EXPECT_FALSE(Registry.FindByPath(Base / "Textures/Hero.png"));
    EXPECT_FALSE(Registry.FindByPath("../Textures/Hero.png"));
}

TEST_F(AssetRegistryTests, NameThatIsNotUnicodeIsSkipped)
{
    std::ofstream(Root / L"half a pair \xD800.png") << "x";
    const AssetID good = Add("good.png", 1);
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Registry.AssignMissingIDs(), 0u);
    EXPECT_EQ(Registry.GetPath(good), "good.png");
    EXPECT_EQ(Log.Count("is not valid Unicode"), 1);
}

TEST_F(AssetRegistryTests, RootMayBeWrittenInOtherWays)
{
    const AssetID hero = Add("hero.png", 1);
    for (const auto& root : { Root / "", Base / "other" / ".." / "assets", Base / "ASSETS" })
    {
        ASSERT_TRUE(Registry.Open(root)) << root;
        EXPECT_EQ(Registry.GetPath(hero), "hero.png") << root;
        EXPECT_EQ(Registry.FindByPath(File("hero.png")), hero) << root;
        EXPECT_EQ(Registry.GetCookedFolder(), Registry.GetRoot().parent_path() / ".pillar-cache");
    }
}

TEST_F(AssetRegistryTests, OpenAndScanWriteNothing)
{
    Write("a.png", "a");
    Add("b.png", 1);
    std::filesystem::copy_file(File("b.png"), File("b copy.png"));
    std::filesystem::copy_file(File("b.png.meta"), File("b copy.png.meta"));
    Write("c.png.meta", "damaged");
    const std::string before = Snapshot();
    ASSERT_TRUE(Registry.Open(Root));
    ASSERT_TRUE(Registry.Scan());
    EXPECT_EQ(Snapshot(), before);
}

TEST_F(AssetRegistryTests, AssignMissingIDsMakesMetaFilesForAssetsOnly)
{
    Write("a.png", "a");
    Write("sub/b.wav", "b");
    Write("c.anim.json", "c");
    Write("level.scene.json", "d");
    Write("readme.txt", "e");
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_FALSE(Registry.FindByPath("a.png"));

    EXPECT_EQ(Registry.AssignMissingIDs(), 3u);
    EXPECT_FALSE(Exists("level.scene.json.meta"));
    EXPECT_FALSE(Exists("readme.txt.meta"));
    const AssetID a = Registry.FindByPath("a.png"), b = Registry.FindByPath("sub/b.wav"), c = Registry.FindByPath("c.anim.json");
    EXPECT_TRUE(a && b && c);
    EXPECT_EQ(MetaID("a.png"), a);
    EXPECT_EQ(MetaID("sub/b.wav"), b);

    EXPECT_EQ(Registry.AssignMissingIDs(), 0u);
    ExpectScanAgrees({ a, b, c });
    EXPECT_EQ(Registry.AssignMissingIDs(), 0u);
}

TEST_F(AssetRegistryTests, FileDeletedSinceTheScanGetsNoMeta)
{
    Write("a.png", "a");
    ASSERT_TRUE(Registry.Open(Root));
    std::filesystem::remove(File("a.png"));
    EXPECT_EQ(Registry.AssignMissingIDs(), 0u);
    EXPECT_FALSE(Exists("a.png.meta"));
}

TEST_F(AssetRegistryTests, FileOfUnknownKindWithAMetaIsAnAsset)
{
    Write("ship.gltf", "");
    Write("ship.gltf.meta", R"({ "id": "00000000000000aa", "type": "model" })");
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Registry.FindByPath("ship.gltf"), AssetID(0xaa));

    std::filesystem::copy(Root / "ship.gltf", Root / "ship copy.gltf");
    std::filesystem::copy(Root / "ship.gltf.meta", Root / "ship copy.gltf.meta");
    ASSERT_TRUE(Registry.Scan());
    EXPECT_EQ(Registry.AssignMissingIDs(), 1u);
    EXPECT_EQ(Registry.FindByPath("ship.gltf"), AssetID(0xaa));
    EXPECT_NE(Registry.FindByPath("ship copy.gltf"), AssetID(0xaa));
    EXPECT_NE(Read("ship copy.gltf.meta").find("\"model\""), std::string::npos);
}

TEST_F(AssetRegistryTests, CopyWithTheSameIDGetsItsOwn)
{
    // Explorer names a copy this way, which sorts before the original.
    Write("hero.png", "");
    AssetMeta meta;
    meta.ID = AssetID(1);
    meta.Type = AssetType::Texture;
    meta.Texture.Style = TextureStyle::Smooth;
    ASSERT_TRUE(SaveAssetMeta(File("hero.png"), meta));
    std::filesystem::copy_file(File("hero.png"), File("hero - Copy.png"));
    std::filesystem::copy_file(File("hero.png.meta"), File("hero - Copy.png.meta"));

    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Registry.GetPath(AssetID(1)), "hero.png");
    EXPECT_FALSE(Registry.FindByPath("hero - Copy.png"));
    EXPECT_EQ(Log.Count("'hero.png' and 'hero - Copy.png' have the same ID 0000000000000001"), 1) << Log.GetText();

    EXPECT_EQ(Registry.AssignMissingIDs(), 1u);
    const AssetID copy = Registry.FindByPath("hero - Copy.png");
    EXPECT_TRUE(copy);
    EXPECT_NE(copy, AssetID(1));
    EXPECT_EQ(MetaID("hero.png"), AssetID(1));
    EXPECT_EQ(MetaID("hero - Copy.png"), copy);
    EXPECT_EQ(LoadAssetMeta(File("hero - Copy.png"))->Texture.Style, TextureStyle::Smooth); // Settings are copied
    ExpectScanAgrees({ AssetID(1), copy });
}

TEST_F(AssetRegistryTests, DuplicateRuleDoesNotDependOnOrder)
{
    for (const char* path : { "z.png", "a.png", "b/a.png", "longer.png" })
        Add(path, 1);
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Registry.GetPath(AssetID(1)), "a.png"); // Shortest, then first by name
    EXPECT_EQ(Log.Count("have the same ID"), 3);
    EXPECT_EQ(Registry.AssignMissingIDs(), 3u);
    ASSERT_TRUE(Registry.Scan());
    EXPECT_EQ(Log.Count("have the same ID"), 3); // Settled, so not reported again
}

TEST_F(AssetRegistryTests, KnownHolderKeepsTheIDWhenACopyAppears)
{
    Add("textures/hero.png", 1);
    ASSERT_TRUE(Registry.Open(Root));
    Add("h.png", 1); // Shorter, but came later
    ASSERT_TRUE(Registry.Scan());
    EXPECT_EQ(Registry.GetPath(AssetID(1)), "textures/hero.png");
}

TEST_F(AssetRegistryTests, DamagedMetaIsReportedAndLeftAlone)
{
    Write("a.png", "a");
    Write("a.png.meta", "{ \"id\": \"0000");
    Add("b.png", 2);
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Log.Count("a.png.meta' is damaged"), 1);
    EXPECT_FALSE(Registry.FindByPath("a.png"));
    EXPECT_TRUE(Registry.FindByPath("b.png"));
    EXPECT_EQ(Registry.AssignMissingIDs(), 0u);
    EXPECT_EQ(Read("a.png.meta"), "{ \"id\": \"0000");

    std::filesystem::remove(File("a.png.meta"));
    EXPECT_EQ(Registry.AssignMissingIDs(), 1u);
}

TEST_F(AssetRegistryTests, OrphanedMetaIsKeptAndWorksAgainWhenTheFileReturns)
{
    const AssetID id = Add("a.png", 1);
    std::filesystem::rename(File("a.png"), Base / "a.png");
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Log.Count("'a.png.meta' has no asset beside it"), 1);
    EXPECT_EQ(Registry.GetPath(id), "a.png"); // Where it should be
    EXPECT_EQ(Registry.AssignMissingIDs(), 0u);
    EXPECT_TRUE(Exists("a.png.meta"));

    std::filesystem::rename(Base / "a.png", File("a.png"));
    ASSERT_TRUE(Registry.Scan());
    EXPECT_EQ(Registry.FindByPath("a.png"), id);
}

TEST_F(AssetRegistryTests, OrphanDoesNotTakeTheIDFromARealFile)
{
    Add("a.png", 1);
    std::filesystem::remove(File("a.png"));
    Add("moved/by hand.png", 1);
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Registry.GetPath(AssetID(1)), "moved/by hand.png");
    EXPECT_EQ(Log.Count("have the same ID"), 0);
    EXPECT_EQ(Registry.AssignMissingIDs(), 0u);
}

TEST_F(AssetRegistryTests, MetaThatCannotBeWrittenIsReported)
{
    Add("a.png", 1);
    Add("b.png", 1);
    SetReadOnly("b.png.meta", true);
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Registry.AssignMissingIDs(), 0u);
    EXPECT_EQ(Log.Count("Can't write"), 1);
    EXPECT_FALSE(Registry.FindByPath("b.png"));
    EXPECT_EQ(MetaID("b.png"), AssetID(1));
}

// ---------------------------------------------------------------------------
// Moving and renaming
// ---------------------------------------------------------------------------

TEST_F(AssetRegistryTests, MoveCarriesTheMetaAlong)
{
    const AssetID id = Add("textures/hero.png", 1);
    std::filesystem::create_directories(File("characters"));
    ASSERT_TRUE(Registry.Open(Root));

    EXPECT_TRUE(Registry.Move("textures/hero.png", "characters/knight.png"));
    EXPECT_FALSE(Exists("textures/hero.png"));
    EXPECT_FALSE(Exists("textures/hero.png.meta"));
    EXPECT_EQ(Read("characters/knight.png"), "content");
    EXPECT_EQ(MetaID("characters/knight.png"), id);
    EXPECT_EQ(Registry.GetPath(id), "characters/knight.png");
    EXPECT_EQ(Registry.FindByPath("characters/knight.png"), id);
    EXPECT_FALSE(Registry.FindByPath("textures/hero.png"));
    ExpectScanAgrees({ id });

    // The editor works with absolute paths
    EXPECT_TRUE(Registry.Move(File("characters/knight.png"), File("textures/back.png")));
    EXPECT_EQ(Registry.GetPath(id), "textures/back.png");
}

TEST_F(AssetRegistryTests, MoveWorksWithoutAMeta)
{
    Write("notes.txt", "n");
    Write("new.png", "p");
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_TRUE(Registry.Move("notes.txt", "todo.txt"));
    EXPECT_TRUE(Exists("todo.txt"));
    EXPECT_TRUE(Registry.Move("new.png", "newer.png"));
    EXPECT_EQ(Registry.AssignMissingIDs(), 1u);
    EXPECT_TRUE(Exists("newer.png.meta"));
}

TEST_F(AssetRegistryTests, RenameThatOnlyChangesCase)
{
    const AssetID hero = Add(u8"textures/žlutá.png", 1);
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_TRUE(Registry.Move(std::filesystem::u8path(u8"textures/žlutá.png"), std::filesystem::u8path(u8"textures/ŽLUTÁ.png")));
    EXPECT_EQ(Registry.GetPath(hero), u8"textures/ŽLUTÁ.png");
    EXPECT_EQ(Snapshot().find(u8"žlutá"), std::string::npos);
    EXPECT_NE(Snapshot().find(u8"ŽLUTÁ.png.meta"), std::string::npos);

    EXPECT_TRUE(Registry.Move("textures", "Textures"));
    EXPECT_EQ(Registry.GetPath(hero), u8"Textures/ŽLUTÁ.png");
    ExpectScanAgrees({ hero });
}

TEST_F(AssetRegistryTests, MoveFolderMovesEverythingInIt)
{
    const AssetID a = Add("enemies/a.png", 1);
    const AssetID b = Add(u8"enemies/deep/猫.png", 2);
    const AssetID other = Add("enemies2/a.png", 3);   // Same start, different folder
    const AssetID beside = Add("enemies.png", 4);
    Write("enemies/notes.txt", "n");
    std::filesystem::create_directories(File("characters"));
    ASSERT_TRUE(Registry.Open(Root));

    EXPECT_TRUE(Registry.Move("enemies", "characters/Monsters"));
    EXPECT_FALSE(Exists("enemies"));
    EXPECT_TRUE(Exists("characters/Monsters/notes.txt"));
    EXPECT_EQ(Registry.GetPath(a), "characters/Monsters/a.png");
    EXPECT_EQ(Registry.GetPath(b), u8"characters/Monsters/deep/猫.png");
    EXPECT_EQ(Registry.FindByPath("characters/monsters/A.png"), a);
    EXPECT_EQ(Registry.GetPath(other), "enemies2/a.png");
    EXPECT_EQ(Registry.GetPath(beside), "enemies.png");
    ExpectScanAgrees({ a, b, other, beside });
}

TEST_F(AssetRegistryTests, RefusedMovesChangeNothing)
{
    const AssetID a = Add("a.png", 1), b = Add("b.png", 2);
    Add("folder/c.png", 3);
    Add("taken/d.png", 4);
    Add("orphan.png", 5);
    std::filesystem::remove(File("orphan.png"));
    ASSERT_TRUE(Registry.Open(Root));
    const std::string before = Snapshot();

    const std::pair<std::filesystem::path, std::filesystem::path> moves[] = {
        { "a.png", "b.png" },                 // The target exists
        { "a.png", "folder" },
        { "folder", "taken" },
        { "a.png", "orphan.png" },            // Would replace the .meta that is waiting for its file
        { "a.png", "no such folder/a.png" },
        { "none.png", "new.png" },            // Nothing to move
        { "orphan.png", "new.png" },
        { "folder", "folder/inside" },
        { "a.png.meta", "x.png.meta" },       // Only ever together with the asset
        { "a.png", "x.meta" },
        { "a.png", Base / "outside.png" },    // Outside the asset folder
        { "a.png", "../outside.png" },
        { Base / "outside.png", "x.png" },
        { "", "x" },
        { "a.png", "" },
        { "a.png", "what?.png" },             // Not allowed in a name
        { "a.png", "stream:name.png" },
    };
    int logged = 0;
    for (const auto& [from, to] : moves)
    {
        EXPECT_FALSE(Registry.Move(from, to)) << from << " to " << to;
        EXPECT_EQ(Snapshot(), before) << from << " to " << to;
        EXPECT_EQ(Log.Count("Can't move"), ++logged);
    }
    EXPECT_EQ(Registry.GetPath(a), "a.png");
    EXPECT_EQ(Registry.GetPath(b), "b.png");
    EXPECT_FALSE(std::filesystem::exists(Base / "outside.png"));
}

TEST_F(AssetRegistryTests, LockedFilesLeaveEverythingInPlace)
{
    const AssetID a = Add("a.png", 1);
    const AssetID c = Add("folder/c.png", 3);
    ASSERT_TRUE(Registry.Open(Root));
    const std::string before = Snapshot();

    for (const char* locked : { "a.png", "a.png.meta" })
    {
        {
            const Lock lock(File(locked));
            EXPECT_FALSE(Registry.Move("a.png", "b.png")) << locked;
        }
        EXPECT_EQ(Snapshot(), before) << locked;
        EXPECT_EQ(Registry.GetPath(a), "a.png");
    }
    {
        const Lock lock(File("folder/c.png"));
        EXPECT_FALSE(Registry.Move("folder", "renamed"));
    }
    EXPECT_EQ(Snapshot(), before);
    EXPECT_EQ(Registry.GetPath(c), "folder/c.png");

    EXPECT_TRUE(Registry.Move("a.png", "b.png"));
    EXPECT_TRUE(Registry.Move("folder", "renamed"));
}

TEST_F(AssetRegistryTests, ReadOnlyFilesCanBeMoved)
{
    const AssetID id = Add("a.png", 1);
    for (const char* file : { "a.png", "a.png.meta" })
        SetReadOnly(file, true);
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_TRUE(Registry.Move("a.png", "b.png"));
    EXPECT_EQ(Registry.GetPath(id), "b.png");
    EXPECT_EQ(MetaID("b.png"), id);
}

TEST_F(AssetRegistryTests, MoveOntoAFileDeletedSinceTheScan)
{
    const AssetID a = Add("a.png", 1), b = Add("b.png", 2);
    ASSERT_TRUE(Registry.Open(Root));
    std::filesystem::remove(File("b.png"));
    std::filesystem::remove(File("b.png.meta"));
    EXPECT_TRUE(Registry.Move("a.png", "b.png"));
    EXPECT_EQ(Registry.FindByPath("b.png"), a);
    EXPECT_EQ(Registry.GetPath(a), "b.png");
    EXPECT_EQ(Registry.GetPath(b), "");
}

TEST_F(AssetRegistryTests, MoveToTheSamePlaceIsFine)
{
    const AssetID a = Add("a.png", 1);
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_TRUE(Registry.Move("a.png", "a.png"));
    EXPECT_EQ(Registry.GetPath(a), "a.png");
    EXPECT_EQ(MetaID("a.png"), a);
}

// ---------------------------------------------------------------------------
// Paths in files saved before assets had IDs
// ---------------------------------------------------------------------------

class StoredPathTests : public AssetRegistryTests
{
protected:
    std::string OldAssets = AssetManager::GetAssetsDirectory();
    std::filesystem::path OldFolder = std::filesystem::current_path();

    void TearDown() override
    {
        AssetManager::SetAssetsDirectory(OldAssets);
        std::filesystem::current_path(OldFolder);
        AssetRegistryTests::TearDown();
    }

    // What the ID leads to must be the file AssetManager finds for the same text.
    void ExpectSameFile(const std::string& stored, const std::string& managerPath)
    {
        const AssetID id = Registry.FindByStoredPath(stored);
        ASSERT_TRUE(id) << stored;
        std::error_code error;
        EXPECT_TRUE(std::filesystem::equivalent(File(Registry.GetPath(id)), std::filesystem::u8path(managerPath), error))
            << stored << ": " << Registry.GetPath(id) << " and " << managerPath;
    }
};

TEST_F(StoredPathTests, FindsTheFileAssetManagerFinds)
{
    uint64_t next = 1;
    for (const char* path : { "textures/both.png", "both.png", "textures/bare.png", "root.png", "textures/ui/menu/back.png",
                              "audio/both.wav", "audio/sfx/both.wav", "audio/music/both.wav", "both.wav", "audio/sfx/hit.wav",
                              "audio/music/theme.wav", "audio/loop.wav", "root.wav", "animations/walk.anim.json",
                              u8"textures/kůň.png" })
        Add(path, next++);
    AssetManager::SetAssetsDirectory(Root.u8string());
    ASSERT_TRUE(Registry.Open(Root));

    for (const std::string stored : { "both.png", "bare.png", "root.png", "textures/bare.png", "textures\\bare.png", "BARE.PNG",
                                      "ui/menu/back.png", "textures/ui/menu/back.png", u8"kůň.png", u8"textures/KŮŇ.png" })
        ExpectSameFile(stored, AssetManager::GetTexturePath(stored));
    for (const std::string stored : { "both.wav", "hit.wav", "theme.wav", "loop.wav", "root.wav", "sfx/hit.wav", "audio/loop.wav" })
        ExpectSameFile(stored, AssetManager::GetAudioPath(stored));
    ExpectSameFile("animations/walk.anim.json", AssetManager::GetAssetPath("animations/walk.anim.json"));

    // Absolute, as the sprite sheet editor saves them
    ExpectSameFile(File("textures/bare.png").u8string(), AssetManager::GetTexturePath(File("textures/bare.png").u8string()));
    ExpectSameFile(File("textures/bare.png").generic_u8string(), File("textures/bare.png").u8string());

    // Relative to the working folder
    std::filesystem::current_path(Base);
    ExpectSameFile("assets/textures/bare.png", AssetManager::GetTexturePath("assets/textures/bare.png"));
    std::filesystem::current_path(Root);
    ExpectSameFile("both.png", AssetManager::GetTexturePath("both.png")); // Wins over textures/both.png here
    EXPECT_EQ(Registry.GetPath(Registry.FindByStoredPath("both.png")), "both.png");
}

TEST_F(StoredPathTests, UnknownPathsGiveNoAsset)
{
    Add("textures/a.png", 1);
    Write("textures/no id.png", "");
    ASSERT_TRUE(Registry.Open(Root));
    for (const std::string stored : { "", "none.png", "C:/other/textures/a.png", "../a.png", "textures", "no id.png", "\xff\xfe.png", "?*.png" })
        EXPECT_FALSE(Registry.FindByStoredPath(stored)) << stored;
}

TEST_F(StoredPathTests, FileThatIsGoneStillGivesItsID)
{
    Add("textures/a.png", 1);
    Add("a.png", 2);
    std::filesystem::remove(File("textures/a.png"));
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Registry.FindByStoredPath("a.png"), AssetID(2)); // A file that exists comes first
    EXPECT_EQ(Registry.FindByStoredPath("textures/a.png"), AssetID(1));
}

TEST_F(StoredPathTests, PathThroughALinkIsFound)
{
    const AssetID id = Add("textures/a.png", 1);
    const std::string command = "mklink /J \"" + (Base / "link").string() + "\" \"" + Root.string() + "\" >nul";
    if (std::system(command.c_str()) != 0)
        GTEST_SKIP() << "Can't create a junction";
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Registry.FindByStoredPath((Base / "link/textures/a.png").u8string()), id);
    EXPECT_TRUE(Registry.Move(Base / "link/textures/a.png", Base / "link/b.png"));
    EXPECT_EQ(Registry.GetPath(id), "b.png");

    ASSERT_TRUE(Registry.Open(Base / "link")); // The other way round
    EXPECT_EQ(Registry.FindByPath(File("b.png")), id);
    Registry.Close();
    std::filesystem::remove(Base / "link");
}
