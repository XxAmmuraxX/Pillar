// Shadows of lamps, such as torches and bulbs: which lamps get maps, and what they look like.

#include "Renderer3DFixture.h"
#include "../Motions/BendingBar.h"
#include "Pillar/ECS/ComponentRegistry.h"
#include "Pillar/ECS/Components.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/Renderer/LampGrid.h"
#include "Pillar/Renderer/LampShadows.h"
#include "Pillar/Renderer/ShadowSheet.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <set>

using namespace Pillar;
using namespace BackendTests;
using namespace MotionTests;

namespace {

    constexpr uint32_t kImage = 1024;

    SceneLamp SpotAt(const glm::vec3& position, const glm::vec3& target, float degrees = 40.0f, float intensity = 1.0f)
    {
        SceneLamp lamp;
        lamp.Position = position;
        lamp.Direction = target - position;
        lamp.OuterAngle = glm::radians(degrees);
        lamp.InnerAngle = lamp.OuterAngle * 0.9f;
        lamp.Intensity = intensity;
        lamp.Range = 40.0f;
        lamp.CastsShadows = true;
        return lamp;
    }
    SceneView LookingFrom(const glm::vec3& eye, const glm::vec3& direction)
    {
        return { glm::lookAt(eye, eye + direction, glm::vec3(0, 1, 0)), PerspectiveProjection(glm::radians(60.0f), 1.6f, 0.1f) };
    }
    SceneLamp BulbAt(const glm::vec3& position, float intensity = 1.0f)
    {
        SceneLamp lamp;
        lamp.Position = position;
        lamp.Intensity = intensity;
        lamp.Range = 40.0f;
        lamp.CastsShadows = true;
        return lamp;
    }
    LampShadows::Settings OnSheet(uint32_t size, BulbShadows bulbs = BulbShadows::SixPictures)
    {
        LampShadows::Settings settings;
        settings.SheetSize = size;
        settings.Bulbs = bulbs;
        return settings;
    }
    // The numbers of the lamps that got maps, the most important first
    std::vector<uint32_t> GetWinners(const SceneView& view, const std::vector<SceneLamp>& lamps, LampShadows& shadows, const LampShadows::Settings& settings = OnSheet(kImage),
                                     uint32_t height = 1000)
    {
        shadows.Begin(view, settings);
        for (uint32_t i = 0; i < lamps.size(); ++i)
            shadows.Add(lamps[i], i);
        shadows.Arrange(height);
        std::vector<uint32_t> winners;
        for (uint32_t i = 0; i < shadows.GetCount(); ++i)
            winners.push_back(shadows.GetLamp(i));
        return winners;
    }
    uint32_t GetMapSize(const LampShadows& shadows, uint32_t index) { return shadows.GetTile(shadows.GetFirstMap(index)).Size; }
    // Whether each picture has a place of its own inside the image
    void ExpectNoOverlap(const LampShadows& shadows)
    {
        for (uint32_t i = 0; i < shadows.GetMapCount(); ++i)
        {
            const auto a = shadows.GetTile(i);
            const int size = static_cast<int>(a.Size), image = static_cast<int>(shadows.GetImageSize());
            ASSERT_TRUE(a.X >= 0 && a.Y >= 0 && a.X + size <= image && a.Y + size <= image) << i;
            for (uint32_t j = 0; j < i; ++j)
            {
                const auto b = shadows.GetTile(j);
                const int other = static_cast<int>(b.Size);
                ASSERT_TRUE(a.X + size <= b.X || b.X + other <= a.X || a.Y + size <= b.Y || b.Y + other <= a.Y) << i << " and " << j;
            }
        }
    }

    TEST(ShadowSheetTests, PicturesStayWhereTheyAre)
    {
        ShadowSheet sheet;
        sheet.Begin(1024);
        std::vector<ShadowSheet::Wish> wishes = { { 7, 128, 6 }, { 8, 512, 1 }, { 9, 64, 2 } };
        sheet.Place(wishes);
        std::vector<ShadowSheet::Entry> before;
        for (const auto& wish : wishes)
        {
            sheet.GetEntry(wish.Entry).Content.fill(wish.Owner);
            before.push_back(sheet.GetEntry(wish.Entry));
        }
        // Others come and go, and the order changes.
        std::reverse(wishes.begin(), wishes.end());
        for (uint64_t round = 0; round < 50; ++round)
        {
            auto now = wishes;
            now.push_back({ 100 + round, 256, 1 });
            sheet.Place(now);
            for (size_t i = 0; i < 3; ++i)
            {
                const auto& entry = sheet.GetEntry(now[i].Entry);
                const auto& last = before[2 - i];
                EXPECT_EQ(entry.Owner, last.Owner);
                EXPECT_EQ(entry.Content, last.Content);
                for (uint32_t picture = 0; picture < entry.Count; ++picture)
                    EXPECT_TRUE(entry.Places[picture].X == last.Places[picture].X && entry.Places[picture].Y == last.Places[picture].Y);
            }
            EXPECT_EQ(sheet.GetEntry(now[3].Entry).Content[0], 0u) << "Nobody has drawn it yet.";
        }
        EXPECT_EQ(sheet.GetMoves(), 0u);
        sheet.Begin(512); // Another image
        sheet.Place(wishes);
        EXPECT_EQ(sheet.GetEntry(wishes[0].Entry).Content[0], 0u);
    }

    // Whatever comes, everything that isn't larger than the image fits into it, and nothing lies on anything else.
    TEST(ShadowSheetTests, EverythingThatFitsGetsAPlace)
    {
        std::mt19937 random(3);
        ShadowSheet sheet;
        sheet.Begin(1024);
        std::vector<uint8_t> isTaken(16 * 16);
        for (uint64_t round = 0; round < 3000; ++round)
        {
            std::vector<ShadowSheet::Wish> wishes;
            uint32_t area = 0;
            for (int i = 0; i < 40; ++i)
            {
                const uint32_t size = 64u << random() % 4, count = 1 + random() % 6;
                if (area + size * size * count > 1024 * 1024)
                    continue;
                area += size * size * count;
                wishes.push_back({ random() % 30, size, count });
            }
            sheet.Place(wishes);
            std::fill(isTaken.begin(), isTaken.end(), uint8_t(0));
            std::set<uint32_t> entries;
            for (const auto& wish : wishes)
            {
                ASSERT_TRUE(entries.insert(wish.Entry).second) << "Two lamps got the same pictures.";
                const auto& entry = sheet.GetEntry(wish.Entry);
                ASSERT_TRUE(entry.Owner == wish.Owner && entry.Size == wish.Size && entry.Count == wish.Count);
                for (uint32_t picture = 0; picture < wish.Count; ++picture)
                    for (uint32_t y = 0; y < wish.Size / 64; ++y)
                        for (uint32_t x = 0; x < wish.Size / 64; ++x)
                        {
                            const auto& place = entry.Places[picture];
                            ASSERT_TRUE(place.X % static_cast<int>(wish.Size) == 0 && place.Y % static_cast<int>(wish.Size) == 0);
                            uint8_t& part = isTaken.at((place.Y / 64 + y) * 16 + place.X / 64 + x);
                            ASSERT_EQ(part, 0) << "round " << round;
                            part = 1;
                        }
            }
        }
    }

    // A lamp that moves is another one in every picture. It must not fill the image with what it leaves behind.
    TEST(ShadowSheetTests, ALampThatMovesTakesItsPlaceAlong)
    {
        ShadowSheet sheet;
        sheet.Begin(1024);
        std::vector<ShadowSheet::Wish> still = { { 1, 256, 6 } };
        std::set<std::pair<int, int>> places;
        for (uint64_t round = 0; round < 200; ++round)
        {
            std::vector<ShadowSheet::Wish> wishes = { { 1000 + round, 128, 6 }, still[0] };
            sheet.Place(wishes);
            for (const auto& place : sheet.GetEntry(wishes[0].Entry).Places)
                places.insert({ place.X, place.Y });
            if (round == 0)
                sheet.GetEntry(wishes[1].Entry).Content.fill(5);
            EXPECT_EQ(sheet.GetEntry(wishes[1].Entry).Content[5], 5u);
        }
        EXPECT_LE(places.size(), 40u); // Of 64
        EXPECT_EQ(sheet.GetMoves(), 0u);
    }

    TEST(LampShadowsTests, TheBrightestCloseToTheCameraGetTheLargestMaps)
    {
        const SceneView view = LookingFrom({ 0, 1, 0 }, { 0, 0, -1 });
        std::vector<SceneLamp> lamps;
        for (int i = 0; i < 6; ++i) // 0 is the farthest
            lamps.push_back(SpotAt({ 1, 3, -20.0f + 3 * i }, { 1, 0, -20.0f + 3 * i }));
        LampShadows shadows;
        EXPECT_EQ(GetWinners(view, lamps, shadows), (std::vector<uint32_t>{ 5, 4, 3, 2, 1, 0 }));
        for (uint32_t i = 1; i < 6; ++i)
            EXPECT_LE(GetMapSize(shadows, i), GetMapSize(shadows, i - 1));
        EXPECT_GT(GetMapSize(shadows, 0), GetMapSize(shadows, 5)); // There isn't room for six large ones.
        ExpectNoOverlap(shadows);
        lamps[0].Intensity = 1000.0f;
        EXPECT_EQ(GetWinners(view, lamps, shadows), (std::vector<uint32_t>{ 0, 5, 4, 3, 2, 1 }));

        // Those that can't matter
        lamps[0].CastsShadows = false;
        lamps[1].Intensity = 0.0f;
        lamps[2].Direction = { 0, 0, 0 };
        lamps[3].HasPlace = false;
        lamps[4].Position.z = 60.0f; // Behind the camera
        EXPECT_EQ(GetWinners(view, lamps, shadows), std::vector<uint32_t>{ 5 });
        lamps[5].ShadowStart = 50.0f; // Nothing is between there and the end of its light.
        EXPECT_TRUE(GetWinners(view, lamps, shadows).empty());
        lamps[5].ShadowStart = 0.1f;
        EXPECT_TRUE(GetWinners(view, lamps, shadows, OnSheet(0)).empty()); // Off
        EXPECT_EQ(GetWinners(view, lamps, shadows, OnSheet(kImage, BulbShadows::Rays)), std::vector<uint32_t>{ 5 });
        EXPECT_EQ(shadows.GetMapCount(), 0u); // Rays need none.
    }

