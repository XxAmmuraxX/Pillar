#include "CreaturePanel.h"
#include "ConsolePanel.h"
#include "../EditorLayer.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Brains/Brain.h"
#include "Pillar/Creatures/CreatureMaker.h"
#include "Pillar/Creatures/WalkingSchool.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Creatures/BodyPartComponents.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/SceneRenderer.h"
#include "Pillar/ECS/Systems/BodySystem.h"
#include "Pillar/ECS/Systems/CreatureSystem.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Framebuffer.h"
#include "Pillar/Renderer/Material.h"
#include "Pillar/Renderer/Projection.h"
#include "Pillar/Renderer/Texture.h"

#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

namespace PillarEditor {

    static constexpr float kFloorSize = 600.0f;

    // Squares of one metre, so that the speed can be seen
    static Pillar::AssetID GetFloorMaterial()
    {
        static Pillar::AssetID material;
        auto& assets = Pillar::AssetRegistry::Get();
        if (!material || !assets.FindLoadedMaterial(material))
        {
            auto squares = Pillar::Texture2D::Create(2, 2);
            const uint32_t light = 0xFF8C8580, dark = 0xFF6E6864, pixels[] = { light, dark, dark, light };
            squares->SetData(pixels, sizeof(pixels));
            Pillar::MaterialData data;
            data.BaseColorTexture = assets.Add(squares);
            data.TexCoordScale = glm::vec2(kFloorSize * 0.5f);
            data.Roughness = 0.95f;
            material = assets.Add(Pillar::Material::Create(data));
        }
        return material;
    }

    struct CreaturePanel::Preview
    {
        Pillar::PhysicsSystem Physics{ glm::vec3(0.0f, -9.81f, 0.0f), 2048 };
        std::shared_ptr<Pillar::Scene> World; // Goes before the physics, and tells it.
        std::unique_ptr<Pillar::CreatureSystem> Creatures;
        std::unique_ptr<Pillar::BodySystem> Bodies;
        Pillar::Entity Body;
        size_t Shape = 0;         // Changes with the parts of the original
        bool IsFromAbove = false, HasMuscles = false;
        float Size = 1.0f;        // Of the whole creature, legs and all
        float Start = 0.0f;       // Its height at the beginning
        float LimpFor = 0.0f;

        std::shared_ptr<Pillar::Framebuffer> Picture;
        uint32_t Width = 640, Height = 360;
        glm::vec3 Target{ 0.0f };
        float Yaw = 0.7f, Pitch = -0.3f, Distance = 0.0f;

        ~Preview()
        {
            Bodies.reset();
            Creatures.reset();
        }

        Pillar::SceneView GetView() const
        {
            const glm::vec3 forward = IsFromAbove ? glm::vec3(0.0f, 0.0f, -1.0f) : glm::vec3(-std::sin(Yaw) * std::cos(Pitch), std::sin(Pitch), -std::cos(Yaw) * std::cos(Pitch));
            const glm::vec3 eye = Target - forward * Distance;
            return { glm::lookAt(eye, Target, glm::vec3(0.0f, 1.0f, 0.0f)), Pillar::PerspectiveProjection(glm::radians(45.0f), static_cast<float>(Width) / Height, 0.02f) };
        }
    };

    // The school runs on a thread of its own, so the editor stays usable.
    struct CreaturePanel::Training
    {
        std::unique_ptr<Pillar::WalkingSchool> School;
        std::thread Thread;
        std::atomic<bool> Stops{ false }, IsDone{ false };
        std::string Name;
        uint64_t Creature = 0;
        uint32_t Wanted = 0;

        std::mutex Lock; // For what follows
        Pillar::WalkingSchool::Report Last;
        std::vector<float> Rewards, Falls;
        std::shared_ptr<const Pillar::Brain> Newest;

        ~Training()
        {
            Stops = true;
            if (Thread.joinable())
                Thread.join();
        }

