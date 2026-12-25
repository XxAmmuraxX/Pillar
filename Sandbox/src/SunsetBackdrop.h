#pragma once

#include "Pillar/Renderer/EmbeddedShaders.h"
#include "Pillar/Renderer/PostProcessing.h"
#include "Pillar/Renderer/Renderer3D.h"

// Paints a sunset and a wet road wherever the scene left the picture empty. Where it left the picture
// see-through, both show. The first effect of a stack, for a scene drawn on a background with an
// alpha of 0.
class SunsetBackdrop : public Pillar::PostProcessEffect
{
public:
    // Another shader with the same inputs can paint another sky.
    explicit SunsetBackdrop(const char* fragment = Fragment) : m_Fragment(fragment) {}

    void Init() override
    {
        m_Pipeline = CreateFullscreenPipeline(
            Pillar::Shader::Create(Pillar::EmbeddedShaders::FullscreenVertex, m_Fragment),
            "SunsetBackdrop", sizeof(Camera));
    }

    // Without the street there is only a dark wall, for looking at the outline of a model. The seconds are for a
    // sky that moves.
    void SetView(const Pillar::SceneView& view, bool street, float seconds = 0.0f)
    {
        m_Camera = { glm::inverse(view.GetViewProjection()), glm::vec4(view.GetPosition(), street ? 1.0f + seconds : 0.0f) };
    }

    void Apply(Pillar::CommandList& commands, const std::shared_ptr<const Pillar::DescriptorSet>& input) override
    {
        if (!m_Pipeline)
            return;
        commands.BindPipeline(*m_Pipeline);
        commands.BindDescriptorSet(0, input);
        commands.SetPushConstants(m_Camera);
        DrawFullscreen(commands);
    }

private:
    struct Camera
    {
        glm::mat4 InverseViewProjection;
        glm::vec4 Eye;
    };
    Camera m_Camera{};
    std::shared_ptr<Pillar::Pipeline> m_Pipeline;
    const char* m_Fragment;

    static constexpr const char* Fragment = R"(#version 450 core
layout(location = 0) in vec2 v_TexCoord;
layout(location = 0) out vec4 o_Color;
PIL_TEXTURE(0, 0) sampler2D u_Scene;
PIL_PUSH_CONSTANTS Camera
{
    mat4 u_InverseViewProjection;
    vec4 u_Eye; // xyz position, w enables the street (and is 1 + the seconds)
};

float hash(vec2 p)
{
    vec3 q = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float noise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1,0)), f.x),
               mix(hash(i + vec2(0,1)), hash(i + vec2(1,1)), f.x), f.y);
}

float clouds(vec2 p)
{
    return noise(p) * 0.51 + noise(p * 2.13) * 0.27 +
           noise(p * 4.07) * 0.15 + noise(p * 9.17) * 0.07;
}

vec3 sunset(vec3 ray)
{
    vec3 sun = normalize(vec3(0.049, 0.017, -1.0));
    float d = length(ray - sun);
    float h = max(0.0, ray.y);
    vec2 p = vec2(ray.x, ray.y + 0.025 * ray.x) * vec2(9.0, 51.0);
    float mist = clouds(p + clouds(p * 0.37));
    float streak = smoothstep(0.35, 0.62, mist);
    float altitude = smoothstep(0.0, 0.39, h + 0.16 * (mist - 0.5));
    vec3 sky = mix(vec3(0.98, 0.45, 0.20), vec3(0.055, 0.06, 0.19), altitude);
    sky += (streak - 0.5) * 0.21 + 0.24 * exp(-d * 12.0);
    return mix(sky, vec3(1.0, 0.98, 0.82), 1.0 - smoothstep(0.012, 0.014, d));
}

vec3 street(vec2 p, float distanceToEye)
{
    // Ripples across the road. They fade out far away, where they would only flicker.
    float ripple = clouds(p * vec2(0.69, 4.8));
    float puddle = smoothstep(0.37, 0.65, ripple);
    float glint = exp(-abs(p.x - 0.049 * (38.0 - p.y)) / (0.9 + distanceToEye * 0.021));
    float reflection = mix(puddle, 0.52, smoothstep(40.0, 140.0, distanceToEye));
    vec3 asphalt = vec3(0.078, 0.062, 0.14) + reflection * vec3(0.20, 0.16, 0.28);
    asphalt += glint * (0.22 + 0.9 * reflection) * vec3(1.0, 0.76, 0.46);
    return asphalt;
}

void main()
{
    vec4 scene = texture(u_Scene, v_TexCoord);
    if (scene.a >= 1.0)
    {
        o_Color = scene;
        return;
    }
    // A depth of 0 is infinitely far away, so this is a direction.
    vec3 ray = normalize((u_InverseViewProjection * vec4(v_TexCoord * 2.0 - 1.0, 0.0, 1.0)).xyz);
    float t = u_Eye.y > 0.0 ? u_Eye.y / max(-ray.y, 0.0001) : 1000.0; // To the road, at a height of 0
    vec3 world;
    if (u_Eye.w == 0.0)
    {
        float glow = max(0.0, 1.0 - 1.5 * length(v_TexCoord - vec2(0.5, 0.34)));
        world = vec3(0.07, 0.05, 0.12) + 0.21 * glow;
    }
    else
        world = t < 200.0 ? street(u_Eye.xz + ray.xz * t, t) : sunset(ray);
    o_Color = vec4(scene.rgb + world * (1.0 - scene.a), 1.0);
}
)";
};
