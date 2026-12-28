#include <math.h>
#include <stdio.h>
#include "xsdk/audio.h"
#include "xsdk/text.h"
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
#define MAXV 80000
#define MAT(c,m) (((c) & 0x00FFFFFFu) | (uint32_t)(m) << 24)
enum { SNOW = 240, ICE = 220, ASPHALT = 200, SKY = 180, SOFT = 160, LIGHT = 140 };
#define RGB(r,g,b) (0xFF000000u | (uint32_t)(b) << 16 | (uint32_t)(g) << 8 | (uint32_t)(r))

static XsdkShader vs, ps, pvs, pps;
static XsdkTexture noisetex, normtex, refl, shot;
static XsdkSamplerState wrap;
static XsdkDepthStencilState nowrite;
static XsdkBlendState alpha, add;
static XsdkTexture white;
static XsdkSamplerState sampler;
static XsdkDepthStencilState depth;
static volatile uint32_t *vpos[2], *vatt[2];
static int buf, n;

enum { MENU, PLAY, PAUSE };
static int state = MENU;

/* som sintetizado aqui mesmo (original): vento, motor, passos, radio e risadas */
static struct { float laugh, len, pitch, vol, echo, step, engine, walk; int radio; } snd;
static void laugh(float len, float pitch, float vol, int radio)
{
	snd.laugh = snd.len = len; snd.pitch = pitch; snd.vol = vol; snd.radio = radio;
}
static float rnd(void)
{
	static uint32_t r = 1;
	r = r * 1664525u + 1013904223u;
	return (int32_t)r / 2147483648.0f;
}
static FILE *music;
static int16_t mbuf[16384];
static int mpos = 16384;
static void audio(void)
{
	static float wind, gust, eng, voice, lp;
	float *o;
	while (NT_SUCCESS(xsdk_audio_next_frame(0, &o))) {
		for (int i = 0; i < XSDK_AUDIO_FRAME_SAMPLES; i++) {
			const float dt = 1.0f / XSDK_AUDIO_RATE_HZ;
			gust += dt * .7f; if (gust > 6.2831853f) gust -= 6.2831853f;
			wind += (rnd() - wind) * (.015f + .01f * sinf(gust));
			float v = wind * (.45f + .2f * sinf(gust));
			if (snd.engine > 0) {
				eng += (42 + 48 * snd.engine) * dt; eng -= (int)eng;
				v += (eng - .5f) * .16f + (eng < .3f ? .05f : -.02f);
			}
			if (snd.walk > 0) {
				snd.step -= dt;
				if (snd.step < -.3f) snd.step = .09f;
				if (snd.step > 0) v += rnd() * snd.step * 3;
			}
			if (snd.laugh > 0) {
				snd.laugh -= dt;
				const float el = snd.len - snd.laugh, syl = fmodf(el * 5.5f, 1);
				voice += snd.pitch * (1.25f - syl * .5f - el * .05f) * dt; voice -= (int)voice;
				float h = sinf(6.2831853f * voice) + .6f * sinf(12.566371f * voice) + .4f * sinf(31.415927f * voice) + rnd() * .4f;
				h *= syl < .55f ? sinf(syl / .55f * 3.14159265f) : 0;
				if (snd.radio) { /* voz fina e chiada */
					lp += (h - lp) * .12f;
					h = (h - lp) * .8f + rnd() * .15f;
				}
				v += h * snd.vol;
			}
			float st[2] = { 0, 0 };
			if (music) {
				if (mpos >= 16384) {
					if (fread(mbuf, 2, 16384, music) < 16384) { fseek(music, 0, SEEK_SET); memset(mbuf, 0, sizeof mbuf); }
					mpos = 0;
				}
				st[0] = mbuf[mpos++] / 32768.0f; st[1] = mbuf[mpos++] / 32768.0f;
			}
			o[XSDK_AUDIO_FRONT_LEFT * XSDK_AUDIO_FRAME_SAMPLES + i] = fminf(fmaxf(v + st[0], -1), 1);
			o[XSDK_AUDIO_FRONT_RIGHT * XSDK_AUDIO_FRAME_SAMPLES + i] = fminf(fmaxf(v + st[1], -1), 1);
			for (int c = 2; c < XSDK_AUDIO_CHANNELS; c++) o[c * XSDK_AUDIO_FRAME_SAMPLES + i] = 0;
		}
		xsdk_audio_queue_frame();
	}
}
static uint32_t bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static void vertuv(const float *p, float u, float v, uint32_t c)
{
	if (n >= MAXV) return;
	for (int k = 0; k < 3; k++) vpos[buf][n * 3 + k] = bits(p[k]);
	vatt[buf][n * 3] = bits(u); vatt[buf][n * 3 + 1] = bits(v);
	vatt[buf][n * 3 + 2] = c;
	n++;
}
static void vert(const float *p, uint32_t c) { vertuv(p, .5f, .5f, c); }
static void quad(const float q[4][3], uint32_t c)
{
	static const int i[12] = { 0,1,2, 0,2,3, 2,1,0, 3,2,0 }; /* dois lados */
	for (int k = 0; k < 12; k++) vert(q[i[k]], c);
}
/* quad com UV 0..1 para sombras, flocos, luz e ceu (um lado) */
static void quv(const float q[4][3], uint32_t c)
{
	static const int i[6] = { 0,1,2, 0,2,3 };
	static const float uv[4][2] = { {0,0},{1,0},{1,1},{0,1} };
	for (int k = 0; k < 6; k++) vertuv(q[i[k]], uv[i[k]][0], uv[i[k]][1], c);
}
static void blob(float x, float y, float z, float w, float d, uint32_t c)
{
	quv((const float[4][3]){ {x-w,y,z-d},{x+w,y,z-d},{x+w,y,z+d},{x-w,y,z+d} }, MAT(c, SOFT));
}
static void beam(float x, float z, float len)
{
	for (int s = -1; s <= 1; s += 2)
		for (int k = 0; k < 4; k++) { /* fatias empilhadas */
			const float y = .25f + k * .22f, o = x + s * .7f;
			quv((const float[4][3]){ {o-.3f,.75f,z+2},{o+.3f,.75f,z+2},{o+3,y,z+len},{o-3,y,z+len} }, MAT(RGB(255,215,150), LIGHT));
		}
}
static uint32_t shade(uint32_t c, float s)
{
	return MAT(RGB((c & 255) * s, (c >> 8 & 255) * s, (c >> 16 & 255) * s), c >> 24);
}
/* caixa apoiada em y, centro em x,z */
static void box(float x, float y, float z, float w, float h, float d, uint32_t c)
{
	c = MAT(c, 100);
	const float a = x - w / 2, b = x + w / 2, e = z - d / 2, f = z + d / 2, t = y + h;
	quad((const float[4][3]){ {a,t,e},{b,t,e},{b,t,f},{a,t,f} }, c);
	quad((const float[4][3]){ {a,y,e},{b,y,e},{b,t,e},{a,t,e} }, shade(c, .75f));
	quad((const float[4][3]){ {a,y,f},{b,y,f},{b,t,f},{a,t,f} }, shade(c, .5f));
	quad((const float[4][3]){ {a,y,e},{a,y,f},{a,t,f},{a,t,e} }, shade(c, .6f));
	quad((const float[4][3]){ {b,y,e},{b,y,f},{b,t,f},{b,t,e} }, shade(c, .65f));
}
static struct { float x, z, cx, cz, mx, mz, fear, engine, t, laugh; int drive, dead, won, broke, moving; } g;
/* face com luz calculada pela normal (sol baixo) */
static void face(const float *a, const float *b, const float *c, const float *d, uint32_t col)
{
	const float u[3] = { c[0]-a[0], c[1]-a[1], c[2]-a[2] }, v[3] = { d[0]-b[0], d[1]-b[1], d[2]-b[2] };
	const float nx = u[1]*v[2]-u[2]*v[1], ny = u[2]*v[0]-u[0]*v[2], nz = u[0]*v[1]-u[1]*v[0];
	const float l = sqrtf(nx*nx+ny*ny+nz*nz) + 1e-5f;
	const uint32_t k = MAT(shade(col, .5f + .5f * fabsf(-.6f*nx + .5f*ny - .62f*nz) / l), 100);
	vert(a, k); vert(b, k); vert(c, k); vert(a, k); vert(c, k); vert(d, k);
}
/* tronco de cone entre dois pontos: membros, troncos, cabecas, rodas */
static void tube(float x0, float y0, float z0, float r0, float x1, float y1, float z1, float r1, int sides, uint32_t c)
{
	const float dx = x1-x0, dy = y1-y0, dz = z1-z0;
	const int horiz = fabsf(dx) > fabsf(dy);
	for (int i = 0; i < sides; i++) {
		float p[4][3];
		for (int e = 0; e < 2; e++) {
			const float g = (i + e) * 6.2831853f / sides, co = cosf(g), si = sinf(g);
			float *lo = p[e], *hi = p[3 - e];
			lo[0] = x0 + (horiz ? 0 : co*r0); lo[1] = y0 + (horiz ? co*r0 : 0); lo[2] = z0 + si*r0;
			hi[0] = x0 + dx + (horiz ? 0 : co*r1); hi[1] = y0 + dy + (horiz ? co*r1 : 0); hi[2] = z0 + dz + si*r1;
		}
		face(p[0], p[1], p[2], p[3], c);
	}
}
static void ball(float x, float y, float z, float r, uint32_t c)
{
	for (int k = 0; k < 6; k++) {
		const float a = -1.5708f + k * .5236f, b = a + .5236f;
		tube(x, y + r*sinf(a), z, r*cosf(a), x, y + r*sinf(b), z, r*cosf(b), 10, c);
	}
}
/* carroceria curva: secoes ao longo de z (z, meia largura, base, topo) */
static void hull(float x, float z, const float s[][4], int count, uint32_t c)
{
	for (int i = 0; i + 1 < count; i++) {
		float r[2][6][3];
		for (int e = 0; e < 2; e++) {
			const float *q = s[i + e];
			const float h = q[3] - q[2];
			const float pr[6][2] = { {-.85f,0}, {-1,.55f}, {-.72f,1}, {.72f,1}, {1,.55f}, {.85f,0} };
			for (int k = 0; k < 6; k++) { r[e][k][0] = x + pr[k][0]*q[1]; r[e][k][1] = q[2] + pr[k][1]*h; r[e][k][2] = z + q[0]; }
		}
		for (int k = 0; k < 5; k++) face(r[0][k], r[0][k+1], r[1][k+1], r[1][k], c);
		for (int e = 0; e < 2; e++)
			if ((e == 0 && i == 0) || (e == 1 && i == count - 2)) {
				face(r[e][0], r[e][1], r[e][2], r[e][3], c);
				face(r[e][0], r[e][3], r[e][4], r[e][5], c);
			}
	}
}
static void car(float x, float z, uint32_t c)
{
	static const float body[][4] = { {-2.1f,.8f,.45f,.95f}, {-1.85f,1,.35f,1.1f}, {-.8f,1.05f,.35f,1.12f}, {.9f,1.05f,.35f,1.08f}, {1.8f,.98f,.35f,.95f}, {2.15f,.75f,.45f,.75f} };
	static const float glass[][4] = { {-1.35f,.92f,1.05f,1.15f}, {-.9f,.88f,1.05f,1.72f}, {.25f,.86f,1.05f,1.75f}, {1,.8f,1.02f,1.1f} };
	static const float roof[][4] = { {-.95f,.66f,1.68f,1.78f}, {-.3f,.68f,1.7f,1.86f}, {.3f,.62f,1.7f,1.8f} };
	hull(x, z, body, 6, c);
	hull(x, z, glass, 4, RGB(55,80,115));
	hull(x, z, roof, 3, c);
	for (int s = -1; s <= 1; s += 2) {
		for (int e = -1; e <= 1; e += 2) {
			const float wz = z + e * 1.35f, o = x + s * 1.14f;
			tube(x + s*.8f, .45f, wz, .45f, o, .45f, wz, .45f, 14, RGB(28,28,32));
			tube(o, .45f, wz, .45f, o + s*.01f, .45f, wz, .24f, 14, RGB(40,40,45));
			tube(o + s*.01f, .45f, wz, .24f, o + s*.05f, .45f, wz, .01f, 14, RGB(190,195,205));
		}
		box(x + s*.66f, .72f, z - 2.11f, .36f, .18f, .08f, RGB(255,30,20));
		box(x + s*.6f, .6f, z + 2.13f, .32f, .14f, .08f, RGB(255,240,190));
		box(x + s*1.12f, 1.12f, z + .75f, .22f, .14f, .14f, c); /* retrovisor */
		tube(x + s*.4f, .4f, z - 2.05f, .08f, x + s*.4f, .4f, z - 2.25f, .08f, 8, RGB(150,150,160));
	}
	box(x, .42f, z - 2.1f, 1.7f, .16f, .14f, RGB(35,35,40)); /* para-choques */
	box(x, .42f, z + 2.12f, 1.6f, .16f, .14f, RGB(35,35,40));
	box(x, .68f, z - 2.14f, .6f, .2f, .03f, RGB(230,230,220));
}
/* pinheiro: tronco e seis saias irregulares com neve */
static void pine(float x, float z, float k)
{
	tube(x, 0, z, .3f*k, x, 1.4f*k, z, .18f*k, 7, RGB(80,52,35));
	for (int t = 0; t < 6; t++) {
		const float y = (.9f + t*.55f)*k, r = (1.9f - t*.27f)*k;
		tube(x, y, z, r, x, y + .55f*k, z, r*.45f, 9, RGB(34,82,60));
		tube(x, y + .55f*k, z, r*.45f, x, y + .95f*k, z, .02f, 9, RGB(170,195,200));
	}
}
/* boneco articulado; h acima de 2 vira a criatura */
static void person(float x, float z, float h, uint32_t body, uint32_t head)
{
	const int evil = h > 2;
	const float u = h / 1.3f, sw = sinf(g.t * (evil ? 7 : 9)) * .18f, hy = 1.55f * u;
	for (int s = -1; s <= 1; s += 2) {
		tube(x + s*.17f, 0, z + s*sw, .09f, x + s*.14f, .6f*u, z, evil ? .1f : .15f, 8, shade(body, .6f));
		const float ex = x + s*(evil ? .75f : .45f), ey = evil ? .75f*u : .85f*u;
		tube(x + s*.28f, 1.2f*u, z, .11f, ex, ey, z - s*sw, .08f, 8, body);
		tube(ex, ey, z - s*sw, .08f, ex + s*.05f, evil ? .3f*u : .55f*u, z - s*sw - .15f, .03f, 8, evil ? body : head);
	}
	tube(x, .55f*u, z, evil ? .18f : .3f, x, 1.25f*u, z, evil ? .34f : .26f, 12, body);
	ball(x, hy, z, .3f, head);
	if (!evil) {
		tube(x, 1.22f*u, z, .23f, x, 1.34f*u, z, .2f, 10, RGB(180,30,40)); /* cachecol */
		ball(x, hy + .14f, z, .24f, RGB(70,45,30));
		return;
	}
	for (int s = -1; s <= 1; s += 2) { /* olhos e sorriso brilham (sem luz nem neblina) */
		for (int f = -1; f <= 1; f += 2) {
			quad((const float[4][3]){ {x+s*.07f,hy+.05f,z+f*.31f},{x+s*.17f,hy+.09f,z+f*.3f},{x+s*.16f,hy+.14f,z+f*.3f},{x+s*.07f,hy+.1f,z+f*.31f} }, RGB(255,40,20));
			for (int i = 0; i < 4; i++) {
				const float a = s * i * .055f, rise = i * i * .014f;
				quad((const float[4][3]){ {x+a,hy-.13f+rise,z+f*.31f},{x+a+s*.045f,hy-.12f+rise,z+f*.3f},{x+a+s*.04f,hy-.07f+rise,z+f*.3f},{x+a,hy-.08f+rise,z+f*.31f} }, RGB(255,245,225));
			}
		}
	}
}

