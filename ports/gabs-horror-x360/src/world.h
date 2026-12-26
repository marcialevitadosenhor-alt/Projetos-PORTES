// Cenas 3D (wN.scn, ver tools/convert_3d.py) na GPU Xenos, com camera livre.
#include "xsdk/log.h"
#include <math.h>
#include "world_name.h"
#include "gabs_shaders.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/texture.h"

typedef struct { int tex, frames, verts; float fps; volatile uint32_t *pos, *attr; float lo[3], hi[3]; } Chunk;
typedef struct { float x, y, z, yaw, pitch, near, far, extent; } WorldCamera;

static void world_draw_chunks(const float *, float, float, float, float, unsigned, int, int, Chunk *, uint32_t, XsdkTexture *);
static void world_camera_matrix(float *, const WorldCamera *);
static void world_update_camera(WorldCamera *, const float *, float, int *, unsigned *, const INPUT_STATE *);

/* Estado reutilizavel da cena. O explorador continua sendo o proprietario do
 * ciclo de vida; estes passos isolam update/draw para futura composicao 3D/2D. */
typedef struct {
	WorldCamera camera;
	Chunk *chunks;
	uint32_t nchunks, ntex;
	XsdkTexture *tex;
	float *tri;
	float eye, limit;
	int gfx, opt, walk;
	unsigned buttons, frame;
} WorldRuntime;

static XsdkShader world_vs, world_ps, composite_vs, composite_ps;
static int composite_vs_loaded, composite_ps_loaded;
static XsdkTexture composite_scene, composite_overlay;
static int composite_scene_loaded, composite_overlay_loaded;
static volatile uint32_t *composite_positions, *composite_attributes;
static XsdkSamplerState composite_sampler;
static int composite_ready;

static void composite_write(volatile uint32_t *dst, const void *src, uint32_t bytes)
{
	for (uint32_t i = 0; i < bytes / 4; i++) {
		uint32_t word;
		memcpy(&word, (const uint8_t *)src + i * 4, 4);
		dst[i] = word;
	}
	xsdk_gpu_invalidate(xsdk_gpu_address(dst), bytes);
}

static void world_runtime_draw(WorldRuntime *w);

static int world_composite_present(WorldRuntime *w, uint32_t *canvas, uint32_t address)
{
	if (!w || !canvas || !composite_ready) return 0;
	for (int i = 0; i < W * H; i++) canvas[i] = __builtin_bswap32(canvas[i]);
	xsdk_texture_upload_rows(&composite_overlay, 0, 0, H, canvas, W * 4);
	xsdk_gpu_invalidate(composite_overlay.address, composite_overlay.size_bytes);

	xsdk_gpu_set_target(W, H);
	world_runtime_draw(w);
	xsdk_gpu_resolve_texture(&composite_scene, 0xFF000000);

	/* A resolve limpa o estado de desenho; cada passe configura tudo novamente. */
	xsdk_gpu_set_target(W, H);
	xsdk_gpu_set_shaders(&composite_vs, &composite_ps);
	xsdk_built_shader_set_literals(&composite_vert);
	xsdk_built_shader_set_literals(&composite_frag);
	xsdk_gpu_set_texture(COMPOSITE_FRAG_SAMPLER_0_0, &composite_scene, &composite_sampler);
	xsdk_gpu_set_texture(COMPOSITE_FRAG_SAMPLER_0_1, &composite_overlay, &composite_sampler);
	xsdk_gpu_set_vertices(0, xsdk_gpu_address(composite_positions), 4 * 3 * sizeof(float));
	xsdk_gpu_set_vertices(1, xsdk_gpu_address(composite_attributes), 4 * 3 * sizeof(uint32_t));
	xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_STRIP, 4);
	xsdk_gpu_resolve(address, W, H, 0xFF000000);
	return 1;
}




static void world_runtime_update(WorldRuntime *w, const INPUT_STATE *in)
{
	world_update_camera(&w->camera, w->tri, w->eye, &w->walk, &w->buttons, in);
}

