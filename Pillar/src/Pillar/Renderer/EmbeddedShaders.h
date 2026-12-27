#pragma once

// ============================================================================
// EmbeddedShaders.h - Engine shader sources embedded in the library
// ============================================================================
// All engine shaders are written in backend-neutral GLSL 450 and use the
// macros documented in ShaderSource.h (PIL_PUSH_CONSTANTS, PIL_UNIFORM_BUFFER,
// PIL_TEXTURE, PIL_NONUNIFORM, PIL_VERTEX_INDEX). The active backend injects their definitions
// when it compiles the source. Every stage input/output declares an explicit
// location so the sources stay valid for SPIR-V compilation.
//
// List every new shader in EngineShaders.h, which has Vulkan builds compile it ahead of time.
//
// Pillar/src/Pillar/Renderer/Shaders/ ships file copies of the BatchQuad and
// post-processing shaders for the SDK; keep them identical to these strings.
// ============================================================================

namespace Pillar::EmbeddedShaders {

    // ========================================================================
    // BatchQuad Shader - Used by BatchRenderer2D for batched quad rendering
    // ========================================================================

    constexpr const char* BatchQuadVertex = R"(#version 450 core

layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Color;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in float a_TexIndex;

PIL_PUSH_CONSTANTS SceneParams
{
    mat4 u_ViewProjection;
};

layout(location = 0) out vec4 v_Color;
layout(location = 1) out vec2 v_TexCoord;
layout(location = 2) flat out int v_TexIndex;

void main()
{
    v_Color = a_Color;
    v_TexCoord = a_TexCoord;
    v_TexIndex = int(a_TexIndex + 0.5);
    gl_Position = u_ViewProjection * vec4(a_Position, 1.0);
}
)";

    // The same quads, but each one is an instance that is drawn with the indices 0, 1, 2, 2, 3, 0.
    constexpr const char* InstancedQuadVertex = R"(#version 450 core

layout(location = 0) in vec3 a_Corner;    // Bottom left.
layout(location = 1) in vec3 a_Right;     // From there to the bottom right.
layout(location = 2) in vec3 a_Up;        // From there to the top left.
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_TexCoords; // Of the bottom left and of the top right.
layout(location = 5) in int a_TexIndex;

PIL_PUSH_CONSTANTS SceneParams
{
    mat4 u_ViewProjection;
};

layout(location = 0) out vec4 v_Color;
layout(location = 1) out vec2 v_TexCoord;
layout(location = 2) flat out int v_TexIndex;

void main()
{
    bvec2 corner = bvec2(PIL_VERTEX_INDEX == 1 || PIL_VERTEX_INDEX == 2, PIL_VERTEX_INDEX >= 2);
    v_Color = a_Color;
    v_TexCoord = mix(a_TexCoords.xy, a_TexCoords.zw, corner);
    v_TexIndex = a_TexIndex;
    gl_Position = u_ViewProjection * vec4(a_Corner + float(corner.x) * a_Right + float(corner.y) * a_Up, 1.0);
}
)";

    constexpr const char* BatchQuadFragment = R"(#version 450 core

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
)";

    // ========================================================================
    // Fullscreen Quad Vertex Shader (post-processing and lighting composite)
    // ========================================================================

    constexpr const char* FullscreenVertex = R"(#version 450 core

layout(location = 0) in vec2 a_Position;
layout(location = 1) in vec2 a_TexCoord;

layout(location = 0) out vec2 v_TexCoord;

void main()
{
    v_TexCoord = a_TexCoord;
    gl_Position = vec4(a_Position, 0.0, 1.0);
}
)";

    // ========================================================================
    // Post-Processing: Grayscale Effect
    // ========================================================================

    constexpr const char* GrayscaleFragment = R"(#version 450 core

layout(location = 0) in vec2 v_TexCoord;

layout(location = 0) out vec4 o_Color;

PIL_TEXTURE(0, 0) sampler2D u_Texture;

PIL_PUSH_CONSTANTS GrayscaleParams
{
    float u_Intensity;
};

void main()
{
    vec4 color = texture(u_Texture, v_TexCoord);
    float gray = dot(color.rgb, vec3(0.299, 0.587, 0.114));
    vec3 grayscale = vec3(gray);
    o_Color = vec4(mix(color.rgb, grayscale, u_Intensity), color.a);
}
)";

    // The grain belongs to the paper: it depends on the place in the picture only, counted from the
    // bottom left on both backends.
    constexpr const char* GrainGradientFragment = R"(#version 450 core

layout(location = 0) in vec2 v_TexCoord;
layout(location = 0) out vec4 o_Color;
PIL_TEXTURE(0, 0) sampler2D u_Texture;
PIL_PUSH_CONSTANTS GrainGradientParams
{
    float u_Intensity;
    float u_Grain;
    float u_GrainSize;
    float u_Exposure;
    vec4 u_Stops[7];
};

float speckle(uvec2 cell)
{
    uint h = cell.x * 1597334677u + cell.y * 3812015801u;
    h = (h ^ (h >> 16u)) * 2246822519u;
    h = (h ^ (h >> 13u)) * 3266489917u;
    return float(h ^ (h >> 16u)) * (1.0 / 4294967296.0) - 0.5;
}

vec3 ink(float value)
{
    vec3 c = mix(u_Stops[0].rgb, u_Stops[1].rgb, smoothstep(0.02, 0.235, value));
    c = mix(c, u_Stops[2].rgb, smoothstep(0.21, 0.36, value));
    c = mix(c, u_Stops[3].rgb, smoothstep(0.36, 0.46, value));
    c = mix(c, u_Stops[4].rgb, smoothstep(0.45, 0.535, value));
    c = mix(c, u_Stops[5].rgb, smoothstep(0.515, 0.68, value));
    return mix(c, u_Stops[6].rgb, smoothstep(0.68, 0.96, value));
}

void main()
{
    vec4 source = texture(u_Texture, v_TexCoord);
    // The picture already holds what the screen shows, so this is brightness as people see it.
    float value = dot(source.rgb, vec3(0.2126, 0.7152, 0.0722)) * u_Exposure;
    vec2 p = v_TexCoord * vec2(textureSize(u_Texture, 0)) / u_GrainSize;
    float grain = speckle(uvec2(p)) + 0.45 * speckle(uvec2(p * 0.47));
    // Strongest in the middle tones, where the inks meet.
    float weight = 1.0 - smoothstep(0.18, 0.55, abs(value - 0.5));
    vec3 printColor = ink(value + grain * u_Grain * 0.29 * weight);
    o_Color = vec4(mix(source.rgb, printColor, u_Intensity), source.a);
}
)";

    // ========================================================================
    // Post-Processing: Stipples and ink lines
    // ========================================================================

    constexpr const char* StippleFragment = R"(#version 450 core

layout(location = 0) in vec2 v_TexCoord;
layout(location = 0) out vec4 o_Color;
PIL_TEXTURE(0, 0) sampler2D u_Texture;
PIL_TEXTURE(1, 0) sampler2D u_Dots; // Each value from 0 to 1 is equally common.
PIL_TEXTURE(1, 1) sampler2D u_Inks; // From dark to bright, in rows from cool to warm
PIL_PUSH_CONSTANTS StippleParams
{
    float u_Intensity;
    float u_Exposure;
    float u_Contrast;
    float u_Strength;
    float u_DotSize;
    float u_Cool; // Up to here a colour is cool, and from u_Warm on it is warm: red minus blue,
    float u_Warm; // compared to the strongest of its three parts.
};

void main()
{
    vec4 source = texture(u_Texture, v_TexCoord);
    // The picture already holds what the screen shows, so this is brightness as people see it.
    float value = min(dot(source.rgb, vec3(0.2126, 0.7152, 0.0722)) * u_Exposure, 1.0);
    // More contrast mostly makes dark parts darker. Bright ones have little room above them.
    value = value < 0.35 ? 0.35 * pow(value / 0.35, 1.0 + u_Contrast)
                         : 1.0 - 0.65 * pow((1.0 - value) / 0.65, 1.0 + 0.4 * u_Contrast);

    vec2 pixels = vec2(textureSize(u_Texture, 0));
    // Smaller than in the texture, they would only be noise.
    float dotSize = max(u_DotSize * pixels.y / 1080.0, 1.0);
    float dots = texture(u_Dots, v_TexCoord * pixels / (vec2(textureSize(u_Dots, 0)) * dotSize)).r;
    // In the middle tones, dots and gaps are about as large. In the lights and in the dark there are
    // only a few bright dots, which stand out more in the lights.
    float few = 1.3 + 1.9 * (smoothstep(0.45, 0.62, value) + 1.0 - smoothstep(0.04, 0.15, value));
    float strength = min(0.07 + 1.23 * value, 0.18) + 0.13 * smoothstep(0.45, 0.66, value);
    value += (pow(dots, few) - 1.0 / (few + 1.0)) * strength * u_Strength; // Leaves the average as it is

    float warmth = (source.r - source.b) / max(max(source.r, max(source.g, source.b)), 0.001);
    vec2 place = vec2(clamp(value, 0.0, 1.0), clamp((warmth - u_Cool) / (u_Warm - u_Cool), 0.0, 1.0));
    vec2 size = vec2(textureSize(u_Inks, 0));
    vec3 ink = texture(u_Inks, (place * (size - 1.0) + 0.5) / size).rgb;
    o_Color = vec4(mix(source.rgb, ink * source.a, u_Intensity), source.a);
}
)";

    constexpr const char* InkLinesFragment = R"(#version 450 core

layout(location = 0) in vec2 v_TexCoord;
layout(location = 0) out vec4 o_Color;
PIL_TEXTURE(0, 0) sampler2D u_Texture;
PIL_TEXTURE(0, 1) sampler2D u_Depth;
PIL_PUSH_CONSTANTS InkLinesParams
{
    mat4 u_ToWorld; // From the picture and its depth
    // Nearness is 1 / distance, or the depth itself without perspective. Either one changes evenly
    // across a flat surface in the picture, however steeply it is seen.
    vec4 u_Camera;  // Nearness = depth * x + y. A pixel is (nearness * z + w) / height wide in it.
    vec4 u_Lines;   // Thickness, 1 / distance at which it is half, folds, unevenness
    vec4 u_Ink;     // Its colour and strength
    vec4 u_World;   // x: how wide the picture is at a distance of 1, times height / width. y: 1 with perspective.
};

// Eight blocks of 2 by 2 pixels lie around this one like the sails of a pinwheel. These are the
// middles of four of them. The others are opposite.
const vec2 Blocks[4] = vec2[](vec2(1.5, 0.5), vec2(-0.5, 1.5), vec2(1.5, 2.5), vec2(-2.5, 1.5));

vec4 Nearness(vec2 place)
{
    return max(textureGather(u_Depth, place) * u_Camera.x + u_Camera.y, 1e-6);
}

float Highest(vec4 values)
{
    return max(max(values.x, values.y), max(values.z, values.w));
}

float Random(ivec3 cell)
{
    uint h = uint(cell.x) * 1597334677u ^ uint(cell.y) * 3812015801u ^ uint(cell.z) * 2798796415u;
    h = (h ^ (h >> 15u)) * 2246822519u;
    h = (h ^ (h >> 13u)) * 3266489917u;
    return float(h ^ (h >> 16u)) * (1.0 / 4294967296.0);
}

float Noise(vec3 place)
{
    ivec3 cell = ivec3(floor(place));
    vec3 f = fract(place);
    f = f * f * (3.0 - 2.0 * f);
    vec4 far = vec4(Random(cell), Random(cell + ivec3(1, 0, 0)), Random(cell + ivec3(0, 1, 0)), Random(cell + ivec3(1, 1, 0)));
    vec4 near = vec4(Random(cell + ivec3(0, 0, 1)), Random(cell + ivec3(1, 0, 1)), Random(cell + ivec3(0, 1, 1)), Random(cell + ivec3(1, 1, 1)));
    vec4 between = mix(far, near, f.z);
    return mix(mix(between.x, between.y, f.x), mix(between.z, between.w, f.x), f.y);
}

void main()
{
    vec4 source = texture(u_Texture, v_TexCoord);
    o_Color = source;
    vec2 size = vec2(textureSize(u_Depth, 0));
    float here = max(texture(u_Depth, v_TexCoord).r * u_Camera.x + u_Camera.y, 1e-6);
    float pixel = (here * u_Camera.z + u_Camera.w) / size.y;
    // Thick lines need to look farther. Whole pixels keep both sides equally far away.
    float thickness = u_Lines.x * size.y / 1080.0, reach = max(1.0, thickness / 1.9);

    // How deep this pixel lies behind the line from a neighbour to the opposite one, in pixels. That
    // is 0 on flat surfaces, large next to an edge, and small in a shallow fold.
    vec2 middles[4];
    vec4 depths[4], leans[4];
    vec2 border = size * (0.5 - abs(v_TexCoord - 0.5)); // How far away it is
    float deepest = 0.0, front = here;
    vec2 toFront = vec2(0.0);
    for (int i = 0; i < 4; ++i)
    {
        vec2 middle = reach > 1.0 ? floor(Blocks[i] * reach) + 0.5 : Blocks[i];
        vec4 a = Nearness(v_TexCoord + middle / size), b = Nearness(v_TexCoord - middle / size).zwxy;
        vec4 x = middle.x + vec4(-0.5, 0.5, 0.5, -0.5), y = middle.y + vec4(0.5, 0.5, -0.5, -0.5);
        vec4 square = x * x + y * y, behind = max(a + b - 2.0 * here, 0.0) * pixel * square;
        behind *= step(abs(x), vec4(border.x)) * step(abs(y), vec4(border.y)); // There is nothing outside the picture.
        // Measured at a right angle to the surface. Seen from the side, every bump would be deep.
        depths[i] = min(behind / max(pixel * pixel * square - (here - a) * (here - b), behind * 0.05 + 1e-20), 20.0);
        leans[i] = (a - b) / max(abs(a - b), a + b - 2.0 * here + 1e-9);
        middles[i] = middle;
        deepest = max(deepest, Highest(depths[i]));
        float nearest = Highest(max(a, b));
        if (nearest > front)
        {
            front = nearest;
            toFront = dot(a - b, vec4(1.0)) > 0.0 ? middle : -middle;
        }
    }
    float strength = smoothstep(mix(12.0, 0.6, u_Lines.z), mix(20.0, 3.0, u_Lines.z), deepest);
    if (strength <= 0.0)
        return;

    // The share of neighbours beyond the edge tells how far away it is, more precisely than whole pixels.
    float all = 0.0, beyond = 0.0;
    vec2 side = vec2(0.0);
    for (int i = 0; i < 4; ++i)
    {
        vec4 x = middles[i].x + vec4(-0.5, 0.5, 0.5, -0.5), y = middles[i].y + vec4(0.5, 0.5, -0.5, -0.5), square = x * x + y * y;
        vec4 weights = (1.0 - square / (17.6 * reach * reach)) * step(abs(x), vec4(border.x)) * step(abs(y), vec4(border.y));
        vec4 counts = smoothstep(0.25, 0.75, depths[i] / deepest) * weights;
        all += dot(weights, vec4(1.0));
        beyond += dot(counts, vec4(1.0));
        leans[i] *= counts * inversesqrt(square);
        side += vec2(dot(leans[i], x), dot(leans[i], y));
    }
    float share = beyond / all, open = 1.0 - share;
    float distance = reach * open * (2.2 + 0.6 * open * open * open * open) - 0.26;

    float width = thickness / (1.0 + u_Lines.y / front);
    if (u_Lines.w > 0.0)
    {
        // Thicker and thinner, as if drawn by hand. The pattern is fixed to the world, or it would
        // crawl along the lines when the camera moves. Far away it is larger, in steps that blend.
        vec4 world = u_ToWorld * vec4((v_TexCoord + toFront / size) * 2.0 - 1.0, (front - u_Camera.y) / u_Camera.x, 1.0);
        float scale = log2(u_World.x * 0.09 / (u_World.y > 0.0 ? front : 1.0)), step = floor(scale);
        vec3 place = world.xyz / world.w * exp2(-step);
        width *= 1.0 + 3.2 * u_Lines.w * (mix(Noise(place), Noise(place * 0.5 + 17.0), scale - step) - 0.5);
    }
    width *= 0.5 + 0.5 * strength;
    float line = clamp(width - distance + 0.5, 0.0, 1.0) * clamp(width, 0.0, 1.0) * smoothstep(0.0, 0.1, share) * strength;
    // Next to an edge, part of the pixel still shows what is in front. Folds have no such side.
    float oneSided = clamp(1.9 * length(side) / beyond - 0.2, 0.0, 1.0);
    line *= mix(1.0, clamp(distance + 0.5, 0.0, 1.0), oneSided) * u_Ink.a;
    o_Color = vec4(mix(source.rgb, u_Ink.rgb, line), mix(source.a, 1.0, line));
}
)";

    constexpr const char* ThresholdFragment = R"(#version 450 core

layout(location = 0) in vec2 v_TexCoord;
layout(location = 0) out vec4 o_Color;
PIL_TEXTURE(0, 0) sampler2D u_Texture;
PIL_PUSH_CONSTANTS ThresholdParams
{
    vec4 u_ShadowsLow;
    vec4 u_MidtonesHigh;
    vec4 u_HighlightsIntensity;
};

void main()
{
    vec4 source = texture(u_Texture, v_TexCoord);
    float value = dot(source.rgb, vec3(0.2126, 0.7152, 0.0722));
    vec3 band = value < u_ShadowsLow.w ? u_ShadowsLow.rgb :
                value < u_MidtonesHigh.w ? u_MidtonesHigh.rgb : u_HighlightsIntensity.rgb;
    o_Color = vec4(mix(source.rgb, band, u_HighlightsIntensity.w), source.a);
}
)";

    // ========================================================================
    // Post-Processing: Vignette Effect
    // ========================================================================

    constexpr const char* VignetteFragment = R"(#version 450 core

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
)";

    // ========================================================================
    // Post-Processing: Chromatic Aberration Effect
    // ========================================================================

    constexpr const char* ChromaticAberrationFragment = R"(#version 450 core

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
)";

    // ========================================================================
    // Lighting2D: light volumes, shadow stencil, and scene composite
    // ========================================================================

    constexpr const char* LightVertex = R"(#version 450 core

layout(location = 0) in vec2 a_Position;

PIL_UNIFORM_BUFFER(0, 0) Camera
{
    mat4 u_ViewProjection;
};

PIL_PUSH_CONSTANTS LightParams
{
    vec2 u_LightPos;
    vec2 u_Direction;
    vec3 u_Color;
    float u_Intensity;
    float u_Radius;
    float u_InnerCos;
    float u_OuterCos;
    int u_LightType;
};

layout(location = 0) out vec2 v_WorldPos;

void main()
{
    vec2 world = a_Position * (2.0 * u_Radius) + u_LightPos;
    v_WorldPos = world;
    gl_Position = u_ViewProjection * vec4(world, 0.0, 1.0);
}
)";

    constexpr const char* LightFragment = R"(#version 450 core

layout(location = 0) in vec2 v_WorldPos;

layout(location = 0) out vec4 o_Color;

PIL_PUSH_CONSTANTS LightParams
{
    vec2 u_LightPos;
    vec2 u_Direction;
    vec3 u_Color;
    float u_Intensity;
    float u_Radius;
    float u_InnerCos;
    float u_OuterCos;
    int u_LightType; // 0 = point, 1 = spot
};

void main()
{
    vec2 toFrag = v_WorldPos - u_LightPos;
    float d = length(toFrag);
    float t = clamp(1.0 - (d / u_Radius), 0.0, 1.0);
    // smoother falloff
    float a = t * t * (3.0 - 2.0 * t);

    float cone = 1.0;
    if (u_LightType == 1)
    {
        vec2 dir = normalize(u_Direction);
        vec2 toN = (d > 1e-6) ? (toFrag / d) : vec2(0.0);
        float cd = dot(dir, toN);
        // smoothstep(outer..inner) in cosine space
        cone = clamp((cd - u_OuterCos) / max(u_InnerCos - u_OuterCos, 1e-6), 0.0, 1.0);
        cone = cone * cone * (3.0 - 2.0 * cone);
    }

    vec3 rgb = u_Color * (u_Intensity * a);
    o_Color = vec4(rgb * cone, 1.0);
}
)";

    constexpr const char* ShadowVertex = R"(#version 450 core

layout(location = 0) in vec2 a_Position;

PIL_UNIFORM_BUFFER(0, 0) Camera
{
    mat4 u_ViewProjection;
};

void main()
{
    gl_Position = u_ViewProjection * vec4(a_Position.xy, 0.0, 1.0);
}
)";

    constexpr const char* ShadowFragment = R"(#version 450 core

layout(location = 0) out vec4 o_Color;

void main()
{
    o_Color = vec4(0.0, 0.0, 0.0, 1.0);
}
)";

    constexpr const char* LightCompositeFragment = R"(#version 450 core

layout(location = 0) in vec2 v_TexCoord;

layout(location = 0) out vec4 o_Color;

PIL_TEXTURE(0, 0) sampler2D u_SceneColor;
PIL_TEXTURE(0, 1) sampler2D u_LightAccum;

void main()
{
    vec4 scene = texture(u_SceneColor, v_TexCoord);
    vec3 light = texture(u_LightAccum, v_TexCoord).rgb;
    o_Color = vec4(scene.rgb * light, scene.a);
}
)";

    // ========================================================================
    // Mesh shaders - Used by Renderer3D
    // ========================================================================

    // What all of them know about the scene
#define PIL_SCENE_BLOCK R"(
PIL_UNIFORM_BUFFER(0, 0) Scene
{
    mat4 u_ViewProjection;
    vec4 u_Camera;       // Position and 1, or for a camera without perspective the way to it and 0.
    vec4 u_ToLight;
    vec4 u_LightColor;   // w: how much of all light the camera takes in (SceneView::Exposure).
    vec4 u_AmbientColor; // w: which light one sees (LightXray::Light), and 8 more if everything is white.
    vec4 u_Fog;          // The light it gives back, and how much of it there is per metre (0 without fog).
    vec4 u_FogShape;     // The height where it is that thick, how fast it gets thinner above that, where
                         // it starts, and the most it hides.
    vec4 u_FogGlow;      // What it gives back of the sun's light, and how close to the sun one has to look.
    vec4 u_Forward;      // Its dot product with (position, 1) is the distance along the view.
    vec4 u_LampGrid;     // Tiles per pixel, whether there are any lamps, and samples per pixel.
    vec4 u_LampDepth;    // Distance to slice: x * log2(distance) + y * distance + z
    vec4 u_Corners;      // How dark corners are (0 for not at all), and for how much of the light of lamps that counts, too. Then
                         // how much there is to see in mirrors (0 for nothing), and how rough a surface may be for that
    vec4 u_Wet;          // How wet everything is, which part of the ground is under water, and how large puddles are. Then
                         // whether there is any light in the air (LightBeams)
    vec4 u_Dusty;        // How strong that is, how much dust there is per metre, how much brighter it is towards a lamp, and how
                         // far to look. The first is 0 without.
    vec4 u_ShadowRows[3];   // This and the next three are SunShadows::Constants.
    vec4 u_ShadowPlaces[4];
    vec4 u_ShadowTiles[4];
    vec4 u_ShadowInfo;
};
)"

    // Shared by the vertex and fragment stages of every mesh pipeline.
#define PIL_MESH_BLOCKS PIL_SCENE_BLOCK R"(
PIL_PUSH_CONSTANTS Material
{
    vec4 u_BaseColor;
    vec4 u_Emissive;     // w: alpha below which cut-out pixels are missing.
    vec4 u_Surface;      // Metallic, roughness, strength of the normal map (0 without one),
                         // and 1 for unlit, 2 for two-sided or 3 for both.
    vec4 u_TexCoord;     // Scale, then offset.
    vec4 u_Through;      // Only SKIN reads this and what follows: what is left of white light on its
                         // way through the surface, and how long that way is.
    vec4 u_Skin;         // Strength of the occlusion, how glassy, how thin, and how much light gets
                         // into the surface.
    vec4 u_Detail;       // How often the detail map repeats, its strength (0 without one), and 1 if
                         // the blue of the metallic-roughness texture says how thin places are.
};
)"

    // Air that isn't clear. The mesh shaders and the sky use it.
#define PIL_FOG R"(
// How much of the light from there gets lost on its way. The air gets thinner with the height, and this
// adds up all of it along the way (Quilez, "Better Fog").
float FogShare(vec3 from, vec3 ray, float distance)
{
    float start = u_FogShape.z, thinner = u_FogShape.y * ray.y;
    float way = max(distance - start, 0.0), x = max(thinner * way, -60.0);
    float thickness = u_Fog.w * exp(min(-u_FogShape.y * (from.y + ray.y * start - u_FogShape.x), 60.0));
    float amount = abs(x) > 1e-3 ? (1.0 - exp(-x)) / thinner : way * (1.0 - 0.5 * x);
    return min(1.0 - exp(-thickness * amount), u_FogShape.w);
}

// What it gives back instead. Towards the sun that is more.
vec3 FogLight(vec3 ray)
{
    return u_Fog.rgb + u_FogGlow.rgb * pow(max(dot(ray, u_ToLight.xyz), 0.0), u_FogGlow.w);
}
)"

    // The light that dust and fog throw back on its way to the camera (see LightBeams). Needs PIL_SCENE_BLOCK.
#define PIL_AIR_LIGHT R"(
PIL_TEXTURE(0, 16) sampler2D u_AirLight;     // Half as large as the picture: that light, and how far away it comes from on average
PIL_TEXTURE(0, 17) sampler2D u_AirDistances; // The same size: how far away the first solid thing is

// All of it up to the first solid thing. That is so far away along the view.
vec4 ReadAirLight(float ahead)
{
    vec2 place = gl_FragCoord.xy * 0.5 - 0.5, corner = floor(place), part = place - corner;
    ivec2 last = textureSize(u_AirLight, 0) - 1;
    vec4 sum = vec4(0.0);
    float all = 0.0;
    for (int i = 0; i < 4; ++i)
    {
        ivec2 way = ivec2(i & 1, i >> 1), pixel = clamp(ivec2(corner) + way, ivec2(0), last);
        // At the edge of something, only those count that end at the same thing.
        float off = abs(texelFetch(u_AirDistances, pixel, 0).r - ahead) / (0.1 * abs(ahead) + 0.05);
        float counts = (way.x == 1 ? part.x : 1.0 - part.x) * (way.y == 1 ? part.y : 1.0 - part.y) * (max(1.0 - off, 0.0) + 1e-3);
        sum += texelFetch(u_AirLight, pixel, 0) * counts;
        all += counts;
    }
    return sum / max(all, 1e-6);
}
)"

    // The matrix that takes a vertex into the world, as three rows. Position * rows is where it ends up.
    // An object with bones has a matrix for each of them, already unpacking the mesh and leading into
    // the world. Its instance only says where in the list they start. BENDS is the first free location.
#define PIL_MESH_ROWS R"(
#ifdef BENDS
layout(location = BENDS) in uvec4 a_Bones;
layout(location = BENDS + 1) in vec4 a_Weights;

PIL_STORAGE_BUFFER(BONES_SET, 0) Bones { mat3x4 u_Bones[]; };

mat3x4 GetRows()
{
    uvec4 bones = uint(a_Row0.x) + a_Bones;
    return u_Bones[bones.x] * a_Weights.x + u_Bones[bones.y] * a_Weights.y +
           u_Bones[bones.z] * a_Weights.z + u_Bones[bones.w] * a_Weights.w;
}
#else
mat3x4 GetRows() { return mat3x4(a_Row0, a_Row1, a_Row2); }
#endif
)"

    // One entry of the per-instance buffer is one object: the top three rows of its matrix.
#define PIL_MESH_VERTEX PIL_MESH_BLOCKS R"(
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in vec4 a_Row0;
layout(location = 4) in vec4 a_Row1;
layout(location = 5) in vec4 a_Row2;
layout(location = 6) in int a_Object;
)" PIL_MESH_ROWS R"(
#if !defined(ONLY_DEPTH) || defined(CUTOUT)
layout(location = 0) out vec2 v_TexCoord;
#endif
#ifdef OBJECT_NUMBERS
layout(location = 1) flat out int v_Object;
#elif !defined(ONLY_DEPTH)
layout(location = 1) out vec3 v_Position;
layout(location = 2) out vec3 v_Normal;
#endif
// The depth can be drawn first by a smaller shader, and has to be the same to the last bit then.
invariant gl_Position;

void main()
{
    mat3x4 rows = GetRows();
    vec3 position = vec4(a_Position, 1.0) * rows;
#if !defined(ONLY_DEPTH) || defined(CUTOUT)
    v_TexCoord = a_TexCoord * u_TexCoord.xy + u_TexCoord.zw;
#endif
    gl_Position = u_ViewProjection * vec4(position, 1.0);

#ifdef OBJECT_NUMBERS
    v_Object = a_Object;
#elif !defined(ONLY_DEPTH)
    v_Position = position;
    // Stretching an object must tilt its normals the other way, or they stop pointing away from
    // the surface. These cross products do that. Mirroring flips them, so flip them back.
    vec3 x = cross(rows[1].xyz, rows[2].xyz);
    vec3 y = cross(rows[2].xyz, rows[0].xyz);
    vec3 z = cross(rows[0].xyz, rows[1].xyz);
    v_Normal = vec3(dot(x, a_Normal), dot(y, a_Normal), dot(z, a_Normal)) * (dot(rows[0].xyz, x) < 0.0 ? -1.0 : 1.0);
#endif
}
)"

    constexpr const char* MeshVertex = "#version 450 core\n" PIL_MESH_VERTEX;
    constexpr const char* MeshNumberVertex = "#version 450 core\n#define OBJECT_NUMBERS\n" PIL_MESH_VERTEX;
    constexpr const char* BentMeshVertex = "#version 450 core\n#define BENDS 7\n#define BONES_SET 2\n" PIL_MESH_VERTEX;
    constexpr const char* BentMeshNumberVertex = "#version 450 core\n#define OBJECT_NUMBERS\n#define BENDS 7\n#define BONES_SET 2\n" PIL_MESH_VERTEX;
    constexpr const char* MeshDepthVertex = "#version 450 core\n#define ONLY_DEPTH\n" PIL_MESH_VERTEX;
    constexpr const char* MeshDepthCutoutVertex = "#version 450 core\n#define ONLY_DEPTH\n#define CUTOUT\n" PIL_MESH_VERTEX;
    constexpr const char* BentMeshDepthVertex = "#version 450 core\n#define ONLY_DEPTH\n#define BENDS 7\n#define BONES_SET 2\n" PIL_MESH_VERTEX;
    constexpr const char* BentMeshDepthCutoutVertex = "#version 450 core\n#define ONLY_DEPTH\n#define CUTOUT\n#define BENDS 7\n#define BONES_SET 2\n" PIL_MESH_VERTEX;

    // Leaves out what a cut-out texture says isn't there.
