// What AnimatorComponent and FeetComponent do to the bones of a character.
#include <gtest/gtest.h>

#include "BendingBar.h"
#include "../Assets/AssetTestFolder.h"
#include "Pillar/ECS/Components.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneSerializer.h"
#include "Pillar/ECS/Systems/MotionSystem.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"

#include <random>

using namespace Pillar;
using namespace MotionTests;

namespace {

    constexpr float kStep = 1.0f / 60.0f;

    // Turns one bone around Z from one angle to another.
    std::shared_ptr<const Motion> Turning(const std::string& bone, float from, float to, float seconds = 1.0f, const glm::vec3& travel = glm::vec3(0.0f))
    {
        MotionSource source;
        source.FrameCount = 61;
        source.FramesPerSecond = 60.0f / seconds;
        MotionSource::Bone turning{ bone, {}, {}, {} };
        for (uint32_t i = 0; i < source.FrameCount; ++i)
        {
            const float share = i / 60.0f;
            turning.Rotations.push_back(glm::angleAxis(glm::mix(from, to, share), glm::vec3(0, 0, 1)));
            if (travel != glm::vec3(0.0f))
                turning.Positions.push_back(glm::vec3(0.0f, 1.0f, 0.0f) + travel * share * share); // Faster and faster
        }
        source.Bones.push_back(turning);
        return Motion::Create(source);
    }

    class MotionSystemTest : public AssetTests::AssetFolderTest
    {
    protected:
        Scene World;

        // Person > Hips > (Spine > (Arm > Hand), Leg)
        Entity MakePerson(Scene& scene, const glm::vec3& place = glm::vec3(0.0f))
        {
            Entity person = scene.CreateEntity("Person");
            person.GetComponent<TransformComponent>().Position = place;
            person.AddComponent<AnimatorComponent>();
            const auto add = [&](const char* name, Entity parent, const glm::vec3& position) {
                Entity bone = scene.CreateEntity(name);
                bone.GetComponent<TransformComponent>().Position = position;
                bone.SetParent(parent, false);
                return bone;
            };
            Entity hips = add("Hips", person, { 0, 1, 0 });
            Entity spine = add("Spine", hips, { 0, 0.3f, 0 });
            Entity arm = add("Arm", spine, { 0.2f, 0.3f, 0 });
            add("Hand", arm, { 0.5f, 0, 0 });
            add("Leg", hips, { 0, -0.1f, 0 });
            return person;
        }

        static Entity Find(Scene& scene, Entity top, const std::string& name)
        {
            for (Entity entity : scene.GetEntityAndDescendants(top))
                if (entity.GetComponent<TagComponent>().Tag == name)
                    return entity;
            return {};
        }
        static float Angle(Scene& scene, Entity person, const std::string& bone) { return Find(scene, person, bone).GetComponent<TransformComponent>().GetRotationZ(); }
        float Angle(Entity person, const std::string& bone) { return Angle(World, person, bone); }
        void Wait(float seconds)
        {
            for (int i = 0; i < static_cast<int>(std::round(seconds / kStep)); ++i)
                MotionSystem::Update(World, kStep);
        }
    };

    TEST_F(MotionSystemTest, PlaysAndLoops)
    {
        Entity person = MakePerson(World);
        auto& animator = person.GetComponent<AnimatorComponent>();
        animator.MotionID = Registry.Add(Turning("Arm", 0.0f, 1.0f));
        Wait(0.5f);
        EXPECT_NEAR(Angle(person, "Arm"), 0.5f, 1e-3f);
        EXPECT_NEAR(MotionSystem::GetTime(World, person), 0.5f, 1e-4f);
        Wait(0.75f);
        EXPECT_NEAR(Angle(person, "Arm"), 0.25f, 1e-3f);
        animator.Speed = -2.0f;
        Wait(0.5f);
        EXPECT_NEAR(Angle(person, "Arm"), 0.25f, 1e-3f); // Once around backwards
        animator.IsPlaying = false;
        Wait(0.5f);
        EXPECT_NEAR(Angle(person, "Arm"), 0.25f, 1e-3f);
        animator.IsPlaying = true;
        animator.Speed = 1.0f;
        animator.Loops = false;
        Wait(2.0f);
        EXPECT_NEAR(Angle(person, "Arm"), 1.0f, 1e-3f);
        EXPECT_TRUE(MotionSystem::HasEnded(World, person));
        EXPECT_EQ(Angle(person, "Spine"), 0.0f);
        EXPECT_EQ(MotionSystem::GetBones(World, person), std::vector<entt::entity>{ Find(World, person, "Arm") });
    }

