// The person that comes with the Sandbox, and the import that made its assets.
#include <gtest/gtest.h>

#include "BendingBar.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/MeshFile.h"
#include "Pillar/Assets/ModelAssets.h"
#include "Pillar/Assets/ModelImporter.h"
#include "Pillar/ECS/Components.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/MotionSystem.h"

using namespace Pillar;
using namespace MotionTests;

namespace {

    const std::filesystem::path kRoot = std::filesystem::path(PILLAR_TEST_DATA) / "../..";
    const std::filesystem::path kAssets = kRoot / "Sandbox/assets", kModel = kRoot / "Art/Person/Person.glb";

    class PersonTest : public ::testing::Test
    {
    protected:
        AssetRegistry& Registry = AssetRegistry::Get();
        Scene World;
        Entity Person;

        void SetUp() override { ASSERT_TRUE(Registry.Open(kAssets)); }
        void TearDown() override { Registry.Close(); }

        void Load()
        {
            Person = PrefabSerializer(&World).DeserializeFromFile((kAssets / "models/Person/Person.prefab.json").u8string());
            ASSERT_TRUE(Person && Person.HasComponent<AnimatorComponent>());
        }
        AssetID MotionOf(const std::string& name) const { return Registry.FindByPath("models/Person/" + name + ".motion"); }
        Entity Find(const std::string& name)
        {
            for (Entity entity : World.GetEntityAndDescendants(Person))
                if (entity.GetComponent<TagComponent>().Tag == name)
                    return entity;
            ADD_FAILURE() << name << " is missing";
            return Person;
        }
        glm::vec3 Place(const std::string& bone) { return World.GetWorldPosition(Find(bone)); }
        // At one moment of a motion, all of it on the object itself
        void PoseAt(const std::string& motion, float time)
        {
            auto& animator = Person.GetComponent<AnimatorComponent>();
            animator.Play(MotionOf(motion), false);
            animator.FadeTime = 0.0f;
            animator.StaysAtEnd = true;
            MotionSystem::Update(World, 0.0f);
            MotionSystem::Update(World, time);
        }
    };

    // Makes Sandbox/assets/models/Person from Art/Person/Person.glb, see the README there.
    TEST_F(PersonTest, DISABLED_ImportIntoTheSandbox)
    {
        std::string error;
        const auto model = ImportModel(kModel, error);
        ASSERT_TRUE(model) << error;
        for (const std::string& warning : model->Warnings)
            std::cout << warning << std::endl;
        const WrittenModel written = WriteModel(*model, kAssets / "models/Person");
        EXPECT_TRUE(written.Prefab);
        for (const std::string& warning : written.Warnings)
            std::cout << warning << std::endl;
        for (const auto& motion : model->Motions)
            std::cout << motion.Name << ": " << motion.Data->GetDuration() << " s, " << motion.Data->GetFramesPerSecond() << " frames per second, "
                      << motion.Data->GetMoveSpeed() << " m/s, " << motion.Data->GetSize() << " bytes" << std::endl;
    }

    TEST_F(PersonTest, HasTheBonesThatOthersCountOn)
    {
        Load();
        const std::pair<const char*, const char*> bones[] = {
            { "Spine", "Hips" }, { "Chest", "Spine" }, { "Neck", "Chest" }, { "Head", "Neck" },
            { "Shoulder", "Chest" }, { "UpperArm", "Shoulder" }, { "LowerArm", "UpperArm" }, { "Hand", "LowerArm" },
            { "UpperLeg", "Hips" }, { "LowerLeg", "UpperLeg" }, { "Foot", "LowerLeg" }, { "Toes", "Foot" },
        };
        const auto nameOf = [](Entity entity) { return entity.GetComponent<TagComponent>().Tag; };
        size_t count = 1;
        for (const auto& [bone, parent] : bones)
        {
            const bool isPair = std::string(bone) != "Spine" && std::string(bone) != "Chest" && std::string(bone) != "Neck" && std::string(bone) != "Head";
            for (const std::string side : { ".L", ".R" })
            {
                if (!isPair && side == ".R")
                    continue;
                const Entity entity = Find(bone + (isPair ? side : ""));
                const std::string above = nameOf(World.GetParent(entity));
                EXPECT_TRUE(above == parent || above == parent + side) << bone << " hangs from " << above;
                ++count;
            }
        }
        // It looks along -Z, so its right is +X.
        EXPECT_GT(Place("Hand.R").x, 0.3f);
        EXPECT_LT(Place("Hand.L").x, -0.3f);
        EXPECT_LT(Place("Toes.L").z, Place("Foot.L").z - 0.05f);
        EXPECT_NEAR(Place("Head").y, 1.55f, 0.05f);

        const AssetID id = Find("PersonMesh").GetComponent<MeshRendererComponent>().MeshID;
        const MeshData mesh = LoadMesh(kAssets / Registry.GetPath(id));
        ASSERT_TRUE(mesh.IsValid());
        EXPECT_EQ(mesh.Skin.Bones.size(), count);
        EXPECT_EQ(mesh.Levels[0].SubMeshes.size(), 2u);
        EXPECT_NEAR(mesh.Box.Max.y, 1.78f, 0.05f);
        EXPECT_NEAR(mesh.Box.Min.y, 0.0f, 0.01f);
        for (const auto& level : mesh.Levels)
            std::cout << (level.SubMeshes[0].IndexCount + level.SubMeshes[1].IndexCount) / 3 << " triangles, error " << level.Error << std::endl;
    }

