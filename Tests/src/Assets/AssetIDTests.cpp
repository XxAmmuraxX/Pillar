#include <gtest/gtest.h>
// AssetIDTests: the text form of asset IDs, and that they can't be mixed up with entity UUIDs.
#include "Pillar/Assets/AssetID.h"
#include "Pillar/ECS/Components/Core/UUIDComponent.h"
#include "AssetTestFolder.h"

#include <nlohmann/json.hpp>

#include <unordered_set>

using namespace Pillar;

static_assert(!std::is_convertible_v<uint64_t, AssetID>);
static_assert(!std::is_convertible_v<AssetID, uint64_t>);
static_assert(!std::is_convertible_v<UUIDComponent, AssetID>);
static_assert(!std::is_convertible_v<AssetID, UUIDComponent>);
static_assert(sizeof(AssetID) == 8);

TEST(AssetIDTests, DefaultMeansNoAsset)
{
    EXPECT_FALSE(AssetID());
    EXPECT_EQ(AssetID().GetValue(), 0u);
    EXPECT_EQ(AssetID().ToString(), "0000000000000000");
    EXPECT_TRUE(AssetID(1));
}

TEST(AssetIDTests, GeneratedIDsAreUniqueAndUseAllBits)
{
    std::unordered_set<AssetID> ids;
    uint64_t seen = 0;
    for (int i = 0; i < 10000; ++i)
    {
        const AssetID id = AssetID::Generate();
        EXPECT_TRUE(id);
        EXPECT_TRUE(ids.insert(id).second);
        seen |= id.GetValue();
    }
    EXPECT_EQ(seen, UINT64_MAX);
}

TEST(AssetIDTests, TextKeepsAllBits)
{
    for (const uint64_t value : { 1ull, 0x20000000000001ull, 0x8000000000000000ull, 0xffffffffffffffffull, 0x0123456789abcdefull })
    {
        const std::string text = AssetID(value).ToString();
        EXPECT_EQ(text.size(), 16u);
        EXPECT_EQ(AssetID::Parse(text), AssetID(value));
    }
    EXPECT_EQ(AssetID(0x0123456789abcdefull).ToString(), "0123456789abcdef");
    EXPECT_EQ(AssetID::Parse("0123456789ABCDEF"), AssetID(0x0123456789abcdefull));
}

TEST(AssetIDTests, ParseRefusesOtherText)
{
    for (const char* text : { "", "0", "123456789abcdef", "0123456789abcdef0", "0123456789abcdeg", "0x23456789abcdef",
                              " 123456789abcdef", "-123456789abcdef", "+123456789abcdef", "textures/hero.png" })
        EXPECT_FALSE(AssetID::Parse(text)) << text;
}

TEST(AssetIDTests, JsonHoldsIDsAsText)
{
    const AssetID id(0xfedcba9876543211ull); // Would lose its last digits as a double
    nlohmann::json json;
    json["texture"] = id;
    EXPECT_EQ(json.dump(), R"({"texture":"fedcba9876543211"})");
    EXPECT_EQ(nlohmann::json::parse(json.dump())["texture"].get<AssetID>(), id);
    EXPECT_EQ(nlohmann::json::from_msgpack(nlohmann::json::to_msgpack(json))["texture"].get<AssetID>(), id);

    nlohmann::ordered_json ordered = id;
    EXPECT_EQ(ordered.get<AssetID>(), id);
}

TEST(AssetIDTests, WrongJsonGivesNoAssetAndLogsIt)
{
    AssetTests::LogCapture log;
    EXPECT_FALSE(nlohmann::json("hero.png").get<AssetID>());
    EXPECT_FALSE(nlohmann::json(1234).get<AssetID>());
    EXPECT_FALSE(nlohmann::json(nullptr).get<AssetID>());
    EXPECT_EQ(log.Count("is not an asset ID"), 3) << log.GetText();
}
