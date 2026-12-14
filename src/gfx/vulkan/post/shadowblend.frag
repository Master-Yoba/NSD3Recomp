#version 450
// Light shadows, second pass: smooths what shadows.frag worked out (it steps towards each light
// from a different place in every pixel, so its edges are grainy) over 5x5 pixels at about the
// same distance, then is multiplied into the scene's colour by the blend (the colour times this).
// Drawn into the multisampled picture as well as the game's own when MSAA is on. Metal's is
// shadowblend_fragment in src/gfx/metal/nvn_metal.mm; keep the two in step.
layout(push_constant) uniform Constants { vec4 proj, size, reach; vec4 light[4]; uvec4 color; } p;
layout(set = 0, binding = 0) uniform sampler2D shadow;
layout(set = 0, binding = 1) uniform sampler2D depthTexture;
layout(location = 0) out vec4 result;

float dist(float d) { return p.proj.w / (d - p.proj.z); }

void main()
{
    ivec2 ip = ivec2(gl_FragCoord.xy);
    ivec2 last = ivec2(p.size.xy) - 1;
    float z = dist(texelFetch(depthTexture, ip, 0).r);
    float tolerance = 0.03 * z + 0.2;
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (int y = -2; y <= 2; y++)
    {
        for (int x = -2; x <= 2; x++)
        {
            ivec2 q = clamp(ip + ivec2(x, y), ivec2(0), last);
            float w = (3.0 - abs(float(x)) * 0.5) * (3.0 - abs(float(y)) * 0.5);
            w *= abs(dist(texelFetch(depthTexture, q, 0).r) - z) < tolerance ? 1.0 : 0.0;
            sum += texelFetch(shadow, q, 0).rgb * w;
            total += w;
        }
    }
    result = vec4(total > 0.0 ? sum / total : texelFetch(shadow, ip, 0).rgb, 1.0);
}
