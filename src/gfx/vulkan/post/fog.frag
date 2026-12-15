#version 450
// Light fog (src/mods/light_shadows.cpp): the air round each of up to four lights glows in its
// colour. For each pixel, the ray from the eye to the surface (or far off, for the sky) is followed
// through each light's sphere, with the glow fading from the centre to nothing at the radius; the
// sum along the ray has a closed form. Shafts: what stands between the eye and a light (a pillar,
// a wall's edge, a monster) is found by stepping across the picture from the pixel towards the
// light, and the glow is cut where it is; so light falls in beams round things. The blend adds the result to the scene
// (ONE, ONE). Metal's is fog_fragment in src/gfx/metal/nvn_metal.mm; keep the two in step.
// proj, light, color: as shadows.frag; size: the 3D picture's width and height, strength, light count.
layout(push_constant) uniform Constants { vec4 proj, size, reach; vec4 light[4]; uvec4 color; } p;
layout(set = 0, binding = 1) uniform sampler2D depthTexture;
layout(location = 0) out vec4 result;

float dist(float d) { return p.proj.w / (d - p.proj.z); }
float noise(vec2 q) { return fract(52.9829189 * fract(dot(q, vec2(0.06711056, 0.00583715)))); }

void main()
{
    vec2 px = floor(gl_FragCoord.xy) + 0.5;
    float d = texelFetch(depthTexture, ivec2(px), 0).r;
    vec2 uv = px / p.size.xy;
    // The view-space point on the surface at distance 1 ahead, and how far ahead the surface is.
    vec3 at1 = vec3((uv.x * 2.0 - 1.0) / p.proj.x, (1.0 - uv.y * 2.0) / p.proj.y, 1.0);
    float ahead = d >= 0.99999 ? 2000.0 : dist(d);
    float len = length(at1);
    vec3 dir = at1 / len;
    float far = ahead * len;            // along the ray
    vec3 sum = vec3(0.0);
    int n = int(p.size.w);
    float jitter = noise(gl_FragCoord.xy);
    for (int i = 0; i < n; i++)
    {
        vec3 L = p.light[i].xyz;
        float r = abs(p.light[i].w);
        float b = dot(dir, L);              // where along the ray it passes closest
        float c2 = dot(L, L) - b * b;       // that distance, squared
        float r2 = r * r;
        if (c2 >= r2) continue;
        float h = sqrt(r2 - c2);
        // Inside the sphere from u0 to u1 (u: along the ray from the closest point), clipped to the
        // part between the eye and the surface.
        float u0 = max(-h, -b);
        float u1 = min(h, far - b);
        if (u1 <= u0) continue;
        // Glow (1 - (c^2 + u^2) / r^2)^2: full at the centre, falling fast, 0 at the edge, so a
        // halo hugs the light. Its sum over u, over the radius: a ray through the middle gets 16/15.
        float A = 1.0 - c2 / r2, B = 1.0 / r2;
        float s = (A * A * (u1 - u0) - 2.0 * A * B * (u1 * u1 * u1 - u0 * u0 * u0) / 3.0 +
                   B * B * (u1 * u1 * u1 * u1 * u1 - u0 * u0 * u0 * u0 * u0) / 5.0) / r;
        uint packed = p.color[i];
        vec3 col = vec3(float(packed & 255u), float((packed >> 8) & 255u), float((packed >> 16) & 255u)) * (2.0 / 255.0);
        // How much of the way from here to the light, across the picture, is clear: a step finds
        // something in the way when the depth there is nearer than the light by a margin.
        float clear = 1.0;
        if (L.z > 0.5)
        {
            vec2 lp = vec2(L.x * p.proj.x / L.z * 0.5 + 0.5, 0.5 - L.y * p.proj.y / L.z * 0.5) * p.size.xy;
            const int kSteps = 8;
            float blocked = 0.0;
            for (int k = 0; k < kSteps; k++)
            {
                vec2 q = mix(px, lp, (float(k) + jitter) / float(kSteps));
                if (any(lessThan(q, vec2(0.0))) || any(greaterThanEqual(q, p.size.xy))) continue;
                float qd = texelFetch(depthTexture, ivec2(q), 0).r;
                if (qd < 0.99999 && dist(qd) < L.z - 0.15 * r) blocked += 1.0;
            }
            clear = 1.0 - blocked / float(kSteps);
        }
        // A huge light (a portal, a lit area) is not that much thicker air: weaker per unit than a candle.
        sum += col * (s * clear * min(1.0, 25.0 / r));
    }
    // Never more than about 0.2 added, eased towards it, so dark corners stay dark and several
    // lights or a bright one never turn the air white.
    vec3 add = sum * (0.075 * p.size.z);
    result = vec4(0.2 * (1.0 - exp(-add / 0.2)), 0.0);
}
