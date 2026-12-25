// Whole scenes of meshes, sprites, a camera and a light, on every backend.

#include "BackendFixture.h"
#include "Pillar.h"
#include "Pillar/Assets/MaterialFile.h"
#include "Pillar/Assets/MeshFile.h"
#include "Pillar/ECS/SceneSerializer.h"

#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

#include <filesystem>
#include <random>
#include <set>
#include <vector>

using namespace Pillar;
using namespace BackendTests;

namespace {

    constexpr uint32_t kSize = 96;
    constexpr int kMiddle = kSize / 2;

    class SceneRendererTest : public BackendTest
    {
    protected:
        std::shared_ptr<Framebuffer> Target;
        std::filesystem::path Folder;

        void SetUp() override
        {
            BackendTest::SetUp();
            Folder = std::filesystem::temp_directory_path() / ("PillarSceneRendererTests" + AssetID::Generate().ToString());
            std::filesystem::create_directories(Folder);
            Target = Framebuffer::Create({ kSize, kSize });
        }

        void TearDown() override
        {
            Target.reset();
            AssetRegistry::Get().Close();
            std::filesystem::remove_all(Folder);
            BackendTest::TearDown();
        }

        static AssetID Plain(const glm::vec4& color, MaterialSurface surface = MaterialSurface::Solid)
        {
            MaterialData data;
            data.Shading = MaterialShading::Unlit;
            data.Surface = surface;
            data.BaseColor = color;
            return AssetRegistry::Get().Add(Material::Create(data));
        }

        static Entity AddCube(Scene& scene, const glm::vec3& position, AssetID material)
        {
            Entity entity = scene.CreateEntity("Cube");
            entity.GetComponent<TransformComponent>().Position = position;
            entity.AddComponent<MeshRendererComponent>(BuiltinAssets::Cube, material);
            return entity;
        }

        static Entity AddSprite(Scene& scene, const glm::vec3& position, const glm::vec4& color, float zIndex = 0.0f)
        {
            Entity entity = scene.CreateEntity("Sprite");
            entity.GetComponent<TransformComponent>().Position = position;
            auto& sprite = entity.AddComponent<SpriteComponent>(color);
            sprite.ZIndex = zIndex;
            return entity;
        }

        static Entity AddCamera(Scene& scene, const glm::vec3& position, CameraProjection projection = CameraProjection::Perspective)
        {
            Entity entity = scene.CreateEntity("Camera");
            entity.GetComponent<TransformComponent>().Position = position;
            auto& camera = entity.AddComponent<CameraComponent>();
            camera.Projection = projection;
            camera.OrthographicSize = 4.0f;
            return entity;
        }

        void Render(Scene& scene)
        {
            const auto view = SceneRenderer::FindCamera(scene, 1.0f);
            ASSERT_TRUE(view);
            ASSERT_EQ(Renderer::BeginFrame({ Target.get() }), FrameResult::Success);
            RenderPassInfo pass;
            pass.Target = Target.get();
            pass.ClearColor = true;
            pass.ClearColorValue = { 0.0f, 0.0f, 0.0f, 1.0f };
            SceneRenderer::Render(scene, *view, pass);
            ASSERT_EQ(Renderer::EndFrame(), FrameResult::Success);
        }

        Color Read(int x, int y) { return ReadPixel(*Target, x, y); }
        Color ReadMiddle() { return Read(kMiddle, kMiddle); }

        std::vector<Color> ReadGrid()
        {
            std::vector<Color> pixels;
            for (int y = 4; y < static_cast<int>(kSize); y += 8)
                for (int x = 4; x < static_cast<int>(kSize); x += 8)
                    pixels.push_back(Read(x, y));
            return pixels;
        }
    };

    const glm::vec4 kRed(1, 0, 0, 1), kGreen(0, 1, 0, 1), kBlue(0, 0, 1, 1);

