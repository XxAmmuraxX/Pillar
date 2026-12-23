#include "AssetTestFolder.h"
// CookedCacheTests: converted files are reused while their source is unchanged, and never trusted when damaged.
#include "Pillar/Assets/CookedCache.h"

#include <windows.h>
#include <stdexcept>

using namespace Pillar;
using Bytes = std::vector<uint8_t>;

class CookedCacheTests : public AssetTests::AssetFolderTest
{
protected:
    std::filesystem::path Cache;
    AssetMeta Meta;
    Bytes Source{ 1, 2, 3 };
    Bytes Output{ 9, 8, 7, 6, 5 };
    int Cooks = 0;

    void SetUp() override
    {
        AssetFolderTest::SetUp();
        Cache = Base / "cooked";
        Meta.ID = AssetID(0xabc);
        Meta.Type = AssetType::Texture;
    }

    Bytes Cook(const CookedKey& key)
    {
        return GetOrCook(Cache, key, [&] { ++Cooks; return Output; });
    }

    std::filesystem::path OnlyFile() const
    {
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::directory_iterator(Cache))
            files.push_back(entry.path());
        EXPECT_EQ(files.size(), 1u);
        return files.empty() ? std::filesystem::path() : files[0];
    }
};

TEST_F(CookedCacheTests, CooksOnceAndThenReuses)
{
    const CookedKey key = MakeCookedKey(Meta, Source, 1);
    EXPECT_EQ(Cook(key), Output);
    EXPECT_EQ(Cook(key), Output);
    EXPECT_EQ(Cooks, 1);
}

TEST_F(CookedCacheTests, KeyChangesWithEverythingThatChangesTheResult)
{
    const uint64_t original = MakeCookedKey(Meta, Source, 1).Hash;
    EXPECT_EQ(MakeCookedKey(Meta, Source, 1).Hash, original);
    EXPECT_NE(MakeCookedKey(Meta, Source, 2).Hash, original);
    EXPECT_NE(MakeCookedKey(Meta, { 1, 2, 4 }, 1).Hash, original);
    EXPECT_NE(MakeCookedKey(Meta, {}, 1).Hash, original);

    AssetMeta changed = Meta;
    changed.Texture.Compress = true;
    EXPECT_NE(MakeCookedKey(changed, Source, 1).Hash, original);
    changed = Meta;
    changed.Texture.Style = TextureStyle::Smooth;
    EXPECT_NE(MakeCookedKey(changed, Source, 1).Hash, original);
    changed = Meta;
    changed.Json["texture"]["mips"] = 4; // A setting only a newer version knows
    EXPECT_NE(MakeCookedKey(changed, Source, 1).Hash, original);

    changed = Meta;
    changed.ID = AssetID(0xdef);
    EXPECT_EQ(MakeCookedKey(changed, Source, 1).Asset, AssetID(0xdef));
}

TEST_F(CookedCacheTests, KeyIsTheSameAfterSavingTheMeta)
{
    ASSERT_TRUE(SaveAssetMeta(File("a.png"), Meta));
    EXPECT_EQ(MakeCookedKey(*LoadAssetMeta(File("a.png")), Source, 1).Hash, MakeCookedKey(Meta, Source, 1).Hash);
}