    TEST_F(MotionSystemTest, FadesNeverJump)
    {
        Entity person = MakePerson(World);
        auto& animator = person.GetComponent<AnimatorComponent>();
        const AssetID swing = Registry.Add(Turning("Arm", 0.0f, 1.5f)), other = Registry.Add(Turning("Arm", -1.0f, -1.0f)), third = Registry.Add(Turning("Hand", 0.0f, 1.0f));
        animator.Play(swing);
        animator.FadeTime = 0.4f;
        Wait(0.5f);
        const float speed = 1.5f * kStep; // Per step
        float last = Angle(person, "Arm");
        const auto check = [&](float seconds) {
            for (int i = 0; i < static_cast<int>(std::round(seconds / kStep)); ++i)
            {
                MotionSystem::Update(World, kStep);
                const float now = Angle(person, "Arm");
                EXPECT_LT(std::abs(now - last), 0.18f);
                last = now;
            }
        };
        animator.Play(other);
        MotionSystem::Update(World, kStep);
        EXPECT_NEAR(Angle(person, "Arm"), last, 0.01f); // Slowly at first
        last = Angle(person, "Arm");
        check(0.2f);
        EXPECT_LT(last, 0.3f);
        EXPECT_GT(last, -0.6f);
        animator.Play(swing); // Changes its mind halfway
        check(0.1f);
        animator.Play(third); // Which says nothing about this bone, so that one goes back to how it lay.
        check(0.5f);
        EXPECT_NEAR(last, 0.0f, 1e-4f);
        animator.Play(other);
        Wait(0.4f);
        EXPECT_NEAR(Angle(person, "Arm"), -1.0f, 1e-3f); // Done when it should be

        animator.FadeTime = 0.0f;
        animator.Play(swing);
        MotionSystem::Update(World, kStep);
        EXPECT_NEAR(Angle(person, "Arm"), speed, 1e-3f);
    }

    TEST_F(MotionSystemTest, SpeedMixesMotionsInStep)
    {
        Entity person = MakePerson(World);
        auto& animator = person.GetComponent<AnimatorComponent>();
        // Walking takes twice as long for a round as running. The arm shows how much of the round is done.
        animator.BySpeed = { { Registry.Add(Turning("Spine", 0.5f, 0.5f, 3.0f)), 0.0f }, { Registry.Add(Turning("Arm", 0.0f, 1.0f, 2.0f)), 1.0f },
                             { Registry.Add(Turning("Arm", 0.0f, 1.0f, 1.0f)), 4.0f } };
        Wait(1.0f);
        EXPECT_NEAR(Angle(person, "Spine"), 0.5f, 1e-3f);
        EXPECT_NEAR(Angle(person, "Arm"), 0.0f, 1e-3f);
        animator.MoveSpeed = 0.5f; // Steps 0.7 times as long and 0.7 times as often as walking
        Wait(1.0f);
        const float share = std::sqrt(0.5f);
        EXPECT_NEAR(Angle(person, "Spine"), 0.5f * (1.0f - share), 1e-3f);
        EXPECT_NEAR(Angle(person, "Arm"), share * share * 0.5f, 5e-3f);
        animator.MoveSpeed = 1.0f;
        Wait(0.5f);
        EXPECT_NEAR(Angle(person, "Arm"), share * 0.5f + 0.25f, 1e-3f);
        // Between walking (2 metres a round) and running (4 metres a round), rounds are 3 metres.
        animator.MoveSpeed = 2.5f;
        Wait(1.2f);
        EXPECT_NEAR(Angle(person, "Arm"), share * 0.5f + 0.25f, 1e-2f);
        animator.MoveSpeed = -1.0f; // Backwards
        Wait(0.5f);
        EXPECT_NEAR(Angle(person, "Arm"), share * 0.5f, 1e-2f);
    }

