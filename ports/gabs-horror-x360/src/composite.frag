#version 450
// Straight-alpha overlay over the opaque 3D scene.
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_scene;
layout(set = 0, binding = 1) uniform sampler2D u_overlay;

void main()
{
    vec4 scene = texture(u_scene, v_uv);
    vec4 overlay = texture(u_overlay, v_uv);
    o_color = vec4(mix(scene.rgb, overlay.rgb, overlay.a), 1.0);
}