TEST_F(CookedCacheTests, DamagedFilesAreMadeAgain)
{
    const CookedKey key = MakeCookedKey(Meta, Source, 1);
    Cook(key);
    const auto path = OnlyFile();
    std::ifstream in(path, std::ios::binary);
    const std::string good{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
    in.close();
    ASSERT_EQ(good.size(), 40 + Output.size());

    std::vector<std::string> damaged;
    for (const size_t size : { size_t(0), size_t(3), size_t(39), size_t(40), good.size() - 1 })
        damaged.push_back(good.substr(0, size)); // Cut short
    damaged.push_back(good + "x");
    for (size_t i = 0; i < good.size(); ++i)     // Any one byte changed
    {
        damaged.push_back(good);
        damaged.back()[i] ^= 1;
    }

    for (const std::string& content : damaged)
    {
        std::ofstream(path, std::ios::binary) << content;
        Cooks = 0;
        EXPECT_EQ(Cook(key), Output);
        EXPECT_EQ(Cooks, 1);
        EXPECT_EQ(Cook(key), Output);
        EXPECT_EQ(Cooks, 1);
    }
}

TEST_F(CookedCacheTests, FileOfAnotherAssetIsNotAccepted)
{
    Cook(MakeCookedKey(Meta, Source, 1));
    const auto path = OnlyFile();
    const CookedKey other = MakeCookedKey(Meta, Source, 2);
    std::filesystem::rename(path, Cache / (other.Asset.ToString() + "-" + AssetID(other.Hash).ToString() + ".cooked"));
    Cooks = 0;
    Cook(other);
    EXPECT_EQ(Cooks, 1);
}

TEST_F(CookedCacheTests, FailedCookIsNotStored)
{
    const CookedKey key = MakeCookedKey(Meta, Source, 1);
    EXPECT_TRUE(GetOrCook(Cache, key, [] { return Bytes(); }).empty());
    EXPECT_THROW(GetOrCook(Cache, key, []() -> Bytes { throw std::runtime_error("bad source"); }), std::runtime_error);
    EXPECT_FALSE(std::filesystem::exists(Cache));
    EXPECT_EQ(Cook(key), Output);
}

TEST_F(CookedCacheTests, UnwritableFolderStillGivesTheResult)
{
    std::ofstream(Cache) << "a file where the folder should be";
    const CookedKey key = MakeCookedKey(Meta, Source, 1);
    EXPECT_EQ(Cook(key), Output);
    EXPECT_EQ(Cook(key), Output);
    EXPECT_EQ(Cooks, 2);
}

TEST_F(CookedCacheTests, PruneDeletesOnlyWhatIsNoLongerWanted)
{
    const CookedKey old = MakeCookedKey(Meta, Source, 1);
    const CookedKey current = MakeCookedKey(Meta, Source, 2);
    Cook(old);
    Cook(current);
    const std::string leftover = old.Asset.ToString() + "-" + AssetID(old.Hash).ToString() + ".cooked.tmp";
    std::ofstream(Cache / leftover) << "half";
    std::ofstream(Cache / "notes.txt") << "mine";
    std::ofstream(Cache / "0000000000000abc-notahexadecimal!.cooked") << "mine";

    EXPECT_EQ(PruneCooked(Cache, [&](const CookedKey& key) { return key.Asset == Meta.ID && key.Hash == current.Hash; }), 2u);
    EXPECT_FALSE(std::filesystem::exists(Cache / leftover));
    EXPECT_TRUE(std::filesystem::exists(Cache / "notes.txt"));
    EXPECT_TRUE(std::filesystem::exists(Cache / "0000000000000abc-notahexadecimal!.cooked"));

    Cooks = 0;
    Cook(current);
    EXPECT_EQ(Cooks, 0);
    Cook(old);
    EXPECT_EQ(Cooks, 1);
    EXPECT_EQ(PruneCooked(Base / "no such folder", [](const CookedKey&) { return false; }), 0u);
}

TEST_F(CookedCacheTests, PruneCanFollowTheRegistry)
{
    const AssetID kept = Add("kept.png", 1), gone = Add("gone.png", 2);
    ASSERT_TRUE(Registry.Open(Root));
    for (const AssetID id : { kept, gone })
    {
        Meta.ID = id;
        GetOrCook(Registry.GetCookedFolder(), MakeCookedKey(Meta, Source, 1), [&] { return Output; });
    }
    std::filesystem::remove(File("gone.png"));
    std::filesystem::remove(File("gone.png.meta"));
    ASSERT_TRUE(Registry.Scan());
    EXPECT_EQ(PruneCooked(Registry.GetCookedFolder(), [&](const CookedKey& key) { return Registry.GetType(key.Asset) != AssetType::Unknown; }), 1u);
}
