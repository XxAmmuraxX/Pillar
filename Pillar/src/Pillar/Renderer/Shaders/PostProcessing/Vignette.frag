#version 450 core

layout(location = 0) in vec2 v_TexCoord;

layout(location = 0) out vec4 o_Color;

PIL_TEXTURE(0, 0) sampler2D u_Texture;

PIL_PUSH_CONSTANTS VignetteParams
{
    float u_Intensity;
    float u_Radius;
    float u_Softness;
};

void main()
{
    vec4 color = texture(u_Texture, v_TexCoord);
    vec2 center = vec2(0.5, 0.5);
    float dist = distance(v_TexCoord, center);
    float vignette = smoothstep(u_Radius, u_Radius - u_Softness, dist);
    o_Color = vec4(mix(color.rgb, color.rgb * vignette, u_Intensity), color.a);
}
