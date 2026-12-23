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

    // Shared by the vertex and fragment stages of every mesh pipeline.
#define PIL_MESH_BLOCKS R"(
PIL_UNIFORM_BUFFER(0, 0) Scene
{
    mat4 u_ViewProjection;
    vec4 u_Camera;       // Position and 1, or for a camera without perspective the way to it and 0.
    vec4 u_ToLight;
    vec4 u_LightColor;
    vec4 u_AmbientColor;
};

PIL_PUSH_CONSTANTS Material
{
    vec4 u_BaseColor;
    vec4 u_Emissive;     // w: alpha below which cut-out pixels are missing.
    vec4 u_Surface;      // Metallic, roughness, strength of the normal map (0 without one),
                         // and 1 for unlit, 2 for two-sided or 3 for both.
    vec4 u_TexCoord;     // Scale, then offset.
};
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

layout(location = 0) out vec2 v_TexCoord;
#ifdef OBJECT_NUMBERS
layout(location = 1) flat out int v_Object;
#else
layout(location = 1) out vec3 v_Position;
layout(location = 2) out vec3 v_Normal;
#endif

void main()
{
    vec4 local = vec4(a_Position, 1.0);
    vec3 position = vec3(dot(a_Row0, local), dot(a_Row1, local), dot(a_Row2, local));
    v_TexCoord = a_TexCoord * u_TexCoord.xy + u_TexCoord.zw;
    gl_Position = u_ViewProjection * vec4(position, 1.0);

#ifdef OBJECT_NUMBERS
    v_Object = a_Object;
#else
    v_Position = position;
    // Stretching an object must tilt its normals the other way, or they stop pointing away from
    // the surface. These cross products do that. Mirroring flips them, so flip them back.
    vec3 x = cross(a_Row1.xyz, a_Row2.xyz);
    vec3 y = cross(a_Row2.xyz, a_Row0.xyz);
    vec3 z = cross(a_Row0.xyz, a_Row1.xyz);
    v_Normal = vec3(dot(x, a_Normal), dot(y, a_Normal), dot(z, a_Normal)) * (dot(a_Row0.xyz, x) < 0.0 ? -1.0 : 1.0);
#endif
}
)"

    constexpr const char* MeshVertex = "#version 450 core\n" PIL_MESH_VERTEX;
    constexpr const char* MeshNumberVertex = "#version 450 core\n#define OBJECT_NUMBERS\n" PIL_MESH_VERTEX;

#define PIL_MESH_FRAGMENT PIL_MESH_BLOCKS R"(
layout(location = 0) in vec2 v_TexCoord;
layout(location = 1) in vec3 v_Position;
layout(location = 2) in vec3 v_Normal;

PIL_TEXTURE(1, 0) sampler2D u_BaseColorTexture;
PIL_TEXTURE(1, 1) sampler2D u_MetallicRoughnessTexture;
PIL_TEXTURE(1, 2) sampler2D u_NormalTexture;
PIL_TEXTURE(1, 3) sampler2D u_EmissiveTexture;

layout(location = 0) out vec4 o_Color;

vec3 ToLinear(vec3 color)
{
    return mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)), greaterThan(color, vec3(0.04045)));
}

// Finds which way the texture runs across the surface from how both change between neighbouring
// pixels, so meshes don't have to store it.
vec3 ApplyNormalMap(vec3 normal)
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
    return normalize((right * slope.x + up * slope.y) * side * inversesqrt(size) + normal * height);
}

