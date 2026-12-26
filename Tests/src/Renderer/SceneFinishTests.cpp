// The last steps of a picture: glow, eyes that get used to how bright it is, the curve of film, and noise that hides stripes.

#include "Renderer3DFixture.h"

#include "Pillar/ECS/ComponentRegistry.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Entity.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/Renderer/Eye.h"
#include "Pillar/Renderer/PixelReadback.h"

#include <glm/gtc/packing.hpp>

#include <cmath>
#include <set>

namespace BackendTests {

    namespace {

        SceneLight Darkness()
        {
            SceneLight dark;
            dark.Intensity = dark.AmbientIntensity = 0.0f;
            return dark;
        }

        // Gives off this much light, and gets none.
        std::shared_ptr<Material> Bulb(float strength, const glm::vec3& color = glm::vec3(1.0f))
        {
            MaterialData data;
            data.BaseColor = { 0, 0, 0, 1 };
            data.Emissive = color;
            data.EmissiveStrength = strength;
            return Material::Create(data);
        }

        glm::mat4 At(float x, float y, float size)
        {
            return glm::scale(glm::translate(glm::mat4(1.0f), { x, y, 0 }), glm::vec3(size));
        }

        // As the light that it stands for
        float Light(uint8_t shown) { return SrgbToLinear(glm::vec3(shown / 255.0f)).x; }

        class SceneFinishTest : public Renderer3DTest
        {
        protected:
            void Show(const SceneFinish& finish, const std::function<void()>& draw, Eye* eye = nullptr)
            {
                SceneView view = FlatView();
                view.Finish = finish;
                view.Adapts = eye;
                Render(view, Darkness(), draw);
            }
            Color Show(const SceneFinish& finish, const std::shared_ptr<Material>& material, float size, Eye* eye = nullptr)
            {
                Show(finish, [&] { Renderer3D::DrawMesh(*Quad, 0, *material, At(0, 0, size)); }, eye);
                return Read(kMiddle, kMiddle);
            }
        };

    }