    TEST(LampShadowsTests, AHundredBulbsShareTheImage)
    {
        std::mt19937 random(5);
        std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
        const SceneView view = LookingFrom({ 0, 1, 0 }, { 0, 0, -1 });
        std::vector<SceneLamp> lamps;
        for (int i = 0; i < 160; ++i)
        {
            lamps.push_back(i % 4 ? BulbAt({ 20 * unit(random), 3, -25 + 20 * unit(random) }) : SpotAt({ 20 * unit(random), 3, -25 }, { 0, 0, -20 }));
            lamps.back().Range = 8.0f;
        }
        for (const BulbShadows way : { BulbShadows::SixPictures, BulbShadows::TwoBowls })
        {
            LampShadows shadows;
            GetWinners(view, lamps, shadows, OnSheet(4096, way));
            EXPECT_EQ(shadows.GetCount(), LampShadows::MaxLamps);
            ExpectNoOverlap(shadows);
            for (uint32_t i = 0; i < shadows.GetCount(); ++i)
                EXPECT_EQ(shadows.GetFirstMap(i) + (lamps[shadows.GetLamp(i)].OuterAngle > 0.0f ? 1u : way == BulbShadows::TwoBowls ? 2u : 6u),
                          i + 1 < shadows.GetCount() ? shadows.GetFirstMap(i + 1) : shadows.GetMapCount());
            // An image that is much too small still serves the most important ones.
            GetWinners(view, lamps, shadows, OnSheet(512, way));
            EXPECT_GT(shadows.GetCount(), 8u);
            EXPECT_LT(shadows.GetCount(), 65u);
            ExpectNoOverlap(shadows);
        }
    }

    // Walking past a row of lamps, no shadow appears or disappears all at once.
    TEST(LampShadowsTests, ShadowsFadeBeforeOtherLampsGetTheirMaps)
    {
        std::vector<SceneLamp> lamps;
        for (int i = 0; i < 80; ++i)
            lamps.push_back(SpotAt({ 1, 4, -1.25f * i }, { 1, 0, -1.25f * i }));
        std::vector<float> last;
        std::set<uint32_t> seen;
        LampShadows shadows;
        for (int step = 0; step < 2000; ++step)
        {
            // Room for 16 maps of the smallest size
            const auto winners = GetWinners(LookingFrom({ 0, 1.7f, 2.0f - 0.03f * step }, { 0.3f, 0, -1 }), lamps, shadows, OnSheet(256));
            std::vector<float> now(lamps.size(), 0.0f);
            for (uint32_t i = 0; i < winners.size(); ++i)
            {
                now[winners[i]] = shadows.GetStrength(i);
                seen.insert(winners[i]);
            }
            if (!last.empty())
                for (size_t i = 0; i < lamps.size(); ++i)
                    // One that goes out of sight behind the camera may take its shadow along.
                    if (std::count(winners.begin(), winners.end(), uint32_t(i)))
                        EXPECT_NEAR(now[i], last[i], 0.12f) << "step " << step << ", lamp " << i;
            EXPECT_EQ(shadows.GetStrength(0), 1.0f);
            last = now;
        }
        EXPECT_GT(seen.size(), 20u);
    }

    // What the shader does with the numbers it gets (FindSpot): which map shows the place, where in the image,
    // and how deep
    struct Spot
    {
        uint32_t Face;
        glm::vec2 Place;
        float Depth, Pixel;
    };
    Spot FindSpot(const LampShadows::Constants::Lamp& lamp, const glm::vec3& from)
    {
        const glm::vec3 right(lamp.Right), up(lamp.Up);
        Spot result{};
        glm::vec2 inside;
        float far, along;
        if (lamp.Info.x == LampShadows::Box)
        {
            const glm::vec3 size = glm::abs(from);
            const int axis = size.x >= std::max(size.y, size.z) ? 0 : size.y >= size.z ? 1 : 2;
            result.Face = axis * 2 + (from[axis] < 0.0f);
            far = along = size[axis];
            inside = (axis == 0 ? glm::vec2(from.z, from.y) : axis == 1 ? glm::vec2(from.x, from.z) : glm::vec2(from.x, from.y)) * right.x / far;
        }
        else
        {
            const glm::vec3 forward = glm::normalize(glm::cross(up, right));
            along = far = glm::dot(from, forward);
            if (lamp.Info.x == LampShadows::Bowls)
            {
                result.Face = along < 0.0f;
                far = glm::length(from);
                along = far + std::abs(along);
            }
            inside = glm::vec2(glm::dot(from, right), glm::dot(from, up)) / along;
        }
        const glm::vec4& pair = lamp.Tiles[result.Face / 2];
        result.Place = (result.Face & 1 ? glm::vec2(pair.z, pair.w) : glm::vec2(pair)) + inside * lamp.Info.y;
        result.Depth = lamp.Right.w / far;
        result.Pixel = lamp.Up.w * along;
        return result;
    }

    // The matrix that draws a map and the numbers with which the shader reads it say the same, and all
    // that the lamp lights is in the map.
    TEST(LampShadowsTests, TheMapsShowAllOfTheLight)
    {
        std::mt19937 random(11);
        std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
        const auto direction = [&] { return glm::normalize(glm::vec3(unit(random), unit(random), unit(random)) + 1e-4f); };
        const SceneView view{ glm::mat4(1.0f), OrthographicProjection(-100, 100, -100, 100, -100, 100) };
        for (const BulbShadows way : { BulbShadows::SixPictures, BulbShadows::TwoBowls })
            for (int round = 0; round < 30; ++round)
            {
                std::vector<SceneLamp> lamps;
                for (int i = 0; i < 4; ++i)
                {
                    const glm::vec3 position = 10.0f * direction();
                    lamps.push_back(SpotAt(position, position + (round == 0 ? glm::vec3(0, i % 2 ? 1 : -1, 0) : direction()), 40.0f + 38.0f * unit(random), 8.0f - i));
                }
                lamps.push_back(BulbAt(10.0f * direction()));
                LampShadows shadows;
                ASSERT_EQ(GetWinners(view, lamps, shadows, OnSheet(2048, way)), (std::vector<uint32_t>{ 0, 1, 2, 3, 4 }));
                LampShadows::Constants constants;
                shadows.GetConstants(constants);
                EXPECT_EQ(constants.Info.x, 5.0f);
                std::set<uint32_t> faces;
                for (uint32_t index = 0; index < 5; ++index)
                {
                    const SceneLamp& lamp = lamps[index];
                    const bool isBulb = lamp.OuterAngle == 0.0f;
                    const glm::vec3 beam = glm::normalize(lamp.Direction);
                    for (int i = 0; i < 400; ++i)
                    {
                        const float distance = 0.2f + 39.0f * std::abs(unit(random)), angle = lamp.OuterAngle * std::abs(unit(random));
                        const glm::vec3 side = glm::normalize(glm::cross(beam, direction()));
                        const glm::vec3 from = (isBulb ? direction() : beam * std::cos(angle) + side * std::sin(angle)) * distance, point = lamp.Position + from;
                        const Spot spot = FindSpot(constants.Lamps[index], from);
                        if (isBulb)
                            faces.insert(spot.Face);
                        const uint32_t map = shadows.GetFirstMap(index) + spot.Face;
                        EXPECT_TRUE(shadows.Touches(map, point, 1.0f));
                        const auto tile = shadows.GetTile(map);
                        const glm::vec2 pixel = spot.Place * 2048.0f;
                        ASSERT_GT(std::min(pixel.x - tile.X, pixel.y - tile.Y), 3.0f);
                        ASSERT_LT(std::max(pixel.x - tile.X, pixel.y - tile.Y), tile.Size - 3.0f);
                        ASSERT_GT(spot.Depth, 0.0f);

                        glm::vec3 drawn;
                        if (shadows.IsBowl(map)) // As the shader that draws bowls does it
                        {
                            const glm::mat4 bowl = shadows.GetBowl(map);
                            const glm::vec3 local = glm::vec3(glm::vec4(point, 1.0f) * bowl);
                            const float length = glm::length(local);
                            drawn = glm::vec3((glm::vec2(bowl[3]) + glm::vec2(local) / (length + local.z) * bowl[3].z) * 0.5f + 0.5f, bowl[3].w / length);
                        }
                        else
                        {
                            const glm::vec4 clip = shadows.GetMatrix(map) * glm::vec4(point, 1.0f);
                            drawn = glm::vec3(glm::vec2(clip) / clip.w * 0.5f + 0.5f, clip.z / clip.w);
                        }
                        EXPECT_NEAR(spot.Place.x, drawn.x, 1e-4f);
                        EXPECT_NEAR(spot.Place.y, drawn.y, 1e-4f);
                        EXPECT_NEAR(spot.Depth, drawn.z, 1e-4f);

                        // One pixel to the side is as far as the numbers say.
                        const glm::vec3 aside = glm::normalize(glm::cross(from, direction())) * spot.Pixel;
                        if (const Spot next = FindSpot(constants.Lamps[index], from + aside); next.Face == spot.Face)
                        {
                            const float steps = glm::distance(next.Place, spot.Place) * 2048.0f;
                            EXPECT_GT(steps, 0.9f);
                            EXPECT_LT(steps, isBulb ? 1.8f : 1.05f / std::cos(lamp.OuterAngle)); // Towards the edge of a flat map everything is wider.
                        }
                    }
                    if (!isBulb)
                    {
                        const uint32_t map = shadows.GetFirstMap(index);
                        EXPECT_FALSE(shadows.Touches(map, lamp.Position - beam * 5.0f, 1.0f)); // Behind it
                        EXPECT_FALSE(shadows.Touches(map, lamp.Position + beam * 45.0f, 1.0f)); // Too far away
                        EXPECT_FALSE(shadows.Touches(map, lamp.Position + beam * 20.0f, 1e-5f)); // Too small to see
                    }
                }
                EXPECT_EQ(faces.size(), way == BulbShadows::SixPictures ? 6u : 2u);
            }
    }

