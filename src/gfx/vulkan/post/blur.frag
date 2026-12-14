#version 450
// Spell glow, second pass: a wide blur of emit.frag's image, one direction at a time (scale.z: 0
// across, 1 down), so the light a spell gives off spreads round it. Metal's is blur_fragment.
layout(push_constant) uniform Constants { vec4 proj, size, scale; } p;
layout(set = 0, binding = 0) uniform sampler2D source;
layout(location = 0) out vec4 result;

void main()
{
    vec2 texel = 1.0 / p.size.zw;
    vec2 uv = gl_FragCoord.xy * texel;
    vec2 step = p.scale.z < 0.5 ? vec2(texel.x, 0.0) : vec2(0.0, texel.y);
    // 13 linear reads three texels apart: about 40 quarter-size texels (160 pixels) each way, so
    // the light reaches well past the effect, the way a real fire's does.
    vec4 sum = vec4(0.0);
    float total = 0.0;
    for (int i = -6; i <= 6; i++)
    {
        float w = exp(-float(i * i) / 24.0);
        sum += texture(source, uv + step * (float(i) * 3.0 + 0.5)) * w;
        total += w;
    }
    result = sum / total;
}