#define PIL_CUT_OUT R"(
void CutOut(float alpha)
{
    gl_SampleMask[0] = ~0;
    if (u_LampGrid.w > 1.0 && u_Emissive.w > 0.0)
    {
        // Covers as many of the pixel's samples as the shape covers of the pixel.
        float covered = (alpha - u_Emissive.w) / max(fwidth(alpha), 1e-4) + 0.5;
        int samples = int(clamp(covered, 0.0, 1.0) * 4.0 + 0.5);
        if (samples == 0)
            discard;
        gl_SampleMask[0] = samples == 1 ? 1 : samples == 2 ? 9 : samples == 3 ? 13 : 15;
    }
    else if (alpha < u_Emissive.w)
        discard;
}
)"

    constexpr const char* MeshDepthCutoutFragment = "#version 450 core\n" PIL_MESH_BLOCKS R"(
layout(location = 0) in vec2 v_TexCoord;

PIL_TEXTURE(1, 0) sampler2D u_BaseColorTexture;
)" PIL_CUT_OUT R"(
void main() { CutOut(texture(u_BaseColorTexture, v_TexCoord).a * u_BaseColor.a); }
)";

    // What a ray can find out about what it hits: Part in VulkanRays.h. One for each part of an object
#define PIL_PARTS R"(
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Words { uint Data[]; };
struct Part
{
    Words Indices, Corners, Positions;
    // Flags: 1: the corners are three plain numbers each. 2: the back looks like the front. 4: normals are three bytes each.
    // 8: a lamp stands for its glow.
    uint FirstIndex, IndexSize, Texture, Flags;
    float Alpha, Cutoff;
    vec4 TexCoord;
    vec4 Color, Glow; // Of light. w: which of the average colours of textures belongs to it
    uint ColorTexture, GlowTexture; // For mirrors: which of the textures. 128 if it isn't there
    float GetsWet, Unused;
};
layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Parts { Part Data[]; };
)"

    // Needs u_Parts, u_Things and u_RayTextures.
#define PIL_FIND_THING R"(
uint GetIndex(Part part, int triangle, int corner)
{
    uint i = part.FirstIndex + 3 * triangle + corner;
    return part.IndexSize == 2 ? part.Indices.Data[i / 2] >> (16 * (i & 1u)) & 0xffffu : part.Indices.Data[i];
}
vec2 GetCorner(Part part, int triangle, int corner)
{
    return unpackUnorm2x16(part.Corners.Data[GetIndex(part, triangle, corner) * 2 + 1]);
}

// Whether something is where a ray goes through a triangle of a material that may have a hole there
bool IsSolid(int number, int triangle, vec2 place)
{
    Part part = u_Parts.Data[number];
    vec2 spot = GetCorner(part, triangle, 0) * (1.0 - place.x - place.y) + GetCorner(part, triangle, 1) * place.x + GetCorner(part, triangle, 2) * place.y;
    return textureLod(u_RayTextures[PIL_NONUNIFORM(part.Texture)], spot * part.TexCoord.xy + part.TexCoord.zw, 0.0).a * part.Alpha >= part.Cutoff;
}

// Goes on until the ray has hit the first thing, or any if its flags say so.
#define PIL_FOLLOW(ray) while (rayQueryProceedEXT(ray)) \
        if (IsSolid(rayQueryGetIntersectionInstanceCustomIndexEXT(ray, false) + rayQueryGetIntersectionGeometryIndexEXT(ray, false), \
                    rayQueryGetIntersectionPrimitiveIndexEXT(ray, false), rayQueryGetIntersectionBarycentricsEXT(ray, false))) \
            rayQueryConfirmIntersectionEXT(ray)

// Things have marks: 1 is for those that are in the way of light, 2 for all solid ones that a mirror shows, and 4 for glass.
// How far along this way the first thing is, or far if there is none. The direction has the length 1. With isAny, it may
// be some other thing than the first.
float FindThing(vec3 from, float near, vec3 direction, float far, bool isAny)
{
    rayQueryEXT ray;
    rayQueryInitializeEXT(ray, u_Things, isAny ? gl_RayFlagsTerminateOnFirstHitEXT : gl_RayFlagsNoneEXT, 1, from, near, direction, max(far, near));
    PIL_FOLLOW(ray);
    return rayQueryGetIntersectionTypeEXT(ray, true) == gl_RayQueryCommittedIntersectionNoneEXT ? far : rayQueryGetIntersectionTEXT(ray, true);
}
)"

    // From a direction to a place in a square from -1 to 1, and back
#define PIL_FOLD R"(
vec2 Unfold(vec3 way)
{
    way /= abs(way.x) + abs(way.y) + abs(way.z);
    return way.y >= 0.0 ? way.xz : (1.0 - abs(way.zx)) * vec2(way.x >= 0.0 ? 1.0 : -1.0, way.z >= 0.0 ? 1.0 : -1.0);
}
vec3 Fold(vec2 place)
{
    vec3 way = vec3(place.x, 1.0 - abs(place.x) - abs(place.y), place.y);
    if (way.y < 0.0)
        way.xz = (1.0 - abs(way.zx)) * vec2(way.x >= 0.0 ? 1.0 : -1.0, way.z >= 0.0 ? 1.0 : -1.0);
    return normalize(way);
}
)"

    // Light that bounces off walls (see BounceLight): boxes of measuring points around the camera, fine ones close to it and
    // coarse ones farther away. Each point knows how much light comes from all around, and how far it can see. Both are kept as
    // small square pictures: all directions, unfolded like the sides of a crystal with eight faces.
#define PIL_BOUNCE_BOXES R"(
PIL_UNIFORM_BUFFER(0, 9) Bounce
{
    vec4 u_BounceInfo;     // How many boxes there are (0 for none), how strong the light is, how much of the flat light
                           // comes on top, and how many rays each point has sent.
    vec4 u_BounceBoxes[4]; // The corner with the lowest numbers, counted in points, and how far they are apart
};
const ivec3 Points = ivec3(16, 8, 16);
const int LightSize = 8, DistanceSize = 16; // Of the small pictures, in pixels, with a border of one

// The box moves with the camera, but each point stays where it is in these pictures. One that is left behind makes room for
// one ahead: the place of a point only depends on the last bits of its numbers.
ivec2 GetTile(int box, ivec3 slot) { return ivec2(slot.x + Points.x * slot.y, slot.z + Points.z * box); }
ivec3 GetSlot(ivec2 tile, out int box)
{
    box = tile.y / Points.z;
    return ivec3(tile.x % Points.x, tile.x / Points.x, tile.y % Points.z);
}
int GetRow(ivec3 slot) { return slot.x + Points.x * (slot.y + Points.y * slot.z); }
ivec3 GetPoint(int box, ivec3 slot)
{
    ivec3 low = ivec3(u_BounceBoxes[box].xyz);
    return low + ((slot - low) & (Points - 1));
}

)" PIL_FOLD R"(
vec2 GetTexel(ivec2 tile, vec3 way, int size)
{
    return (vec2(tile * size) + 0.5 * float(size) + Unfold(way) * (0.5 * float(size) - 1.0)) / vec2(Points.x * Points.y * size, Points.z * 4 * size);
}

)"

    // How to ask them
#define PIL_BOUNCE_READ PIL_BOUNCE_BOXES R"(
PIL_TEXTURE(0, 10) sampler2D u_BounceLight;
PIL_TEXTURE(0, 11) sampler2D u_BounceDistances; // On average, and squared on average
PIL_TEXTURE(0, 12) sampler2D u_BouncePlaces;    // How far beside its place in the box a point is, counted in points, and 0 if it sleeps
#ifdef BOUNCE_WORK
bool IsNew(int box, ivec3 slot);
#endif

// A little above a surface, or it would be in its own way.
vec3 GetAbove(int box, vec3 place, vec3 normal, vec3 toCamera)
{
    return place + (normal * 0.2 + toCamera * 0.8) * (0.25 * min(u_BounceBoxes[box].w, 2.0));
}

// Eight points stand around a place. How much one of them counts there, and where it is
float GetWeight(int box, int number, vec3 place, vec3 normal, vec3 above, out ivec2 tile, out vec3 point)
{
    float apart = u_BounceBoxes[box].w;
    vec3 spot = above / apart, first = floor(spot), between = spot - first;
    ivec3 side = ivec3(number & 1, number >> 1 & 1, number >> 2);
    tile = GetTile(box, (ivec3(first) + side) & (Points - 1));
    vec3 near = mix(1.0 - between, between, vec3(side));
    float close = near.x * near.y * near.z;
    point = vec3(0.0);
    if (close < 0.01)
        return 0.0;
    vec4 info = texelFetch(u_BouncePlaces, tile, 0);
    point = (first + vec3(side) + info.xyz) * apart;
    if (info.w == 0.0)
        return 0.0;

    // Points in front of the surface count more than those behind it.
    float facing = dot(normalize(point - place), normal) * 0.5 + 0.5;
    float weight = facing * facing + 0.05;
    // Does the point see this place? It only knows roughly how far it can see in each direction. So this asks how likely it is,
    // from how much the distances there differ (Chebyshev, as in "Variance Shadow Maps").
    vec3 way = above - point;
    float distance = max(length(way), 1e-4);
    vec2 seen = textureLod(u_BounceDistances, GetTexel(tile, way / distance, DistanceSize), 0.0).rg;
    float beyond = distance - seen.x;
    if (beyond > 0.0)
    {
        float spread = abs(seen.y - seen.x * seen.x), chance = spread / (spread + beyond * beyond);
        weight *= max(chance * chance * chance, 0.0);
    }
    // Very little is most likely nothing.
    if (weight < 0.2)
        weight *= weight * weight * 25.0;
    return weight * close;
}

// How much light walls send to this place, for a surface that faces this way. Leans is the way that it leans with all its bumps,
// Mirrors is where it mirrors, and mirrored what comes from there. Certain says how well the points know, from 0 to 1.
vec3 GetBounced(int box, vec3 place, vec3 normal, vec3 toCamera, vec3 leans, vec3 mirrors, out vec3 mirrored, out float certain)
{
    vec3 above = GetAbove(box, place, normal, toCamera), sum = vec3(0.0), point;
    mirrored = vec3(0.0);
    float total = 0.0;
    for (int i = 0; i < 8; ++i)
    {
        ivec2 tile;
        float weight = GetWeight(box, i, place, normal, above, tile, point);
        if (weight <= 0.0)
            continue;
#ifdef BOUNCE_WORK
        int same;
        if (IsNew(box, GetSlot(tile, same))) // It doesn't know anything yet.
            continue;
#endif
        // Mixing square roots looks more even, because eyes see the dark ones better.
        sum += sqrt(textureLod(u_BounceLight, GetTexel(tile, leans, LightSize), 0.0).rgb) * weight;
#if !defined(BOUNCE_WORK) && !defined(MIRROR_WORK)
        mirrored += sqrt(textureLod(u_BounceLight, GetTexel(tile, mirrors, LightSize), 0.0).rgb) * weight;
#endif
        total += weight;
    }
    certain = clamp(total * 12.0, 0.0, 1.0);
    sum /= max(total, 1e-5);
    mirrored /= max(total, 1e-5);
    mirrored *= mirrored;
    return sum * sum;
}

// The same from all boxes together. Where a box ends, the next one takes over. What is left is how much none of them knows.
vec3 GetBounced(vec3 place, vec3 normal, vec3 toCamera, vec3 leans, vec3 mirrors, out vec3 mirrored, out float left)
{
    vec3 sum = vec3(0.0), one;
    mirrored = vec3(0.0);
    left = 1.0;
    for (int box = 0; box < int(u_BounceInfo.x) && left > 0.004; ++box)
    {
        vec3 inside = place / u_BounceBoxes[box].w - u_BounceBoxes[box].xyz - 0.5, end = vec3(Points) - 2.0 - inside;
        float edge = min(min(min(inside.x, end.x), min(inside.y, end.y)), min(inside.z, end.z));
        if (edge <= 0.0)
            continue;
        float certain;
        vec3 light = GetBounced(box, place, normal, toCamera, leans, mirrors, one, certain);
        // There is nobody else to ask after the last box, so its points only have to know a little. What lies behind it gets the
        // flat light, so it ends slowly.
        bool isLast = box + 1 == int(u_BounceInfo.x);
        float part = left * min(edge * (isLast ? 0.33 : 2.0), 1.0) * (isLast ? min(certain * 100.0, 1.0) : certain);
        sum += light * part;
        mirrored += one * part;
        left -= part;
    }
    return sum;
}
)"

    // Bumps of a surface. Needs what the vertex shader gives, and the textures of the material.
#define PIL_BUMPS R"(
// Finds which way the texture runs across the surface from how both change between neighbouring
// pixels, so meshes don't have to store it. Detail is the slope of the smaller bumps on top.
vec3 ApplyNormalMap(vec3 normal, vec2 detail)
{
    vec3 dx = dFdx(v_Position), dy = dFdy(v_Position);
    vec2 uvX = dFdx(v_TexCoord), uvY = dFdy(v_TexCoord);
    vec3 alongX = cross(dy, normal), alongY = cross(normal, dx);
    vec3 right = alongX * uvX.x + alongY * uvY.x;
    vec3 up = alongX * uvX.y + alongY * uvY.y;
    float size = max(dot(right, right), dot(up, up));
    if (size == 0.0)
        return normal; // The texture is not laid out here.
    // Vulkan counts rows downwards and OpenGL upwards, which would turn the bumps inside out.
    float side = dot(dx, alongX) < 0.0 ? -1.0 : 1.0;

    vec2 slope = (texture(u_NormalTexture, v_TexCoord).rg * 2.0 - 1.0) * u_Surface.z;
    float height = sqrt(max(1.0 - dot(slope, slope), 0.0));
#ifdef SKIN
    // Small bumps stand on the slopes of the large ones (Barre-Brisebois and Hill, "Blending in Detail").
    vec3 large = vec3(slope, height + 1.0), small = vec3(-detail, sqrt(max(1.0 - dot(detail, detail), 0.0)));
    vec3 both = large * (dot(large, small) / large.z) - small;
    slope = both.xy;
    height = both.z;
#endif
    return normalize((right * slope.x + up * slope.y) * side * inversesqrt(size) + normal * height);
}

// Where a surface bends within a pixel, or is full of bumps, it mirrors many ways at once. So it counts as rougher there, and doesn't
// sparkle (Tokuyoshi and Kaplanyan, "Improved Geometric Specular Antialiasing").
float CalmDown(float roughness, vec3 normal)
{
    vec3 dx = dFdx(normal), dy = dFdy(normal);
    float bends = min(0.5 * (dot(dx, dx) + dot(dy, dy)), 0.18), a = roughness * roughness;
    return sqrt(sqrt(clamp(a * a + bends, 0.0, 1.0)));
}
)"

    // Rain. Water makes porous things darker, fills their bumps, and stands where the ground is lowest. Needs PIL_BUMPS
#define PIL_WET R"(
float WetHash(vec2 p)
{
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float WetNoise(vec2 p)
{
    vec2 cell = floor(p), part = p - cell;
    part = part * part * part * (part * (part * 6.0 - 15.0) + 10.0);
    return mix(mix(WetHash(cell), WetHash(cell + vec2(1, 0)), part.x), mix(WetHash(cell + vec2(0, 1)), WetHash(cell + vec2(1, 1)), part.x), part.y);
}

void MakeWet(vec3 flatNormal, float metallic, inout vec3 color, inout float roughness, inout vec3 normal)
{
    float wet = u_Wet.x * u_Detail.w;
    if (wet <= 0.0)
        return;
    float up = smoothstep(0.2, 0.9, flatNormal.y), film = wet * mix(0.4, 1.0, up), near = 0.0, water = 0.0;
    if (u_Wet.y > 0.0 && up > 0.0)
    {
        // How high the ground is here, from about 0 to 1. A texture with smooth places had puddles there already.
        vec2 at = v_Position.xz / max(u_Wet.z, 0.01);
        float ground = 0.5 + 1.1 * (WetNoise(at) * 0.6 + WetNoise(at * 2.3 + 17.0) * 0.27 + WetNoise(at * 6.1 + 5.0) * 0.13 - 0.5) + 0.35 * min(roughness - 0.75, 0.0);
        float edge = max(fwidth(ground), 0.012);
        near = (1.0 - smoothstep(u_Wet.y, u_Wet.y + 0.22, ground)) * up;
        water = (1.0 - smoothstep(u_Wet.y - edge, u_Wet.y + edge, ground)) * smoothstep(0.96, 0.99, flatNormal.y) * min(wet * 1.5, 1.0);
    }
    float soaks = clamp((roughness - 0.35) / 0.4, 0.0, 1.0) * (1.0 - metallic);
    color *= mix(1.0, 0.5, soaks * film * (0.75 + 0.25 * near));
    roughness = mix(roughness, min(roughness, mix(0.32, 0.16, near)), film * up); // Water runs down walls. They get darker, but don't shine.
    normal = normalize(mix(normal, flatNormal, film * (0.35 + 0.35 * near)));
    color *= mix(1.0, 0.65, water);
    roughness = mix(roughness, 0.04, water);
    normal = normalize(mix(normal, flatNormal, water));
}
)"

    // How to read the shadow maps of lamps. Needs u_LampShadows and what belongs to it.
#define PIL_LAMP_MAPS R"(
// Where one of the maps of a lamp shows a place
struct Spot
{
    vec2 Tile;   // The middle of that map in the image
    vec2 Inside; // The place in it, from -1 to 1
    float Far;   // How far away from the lamp the map says that it is
    float Along; // How many times larger a pixel is there than at a distance of 1
    vec3 Axis;   // The way in which that distance is measured
};

// The map of a beam or of a box that shows this way from the lamp. Any way close to it times the three axes is where the
// map shows it times how far away it is, and how far that is.
mat3 FindMap(int lamp, vec3 way, out vec2 tile)
{
    int first = lamp * 6;
    vec3 right = u_LampShadows[first].xyz;
    if (u_LampShadows[first + 5].x == 0.0)
    {
        vec3 up = u_LampShadows[first + 1].xyz;
        tile = u_LampShadows[first + 2].xy;
        return mat3(right, up, normalize(cross(up, right)));
    }
    // Six maps, like the inside of a box. The longest side says which one it is.
    vec3 size = abs(way);
    int axis = size.x >= max(size.y, size.z) ? 0 : size.y >= size.z ? 1 : 2;
    bool isBack = (axis == 0 ? way.x : axis == 1 ? way.y : way.z) < 0.0;
    vec4 pair = u_LampShadows[first + 2 + axis];
    tile = isBack ? pair.zw : pair.xy;
    float scale = right.x, side = isBack ? -1.0 : 1.0;
    return axis == 0 ? mat3(0.0, 0.0, scale, 0.0, scale, 0.0, side, 0.0, 0.0) :
           axis == 1 ? mat3(scale, 0.0, 0.0, 0.0, 0.0, scale, 0.0, side, 0.0) :
                       mat3(scale, 0.0, 0.0, 0.0, scale, 0.0, 0.0, 0.0, side);
}

// From is the way from the lamp to the place. Another way close to it says which map it is, because next to the edge
// of a map both have to use the same one.
Spot FindSpot(int lamp, vec3 from, vec3 near)
{
    int first = lamp * 6;
    Spot spot;
    if (u_LampShadows[first + 5].x < 2.0)
    {
        mat3 map = FindMap(lamp, near, spot.Tile);
        vec3 place = from * map;
        spot.Far = spot.Along = max(place.z, 1e-4);
        spot.Inside = place.xy / spot.Far;
        spot.Axis = map[2];
        return spot;
    }
    // Two maps, each bent like what one sees in a mirror ball
    vec3 right = u_LampShadows[first].xyz, up = u_LampShadows[first + 1].xyz, forward = normalize(cross(up, right));
    float along = dot(from, forward);
    bool isBack = dot(near, forward) < 0.0;
    vec4 pair = u_LampShadows[first + 2];
    spot.Tile = isBack ? pair.zw : pair.xy;
    spot.Far = max(length(from), 1e-4);
    spot.Along = spot.Far + (isBack ? -along : along);
    spot.Axis = from / spot.Far;
    spot.Inside = vec2(dot(from, right), dot(from, up)) / spot.Along;
    return spot;
}

// HalfSize is that of a map in the image, and margin how many pixels at its edge must not be read.
vec2 GetPlace(vec2 tile, vec2 inside, float halfSize, float margin)
{
    float edge = 1.0 - margin * u_LampShadowInfo.y / halfSize;
    return tile + clamp(inside, -edge, edge) * halfSize;
}

// How much of the light of a lamp arrives, from a single look at its map. From is the way from the lamp to the surface.
float QuickShadow(int lamp, vec3 from, vec3 normal)
{
    vec4 info = u_LampShadows[lamp * 6 + 5];
    Spot spot = FindSpot(lamp, from + normal * (2.0 * u_LampShadows[lamp * 6 + 1].w * length(from)), from);
    vec2 place = GetPlace(spot.Tile, spot.Inside, info.y, 3.0);
    return mix(1.0, textureLod(u_LampShadowMap, vec3(place, u_LampShadows[lamp * 6].w / spot.Far), 0.0), info.z);
}
)"

    // Needs the constants of the sky.
#define PIL_SKY_LIGHT R"(
float Hash(vec2 p)
{
    vec3 q = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float Noise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hash(i), Hash(i + vec2(1, 0)), f.x), mix(Hash(i + vec2(0, 1)), Hash(i + vec2(1, 1)), f.x), f.y);
}

// Noise over noise, each layer turned a little so that no grid shows
float Layers(vec2 p, int count)
{
    float sum = 0.0, weight = 0.5, all = 0.0;
    for (int i = 0; i < count; ++i)
    {
        sum += weight * Noise(p);
        all += weight;
        weight *= 0.54;
        p = mat2(1.62, 1.18, -1.18, 1.62) * p + 7.3;
    }
    return sum / all;
}

// The light that comes from there. Without its sun, for what a mirror shows of the sky: there, it is a highlight.
vec3 GetSkyLight(vec3 ray, bool hasSun)
{
    float up = max(ray.y, 0.0), towards = dot(ray, u_ToLight.xyz);
    vec3 color = mix(u_Zenith.rgb, u_Horizon.rgb, exp(-4.5 * up));

    // The air scatters most of the sun's light straight on, so it shines around the sun.
    float close = max(towards, 0.0), glow = 0.12 * pow(close, 6.0) + 0.30 * pow(close, 40.0) + 0.9 * pow(close, 400.0);
    color += u_LightColor.rgb * u_Horizon.w * glow;
    vec3 sun = hasSun ? u_LightColor.rgb * u_Up.w * smoothstep(u_Zenith.w - 2e-5, u_Zenith.w + 2e-5, towards) : vec3(0.0);

    if (u_Ground.w > 0.0 && ray.y > 0.0)
    {
        // A ceiling of clouds. Towards the horizon they get flatter and closer together.
        vec2 p = ray.xz / (up + 0.12) * 1.3 + vec2(0.012, 0.007) * u_Right.w;
        float bend = Layers(p * 0.5 + 3.1, 2), heap = Layers(p + 1.3 * bend, 6);
        float edge = 1.0 - u_Ground.w;
        float cloud = smoothstep(edge - 0.02, edge + 0.22, heap * 1.25 - 0.12) * smoothstep(0.0, 0.10, up);
        // The side that the light falls on is where the next bit of cloud is thinner.
        vec2 aside = normalize(u_ToLight.xz + 1e-4) * 0.16;
        float lit = clamp(0.5 + 2.6 * (heap - Layers(p + aside + 1.3 * bend, 4)), 0.0, 1.0);
        vec3 shade = mix(u_Zenith.rgb, u_Horizon.rgb, 0.6) * (0.85 - 0.45 * cloud);
        vec3 light = u_LightColor.rgb * (0.30 + 0.35 * lit + u_Horizon.w * 1.4 * glow * (1.0 - 0.7 * cloud));
        color = mix(color, shade + light, cloud);
        sun *= pow(1.0 - cloud, 6.0);
    }
    color += sun;
    color = mix(color, u_Ground.rgb, smoothstep(0.0, 0.06, -ray.y));

    if (u_Fog.w > 0.0)
        color = mix(color, FogLight(ray), FogShare(u_Camera.w > 0.0 ? u_Camera.xyz : vec3(0.0, u_FogShape.x, 0.0), ray, 1e6));
    return color;
}
)"

    // SKIN is for materials with creases, pores, light that shines through them, or glassy edges.
    // LAMP_SHADOWS is for scenes with lamps that cast shadows. Both make shaders of their own, so that
    // all others don't pay for them.
#define PIL_MESH_FRAGMENT PIL_MESH_BLOCKS PIL_FOG PIL_BOUNCE_READ PIL_AIR_LIGHT R"(
#ifdef SEE_THROUGH
PIL_TEXTURE(0, 15) sampler2D u_Reflected; // What the first glass at each pixel mirrors, and how far away that glass is (see Reflections)
#else
PIL_TEXTURE(0, 13) sampler2D u_CornerShade; // How much light from all around gets to each pixel, and how far away that is (see CornerShade)
PIL_TEXTURE(0, 14) sampler2D u_Reflected;   // What each pixel mirrors, and how far away that is (see Reflections)
#endif
layout(location = 0) in vec2 v_TexCoord;
layout(location = 1) in vec3 v_Position;
layout(location = 2) in vec3 v_Normal;

PIL_TEXTURE(1, 0) sampler2D u_BaseColorTexture;
PIL_TEXTURE(1, 1) sampler2D u_MetallicRoughnessTexture;
PIL_TEXTURE(1, 2) sampler2D u_NormalTexture;
PIL_TEXTURE(1, 3) sampler2D u_EmissiveTexture;
#ifdef SKIN
PIL_TEXTURE(1, 4) sampler2D u_DetailTexture;
#endif

// The picture is divided into 32 x 18 tiles, and the distance into 64 slices. Each has one bit per
// lamp that reaches it. Only lamps with both bits can light a pixel.
PIL_UNIFORM_BUFFER(0, 1) Lamps
{
    // Each lamp: position and 1 / range^2, or below 0 for a sun and then the way to it;
    // colour and offset of the beam; the way the beam goes times its scale, and size^2.
    vec4 u_Lamps[3 * 128];
    uvec4 u_LampTiles[32 * 18];
    uvec4 u_LampSlices[64];
};

PIL_TEXTURE(0, 2) sampler2DShadow u_ShadowMap;
#ifdef SKIN
PIL_TEXTURE(0, 3) sampler2D u_ShadowDepths; // The same picture, for measuring instead of comparing
#endif
#ifdef LAMP_SHADOWS
PIL_TEXTURE(0, 4) sampler2DShadow u_LampShadowMap;
PIL_TEXTURE(0, 5) sampler2D u_LampShadowDepths;

#ifdef RAYS
)" PIL_PARTS R"(
#endif

// This is LampShadows::Constants. The first lamps of the list have shadows.
PIL_UNIFORM_BUFFER(0, 6) LampShadows
{
#ifdef RAYS
    Parts u_Parts;
    uvec2 u_Nothing;
#else
    uvec4 u_Nothing;
#endif
    vec4 u_LampShadowInfo; // How many lamps those are, the size of a pixel, as a part of the image, and 1 for soft edges.
                           // With RAYS, the last one is how many rays each lamp gets.
    vec4 u_LampShadows[6 * 128];
};
#ifdef RAYS
PIL_RAY_SCENE(0, 7) u_Things;
PIL_TEXTURE(0, 8) sampler2D u_RayTextures[128];
#endif
#endif

layout(location = 0) out vec4 o_Color;

vec3 ToLinear(vec3 color)
{
    return mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)), greaterThan(color, vec3(0.04045)));
}

