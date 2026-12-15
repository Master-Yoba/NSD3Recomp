#version 450
// Reduce strobing, second pass: the picture times the gain strobe.frag worked out (the blend
// multiplies the colour by this). Metal's is strobeapply_fragment in src/gfx/metal/nvn_metal.mm.
layout(set = 0, binding = 0) uniform sampler2D state;
layout(location = 0) out vec4 result;

void main()
{
    float gain = texelFetch(state, ivec2(0), 0).r;
    result = vec4(vec3(gain), 1.0);
}
