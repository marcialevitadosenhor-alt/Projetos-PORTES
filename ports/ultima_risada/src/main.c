#include <math.h>
#include <string.h>
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/texture.h"
#include "xsdk/xam.h"
#include "risada_shaders.h"

#define W 1280
#define H 720
#define MAXV 36000
#define RGB(r,g,b) (0xFF000000u | (uint32_t)(b) << 16 | (uint32_t)(g) << 8 | (uint32_t)(r))

static XsdkShader vs, ps;
static XsdkTexture white;
static XsdkSamplerState sampler;
static XsdkDepthStencilState depth;
static volatile uint32_t *vpos[2], *vatt[2];
static int buf, n;

static uint32_t bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static void vert(const float *p, uint32_t c)
{
	if (n >= MAXV) return;
	for (int k = 0; k < 3; k++) vpos[buf][n * 3 + k] = bits(p[k]);
	vatt[buf][n * 3] = vatt[buf][n * 3 + 1] = bits(.5f);
	vatt[buf][n * 3 + 2] = c;
	n++;
}
static void quad(const float q[4][3], uint32_t c)
{
	static const int i[12] = { 0,1,2, 0,2,3, 2,1,0, 3,2,0 }; /* dois lados */
	for (int k = 0; k < 12; k++) vert(q[i[k]], c);
}
static uint32_t shade(uint32_t c, float s)
{
	return RGB((c & 255) * s, (c >> 8 & 255) * s, (c >> 16 & 255) * s);
}
/* caixa apoiada em y, centro em x,z */
static void box(float x, float y, float z, float w, float h, float d, uint32_t c)
{
	const float a = x - w / 2, b = x + w / 2, e = z - d / 2, f = z + d / 2, t = y + h;
	quad((const float[4][3]){ {a,t,e},{b,t,e},{b,t,f},{a,t,f} }, c);
	quad((const float[4][3]){ {a,y,e},{b,y,e},{b,t,e},{a,t,e} }, shade(c, .75f));
	quad((const float[4][3]){ {a,y,f},{b,y,f},{b,t,f},{a,t,f} }, shade(c, .5f));
	quad((const float[4][3]){ {a,y,e},{a,y,f},{a,t,f},{a,t,e} }, shade(c, .6f));
	quad((const float[4][3]){ {b,y,e},{b,y,f},{b,t,f},{b,t,e} }, shade(c, .65f));
}
static void car(float x, float z, uint32_t c)
{
	box(x, .3f, z, 2, .8f, 4, c);
	box(x, 1.1f, z - .3f, 1.8f, .7f, 2, shade(c, .8f));
}
static void person(float x, float z, float h, uint32_t body, uint32_t head)
{
	box(x, 0, z, .7f, h, .5f, body);
	box(x, h, z, .5f, .5f, .5f, head);
}

static const float cars[5][2] = { {-6,75}, {7,88}, {-5,102}, {9,112}, {-10,92} };
static struct { float x, z, cx, cz, mx, mz, fear, engine, t, laugh; int drive, dead, won, broke, moving; } g;

static void reset(void)
{
	memset(&g, 0, sizeof g);
	g.drive = 1; g.mx = 0; g.mz = 130;
}