    TEST_P(SceneRendererTest, SpritesHideBehindMeshesAndCoverThem)
    {
        Scene scene;
        AddCamera(scene, { 0, 0, 5 });
        AddCube(scene, { 0, 0, 0 }, Plain(kRed));
        Entity sprite = AddSprite(scene, { 0, 0, 1 }, kGreen, -5.0f);
        Render(scene);
        EXPECT_EQ(ReadMiddle(), (Color{ 0, 255, 0, 255 }));

        sprite.GetComponent<TransformComponent>().Position = { 0, 0, -1 };
        sprite.GetComponent<TransformComponent>().Scale = { 3, 3, 1 };
        sprite.GetComponent<SpriteComponent>().ZIndex = 5.0f;
        Render(scene);
        EXPECT_GT(ReadMiddle()[0], 200);
        EXPECT_EQ(ReadMiddle()[1], 0);
        EXPECT_EQ(Read(kMiddle, 32), (Color{ 0, 255, 0, 255 })); // Around the cube it shows
    }

    TEST_P(SceneRendererTest, TheCameraDecidesHowSpritesAreSorted)
    {
        Scene scene;
        Entity camera = AddCamera(scene, { 0, 0, 5 });
        camera.GetComponent<CameraComponent>().NearClip = 0.0f;
        camera.GetComponent<CameraComponent>().FarClip = 100.0f;
        AddSprite(scene, { 0, 0, 1 }, kGreen, 0.0f); // Nearer, but below in 2D terms
        AddSprite(scene, { 0, 0, 0 }, kBlue, 1.0f);
        Render(scene);
        EXPECT_EQ(ReadMiddle(), (Color{ 0, 255, 0, 255 }));
        camera.GetComponent<CameraComponent>().Projection = CameraProjection::Orthographic;
        Render(scene);
        EXPECT_EQ(ReadMiddle(), (Color{ 0, 0, 255, 255 }));

        // At the same distance, ZIndex decides in 3D as well.
        camera.GetComponent<CameraComponent>().Projection = CameraProjection::Perspective;
        AddSprite(scene, { 0, 0, 1 }, kRed, -1.0f);
        Render(scene);
        EXPECT_EQ(ReadMiddle(), (Color{ 0, 255, 0, 255 }));
    }

    TEST_P(SceneRendererTest, TheCameraLooksWhereItsObjectPoints)
    {
        Scene scene;
        AddCube(scene, { 10, 0, 0 }, Plain(kRed));
        AddCube(scene, { 0, 10, 0 }, Plain(kGreen));
        AddCube(scene, { 0, 0, -10 }, Plain(kBlue));
        Entity camera = AddCamera(scene, { 0, 0, 0 });
        auto& transform = camera.GetComponent<TransformComponent>();
        transform.Scale = { 1, 4, 9 }; // A camera has no size
        Render(scene);
        EXPECT_GT(ReadMiddle()[2], 200);
        transform.Rotation = glm::quat(glm::vec3(0, -glm::half_pi<float>(), 0)); // Turned to the right
        Render(scene);
        EXPECT_GT(ReadMiddle()[0], 200);
        transform.Rotation = glm::quat(glm::vec3(glm::half_pi<float>(), 0, 0)); // Looking up
        Render(scene);
        EXPECT_GT(ReadMiddle()[1], 200);

        // On a parent, it goes where the parent goes.
        Entity head = scene.CreateEntity("Head");
        head.GetComponent<TransformComponent>().Rotation = glm::quat(glm::vec3(0, -glm::half_pi<float>(), 0));
        transform.Rotation = glm::quat(glm::vec3(0, 0, 0));
        ASSERT_TRUE(scene.SetParent(camera, head, false));
        Render(scene);
        EXPECT_GT(ReadMiddle()[0], 200);

        camera.GetComponent<CameraComponent>().Primary = false;
        EXPECT_FALSE(SceneRenderer::FindCamera(scene, 1.0f));
    }

    TEST_P(SceneRendererTest, ChildrenFollowAndHiddenOnesDisappear)
    {
        Scene scene;
        AddCamera(scene, { 0, 0, 5 });
        Entity parent = scene.CreateEntity("Parent");
        Entity cube = AddCube(scene, { 10, 0, 0 }, Plain(kRed));
        ASSERT_TRUE(scene.SetParent(cube, parent, false));
        Render(scene);
        EXPECT_EQ(ReadMiddle()[0], 0);
        parent.GetComponent<TransformComponent>().Position = { -10, 0, 0 };
        Render(scene);
        EXPECT_GT(ReadMiddle()[0], 200);
        cube.GetComponent<MeshRendererComponent>().Visible = false;
        Render(scene);
        EXPECT_EQ(ReadMiddle()[0], 0);
    }