// How much of the 5 x 5 pixels around a place in a shadow map leaves it in the light. The middle
// counts most. Each read already blends 4 pixels, so 9 reads do (Castano, "Shadow Mapping Summary").
// Size is that of a pixel, as a part of the map.
float ReadShadowMap(sampler2DShadow map, float size, vec2 place, float depth)
{
    vec2 pixel = place / size + 0.5;
    vec2 corner = floor(pixel);
    vec2 f = pixel - corner;
    corner = (corner - 0.5) * size;
    vec3 weightX = vec3(4.0 - 3.0 * f.x, 7.0, 1.0 + 3.0 * f.x), weightY = vec3(4.0 - 3.0 * f.y, 7.0, 1.0 + 3.0 * f.y);
    vec3 x = vec3((3.0 - 2.0 * f.x) / weightX.x - 2.0, (3.0 + f.x) / 7.0, f.x / weightX.z + 2.0) * size;
    vec3 y = vec3((3.0 - 2.0 * f.y) / weightY.x - 2.0, (3.0 + f.y) / 7.0, f.y / weightY.z + 2.0) * size;
    float sum = 0.0;
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
            sum += weightX[column] * weightY[row] * textureLod(map, vec3(corner + vec2(x[column], y[row]), depth), 0.0);
    return sum / 144.0;
}

// 1 in the sun and 0 in the shadow. Lift is how far above the surface to look, in metres.
float SunShadow(vec3 normal, float lift)
{
    float distance = dot(u_Forward, vec4(v_Position, 1.0));
    float fade = clamp((u_ShadowInfo.y - distance) * 10.0 / u_ShadowInfo.y, 0.0, 1.0);
    if (fade == 0.0)
        return 1.0;

    mat3 toSun = mat3(u_ShadowRows[0].xyz, u_ShadowRows[1].xyz, u_ShadowRows[2].xyz);
    vec3 turned = v_Position * toSun;
    // A pixel of the map covers a small square of the surface but knows only one depth. Starting a
    // little above the surface keeps it from shading itself, more so where light hits it flatly. Where
    // it comes straight down, one depth is right for the whole square, but numbers are never exact.
    vec3 above = normal * toSun;
    above *= max(sqrt(clamp(1.0 - above.z * above.z, 0.0, 1.0)), 0.05);

    float light = 0.0, rest = 1.0;
    for (int i = 0; i < int(u_ShadowInfo.x); ++i)
    {
        vec4 area = u_ShadowPlaces[i], tile = u_ShadowTiles[i];
        float pixel = u_ShadowInfo.z / tile.z; // As a part of the area's radius
        vec3 place = turned + above * (2.0 * pixel / area.w + lift);
        vec2 inside = (place.xy - area.xy) * area.w;
        float edge = 1.0 - 3.0 * pixel - max(abs(inside.x), abs(inside.y));
        if (edge <= 0.0 || place.z < area.z)
            continue;
        // Close to the edge, blend with the next, coarser one, so there is no visible line.
        float part = rest * min(edge * 10.0, 1.0);
        light += part * ReadShadowMap(u_ShadowMap, u_ShadowInfo.z, tile.xy + inside * tile.z, (place.z - area.z) * tile.w);
        rest -= part;
        if (rest <= 0.0)
            break;
    }
    return mix(1.0, light + rest, fade);
}

#ifdef LAMP_SHADOWS
// Four neighbours share what they find. Each looks at the points of a spiral of its own, a quarter further round and a bit
// farther out than that of the one before. Together that is one even pattern, which is much smoother than four that know
// nothing of each other. The next four turn it another way (Jimenez, "Next Generation Post Processing").
vec2 g_FirstPoint;
float g_Step; // Between 0 and 1: how far the first point is on the way to the second one
void PreparePoints()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    int number = (pixel.x & 1) + 2 * (pixel.y & 1);
    g_Step = (float(number) + 0.5) * 0.25;
    // The next four look at slightly other places. That hides the steps between so few points. More would look like grain.
    float other = fract(52.9829189 * fract(dot(vec2(pixel >> 1), vec2(0.06711056, 0.00583715))));
    float angle = 0.4 + 0.35 * other + 1.5707963 * float(number);
    g_FirstPoint = vec2(cos(angle), sin(angle));
}

// Each next point is 137.5 degrees farther round. That fills a circle evenly (Vogel's spiral).
const mat2 NextPoint = mat2(-0.73736888, 0.67549029, -0.67549029, -0.73736888);
#endif

#ifdef LAMP_SHADOWS
// What a lamp adds hardly shows where others are much brighter. There, its shadow can be sharp, which is quick. Share is
// how much of the light here comes from this lamp. The change is gradual, so nobody sees where it happens.
float GetSoftness(float share) { return clamp(share * 20.0 - 1.0, 0.0, 1.0); }

// Where a shadow begins and ends, only one of the points is behind something or free. In the dark, that would show as grain
// or as a line. So the light changes slowly there, and faster in between.
float SmoothEnds(float light) { return light * light * (3.0 - 2.0 * light); }
#endif

#ifdef RAYS
)" PIL_FIND_THING R"(

// From this pixel to the next ones, how far above a surface a ray starts, so that it doesn't hit that itself, and what is
// too close to its start to count. In a corner of a room, the middle of a pixel can lie a little behind the other wall.
vec3 g_AcrossX, g_AcrossY;
float g_Above, g_TooClose;

// Whether nothing is on this way
bool IsFree(vec3 from, vec3 direction, float far) { return FindThing(from, g_TooClose, direction, far, true) >= far; }

// Call this once, before rays are sent. It compares neighbours, so all four must get there.
void PrepareRays()
{
    g_AcrossX = dFdx(v_Position);
    g_AcrossY = dFdy(v_Position);
    float sizeX = length(g_AcrossX), sizeY = length(g_AcrossY), size = min(sizeX, sizeY);
    g_Above = 0.002 + 0.5 * size;
    g_TooClose = 2.5 * size;
    // Where the surface turns away from the camera, the next pixel can be on another side of it.
    g_AcrossX *= min(2.0 * size / max(sizeX, 1e-6), 1.0);
    g_AcrossY *= min(2.0 * size / max(sizeY, 1e-6), 1.0);
}

// The answers of QuickShadow for this pixel, one bit for each lamp
uvec4 g_Seen;

// Whether one can see the middle of a lamp from here
float QuickShadow(int lamp, vec3 from, vec3 normal)
{
    vec3 way = -from - normal * g_Above;
    float far = max(length(way), 1e-4);
    bool isSeen = IsFree(v_Position + normal * g_Above, way / far, far - u_LampShadows[lamp * 6].w);
    g_Seen[lamp >> 5] |= uint(isSeen) << (lamp & 31);
    return isSeen ? 1.0 : 1.0 - u_LampShadows[lamp * 6 + 5].z;
}

// How much of a lamp one can see from here, as one would find out in reality: look at a few points of it.
// The arguments are those of the other LampShadow below, which asks shadow maps.
float LampShadow(int lamp, vec3 from, vec3 normal, float lift, float share, inout float noisy)
{
    vec4 info = u_LampShadows[lamp * 6 + 5];
    float start = u_LampShadows[lamp * 6].w, radius = 0.5 * info.w * GetSoftness(share);
    float above = g_Above + lift;
    vec3 way = -from - normal * above, place = v_Position + normal * above;
    float far = max(length(way), 1e-4), light = 0.0;
    if (share <= 0.05)
        light = float(g_Seen[lamp >> 5] >> (lamp & 31) & 1u);
    else
    {
        vec3 forward = way / far, right = normalize(cross(forward, abs(forward.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))), up = cross(forward, right);
        vec2 turn = g_FirstPoint;
        // Each ray starts at another place in the pixel. So even the shadow of a tiny lamp has no steps at its edge.
        int rays = max(int(u_LampShadowInfo.w) / (share > 0.25 ? 1 : 4), 1); // Four neighbours share what they find.
        for (int i = 0; i < rays; ++i)
        {
            vec2 aside = turn * sqrt((float(i) + g_Step) / float(rays));
            turn = NextPoint * turn;
            vec3 across = 0.7 * (g_AcrossX * aside.y - g_AcrossY * aside.x);
            vec3 beside = way + (right * aside.x + up * aside.y) * radius - across;
            float length = length(beside);
            light += IsFree(place + across, beside / length, length - start) ? 1.0 : 0.0;
        }
        // If some of them get through, this is where the edge of a shadow is. There it is worth to know more.
        int more = light > 0.0 && light < float(rays) ? 4 * rays : 0;
        for (int i = 0; i < more; ++i)
        {
            vec2 aside = turn * sqrt((float(i) + g_Step) / float(more));
            turn = NextPoint * turn;
            vec3 across = 0.7 * (g_AcrossX * aside.y - g_AcrossY * aside.x);
            vec3 beside = way + (right * aside.x + up * aside.y) * radius - across;
            float length = length(beside);
            light += IsFree(place + across, beside / length, length - start) ? 1.0 : 0.0;
        }
        light = SmoothEnds(light / float(rays + more));
        noisy += share;
    }
    return mix(1.0, light, info.z);
}
#elif defined(LAMP_SHADOWS)
)" PIL_LAMP_MAPS R"(
// How much of a lamp that isn't tiny one can see from a place. From is the way there, and normal that of the
// surface. What is in the way close to the place hides all of the lamp or nothing. What is close to the lamp
// often hides only a part of it, and so its shadow gets soft (Fernando, "Percentage-Closer Soft Shadows").
// Share is how much of the light here comes from this lamp. The less that is, the less exact it has to be. The result
// is noisy, because it looks at few points. Neighbours look at others, so together they know more (see LampLight).
float SoftLampShadow(int lamp, vec3 from, vec3 normal, float share, inout float noisy)
{
    int first = lamp * 6;
    float start = u_LampShadows[first].w, halfSize = u_LampShadows[first + 5].y, radius = 0.5 * u_LampShadows[first + 5].w * GetSoftness(share);
    // All distances are one divided by them. That is what the map stores, and how large the lamp looks.
    float away = 1.0 / max(length(from), 1e-4);
    vec3 way = from * away;
    vec3 right = normalize(cross(way, abs(way.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))), up = cross(way, right);
    // These are angles, as the lamp sees them: a pixel of the map, and how far around the place to look.
    Spot spot = FindSpot(lamp, from, from);
    float pixel = u_LampShadows[first + 1].w * spot.Along * away;
    float reach = clamp(radius * (1.0 / max(start, 0.1 / away) - away), 1.5 * pixel, max(0.12, 4.0 * pixel));

    // Any point beside the way is this much of each. So each read only has to add up a few numbers. Only close to the edge
    // of a map, and in bent ones, it has to find the right map by itself.
    vec3 surface = vec3(dot(normal, way), dot(normal, right), dot(normal, up)) / dot(normal, from);
    bool isBent = u_LampShadows[first + 5].x == 2.0;
    bool isInside = !isBent && (u_LampShadows[first + 5].x == 0.0 || max(abs(spot.Inside.x), abs(spot.Inside.y)) < 1.0 - 3.0 * reach);
    vec2 tile = vec2(0.0);
    mat3 map = isBent ? mat3(1.0) : FindMap(lamp, from, tile);
    vec3 ahead = way * map, aheadX = right * map, aheadY = up * map;

    // First: how far away is what hides the lamp, on average?
    int looks = share > 0.25 ? 12 : 6;
    vec2 turn = g_FirstPoint;
    float sum = 0.0, count = 0.0;
    bool isAllHidden = true;
    // Mostly near the middle: only what is close to the lamp can be far aside. So each look goes farther than the one before
    // by the same factor, starting at the size of a pixel.
    float least = 1.5 * pixel, steps = log2(1.0 + reach / least) / float(looks), grow = exp2(steps), next = exp2(steps * g_Step);
    for (int i = 0; i < looks; ++i)
    {
        float far = least * (next - 1.0);
        next *= grow;
        vec2 aside = turn * far;
        turn = NextPoint * turn;
        vec3 place = isInside ? ahead + aheadX * aside.x + aheadY * aside.y : vec3(0.0);
        vec2 read;
        if (isInside)
            read = GetPlace(tile, place.xy / place.z, halfSize, 1.0);
        else
        {
            vec3 beside = way + right * aside.x + up * aside.y;
            spot = FindSpot(lamp, beside, beside);
            read = GetPlace(spot.Tile, spot.Inside, halfSize, 1.0);
            place.z = spot.Far;
        }
        float found = texelFetch(u_LampShadowDepths, ivec2(read / u_LampShadowInfo.y), 0).r * place.z / start;
        // Up to the surface, but not farther than the place itself: what is behind it can't hide anything from it. And
        // only what is between the place and any part of the lamp counts.
        float limit = max(surface.x + surface.y * aside.x + surface.z * aside.y, away);
        isAllHidden = isAllHidden && found > limit * 1.001;
        if (found > limit * 1.001 && far <= radius * (found - away) + least)
        {
            sum += found;
            count += 1.0;
        }
    }
    if (count == 0.0)
        return 1.0;
    float soft = radius * (sum / count - away);
    if (soft < 2.5 * pixel)
    {
        spot = FindSpot(lamp, from, from);
        return ReadShadowMap(u_LampShadowMap, u_LampShadowInfo.y, GetPlace(spot.Tile, spot.Inside, halfSize, 3.0), start / spot.Far);
    }

    // Second: how much gets past it?
    int reads = share > 0.25 ? int(clamp(soft / pixel, 16.0, 32.0)) : 8; // Wide edges need more.
    noisy += share;
    float light = 0.0;
    for (int i = 0; i < reads; ++i)
    {
        // Starts at the rim of the lamp, which is where its light appears first. If none arrives from there and all that
        // was found before was hidden too, this is the middle of a shadow. No need to look any further.
        if (i == 8 && isAllHidden && light == 0.0)
            return 0.0;
        vec2 aside = turn * (sqrt((float(reads - 1 - i) + g_Step) / float(reads)) * soft);
        turn = NextPoint * turn;
        vec3 place = isInside ? ahead + aheadX * aside.x + aheadY * aside.y : vec3(0.0);
        vec2 read;
        if (isInside)
            read = GetPlace(tile, place.xy / place.z, halfSize, 1.0);
        else
        {
            vec3 beside = way + right * aside.x + up * aside.y;
            spot = FindSpot(lamp, beside, beside);
            read = GetPlace(spot.Tile, spot.Inside, halfSize, 1.0);
            place.z = spot.Far;
        }
        light += textureLod(u_LampShadowMap, vec3(read, max(surface.x + surface.y * aside.x + surface.z * aside.y, away) * start / place.z), 0.0);
    }
    // Where hardly any of these points was behind something, chance decides whether one is found at all. There, the
    // shadow begins gradually.
    float inside = min(log2(2.0 + soft / least) / steps, float(looks)); // How many could have found it
    return mix(1.0, SmoothEnds(light / float(reads)), min(count / max(0.35 * inside, 1.0), 1.0));
}

// 1 where all of the light of a lamp arrives, and 0 in its shadow. From is the way from the lamp to the surface.
float LampShadow(int lamp, vec3 from, vec3 normal, float lift, float share, inout float noisy)
{
    vec4 info = u_LampShadows[lamp * 6 + 5];
    vec3 near = from;
    Spot spot = FindSpot(lamp, from, near);
    // A little above the surface, as for the sun. Here a pixel of the map grows with the distance.
    float flatness = dot(normal, spot.Axis), light;
    from += normal * (2.0 * u_LampShadows[lamp * 6 + 1].w * spot.Along * max(sqrt(clamp(1.0 - flatness * flatness, 0.0, 1.0)), 0.05) + lift);
    if (info.w > 0.0 && share > 0.05)
        light = SoftLampShadow(lamp, from, normal, share, noisy);
    else
    {
        spot = FindSpot(lamp, from, near);
        vec2 place = GetPlace(spot.Tile, spot.Inside, info.y, 3.0);
        float depth = u_LampShadows[lamp * 6].w / spot.Far;
        light = share > 0.05 ? ReadShadowMap(u_LampShadowMap, u_LampShadowInfo.y, place, depth) : textureLod(u_LampShadowMap, vec3(place, depth), 0.0);
    }
    return mix(1.0, light, info.z);
}
#endif

#ifdef SKIN
// How much light is left after its way through the body to this place, on average for 3 x 3 pixels. The
// map knows where the light went in. A * depth + b is how long the way was, as a part of how far light
// gets. For lamps it is a / depth + b.
float LightLeft(sampler2D map, vec2 spot, float a, float b, bool isLamp)
{
    vec2 middle = floor(spot + 0.5), f = spot - middle;
    vec3 weightX = vec3(0.5 * (0.5 - f.x) * (0.5 - f.x), 0.75 - f.x * f.x, 0.5 * (0.5 + f.x) * (0.5 + f.x));
    vec3 weightY = vec3(0.5 * (0.5 - f.y) * (0.5 - f.y), 0.75 - f.y * f.y, 0.5 * (0.5 + f.y) * (0.5 + f.y));
    float left = 0.0;
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
        {
            float depth = texelFetch(map, ivec2(middle) + ivec2(column - 1, row - 1), 0).r;
            left += weightX[column] * weightY[row] * exp(-max(a * (isLamp ? 1.0 / max(depth, 1e-9) : depth) + b, 0.0));
        }
    return left;
}

// The longer the way, the less is left of all colours, and the more it takes on that of the inside.
vec3 ColorThrough(float left)
{
    return pow(vec3(max(left, 1e-4)), 1.0 - log(max(u_Through.rgb, 0.001))) * u_Skin.w;
}

// How much of the sunlight gets through the body to this place, for each colour.
vec3 SunThrough(vec3 normal, float thin)
{
    // It gets much farther through a membrane with water behind it than through flesh.
    float reach = u_Through.w * (1.0 + 7.0 * thin);
    mat3 toSun = mat3(u_ShadowRows[0].xyz, u_ShadowRows[1].xyz, u_ShadowRows[2].xyz);
    vec3 place = v_Position * toSun;
    vec2 aside = (normal * toSun).xy;
    float left = -1.0;
    for (int i = 0; i < int(u_ShadowInfo.x) && left < 0.0; ++i)
    {
        vec4 area = u_ShadowPlaces[i], tile = u_ShadowTiles[i];
        float pixel = u_ShadowInfo.z / tile.z;
        vec2 inside = (place.xy - area.xy) * area.w;
        if (max(abs(inside.x), abs(inside.y)) > 1.0 - 5.0 * pixel || place.z < area.z)
            continue;

        // Looks a little inside the outline that the sun sees. On the outline, the map is all steps.
        vec2 spot = (tile.xy + inside * tile.z) / u_ShadowInfo.z - 2.0 * aside - 0.5;
        float scale = 1.0 / (tile.w * reach);
        left = LightLeft(u_ShadowDepths, spot, scale, -(place.z - area.z) * tile.w * scale, false);
    }
    // Beyond the map, only the material says how thick things are.
    float distance = dot(u_Forward, vec4(v_Position, 1.0));
    float known = left < 0.0 ? 0.0 : clamp((u_ShadowInfo.y - distance) * 10.0 / u_ShadowInfo.y, 0.0, 1.0);
    return mix(u_Through.rgb * (thin * u_Skin.w), ColorThrough(left), known);
}

#ifdef RAYS
// The same for a lamp. Its light came into the body where a ray from it hits something first.
vec3 LampThrough(int lamp, vec3 from, vec3 normal, float thin)
{
    float start = u_LampShadows[lamp * 6].w, far = max(length(from), 1e-4);
    float reached = FindThing(v_Position - from, start, from / far, far, false);
    float left = exp(-max(far - reached, 0.0) / (u_Through.w * (1.0 + 7.0 * thin)));
    return mix(u_Through.rgb * (thin * u_Skin.w), ColorThrough(left), u_LampShadows[lamp * 6 + 5].z);
}
#elif defined(LAMP_SHADOWS)
// The same for a lamp that has maps.
vec3 LampThrough(int lamp, vec3 from, vec3 normal, float thin)
{
    vec4 info = u_LampShadows[lamp * 6 + 5];
    Spot spot = FindSpot(lamp, from, from);
    float along = spot.Far, scale = length(from) / (along * u_Through.w * (1.0 + 7.0 * thin));
    spot = FindSpot(lamp, from - normal * (2.0 * u_LampShadows[lamp * 6 + 1].w * spot.Along), from);
    float left = LightLeft(u_LampShadowDepths, GetPlace(spot.Tile, spot.Inside, info.y, 3.0) / u_LampShadowInfo.y - 0.5, -u_LampShadows[lamp * 6].w * scale, along * scale, true);
    return mix(u_Through.rgb * (thin * u_Skin.w), ColorThrough(left), info.z);
}
#endif
#endif

struct Surface
{
    vec3 Normal, ToCamera, Diffuse, Mirrored;
    vec3 Flat;   // The normal without the bumps of the normal map
    float ToEye; // dot(Normal, ToCamera)
    float Roughness;
    float Glints; // How bright highlights of lamps are. In a mirror, one sees the lamp itself instead.
#ifdef SKIN
    float Thin;   // From 0 to 1
    vec3 Soft;    // How far light of each colour gets around the edge of the lit side
    vec3 Through; // How much light comes out here that went in on the other side
    float Open;   // 1 / sine of how far the folds around this place lean over it
    float Shine;  // Makes up for highlights that are going to fade with the surface
#endif
};

// How much of the light from one direction reaches the camera: a GGX highlight with Smith
// shadowing (Hammon's approximation) and Schlick's Fresnel, over an evenly spread base colour.
// Lit is the part of the light that isn't in shadow.
vec3 Reflect(Surface s, vec3 direction, float lit)
{
    vec3 halfway = normalize(direction + s.ToCamera);
    float facing = dot(s.Normal, direction);
    float toLight = clamp(facing, 0.0, 1.0);
    float toHalf = clamp(dot(s.Normal, halfway), 0.0, 1.0);
    float eyeToHalf = clamp(dot(s.ToCamera, halfway), 0.0, 1.0);

    float a = s.Roughness * s.Roughness;
    float spread = (toHalf * a * a - toHalf) * toHalf + 1.0;
    float highlight = a * a / (spread * spread);
    float visibility = 0.5 / mix(2.0 * toLight * s.ToEye, toLight + s.ToEye, a);
    vec3 fresnel = s.Mirrored + (1.0 - s.Mirrored) * pow(1.0 - eyeToHalf, 5.0);
#ifdef SKIN
    // Light that comes in flat doesn't get into folds (Chan, "Material Advances in Call of Duty: WWII").
    float sharp = clamp(toLight * s.Open, 0.0, 1.0);
    vec3 glint = highlight * visibility * fresnel * (toLight * sharp * sharp * lit * s.Shine * s.Glints);

    // What gets into the surface comes out a little farther on. That carries light over the edge of
    // the lit side, and into shadows whose cause is thin or close.
    vec3 around = clamp((facing + s.Soft) / (1.0 + s.Soft), 0.0, 1.0);
    vec3 open = clamp(around * s.Open, 0.0, 1.0);
    around *= (1.0 - s.Soft + s.Soft * around) * open * open * max(vec3(lit), s.Through);

    // On the side away from the light, all of it has come through. It keeps some of its direction, so
    // it is brightest towards the light (Barre-Brisebois, "Approximating Translucency").
    float away = smoothstep(0.0, 0.25, -facing);
    float ahead = clamp(-(dot(s.ToCamera, direction) + 0.2 * s.ToEye) * inversesqrt(1.04 + 0.4 * facing), 0.0, 1.0);
    ahead *= ahead;
    vec3 behind = s.Through * (away * (0.25 + 0.5 * clamp(-facing, 0.0, 1.0) + ahead * ahead));
    return s.Diffuse * (around * (1.0 - fresnel) + behind) + glint;
#else
    return (s.Diffuse * (1.0 - fresnel) + highlight * visibility * fresnel * s.Glints) * (toLight * lit);
#endif
}

#ifdef SKIN
// Close to the edge of the lit side, the surface itself is in the way of light that would have spread
// there. Looking from a little above it leaves that out. This is how far, in metres.
float GetLift(float facing) { return 0.5 * u_Skin.w * u_Through.w * clamp(1.0 - facing / 0.3, 0.0, 1.0); }
// Whether light that gets into the surface may come out here
bool IsReached(Surface s, float facing) { return facing > -max(s.Soft.r, max(s.Soft.g, s.Soft.b)); }
#endif

// How bright a lamp is here that has a place, and which way it is. Range is 1 / range^2.
float LampStrength(vec3 way, float range, vec4 beam, float offset, out vec3 direction)
{
    float squared = dot(way, way);
    // Light gets weaker with the square of the distance. The window takes it to 0 at the range.
    float window = clamp(1.0 - squared * squared * range * range, 0.0, 1.0);
    direction = way * inversesqrt(max(squared, 1e-12));
    float inBeam = clamp(dot(-direction, beam.xyz) + offset, 0.0, 1.0);
    return window * window * inBeam * inBeam / max(squared + beam.w, 1e-4);
}

#ifdef LAMP_SHADOWS
// The light of a lamp with shadows. All is that of all lamps together, if nothing were in the way. Full gets the light
// that would be here then, and noisy how much of all light goes through a shadow that is only roughly right.
vec3 ShadowedLamp(Surface s, int lamp, vec3 all, inout vec3 full, inout float noisy)
{
    vec4 place = u_Lamps[lamp * 3], color = u_Lamps[lamp * 3 + 1], beam = u_Lamps[lamp * 3 + 2];
    vec3 way = place.xyz - v_Position, direction;
    float strength = LampStrength(way, place.w, beam, color.w, direction), facing = dot(s.Normal, direction);
    // Of the colour in which it stands out most. Large if nobody has counted
    vec3 shares = color.rgb * (strength * max(facing, 0.0)) / max(all, vec3(1e-9));
    float share = max(shares.r, max(shares.g, shares.b));
#ifdef SKIN
    if (strength <= 0.0)
        return vec3(0.0);
    float lit = IsReached(s, facing) ? LampShadow(lamp, -way, s.Flat, GetLift(facing), share, noisy) : 0.0;
    if (u_Skin.w > 0.0 && (lit < 1.0 || facing < 0.0))
        s.Through = LampThrough(lamp, -way, s.Flat, s.Thin);
#else
    if (strength <= 0.0 || facing <= 0.0)
        return vec3(0.0);
    float lit = LampShadow(lamp, -way, s.Flat, 0.0, share, noisy);
#endif
#ifdef SKIN
    if (u_LampShadowInfo.z > 0.0)
        full += Reflect(s, direction, 1.0) * color.rgb * strength;
    return Reflect(s, direction, lit) * color.rgb * strength;
#else
    vec3 light = Reflect(s, direction, 1.0) * color.rgb * strength;
    full += light;
    return light * lit;
#endif
}

// The average of the four pixels that a graphics card always draws together. They belong to the same surface.
vec3 AverageOfFour(vec3 value)
{
    vec2 side = vec2(ivec2(gl_FragCoord.xy) & 1);
    value -= (side.x - 0.5) * dFdxFine(side.x) * dFdxFine(value);
    value -= (side.y - 0.5) * dFdyFine(side.y) * dFdyFine(value);
    return value;
}
#endif

vec3 LampLight(Surface s)
{
    float distance = dot(u_Forward, vec4(v_Position, 1.0));
    int slice = int(clamp(u_LampDepth.x * log2(max(distance, 1e-6)) + u_LampDepth.y * distance + u_LampDepth.z, 0.0, 63.0));
    ivec2 tile = min(ivec2(gl_FragCoord.xy * u_LampGrid.xy), ivec2(31, 17));
    uvec4 lamps = u_LampTiles[tile.y * 32 + tile.x] & u_LampSlices[slice];

    vec3 sum = vec3(0.0);
#ifdef LAMP_SHADOWS
    PreparePoints();
#ifdef RAYS
    PrepareRays();
    g_Seen = uvec4(0u);
#endif
    vec3 full = vec3(0.0), arrived = vec3(0.0);
    vec3 all = vec3(0.0);
    float noisy = 0.0;
    bool isSoft = u_LampShadowInfo.z > 0.0, countsAll = isSoft || u_LampShadowInfo.x > 8.0; // With few lamps, all of them matter.
    for (int word = 0; word < 4 && countsAll; ++word)
        for (uint bits = lamps[word]; bits != 0u; bits &= bits - 1u)
        {
            int lamp = word * 32 + findLSB(bits);
            vec4 place = u_Lamps[lamp * 3], color = u_Lamps[lamp * 3 + 1];
            vec3 way = place.xyz - v_Position, direction;
            if (place.w <= 0.0)
                continue;
            float light = LampStrength(way, place.w, u_Lamps[lamp * 3 + 2], color.w, direction) * max(dot(s.Normal, direction), 0.0);
            // Only what arrives counts. Behind its shade, even the brightest lamp outshines nothing.
            if (light > 0.0 && lamp < int(u_LampShadowInfo.x))
                light *= QuickShadow(lamp, -way, s.Flat);
            all += color.rgb * light;
        }
#endif
    for (int word = 0; word < 4; ++word)
    {
        for (uint bits = lamps[word]; bits != 0u; bits &= bits - 1u)
        {
            int lamp = word * 32 + findLSB(bits);
#ifdef LAMP_SHADOWS
            if (lamp < int(u_LampShadowInfo.x))
            {
                arrived += ShadowedLamp(s, lamp, all, full, noisy);
                continue;
            }
#endif
            lamp *= 3;
            vec4 place = u_Lamps[lamp], color = u_Lamps[lamp + 1], beam = u_Lamps[lamp + 2];
            if (place.w < 0.0)
            {
                sum += Reflect(s, place.xyz, 1.0) * color.rgb;
                continue;
            }
            vec3 direction;
            float strength = LampStrength(place.xyz - v_Position, place.w, beam, color.w, direction);
            if (strength > 0.0)
                sum += Reflect(s, direction, 1.0) * color.rgb * strength;
        }
    }
#ifdef LAMP_SHADOWS
    if (isSoft)
    {
        vec3 around = AverageOfFour(arrived) / max(AverageOfFour(full), vec3(1e-7));
        arrived = mix(arrived, full * clamp(around, 0.0, 1.0), min(noisy * 4.0, 1.0));
    }
    sum += arrived;
#endif
    return sum;
}

)" PIL_BUMPS PIL_WET R"(
#ifdef CUTOUT
)" PIL_CUT_OUT R"(
#endif

// A picture may have one value for each pixel, but at the edge of something, a pixel shows two surfaces. This finds the value that
// belongs to this one: a neighbour may know better. w is how far away that is. In a picture with two numbers, it is the second.
vec4 FindMine(sampler2D picture, bool hasTwo, float distance)
{
    ivec2 pixel = ivec2(gl_FragCoord.xy), last = textureSize(picture, 0) - 1;
    vec4 best = texelFetch(picture, min(pixel, last), 0);
    float off = abs((hasTwo ? best.g : best.a) - distance);
    if (off > 0.02 * abs(distance))
        for (int i = 0; i < 4; ++i)
        {
            ivec2 way = i < 2 ? ivec2(i * 2 - 1, 0) : ivec2(0, i * 2 - 5);
            vec4 other = texelFetch(picture, clamp(pixel + way, ivec2(0), last), 0);
            float apart = abs((hasTwo ? other.g : other.a) - distance);
            if (apart < off)
            {
                off = apart;
                best = other;
            }
        }
    return hasTwo ? vec4(best.r, 0.0, 0.0, best.g) : best;
}

#ifndef SEE_THROUGH
// How much light from all around gets to this place, from 0 to 1
float GetOpenness()
{
    if (u_Corners.x <= 0.0)
        return 1.0;
    return pow(max(FindMine(u_CornerShade, true, dot(u_Forward, vec4(v_Position, 1.0))).r, 1e-3), u_Corners.x);
}
#endif

// The light that this place mirrors. w: how much of all that it mirrors this is. The rest is up to others.
vec4 GetReflected(float roughness)
{
    float knows = 1.0 - smoothstep(0.75 * u_Corners.w, u_Corners.w, roughness);
    if (u_Corners.z <= 0.0 || knows <= 0.0)
        return vec4(0.0);
    float distance = dot(u_Forward, vec4(v_Position, 1.0));
    vec4 mine = FindMine(u_Reflected, false, distance);
    if (mine.a == 0.0 || abs(mine.a - distance) > 0.05 * abs(distance))
        return vec4(0.0);
    return vec4(mine.rgb * max(u_Corners.z, 1.0), knows * min(u_Corners.z, 1.0));
}

// Some light bounces around in a crease, the more the brighter it is (Jimenez, "Practical Realtime Strategies for Accurate
// Indirect Occlusion").
vec3 BrightenCrease(float open, vec3 diffuse)
{
    return max(vec3(open), ((open * (2.0404 * diffuse - 0.3324) - 4.7951 * diffuse + 0.6417) * open + 2.7552 * diffuse + 0.6903) * open);
}

// What a crease mirrors is mostly itself (Lagarde, "Moving Frostbite to PBR").
float DarkenMirrored(float open, float toEye, float roughness)
{
    return clamp(pow(toEye + open, exp2(-16.0 * roughness - 1.0)) - 1.0 + open, 0.0, 1.0);
}

void main()
{
    vec4 baseColor = texture(u_BaseColorTexture, v_TexCoord);
    baseColor = vec4(ToLinear(baseColor.rgb), baseColor.a) * u_BaseColor;
#ifdef CUTOUT
    CutOut(baseColor.a);
#endif
    int flags = int(u_Surface.w);
    vec3 color = baseColor.rgb;
    float alpha = baseColor.a;

    if ((flags & 1) == 0)
    {
        vec3 texel = texture(u_MetallicRoughnessTexture, v_TexCoord).rgb;
        vec2 surface = texel.bg * u_Surface.xy;
#ifdef SKIN
        if (u_Skin.w > 0.0)
            surface.x = 0.0; // Nothing that light gets into is metal, so blue has another meaning.
#endif
        float metallic = surface.x;
        float roughness = clamp(surface.y, 0.045, 1.0); // A perfect mirror would only flicker.

        vec3 toCamera = normalize(u_Camera.xyz - v_Position * u_Camera.w);
        vec3 normal = normalize(v_Normal);
        if ((flags & 2) != 0 && dot(normal, toCamera) < 0.0)
            normal = -normal;
        vec3 flatNormal = normal;
#ifdef SKIN
        vec3 detail = u_Detail.y > 0.0 ? texture(u_DetailTexture, v_TexCoord * u_Detail.x).rgb : vec3(0.5, 0.5, 1.0);
        if (u_Surface.z > 0.0 || u_Detail.y > 0.0)
            normal = ApplyNormalMap(normal, (detail.rg * 2.0 - 1.0) * u_Detail.y);
        // How little the pores darken it. A texture without blue has 0 there and darkens nothing.
        float pores = detail.b > 0.0 ? mix(1.0, detail.b, min(u_Detail.y, 1.0)) : 1.0;
#else
        if (u_Surface.z > 0.0)
            normal = ApplyNormalMap(normal, vec2(0.0));
#endif

#ifndef SEE_THROUGH
        MakeWet(flatNormal, metallic, baseColor.rgb, roughness, normal);
#endif

        int shows = int(u_AmbientColor.w); // For looking into how the light works (LightXray)
        if (shows >= 8)
        {
            baseColor.rgb = vec3(0.8);
            metallic = 0.0;
            shows -= 8;
        }

        // Metals tint what they mirror and have no colour of their own. Everything else mirrors 4 %.
        vec3 diffuse = baseColor.rgb * (1.0 - metallic);
        vec3 mirrored = mix(vec3(0.04), baseColor.rgb, metallic);
        float toEye = max(dot(normal, toCamera), 1e-4);
        if (u_Corners.z > 0.0)
            roughness = CalmDown(roughness, normal);
        vec4 reflected = GetReflected(roughness);

        float facing = dot(normal, u_ToLight.xyz), lit = 1.0;
#ifdef SKIN
        float open = mix(1.0, texel.r, u_Skin.x) * pores;
        float thin = max(u_Skin.z, texel.b * u_Detail.z);
        float shine = pores;
        diffuse *= 0.5 + 0.5 * pores; // Light that got into a pore bounces around in it, and some comes out.
#ifdef SEE_THROUGH
        // At a flat angle the way through the surface is longer, so less of what is behind it is left
        // (Beer's law). What the surface mirrors hides it too.
        float hidden = 1.0 - pow(1.0 - alpha, 1.0 / max(toEye, 0.1));
        hidden += (1.0 - hidden) * (0.04 + 0.96 * pow(1.0 - toEye, 5.0));
        alpha = mix(alpha, hidden, u_Skin.y);
        shine *= mix(1.0, 1.0 / max(alpha, 1e-3), u_Skin.y);
#endif
        vec3 through = u_Through.rgb * (thin * u_Skin.w); // Of light that no map measures
        Surface s = Surface(normal, toCamera, diffuse, mirrored, flatNormal, toEye, roughness, 1.0, thin,
                            0.4 * u_Skin.w * sqrt(u_Through.rgb), through, inversesqrt(1.0 - min(open, 0.999)), shine);
        if (u_ShadowInfo.x > 0.0)
        {
            lit = IsReached(s, facing) ? SunShadow(flatNormal, GetLift(facing)) : 0.0;
            if (u_Skin.w > 0.0 && (lit < 1.0 || facing < 0.0)) // Everywhere else it makes no difference.
                s.Through = SunThrough(flatNormal, thin);
        }
        vec3 direct = Reflect(s, u_ToLight.xyz, lit) * u_LightColor.rgb;
        s.Through = through;
#else
        Surface s = Surface(normal, toCamera, diffuse, mirrored, flatNormal, toEye, roughness, 1.0);
        if (u_ShadowInfo.x > 0.0 && facing > 0.0)
            lit = SunShadow(flatNormal, 0.0);
        vec3 direct = Reflect(s, u_ToLight.xyz, lit) * u_LightColor.rgb;
#endif
        s.Glints = mix(1.0, smoothstep(0.05, 0.15, roughness), reflected.w); // See the end of MirrorRaysFragment.
        if (u_LampGrid.z > 0.0)
            direct += LampLight(s);

        // The sky is brighter than the ground. The mirrored part is Karis' approximation.
        vec4 fit = roughness * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
        float grazing = min(fit.x * fit.x, exp2(-9.28 * toEye)) * fit.x + fit.y;
        vec2 sky = vec2(-1.04, 1.04) * grazing + fit.zw;
        float fromSky = 0.75 + 0.25 * normal.y;
        float mirroredSky = 0.75 + 0.25 * reflect(-toCamera, normal).y;
#ifdef SEE_THROUGH
        float reached = 1.0;
#else
        float reached = GetOpenness();
        direct *= mix(1.0, reached, u_Corners.y);
        if (shows == 3)
        {
            o_Color = vec4(vec3(reached), 1.0);
            return;
        }
#endif
#ifdef SKIN
        // A crease that is painted on already isn't darkened twice.
        reached = min(reached, open);
        // Thin parts also get light from the sky on their other side.
        diffuse *= BrightenCrease(reached, diffuse) + s.Through * (0.75 - 0.25 * normal.y) / fromSky;
        mirroredSky *= DarkenMirrored(reached, toEye, roughness) * shine;
#else
        if (reached < 1.0)
        {
            diffuse *= BrightenCrease(reached, diffuse);
            mirroredSky *= DarkenMirrored(reached, toEye, roughness);
        }
#endif
        vec3 around = u_AmbientColor.rgb * fromSky, aroundMirrored = u_AmbientColor.rgb;
        if (u_BounceInfo.x > 0.0)
        {
            // What is around knows better than the flat light how much comes from where.
            vec3 fromMirror;
            float left;
            vec3 bounced = GetBounced(v_Position, flatNormal, toCamera, normal, reflect(-toCamera, normal), fromMirror, left);
            around = bounced * u_BounceInfo.y + around * max(left, u_BounceInfo.z);
            aroundMirrored = fromMirror * (u_BounceInfo.y / (0.75 + 0.25 * reflect(-toCamera, normal).y)) + aroundMirrored * max(left, u_BounceInfo.z);
        }
#ifdef SKIN
        reflected.rgb *= shine;
#endif
        vec3 ambient = diffuse * around + (mirrored * sky.x + sky.y) * mix(mirroredSky * aroundMirrored, reflected.rgb, reflected.w);

        color = shows == 1 ? direct : shows == 2 ? ambient : direct + ambient;
        if (shows == 4)
        {
            o_Color = vec4(min((mirrored * sky.x + sky.y) * reflected.rgb * (reflected.w * u_LightColor.w), vec3(60000.0)), 1.0);
#ifdef SEE_THROUGH
            o_Color *= alpha;
#endif
            return;
        }
    }

    color += ToLinear(texture(u_EmissiveTexture, v_TexCoord).rgb) * u_Emissive.rgb;
    float ahead = dot(u_Forward, vec4(v_Position, 1.0));
    vec3 way = u_Camera.w > 0.0 ? v_Position - u_Camera.xyz : -u_Camera.xyz * ahead;
    float distance = length(way);
    if (u_Fog.w > 0.0)
    {
        vec3 ray = way / max(distance, 1e-4);
        color = mix(color, FogLight(ray), FogShare(v_Position - way, ray, distance));
    }
    int seen = int(u_AmbientColor.w) & 7; // LightXray::Light
    if (seen == 5)
        color = vec3(0.0);
    if (u_Wet.w > 0.0 && seen != 2)
    {
        vec4 air = ReadAirLight(ahead);
#ifdef SEE_THROUGH
        air.rgb *= smoothstep(0.0, 2.0, distance / max(air.a, 1e-3)); // Only what is in front of the glass
#endif
        color += air.rgb;
    }
    color = min(color * u_LightColor.w, vec3(60000.0)); // Brighter than this doesn't fit into the image.
#ifdef SEE_THROUGH
    o_Color = vec4(color * alpha, alpha);
#else
    o_Color = vec4(color, 1.0);
#endif
}
)"

    constexpr const char* MeshSolidFragment = "#version 450 core\n" PIL_MESH_FRAGMENT;
    constexpr const char* MeshCutoutFragment = "#version 450 core\n#define CUTOUT\n" PIL_MESH_FRAGMENT;
    constexpr const char* MeshSeeThroughFragment = "#version 450 core\n#define SEE_THROUGH\n" PIL_MESH_FRAGMENT;
    constexpr const char* SkinSolidFragment = "#version 450 core\n#define SKIN\n" PIL_MESH_FRAGMENT;
    constexpr const char* SkinCutoutFragment = "#version 450 core\n#define SKIN\n#define CUTOUT\n" PIL_MESH_FRAGMENT;
    constexpr const char* SkinSeeThroughFragment = "#version 450 core\n#define SKIN\n#define SEE_THROUGH\n" PIL_MESH_FRAGMENT;

    constexpr const char* LampShadowSolidFragment = "#version 450 core\n#define LAMP_SHADOWS\n" PIL_MESH_FRAGMENT;
    constexpr const char* LampShadowCutoutFragment = "#version 450 core\n#define LAMP_SHADOWS\n#define CUTOUT\n" PIL_MESH_FRAGMENT;
    constexpr const char* LampShadowSeeThroughFragment = "#version 450 core\n#define LAMP_SHADOWS\n#define SEE_THROUGH\n" PIL_MESH_FRAGMENT;
    constexpr const char* LampShadowSkinSolidFragment = "#version 450 core\n#define LAMP_SHADOWS\n#define SKIN\n" PIL_MESH_FRAGMENT;
    constexpr const char* LampShadowSkinCutoutFragment = "#version 450 core\n#define LAMP_SHADOWS\n#define SKIN\n#define CUTOUT\n" PIL_MESH_FRAGMENT;
    constexpr const char* LampShadowSkinSeeThroughFragment = "#version 450 core\n#define LAMP_SHADOWS\n#define SKIN\n#define SEE_THROUGH\n" PIL_MESH_FRAGMENT;

    // With RAYS, lamps send rays instead of using shadow maps. Only Vulkan knows these.