static void update(float ax, float ay, unsigned b, float dt)
{
	if (g.dead || g.won) return;
	g.t += dt;
	if (g.drive) {
		g.x += ax * 8 * dt;
		g.x = fminf(fmaxf(g.x, -4), 4);
		g.z += (ay > 0 ? ay : 0) * 18 * dt;
		g.cx = g.x; g.cz = g.z; g.moving = ay > 0;
		if (!g.broke && g.z > 80) { g.broke = 1; g.drive = 0; g.x += 2; g.t = 0; }
		if (g.broke && g.z > 220) g.won = 1;
		return;
	}
	const float speed = 5 * dt;
	g.x = fminf(fmaxf(g.x + ax * speed, -25), 25);
	g.z = fminf(fmaxf(g.z + ay * speed, 60), 130);
	int hidden = 0;
	for (int i = 0; i < 5; i++)
		if (fabsf(g.x - cars[i][0]) < 2.5f && fabsf(g.z - cars[i][1]) < 3.5f && !ax && !ay) hidden = 1;

	const float dx = g.x - g.mx, dz = g.z - g.mz, dist = sqrtf(dx * dx + dz * dz) + .001f;
	g.fear += (dist < 18 ? .12f : g.t > 10 ? .02f : .008f) * dt;
	if (hidden) g.fear -= .08f * dt;
	g.fear = fminf(fmaxf(g.fear, 0), 1);
	g.laugh -= dt;
	if (g.fear > .66f && g.laugh < -6) g.laugh = 2; /* risada nervosa */

	if (g.t > 30) { /* a criatura so caca depois dos sustos */
		const float v = (g.laugh > 0 ? 4.6f : hidden ? -1 : 3) * dt;
		g.mx += dx / dist * v; g.mz += dz / dist * v;
		if (dist < 1.2f && !hidden) g.dead = 1;
	}
	if ((b & INPUT_GAMEPAD_A) && fabsf(g.x - g.cx) < 3 && fabsf(g.z - g.cz) < 4) g.engine += dt / 6;
	else g.engine = fmaxf(g.engine - dt / 12, 0);
	if (g.engine >= 1) { g.drive = 1; g.x = g.cx; g.z = g.cz; }
}

static void flat(float x, float y, float z, float w, float d, uint32_t c)
{
	quad((const float[4][3]){ {x-w,y,z-d},{x+w,y,z-d},{x+w,y,z+d},{x-w,y,z+d} }, c);
}
static float noise(int x, int z)
{
	unsigned h = (unsigned)x * 374761393u + (unsigned)z * 668265263u;
	h = (h ^ h >> 13) * 1274126177u;
	return (h >> 24) / 255.0f;
}
static void scene(void)
{
	flat(0, -.05f, 125, 60, 135, RGB(160,170,195));
	/* neve com ruido procedural, so perto da camera */
	for (int i = -10; i < 10; i++)
		for (int k = (int)(g.z / 4) - 3; k < (int)(g.z / 4) + 14; k++)
			flat(i * 4 + 2, 0, k * 4 + 2, 2, 2, shade(RGB(185,192,212), .86f + .14f * noise(i, k)));
	quad((const float[4][3]){ {-5,.02f,-10},{5,.02f,-10},{5,.02f,260},{-5,.02f,260} }, RGB(60,62,70));
	quad((const float[4][3]){ {-28,.03f,85},{-12,.03f,85},{-12,.03f,120},{-28,.03f,120} }, RGB(90,130,170));
	const float from = floorf(g.z / 7) * 7 - 14;
	for (float z = from; z < from + 70; z += 7)
		for (int s = -1; s <= 1; s += 2) {
			const float x = s * (13 + fmodf(fabsf(z) * 1.7f, 6));
			if (s < 0 && z > 82 && z < 122) continue; /* lago */
			/* sombra longa de fim de tarde */
			flat(x - 4, .045f, z + .6f, 4, .25f, RGB(105,108,145));
			box(x, 0, z, .5f, 5, .5f, RGB(55,40,35));
			box(x, 3.5f, z, 2.6f, .2f, .2f, RGB(55,40,35));
			box(x, 4.3f, z, .2f, .2f, 1.8f, RGB(55,40,35));
		}
	for (int i = 0; i < 5; i++) flat(cars[i][0], .05f, cars[i][1], 1.3f, 2.3f, RGB(75,78,100));
	flat(g.cx, .055f, g.cz, 1.3f, 2.3f, RGB(75,78,100));
	/* neve saindo das rodas */
	if (g.drive && g.moving)
		for (int i = 0; i < 60; i++) {
			const float a = fmodf(g.t * 2 + noise(i, 7), 1);
			box(g.cx + (i & 1 ? 1.1f : -1.1f) + (noise(i, 1) - .5f) * a * 2, .2f + a * (1.5f - a), g.cz - 1.8f - a * 4, .12f, .12f, .12f, RGB(235,240,255));
		}
	/* reflexo no gelo (geometria espelhada, achatada) */
	if (!g.drive && g.x < -12 && g.x > -28 && g.z > 85 && g.z < 120 && !(g.t > 20 && g.t < 30))
		flat(g.x, .05f, g.z - .9f, .35f, .9f, RGB(75,60,130));
	for (int i = 0; i < 5; i++) car(cars[i][0], cars[i][1], RGB(80,90,100));
	car(g.cx, g.cz, RGB(150,25,30));
	if (!g.drive) {
		person(g.x, g.z, 1.3f, RGB(90,40,120), RGB(235,235,225));
		/* susto 1: pegadas */
		if (g.t > 6) for (int i = 0; i < 12 && i < (g.t - 6) * 2; i++)
			box((i & 1 ? .3f : -.3f) - 7, 0, 82 + i * 1.2f, .3f, .05f, .5f, RGB(40,45,60));
		/* susto 2: farois acendem sozinhos e mostram o vulto */
		if (g.t > 14 && g.t < 17) {
			quad((const float[4][3]){ {g.cx-.8f,.05f,g.cz+2},{g.cx+.8f,.05f,g.cz+2},{g.cx+4,.05f,g.cz+16},{g.cx-4,.05f,g.cz+16} }, RGB(240,225,160));
			person(g.cx, g.cz + 14, 2.6f, RGB(5,5,8), RGB(5,5,8));
		}
		/* susto 3: o reflexo no gelo fica parado */
		if (g.t > 20 && g.t < 30) box(-14, .05f, 96, .7f, .05f, 2, RGB(45,20,70));
		if (g.t > 30) person(g.mx, g.mz, 2.8f, RGB(8,8,12), RGB(20,20,25));
	}
}