    TEST_P(SceneRendererTest, TheLightShinesWhereItsObjectPoints)
    {
        Scene scene;
        AddCamera(scene, { 0, 0, 5 });
        AddCube(scene, { 0, 0, 0 }, AssetRegistry::Get().Add(Material::Create()));
        Render(scene);
        const int byDefault = ReadMiddle()[1];
        EXPECT_GT(byDefault, 100); // A scene without a light is not black

        Entity sun = scene.CreateEntity("Sun");
        auto& light = sun.AddComponent<DirectionalLightComponent>();
        light.AmbientIntensity = 0.0f;
        light.Color = { 1, 0, 0 };
        Render(scene);
        EXPECT_GT(ReadMiddle()[0], 200);
        EXPECT_EQ(ReadMiddle()[1], 0);
        sun.GetComponent<TransformComponent>().Rotation = glm::quat(glm::vec3(0, glm::pi<float>(), 0));
        Render(scene);
        EXPECT_EQ(ReadMiddle()[0], 0);
    }

    TEST_P(SceneRendererTest, LampsShineFromWhereTheirObjectIs)
    {
        Scene scene;
        AddCamera(scene, { 0, 0, 5 });
        AddCube(scene, { 0, 0, 0 }, AssetRegistry::Get().Add(Material::Create()));
        auto& sun = scene.CreateEntity("Sun").AddComponent<DirectionalLightComponent>();
        sun.Intensity = sun.AmbientIntensity = 0.0f;

        Entity holder = scene.CreateEntity("Holder"), object = scene.CreateEntity("Lamp");
        ASSERT_TRUE(scene.SetParent(object, holder, false));
        auto& lamp = object.AddComponent<LampComponent>();
        lamp.Color = { 1, 0, 0 };
        lamp.Intensity = 0.7f;
        holder.GetComponent<TransformComponent>().Position = { 0, 0, 1.5f };
        holder.GetComponent<TransformComponent>().Scale = { 5, 5, 5 }; // Lamps have no size
        Render(scene);
        EXPECT_GT(ReadMiddle()[0], 200);
        EXPECT_EQ(ReadMiddle()[1], 0);
        holder.GetComponent<TransformComponent>().Position = { 0, 0, -1.5f };
        Render(scene);
        EXPECT_EQ(ReadMiddle()[0], 0);

        holder.GetComponent<TransformComponent>().Position = { 0, 0, 1.5f };
        lamp.Shape = LampShape::Spot; // Objects look along -Z
        Render(scene);
        EXPECT_GT(ReadMiddle()[0], 200);
        holder.GetComponent<TransformComponent>().Rotation = glm::quat(glm::vec3(0, glm::pi<float>(), 0));
        Render(scene);
        EXPECT_EQ(ReadMiddle()[0], 0);
    }

    TEST_P(SceneRendererTest, TheStrongestSunIsTheSunAndOthersAddLight)
    {
        Scene scene;
        AddCamera(scene, { 0, 0, 5 });
        AddCube(scene, { 0, 0, 0 }, AssetRegistry::Get().Add(Material::Create()));
        for (const float intensity : { 0.3f, 0.5f, 0.2f })
        {
            auto& sun = scene.CreateEntity("Sun").AddComponent<DirectionalLightComponent>();
            sun.Color = { intensity == 0.2f, intensity == 0.5f, intensity == 0.3f };
            sun.Intensity = intensity;
            sun.AmbientIntensity = intensity == 0.5f ? 0.0f : 100.0f; // Only the sun's sky counts
        }
        EXPECT_FLOAT_EQ(SceneRenderer::FindLight(scene).Intensity, 0.5f);
        Render(scene);
        const Color color = ReadMiddle();
        EXPECT_NEAR(color[1], 188, 6); // Linear 0.5
        EXPECT_NEAR(color[2], 149, 6); // 0.3
        EXPECT_NEAR(color[0], 124, 6); // 0.2
    }