    // Looking for every map at once finds the same ones as asking each.
    TEST(LampShadowsTests, EveryMapThatABallTouchesIsFound)
    {
        std::mt19937 random(17);
        std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
        const SceneView view{ glm::mat4(1.0f), OrthographicProjection(-100, 100, -100, 100, -100, 100) };
        std::vector<SceneLamp> lamps = { BulbAt({ 0, 0, 0 }), SpotAt({ 5, 0, 0 }, { 0, 0, 0 }), BulbAt({ 0, 9, 3 }) };
        for (SceneLamp& lamp : lamps)
            lamp.Range = 12.0f;
        for (const BulbShadows way : { BulbShadows::SixPictures, BulbShadows::TwoBowls })
        {
            LampShadows shadows;
            GetWinners(view, lamps, shadows, OnSheet(4096, way));
            size_t total = 0;
            for (int i = 0; i < 5000; ++i)
            {
                const glm::vec3 center = 15.0f * glm::vec3(unit(random), unit(random), unit(random));
                const float radius = 2.0f * std::abs(unit(random));
                std::vector<uint32_t> asked, found;
                for (uint32_t map = 0; map < shadows.GetMapCount(); ++map)
                    if (shadows.Touches(map, center, radius))
                        asked.push_back(map);
                shadows.ForEachMap(center, radius, [&](uint32_t map) { found.push_back(map); });
                ASSERT_EQ(asked, found);
                EXPECT_TRUE(found.empty() || shadows.TouchesAny(center, radius));
                total += found.size();
            }
            EXPECT_GT(total, 3000u);
        }
    }

    // The camera sees only what some of the six directions light.
    TEST(LampShadowsTests, DirectionsOutOfSightAreLeftOut)
    {
        SceneLamp bulb = BulbAt({ 0, 0, 5 }); // Behind the camera
        bulb.Range = 20.0f;
        LampShadows shadows;
        GetWinners(LookingFrom({ 0, 0, 0 }, { 0, 0, -1 }), { bulb }, shadows, OnSheet(4096));
        ASSERT_EQ(shadows.GetMapCount(), 6u);
        std::vector<uint32_t> drawn;
        shadows.Choose(std::vector<uint64_t>(6, 1), drawn);
        EXPECT_TRUE(std::count(drawn.begin(), drawn.end(), 5u)) << "Towards -Z, where the camera looks";
        EXPECT_FALSE(std::count(drawn.begin(), drawn.end(), 4u)) << "Towards +Z, away from everything";
        // What it casts a shadow on counts, and that can be seen. So nothing in the visible direction may be missing.
        uint32_t found = 0;
        shadows.ForEachMap({ 0, 0, 2 }, 0.5f, [&](uint32_t map) { found += map == 5; });
        EXPECT_EQ(found, 1u);
    }

    TEST(LampShadowsTests, OnlyWhatChangesIsDrawnAgain)
    {
        const SceneView view{ glm::mat4(1.0f), OrthographicProjection(-100, 100, -100, 100, -100, 100) };
        std::vector<SceneLamp> lamps = { BulbAt({ 0, 0, 0 }, 3.0f), BulbAt({ 5, 0, 0 }, 2.0f), SpotAt({ 0, 5, 0 }, { 0, 0, 0 }) };
        LampShadows shadows;
        LampShadows::Settings settings = OnSheet(4096);
        std::vector<uint64_t> contents(13, 77);
        std::vector<uint32_t> drawn;
        const auto draw = [&] {
            GetWinners(view, lamps, shadows, settings);
            shadows.Choose(contents, drawn);
            return drawn;
        };
        EXPECT_EQ(draw().size(), 13u);
        EXPECT_TRUE(draw().empty());
        contents[3] = 78;
        EXPECT_EQ(draw(), std::vector<uint32_t>{ 3 });
        EXPECT_TRUE(draw().empty());
        // Another colour or brightness changes no shadow. Another place does, but only for this lamp.
        lamps[1].Color = { 0, 1, 0 };
        lamps[1].Intensity = 2.9f;
        EXPECT_TRUE(draw().empty());
        lamps[1].Position.y = 0.01f;
        EXPECT_EQ(draw(), (std::vector<uint32_t>{ 6, 7, 8, 9, 10, 11 }));
        EXPECT_TRUE(draw().empty());
        lamps[1].Position.y = 0.0f; // Back to where it was a moment ago
        EXPECT_TRUE(draw().empty());

        // Two scenes in every frame don't take each other's maps.
        SceneLamp other = BulbAt({ 0, 0, 9 });
        for (int frame = 0; frame < 5; ++frame)
        {
            LampShadows::Settings same = settings;
            shadows.Begin(view, same);
            shadows.Add(other, 0);
            shadows.Arrange(1000);
            shadows.Choose(std::vector<uint64_t>(6, 5), drawn);
            EXPECT_EQ(drawn.size(), frame == 0 ? 6u : 0u);
            EXPECT_TRUE(draw().empty());
        }

        // With a limit, some wait. But none waits for ever, even if the important ones change all the time.
        settings.MostDrawn = 4;
        std::set<uint32_t> seen;
        for (uint64_t frame = 0; frame < 12; ++frame)
        {
            for (uint64_t& content : contents)
                content = 1000 + frame;
            draw();
            EXPECT_EQ(drawn.size(), 4u);
            seen.insert(drawn.begin(), drawn.end());
        }
        EXPECT_EQ(seen.size(), 13u);
        lamps[0].Position.z = 1.0f; // This can't wait: the shader looks at the lamp where it is now.
        draw();
        EXPECT_EQ(std::count_if(drawn.begin(), drawn.end(), [](uint32_t map) { return map < 6; }), 6);

        settings.Keep = false;
        EXPECT_EQ(draw().size(), 13u);
        EXPECT_EQ(draw().size(), 13u);
    }

    // While the camera walks towards a lamp, its maps get larger now and then, and not in every picture.
    TEST(LampShadowsTests, SizesDoNotFlicker)
    {
        LampShadows shadows;
        std::vector<SceneLamp> lamps = { BulbAt({ 0, 0, 0 }) };
        lamps[0].Range = 5.0f;
        int changes = 0;
        uint32_t last = 0;
        for (int step = 0; step < 1000; ++step)
        {
            const float distance = 60.0f - 0.05f * step + 0.5f * std::sin(0.7f * step); // Trembling a little
            GetWinners(LookingFrom({ 0, 0, distance }, { 0, 0, -1 }), lamps, shadows, OnSheet(4096));
            const uint32_t now = GetMapSize(shadows, 0);
            changes += now != last;
            last = now;
        }
        EXPECT_GE(changes, 3);
        EXPECT_LE(changes, 5);
        EXPECT_GE(last, 256u);
    }

    TEST(LampGridTests, TheFirstLampsKeepTheirPlace)
    {
        const SceneView view = LookingFrom({ 0, 0, 0 }, { 0, 0, -1 });
        std::vector<SceneLamp> lamps(300);
        for (size_t i = 0; i < lamps.size(); ++i)
        {
            lamps[i].Position = { 0.001f * i, 0, i < 3 ? -100.0f : -5.0f };
            lamps[i].Range = 1.0f;
        }
        LampGrid grid;
        grid.Build(view, lamps, true, 3);
        ASSERT_EQ(grid.GetCount(), LampGrid::MaxLamps);
        for (int i = 0; i < 3; ++i)
            EXPECT_EQ(glm::vec3(grid.GetConstants().Lamps[i].Place), lamps[i].Position);
    }

    TEST(LampComponentTests, SettingsAreSavedAndCopied)
    {
        ComponentRegistry::Get().EnsureBuiltinsRegistered();
        const auto* registration = ComponentRegistry::Get().GetRegistration("lamp");
        ASSERT_NE(registration, nullptr);
        Scene scene;
        Entity original = scene.CreateEntity("Torch");
        auto& lamp = original.AddComponent<LampComponent>();
        EXPECT_FALSE(lamp.CastsShadows);
        EXPECT_EQ(lamp.Size, 0.0f);
        lamp.Shape = LampShape::Spot;
        lamp.CastsShadows = true;
        lamp.ShadowStart = 0.35f;
        lamp.Size = 1.25f;
        Entity loaded = scene.CreateEntity("Loaded"), copy = scene.CreateEntity("Copy"), old = scene.CreateEntity("Old");
        registration->Deserialize(loaded, registration->Serialize(original));
        registration->Copy(original, copy);
        for (Entity entity : { loaded, copy })
        {
            const auto& result = entity.GetComponent<LampComponent>();
            EXPECT_EQ(result.Shape, LampShape::Spot);
            EXPECT_TRUE(result.CastsShadows);
            EXPECT_FLOAT_EQ(result.ShadowStart, 0.35f);
            EXPECT_FLOAT_EQ(result.Size, 1.25f);
        }
        // A file from before there were shadows
        registration->Deserialize(old, { { "shape", "spot" }, { "range", 7.0f } });
        EXPECT_FALSE(old.GetComponent<LampComponent>().CastsShadows);
        EXPECT_FLOAT_EQ(old.GetComponent<LampComponent>().ShadowStart, 0.1f);
        EXPECT_FLOAT_EQ(old.GetComponent<LampComponent>().Size, 0.0f);
    }

    constexpr int kPixels = 128;

    class LampShadowTest : public Renderer3DTest
    {
    protected:
        std::shared_ptr<Material> White;
        std::vector<SceneLamp> Lamps;
        SceneLight Sun;
        std::shared_ptr<const PixelReadback> Picture;
        bool IsAllAround = false; // Whether all lamps are bulbs, so that they shine where their beam goes and everywhere else

