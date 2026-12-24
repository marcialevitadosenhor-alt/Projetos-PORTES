// Cenas 3D (wN.scn, ver tools/convert_3d.py) na GPU Xenos, com camera livre.
#include <math.h>
#include "gabs_shaders.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/texture.h"

typedef struct { int tex, frames, verts; float fps; volatile uint32_t *pos, *attr; } Chunk;
static XsdkShader world_vs, world_ps;
static XsdkDepthStencilState world_depth;
static XsdkSamplerState world_sampler[2]; // 0 alto, 1 ultra

static int world_init(void)
{
	static const XsdkVertexElement layout[] = {
		{ .usage = XSDK_USAGE_POSITION, .format = XSDK_VERTEX_FLOAT3, .stream = 0 },
		{ .usage = XSDK_USAGE_COLOR, .format = XSDK_VERTEX_UBYTE4N, .stream = 1, .offset_bytes = 8 },
		{ .usage = XSDK_USAGE_TEXCOORD, .format = XSDK_VERTEX_FLOAT2, .stream = 1 },
	};
	if (!NT_SUCCESS(xsdk_shader_load(&world_vs, world_vert.container, world_vert.container_bytes))
		|| !NT_SUCCESS(xsdk_shader_load(&world_ps, world_frag.container, world_frag.container_bytes))
		|| !NT_SUCCESS(xsdk_shader_set_vertex_layout(&world_vs, layout, 3, (const uint32_t[]){ 12, 12 })))
		return 0;
	const XsdkDepthStencil depth = { .depth_test = true, .depth_write = true, .depth_compare = XSDK_COMPARE_LESS_EQUAL };
	xsdk_gpu_depth_stencil_state(&world_depth, &depth);
	for (int q = 0; q < 2; q++) {
		const XsdkSampler sampler = { .mag_filter = XSDK_FILTER_LINEAR, .min_filter = XSDK_FILTER_LINEAR,
			.mip_filter = XSDK_FILTER_LINEAR, .max_anisotropy = q ? 16 : 2, .lod_bias = q ? -0.5f : 0,
			.address_u = XSDK_ADDRESS_WRAP, .address_v = XSDK_ADDRESS_WRAP };
		xsdk_texture_sampler_state(&world_sampler[q], &sampler);
	}
	return 1;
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

static const char *explore(const char *dir, const char *file, int ultra)
{
	char path[128];
	struct { char magic[4]; uint32_t ntex, nchunks; float cam[6]; } head;
	const char *result = "Falha ao carregar o 3D (memoria ou arquivo)";
	XsdkTexture *tex = 0;
	Chunk *chunks = 0;
	uint32_t ntex = 0, nchunks = 0;
	snprintf(path, sizeof path, "%s%s", dir, file);
	FILE *f = fopen(path, "rb");
	if (!f) return result;
	if (fread(&head, sizeof head, 1, f) != 1 || memcmp(head.magic, "SCN1", 4) || head.ntex > 2048 || head.nchunks > 4096) goto done;
	tex = calloc(head.ntex, sizeof *tex);
	chunks = calloc(head.nchunks, sizeof *chunks);
	if (!tex || !chunks) goto done;
	for (; ntex < head.ntex; ntex++) {
		uint32_t size[2];
		if (fread(size, 4, 2, f) != 2 || size[0] > 1024 || size[1] > 1024) goto done;
		uint32_t *texels = malloc((size_t)size[0] * size[1] * 4);
		uint32_t levels = 1;
		while ((size[0] | size[1]) >> levels) levels++;
		if (!texels || fread(texels, 4, (size_t)size[0] * size[1], f) != (size_t)size[0] * size[1]
			|| !NT_SUCCESS(xsdk_texture_create(&tex[ntex], XSDK_FORMAT_A8R8G8B8, size[0], size[1], levels, true))) {
			free(texels);
			goto done;
		}
		upload_mips(&tex[ntex], texels, size[0], size[1], levels);
		xsdk_gpu_invalidate(tex[ntex].address, tex[ntex].size_bytes);
		free(texels);
	}
	for (; nchunks < head.nchunks; nchunks++) {
		Chunk *c = &chunks[nchunks];
		uint32_t h[3];
		if (fread(h, 4, 3, f) != 3 || fread(&c->fps, 4, 1, f) != 1 || h[0] >= ntex || !h[1] || h[1] > 64 || !h[2] || h[2] > 65535) goto done;
		c->tex = h[0];
		c->frames = h[1];
		c->verts = h[2];
		if (!(c->pos = read_gpu(f, (size_t)c->frames * c->verts * 12))) goto done;
		if (!(c->attr = read_gpu(f, (size_t)c->verts * 12))) { xsdk_gpu_free(c->pos); goto done; }
	}
	float x = head.cam[0], y = head.cam[1], z = head.cam[2], yaw = head.cam[3], pitch = head.cam[4];
	const float ext = head.cam[5], near = ext / 300, far = ext * 4;
	uint32_t address;
	// limpa profundidade antes do primeiro quadro
	if (!NT_SUCCESS(xsdk_present_begin(&address, 5000))) goto done;
	xsdk_gpu_set_target(W, H);
	xsdk_gpu_resolve(address, W, H, 0xFF000000);
	xsdk_present_end();
	for (unsigned frame = 0;; frame++) {
		INPUT_STATE in = { 0 };
		XamInputGetState(0, 0, &in);
		if (in.gamepad.buttons & INPUT_GAMEPAD_BACK) break;
		yaw -= 0.045f * axis(in.gamepad.thumb_rx);
		pitch += 0.035f * axis(in.gamepad.thumb_ry);
		pitch = pitch > 1.5f ? 1.5f : pitch < -1.5f ? -1.5f : pitch;
		const float speed = ext / 180 * (in.gamepad.buttons & INPUT_GAMEPAD_A ? 4 : 1);
		const float side = speed * axis(in.gamepad.thumb_lx), ahead = speed * axis(in.gamepad.thumb_ly);
		const float sy = sinf(yaw), cy = cosf(yaw), sp = sinf(pitch), cp = cosf(pitch);
		x += side * cy - ahead * sy * cp;
		z += -side * sy - ahead * cy * cp;
		y += ahead * sp + speed * (in.gamepad.right_trigger - in.gamepad.left_trigger) / 255.0f;
		const float fy = 1.0f / tanf(0.5f), fz = far / (near - far);
		float m[16] = { fy * H / W, 0, 0, 0, 0, fy, 0, 0, 0, 0, fz, -1, 0, 0, near * fz, 0 };
		const float rx[16] = { 1, 0, 0, 0, 0, cp, -sp, 0, 0, sp, cp, 0, 0, 0, 0, 1 };
		const float ry[16] = { cy, 0, sy, 0, 0, 1, 0, 0, -sy, 0, cy, 0, 0, 0, 0, 1 };
		const float t[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -x, -y, -z, 1 };
		mul(m, m, rx);
		mul(m, m, ry);
		mul(m, m, t);
		if (!NT_SUCCESS(xsdk_present_begin(&address, 5000))) break;
		xsdk_gpu_set_target(W, H);
		xsdk_gpu_set_depth_stencil(&world_depth);
		xsdk_gpu_set_shaders(&world_vs, &world_ps);
		xsdk_built_shader_set_literals(&world_vert);
		xsdk_built_shader_set_literals(&world_frag);
		xsdk_gpu_set_vertex_constants(WORLD_VERT_PUSH, m, WORLD_VERT_PUSH_REGISTERS);
		for (uint32_t i = 0; i < nchunks; i++) {
			const Chunk *c = &chunks[i];
			// 60 quadros por segundo de tela
			const int k = c->frames > 1 ? (int)(frame * c->fps / 60) % c->frames : 0;
			xsdk_gpu_set_texture(WORLD_FRAG_SAMPLER_0_0, &tex[c->tex], &world_sampler[ultra]);
			xsdk_gpu_set_vertices(0, xsdk_gpu_address(c->pos) + (uint32_t)k * c->verts * 12, c->verts * 12);
			xsdk_gpu_set_vertices(1, xsdk_gpu_address(c->attr), c->verts * 12);
			xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, c->verts);
		}
		xsdk_gpu_resolve(address, W, H, 0xFF000000);
		xsdk_present_end();
	}
	result = 0;
done:
	// espera a GPU soltar os recursos antes de liberar
	xsdk_gpu_wait(xsdk_gpu_fence(), 1000);
	for (uint32_t i = 0; i < nchunks; i++) { xsdk_gpu_free(chunks[i].pos); xsdk_gpu_free(chunks[i].attr); }
	for (uint32_t i = 0; i < ntex; i++) xsdk_texture_free(&tex[i]);
	free(chunks);
	free(tex);
	fclose(f);
	return result;
}