static const float cars[5][2] = { {-6,75}, {7,88}, {-5,102}, {9,112}, {-10,92} };

static void text(int y, uint32_t scale, uint32_t argb, const char *t)
{
	uint32_t tw, th;
	xsdk_text_measure(t, scale, &tw, &th);
	const int x = (W - (int)tw) / 2;
	xsdk_text_draw(x + 2, y + 2, scale, 0xFF000000, t);
	xsdk_text_draw(x, y, scale, argb, t);
}
static void hud(float fps)
{
	char t[24];
	snprintf(t, sizeof t, "%d FPS", (int)(fps + .5f));
	xsdk_text_draw(W - 150, 40, 2, 0xFFFFFFFF, t);
	if (state == MENU) {
		text(90, 6, 0xFFFF3030, "A ÚLTIMA RISADA");
		text(240, 2, 0xFFFFFFFF, "Véspera de inverno. Você volta para casa pela estrada do lago.\nNo rádio, alguém ri. Sempre um pouco atrasado.");
		text(520, 3, 0xFFFFD000, "APERTE A");
		text(620, 2, 0xFFCCCCCC, "Analógico ou setas: mover   START: pausa   BACK: sair");
		return;
	}
	if (state == PAUSE) {
		text(260, 5, 0xFFFFFFFF, "PAUSADO");
		text(400, 2, 0xFFFFFFFF, "START ou A: continuar    Y: menu    BACK: sair");
		return;
	}
	xsdk_text_draw(64, 14, 1, 0xFFFFFFFF, "MEDO / MOTOR");
	const char *m = 0;
	if (g.dead) { text(260, 6, 0xFFFFFFFF, "ELE RIU POR ÚLTIMO"); text(430, 2, 0xFFFFFFFF, "A: voltar ao menu"); }
	else if (g.won) { text(260, 6, 0xFF201000, "VOCÊ ESCAPOU"); text(430, 2, 0xFF201000, "Mas o rádio continua rindo.\nA: voltar ao menu"); }
	else if (g.drive && !g.broke) m = g.z < 35 ? "Siga a estrada até em casa." : "Rádio: \"...você ouviu? Eu ri primeiro.\"";
	else if (g.drive) m = "O motor pegou. Fuja!";
	else if (g.t < 6) m = "O carro morreu. Desça e olhe em volta.";
	else if (g.t < 14) m = "Pegadas. Elas não são suas.";
	else if (g.t < 20) m = "Os faróis acenderam sozinhos.";
	else if (g.t < 30) m = "No lago, o seu reflexo não se mexe.";
	else m = g.engine > 0 ? "Religando... não solte o A!" : "Volte ao carro laranja e segure A. Carros cinza escondem.";
	if (m) text(640, 2, 0xFFFFFFFF, m);
}

