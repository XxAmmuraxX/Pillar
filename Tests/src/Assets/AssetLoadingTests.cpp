#include "AssetTestFolder.h"
// AssetLoadingTests: each asset is loaded once and shared, and one that can't be loaded is reported once.
#include "Pillar/Assets/MaterialFile.h"
#include "Pillar/Assets/MeshFile.h"
#include "Pillar/Audio/AudioBuffer.h"
#include "Pillar/Audio/AudioEngine.h"
#include "Pillar/ECS/Components/Rendering/AnimationClip.h"
#include "Pillar/Renderer/OrthographicCamera.h"
#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include "Pillar/Renderer/Renderer2D.h"
#include "Pillar/Renderer/Texture.h"
#include "Pillar/Utils/AssetManager.h"
#include "../Renderer/BackendFixture.h"
#include <chrono>
#include <thread>

using namespace Pillar;

namespace {

    std::string Text(std::initializer_list<int> bytes)
    {
        std::string text;
        for (const int byte : bytes)
            text += static_cast<char>(byte);
        return text;
    }

    // A 1x1 image: an 18-byte TGA header, then the pixel as blue, green, red.
    std::string Tga(int r, int g, int b)
    {
        return Text({ 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 24, 0, b, g, r });
    }

    // 8-bit mono with four samples.
    std::string Wav()
    {
        return "RIFF" + Text({ 40, 0, 0, 0 }) + "WAVEfmt " + Text({ 16, 0, 0, 0, 1, 0, 1, 0, 0x40, 0x1f, 0, 0, 0x40, 0x1f, 0, 0, 1, 0, 8, 0 }) +
               "data" + Text({ 4, 0, 0, 0, 128, 129, 128, 127 });
    }

    const char* const Clip = R"({ "name": "walk", "frames": [ { "texturePath": "a.tga", "duration": 0.5 } ] })";

}

// The asset folder and the graphics device are separate fixtures, so this holds one of each.
class AssetTextureTests : public AssetTests::AssetFolderTest, public ::testing::WithParamInterface<RendererAPI>
{
protected:
    std::unique_ptr<Window> Host;

    void SetUp() override
    {
        AssetFolderTest::SetUp();
        WindowProps props("Pillar asset test", 160, 128, false);
        props.API = GetParam();
#ifdef PIL_VULKAN
        VK::Device::ValidationErrors = 0;
#endif
        Host = Window::Create(props);
        ASSERT_TRUE(Renderer::Init(*Host));
    }

    void TearDown() override
    {
        Renderer::Shutdown();
        Host.reset();
#ifdef PIL_VULKAN
        EXPECT_EQ(VK::Device::ValidationErrors.load(), 0u);
#endif
        AssetFolderTest::TearDown();
    }

    BackendTests::Color Draw(const std::shared_ptr<Texture2D>& texture)
    {
        FramebufferSpecification spec;
        spec.Width = spec.Height = 16;
        const auto target = Framebuffer::Create(spec);
        RenderPassInfo pass;
        pass.Target = target.get();
        pass.ClearColor = true;
        EXPECT_EQ(Renderer::BeginFrame(pass), FrameResult::Success);
        const OrthographicCamera camera(-1.0f, 1.0f, -1.0f, 1.0f);
        Renderer2D::BeginScene(camera);
        Renderer2D::DrawQuad(glm::vec2(0.0f), glm::vec2(2.0f), glm::vec4(1.0f), texture);
        Renderer2D::EndScene();
        EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
        return BackendTests::ReadPixel(*target, 1, 1);
    }
};

TEST_P(AssetTextureTests, TextureIsLoadedOnceAndSurvivesARename)
{
    const AssetID red = Add(u8"textures/červená.tga", 1, Tga(255, 0, 0));
    ASSERT_TRUE(Registry.Open(Root));

    const auto texture = Registry.GetTexture(red);
    ASSERT_TRUE(texture);
    EXPECT_EQ(texture->GetWidth(), 1u);
    EXPECT_EQ(Registry.GetTexture(red), texture);
    EXPECT_EQ(Draw(texture), (BackendTests::Color{ 255, 0, 0, 255 }));

    ASSERT_TRUE(Registry.Move(std::filesystem::u8path(u8"textures/červená.tga"), "red.tga"));
    EXPECT_EQ(Registry.GetTexture(red), texture);
    ASSERT_TRUE(Registry.Open(Root)); // As after a restart
    EXPECT_NE(Registry.GetTexture(red), texture);
    EXPECT_EQ(Draw(Registry.GetTexture(red)), (BackendTests::Color{ 255, 0, 0, 255 }));
    EXPECT_EQ(Log.CountProblems(), 0) << Log.GetText();
}

