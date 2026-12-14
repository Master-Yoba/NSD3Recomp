#version 450
// Spell glow, last pass: the blurred light the see-through layers gave off last frame lights the
// solid world round it this frame, before they are drawn again. The blend makes the scene's colour
// c into c + c * this (DST_COLOR, ONE), so surfaces brighten in the light's colour by their own.
// Light is kept to surfaces at about the distance it came from. Metal's is glow_fragment.
layout(push_constant) uniform Constants { vec4 proj, size, scale; } p;
layout(set = 0, binding = 0) uniform sampler2D glow;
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
    vec4 e = texture(glow, gl_FragCoord.xy / p.size.xy);
    float lum = dot(e.rgb, vec3(0.3, 0.59, 0.11));
    if (lum < 0.002) return;
    float from = e.a / lum;
    float near = exp(-abs(z - from) / (0.1 * z + 4.0));
    result = vec4(clamp(e.rgb * (p.scale.w * near), 0.0, 1.0), 0.0);
}