    TEST_P(SceneFinishTest, LampsGlowIntoWhatIsAroundThem)
    {
        const auto bulb = Bulb(100.0f);
        const auto around = [&](float glow, float width) {
            SceneFinish finish;
            finish.Glow = glow;
            finish.GlowWidth = width;
            Show(finish, bulb, 0.125f); // 4 of 64 pixels
            return std::array<int, 3>{ Read(kMiddle, kMiddle)[0], Read(kMiddle + 6, kMiddle)[0], Read(kMiddle + 14, kMiddle)[0] };
        };
        const auto none = around(0.0f, 0.7f), some = around(0.02f, 0.7f), more = around(0.05f, 0.7f), narrow = around(0.02f, 0.1f);
        EXPECT_EQ(none[1], 0);
        EXPECT_GT(some[0], 240) << "The bulb itself stays bright.";
        EXPECT_GT(some[1], 60);
        EXPECT_GT(some[1], some[2]) << "It fades.";
        EXPECT_GT(more[1], some[1] + 10);
        EXPECT_LT(narrow[2], some[2]);

        // The same on all sides, also where nothing is that could be lit.
        SceneFinish finish;
        finish.Glow = 0.02f;
        Show(finish, bulb, 0.125f);
        for (const glm::ivec2 way : { glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) })
            EXPECT_NEAR(Read(kMiddle + way.x * 6 - (way.x < 0), kMiddle + way.y * 6 - (way.y < 0))[0], some[1], 6) << way.x << ", " << way.y;
    }

    TEST_P(SceneFinishTest, GlowMakesNoLight)
    {
        // Where everything is equally bright, as much comes from the neighbours as goes to them.
        SceneFinish finish;
        const auto wall = Plain({ 0.5f, 0.25f, 0.1f, 1 });
        const Color before = Show(finish, wall, 4.0f);
        finish.Glow = 0.3f;
        ExpectColor(Show(finish, wall, 4.0f), before, 1);
        ExpectColor(Read(1, 1), before, 1);
    }

    TEST_P(SceneFinishTest, GlowIsTheSameWithSmoothEdgesAndInSmallPictures)
    {
        // Averaging what the samples look like, instead of their light, would leave next to nothing of a small lamp.
        SceneFinish finish;
        finish.Glow = 0.05f;
        const auto bulb = Bulb(60.0f);
        const auto around = [&](uint32_t samples, float resolution, bool small) {
            Renderer3D::GetOptions().Samples = samples;
            Renderer3D::GetOptions().Resolution = resolution;
            Renderer3D::GetOptions().SmallTarget = small;
            // Its edges are in the middle of pixels.
            Show(finish, [&] { Renderer3D::DrawMesh(*Quad, 0, *bulb, At(0.0f, 0.0f, 0.140625f)); });
            return int(Read(kMiddle + 7, kMiddle)[0]);
        };
        const int usual = around(4, 1.0f, false);
        EXPECT_GT(usual, 60);
        EXPECT_NEAR(around(1, 1.0f, false), usual, 12);
        EXPECT_NEAR(around(4, 1.0f, true), usual, 4);
        EXPECT_NEAR(around(4, 0.5f, false), usual, 25);
    }

    TEST_P(SceneFinishTest, GlowLiesOverWhatIsBehindTheMeshes)
    {
        Background = { 0.0f, 0.0f, 0.5f, 1.0f };
        SceneFinish finish;
        finish.Glow = 0.05f;
        Show(finish, Bulb(100.0f), 0.125f);
        const Color near = Read(kMiddle + 5, kMiddle), far = Read(2, 2);
        EXPECT_GT(near[0], 60);
        EXPECT_GT(near[2], far[2]);
        EXPECT_NEAR(far[2], 128, 12) << "It is still there.";
    }

    TEST_P(SceneFinishTest, FilmKeepsBrightThingsApart)
    {
        SceneFinish clear, film;
        film.Curve = ToneCurve::Film;
        film.FilmColor = 1.0f;
        const auto show = [&](const SceneFinish& finish, float light) { return int(Show(finish, Bulb(light), 4.0f)[0]); };
        EXPECT_NEAR(show(film, 0.18f), show(clear, 0.18f), 1) << "Middle grey stays.";
        EXPECT_GT(show(film, 4.0f) - show(film, 1.0f), 25);
        EXPECT_LT(show(film, 4.0f), 250);
        EXPECT_GE(show(film, 40.0f), 254);
        EXPECT_LT(show(film, 0.02f), show(clear, 0.02f)) << "The contrast makes dark things darker.";

        // Colours only get paler.
        const Color orange = Show(film, Bulb(0.3f, { 1.0f, 0.5f, 0.1f }), 4.0f), bright = Show(film, Bulb(20.0f, { 1.0f, 0.5f, 0.1f }), 4.0f);
        EXPECT_GT(orange[0], orange[1]);
        EXPECT_GT(orange[1], orange[2]);
        EXPECT_GE(bright[0], bright[1]);
        EXPECT_GE(bright[1], bright[2]);
        EXPECT_LT(bright[0] - bright[2], orange[0] - orange[2]);
        film.FilmColor = 0.0f;
        const Color grey = Show(film, Bulb(0.3f, { 1.0f, 0.5f, 0.1f }), 4.0f);
        EXPECT_NEAR(grey[0], grey[2], 2);
    }

    TEST_P(SceneFinishTest, NoiseShowsShadesBetweenTheSteps)
    {
        SceneFinish finish;
        const auto average = [&](float light, std::set<int>& shades) {
            Show(finish, Bulb(light), 4.0f);
            double sum = 0.0;
            for (int y = 8; y < 40; ++y)
                for (int x = 8; x < 40; ++x)
                {
                    const int shade = Read(x, y)[0];
                    shades.insert(shade);
                    sum += shade;
                }
            return sum / 1024.0;
        };
        const float light = 10.4f / 255.0f / 12.92f; // Between the 10th and the 11th step
        std::set<int> without, with;
        EXPECT_NEAR(average(light, without), 10.0, 0.01);
        EXPECT_EQ(without.size(), 1u);
        finish.HideSteps = true;
        EXPECT_NEAR(average(light, with), 10.4, 0.12);
        EXPECT_GE(with.size(), 2u);
        EXPECT_LE(*with.rbegin() - *with.begin(), 3);
        std::set<int> black;
        EXPECT_EQ(average(0.0f, black), 0.0) << "Black stays black.";
    }

    TEST_P(SceneFinishTest, AnEyeSeesHowBrightThePictureIsWithoutItself)
    {
        Eye eye;
        Eye::Settings settings;
        settings.Normal = 0.2f;
        settings.Strength = 1.0f;
        settings.Limit = 3.0f;
        const auto wall = Bulb(0.05f);
        const auto look = [&](int pictures, float seconds) {
            Color shown{};
            for (int i = 0; i < pictures; ++i)
            {
                shown = Show({}, wall, 4.0f, &eye);
                eye.Update(seconds, settings);
            }
            return shown;
        };
        const Color first = look(1, 0.1f);
        EXPECT_NEAR(Light(first[0]), 0.05f, 0.002f);
        const Color later = look(8, 5.0f);
        EXPECT_NEAR(eye.GetBrightness(), 0.05f, 0.004f) << "What it has done itself must not count.";
        EXPECT_NEAR(eye.GetExposure(), 4.0f, 0.35f);
        EXPECT_NEAR(Light(later[0]), 0.2f, 0.02f);
    }

    TEST_P(SceneFinishTest, EyesTakeAMomentAndKnowTheirLimits)
    {
        Eye eye;
        Eye::Settings settings;
        settings.Normal = 0.2f;
        settings.Strength = 1.0f;
        settings.Limit = 1.0f;
        const auto dark = Bulb(0.01f), bright = Bulb(3.0f);
        const auto look = [&](const std::shared_ptr<Material>& wall) { // No time passes, but it sees the wall.
            for (int i = 0; i < 6; ++i)
            {
                Show({}, wall, 4.0f, &eye);
                eye.Update(0.0f, settings);
            }
        };
        look(dark);
        EXPECT_NEAR(eye.GetExposure(), 2.0f, 0.001f) << "The first thing counts at once, as if it had been there for a while. But it can't do more than the limit.";
        look(bright);
        EXPECT_NEAR(eye.GetExposure(), 2.0f, 0.001f) << "No time has passed.";
        eye.Update(0.2f, settings);
        const float closed = 1.0f - std::log2(eye.GetExposure());
        EXPECT_NEAR(closed, 2.0f * (1.0f - std::exp(-0.6f)), 0.01f);
        eye.Update(100.0f, settings);
        EXPECT_NEAR(eye.GetExposure(), 0.5f, 0.001f);
        look(dark);
        eye.Update(0.2f, settings);
        EXPECT_LT(std::log2(eye.GetExposure()) + 1.0f, closed * 0.6f) << "Getting used to the dark takes longer.";
        eye.Forget();
        look(dark);
        EXPECT_NEAR(eye.GetExposure(), 2.0f, 0.001f);
    }

    TEST_P(SceneFinishTest, CamerasOfAScenePassItOn)
    {
        ComponentRegistry::Get().EnsureBuiltinsRegistered();
        Scene scene("Finish");
        Entity camera = scene.CreateEntity("Camera");
        SceneFinish& finish = camera.AddComponent<CameraComponent>().Finish;
        finish.Glow = 0.1f;
        finish.GlowWidth = 0.5f;
        finish.Curve = ToneCurve::Film;
        finish.FilmContrast = 1.3f;
        finish.FilmColor = 0.9f;
        finish.HideSteps = true;

        const auto* registration = ComponentRegistry::Get().GetRegistration("camera");
        ASSERT_TRUE(registration);
        const auto saved = registration->Serialize(camera);
        scene.DestroyEntity(camera);
        registration->Deserialize(scene.CreateEntity("Same"), saved);
        const auto view = SceneRenderer::FindCamera(scene, 1.0f);
        ASSERT_TRUE(view);
        EXPECT_FLOAT_EQ(view->Finish.Glow, 0.1f);
        EXPECT_FLOAT_EQ(view->Finish.GlowWidth, 0.5f);
        EXPECT_EQ(view->Finish.Curve, ToneCurve::Film);
        EXPECT_FLOAT_EQ(view->Finish.FilmContrast, 1.3f);
        EXPECT_FLOAT_EQ(view->Finish.FilmColor, 0.9f);
        EXPECT_TRUE(view->Finish.HideSteps);
    }

    INSTANTIATE_TEST_SUITE_P(Backends, SceneFinishTest, ::testing::ValuesIn(Backends()), BackendName);

    namespace {

        // A picture of 10 by 10 pixels, each as bright as the function says for its number
        std::shared_ptr<PixelReadback> Picture(const std::function<float(int)>& brightness)
        {
            auto picture = std::make_shared<PixelReadback>();
            picture->Format = RenderFormat::R11G11B10F;
            picture->Size = { 10, 10 };
            picture->Data.resize(400);
            for (int i = 0; i < 100; ++i)
            {
                const uint32_t pixel = glm::packF2x11_1x10(glm::vec3(brightness(i)));
                std::memcpy(picture->Data.data() + i * 4, &pixel, 4);
            }
            return picture;
        }

    }

    TEST(EyeTests, JudgesByWhatIsLitAndNotByLamps)
    {
        EXPECT_NEAR(Eye::Measure(*Picture([](int) { return 0.5f; }), 1.0f), 0.5f, 0.04f);
        EXPECT_NEAR(Eye::Measure(*Picture([](int) { return 0.5f; }), 2.0f), 0.25f, 0.02f) << "The exposure doesn't count.";
        EXPECT_NEAR(Eye::Measure(*Picture([](int i) { return i < 50 ? 0.001f : 0.5f; }), 1.0f), 0.5f, 0.04f) << "Dark corners don't count.";
        EXPECT_NEAR(Eye::Measure(*Picture([](int i) { return i >= 96 ? 500.0f : 0.1f; }), 1.0f), 0.1f, 0.01f) << "Neither do a few lamps.";
        EXPECT_EQ(Eye::Measure(*Picture([](int) { return 0.0f; }), 1.0f), 0.0f);
        EXPECT_EQ(Eye::Measure(PixelReadback{}, 1.0f), 0.0f) << "It has not arrived yet.";
    }

}