static float road(float z)
{
	return z < 50 ? 7 * sinf((z - 50) * .06f) : z > 140 ? 7 * sinf((z - 140) * .05f) : 0;
}

static void reset(void)
{
	memset(&snd, 0, sizeof snd);
	memset(&g, 0, sizeof g);
	g.drive = 1; g.x = road(0); g.cx = g.x; g.mx = 0; g.mz = 130;
}

static void update(float ax, float ay, unsigned b, float dt)
{
	if (g.dead || g.won) return;
	g.t += dt;
	if (g.drive) {
		const float before = g.z;
		g.z += (ay > 0 ? ay : 0) * 18 * dt;
		if (!g.broke && before < 35 && g.z >= 35) { laugh(2.2f, 330, .22f, 1); snd.echo = 3; }
		g.x += ax * 12 * dt;
		g.x = fminf(fmaxf(g.x, road(g.z) - 4), road(g.z) + 4);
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
	if (snd.laugh <= 0 && g.fear > .66f && g.laugh < -6) laugh(1.5f, 420, .12f, 0);
	g.laugh -= dt;
	if (g.fear > .66f && g.laugh < -6) g.laugh = 2; /* risada nervosa */

	if (g.t > 30) { /* a criatura so caca depois dos sustos */
		const float v = (g.laugh > 0 ? 4.6f : hidden ? -1 : 3) * dt;
		g.mx += dx / dist * v; g.mz += dz / dist * v;
		if (dist < 1.2f && !hidden) { g.dead = 1; laugh(5, 130, .45f, 0); }
	}
	if ((b & INPUT_GAMEPAD_A) && fabsf(g.x - g.cx) < 3 && fabsf(g.z - g.cz) < 4) g.engine += dt / 6;
	else g.engine = fmaxf(g.engine - dt / 12, 0);
	if (g.engine >= 1) { g.drive = 1; g.x = g.cx; g.z = g.cz; }
}

static float noise(int x, int z)
{
	unsigned h = (unsigned)x * 374761393u + (unsigned)z * 668265263u;
	h = (h ^ h >> 13) * 1274126177u;
	return (h >> 24) / 255.0f;
}
static int ground_end, solid_end, soft_end;
static void scene(void)
{
	/* ceu em coordenadas de tela */
	static const float sk[4][3] = { {-1,1,.9999f},{1,1,.9999f},{1,-1,.9999f},{-1,-1,.9999f} };
	static const int si[6] = { 0,1,2, 0,2,3 };
	for (int k = 0; k < 6; k++) vertuv(sk[si[k]], sk[si[k]][0], sk[si[k]][1], MAT(0, SKY));
	quad((const float[4][3]){ {-60,-.05f,-10},{60,-.05f,-10},{60,-.05f,260},{-60,-.05f,260} }, MAT(RGB(215,222,240), SNOW));
	const float seg = floorf(g.z / 4) * 4;
	for (float z = seg - 16; z < seg + 72; z += 4) {
		const float r = road(z), t = road(z + 4);
		quad((const float[4][3]){ {r-5,.02f,z},{r+5,.02f,z},{t+5,.02f,z+4},{t-5,.02f,z+4} }, MAT(RGB(62,62,70), ASPHALT));
		for (int s = -1; s <= 1; s += 2)
			quad((const float[4][3]){ {r+s*5,.025f,z},{r+s*5.8f,.025f,z},{t+s*5.8f,.025f,z+4},{t+s*5,.025f,z+4} }, MAT(RGB(235,240,250), SNOW));
		if (!((int)z & 4))
			quad((const float[4][3]){ {r-.12f,.03f,z},{r+.12f,.03f,z},{t+.12f,.03f,z+4},{t-.12f,.03f,z+4} }, MAT(RGB(220,180,60), ASPHALT));
	}
	quad((const float[4][3]){ {-28,.03f,85},{-12,.03f,85},{-12,.03f,120},{-28,.03f,120} }, MAT(RGB(90,120,165), ICE));
	/* marcas de pneu */
	for (int s = -1; s <= 1; s += 2)
		quad((const float[4][3]){ {g.cx+s-.2f,.035f,g.cz-14},{g.cx+s+.2f,.035f,g.cz-14},{g.cx+s+.2f,.035f,g.cz},{g.cx+s-.2f,.035f,g.cz} }, MAT(RGB(35,36,45), ASPHALT));
	ground_end = n;
	const float from = floorf(g.z / 5) * 5 - 15;
	for (float z = from; z < from + 85; z += 5)
		for (int s = -1; s <= 1; s += 2)
			for (int row = 0; row < 2; row++) {
				const float n1 = noise((int)z, s * 3 + row);
				const float x = road(z) + s * (13 + row * 7 + n1 * 4);
				if (s < 0 && z > 82 && z < 122) continue; /* lago */
				pine(x, z + row * 2.5f, .9f + n1 * .6f);
			}
	for (int i = 0; i < 5; i++) car(cars[i][0], cars[i][1], RGB(80,90,100));
	car(g.cx, g.cz, RGB(235,110,15));
	if (!g.drive) {
		person(g.x, g.z, 1.3f, RGB(90,40,120), RGB(235,235,225));
		/* susto 1: pegadas */
		if (g.t > 6) for (int i = 0; i < 12 && i < (g.t - 6) * 2; i++)
			box((i & 1 ? .3f : -.3f) - 7, -.02f, 82 + i * 1.2f, .3f, .05f, .5f, RGB(40,45,60));
		/* susto 2: farois acendem sozinhos e mostram o vulto */
		if (g.t > 14 && g.t < 17) {
			person(g.cx, g.cz + 14, 2.6f, RGB(5,5,8), RGB(5,5,8));
		}
		/* susto 3: o reflexo no gelo fica parado */
		if (g.t > 20 && g.t < 30) box(-14, .05f, 96, .7f, .05f, 2, RGB(45,20,70));
		if (g.t > 30) person(g.mx, g.mz, 2.8f, RGB(8,8,12), RGB(20,20,25));
	}
	solid_end = n;
	/* oclusao sob os carros e sombras longas e suaves */
	for (int i = 0; i < 5; i++) blob(cars[i][0], .05f, cars[i][1], 2, 3.2f, RGB(10,10,28));
	blob(g.cx, .055f, g.cz, 2, 3.2f, RGB(10,10,28));
	if (!g.drive) blob(g.x, .06f, g.z, .8f, .8f, RGB(10,10,28));
	for (float z = from; z < from + 85; z += 5)
		for (int s = -1; s <= 1; s += 2) {
			const float x = road(z) + s * (13 + noise((int)z, s * 3) * 4);
			if (s < 0 && z > 82 && z < 122) continue;
			quv((const float[4][3]){ {x-11,.045f,z-4},{x+.8f,.045f,z-1},{x+.8f,.045f,z+1.5f},{x-11,.045f,z-1.5f} }, MAT(RGB(35,40,80), SOFT));
		}
	/* neve saindo das rodas */
	if (g.drive && g.moving)
		for (int i = 0; i < 160; i++) {
			const float a = fmodf(g.t * 2 + noise(i, 7), 1), r = .1f + a * .25f;
			const float x = g.cx + (i & 1 ? 1.1f : -1.1f) + (noise(i, 1) - .5f) * a * 2.5f;
			const float y = .2f + a * (2 - 1.6f * a) * noise(i, 3), z = g.cz - 1.8f - a * 4.5f;
			quv((const float[4][3]){ {x-r,y+r,z},{x+r,y+r,z},{x+r,y-r,z},{x-r,y-r,z} }, MAT(RGB(245,240,240), SOFT));
		}
	soft_end = n;
	if (g.drive || !g.broke || (g.t > 14 && g.t < 17)) beam(g.cx, g.cz, 18);
}

int main(void)
{
	uint32_t width, height;
	if (!NT_SUCCESS(xsdk_gpu_open()) || !NT_SUCCESS(xsdk_present_open(XSDK_DISPLAY_720P, 2, 1, &width, &height))) return 1;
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
	if (!NT_SUCCESS(xsdk_text_open()) || !NT_SUCCESS(xsdk_audio_open(XSDK_AUDIO_FRAMES_AHEAD_MAX))) return 1;
	{ /* ruido em camadas, normais DXN e rugosidade, gerados no inicio */
		static uint32_t tx[128 * 128];
		static uint8_t h[128 * 128];
		static uint16_t dxn[32 * 32 * 8];
		for (int y = 0; y < 128; y++)
			for (int x = 0; x < 128; x++) {
				float v = 0, amp = .5f;
				for (int cell = 32; cell >= 2; cell /= 2, amp *= .55f) {
					const int m = 128 / cell, ix = x / cell, iy = y / cell;
					float fx = (x % cell) / (float)cell, fy = (y % cell) / (float)cell;
					fx *= fx * (3 - 2 * fx); fy *= fy * (3 - 2 * fy);
					const float a = noise(ix, iy), b = noise((ix + 1) % m, iy), c = noise(ix, (iy + 1) % m), d = noise((ix + 1) % m, (iy + 1) % m);
					v += amp * (a + (b - a) * fx + (c - a + (a - b - c + d) * fx) * fy);
				}
				h[y * 128 + x] = (uint8_t)(fminf(v, 1) * 255);
				const uint32_t rough = (uint32_t)(noise(x / 3 + 71, y / 3) * 255);
				tx[y * 128 + x] = 0xFF000000u | (uint32_t)h[y * 128 + x] << 16 | rough << 8;
			}
		for (int by = 0; by < 32; by++)
			for (int bx = 0; bx < 32; bx++)
				for (int ch = 0; ch < 2; ch++) {
					int v[16], lo = 255, hi = 0;
					for (int i = 0; i < 16; i++) {
						const int x = bx * 4 + i % 4, y = by * 4 + i / 4;
						const int d = ch ? h[((y + 1) & 127) * 128 + x] - h[((y - 1) & 127) * 128 + x]
							: h[y * 128 + ((x + 1) & 127)] - h[y * 128 + ((x - 1) & 127)];
						v[i] = 128 - d * 4; v[i] = v[i] < 0 ? 0 : v[i] > 255 ? 255 : v[i];
						if (v[i] < lo) lo = v[i];
						if (v[i] > hi) hi = v[i];
					}
					uint64_t idx = 0;
					for (int i = 0; i < 16 && hi > lo; i++) {
						const int t = ((hi - v[i]) * 7 + (hi - lo) / 2) / (hi - lo);
						idx |= (uint64_t)(t == 0 ? 0 : t == 7 ? 1 : t + 1) << (3 * i);
					}
					uint16_t *o = &dxn[((by * 32 + bx) * 2 + ch) * 4];
					o[0] = (uint16_t)(hi | lo << 8);
					for (int k = 0; k < 3; k++) o[1 + k] = (uint16_t)(idx >> (16 * k));
				}
		if (!NT_SUCCESS(xsdk_texture_create(&noisetex, XSDK_FORMAT_A8R8G8B8, 128, 128, 1, true))
			|| !NT_SUCCESS(xsdk_texture_create(&normtex, XSDK_FORMAT_DXN, 128, 128, 1, true))
			|| !NT_SUCCESS(xsdk_texture_create(&refl, XSDK_FORMAT_A8R8G8B8, W, H, 1, true))
			|| !NT_SUCCESS(xsdk_texture_create(&shot, XSDK_FORMAT_A8R8G8B8, W, H, 1, true))) return 1;
		xsdk_texture_upload(&noisetex, 0, tx, 512);
		xsdk_texture_upload(&normtex, 0, dxn, 512);
		xsdk_gpu_invalidate(noisetex.address, noisetex.size_bytes);
		xsdk_gpu_invalidate(normtex.address, normtex.size_bytes);
		const XsdkSampler ws = { .mag_filter = XSDK_FILTER_LINEAR, .min_filter = XSDK_FILTER_LINEAR, .mip_filter = XSDK_FILTER_POINT,
			.address_u = XSDK_ADDRESS_WRAP, .address_v = XSDK_ADDRESS_WRAP };
		xsdk_texture_sampler_state(&wrap, &ws);
		const XsdkDepthStencil ro = { .depth_test = true, .depth_write = false, .depth_compare = XSDK_COMPARE_LESS_EQUAL };
		xsdk_gpu_depth_stencil_state(&nowrite, &ro);
		XsdkBlend bl = { XSDK_BLEND_SRC_ALPHA, XSDK_BLEND_ONE_MINUS_SRC_ALPHA, XSDK_BLEND_OP_ADD,
			XSDK_BLEND_ONE, XSDK_BLEND_ZERO, XSDK_BLEND_OP_ADD, XSDK_WRITE_ALL, false };
		xsdk_gpu_blend_state(&alpha, &bl);
		bl.color_source = XSDK_BLEND_ONE; bl.color_dest = XSDK_BLEND_ONE;
		xsdk_gpu_blend_state(&add, &bl);
		if (!NT_SUCCESS(xsdk_shader_load(&pvs, post_vert.container, post_vert.container_bytes))
			|| !NT_SUCCESS(xsdk_shader_load(&pps, post_frag.container, post_frag.container_bytes))
			|| !NT_SUCCESS(xsdk_shader_set_vertex_layout(&pvs, layout, 3, (const uint32_t[]){ 12, 12 }))) return 1;
	}
	music = fopen("game:\\data\\trilha.pcm", "rb");
	reset();
	const float hz = (float)KeQueryPerformanceFrequency();
	uint64_t last = __builtin_ppc_get_timebase();
	unsigned prev = 0;
	float fps = 60;
	for (;;) {
		INPUT_STATE in = { 0 };
		if (XamInputGetState(0, 0, &in) != ERROR_SUCCESS) memset(&in, 0, sizeof in);
		const unsigned b = in.gamepad.buttons;
		const unsigned hit = b & ~prev;
		prev = b;
		if (b & INPUT_GAMEPAD_BACK) break;
		const uint64_t now = __builtin_ppc_get_timebase();
		const float real = (now - last) / hz, dt = fminf(real, .05f);
		last = now;
		if (real > 0) fps += (1 / real - fps) * .05f;
		if (state == MENU) { if (hit & INPUT_GAMEPAD_A) { reset(); state = PLAY; } }
		else if (state == PAUSE) {
			if (hit & (INPUT_GAMEPAD_START | INPUT_GAMEPAD_A)) state = PLAY;
			if (hit & INPUT_GAMEPAD_Y) { reset(); state = MENU; }
		} else if (g.dead || g.won) { if (hit & INPUT_GAMEPAD_A) { reset(); state = MENU; } }
		else if (hit & INPUT_GAMEPAD_START) state = PAUSE;
		float ax = in.gamepad.thumb_lx / 32768.0f, ay = in.gamepad.thumb_ly / 32768.0f;
		if (fabsf(ax) < .25f) ax = 0;
		if (fabsf(ay) < .25f) ay = 0;
		if (b & INPUT_GAMEPAD_DPAD_LEFT) ax = -1;
		if (b & INPUT_GAMEPAD_DPAD_RIGHT) ax = 1;
		if (b & INPUT_GAMEPAD_DPAD_UP) ay = 1;
		if (b & INPUT_GAMEPAD_DPAD_DOWN) ay = -1;
		if (state == PLAY) update(ax, ay, b, dt);
		const int playing = state == PLAY && !g.dead && !g.won;
		snd.engine = playing && g.drive ? .2f + (ay > 0 ? .8f * ay : 0) : 0;
		snd.walk = playing && !g.drive && (ax || ay);
		if (playing && snd.echo > 0 && (snd.echo -= dt) <= 0) laugh(2.2f, 300, .12f, 1);
		audio();

		buf ^= 1; n = 0;
		scene();
		const int world = n;
		/* barras de medo e motor */
		const float fw = -.9f + .6f * g.fear, ew = -.9f + .6f * g.engine;
		quad((const float[4][3]){ {-.9f,.9f,0},{fw,.9f,0},{fw,.85f,0},{-.9f,.85f,0} }, g.fear > .66f ? RGB(255,210,0) : RGB(220,220,220));
		quad((const float[4][3]){ {-.9f,.82f,0},{ew,.82f,0},{ew,.79f,0},{-.9f,.79f,0} }, RGB(60,220,90));
		const int post = n;
		quv((const float[4][3]){ {-1,1,0},{1,1,0},{1,-1,0},{-1,-1,0} }, 0);

		const float cx = g.x + sinf(g.t * 37) * g.fear * .15f, cy = 5 + cosf(g.t * 29) * g.fear * .15f, cz = g.z - 11;
		const float si = .27f, co = .963f, f = 1.6f, sx = f * H / W, q = 200 / (200 - .5f);
		const float w3 = si * cy - co * cz;
		const float m[16] = { sx,0,0,0,  0,f*co,-q*si,-si,  0,f*si,q*co,co,  -sx*cx,-f*(co*cy+si*cz),q*w3-q*.5f,w3 };
		float mm[16];
		memcpy(mm, m, sizeof mm);
		for (int k = 4; k < 8; k++) mm[k] = -mm[k]; /* mundo espelhado */
		static const float id[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
		const int lake = g.z > 65 && g.z < 130;
		float k[8] = { cx, cy, cz, g.t, 0,0,0,0 };

		xsdk_gpu_invalidate(xsdk_gpu_address(vpos[buf]), n * 12);
		xsdk_gpu_invalidate(xsdk_gpu_address(vatt[buf]), n * 12);
		uint32_t address;
		if (!NT_SUCCESS(xsdk_present_begin(&address, 5000))) break;
#define BIND(v_, p_, vh, ph) do { xsdk_gpu_set_target(W, H); xsdk_gpu_set_depth_stencil(&depth); \
		xsdk_gpu_set_shaders(&v_, &p_); xsdk_built_shader_set_literals(&vh); xsdk_built_shader_set_literals(&ph); \
		xsdk_gpu_set_vertices(0, xsdk_gpu_address(vpos[buf]), n * 12); \
		xsdk_gpu_set_vertices(1, xsdk_gpu_address(vatt[buf]), n * 12); } while (0)
#define RANGE(a_, b_) do { xsdk_gpu_set_vertices(0, xsdk_gpu_address(vpos[buf]) + (a_) * 12, ((b_) - (a_)) * 12); \
		xsdk_gpu_set_vertices(1, xsdk_gpu_address(vatt[buf]) + (a_) * 12, ((b_) - (a_)) * 12); \
		if ((b_) > (a_)) xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, (b_) - (a_)); } while (0)
#define MVP(x_) xsdk_gpu_set_vertex_constants(WORLD_VERT_PUSH, x_, WORLD_VERT_PUSH_REGISTERS)
#define FRAG() do { xsdk_gpu_set_pixel_constants(WORLD_FRAG_PUSH, k, WORLD_FRAG_PUSH_REGISTERS); \
		xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_0, &noisetex, &wrap); \
		xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_1, &normtex, &wrap); \
		xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_2, lake ? &refl : &white, &sampler); } while (0)
		if (lake) { /* passe 1: reflexo planar */
			BIND(vs, ps, world_vert, world_frag);
			xsdk_gpu_set_pixel_constants(WORLD_FRAG_PUSH, k, WORLD_FRAG_PUSH_REGISTERS);
			xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_0, &noisetex, &wrap);
			MVP(id); RANGE(0, 6);
			MVP(mm); RANGE(ground_end, solid_end);
			xsdk_gpu_resolve(refl.address, W, H, 0xFF000000);
		}
		/* passe 2: cena */
		BIND(vs, ps, world_vert, world_frag);
		k[4] = lake;
		FRAG();
		MVP(id); RANGE(0, 6);
		MVP(m); RANGE(6, solid_end);
		xsdk_gpu_set_depth_stencil(&nowrite);
		xsdk_gpu_set_blend(&alpha); RANGE(solid_end, soft_end);
		xsdk_gpu_set_blend(&add); RANGE(soft_end, world);
		xsdk_gpu_resolve(shot.address, W, H, 0xFF000000);
		/* passe 3: desfoque, cor de cinema, HUD e textos */
		BIND(pvs, pps, post_vert, post_frag);
		const float blur[4] = { g.drive && g.moving && state == PLAY ? .045f : 0, g.dead, g.won, g.fear };
		xsdk_gpu_set_pixel_constants(POST_FRAG_PUSH, blur, POST_FRAG_PUSH_REGISTERS);
		xsdk_gpu_set_texture(POST_FRAG_SAMPLER_0_0, &shot, &sampler);
		RANGE(post, n);
		if (state == PLAY) {
			BIND(vs, ps, world_vert, world_frag);
			FRAG(); MVP(id); RANGE(world, post);
		}
		hud(fps);
		xsdk_gpu_resolve(address, W, H, 0xFF000000);
		xsdk_present_end();
	}
	xsdk_audio_close();
	return 0;
}
