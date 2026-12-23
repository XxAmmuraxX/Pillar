#version 450 core

layout(location = 0) in vec2 v_TexCoord;

layout(location = 0) out vec4 o_Color;

PIL_TEXTURE(0, 0) sampler2D u_Texture;

PIL_PUSH_CONSTANTS ChromaticAberrationParams
{
    float u_Intensity;
    float u_Offset;
};

void main()
{
    vec2 dir = v_TexCoord - vec2(0.5);
    vec2 offset = dir * u_Offset * u_Intensity;

    float r = texture(u_Texture, v_TexCoord + offset).r;
    float g = texture(u_Texture, v_TexCoord).g;
    float b = texture(u_Texture, v_TexCoord - offset).b;
    float a = texture(u_Texture, v_TexCoord).a;

    o_Color = vec4(r, g, b, a);
}