static void world_runtime_draw(WorldRuntime *w)
{
	float m[16];
	world_camera_matrix(m, &w->camera);
	world_draw_chunks(m, w->camera.x, w->camera.y, w->camera.z, w->limit,
		w->frame++, w->gfx, w->opt, w->chunks, w->nchunks, w->tex);
}

/* Renderiza o mundo numa textura, depois combina a camada 2D com alfa real.
 * O canvas e convertido para a ordem de bytes esperada pela textura Xenos. */

static int world_vs_loaded, world_ps_loaded;
static XsdkDepthStencilState world_depth;
static XsdkSamplerState world_sampler[3]; // alto, ultra, extremo

static void world_shutdown(void)
{
	composite_ready = 0;
	if (composite_attributes) { xsdk_gpu_free(composite_attributes); composite_attributes = 0; }
	if (composite_positions) { xsdk_gpu_free(composite_positions); composite_positions = 0; }
	if (composite_overlay_loaded) { xsdk_texture_free(&composite_overlay); composite_overlay_loaded = 0; }
	if (composite_scene_loaded) { xsdk_texture_free(&composite_scene); composite_scene_loaded = 0; }
	if (composite_ps_loaded) { xsdk_shader_free(&composite_ps); composite_ps_loaded = 0; }
	if (composite_vs_loaded) { xsdk_shader_free(&composite_vs); composite_vs_loaded = 0; }
	if (world_ps_loaded) { xsdk_shader_free(&world_ps); world_ps_loaded = 0; }
	if (world_vs_loaded) { xsdk_shader_free(&world_vs); world_vs_loaded = 0; }
}

static int world_init(void)
{
	static const XsdkVertexElement layout[] = {
		{ .usage = XSDK_USAGE_POSITION, .format = XSDK_VERTEX_FLOAT3, .stream = 0 },
		{ .usage = XSDK_USAGE_COLOR, .format = XSDK_VERTEX_UBYTE4N, .stream = 1, .offset_bytes = 8 },
		{ .usage = XSDK_USAGE_TEXCOORD, .format = XSDK_VERTEX_FLOAT2, .stream = 1 },
	};
	NTSTATUS status = xsdk_shader_load(&world_vs, world_vert.container, world_vert.container_bytes);
	if (!NT_SUCCESS(status)) goto fail;
	world_vs_loaded = 1;
	status = xsdk_shader_load(&world_ps, world_frag.container, world_frag.container_bytes);
	if (!NT_SUCCESS(status)) goto fail;
	world_ps_loaded = 1;
	status = xsdk_shader_set_vertex_layout(&world_vs, layout, 3, (const uint32_t[]){ 12, 12 });
	if (!NT_SUCCESS(status)) goto fail;
	const XsdkDepthStencil depth = { .depth_test = true, .depth_write = true, .depth_compare = XSDK_COMPARE_LESS_EQUAL };
	xsdk_gpu_depth_stencil_state(&world_depth, &depth);
	for (int q = 0; q < 3; q++) {
		const XsdkSampler sampler = { .mag_filter = XSDK_FILTER_LINEAR, .min_filter = XSDK_FILTER_LINEAR,
			.mip_filter = XSDK_FILTER_LINEAR, .max_anisotropy = q == 2 ? 16 : q ? 8 : 2, .lod_bias = q == 2 ? -0.6f : q ? -0.2f : 0.3f,
			.address_u = XSDK_ADDRESS_WRAP, .address_v = XSDK_ADDRESS_WRAP };
		xsdk_texture_sampler_state(&world_sampler[q], &sampler);
	}
	status = xsdk_shader_load(&composite_vs, composite_vert.container, composite_vert.container_bytes);
	if (!NT_SUCCESS(status)) goto fail;
	composite_vs_loaded = 1;
	status = xsdk_shader_load(&composite_ps, composite_frag.container, composite_frag.container_bytes);
	if (!NT_SUCCESS(status)) goto fail;
	composite_ps_loaded = 1;
	status = xsdk_shader_set_vertex_layout(&composite_vs, layout, 3, (const uint32_t[]){ 12, 12 });
	if (!NT_SUCCESS(status)) goto fail;
	status = xsdk_texture_create(&composite_scene, XSDK_FORMAT_A8R8G8B8, W, H, 1, true);
	if (!NT_SUCCESS(status)) goto fail;
	composite_scene_loaded = 1;
	status = xsdk_texture_create(&composite_overlay, XSDK_FORMAT_A8R8G8B8, W, H, 1, true);
	if (!NT_SUCCESS(status)) goto fail;
	composite_overlay_loaded = 1;
	composite_positions = xsdk_gpu_alloc(4 * 3 * sizeof(float));
	composite_attributes = xsdk_gpu_alloc(4 * 3 * sizeof(uint32_t));
	if (!composite_positions || !composite_attributes) goto fail;
	static const float positions[4][3] = {
		{ -1.0f,  1.0f, 0.0f }, { 1.0f,  1.0f, 0.0f },
		{ -1.0f, -1.0f, 0.0f }, { 1.0f, -1.0f, 0.0f }
	};
	static const struct { float uv[2]; uint32_t color; } attributes[4] = {
		{ { 0.0f, 0.0f }, 0xFFFFFFFF }, { { 1.0f, 0.0f }, 0xFFFFFFFF },
		{ { 0.0f, 1.0f }, 0xFFFFFFFF }, { { 1.0f, 1.0f }, 0xFFFFFFFF }
	};
	composite_write(composite_positions, positions, sizeof positions);
	composite_write(composite_attributes, attributes, sizeof attributes);
	const XsdkSampler sampler = { .mag_filter = XSDK_FILTER_LINEAR, .min_filter = XSDK_FILTER_LINEAR,
		.mip_filter = XSDK_FILTER_POINT, .address_u = XSDK_ADDRESS_CLAMP, .address_v = XSDK_ADDRESS_CLAMP };
	xsdk_texture_sampler_state(&composite_sampler, &sampler);
	composite_ready = 1;
	return 1;
fail:
	world_shutdown();
	return 0;
}