TEST_P(AssetTextureTests, ImportSettingsDecideBetweenHardAndSmoothPixels)
{
    // Two pixels side by side, red and green, enlarged to 16.
    const std::string image = Text({ 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 1, 0, 24, 0, 0, 0, 255, 0, 255, 0 });
    const AssetID hard = Add("hard.tga", 1, image), smooth = Add("smooth.tga", 2, image);
    auto meta = LoadAssetMeta(File("smooth.tga"));
    ASSERT_TRUE(meta);
    meta->Texture.Style = TextureStyle::Smooth;
    ASSERT_TRUE(SaveAssetMeta(File("smooth.tga"), *meta));
    ASSERT_TRUE(Registry.Open(Root));

    EXPECT_EQ(Draw(Registry.GetTexture(hard)), (BackendTests::Color{ 255, 0, 0, 255 }));
    const auto blended = Draw(Registry.GetTexture(smooth));
    EXPECT_GT(blended[0], 50);
    EXPECT_GT(blended[1], 50);
    EXPECT_EQ(Log.CountProblems(), 0) << Log.GetText();
}

TEST_P(AssetTextureTests, FailuresShowThePlaceholderAndAreLoggedOnce)
{
    const AssetID broken = Add("broken.png", 0xb0, "not an image");
    const AssetID gone = Add("gone.png", 0xb1);
    const AssetID sound = Add("sound.wav", 0xb2, Wav());
    const AssetID unknown(0xb3);
    std::filesystem::remove(File("gone.png"));
    ASSERT_TRUE(Registry.Open(Root));

    const auto placeholder = AssetManager::GetMissingTexture();
    for (const AssetID id : { broken, gone, sound, unknown })
    {
        EXPECT_EQ(Registry.GetTexture(id), placeholder);
        const int problems = Log.CountProblems();
        for (int frame = 0; frame < 100; ++frame)
            EXPECT_EQ(Registry.GetTexture(id), placeholder);
        Registry.ReleaseUnused();
        EXPECT_EQ(Registry.GetTexture(id), placeholder);
        EXPECT_EQ(Log.CountProblems(), problems) << Log.GetText();
        EXPECT_EQ(Log.Count("error Asset " + id.ToString()), 1) << Log.GetText();
    }
    EXPECT_EQ(Draw(Registry.GetTexture(unknown)), (BackendTests::Color{ 255, 0, 255, 255 }));

    // Repaired files are picked up by the next scan
    Write("broken.png", Tga(0, 255, 0));
    Write("gone.png", Tga(0, 0, 255));
    ASSERT_TRUE(Registry.Scan());
    EXPECT_EQ(Draw(Registry.GetTexture(broken)), (BackendTests::Color{ 0, 255, 0, 255 }));
    EXPECT_EQ(Draw(Registry.GetTexture(gone)), (BackendTests::Color{ 0, 0, 255, 255 }));
}

TEST_P(AssetTextureTests, NoAssetIsNotAnError)
{
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_FALSE(Registry.GetTexture(AssetID()));
    EXPECT_EQ(Log.CountProblems(), 0);
}

TEST_P(AssetTextureTests, ReleaseUnusedKeepsWhatIsHeld)
{
    const AssetID a = Add("a.tga", 1, Tga(1, 1, 1)), b = Add("b.tga", 2, Tga(2, 2, 2));
    ASSERT_TRUE(Registry.Open(Root));
    const auto held = Registry.GetTexture(a);
    const std::weak_ptr<Texture2D> unused = Registry.GetTexture(b);
    EXPECT_FALSE(unused.expired());
    Registry.ReleaseUnused();
    EXPECT_TRUE(unused.expired());
    EXPECT_EQ(Registry.GetTexture(a), held);
    EXPECT_TRUE(Registry.GetTexture(b));
}

