#version 450
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_scene;
layout(push_constant) uniform Push { vec4 p; } pc; /* desfoque, morto, venceu, medo */
void main()
{
	/* desfoque de movimento radial: cresce para baixo e para os lados (pista) */
	vec2 d = (v_uv - vec2(0.5, 0.3)) * pc.p.x * smoothstep(0.35, 1.0, v_uv.y);
	vec3 c = vec3(0.0);
	for (int i = 0; i < 6; i++) c += texture(u_scene, v_uv - d * (float(i) / 6.0)).rgb;
	c /= 6.0;
	/* cor de cinema: curva em S, sombras azuladas, luzes quentes, vinheta */
	c = mix(c, c * c * (3.0 - 2.0 * c), 0.45);
	float l = dot(c, vec3(0.3, 0.6, 0.1));
	c *= mix(vec3(0.86, 0.97, 1.14), vec3(1.12, 1.0, 0.86), l);
	c = mix(c, vec3(l), pc.p.w * 0.5);
	vec2 q = v_uv - 0.5;
	c *= 1.0 - dot(q, q) * (0.7 + pc.p.w);
	if (pc.p.y > 0.5) c = vec3(l * 0.9, l * 0.1, l * 0.08);
	if (pc.p.z > 0.5) c = mix(c, vec3(1.0, 0.8, 0.45), 0.35);
	o_color = vec4(c, 1.0);
}