#define PIL_RAYS "#version 460 core\n#extension GL_EXT_ray_query : require\n#extension GL_EXT_buffer_reference : require\n#define LAMP_SHADOWS\n#define RAYS\n"
    constexpr const char* LampRaySolidFragment = PIL_RAYS PIL_MESH_FRAGMENT;
    constexpr const char* LampRayCutoutFragment = PIL_RAYS "#define CUTOUT\n" PIL_MESH_FRAGMENT;
    constexpr const char* LampRaySeeThroughFragment = PIL_RAYS "#define SEE_THROUGH\n" PIL_MESH_FRAGMENT;
    constexpr const char* LampRaySkinSolidFragment = PIL_RAYS "#define SKIN\n" PIL_MESH_FRAGMENT;
    constexpr const char* LampRaySkinCutoutFragment = PIL_RAYS "#define SKIN\n#define CUTOUT\n" PIL_MESH_FRAGMENT;
    constexpr const char* LampRaySkinSeeThroughFragment = PIL_RAYS "#define SKIN\n#define SEE_THROUGH\n" PIL_MESH_FRAGMENT;
#undef PIL_RAYS

    // ========================================================================
    // Bounced light - Used by BounceLight. Only Vulkan knows these, because they send rays.
    // ========================================================================

#define PIL_BOUNCE_HEAD "#version 460 core\n#extension GL_EXT_ray_query : require\n#extension GL_EXT_buffer_reference : require\n#define BOUNCE_WORK\n"

    // Everything that rays need to find out how much light comes from where they go
#define PIL_BOUNCE_WORK PIL_SCENE_BLOCK PIL_FOG PIL_PARTS R"(
PIL_RAY_SCENE(0, 7) u_Things;
PIL_TEXTURE(0, 8) sampler2D u_RayTextures[128];
)" PIL_BOUNCE_READ R"(
PIL_UNIFORM_BUFFER(1, 0) Work
{
    Parts u_Parts;
    uvec2 u_Unused;
    uvec4 u_New[4];  // For each box: one bit for each slice of points that is new, along X, Y and Z
    vec4 u_Work;     // How many lamps there are, the number of this picture, how many rays a point has in all, and how far they go
    vec4 u_Ways[512]; // The directions of all rays
};
PIL_UNIFORM_BUFFER(1, 1) WorkLamps
{
    // Position and 1 / range^2, or below 0 for a sun and then the way to it; colour and offset of the beam; the way the beam goes times
    // its scale, and size^2; and where shadows start, or below 0 without any, the number of its shadow maps, or below 0 without any,
    // one bit for each of those that is there, and how much of it one sees in the air. Then where the thing that glows is, and its
    // radius, or 0 if nothing does or it isn't one bulb.
    vec4 u_WorkLamps[5 * 128];
};
PIL_TEXTURE(1, 2) sampler2D u_Averages; // The average colours of textures

bool IsNew(int box, ivec3 slot)
{
    uvec3 bits = u_New[box].xyz >> uvec3(slot) & 1u;
    return (bits.x | bits.y | bits.z) != 0u;
}
)" PIL_FIND_THING R"(
struct Hit
{
    float Distance;
    vec3 Place, Normal; // The normal of the side that was hit
    bool IsBehind;      // It is the back of something that has none.
    vec3 Color, Glow;
};

vec3 GetPosition(Part part, int triangle, int corner)
{
    uint i = GetIndex(part, triangle, corner);
    if ((part.Flags & 1u) != 0u)
        return uintBitsToFloat(uvec3(part.Positions.Data[i * 3u], part.Positions.Data[i * 3u + 1u], part.Positions.Data[i * 3u + 2u]));
    return vec3(unpackSnorm2x16(part.Positions.Data[i * 2u]), unpackSnorm2x16(part.Positions.Data[i * 2u + 1u]).x);
}

bool FindHit(vec3 from, vec3 direction, float far, out Hit hit)
{
    rayQueryEXT ray;
    rayQueryInitializeEXT(ray, u_Things, gl_RayFlagsNoneEXT, 1, from, 0.0, direction, far);
    PIL_FOLLOW(ray);
    if (rayQueryGetIntersectionTypeEXT(ray, true) == gl_RayQueryCommittedIntersectionNoneEXT)
        return false;
    int triangle = rayQueryGetIntersectionPrimitiveIndexEXT(ray, true);
    Part part = u_Parts.Data[rayQueryGetIntersectionInstanceCustomIndexEXT(ray, true) + rayQueryGetIntersectionGeometryIndexEXT(ray, true)];
    mat4x3 toWorld = rayQueryGetIntersectionObjectToWorldEXT(ray, true);
    vec3 a = GetPosition(part, triangle, 0), b = GetPosition(part, triangle, 1), c = GetPosition(part, triangle, 2);
    vec3 normal = cross(mat3(toWorld) * (b - a), mat3(toWorld) * (c - a));
    hit.Distance = rayQueryGetIntersectionTEXT(ray, true);
    hit.Place = from + direction * hit.Distance;
    hit.Normal = normalize(dot(normal, direction) > 0.0 ? -normal : normal);
    hit.IsBehind = (part.Flags & 2u) == 0u && !rayQueryGetIntersectionFrontFaceEXT(ray, true);
    // White paint gives back 90 % at most. More would let the light grow forever.
    hit.Color = min(part.Color.rgb * texelFetch(u_Averages, ivec2(int(part.Color.w), 0), 0).rgb, vec3(0.9));
    hit.Glow = (part.Flags & 8u) != 0u ? vec3(0.0) : part.Glow.rgb * texelFetch(u_Averages, ivec2(int(part.Glow.w), 0), 0).rgb;
    return true;
}

// Where nothing is, the flat light comes from: that of the sky. On average it is as bright as without bounced light.
vec3 GetSky(vec3 direction) { return u_AmbientColor.rgb * (0.75 + 0.375 * direction.y); }

vec3 AddFog(vec3 light, vec3 from, vec3 direction, float distance)
{
    return u_Fog.w > 0.0 ? mix(light, FogLight(direction), FogShare(from, direction, distance)) : light;
}

// A number from 0 to 1 that is always the same for the same place in the picture
float GetChance(uvec2 pixel)
{
    uint number = pixel.x * 73856093u ^ pixel.y * 19349663u;
    number = number * 747796405u + 2891336453u;
    number = ((number >> ((number >> 28) + 4u)) ^ number) * 277803737u;
    return float((number >> 22 ^ number) & 0xffffffu) / 16777216.0;
}

// How bright one lamp is at a place that faces this way, if nothing is between them
vec3 GetLamp(int lamp, vec3 place, vec3 normal, out vec3 direction, out float distance)
{
    vec4 from = u_WorkLamps[lamp * 5], color = u_WorkLamps[lamp * 5 + 1], beam = u_WorkLamps[lamp * 5 + 2];
    if (from.w < 0.0)
    {
        direction = from.xyz;
        distance = u_Work.w;
        return color.rgb * max(dot(normal, direction), 0.0);
    }
    vec3 way = from.xyz - place;
    float squared = max(dot(way, way), 1e-8), window = clamp(1.0 - squared * squared * from.w * from.w, 0.0, 1.0);
    distance = sqrt(squared);
    direction = way / distance;
    float inBeam = clamp(dot(-direction, beam.xyz) + color.w, 0.0, 1.0);
    return color.rgb * (window * window * inBeam * inBeam * max(dot(normal, direction), 0.0) / max(squared + beam.w, 1e-4));
}

bool Arrives(int lamp, vec3 place, vec3 direction, float distance)
{
    float start = u_WorkLamps[lamp * 5 + 3].x;
    return start < 0.0 || FindThing(place, 0.0, direction, distance - start, true) >= distance - start;
}

// How much light comes straight from the sun and from lamps. The strongest lamp is looked at for sure. One of the others stands for
// all of them: the stronger one is, the more likely it is that one, and then it counts for more than itself.
vec3 GetStraight(vec3 place, vec3 normal, float chance)
{
    vec3 light = vec3(0.0), direction;
    float facing = dot(normal, u_ToLight.xyz);
    if (facing > 0.0 && dot(u_LightColor.rgb, vec3(1.0)) > 0.0 && FindThing(place, 0.0, u_ToLight.xyz, u_Work.w, true) >= u_Work.w)
        light += u_LightColor.rgb * facing;

    int strongest = -1, other = -1;
    float most = 0.0, all = 0.0, others = 0.0, distance;
    for (int lamp = 0; lamp < int(u_Work.x); ++lamp)
    {
        vec3 one = GetLamp(lamp, place, normal, direction, distance);
        float weight = one.r + one.g + one.b;
        if (weight <= 0.0)
            continue;
        int candidate = lamp;
        if (weight > most)
        {
            float last = most;
            candidate = strongest;
            strongest = lamp;
            most = weight;
            weight = last;
        }
        if (candidate < 0)
            continue;
        others += weight;
        float share = weight / others;
        if (chance < share)
        {
            other = candidate;
            all = weight;
            chance /= share;
        }
        else
            chance = (chance - share) / max(1.0 - share, 1e-6);
    }
    if (strongest >= 0)
    {
        vec3 one = GetLamp(strongest, place, normal, direction, distance);
        if (Arrives(strongest, place, direction, distance))
            light += one;
    }
    if (other >= 0 && others > most * 0.001)
    {
        vec3 one = GetLamp(other, place, normal, direction, distance);
        if (Arrives(other, place, direction, distance))
            light += one * (others / all);
    }
    return light;
}

// What a thing sends back from where a ray has hit it
vec3 GetLight(Hit hit, vec3 direction, float chance)
{
    vec3 place = hit.Place + hit.Normal * (0.002 + 0.0005 * hit.Distance), unused;
    vec3 light = GetStraight(place, hit.Normal, chance);
    float left;
    light += GetBounced(place, hit.Normal, -direction, hit.Normal, hit.Normal, unused, left);
    light += u_AmbientColor.rgb * ((0.75 + 0.25 * hit.Normal.y) * left);
    return min(hit.Color * light + hit.Glow, vec3(1000.0));
}
)"

    // Finds a good place for a point: not inside of anything, and not too close to a wall. Where nothing is around, it sleeps.
    constexpr const char* BouncePlacesFragment = PIL_BOUNCE_HEAD PIL_BOUNCE_WORK R"(
layout(location = 0) out vec4 o_Place;

void main()
{
    int box;
    ivec3 slot = GetSlot(ivec2(gl_FragCoord.xy), box);
    // The others get their turn later. So a point also notices when something was put where it is.
    if (!IsNew(box, slot) && (GetRow(slot) * 37 + int(u_Work.y)) % 256 != 0)
        discard;
    float apart = u_BounceBoxes[box].w, room = 0.2 * apart;
    vec3 middle = vec3(GetPoint(box, slot)) * apart, moved = vec3(0.0);
    bool isInside = false, hasWork = false, isCramped = false;
    for (int turn = 0; turn < 4; ++turn)
    {
        float front = 1e9, back = 1e9;
        vec3 toFront = vec3(0.0), toBack = vec3(0.0);
        int hits = 0, backs = 0;
        for (int i = 0; i < 64; ++i)
        {
            vec3 direction = u_Ways[i * 5 & (int(u_Work.z) - 1)].xyz;
            Hit hit;
            if (!FindHit(middle + moved, direction, 100.0, hit))
                continue;
            ++hits;
            if (hit.IsBehind)
            {
                ++backs;
                if (hit.Distance < back)
                    back = hit.Distance, toBack = direction;
            }
            else if (hit.Distance < front)
                front = hit.Distance, toFront = direction;
        }
        hasWork = min(front, back) < 2.0 * apart;
        // In a narrow gap, such as between a coat and the wall behind it, it only knows how dark it is in there.
        isCramped = front < 0.5 * room;
        isInside = backs * 4 > 64;
        if (isInside)
            moved += toBack * (back + room);
        else if (front < room)
            moved -= toFront * (room - front);
        else
            break;
        if (max(max(abs(moved.x), abs(moved.y)), abs(moved.z)) > 0.45 * apart)
        {
            // It can't get out of there.
            if (!isInside)
                moved = clamp(moved, vec3(-0.45 * apart), vec3(0.45 * apart));
            break;
        }
        isInside = false;
    }
    o_Place = vec4(moved / apart, isInside || isCramped || !hasWork ? 0.0 : 1.0);
}
)";

    // Each pixel is one ray of one point: the light that comes from there, and how far away that is. Below 0, it is the back of something.
    constexpr const char* BounceRaysFragment = PIL_BOUNCE_HEAD PIL_BOUNCE_WORK R"(
PIL_PUSH_CONSTANTS Turn { ivec4 u_Turn; }; // 1 if it is only the turn of new points

layout(location = 0) out vec4 o_Light;

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    int rays = int(u_Work.z), box = pixel.x / rays, number = pixel.x % rays;
    ivec3 slot = ivec3(pixel.y % Points.x, pixel.y / Points.x % Points.y, pixel.y / (Points.x * Points.y));
    if (IsNew(box, slot) != (u_Turn.x == 1))
        discard;
    vec4 info = texelFetch(u_BouncePlaces, GetTile(box, slot), 0);
    if (info.w == 0.0)
    {
        o_Light = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    vec3 from = (vec3(GetPoint(box, slot)) + info.xyz) * u_BounceBoxes[box].w, direction = u_Ways[number].xyz;
    Hit hit;
    if (!FindHit(from, direction, u_Work.w, hit))
        o_Light = vec4(AddFog(GetSky(direction), from, direction, 10000.0), 10000.0);
    else if (hit.IsBehind)
        o_Light = vec4(0.0, 0.0, 0.0, -hit.Distance);
    else
        o_Light = vec4(AddFog(GetLight(hit, direction, GetChance(uvec2(pixel))), from, direction, hit.Distance), hit.Distance);
}
)";

    // Adds up the rays of a point. The first is the light for a surface that faces each way, and the second how far the point can see.
#define PIL_BOUNCE_SUM "#version 450 core\n" PIL_BOUNCE_BOXES R"(
PIL_UNIFORM_BUFFER(1, 0) Work
{
    uvec4 u_Unused;
    uvec4 u_New[4];
    vec4 u_Work;
    vec4 u_Ways[512];
};
PIL_TEXTURE(1, 1) sampler2D u_Rays;
PIL_TEXTURE(1, 2) sampler2D u_BouncePlaces;
PIL_TEXTURE(1, 3) sampler2D u_Near; // What BounceNearFragment has found

layout(location = 0) out vec4 o_Sum;

const int NearRows = 24;

// Around each small picture, there is one more row of pixels. They are the same as those that come next on the crystal, so that
// a place between two pixels gets a bit of both.
vec3 GetWay(ivec2 inside, int size)
{
    vec2 place = (vec2(inside) - 0.5) / float(size - 2) * 2.0 - 1.0;
    if (abs(place.x) > 1.0)
        place = vec2(sign(place.x) * 2.0 - place.x, -place.y);
    if (abs(place.y) > 1.0)
        place = vec2(-place.x, sign(place.y) * 2.0 - place.y);
    return Fold(place);
}
)"
    constexpr const char* BounceLightFragment = PIL_BOUNCE_SUM R"(
void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    int box, rays = int(u_Work.z);
    ivec3 slot = GetSlot(pixel / LightSize, box);
    o_Sum = vec4(0.0);
    if (texelFetch(u_BouncePlaces, pixel / LightSize, 0).w == 0.0) // It sleeps.
        return;
    vec3 way = GetWay(pixel % LightSize, LightSize), sum = vec3(0.0);
    float total = 0.0;
    for (int i = 0; i < rays; ++i)
    {
        float weight = dot(way, u_Ways[i].xyz);
        if (weight <= 0.0)
            continue;
        vec4 ray = texelFetch(u_Rays, ivec2(box * rays + i, GetRow(slot)), 0);
        if (ray.w < 0.0)
            continue;
        sum += ray.rgb * weight;
        total += weight;
    }
    o_Sum = vec4(sum / max(total, 1e-3), 1.0);
}
)";
    constexpr const char* BounceDistancesFragment = PIL_BOUNCE_SUM R"(