void main()
{
    vec4 baseColor = texture(u_BaseColorTexture, v_TexCoord);
    baseColor = vec4(ToLinear(baseColor.rgb), baseColor.a) * u_BaseColor;
#ifdef CUTOUT
    if (baseColor.a < u_Emissive.w)
        discard;
#endif
    int flags = int(u_Surface.w);
    vec3 color = baseColor.rgb;

    if ((flags & 1) == 0)
    {
        vec2 surface = texture(u_MetallicRoughnessTexture, v_TexCoord).bg * u_Surface.xy;
        float metallic = surface.x;
        float roughness = clamp(surface.y, 0.045, 1.0); // A perfect mirror would only flicker.

        vec3 toCamera = normalize(u_Camera.xyz - v_Position * u_Camera.w);
        vec3 normal = normalize(v_Normal);
        if ((flags & 2) != 0 && dot(normal, toCamera) < 0.0)
            normal = -normal;
        if (u_Surface.z > 0.0)
            normal = ApplyNormalMap(normal);

        // Metals tint what they mirror and have no colour of their own. Everything else mirrors 4 %.
        vec3 diffuse = baseColor.rgb * (1.0 - metallic);
        vec3 mirrored = mix(vec3(0.04), baseColor.rgb, metallic);

        vec3 halfway = normalize(u_ToLight.xyz + toCamera);
        float toLight = clamp(dot(normal, u_ToLight.xyz), 0.0, 1.0);
        float toEye = max(dot(normal, toCamera), 1e-4);
        float toHalf = clamp(dot(normal, halfway), 0.0, 1.0);
        float eyeToHalf = clamp(dot(toCamera, halfway), 0.0, 1.0);

        // GGX highlight with Smith shadowing (Hammon's approximation) and Schlick's Fresnel.
        float a = roughness * roughness;
        float spread = (toHalf * a * a - toHalf) * toHalf + 1.0;
        float highlight = a * a / (spread * spread);
        float visibility = 0.5 / mix(2.0 * toLight * toEye, toLight + toEye, a);
        vec3 fresnel = mirrored + (1.0 - mirrored) * pow(1.0 - eyeToHalf, 5.0);
        vec3 direct = (diffuse * (1.0 - fresnel) + highlight * visibility * fresnel) * toLight * u_LightColor.rgb;

        // The sky is brighter than the ground. The mirrored part is Karis' approximation.
        vec4 fit = roughness * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
        float grazing = min(fit.x * fit.x, exp2(-9.28 * toEye)) * fit.x + fit.y;
        vec2 sky = vec2(-1.04, 1.04) * grazing + fit.zw;
        float fromSky = 0.75 + 0.25 * normal.y;
        float mirroredSky = 0.75 + 0.25 * reflect(-toCamera, normal).y;
        vec3 ambient = (diffuse * fromSky + (mirrored * sky.x + sky.y) * mirroredSky) * u_AmbientColor.rgb;

        color = direct + ambient;
    }

    color += ToLinear(texture(u_EmissiveTexture, v_TexCoord).rgb) * u_Emissive.rgb;
#ifdef SEE_THROUGH
    o_Color = vec4(color * baseColor.a, baseColor.a);
#else
    o_Color = vec4(color, 1.0);
#endif
}
)"

    constexpr const char* MeshSolidFragment = "#version 450 core\n" PIL_MESH_FRAGMENT;
    constexpr const char* MeshCutoutFragment = "#version 450 core\n#define CUTOUT\n" PIL_MESH_FRAGMENT;
    constexpr const char* MeshSeeThroughFragment = "#version 450 core\n#define SEE_THROUGH\n" PIL_MESH_FRAGMENT;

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

#undef PIL_MESH_FRAGMENT
#undef PIL_MESH_VERTEX
#undef PIL_MESH_BLOCKS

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

    constexpr const char* MeshCompositeFragment = R"(#version 450 core

layout(location = 0) in vec2 v_TexCoord;

PIL_PUSH_CONSTANTS Composite
{
    vec4 u_HasAlpha; // x: 0 when the colour has no alpha. Then depth says where there is a mesh.
};

PIL_TEXTURE(0, 0) sampler2D u_Color;
PIL_TEXTURE(0, 1) sampler2D u_Depth;

layout(location = 0) out vec4 o_Color;

void main()
{
    vec4 color = texture(u_Color, v_TexCoord);
    float depth = texture(u_Depth, v_TexCoord).r;
    if (u_HasAlpha.x == 0.0)
        color.a = depth > 0.0 ? 1.0 : 0.0;
    if (color.a <= 0.0)
        discard;

    // Leaves everything up to 0.8 as it is and squeezes what is brighter into the rest, so bright
    // spots keep their colour and shape instead of turning into flat patches. Extremely bright
    // ones fade to white. This is the curve of the Khronos PBR Neutral tone mapper, except that
    // colours a screen can show don't fade at all.
    vec3 light = color.rgb / color.a;
    float peak = max(max(light.r, light.g), light.b);
    if (peak > 0.8)
    {
        float squeezed = 1.0 - 0.04 / (peak - 0.6);
        light = mix(light * (squeezed / peak), vec3(squeezed), 1.0 - 1.0 / (0.15 * max(peak - 1.0, 0.0) + 1.0));
    }
    light = mix(light * 12.92, 1.055 * pow(light, vec3(1.0 / 2.4)) - 0.055, greaterThan(light, vec3(0.0031308)));

    o_Color = vec4(light * color.a, color.a);
    gl_FragDepth = depth;
}
)";

} // namespace Pillar::EmbeddedShaders