// Le words 32-bit (ja big-endian) do arquivo direto para memoria da GPU.
static volatile uint32_t *read_gpu(FILE *f, size_t bytes)
{
	static uint32_t block[16384];
	volatile uint32_t *memory = xsdk_gpu_alloc(bytes);
	if (!memory) return 0;
	for (size_t at = 0; at < bytes; at += sizeof block) {
		const size_t n = bytes - at < sizeof block ? bytes - at : sizeof block;
		if (fread(block, 1, n, f) != n) { xsdk_gpu_free(memory); return 0; }
		for (size_t i = 0; i < n / 4; i++) memory[at / 4 + i] = block[i];
	}
	xsdk_gpu_invalidate(xsdk_gpu_address(memory), bytes);
	return memory;
}

// m = a * b, colunas em sequencia.
static void mul(float *m, const float *a, const float *b)
{
	float r[16];
	for (int c = 0; c < 4; c++)
		for (int l = 0; l < 4; l++)
			r[c * 4 + l] = a[l] * b[c * 4] + a[4 + l] * b[c * 4 + 1] + a[8 + l] * b[c * 4 + 2] + a[12 + l] * b[c * 4 + 3];
	memcpy(m, r, sizeof r);
}

static float axis(int16_t v) { return v > 8000 || v < -8000 ? v / 32768.0f : 0; }

// Envia o nivel 0 e gera os mipmaps (media 2x2) no proprio buffer: sem eles as texturas cintilam ao longe.
static void upload_mips(XsdkTexture *t, uint32_t *p, uint32_t w, uint32_t h, uint32_t levels)
{
	for (uint32_t level = 0; level < levels; level++) {
		xsdk_texture_upload(t, level, p, w * 4);
		const uint32_t nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
		for (uint32_t y = 0; y < nh; y++)
			for (uint32_t x = 0; x < nw; x++) {
				const uint32_t x1 = w > 1 ? x * 2 + 1 : 0, y1 = h > 1 ? y * 2 + 1 : 0;
				const uint32_t a = p[(h > 1 ? y * 2 : 0) * w + (w > 1 ? x * 2 : 0)], b = p[(h > 1 ? y * 2 : 0) * w + x1];
				const uint32_t c = p[y1 * w + (w > 1 ? x * 2 : 0)], d = p[y1 * w + x1];
				uint32_t out = 0;
				for (int k = 0; k < 32; k += 8)
					out |= ((a >> k & 255) + (b >> k & 255) + (c >> k & 255) + (d >> k & 255)) / 4 << k;
				p[y * nw + x] = out;
			}
		w = nw;
		h = nh;
	}
}