void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    int box, rays = int(u_Work.z);
    ivec3 slot = GetSlot(pixel / DistanceSize, box);
    o_Sum = vec4(0.0);
    if (texelFetch(u_BouncePlaces, pixel / DistanceSize, 0).w == 0.0)
        return;
    ivec2 inside = pixel % DistanceSize;
    float most = 2.6 * u_BounceBoxes[box].w;
    for (int i = 0; i < NearRows; ++i)
    {
        vec4 two = texelFetch(u_Near, ivec2(inside.x + DistanceSize * inside.y, i), 0);
        if (two.y == 0.0)
            break;
        vec2 distances = vec2(texelFetch(u_Rays, ivec2(box * rays + int(two.x), GetRow(slot)), 0).w, texelFetch(u_Rays, ivec2(box * rays + int(two.z), GetRow(slot)), 0).w);
        distances = min(mix(distances, -0.2 * distances, lessThan(distances, vec2(0.0))), most); // Behind the back of something, nobody should trust it.
        o_Sum.x += dot(distances, two.yw);
        o_Sum.y += dot(distances * distances, two.yw);
    }
}
)";

    // Which rays go nearly the same way as each pixel of a small picture of distances, and how much each counts there. It stays the same
    // for all points and all pictures. A column for each pixel, and two rays in each row: their numbers and their shares
    constexpr const char* BounceNearFragment = PIL_BOUNCE_SUM R"(
void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec3 way = GetWay(ivec2(pixel.x % DistanceSize, pixel.x / DistanceSize), DistanceSize);
    float total = 0.0;
    int found = 0;
    o_Sum = vec4(0.0);
    for (int i = 0; i < int(u_Work.z); ++i)
    {
        float weight = dot(way, u_Ways[i].xyz);
        if (weight < 0.88)
            continue;
        weight = pow(weight, 50.0);
        total += weight;
        if (found == pixel.y * 2)
            o_Sum.xy = vec2(float(i), weight);
        else if (found == pixel.y * 2 + 1)
            o_Sum.zw = vec2(float(i), weight);
        ++found;
    }
    o_Sum.yw /= max(total, 1e-6);
}
)";

    // ========================================================================
    // Reflections - Used by ReflectionPainter
    // ========================================================================

    // First, a picture of all smooth surfaces: which way they face, with all bumps, and how rough they are.
#define PIL_MIRROR_SURFACE PIL_MESH_BLOCKS PIL_FOLD R"(
layout(location = 0) in vec2 v_TexCoord;
layout(location = 1) in vec3 v_Position;
layout(location = 2) in vec3 v_Normal;

PIL_TEXTURE(1, 0) sampler2D u_BaseColorTexture;
PIL_TEXTURE(1, 1) sampler2D u_MetallicRoughnessTexture;
PIL_TEXTURE(1, 2) sampler2D u_NormalTexture;

layout(location = 0) out vec4 o_Surface; // The normal, unfolded; the roughness, or below 0 if it mirrors nothing; and how far away it is
)" PIL_BUMPS PIL_WET R"(
#ifdef CUTOUT
)" PIL_CUT_OUT R"(
#endif

void main()
{
#ifdef CUTOUT
    CutOut(texture(u_BaseColorTexture, v_TexCoord).a * u_BaseColor.a);
#endif
    int flags = int(u_Surface.w);
    vec3 toCamera = normalize(u_Camera.xyz - v_Position * u_Camera.w), flatNormal = normalize(v_Normal);
    if ((flags & 2) != 0 && dot(flatNormal, toCamera) < 0.0)
        flatNormal = -flatNormal;
    vec3 normal = u_Surface.z > 0.0 ? ApplyNormalMap(flatNormal, vec2(0.0)) : flatNormal;
    vec2 surface = texture(u_MetallicRoughnessTexture, v_TexCoord).bg * u_Surface.xy;
    float roughness = clamp(surface.y, 0.0, 1.0);
    vec3 color = vec3(0.0);
    MakeWet(flatNormal, surface.x, color, roughness, normal);
    roughness = CalmDown(roughness, normal);
    float distance = clamp(dot(u_Forward, vec4(v_Position, 1.0)), -60000.0, 60000.0);
    o_Surface = vec4(0.0, 0.0, -1.0, distance);
    if ((flags & 1) != 0 || roughness > u_Corners.w)
        return;
    // A bump may lean so far that it would mirror what is behind the surface. In reality, another bump is in front of that.
    vec3 way = reflect(-toCamera, normal);
    float up = dot(way, flatNormal);
    if (up < 0.01)
        normal = normalize(normalize(way + flatNormal * (0.01 - up)) + toCamera);
    o_Surface = vec4(Unfold(normal), roughness, distance);
}
)"
    constexpr const char* MirrorSurfaceFragment = "#version 450 core\n" PIL_MIRROR_SURFACE;
    constexpr const char* MirrorSurfaceCutoutFragment = "#version 450 core\n#define CUTOUT\n" PIL_MIRROR_SURFACE;

    // The first six are those of the sky.
#define PIL_MIRROR_CONSTANTS R"(
PIL_PUSH_CONSTANTS Mirror
{
    vec4 u_Zenith, u_Horizon, u_Ground;
    vec4 u_Right, u_Up, u_Ahead; // From the middle of the picture to its sides, and into it
    vec4 u_Lens;   // How to get from depth to distance; how many pixels an angle of 1 is; and 1 if there is a sky, 2 more if
                   // there is glass, 4 more if the sun has shadows, and 8 more if there is a picture of bulbs
    vec4 u_Mirror; // How rough a surface may be, how far rays go, how much they are spread, and the number of this step
};

float ToDistance(float depth) { return u_Ahead.w > 0.0 ? u_Lens.y / (depth + u_Lens.x) : (depth + u_Lens.x) * u_Lens.y; }
// Where it is, counted from the camera. The place in the picture goes from -1 to 1.
vec3 GetPlace(vec2 place, float distance)
{
    vec3 side = u_Right.xyz * place.x + u_Up.xyz * place.y;
    return u_Ahead.w > 0.0 ? (u_Ahead.xyz + side) * distance : u_Ahead.xyz * distance + side;
}
)"

    constexpr const char* MirrorVertex = R"(#version 450 core
layout(location = 0) in vec2 a_Position;
layout(location = 0) out vec2 v_Place;

void main()
{
    v_Place = a_Position;
    gl_Position = vec4(a_Position, 0.0, 1.0);
}
)";

    // Glass is only drawn where nothing solid is in front of it. This puts the depth of all that into its picture.
    constexpr const char* MirrorDepthFragment = R"(#version 450 core
PIL_TEXTURE(0, 0) sampler2D u_Depth;
layout(location = 0) out vec4 o_Surface;

void main()
{
    o_Surface = vec4(0.0, 0.0, -1.0, 0.0);
    gl_FragDepth = texelFetch(u_Depth, ivec2(gl_FragCoord.xy), 0).r;
}
)";

    // What comes along a ray from a mirror
#define PIL_MIRROR_HEAD "#version 460 core\n#extension GL_EXT_ray_query : require\n#extension GL_EXT_buffer_reference : require\n#define MIRROR_WORK\n"
#define PIL_MIRROR_WORK PIL_BOUNCE_WORK PIL_MIRROR_CONSTANTS PIL_SKY_LIGHT R"(
PIL_TEXTURE(0, 4) sampler2DShadow u_LampShadowMap;
PIL_UNIFORM_BUFFER(0, 6) LampShadows
{
    uvec4 u_Nothing;
    vec4 u_LampShadowInfo;
    vec4 u_LampShadows[6 * 128];
};
)" PIL_LAMP_MAPS R"(
PIL_TEXTURE(2, 0) sampler2D u_Surfaces;
PIL_TEXTURE(2, 1) sampler2D u_Depth;

layout(location = 0) in vec2 v_Place;
layout(location = 0) out vec4 o_Light;

vec3 ToLinear(vec3 color)
{
    return mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)), greaterThan(color, vec3(0.04045)));
}

vec3 GetNormal(Part part, int triangle, int corner)
{
    uint word = part.Corners.Data[GetIndex(part, triangle, corner) * 2u];
    return (part.Flags & 4u) != 0u ? unpackSnorm4x8(word).xyz : vec3(ivec3(word << 22, word << 12, word << 2) >> 22) / 511.0;
}

vec4 ReadColor(uint number, vec4 average, vec2 spot, float detail)
{
    if (number >= 128u)
        return vec4(average.rgb * texelFetch(u_Averages, ivec2(int(average.w), 0), 0).rgb, 1.0);
    vec2 size = vec2(textureSize(u_RayTextures[PIL_NONUNIFORM(number)], 0));
    vec4 texel = textureLod(u_RayTextures[PIL_NONUNIFORM(number)], spot, 0.5 * log2(max(detail * size.x * size.y, 1.0)));
    return vec4(average.rgb * ToLinear(texel.rgb), texel.a);
}

// What a mirror shows of the first thing along this way, with its texture. Wide is how large a pixel is at the start, and for each metre.
// Alpha is how much it hides of what is behind it.
bool FindSeen(vec3 from, vec3 direction, float far, vec2 wide, uint mark, out Hit hit, out float alpha)
{
    float near = 0.0;
    for (int i = 0; i < 4; ++i)
    {
        rayQueryEXT ray;
        rayQueryInitializeEXT(ray, u_Things, gl_RayFlagsNoneEXT, mark, from, near, direction, far);
        PIL_FOLLOW(ray);
        if (rayQueryGetIntersectionTypeEXT(ray, true) == gl_RayQueryCommittedIntersectionNoneEXT)
            return false;
        int triangle = rayQueryGetIntersectionPrimitiveIndexEXT(ray, true);
        Part part = u_Parts.Data[rayQueryGetIntersectionInstanceCustomIndexEXT(ray, true) + rayQueryGetIntersectionGeometryIndexEXT(ray, true)];
        hit.Distance = rayQueryGetIntersectionTEXT(ray, true);
        if ((part.Flags & 2u) == 0u && !rayQueryGetIntersectionFrontFaceEXT(ray, true))
        {
            near = hit.Distance * 1.0001 + 1e-4; // Nobody sees the back of something that has none.
            continue;
        }
        mat4x3 toWorld = rayQueryGetIntersectionObjectToWorldEXT(ray, true);
        vec3 a = GetPosition(part, triangle, 0), b = GetPosition(part, triangle, 1), c = GetPosition(part, triangle, 2);
        vec3 flatNormal = cross(mat3(toWorld) * (b - a), mat3(toWorld) * (c - a));
        float size = length(flatNormal);
        flatNormal *= (dot(flatNormal, direction) > 0.0 ? -1.0 : 1.0) / max(size, 1e-20);
        vec2 inside = rayQueryGetIntersectionBarycentricsEXT(ray, true);
        vec3 parts = vec3(1.0 - inside.x - inside.y, inside);
        hit.Place = from + direction * hit.Distance;
        hit.Normal = flatNormal;
        if ((part.Flags & 1u) == 0u) // Those of a thing that bends still stand the way they did before.
        {
            vec3 normal = GetNormal(part, triangle, 0) * parts.x + GetNormal(part, triangle, 1) * parts.y + GetNormal(part, triangle, 2) * parts.z;
            normal = normal * mat3(rayQueryGetIntersectionWorldToObjectEXT(ray, true));
            hit.Normal = normalize(dot(normal, flatNormal) < 0.0 ? -normal : normal);
        }
        vec2 first = GetCorner(part, triangle, 0), second = GetCorner(part, triangle, 1), third = GetCorner(part, triangle, 2);
        vec2 spot = (first * parts.x + second * parts.y + third * parts.z) * part.TexCoord.xy + part.TexCoord.zw;
        // How much of the texture one pixel covers here
        vec2 u = (second - first) * part.TexCoord.xy, v = (third - first) * part.TexCoord.xy;
        float across = wide.x + wide.y * hit.Distance, detail = abs(u.x * v.y - u.y * v.x) / max(size, 1e-12) * across * across / max(abs(dot(flatNormal, direction)), 0.05);
        vec4 color = ReadColor(part.ColorTexture, part.Color, spot, detail);
        hit.Color = min(color.rgb, vec3(0.95));
        alpha = mark == 4u ? color.a * part.Alpha : 1.0;
        hit.Color *= 1.0 - 0.5 * u_Wet.x * part.GetsWet * (0.4 + 0.6 * smoothstep(0.2, 0.9, hit.Normal.y));
        hit.Glow = part.Glow.rgb == vec3(0.0) ? vec3(0.0) : ReadColor(part.GlowTexture, part.Glow, spot, detail).rgb;
        hit.IsBehind = (part.Flags & 8u) != 0u; // Here it means that a lamp stands for its glow.
        return true;
    }
    return false;
}

// How much of the light of a lamp arrives. Its shadow maps know, where the camera sees any of its light. Elsewhere, a ray has to find out.
float GetArriving(int lamp, vec3 place, vec3 normal, vec3 direction, float distance)
{
    vec4 info = u_WorkLamps[lamp * 5 + 3];
    if (info.x < 0.0)
        return 1.0;
    int map = int(info.y);
    if (map >= 0)
    {
        vec3 from = -direction * distance, size = abs(from);
        float kind = u_LampShadows[map * 6 + 5].x;
        int axis = size.x >= max(size.y, size.z) ? 0 : size.y >= size.z ? 1 : 2;
        int face = kind == 0.0 ? 0 : kind == 1.0 ? axis * 2 + (from[axis] < 0.0 ? 1 : 0) :
                   dot(from, cross(u_LampShadows[map * 6 + 1].xyz, u_LampShadows[map * 6].xyz)) < 0.0 ? 1 : 0;
        if ((int(info.z) >> face & 1) != 0)
            return QuickShadow(map, from, normal);
    }
    return Arrives(lamp, place, direction, distance) ? 1.0 : 0.0;
}

// How much of the glow of a lamp its own highlight shows in something rough. That is only where its beam goes, and not beyond its
// range. Everywhere else, one still sees the bulb.
float GetCovered(int lamp, vec3 mirror)
{
    vec3 way = u_WorkLamps[lamp * 5].xyz - mirror, color = u_WorkLamps[lamp * 5 + 1].rgb, toLamp;
    float far;
    vec3 one = GetLamp(lamp, mirror, normalize(way), toLamp, far);
    return clamp(max(one.r, max(one.g, one.b)) * (dot(way, way) + u_WorkLamps[lamp * 5 + 2].w) / max(max(color.r, max(color.g, color.b)), 1e-6), 0.0, 1.0);
}

// Rays find large glowing things, such as a lit ceiling, and what they find gets blurred. But a rough street mirrors a bulb over many
// metres, and hardly any of the rays from there would hit it. For those, MirrorBulbsFragment works it out: 1 if it is that small.
float GetSmallness(int lamp, float distance, float roughness)
{
    float radius = u_WorkLamps[lamp * 5 + 4].w;
    return radius > 0.0 ? 1.0 - smoothstep(0.4, 1.6, radius / (max(distance, 0.01) * max(roughness * roughness, 0.001))) : 0.0;
}

// Which part of the glow of a lamp a ray shows. IsBulb: rough surfaces next to this one mustn't take it for their own.
float GetGlowShare(Hit hit, vec3 mirror, float roughness, out bool isBulb)
{
    float nearest = 1.0;
    int closest = -1;
    for (int lamp = 0; lamp < int(u_Work.x); ++lamp)
    {
        float apart = distance(u_WorkLamps[lamp * 5].xyz, hit.Place);
        if (u_WorkLamps[lamp * 5].w < 0.0 || apart > nearest)
            continue;
        nearest = apart;
        closest = lamp;
    }
    float far = distance(hit.Place, mirror), rough = 1.0 - smoothstep(0.2, 0.4, roughness); // On dull things, that would only be a stain.
    isBulb = closest >= 0 && GetSmallness(closest, far, 0.3) > 0.5;
    if (closest >= 0)
        rough *= (1.0 - GetCovered(closest, mirror)) * (1.0 - GetSmallness(closest, far, roughness));
    return mix(1.0, rough, smoothstep(0.05, 0.15, roughness));
}

// The light that comes from there. The way goes on from the mirror, which is so far away from the camera, and so rough.
vec3 GetSeenLight(Hit hit, vec3 direction, float distance, float roughness, out bool isBulb)
{
    isBulb = false;
    vec3 light = vec3(0.0), start = hit.Place + hit.Normal * (0.002 + 0.0005 * (distance + hit.Distance)), toLamp, unused;
    float facing = dot(hit.Normal, u_ToLight.xyz), far, left;
    if (facing > 0.0 && dot(u_LightColor.rgb, vec3(1.0)) > 0.0 && ((int(u_Lens.w) & 4) == 0 || FindThing(start, 0.0, u_ToLight.xyz, u_Work.w, true) >= u_Work.w))
        light += u_LightColor.rgb * facing;
    for (int lamp = 0; lamp < int(u_Work.x); ++lamp)
    {
        vec3 one = GetLamp(lamp, start, hit.Normal, toLamp, far);
        if (max(one.r, max(one.g, one.b)) * u_LightColor.w > 0.0005) // Less than that, nobody sees.
            light += one * GetArriving(lamp, start, hit.Normal, toLamp, far);
    }
    vec3 around = GetBounced(start, hit.Normal, -direction, hit.Normal, hit.Normal, unused, left);
    around += u_AmbientColor.rgb * ((0.75 + 0.25 * hit.Normal.y) * (u_BounceInfo.x > 0.0 ? max(left, u_BounceInfo.z) : 1.0));
    // A smooth mirror shows the lamp itself. On rough ones, its highlight does that.
    vec3 glow = hit.Glow * (hit.IsBehind && hit.Glow != vec3(0.0) ? GetGlowShare(hit, hit.Place - direction * hit.Distance, roughness, isBulb) : 1.0);
    return hit.Color * (light + around) + 0.016 * around + glow; // Even dull things mirror a little.
}

// The light in the air on the way from a mirror to what it shows, as in BeamLampFragment, only with fewer looks. The first of them
// is so far on its way to the second.
vec3 GetLightOnTheWay(vec3 from, vec3 way, float far, float first)
{
    vec3 all = vec3(0.0);
    if (u_Dusty.x <= 0.0)
        return all;
    far = min(far - 0.04, u_Dusty.w);
    for (int lamp = 0; lamp < int(u_Work.x); ++lamp)
    {
        vec4 place = u_WorkLamps[lamp * 5], color = u_WorkLamps[lamp * 5 + 1], beam = u_WorkLamps[lamp * 5 + 2];
        vec3 toLamp = place.xyz - from;
        float closest = dot(toLamp, way), aside = max(dot(toLamp, toLamp) - closest * closest, 0.0), inside = 1.0 / max(place.w, 1e-8) - aside;
        float strength = u_WorkLamps[lamp * 5 + 3].w;
        if (place.w < 0.0 || inside <= 0.0 || strength <= 0.0)
            continue;
        inside = sqrt(inside);
        float near = max(0.0, closest - inside), end = min(far, closest + inside);
        if (near >= end)
            continue;
        float apart = sqrt(aside + max(beam.w, 1e-4)), start = atan((near - closest) / apart), wide = (atan((end - closest) / apart) - start) / 4.0, sum = 0.0;
        for (int i = 0; i < 4; ++i)
        {
            float distance = closest + apart * tan(start + (float(i) + first) * wide);
            vec3 at = from + way * distance, beyond = at - place.xyz;
            float squared = dot(beyond, beyond), away = sqrt(max(squared, 1e-8));
            float window = clamp(1.0 - squared * squared * place.w * place.w, 0.0, 1.0), light = window * clamp(dot(beyond / away, beam.xyz) + color.w, 0.0, 1.0);
            if (light <= 0.0)
                continue;
            float thick = u_Dusty.y, straight = -dot(beyond, way) / away, g = u_Dusty.z;
            if (u_Fog.w > 0.0 && distance > u_FogShape.z)
                thick += u_Fog.w * exp(min(-u_FogShape.y * (at.y - u_FogShape.x), 60.0));
            light *= light * thick * (0.35 + 0.65 * (1.0 - g * g) / pow(max(1.0 + g * g - 2.0 * g * straight, 1e-4), 1.5));
            sum += light * GetArriving(lamp, at, vec3(0.0), -beyond / away, away) * (u_Fog.w > 0.0 ? 1.0 - FogShare(from, way, distance) : 1.0);
        }
        all += color.rgb * (0.25 * u_Dusty.x * strength * sum * wide / apart);
    }
    return all;
}
)"

    // Then each pixel of them sends one ray to where it mirrors, as if all were perfect mirrors. So there is no grain. The light that
    // comes from there, and how far the ray went. -1: there is no mirror. Below that, it is 2 more and there is a bulb.
    constexpr const char* MirrorRaysFragment = PIL_MIRROR_HEAD PIL_MIRROR_WORK R"(
// What one sees there: the first solid thing or the sky, and the first glass in front of that. w is how far away it is.
vec4 GetSeen(vec3 place, vec3 direction, float distance, float roughness, vec2 wide, float first, inout bool hasBulb)
{
    bool isBulb = false;
    Hit hit;
    float alpha;
    vec4 seen;
    if (FindSeen(place, direction, u_Mirror.y, wide, 2u, hit, alpha))
        seen = vec4(AddFog(GetSeenLight(hit, direction, distance, roughness, isBulb), place, direction, hit.Distance), hit.Distance);
    else
        seen = vec4((int(u_Lens.w) & 1) != 0 ? GetSkyLight(direction, false) : AddFog(GetSky(direction), place, direction, 10000.0), 10000.0);
    if ((int(u_Lens.w) & 2) != 0 && FindSeen(place, direction, min(seen.a, u_Mirror.y), wide, 4u, hit, alpha))
    {
        bool isGlowing;
        seen.rgb = mix(seen.rgb, AddFog(GetSeenLight(hit, direction, distance, roughness, isGlowing), place, direction, hit.Distance), alpha);
        seen.a = mix(seen.a, hit.Distance, alpha);
        isBulb = isBulb || isGlowing;
    }
    hasBulb = hasBulb || isBulb;
    if (roughness < 0.07) // Mirrors, windows and puddles. In a polished floor, nobody sees it.
        seen.rgb += GetLightOnTheWay(place, direction, seen.a, first) * (1.0 - smoothstep(0.05, 0.07, roughness));
    return vec4(min(seen.rgb, vec3(1000.0)), seen.a);
}

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 surface = texelFetch(u_Surfaces, pixel, 0);
    vec2 step = vec2(dFdx(v_Place.x), dFdy(v_Place.y));
    o_Light = vec4(0.0, 0.0, 0.0, -1.0);
    if (surface.z < 0.0)
        return;
    float distance = ToDistance(texelFetch(u_Depth, pixel, 0).r);
    vec3 eye = u_Camera.xyz;
    if (u_Ahead.w == 0.0) // Without perspective, the scene doesn't know the place of the camera, but this one is in its middle.
        eye = -(u_Right.xyz * u_ViewProjection[3][0] + u_Up.xyz * u_ViewProjection[3][1] + u_Forward.xyz * u_Forward.w);
    vec3 way = GetPlace(v_Place, distance), normal = Fold(surface.xy);
    vec3 lift = normal * (0.001 + 0.0005 * distance);

    // A rough surface sees a wider spot. A coarser picture of the texture is right for it.
    vec2 wide = vec2(distance / u_Lens.z, 1.0 / u_Lens.z + 0.5 * surface.z * surface.z);
    bool hasBulb = false;
    ivec2 cell = pixel & 3;
    int both = cell.x ^ cell.y; // 16 neighbours look at 16 places on their way.
    float first = (float((both & 1) * 8 + (cell.y & 1) * 4 + (both & 2) + (cell.y >> 1)) + 0.5) / 16.0;
    if (surface.z > 0.035)
    {
        o_Light = GetSeen(eye + way + lift, reflect(u_Ahead.w > 0.0 ? normalize(way) : u_Ahead.xyz, normal), distance, surface.z, wide, first, hasBulb);
        if (hasBulb)
            o_Light.a = -2.0 - o_Light.a;
        return;
    }
    // In a perfect mirror, one would see the steps of all edges. So each pixel looks four times, at places that are a bit apart.
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 4; ++i)
    {
        vec2 place = v_Place + step * (vec2(i & 1, i >> 1) * 0.5 - 0.25 + vec2(i >> 1, 1 - (i & 1)) * 0.25 - 0.125);
        vec3 look = u_Ahead.w > 0.0 ? normalize(GetPlace(place, 1.0)) : u_Ahead.xyz, side = GetPlace(place, distance);
        // Where that meets the mirror
        side += look * (dot(way - side, normal) / min(dot(look, normal), -0.02));
        sum += GetSeen(eye + side + lift, reflect(look, normal), distance, surface.z, wide * vec2(0.5, 1.0), fract(first + float(i) * 0.25), hasBulb);
    }
    o_Light = sum * 0.25;
    if (hasBulb)
        o_Light.a = -2.0 - o_Light.a;
}
)";

    // Then, how rough surfaces mirror bulbs: as a long streak on a wet street. It is worked out for each lamp, and a ray finds out
    // whether one would see it from there. So the streak doesn't depend on what the pixels around have found.
    constexpr const char* MirrorBulbsFragment = PIL_MIRROR_HEAD PIL_MIRROR_WORK R"(
void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 surface = texelFetch(u_Surfaces, pixel, 0);
    o_Light = vec4(0.0);
    float share = smoothstep(0.05, 0.15, surface.z);
    vec3 normal = Fold(surface.xy);
    // A puddle shows the bulb itself. But water is never quite still, and the rough ground below it shines as well. So there is a
    // weaker streak around the bulb, too.
    float water = 0.28 * u_Wet.x * (1.0 - share) * smoothstep(0.9, 0.98, normal.y);
    if (surface.z < 0.0 || share + water <= 0.0)
        return;
    float rough = mix(0.2, surface.z, share);
    float distance = ToDistance(texelFetch(u_Depth, pixel, 0).r);
    vec3 eye = u_Camera.xyz;
    if (u_Ahead.w == 0.0)
        eye = -(u_Right.xyz * u_ViewProjection[3][0] + u_Up.xyz * u_ViewProjection[3][1] + u_Forward.xyz * u_Forward.w);
    vec3 way = GetPlace(v_Place, distance), place = eye + way + normal * (0.001 + 0.0005 * distance);
    vec3 toEye = -(u_Ahead.w > 0.0 ? normalize(way) : u_Ahead.xyz);
    for (int lamp = 0; lamp < int(u_Work.x); ++lamp)
    {
        vec4 bulb = u_WorkLamps[lamp * 5 + 4];
        vec3 toLamp = bulb.xyz - place;
        float squared = dot(toLamp, toLamp), size2 = bulb.w * bulb.w;
        if (bulb.w <= 0.0 || squared > u_Mirror.y * u_Mirror.y || dot(toLamp, normal) <= 0.0)
            continue;
        float far = sqrt(squared);
        toLamp /= far;
        // How much of the bundle of ways that a rough surface mirrors ends at the bulb (GGX)
        vec3 middle = normalize(toLamp + toEye);
        float wide = min(rough * rough * u_Mirror.z + 0.5 * bulb.w / far, 1.0), up = dot(normal, middle), bend = up * up * (wide * wide - 1.0) + 1.0;
        float part = min(size2 * wide * wide / (4.0 * max(dot(toEye, middle), 0.02) * squared * bend * bend), 1.0);
        vec3 color = u_WorkLamps[lamp * 5 + 1].rgb;
        // A bulb glows about as much as its lamp shines. Very little of that, nobody sees, and most pixels are done here.
        float visible = smoothstep(0.01, 0.04, part * max(color.r, max(color.g, color.b)) / size2 * u_LightColor.w);
        if (visible <= 0.0)
            continue;
        part *= visible * (share * GetSmallness(lamp, far, rough) * (1.0 - GetCovered(lamp, place)) + water);
        Hit hit;
        float alpha;
        if (part <= 1e-7 || !FindSeen(place, toLamp, far + bulb.w, vec2(0.1), 2u, hit, alpha) || !hit.IsBehind || far - hit.Distance > 2.0 * bulb.w)
            continue;
        o_Light.rgb += hit.Glow * (part * (u_Fog.w > 0.0 ? 1.0 - FogShare(place, toLamp, far) : 1.0));
    }
    o_Light.rgb = min(o_Light.rgb, vec3(1000.0));
}
)";

    // Smaller and smaller pictures of that. w is how much of a pixel is a mirror.
    constexpr const char* MirrorShrinkFragment = "#version 450 core\n" PIL_MIRROR_CONSTANTS R"(
PIL_TEXTURE(0, 0) sampler2D u_Larger;
layout(location = 0) out vec4 o_Light;

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy) * 2, last = textureSize(u_Larger, 0) - 1;
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 4; ++i)
    {
        vec4 one = texelFetch(u_Larger, min(pixel + ivec2(i & 1, i >> 1), last), 0);
        sum += u_Mirror.w > 0.0 ? one : one.a < 0.0 ? vec4(0.0) : vec4(one.rgb, 1.0);
    }
    o_Light = sum * 0.25;
}
)";

    // A rough surface mirrors a whole bundle of ways. What it sees is what pixels around it have found out, over an area that grows with
    // the roughness and with how far away the mirrored thing is. So the foot of a chair stays sharp where it touches the floor. This
    // is McGuire's idea ("Ray-Traced Irradiance Fields", GTC 2019). On a floor, that area is higher than wide.
    constexpr const char* MirrorSpreadFragment = "#version 450 core\n" PIL_MIRROR_CONSTANTS PIL_FOLD R"(