int main(void)
{
	uint32_t width, height;
	if (!NT_SUCCESS(xsdk_gpu_open()) || !NT_SUCCESS(xsdk_present_open(XSDK_DISPLAY_720P, 2, 2, &width, &height))) return 1;
	static const XsdkVertexElement layout[] = {
		{ .usage = XSDK_USAGE_POSITION, .format = XSDK_VERTEX_FLOAT3, .stream = 0 },
		{ .usage = XSDK_USAGE_COLOR, .format = XSDK_VERTEX_UBYTE4N, .stream = 1, .offset_bytes = 8 },
		{ .usage = XSDK_USAGE_TEXCOORD, .format = XSDK_VERTEX_FLOAT2, .stream = 1 },
	};
	if (!NT_SUCCESS(xsdk_shader_load(&vs, world_vert.container, world_vert.container_bytes))
		|| !NT_SUCCESS(xsdk_shader_load(&ps, world_frag.container, world_frag.container_bytes))
		|| !NT_SUCCESS(xsdk_shader_set_vertex_layout(&vs, layout, 3, (const uint32_t[]){ 12, 12 }))) return 1;
	static uint32_t px[64];
	memset(px, 255, sizeof px);
	if (!NT_SUCCESS(xsdk_texture_create(&white, XSDK_FORMAT_A8R8G8B8, 8, 8, 1, true))) return 1;
	xsdk_texture_upload_rows(&white, 0, 0, 8, px, 32);
	xsdk_gpu_invalidate(white.address, white.size_bytes);
	const XsdkSampler s = { .mag_filter = XSDK_FILTER_POINT, .min_filter = XSDK_FILTER_POINT, .mip_filter = XSDK_FILTER_POINT,
		.address_u = XSDK_ADDRESS_CLAMP, .address_v = XSDK_ADDRESS_CLAMP };
	xsdk_texture_sampler_state(&sampler, &s);
	const XsdkDepthStencil d = { .depth_test = true, .depth_write = true, .depth_compare = XSDK_COMPARE_LESS_EQUAL };
	xsdk_gpu_depth_stencil_state(&depth, &d);
	for (int i = 0; i < 2; i++) {
		vpos[i] = xsdk_gpu_alloc(MAXV * 12);
		vatt[i] = xsdk_gpu_alloc(MAXV * 12);
		if (!vpos[i] || !vatt[i]) return 1;
	}
	reset();
	for (;;) {
		INPUT_STATE in = { 0 };
		if (XamInputGetState(0, 0, &in) != ERROR_SUCCESS) memset(&in, 0, sizeof in);
		const unsigned b = in.gamepad.buttons;
		if (b & INPUT_GAMEPAD_BACK) break;
		if (b & INPUT_GAMEPAD_START) reset();
		float ax = in.gamepad.thumb_lx / 32768.0f, ay = in.gamepad.thumb_ly / 32768.0f;
		if (fabsf(ax) < .25f) ax = 0;
		if (fabsf(ay) < .25f) ay = 0;
		update(ax, ay, b, 1.0f / 30);

		buf ^= 1; n = 0;
		scene();
		const int world = n;
		/* HUD em coordenadas de tela: medo e motor */
		const float fw = -.9f + .6f * g.fear, ew = -.9f + .6f * g.engine;
		quad((const float[4][3]){ {-.9f,.9f,0},{fw,.9f,0},{fw,.85f,0},{-.9f,.85f,0} }, g.fear > .66f ? RGB(255,210,0) : RGB(220,220,220));
		quad((const float[4][3]){ {-.9f,.82f,0},{ew,.82f,0},{ew,.79f,0},{-.9f,.79f,0} }, RGB(60,220,90));

		/* camera atras do jogador; treme com o medo */
		const float cx = g.x + sinf(g.t * 37) * g.fear * .15f, cy = 7 + cosf(g.t * 29) * g.fear * .15f, cz = g.z - 11;
		const float si = .454f, co = .891f, f = 1.6f, sx = f * H / W, q = 200 / (200 - .5f);
		const float w3 = si * cy - co * cz;
		const float m[16] = { sx,0,0,0,  0,f*co,-q*si,-si,  0,f*si,q*co,co,  -sx*cx,-f*(co*cy+si*cz),q*w3-q*.5f,w3 };
		static const float id[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };

		xsdk_gpu_invalidate(xsdk_gpu_address(vpos[buf]), n * 12);
		xsdk_gpu_invalidate(xsdk_gpu_address(vatt[buf]), n * 12);
		uint32_t address;
		if (!NT_SUCCESS(xsdk_present_begin(&address, 5000))) break;
		xsdk_gpu_set_target(W, H);
		xsdk_gpu_set_depth_stencil(&depth);
		xsdk_gpu_set_shaders(&vs, &ps);
		xsdk_built_shader_set_literals(&world_vert);
		xsdk_built_shader_set_literals(&world_frag);
		xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_0, &white, &sampler);
		xsdk_gpu_set_vertices(0, xsdk_gpu_address(vpos[buf]), n * 12);
		xsdk_gpu_set_vertices(1, xsdk_gpu_address(vatt[buf]), n * 12);
		xsdk_gpu_set_vertex_constants(WORLD_VERT_PUSH, m, WORLD_VERT_PUSH_REGISTERS);
		xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, world);
		xsdk_gpu_set_vertex_constants(WORLD_VERT_PUSH, id, WORLD_VERT_PUSH_REGISTERS);
		xsdk_gpu_set_vertices(0, xsdk_gpu_address(vpos[buf]) + world * 12, (n - world) * 12);
		xsdk_gpu_set_vertices(1, xsdk_gpu_address(vatt[buf]) + world * 12, (n - world) * 12);
		xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, n - world);
		/* cor de limpeza do proximo quadro: entardecer, derrota ou vitoria */
		xsdk_gpu_resolve(address, W, H, g.dead ? 0xFF500000 : g.won ? 0xFFF0B060 : 0xFF3A2A40);
		xsdk_present_end();
	}
	return 0;
}