    // Only the sun has a shadow map. A stronger light that needs none must not take its place, or it
    // would shine through all walls.
    TEST_P(SceneRendererTest, ALightWithoutShadowsIsOnlyTheSunIfThereIsNoOther)
    {
        Scene scene;
        AddCamera(scene, { 0, 0, 5 });
        AddCube(scene, { 0, 0, 0 }, AssetRegistry::Get().Add(Material::Create()));
        auto& sun = scene.CreateEntity("Sun").AddComponent<DirectionalLightComponent>();
        sun.Color = { 0, 1, 0 };
        sun.Intensity = 0.3f;
        sun.AmbientIntensity = 0.0f;
        auto& glow = scene.CreateEntity("Glow").AddComponent<DirectionalLightComponent>();
        glow.Color = { 1, 0, 0 };
        glow.Intensity = 0.5f;
        glow.AmbientIntensity = 100.0f;
        glow.CastsShadows = false;
        SceneLight light = SceneRenderer::FindLight(scene);
        EXPECT_FLOAT_EQ(light.Intensity, 0.3f);
        EXPECT_TRUE(light.CastsShadows);
        Render(scene);
        const Color color = ReadMiddle();
        EXPECT_NEAR(color[0], 188, 6); // Linear 0.5: the glow still shines
        EXPECT_NEAR(color[1], 149, 6); // 0.3
        EXPECT_NEAR(color[2], 0, 6);   // The glow's sky doesn't count

        scene.GetRegistry().get<DirectionalLightComponent>(scene.FindEntityByName("Sun")).CastsShadows = false;
        light = SceneRenderer::FindLight(scene);
        EXPECT_FLOAT_EQ(light.Intensity, 0.5f);
        EXPECT_FALSE(light.CastsShadows);
    }

    // The shortest way to get a scene on the screen.
    TEST_P(SceneRendererTest, OneCallDrawsAScene)
    {
        const auto render = [this](Scene& scene) {
            EXPECT_EQ(Renderer::BeginFrame({ Target.get() }), FrameResult::Success);
            const bool result = SceneRenderer::Render(scene, glm::vec4(0, 0, 1, 1));
            EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            return result;
        };
        Scene scene;
        AddCube(scene, { 0, 0, 0 }, Plain(kRed));
        EXPECT_FALSE(render(scene)); // No camera
        EXPECT_EQ(ReadMiddle(), (Color{ 0, 0, 255, 255 }));

        Entity camera = AddCamera(scene, { 3, 4, 5 });
        camera.GetComponent<TransformComponent>().LookAt({ 0, 0, 0 });
        EXPECT_TRUE(render(scene));
        EXPECT_GT(ReadMiddle()[0], 200);
        EXPECT_EQ(Read(2, 2), (Color{ 0, 0, 255, 255 }));
    }

    TEST_P(SceneRendererTest, EveryPartCanHaveItsOwnMaterial)
    {
        // Two squares side by side as two parts of one mesh, and a third part without a material.
        std::vector<MeshVertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<SubMesh> parts;
        for (uint32_t i = 0; i < 3; ++i)
        {
            const float x = i * 1.2f - 1.7f;
            for (const glm::vec2 corner : { glm::vec2(0, 0), { 1, 0 }, { 1, 1 }, { 0, 1 } })
                vertices.push_back({ { x + corner.x, corner.y - 0.5f, 0 }, { 0, 0, 1 }, corner });
            for (const uint32_t index : { 0, 1, 2, 2, 3, 0 })
                indices.push_back(i * 4 + index);
            parts.push_back({ i * 6, 6 });
        }
        const AssetID mesh = AssetRegistry::Get().Add(Mesh::Create(MeshData::Pack(vertices, indices, parts)));

        Scene scene;
        AddCamera(scene, { 0, 0, 0 }, CameraProjection::Orthographic);
        auto& renderer = scene.CreateEntity("Mesh").AddComponent<MeshRendererComponent>(mesh);
        renderer.MaterialIDs = { Plain(kRed), Plain(kGreen) };
        Render(scene);
        EXPECT_GT(Read(18, kMiddle)[0], 200);
        EXPECT_GT(Read(kMiddle, kMiddle)[1], 200);
        EXPECT_GT(Read(78, kMiddle)[1], 200); // The last one repeats
        EXPECT_EQ(Read(78, kMiddle)[0], 0);

        AssetRegistry::Get().Reload(mesh); // Made in code, so there is nothing to load again
        EXPECT_TRUE(AssetRegistry::Get().GetMesh(mesh));
    }