// colisao: triangulos soltos; raio de o na direcao d, devolve a distancia ou max.
#define GN 96
#define WORLD_GRID_MAX_REFS (4u * 1024u * 1024u)
static struct { float x, z, sx, sz; int *first, *list; } grid;
static void grid_release(void)
{
	free(grid.first);
	free(grid.list);
	memset(&grid, 0, sizeof grid);
}
static int cell_of(float v, float min, float size) { const int i = (int)((v - min) / size); return i < 0 ? 0 : i >= GN ? GN - 1 : i; }
// Indexa os triangulos por celula da planta, com limite de memoria e rollback em falhas.
static int grid_build(const float *tri, int count)
{
	grid_release();
	if (!tri || count <= 0 || count > 600000) return 0;
	float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
	for (int i = 0; i < count * 3; i++)
		for (int k = 0; k < 2; k++) {
			const float v = tri[i * 3 + k * 2];
			if (v < lo[k]) lo[k] = v;
			if (v > hi[k]) hi[k] = v;
		}
	grid.x = lo[0]; grid.z = lo[1];
	grid.sx = (hi[0] - lo[0]) / GN + 1; grid.sz = (hi[1] - lo[1]) / GN + 1;
	grid.first = calloc(GN * GN + 1, sizeof *grid.first);
	if (!grid.first) goto fail;
	uint32_t total = 0;
	for (int i = count - 1; i >= 0; i--) {
		const float *t = tri + (size_t)i * 9;
		const int x0 = cell_of(fminf(t[0], fminf(t[3], t[6])), grid.x, grid.sx), x1 = cell_of(fmaxf(t[0], fmaxf(t[3], t[6])), grid.x, grid.sx);
		const int z0 = cell_of(fminf(t[2], fminf(t[5], t[8])), grid.z, grid.sz), z1 = cell_of(fmaxf(t[2], fmaxf(t[5], t[8])), grid.z, grid.sz);
		for (int z = z0; z <= z1; z++)
			for (int x = x0; x <= x1; x++) {
				if (++total > WORLD_GRID_MAX_REFS) goto fail;
				grid.first[z * GN + x]++;
			}
	}
	for (int k = 1; k <= GN * GN; k++) grid.first[k] += grid.first[k - 1];
	grid.list = malloc((size_t)total * sizeof *grid.list);
	if (!grid.list) goto fail;
	for (int i = count - 1; i >= 0; i--) {
		const float *t = tri + (size_t)i * 9;
		const int x0 = cell_of(fminf(t[0], fminf(t[3], t[6])), grid.x, grid.sx), x1 = cell_of(fmaxf(t[0], fmaxf(t[3], t[6])), grid.x, grid.sx);
		const int z0 = cell_of(fminf(t[2], fminf(t[5], t[8])), grid.z, grid.sz), z1 = cell_of(fmaxf(t[2], fmaxf(t[5], t[8])), grid.z, grid.sz);
		for (int z = z0; z <= z1; z++)
			for (int x = x0; x <= x1; x++)
				grid.list[--grid.first[z * GN + x]] = i;
	}
	return 1;
fail:
	grid_release();
	return 0;
}
static float ray(const float *all, const float *o, const float *d, float max)
{
	const int x0 = cell_of(o[0], grid.x, grid.sx), x1 = cell_of(o[0] + d[0] * max, grid.x, grid.sx);
	const int z0 = cell_of(o[2], grid.z, grid.sz), z1 = cell_of(o[2] + d[2] * max, grid.z, grid.sz);
	for (int cz = z0 < z1 ? z0 : z1; cz <= (z0 > z1 ? z0 : z1); cz++)
	for (int cx = x0 < x1 ? x0 : x1; cx <= (x0 > x1 ? x0 : x1); cx++)
	for (int j = grid.first[cz * GN + cx]; j < grid.first[cz * GN + cx + 1]; j++) {
		const float *tri = all + (size_t)grid.list[j] * 9;
		if (d[1] != 0) { // raio vertical: descarta rapido pela planta
			if ((tri[0] > o[0] && tri[3] > o[0] && tri[6] > o[0]) || (tri[0] < o[0] && tri[3] < o[0] && tri[6] < o[0])
				|| (tri[2] > o[2] && tri[5] > o[2] && tri[8] > o[2]) || (tri[2] < o[2] && tri[5] < o[2] && tri[8] < o[2])) continue;
		} else if ((tri[1] > o[1] && tri[4] > o[1] && tri[7] > o[1]) || (tri[1] < o[1] && tri[4] < o[1] && tri[7] < o[1])) continue;
		const float ax = tri[3] - tri[0], ay = tri[4] - tri[1], az = tri[5] - tri[2];
		const float bx = tri[6] - tri[0], by = tri[7] - tri[1], bz = tri[8] - tri[2];
		const float px = d[1] * bz - d[2] * by, py = d[2] * bx - d[0] * bz, pz = d[0] * by - d[1] * bx;
		const float det = ax * px + ay * py + az * pz;
		if (det > -1e-4f && det < 1e-4f) continue;
		const float inv = 1 / det, tx = o[0] - tri[0], ty = o[1] - tri[1], tz = o[2] - tri[2];
		const float u = (tx * px + ty * py + tz * pz) * inv;
		if (u < 0 || u > 1) continue;
		const float qx = ty * az - tz * ay, qy = tz * ax - tx * az, qz = tx * ay - ty * ax;
		const float v = (d[0] * qx + d[1] * qy + d[2] * qz) * inv;
		if (v < 0 || u + v > 1) continue;
		const float t = (bx * qx + by * qy + bz * qz) * inv;
		if (t > 0 && t < max) max = t;
	}
	return max;
}
// 0 se a caixa esta toda fora de algum plano da camera (matriz em colunas).
static int visible(const float *m, const float *lo, const float *hi)
{
	int out[6] = { 0 };
	for (int k = 0; k < 8; k++) {
		const float x = k & 1 ? hi[0] : lo[0], y = k & 2 ? hi[1] : lo[1], z = k & 4 ? hi[2] : lo[2];
		float v[4];
		for (int r = 0; r < 4; r++) v[r] = m[r] * x + m[4 + r] * y + m[8 + r] * z + m[12 + r];
		out[0] += v[0] < -v[3]; out[1] += v[0] > v[3]; out[2] += v[1] < -v[3];
		out[3] += v[1] > v[3]; out[4] += v[2] < 0; out[5] += v[2] > v[3];
	}
	for (int i = 0; i < 6; i++)
		if (out[i] == 8) return 0;
	return 1;
}

