#pragma once

// The sky over the street, and the water on the road that mirrors it. For SunsetBackdrop, which paints it wherever the
// scene left the picture empty. The sun goes down at the end of the road (-Z).
inline constexpr const char* DuskSky = R"(#version 450 core
layout(location = 0) in vec2 v_TexCoord;
layout(location = 0) out vec4 o_Color;
PIL_TEXTURE(0, 0) sampler2D u_Scene;
PIL_PUSH_CONSTANTS Camera
{
    mat4 u_InverseViewProjection;
    vec4 u_Eye; // xyz position, w: 0 is a dark wall, else 1 + the seconds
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
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}

// Noise over noise, each layer turned a little so that no grid shows
float layers(vec2 p, int count)
{
    float sum = 0.0, weight = 0.5, all = 0.0;
    for (int i = 0; i < count; ++i)
    {
        sum += weight * noise(p);
        all += weight;
        weight *= 0.56;
        p = mat2(1.62, 1.18, -1.18, 1.62) * p + 7.3;
    }
    return sum / all;
}

const vec3 Sun = normalize(vec3(-0.012, 0.022, -1.0));

// Without the clouds: orange at the horizon, then violet, then night. Brightest where the sun is
vec3 clearSky(vec3 ray)
{
    float up = max(ray.y, 0.0);
    float towards = 0.5 + 0.5 * dot(normalize(ray.xz), normalize(Sun.xz)); // 1: the side of the sun
    float reach = mix(0.62, 1.0, towards); // On that side the light goes up higher.
    up /= reach;
    vec3 sky = mix(vec3(1.0, 0.63, 0.12), vec3(0.93, 0.42, 0.12), smoothstep(0.0, 0.10, up));
    sky = mix(sky, vec3(0.62, 0.27, 0.36), smoothstep(0.07, 0.24, up));
    sky = mix(sky, vec3(0.24, 0.14, 0.44), smoothstep(0.18, 0.40, up));
    sky = mix(sky, vec3(0.085, 0.065, 0.26), smoothstep(0.34, 0.66, up));
    return sky * mix(0.86, 1.0, towards);
}

vec3 skyOf(vec3 ray, int detail)
{
    float up = max(ray.y, 0.0), time = max(u_Eye.w - 1.0, 0.0);
    float fromSun = length(ray - Sun);
    vec3 sky = clearSky(ray) + vec3(0.50, 0.38, 0.16) * exp(-fromSun * 7.0);

    // A ceiling of clouds. They get flatter and closer together towards the horizon.
    vec2 p = ray.xz / (up + 0.085);
    p = p * vec2(0.62, 0.95) + vec2(0.006, 0.010) * time;
    float bend = layers(p * 0.45 + 3.1, 2);
    float heap = layers(p + 1.5 * bend, detail);
    float cloud = smoothstep(0.475, 0.535, heap + 0.22 * (bend - 0.5));
    // The side that the light falls on
    float ahead = layers(p + 1.5 * bend + vec2(0.03, -0.20), detail);
    float edge = smoothstep(-0.06, 0.13, heap - ahead);

    // Violet and blue against the bright horizon, further up with orange edges, and blue in the night
    float low = 1.0 - smoothstep(0.05, 0.26, up), high = smoothstep(0.42, 0.80, up);
    vec3 shade = mix(vec3(0.055, 0.17, 0.60), vec3(0.42, 0.20, 0.42), low);
    vec3 light = mix(vec3(0.95, 0.44, 0.17), vec3(0.99, 0.58, 0.15), low);
    light = mix(light, vec3(0.10, 0.26, 0.72), high);
    shade = mix(shade, vec3(0.06, 0.08, 0.34), high);
    vec3 lit = mix(shade, light, edge * mix(0.95, 0.55, low));
    sky = mix(sky, lit, cloud * mix(0.90, 0.80, low));

    // The sun itself, half behind the trees at the end of the road
    float disc = 1.0 - smoothstep(0.030, 0.0325, fromSun);
    return mix(sky, vec3(1.0, 0.93, 0.62), disc);
}

vec3 road(vec2 p, float distance, vec3 ray)
{
    // Asphalt: dark, with grain, patches and a few cracks
    float far = smoothstep(25.0, 110.0, distance);
    float patches = layers(p * vec2(0.45, 0.20) + 11.0, 3);
    float grain = mix(noise(p * 31.0), 0.5, smoothstep(6.0, 22.0, distance));
    float crack = abs(layers(p * vec2(0.8, 0.5) + 40.0, 4) - 0.5);
    crack = (1.0 - smoothstep(0.0, 0.012 + 0.0006 * distance, crack)) * (1.0 - smoothstep(12.0, 45.0, distance));
    vec3 asphalt = vec3(0.095, 0.075, 0.20) * (0.65 + 0.7 * patches) * (0.75 + 0.5 * grain) * (1.0 - 0.6 * crack);

    // Water stands in the low places: long ones along the road, more of it towards the kerbs
    float hollow = layers(p * vec2(0.50, 0.21) + 2.7, 6) + 0.045 * smoothstep(4.0, 8.6, abs(p.x));
    float width = 0.0025 + 0.0011 * distance;
    float puddle = smoothstep(0.545 - width, 0.545 + width, hollow);
    puddle = mix(puddle, 0.36, far);
    float rim = smoothstep(0.500, 0.540, hollow) * (1.0 - puddle); // Wet asphalt around it is darker.
    asphalt *= 1.0 - 0.45 * rim;

    // What it mirrors, moved a little by the wind
    float time = max(u_Eye.w - 1.0, 0.0);
    vec2 ripple = vec2(noise(p * vec2(5.0, 2.2) + time * 0.7), noise(p * vec2(4.0, 2.6) - time * 0.6 + 19.0)) - 0.5;
    // Real water close to the feet would show the dark sky high above. In the drawing it shows the bright horizon, so
    // this water lies a little askew.
    vec3 mirrored = normalize(vec3(ray.x, -ray.y * 0.42, ray.z) + vec3(ripple.x, 0.0, ripple.y) * 0.05 + vec3(0.0, abs(ripple.x) * 0.05, 0.0));
    float grazing = pow(1.0 - clamp(-ray.y, 0.0, 1.0), 5.0);
    vec3 water = skyOf(mirrored, 3) * mix(0.72, 1.0, grazing);
    // The wet road itself mirrors as well, but like frosted glass: only the light of the horizon, far away
    asphalt += clearSky(normalize(vec3(ray.x, 0.10 - ray.y, ray.z))) * grazing * 0.30;
    return mix(asphalt, water, puddle * 0.92);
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
        world = t < 260.0 ? road(u_Eye.xz + ray.xz * t, t, ray) : skyOf(normalize(vec3(ray.x, max(ray.y, 0.0), ray.z)), 7);
    o_Color = vec4(scene.rgb + world * (1.0 - scene.a), 1.0);
}
)";
