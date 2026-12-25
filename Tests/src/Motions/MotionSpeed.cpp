// How long crowds take. Not part of a normal run:
//   PillarTests.exe --gtest_also_run_disabled_tests --gtest_filter=*MotionSpeed*
// The numbers in the documentation come from a Release build.

#include "BendingBar.h"
#include "../Renderer/Renderer3DFixture.h"
#include "Pillar/Assets/MeshFile.h"
#include "Pillar/Assets/ModelImporter.h"
#include "Pillar/Assets/MotionFile.h"
#include "Pillar/ECS/Components.h"
#include "Pillar/ECS/PrefabSerializer.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/ECS/Systems/MotionSystem.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include "Pillar/Renderer/Renderer.h"

#include <algorithm>
#include <chrono>
#include <iostream>

using namespace Pillar;
using namespace BackendTests;

namespace {

    const std::filesystem::path kAssets = std::filesystem::path(PILLAR_TEST_DATA) / "../../Sandbox/assets";

    // The middle one of many times, in milliseconds
    double Measure(int times, const std::function<void()>& work)
    {
        std::vector<double> all;
        for (int i = 0; i < times; ++i)
        {
            const auto start = std::chrono::steady_clock::now();
            work();
            all.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }
        std::nth_element(all.begin(), all.begin() + all.size() / 2, all.end());
        return all[all.size() / 2];
    }

    // A square full of people who walk on the spot, each at a speed of their own
    std::vector<Entity> AddCrowd(Scene& scene, int count, bool feet)
    {
        std::vector<Entity> people;
        for (int i = 0; i < count; ++i)
        {
            Entity person = i ? scene.DuplicateEntity(people[0]) : PrefabSerializer(&scene).DeserializeFromFile((kAssets / "models/Person/Person.prefab.json").u8string());
            if (!person)
                return {};
            const int side = static_cast<int>(std::ceil(std::sqrt(count)));
            person.GetComponent<TransformComponent>().Position = { i % side - side * 0.5f, 0.0f, -(i / side) - 3.0f };
            auto& animator = person.GetComponent<AnimatorComponent>();
            animator.MoveSpeed = 0.5f + 2.5f * i / count;
            animator.StartsAt = std::fmod(i * 0.618f, 1.0f);
            if (feet && !i)
                person.AddComponent<FeetComponent>();
            people.push_back(person);
        }
        return people;
    }

    TEST(MotionSpeed, DISABLED_ACrowdThatWalks)
    {
        ASSERT_TRUE(AssetRegistry::Get().Open(kAssets));
        for (const int count : { 1, 100, 1000, 5000 })
            for (const bool feet : { false, true })
            {
                Scene scene;
                PhysicsSystem physics;
                physics.OnAttach(&scene);
                Entity floor = scene.CreateEntity("Floor");
                floor.AddComponent<Collider3DComponent>(Collider3DComponent::Box({ 500.0f, 0.5f, 500.0f })).Offset.y = -0.5f;
                AddCrowd(scene, count, feet);
                physics.OnUpdate(1.0f / 60.0f);
                for (int i = 0; i < 20; ++i)
                    MotionSystem::Update(scene, 1.0f / 60.0f);
                std::cout << count << " people" << (feet ? ", feet on the ground" : "") << ": "
                          << Measure(200, [&] { MotionSystem::Update(scene, 1.0f / 60.0f); }) << " ms" << std::endl;
                physics.OnDetach();
            }
        AssetRegistry::Get().Close();
    }

    TEST(MotionSpeed, DISABLED_OneMorePerson)
    {
        ASSERT_TRUE(AssetRegistry::Get().Open(kAssets));
        Scene scene;
        const auto people = AddCrowd(scene, 1000, false);
        std::cout << "One more person in a crowd of 1000: " << Measure(50, [&] { scene.GetParent(scene.DuplicateEntity(people[5])); }) << " ms" << std::endl;
        AssetRegistry::Get().Close();
    }