        void Start()
        {
            Newest = School->GetBrain();
            Thread = std::thread([this]
            {
                while (!Stops && School->GetReport().Lessons < Wanted)
                {
                    School->TeachLesson();
                    const auto& report = School->GetReport();
                    const bool isTimeForCopy = report.Lessons % 10 == 0 || report.Lessons >= Wanted;
                    std::shared_ptr<const Pillar::Brain> copy = isTimeForCopy ? School->GetBrain() : nullptr;
                    const std::lock_guard<std::mutex> guard(Lock);
                    Last = report;
                    Rewards.push_back(report.Reward);
                    Falls.push_back(report.Falls);
                    if (copy)
                        Newest = std::move(copy);
                }
                const std::lock_guard<std::mutex> guard(Lock);
                Newest = School->GetBrain();
                IsDone = true;
            });
        }
    };

    CreaturePanel::CreaturePanel(EditorLayer* editor)
        : EditorPanel("Creature Workshop")
        , m_Editor(editor)
    {
        m_Visible = false;
    }

    CreaturePanel::~CreaturePanel() = default;

    void CreaturePanel::Open()
    {
        m_Visible = m_WantsFocus = true;
    }

    // The creature that is selected, or that a selected part belongs to, or else the one from before
    Pillar::Entity CreaturePanel::FindCreature()
    {
        if (!m_Scene)
            return {};
        if (m_SelectionContext)
        {
            for (Pillar::Entity entity : m_SelectionContext->GetSelection())
                for (; entity && entity.GetScene() == m_Scene.get(); entity = entity.GetParent())
                    if (entity.HasComponent<Pillar::CreatureComponent>())
                    {
                        m_Creature = entity.GetUUID();
                        return entity;
                    }
        }
        const Pillar::Entity before = m_Creature ? m_Scene->FindEntityByUUID(m_Creature) : Pillar::Entity();
        return before && before.HasComponent<Pillar::CreatureComponent>() ? before : Pillar::Entity();
    }

    // One number that changes when a part is moved, added or taken away
    static size_t DescribeShape(Pillar::Entity entity, bool isBody)
    {
        size_t shape = 17;
        const auto add = [&](float value) { shape = shape * 31 + std::hash<float>()(value); };
        const auto addAll = [&](const glm::vec3& value) { add(value.x); add(value.y); add(value.z); };
        const auto& transform = entity.GetComponent<Pillar::TransformComponent>();
        for (int i = 0; i < 3; ++i)
        {
            add(isBody ? 0.0f : transform.Position[i]);
            add(transform.Scale[i]);
        }
        for (int i = 0; i < 4 && !isBody; ++i)
            add(transform.Rotation[i]);
        if (const auto* leg = entity.TryGetComponent<Pillar::LegComponent>())
        {
            for (const float value : { leg->Rhythm, leg->Thickness + leg->LiesFlat, leg->StepTime, leg->StepHeight, leg->Share, leg->LeastSpread })
                add(value);
            add(static_cast<float>(leg->Parts * 16 + leg->FootParts + leg->IsFree * 8));
            if (leg->Holds)
            {
                addAll(leg->HoldPlace);
                addAll(leg->HoldNormal);
            }
        }
        if (const auto* neck = entity.TryGetComponent<Pillar::NeckComponent>())
        {
            for (const float value : { static_cast<float>(neck->Parts), static_cast<float>(neck->Looks), neck->Reach, neck->Distance, neck->Roll, neck->Stillness, neck->Slack, neck->GlideTime, neck->HeadSize })
                add(value);
            for (const glm::vec3& value : { neck->LookAt, neck->LookFrom, neck->Face })
                addAll(value);
            shape = shape * 31 + std::hash<uint64_t>()(neck->LookAtUUID);
        }
        if (const auto* arm = entity.TryGetComponent<Pillar::ArmComponent>())
        {
            for (const float value : { static_cast<float>(arm->Parts), static_cast<float>(arm->Mode), arm->Grip, arm->Restless, arm->MoveTime, arm->Thickness })
                add(value);
            for (const glm::vec3& value : { arm->Target, arm->TargetNormal, arm->Palm })
                addAll(value);
            shape = shape * 31 + std::hash<uint64_t>()(arm->TargetUUID);
        }
        if (const auto* soft = entity.TryGetComponent<Pillar::SoftComponent>())
        {
            for (const float value : { soft->Firmness, soft->Bounce, soft->Limit })
                add(value);
            addAll(soft->Middle);
        }
        if (const auto* body = entity.TryGetComponent<Pillar::Rigidbody3DComponent>())
            add(body->Mass + static_cast<float>(body->Type) * 0.1f);
        if (const auto* collider = entity.TryGetComponent<Pillar::Collider3DComponent>())
            add(collider->HalfExtents.x + collider->HalfExtents.y * 3.0f + collider->HalfExtents.z * 5.0f + collider->Radius * 7.0f + collider->Height * 11.0f);
        add(entity.HasComponent<Pillar::MuscleComponent>());
        for (Pillar::Entity child : entity.GetChildren())
            shape = shape * 31 + DescribeShape(child, false);
        return shape;
    }

