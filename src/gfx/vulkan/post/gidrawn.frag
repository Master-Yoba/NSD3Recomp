#version 450
// Bounce light (gi.frag): the scene once its see-through layers are drawn, kept at half size (each
// pixel the top left one of its 2x2) for the next frame's gather. Metal's is gidrawn_fragment in
// src/gfx/metal/nvn_metal.mm.
layout(set = 0, binding = 0) uniform sampler2D scene;
layout(location = 0) out vec4 result;

void main()
{
    result = texelFetch(scene, ivec2(gl_FragCoord.xy) * 2, 0);
}