/* Desenha apenas a geometria da cena no alvo GPU ja ativo. Separado do loop de exploracao
 * para permitir reutilizar o mesmo passe num loop externo (por exemplo, a partida musical). */
static void world_draw_chunks(const float *m, float x, float y, float z, float limit, unsigned frame,
	int gfx, int opt, Chunk *chunks, uint32_t nchunks, XsdkTexture *tex)
{
	xsdk_gpu_set_depth_stencil(&world_depth);
	xsdk_gpu_set_shaders(&world_vs, &world_ps);
	xsdk_built_shader_set_literals(&world_vert);
	xsdk_built_shader_set_literals(&world_frag);
	xsdk_gpu_set_vertex_constants(WORLD_VERT_PUSH, m, WORLD_VERT_PUSH_REGISTERS);
	for (uint32_t i = 0; i < nchunks; i++) {
		const Chunk *c = &chunks[i];
		if (opt) {
			const float eye_at[3] = { x, y, z };
			float far2 = 0;
			for (int axis = 0; axis < 3; axis++) {
				const float d = eye_at[axis] < c->lo[axis] ? c->lo[axis] - eye_at[axis]
					: eye_at[axis] > c->hi[axis] ? eye_at[axis] - c->hi[axis] : 0;
				far2 += d * d;
			}
			if (far2 > limit * limit || !visible(m, c->lo, c->hi)) continue;
		}
		// 60 quadros por segundo de tela
		const int k = c->frames > 1 ? (int)((opt == 3 ? frame & ~3u : frame) * c->fps / 60) % c->frames : 0;
		xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_0, &tex[c->tex], &world_sampler[opt == 3 ? 0 : gfx]);
		xsdk_gpu_set_vertices(0, xsdk_gpu_address(c->pos) + (uint32_t)k * c->verts * 12, c->verts * 12);
		xsdk_gpu_set_vertices(1, xsdk_gpu_address(c->attr), c->verts * 12);
		xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, c->verts);
	}
}