    TEST(MotionSpeed, DISABLED_OneMotion)
    {
        for (const char* name : { "Walk", "GetUpFromBack" })
        {
            const auto motion = MotionFile::Load(kAssets / "models/Person" / (std::string(name) + ".motion"));
            ASSERT_TRUE(motion);
            std::vector<TransformComponent> pose(motion->GetBones().size());
            float time = 0.0f;
            const double all = Measure(50, [&] {
                for (int i = 0; i < 10000; ++i)
                    motion->Sample(std::fmod(time += 0.37f, motion->GetDuration()), pose.data());
            });
            std::cout << name << ": " << motion->GetSize() << " bytes, " << pose.size() << " bones in " << all / 10.0 << " microseconds" << std::endl;
        }
    }

    TEST(MotionSpeed, DISABLED_Import)
    {
        std::string error;
        std::cout << "Import of the person: " << Measure(5, [&] { EXPECT_TRUE(ImportModel(kAssets / "../../Art/Person/Person.glb", error)) << error; }) << " ms" << std::endl;
    }

    class MotionSpeedTest : public Renderer3DTest {};

    // What drawing costs, for people who are bent and for the same mesh without bones
    TEST_P(MotionSpeedTest, DISABLED_DrawingACrowd)
    {
        ASSERT_TRUE(AssetRegistry::Get().Open(kAssets));
        Renderer::GetDevice()->GetSwapchain().SetUncapped(true);
        const auto target = Framebuffer::Create({ 1920, 1080 });
        for (const int count : { 100, 1000, 3000 })
            for (const bool bent : { false, true })
            {
                Scene scene;
                const auto people = AddCrowd(scene, count, false);
                ASSERT_FALSE(people.empty());
                AssetID stiff;
                for (const auto [entity, renderer] : scene.GetRegistry().view<MeshRendererComponent>().each())
                {
                    if (!stiff)
                    {
                        MeshData mesh = LoadMesh(kAssets / AssetRegistry::Get().GetPath(renderer.MeshID));
                        mesh.Skin = {};
                        stiff = AssetRegistry::Get().Add(Mesh::Create(mesh));
                    }
                    if (!bent)
                        renderer.MeshID = stiff;
                }
                Entity sun = scene.CreateEntity("Sun");
                sun.GetComponent<TransformComponent>().Rotation = glm::quat(glm::radians(glm::vec3(-48.0f, -35.0f, 0.0f)));
                sun.AddComponent<DirectionalLightComponent>();
                MotionSystem::Update(scene, 0.1f);
                const SceneView view{ glm::lookAt(glm::vec3(0, 12, 12), glm::vec3(0, 0, -15), glm::vec3(0, 1, 0)), PerspectiveProjection(glm::radians(60.0f), 1920.0f / 1080.0f, 0.1f) };
                std::vector<float> cpu, gpu;
                double prepare = 0.0;
                for (int i = 0; i < 160; ++i)
                {
                    ASSERT_EQ(Renderer::BeginFrame({ target.get() }), FrameResult::Success);
                    ASSERT_TRUE(Commands->Begin());
                    // Every person has moved.
                    for (Entity person : people)
                        person.GetComponent<TransformComponent>().Position.y = 0.001f * (i % 2);
                    const double time = Measure(1, [&] { SceneRenderer::PrepareMeshes(scene, view, *Commands, { 1920, 1080 }); });
                    prepare += i >= 60 ? time / 100.0 : 0.0;
                    RenderPassInfo pass;
                    pass.Target = target.get();
                    pass.ClearColor = pass.ClearDepth = true;
                    Commands->BeginRenderPass(pass);
                    Renderer3D::Composite(*Commands);
                    Commands->EndRenderPass();
                    Commands->End();
                    ASSERT_TRUE(Renderer::Submit(*Commands));
                    ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
                    if (i >= 60)
                        gpu.push_back(Renderer::GetStats().GpuMs);
                }
                std::nth_element(gpu.begin(), gpu.begin() + gpu.size() / 2, gpu.end());
                std::cout << count << (bent ? " bent" : " stiff") << ": processor " << prepare << " ms, graphics card " << gpu[gpu.size() / 2] << " ms, "
                          << Renderer3D::GetStats().DrawCalls << " + " << Renderer3D::GetStats().ShadowDrawCalls << " draw calls, "
                          << Renderer::GetStats().Triangles / 1000 << " thousand triangles" << std::endl;
            }
        AssetRegistry::Get().Close();
    }

    INSTANTIATE_TEST_SUITE_P(Backends, MotionSpeedTest, ::testing::ValuesIn(Backends()), BackendName);

}
