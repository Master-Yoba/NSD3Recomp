#version 450
// Light shadows (src/mods/light_shadows.cpp): for each of up to four lights, steps through the
// depth buffer from the pixel towards the light; where something stands in the way, takes off
// about the share of the pixel's light that light gave it. Writes what the pixel keeps (1 where
// nothing is shadowed) into an image of its own, which shadowblend.frag smooths and multiplies
// into the scene. Metal's is kShadowSource in
// src/gfx/metal/nvn_metal.mm; keep the two in step.
// proj: _11, _22, _33 (signed), _43; size: the 3D picture's width and height (in the depth
// buffer and the colour target alike), strength, light count; reach: how far a shadow reaches,
// how thick a thing is taken to be (world units), boost (1, or more for a stronger look); light: view position, radius
// (negative for the hero's own light, which the hero's body stands under); color: each
// light's RGB, 0 to 2 in 8 bits each.
layout(push_constant) uniform Constants { vec4 proj, size, reach; vec4 light[4]; uvec4 color; } p;
layout(set = 0, binding = 1) uniform sampler2D depthTexture;
layout(location = 0) out vec4 result;

float dist(float d) { return p.proj.w / (d - p.proj.z); }
float depthat(vec2 px)
{
    ivec2 ip = ivec2(clamp(px, vec2(0.0), p.size.xy - 1.0));
    return texelFetch(depthTexture, ip, 0).r;
}
// View-space position of the pixel at px (pixel units) with depth d, and back.
vec3 viewpos(vec2 px, float d)
{
    vec2 uv = px / p.size.xy;
    float t = dist(d);
    return vec3((uv.x * 2.0 - 1.0) * t / p.proj.x, (1.0 - uv.y * 2.0) * t / p.proj.y, t);
}
vec2 topixel(vec3 v)
{
    vec2 ndc = vec2(v.x * p.proj.x, v.y * p.proj.y) / v.z;
    return vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * p.size.xy;
}
float noise(vec2 q) { return fract(52.9829189 * fract(dot(q, vec2(0.06711056, 0.00583715)))); }

void main()
{
    vec2 px = floor(gl_FragCoord.xy) + 0.5;
    result = vec4(1.0);
    float d = depthat(px);
    if (d >= 0.99999) return;
    vec3 P = viewpos(px, d);
    int n = int(p.size.w);
    bool near = false;
    for (int i = 0; i < n; i++)
    {
        if (distance(P, p.light[i].xyz) < abs(p.light[i].w)) near = true;
    }
    if (!near) return;

    // The surface's facing from the neighbouring depths (the flatter side, as ao.frag).
    vec3 r = viewpos(px + vec2(1, 0), depthat(px + vec2(1, 0)));
    vec3 l = viewpos(px - vec2(1, 0), depthat(px - vec2(1, 0)));
    vec3 u = viewpos(px - vec2(0, 1), depthat(px - vec2(0, 1)));
    vec3 dn = viewpos(px + vec2(0, 1), depthat(px + vec2(0, 1)));
    vec3 dx = abs(r.z - P.z) < abs(P.z - l.z) ? r - P : P - l;
    vec3 dy = abs(dn.z - P.z) < abs(P.z - u.z) ? dn - P : P - u;
    vec3 N = normalize(cross(dx, dy));
    if (dot(N, -P) < 0.0) N = -N;

    float jitter = noise(gl_FragCoord.xy);
    vec3 lost = vec3(0.0);
    const int kSteps = 12;
    for (int i = 0; i < n; i++)
    {
        vec3 L = p.light[i].xyz - P;
        float len = length(L);
        float radius = abs(p.light[i].w);
        if (len >= radius || len < 0.25) continue;
        vec3 dir = L / len;
        float facing = dot(N, dir);
        if (facing <= 0.05) continue;       // turned away: this light never reached it
        float atten = 1.0 - len / radius;
        uint packed = p.color[i];
        vec3 col = vec3(float(packed & 255u), float((packed >> 8) & 255u), float((packed >> 16) & 255u)) * (2.0 / 255.0);
        // Stronger settings (boost above 1) fall off more slowly with distance as well.
        float boost = max(p.reach.z, 1.0);
        vec3 share = col * ((boost > 1.0 ? atten : atten * atten) * facing * boost);
        if (max(share.r, max(share.g, share.b)) < 0.02) continue;
        // Off the surface a little, so it doesn't shadow itself.
        vec3 start = P + N * (0.02 * P.z + 0.1);
        // Stopping short of the light: what holds it (a hand round a torch, the hero's whole body
        // under their own light) is not taken to block it, or a hero would darken the ground all
        // round them.
        float reach = min(len - (p.light[i].w < 0.0 ? 10.0 : 3.0), p.reach.x);
        if (reach < 0.5) continue;
        float blocked = 0.0;
        for (int s = 0; s < kSteps; s++)
        {
            // More steps near the pixel, where contact shadows are sharpest.
            float f = (float(s) + jitter) / float(kSteps);
            float t = reach * f * f;
            vec3 S = start + dir * t;
            if (S.z <= 0.5) break;
            vec2 sp = topixel(S);
            if (any(lessThan(sp, vec2(0.0))) || any(greaterThanEqual(sp, p.size.xy))) break;
            float sz = dist(depthat(sp));
            float behind = S.z - sz;
            if (behind > 0.01 * S.z + 0.05 && behind < p.reach.y)
            {
                blocked = 1.0 - 0.5 * f;    // softer the further the blocker
                break;
            }
        }
        lost += blocked * share;
    }
    // Never more than about two thirds of the light taken: a shadow, not a black hole.
    result.rgb = 1.0 - p.size.z * clamp(lost, 0.0, 0.65);
}
