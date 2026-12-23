// Gem Run: a small but complete 3D game in one file, made without the editor.
//
// Move with WASD or the arrow keys. Collect every gem and stay away from the red cube.
// Nothing here needs a file: the shapes come with the engine and the colours are made in code.
#include <Pillar.h>
#include <Pillar/EntryPoint.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace Pillar;

class GameLayer : public Layer
{
public:
    // Runs once, when the game starts.
    void OnAttach() override
    {
        m_Ground = MakeMaterial({ 0.30f, 0.42f, 0.35f }, 0.9f);
        m_Wall = MakeMaterial({ 0.55f, 0.50f, 0.45f }, 0.8f);
        m_Blue = MakeMaterial({ 0.15f, 0.45f, 0.95f }, 0.3f);
        m_Red = MakeMaterial({ 0.90f, 0.12f, 0.10f }, 0.4f, 0.4f);
        m_Gold = MakeMaterial({ 1.00f, 0.75f, 0.15f }, 0.2f, 0.6f);
        StartRound();
    }

    // Runs once per frame. dt is how many seconds the last frame took.
    void OnUpdate(float dt) override
    {
        dt = std::min(dt, 0.1f); // After a hiccup, don't jump through a wall.

        if (Input::IsKeyJustPressed(PIL_KEY_ESCAPE))
            Application::Get().Close();
        if (Input::IsKeyJustPressed(PIL_KEY_R))
            StartRound();

        if (m_State == State::Ready || m_State == State::Playing)
            MovePlayer(dt);
        if (m_State == State::Playing)
            MoveHunter(dt);
        TurnGems(dt);
        FollowPlayer(dt);

        // Draws everything in the scene, seen through its camera.
        SceneRenderer::Render(*m_Scene, { 0.45f, 0.65f, 0.90f, 1.0f });
    }

    // Text and buttons on top of the picture.
    void OnImGuiRender() override
    {
        ImGui::SetNextWindowPos({ 16.0f, 16.0f });
        ImGui::Begin("Gem Run", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDecoration);
        ImGui::Text("Gems left: %d", static_cast<int>(m_Gems.size()));
        if (m_State == State::Ready)
            ImGui::TextUnformatted("Move with WASD. Don't let the red cube catch you.");
        else if (m_State != State::Playing)
        {
            ImGui::TextUnformatted(m_State == State::Won ? "You got them all!" : "Caught!");
            if (ImGui::Button("Play again (R)"))
                StartRound();
        }
        ImGui::End();
    }

private:
    enum class State { Ready, Playing, Won, Lost };

    static constexpr float HalfField = 10.0f; // The field reaches from -10 to 10 in X and Z. Y is up.
    static constexpr glm::vec3 CameraOffset{ 0.0f, 9.0f, 7.0f }; // From the player

    static AssetID MakeMaterial(const glm::vec3& color, float roughness, float glow = 0.0f)
    {
        MaterialData look;
        look.BaseColor = glm::vec4(color, 1.0f);
        look.Roughness = roughness;
        look.Emissive = color;
        look.EmissiveStrength = glow;
        return AssetRegistry::Get().Add(Material::Create(look));
    }

    Entity AddShape(const char* name, AssetID mesh, AssetID material, const glm::vec3& position, const glm::vec3& size)
    {
        Entity entity = m_Scene->CreateEntity(name);
        entity.AddComponent<MeshRendererComponent>(mesh, material);
        auto& transform = entity.GetComponent<TransformComponent>();
        transform.Position = position;
        transform.Scale = size;
        return entity;
    }