    TEST_P(SceneRendererTest, ThousandsOfObjectsAreCollectedOnSeveralThreads)
    {
        MeshData twoParts = MeshData::CreateCube();
        ASSERT_EQ(twoParts.Levels.size(), 1u);
        const SubMesh whole = twoParts.Levels[0].SubMeshes[0];
        twoParts.Levels[0].SubMeshes = { { whole.FirstIndex, whole.IndexCount / 2 }, { whole.FirstIndex + whole.IndexCount / 2, whole.IndexCount / 2 } };
        const AssetID mesh = AssetRegistry::Get().Add(Mesh::Create(twoParts));
        const AssetID red = Plain({ 1, 0, 0, 1 }), green = Plain({ 0, 1, 0, 1 });

        Scene scene;
        AddCamera(scene, { 0, 0, 5 });
        for (int i = 0; i < 5000; ++i) // Every second one is behind the camera.
        {
            Entity cube = AddCube(scene, { 0, 0, i % 2 ? 10 + i : -i * 0.001f }, red);
            auto& renderer = cube.GetComponent<MeshRendererComponent>();
            renderer.MeshID = mesh;
            renderer.MaterialIDs.push_back(green);
        }
        // This one has to be loaded, which only the main thread can do.
        Entity late = AddCube(scene, { 1.5f, 0, 0 }, {});
        late.GetComponent<MeshRendererComponent>().MeshID = BuiltinAssets::Sphere;

        for (int frame = 0; frame < 2; ++frame)
        {
            Render(scene);
            const auto& stats = Renderer3D::GetStats();
            EXPECT_EQ(stats.Meshes, 10001u);
            EXPECT_EQ(stats.Culled, 5000u);
            EXPECT_EQ(stats.DrawCalls, 3u);
        }
    }

    // The goal of the roadmap's phase 4.
    TEST_P(SceneRendererTest, AMixedSceneLooksTheSameAfterSavingAndLoading)
    {
        MaterialData brick;
        brick.BaseColor = { 0.8f, 0.3f, 0.2f, 1.0f };
        ASSERT_TRUE(SaveMaterial(Folder / "brick.material.json", brick));
        MaterialData glass;
        glass.Surface = MaterialSurface::SeeThrough;
        glass.BaseColor = { 0.5f, 0.8f, 1.0f, 0.4f };
        glass.Roughness = 0.1f;
        ASSERT_TRUE(SaveMaterial(Folder / "glass.material.json", glass));
        ASSERT_TRUE(SaveMesh(Folder / "ball.mesh", MeshData::CreateSphere()));
        auto& assets = AssetRegistry::Get();
        ASSERT_TRUE(assets.Open(Folder));
        assets.AssignMissingIDs();
        const AssetID brickID = assets.FindByPath("brick.material.json"), glassID = assets.FindByPath("glass.material.json"),
                      ballID = assets.FindByPath("ball.mesh");
        ASSERT_TRUE(brickID && glassID && ballID);

        const std::string file = (Folder / "mixed.scene.json").u8string();
        std::vector<Color> before;
        {
            Scene scene;
            Entity camera = AddCamera(scene, { 1, 1.5f, 4 });
            camera.GetComponent<TransformComponent>().Rotation = glm::quat(glm::vec3(-0.35f, 0.2f, 0));
            camera.GetComponent<CameraComponent>().FieldOfView = 1.2f;
            camera.GetComponent<CameraComponent>().PerspectiveNear = 0.5f;
            Entity sun = scene.CreateEntity("Sun");
            sun.GetComponent<TransformComponent>().Rotation = glm::quat(glm::vec3(-0.9f, 0.5f, 0));
            auto& light = sun.AddComponent<DirectionalLightComponent>();
            light.Color = { 1, 0.9f, 0.7f };
            light.Intensity = 1.5f;
            light.AmbientColor = { 0.5f, 0.6f, 1.0f };
            light.AmbientIntensity = 0.4f;
            Entity floor = AddCube(scene, { 0, -1, 0 }, {});
            floor.GetComponent<MeshRendererComponent>().MeshID = BuiltinAssets::Plane;
            floor.GetComponent<TransformComponent>().Scale = { 5, 1, 5 };
            Entity cube = AddCube(scene, { -0.7f, -0.4f, 0 }, brickID);
            cube.GetComponent<TransformComponent>().Rotation = glm::quat(glm::vec3(0, 0.6f, 0));
            Entity ball = AddCube(scene, { 1.2f, 0, 0 }, glassID);
            ball.GetComponent<MeshRendererComponent>().MeshID = ballID;
            ASSERT_TRUE(scene.SetParent(ball, cube, false));
            AddCube(scene, { 0, 1, 0 }, brickID).GetComponent<MeshRendererComponent>().Visible = false;
            AddSprite(scene, { 0.3f, 0, -1 }, { 0.2f, 0.9f, 0.3f, 1 });
            AddSprite(scene, { -0.7f, 0, 1.2f }, { 0.9f, 0.9f, 0.1f, 0.5f });
            Render(scene);
            before = ReadGrid();
            SceneSerializer serializer(&scene);
            ASSERT_TRUE(serializer.Serialize(file));
        }
        EXPECT_GT(std::set<Color>(before.begin(), before.end()).size(), 8u); // Not just a blank picture

        assets.Close(); // Everything has to come from the files
        ASSERT_TRUE(assets.Open(Folder));
        Scene loaded;
        SceneSerializer serializer(&loaded);
        ASSERT_TRUE(serializer.Deserialize(file));
        Render(loaded);
        EXPECT_EQ(ReadGrid(), before);

        // A copy, as play mode makes one, looks the same too.
        const auto copy = Scene::Copy(std::shared_ptr<Scene>(&loaded, [](Scene*) {}));
        Render(*copy);
        EXPECT_EQ(ReadGrid(), before);
    }

