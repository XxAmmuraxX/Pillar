// Motions as assets: how exact they are, how small, and their files.
#include <gtest/gtest.h>

#include "BendingBar.h"
#include "../Assets/AssetTestFolder.h"
#include "Pillar/Assets/MotionFile.h"

#include <random>

using namespace Pillar;
using namespace MotionTests;

namespace {

    glm::quat AnyTurn(std::mt19937& random)
    {
        std::normal_distribution<float> number;
        return glm::normalize(glm::quat(number(random), number(random), number(random), number(random)));
    }

    // Three bones: one that does everything, one that only turns, and one that stays as it is.
    MotionSource MakeSource(uint32_t frames = 40)
    {
        MotionSource source;
        source.FrameCount = frames;
        source.FramesPerSecond = 20.0f;
        source.MoveSpeed = 1.25f;
        source.Bones = { { "Hips", {}, {}, {} }, { "Arm", {}, {}, {} }, { "Still", { { 1, 2, 3 } }, { glm::quat(0.6f, 0, 0.8f, 0) }, {} } };
        for (uint32_t i = 0; i < frames; ++i)
        {
            const float t = i / 20.0f;
            source.Bones[0].Positions.push_back({ std::sin(t), 1.0f + 0.1f * std::cos(3 * t), -1.5f * t });
            source.Bones[0].Rotations.push_back(glm::angleAxis(0.3f * std::sin(2 * t), glm::vec3(0, 1, 0)));
            source.Bones[0].Scales.push_back(glm::vec3(1.0f + 0.2f * t));
            source.Bones[1].Rotations.push_back(glm::angleAxis(2.0f * t, glm::normalize(glm::vec3(1, 2, 3))) * (i % 2 ? 1.0f : -1.0f)); // The same turn either way
        }
        return source;
    }

}

TEST(MotionTests, TurnsIn48BitsAreExactEnough)
{
    std::mt19937 random(4);
    float worst = 0.0f;
    for (int i = 0; i < 200000; ++i)
    {
        const glm::quat turn = i == 0 ? glm::quat(1, 0, 0, 0) : AnyTurn(random);
        uint16_t packed[3];
        PackRotation(turn, packed);
        const glm::quat back = UnpackRotation(packed);
        ASSERT_NEAR(glm::length(back), 1.0f, 1e-4f);
        worst = std::max(worst, AngleBetween(turn, back));
    }
    EXPECT_LT(glm::degrees(worst), 0.01f);
}

TEST(MotionTests, SamplesHitTheFramesAndGoStraightInBetween)
{
    const MotionSource source = MakeSource();
    const auto motion = Motion::Create(source);
    ASSERT_TRUE(motion);
    EXPECT_FLOAT_EQ(motion->GetDuration(), 39 / 20.0f);
    EXPECT_FLOAT_EQ(motion->GetMoveSpeed(), 1.25f);
    TransformComponent pose[3];
    for (uint32_t i = 0; i < source.FrameCount; ++i)
    {
        motion->Sample(i / 20.0f, pose);
        EXPECT_LT(glm::distance(pose[0].Position, source.Bones[0].Positions[i]), 1e-4f);
        EXPECT_LT(AngleBetween(pose[0].Rotation, source.Bones[0].Rotations[i]), 3e-4f);
        EXPECT_LT(glm::distance(pose[0].Scale, source.Bones[0].Scales[i]), 1e-4f);
        EXPECT_LT(AngleBetween(pose[1].Rotation, source.Bones[1].Rotations[i]), 3e-4f);
        EXPECT_EQ(pose[2].Position, glm::vec3(1, 2, 3));
        if (i + 1 == source.FrameCount)
            break;
        motion->Sample((i + 0.3f) / 20.0f, pose);
        EXPECT_LT(glm::distance(pose[0].Position, glm::mix(source.Bones[0].Positions[i], source.Bones[0].Positions[i + 1], 0.3f)), 1e-4f);
        EXPECT_LT(AngleBetween(pose[1].Rotation, glm::slerp(source.Bones[1].Rotations[i], source.Bones[1].Rotations[i + 1], 0.3f)), 4e-4f);
    }
    TransformComponent end[3];
    motion->Sample(1000.0f, end);
    motion->Sample(motion->GetDuration(), pose);
    EXPECT_EQ(end[0], pose[0]);
    motion->Sample(-5.0f, end);
    motion->Sample(NAN, pose);
    EXPECT_EQ(end[0], pose[0]);
}