    TEST_F(MotionSystemTest, CrowdsNeedNotMarchInStep)
    {
        const AssetID walk = Registry.Add(Turning("Arm", 0.0f, 1.0f));
        Entity walks = MakePerson(World), plays = MakePerson(World), child = MakePerson(World);
        for (Entity person : { walks, plays, child })
            person.GetComponent<AnimatorComponent>().StartsAt = 0.25f;
        plays.GetComponent<AnimatorComponent>().MotionID = walk;
        for (Entity person : { walks, child })
        {
            person.GetComponent<AnimatorComponent>().BySpeed = { { walk, 1.0f } };
            person.GetComponent<AnimatorComponent>().MoveSpeed = 0.5f;
        }
        child.GetComponent<TransformComponent>().SetScale(0.5f);
        Wait(0.5f);
        EXPECT_NEAR(Angle(plays, "Arm"), 0.75f, 1e-3f);
        EXPECT_NEAR(Angle(walks, "Arm"), 0.5f, 1e-3f);
        EXPECT_NEAR(Angle(child, "Arm"), 0.75f, 1e-3f); // Half as tall, so twice as many steps
    }

    TEST_F(MotionSystemTest, AMotionThatEndsGoesBackToWalking)
    {
        Entity person = MakePerson(World);
        auto& animator = person.GetComponent<AnimatorComponent>();
        animator.BySpeed = { { Registry.Add(Turning("Spine", 0.5f, 0.5f)), 0.0f } };
        Wait(0.5f);
        const AssetID jump = Registry.Add(Turning("Spine", -0.5f, -0.5f));
        animator.Play(jump, false);
        Wait(0.9f);
        EXPECT_NEAR(Angle(person, "Spine"), -0.5f, 1e-3f);
        Wait(0.6f);
        EXPECT_NEAR(Angle(person, "Spine"), 0.5f, 1e-3f);
        EXPECT_FALSE(animator.MotionID);
        animator.StaysAtEnd = true;
        animator.Play(jump, false);
        Wait(3.0f);
        EXPECT_NEAR(Angle(person, "Spine"), -0.5f, 1e-3f);
        animator.Stop();
        Wait(0.5f);
        EXPECT_NEAR(Angle(person, "Spine"), 0.5f, 1e-3f);
    }

    TEST_F(MotionSystemTest, LayersOnlyTakeWhatIsBelowTheirBone)
    {
        MotionSource whole;
        whole.FrameCount = 61;
        whole.FramesPerSecond = 60.0f;
        for (const char* name : { "Hips", "Spine", "Arm", "Hand", "Leg" })
            whole.Bones.push_back({ name, {}, { glm::angleAxis(0.7f, glm::vec3(0, 0, 1)) }, {} });
        const AssetID wave = Registry.Add(Motion::Create(whole));
        Entity person = MakePerson(World);
        auto& animator = person.GetComponent<AnimatorComponent>();
        animator.MotionID = Registry.Add(Turning("Leg", 0.2f, 0.2f));
        Wait(0.2f);
        animator.PlayOn("Arm", wave);
        MotionSystem::Update(World, kStep);
        EXPECT_LT(Angle(person, "Arm"), 0.05f); // It comes softly.
        Wait(0.5f);
        EXPECT_NEAR(Angle(person, "Arm"), 0.7f, 1e-3f);
        EXPECT_NEAR(Angle(person, "Hand"), 0.7f, 1e-3f);
        EXPECT_NEAR(Angle(person, "Spine"), 0.0f, 1e-3f);
        EXPECT_NEAR(Angle(person, "Leg"), 0.2f, 1e-3f);

        animator.Layers[0].Share = 0.5f;
        Wait(0.1f);
        EXPECT_NEAR(Angle(person, "Arm"), 0.35f, 1e-3f);
        animator.Layers[0].Share = 1.0f;
        animator.PlayOn("Arm", Registry.Add(Turning("Hand", -0.4f, -0.4f))); // Another one takes its place, hand by hand.
        Wait(0.5f);
        EXPECT_NEAR(Angle(person, "Arm"), 0.0f, 1e-3f);
        EXPECT_NEAR(Angle(person, "Hand"), -0.4f, 1e-3f);
        animator.StopOn("Arm");
        Wait(0.12f);
        EXPECT_LT(Angle(person, "Hand"), -0.1f);
        Wait(0.3f);
        EXPECT_NEAR(Angle(person, "Hand"), 0.0f, 1e-3f);

        animator.PlayOn("Spine", wave, false); // Once
        Wait(0.5f);
        EXPECT_NEAR(Angle(person, "Spine"), 0.7f, 1e-3f);
        Wait(0.6f);
        EXPECT_NEAR(Angle(person, "Spine"), 0.0f, 1e-3f);
        EXPECT_TRUE(animator.Layers.empty());
    }

