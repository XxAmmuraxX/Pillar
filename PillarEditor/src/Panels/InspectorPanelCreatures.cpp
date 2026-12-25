// The inspector's controls for joints, creatures, their feet and their muscles.

#include "InspectorPanel.h"
#include "../EditorConstants.h"
#include "../EditorLayer.h"
#include "../Utils/AssetField.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/Assets/AssetRegistry.h"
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

            const Pillar::Entity other = joint.OtherUUID ? scene.FindEntityByUUID(joint.OtherUUID) : Pillar::Entity();
            Label("Tied to", "The closest object above it with a Rigidbody, or the world if there is none. Or pick one.");
            if (ImGui::BeginCombo("##Other", other ? other.Name().c_str() : joint.OtherUUID ? "(missing)" : "The body above it"))
            {
                if (ImGui::Selectable("The body above it", joint.OtherUUID == 0))
                    joint.OtherUUID = 0;
                for (Pillar::Entity candidate : scene.GetAllEntities())
                {
                    if (candidate == entity || !HasBody(candidate))
                        continue;
                    ImGui::PushID(static_cast<int>(static_cast<entt::entity>(candidate)));
                    if (ImGui::Selectable(candidate.Name().c_str(), candidate == other))
                        joint.OtherUUID = candidate.GetUUID();
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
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

            const auto choice = [&](const char* label, const char* tooltip, float& value, float usual, float most, const char* format)
            {
                bool isGiven = value > 0.0f;
                ImGui::PushID(label);
                Label(label, tooltip);
                if (ImGui::Checkbox("##Given", &isGiven))
                    value = isGiven ? usual : 0.0f;
                ImGui::SameLine();
                ImGui::SetNextItemWidth(-1);
                if (isGiven)
                    ImGui::DragFloat("##Value", &value, usual * 0.01f, usual * 0.01f, most, format, flags);
                else
                    ImGui::TextDisabled("Pillar decides");
                ImGui::PopID();
            };
            choice("Fastest", "It won't walk faster than this. Pillar goes by the length of the legs.", creature.MaxSpeed, 2.0f, 100.0f, "%.2f m/s");
            choice("Step time", "How long a foot is in the air. Short steps look hurried, long ones heavy.", creature.StepTime, 0.3f, 5.0f, "%.2f s");
            Label("Step height", "How high it lifts its feet. 1 is the length of the leg.");
            ImGui::SliderFloat("##StepHeight", &creature.StepHeight, 0.02f, 0.6f, "%.2f", flags);
            Label("Height", "1 stands as it was built. Less is crouching.");
            ImGui::SliderFloat("##Height", &creature.Height, 0.4f, 1.3f, "%.2f", flags);

            Label("Firmness", "How quickly the legs bring the body back to where it belongs");
            ImGui::SliderFloat("##Firmness", &creature.Firmness, 0.5f, 8.0f, "%.1f", flags);
            Label("Bounce", "0 settles at once, 1 goes on swinging for ever.");
            ImGui::SliderFloat("##Bounce", &creature.Bounce, 0.0f, 0.95f, "%.2f", flags);
            Label("Strength", "How many times its own weight the legs can push");
            ImGui::SliderFloat("##Strength", &creature.Strength, 1.0f, 8.0f, "%.1f", flags);
            Label("Leans with", "How much it leans the way the ground does. 0 stays level.");
            ImGui::SliderFloat("##FollowsGround", &creature.FollowsGround, 0.0f, 1.0f, "%.2f", flags);

            Label("From above", "For flat games that are seen from above. There is no ground to look for.");
            ImGui::Checkbox("##SeenFromAbove", &creature.SeenFromAbove);
            if (!creature.SeenFromAbove)
            {
                Label("Climbs", "Walks up walls and along ceilings, like a spider. For 3D");
                ImGui::Checkbox("##Climbs", &creature.Climbs);
                Label("Ground", "The categories of things it can step on, as a hexadecimal number. Usually everything but creatures.");
                int mask = creature.GroundMask;
                if (ImGui::InputInt("##GroundMask", &mask, 0, 0, ImGuiInputTextFlags_CharsHexadecimal))
                    creature.GroundMask = static_cast<uint16_t>(mask & 0xFFFF);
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
            bool isGiven = leg.Rhythm >= 0.0f;
            Label("Own rhythm", "When it steps, compared to the other legs. Off: Pillar decides, so that the creature stays in balance.");
            if (ImGui::Checkbox("##Given", &isGiven))
                leg.Rhythm = isGiven ? 0.0f : -1.0f;
            if (isGiven)
            {
                Label("Steps at", "From 0 to 1. Two legs with the same number step together, and with 0.5 between them they take turns.");
                ImGui::SliderFloat("##Rhythm", &leg.Rhythm, 0.0f, 0.99f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            }
            Label("Lies flat", "Turns the foot the way the ground leans. For feet with a sole, not for tips");
            ImGui::Checkbox("##LiesFlat", &leg.LiesFlat);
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
            const auto mask = [](const char* label, const char* tooltip, uint16_t& bits)
            {
                int value = bits;
                Label(label, tooltip);
                if (ImGui::InputInt((std::string("##") + label).c_str(), &value, 0, 0, ImGuiInputTextFlags_CharsHexadecimal))
                    bits = static_cast<uint16_t>(value & 0xFFFF);
            };
            mask("Category", "What the parts of the body are, as a hexadecimal number", person.CategoryBits);
            mask("Touches", "The categories of things that they touch", person.MaskBits);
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
    }

}