TEST_P(AssetTextureTests, TexturesAreGoneBeforeTheDevice)
{
    const AssetID a = Add("a.tga", 1, Tga(255, 0, 0)), missing(2);
    ASSERT_TRUE(Registry.Open(Root));
    const std::weak_ptr<Texture2D> texture = Registry.GetTexture(a), placeholder = Registry.GetTexture(missing);
    Renderer::Shutdown();
    EXPECT_TRUE(texture.expired());
    EXPECT_TRUE(placeholder.expired());

    // Nothing loads or fails without a device, and everything loads again with the next one
    const int problems = Log.CountProblems();
    EXPECT_FALSE(Registry.GetTexture(a));
    EXPECT_FALSE(Registry.GetTexture(AssetID(3)));
    ASSERT_TRUE(Registry.Scan());
    EXPECT_EQ(Log.CountProblems(), problems);

    // A window takes one device in its lifetime
    Host.reset();
    WindowProps props("Pillar asset test", 160, 128, false);
    props.API = GetParam();
    Host = Window::Create(props);
    ASSERT_TRUE(Renderer::Init(*Host));
    EXPECT_EQ(Draw(Registry.GetTexture(a)), (BackendTests::Color{ 255, 0, 0, 255 }));
}

TEST_P(AssetTextureTests, FilesChangedOnDiskAreLoadedAgain)
{
    const AssetID image = Add("a.tga", 1, Tga(255, 0, 0)), other = Add("b.tga", 2, Tga(0, 0, 0));
    ASSERT_TRUE(Registry.Open(Root));
    EXPECT_EQ(Draw(Registry.GetTexture(image)), (BackendTests::Color{ 255, 0, 0, 255 }));
    const auto untouched = Registry.GetTexture(other);

    Write("a.tga", Tga(0, 255, 0));
    std::filesystem::last_write_time(File("a.tga"), std::filesystem::last_write_time(File("b.tga")) + std::chrono::seconds(2));
    ASSERT_TRUE(Registry.Scan());
    EXPECT_EQ(Draw(Registry.GetTexture(image)), (BackendTests::Color{ 0, 255, 0, 255 }));
    EXPECT_EQ(Registry.GetTexture(other), untouched);
}

TEST_P(AssetTextureTests, SpriteDrawsItsAssetUnlessCodeGivesItATexture)
{
    SpriteComponent sprite;
    EXPECT_FALSE(sprite.GetTexture());
    // A file outside the asset folder, or with no folder open, still loads by its path.
    Write("../outside.tga", Tga(255, 0, 0));
    sprite.TextureID = Registry.Resolve((Base / "outside.tga").u8string());
    EXPECT_EQ(Draw(sprite.GetTexture()), (BackendTests::Color{ 255, 0, 0, 255 }));

    sprite.Texture = Texture2D::Create(1, 1);
    EXPECT_EQ(sprite.GetTexture(), sprite.Texture);
}