TEST(MotionTests, WhatAMotionDoesNotSayStaysAsItIs)
{
    const auto motion = Motion::Create(MakeSource());
    TransformComponent pose[2];
    pose[0].Position = pose[1].Position = { 7, 8, 9 };
    pose[1].Scale = glm::vec3(4.0f);
    const uint16_t places[] = { Motion::Nowhere, 1, 0 };
    motion->Sample(0.5f, pose, places);
    EXPECT_EQ(pose[0].Position, glm::vec3(1, 2, 3)); // The third bone
    EXPECT_EQ(pose[1].Position, glm::vec3(7, 8, 9)); // The second one only turns.
    EXPECT_EQ(pose[1].Scale, glm::vec3(4.0f));
    EXPECT_NE(pose[1].Rotation, glm::quat(1, 0, 0, 0));
}

TEST(MotionTests, WhatNeverChangesIsStoredOnce)
{
    MotionSource source = MakeSource(1000);
    const size_t before = Motion::Create(source)->GetSize();
    for (int i = 0; i < 20; ++i)
        source.Bones.push_back({ "Still " + std::to_string(i), std::vector<glm::vec3>(1000, { 1, 2, 3 }), std::vector<glm::quat>(1000, glm::quat(0.6f, 0.8f, 0, 0)), {} });
    const auto motion = Motion::Create(source);
    EXPECT_LT(motion->GetSize(), before + 20 * 150);
    EXPECT_NEAR(double(before), 1000 * 4 * 6, 700); // 6 bytes for each of the four things that move
}

TEST(MotionTests, WhatDoesNotFitIsRefused)
{
    const auto isRefused = [](const std::function<void(MotionSource&)>& change) {
        MotionSource source = MakeSource();
        change(source);
        return !Motion::Create(source);
    };
    EXPECT_FALSE(isRefused([](MotionSource&) {}));
    EXPECT_TRUE(isRefused([](MotionSource& source) { source.Bones[0].Positions.pop_back(); }));
    EXPECT_TRUE(isRefused([](MotionSource& source) { source.Bones[1].Name = "Hips"; }));
    EXPECT_TRUE(isRefused([](MotionSource& source) { source.Bones[0].Positions[7].y = NAN; }));
    EXPECT_TRUE(isRefused([](MotionSource& source) { source.Bones[1].Rotations[7] = glm::quat(0, 0, 0, 0); }));
    EXPECT_TRUE(isRefused([](MotionSource& source) { source.FrameCount = 0; }));
    EXPECT_TRUE(isRefused([](MotionSource& source) { source.FramesPerSecond = 0.0f; }));
}

class MotionFileTests : public AssetTests::AssetFolderTest {};

TEST_F(MotionFileTests, FilesHoldTheMotionExactly)
{
    const auto motion = Motion::Create(MakeSource());
    ASSERT_TRUE(MotionFile::Save(File("a.motion"), *motion));
    const auto loaded = MotionFile::Load(File("a.motion"));
    ASSERT_TRUE(loaded);
    EXPECT_EQ(MotionFile::Serialize(*loaded), MotionFile::Serialize(*motion));
    EXPECT_EQ(loaded->GetTravellingBone(), 0);
    EXPECT_EQ(loaded->GetTravel(), motion->GetTravel());
    EXPECT_NEAR(loaded->GetTravel().z, -1.5f * 39 / 20, 1e-3f);
    EXPECT_FALSE(loaded->GetBones()[1].HasPosition);
    EXPECT_TRUE(loaded->GetBones()[2].HasPosition);
    TransformComponent a[3], b[3];
    motion->Sample(0.77f, a);
    loaded->Sample(0.77f, b);
    EXPECT_TRUE(std::equal(a, a + 3, b));
    EXPECT_EQ(Log.CountProblems(), 0);
}

TEST_F(MotionFileTests, DamagedFilesAreRefused)
{
    const auto file = MotionFile::Serialize(*Motion::Create(MakeSource()));
    const auto isRefused = [&](std::vector<uint8_t> bytes) {
        Write("b.motion", std::string(bytes.begin(), bytes.end()));
        return !MotionFile::Load(File("b.motion"));
    };
    EXPECT_FALSE(isRefused(file));
    for (const size_t length : { size_t(0), size_t(10), size_t(47), size_t(60), file.size() - 1 })
        EXPECT_TRUE(isRefused({ file.begin(), file.begin() + length })) << length;
    for (size_t i = 0; i < file.size(); i += 37)
    {
        auto changed = file;
        changed[i] ^= 0x10;
        EXPECT_TRUE(isRefused(changed)) << i;
    }
    auto newer = file;
    newer[4] = 2;
    EXPECT_TRUE(isRefused(newer));
    EXPECT_EQ(Log.Count("newer version"), 1);
    EXPECT_FALSE(MotionFile::Load(File("missing.motion")));
}