    void CreaturePanel::Rebuild(Pillar::Entity creature)
    {
        const auto before = std::move(m_Preview);
        m_Preview = std::make_unique<Preview>();
        Preview& preview = *m_Preview;
        m_Torn = 0;

        // A copy of the scene with nothing but the creature
        preview.World = Pillar::Scene::Copy(m_Scene);
        Pillar::Scene& world = *preview.World;
        preview.Body = world.FindEntityByUUID(creature.GetUUID());
        world.SetParent(preview.Body, {}, true);
        std::vector<Pillar::Entity> others;
        for (Pillar::Entity entity : world.GetAllEntities())
            if (entity != preview.Body && !entity.GetParent())
                others.push_back(entity);
        for (Pillar::Entity entity : others)
            if (world.GetRegistry().valid(entity))
                world.DestroyEntity(entity);

        preview.Shape = DescribeShape(creature, true);
        preview.IsFromAbove = creature.GetComponent<Pillar::CreatureComponent>().SeenFromAbove;
        preview.HasMuscles = creature.HasComponent<Pillar::MuscleComponent>();

        // Its lowest foot stands on the ground.
        auto& transform = preview.Body.GetComponent<Pillar::TransformComponent>();
        transform.Position = glm::vec3(0.0f);
        if (!preview.IsFromAbove)
            transform.Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        float lowest = 0.0f, reach = 0.1f;
        for (Pillar::Entity foot : Pillar::FindFeet(preview.Body))
        {
            const glm::vec3 place = world.GetWorldPosition(foot);
            lowest = std::min(lowest, place.y);
            reach = std::max(reach, glm::length(place));
        }
        preview.Size = reach;
        preview.Start = preview.IsFromAbove ? 0.0f : -lowest;
        transform.Position.y = preview.Start;
        if (auto* body = preview.Body.TryGetComponent<Pillar::Rigidbody3DComponent>(); body && preview.IsFromAbove)
            body->GravityScale = 0.0f;

        Pillar::Entity floor = world.CreateEntity("Floor");
        auto& place = floor.GetComponent<Pillar::TransformComponent>();
        place.Scale = { kFloorSize, 1.0f, kFloorSize };
        floor.AddComponent<Pillar::MeshRendererComponent>(Pillar::BuiltinAssets::Plane, GetFloorMaterial());
        if (preview.IsFromAbove)
        {
            place.Rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f));
            place.Position.z = -preview.Size * 0.2f;
        }
        else
            floor.AddComponent<Pillar::Collider3DComponent>(Pillar::Collider3DComponent::Around(Pillar::Collider3DType::Box, { -0.5f, 0.0f, -0.5f }, { 0.5f, 0.0f, 0.5f }));
        if (m_HasBumps && !preview.IsFromAbove)
        {
            std::mt19937 random(3);
            const auto some = [&](float from, float to) { return std::uniform_real_distribution<float>(from, to)(random); };
            const float height = preview.Start * 0.22f;
            for (int i = 0; i < 700; ++i)
            {
                const glm::vec3 size(some(0.4f, 1.2f) * preview.Size, some(0.2f, 1.0f) * height, some(0.4f, 1.2f) * preview.Size);
                const glm::vec2 where(some(-22.0f, 22.0f) * preview.Size, some(-22.0f, 22.0f) * preview.Size);
                if (glm::length(where) < preview.Size * 2.0f)
                    continue;
                Pillar::Entity stone = world.CreateEntity("Stone");
                auto& there = stone.GetComponent<Pillar::TransformComponent>();
                there.Position = { where.x, size.y * 0.5f, creature.HasComponent<Pillar::RigidbodyComponent>() && i % 3 == 0 ? 0.0f : where.y };
                there.Scale = size;
                there.Rotation = glm::angleAxis(some(0.0f, 3.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                stone.AddComponent<Pillar::MeshRendererComponent>(Pillar::BuiltinAssets::Cube);
                stone.AddComponent<Pillar::Collider3DComponent>();
            }
        }
        Pillar::Entity sun = world.CreateEntity("Sun");
        sun.GetComponent<Pillar::TransformComponent>().Rotation = glm::quat(glm::radians(glm::vec3(-50.0f, -35.0f, 0.0f)));
        sun.AddComponent<Pillar::DirectionalLightComponent>().ShadowDistance = preview.Size * 20.0f;

        preview.Physics.OnAttach(&world);
        preview.Creatures = std::make_unique<Pillar::CreatureSystem>(&preview.Physics);
        preview.Creatures->OnAttach(&world);
        preview.Bodies = std::make_unique<Pillar::BodySystem>(&preview.Physics);
        preview.Bodies->OnAttach(&world);
        preview.Target = { 0.0f, preview.Start * 0.6f, 0.0f };
        preview.Distance = preview.Size * 4.0f;
        if (before)
        {
            preview.Picture = before->Picture;
            preview.Width = before->Width;
            preview.Height = before->Height;
            preview.Yaw = before->Yaw;
            preview.Pitch = before->Pitch;
            if (std::abs(before->Size - preview.Size) < preview.Size * 0.3f)
                preview.Distance = before->Distance;
        }
    }

    void CreaturePanel::OnUpdate(float deltaTime)
    {
        const Pillar::Entity creature = m_Visible ? FindCreature() : Pillar::Entity();
        if (!creature)
        {
            m_Preview.reset();
            return;
        }
        // While the game runs, the original walks around itself, so there is nothing to follow.
        const bool isEditing = m_Editor->GetEditorState() == EditorState::Edit;
        if (!m_Preview || (isEditing && (m_Preview->Body.GetUUID() != creature.GetUUID() || m_Preview->Shape != DescribeShape(creature, true)
            || m_Preview->IsFromAbove != creature.GetComponent<Pillar::CreatureComponent>().SeenFromAbove)))
        {
            if (!isEditing)
                return;
            Rebuild(creature);
        }
        Preview& preview = *m_Preview;
        if (!m_IsShown)
            return;

        // Every setting comes from the original, except where to walk.
        auto& settings = preview.Body.GetComponent<Pillar::CreatureComponent>();
        if (isEditing)
        {
            settings = creature.GetComponent<Pillar::CreatureComponent>();
            settings.GroundMask = 0xFFFF;
            if (const auto* muscles = creature.TryGetComponent<Pillar::MuscleComponent>())
            {
                auto& own = preview.Body.GetComponent<Pillar::MuscleComponent>();
                own.BrainID = muscles->BrainID;
                own.Strength = muscles->Strength;
                own.GetsUp = muscles->GetsUp;
                own.Mind = nullptr;
                if (m_Training && m_Training->Creature == creature.GetUUID())
                {
                    const std::lock_guard<std::mutex> guard(m_Training->Lock);
                    own.Mind = m_Training->Newest;
                }
            }
        }
        const float speed = m_Speed * preview.Creatures->GetState(preview.Body).TopSpeed;
        const auto& transform = preview.Body.GetComponent<Pillar::TransformComponent>();
        const bool isFlat = preview.Body.HasComponent<Pillar::RigidbodyComponent>();
        glm::vec3 ahead = isFlat || preview.IsFromAbove ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, -1.0f);
        if (!isFlat || preview.IsFromAbove)
            ahead = transform.Rotation * ahead;
        if (!preview.IsFromAbove)
            ahead.y = 0.0f;
        settings.Move = glm::length(ahead) > 0.1f ? glm::normalize(ahead) * speed : glm::vec3(0.0f);
        settings.Turn = m_Turn;
        const float time = m_IsPaused ? 0.0f : std::min(deltaTime, 0.05f);
        preview.LimpFor = std::max(preview.LimpFor - time, 0.0f);
        settings.IsLimp = preview.LimpFor > 0.0f;

        preview.Physics.OnUpdate(time);
        preview.Creatures->OnUpdate(time);
        preview.Bodies->OnUpdate(time);
        const glm::vec3 place = transform.Position;
        preview.Target = glm::mix(preview.Target, glm::vec3(place.x, preview.IsFromAbove ? place.y : glm::mix(place.y, preview.Start, 0.6f) * 0.7f, place.z), std::min(deltaTime * 6.0f, 1.0f));
        if (glm::length(place) > (m_HasBumps ? 24.0f * preview.Size : kFloorSize * 0.4f) || place.y < -50.0f)
        {
            Rebuild(creature); // The world ends here, so it begins again in the middle.
            return;
        }

        if (!preview.Picture || preview.Picture->GetWidth() != preview.Width || preview.Picture->GetHeight() != preview.Height)
        {
            Pillar::FramebufferSpecification size;
            size.Width = preview.Width;
            size.Height = preview.Height;
            if (preview.Picture)
                preview.Picture->Resize(preview.Width, preview.Height);
            else
                preview.Picture = Pillar::Framebuffer::Create(size);
        }
        Pillar::RenderPassInfo pass;
        pass.Name = "Creature workshop";
        pass.Target = preview.Picture.get();
        pass.ClearColor = pass.ClearDepth = true;
        pass.ClearColorValue = { 0.16f, 0.18f, 0.22f, 1.0f };
        Pillar::SceneRenderer::Render(*preview.World, preview.GetView(), pass);
    }

    void CreaturePanel::DrawPreview()
    {
        Preview& preview = *m_Preview;
        const float width = std::max(ImGui::GetContentRegionAvail().x, 64.0f), height = std::floor(width * 0.56f);
        preview.Width = static_cast<uint32_t>(width);
        preview.Height = static_cast<uint32_t>(height);
        if (!preview.Picture)
        {
            ImGui::Dummy({ width, height });
            return;
        }
        const ImVec2 corner = ImGui::GetCursorScreenPos();
        ImGui::Image((ImTextureID)preview.Picture->GetColorAttachmentImGuiTextureID(), { width, height }, ImVec2(0, 1), ImVec2(1, 0));
        ImGui::SetCursorScreenPos(corner);
        ImGui::InvisibleButton("##World", { width, height });
        if (ImGui::IsItemActive())
        {
            const ImVec2 moved = ImGui::GetIO().MouseDelta;
            preview.Yaw -= moved.x * 0.008f;
            preview.Pitch = std::clamp(preview.Pitch - moved.y * 0.008f, -1.5f, 0.15f);
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
            preview.Distance = std::clamp(preview.Distance * std::exp(-ImGui::GetIO().MouseWheel * 0.12f), preview.Size * 1.2f, preview.Size * 15.0f);
        }

        const Pillar::CreatureState state = preview.Creatures->GetState(preview.Body);
        char text[160];
        std::snprintf(text, sizeof(text), "%u legs, %u on the ground. Fastest: %.1f m/s.%s", state.Legs, state.Planted, state.TopSpeed,
            state.HasMuscles ? state.HasBrain ? " Muscles with a brain." : " Muscles without a brain." : state.IsLimp ? " It is limp." : "");
        ImGui::GetWindowDrawList()->AddText({ corner.x + 8.0f, corner.y + 6.0f }, IM_COL32(235, 235, 230, 255), text);
    }

    void CreaturePanel::OnImGuiRender()
    {
        if (m_WantsFocus)
            ImGui::SetNextWindowFocus();
        m_WantsFocus = false;
        ImGui::SetNextWindowSize({ 560.0f, 720.0f }, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, { 0.5f, 0.5f });
        m_IsShown = ImGui::Begin("Creature Workshop", &m_Visible);
        const Pillar::Entity creature = m_IsShown ? FindCreature() : Pillar::Entity();
        if (m_IsShown && !creature)
            ImGui::TextWrapped("Select a creature. There are ready-made ones in the menu Entity, under Creature. To make your own, give a body a Creature component and the last object of each leg a Leg component.");
        else if (m_IsShown && !m_Preview)
            ImGui::TextWrapped("Stop the game to try out a creature here.");
        else if (m_IsShown)
        {
            ImGui::TextUnformatted(creature.Name().c_str());
            DrawPreview();
            const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
            ImGui::SetNextItemWidth(half);
            ImGui::SliderFloat("##Speed", &m_Speed, -0.5f, 1.0f, "Speed %.2f");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(half);
            ImGui::SliderFloat("##Turn", &m_Turn, -2.0f, 2.0f, "Turn %.1f");

            Preview& preview = *m_Preview;
            if (ImGui::Button(m_IsPaused ? "Go on" : "Pause"))
                m_IsPaused = !m_IsPaused;
            ImGui::SameLine();
            if (ImGui::Button("Push"))
            {
                const float speed = std::sqrt(9.81f * std::max(preview.Size, 0.05f)) * 0.7f;
                preview.Physics.AddVelocity(preview.Body, preview.IsFromAbove || preview.Body.HasComponent<Pillar::RigidbodyComponent>() ? glm::vec3(-speed, 0.0f, 0.0f) : glm::vec3(speed, 0.0f, speed * 0.4f));
            }
            ImGui::SameLine();
            if (ImGui::Button("Knock over"))
                preview.LimpFor = 1.5f;
            ImGui::SameLine();
            if (ImGui::Button("Tear off a leg"))
            {
                const auto feet = Pillar::FindFeet(preview.Body);
                if (!feet.empty())
                    preview.Creatures->TearOff(feet[(m_Torn++ * 2 + 1) % feet.size()]);
            }
            ImGui::SameLine();
            const bool bumps = ImGui::Checkbox("Bumps", &m_HasBumps);
            ImGui::SameLine();
            if ((ImGui::Button("Again") || bumps) && m_Editor->GetEditorState() == EditorState::Edit)
                Rebuild(creature);
            ImGui::TextDisabled("Drag the picture to look around. Changes in the Inspector show at once.");
            ImGui::Separator();
            DrawTraining(creature);
        }
        ImGui::End();
    }

    void CreaturePanel::DrawTraining(Pillar::Entity creature)
    {
        if (!m_Training)
        {
            if (!creature.HasComponent<Pillar::MuscleComponent>())
            {
                ImGui::TextWrapped("It walks on springy feet, which never lets it down and is cheap enough for hundreds. With real muscles it can stumble, stagger and limp on without a leg. That needs a trained brain, and suits a few big creatures.");
                if (ImGui::Button("Give it muscles", ImVec2(-1, 0)))
                    creature.AddComponent<Pillar::MuscleComponent>();
                return;
            }
            ImGui::TextWrapped("Many copies of it practise at the same time, much faster than real time and without a picture. They begin with the walk that Pillar works out, and find out by trying how to stay on their feet.");
            ImGui::SliderInt("Copies", &m_Pupils, 64, 1024);
            ImGui::SliderInt("Lessons", &m_Lessons, 20, 2000);
            ImGui::Checkbox("Missing legs", &m_LosesLegs);
            ImGui::SameLine();
            ImGui::Checkbox("On bumpy ground", &m_MeetsBumps);
            ImGui::SameLine();
            ImGui::Checkbox("Being pushed", &m_GetsPushed);
            const auto brain = Pillar::AssetRegistry::Get().GetBrain(creature.GetComponent<Pillar::MuscleComponent>().BrainID);
            if (brain)
                ImGui::Checkbox("Go on with what its brain knows", &m_GoesOn);
            ImGui::BeginDisabled(m_Editor->GetEditorState() != EditorState::Edit);
            if (ImGui::Button("Train", ImVec2(-1, 0)))
            {
                Pillar::SchoolSettings settings;
                settings.Pupils = static_cast<uint32_t>(m_Pupils);
                settings.LostLegs = m_LosesLegs ? settings.LostLegs : 0.0f;
                settings.Bumps = m_MeetsBumps ? settings.Bumps : 0.0f;
                settings.Pushes = m_GetsPushed ? settings.Pushes : 0.0f;
                auto training = std::make_unique<Training>();
                training->School = std::make_unique<Pillar::WalkingSchool>(creature, settings);
                training->Creature = creature.GetUUID();
                training->Name = creature.Name();
                training->Wanted = static_cast<uint32_t>(m_Lessons);
                if (!training->School->GetProblem().empty())
                    ConsolePanel::Log("It can't be trained. " + training->School->GetProblem(), LogLevel::Error);
                else
                {
                    if (brain && m_GoesOn && !training->School->StartFrom(*brain))
                        ConsolePanel::Log("Its brain was made for another body, so it starts from the beginning.", LogLevel::Warn);
                    training->Start();
                    m_Training = std::move(training);
                }
            }
            ImGui::EndDisabled();
            return;
        }

        Training& training = *m_Training;
        const bool isDone = training.IsDone;
        Pillar::WalkingSchool::Report last;
        std::vector<float> rewards, falls;
        {
            const std::lock_guard<std::mutex> guard(training.Lock);
            last = training.Last;
            rewards = training.Rewards;
            falls = training.Falls;
        }
        char text[128];
        std::snprintf(text, sizeof(text), "Lesson %u of %u", last.Lessons, training.Wanted);
        ImGui::ProgressBar(training.Wanted ? static_cast<float>(last.Lessons) / training.Wanted : 1.0f, ImVec2(-1, 0), text);
        if (last.Lessons > 0)
        {
            const float left = last.Seconds / last.Lessons * (training.Wanted - std::min(last.Lessons, training.Wanted));
            ImGui::Text("%s has walked for %.1f hours in %.0f seconds.%s", training.Name.c_str(), last.Practice, last.Seconds, isDone ? "" : left > 90.0f ? (" About " + std::to_string(static_cast<int>(left / 60.0f + 0.5f)) + " minutes left.").c_str() : " Nearly done.");
            std::snprintf(text, sizeof(text), "%.2f", last.Reward);
            ImGui::PlotLines("Score", rewards.data(), static_cast<int>(rewards.size()), 0, text, 0.0f, 1.0f, { ImGui::GetContentRegionAvail().x * 0.75f, 60.0f });
            std::snprintf(text, sizeof(text), "%.2f", last.Falls);
            ImGui::PlotLines("Falls a minute", falls.data(), static_cast<int>(falls.size()), 0, text, 0.0f, std::max(*std::max_element(falls.begin(), falls.end()), 0.5f), { ImGui::GetContentRegionAvail().x * 0.75f, 60.0f });
        }
        if (training.Creature == creature.GetUUID())
            ImGui::TextDisabled("The one above always has the newest brain, so you can watch it get better.");
        else
            ImGui::TextDisabled("Select %s to watch it get better.", training.Name.c_str());
        if (!isDone && ImGui::Button("Stop here"))
            training.Stops = true;
        if (isDone)
        {
            const Pillar::Entity pupil = m_Scene->FindEntityByUUID(training.Creature);
            ImGui::BeginDisabled(!pupil || m_Editor->GetEditorState() != EditorState::Edit);
            if (ImGui::Button("Keep this brain"))
                KeepBrain(pupil);
            ImGui::EndDisabled();
            if (!m_Training)
                return;
        }
        ImGui::SameLine();
        if (ImGui::Button(isDone ? "Throw it away" : "Give up"))
            m_Training.reset();
    }

    void CreaturePanel::KeepBrain(Pillar::Entity creature)
    {
        auto& registry = Pillar::AssetRegistry::Get();
        std::string safe;
        for (const char c : m_Training->Name)
            safe += std::string("<>:\"/\\|?*").find(c) == std::string::npos && static_cast<unsigned char>(c) >= 32 ? c : '_';
        std::error_code error;
        const auto folder = registry.GetRoot() / "brains";
        std::filesystem::create_directories(folder, error);
        std::filesystem::path file = folder / std::filesystem::u8path(safe + ".brain");
        for (int i = 2; std::filesystem::exists(file, error); ++i)
            file = folder / std::filesystem::u8path(safe + " " + std::to_string(i) + ".brain");
        std::shared_ptr<const Pillar::Brain> brain;
        {
            const std::lock_guard<std::mutex> guard(m_Training->Lock);
            brain = m_Training->Newest;
        }
        if (!brain || !brain->Save(file))
        {
            ConsolePanel::Log("Can't write '" + file.u8string() + "'", LogLevel::Error);
            return;
        }
        registry.Scan();
        registry.AssignMissingIDs();
        if (!creature.HasComponent<Pillar::MuscleComponent>())
            creature.AddComponent<Pillar::MuscleComponent>();
        creature.GetComponent<Pillar::MuscleComponent>().BrainID = registry.FindByPath(file);
        ConsolePanel::Log("Created " + file.filename().u8string(), LogLevel::Info);
        m_Training.reset();
    }

}
