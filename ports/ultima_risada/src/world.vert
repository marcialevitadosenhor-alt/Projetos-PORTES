#version 450
layout(location = 0) in vec3 a_position;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec2 a_uv;
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_color;
layout(location = 2) out vec3 v_w;
layout(location = 3) out vec4 v_clip;
layout(push_constant) uniform Push { mat4 mvp; } pc;
void main()
{
	vec4 p = pc.mvp * vec4(a_position, 1.0);
	gl_Position = p;
	v_uv = a_uv; v_color = a_color; v_w = a_position; v_clip = p;
}