        // Every rule holds for beams and for all ways in which bulbs cast shadows.
        void ForEachWay(const std::function<void()>& test)
        {
            const struct { const char* Name; bool IsAllAround; BulbShadows Bulbs; } ways[] = {
                { "a beam", false, BulbShadows::SixPictures },
                { "six pictures", true, BulbShadows::SixPictures },
                { "two bowls", true, BulbShadows::TwoBowls },
                { "rays", true, BulbShadows::Rays },
                { "rays of a beam", false, BulbShadows::Rays },
            };
            for (const auto& way : ways)
            {
                if (!Renderer3D::Supports(way.Bulbs))
                    continue;
                SCOPED_TRACE(way.Name);
                Renderer3D::GetOptions() = {};
                Renderer3D::GetOptions().Bulbs = way.Bulbs;
                IsAllAround = way.IsAllAround;
                Lamps.clear();
                Sun = {};
                Sun.Intensity = Sun.AmbientIntensity = 0.0f;
                test();
            }
            IsAllAround = false;
        }

        void SetUp() override
        {
            Renderer3DTest::SetUp();
            Target = Framebuffer::Create({ kPixels, kPixels });
            White = Rough();
            Sun.Intensity = Sun.AmbientIntensity = 0.0f;
        }
        void TearDown() override
        {
            Picture.reset();
            White.reset();
            Renderer3DTest::TearDown();
        }

        static std::shared_ptr<Material> Rough(MaterialData data = {})
        {
            data.Roughness = 1.0f;
            return Material::Create(data);
        }
        // Shines from the left at 45 degrees. A thing 0.5 in front of the ground, which faces the camera,
        // has its shadow about 0.5 farther right.
        static SceneLamp FromTheLeft() { return SpotAt({ -3, 0, 3 }, { 0, 0, 0 }, 40.0f, 20.0f); }

        void Draw(const SceneView& view, const std::function<void()>& draw)
        {
            Frame([&] {
                Renderer3D::BeginScene(view, Sun);
                for (SceneLamp lamp : Lamps)
                {
                    if (IsAllAround)
                        lamp.OuterAngle = 0.0f;
                    Renderer3D::AddLamp(lamp);
                }
                draw();
                Renderer3D::EndScene(*Commands, { kPixels, kPixels });
                RenderPassInfo pass;
                pass.Target = Target.get();
                pass.ClearColor = pass.ClearDepth = true;
                pass.ClearColorValue = Background;
                Commands->BeginRenderPass(pass);
                Renderer3D::Composite(*Commands);
                Commands->EndRenderPass();
                Picture = Commands->ReadPixels(*Target, 0, 0, kPixels, kPixels);
            });
            Renderer::GetDevice()->WaitIdle();
            ASSERT_TRUE(Picture && Picture->IsReady());
        }
        void DrawGround(float size = 20.0f) { Renderer3D::DrawMesh(*Quad, 0, *White, glm::scale(glm::mat4(1.0f), { size, size, 1 })); }
        void DrawThing(Material& material, const glm::vec3& position, const glm::vec3& size = glm::vec3(0.25f), bool castsShadow = true)
        {
            Renderer3D::DrawMesh(*Cube, 0, material, glm::scale(glm::translate(glm::mat4(1.0f), position), size), Renderer3D::NoObject, castsShadow);
        }
        static int ToPixel(float place) { return static_cast<int>((place * 0.5f + 0.5f) * kPixels); } // In FlatView
        Color ReadAt(float x, float y = 0.0f) const { return Picture->At<Color>(ToPixel(x), ToPixel(y)); }
        std::vector<Color> GetAll() const
        {
            std::vector<Color> all;
            for (int y = 0; y < kPixels; ++y)
                for (int x = 0; x < kPixels; ++x)
                    all.push_back(Picture->At<Color>(x, y));
            return all;
        }
    };

    TEST_P(LampShadowTest, ThingsKeepLightFromWhatIsBehindThem)
    {
        ForEachWay([&] {
            Lamps = { FromTheLeft() };
            const auto draw = [&](bool castsShadow) {
                Draw(FlatView(), [&] { DrawGround(); DrawThing(*White, { -0.5f, 0, 0.5f }, glm::vec3(0.25f), castsShadow); });
            };
            draw(true);
            const Color lit = ReadAt(0.0f, 0.6f);
            EXPECT_GT(lit[0], 150);
            EXPECT_GT(ReadAt(0.6f)[0], 120);
            EXPECT_GT(ReadAt(-0.5f)[0], 150); // The thing itself
            ExpectColor(ReadAt(0.0f), { 0, 0, 0, 255 });
            EXPECT_EQ(Renderer3D::GetStats().LampShadows, 1u);
            if (Renderer3D::GetOptions().Bulbs == BulbShadows::Rays)
                EXPECT_EQ(Renderer3D::GetStats().RayThings, 2u);
            else
                EXPECT_GE(Renderer3D::GetStats().ShadowDrawCalls, 2u);
            EXPECT_EQ(Renderer3D::GetStats().DrawCalls, 2u);

            draw(false);
            const Color without = ReadAt(0.0f);
            EXPECT_GT(without[0], 150);
            const auto expectNone = [&](const char* why) {
                draw(true);
                ExpectColor(ReadAt(0.0f), without);
                EXPECT_EQ(Renderer3D::GetStats().LampShadows, 0u) << why;
                EXPECT_EQ(Renderer3D::GetStats().ShadowDrawCalls, 0u) << why;
                EXPECT_EQ(Renderer3D::GetStats().Lamps, 1u) << why;
            };
            Lamps[0].CastsShadows = false;
            expectNone("not asked for");
            Lamps[0].CastsShadows = true;
            Renderer3D::GetOptions().Shadows = false;
            expectNone("switched off");
        });
    }

    TEST_P(LampShadowTest, ThingsOutsideThePictureCastShadowsToo)
    {
        ForEachWay([&] {
            Lamps = { SpotAt({ 0, 0, 8 }, { 0, 0, 0 }, 40.0f, 50.0f) }; // Behind the camera
            const auto draw = [&](bool thing) {
                Draw(PerspectiveView(3.0f), [&] {
                    DrawGround();
                    if (thing)
                        DrawThing(*White, { 0, 0, 4 }, glm::vec3(0.5f)); // Also behind it
                });
            };
            draw(false);
            const Color lit = ReadAt(0.0f), side = ReadAt(0.8f);
            EXPECT_GT(lit[0], 150);
            draw(true);
            ExpectColor(ReadAt(0.0f), { 0, 0, 0, 255 });
            ExpectColor(ReadAt(0.8f), side);
            EXPECT_EQ(Renderer3D::GetStats().Culled, 1u);
            EXPECT_EQ(Renderer3D::GetStats().DrawCalls, 1u);
        });
    }

    // Every pixel of the map stands for a small square of a surface. If that goes wrong, lit surfaces
    // are covered in stripes.
    TEST_P(LampShadowTest, LitSurfacesDoNotShadeThemselves)
    {
        ForEachWay([&] {
            const auto ball = Mesh::Create(MeshData::CreateSphere(64, 32));
            for (const uint32_t mapSize : { 512u, 2048u })
                for (const float width : { 20.0f, 50.0f, 75.0f })
                    for (const float angle : { 0.0f, 30.0f, 60.0f, 80.0f })
                    {
                        Renderer3D::GetOptions().LampShadowMapSize = mapSize;
                        const float turn = glm::radians(angle);
                        Lamps = { SpotAt(5.0f * glm::vec3(-std::sin(turn), 0.05f, std::cos(turn)), { 0, 0, 0 }, width, 25.0f) };
                        std::vector<Color> pictures[2][2];
                        for (const bool shadows : { false, true })
                        {
                            Lamps[0].CastsShadows = shadows;
                            Draw(PerspectiveView(2.0f), [&] { Renderer3D::DrawMesh(*Quad, 0, *White, glm::scale(glm::translate(glm::mat4(1.0f), { 0, 0, -0.5f }), { 60, 60, 1 })); });
                            pictures[0][shadows] = GetAll();
                            Draw(PerspectiveView(2.0f), [&] { Renderer3D::DrawMesh(*ball, 0, *White, glm::mat4(1.0f)); });
                            pictures[1][shadows] = GetAll();
                        }
                        for (const int round : { 0, 1 })
                        {
                            int wrong = 0, looked = 0;
                            for (size_t i = 0; i < pictures[round][0].size(); ++i)
                            {
                                const int without = pictures[round][0][i][0], with = pictures[round][1][i][0];
                                if (without < (round ? 90 : 8)) // The ball does shade its own edge.
                                    continue;
                                ++looked;
                                wrong += std::abs(with - without) > 3;
                            }
                            EXPECT_GT(looked, 500);
                            EXPECT_LE(wrong, round ? looked / 200 : 0) << (round ? "ball" : "wall") << ", width " << width << ", angle " << angle << ", map " << mapSize;
                        }
                    }
        });
    }

