#version 450
// HDR tone map (src/mods/light_shadows.cpp D3ModToneMap; setting hdr): with the scene drawn in 16-bit
// float colour, light that added up past white (stacked fire, spells, glows) is still there. Up to
// `knee` nothing changes; above it, each pixel's brightest channel is eased towards white along a
// curve that never quite reaches it, keeping the pixel's hue, so a bright fire keeps its colour and
// its detail instead of clipping to a flat yellow-white. Drawn from a copy of the scene (`source`)
// back over it. Metal's is tone_fragment in src/gfx/metal/nvn_metal.mm; keep the two in step.
// size: the 3D picture's width and height, knee, unused.
layout(push_constant) uniform Constants { vec4 size; } p;
layout(set = 0, binding = 0) uniform sampler2D source;
layout(location = 0) out vec4 result;

void main()
{
    vec4 c = texelFetch(source, ivec2(gl_FragCoord.xy), 0);
    vec3 rgb = max(c.rgb, vec3(0.0));
    float m = max(rgb.r, max(rgb.g, rgb.b));
    float knee = p.size.z;
    if (m > knee)
    {
        float room = 1.0 - knee;
        float eased = knee + room * (1.0 - exp(-(m - knee) / room));
        rgb *= eased / m;
    }
    result = vec4(rgb, c.a);
}
