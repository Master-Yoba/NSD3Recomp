#version 450
// Bounce light, last pass: the smoothed bounce light, on the full-size picture. The blend makes the
// scene's colour c into c + c * this (DST_COLOR, ONE): each surface takes the light that bounced
// onto it in its own colour, as a lit surface would. Metal's is giapply_fragment; keep in step.
layout(push_constant) uniform Constants { vec4 proj, size, scale; } p;
layout(set = 0, binding = 0) uniform sampler2D gi;
layout(set = 0, binding = 1) uniform sampler2D depthTexture;
layout(location = 0) out vec4 result;

float dist(float d) { return p.proj.w / (d - p.proj.z); }

void main()
{
    ivec2 ip = ivec2(gl_FragCoord.xy);
    float d = texelFetch(depthTexture, ip, 0).r;
    result = vec4(0.0);
    if (d >= 0.99999) return;
    float z = dist(d);
    // The nearest of the four half-size texels round this pixel at about its distance.
    vec2 h = (gl_FragCoord.xy - 0.5) * 0.5;
    ivec2 base = ivec2(floor(h));
    ivec2 last = ivec2(p.size.zw) - 1;
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (int y = 0; y < 2; y++)
    {
        for (int x = 0; x < 2; x++)
        {
            vec4 s = texelFetch(gi, clamp(base + ivec2(x, y), ivec2(0), last), 0);
            vec2 f = 1.0 - abs(h - vec2(base + ivec2(x, y)));
            float w = f.x * f.y * (abs(s.a - z) < 0.05 * z + 0.5 ? 1.0 : 0.02);
            sum += s.rgb * w;
            total += w;
        }
    }
    vec3 add = (total > 0.0 ? sum / total : vec3(0.0)) * p.scale.w;
    // Eased towards 1 (twice as bright) rather than cut off there, so a bright floor does not burn out.
    result = vec4(1.0 - exp(-add), 0.0);
}
