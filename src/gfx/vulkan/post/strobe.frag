#version 450
// Reduce strobing (setting reduce_strobing, Mods: Accessibility), first pass: one pixel that
// keeps the picture's brightness. It averages a small copy of the 3D picture (blitted down by
// vk_post.cpp) and compares it with how bright the last frames looked: a sudden jump (lightning,
// a big blast, a flash) is held to at most a quarter above that, and the brightness it is
// allowed rises over about half a second, so a lasting change still comes through, smoothly.
// Writes the gain (in the picture's own units) to red and the new brightness to green; the
// second pass (strobeapply.frag) multiplies the picture by the gain. Metal's is strobe_fragment
// in src/gfx/metal/nvn_metal.mm; keep the two in step.
// a: seconds since the last frame, 1 to start again, strength 0-1, 1 when the copy is linear.
layout(push_constant) uniform Constants { vec4 a; } p;
layout(set = 0, binding = 0) uniform sampler2D small;
layout(set = 0, binding = 1) uniform sampler2D history;
layout(location = 0) out vec4 result;

void main()
{
    ivec2 n = textureSize(small, 0);
    float sum = 0.0;
    for (int y = 0; y < n.y; y++)
    {
        for (int x = 0; x < n.x; x++)
        {
            float l = dot(texelFetch(small, ivec2(x, y), 0).rgb, vec3(0.2126, 0.7152, 0.0722));
            sum += p.a.w > 0.5 ? sqrt(l) : l;      // about as bright as it looks
        }
    }
    float seen = sum / float(n.x * n.y);
    float before = p.a.y > 0.5 ? seen : texelFetch(history, ivec2(0), 0).g;
    float allowed = before * 1.25 + 0.04;
    float gain = seen > allowed ? allowed / seen : 1.0;
    gain = mix(1.0, gain, clamp(p.a.z, 0.0, 1.0));
    float shown = seen * gain;
    float rate = 1.0 - exp(-p.a.x / (shown > before ? 0.5 : 0.1));
    float next = mix(before, shown, rate);
    result = vec4(p.a.w > 0.5 ? gain * gain : gain, next, seen, 1.0);
}