PIL_TEXTURE(0, 0) sampler2D u_Surfaces;
PIL_TEXTURE(0, 1) sampler2D u_Light;
PIL_TEXTURE(0, 2) sampler2D u_Half;
PIL_TEXTURE(0, 3) sampler2D u_Quarter;
PIL_TEXTURE(0, 4) sampler2D u_Eighth;
PIL_TEXTURE(0, 5) sampler2D u_Sixteenth;
PIL_TEXTURE(0, 6) sampler2D u_ThirtySecond;
PIL_TEXTURE(0, 7) sampler2D u_Bulbs;

layout(location = 0) in vec2 v_Place;
layout(location = 0) out vec4 o_Light;

vec4 ReadLevel(int level, vec2 spot)
{
    return level == 1 ? textureLod(u_Half, spot, 0.0) : level == 2 ? textureLod(u_Quarter, spot, 0.0) : level == 3 ? textureLod(u_Eighth, spot, 0.0) :
           level == 4 ? textureLod(u_Sixteenth, spot, 0.0) : textureLod(u_ThirtySecond, spot, 0.0);
}

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy), last = textureSize(u_Light, 0) - 1;
    vec2 step = vec2(dFdx(v_Place.x), dFdy(v_Place.y)); // To the next pixel. The rows of a picture can go up or down.
    vec4 surface = texelFetch(u_Surfaces, pixel, 0), mine = texelFetch(u_Light, pixel, 0);
    mine.a = mine.a < -1.5 ? -2.0 - mine.a : mine.a;
    o_Light = vec4(0.0);
    if (surface.z < 0.0)
        return;
    float distance = surface.w;
    vec3 bulbs = u_Lens.w >= 8.0 ? texelFetch(u_Bulbs, pixel, 0).rgb : vec3(0.0);
    o_Light = vec4(mine.rgb + bulbs, distance);

    // How wide the bundle is: half of the light stays within this angle.
    float angle = 2.0 * surface.z * surface.z * u_Mirror.z;
    float far = u_Ahead.w > 0.0 ? mine.a / (abs(distance) + mine.a) : mine.a;
    float radius = min(u_Lens.z * angle * far * 1.5, 0.25 * float(last.y));
    if (radius < 0.4)
        return;

    vec3 place = GetPlace(v_Place, distance), normal = Fold(surface.xy), look = u_Ahead.w > 0.0 ? normalize(place) : u_Ahead.xyz;
    // The bundle is as high as that, but narrow where one looks along the surface.
    vec3 away = normal - look * dot(normal, look);
    vec2 along = vec2(dot(away, u_Right.xyz) / dot(u_Right.xyz, u_Right.xyz), dot(away, u_Up.xyz) / dot(u_Up.xyz, u_Up.xyz)) / step;
    along = length(along) > 1e-6 ? normalize(along) : vec2(0.0, 1.0);
    float narrow = max(abs(dot(normal, look)), 0.08);
    vec2 aside = vec2(-along.y, along.x) * narrow;

    // Each look covers a spot of its own. Larger spots come from smaller pictures.
    int level = int(clamp(log2(max(radius * max(0.42 * sqrt(narrow), 0.2), 1.0)) + 0.5, 0.0, 5.0)), count = radius < 4.0 ? 8 : 16;
    vec4 sum = vec4(0.0);
    for (int i = 0; i < count; ++i)
    {
        float out01 = sqrt((float(i) + 0.5) / float(count)), turn = 2.3999632 * float(i);
        vec2 at = gl_FragCoord.xy + (along * cos(turn) + aside * sin(turn)) * (out01 * radius);
        ivec2 other = clamp(ivec2(at), ivec2(0), last);
        vec4 there = texelFetch(u_Surfaces, other, 0);
        if (there.z < 0.0 || any(notEqual(ivec2(floor(at)), other)))
            continue;
        // Only the same surface knows the same.
        vec4 light = texelFetch(u_Light, other, 0);
        if (light.a < -1.5)
        {
            if (surface.z > 0.1)
                continue; // A bulb, in a puddle. This surface isn't as smooth, and has a streak of its own (MirrorBulbsFragment).
            light.a = -2.0 - light.a;
        }
        vec3 way = GetPlace(v_Place + (vec2(other - pixel)) * step, there.w) - place;
        float off = abs(dot(way, normal)) / (0.01 * abs(distance) + 0.15 * length(way) + 1e-4);
        float weight = max(1.0 - off, 0.0) * smoothstep(0.7, 0.95, dot(Fold(there.xy), normal));
        // The bundle is narrower where it meets something closer.
        float reach = clamp((u_Ahead.w > 0.0 ? light.a / (abs(there.w) + light.a) : light.a) / max(far, 1e-6), 0.05, 1.0);
        float outside = out01 / reach;
        weight *= exp(-1.5 * outside * outside);
        sum += (level == 0 ? vec4(light.rgb, 1.0) : ReadLevel(level, at / vec2(last + 1))) * weight;
    }
    if (sum.a > 1e-3)
        o_Light.rgb = mix(mine.rgb, sum.rgb / sum.a, clamp(radius - 0.4, 0.0, 1.0)) + bulbs;
}
)";

    // ========================================================================
    // How light gets to where it is (see LightXray). All positions in the images are counted from the camera.
    // ========================================================================

#define PIL_XRAY_FIELDS R"( Xray
{
    vec4 u_XrayRays; // How many each lamp sends, how often they bounce, how many lamps send some, and how far apart those of the sun are
    vec4 u_XrayLook; // The size of the picture in pixels, the time, and how much light the camera takes in
    vec4 u_XrayEye;  // Where the camera is, and which box of points one sees (below 0 for all)
    vec4 u_XraySpot; // Where the way to the spot starts, and 1 if there is one
    vec4 u_XrayWay;  // Its direction, and which of the lamps below the camera looks at
    uvec4 u_XrayLamps[32]; // Which lamps have a place, the closest first
};
const int SunRays = 256, PathEnds = 6; // The first rays are those of the sun. The ends of all parts of a way, with its start
)"

    // Follows light on its way. Each row is one ray. Each end has two pixels: where it is and how far the light has come (below 0:
    // there is none), and the light that gets there and 1 if it flies on into the air.
    constexpr const char* XrayPathsFragment = PIL_BOUNCE_HEAD PIL_BOUNCE_WORK "PIL_UNIFORM_BUFFER(2, 0)" PIL_XRAY_FIELDS R"(
layout(location = 0) out vec4 o_Part;

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    int number = pixel.y, rays = int(u_XrayRays.x), end = pixel.x / 2;
    bool isPlace = (pixel.x & 1) == 0;
    vec3 eye = u_XrayEye.xyz, from, way, light;
    float far = u_Work.w;
    uint seed;
    o_Part = vec4(0.0, 0.0, 0.0, -1.0);
    if (end > int(u_XrayRays.y) + 1)
        return;
    if (number < SunRays)
    {
        // They stand in a grid that doesn't move with the camera. Only those count that one can see where they land.
        light = u_LightColor.rgb;
        if (dot(light, vec3(1.0)) <= 0.0)
            return;
        vec3 sun = u_ToLight.xyz, side = normalize(abs(sun.y) < 0.9 ? cross(sun, vec3(0.0, 1.0, 0.0)) : cross(sun, vec3(1.0, 0.0, 0.0))), up = cross(side, sun);
        vec3 middle = eye + u_Forward.xyz * (6.0 * u_XrayRays.w);
        ivec2 cell = ivec2(round(vec2(dot(middle, side), dot(middle, up)) / u_XrayRays.w)) + ivec2(number % 16, number / 16) - 8;
        seed = uint(cell.x * 7919 + cell.y * 104729);
        vec2 beside = vec2(cell) + 0.8 * vec2(GetChance(uvec2(seed, 1u)), GetChance(uvec2(seed, 2u)));
        from = (side * beside.x + up * beside.y) * u_XrayRays.w + sun * (dot(eye, sun) + 100.0);
        way = -sun;
        Hit hit;
        if (!FindHit(from, way, far, hit))
            return;
        vec3 toEye = eye - hit.Place;
        float distance = length(toEye);
        if (FindThing(hit.Place + hit.Normal * 0.01, 0.0, toEye / distance, distance - 0.05, true) < distance - 0.05)
            return;
        from = hit.Place + sun * min(hit.Distance, 30.0);
    }
    else
    {
        number -= SunRays;
        int place = number / rays, ray = number % rays;
        if (place >= int(u_XrayRays.z))
            return;
        int lamp = int(u_XrayLamps[place / 4][place % 4]);
        vec4 where = u_WorkLamps[lamp * 5], color = u_WorkLamps[lamp * 5 + 1], beam = u_WorkLamps[lamp * 5 + 2];
        light = color.rgb;
        if (dot(light, vec3(1.0)) <= 0.0)
            return;
        // Evenly to all sides, or evenly inside of the beam
        float scale = length(beam.xyz), edge = scale > 0.0 ? -color.w / scale : -1.0;
        float height = mix(1.0, edge, (float(ray) + 0.5) / float(rays)), beside = sqrt(max(1.0 - height * height, 0.0)), turn = float(ray) * 2.39996323;
        vec3 axis = scale > 0.0 ? beam.xyz / scale : vec3(0.0, 1.0, 0.0), side = normalize(abs(axis.y) < 0.9 ? cross(axis, vec3(0.0, 1.0, 0.0)) : cross(axis, vec3(1.0, 0.0, 0.0)));
        way = axis * height + (side * cos(turn) + cross(axis, side) * sin(turn)) * beside;
        float start = u_WorkLamps[lamp * 5 + 3].x;
        from = where.xyz + way * (start < 0.0 ? 0.05 : start);
        far = inversesqrt(where.w);
        seed = uint(lamp * 977 + ray);
    }

    float travelled = 0.0, air = 0.0;
    for (int part = 1; part <= end; ++part)
    {
        if (air > 0.0)
            return;
        Hit hit;
        if (!FindHit(from, way, far, hit))
        {
            hit.Distance = part == 1 ? min(far, 30.0) : 2.0;
            from += way * hit.Distance;
            travelled += hit.Distance;
            air = 1.0;
            continue;
        }
        if (part > 1 && hit.IsBehind)
            return;
        from = hit.Place + hit.Normal * 0.003;
        travelled += hit.Distance;
        far = u_Work.w;
        if (part == end)
            break;
        // What is left takes the colour of the wall with it, and flies on in some direction: more likely away from the wall than along it.
        light *= hit.Color;
        float turn = 6.2831853 * GetChance(uvec2(seed, uint(part * 2 + 10))), height = 1.0 - 2.0 * GetChance(uvec2(seed, uint(part * 2 + 11)));
        way = normalize(hit.Normal * 1.001 + vec3(cos(turn), 0.0, sin(turn)) * sqrt(max(1.0 - height * height, 0.0)) + vec3(0.0, height, 0.0));
    }
    o_Part = isPlace ? vec4(from - eye, travelled) : vec4(light, air);
}
)";

    // Where one spot gets its light from. Pixel 0: its place, and 1 if there is one. 1: the way it faces. 2: the place of the measuring
    // point that matters most to it in the pictures of all, its box, and 1 if there is one. 4 to 11: the places of those that it asks,
    // and how much each counts. 12: the sun, and from 16 on all lamps: how far one can see towards it, and how strong it is, below 0
    // if something is in the way.
    constexpr const char* XraySpotFragment = PIL_BOUNCE_HEAD PIL_BOUNCE_WORK "PIL_UNIFORM_BUFFER(2, 0)" PIL_XRAY_FIELDS R"(
layout(location = 0) out vec4 o_Part;

void main()
{
    int number = int(gl_FragCoord.x);
    vec3 eye = u_XrayEye.xyz, way = u_XrayWay.xyz;
    o_Part = vec4(0.0);
    Hit hit;
    if (u_XraySpot.w == 0.0 || !FindHit(u_XraySpot.xyz, way, u_Work.w, hit))
        return;
    vec3 place = hit.Place + hit.Normal * (0.002 + 0.0005 * hit.Distance);
    if (number == 0)
        o_Part = vec4(place - eye, 1.0);
    else if (number == 1)
        o_Part = vec4(hit.Normal, 0.0);
    else if (number == 2 || (number >= 4 && number < 12))
    {
        int box = 0;
        for (; box < int(u_BounceInfo.x); ++box)
        {
            vec3 inside = place / u_BounceBoxes[box].w - u_BounceBoxes[box].xyz - 0.5, end = vec3(Points) - 2.0 - inside;
            if (min(min(min(inside.x, end.x), min(inside.y, end.y)), min(inside.z, end.z)) > 0.0)
                break;
        }
        if (box >= int(u_BounceInfo.x))
            return;
        vec3 above = GetAbove(box, place, hit.Normal, -way), point, mine = vec3(0.0);
        ivec2 tile, best = ivec2(0);
        float most = 0.0, all = 0.0, own = 0.0;
        for (int i = 0; i < 8; ++i)
        {
            float weight = GetWeight(box, i, place, hit.Normal, above, tile, point);
            all += weight;
            if (weight > most)
                most = weight, best = tile;
            if (number - 4 == i)
                own = weight, mine = point;
        }
        if (all > 0.0)
            o_Part = number == 2 ? vec4(vec2(best), float(box), 1.0) : vec4(mine - eye, own / all);
    }
    else if (number == 12 || number >= 16)
    {
        int lamp = number - 16;
        vec3 direction = u_ToLight.xyz, light = u_LightColor.rgb * max(dot(hit.Normal, direction), 0.0);
        float distance = u_Work.w, start = 0.0;
        if (number >= 16)
        {
            if (lamp >= int(u_Work.x))
                return;
            light = GetLamp(lamp, place, hit.Normal, direction, distance);
            start = u_WorkLamps[lamp * 5 + 3].x;
        }
        float strength = light.r + light.g + light.b, far = distance - max(start, 0.0);
        if (strength < 1e-4)
            return;
        float free = start < 0.0 ? far : FindThing(place, 0.0, direction, far, false);
        bool arrives = free >= far;
        o_Part = vec4(place + direction * min(arrives ? distance : free, 40.0) - eye, strength / (strength + 0.05) * (arrives ? 1.0 : -1.0));
    }
}
)";

    // Lines and balls over the finished picture
#define PIL_XRAY_DRAW "#version 450 core\n" PIL_SCENE_BLOCK PIL_BOUNCE_BOXES "PIL_UNIFORM_BUFFER(1, 0)" PIL_XRAY_FIELDS R"(
PIL_UNIFORM_BUFFER(1, 1) WorkLamps { vec4 u_WorkLamps[5 * 128]; };
PIL_UNIFORM_BUFFER(1, 2) Work
{
    uvec4 u_Unused;
    uvec4 u_New[4];
    vec4 u_Work;
    vec4 u_Ways[512];
};
PIL_TEXTURE(1, 3) sampler2D u_Paths;
PIL_TEXTURE(1, 4) sampler2D u_Spot;
PIL_TEXTURE(1, 5) sampler2D u_Rays;
PIL_TEXTURE(1, 6) sampler2D u_Light;
PIL_TEXTURE(1, 7) sampler2D u_Places;
PIL_PUSH_CONSTANTS Turn { vec4 u_Turn; }; // Which lines or balls, how well one sees them, and how much fainter most of them are

// Only the colour of light, as a screen wants it. How bright it is doesn't matter.
vec3 GetTint(vec3 light)
{
    return pow(light / max(max(light.r, max(light.g, light.b)), 1e-6), vec3(1.0 / 2.2));
}
)"

    constexpr const char* XrayLinesVertex = PIL_XRAY_DRAW R"(
layout(location = 0) out vec4 v_Color;
layout(location = 1) noperspective out float v_Across;
layout(location = 2) out float v_Along;    // In metres, the way that light goes
layout(location = 3) flat out vec2 v_Line; // Half of its width in pixels, and 1 if light runs along it, or below 0 for dashes

void main()
{
    int corner = PIL_VERTEX_INDEX % 6, line = PIL_VERTEX_INDEX / 6, kind = int(u_Turn.x);
    vec3 eye = u_XrayEye.xyz, a = vec3(0.0), b = vec3(0.0);
    vec4 color = vec4(0.0); // Without anything in w, there is no line.
    vec2 along = vec2(0.0), ends = vec2(1.0); // How well one sees both ends
    float wide = 1.6, runs = 1.0;
    if (kind == 0) // Light on its way
    {
        int part = line % (PathEnds - 1), row = line / (PathEnds - 1);
        vec4 from = texelFetch(u_Paths, ivec2(part * 2, row), 0), to = texelFetch(u_Paths, ivec2(part * 2 + 2, row), 0);
        if (from.w >= 0.0 && to.w >= 0.0)
        {
            vec4 light = texelFetch(u_Paths, ivec2(part * 2 + 3, row), 0), first = texelFetch(u_Paths, ivec2(1, row), 0);
            float left = max(light.r, max(light.g, light.b)) / max(max(first.r, max(first.g, first.b)), 1e-6);
            a = from.xyz;
            b = to.xyz;
            along = vec2(from.w, to.w);
            color = vec4(GetTint(light.rgb), pow(clamp(left, 0.0, 1.0), 0.45) * (1.0 - u_Turn.z));
            wide = part == 0 ? 2.0 : 1.6;
            ends.y = 1.0 - light.w;
        }
    }
    else if (kind == 1) // Where the spot gets its light from
    {
        vec4 spot = texelFetch(u_Spot, ivec2(0, 0), 0);
        vec3 normal = texelFetch(u_Spot, ivec2(1, 0), 0).xyz;
        if (spot.w > 0.0 && line <= 128)
        {
            vec4 lamp = texelFetch(u_Spot, ivec2(line == 128 ? 12 : 16 + line, 0), 0);
            a = lamp.xyz;
            b = spot.xyz;
            along = vec2(0.0, distance(a, b));
            float strength = abs(lamp.w);
            if (lamp.w > 0.0)
                color = vec4(GetTint(line == 128 ? u_LightColor.rgb : u_WorkLamps[line * 5 + 1].rgb), 0.4 + 0.6 * strength);
            else if (lamp.w < 0.0)
                color = vec4(1.0, 0.16, 0.1, 0.45 + 0.45 * strength), runs = -1.0;
            wide = 1.5 + 2.5 * strength;
        }
        else if (spot.w > 0.0 && line < 137)
        {
            vec4 point = texelFetch(u_Spot, ivec2(line - 129 + 4, 0), 0);
            a = point.xyz;
            b = spot.xyz;
            along = vec2(0.0, distance(a, b));
            if (point.w > 0.01)
                color = vec4(0.45, 0.9, 1.0, 0.35 + 0.65 * point.w);
            wide = 1.0 + 6.0 * point.w;
        }
        else if (spot.w > 0.0) // A ring on the surface, and the way that it faces
        {
            float size = clamp(length(spot.xyz) * 0.03, 0.03, 0.5);
            vec3 side = normalize(abs(normal.y) < 0.9 ? cross(normal, vec3(0.0, 1.0, 0.0)) : cross(normal, vec3(1.0, 0.0, 0.0))), up = cross(normal, side);
            vec2 turn = vec2(line - 137, line - 136) * (6.2831853 / 24.0);
            bool isRing = line < 161;
            a = isRing ? spot.xyz + (side * cos(turn.x) + up * sin(turn.x)) * size : spot.xyz;
            b = isRing ? spot.xyz + (side * cos(turn.y) + up * sin(turn.y)) * size : spot.xyz + normal * size * 2.0;
            color = vec4(1.0);
            wide = 2.5;
            runs = 0.0;
        }
    }
    else if (kind == 2) // What a lamp can reach
    {
        int rank = line / 96, side = line % 96, lamp = int(u_XrayLamps[rank / 4][rank % 4]);
        vec4 where = u_WorkLamps[lamp * 5], light = u_WorkLamps[lamp * 5 + 1], beam = u_WorkLamps[lamp * 5 + 2];
        if (where.w > 0.0 && dot(light.rgb, vec3(1.0)) > 0.0)
        {
            float range = inversesqrt(where.w), scale = length(beam.xyz), turn = float(side % 32) * (6.2831853 / 32.0), next = turn + 6.2831853 / 32.0;
            vec3 middle = where.xyz - eye, axis = scale > 0.0 ? beam.xyz / scale : side < 32 ? vec3(0.0, 1.0, 0.0) : side < 64 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0);
            vec3 right = normalize(abs(axis.y) < 0.9 ? cross(axis, vec3(0.0, 1.0, 0.0)) : cross(axis, vec3(1.0, 0.0, 0.0))), up = cross(axis, right);
            float height = 0.0, beside = range;
            color = vec4(mix(GetTint(light.rgb), vec3(1.0), 0.4), (rank == int(u_XrayWay.w) ? 0.75 : 0.2) * (1.0 - u_Turn.z));
            runs = -1.0; // Long dashes, or it would look like a ray.
            wide = rank == int(u_XrayWay.w) ? 1.8 : 1.3;
            if (scale > 0.0)
            {
                float edge = clamp(-light.w / scale, -1.0, 1.0);
                height = range * edge;
                beside = range * sqrt(1.0 - edge * edge);
                if (side >= 32 && side < 64)
                    height *= 0.5, beside *= 0.5;
            }
            a = middle + axis * height + (right * cos(turn) + up * sin(turn)) * beside;
            b = middle + axis * height + (right * cos(next) + up * sin(next)) * beside;
            if (scale > 0.0 && side >= 64) // The sides of a beam
            {
                b = a;
                a = middle;
                if (side % 4 != 0)
                    color.w = 0.0;
            }
            along = vec2(0.0, scale > 0.0 && side >= 64 ? round(distance(a, b) * 5.0) : 4.0) / 7.0;
        }
    }
    else // All rays of one measuring point
    {
        vec4 info = texelFetch(u_Spot, ivec2(2, 0), 0);
        int box, rays = int(u_BounceInfo.w);
        ivec2 tile = ivec2(info.xy);
        ivec3 slot = GetSlot(tile, box);
        if (info.w > 0.0 && line < rays)
        {
            vec4 ray = texelFetch(u_Rays, ivec2(box * rays + line, GetRow(slot)), 0);
            float distance = abs(ray.w), light = max(ray.r, max(ray.g, ray.b)) * u_XrayLook.w;
            bool isSky = distance > 9000.0;
            b = (vec3(GetPoint(box, slot)) + texelFetch(u_Places, tile, 0).xyz) * u_BounceBoxes[box].w - eye;
            a = b + u_Ways[line].xyz * (isSky ? 4.0 : distance);
            along = vec2(0.0, isSky ? 4.0 : distance);
            ends.x = isSky ? 0.0 : 1.0;
            color = ray.w < 0.0 ? vec4(0.5, 0.5, 0.5, 0.15) : vec4(GetTint(ray.rgb + 1e-6), 0.12 + 0.88 * sqrt(light / (light + 0.5)));
            wide = 1.4;
        }
    }

    // Two triangles that face the camera, as wide as that many pixels
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    v_Color = color;
    v_Line = vec2(wide * 0.5, runs);
    v_Along = v_Across = 0.0;
    vec2 ahead = vec2(dot(u_Forward.xyz, a), dot(u_Forward.xyz, b));
    const float near = 0.03;
    if (color.w <= 0.0 || max(ahead.x, ahead.y) < near)
        return;
    vec2 cut = vec2(ahead.x < near ? (near - ahead.x) / (ahead.y - ahead.x) : 0.0, ahead.y < near ? (ahead.x - near) / (ahead.x - ahead.y) : 1.0);
    vec4 first = u_ViewProjection * vec4(eye + mix(a, b, cut.x), 1.0), last = u_ViewProjection * vec4(eye + mix(a, b, cut.y), 1.0);
    vec2 size = u_XrayLook.xy * 0.5, way = (last.xy / last.w - first.xy / first.w) * size;
    way = dot(way, way) > 1e-6 ? normalize(way) : vec2(1.0, 0.0);
    bool isLast = corner == 1 || corner == 2 || corner == 4;
    float across = corner == 2 || corner == 4 || corner == 5 ? 1.0 : -1.0, reach = wide * 0.5 + 1.0, t = isLast ? cut.y : cut.x;
    gl_Position = isLast ? last : first;
    gl_Position.xy += (vec2(-way.y, way.x) * across * reach) / size * gl_Position.w;
    gl_Position.z *= 1.002; // A little closer, or it would be half inside the walls where it ends.
    v_Across = across * reach;
    v_Along = mix(along.x, along.y, t);
    v_Color.w *= mix(ends.x, ends.y, t);
}
)";

    constexpr const char* XrayLinesFragment = PIL_XRAY_DRAW R"(
layout(location = 0) in vec4 v_Color;
layout(location = 1) noperspective in float v_Across;
layout(location = 2) in float v_Along;
layout(location = 3) flat in vec2 v_Line;

layout(location = 0) out vec4 o_Color;

void main()
{
    vec4 color = v_Color;
    color.a *= clamp(v_Line.x + 0.5 - abs(v_Across), 0.0, 1.0) * u_Turn.y;
    if (v_Line.y > 0.0) // Sparks with a tail show which way the light goes.
    {
        float spark = exp(-7.0 * fract(u_XrayLook.z * 0.9 - v_Along * 0.45));
        color.rgb = mix(color.rgb, vec3(1.0), 0.7 * spark);
        color.a *= 0.4 + 0.6 * spark;
    }
    else if (v_Line.y < 0.0)
        color.a *= step(0.35, fract(v_Along * 7.0));
    if (color.a < 0.004)
        discard;
    o_Color = color;
}
)";

    constexpr const char* XrayBallsVertex = PIL_XRAY_DRAW R"(
layout(location = 0) out vec2 v_Place;
layout(location = 1) flat out vec4 v_Color;
layout(location = 2) flat out ivec2 v_Tile;

void main()
{
    int corner = PIL_VERTEX_INDEX % 6, number = PIL_VERTEX_INDEX / 6;
    v_Place = vec2(corner == 1 || corner == 2 || corner == 4 ? 1.0 : -1.0, corner == 2 || corner == 4 || corner == 5 ? 1.0 : -1.0);
    v_Color = vec4(0.0);
    v_Tile = ivec2(0);
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vec3 middle;
    float size, pixels = 2.0;
    if (int(u_Turn.x) == 0) // Lamps
    {
        vec4 where = u_WorkLamps[number * 5], light = u_WorkLamps[number * 5 + 1];
        if (where.w < 0.0)
            return;
        bool isOn = dot(light.rgb, vec3(1.0)) > 0.0;
        middle = where.xyz;
        size = clamp(sqrt(u_WorkLamps[number * 5 + 2].w), 0.03, 0.12);
        v_Color = isOn ? vec4(GetTint(light.rgb), 1.0) : vec4(0.25, 0.25, 0.25, 1.0);
        pixels = 5.0;
    }
    else // Measuring points
    {
        int box = number / (Points.x * Points.y * Points.z), row = number % (Points.x * Points.y * Points.z);
        ivec3 slot = ivec3(row % Points.x, row / Points.x % Points.y, row / (Points.x * Points.y)), point = GetPoint(box, slot);
        v_Tile = GetTile(box, slot);
        vec4 info = texelFetch(u_Places, v_Tile, 0);
        if (info.w == 0.0 || (u_XrayEye.w >= 0.0 && int(u_XrayEye.w) != box))
            return;
        middle = (vec3(point) + info.xyz) * u_BounceBoxes[box].w;
        if (box > 0) // Where there are finer ones, nobody asks these.
        {
            vec3 inside = middle / u_BounceBoxes[box - 1].w - u_BounceBoxes[box - 1].xyz - 1.0, end = vec3(Points) - 3.0 - inside;
            if (min(min(min(inside.x, end.x), min(inside.y, end.y)), min(inside.z, end.z)) > 0.0)
                return;
        }
        size = 0.075 * u_BounceBoxes[box].w;
    }
    vec3 right = normalize(vec3(u_ViewProjection[0][0], u_ViewProjection[1][0], u_ViewProjection[2][0]));
    vec3 up = normalize(vec3(u_ViewProjection[0][1], u_ViewProjection[1][1], u_ViewProjection[2][1]));
    vec4 at = u_ViewProjection * vec4(middle, 1.0);
    if (at.w < 0.05)
        return;
    // Lamps that are far away stay large enough to be seen.
    float shown = length((u_ViewProjection * vec4(middle + up * size, 1.0)).xy / at.w - at.xy / at.w) * u_XrayLook.y * 0.5;
    size *= max(pixels / max(shown, 1e-3), 1.0);
    gl_Position = u_ViewProjection * vec4(middle + (right * v_Place.x + up * v_Place.y) * size, 1.0);
}
)";

    constexpr const char* XrayBallsFragment = PIL_XRAY_DRAW R"(
layout(location = 0) in vec2 v_Place;
layout(location = 1) flat in vec4 v_Color;
layout(location = 2) flat in ivec2 v_Tile;

layout(location = 0) out vec4 o_Color;