    // Files that change while the program runs, as they do when an artist saves again.
    TEST_P(SceneRendererTest, ReplacedAssetsShowUpInTheNextFrame)
    {
        MaterialData paint;
        paint.Shading = MaterialShading::Unlit;
        paint.BaseColor = kRed;
        const auto materialFile = Folder / "paint.material.json", meshFile = Folder / "shape.mesh";
        ASSERT_TRUE(SaveMaterial(materialFile, paint));
        ASSERT_TRUE(SaveMesh(meshFile, MeshData::CreateCube()));
        auto& assets = AssetRegistry::Get();
        ASSERT_TRUE(assets.Open(Folder));
        assets.AssignMissingIDs();
        const AssetID material = assets.FindByPath("paint.material.json"), mesh = assets.FindByPath("shape.mesh");

        Scene scene;
        AddCamera(scene, { 0, 0, 5 });
        AddCube(scene, { 0, 0, 0 }, material).GetComponent<MeshRendererComponent>().MeshID = mesh;
        // Frames that still wait for the GPU use the old versions, so swap them again and again.
        for (int round = 0; round < 6; ++round)
        {
            const bool green = round % 2 != 0;
            paint.BaseColor = green ? kGreen : kRed;
            ASSERT_TRUE(SaveMaterial(materialFile, paint));
            ASSERT_TRUE(SaveMesh(meshFile, green ? MeshData::CreateSphere() : MeshData::CreateCube()));
            assets.Reload(material);
            assets.Reload(mesh);
            Render(scene);
            Render(scene);
            EXPECT_GT(ReadMiddle()[green ? 1 : 0], 200) << "round " << round;
            EXPECT_EQ(ReadMiddle()[green ? 0 : 1], 0) << "round " << round;
        }

        // Everything can go and come back, as it does when another project is opened.
        assets.ReleaseGraphics();
        Render(scene);
        EXPECT_GT(ReadMiddle()[1], 200);
    }

    TEST_P(SceneRendererTest, TheWindowCanBeResizedAndMinimised)
    {
        Scene scene;
        AddCamera(scene, { 0, 0, 5 });
        AddCube(scene, { 0, 0, 0 }, Plain(kRed));
        AddSprite(scene, { 1, 0, 1 }, kGreen);
        const auto renderToWindow = [&] {
            const FrameResult result = Renderer::BeginFrame({ nullptr, true });
            if (result != FrameResult::Success)
                return result;
            EXPECT_EQ(Renderer::GetFrameWidth(), Host->GetFramebufferSize().Width);
            const auto view = SceneRenderer::FindCamera(scene, static_cast<float>(Renderer::GetFrameWidth()) / Renderer::GetFrameHeight());
            SceneRenderer::Render(scene, *view);
            return Renderer::EndFrame();
        };
        auto* native = static_cast<GLFWwindow*>(Host->GetNativeWindow());
        for (int round = 0; round < 3; ++round)
        {
            for (const int width : { 200, 640, 320 })
            {
                glfwSetWindowSize(native, width, 150 + round * 40);
                Host->PollEvents();
                EXPECT_EQ(renderToWindow(), FrameResult::Success);
                EXPECT_EQ(renderToWindow(), FrameResult::Success);
            }
            glfwIconifyWindow(native);
            Host->PollEvents();
            EXPECT_EQ(renderToWindow(), FrameResult::Skipped);
            Render(scene); // Drawing into an image goes on
            EXPECT_GT(ReadMiddle()[0], 200);
            glfwRestoreWindow(native);
            Host->PollEvents();
            EXPECT_EQ(renderToWindow(), FrameResult::Success);
        }
    }