/* Matriz de camera independente do loop de input/apresentacao. O mesmo calculo
 * pode ser chamado pelo explorador ou pelo loop principal da partida. */
static void world_camera_matrix(float *m, const WorldCamera *camera)
{
	const float fy = 1.0f / tanf(0.5f), fz = camera->far / (camera->near - camera->far);
	float projection[16] = { fy * H / W, 0, 0, 0, 0, fy, 0, 0, 0, 0, fz, -1, 0, 0, camera->near * fz, 0 };
	const float cp = cosf(camera->pitch), sp = sinf(camera->pitch), cy = cosf(camera->yaw), sy = sinf(camera->yaw);
	const float rx[16] = { 1, 0, 0, 0, 0, cp, -sp, 0, 0, sp, cp, 0, 0, 0, 0, 1 };
	const float ry[16] = { cy, 0, sy, 0, 0, 1, 0, 0, -sy, 0, cy, 0, 0, 0, 0, 1 };
	const float translation[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -camera->x, -camera->y, -camera->z, 1 };
	mul(m, projection, rx);
	mul(m, m, ry);
	mul(m, m, translation);
}

/* Atualiza a camera e o deslocamento do jogador sem ler controles nem
 * apresentar quadros. Pode ser chamado pelo loop principal da aplicacao. */
static void world_update_camera(WorldCamera *camera, const float *tri, float eye,
	int *walk, unsigned *buttons, const INPUT_STATE *in)
{
	camera->yaw -= 0.045f * axis(in->gamepad.thumb_rx);
	camera->pitch += 0.035f * axis(in->gamepad.thumb_ry);
	camera->pitch = camera->pitch > 1.5f ? 1.5f : camera->pitch < -1.5f ? -1.5f : camera->pitch;
	const float speed = camera->extent / 180 * (in->gamepad.buttons & INPUT_GAMEPAD_A ? 4 : 1);
	const float side = speed * axis(in->gamepad.thumb_lx), ahead = speed * axis(in->gamepad.thumb_ly);
	const float sy = sinf(camera->yaw), cy = cosf(camera->yaw), sp = sinf(camera->pitch), cp = cosf(camera->pitch);
	if (in->gamepad.buttons & ~*buttons & INPUT_GAMEPAD_Y && tri) *walk ^= 1;
	*buttons = in->gamepad.buttons;
	if (*walk) {
		float move[3] = { side * cy - ahead * sy, 0, -side * sy - ahead * cy };
		for (int k = 0; k < 3; k += 2) {
			if (move[k] == 0) continue;
			float d[3] = { 0 };
			d[k] = move[k] > 0 ? 1 : -1;
			const float step = fabsf(move[k]);
			const float o[3] = { camera->x, camera->y - eye * 0.45f, camera->z };
			if (ray(tri, o, d, step + eye * 0.25f) >= step + eye * 0.25f) k ? (camera->z += move[k]) : (camera->x += move[k]);
		}
		const float o[3] = { camera->x, camera->y, camera->z }, down[3] = { 0, -1, 0 };
		const float floor = ray(tri, o, down, eye * 6);
		if (floor < eye * 6) camera->y += floor < eye ? eye - floor : -(floor - eye > 12 ? 12 : floor - eye);
	} else {
		camera->x += side * cy - ahead * sy * cp;
		camera->z += -side * sy - ahead * cy * cp;
		camera->y += ahead * sp + speed * (in->gamepad.right_trigger - in->gamepad.left_trigger) / 255.0f;
	}
}

