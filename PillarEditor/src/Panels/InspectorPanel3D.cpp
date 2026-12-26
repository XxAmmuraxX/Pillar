// The inspector's controls for cameras, meshes, materials, lights and 3D physics.

#include "InspectorPanel.h"
#include "ConsolePanel.h"
#include "../EditorConstants.h"
#include "../EditorLayer.h"
#include "../Utils/AssetField.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Assets/MaterialFile.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Rendering/CameraComponent.h"
#include "Pillar/ECS/Components/Rendering/DirectionalLightComponent.h"
#include "Pillar/ECS/Components/Rendering/FogComponent.h"
#include "Pillar/ECS/Components/Rendering/WetnessComponent.h"
#include "Pillar/ECS/Components/Rendering/LampComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Components/Rendering/SkyComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Physics/SolidShapes.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Scene.h"
#include "Pillar/ECS/Systems/PhysicsSystem.h"
#include "Pillar/Renderer/Mesh.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace PillarEditor {

    using namespace Constants;

    // A label in the left column, then room for one control across the right one.
    static void Label(const char* text, const char* tooltip = nullptr)
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(text);
        if (tooltip && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);
        ImGui::SameLine(Inspector::COLUMN_WIDTH_LABEL);
        ImGui::SetNextItemWidth(-1);
    }

    void InspectorPanel::DrawCameraComponent(Pillar::Entity entity)
    {
        ImGui::PushID("CameraComponent");
        const bool open = DrawComponentHeader<Pillar::CameraComponent>("Camera", entity);
        if (!open && !entity.HasComponent<Pillar::CameraComponent>())
            return; // Component was removed

        if (open)
        {
            auto& camera = entity.GetComponent<Pillar::CameraComponent>();
            Label("Primary", "The game shows what the primary camera sees");
            ImGui::Checkbox("##Primary", &camera.Primary);

            int projection = static_cast<int>(camera.Projection);
            Label("Kind", "2D: things keep their size at any distance.\n3D: distant things look smaller.");
            if (ImGui::Combo("##Projection", &projection, "2D (orthographic)\0" "3D (perspective)\0"))
                camera.Projection = static_cast<Pillar::CameraProjection>(projection);

            if (camera.Projection == Pillar::CameraProjection::Perspective)
            {
                float degrees = glm::degrees(camera.FieldOfView);
                Label("View angle", "From the bottom to the top of the picture. Small angles zoom in.");
                if (ImGui::DragFloat("##FieldOfView", &degrees, 0.25f, 5.0f, 140.0f, "%.0f degrees", ImGuiSliderFlags_AlwaysClamp))
                    camera.FieldOfView = glm::radians(degrees);
                Label("Nearest", "Nothing closer to the camera than this is drawn");
                ImGui::DragFloat("##Near", &camera.PerspectiveNear, 0.01f, 0.01f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            }
            else
            {
                Label("Size", "Height of the camera view in world units (larger = more visible area)");
                ImGui::DragFloat("##OrthoSize", &camera.OrthographicSize, Inspector::DRAG_SPEED_DEFAULT, 0.1f, 1000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
                for (const float size : { 5.0f, 10.0f, 20.0f, 50.0f })
                {
                    ImGui::SameLine(size == 5.0f ? Inspector::COLUMN_WIDTH_LABEL : 0.0f);
                    if (size == 5.0f)
                        ImGui::NewLine(), ImGui::SameLine(Inspector::COLUMN_WIDTH_LABEL);
                    char text[8];
                    std::snprintf(text, sizeof(text), "%.0f", size);
                    if (ImGui::SmallButton(text))
                        camera.OrthographicSize = size;
                }
                Label("Depth range", "Only what lies between these two distances is drawn. Negative ones are behind the camera.");
                ImGui::DragFloatRange2("##Depth", &camera.NearClip, &camera.FarClip, 1.0f, -10000.0f, 10000.0f, "%.0f");
                camera.FarClip = std::max(camera.FarClip, camera.NearClip + 0.1f);
            }
            Label("Exposure", "How much light the camera takes in. 2 makes meshes and their sky twice as bright.");
            ImGui::DragFloat("##Exposure", &camera.Exposure, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Glow", "How much of all light spreads around where it comes from, so that lamps glow. 0.05 is about right, and 0 is off.");
            ImGui::SliderFloat("##Glow", &camera.Finish.Glow, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
            if (camera.Finish.Glow > 0.0f)
            {
                Label("Glow width", "How far it spreads");
                ImGui::SliderFloat("##GlowWidth", &camera.Finish.GlowWidth, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            }
            Label("Bright light", "How light that is too bright for a screen gets shown. Clear leaves everything else as it is. Film keeps bright things apart, and makes them paler.");
            int curve = static_cast<int>(camera.Finish.Curve);
            if (ImGui::Combo("##Curve", &curve, "Clear\0Like film\0"))
                camera.Finish.Curve = static_cast<Pillar::ToneCurve>(curve);
            if (camera.Finish.Curve == Pillar::ToneCurve::Film)
            {
                Label("Contrast", "1 is flat.");
                ImGui::SliderFloat("##FilmContrast", &camera.Finish.FilmContrast, 0.8f, 1.8f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                Label("Colour", "0 is grey.");
                ImGui::SliderFloat("##FilmColor", &camera.Finish.FilmColor, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            }
            Label("Hide stripes", "A little noise, so that smooth dark walls show no stripes");
            ImGui::Checkbox("##HideSteps", &camera.Finish.HideSteps);
            Label("Dark corners", "Darkens corners, creases and the ground right below things, where little light gets to. 1 is about as much as there really would be, and 0 is off.");
            ImGui::SliderFloat("##Corners", &camera.Corners.Strength, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            if (camera.Corners.IsOn())
            {
                Label("Corner size", "How far away something can be and still darken a place");
                ImGui::SliderFloat("##CornerRadius", &camera.Corners.Radius, 0.05f, 3.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
                Label("Thickness", "How thick things are behind what one sees of them. Light gets past behind thin ones.");
                ImGui::SliderFloat("##CornerThickness", &camera.Corners.Thickness, 0.02f, 2.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
                Label("Lamps too", "How much of the light that comes straight from lamps and the sun gets darkened, too. 0 is right, and more looks good where lamps have no shadows.");
                ImGui::SliderFloat("##CornerLamps", &camera.Corners.Lamps, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            }
            Label("Mirrors", "Lets mirrors, polished floors, wet streets and glass show what is around them. 1 is as much as there really would be, and 0 is off. It needs Vulkan and a graphics card that can send rays.");
            ImGui::SliderFloat("##Mirrors", &camera.Mirrors.Strength, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            if (camera.Mirrors.IsOn())
            {
                Label("Up to this rough", "Rougher surfaces than this don't take part. More takes longer.");
                ImGui::SliderFloat("##MirrorRoughest", &camera.Mirrors.Roughest, 0.05f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                Label("Reach", "What is farther away than this isn't in any mirror.");
                ImGui::SliderFloat("##MirrorReach", &camera.Mirrors.Reach, 5.0f, 1000.0f, "%.0f m", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
                Label("Blur", "How much rough surfaces blur what they show. 1 is right, and 0 makes everything a perfect mirror.");
                ImGui::SliderFloat("##MirrorSpread", &camera.Mirrors.Spread, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            }
            Label("Beams", "Dust and fog throw back some of the light on its way, so one sees the beams of lamps and of the sun. 1 is about as much as there really would be, and 0 is off. Lamps need shadows for beams with shapes.");
            ImGui::SliderFloat("##Beams", &camera.Beams.Strength, 0.0f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            if (camera.Beams.IsOn())
            {
                Label("Dust", "How much of the light clear air throws back in each metre. That of fog comes on top.");
                ImGui::SliderFloat("##BeamDust", &camera.Beams.Dust, 0.0f, 0.3f, "%.4f", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
                Label("Towards lamps", "How much brighter it is when one looks towards the lamp. 0 is the same from everywhere.");
                ImGui::SliderFloat("##BeamForward", &camera.Beams.Forward, 0.0f, 0.9f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                Label("Uneven", "How much thicker and thinner the air is from place to place");
                ImGui::SliderFloat("##BeamUneven", &camera.Beams.Uneven, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                Label("Reach", "How far one sees light in the air");
                ImGui::SliderFloat("##BeamReach", &camera.Beams.Reach, 5.0f, 500.0f, "%.0f m", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
                Label("Sun", "How much of the sun's light takes part");
                ImGui::SliderFloat("##BeamSun", &camera.Beams.Sun, 0.0f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                Label("Steps", "How often each pixel looks at each lamp on its way. More makes fine beams clearer and takes longer.");
                int steps = static_cast<int>(camera.Beams.Steps);
                if (ImGui::SliderInt("##BeamSteps", &steps, 2, 32, "%d", ImGuiSliderFlags_AlwaysClamp))
                    camera.Beams.Steps = static_cast<uint32_t>(steps);
            }
            Label("Fixed aspect", "Maintain aspect ratio for pixel-perfect rendering");
            ImGui::Checkbox("##FixedAspect", &camera.FixedAspectRatio);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawDirectionalLightComponent(Pillar::Entity entity)
    {
        ImGui::PushID("DirectionalLightComponent");
        const bool open = DrawComponentHeader<Pillar::DirectionalLightComponent>("Sun (3D)", entity);
        if (!open && !entity.HasComponent<Pillar::DirectionalLightComponent>())
            return; // Component was removed

        if (open)
        {
            auto& light = entity.GetComponent<Pillar::DirectionalLightComponent>();
            ImGui::TextDisabled("Turn the object to change where the light comes from.");
            Label("Sunlight");
            ImGui::ColorEdit3("##Color", &light.Color.x);
            Label("Strength", "1 shows a white surface facing the sun as nearly white");
            ImGui::DragFloat("##Intensity", &light.Intensity, 0.01f, 0.0f, 20.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Sky light", "Reaches every side, also those the sun doesn't");
            ImGui::ColorEdit3("##AmbientColor", &light.AmbientColor.x);
            Label("Strength", "0 leaves every side that faces away from the sun black");
            ImGui::DragFloat("##AmbientIntensity", &light.AmbientIntensity, 0.005f, 0.0f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Shadows");
            ImGui::Checkbox("##CastsShadows", &light.CastsShadows);
            if (light.CastsShadows)
            {
                Label("Up to", "How far from the camera there are shadows. Shorter makes the near ones sharper.");
                ImGui::DragFloat("##ShadowDistance", &light.ShadowDistance, 0.5f, 1.0f, 5000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawSkyComponent(Pillar::Entity entity)
    {
        ImGui::PushID("SkyComponent");
        const bool open = DrawComponentHeader<Pillar::SkyComponent>("Sky (3D)", entity);
        if (!open && !entity.HasComponent<Pillar::SkyComponent>())
            return; // Component was removed

        if (open)
        {
            auto& sky = entity.GetComponent<Pillar::SkyComponent>();
            ImGui::TextDisabled("Shows the sun of the scene. It gives no light by itself.");
            Label("Above");
            ImGui::ColorEdit3("##Zenith", &sky.ZenithColor.x);
            Label("Horizon");
            ImGui::ColorEdit3("##Horizon", &sky.HorizonColor.x);
            Label("Below", "What is seen below the horizon, where there is no ground");
            ImGui::ColorEdit3("##Ground", &sky.GroundColor.x);
            Label("Strength");
            ImGui::DragFloat("##Intensity", &sky.Intensity, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            float degrees = glm::degrees(sky.SunSize) * 2.0f;
            Label("Size of the sun", "The real one is half a degree wide. 0 hides it.");
            if (ImGui::DragFloat("##SunSize", &degrees, 0.02f, 0.0f, 30.0f, "%.2f degrees", ImGuiSliderFlags_AlwaysClamp))
                sky.SunSize = glm::radians(degrees * 0.5f);
            Label("Its brightness", "How much brighter it is than what it lights");
            ImGui::DragFloat("##SunBrightness", &sky.SunBrightness, 0.5f, 0.0f, 10000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
            Label("Glow around it");
            ImGui::DragFloat("##SunGlow", &sky.SunGlow, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Clouds", "How much of the sky they cover");
            ImGui::SliderFloat("##Clouds", &sky.Clouds, 0.0f, 1.0f, "%.2f");
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawFogComponent(Pillar::Entity entity)
    {
        ImGui::PushID("FogComponent");
        const bool open = DrawComponentHeader<Pillar::FogComponent>("Fog (3D)", entity);
        if (!open && !entity.HasComponent<Pillar::FogComponent>())
            return; // Component was removed

        if (open)
        {
            auto& fog = entity.GetComponent<Pillar::FogComponent>();
            ImGui::TextDisabled("It is everywhere. The height of the object is where it is thickest.");
            Label("Colour");
            ImGui::ColorEdit3("##Color", &fog.Color.x);
            Label("Strength", "How bright it is");
            ImGui::DragFloat("##Intensity", &fog.Intensity, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Density", "How much of the light gets lost in each metre. 0 is clear air.");
            ImGui::DragFloat("##Density", &fog.Density, 0.0005f, 0.0f, 10.0f, "%.4f", ImGuiSliderFlags_AlwaysClamp);
            Label("Thinner above", "By this share in each metre. 0 is the same at every height.");
            ImGui::DragFloat("##Falloff", &fog.Falloff, 0.005f, 0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            Label("Starts at", "Up to this distance from the camera the air is clear");
            ImGui::DragFloat("##Start", &fog.Start, 0.1f, 0.0f, 10000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            Label("Hides at most", "However far away something is");
            ImGui::SliderFloat("##Most", &fog.Most, 0.0f, 1.0f, "%.2f");
            Label("Sun in it", "How much of the sun's light it gives back to those who look towards the sun");
            ImGui::DragFloat("##SunGlow", &fog.SunGlow, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("How close to it", "More is closer to the sun");
            ImGui::DragFloat("##SunFocus", &fog.SunFocus, 0.1f, 1.0f, 200.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawWetnessComponent(Pillar::Entity entity)
    {
        ImGui::PushID("WetnessComponent");
        const bool open = DrawComponentHeader<Pillar::WetnessComponent>("Wet ground (3D)", entity);
        if (!open && !entity.HasComponent<Pillar::WetnessComponent>())
            return; // Component was removed

        if (open)
        {
            auto& rain = entity.GetComponent<Pillar::WetnessComponent>();
            ImGui::TextDisabled("It is everywhere. Materials can stay dry: see \"Gets wet\" there.");
            Label("How wet", "0 is dry, and 1 is soaked.");
            ImGui::SliderFloat("##Amount", &rain.Amount, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Puddles", "How much of the ground is under water. Smooth places of a texture fill first.");
            ImGui::SliderFloat("##Puddles", &rain.Puddles, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Puddle size", "From one to the next");
            ImGui::SliderFloat("##PuddleSize", &rain.PuddleSize, 0.2f, 20.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawLampComponent(Pillar::Entity entity)
    {
        ImGui::PushID("LampComponent");
        const bool open = DrawComponentHeader<Pillar::LampComponent>("Lamp (3D)", entity);
        if (!open && !entity.HasComponent<Pillar::LampComponent>())
            return; // Component was removed

        if (open)
        {
            auto& lamp = entity.GetComponent<Pillar::LampComponent>();
            int shape = static_cast<int>(lamp.Shape);
            Label("Kind", "Lamp: shines in every direction.\nSpotlight: shines where the object points.");
            if (ImGui::Combo("##Shape", &shape, "Lamp\0" "Spotlight\0"))
                lamp.Shape = static_cast<Pillar::LampShape>(shape);
            Label("Colour");
            ImGui::ColorEdit3("##Color", &lamp.Color.x);
            Label("Strength", "1 is as bright as the sun at a distance of 1. Twice as far away is a quarter of that.");
            ImGui::DragFloat("##Intensity", &lamp.Intensity, 0.05f, 0.0f, 10000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Range", "Nothing farther away is lit. Small ranges are faster to draw.");
            ImGui::DragFloat("##Range", &lamp.Range, 0.05f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Size", "How large the glowing part is. Things that come closer than this hardly get any brighter.\n0 burns a white spot into whatever touches the lamp.");
            ImGui::DragFloat("##Size", &lamp.Size, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            if (lamp.Shape == Pillar::LampShape::Spot)
            {
                // Shown as the angle of the whole beam, as in Blender.
                float outer = glm::degrees(lamp.OuterAngle) * 2.0f, inner = glm::degrees(lamp.InnerAngle) * 2.0f;
                Label("Beam angle", "How wide the whole beam is");
                if (ImGui::DragFloat("##OuterAngle", &outer, 0.5f, 1.0f, 179.0f, "%.0f degrees", ImGuiSliderFlags_AlwaysClamp))
                    lamp.OuterAngle = glm::radians(outer * 0.5f);
                Label("Bright middle", "How wide the part with the full strength is. From there it fades to the edge.");
                if (ImGui::DragFloat("##InnerAngle", &inner, 0.5f, 0.0f, 179.0f, "%.0f degrees", ImGuiSliderFlags_AlwaysClamp))
                    lamp.InnerAngle = glm::radians(inner * 0.5f);
                lamp.InnerAngle = std::min(lamp.InnerAngle, lamp.OuterAngle);
            }
            Label("Shadows", "Things keep its light from what is behind them. A spotlight costs less than a lamp that shines in every direction.");
            ImGui::Checkbox("##CastsShadows", &lamp.CastsShadows);
            if (lamp.CastsShadows)
            {
                Label("Start", "Things closer to the lamp than this cast none, such as its glass or the hand that holds it.");
                ImGui::DragFloat("##ShadowStart", &lamp.ShadowStart, 0.01f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            }
            Label("In the air", "How much of its light one sees on its way through dust and fog, if the camera has beams. 1 is as for all others.");
            ImGui::SliderFloat("##InAir", &lamp.InAir, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawRigidbody3DComponent(Pillar::Entity entity)
    {
        ImGui::PushID("Rigidbody3DComponent");
        const bool open = DrawComponentHeader<Pillar::Rigidbody3DComponent>("Rigidbody (3D)", entity);
        if (!open && !entity.HasComponent<Pillar::Rigidbody3DComponent>())
            return; // Component was removed

        if (open)
        {
            auto& body = entity.GetComponent<Pillar::Rigidbody3DComponent>();
            int type = static_cast<int>(body.Type);
            Label("Kind", "Static: never moves by itself.\nKinematic: moves as the game says and pushes what is in its way, like a lift.\nDynamic: falls, bounces and gets pushed.");
            if (ImGui::Combo("##Type", &type, "Static\0" "Kinematic\0" "Dynamic\0"))
                body.Type = static_cast<Pillar::BodyType>(type);

            if (body.Type == Pillar::BodyType::Dynamic)
            {
                bool isGiven = body.Mass > 0.0f;
                Label("Own mass", "Off: the mass comes from the size and density of the collider.");
                if (ImGui::Checkbox("##OwnMass", &isGiven))
                    body.Mass = isGiven ? 1.0f : 0.0f;
                if (isGiven)
                {
                    Label("Mass");
                    ImGui::DragFloat("##Mass", &body.Mass, 0.1f, 0.001f, 1000000.0f, "%.3f kg", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
                }
                Label("Bulk", "The larger, the harder it is to turn, as if its weight was this far from its middle. Calms thin rods that tremble between heavy things.");
                ImGui::DragFloat("##Bulk", &body.Bulk, 0.01f, 0.0f, 1000.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
                Label("Gravity", "1 is normal, 0 floats, and below 0 it falls upwards.");
                ImGui::DragFloat("##GravityScale", &body.GravityScale, 0.01f, -10.0f, 10.0f, "%.2f");
                Label("Air drag", "How fast it stops moving by itself, as in thick air");
                ImGui::DragFloat("##LinearDamping", &body.LinearDamping, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                Label("Turn drag", "How fast it stops turning by itself");
                ImGui::DragFloat("##AngularDamping", &body.AngularDamping, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

                const auto axes = [](const char* label, const char* tooltip, glm::bvec3& locks) {
                    Label(label, tooltip);
                    ImGui::PushID(label);
                    for (int axis = 0; axis < 3; ++axis)
                    {
                        const char* names[] = { "X", "Y", "Z" };
                        if (axis > 0)
                            ImGui::SameLine();
                        ImGui::Checkbox(names[axis], &locks[axis]);
                    }
                    ImGui::PopID();
                };
                axes("Can't move", "Along these axes of the world. A 2D game is better off with the flat Rigidbody.", body.LockPosition);
                axes("Can't turn", "Around these axes of the world. Lock all three for a character that must not fall over.", body.LockRotation);
            }
            Label("Switched on", "Off: it stays where it is, and nothing touches it.");
            ImGui::Checkbox("##IsEnabled", &body.IsEnabled);

            const auto* physics = entity.GetScene()->GetPhysicsSystem();
            if (physics && m_EditorLayer && m_EditorLayer->GetEditorState() != EditorState::Edit)
                ImGui::TextDisabled("%.1f kg, %.2f m/s, %s", physics->GetMass(entity), glm::length(physics->GetLinearVelocity(entity)), physics->IsAwake(entity) ? "awake" : "asleep");
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    Pillar::Collider3DComponent InspectorPanel::MakeFittingCollider(Pillar::Entity entity, std::optional<Pillar::Collider3DType> type)
    {
        const auto* renderer = entity.TryGetComponent<Pillar::MeshRendererComponent>();
        if (!type)
        {
            const Pillar::AssetID mesh = renderer ? renderer->MeshID : Pillar::AssetID();
            if (const auto data = Pillar::AssetRegistry::Get().GetMeshData(mesh))
                return Pillar::SuggestCollider(*data);
            type = mesh == Pillar::BuiltinAssets::Sphere ? Pillar::Collider3DType::Sphere
                 : mesh == Pillar::BuiltinAssets::Capsule ? Pillar::Collider3DType::Capsule
                 : mesh == Pillar::BuiltinAssets::Cylinder ? Pillar::Collider3DType::Cylinder : Pillar::Collider3DType::Box;
        }
        if (*type == Pillar::Collider3DType::Mesh)
            return Pillar::Collider3DComponent::Mesh();
        if (*type == Pillar::Collider3DType::Hull)
            return Pillar::Collider3DComponent::Hull();
        if (renderer)
        {
            if (const auto& mesh = Pillar::AssetRegistry::Get().GetMesh(renderer->MeshID))
                return Pillar::Collider3DComponent::Around(*type, mesh->GetBox().Min, mesh->GetBox().Max);
        }
        Pillar::Collider3DComponent collider;
        collider.Type = *type;
        return collider;
    }

    void InspectorPanel::DrawCollider3DComponent(Pillar::Entity entity)
    {
        ImGui::PushID("Collider3DComponent");
        const bool open = DrawComponentHeader<Pillar::Collider3DComponent>("Collider (3D)", entity);
        if (!open && !entity.HasComponent<Pillar::Collider3DComponent>())
            return; // Component was removed

        if (open)
        {
            auto& collider = entity.GetComponent<Pillar::Collider3DComponent>();
            const auto fit = [&](std::optional<Pillar::Collider3DType> type) {
                const auto fitting = MakeFittingCollider(entity, type);
                collider.Type = fitting.Type;
                collider.HalfExtents = fitting.HalfExtents;
                collider.Radius = fitting.Radius;
                collider.Height = fitting.Height;
                collider.Offset = fitting.Offset;
                collider.Rotation = fitting.Rotation;
            };

            int type = static_cast<int>(collider.Type);
            Label("Shape", "Simple shapes are the fastest. Capsules suit characters, because they don't catch on steps and edges.\n"
                           "Mesh: exactly what is drawn, with all holes. For scenery.\n"
                           "Shrink-wrap: as if foil was pulled tight around it. For what falls.");
            if (ImGui::Combo("##Type", &type, "Box\0" "Sphere\0" "Capsule\0" "Cylinder\0" "Mesh\0" "Shrink-wrap\0"))
                fit(static_cast<Pillar::Collider3DType>(type));

            constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
            if (collider.UsesMesh())
            {
                Label("Mesh", "Empty: the one that the object shows. A simpler one of your own is faster.");
                AssetField("##ColliderMesh", Pillar::AssetType::Mesh, collider.MeshID);
                if (!Pillar::FindColliderMesh(entity))
                    ImGui::TextDisabled("There is no mesh. It is a box.");
                else if (collider.Type == Pillar::Collider3DType::Mesh && !Pillar::IsColliderExact(entity))
                    ImGui::TextDisabled("It falls or senses, so it gets a shrink-wrap.");
            }
            else if (collider.Type == Pillar::Collider3DType::Box)
            {
                glm::vec3 size = collider.HalfExtents * 2.0f;
                Label("Size", "Before the object's own scale");
                if (ImGui::DragFloat3("##Size", &size.x, 0.01f, 0.0f, 10000.0f, "%.2f", flags))
                    collider.HalfExtents = size * 0.5f;
            }
            else
            {
                Label("Radius", "Before the object's own scale");
                ImGui::DragFloat("##Radius", &collider.Radius, 0.01f, 0.0f, 10000.0f, "%.2f", flags);
                if (collider.Type != Pillar::Collider3DType::Sphere)
                {
                    Label("Height", "From end to end, before the object's own scale");
                    ImGui::DragFloat("##Height", &collider.Height, 0.01f, 0.0f, 10000.0f, "%.2f", flags);
                }
            }
            Label("Offset", "Moves the shape away from the middle of the object");
            ImGui::DragFloat3("##Offset", &collider.Offset.x, 0.01f, 0.0f, 0.0f, "%.2f");
            if (!collider.UsesMesh() && ImGui::Button("Fit to the mesh", ImVec2(-1, 0)))
                fit(collider.Type);
            if (ImGui::Button("Pick the best shape", ImVec2(-1, 0)))
                fit(std::nullopt);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("The simplest shape that still looks like the mesh");

            Label("Grip", "0 slides like ice, 1 grips like rubber.");
            ImGui::SliderFloat("##Friction", &collider.Friction, 0.0f, 1.0f, "%.2f");
            Label("Bounce", "0 doesn't bounce, 1 bounces back as high as it fell from.");
            ImGui::SliderFloat("##Restitution", &collider.Restitution, 0.0f, 1.0f, "%.2f", flags);
            Label("Rolling", "How soon a ball on it comes to rest: 0 never, 0.02 on a hard floor, 0.1 on grass. The higher one of the two that touch counts.");
            ImGui::DragFloat("##RollingResistance", &collider.RollingResistance, 0.001f, 0.0f, 1.0f, "%.3f", flags);
            Label("Density", "Kilograms per cubic metre. Water is 1000, wood about 600, steel 7800.");
            ImGui::DragFloat("##Density", &collider.Density, 5.0f, 0.001f, 100000.0f, "%.0f", flags);
            Label("Sensor", "Notices touches, but lets everything through");
            ImGui::Checkbox("##IsSensor", &collider.IsSensor);

            if (ImGui::TreeNode("What it touches"))
            {
                const auto bits = [](const char* label, const char* tooltip, uint16_t& value) {
                    Label(label, tooltip);
                    int number = value;
                    if (ImGui::InputInt(("##" + std::string(label)).c_str(), &number, 0, 0, ImGuiInputTextFlags_CharsHexadecimal))
                        value = static_cast<uint16_t>(number & 0xFFFF);
                };
                bits("Category", "What it is: one bit for each kind of thing, written as a hexadecimal number", collider.CategoryBits);
                bits("Touches", "The categories it touches. Two objects touch only if both want to.", collider.MaskBits);
                Label("Group", "Comes before the categories. Objects with the same number above 0 always touch, and with the same number below 0 never do, like the parts of one body. 0: no group");
                int group = collider.GroupIndex;
                if (ImGui::InputInt("##Group", &group, 1, 10))
                    collider.GroupIndex = static_cast<int16_t>(std::clamp(group, -32768, 32767));
                ImGui::TreePop();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    // Makes a file for a new material that starts as a copy. Returns its ID.
    static Pillar::AssetID CreateMaterial(const std::string& name, const Pillar::MaterialData& data)
    {
        auto& registry = Pillar::AssetRegistry::Get();
        std::string safe;
        for (const char c : name)
            safe += std::string("<>:\"/\\|?*").find(c) == std::string::npos && static_cast<unsigned char>(c) >= 32 ? c : '_';
        const auto folder = registry.GetRoot() / "materials";
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        std::filesystem::path file = folder / std::filesystem::u8path(safe + ".material.json");
        for (int i = 2; std::filesystem::exists(file, error); ++i)
            file = folder / std::filesystem::u8path(safe + " " + std::to_string(i) + ".material.json");
        if (!Pillar::SaveMaterial(file, data))
        {
            ConsolePanel::Log("Can't write '" + file.u8string() + "'", LogLevel::Error);
            return {};
        }
        registry.Scan();
        registry.AssignMissingIDs();
        ConsolePanel::Log("Created " + file.filename().u8string(), LogLevel::Info);
        return registry.FindByPath(file);
    }

    // Changes show at once. The file is written when the user lets go of a control.
    static void DrawMaterial(Pillar::AssetID id)
    {
        auto& registry = Pillar::AssetRegistry::Get();
        const auto material = registry.GetMaterial(id);
        if (!material)
            return;
        Pillar::MaterialData data = material->GetData();
        bool changed = false, finished = false;
        const auto done = [&](bool edited) {
            changed |= edited;
            finished |= ImGui::IsItemDeactivatedAfterEdit();
        };
        const auto texture = [&](const char* label, const char* control, Pillar::AssetID& asset, const char* tooltip) {
            Label(label, tooltip);
            if (AssetField(control, Pillar::AssetType::Texture, asset))
                changed = finished = true;
        };
        const auto combo = [&](const char* label, const char* control, auto& value, const char* items, const char* tooltip) {
            int index = static_cast<int>(value);
            Label(label, tooltip);
            if (ImGui::Combo(control, &index, items))
            {
                value = static_cast<std::decay_t<decltype(value)>>(index);
                changed = finished = true;
            }
        };

        Label("Colour", "Multiplied by the picture");
        done(ImGui::ColorEdit4("##BaseColor", &data.BaseColor.x));
        texture("Picture", "##BaseColorTexture", data.BaseColorTexture, "The picture on the surface");
        Label("Metal", "0 is plastic, wood or stone. 1 is bare metal.");
        done(ImGui::SliderFloat("##Metallic", &data.Metallic, 0.0f, 1.0f, "%.2f"));
        Label("Roughness", "0 is a mirror, 1 is chalk");
        done(ImGui::SliderFloat("##Roughness", &data.Roughness, 0.0f, 1.0f, "%.2f"));
        combo("Surface", "##Surface", data.Surface, "Solid\0Cut out\0See-through\0",
              "Solid ignores the alpha of the colour.\nCut out: a pixel is either there or missing, such as leaves.\nSee-through: glass and water.");
        if (data.Surface == Pillar::MaterialSurface::Cutout)
        {
            Label("Cut at alpha", "Pixels with less alpha than this are missing");
            done(ImGui::SliderFloat("##AlphaCutoff", &data.AlphaCutoff, 0.0f, 1.0f, "%.2f"));
        }
        if (data.Surface == Pillar::MaterialSurface::SeeThrough)
        {
            Label("Glassy", "0 fades everything with alpha, like paint on a window.\n1 is like glass, water or wet skin: highlights stay strong,\nand edges hide more of what is behind them.");
            done(ImGui::SliderFloat("##Glassy", &data.Glassy, 0.0f, 1.0f, "%.2f"));
            Label("Counts as solid", "For what is drawn later: ink lines go around it and not around\nwhat is inside, and sprites behind it are hidden.");
            if (ImGui::Checkbox("##SolidDepth", &data.SolidDepth))
                changed = finished = true;
        }
        combo("Light", "##Shading", data.Shading, "Lit\0Unlit\0", "Unlit shows the colour whatever the light");
        Label("Two-sided", "Also draw the back of each triangle, such as for leaves and flags");
        if (ImGui::Checkbox("##TwoSided", &data.TwoSided))
            changed = finished = true;

        if (ImGui::TreeNode("More"))
        {
            texture("Metal and rough", "##MetallicRoughness", data.MetallicRoughnessTexture, "Green multiplies the roughness and blue the metal, as in glTF files");
            texture("Bumps", "##Normal", data.NormalTexture, "A normal map: fakes small bumps with light");
            Label("Bump strength");
            done(ImGui::DragFloat("##NormalStrength", &data.NormalStrength, 0.01f, 0.0f, 5.0f, "%.2f"));
            texture("Small bumps", "##DetailNormal", data.DetailNormalTexture,
                    "A second normal map that repeats many times on top: pores, cloth, stone.\nIts blue darkens pores if the picture is imported as Data.");
            if (data.DetailNormalTexture)
            {
                Label("Small bumps repeat", "How often they repeat while the other pictures do so once");
                done(ImGui::DragFloat("##DetailScale", &data.DetailScale, 0.2f, 0.1f, 10000.0f, "%.1f"));
                Label("Small bump strength");
                done(ImGui::DragFloat("##DetailStrength", &data.DetailStrength, 0.01f, 0.0f, 5.0f, "%.2f"));
            }
            if (data.MetallicRoughnessTexture)
            {
                Label("Dark creases", "How much the red of \"Metal and rough\" keeps light out of folds.\nLeave it at 0 if the picture has nothing there.");
                done(ImGui::SliderFloat("##OcclusionStrength", &data.OcclusionStrength, 0.0f, 1.0f, "%.2f"));
            }
            Label("Light gets in", "For skin, wax and leaves: shadows get soft edges, and light shines\nthrough thin parts. There is no metal then. The blue of \"Metal and rough\"\nsays how thin a place is instead: 0 is thick, 1 is thin.");
            done(ImGui::SliderFloat("##Translucency", &data.Translucency, 0.0f, 1.0f, "%.2f"));
            if (data.Translucency > 0.0f)
            {
                Label("Colour inside", "What is left of white light on its way through");
                done(ImGui::ColorEdit3("##TranslucencyColor", &data.TranslucencyColor.x));
                Label("How deep", "How far light gets, in metres. Around 0.02 for people, more for giants.");
                done(ImGui::DragFloat("##TranslucencyDepth", &data.TranslucencyDepth, 0.002f, 0.001f, 10.0f, "%.3f"));
                Label("How thin", "Of the whole thing: 0 is thick, 1 is a leaf. The picture can make places thinner.");
                done(ImGui::SliderFloat("##Thinness", &data.Thinness, 0.0f, 1.0f, "%.2f"));
            }
            Label("Glow", "Light the surface gives off by itself");
            done(ImGui::ColorEdit3("##Emissive", &data.Emissive.x));
            Label("Glow strength");
            done(ImGui::DragFloat("##EmissiveStrength", &data.EmissiveStrength, 0.05f, 0.0f, 100.0f, "%.2f"));
            texture("Glow picture", "##EmissiveTexture", data.EmissiveTexture, "Multiplies the glow");
            Label("Glow gives light", "Where light bounces, what glows also lights what is around it.\nSwitch that off if there is a lamp in the same place.");
            done(ImGui::Checkbox("##GivesLight", &data.GivesLight));
            Label("Gets wet", "How much rain gets to it, if there is any. 0 keeps it dry, such as what is indoors.");
            done(ImGui::SliderFloat("##GetsWet", &data.GetsWet, 0.0f, 1.0f, "%.2f"));
            Label("Repeat", "How often the pictures repeat across the surface");
            done(ImGui::DragFloat2("##TexCoordScale", &data.TexCoordScale.x, 0.02f, 0.0f, 0.0f, "%.2f"));
            Label("Shift");
            done(ImGui::DragFloat2("##TexCoordOffset", &data.TexCoordOffset.x, 0.005f, 0.0f, 0.0f, "%.3f"));
            ImGui::TreePop();
        }

        if (changed)
            material->SetData(data);
        if (finished)
        {
            const auto file = registry.GetRoot() / std::filesystem::u8path(registry.GetPath(id));
            if (!Pillar::SaveMaterial(file, material->GetData()))
                ConsolePanel::Log("Can't write '" + file.u8string() + "'", LogLevel::Error);
        }
    }

    void InspectorPanel::DrawMeshRendererComponent(Pillar::Entity entity)
    {
        ImGui::PushID("MeshRendererComponent");
        const bool open = DrawComponentHeader<Pillar::MeshRendererComponent>("Mesh (3D)", entity);
        if (!open && !entity.HasComponent<Pillar::MeshRendererComponent>())
            return; // Component was removed

        if (open)
        {
            auto& renderer = entity.GetComponent<Pillar::MeshRendererComponent>();
            Label("Visible");
            ImGui::Checkbox("##Visible", &renderer.Visible);
            Label("Shadow", "Whether it casts one. See-through materials never do.");
            ImGui::Checkbox("##CastsShadows", &renderer.CastsShadows);
            Label("Mesh", "The shape");
            AssetField("##Mesh", Pillar::AssetType::Mesh, renderer.MeshID);

            size_t parts = 1;
            if (const auto& mesh = Pillar::AssetRegistry::Get().GetMesh(renderer.MeshID))
            {
                parts = mesh->GetLevels()[0].SubMeshes.size();
                uint32_t indices = 0;
                for (const auto& part : mesh->GetLevels()[0].SubMeshes)
                    indices += part.IndexCount;
                ImGui::TextDisabled("%u triangles, %zu %s, %zu %s of detail", indices / 3, parts, parts == 1 ? "part" : "parts",
                                    mesh->GetLevels().size(), mesh->GetLevels().size() == 1 ? "level" : "levels");
            }

            for (size_t part = 0; part < parts; ++part)
            {
                ImGui::PushID(static_cast<int>(part));
                Pillar::AssetID material = renderer.GetMaterial(part);
                const auto assign = [&](Pillar::AssetID id) {
                    while (renderer.MaterialIDs.size() <= part)
                        renderer.MaterialIDs.push_back(renderer.GetMaterial(renderer.MaterialIDs.size()));
                    renderer.MaterialIDs[part] = id;
                };

                const std::string label = parts == 1 ? "Material" : "Material " + std::to_string(part + 1);
                Label(label.c_str(), "What the surface looks like. Objects can share one.");
                if (AssetField("##Material", Pillar::AssetType::Material, material))
                    assign(material);
                material = renderer.GetMaterial(part);

                if (material == Pillar::BuiltinAssets::DefaultMaterial)
                    ImGui::TextDisabled("Plain grey. Make a new material to change it.");
                if (ImGui::SmallButton("New material"))
                {
                    // White to start with, so that a picture shows in its own colours
                    const auto current = material == Pillar::BuiltinAssets::DefaultMaterial ? nullptr : Pillar::AssetRegistry::Get().GetMaterial(material);
                    if (const auto id = CreateMaterial(entity.GetComponent<Pillar::TagComponent>().Tag, current ? current->GetData() : Pillar::MaterialData()))
                        assign(material = id);
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Makes a copy of this material that only this object uses");
                if (material != Pillar::BuiltinAssets::DefaultMaterial &&
                    ImGui::TreeNodeEx("Look", parts == 1 ? ImGuiTreeNodeFlags_DefaultOpen : 0))
                {
                    DrawMaterial(material);
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

}