void main()
{
    float out2 = dot(v_Place, v_Place);
    if (out2 > 1.0)
        discard;
    vec3 color;
    if (int(u_Turn.x) == 0)
        color = mix(vec3(1.0), v_Color.rgb, smoothstep(0.1, 0.6, out2)) * v_Color.a;
    else
    {
        vec3 right = normalize(vec3(u_ViewProjection[0][0], u_ViewProjection[1][0], u_ViewProjection[2][0]));
        vec3 up = normalize(vec3(u_ViewProjection[0][1], u_ViewProjection[1][1], u_ViewProjection[2][1]));
        vec3 normal = right * v_Place.x + up * v_Place.y - u_Forward.xyz * sqrt(1.0 - out2);
        vec3 light = textureLod(u_Light, GetTexel(v_Tile, normal, LightSize), 0.0).rgb * u_XrayLook.w;
        // Its colour is a little stronger than it really is, because that is what one wants to know here.
        light = max(mix(vec3(dot(light, vec3(0.2126, 0.7152, 0.0722))), light, 1.2), 0.0) * 0.6;
        color = pow(light / (1.0 + max(light.r, max(light.g, light.b))), vec3(1.0 / 2.2));
    }
    color *= 1.0 - 0.75 * smoothstep(0.75, 0.95, out2); // A dark edge, so that one sees it in front of everything
    o_Color = vec4(color, u_Turn.y);
}
)";

    constexpr const char* XrayDimFragment = R"(#version 450 core
PIL_PUSH_CONSTANTS Turn { vec4 u_Turn; };

layout(location = 0) in vec2 v_TexCoord;
layout(location = 0) out vec4 o_Color;

void main() { o_Color = vec4(0.0, 0.0, 0.0, u_Turn.x); }
)";

    // The average colour of a texture, as light. For things that aren't looked at closely
    constexpr const char* AverageColorFragment = R"(#version 450 core
PIL_TEXTURE(0, 0) sampler2D u_Texture;

layout(location = 0) in vec2 v_TexCoord;
layout(location = 0) out vec4 o_Color;

void main()
{
    ivec2 size = textureSize(u_Texture, 0);
    float level = max(log2(float(max(size.x, size.y))) - 4.0, 0.0);
    vec4 sum = vec4(0.0);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
        {
            vec4 color = textureLod(u_Texture, (vec2(x, y) + 0.5) / 16.0, level);
            color.rgb = mix(color.rgb / 12.92, pow((color.rgb + 0.055) / 1.055, vec3(2.4)), greaterThan(color.rgb, vec3(0.04045)));
            sum += vec4(color.rgb * color.a, color.a); // Where nothing is, there is no colour either.
        }
    o_Color = vec4(sum.rgb / max(sum.a, 1e-3), 1.0);
}
)";

    // Bends all corners of a mesh, as PIL_MESH_ROWS does for drawing, and writes down where they are. Rays need that.
    constexpr const char* BendMeshCompute = R"(#version 460 core
#extension GL_EXT_buffer_reference : require
layout(local_size_x = 64) in;

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Words { uint Data[]; };
layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer Matrices { mat3x4 Data[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) writeonly buffer Numbers { float Data[]; };

PIL_PUSH_CONSTANTS Mesh
{
    Words u_Positions; // Two words each: four signed 16-bit numbers
    Words u_Weights;   // The numbers of four bones, and then how much each of them pulls
    Matrices u_Bones;
    Numbers u_Result;  // Three numbers each
    uint u_Count;
    uint u_FirstBone;
};

void main()
{
    uint i = gl_GlobalInvocationID.x;
    if (i >= u_Count)
        return;
    vec4 position = vec4(unpackSnorm2x16(u_Positions.Data[i * 2]), unpackSnorm2x16(u_Positions.Data[i * 2 + 1]).x, 1.0);
    uint bones = u_Weights.Data[i * 2];
    vec4 weights = unpackUnorm4x8(u_Weights.Data[i * 2 + 1]);
    vec3 result = vec3(0.0);
    for (int bone = 0; bone < 4; ++bone)
        if (weights[bone] > 0.0)
            result += position * u_Bones.Data[u_FirstBone + (bones >> (8 * bone) & 0xffu)] * weights[bone];
    u_Result.Data[i * 3] = result.x;
    u_Result.Data[i * 3 + 1] = result.y;
    u_Result.Data[i * 3 + 2] = result.z;
}
)";

    constexpr const char* MeshNumberFragment = "#version 450 core\n" PIL_MESH_BLOCKS R"(
layout(location = 0) in vec2 v_TexCoord;
layout(location = 1) flat in int v_Object;

PIL_TEXTURE(1, 0) sampler2D u_BaseColorTexture;

layout(location = 0) out uint o_Object;

void main()
{
    if (texture(u_BaseColorTexture, v_TexCoord).a * u_BaseColor.a < u_Emissive.w)
        discard;
    o_Object = uint(v_Object);
}
)";

    // Fills the shadow maps of the sun and of lamps. Nothing but depth comes out.
#define PIL_MESH_SHADOW_CONSTANTS R"(
PIL_PUSH_CONSTANTS Shadow
{
    mat4 u_ToMap;
    vec4 u_TexCoord;
    vec4 u_Cutout; // Alpha of the base colour, the alpha below which pixels are missing, and for bowls into how many pieces to cut each radian.
};
)"

#define PIL_MESH_SHADOW_VERTEX PIL_MESH_SHADOW_CONSTANTS R"(
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Row0;
layout(location = 2) in vec4 a_Row1;
layout(location = 3) in vec4 a_Row2;
layout(location = 4) in int a_Object;
)" PIL_MESH_ROWS R"(
void main()
{
    gl_Position = u_ToMap * vec4(vec4(a_Position, 1.0) * GetRows(), 1.0);
}
)"

    constexpr const char* MeshShadowVertex = "#version 450 core\n" PIL_MESH_SHADOW_VERTEX;
    constexpr const char* BentMeshShadowVertex = "#version 450 core\n#define BENDS 5\n#define BONES_SET 0\n" PIL_MESH_SHADOW_VERTEX;

    constexpr const char* MeshShadowFragment = R"(#version 450 core
void main() {}
)";

#define PIL_MESH_SHADOW_CUTOUT_VERTEX PIL_MESH_SHADOW_CONSTANTS R"(
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in vec4 a_Row0;
layout(location = 4) in vec4 a_Row1;
layout(location = 5) in vec4 a_Row2;
layout(location = 6) in int a_Object;
)" PIL_MESH_ROWS R"(
layout(location = 0) out vec2 v_TexCoord;

void main()
{
    v_TexCoord = a_TexCoord * u_TexCoord.xy + u_TexCoord.zw;
    gl_Position = u_ToMap * vec4(vec4(a_Position, 1.0) * GetRows(), 1.0);
}
)"

    constexpr const char* MeshShadowCutoutVertex = "#version 450 core\n" PIL_MESH_SHADOW_CUTOUT_VERTEX;
    constexpr const char* BentMeshShadowCutoutVertex = "#version 450 core\n#define BENDS 7\n#define BONES_SET 1\n" PIL_MESH_SHADOW_CUTOUT_VERTEX;

    constexpr const char* MeshShadowCutoutFragment = "#version 450 core\n" PIL_MESH_SHADOW_CONSTANTS R"(
layout(location = 0) in vec2 v_TexCoord;

PIL_TEXTURE(0, 0) sampler2D u_BaseColorTexture;

void main()
{
    if (texture(u_BaseColorTexture, v_TexCoord).a * u_Cutout.x < u_Cutout.y)
        discard;
}
)";

    // Bent maps: everything around a lamp in two pictures, each like what one sees in a mirror ball (Heidrich and Seidel,
    // "View-independent Environment Maps"). Straight lines are curves there, but a graphics card only draws straight ones.
    // So triangles that look large from the lamp are cut into smaller ones. That takes longer than all the rest, even
    // if only those get the shaders for it that need them. Here, u_ToMap holds the three ways of the bowl, and then
    // the middle of its tile, half the size of that, and where shadows start.
#define PIL_MESH_BOWL_VERTEX PIL_MESH_SHADOW_CONSTANTS R"(
layout(location = 0) in vec3 a_Position;
#ifdef CUTOUT
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in vec4 a_Row0;
layout(location = 4) in vec4 a_Row1;
layout(location = 5) in vec4 a_Row2;
layout(location = 6) in int a_Object;
#else
layout(location = 1) in vec4 a_Row0;
layout(location = 2) in vec4 a_Row1;
layout(location = 3) in vec4 a_Row2;
layout(location = 4) in int a_Object;
#endif
)" PIL_MESH_ROWS R"(
layout(location = 0) out vec3 v_FromLamp;
layout(location = 1) out vec2 v_TexCoord;

void main()
{
#ifdef CUTOUT
    v_TexCoord = a_TexCoord * u_TexCoord.xy + u_TexCoord.zw;
#else
    v_TexCoord = vec2(0.0);
#endif
    v_FromLamp = (vec4(vec4(a_Position, 1.0) * GetRows(), 1.0) * u_ToMap).xyz;
}
)"

    constexpr const char* MeshBowlVertex = "#version 450 core\n" PIL_MESH_BOWL_VERTEX;
    constexpr const char* MeshBowlCutoutVertex = "#version 450 core\n#define CUTOUT\n" PIL_MESH_BOWL_VERTEX;
    constexpr const char* BentMeshBowlVertex = "#version 450 core\n#define BENDS 5\n#define BONES_SET 0\n" PIL_MESH_BOWL_VERTEX;
    constexpr const char* BentMeshBowlCutoutVertex = "#version 450 core\n#define CUTOUT\n#define BENDS 7\n#define BONES_SET 1\n" PIL_MESH_BOWL_VERTEX;

#define PIL_MESH_BOWL_CONTROL PIL_MESH_SHADOW_CONSTANTS R"(
layout(vertices = 3) out;
layout(location = 0) in vec3 v_FromLamp[];
layout(location = 0) out vec3 c_FromLamp[];
layout(location = 1) in vec2 v_TexCoord[];
layout(location = 1) out vec2 c_TexCoord[];

// Both triangles at an edge must get the same number, or there would be holes between them.
float Pieces(vec3 a, vec3 b) { return clamp(ceil(acos(clamp(dot(a, b), -1.0, 1.0)) * u_Cutout.z), 1.0, 64.0); }

void main()
{
    c_FromLamp[gl_InvocationID] = v_FromLamp[gl_InvocationID];
    c_TexCoord[gl_InvocationID] = v_TexCoord[gl_InvocationID];
    if (gl_InvocationID == 0)
    {
        vec3 a = normalize(v_FromLamp[0]), b = normalize(v_FromLamp[1]), c = normalize(v_FromLamp[2]);
        // The corners of the tile show what is 110 degrees from the middle. Beyond, it is the other bowl's.
        bool isBehind = max(a.z, max(b.z, c.z)) < -0.34;
        gl_TessLevelOuter[0] = isBehind ? 0.0 : Pieces(b, c);
        gl_TessLevelOuter[1] = isBehind ? 0.0 : Pieces(c, a);
        gl_TessLevelOuter[2] = isBehind ? 0.0 : Pieces(a, b);
        gl_TessLevelInner[0] = max(gl_TessLevelOuter[0], max(gl_TessLevelOuter[1], gl_TessLevelOuter[2]));
    }
}
)"

    constexpr const char* MeshBowlControl = "#version 450 core\n" PIL_MESH_BOWL_CONTROL;

#define PIL_MESH_BOWL_EVALUATION PIL_MESH_SHADOW_CONSTANTS R"(
layout(triangles, equal_spacing, ccw) in;
layout(location = 0) in vec3 c_FromLamp[];
layout(location = 1) in vec2 c_TexCoord[];
layout(location = 0) out vec2 v_TexCoord;

// Along the edge from a to b, in equal steps as the lamp sees them. A wall right next to a lamp needs almost all of its
// corners in a small part of it. Swapping both sides gives exactly the same.
vec3 Between(vec3 a, vec3 b, float partA, float partB)
{
    precise float angle = acos(clamp(dot(a, b), -1.0, 1.0));
    precise vec3 result = angle < 0.01 ? a * partA + b * partB : (a * sin(partA * angle) + b * sin(partB * angle)) / max(sin(angle), 1e-4);
    return result;
}

void main()
{
    vec3 a = c_FromLamp[0], b = c_FromLamp[1], c = c_FromLamp[2], part = gl_TessCoord;
    precise vec3 way = normalize(a), wayB = normalize(b), wayC = normalize(c);
    float rest = part.x + part.y;
    if (part.z == 1.0)
        way = wayC;
    else
    {
        way = part.y == 0.0 ? way : part.x == 0.0 ? wayB : Between(way, wayB, part.x / rest, part.y / rest);
        if (part.z > 0.0)
            way = Between(way, wayC, rest, part.z);
    }

    // How much of each corner is where the triangle lies on this way from the lamp. If it lies along the way, one can't
    // say, but then the lamp sees only its edge.
    vec3 real = vec3(dot(way, cross(b, c)), dot(way, cross(c, a)), dot(way, cross(a, b)));
    float sum = real.x + real.y + real.z;
    real = max(part.x, max(part.y, part.z)) == 1.0 || abs(sum) < 1e-4 * length(cross(b - a, c - a)) ? part : clamp(real / sum, 0.0, 1.0);
    v_TexCoord = c_TexCoord[0] * real.x + c_TexCoord[1] * real.y + c_TexCoord[2] * real.z;
    float far = max(length(a * real.x + b * real.y + c * real.z), 1e-5);
    vec4 tile = u_ToMap[3];
    // Straight behind, this would be endlessly far aside. Whatever is there goes in front of the picture, where it is cut off.
    gl_Position = way.z < -0.7 ? vec4(tile.xy, -2.0, 1.0) : vec4(tile.xy + way.xy / (1.0 + way.z) * tile.z, tile.w / far, 1.0);
}
)"

    constexpr const char* MeshBowlEvaluation = "#version 450 core\n" PIL_MESH_BOWL_EVALUATION;

#undef PIL_MESH_BOWL_EVALUATION
#undef PIL_MESH_BOWL_CONTROL
#undef PIL_MESH_BOWL_VERTEX
#undef PIL_MESH_SHADOW_CUTOUT_VERTEX
#undef PIL_MESH_SHADOW_VERTEX
#undef PIL_MESH_SHADOW_CONSTANTS
#undef PIL_MESH_FRAGMENT
#undef PIL_MIRROR_SURFACE
#undef PIL_MIRROR_CONSTANTS
#undef PIL_MIRROR_HEAD
#undef PIL_MIRROR_WORK
#undef PIL_BUMPS
#undef PIL_WET
#undef PIL_MESH_VERTEX
#undef PIL_MESH_ROWS
#undef PIL_MESH_BLOCKS

    // ---- Beams: light on its way through dust and fog (LightBeams) ----

#define PIL_BEAM_CONSTANTS R"(
PIL_PUSH_CONSTANTS Beams
{
    vec4 u_Right; // From the middle of the picture to its right side, and how strong the beams are
    vec4 u_Up;    // To its upper side, and how much of the light goes straight on
    vec4 u_Ahead; // Into it, and 1 for a camera with perspective
    vec4 u_Eye;   // Where the camera is, and how far to look
    vec4 u_Air;   // How much of the light it throws back per metre, how uneven it is, seconds, and how often to look
    vec4 u_Lamp;  // Its number, or how much of the sun counts; how many lamps have shadows; and how to get from depth to distance
};
)"

    // One distance for four pixels: the nearest and the farthest one take turns. So at the edge of something, there are always
    // neighbours for both sides. An average would be a place where nothing is.
#define PIL_BEAM_DISTANCES R"(
layout(location = 0) out float o_Distance;

float Get(ivec2 pixel) { return texelFetch(u_Depth, min(pixel, LAST), 0).r; }

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy) * 2;
    vec4 depth = vec4(Get(pixel), Get(pixel + ivec2(1, 0)), Get(pixel + ivec2(0, 1)), Get(pixel + ivec2(1, 1)));
    bool takesNear = ((int(gl_FragCoord.x) + int(gl_FragCoord.y)) & 1) == 0;
    float one = takesNear ? max(max(depth.x, depth.y), max(depth.z, depth.w)) : min(min(depth.x, depth.y), min(depth.z, depth.w));
    o_Distance = one <= 0.0 ? 65000.0 : min(u_Ahead.w > 0.0 ? u_Lamp.w / (one + u_Lamp.z) : (one + u_Lamp.z) * u_Lamp.w, 65000.0);
}
)"
    constexpr const char* BeamDistancesFragment = "#version 450 core\n" PIL_BEAM_CONSTANTS R"(
PIL_TEXTURE(0, 0) sampler2D u_Depth;
#define LAST (textureSize(u_Depth, 0) - 1)
)" PIL_BEAM_DISTANCES;
    constexpr const char* BeamDistancesSamplesFragment = "#version 450 core\n" PIL_BEAM_CONSTANTS R"(
PIL_TEXTURE(0, 0) sampler2DMS u_Depth;
#define LAST (textureSize(u_Depth) - 1)
)" PIL_BEAM_DISTANCES;
#undef PIL_BEAM_DISTANCES

    // Follows the way from the camera through each pixel, and adds up the light that the air throws back to the camera from there.
#define PIL_BEAM_WORK PIL_SCENE_BLOCK PIL_FOG PIL_BEAM_CONSTANTS R"(
PIL_TEXTURE(1, 0) sampler2D u_Distances;

layout(location = 0) in vec2 v_Place;
layout(location = 0) out vec4 o_Light; // And how far away it is, times how bright

// 16 neighbours look at 16 places between one step and the next. Together they see everything (see BeamSmoothFragment).
float GetFirstStep()
{
    int x = int(gl_FragCoord.x) & 3, y = int(gl_FragCoord.y) & 3, both = x ^ y;
    return (float((both & 1) * 8 + (y & 1) * 4 + (both & 2) + (y >> 1)) + 0.5) / 16.0;
}

// The way through this pixel, and the part of it that is worth a look: up to the first thing, but not too far.
void GetWay(out vec3 from, out vec3 way, out float near, out float far)
{
    vec3 aside = u_Right.xyz * v_Place.x + u_Up.xyz * v_Place.y;
    from = u_Eye.xyz;
    way = u_Ahead.xyz;
    near = 0.0;
    far = texelFetch(u_Distances, ivec2(gl_FragCoord.xy), 0).r;
    if (u_Ahead.w > 0.0)
    {
        way += aside;
        float longer = length(way);
        way /= longer;
        far *= longer;
    }
    else
    {
        from += aside;
        near = (1.0 + u_Lamp.z) * u_Lamp.w; // Where the picture begins
    }
    // Not quite up to the surface. Along a wall that a lamp shines past, its map can't tell for the last centimetres of air whether
    // they are in front of the wall.
    far = min(far - 0.04, near + u_Eye.w);
}

float Wisp(vec3 p)
{
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}

// How much of the light the air throws back here, per metre
float GetThickness(vec3 place, float distance)
{
    float thick = u_Air.x;
    if (u_Fog.w > 0.0 && distance > u_FogShape.z)
        thick += u_Fog.w * exp(min(-u_FogShape.y * (place.y - u_FogShape.x), 60.0));
    if (u_Air.y > 0.0)
    {
        // It drifts slowly.
        vec3 p = place * 0.7 + vec3(0.09, -0.03, 0.06) * u_Air.z, cell = floor(p), part = p - cell;
        part = part * part * (3.0 - 2.0 * part);
        vec4 low = vec4(Wisp(cell), Wisp(cell + vec3(1, 0, 0)), Wisp(cell + vec3(0, 1, 0)), Wisp(cell + vec3(1, 1, 0)));
        vec4 high = vec4(Wisp(cell + vec3(0, 0, 1)), Wisp(cell + vec3(1, 0, 1)), Wisp(cell + vec3(0, 1, 1)), Wisp(cell + vec3(1, 1, 1)));
        vec4 four = mix(low, high, part.z);
        vec2 two = mix(four.xy, four.zw, part.y);
        thick *= 1.0 + u_Air.y * (2.5 * mix(two.x, two.y, part.x) - 1.25);
    }
    return max(thick, 0.0);
}

// Most of the light goes on almost straight, so it is brighter towards the lamp. The rest goes everywhere. 1 on average.
float GetTurned(float straight)
{
    float g = u_Up.w;
    return 0.35 + 0.65 * (1.0 - g * g) / pow(max(1.0 + g * g - 2.0 * g * straight, 1e-4), 1.5);
}

// Surfaces are as bright as the light that falls on them, and a place in the air throws light back in all directions of a ball.
// That is where the 4 comes from. Fog hides some of it on its way to the camera.
void Finish(vec3 color, float sum, float distances)
{
    vec3 light = color * (0.25 * u_Right.w * sum);
    o_Light = vec4(min(light, vec3(30000.0)), min((light.r + light.g + light.b) * distances / max(sum, 1e-12), 60000.0));
}
)"

#define PIL_BEAM_LAMP PIL_BEAM_WORK R"(
PIL_UNIFORM_BUFFER(0, 1) Lamps
{
    vec4 u_Lamps[3 * 128];
    uvec4 u_LampTiles[32 * 18];
    uvec4 u_LampSlices[64];
};
PIL_TEXTURE(0, 4) sampler2DShadow u_LampShadowMap;
#ifdef RAYS
)" PIL_PARTS R"(
#endif
PIL_UNIFORM_BUFFER(0, 6) LampShadows
{
#ifdef RAYS
    Parts u_Parts;
    uvec2 u_Nothing;
#else
    uvec4 u_Nothing;
#endif
    vec4 u_LampShadowInfo;
    vec4 u_LampShadows[6 * 128];
};
#ifdef RAYS
PIL_RAY_SCENE(0, 7) u_Things;
PIL_TEXTURE(0, 8) sampler2D u_RayTextures[128];
)" PIL_FIND_THING R"(
#else
)" PIL_LAMP_MAPS R"(
#endif

// How much of the light arrives at a place in the air. From is the way from the lamp to it.
float GetShadow(int lamp, vec3 from, float distance)
{
    if (lamp >= int(u_Lamp.y))
        return 1.0;
    float strength = u_LampShadows[lamp * 6 + 5].z, start = u_LampShadows[lamp * 6].w;
#ifdef RAYS
    float far = distance - start;
    bool isFree = far <= 0.0 || FindThing(u_Lamps[3 * lamp].xyz + from, 0.0, -from / distance, far, true) >= far;
    return isFree ? 1.0 : 1.0 - strength;
#else
    Spot spot = FindSpot(lamp, from, from);
    vec2 place = GetPlace(spot.Tile, spot.Inside, u_LampShadows[lamp * 6 + 5].y, 1.0);
    // Where light passes along a wall, a pixel of the map covers a long piece of it. So the air right behind something counts as
    // a little farther away, or it would be lit in stripes.
    float behind = 0.02 + 6.0 * u_LampShadows[lamp * 6 + 1].w * spot.Along;
    return mix(1.0, textureLod(u_LampShadowMap, vec3(place, start / (spot.Far + behind)), 0.0), strength);
#endif
}

void main()
{
    o_Light = vec4(0.0);
    int lamp = int(u_Lamp.x), steps = int(u_Air.w);
    vec4 place = u_Lamps[3 * lamp], color = u_Lamps[3 * lamp + 1], beam = u_Lamps[3 * lamp + 2];
    vec3 from, way;
    float near, far;
    GetWay(from, way, near, far);

    // The part of the way that is inside of the ball of its light
    vec3 toLamp = place.xyz - from;
    float closest = dot(toLamp, way), aside = max(dot(toLamp, toLamp) - closest * closest, 0.0), inside = 1.0 / place.w - aside;
    if (inside <= 0.0)
        return;
    inside = sqrt(inside);
    near = max(near, closest - inside);
    far = min(far, closest + inside);

    // And inside of the cone. A cone has two halves that meet at the lamp, and only one of them is lit.
    float scale = length(beam.xyz), edge = scale > 0.0 ? -color.w / scale : -1.0; // The cosine of its angle
    if (edge > 0.0)
    {
        vec3 axis = beam.xyz / scale;
        float along = dot(way, axis), start = -dot(toLamp, axis), a = along * along - edge * edge;
        a = abs(a) < 1e-6 ? -1e-6 : a;
        float b = along * start + edge * edge * closest, c = start * start - edge * edge * dot(toLamp, toLamp), root = b * b - a * c;
        if (root <= 0.0)
            return;
        root = sqrt(root);
        float one = (-b - root) / a, two = (-b + root) / a;
        if (a < 0.0)
        {
            if (start - along * b / a <= 0.0)
                return;
            near = max(near, min(one, two));
            far = min(far, max(one, two));
        }
        else if (along > 0.0)
            near = max(near, max(one, two));
        else
            far = min(far, min(one, two));
    }
    if (near >= far)
        return;

    // The light gets weaker with the square of the distance. So the steps are equally wide as seen from the lamp, which makes them
    // short close to it, and each of them counts the same (Kulla and Fajardo, "Importance Sampling Techniques for Path Tracing in
    // Participating Media").
    float size = max(beam.w, 1e-4), apart = sqrt(aside + size);
    float first = atan((near - closest) / apart), last = atan((far - closest) / apart), wide = (last - first) / float(steps);
    float sum = 0.0, distances = 0.0, start = GetFirstStep();
    for (int i = 0; i < steps; ++i)
    {
        float distance = closest + apart * tan(first + (float(i) + start) * wide);
        vec3 at = from + way * distance, beyond = at - place.xyz;
        float squared = dot(beyond, beyond), away = sqrt(max(squared, 1e-8));
        float window = clamp(1.0 - squared * squared * place.w * place.w, 0.0, 1.0), inBeam = clamp(dot(beyond / away, beam.xyz) + color.w, 0.0, 1.0);
        float light = window * inBeam;
        if (light <= 0.0)
            continue;
        light *= light * GetThickness(at, distance) * GetTurned(-dot(beyond, way) / away) * GetShadow(lamp, beyond, away);
        if (u_Fog.w > 0.0)
            light *= 1.0 - FogShare(from, way, distance);
        sum += light;
        distances += light * distance;
    }
    Finish(color.rgb, sum * wide / apart, distances * wide / apart);
}
)"
    constexpr const char* BeamLampFragment = "#version 450 core\n" PIL_BEAM_LAMP;
    constexpr const char* BeamLampRaysFragment = "#version 460 core\n#extension GL_EXT_ray_query : require\n#extension GL_EXT_buffer_reference : require\n#define RAYS\n" PIL_BEAM_LAMP;

    constexpr const char* BeamSunFragment = "#version 450 core\n" PIL_BEAM_WORK R"(
PIL_TEXTURE(0, 2) sampler2DShadow u_ShadowMap;

// 1 in the sun and 0 in the shadow
float GetSun(vec3 place)
{
    vec3 turned = place * mat3(u_ShadowRows[0].xyz, u_ShadowRows[1].xyz, u_ShadowRows[2].xyz);
    for (int i = 0; i < int(u_ShadowInfo.x); ++i)
    {
        vec4 area = u_ShadowPlaces[i], tile = u_ShadowTiles[i];
        vec2 inside = (turned.xy - area.xy) * area.w;
        if (max(abs(inside.x), abs(inside.y)) < 1.0 - 2.0 * u_ShadowInfo.z / tile.z && turned.z >= area.z)
        {
            float behind = 0.02 + 6.0 * u_ShadowInfo.z / (tile.z * area.w); // As for lamps
            return textureLod(u_ShadowMap, vec3(tile.xy + inside * tile.z, (turned.z - behind - area.z) * tile.w), 0.0);
        }
    }
    return 1.0;
}

void main()
{
    vec3 from, way;
    float near, far;
    GetWay(from, way, near, far);
    // Beyond that, nothing has a shadow.
    far = min(far, u_ShadowInfo.y / max(dot(way, u_Forward.xyz), 1e-3));
    int steps = int(u_Air.w) * 2;
    float sum = 0.0, distances = 0.0, start = GetFirstStep();
    for (int i = 0; i < steps && far > near; ++i)
    {
        // Shorter steps where the camera is. Each counts as much as it is long.
        float part = (float(i) + start) / float(steps), distance = near + (far - near) * part * (0.3 + 0.7 * part);
        vec3 at = from + way * distance;
        float light = (0.3 + 1.4 * part) * GetThickness(at, distance) * GetSun(at);
        if (u_Fog.w > 0.0)
            light *= 1.0 - FogShare(from, way, distance);
        sum += light;
        distances += light * distance;
    }
    float longer = max(far - near, 0.0) / float(steps);
    Finish(u_LightColor.rgb * (u_Lamp.x * GetTurned(dot(u_ToLight.xyz, way))), sum * longer, distances * longer);
}
)";

    // Mixes what 16 neighbours have found. The outer pixels of these 5 x 5 count half, so each of the 16 places counts the same. Those
    // that end at something else don't count.
    constexpr const char* BeamSmoothFragment = R"(#version 450 core
PIL_TEXTURE(0, 0) sampler2D u_Light;
PIL_TEXTURE(0, 1) sampler2D u_Distances;
layout(location = 0) out vec4 o_Light;

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy), last = textureSize(u_Light, 0) - 1;
    float mine = texelFetch(u_Distances, pixel, 0).r, near = 0.1 * abs(mine) + 0.1, all = 0.0;
    vec4 sum = vec4(0.0);
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x)
        {
            ivec2 other = pixel + ivec2(x, y);
            if (other != clamp(other, ivec2(0), last))
                continue;
            float counts = (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0) * max(1.0 - abs(texelFetch(u_Distances, other, 0).r - mine) / near, 0.0);
            sum += texelFetch(u_Light, other, 0) * counts;
            all += counts;
        }
    sum /= max(all, 1e-6);
    o_Light = vec4(sum.rgb, sum.a / max(sum.r + sum.g + sum.b, 1e-9));
}
)";

    // The sky, wherever there is no mesh. It is part of the scene: its light has no upper end, and fog lies before it.