    TEST_P(SceneRendererTest, MemoryStaysTheSameOverManyScenes)
    {
        const auto playOnce = [&](int round) {
            Scene scene;
            AddCamera(scene, { 0, 0, 5 });
            AddCube(scene, { 0, 0, 0 }, Plain(kRed));
            AddSprite(scene, { 1, 0, 1 }, kGreen);
            const auto texture = Texture2D::Create(512, 512);
            const std::vector<uint8_t> pixels(512 * 512 * 4, 255);
            texture->SetData(pixels.data(), static_cast<uint32_t>(pixels.size()));
            MaterialData data;
            data.BaseColorTexture = AssetRegistry::Get().Add(texture);
            AddCube(scene, { 0, 1, 0 }, AssetRegistry::Get().Add(Material::Create(data)))
                .GetComponent<MeshRendererComponent>().MeshID = AssetRegistry::Get().Add(Mesh::Create(MeshData::CreateSphere(64, 64)));
            Target->Resize(kSize + round % 5 * 64, kSize + round % 3 * 64);
            Render(scene);
            AssetRegistry::Get().Close();
        };
        for (int round = 0; round < 30; ++round) // Until everything that is kept has its full size
            playOnce(round);
        const uint64_t before = Renderer::GetDevice()->QueryVideoMemory().Used;
        for (int round = 0; round < 60; ++round)
            playOnce(round);
        // One round makes more than 1 MB, so a leak would add at least 60. On OpenGL the number
        // includes other programs, so there this only checks that nothing fails.
        if (GetParam() == RendererAPI::Vulkan)
            EXPECT_LE(Renderer::GetDevice()->QueryVideoMemory().Used, before + (16ull << 20));
    }

    TEST_P(SceneRendererTest, SpritesOutOfViewAreLeftOutWithoutAnyoneNoticing)
    {
        for (const auto projection : { CameraProjection::Orthographic, CameraProjection::Perspective })
        {
            Scene scene;
            AddCamera(scene, { 0, 0, 5 }, projection);
            // A small, turned and slanted parent, so its children are pulled out of shape.
            Entity parent = scene.CreateEntity("Parent");
            parent.GetComponent<TransformComponent>().Scale = { 4.0f, 0.5f, 1.0f };
            parent.GetComponent<TransformComponent>().SetRotationZ(0.6f);
            std::mt19937 random(3);
            const auto number = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); };
            for (int i = 0; i < 600; ++i)
            {
                Entity sprite = AddSprite(scene, { number(-12, 12), number(-12, 12), number(-4, 4) },
                                          { number(0, 1), number(0, 1), number(0, 1), 1.0f }, static_cast<float>(i % 5));
                auto& transform = sprite.GetComponent<TransformComponent>();
                transform.Scale = { number(-2, 2), number(-2, 2), 1.0f };
                transform.SetRotationZ(number(-3, 3));
                if (i % 7 == 0)
                    transform.Rotation.x = number(-1, 1);
                if (i % 3 == 0)
                    ASSERT_TRUE(sprite.SetParent(parent, false));
            }

            auto& options = Renderer3D::GetOptions();
            options.Culling = false;
            Renderer2D::ResetStats();
            Render(scene);
            const auto everything = ReadGrid();
            EXPECT_EQ(Renderer2D::GetStats().QuadCount, 600u);

            options.Culling = true;
            Renderer2D::ResetStats();
            Render(scene);
            EXPECT_EQ(ReadGrid(), everything);
            EXPECT_LT(Renderer2D::GetStats().QuadCount, 300u);
            EXPECT_GT(Renderer2D::GetStats().QuadCount, 20u);
        }
    }

    INSTANTIATE_TEST_SUITE_P(Backends, SceneRendererTest, ::testing::ValuesIn(Backends()), BackendName);

}