static void world_release_scene(Chunk *chunks, uint32_t nchunks, XsdkTexture *tex,
	uint32_t ntex, float *tri, FILE *f)
{
	/* Aguarda a GPU soltar os recursos antes de liberar memoria. */
	xsdk_gpu_wait(xsdk_gpu_fence(), 1000);
	for (uint32_t i = 0; i < nchunks; i++) {
		if (chunks[i].pos) xsdk_gpu_free(chunks[i].pos);
		if (chunks[i].attr) xsdk_gpu_free(chunks[i].attr);
	}
	for (uint32_t i = 0; i < ntex; i++) xsdk_texture_free(&tex[i]);
	free(chunks);
	free(tex);
	free(tri);
	free(grid.first);
	free(grid.list);
	memset(&grid, 0, sizeof grid);
	if (f) fclose(f);
}

static int world_load(WorldRuntime *w, const char *dir, const char *file, int gfx, int opt)
{
	char path[128];
	if (!w || !dir || !safe_world_filename(file)) return 0;
	struct { char magic[4]; uint32_t ntex, nchunks; float cam[6]; } head = { 0 };
	XsdkTexture *tex = 0;
	Chunk *chunks = 0;
	uint32_t ntex = 0, nchunks = 0;
	float *tri = 0;
	snprintf(path, sizeof path, "%s%s", dir, file);
	FILE *f = fopen(path, "rb");
	if (!f) { xsdk_log_write("FAIL: fase 3D sem arquivo: %s", path); return 0; }
	if (fread(&head, sizeof head, 1, f) != 1 || memcmp(head.magic, "SCN1", 4) || !head.ntex || !head.nchunks || head.ntex > 2048 || head.nchunks > 16384) goto fail;
	tex = calloc(head.ntex, sizeof *tex);
	chunks = calloc(head.nchunks, sizeof *chunks);
	if (!tex || !chunks) goto fail;
	for (; ntex < head.ntex; ntex++) {
		uint32_t size[2];
		if (fread(size, 4, 2, f) != 2 || !size[0] || !size[1] || size[0] > 1024 || size[1] > 1024) goto fail;
		uint32_t *texels = malloc((size_t)size[0] * size[1] * 4);
		uint32_t levels = 1;
		const uint32_t fsize[2] = { size[0], size[1] };
		if (!texels || fread(texels, 4, (size_t)fsize[0] * fsize[1], f) != (size_t)fsize[0] * fsize[1]) { free(texels); goto fail; }
		// ALTO ou otimizacao maxima: texturas grandes pela metade (menos memoria e banda)
		if ((gfx == 0 || opt == 3) && (size[0] > 256 || size[1] > 256)) {
			size[0] = fsize[0] / 2; size[1] = fsize[1] / 2;
			for (uint32_t y = 0; y < size[1]; y++)
				for (uint32_t x = 0; x < size[0]; x++) texels[y * size[0] + x] = texels[y * 2 * fsize[0] + x * 2];
		}
		while ((size[0] | size[1]) >> levels) levels++;
		if (!NT_SUCCESS(xsdk_texture_create(&tex[ntex], XSDK_FORMAT_A8R8G8B8, size[0], size[1], levels, true))) {
			free(texels);
			goto fail;
		}
		upload_mips(&tex[ntex], texels, size[0], size[1], levels);
		xsdk_gpu_invalidate(tex[ntex].address, tex[ntex].size_bytes);
		free(texels);
	}
	while (nchunks < head.nchunks) {
		Chunk *c = &chunks[nchunks++];
		uint32_t h[3];
		if (fread(h, 4, 3, f) != 3 || fread(&c->fps, 4, 1, f) != 1 || h[0] >= ntex || !h[1] || h[1] > 64 || !h[2] || h[2] > 65535) goto fail;
		c->tex = h[0];
		c->frames = h[1];
		c->verts = h[2];
		if (!(c->pos = read_gpu(f, (size_t)c->frames * c->verts * 12))) goto fail;
		for (int k = 0; k < 3; k++) c->lo[k] = 1e30f, c->hi[k] = -1e30f;
		const volatile float *pf = (const volatile float *)c->pos;
		for (int v = 0; v < c->frames * c->verts; v++)
			for (int k = 0; k < 3; k++) {
				const float value = pf[v * 3 + k];
				if (value < c->lo[k]) c->lo[k] = value;
				if (value > c->hi[k]) c->hi[k] = value;
			}
		if (!(c->attr = read_gpu(f, (size_t)c->verts * 12))) goto fail;
	}
	WorldCamera camera = { .x = head.cam[0], .y = head.cam[1], .z = head.cam[2], .yaw = head.cam[3], .pitch = head.cam[4] };
	const float ext = head.cam[5];
	camera.extent = ext;
	camera.near = ext / 300 > 8 ? 8 : ext / 300;
	camera.far = ext * 4;
	const float limit = opt == 3 ? 2500 : opt == 2 ? 4500 : 1e30f; // distancia de desenho
	// colisao e ponto de partida (wN.col), se a cena tiver
	float start[4] = { 0 };
	uint32_t ntri = 0;
	snprintf(path, sizeof path, "%s%s", dir, file);
	strcpy(path + strlen(path) - 3, "col");
	FILE *cf = fopen(path, "rb");
	if (cf) {
		if (fread(&ntri, 4, 1, cf) != 1 || ntri > 600000 || fread(start, 4, 4, cf) != 4) {
			free(tri); tri = 0; ntri = 0;
		} else if (ntri) {
			tri = malloc((size_t)ntri * 36);
			if (!tri || fread(tri, 36, ntri, cf) != ntri) { free(tri); tri = 0; ntri = 0; }
		}
		fclose(cf);
	}
	if (tri && !grid_build(tri, ntri)) { free(tri); tri = 0; }
	int walk = tri != 0;
	const float eye = start[3];
	if (walk) camera.x = start[0], camera.y = start[1], camera.z = start[2], camera.pitch = 0;

	*w = (WorldRuntime){
		.camera = camera, .chunks = chunks, .nchunks = nchunks, .ntex = ntex, .tex = tex,
		.tri = tri, .eye = eye, .limit = limit, .gfx = gfx, .opt = opt,
		.walk = walk, .buttons = 0, .frame = 0
	};
	fclose(f);
	return 1;
fail:
	xsdk_log_write("FAIL: fase 3D %s: texturas %u/%u, malhas %u/%u", file, (unsigned)ntex, (unsigned)head.ntex,
		(unsigned)nchunks, (unsigned)head.nchunks);
	world_release_scene(chunks, nchunks, tex, ntex, tri, f);
	return 0;
}