    // A table straight below a lamp is equally far down everywhere, so its depths differ only by what numbers
    // can't hold. Without a small distance, it gets a weave of dark dots.
    TEST_P(LampShadowTest, SurfacesSquareToTheLightDoNotShadeThemselves)
    {
        ForEachWay([&] {
            const glm::vec3 place(10.317f, 0.861f, -8.093f);
            const SceneView view{ glm::lookAt(place + glm::vec3(0.4f, 0.9f, 1.3f), place, glm::vec3(0, 1, 0)), PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.1f) };
            const glm::mat4 lying = glm::rotate(glm::translate(glm::mat4(1.0f), place), -glm::half_pi<float>(), glm::vec3(1, 0, 0));
            const auto count = [&](const std::function<void(bool)>& cast) {
                std::vector<Color> pictures[2];
                for (const bool shadows : { false, true })
                {
                    cast(shadows);
                    Draw(view, [&] { Renderer3D::DrawMesh(*Quad, 0, *White, glm::scale(lying, { 4, 4, 1 })); });
                    pictures[shadows] = GetAll();
                }
                int wrong = 0, looked = 0;
                for (size_t i = 0; i < pictures[0].size(); ++i)
                    if (pictures[0][i][0] >= 8)
                        ++looked, wrong += std::abs(pictures[1][i][0] - pictures[0][i][0]) > 3;
                EXPECT_GT(looked, 1000);
                return wrong;
            };
            for (const glm::vec3& way : { glm::vec3(-4.517f, 1.489f, -1.277f), glm::vec3(0.113f, 1.759f, 0.271f), glm::vec3(1.931f, 0.977f, -0.613f) })
            {
                Lamps = { SpotAt(place + way, place + glm::vec3(way.x, 0.0f, way.z), 82.0f, 30.0f) };
                EXPECT_EQ(count([&](bool shadows) { Lamps[0].CastsShadows = shadows; }), 0) << "lamp " << way.x << ", " << way.y;
            }
            Lamps.clear();
            Sun.Direction = { 0, -1, 0 };
            Sun.Intensity = 1.0f;
            EXPECT_EQ(count([&](bool shadows) { Sun.CastsShadows = shadows; }), 0) << "sun";
        });
    }

    TEST_P(LampShadowTest, ShadowsStartRightAtTheFoot)
    {
        ForEachWay([&] {
            Lamps = { FromTheLeft() };
            Draw(FlatView(), [&] { DrawGround(); DrawThing(*White, { 0, 0, 0.25f }, glm::vec3(0.5f)); }); // From -0.25 to 0.25
            for (const float y : { -0.15f, 0.0f, 0.15f })
            {
                EXPECT_LT(ReadAt(0.28f, y)[0], 25) << y;
                EXPECT_EQ(ReadAt(0.5f, y)[0], 0) << y;
                EXPECT_GT(ReadAt(-0.28f, y)[0], 150) << y;
            }
            // Up close, too, where the camera sees the slightest gap
            SceneView close{ glm::translate(glm::mat4(1.0f), { -0.25f, 0, -10 }), OrthographicProjection(-0.1f, 0.1f, -0.1f, 0.1f, 0, 20) };
            Draw(close, [&] { DrawGround(); DrawThing(*White, { 0, 0, 0.25f }, glm::vec3(0.5f)); });
            int brightest = 0;
            for (int x = kPixels / 2 + 16; x < kPixels; ++x) // From 2.5 cm beside it
                brightest = std::max(brightest, int(Picture->At<Color>(x, kPixels / 2)[0]));
            EXPECT_LT(brightest, 10);
        });
    }

    TEST_P(LampShadowTest, EdgesAreSoft)
    {
        ForEachWay([&] {
            Lamps = { FromTheLeft() };
            Renderer3D::GetOptions().LampShadowMapSize = 512;
            Draw(FlatView(), [&] { DrawGround(); DrawThing(*White, { -0.5f, 0, 0.5f }, { 0.25f, 4.0f, 0.25f }); });
            int between = 0, last = 0;
            const int full = ReadAt(0.5f)[0];
            for (int x = ToPixel(0.0f); x < ToPixel(0.5f); ++x)
            {
                const int now = Picture->At<Color>(x, kPixels / 2)[0];
                EXPECT_GE(now, last - 2);
                between += now > 15 && now < full - 15;
                last = now;
            }
            EXPECT_GE(between, Renderer3D::GetOptions().Bulbs == BulbShadows::Rays ? 1 : 3); // No wider than a pixel
            EXPECT_LE(between, 12);
        });
    }

    TEST_P(LampShadowTest, HolesLetLightThroughAndGlassCastsNone)
    {
        ForEachWay([&] {
            const Color pixels[] = { { 255, 255, 255, 255 }, { 255, 255, 255, 0 } }; // The right half is missing
            TextureSettings settings;
            settings.Magnification = TextureFilter::Nearest;
            auto texture = Texture2D::Create(2, 1, settings);
            texture->SetData(const_cast<Color*>(pixels), sizeof(pixels));
            MaterialData data;
            data.TwoSided = true;
            data.BaseColorTexture = AssetRegistry::Get().Add(texture);
            Lamps = { FromTheLeft() };
            for (const MaterialSurface surface : { MaterialSurface::Cutout, MaterialSurface::Solid, MaterialSurface::SeeThrough })
            {
                data.Surface = surface;
                const auto material = Rough(data);
                // From x = -0.8 to -0.2, so its shadow goes from about -0.36 to 0.36
                Draw(FlatView(), [&] {
                    DrawGround();
                    Renderer3D::DrawMesh(*Quad, 0, *material, glm::scale(glm::translate(glm::mat4(1.0f), { -0.5f, 0, 0.5f }), glm::vec3(0.6f)));
                });
                EXPECT_EQ(ReadAt(-0.1f)[0] < 5, surface != MaterialSurface::SeeThrough) << int(surface);
                EXPECT_EQ(ReadAt(0.15f)[0] < 5, surface == MaterialSurface::Solid) << int(surface);
            }
        });
    }

    TEST_P(LampShadowTest, ShadowsBendWithTheirMesh)
    {
        ForEachWay([&] {
            const auto bar = Mesh::Create(PackBar(MakeBar()));
            ASSERT_TRUE(bar && bar->GetSkin());
            const auto at = [](const glm::vec3& position, float angle, float size) {
                return glm::rotate(glm::translate(glm::mat4(1.0f), position), angle, glm::vec3(0, 0, 1)) * glm::scale(glm::mat4(1.0f), glm::vec3(size));
            };
            const auto halves = Texture2D::Create(1, 2);
            const Color pixels[2] = { { 255, 255, 255, 0 }, { 255, 255, 255, 255 } }; // Nothing at the bottom
            halves->SetData(pixels, sizeof(pixels));
            MaterialData data;
            data.BaseColorTexture = AssetRegistry::Get().Add(halves);
            Lamps = { SpotAt({ 2, 0, 9 }, { 0, 0, 0 }, 30.0f, 80.0f) };
            for (const MaterialSurface surface : { MaterialSurface::Solid, MaterialSurface::Cutout })
            {
                data.Surface = surface;
                const auto look = Rough(data);
                // The bar stands at x = 0.6 and is 1 high. The light goes to the left behind it: its shadow is at
                // -0.1, and a half larger.
                const auto drawWith = [&](float bend) {
                    const glm::mat4 lower = at({ 0.6f, -0.5f, 3.0f }, 0.0f, 0.5f);
                    Draw(FlatView(), [&] {
                        DrawGround();
                        Renderer3D::DrawMesh(*bar, 0, *look, std::vector<Renderer3D::Transform>{ Renderer3D::Transform(glm::transpose(lower)),
                                                                                                 Renderer3D::Transform(glm::transpose(lower * at({ 0, 1, 0 }, bend, 1.0f))) });
                    });
                };
                drawWith(0.0f);
                EXPECT_LT(ReadAt(-0.1f, 0.4f)[0], 5);
                EXPECT_GT(ReadAt(-0.6f, 0.0f)[0], 150);
                EXPECT_EQ(ReadAt(-0.1f, -0.5f)[0] < 5, surface == MaterialSurface::Solid);
                drawWith(glm::half_pi<float>());
                EXPECT_GT(ReadAt(-0.1f, 0.4f)[0], 150);
                EXPECT_LT(ReadAt(-0.6f, 0.0f)[0], 5) << "surface " << int(surface);
                EXPECT_EQ(ReadAt(-0.1f, -0.5f)[0] < 5, surface == MaterialSurface::Solid);
            }
        });
    }

    TEST_P(LampShadowTest, EqualThingsShareADrawCall)
    {
        Lamps = { FromTheLeft() };
        Renderer3D::GetOptions().KeepLampShadows = false;
        const auto draw = [&] {
            Draw(FlatView(), [&] {
                DrawGround();
                for (int i = 0; i < 9; ++i)
                    DrawThing(*White, { -0.8f + 0.2f * i, 0.5f, 0.5f }, glm::vec3(0.1f));
            });
            return GetAll();
        };
        const auto together = draw();
        EXPECT_EQ(Renderer3D::GetStats().ShadowDrawCalls, 2u);
        Renderer3D::GetOptions().Instancing = false;
        EXPECT_EQ(draw(), together);
        EXPECT_EQ(Renderer3D::GetStats().ShadowDrawCalls, 10u);
    }

    // Any number of lamps can. If there is too little room, the brighter ones win.
    TEST_P(LampShadowTest, ManyLampsCastShadowsAtATime)
    {
        // Twenty-four lamps above a wall, each with a thing right below it. The camera sees them without perspective.
        const auto getPlace = [](int i) { return glm::vec3(-0.75f + 0.3f * (i % 6), -0.75f + 0.5f * (i / 6), 0.0f); };
        for (int i = 0; i < 24; ++i)
            Lamps.push_back(SpotAt(getPlace(i) + glm::vec3(0, 0, 1), getPlace(i), 7.0f, 1.0f + 0.05f * i));
        std::reverse(Lamps.begin(), Lamps.end()); // Their order must not matter.
        const auto count = [&] {
            Draw(FlatView(), [&] {
                DrawGround();
                for (const SceneLamp& lamp : Lamps)
                    if (lamp.OuterAngle > 0.0f)
                        DrawThing(*White, lamp.Position - glm::vec3(0, 0, 0.5f), glm::vec3(0.05f)); // Its shadow is 0.1 wide.
            });
            int dark = 0;
            for (int i = 0; i < 24; ++i) // Next to the thing, but still in its shadow
                dark += ReadAt(getPlace(i).x + 0.04f, getPlace(i).y)[0] < 50;
            return dark;
        };
        EXPECT_EQ(count(), 24);
        EXPECT_EQ(Renderer3D::GetStats().LampShadows, 24u);
        EXPECT_EQ(Renderer3D::GetStats().LampMaps, 24u);
        EXPECT_EQ(Renderer3D::GetStats().Lamps, 24u);
        Renderer3D::GetOptions().LampShadowMapSize = 256; // Room for 16 of the smallest size
        const int few = count();
        EXPECT_LE(few, 16);
        EXPECT_GE(few, 6); // Those in between fade.
        EXPECT_EQ(Renderer3D::GetStats().LampShadows, 16u);
        Renderer3D::GetOptions().LampShadowMapSize = 4096;
        for (size_t i = 0; i < Lamps.size(); ++i)
            Lamps[i].CastsShadows = i % 2 == 0;
        EXPECT_EQ(count(), 12);
        // Only so many lamps can shine at once. Those that cast shadows stay, even if all others are nearer.
        SceneLamp faint;
        faint.Position = { 0, 0, 5 };
        faint.Range = 100.0f;
        faint.Intensity = 1e-6f;
        Lamps.insert(Lamps.begin(), 200, faint);
        EXPECT_EQ(count(), 24); // No light either where the lamps without shadows were
        int lit = 0;
        for (int i = 0; i < 24; ++i) // Beside the shadow, but still in the beam
            lit += ReadAt(getPlace(i).x + 0.08f, getPlace(i).y)[0] > 100;
        EXPECT_EQ(lit, 12);
        EXPECT_EQ(Renderer3D::GetStats().Lamps, Renderer3D::MaxLamps);
        EXPECT_EQ(Renderer3D::GetStats().LampShadows, 12u);
    }

    TEST_P(LampShadowTest, TheHousingOfALampCastsNone)
    {
        ForEachWay([&] {
            Lamps = { FromTheLeft() };
            const auto draw = [&](float start) {
                Lamps[0].ShadowStart = start;
                Draw(FlatView(), [&] { DrawGround(); DrawThing(*White, Lamps[0].Position, glm::vec3(0.1f)); }); // All around the lamp
                return int(ReadAt(0.0f)[0]);
            };
            EXPECT_GT(draw(0.1f), 150);
            EXPECT_EQ(draw(0.01f), 0);
        });
    }

    TEST_P(LampShadowTest, EachShadowOnlyTakesTheLightOfItsOwnLamp)
    {
        ForEachWay([&] {
            SceneLamp left = SpotAt({ -3, 0, 3 }, { 0, 0, 0 }, 40.0f, 8.0f), right = SpotAt({ 3, 0, 3 }, { 0, 0, 0 }, 40.0f, 8.0f);
            left.Color = { 1, 0, 0 };
            right.Color = { 0, 1, 0 };
            SceneLight sun = Headlight();
            sun.Color = { 0, 0, 1 };
            sun.Direction = { 0, 1, -1 }; // Its shadow goes up.
            sun.Intensity = 0.5f;
            const auto draw = [&] { Draw(FlatView(), [&] { DrawGround(); DrawThing(*White, { 0, 0, 0.5f }, glm::vec3(0.25f)); }); };
            Lamps = { left, right };
            Sun = sun;
            draw();
            const auto isLit = [](const Color& color) { return std::array{ color[0] > 80, color[1] > 80, color[2] > 80 }; };
            EXPECT_EQ(isLit(ReadAt(0.5f)), (std::array{ false, true, true }));
            EXPECT_EQ(isLit(ReadAt(-0.5f)), (std::array{ true, false, true }));
            EXPECT_EQ(isLit(ReadAt(0.0f, 0.5f)), (std::array{ true, true, false }));
            EXPECT_EQ(isLit(ReadAt(0.0f, -0.5f)), (std::array{ true, true, true }));
            const Color both = ReadAt(0.0f, 0.5f);

            // The sun's shadow looks the same without lamps, and theirs without the sun.
            Lamps.clear();
            draw();
            EXPECT_EQ(isLit(ReadAt(0.0f, 0.5f)), (std::array{ false, false, false }));
            EXPECT_EQ(isLit(ReadAt(0.5f)), (std::array{ false, false, true }));
            Lamps = { left, right };
            Sun.Intensity = 0.0f;
            draw();
            EXPECT_EQ(isLit(ReadAt(0.5f)), (std::array{ false, true, false }));
            ExpectColor(ReadAt(0.0f, 0.5f), { both[0], both[1], 0, 255 });
        });
    }

    // Light of a lamp comes through thin skin just as sunlight does.
    TEST_P(LampShadowTest, TheMapMeasuresHowThickThingsAre)
    {
        ForEachWay([&] {
            MaterialData data;
            data.Translucency = 1.0f;
            data.TranslucencyColor = { 1.0f, 0.5f, 0.0f };
            data.TranslucencyDepth = 0.1f;
            const auto skin = Rough(data);
            const auto behind = [&](float depth, bool roof) {
                Draw(FlatView(), [&] {
                    DrawThing(*skin, { 0, 0, 0 }, { 1, 1, depth });
                    if (roof) // Between the lamp and all of it
                        DrawThing(*White, { 0, 0, -5 }, { 4, 4, 0.1f });
                });
                return ReadAt(0.0f);
            };
            std::vector<Color> byLamp, bySun;
            for (const bool lamp : { true, false })
            {
                Sun = lamp ? SceneLight{} : Headlight();
                Sun.Direction = { 0, 0, 1 };
                Sun.Intensity = lamp ? 0.0f : 1.0f;
                Sun.AmbientIntensity = 0.0f;
                Lamps.clear();
                if (lamp)
                    Lamps = { SpotAt({ 0, 0, -20 }, { 0, 0, 0 }, 10.0f, 400.0f) };
                if (lamp)
                    Lamps[0].Range = 1000.0f;
                auto& results = lamp ? byLamp : bySun;
                results = { behind(0.02f, false), behind(0.15f, false), behind(1.0f, false), behind(0.02f, true) };
            }
            EXPECT_GT(byLamp[0][0], 150);
            EXPECT_LT(byLamp[1][0], byLamp[0][0] - 20);
            EXPECT_LT(byLamp[2][0], 10);
            EXPECT_LT(byLamp[3][0], 10); // Whatever gets no light can't let any through.
            for (size_t i = 0; i < byLamp.size(); ++i)
                ExpectColor(byLamp[i], bySun[i], 5);
        });
    }

    // All kinds of surfaces show the shadows on them.
    TEST_P(LampShadowTest, EveryMaterialShowsShadows)
    {
        ForEachWay([&] {
            Lamps = { FromTheLeft() };
            for (const MaterialSurface surface : { MaterialSurface::Solid, MaterialSurface::Cutout, MaterialSurface::SeeThrough })
                for (const float skin : { 0.0f, 0.5f })
                    for (const uint32_t samples : { 1u, 4u })
                    {
                        Renderer3D::GetOptions().Samples = samples;
                        MaterialData data;
                        data.Surface = surface;
                        data.Translucency = skin;
                        data.TranslucencyDepth = 0.001f;
                        const auto ground = Rough(data);
                        Draw(FlatView(), [&] {
                            Renderer3D::DrawMesh(*Quad, 0, *ground, glm::scale(glm::mat4(1.0f), glm::vec3(20)));
                            DrawThing(*White, { -0.5f, 0, 0.5f });
                        });
                        EXPECT_LT(ReadAt(0.0f)[0], 8) << int(surface) << ", skin " << skin;
                        EXPECT_GT(ReadAt(0.0f, 0.6f)[0], 150) << int(surface) << ", skin " << skin;
                    }
        });
    }

    TEST_P(LampShadowTest, ScenesHandTheSettingsOver)
    {
        AssetRegistry& registry = AssetRegistry::Get();
        Scene scene;
        auto& sun = scene.CreateEntity("Sun").AddComponent<DirectionalLightComponent>();
        sun.Intensity = sun.AmbientIntensity = 0.0f;
        const auto add = [&](AssetID mesh, const glm::vec3& position, const glm::vec3& size) {
            Entity entity = scene.CreateEntity("Thing");
            entity.GetComponent<TransformComponent>().Position = position;
            entity.GetComponent<TransformComponent>().Scale = size;
            entity.AddComponent<MeshRendererComponent>(mesh).MaterialIDs = { registry.Add(White) };
            return entity;
        };
        add(registry.Add(Quad), { 0, 0, 0 }, glm::vec3(20));
        Entity thing = add(BuiltinAssets::Cube, { -0.5f, 0, 0.5f }, glm::vec3(0.25f));
        Entity torch = scene.CreateEntity("Torch");
        torch.GetComponent<TransformComponent>().Position = { -3, 0, 3 };
        torch.GetComponent<TransformComponent>().LookAt({ 0, 0, 0 });
        auto& lamp = torch.AddComponent<LampComponent>();
        lamp.Shape = LampShape::Spot;
        lamp.OuterAngle = 0.7f;
        lamp.Intensity = 20.0f;
        lamp.Range = 40.0f;
        const auto draw = [&] {
            EXPECT_EQ(Renderer::BeginFrame({ Target.get() }), FrameResult::Success);
            RenderPassInfo pass;
            pass.Target = Target.get();
            pass.ClearColor = true;
            SceneRenderer::Render(scene, FlatView(), pass);
            EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            return int(ReadPixel(*Target, ToPixel(0.0f), kPixels / 2)[0]);
        };
        const int lit = draw();
        EXPECT_GT(lit, 100);
        lamp.CastsShadows = true;
        EXPECT_LT(draw(), 5);
        lamp.ShadowStart = 5.0f; // Behind the cube
        EXPECT_GT(draw(), 100);
        lamp.ShadowStart = 0.1f;
        thing.GetComponent<MeshRendererComponent>().CastsShadows = false;
        EXPECT_GT(draw(), 100);
        lamp.Size = 4.0f;
        EXPECT_LT(draw(), lit - 20);
        lamp.Shape = LampShape::Point;
        lamp.Size = 0.0f;
        EXPECT_GT(draw(), 100);
        thing.GetComponent<MeshRendererComponent>().CastsShadows = true;
        EXPECT_LT(draw(), 5); // Bulbs cast them too.
    }

    // A bulb in the middle of a room, with a small thing in every direction. The camera looks from the bulb, so each thing
    // must hide exactly its own shadow. Along the edges between two maps, there is no line.
    TEST_P(LampShadowTest, BulbsCastShadowsInEveryDirection)
    {
        ForEachWay([&] {
            if (!IsAllAround)
                return;
            Renderer3D::GetOptions().LampShadowDetail = 8.0f; // As in a picture that is 1000 pixels high
            SceneLamp bulb;
            bulb.Range = 40.0f;
            bulb.Intensity = 30.0f;
            const auto wall = Rough([] { MaterialData data; data.TwoSided = true; return data; }());
            std::vector<glm::vec3> ways;
            for (int x = -1; x <= 1; ++x)
                for (int y = -1; y <= 1; ++y)
                    for (int z = -1; z <= 1; ++z)
                        if (x || y || z)
                            ways.push_back(glm::normalize(glm::vec3(x, y, z)));
            for (const glm::vec3& ahead : { glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, 0, -1), glm::vec3(0.01f, 1, 0), glm::vec3(0.01f, -1, 0), glm::vec3(1, 1, 1), glm::vec3(1, -1, 0) })
            {
                const glm::vec3 beside = 0.5f * glm::normalize(glm::cross(ahead, glm::vec3(0.3f, 0.5f, 0.8f))); // From the bulb to the camera
                const SceneView view{ glm::lookAt(beside, beside + ahead, glm::vec3(0, 1, 0)), PerspectiveProjection(glm::radians(90.0f), 1.0f, 0.1f) };
                std::vector<Color> pictures[3];
                for (const int round : { 0, 1, 2 }) // Without shadows, with them in an empty room, and with things in it
                {
                    bulb.CastsShadows = round > 0;
                    Lamps = { bulb };
                    Draw(view, [&] {
                        // The room is a box seen from inside, turned so that no wall is square to a map.
                        Renderer3D::DrawMesh(*Cube, 0, *wall, glm::scale(glm::rotate(glm::mat4(1.0f), 0.4f, glm::normalize(glm::vec3(1, 2, 3))), glm::vec3(8.0f)));
                        if (round == 2)
                            for (const glm::vec3& way : ways)
                                DrawThing(*White, way * 2.0f, glm::vec3(0.12f));
                    });
                    pictures[round] = GetAll();
                }
                int wrong = 0, dark = 0, inShadow = 0, striped = 0;
                const glm::mat4 toWorld = glm::inverse(view.GetViewProjection());
                for (int y = 0; y < kPixels; ++y)
                    for (int x = 0; x < kPixels; ++x)
                    {
                        const size_t i = static_cast<size_t>(y) * kPixels + x;
                        // Where on the wall this pixel looks. The bulb sees the thing in front of it or not.
                        const glm::vec4 far = toWorld * glm::vec4((glm::vec2(x, y) + 0.5f) / float(kPixels) * 2.0f - 1.0f, 0.02f, 1.0f);
                        const glm::vec3 ray = glm::normalize(glm::vec3(far) / far.w - beside);
                        const glm::mat3 turn = glm::transpose(glm::mat3(glm::rotate(glm::mat4(1.0f), 0.4f, glm::normalize(glm::vec3(1, 2, 3)))));
                        const glm::vec3 from = turn * beside, along = turn * ray, steps = (glm::sign(along) * 4.0f - from) / along;
                        const glm::vec3 place = beside + ray * std::min({ steps.x, steps.y, steps.z });
                        // Right in a corner of the room, each wall is a little in the way of the light for the other one.
                        const glm::vec3 inRoom = glm::abs(turn * place);
                        if (inRoom.x + inRoom.y + inRoom.z - std::max({ inRoom.x, inRoom.y, inRoom.z }) - std::min({ inRoom.x, inRoom.y, inRoom.z }) > 3.9f)
                            continue;
                        striped += std::abs(pictures[1][i][0] - pictures[0][i][0]) > 3;
                        bool isThing = false, isDeep = false, isNear = false;
                        for (const glm::vec3& way : ways)
                        {
                            const glm::vec3 center = way * 2.0f;
                            const float toRay = glm::length(glm::cross(center - beside, ray));
                            isThing |= toRay < 0.13f && glm::dot(center - beside, ray) > 0.0f;
                            const glm::vec3 light = glm::normalize(place);
                            const float toLight = glm::dot(light, way) > 0.0f ? glm::length(glm::cross(center, light)) : 9.0f;
                            isDeep |= toLight < 0.04f;
                            isNear |= toLight < 0.13f;
                        }
                        if (isThing)
                            continue;
                        inShadow += isDeep;
                        dark += isDeep && pictures[2][i][0] < 12;
                        wrong += !isNear && std::abs(pictures[2][i][0] - pictures[0][i][0]) > 3;
                    }
                // Maps are finer than this picture. The edges of rays are as wide as one of its pixels.
                const bool isFine = Renderer3D::GetOptions().Bulbs != BulbShadows::Rays;
                EXPECT_LE(striped, isFine ? 0 : 2) << "looking to " << ahead.x << ", " << ahead.y << ", " << ahead.z;
                EXPECT_LE(wrong, isFine ? 0 : 12) << "looking to " << ahead.x << ", " << ahead.y << ", " << ahead.z;
                EXPECT_GT(inShadow, 10);
                EXPECT_GE(dark, isFine ? inShadow : inShadow * 4 / 5) << "looking to " << ahead.x << ", " << ahead.y << ", " << ahead.z;
            }
        });
    }

    // Something that is only a little farther away than where shadows start, turned so that its sides are where a map has
    // its corners. It has no holes there.
    TEST_P(LampShadowTest, NoLightGetsThroughAHousingCloseToABulb)
    {
        ForEachWay([&] {
            if (!IsAllAround)
                return;
            SceneLamp bulb;
            bulb.Range = 40.0f;
            bulb.Intensity = 300.0f;
            bulb.CastsShadows = true;
            bulb.ShadowStart = 0.2f;
            const auto material = Rough([] { MaterialData data; data.TwoSided = true; return data; }());
            const glm::mat4 turn = glm::rotate(glm::rotate(glm::mat4(1.0f), 0.6155f, glm::vec3(1, 0, 0)), 0.7854f, glm::vec3(0, 0, 1));
            for (const float size : { 0.0f, 0.1f })
                for (const glm::vec3& ahead : { glm::vec3(1, 0.1f, 0), glm::vec3(-1, 0.1f, 0), glm::vec3(0.1f, 1, 0), glm::vec3(0.1f, -1, 0) })
                {
                    bulb.Size = size;
                    Lamps = { bulb };
                    const glm::vec3 eye = -ahead * 6.0f;
                    const auto draw = [&](bool hasHousing) {
                        Draw({ glm::lookAt(eye, eye + ahead, glm::vec3(0, 1, 0)), PerspectiveProjection(glm::radians(100.0f), 1.0f, 0.1f) }, [&] {
                            Renderer3D::DrawMesh(*Cube, 0, *material, glm::scale(glm::mat4(1.0f), glm::vec3(16.0f)));
                            if (hasHousing)
                                Renderer3D::DrawMesh(*Cube, 0, *material, glm::scale(turn, glm::vec3(0.44f)));
                        });
                        int brightest = 0;
                        for (const Color& color : GetAll())
                            brightest = std::max<int>(brightest, color[0]);
                        return brightest;
                    };
                    EXPECT_GT(draw(false), 200);
                    EXPECT_LE(draw(true), 2) << "looking to " << ahead.x << ", " << ahead.y << ", " << ahead.z << ", size " << size;
                }
        });
    }

    // The same place with each of them: only edges may differ. A long wall right next to a bulb is what bent maps find hard,
    // and a cloth full of holes what rays do.
    TEST_P(LampShadowTest, AllWaysShowTheSame)
    {
        const auto checks = Texture2D::Create(8, 8);
        std::vector<Color> pixels;
        for (int i = 0; i < 64; ++i)
            pixels.push_back({ 255, 255, 255, static_cast<unsigned char>((i % 8 / 2 + i / 8 / 2) % 2 ? 255 : 0) });
        checks->SetData(pixels.data(), static_cast<uint32_t>(pixels.size() * sizeof(Color)));
        MaterialData look;
        look.Surface = MaterialSurface::Cutout;
        look.TwoSided = true;
        look.BaseColorTexture = AssetRegistry::Get().Add(checks);
        const auto cloth = Rough(look);
        const auto bar = Mesh::Create(PackBar(MakeBar()));
        for (const float size : { 0.0f, 0.3f })
        {
            std::vector<Color> first;
            for (const BulbShadows way : { BulbShadows::SixPictures, BulbShadows::TwoBowls, BulbShadows::Rays })
            {
                if (!Renderer3D::Supports(way))
                    continue;
                Renderer3D::GetOptions() = {};
                Renderer3D::GetOptions().Bulbs = way;
                Renderer3D::GetOptions().LampShadowDetail = 8.0f;
                Renderer3D::GetOptions().LampShadowRays = 32;
                SceneLamp bulb = SpotAt({ 0, 1.2f, 0 }, { 0, 0, -1 }, 75.0f, 12.0f);
                bulb.OuterAngle = 0.0f;
                bulb.Size = size;
                Lamps = { bulb };
                Draw({ glm::lookAt(glm::vec3(0, 6, 3), glm::vec3(0, 0, 0), glm::vec3(0, 1, 0)), PerspectiveProjection(glm::radians(60.0f), 1.0f, 0.1f) }, [&] {
                    const auto put = [&](const Material& material, const glm::vec3& place, const glm::vec3& extent) {
                        Renderer3D::DrawMesh(*Cube, 0, const_cast<Material&>(material), glm::scale(glm::translate(glm::mat4(1.0f), place), extent));
                    };
                    put(*White, { 0, -0.5f, 0 }, { 20, 1, 20 });
                    put(*White, { 0, 0.5f, -0.35f }, { 20, 1, 0.1f });
                    put(*White, { 0.7f, 0.3f, 0.6f }, glm::vec3(0.4f));
                    put(*cloth, { -0.8f, 0.6f, 0.6f }, { 1.0f, 0.02f, 1.0f });
                    const glm::mat4 lower = glm::scale(glm::translate(glm::mat4(1.0f), { 1.6f, 0.0f, 0.2f }), glm::vec3(0.4f));
                    const glm::mat4 upper = lower * glm::rotate(glm::translate(glm::mat4(1.0f), { 0, 1, 0 }), 0.6f, glm::vec3(0, 0, 1));
                    Renderer3D::DrawMesh(*bar, 0, *White, std::vector<Renderer3D::Transform>{ Renderer3D::Transform(glm::transpose(lower)), Renderer3D::Transform(glm::transpose(upper)) });
                });
                const auto picture = GetAll();
                if (first.empty())
                {
                    first = picture;
                    const auto isDark = [](const Color& color) { return color[0] < 40; };
                    EXPECT_GT(std::count_if(first.begin(), first.end(), isDark), kPixels * kPixels / 30);
                    continue;
                }
                int different = 0;
                for (size_t i = 0; i < picture.size(); ++i)
                    different += std::abs(picture[i][0] - first[i][0]) > 60;
                // Here, a pixel is 5 cm wide, and rays start half of that above the ground.
                EXPECT_LT(different, kPixels * kPixels / (way == BulbShadows::Rays ? 20 : 50)) << "way " << int(way) << ", size " << size;
            }
        }
    }

    // A bulb in a closed box lights nothing outside, not even along the edges between two maps.
    TEST_P(LampShadowTest, NoLightGetsOutOfAClosedBox)
    {
        ForEachWay([&] {
            SceneLamp bulb = SpotAt({ 0.3f, 0.2f, 0.4f }, { 0, 0, -1 }, 75.0f, 300.0f);
            const auto material = Rough([] { MaterialData data; data.TwoSided = true; return data; }());
            for (const float size : { 0.0f, 0.4f })
                for (const glm::vec3& ahead : { glm::vec3(1, 0.1f, 0), glm::vec3(-1, 0.1f, 0), glm::vec3(0, 0.1f, 1), glm::vec3(0, 0.1f, -1), glm::vec3(0.1f, 1, 0), glm::vec3(0.1f, -1, 0) })
                {
                    bulb.Size = size;
                    Lamps = { bulb };
                    const glm::vec3 eye = -ahead * 6.0f;
                    const auto draw = [&](bool closed) {
                        Draw({ glm::lookAt(eye, eye + ahead, glm::vec3(0, 1, 0)), PerspectiveProjection(glm::radians(100.0f), 1.0f, 0.1f) }, [&] {
                            Renderer3D::DrawMesh(*Cube, 0, *material, glm::scale(glm::mat4(1.0f), glm::vec3(16.0f)));
                            if (closed)
                                Renderer3D::DrawMesh(*Cube, 0, *material, glm::scale(glm::mat4(1.0f), glm::vec3(3.0f)));
                        });
                        int brightest = 0;
                        for (const Color& color : GetAll())
                            brightest = std::max<int>(brightest, color[0]);
                        return brightest;
                    };
                    if (IsAllAround)
                        EXPECT_GT(draw(false), 200);
                    EXPECT_LE(draw(true), 2) << "looking to " << ahead.x << ", " << ahead.y << ", " << ahead.z << ", size " << size;
                }
        });
    }

    // Behind an edge, the shadow of a large lamp gets softer with the distance. That of a tiny one doesn't.
    TEST_P(LampShadowTest, LargeLampsCastSoftShadows)
    {
        ForEachWay([&] {
            Renderer3D::GetOptions().LampShadowDetail = 2.0f; // As in a picture that is 1000 pixels high
            Renderer3D::GetOptions().LampShadowRays = 16;     // This is about how wide edges are, not how grainy.
            constexpr float zoom = 4.0f;                      // The widest of them is 12 cm.
            SceneView view = FlatView();
            view.Projection = glm::scale(glm::mat4(1.0f), { zoom, zoom, 1.0f }) * view.Projection;
            Lamps = { SpotAt({ 0, 0, 6 }, { 0, 0, 0 }, 40.0f, 25.0f) };
            // How wide the strip is in which the light of the lamp is partly hidden, on the ground behind an edge that is so high
            const auto measure = [&](float size, float height) {
                Lamps[0].Size = size;
                Draw(view, [&] { DrawGround(); DrawThing(*White, { 5.0f, 0, height }, { 10.0f, 20.0f, 0.02f }); });
                const int full = ReadAt(-0.9f)[0];
                EXPECT_GT(full, 150);
                int between = 0;
                for (int y = 32; y < 96; ++y) // On average, because every pixel looks at other points
                    for (int x = 0; x < ToPixel(-0.01f); ++x)
                    {
                        const int now = Picture->At<Color>(x, y)[0];
                        between += now < full * 0.985f && now > full * 0.03f;
                    }
                return between / 64.0f * 2.0f / kPixels / zoom;
            };
            // Six metres from a lamp of 0.6 that is hidden 1 m above the ground: 0.6 * 1 / 5. The edge itself hides the
            // darker half of it, and at its lighter end so little is missing that it doesn't count.
            const float low = measure(0.6f, 0.25f), high = measure(0.6f, 1.0f), larger = measure(1.2f, 1.0f), tiny = measure(0.0f, 1.0f);
            EXPECT_LT(tiny, 0.04f);
            EXPECT_GT(high, low * 2.0f);
            EXPECT_GT(high, 0.015f);
            EXPECT_LT(high, 0.07f);
            EXPECT_GT(larger, high * 1.4f);
            Renderer3D::GetOptions().SoftLampShadows = false;
            EXPECT_NEAR(measure(1.2f, 1.0f), tiny, 0.01f);
        });
    }

    // Where one lamp is much brighter, the shadows of the others may be sharp, because nobody sees them. But a bright lamp
    // that can't be seen from there outshines nothing.
    TEST_P(LampShadowTest, ABrightLampBehindAWallChangesNoOtherShadow)
    {
        ForEachWay([&] {
            Renderer3D::GetOptions().LampShadowDetail = 8.0f;
            SceneLamp weak = SpotAt({ 0, 0, 6 }, { 0, 0, 0 }, 40.0f, 15.0f), bright = SpotAt({ 6, 0, 6 }, { 0, 0, 0 }, 40.0f, 0.0f);
            weak.Size = 1.2f;
            const auto draw = [&](float strength) {
                bright.Intensity = strength;
                Lamps = { weak, bright };
                Draw(FlatView(), [&] {
                    DrawGround();
                    DrawThing(*White, { 5.0f, 0, 1.0f }, { 10.0f, 20.0f, 0.02f });
                    DrawThing(*White, { 4.0f, 0, 4.0f }, glm::vec3(2.0f)); // The wall
                });
                return GetAll();
            };
            const auto alone = draw(0.0f), both = draw(5000.0f);
            int largest = 0;
            for (size_t i = 0; i < alone.size(); ++i)
                largest = std::max(largest, std::abs(int(alone[i][0]) - int(both[i][0])));
            EXPECT_GT(alone[kPixels * 64 + 8][0], 100);
            EXPECT_LE(largest, 2);
        });
    }

    // Whatever changes, a map that was kept never shows how it was before.
    TEST_P(LampShadowTest, KeptMapsAreNeverOld)
    {
        const auto bar = Mesh::Create(PackBar(MakeBar()));
        const auto halves = Texture2D::Create(2, 1);
        const Color pixels[] = { { 255, 255, 255, 255 }, { 255, 255, 255, 0 } };
        halves->SetData(pixels, sizeof(pixels));
        MaterialData data;
        data.Surface = MaterialSurface::Cutout;
        data.TwoSided = true;
        data.BaseColorTexture = AssetRegistry::Get().Add(halves);
        const auto holes = Rough(data);
        ForEachWay([&] {
            Lamps = { FromTheLeft(), SpotAt({ 3, 1, 4 }, { 0, 0, 0 }, 40.0f, 10.0f) };
            glm::vec3 thing(-0.5f, 0, 0.5f);
            float bend = 0.0f;
            bool hasThing = true;
            const auto draw = [&](bool keeps) {
                Renderer3D::GetOptions().KeepLampShadows = keeps;
                Draw(FlatView(), [&] {
                    DrawGround();
                    if (hasThing)
                        DrawThing(*White, thing);
                    Renderer3D::DrawMesh(*Quad, 0, *holes, glm::scale(glm::translate(glm::mat4(1.0f), { 0.3f, 0.5f, 0.5f }), glm::vec3(0.5f)));
                    const glm::mat4 lower = glm::scale(glm::translate(glm::mat4(1.0f), { 0.4f, -0.8f, 0.5f }), glm::vec3(0.3f));
                    const glm::mat4 upper = lower * glm::rotate(glm::translate(glm::mat4(1.0f), { 0, 1, 0 }), bend, glm::vec3(0, 0, 1));
                    Renderer3D::DrawMesh(*bar, 0, *White, std::vector<Renderer3D::Transform>{ Renderer3D::Transform(glm::transpose(lower)), Renderer3D::Transform(glm::transpose(upper)) });
                });
                return GetAll();
            };
            const std::vector<std::pair<const char*, std::function<void()>>> changes = {
                { "nothing", [] {} },
                { "a thing moves", [&] { thing.y = 0.3f; } },
                { "a mesh bends", [&] { bend = 1.0f; } },
                { "a texture is another one", [&] { data.TexCoordOffset.x = 0.5f; holes->SetData(data); } },
                { "a lamp moves", [&] { Lamps[0].Position.y = 0.5f; } },
                { "a lamp turns", [&] { Lamps[1].Direction.x -= 0.4f; } },
                { "the housing is larger", [&] { Lamps[0].ShadowStart = 3.6f; } },
                { "a thing is gone", [&] { hasThing = false; } },
                { "it is back", [&] { hasThing = true; Lamps[0].ShadowStart = 0.1f; } },
                { "the lamps change places", [&] { std::swap(Lamps[0], Lamps[1]); } },
                { "one goes out", [&] { Lamps[0].Intensity = 0.0f; } },
                { "it shines again", [&] { Lamps[0].Intensity = 15.0f; } },
                { "a smaller image", [&] { Renderer3D::GetOptions().LampShadowMapSize = 1024; } },
            };
            for (const auto& [name, change] : changes)
            {
                change();
                draw(true);
                const auto kept = draw(true);
                const bool hasMaps = Renderer3D::GetOptions().Bulbs != BulbShadows::Rays;
                EXPECT_EQ(Renderer3D::GetStats().LampMapsDrawn, 0u) << name << ": the second picture is the same.";
                EXPECT_EQ(Renderer3D::GetStats().LampMaps > 0, hasMaps);
                EXPECT_EQ(kept, draw(false)) << name;
                EXPECT_EQ(Renderer3D::GetStats().LampMapsDrawn > 0, hasMaps);
            }
            data.TexCoordOffset.x = 0.0f;
            holes->SetData(data);
        });
    }

    INSTANTIATE_TEST_SUITE_P(Backends, LampShadowTest, ::testing::ValuesIn(Backends()), BackendName);

}