    void StartRound()
    {
        m_Scene = std::make_unique<Scene>("Gem Run"); // The old scene and everything in it goes away.
        m_Gems.clear();
        m_Velocity = glm::vec3(0.0f);
        m_State = State::Ready;

        Entity sun = m_Scene->CreateEntity("Sun");
        sun.AddComponent<DirectionalLightComponent>();
        sun.GetComponent<TransformComponent>().LookAt({ 0.5f, -1.0f, -0.6f }); // Shines from the origin towards this point.

        m_Camera = m_Scene->CreateEntity("Camera");
        m_Camera.AddComponent<CameraComponent>().Projection = CameraProjection::Perspective;
        auto& camera = m_Camera.GetComponent<TransformComponent>();
        camera.Position = glm::vec3(0.0f, 0.5f, 6.0f) + CameraOffset;
        camera.LookAt({ 0.0f, 0.5f, 6.0f });

        AddShape("Ground", BuiltinAssets::Cube, m_Ground, { 0.0f, -0.5f, 0.0f }, { 2.0f * HalfField + 1.0f, 1.0f, 2.0f * HalfField + 1.0f });
        for (float side : { -1.0f, 1.0f })
        {
            const float edge = side * (HalfField + 0.75f);
            AddShape("Wall", BuiltinAssets::Cube, m_Wall, { edge, 0.4f, 0.0f }, { 0.5f, 1.0f, 2.0f * HalfField + 2.0f });
            AddShape("Wall", BuiltinAssets::Cube, m_Wall, { 0.0f, 0.4f, edge }, { 2.0f * HalfField + 2.0f, 1.0f, 0.5f });
        }

        m_Player = AddShape("Player", BuiltinAssets::Sphere, m_Blue, { 0.0f, 0.5f, 6.0f }, glm::vec3(1.0f));
        m_Hunter = AddShape("Hunter", BuiltinAssets::Cube, m_Red, { 0.0f, 0.5f, -8.0f }, glm::vec3(1.0f));
        for (int i = 0; i < 10; ++i)
        {
            const glm::vec3 place(Random::Float(-HalfField + 1.0f, HalfField - 1.0f), 0.6f, Random::Float(-HalfField + 1.0f, 4.0f));
            m_Gems.push_back(AddShape("Gem", BuiltinAssets::Cube, m_Gold, place, glm::vec3(0.45f)));
        }
    }

    void MovePlayer(float dt)
    {
        glm::vec3 direction(0.0f);
        direction.x = static_cast<float>(IsHeld(PIL_KEY_D, PIL_KEY_RIGHT) - IsHeld(PIL_KEY_A, PIL_KEY_LEFT));
        direction.z = static_cast<float>(IsHeld(PIL_KEY_S, PIL_KEY_DOWN) - IsHeld(PIL_KEY_W, PIL_KEY_UP));
        if (direction != glm::vec3(0.0f))
        {
            m_Velocity += glm::normalize(direction) * 40.0f * dt;
            m_State = State::Playing; // The first step starts the chase.
        }
        m_Velocity *= std::exp(-5.0f * dt); // Friction.

        auto& position = m_Player.GetComponent<TransformComponent>().Position;
        position = glm::clamp(position + m_Velocity * dt, glm::vec3(-HalfField, 0.5f, -HalfField), glm::vec3(HalfField, 0.5f, HalfField));

        for (size_t i = m_Gems.size(); i-- > 0;)
        {
            if (glm::distance(position, m_Gems[i].GetComponent<TransformComponent>().Position) > 0.85f)
                continue;
            m_Scene->DestroyEntity(m_Gems[i]);
            m_Gems.erase(m_Gems.begin() + i);
        }
        if (m_Gems.empty())
            m_State = State::Won;
    }

    void MoveHunter(float dt)
    {
        const glm::vec3 target = m_Player.GetComponent<TransformComponent>().Position;
        auto& transform = m_Hunter.GetComponent<TransformComponent>();
        if (glm::distance(transform.Position, target) < 1.0f)
        {
            m_State = State::Lost;
            return;
        }
        transform.LookAt(target);
        transform.Position += transform.GetForward() * 3.5f * dt;
    }

    void TurnGems(float dt)
    {
        for (Entity gem : m_Gems)
        {
            auto& transform = gem.GetComponent<TransformComponent>();
            transform.Rotation = glm::angleAxis(2.0f * dt, glm::vec3(0.0f, 1.0f, 0.0f)) * transform.Rotation;
        }
    }

    void FollowPlayer(float dt)
    {
        const glm::vec3 target = m_Player.GetComponent<TransformComponent>().Position;
        glm::vec3& position = m_Camera.GetComponent<TransformComponent>().Position;
        position = glm::mix(position, target + CameraOffset, 1.0f - std::exp(-4.0f * dt)); // Lags behind a little.
    }

    static bool IsHeld(int key, int otherKey) { return Input::IsKeyDown(key) || Input::IsKeyDown(otherKey); }

    std::unique_ptr<Scene> m_Scene;
    Entity m_Camera, m_Player, m_Hunter;
    std::vector<Entity> m_Gems;
    glm::vec3 m_Velocity{ 0.0f };
    State m_State = State::Ready;
    AssetID m_Ground, m_Wall, m_Blue, m_Red, m_Gold;
};

class GemRun : public Application
{
public:
    GemRun() : Application(WindowProps("Gem Run")) { PushLayer(new GameLayer()); }
};

Application* Pillar::CreateApplication()
{
    return new GemRun();
}