TEST_P(AssetTextureTests, PreloadedAssetsAreReadyBeforeTheyAreUsed)
{
    const AssetID red = Add("red.tga", 1, Tga(255, 0, 0)), green = Add("green.tga", 2, Tga(0, 255, 0)),
                  blue = Add("blue.tga", 3, Tga(0, 0, 255)), ball = Add("ball.mesh", 4);
    ASSERT_TRUE(SaveMesh(File("ball.mesh"), MeshData::CreateSphere()));
    MaterialData paint;
    paint.BaseColorTexture = green;
    const AssetID material = Add("paint.material.json", 5, SerializeMaterial(paint));
    const AssetID clip = Add("walk.anim.json", 6,
        R"({ "name": "walk", "frames": [ { "texture": "0000000000000003", "duration": 0.5 } ] })");
    ASSERT_TRUE(Registry.Open(Root));

    Registry.Preload({ red, ball, material, clip, AssetID(), AssetID(0xbad), BuiltinAssets::Cube });
    EXPECT_EQ(Registry.GetPreloadCount(), 4u); // The green and blue textures belong to the material and the animation
    Registry.Preload({ red, ball });
    EXPECT_EQ(Registry.GetPreloadCount(), 4u);
    for (int i = 0; i < 1000 && Registry.GetPreloadCount(); ++i)
    {
        Registry.FinishPreloads();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_EQ(Registry.GetPreloadCount(), 0u);

    // The files are not needed any more.
    for (const char* file : { "red.tga", "green.tga", "blue.tga", "ball.mesh" })
        std::filesystem::remove(File(file));
    EXPECT_EQ(Draw(Registry.GetTexture(red)), (BackendTests::Color{ 255, 0, 0, 255 }));
    EXPECT_EQ(Draw(Registry.GetTexture(green)), (BackendTests::Color{ 0, 255, 0, 255 }));
    EXPECT_EQ(Draw(Registry.GetTexture(blue)), (BackendTests::Color{ 0, 0, 255, 255 }));
    EXPECT_TRUE(Registry.GetMesh(ball));
    EXPECT_EQ(Log.CountProblems(), 0) << Log.GetText();
}

TEST_P(AssetTextureTests, PreloadsCanBeUsedReplacedAndDroppedAtAnyMoment)
{
    std::vector<AssetID> textures;
    for (int i = 0; i < 100; ++i)
        textures.push_back(Add("t" + std::to_string(i) + ".tga", i + 1, Tga(i, 0, 0)));
    const AssetID broken = Add("broken.png", 0xb0, "not an image");
    ASSERT_TRUE(Registry.Open(Root));

    for (int round = 0; round < 5; ++round)
    {
        // Some are done, some are being read and some have not begun.
        Registry.Preload(textures);
        for (size_t i = textures.size(); i-- > 0; i -= std::min<size_t>(i, 6))
            EXPECT_EQ(Draw(Registry.GetTexture(textures[i]))[0], i);
        Registry.Preload(textures);
        Write("t50.tga", Tga(200 + round, 0, 0));
        Registry.Reload(textures[50]);
        EXPECT_EQ(Draw(Registry.GetTexture(textures[50]))[0], 200 + round);
        Registry.Preload(textures);
        ASSERT_TRUE(Registry.Move(round % 2 ? "moved.tga" : "t1.tga", round % 2 ? "t1.tga" : "moved.tga"));
        EXPECT_EQ(Draw(Registry.GetTexture(textures[1]))[0], 1);
        Write("t50.tga", Tga(50, 0, 0));
        Registry.ReleaseGraphics();
        EXPECT_EQ(Registry.GetPreloadCount(), 0u);
    }
    EXPECT_EQ(Log.CountProblems(), 0) << Log.GetText();

    Registry.Preload({ broken });
    EXPECT_EQ(Registry.GetTexture(broken), AssetManager::GetMissingTexture());
    EXPECT_EQ(Log.Count("can't be loaded"), 1) << Log.GetText();
    Registry.Preload(textures);
    Registry.Close();
}

INSTANTIATE_TEST_SUITE_P(Backends, AssetTextureTests, ::testing::ValuesIn(BackendTests::Backends()), BackendTests::BackendName);

using AssetLoadingTests = AssetTests::AssetFolderTest;

TEST_F(AssetLoadingTests, AnimationIsLoadedOnce)
{
    const AssetID walk = Add(u8"animations/chůze.anim.json", 1, Clip);
    const AssetID cut = Add("animations/cut.anim.json", 2, std::string(Clip).substr(0, 40));
    const AssetID picture = Add("a.tga", 3, Tga(1, 2, 3));
    ASSERT_TRUE(Registry.Open(Root));

    const auto clip = Registry.GetAnimation(walk);
    ASSERT_TRUE(clip);
    EXPECT_EQ(clip->Name, "walk");
    EXPECT_EQ(clip->GetFrameCount(), 1);
    EXPECT_EQ(Registry.GetAnimation(walk), clip);

    for (int i = 0; i < 3; ++i)
    {
        EXPECT_FALSE(Registry.GetAnimation(cut));
        EXPECT_FALSE(Registry.GetAnimation(picture));
        EXPECT_FALSE(Registry.GetAnimation(AssetID(9)));
        EXPECT_FALSE(Registry.GetAnimation(AssetID()));
    }
    for (const AssetID id : { cut, picture, AssetID(9) })
        EXPECT_EQ(Log.Count("error Asset " + id.ToString()), 1) << Log.GetText();
}

TEST_F(AssetLoadingTests, SoundIsLoadedOnceAndAgainAfterAudioRestarts)
{
    AudioEngine::Init();
    if (!AudioEngine::IsInitialized())
        GTEST_SKIP() << "No audio device";
    const AssetID hit = Add(u8"audio/úder.wav", 1, Wav());
    const AssetID broken = Add("audio/broken.wav", 2, "RIFF");
    ASSERT_TRUE(Registry.Open(Root));

    const auto sound = Registry.GetAudio(hit);
    ASSERT_TRUE(sound);
    EXPECT_EQ(sound->GetSampleRate(), 8000);
    EXPECT_EQ(Registry.GetAudio(hit), sound);
    EXPECT_FALSE(Registry.GetAudio(broken));
    EXPECT_FALSE(Registry.GetAudio(broken));
    EXPECT_EQ(Log.Count("error Asset " + broken.ToString()), 1);

    AudioEngine::Shutdown();
    EXPECT_FALSE(Registry.GetAudio(hit));
    AudioEngine::Init();
    const auto again = Registry.GetAudio(hit);
    ASSERT_TRUE(again);
    EXPECT_NE(again, sound);
    EXPECT_NE(again->GetBufferID(), 0u);
    Registry.Close();
    AudioEngine::Shutdown();
}
