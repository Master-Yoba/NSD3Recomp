#version 450
// Spell glow, last pass: the light the see-through layers gave off last frame lights the solid
// world round it this frame, before they are drawn again. Added to the scene (ONE, ONE), so even
// a dark floor lights up in the fire's colour: a tight part (the light barely blurred, close round
// the effect) and a wide one (blurred both ways, reaching further). Light is kept to surfaces at
// about the distance it came from. Metal's is glow_fragment.
layout(push_constant) uniform Constants { vec4 proj, size, scale; } p;
layout(set = 0, binding = 0) uniform sampler2D glow;              // wide
layout(set = 0, binding = 1) uniform sampler2D depthTexture;
layout(set = 0, binding = 2) uniform sampler2D tight;            // barely blurred
layout(location = 0) out vec4 result;

float dist(float d) { return p.proj.w / (d - p.proj.z); }

void main()
{
    ivec2 ip = ivec2(gl_FragCoord.xy);
    float d = texelFetch(depthTexture, ip, 0).r;
    result = vec4(0.0);
    if (d >= 0.99999) return;
    float z = dist(d);
    vec2 uv = gl_FragCoord.xy / p.size.xy;
    vec4 e = texture(glow, uv) * 1.2 + texture(tight, uv) * 0.4;
    float lum = dot(e.rgb, vec3(0.3, 0.59, 0.11));
    if (lum < 0.002) return;
    float from = e.a / lum;
    float near = exp(-abs(z - from) / (0.1 * z + 4.0));
    // A very bright source (a glowing statue, a big fire) adds at most this much, so it lights
    // what is round it rather than blowing it out.
    vec3 add = e.rgb * (0.8 * p.scale.w * near);
    float most = max(add.r, max(add.g, add.b));
    if (most > 0.3) add *= 0.3 / most;
    result = vec4(add, 0.0);
}