    TEST_F(MotionSystemTest, HipsThatTravelCarryTheObject)
    {
        const AssetID steps = Registry.Add(Turning("Hips", 0.0f, 0.0f, 1.0f, { 0.0f, 0.2f, -2.0f }));
        Entity stays = MakePerson(World, { 5, 0, 0 }), goes = MakePerson(World);
        goes.GetComponent<TransformComponent>().Rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 1, 0)); // -Z becomes -X
        for (Entity person : { stays, goes })
        {
            auto& animator = person.GetComponent<AnimatorComponent>();
            animator.MotionID = steps;
            animator.FadeTime = 0.0f;
            animator.MovesObject = person == goes;
        }
        for (int i = 1; i < 60; ++i)
        {
            MotionSystem::Update(World, kStep);
            const float share = i / 60.0f;
            // Together, the object and its hips are exactly where the motion has the hips.
            const glm::vec3 hips = World.GetWorldPosition(Find(World, goes, "Hips"));
            EXPECT_NEAR(hips.x, -2.0f * share * share, 1e-3f);
            EXPECT_NEAR(hips.y, 1.0f + 0.2f * share * share, 1e-3f);
            EXPECT_NEAR(goes.GetComponent<TransformComponent>().Position.x, -2.0f * share, 1e-3f); // Evenly
            EXPECT_NEAR(MotionSystem::GetTravel(World, goes).x, -2.0f / 60.0f, 1e-4f);
            EXPECT_NEAR(MotionSystem::GetTravel(World, stays).z, -2.0f / 60.0f, 1e-4f); // It would like to.
        }
        Wait(2.0f);
        EXPECT_NEAR(goes.GetComponent<TransformComponent>().Position.x, -2.0f * 179 / 60, 1e-2f);
        EXPECT_NEAR(goes.GetComponent<TransformComponent>().Position.y, 0.0f, 1e-4f);
        EXPECT_EQ(stays.GetComponent<TransformComponent>().Position, glm::vec3(5, 0, 0));
        EXPECT_LT(std::abs(World.GetWorldPosition(Find(World, stays, "Hips")).z), 0.6f);
    }

    TEST_F(MotionSystemTest, BonesOfThePhysicsAreLeftAlone)
    {
        Entity person = MakePerson(World);
        Entity arm = Find(World, person, "Arm");
        auto& animator = person.GetComponent<AnimatorComponent>();
        animator.MotionID = Registry.Add(Turning("Arm", 1.0f, 1.0f));
        Wait(0.1f);
        EXPECT_NEAR(Angle(person, "Arm"), 1.0f, 1e-3f);
        ASSERT_TRUE(MotionSystem::GetWantedPose(World, arm));
        EXPECT_EQ(MotionSystem::GetWantedPose(World, Find(World, person, "Spine")), nullptr);
        EXPECT_EQ(MotionSystem::GetWantedPose(World, person), nullptr);

        arm.AddComponent<Rigidbody3DComponent>();
        arm.GetComponent<TransformComponent>().SetRotationZ(-1.0f); // The physics did this.
        Wait(0.5f);
        EXPECT_NEAR(Angle(person, "Arm"), -1.0f, 1e-6f);
        EXPECT_NEAR(MotionSystem::GetWantedPose(World, arm)->GetRotationZ(), 1.0f, 1e-3f);

        arm.GetComponent<Rigidbody3DComponent>().Type = BodyType::Kinematic;
        float last = -1.0f;
        for (int i = 0; i < 20; ++i) // Back to the motion, from where it lay
        {
            MotionSystem::Update(World, kStep);
            EXPECT_GE(Angle(person, "Arm"), last - 1e-4f);
            EXPECT_LT(Angle(person, "Arm") - last, 0.35f);
            last = Angle(person, "Arm");
        }
        EXPECT_NEAR(last, 1.0f, 1e-3f);
    }

    TEST_F(MotionSystemTest, ThingsInAHandAndRidersAreTheirOwn)
    {
        Entity horse = MakePerson(World), rider = MakePerson(World);
        rider.SetParent(Find(World, horse, "Spine"), false);
        Entity sword = World.CreateEntity("Sword");
        sword.SetParent(Find(World, horse, "Hand"), false);
        horse.GetComponent<AnimatorComponent>().MotionID = Registry.Add(Turning("Arm", 1.0f, 1.0f));
        rider.GetComponent<AnimatorComponent>().MotionID = Registry.Add(Turning("Arm", -1.0f, -1.0f));
        Wait(0.1f);
        sword.GetComponent<TransformComponent>().SetRotationZ(0.3f); // By the game
        Wait(0.1f);
        EXPECT_NEAR(sword.GetComponent<TransformComponent>().GetRotationZ(), 0.3f, 1e-6f);
        std::vector<float> angles;
        for (Entity entity : World.GetEntityAndDescendants(horse))
            if (entity.GetComponent<TagComponent>().Tag == "Arm")
                angles.push_back(entity.GetComponent<TransformComponent>().GetRotationZ());
        std::sort(angles.begin(), angles.end());
        ASSERT_EQ(angles.size(), 2u);
        EXPECT_NEAR(angles[0], -1.0f, 1e-3f);
        EXPECT_NEAR(angles[1], 1.0f, 1e-3f);
    }

    TEST_F(MotionSystemTest, ChangesInTheHierarchyAreNoticed)
    {
        Entity person = MakePerson(World);
        auto& animator = person.GetComponent<AnimatorComponent>();
        animator.MotionID = Registry.Add(Turning("Tail", 0.6f, 0.6f));
        Wait(0.1f);
        Entity tail = World.CreateEntity("Tail");
        tail.SetParent(Find(World, person, "Hips"), false);
        Wait(0.1f);
        EXPECT_NEAR(Angle(person, "Tail"), 0.6f, 1e-3f);
        World.DestroyEntity(Find(World, person, "Spine")); // With the arm and the hand
        Wait(0.1f);
        EXPECT_NEAR(Angle(person, "Tail"), 0.6f, 1e-3f);
        tail.SetParent(Entity(), false);
        Wait(0.1f);
        tail.GetComponent<TransformComponent>().SetRotationZ(0.0f);
        Wait(0.1f);
        EXPECT_EQ(tail.GetComponent<TransformComponent>().GetRotationZ(), 0.0f);
        Find(World, person, "Leg").GetComponent<TagComponent>().Tag = "Tail"; // Another name
        Wait(0.2f);
        EXPECT_NEAR(Angle(person, "Tail"), 0.6f, 1e-3f);
    }

    TEST_F(MotionSystemTest, ACrowdMovesLikeEachOneAlone)
    {
        const AssetID walk = Registry.Add(Turning("Arm", 0.0f, 1.0f, 0.8f)), run = Registry.Add(Turning("Arm", -1.0f, 0.5f, 0.6f));
        const auto start = [&](Entity person, int number) {
            auto& animator = person.GetComponent<AnimatorComponent>();
            animator.BySpeed = { { walk, 1.0f }, { run, 3.0f } };
            animator.MoveSpeed = 1.0f + 0.01f * number;
            if (number % 3 == 0)
                animator.PlayOn("Hand", walk);
        };
        std::vector<Entity> crowd;
        for (int i = 0; i < 200; ++i)
            start(crowd.emplace_back(MakePerson(World)), i);
        Wait(1.0f);
        for (int i = 0; i < 200; i += 13)
        {
            Scene alone;
            Entity one = MakePerson(alone);
            start(one, i);
            for (int k = 0; k < 60; ++k)
                MotionSystem::Update(alone, kStep);
            EXPECT_EQ(Angle(crowd[i], "Arm"), Angle(alone, one, "Arm")) << i;
        }
    }

    TEST_F(MotionSystemTest, ComponentsAreSavedAndCopied)
    {
        ASSERT_TRUE(Registry.Open(Root));
        const AssetID walk = Add("walk.motion", 0x51), wave = Add("wave.motion", 0x52);
        Registry.Scan();
        Entity person = MakePerson(World);
        auto& animator = person.GetComponent<AnimatorComponent>();
        animator.MotionID = walk;
        animator.Loops = false;
        animator.StaysAtEnd = true;
        animator.IsPlaying = false;
        animator.Speed = 1.5f;
        animator.FadeTime = 0.6f;
        animator.StartsAt = 0.3f;
        animator.MoveSpeed = 2.5f;
        animator.MovesObject = true;
        animator.BySpeed = { { walk, 1.4f }, { wave, 3.5f } };
        animator.PlayOn("Arm", wave, false);
        animator.Layers[0].Speed = 0.5f;
        animator.Layers[0].Share = 0.75f;
        auto& feet = person.AddComponent<FeetComponent>();
        feet.Feet = { "Leg" };
        feet.Reach = 0.7f;
        feet.SmoothTime = 0.2f;
        feet.Tilt = 0.3f;
        feet.Share = 0.9f;
        feet.GroundMask = 0x00F0;

        const auto check = [&](Entity other) {
            ASSERT_TRUE(other && other.HasComponent<AnimatorComponent>() && other.HasComponent<FeetComponent>());
            const auto& a = other.GetComponent<AnimatorComponent>();
            EXPECT_EQ(a.MotionID, walk);
            EXPECT_FALSE(a.Loops);
            EXPECT_TRUE(a.StaysAtEnd);
            EXPECT_FALSE(a.IsPlaying);
            EXPECT_EQ(a.Speed, 1.5f);
            EXPECT_EQ(a.FadeTime, 0.6f);
            EXPECT_EQ(a.StartsAt, 0.3f);
            EXPECT_EQ(a.MoveSpeed, 2.5f);
            EXPECT_TRUE(a.MovesObject);
            ASSERT_EQ(a.BySpeed.size(), 2u);
            EXPECT_EQ(a.BySpeed[1].MotionID, wave);
            EXPECT_EQ(a.BySpeed[1].MoveSpeed, 3.5f);
            ASSERT_EQ(a.Layers.size(), 1u);
            EXPECT_EQ(a.Layers[0].Bone, "Arm");
            EXPECT_EQ(a.Layers[0].MotionID, wave);
            EXPECT_FALSE(a.Layers[0].Loops);
            EXPECT_EQ(a.Layers[0].Speed, 0.5f);
            EXPECT_EQ(a.Layers[0].Share, 0.75f);
            const auto& f = other.GetComponent<FeetComponent>();
            EXPECT_EQ(f.Feet, std::vector<std::string>{ "Leg" });
            EXPECT_EQ(f.Reach, 0.7f);
            EXPECT_EQ(f.SmoothTime, 0.2f);
            EXPECT_EQ(f.Tilt, 0.3f);
            EXPECT_EQ(f.Share, 0.9f);
            EXPECT_EQ(f.GroundMask, 0x00F0);
        };
        Scene loaded;
        ASSERT_TRUE(SceneSerializer(&loaded).DeserializeFromString(SceneSerializer(&World).SerializeToString()));
        check(loaded.FindEntityByName("Person"));
        const auto copy = Scene::Copy(std::shared_ptr<Scene>(&World, [](Scene*) {}));
        check(copy->FindEntityByName("Person"));
        check(World.DuplicateEntity(person));
        const std::string prefab = PrefabSerializer(&World).SerializeToString(person);
        check(PrefabSerializer(&World).DeserializeFromString(prefab));

        // The path finds a motion whose ID got lost.
        std::string text = prefab;
        for (size_t at = 0; (at = text.find(walk.ToString(), at)) != std::string::npos;)
            text.replace(at, 16, AssetID(0x9999).ToString());
        EXPECT_EQ(PrefabSerializer(&World).DeserializeFromString(text).GetComponent<AnimatorComponent>().MotionID, walk);
    }

    TEST_F(MotionSystemTest, CopiesMadeInMidMotionKnowHowTheyStood)
    {
        Entity person = MakePerson(World);
        Find(World, person, "Arm").GetComponent<TransformComponent>().SetRotationZ(0.2f);
        auto& animator = person.GetComponent<AnimatorComponent>();
        animator.MotionID = Registry.Add(Turning("Arm", 1.0f, 1.0f));
        animator.FadeTime = 0.0f;
        Wait(0.2f);
        Entity copy = World.DuplicateEntity(person);
        const AssetID other = Registry.Add(Turning("Leg", 0.5f, 0.5f));
        for (Entity one : { person, copy })
            one.GetComponent<AnimatorComponent>().MotionID = other;
        // The first motion moved the arm. Only the original knows that, so only there it goes back.
        copy.GetComponent<AnimatorComponent>().PlayOn("Arm", Registry.Add(Turning("Arm", 0.0f, 0.0f)));
        Wait(0.2f);
        EXPECT_NEAR(Angle(person, "Arm"), 0.2f, 1e-3f);
        copy.GetComponent<AnimatorComponent>().StopOn("Arm");
        Wait(0.2f);
        EXPECT_NEAR(Angle(copy, "Arm"), 0.2f, 1e-3f);
    }

    TEST_F(MotionSystemTest, APreviewLeavesNoTrace)
    {
        Entity person = MakePerson(World), other = MakePerson(World);
        for (Entity one : { person, other })
        {
            one.GetComponent<AnimatorComponent>().MotionID = Registry.Add(Turning("Arm", 0.0f, 1.0f));
            one.GetComponent<AnimatorComponent>().Loops = false;
        }
        const std::string before = SceneSerializer(&World).SerializeToString();
        MotionSystem::Transforms transforms;
        for (int i = 1; i <= 60; ++i)
        {
            MotionSystem::Preview(World, person, kStep, transforms);
            EXPECT_NEAR(Angle(person, "Arm"), i / 60.0f, 1e-3f);
            EXPECT_EQ(Angle(other, "Arm"), 0.0f);
            for (const auto& [entity, transform] : transforms)
                World.GetRegistry().get<TransformComponent>(entity) = transform;
        }
        EXPECT_EQ(SceneSerializer(&World).SerializeToString(), before);
    }

    TEST_F(MotionSystemTest, NonsenseDoesNoHarm)
    {
        Entity person = MakePerson(World), empty = World.CreateEntity("Nothing");
        empty.AddComponent<AnimatorComponent>().MotionID = Registry.Add(Turning("Arm", 0.0f, 1.0f));
        empty.AddComponent<FeetComponent>();
        auto& animator = person.GetComponent<AnimatorComponent>();
        animator.MotionID = AssetID(0x1234); // There is no such motion.
        animator.BySpeed = { { AssetID(0x1235), 0.0f }, { Registry.Add(Turning("Leg", 0.5f, 0.5f)), NAN } };
        animator.PlayOn("No such bone", animator.BySpeed[1].MotionID);
        animator.PlayOn("Arm", AssetID(0x1236));
        animator.MoveSpeed = 2.0f;
        person.AddComponent<FeetComponent>();
        Wait(0.5f);
        MotionSystem::Update(World, NAN);
        MotionSystem::Update(World, -1.0f);
        MotionSystem::Update(World, 100.0f);
        for (Entity entity : World.GetEntityAndDescendants(person))
            EXPECT_TRUE(std::isfinite(entity.GetComponent<TransformComponent>().Rotation.w + entity.GetComponent<TransformComponent>().Position.y));
    }

    // ---- Feet

    class FeetTest : public MotionSystemTest
    {
    protected:
        PhysicsSystem Physics;
        Entity Walker;
        const float kAnkle = 0.1f;

        void SetUp() override
        {
            MotionSystemTest::SetUp();
            Physics.OnAttach(&World);
            Walker = World.CreateEntity("Walker");
            const auto add = [&](const std::string& name, Entity parent, const glm::vec3& position) {
                Entity bone = World.CreateEntity(name);
                bone.GetComponent<TransformComponent>().Position = position;
                bone.SetParent(parent, false);
                return bone;
            };
            Entity hips = add("Hips", Walker, { 0, 0.95f, 0 });
            for (const auto& [letter, side] : { std::pair("L", -0.1f), std::pair("R", 0.1f) })
            {
                Entity upper = add(std::string("UpperLeg.") + letter, hips, { side, 0, 0 });
                Entity lower = add(std::string("LowerLeg.") + letter, upper, { 0, -0.42f, -0.03f });
                Entity foot = add(std::string("Foot.") + letter, lower, { 0, -0.43f, 0.03f });
                add(std::string("Toes.") + letter, foot, { 0, -0.07f, -0.14f });
            }
            // Standing still, with the knees a little bent
            MotionSource source;
            for (const char* letter : { "L", "R" })
            {
                source.Bones.push_back({ std::string("UpperLeg.") + letter, {}, { glm::angleAxis(0.2f, glm::vec3(1, 0, 0)) }, {} });
                source.Bones.push_back({ std::string("LowerLeg.") + letter, {}, { glm::angleAxis(-0.4f, glm::vec3(1, 0, 0)) }, {} });
                source.Bones.push_back({ std::string("Foot.") + letter, {}, { glm::angleAxis(0.2f, glm::vec3(1, 0, 0)) }, {} });
            }
            const glm::quat turn = glm::angleAxis(0.2f, glm::vec3(1, 0, 0));
            const float leg = -(turn * glm::vec3(0, -0.42f, -0.03f) + glm::conjugate(turn) * glm::vec3(0, -0.43f, 0.03f)).y;
            source.Bones.insert(source.Bones.begin(), { "Hips", { glm::vec3(0, kAnkle + leg, 0) }, {}, {} });
            Walker.AddComponent<AnimatorComponent>().MotionID = Registry.Add(Motion::Create(source));
        }
        void TearDown() override
        {
            Physics.OnDetach();
            MotionSystemTest::TearDown();
        }

        Entity AddBox(const glm::vec3& position, const glm::vec3& size, float tilt = 0.0f)
        {
            Entity box = World.CreateEntity("Box");
            auto& transform = box.GetComponent<TransformComponent>();
            transform.Position = position;
            transform.Rotation = glm::angleAxis(tilt, glm::vec3(1, 0, 0));
            box.AddComponent<Collider3DComponent>(Collider3DComponent::Box(size * 0.5f));
            return box;
        }
        glm::vec3 Place(const std::string& bone) { return World.GetWorldPosition(Find(World, Walker, bone)); }
        void Stand(float seconds = 1.0f)
        {
            Physics.OnUpdate(kStep);
            Wait(seconds);
        }
    };

    TEST_F(FeetTest, OnLevelGroundNothingChanges)
    {
        AddBox({ 0, -0.5f, 0 }, { 20, 1, 20 });
        Stand();
        const glm::vec3 foot = Place("Foot.L"), hips = Place("Hips");
        EXPECT_NEAR(foot.y, kAnkle, 0.005f);
        Walker.AddComponent<FeetComponent>();
        Stand();
        EXPECT_LT(glm::distance(Place("Foot.L"), foot), 0.002f);
        EXPECT_LT(glm::distance(Place("Hips"), hips), 0.002f);
    }

    TEST_F(FeetTest, EachFootStandsOnItsOwnStep)
    {
        AddBox({ 0, -0.5f, 0 }, { 20, 1, 20 });
        AddBox({ 0.52f, 0.0f, 0 }, { 1, 0.36f, 4 });  // The right foot on a step of 18 cm
        Walker.GetComponent<TransformComponent>().Position.y = 0.18f; // The body is as high as the upper one.
        Walker.AddComponent<FeetComponent>();
        Stand();
        EXPECT_NEAR(Place("Foot.R").y, 0.18f + kAnkle, 0.01f);
        EXPECT_NEAR(Place("Foot.L").y, kAnkle, 0.01f);
        EXPECT_LT(Place("Hips").y, 0.95f + 0.02f); // Down by the height of the step
        for (const char* letter : { ".L", ".R" }) // Nothing is stretched.
        {
            EXPECT_NEAR(glm::distance(Place(std::string("UpperLeg") + letter), Place(std::string("LowerLeg") + letter)), glm::length(glm::vec2(0.42f, 0.03f)), 1e-3f);
            EXPECT_NEAR(glm::distance(Place(std::string("LowerLeg") + letter), Place(std::string("Foot") + letter)), glm::length(glm::vec2(0.43f, 0.03f)), 1e-3f);
            EXPECT_LT(Place(std::string("LowerLeg") + letter).z, Place(std::string("UpperLeg") + letter).z); // Knees point forward.
        }

        Walker.GetComponent<FeetComponent>().Share = 0.0f; // Off
        Stand();
        EXPECT_NEAR(Place("Foot.L").y, 0.18f + kAnkle, 0.01f);
    }

    TEST_F(FeetTest, FeetLieOnASlope)
    {
        const float tilt = 0.3f;
        AddBox({ 0, -0.5f / std::cos(tilt), 0 }, { 20, 1, 20 }, tilt);
        Walker.AddComponent<FeetComponent>();
        Stand();
        // The toes are as far above the slope as they were above level ground.
        const auto above = [&](const glm::vec3& point) { return glm::dot(point, glm::vec3(0, std::cos(tilt), std::sin(tilt))); };
        EXPECT_NEAR(above(Place("Foot.L")), kAnkle, 0.012f);
        EXPECT_NEAR(above(Place("Toes.L")), kAnkle - 0.07f, 0.02f);
        Walker.GetComponent<FeetComponent>().Tilt = 0.0f;
        Stand();
        EXPECT_NEAR(Place("Toes.L").y - Place("Foot.L").y, -0.07f, 0.01f);
    }

    TEST_F(FeetTest, ItsOwnBodyIsNotGround)
    {
        AddBox({ 0, -0.5f, 0 }, { 20, 1, 20 });
        Walker.AddComponent<Collider3DComponent>(Collider3DComponent::Box({ 0.5f, 0.3f, 0.5f }));
        Find(World, Walker, "Toes.L").AddComponent<Collider3DComponent>(Collider3DComponent::Box({ 0.2f, 0.2f, 0.2f }));
        Walker.AddComponent<FeetComponent>();
        Stand();
        EXPECT_NEAR(Place("Foot.L").y, kAnkle, 0.01f);
        // Without anything below, the motion stays as it is.
        Walker.GetComponent<TransformComponent>().Position = { 100, 7, 0 };
        Stand();
        EXPECT_NEAR(Place("Foot.L").y, 7 + kAnkle, 0.01f);
    }

}