static void world_free(WorldRuntime *w)
{
	if (!w) return;
	world_release_scene(w->chunks, w->nchunks, w->tex, w->ntex, w->tri, 0);
	memset(w, 0, sizeof *w);
}

static const char *explore(const char *dir, const char *file, int gfx, int opt)
{
	WorldRuntime runtime = { 0 };
	if (!world_load(&runtime, dir, file, gfx, opt))
		return "Falha ao carregar o 3D (memoria ou arquivo)";
	uint32_t address;
	if (!NT_SUCCESS(xsdk_present_begin(&address, 5000))) {
		world_free(&runtime);
		return "Falha ao apresentar cena 3D";
	}
	xsdk_gpu_set_target(W, H);
	xsdk_gpu_resolve(address, W, H, 0xFF000000);
	xsdk_present_end();
	for (;;) {
		INPUT_STATE in = { 0 };
		XamInputGetState(0, 0, &in);
		if (in.gamepad.buttons & INPUT_GAMEPAD_BACK) break;
		world_runtime_update(&runtime, &in);
		if (!NT_SUCCESS(xsdk_present_begin(&address, 5000))) break;
		xsdk_gpu_set_target(W, H);
		world_runtime_draw(&runtime);
		xsdk_gpu_resolve(address, W, H, 0xFF000000);
		xsdk_present_end();
	}
	world_free(&runtime);
	return 0;
}
