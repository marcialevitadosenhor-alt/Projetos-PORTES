#version 450
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;
layout(location = 2) in vec3 v_w;
layout(location = 3) in vec4 v_clip;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_noise; /* r: altura, g: rugosidade */
layout(set = 0, binding = 1) uniform sampler2D u_normal; /* DXN */
layout(set = 0, binding = 2) uniform sampler2D u_reflect;
layout(push_constant) uniform Push { vec4 cam; vec4 fx; } pc; /* fx.x: reflexo valido */

vec3 sky(vec3 d)
{
	vec3 sun = normalize(vec3(-0.45, 0.12, 0.88));
	float s = max(dot(d, sun), 0.0);
	vec3 c = mix(vec3(1.25, 0.55, 0.32), vec3(0.10, 0.11, 0.30), clamp(d.y * 3.5, 0.0, 1.0));
	float cloud = texture(u_noise, d.xz / (d.y + 0.25) * 0.18).r;
	c = mix(c, vec3(0.75, 0.35, 0.40), smoothstep(0.5, 0.8, cloud) * 0.6);
	c += vec3(3.0, 1.4, 0.5) * pow(s, 400.0) + vec3(0.9, 0.35, 0.15) * pow(s, 8.0);
	return c / (c * 0.35 + 0.8); /* HDR para a tela */
}
void main()
{
	float m = v_color.a * 255.0;
	vec3 base = v_color.rgb;
	if (m > 250.0) { o_color = vec4(base, 1.0); return; } /* HUD */
	if (m > 170.0 && m < 190.0) { /* ceu: v_uv = posicao na tela */
		o_color = vec4(sky(normalize(vec3(v_uv.x * 1.11, v_uv.y * 0.625 - 0.27, 1.0))), 1.0);
		return;
	}
	if (m > 150.0 && m < 170.0) { /* sombra suave, AO e flocos */
		float f = 1.0 - smoothstep(0.2, 1.0, length(v_uv * 2.0 - 1.0));
		o_color = vec4(base, f * 0.7);
		return;
	}
	if (m > 130.0 && m < 150.0) { /* luz volumetrica: somada */
		float side = 1.0 - abs(v_uv.x * 2.0 - 1.0);
		float dust = 0.7 + 0.6 * texture(u_noise, v_w.xz * 0.15 + pc.cam.w * 0.05).r;
		o_color = vec4(base * side * (1.0 - v_uv.y) * dust * 0.16, 1.0);
		return;
	}
	vec3 sun = normalize(vec3(-0.6, 0.45, 0.66));
	vec3 view = normalize(pc.cam.xyz - v_w);
	float dist = length(pc.cam.xyz - v_w);
	vec3 n = vec3(0.0, 1.0, 0.0);
	vec3 c;
	if (m > 190.0) { /* chao: ruido, normal e rugosidade */
		vec2 uv = v_w.xz * 0.12;
		vec4 t = texture(u_noise, uv);
		vec2 xy = (texture(u_normal, uv).rg * 2.0 - 1.0) * (1.0 - smoothstep(25.0, 70.0, dist));
		bool snow = m > 230.0;
		bool ice = m > 210.0 && m < 230.0;
		xy *= snow ? 0.9 : ice ? 0.15 : 0.5;
		n = normalize(vec3(xy.x, 1.0, xy.y));
		float rough = snow ? 0.75 + t.g * 0.2 : ice ? 0.05 + t.g * 0.25 : 0.4 + t.g * 0.4;
		base *= 0.82 + 0.3 * texture(u_noise, uv * 4.3).r * (snow ? 0.6 : 1.0);
		float nl = dot(n, sun);
		float diff = snow ? clamp((nl + 0.6) / 1.6, 0.0, 1.0) : max(nl, 0.0); /* luz envolvente na neve */
		c = base * (vec3(0.33, 0.38, 0.55) + vec3(0.95, 0.62, 0.42) * diff);
		if (snow) {
			c += vec3(0.05, 0.09, 0.18) * (1.0 - max(nl, 0.0)); /* dispersao azulada */
			c += step(0.83, texture(u_noise, v_w.xz * 0.9).r * t.g * 1.6) * pow(max(dot(n, normalize(sun + view)), 0.0), 8.0) * 0.7;
		}
		float spec = pow(max(dot(n, normalize(sun + view)), 0.0), 2.0 / (rough * rough + 0.01));
		c += vec3(1.0, 0.65, 0.4) * spec * (1.0 - rough);
		if (ice && pc.fx.x > 0.5) {
			vec2 s = v_clip.xy / v_clip.w * vec2(0.5, -0.5) + 0.5 + xy * 0.08;
			float fres = 0.3 + 0.6 * pow(1.0 - max(view.y, 0.0), 3.0);
			c = mix(c, texture(u_reflect, s).rgb, fres);
		}
	} else
		c = base * vec3(1.05, 0.92, 0.88);
	c = mix(c, vec3(0.55, 0.36, 0.40), smoothstep(30.0, 90.0, dist)); /* neblina */
	o_color = vec4(c, 1.0);
}
