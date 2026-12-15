#version 450
// Bounce light, second pass: smooths gi.frag's half-size image one way at a time (scale.z: 0
// across, 1 down), only over pixels at about the same distance, so the light does not leak across
// edges. Every pixel is read: a step of two would leave the gather's sampling pattern in the
// picture as a fine crosshatch. Metal's is giblur_fragment; keep the two in step.
layout(push_constant) uniform Constants { vec4 proj, size, scale; } p;
layout(set = 0, binding = 0) uniform sampler2D source;
layout(location = 0) out vec4 result;

void main()
{
    ivec2 ip = ivec2(gl_FragCoord.xy);
    ivec2 last = ivec2(p.size.zw) - 1;
    vec4 centre = texelFetch(source, ip, 0);
    float z = centre.a;
    float tolerance = 0.04 * z + 0.5;
    ivec2 stepv = p.scale.z < 0.5 ? ivec2(1, 0) : ivec2(0, 1);
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (int i = -8; i <= 8; i++)
    {
        vec4 s = texelFetch(source, clamp(ip + stepv * i, ivec2(0), last), 0);
        float w = exp(-float(i * i) / 32.0) * (abs(s.a - z) < tolerance ? 1.0 : 0.0);
        sum += s.rgb * w;
        total += w;
    }
    result = vec4(total > 0.0 ? sum / total : centre.rgb, z);
}
