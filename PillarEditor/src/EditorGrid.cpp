#include "EditorGrid.h"
#include "Pillar/Renderer/Buffer.h"
#include "Pillar/Renderer/CommandList.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/Shader.h"

namespace PillarEditor {

    // Lines made of quads would shimmer far away and need thousands of them. Instead, each pixel
    // works out which point of the floor it shows and how close that is to a line.
    static constexpr const char* VertexSource = R"(#version 450 core
PIL_PUSH_CONSTANTS Grid { mat4 u_ViewProjection; mat4 u_ToWorld; };

layout(location = 0) in vec2 a_Position;

layout(location = 0) out vec4 v_Near;
layout(location = 1) out vec4 v_Far;

void main()
{
    v_Near = u_ToWorld * vec4(a_Position, 1.0, 1.0);
    v_Far = u_ToWorld * vec4(a_Position, 0.0, 1.0); // Its w is 0 for a perspective camera: endlessly far
    gl_Position = vec4(a_Position, 0.0, 1.0);
}
)";

    static constexpr const char* FragmentSource = R"(#version 450 core
PIL_PUSH_CONSTANTS Grid { mat4 u_ViewProjection; mat4 u_ToWorld; };

layout(location = 0) in vec4 v_Near;
layout(location = 1) in vec4 v_Far;

layout(location = 0) out vec4 o_Color;

// How much of the pixel a line covers, for lines at every whole number.
vec2 Lines(vec2 place, vec2 pixel)
{
    vec2 distance = abs(fract(place - 0.5) - 0.5) / pixel; // In pixels
    vec2 lines = clamp(1.2 - distance, 0.0, 1.0);
    return lines * clamp(1.0 - pixel * 2.0, 0.0, 1.0); // Fade out before they run into each other
}

void main()
{
    vec3 start = v_Near.xyz / v_Near.w;
    vec3 direction = v_Far.xyz - start * v_Far.w;
    float distance = -start.y / direction.y;
    vec3 floorPoint = start + direction * distance;
    vec2 place = floorPoint.xz;
    vec2 pixel = max(fwidth(place), vec2(1e-6));
    if (distance <= 0.0 || direction.y == 0.0)
        discard;

    vec2 small = Lines(place, pixel), large = Lines(place / 10.0, pixel / 10.0);
    vec4 color = vec4(vec3(0.45), max(max(small.x, small.y) * 0.25, max(large.x, large.y) * 0.5));
    vec2 axis = clamp(1.6 - abs(place) / pixel, 0.0, 1.0);
    color = mix(color, vec4(0.85, 0.25, 0.25, 0.9), axis.y); // z = 0 is the X axis
    color = mix(color, vec4(0.3, 0.45, 0.95, 0.9), axis.x);
    if (color.a < 0.004)
        discard;

    vec4 position = u_ViewProjection * vec4(floorPoint, 1.0);
    // Slightly further away than it is, so a floor at the same height covers it cleanly.
    gl_FragDepth = position.z / position.w * 0.998;
    o_Color = color;
}
)";

    void EditorGrid::Draw(Pillar::CommandList& commands, const Pillar::SceneView& view)
    {
        using namespace Pillar;
        struct Constants
        {
            glm::mat4 ViewProjection, ToWorld;
        };

        if (!m_Pipeline)
        {
            const glm::vec2 corners[3] = { { -1.0f, -1.0f }, { 3.0f, -1.0f }, { -1.0f, 3.0f } };
            m_Triangle = VertexBuffer::Create(corners, sizeof(corners));
            PipelineSpecification spec;
            spec.DebugName = "Editor grid";
            spec.ShaderProgram = Shader::Create(VertexSource, FragmentSource);
            spec.VertexLayout = { { ShaderDataType::Float2, "a_Position" } };
            spec.Layout.PushConstants = { sizeof(Constants), ShaderStage::AllGraphics };
            spec.Blend = BlendMode::Alpha;
            spec.DepthTest = true;
            spec.DepthWrite = false;
            spec.DepthCompare = CompareOp::GreaterOrEqual;
            spec.Attachments = commands.GetTargetFormats();
            if (!spec.ShaderProgram)
                return;
            m_Pipeline = Pipeline::Create(spec);
            if (!m_Pipeline)
                return;
        }

        const glm::mat4 viewProjection = view.GetViewProjection();
        commands.BindPipeline(*m_Pipeline);
        commands.SetPushConstants(Constants{ viewProjection, glm::inverse(viewProjection) });
        commands.BindVertexBuffer(*m_Triangle);
        commands.Draw(3);
    }

}