#define PIL_SKY_CONSTANTS R"(
PIL_PUSH_CONSTANTS Sky
{
    vec4 u_Zenith;  // The light from straight above, and how large the sun is (the cosine of its radius)
    vec4 u_Horizon; // The light from the horizon, and how much the air around the sun shines
    vec4 u_Ground;  // The light from below, and how much of the sky is covered by clouds. Less than 0: there is no sky
    vec4 u_Right;   // From the middle of the picture to its right side, and seconds for the clouds
    vec4 u_Up;      // To its upper side, and how much brighter than its light the sun itself is
    vec4 u_Ahead;   // Into it, and 1 for a camera with perspective
};
)"

    constexpr const char* SkyVertex = "#version 450 core\n" PIL_SKY_CONSTANTS R"(
layout(location = 0) in vec2 a_Position;

layout(location = 0) out vec3 v_Ray;

void main()
{
    v_Ray = u_Ahead.xyz + (u_Right.xyz * a_Position.x + u_Up.xyz * a_Position.y) * u_Ahead.w;
    gl_Position = vec4(a_Position, 0.0, 1.0); // As far away as possible
}
)";

    constexpr const char* SkyFragment = "#version 450 core\n" PIL_SCENE_BLOCK PIL_SKY_CONSTANTS PIL_FOG PIL_SKY_LIGHT PIL_AIR_LIGHT R"(
layout(location = 0) in vec3 v_Ray;

layout(location = 0) out vec4 o_Color;

void main()
{
    int seen = int(u_AmbientColor.w) & 7;
    if (u_Ground.w < 0.0) // No sky, only light in the air. It hides nothing, so it has no alpha.
    {
        o_Color = vec4(seen == 2 ? vec3(0.0) : min(ReadAirLight(65000.0).rgb * u_LightColor.w, vec3(60000.0)), 0.0);
        return;
    }
    vec3 color = seen == 5 ? vec3(0.0) : GetSkyLight(normalize(v_Ray), true);
    if (u_Wet.w > 0.0 && seen != 2)
        color += ReadAirLight(65000.0).rgb;
    o_Color = vec4(min(color * u_LightColor.w, vec3(60000.0)), 1.0);
}
)";

#undef PIL_SKY_CONSTANTS
#undef PIL_SKY_LIGHT
#undef PIL_AIR_LIGHT
#undef PIL_FOLD
#undef PIL_FOG
#undef PIL_BOUNCE_READ
#undef PIL_XRAY_FIELDS
#undef PIL_XRAY_DRAW
#undef PIL_BOUNCE_BOXES
#undef PIL_BOUNCE_WORK
#undef PIL_BOUNCE_HEAD
#undef PIL_BOUNCE_SUM
#undef PIL_PARTS
#undef PIL_FIND_THING
#undef PIL_LAMP_MAPS
#undef PIL_BEAM_CONSTANTS
#undef PIL_BEAM_WORK
#undef PIL_BEAM_LAMP
#undef PIL_SCENE_BLOCK

    // Puts the image Renderer3D drew into another render pass, depth included.
    constexpr const char* MeshCompositeVertex = R"(#version 450 core

layout(location = 0) in vec2 a_Position;

layout(location = 0) out vec2 v_TexCoord;

void main()
{
    v_TexCoord = a_Position * 0.5 + 0.5;
    gl_Position = vec4(a_Position, 0.0, 1.0);
}
)";

#define PIL_MESH_COMPOSITE R"(
layout(location = 0) in vec2 v_TexCoord;

PIL_PUSH_CONSTANTS Composite
{
    // x: 0 when the colour has no alpha. Then depth says where there is a mesh. 2 when it is everywhere. -1 when it has alpha,
    // and light is also where nothing is.
    // y: 1 when the tone curve has been applied already.
    // z: 1 to write amounts of light, for another shader, and not what a screen expects.
    // w: 1 when the image is smaller than the target.
    vec4 u_Image;
    // x: how much of the light glows around where it comes from. y: 1 for the curve of film.
    // z: how much noise hides the steps between the colours of a screen. w: how colourful film is.
    vec4 u_Finish;
    vec4 u_Film; // The contrast of film, and three numbers that follow from it (see GetFilm in Renderer3D.cpp)
};

#ifdef SAMPLES
PIL_TEXTURE(0, 0) sampler2DMS u_Color;
PIL_TEXTURE(0, 1) sampler2DMS u_Depth;
#else
PIL_TEXTURE(0, 0) sampler2D u_Color;
PIL_TEXTURE(0, 1) sampler2D u_Depth;
#endif
#ifdef GLOW
PIL_TEXTURE(0, 2) sampler2D u_Glow; // The light of the picture, spread around where it comes from
#endif

layout(location = 0) out vec4 o_Color;

// Leaves everything up to 0.8 as it is and squeezes what is brighter into the rest, so bright
// spots keep their colour and shape instead of turning into flat patches. Extremely bright
// ones fade to white. This is the curve of the Khronos PBR Neutral tone mapper, except that
// colours a screen can show don't fade at all.
vec3 KeepClear(vec3 light)
{
    float peak = max(max(light.r, light.g), light.b);
    if (peak <= 0.8)
        return light;
    float squeezed = 1.0 - 0.04 / (peak - 0.6);
    return mix(light * (squeezed / peak), vec3(squeezed), 1.0 - 1.0 / (0.15 * max(peak - 1.0, 0.0) + 1.0));
}

// Like film: what is brighter gets paler and is squeezed from middle grey on. So a lampshade, its bulb and a window stay
// apart. Troy Sobotka's AgX mixes the colours a little first, so that a bright one fades to white without turning into
// another one. The curve is that of Allen Pestaluky. See THIRD_PARTY_NOTICES.md.
const mat3 IntoFilm = mat3(0.544814746, 0.140416948, 0.088810420, 0.373787398, 0.754137555, 0.178871756, 0.081397855, 0.105445497, 0.732317824);
const mat3 OutOfFilm = mat3(1.964887412, -0.299313365, -0.164352743, -0.855988496, 1.326397965, -0.238183969, -0.108898916, -0.027084600, 1.402536712);
vec3 LikeFilm(vec3 light)
{
    light = max(IntoFilm * max(light, 0.0), 0.0);
    vec3 above = light - 0.18, rising = u_Film.z * above;
    vec3 bright = rising * (1.0 + above / u_Film.w) / (1.0 + rising / 0.82) + 0.18;
    vec3 powers = pow(light, vec3(u_Film.x)), dark = powers / (powers + u_Film.y);
    light = min(mix(bright, dark, lessThan(light, vec3(0.18))), 1.0);
    light = mix(vec3(dot(light, vec3(0.2126, 0.7152, 0.0722))), light, u_Finish.w);
    return clamp(OutOfFilm * max(light, 0.0), 0.0, 1.0);
}

vec3 Develop(vec3 light) { return u_Finish.y > 0.0 ? LikeFilm(light) : KeepClear(light); }

// Turns light into what a screen can show. The colour stays multiplied by its alpha.
vec4 ToneMap(vec4 color)
{
    vec3 light = color.a > 0.0 ? color.rgb / color.a : vec3(0.0), around = vec3(0.0);
#ifdef GLOW
    vec3 glow = textureLod(u_Glow, v_TexCoord, 0.0).rgb;
    // What glows is missing where it comes from. So the picture as a whole gets no brighter.
    light = mix(light, glow, u_Finish.x);
    around = glow * u_Finish.x; // Glow is also seen where nothing is.
    if (color.a <= 0.0)
        around += color.rgb * (1.0 - u_Finish.x);
#else
    if (color.a <= 0.0)
        return vec4(u_Image.x < 0.0 ? Develop(color.rgb) : vec3(0.0), 0.0);
#endif
    float peak = max(max(light.r, light.g), light.b);
    // A highlight on clear glass is brighter than the glass is there. It hides what is behind it
    // about as much as a screen can show of it (the root is close to the curve of sRGB).
    color.a += (1.0 - color.a) * sqrt(clamp(color.a * (peak - 1.0), 0.0, 1.0));
    vec3 result = Develop(light) * color.a;
#ifdef GLOW
    if (color.a < 1.0)
        result += Develop(around) * (1.0 - color.a);
#endif
    return vec4(result, color.a);
}

vec3 ToScreen(vec3 light)
{
    return mix(light * 12.92, 1.055 * pow(light, vec3(1.0 / 2.4)) - 0.055, greaterThan(light, vec3(0.0031308)));
}

#ifdef SAMPLES
// Averages what the samples look like, not how bright they are. One very bright sample would
// otherwise outshine the others, and the edge would be as jagged as before.
// Light where nothing is goes into a sum of its own.
vec4 Average(ivec2 pixel, out float farthest, out vec3 air)
{
    vec4 sum = vec4(0.0);
    air = vec3(0.0);
    // So that a sprite behind an edge isn't cut off by a line of background.
    farthest = 1.0;
    for (int i = 0; i < 4; ++i)
    {
        vec4 color = texelFetch(u_Color, pixel, i);
        float depth = texelFetch(u_Depth, pixel, i).r;
        if (abs(u_Image.x) != 1.0)
            color.a = depth > 0.0 || u_Image.x > 1.0 ? 1.0 : 0.0;
        vec4 shown = ToneMap(color) * 0.25;
        if (u_Image.x < 0.0 && u_Image.z == 0.0 && color.a <= 0.0)
            air += ToScreen(shown.rgb * 4.0) * 0.25;
        else
            sum += shown;
        farthest = min(farthest, depth);
    }
    return sum;
}
#endif

#ifndef SAMPLES
// The depth between the pixels of a smaller image. It follows the surface, where the nearest pixel
// alone would give a staircase. It never leads from one surface over to another.
float DepthBetween()
{
    vec2 size = vec2(textureSize(u_Depth, 0)), pixel = floor(v_TexCoord * size) + 0.5, middle = pixel / size;
    float depth = texture(u_Depth, middle).r;
    vec2 before = depth - vec2(texture(u_Depth, middle - vec2(1.0 / size.x, 0.0)).r, texture(u_Depth, middle - vec2(0.0, 1.0 / size.y)).r);
    vec2 after = vec2(texture(u_Depth, middle + vec2(1.0 / size.x, 0.0)).r, texture(u_Depth, middle + vec2(0.0, 1.0 / size.y)).r) - depth;
    // At the border of the image and at the edge of a surface, only one of the two is its slope.
    before = mix(before, after, lessThan(pixel, vec2(1.0)));
    after = mix(after, before, greaterThan(pixel, size - 1.0));
    vec2 smaller = mix(after, before, lessThan(abs(before), abs(after)));
    vec2 slope = mix(0.5 * (before + after), smaller, greaterThan(max(abs(before), abs(after)), 4.0 * abs(smaller)));
    return depth > 0.0 ? max(depth + dot(slope, v_TexCoord * size - pixel), depth * 0.5) : 0.0;
}
#endif

void main()
{
    // Glow and light in the air also lie over what is drawn behind this image.
    bool hasMore = u_Finish.x > 0.0;
    vec3 air = vec3(0.0);
#ifdef SAMPLES
    float depth;
    vec4 color = Average(ivec2(v_TexCoord * vec2(textureSize(u_Color))), depth, air);
#else
    hasMore = hasMore || u_Image.x < 0.0;
    vec4 color = texture(u_Color, v_TexCoord);
    float depth = u_Image.w > 0.0 ? DepthBetween() : texture(u_Depth, v_TexCoord).r;
    if (abs(u_Image.x) != 1.0)
        color.a = depth > 0.0 || u_Image.x > 1.0 ? 1.0 : 0.0;
    if (u_Image.y == 0.0)
        color = ToneMap(color);
#endif
    vec3 any = color.rgb + air;
    if (color.a <= 0.0 && max(any.r, max(any.g, any.b)) <= 0.0)
        discard;

    if (u_Image.z == 0.0)
    {
        vec3 shown = color.a > 0.0 ? ToScreen(color.rgb / color.a) * color.a : vec3(0.0);
        color.rgb = hasMore && color.a < 1.0 ? mix(ToScreen(color.rgb), shown, color.a) : shown;
        color.rgb += air;
        if (u_Finish.z > 0.0)
        {
            // A screen only knows 256 steps from black to white. In a dark, smooth wall one can see each of them as a line.
            // With a bit of noise, each pixel falls on either side of it, and the line is gone.
            float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
            vec3 noises = fract(noise + vec3(0.0, 1.0 / 3.0, 2.0 / 3.0)) * 2.0 - 1.0;
            noises = sign(noises) * (1.0 - sqrt(1.0 - abs(noises)));
            color.rgb += noises * clamp(color.rgb * 255.0, 0.0, 1.0) * ((u_Image.x < 0.0 ? 1.0 : color.a) * u_Finish.z / 255.0);
        }
    }
    o_Color = color;
    gl_FragDepth = depth;
}
)"

    constexpr const char* MeshCompositeFragment = "#version 450 core\n" PIL_MESH_COMPOSITE;
    constexpr const char* MeshCompositeSamplesFragment = "#version 450 core\n#define SAMPLES\n" PIL_MESH_COMPOSITE;
    constexpr const char* MeshCompositeGlowFragment = "#version 450 core\n#define GLOW\n" PIL_MESH_COMPOSITE;
    constexpr const char* MeshCompositeGlowSamplesFragment = "#version 450 core\n#define GLOW\n#define SAMPLES\n" PIL_MESH_COMPOSITE;

#undef PIL_MESH_COMPOSITE

    // ---- Glow: light that spreads on its way through the lens of an eye ----

    // Light can be so bright that it isn't a number any more. Spread around, a single such pixel would eat the whole picture.
    // Dark corners (CornerShade). First, one distance for each pixel. An average of the samples at an edge would be a place where
    // nothing is, so this takes one of them.
#define PIL_CORNERS "#version 450 core\n" R"(
PIL_PUSH_CONSTANTS Corners
{
    vec4 u_Lens;  // How large a pixel is at a distance of 1, and how to get from depth to distance
    vec4 u_Size;  // Of the picture, whether there is perspective, and how many pixels the radius takes at a distance of 1
    vec4 u_Reach; // The radius and how thick things are, in metres, and the most pixels to go
};
const float Nothing = 60000.0; // Farther away than this is only the sky.

bool IsInside(ivec2 pixel) { return pixel == clamp(pixel, ivec2(0), ivec2(u_Size.xy) - 1); }

float ToDistance(float depth)
{
    return depth <= 0.0 ? 65000.0 : min(u_Size.z > 0.0 ? u_Lens.w / (depth + u_Lens.z) : (depth + u_Lens.z) * u_Lens.w, 65000.0);
}
)"

    constexpr const char* CornerDistancesFragment = PIL_CORNERS R"(
PIL_TEXTURE(0, 0) sampler2D u_Depth;
layout(location = 0) out float o_Distance;
void main() { o_Distance = ToDistance(texelFetch(u_Depth, ivec2(gl_FragCoord.xy), 0).r); }
)";
    constexpr const char* CornerDistancesSamplesFragment = PIL_CORNERS R"(
PIL_TEXTURE(0, 0) sampler2DMS u_Depth;
layout(location = 0) out float o_Distance;
void main() { o_Distance = ToDistance(texelFetch(u_Depth, ivec2(gl_FragCoord.xy), 0).r); }
)";

    // The same picture half as large, and right of it 1/4, 1/8, 1/16 and 1/32 below each other
    constexpr const char* CornerShrinkFragment = PIL_CORNERS R"(
PIL_TEXTURE(0, 0) sampler2D u_Distances;
layout(location = 0) out float o_Distance;

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy), size = ivec2(u_Size.xy), last = size - 1;
    int level = 1;
    if (pixel.x >= size.x / 2)
    {
        pixel.x -= size.x / 2;
        for (level = 2; level < 5 && pixel.y >= size.y >> level; ++level)
            pixel.y -= size.y >> level;
    }
    // Up to 4 x 4 of the pixels that this one stands for. What is far in front of the rest is too thin for a small picture.
    int count = min(1 << level, 4), apart = (1 << level) / count;
    float far[16], most = -65000.0, sum = 0.0, all = 0.0; // A flat camera also sees what is behind it, and that is less than 0 away.
    for (int i = 0; i < count * count; ++i)
    {
        far[i] = texelFetch(u_Distances, min((pixel << level) + ivec2(i % count, i / count) * apart + apart / 2, last), 0).r;
        most = max(most, far[i]);
    }
    for (int i = 0; i < count * count; ++i)
    {
        float counts = clamp(1.25 - (most - far[i]) / u_Reach.x, 0.0, 1.0);
        sum += far[i] * counts;
        all += counts;
    }
    o_Distance = sum / all;
}
)";

    // How much light from all around gets to each place. It looks into three directions there and back, each time along a cut
    // through the picture. What is in the way there hides a part of the half circle above the surface. That is noted in 32 bits,
    // so light can still get past behind thin things (Therrien, Levesque and Gilet, "Screen Space Indirect Lighting with Visibility
    // Bitmask"). Each bit stands for the same amount of light (the integral is from Jimenez, "Practical Realtime Strategies for
    // Accurate Indirect Occlusion").
    constexpr const char* CornerShadeFragment = PIL_CORNERS R"(
PIL_TEXTURE(0, 0) sampler2D u_Distances;
PIL_TEXTURE(0, 1) sampler2D u_Smaller;
layout(location = 0) out vec2 o_Shade;
const float Pi = 3.14159265;

float GetDistance(ivec2 pixel) { return texelFetch(u_Distances, clamp(pixel, ivec2(0), ivec2(u_Size.xy) - 1), 0).r; }

vec3 GetPlace(vec2 pixel, float distance)
{
    vec2 side = (pixel - 0.5 * u_Size.xy) * u_Lens.xy;
    return vec3(u_Size.z > 0.0 ? side * distance : side, distance);
}

// The way from here to the next pixel, on the side that belongs to the same surface. There, the next two lie on a line with this one.
vec3 GetStep(ivec2 pixel, ivec2 way, float distance, vec3 place)
{
    vec4 beside = vec4(GetDistance(pixel - way), GetDistance(pixel - 2 * way), GetDistance(pixel + way), GetDistance(pixel + 2 * way));
    // With perspective, 1 / distance is what grows evenly along a flat surface.
    vec4 even = u_Size.z > 0.0 ? 1.0 / beside : beside;
    float here = u_Size.z > 0.0 ? 1.0 / distance : distance;
    bool isBefore = abs(2.0 * even.x - even.y - here) < abs(2.0 * even.z - even.w - here);
    if (IsInside(pixel - 2 * way) && (isBefore || !IsInside(pixel + 2 * way)))
        return place - GetPlace(vec2(pixel - way) + 0.5, beside.x);
    return GetPlace(vec2(pixel + way) + 0.5, beside.z) - place;
}

// Of up to two angles at once
vec2 Acos(vec2 x)
{
    vec2 a = abs(x), angle = (-0.156583 * a + 0.5 * Pi) * sqrt(max(1.0 - a, 0.0));
    return mix(Pi - angle, angle, greaterThanEqual(x, vec2(0.0)));
}

// What is there. The farther away it is, the smaller is the picture that knows.
vec3 GetThing(ivec2 spot, float pixels)
{
    if (pixels < 16.0)
        return GetPlace(vec2(spot) + 0.5, texelFetch(u_Distances, spot, 0).r);
    int level = min(int(log2(pixels)) - 3, 5);
    ivec2 size = ivec2(u_Size.xy), start = ivec2(0);
    if (level > 1) // Those above it are 1/4, 1/8... as high as the whole picture.
        start = ivec2(size.x / 2, (size.y >> 2) * int(level > 2) + (size.y >> 3) * int(level > 3) + (size.y >> 4) * int(level > 4));
    spot = min(spot >> level, (size >> level) - 1);
    // The middle of those pixels that CornerShrinkFragment has looked at
    return GetPlace((vec2(spot) + 0.5) * float(1 << level) + (level > 2 ? 0.5 : 0.0), texelFetch(u_Smaller, start + spot, 0).r);
}

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy), last = ivec2(u_Size.xy) - 1;
    float distance = GetDistance(pixel);
    o_Shade = vec2(1.0, distance);
    bool hasDepth = u_Size.z > 0.0;
    float reach = u_Size.w / (hasDepth ? distance : 1.0), radius = u_Reach.x;
    if (distance > Nothing || reach < 1.5)
        return;
    float fades = min((reach - 1.5) / 3.0, 1.0);
    if (reach > u_Reach.z)
    {
        radius *= u_Reach.z / reach;
        reach = u_Reach.z;
    }

    vec3 place = GetPlace(gl_FragCoord.xy, distance), toCamera = hasDepth ? -normalize(place) : vec3(0.0, 0.0, -1.0);
    vec3 normal = normalize(cross(GetStep(pixel, ivec2(1, 0), distance, place), GetStep(pixel, ivec2(0, 1), distance, place)));
    if (dot(normal, toCamera) < 0.0)
        normal = -normal;
    place += toCamera * (0.001 * abs(distance)); // Or a surface would be in its own way.

    // The 16 pixels of each 4 x 4 block look into other directions, and the next step mixes them. It is always the same
    // pattern, so nothing flickers.
    float turn = float(((pixel.x + pixel.y & 3) << 2) + (pixel.x & 3)) / 16.0;
    vec2 line = vec2(cos(turn * Pi / 3.0), sin(turn * Pi / 3.0));
    float open = 0.0, all = 0.0;
    for (int i = 0; i < 3; ++i)
    {
        // The golden ratio spreads the steps so that directions next to each other have others.
        vec3 steps = (vec3(0.0, 1.0, 2.0) + fract((float(i) + turn) * (16.0 * 0.618034) + 0.5)) / 3.0;
        steps = max(steps * steps * reach, vec3(1.0, 2.0, 3.0));
        // The surface leans by this angle against the way to the camera, as far as one sees it in this cut.
        vec3 axis = normalize(cross(vec3(line, 0.0), toCamera)), leans = normal - axis * dot(normal, axis);
        float size = max(length(leans), 1e-4), cosine = clamp(dot(leans, toCamera) / size, 0.0, 1.0), sine = sqrt(1.0 - cosine * cosine);
        if (dot(line, leans.xy) - dot(line, toCamera.xy) * dot(toCamera, leans) < 0.0)
            sine = -sine;
        float angle = Acos(vec2(cosine)).x;
        // The light that arrives from the angles between the way to the camera and a is (cos(n) - cos(2 a - n) + 2 a sin(n)) / 4.
        // This is that for both ends of the half circle above the surface.
        vec2 ends = 0.5 * (cosine + vec2(0.5 * Pi + angle, angle - 0.5 * Pi) * abs(sine));
        float before = sine > 0.0 ? ends.y : ends.x, sum = ends.x + ends.y;
        uint hidden = 0u;
        for (int j = 0; j < 6; ++j)
        {
            float side = float(j & 1) * 2.0 - 1.0, far = steps[j >> 1];
            ivec2 spot = pixel + ivec2(round(line * (side * far)));
            vec3 way = GetThing(clamp(spot, ivec2(0), last), far) - place;
            float squared = dot(way, way), ahead = dot(way, toCamera);
            // From where to where it hides the half circle, first as cosines of angles to the camera
            vec2 places = vec2(ahead, ahead - u_Reach.y) * inversesqrt(vec2(squared, squared + u_Reach.y * (u_Reach.y - 2.0 * ahead)) + 1e-9);
            places = clamp(places, side > 0.0 ? -sine : sine, 1.0);
            vec2 light = 0.5 * (cosine * (1.0 - places * places) + side * sine * (Acos(places) - places * sqrt(1.0 - places * places)));
            light = (light * side + before) * (32.0 / sum);
            // What is almost out of reach hides less.
            light.y = mix(light.x, light.y, clamp(3.0 - 3.0 * squared / (radius * radius), 0.0, 1.0));
            ivec2 bits = ivec2(light + 0.5);
            if (IsInside(spot))
                hidden |= bitfieldInsert(0u, ~0u, min(bits.x, bits.y), abs(bits.x - bits.y));
        }
        open += size * sum * (1.0 - float(bitCount(hidden)) / 32.0);
        all += size * sum;
        line = vec2(0.5 * line.x - 0.8660254 * line.y, 0.8660254 * line.x + 0.5 * line.y); // 60 degrees further
    }
    o_Shade.x = mix(1.0, open / all, fades);
}
)";

    // Mixes the 16 directions that neighbours have looked into. The outer pixels of these 5 x 5 count half, so each of the 16 counts
    // the same. Other surfaces don't count.
    constexpr const char* CornerSmoothFragment = PIL_CORNERS R"(
PIL_TEXTURE(0, 0) sampler2D u_Shade;
layout(location = 0) out vec2 o_Shade;

vec2 Get(ivec2 pixel) { return texelFetch(u_Shade, clamp(pixel, ivec2(0), ivec2(u_Size.xy) - 1), 0).rg; }
float ToEven(float distance) { return u_Size.z > 0.0 ? 1.0 / distance : distance; }
float GetSlope(ivec2 pixel, ivec2 way, float here)
{
    float before = here - ToEven(Get(pixel - way).g), after = ToEven(Get(pixel + way).g) - here;
    return IsInside(pixel - way) && (abs(before) < abs(after) || !IsInside(pixel + way)) ? before : after;
}

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec2 middle = Get(pixel);
    o_Shade = middle;
    if (middle.g > Nothing)
        return;
    float here = ToEven(middle.g), slopeX = GetSlope(pixel, ivec2(1, 0), here), slopeY = GetSlope(pixel, ivec2(0, 1), here);
    float near = 0.15 * u_Reach.x + 0.003 * abs(middle.g), sum = 0.0, all = 0.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x)
        {
            vec2 other = Get(pixel + ivec2(x, y));
            float even = here + slopeX * float(x) + slopeY * float(y); // If it was all one flat surface
            float off = abs(other.g - (u_Size.z > 0.0 ? 1.0 / max(even, 1e-6) : even));
            float counts = (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0) * max(1.0 - off / near, 0.0);
            sum += other.r * counts;
            all += counts;
        }
    o_Shade.r = all > 0.0 ? sum / all : middle.r;
}
)";

#define PIL_CLEAN_LIGHT R"(
vec3 Clean(vec3 light)
{
    return min(mix(max(light, 0.0), vec3(0.0), isnan(light)), 60000.0);
}
)"

    // The plain average of the samples. The picture itself averages what they look like (see MeshCompositeSamplesFragment),
    // and that would leave next to nothing of the light of a small lamp.
    constexpr const char* GlowSamplesFragment = "#version 450 core\n" PIL_CLEAN_LIGHT R"(
layout(location = 0) in vec2 v_TexCoord;
PIL_TEXTURE(0, 0) sampler2DMS u_Light;
layout(location = 0) out vec4 o_Color;

void main()
{
    ivec2 pixel = ivec2(v_TexCoord * vec2(textureSize(u_Light)));
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 4; ++i)
        sum += Clean(texelFetch(u_Light, pixel, i).rgb);
    o_Color = vec4(sum * 0.25, 1.0);
}
)";

    // Halves the picture. Looks at 13 places, so that a small lamp doesn't flicker while it moves from one pixel to the
    // next (Jimenez, "Next Generation Post Processing in Call of Duty: Advanced Warfare").
    constexpr const char* GlowShrinkFragment = "#version 450 core\n" PIL_CLEAN_LIGHT R"(
layout(location = 0) in vec2 v_TexCoord;
PIL_TEXTURE(0, 0) sampler2D u_Light;
PIL_PUSH_CONSTANTS Glow
{
    vec4 u_Glow; // The size of a pixel of the larger picture
};
layout(location = 0) out vec4 o_Color;

vec3 Read(float x, float y) { return Clean(textureLod(u_Light, v_TexCoord + vec2(x, y) * u_Glow.xy, 0.0).rgb); }

void main()
{
    vec3 sum = Read(0.0, 0.0) * 0.125;
    sum += (Read(-1.0, -1.0) + Read(1.0, -1.0) + Read(-1.0, 1.0) + Read(1.0, 1.0)) * 0.125;
    sum += (Read(-2.0, 0.0) + Read(2.0, 0.0) + Read(0.0, -2.0) + Read(0.0, 2.0)) * 0.0625;
    sum += (Read(-2.0, -2.0) + Read(2.0, -2.0) + Read(-2.0, 2.0) + Read(2.0, 2.0)) * 0.03125;
    o_Color = vec4(sum, 1.0);
}
)";

    // Doubles the picture and mixes it into the finer one that is there already.
    constexpr const char* GlowSpreadFragment = R"(#version 450 core
layout(location = 0) in vec2 v_TexCoord;
PIL_TEXTURE(0, 0) sampler2D u_Light;
PIL_PUSH_CONSTANTS Glow
{
    vec4 u_Glow; // The size of a pixel of the smaller picture, and how much of it to take
};
layout(location = 0) out vec4 o_Color;

vec3 Read(float x, float y) { return textureLod(u_Light, v_TexCoord + vec2(x, y) * u_Glow.xy, 0.0).rgb; }

void main()
{
    vec3 sum = Read(0.0, 0.0) * 4.0;
    sum += (Read(-1.0, 0.0) + Read(1.0, 0.0) + Read(0.0, -1.0) + Read(0.0, 1.0)) * 2.0;
    sum += Read(-1.0, -1.0) + Read(1.0, -1.0) + Read(-1.0, 1.0) + Read(1.0, 1.0);
    o_Color = vec4(sum / 16.0, u_Glow.z);
}
)";

#undef PIL_CLEAN_LIGHT

} // namespace Pillar::EmbeddedShaders
