#version 450 core

layout(location = 0) in vec4 v_Color;
layout(location = 1) in vec2 v_TexCoord;
layout(location = 2) flat in int v_TexIndex;

layout(location = 0) out vec4 o_Color;

// Array elements occupy consecutive texture slots starting at 0.
PIL_TEXTURE(0, 0) sampler2D u_Textures[32];

// One draw mixes textures, so the slot varies between fragments. OpenGL only
// defines sampler-array indices that are constant across a draw, so it selects
// through constant indices. Gradients are taken before the branch, where
// implicit derivatives are still defined.
vec4 SampleSlot(int slot, vec2 uv)
{
#ifdef PIL_OPENGL
    vec2 dx = dFdx(uv);
    vec2 dy = dFdy(uv);
#define PIL_SLOT(i) case i: return textureGrad(u_Textures[i], uv, dx, dy);
    switch (slot)
    {
        PIL_SLOT(0) PIL_SLOT(1) PIL_SLOT(2) PIL_SLOT(3) PIL_SLOT(4) PIL_SLOT(5) PIL_SLOT(6) PIL_SLOT(7)
        PIL_SLOT(8) PIL_SLOT(9) PIL_SLOT(10) PIL_SLOT(11) PIL_SLOT(12) PIL_SLOT(13) PIL_SLOT(14) PIL_SLOT(15)
        PIL_SLOT(16) PIL_SLOT(17) PIL_SLOT(18) PIL_SLOT(19) PIL_SLOT(20) PIL_SLOT(21) PIL_SLOT(22) PIL_SLOT(23)
        PIL_SLOT(24) PIL_SLOT(25) PIL_SLOT(26) PIL_SLOT(27) PIL_SLOT(28) PIL_SLOT(29) PIL_SLOT(30) PIL_SLOT(31)
    }
    return vec4(1.0);
#else
    return texture(u_Textures[PIL_NONUNIFORM(slot)], uv);
#endif
}

void main()
{
    o_Color = SampleSlot(v_TexIndex, v_TexCoord) * v_Color;
}
