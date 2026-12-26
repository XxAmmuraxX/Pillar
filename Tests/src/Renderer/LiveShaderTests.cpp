// Shaders that change while the program runs.

#include "Renderer3DFixture.h"

#include "Pillar/Renderer/EngineShaders.h"
#include "Pillar/Renderer/LiveShaders.h"
#include "Pillar/Renderer/PostProcessing.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace Pillar;

namespace BackendTests {

    static std::string ReadText(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
    }

    TEST(LiveShaderReadingTests, PutsStringsTogether)
    {
        const auto shaders = LiveShaders::Read(R"code(
// constexpr const char* Comment = "no";
#define PIECE R"(
piece "with quotes"; // and more
)" "tail\n"
namespace A {
	constexpr int Number = 3;
	inline constexpr const char* One = "one\n" PIECE R"x(raw )" still)x";
	/* constexpr const char* Two = "no"; */
#undef PIECE
#define PIECE "other"
	constexpr const char* Three = PIECE One;
	const char c = '"';
	constexpr const char Four[] = "four";
}
)code");
        EXPECT_EQ(shaders.size(), 3u);
        EXPECT_EQ(shaders.at("One"), "one\n\npiece \"with quotes\"; // and more\ntail\nraw )\" still");
        EXPECT_EQ(shaders.at("Three"), "other" + shaders.at("One"));
        EXPECT_EQ(shaders.at("Four"), "four");
    }

    // What it reads from the header has to be exactly what the compiler made of it.
    TEST(LiveShaderReadingTests, UnderstandsTheEnginesHeader)
    {
        std::string code = ReadText(PIL_SHADER_HEADER);
        code.erase(std::remove(code.begin(), code.end(), '\r'), code.end());
        const auto shaders = LiveShaders::Read(code);
        for (const EngineShader& shader : EngineShaders)
        {
            ASSERT_TRUE(shaders.count(shader.Name)) << shader.Name;
            EXPECT_EQ(shaders.at(shader.Name), shader.Source) << shader.Name;
        }
    }

    class LiveShaderTest : public Renderer3DTest
    {
    protected:
        std::filesystem::path File;
        std::string Text;

        void SetUp() override
        {
            Renderer3DTest::SetUp();
            File = std::filesystem::temp_directory_path() / ("PillarLiveShaders" + AssetID::Generate().ToString() + ".h");
            Text = ReadText(PIL_SHADER_HEADER);
            Save(Text);
            ASSERT_TRUE(LiveShaders::WatchEngine(File));
        }
        void TearDown() override
        {
            LiveShaders::Stop();
            std::filesystem::remove(File);
            Renderer3DTest::TearDown();
        }

        void Save(const std::string& text)
        {
            std::error_code error;
            const auto before = std::filesystem::last_write_time(File, error);
            std::ofstream(File, std::ios::binary) << text;
            if (!error) // Two versions within one tick of the clock of the file system
                std::filesystem::last_write_time(File, before + std::chrono::seconds(1));
        }

        static std::string Replace(std::string text, const std::string& what, const std::string& with)
        {
            const size_t at = text.find(what);
            EXPECT_NE(at, std::string::npos) << what;
            return at == std::string::npos ? text : text.replace(at, what.size(), with);
        }
    };

    TEST_P(LiveShaderTest, PipelinesDrawWithTheNewText)
    {
        const auto red = Plain({ 0.5f, 0.0f, 0.0f, 1.0f });
        ExpectColor(DrawQuad(red), { 128, 0, 0, 255 });
        EXPECT_FALSE(LiveShaders::UpdateNow()); // Nothing has changed.

        Save(Replace(Text, "    color = min(color * u_LightColor.w,", "    color = color.gbr;\n    color = min(color * u_LightColor.w,"));
        auto change = LiveShaders::UpdateNow();
        ASSERT_TRUE(change);
        EXPECT_EQ(change->Error, "");
        EXPECT_EQ(change->Pipelines, 1u); // Only the one that is in use
        EXPECT_GT(change->Shaders.size(), 5u); // Many are made of the same pieces.
        ExpectColor(DrawQuad(red), { 0, 0, 128, 255 });
        // Pipelines that are made later as well
        ExpectColor(DrawQuad(Plain({ 0.5f, 0.0f, 0.0f, 1.0f }, MaterialSurface::Cutout)), { 0, 0, 128, 255 });

        Save(Text);
        change = LiveShaders::UpdateNow();
        ASSERT_TRUE(change);
        EXPECT_EQ(change->Pipelines, 2u);
        ExpectColor(DrawQuad(red), { 128, 0, 0, 255 });
    }

    TEST_P(LiveShaderTest, MistakesChangeNothing)
    {
        const auto red = Plain({ 0.5f, 0.0f, 0.0f, 1.0f });
        DrawQuad(red);
        const std::string wrong = Replace(Text, "    color = min(color * u_LightColor.w,", "    color = nobodyKnowsThis;\n    color = min(color * u_LightColor.w,");
        Save(wrong);
        auto change = LiveShaders::UpdateNow();
        ASSERT_TRUE(change);
        EXPECT_NE(change->Error.find("nobodyKnowsThis"), std::string::npos) << change->Error;
        EXPECT_EQ(change->Pipelines, 0u);
        ExpectColor(DrawQuad(red), { 128, 0, 0, 255 });
        EXPECT_FALSE(LiveShaders::UpdateNow()); // Says it once

        Save(Replace(wrong, "nobodyKnowsThis", "color.brg"));
        change = LiveShaders::UpdateNow();
        ASSERT_TRUE(change);
        EXPECT_EQ(change->Error, "");
        ExpectColor(DrawQuad(red), { 0, 128, 0, 255 });
    }

    // The same works for everything else that is made of the engine's shaders.
    TEST_P(LiveShaderTest, ScreenEffectsChangeToo)
    {
        auto picture = Framebuffer::Create({ kSize, kSize });
        PostProcessStack stack;
        stack.Init(kSize, kSize);
        const auto gray = std::make_shared<GrayscaleEffect>();
        stack.AddEffect(gray);
        const auto show = [&] {
            Frame([&] {
                RenderPassInfo pass;
                pass.Target = picture.get();
                pass.ClearColor = true;
                pass.ClearColorValue = { 1.0f, 1.0f, 1.0f, 1.0f };
                Commands->BeginRenderPass(pass);
                Commands->EndRenderPass();
            });
            EXPECT_EQ(Renderer::BeginFrame({ Target.get() }), FrameResult::Success);
            stack.Process(picture);
            EXPECT_EQ(Renderer::EndFrame(), FrameResult::Success);
            return Read(kMiddle, kMiddle);
        };
        ExpectColor(show(), { 255, 255, 255, 255 });
        const size_t effect = Text.find("GrayscaleFragment = "), output = Text.find("o_Color = ", effect);
        std::string text = Text;
        text.replace(text.find(';', output), 1, "; o_Color.rgb *= vec3(1.0, 0.0, 0.0);");
        Save(text);
        const auto change = LiveShaders::UpdateNow();
        ASSERT_TRUE(change);
        EXPECT_EQ(change->Error, "");
        EXPECT_EQ(change->Shaders, std::vector<std::string>{ "GrayscaleFragment" });
        ExpectColor(show(), { 255, 0, 0, 255 });
        stack.Shutdown();
    }

    INSTANTIATE_TEST_SUITE_P(Backends, LiveShaderTest, ::testing::ValuesIn(Backends()), BackendName);

}
