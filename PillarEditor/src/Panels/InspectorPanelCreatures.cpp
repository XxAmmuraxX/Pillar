// The inspector's controls for joints, and for creatures: their legs, muscles, necks, arms and soft parts.

#include "InspectorPanel.h"
#include "../EditorConstants.h"
#include "../EditorLayer.h"
#include "../Utils/AssetField.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Creatures/BodyPartComponents.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Creatures/PersonComponent.h"
#include "Pillar/ECS/Components/Motion/AnimatorComponent.h"
#include "Pillar/ECS/Components/Motion/FeetComponent.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Components/Physics/CharacterComponent.h"
#include "Pillar/ECS/Components/Rendering/MeshRendererComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Components/Physics/RigidbodyComponent.h"
#include "Pillar/ECS/Scene.h"

#include <imgui.h>

#include <algorithm>
#include <string>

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

    static void DragDegrees(const char* label, const char* tooltip, float& radians, float from, float to)
    {
        float degrees = glm::degrees(radians);
        Label(label, tooltip);
        if (ImGui::DragFloat((std::string("##") + label).c_str(), &degrees, 0.5f, from, to, "%.0f degrees", ImGuiSliderFlags_AlwaysClamp))
            radians = glm::radians(degrees);
    }

    // For settings where 0 means that Pillar works it out
    static void Choose(const char* label, const char* tooltip, float& value, float usual, float most, const char* format)
    {
        bool isGiven = value > 0.0f;
        ImGui::PushID(label);
        Label(label, tooltip);
        if (ImGui::Checkbox("##Given", &isGiven))
            value = isGiven ? usual : 0.0f;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        if (isGiven)
            ImGui::DragFloat("##Value", &value, usual * 0.01f, usual * 0.01f, most, format, ImGuiSliderFlags_AlwaysClamp);
        else
            ImGui::TextDisabled("Pillar decides");
        ImGui::PopID();
    }

    // How many of the objects above this one belong to it
    static void CountParts(const char* label, const char* tooltip, uint32_t& parts, int most, const char* none)
    {
        int count = static_cast<int>(parts);
        Label(label, tooltip);
        if (ImGui::SliderInt((std::string("##") + label).c_str(), &count, 0, most, count == 0 ? none : "%d", ImGuiSliderFlags_AlwaysClamp))
            parts = static_cast<uint32_t>(count);
    }

    static void Mask(const char* label, const char* tooltip, uint16_t& bits)
    {
        int value = bits;
        Label(label, tooltip);
        if (ImGui::InputInt((std::string("##") + label).c_str(), &value, 0, 0, ImGuiInputTextFlags_CharsHexadecimal))
            bits = static_cast<uint16_t>(value & 0xFFFF);
    }

    // A list of the objects in the scene that fit
    template<typename Fits>
    static void PickObject(const char* label, const char* tooltip, const char* none, Pillar::Scene& scene, uint64_t& uuid, Fits&& fits)
    {
        const Pillar::Entity chosen = uuid ? scene.FindEntityByUUID(uuid) : Pillar::Entity();
        Label(label, tooltip);
        ImGui::PushID(label);
        if (ImGui::BeginCombo("##Object", chosen ? chosen.Name().c_str() : uuid ? "(missing)" : none))
        {
            if (ImGui::Selectable(none, uuid == 0))
                uuid = 0;
            for (Pillar::Entity candidate : scene.GetAllEntities())
            {
                if (!fits(candidate))
                    continue;
                ImGui::PushID(static_cast<int>(static_cast<entt::entity>(candidate)));
                if (ImGui::Selectable(candidate.Name().c_str(), candidate == chosen))
                    uuid = candidate.GetUUID();
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }

    static bool HasBody(Pillar::Entity entity)
    {
        return entity.HasComponent<Pillar::Rigidbody3DComponent>() || entity.HasComponent<Pillar::RigidbodyComponent>();
    }

    void InspectorPanel::DrawCharacterComponent(Pillar::Entity entity)
    {
        ImGui::PushID("CharacterComponent");
        const bool open = DrawComponentHeader<Pillar::CharacterComponent>("Character", entity);
        if (!open && !entity.HasComponent<Pillar::CharacterComponent>())
            return; // Component was removed

        if (open)
        {
            auto& character = entity.GetComponent<Pillar::CharacterComponent>();
            const auto number = [](const char* label, const char* tooltip, float& value, float step, float least, float most, const char* format) {
                Label(label, tooltip);
                ImGui::PushID(label);
                ImGui::DragFloat("##Value", &value, step, least, most, format, ImGuiSliderFlags_AlwaysClamp);
                ImGui::PopID();
            };
            if (!entity.HasComponent<Pillar::Collider3DComponent>())
                ImGui::TextWrapped("It needs a Collider (3D), best a capsule.");

            if (m_EditorLayer && m_EditorLayer->GetEditorState() == EditorState::Play)
            {
                ImGui::Checkbox("Steer it with the arrow keys and the space bar", &m_SteersCharacter);
                if (m_SteersCharacter && !ImGui::GetIO().WantTextInput)
                {
                    const auto key = [](ImGuiKey more, ImGuiKey less) { return float(ImGui::IsKeyDown(more)) - float(ImGui::IsKeyDown(less)); };
                    character.Move = glm::vec3(key(ImGuiKey_RightArrow, ImGuiKey_LeftArrow), 0.0f, key(ImGuiKey_DownArrow, ImGuiKey_UpArrow)) * 3.0f;
                    if (ImGui::IsKeyPressed(ImGuiKey_Space, false))
                        character.Jump = true;
                    if (auto* animator = entity.TryGetComponent<Pillar::AnimatorComponent>())
                        animator->MoveSpeed = glm::length(glm::vec2(character.Velocity.x, character.Velocity.z));
                }
                ImGui::TextDisabled("%s, %.1f m/s%s", character.IsOnGround ? "On the ground" : "In the air", glm::length(character.Velocity), character.HasRoom ? "" : ", no room to stand up");
            }

            number("Step height", "The highest step that it walks up without a jump", character.StepHeight, 0.005f, 0.0f, 10.0f, "%.2f m");
            DragDegrees("Steepest", "The steepest slope it can walk on. It slides down what is steeper.", character.MaxSlope, 0.0f, 85.0f);
            number("Quickness", "How fast it starts, stops and turns round, in metres per second, per second", character.Acceleration, 0.5f, 0.0f, 1000.0f, "%.0f");
            DragDegrees("Turns", "How fast it turns to look where it goes, in degrees per second. 0: only the game turns it.", character.TurnSpeed, 0.0f, 3600.0f);
            number("Jump height", "A person manages about half a metre. Games are usually kinder.", character.JumpHeight, 0.01f, 0.0f, 100.0f, "%.2f m");
            number("Air control", "How well it steers in the air: 0 not at all, 1 as well as on the ground", character.AirControl, 0.01f, 0.0f, 1.0f, "%.2f");
            number("Gravity", "1 is normal, 2 falls twice as hard.", character.GravityScale, 0.01f, 0.0f, 10.0f, "%.2f");
            number("Late jumps", "It can still jump this long after it has walked over an edge.", character.JumpGrace, 0.005f, 0.0f, 1.0f, "%.2f s");
            number("Early jumps", "A jump that is asked for this long before it lands still counts.", character.JumpMemory, 0.005f, 0.0f, 1.0f, "%.2f s");
            number("Mass", "Its weight presses on what it stands on.", character.Mass, 0.5f, 0.1f, 100000.0f, "%.1f kg");
            number("Strength", "How hard it can push things. A strong person manages about 500 newtons.", character.Strength, 5.0f, 0.0f, 1000000.0f, "%.0f N");
            Label("Switched on", "Off: it stays where it is, and nothing touches it.");
            ImGui::Checkbox("##IsEnabled", &character.IsEnabled);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawJointComponent(Pillar::Entity entity)
    {
        ImGui::PushID("JointComponent");
        const bool open = DrawComponentHeader<Pillar::JointComponent>("Joint", entity);
        if (!open && !entity.HasComponent<Pillar::JointComponent>())
            return; // Component was removed

        if (open)
        {
            using Pillar::JointType;
            using Pillar::JointMotor;
            auto& joint = entity.GetComponent<Pillar::JointComponent>();
            Pillar::Scene& scene = *entity.GetScene();
            constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
            const bool isFlat = entity.HasComponent<Pillar::RigidbodyComponent>();
            if (!HasBody(entity))
                ImGui::TextWrapped("This object needs a Rigidbody, and so does the other one.");

            int type = static_cast<int>(joint.Type);
            Label("Kind", "Hinge: doors, knees and wheels.\nBall: turns every way, like a shoulder.\nSlider: lifts and pistons.\nFixed: glued together.\nRope: only stops them from getting too far apart.");
            if (ImGui::Combo("##Type", &type, "Hinge\0" "Ball\0" "Slider\0" "Fixed\0" "Rope\0"))
                joint.Type = static_cast<JointType>(type);

            PickObject("Tied to", "The closest object above it with a Rigidbody, or the world if there is none. Or pick one.", "The body above it", scene, joint.OtherUUID,
                [&](Pillar::Entity candidate) { return candidate != entity && HasBody(candidate); });
            if (joint.Type != JointType::Fixed)
            {
                Label("Place", "Where the joint is, seen from this object");
                ImGui::DragFloat3("##Anchor", &joint.Anchor.x, 0.01f, 0.0f, 0.0f, "%.2f");
            }
            if (joint.Type == JointType::Slider || joint.Type == JointType::Ball || (joint.Type == JointType::Hinge && !isFlat))
            {
                Label("Axis", joint.Type == JointType::Hinge ? "It turns around this direction" : joint.Type == JointType::Slider ? "It moves along this direction" : "The direction in which the bone points");
                ImGui::DragFloat3("##Axis", &joint.Axis.x, 0.01f, -1.0f, 1.0f, "%.2f");
            }
            if (joint.Type == JointType::Rope)
            {
                Label("Length");
                ImGui::DragFloat("##Length", &joint.Length, 0.01f, 0.01f, 1000.0f, "%.2f m", flags);
                Label("Other end", "Where it is tied to the other object, seen from that one, or in the world");
                ImGui::DragFloat3("##OtherAnchor", &joint.OtherAnchor.x, 0.01f, 0.0f, 0.0f, "%.2f");
            }
            if (joint.Type == JointType::Ball)
            {
                DragDegrees("Leans up to", "To any side", joint.SwingLimit, 0.0f, 180.0f);
                DragDegrees("Twists up to", "Around its own length, both ways", joint.TwistLimit, 0.0f, 180.0f);
            }
            if (joint.Type == JointType::Hinge || joint.Type == JointType::Slider)
            {
                Label("Has limits");
                ImGui::Checkbox("##HasLimits", &joint.HasLimits);
                if (joint.HasLimits && joint.Type == JointType::Hinge)
                {
                    DragDegrees("From", nullptr, joint.LowerLimit, -180.0f, 0.0f);
                    DragDegrees("To", nullptr, joint.UpperLimit, 0.0f, 180.0f);
                }
                else if (joint.HasLimits)
                {
                    Label("From, to", "Metres from where it starts");
                    ImGui::DragFloatRange2("##Limits", &joint.LowerLimit, &joint.UpperLimit, 0.01f, -1000.0f, 1000.0f, "%.2f");
                }
            }
            if (joint.Type != JointType::Fixed && joint.Type != JointType::Rope)
            {
                int motor = static_cast<int>(joint.Motor);
                Label("Motor", "Holds: goes to its target and stays there, like a muscle.\nRuns: keeps turning or moving, like an engine.");
                if (ImGui::Combo("##Motor", &motor, "Off\0" "Holds\0" "Runs\0"))
                    joint.Motor = static_cast<JointMotor>(motor);
                if (joint.Motor != JointMotor::Off)
                {
                    const bool turns = joint.Type != JointType::Slider;
                    if (joint.Type == JointType::Ball)
                    {
                        glm::vec3 degrees = glm::degrees(glm::eulerAngles(joint.TargetRotation));
                        Label("Target", "How it should be turned, in degrees");
                        if (ImGui::DragFloat3("##TargetRotation", &degrees.x, 0.5f, -180.0f, 180.0f, "%.0f"))
                            joint.TargetRotation = glm::quat(glm::radians(degrees));
                    }
                    else if (turns)
                        DragDegrees(joint.Motor == JointMotor::Holds ? "Target" : "Speed", joint.Motor == JointMotor::Runs ? "Degrees per second" : nullptr, joint.Target, -3600.0f, 3600.0f);
                    else
                    {
                        Label(joint.Motor == JointMotor::Holds ? "Target" : "Speed");
                        ImGui::DragFloat("##Target", &joint.Target, 0.01f, -1000.0f, 1000.0f, joint.Motor == JointMotor::Holds ? "%.2f m" : "%.2f m/s");
                    }
                    Label("Strength", "The most it can do. A stronger push from outside wins.");
                    ImGui::DragFloat("##Strength", &joint.Strength, 1.0f, 0.0f, 10000000.0f, turns ? "%.0f Nm" : "%.0f N", flags | ImGuiSliderFlags_Logarithmic);
                }
                if (joint.Motor == JointMotor::Holds)
                {
                    Label("Firmness", "How quickly it gets there, in swings per second");
                    ImGui::SliderFloat("##Firmness", &joint.Firmness, 0.2f, 20.0f, "%.1f", flags);
                    Label("Damping", "1 arrives without swinging past the target, 0 never stops swinging.");
                    ImGui::SliderFloat("##Damping", &joint.Damping, 0.0f, 2.0f, "%.2f", flags);
                }
                if (joint.Motor == JointMotor::Off)
                {
                    Label("Friction", "Slows it down, like a stiff hinge");
                    ImGui::DragFloat("##Friction", &joint.Friction, 0.1f, 0.0f, 100000.0f, "%.1f", flags);
                }
            }
            Label("They touch", "Off: the two pass through each other. Usually they overlap at the joint.");
            ImGui::Checkbox("##Collides", &joint.Collides);
            Label("Switched on", "Off: they come apart.");
            ImGui::Checkbox("##IsEnabled", &joint.IsEnabled);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    static void CountLegs(Pillar::Entity entity, int& feet)
    {
        feet += entity.HasComponent<Pillar::LegComponent>();
        for (Pillar::Entity child : entity.GetChildren())
            CountLegs(child, feet);
    }

    void InspectorPanel::DrawCreatureComponent(Pillar::Entity entity)
    {
        ImGui::PushID("CreatureComponent");
        const bool open = DrawComponentHeader<Pillar::CreatureComponent>("Creature", entity);
        if (!open && !entity.HasComponent<Pillar::CreatureComponent>())
            return; // Component was removed

        if (open)
        {
            auto& creature = entity.GetComponent<Pillar::CreatureComponent>();
            constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
            int feet = 0;
            CountLegs(entity, feet);
            if (feet == 0)
                ImGui::TextWrapped("It has no legs yet. Give the last object of each leg a Leg component: Pillar finds the rest of the leg by itself.");
            else
                ImGui::TextDisabled("%d %s. Pillar works out how it walks.", feet, feet == 1 ? "leg" : "legs");
            if (m_EditorLayer && ImGui::Button("Try it out", ImVec2(-1, 0)))
                m_EditorLayer->OpenCreaturePanel();

            Label("Walks", "Where to, in metres per second along the axes of the world. Usually the game sets this.");
            ImGui::DragFloat3("##Move", &creature.Move.x, 0.05f, -50.0f, 50.0f, "%.1f");
            DragDegrees("Turns", "Degrees per second, counterclockwise as seen from above", creature.Turn, -360.0f, 360.0f);

            Choose("Fastest", "It won't walk faster than this. Pillar goes by the length of the legs.", creature.MaxSpeed, 2.0f, 100.0f, "%.2f m/s");
            Choose("Step time", "How long a foot is in the air. Short steps look hurried, long ones heavy.", creature.StepTime, 0.3f, 5.0f, "%.2f s");
            Label("Step height", "How high it lifts its feet. 1 is the length of the leg.");
            ImGui::SliderFloat("##StepHeight", &creature.StepHeight, 0.02f, 0.6f, "%.2f", flags);
            Label("Height", "1 stands as it was built. Less is crouching.");
            ImGui::SliderFloat("##Height", &creature.Height, 0.35f, 1.3f, "%.2f", flags);
            Label("Spread", "How far out its feet stand. 1 is as it was built, less pulls them in, and more stands wide. They walk to their new places one after the other.\nWith a low height it folds its legs around itself.");
            ImGui::SliderFloat("##Spread", &creature.Spread, 0.35f, 1.5f, "%.2f", flags);

            Label("Firmness", "How quickly the legs bring the body back to where it belongs");
            ImGui::SliderFloat("##Firmness", &creature.Firmness, 0.5f, 8.0f, "%.1f", flags);
            Label("Bounce", "0 settles at once, 1 goes on swinging for ever.");
            ImGui::SliderFloat("##Bounce", &creature.Bounce, 0.0f, 0.95f, "%.2f", flags);
            Label("Strength", "How many times its own weight the legs can push");
            ImGui::SliderFloat("##Strength", &creature.Strength, 1.0f, 8.0f, "%.1f", flags);
            Label("Leans with", "How much it leans the way the ground does. 0 stays level.");
            ImGui::SliderFloat("##FollowsGround", &creature.FollowsGround, 0.0f, 1.0f, "%.2f", flags);
            Label("Heft", "How much of its weight you see. 0 glides along evenly. With 1 it leans over the feet that carry it, and every step pushes it on. The larger it is, the more you see of it.");
            ImGui::SliderFloat("##Heft", &creature.Heft, 0.0f, 3.0f, "%.1f", flags);

            Label("From above", "For flat games that are seen from above. There is no ground to look for.");
            ImGui::Checkbox("##SeenFromAbove", &creature.SeenFromAbove);
            if (!creature.SeenFromAbove)
            {
                Label("Climbs", "Walks up walls and along ceilings, like a spider. For 3D");
                ImGui::Checkbox("##Climbs", &creature.Climbs);
                if (!creature.Climbs)
                {
                    bool hangs = creature.Clearance > 0.0f;
                    Label("Has a belly", "Something hangs down below its body. It then glides over roofs, wires and other things in its way, and never lets the belly touch them.");
                    if (ImGui::Checkbox("##Hangs", &hangs))
                        creature.Clearance = hangs ? 1.0f : 0.0f;
                    if (hangs)
                    {
                        Label("How far down", "From the middle of its body to the lowest point of the belly, in metres. It grows with the object's scale.");
                        ImGui::DragFloat("##Clearance", &creature.Clearance, 0.02f, 0.01f, 100.0f, "%.2f m", flags);
                    }
                }
                Mask("Ground", "The categories of things it can step on, as a hexadecimal number. Usually everything but creatures.", creature.GroundMask);
                bool falls = creature.LimpAt > 0.0f;
                Label("Falls over", "A hard hit knocks it over. It gets up again by itself.");
                if (ImGui::Checkbox("##Falls", &falls))
                    creature.LimpAt = falls ? 4.0f : 0.0f;
                if (falls)
                {
                    Label("From a hit of", "By how much the hit has to change its speed");
                    ImGui::DragFloat("##LimpAt", &creature.LimpAt, 0.05f, 0.1f, 100.0f, "%.1f m/s", flags);
                    Label("Stays down", nullptr);
                    ImGui::DragFloat("##LimpTime", &creature.LimpTime, 0.05f, 0.1f, 60.0f, "%.1f s", flags);
                }
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawLegComponent(Pillar::Entity entity)
    {
        ImGui::PushID("LegComponent");
        const bool open = DrawComponentHeader<Pillar::LegComponent>("Leg", entity);
        if (!open && !entity.HasComponent<Pillar::LegComponent>())
            return; // Component was removed

        if (open)
        {
            auto& leg = entity.GetComponent<Pillar::LegComponent>();
            Pillar::Entity above = entity.GetParent();
            while (above && !above.HasComponent<Pillar::CreatureComponent>())
                above = above.GetParent();
            if (above)
                ImGui::TextDisabled("The foot of %s", above.Name().c_str());
            else
                ImGui::TextWrapped("The foot of a creature. No object above it has a Creature component yet.");
            Label("Is free", "This limb has something else to do, such as an arm that reaches for something. Its foot lets go, and the others carry on without it.\nOff again: the foot comes down in one step from wherever it is.");
            ImGui::Checkbox("##IsFree", &leg.IsFree);
            Label("Holds on", "Its foot goes to a place in one step, such as a wall or the edge of a roof, and stays there whatever the body does.\nOff again: it walks back.");
            if (ImGui::Checkbox("##Holds", &leg.Holds) && leg.Holds && leg.HoldPlace == glm::vec3(0.0f))
                leg.HoldPlace = entity.GetScene()->GetWorldPosition(entity); // Begin where it is.
            if (leg.Holds)
            {
                Label("Place", "In the world. If that is a little too far away, the foot reaches for it.");
                ImGui::DragFloat3("##HoldPlace", &leg.HoldPlace.x, 0.01f, 0.0f, 0.0f, "%.2f");
                Label("Faces", "Which way the surface looks there, such as 0, 1, 0 for a roof. 0: Pillar finds that out.");
                ImGui::DragFloat3("##HoldNormal", &leg.HoldNormal.x, 0.01f, -1.0f, 1.0f, "%.2f");
            }
            bool isGiven = leg.Rhythm >= 0.0f;
            Label("Own rhythm", "When it steps, compared to the other legs. Off: Pillar decides, so that the creature stays in balance.");
            if (ImGui::Checkbox("##Given", &isGiven))
                leg.Rhythm = isGiven ? 0.0f : -1.0f;
            if (isGiven)
            {
                Label("Steps at", "From 0 to 1. Two legs with the same number step together, and with 0.5 between them they take turns.");
                ImGui::SliderFloat("##Rhythm", &leg.Rhythm, 0.0f, 0.99f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            }
            Label("Lies flat", "Turns the foot the way the ground leans, and keeps it from turning while it stands. For feet with a sole, not for tips");
            ImGui::Checkbox("##LiesFlat", &leg.LiesFlat);
            CountParts("Bones", "How many of the objects above the foot are the leg. For models whose legs begin at a bone of the back", leg.Parts, 8, "All up to the body");
            CountParts("Stiff bones", "How many of those belong to a foot that lies flat. 1 for an ankle that is well above the sole", leg.FootParts, 4, "None");
            Choose("Step time", "How long this foot is in the air. Pillar gives all legs the same time.", leg.StepTime, 0.5f, 5.0f, "%.2f s");
            Choose("Step height", "How high it is lifted. 1 is the length of the leg. Pillar lifts it as high as the others.", leg.StepHeight, 0.2f, 0.6f, "%.2f");
            Choose("Carries", "How much of the weight. 2 is twice as much as the others. Legs that carry much take turns.", leg.Share, 2.0f, 20.0f, "%.1f times as much");
            Choose("Stays out", "The spread of the creature doesn't pull this foot in any further than this. For one that would end up inside of a low belly", leg.LeastSpread, 0.8f, 1.0f, "%.2f");
            Label("Thickness", "Of the leg, from the middle to the outside. Counts when it is limp or has muscles.");
            ImGui::DragFloat("##Thickness", &leg.Thickness, 0.001f, 0.005f, 10.0f, "%.3f m", ImGuiSliderFlags_AlwaysClamp);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawMuscleComponent(Pillar::Entity entity)
    {
        ImGui::PushID("MuscleComponent");
        const bool open = DrawComponentHeader<Pillar::MuscleComponent>("Muscles", entity);
        if (!open && !entity.HasComponent<Pillar::MuscleComponent>())
            return; // Component was removed

        if (open)
        {
            auto& muscles = entity.GetComponent<Pillar::MuscleComponent>();
            if (!entity.HasComponent<Pillar::CreatureComponent>())
                ImGui::TextWrapped("Muscles belong beside a Creature component.");
            Label("Brain", "Keeps it in balance. It has to be trained for this body.");
            AssetField("##Brain", Pillar::AssetType::Brain, muscles.BrainID);
            if (!muscles.BrainID)
                ImGui::TextWrapped("Without a brain it can only walk calmly.");
            if (m_EditorLayer && ImGui::Button("Train a brain", ImVec2(-1, 0)))
                m_EditorLayer->OpenCreaturePanel();
            Label("Strength", "Compared to the muscles that the brain has practised with");
            ImGui::SliderFloat("##Strength", &muscles.Strength, 0.2f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            Label("Gets up", "Picks itself up after a fall");
            ImGui::Checkbox("##GetsUp", &muscles.GetsUp);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    // Fills in what usually lies beside the motions that the animator plays already.
    static Pillar::PersonComponent MakePerson(Pillar::Entity entity)
    {
        const auto& registry = Pillar::AssetRegistry::Get();
        Pillar::PersonComponent person;
        person.BrainID = registry.FindByPath("brains/person.brain");
        for (const auto& motion : entity.GetComponent<Pillar::AnimatorComponent>().BySpeed)
        {
            const std::string path = registry.GetPath(motion.MotionID), folder = path.substr(0, path.find_last_of('/') + 1);
            if (!person.GetUpFromBackID)
                person.GetUpFromBackID = registry.FindByPath(folder + "GetUpFromBack.motion");
            if (!person.GetUpFromFrontID)
                person.GetUpFromFrontID = registry.FindByPath(folder + "GetUpFromFront.motion");
        }
        return person;
    }

    void InspectorPanel::DrawPersonComponent(Pillar::Entity entity)
    {
        ImGui::PushID("PersonComponent");
        const bool open = DrawComponentHeader<Pillar::PersonComponent>("Real body", entity);
        if (!open && !entity.HasComponent<Pillar::PersonComponent>())
            return; // Component was removed

        if (open)
        {
            auto& person = entity.GetComponent<Pillar::PersonComponent>();
            constexpr ImGuiSliderFlags flags = ImGuiSliderFlags_AlwaysClamp;
            if (!entity.HasComponent<Pillar::AnimatorComponent>())
                ImGui::TextWrapped("This belongs beside an Animator, on the top object of somebody with bones.");
            Label("Brain", "Keeps the balance when something hits them. brains/person.brain can do that for all kinds of people.");
            AssetField("##Brain", Pillar::AssetType::Brain, person.BrainID);
            if (!person.BrainID)
                ImGui::TextWrapped("Without a brain they go down like a doll.");
            Label("Always real", "Moves with muscles all the time, and not only when something hits them. Costs more.");
            ImGui::Checkbox("##AlwaysReal", &person.IsAlwaysReal);
            Label("Minds hits", "What would change their speed by this much makes the real body take over. 0: only code does.");
            ImGui::DragFloat("##HitAt", &person.HitAt, 0.01f, 0.0f, 20.0f, "%.2f m/s", flags);
            Label("Landing", "Whoever comes down faster than this can't just walk on. 7 is a fall of 2.5 metres. 0: never");
            ImGui::DragFloat("##HardLanding", &person.HardLanding, 0.05f, 0.0f, 100.0f, "%.1f m/s", flags);
            Label("Strength", "Of the muscles. 1 is a fit person.");
            ImGui::SliderFloat("##Strength", &person.Strength, 0.2f, 3.0f, "%.2f", flags);
            Label("Mass", "0: what is usual for their height");
            ImGui::DragFloat("##Mass", &person.Mass, 0.5f, 0.0f, 10000.0f, person.Mass > 0.0f ? "%.0f kg" : "Usual", flags);
            Label("Knocked out", "Goes down, and stays down until this is off again");
            ImGui::Checkbox("##IsLimp", &person.IsLimp);
            Label("Gets up", nullptr);
            ImGui::Checkbox("##GetsUp", &person.GetsUp);
            if (person.GetsUp)
            {
                Label("After", "How long they lie there");
                ImGui::DragFloat("##DownTime", &person.DownTime, 0.05f, 0.0f, 600.0f, "%.1f s", flags);
                Label("From back", "A motion that begins lying on the back");
                AssetField("##FromBack", Pillar::AssetType::Motion, person.GetUpFromBackID);
                Label("From front", "A motion that begins lying face down");
                AssetField("##FromFront", Pillar::AssetType::Motion, person.GetUpFromFrontID);
            }
            Mask("Category", "What the parts of the body are, as a hexadecimal number", person.CategoryBits);
            Mask("Touches", "The categories of things that they touch", person.MaskBits);
            if (m_EditorLayer && m_EditorLayer->GetEditorState() == EditorState::Play)
            {
                const char* states[] = { "Moved by motions", "Keeps the balance", "Fell down", "Gets up" };
                ImGui::TextDisabled("%s", states[static_cast<int>(person.State)]);
                if (ImGui::Button("Push", ImVec2(-1, 0)))
                    m_EditorLayer->PushPerson(entity);
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    // The creature that a part belongs to, or else the topmost object
    static Pillar::Entity FindOwner(Pillar::Entity part)
    {
        Pillar::Entity above = part.GetParent();
        while (above && !above.HasComponent<Pillar::CreatureComponent>() && above.GetParent())
            above = above.GetParent();
        return above;
    }

    void InspectorPanel::DrawNeckComponent(Pillar::Entity entity)
    {
        ImGui::PushID("NeckComponent");
        const bool open = DrawComponentHeader<Pillar::NeckComponent>("Neck", entity);
        if (!open && !entity.HasComponent<Pillar::NeckComponent>())
            return; // Component was removed

        if (open)
        {
            auto& neck = entity.GetComponent<Pillar::NeckComponent>();
            constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
            if (const Pillar::Entity owner = FindOwner(entity))
                ImGui::TextDisabled("The head of %s", owner.Name().c_str());
            else
                ImGui::TextWrapped("This belongs on a head. The objects above it are its neck, but there are none.");
            if (const auto* bodies = m_EditorLayer && m_EditorLayer->GetEditorState() == EditorState::Play ? m_EditorLayer->GetBodySystem() : nullptr)
                ImGui::TextDisabled("%s", bodies->GetNeck(entity).IsGliding ? "It glides to its next place." : "It is still.");
            CountParts("Bones", "How many of the objects above the head are its neck. Set this for models, or the neck takes the bones of the back along.", neck.Parts, 16, "All up to the body");

            Label("Looks", "At something. If not, it looks ahead, as it was built.");
            ImGui::Checkbox("##Looks", &neck.Looks);
            if (neck.Looks)
            {
                PickObject("At", "Follows this object with its eyes", "A place in the world", *entity.GetScene(), neck.LookAtUUID, [&](Pillar::Entity candidate) { return candidate != entity; });
                Label("Place", neck.LookAtUUID ? "Seen from that object" : "In the world");
                ImGui::DragFloat3("##LookAt", &neck.LookAt.x, 0.05f, 0.0f, 0.0f, "%.2f");
                Label("Reaches for it", "0 stays above the body, 1 goes there if the neck is long enough.");
                ImGui::SliderFloat("##Reach", &neck.Reach, 0.0f, 1.0f, "%.2f", flags);
                if (neck.Reach > 0.0f)
                {
                    Choose("Distance", "How close it gets. Pillar takes twice the size of the head.", neck.Distance, 1.0f, 1000.0f, "%.2f m");
                    Label("From", "The side that it goes to, such as the way a window looks. 0: the side where it is anyway");
                    ImGui::DragFloat3("##LookFrom", &neck.LookFrom.x, 0.01f, -1.0f, 1.0f, "%.2f");
                }
            }
            DragDegrees("Rolls", "Turns the head around the way it looks. 180 is upside down. The whole neck shares the twist.", neck.Roll, -180.0f, 180.0f);
            Label("Stillness", "1 stays perfectly still in the world while the body moves, like a bird. 0 goes along with the body.");
            ImGui::SliderFloat("##Stillness", &neck.Stillness, 0.0f, 1.0f, "%.2f", flags);
            if (neck.Stillness > 0.0f)
            {
                Label("Slack", "How far the body may get away before the head follows. 1 is the length of the neck.");
                ImGui::SliderFloat("##Slack", &neck.Slack, 0.02f, 0.6f, "%.2f", flags);
            }
            Choose("Glide time", "How long it takes to get to its next place. Pillar goes by the length of the neck, and of the way.", neck.GlideTime, 0.5f, 10.0f, "%.2f s");
            Choose("Head size", "How far the head reaches to all sides. It keeps this far away from walls and the ground.", neck.HeadSize, 0.5f, 100.0f, "%.2f m");
            Label("Face", "Which way the face looks, seen from this object. 0: the way the body looks");
            ImGui::DragFloat3("##Face", &neck.Face.x, 0.01f, -1.0f, 1.0f, "%.2f");
            Mask("Goes around", "The categories of things that it doesn't go through, as a hexadecimal number", neck.GroundMask);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawArmComponent(Pillar::Entity entity)
    {
        ImGui::PushID("ArmComponent");
        const bool open = DrawComponentHeader<Pillar::ArmComponent>("Arm", entity);
        if (!open && !entity.HasComponent<Pillar::ArmComponent>())
            return; // Component was removed

        if (open)
        {
            auto& arm = entity.GetComponent<Pillar::ArmComponent>();
            constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
            if (const Pillar::Entity owner = FindOwner(entity))
                ImGui::TextDisabled("A hand of %s", owner.Name().c_str());
            else
                ImGui::TextWrapped("This belongs on a hand. The objects above it are its arm, but there are none.");
            if (const auto* bodies = m_EditorLayer && m_EditorLayer->GetEditorState() == EditorState::Play ? m_EditorLayer->GetBodySystem() : nullptr)
            {
                const Pillar::ArmState state = bodies->GetArm(entity);
                ImGui::TextDisabled("%s", state.IsOff ? "Nobody asks it for anything, or its limb is a leg right now." : state.IsTooShort ? "It is too short to get there." : state.IsTouching ? "It touches something." : state.HasArrived ? "It is there." : "It is in the air.");
            }
            CountParts("Bones", "How many of the objects above the hand are the arm", arm.Parts, 8, "All up to the body");

            int mode = static_cast<int>(arm.Mode);
            Label("Does", "Rests: wanders about a little.\nFeels around: looks for things near it, lays its hand on them, and moves on.\nHolds: stays exactly on its target, also while that moves.\nReaches: stretches its fingers out to the target.\nNothing: leaves the limb alone, such as one that is a leg right now.");
            if (ImGui::Combo("##Mode", &mode, "Rests\0" "Feels around\0" "Holds\0" "Reaches\0" "Nothing\0"))
                arm.Mode = static_cast<Pillar::ArmMode>(mode);
            if (arm.Mode == Pillar::ArmMode::Holds || arm.Mode == Pillar::ArmMode::Reaches)
            {
                PickObject("Target", "The hand stays on this object, wherever that goes", "A place in the world", *entity.GetScene(), arm.TargetUUID, [&](Pillar::Entity candidate) { return candidate != entity; });
                Label("Place", arm.TargetUUID ? "Seen from that object" : "In the world");
                ImGui::DragFloat3("##Target", &arm.Target.x, 0.01f, 0.0f, 0.0f, "%.2f");
                Label("Faces", "Which way the surface looks there. The palm lies flat on it. 0: the hand stays as it comes");
                ImGui::DragFloat3("##TargetNormal", &arm.TargetNormal.x, 0.01f, -1.0f, 1.0f, "%.2f");
            }
            Label("Grip", "How far the fingers close");
            ImGui::SliderFloat("##Grip", &arm.Grip, 0.0f, 1.0f, "%.2f", flags);
            Label("Restless", "How far it wanders, and how soon a feeling hand moves on. 0 keeps still.");
            ImGui::SliderFloat("##Restless", &arm.Restless, 0.0f, 3.0f, "%.2f", flags);
            Choose("Move time", "How long it takes to get somewhere. Pillar goes by the length of the arm, and of the way.", arm.MoveTime, 0.5f, 10.0f, "%.2f s");
            Label("Palm", "Which way the palm looks, seen from this object. 0: Pillar goes by how the fingers are bent");
            ImGui::DragFloat3("##Palm", &arm.Palm.x, 0.01f, -1.0f, 1.0f, "%.2f");
            Choose("Thickness", "Of the hand, from its bones to the palm", arm.Thickness, 0.05f, 10.0f, "%.3f m");
            Mask("Touches", "The categories of things that it can touch, as a hexadecimal number", arm.TouchMask);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void InspectorPanel::DrawSoftComponent(Pillar::Entity entity)
    {
        ImGui::PushID("SoftComponent");
        const bool open = DrawComponentHeader<Pillar::SoftComponent>("Soft part", entity);
        if (!open && !entity.HasComponent<Pillar::SoftComponent>())
            return; // Component was removed

        if (open)
        {
            auto& soft = entity.GetComponent<Pillar::SoftComponent>();
            constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
            if (!entity.GetParent())
                ImGui::TextWrapped("This belongs on a bone. It swings after the object above it, but there is none.");
            Label("Swings", "How quickly. Heavy and soft things are slow.");
            ImGui::SliderFloat("##Firmness", &soft.Firmness, 0.2f, 15.0f, "%.1f times a second", flags | ImGuiSliderFlags_Logarithmic);
            Label("Bounce", "0 settles at once, 1 goes on swinging for ever.");
            ImGui::SliderFloat("##Bounce", &soft.Bounce, 0.0f, 0.98f, "%.2f", flags);
            Label("At most", "How far it gets away from its place");
            ImGui::DragFloat("##Limit", &soft.Limit, 0.005f, 0.001f, 1000.0f, "%.3f m", flags);
            Label("Hangs", "Off: the whole bone moves, such as a belly.\nOn: it stays where it is attached and turns, such as an ear.");
            bool hangs = glm::length(soft.Middle) > 0.0f;
            if (ImGui::Checkbox("##Hangs", &hangs))
                soft.Middle = hangs ? glm::vec3(0.0f, 0.3f, 0.0f) : glm::vec3(0.0f);
            if (hangs)
            {
                Label("Weight at", "Where its weight sits, seen from this object");
                ImGui::DragFloat3("##Middle", &soft.Middle.x, 0.01f, 0.0f, 0.0f, "%.2f");
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    // The entries of the "Add Component" menu for all of these
    void InspectorPanel::DrawAddCreatureParts(Pillar::Entity entity)
    {
        const auto entry = [](const char* name, const char* tooltip)
        {
            const bool isChosen = ImGui::Selectable(name);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tooltip);
            if (isChosen)
                ImGui::CloseCurrentPopup();
            return isChosen;
        };
        if (!entity.HasComponent<Pillar::CharacterComponent>() && !HasBody(entity) && entry("Character", "Walks like a person in a game: up stairs and slopes, on lifts, and it jumps. It never falls over."))
        {
            entity.AddComponent<Pillar::CharacterComponent>().TurnSpeed = entity.HasComponent<Pillar::AnimatorComponent>() ? 10.0f : 0.0f; // A model looks where it goes.
            if (!entity.HasComponent<Pillar::Collider3DComponent>())
                entity.AddComponent<Pillar::Collider3DComponent>(entity.HasComponent<Pillar::MeshRendererComponent>() ? MakeFittingCollider(entity, Pillar::Collider3DType::Capsule) : Pillar::Collider3DComponent::Standing(0.3f, 1.8f));
        }
        if (entity.HasComponent<Pillar::AnimatorComponent>() && !entity.HasComponent<Pillar::PersonComponent>() && entry("Real body", "For people: they stumble when something hits them, catch themselves or fall, and get up again."))
            entity.AddComponent<Pillar::PersonComponent>(MakePerson(entity));
        if (!entity.HasComponent<Pillar::JointComponent>() && entry("Joint", "Ties this object to another one: doors, wheels, ropes and limbs. Both need a Rigidbody."))
            entity.AddComponent<Pillar::JointComponent>();
        if (!entity.HasComponent<Pillar::CreatureComponent>() && !entity.HasComponent<Pillar::LegComponent>() && entry("Creature", "For the body of something with legs. It then walks by itself. Comes with physics."))
        {
            entity.AddComponent<Pillar::CreatureComponent>();
            if (!HasBody(entity))
            {
                entity.AddComponent<Pillar::Rigidbody3DComponent>();
                if (!entity.HasComponent<Pillar::Collider3DComponent>())
                    entity.AddComponent<Pillar::Collider3DComponent>(MakeFittingCollider(entity));
            }
        }
        if (!entity.HasComponent<Pillar::LegComponent>() && !entity.HasComponent<Pillar::CreatureComponent>() && entry("Leg", "For the last object of each leg of a creature: the foot"))
            entity.AddComponent<Pillar::LegComponent>();
        if (entity.HasComponent<Pillar::CreatureComponent>() && !entity.HasComponent<Pillar::MuscleComponent>() && entry("Muscles", "The creature walks with real strength and can lose its balance. For a few big ones"))
            entity.AddComponent<Pillar::MuscleComponent>();
        if (!entity.GetParent())
            return; // The rest is for bones.
        if (!entity.HasComponent<Pillar::NeckComponent>() && entry("Neck", "For a head on a long neck. It stays perfectly still while the body moves, and looks at things."))
            entity.AddComponent<Pillar::NeckComponent>();
        if (!entity.HasComponent<Pillar::ArmComponent>() && entry("Arm", "For a hand. It wanders about, feels for things around it, or holds on to something."))
            entity.AddComponent<Pillar::ArmComponent>();
        if (!entity.HasComponent<Pillar::SoftComponent>() && entry("Soft part", "For bones that swing after the body: bellies, loose skin, ears and tails"))
            entity.AddComponent<Pillar::SoftComponent>();
    }

}