    TEST_F(PersonTest, SpeedsAreKnown)
    {
        Load();
        const auto& animator = Person.GetComponent<AnimatorComponent>();
        ASSERT_EQ(animator.BySpeed.size(), 3u);
        EXPECT_EQ(animator.BySpeed[0].MotionID, MotionOf("Idle"));
        EXPECT_EQ(animator.BySpeed[1].MotionID, MotionOf("Walk"));
        EXPECT_NEAR(animator.BySpeed[1].MoveSpeed, 1.4f, 0.06f);
        EXPECT_EQ(animator.BySpeed[2].MotionID, MotionOf("Run"));
        EXPECT_NEAR(animator.BySpeed[2].MoveSpeed, 3.5f, 0.15f);
        for (const char* name : { "Jump", "Wave", "GetUpFromBack", "GetUpFromFront" })
            EXPECT_TRUE(Registry.GetMotion(MotionOf(name))) << name;
    }

    // Between standing, walking and running as well: what is on the ground goes back just as fast as the person
    // goes ahead, so in the world it stays where it is.
    TEST_F(PersonTest, FeetDoNotSlide)
    {
        Load();
        // The two places of each sole that it rolls over, as their foot sees them
        struct Sole { Entity Foot; glm::vec3 Points[2]; float LastZ[2]{}, LastY[2]{}; };
        std::vector<Sole> soles;
        for (const char* name : { "Foot.L", "Foot.R" })
        {
            Sole sole{ Find(name), {} };
            const glm::mat4 toFoot = glm::inverse(World.ComputeWorldTransform(sole.Foot));
            const glm::vec3 ankle = Place(name);
            sole.Points[0] = toFoot * glm::vec4(ankle.x, 0.0f, ankle.z + 0.05f, 1.0f);
            sole.Points[1] = toFoot * glm::vec4(ankle.x, 0.0f, ankle.z - 0.14f, 1.0f);
            soles.push_back(sole);
        }
        Person.AddComponent<FeetComponent>(); // Without it, two motions mixed drag their feet a little.
        auto& animator = Person.GetComponent<AnimatorComponent>();
        for (const float speed : { 0.35f, 0.7f, 1.4f, 2.0f, 2.8f, 3.5f })
        {
            animator.MoveSpeed = speed;
            for (int i = 0; i < 30; ++i)
                MotionSystem::Update(World, 1.0f / 60.0f);
            const float step = 1.0f / 240.0f;
            float slides = 0.0f, lowest = 1.0f;
            int planted = 0, points = 0;
            for (int i = 0; i < 480; ++i)
            {
                MotionSystem::Update(World, step);
                bool isPlanted = false;
                for (Sole& sole : soles)
                    for (int k = 0; k < 2; ++k)
                    {
                        const glm::vec3 place = World.ComputeWorldTransform(sole.Foot) * glm::vec4(sole.Points[k], 1.0f);
                        lowest = std::min(lowest, place.y);
                        if (i > 0 && place.y < 0.006f && sole.LastY[k] < 0.006f)
                        {
                            slides += std::abs(place.z - sole.LastZ[k] - speed * step);
                            ++points;
                            isPlanted = true;
                        }
                        sole.LastZ[k] = place.z;
                        sole.LastY[k] = place.y;
                    }
                planted += isPlanted;
            }
            slides /= points * step; // Metres per second
            EXPECT_GT(planted, 480 / 3) << speed;
            EXPECT_LT(slides, 0.15f + speed * 0.05f) << speed;
            EXPECT_GT(lowest, -0.02f) << speed;
            std::cout << speed << " m/s: slides " << slides << " m/s, on the ground " << planted / 480.0f << ", lowest " << lowest << std::endl;
        }
    }

    TEST_F(PersonTest, GettingUpEndsStanding)
    {
        Load();
        PoseAt("Idle", 0.0f);
        std::vector<glm::mat4> standing;
        for (const entt::entity bone : MotionSystem::GetBones(World, Person))
            standing.push_back(World.ComputeWorldTransform(bone));
        for (const char* name : { "GetUpFromBack", "GetUpFromFront" })
        {
            PoseAt(name, 100.0f);
            size_t i = 0;
            for (const entt::entity bone : MotionSystem::GetBones(World, Person))
            {
                const glm::mat4 place = World.ComputeWorldTransform(bone);
                EXPECT_LT(glm::distance(glm::vec3(place[3]), glm::vec3(standing[i][3])), 0.01f) << name;
                EXPECT_GT(glm::dot(place[1], standing[i][1]), 0.99f) << name;
                ++i;
            }
            PoseAt(name, 0.0f); // Lies on the ground
            for (const char* bone : { "Hips", "Chest", "Head", "Foot.L", "Foot.R", "Hand.L", "Hand.R" })
            {
                EXPECT_LT(Place(bone).y, 0.25f) << name << " " << bone;
                EXPECT_GT(Place(bone).y, 0.02f) << name << " " << bone;
            }
        }
        PoseAt("GetUpFromBack", 0.0f);
        EXPECT_GT(Place("Head").z, Place("Hips").z);
        PoseAt("GetUpFromFront", 0.0f);
        EXPECT_LT(Place("Head").z, Place("Hips").z);
    }

}
