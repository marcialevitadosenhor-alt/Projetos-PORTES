// Desenho do jogo, portavel. Pixels uint32 0xAARRGGBB na ordem da CPU.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rhythm.h"
#include "library.h"
#include "world_name.h"
#define W 1280
#define H 720
typedef struct { int w, h; uint32_t *px; } Image;
typedef struct { char name[48], audio[32], chart[48], world_file[16]; int scene; char dir[128]; } Song;
typedef struct { int x, y; Image im; } Frame;
typedef struct { int n, fps; Frame *f; } Anim;
typedef struct { Image bg; Anim anim[3][5]; int lane[3], start[3], until[3]; } Scene; // gf, oponente, jogador
typedef struct { char name[48], file[16]; } World;
typedef struct { Image bg, stage, note[4], rec[4], glow[4], special[4][4], font; uint16_t *video; int video_frames; Song songs[64]; int count; World worlds[64]; int nworlds; } Assets;

static uint32_t be32(const uint8_t *b) { return (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
static char load_missing[64]; // ultimo arquivo que nao abriu ou veio cortado
static int load_image(Image *im, const char *dir, const char *name)
{
	im->w = im->h = 0;
	im->px = 0;
	snprintf(load_missing, sizeof load_missing, "%s", name);
	char path[128];
	uint8_t h[8];
	snprintf(path, sizeof path, "%s%s", dir, name);
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	if (fread(h, 1, 8, f) != 8) goto fail;
	im->w = be32(h);
	im->h = be32(h + 4);
	if (im->w < 1 || im->w > W || im->h < 1 || im->h > H) goto fail;
	size_t n = (size_t)im->w * im->h;
	im->px = malloc(n * 4);
	if (!im->px || fread(im->px, 4, n, f) != n) goto fail;
	for (size_t i = 0; i < n; i++) im->px[i] = be32((uint8_t *)&im->px[i]);
	fclose(f);
	return 1;
fail:
	fclose(f);
	free(im->px);
	im->px = 0;
	im->w = im->h = 0;
	return 0;
}
static int load_assets(Assets *a, const char *dir)
{
	char name[32], line[128];
	int ok = load_image(&a->bg, dir, "bg.raw") && load_image(&a->stage, dir, "stage.raw") && load_image(&a->font, dir, "font.raw");
	for (int i = 0; ok && i < 4; i++) {
		snprintf(name, sizeof name, "note%d.raw", i);
		ok = load_image(&a->note[i], dir, name);
		snprintf(name, sizeof name, "rec%d.raw", i);
		ok = ok && load_image(&a->rec[i], dir, name);
		snprintf(name, sizeof name, "glow%d.raw", i);
		ok = ok && load_image(&a->glow[i], dir, name);
		for (int k = 0; ok && k < 4; k++) {
			snprintf(name, sizeof name, "k%d_%d.raw", k + 1, i);
			ok = load_image(&a->special[k][i], dir, name);
		}
	}
	if (!ok) return 0;
	snprintf(load_missing, sizeof load_missing, "songs.txt");
	snprintf(line, sizeof line, "%ssongs.txt", dir);
	FILE *f = fopen(line, "rb");
	if (!f) return 0;
	while (a->count < 64 && fgets(line, sizeof line, f)) {
		Song *s = &a->songs[a->count];
		char world_file[17] = {0};
		int fields = sscanf(line, "%47[^|]|%31[^|]|%d|%47[^|]|%16[^\r\n]",
			s->name, s->audio, &s->scene, s->chart, world_file);
		if (fields >= 3 && (fields < 5 || safe_world_filename(world_file))) {
			if (fields < 4) snprintf(s->chart, sizeof s->chart, "%s", s->name);
			if (fields == 5) snprintf(s->world_file, sizeof s->world_file, "%s", world_file);
			snprintf(s->dir, sizeof s->dir, "%s", dir);
			a->count++;
		}
	}
	fclose(f);
	snprintf(line, sizeof line, "%sworlds.txt", dir);
	f = fopen(line, "rb");
	while (f && a->nworlds < 64 && fgets(line, sizeof line, f)) {
		World candidate = { 0 };
		if (sscanf(line, "%47[^|]|%15[^\\r\\n]", candidate.name, candidate.file) == 2 &&
		    candidate.name[0] && safe_world_filename(candidate.file))
			a->worlds[a->nworlds++] = candidate;
	}
	if (f) fclose(f);
	// fundo animado do menu inteiro na RAM (opcional)
	snprintf(line, sizeof line, "%smenu.vid", dir);
	f = fopen(line, "rb");
	if (f) {
		fseek(f, 0, SEEK_END);
		const long size = ftell(f), one = 640 * 360 * 2;
		fseek(f, 0, SEEK_SET);
		if (size >= one && size <= 160l * 1024 * 1024 && (a->video = malloc(size))) {
			a->video_frames = fread(a->video, one, size / one, f);
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
			for (long i = 0; i < size / 2; i++) a->video[i] = __builtin_bswap16(a->video[i]);
#endif
		}
		fclose(f);
	}
	return ok && a->count;
}
static void free_scene(Scene *s)
{
	for (int c = 0; c < 3; c++)
		for (int a = 0; a < 5; a++) {
			for (int i = 0; s->anim[c][a].f && i < s->anim[c][a].n; i++) free(s->anim[c][a].f[i].im.px);
			free(s->anim[c][a].f);
		}
	free(s->bg.px);
	memset(s, 0, sizeof *s);
}
static int load_scene(Scene *s, const char *dir, int number)
{
	char name[32], path[128];
	uint8_t h[16];
	free_scene(s);
	if (number < 0) return 0;
	snprintf(name, sizeof name, "s%d.bg", number);
	if (!load_image(&s->bg, dir, name)) return 0;
	snprintf(path, sizeof path, "%ss%d.spr", dir, number);
	FILE *f = fopen(path, "rb");
	if (!f) goto fail;
	for (int c = 0; c < 3; c++)
		for (int a = 0; a < 5; a++) {
			Anim *an = &s->anim[c][a];
			if (fread(h, 1, 8, f) != 8) goto fail;
			int count = be32(h);
			an->fps = be32(h + 4);
			if (count < 0 || count > 64 || !(an->f = calloc(count + 1, sizeof *an->f))) goto fail;
			an->n = count;
			for (int i = 0; i < count; i++) {
				Frame *fr = &an->f[i];
				if (fread(h, 1, 16, f) != 16) goto fail;
				fr->x = (int32_t)be32(h);
				fr->y = (int32_t)be32(h + 4);
				fr->im.w = be32(h + 8);
				fr->im.h = be32(h + 12);
				if (fr->im.w < 1 || fr->im.w > W || fr->im.h < 1 || fr->im.h > H) goto fail;
				size_t n = (size_t)fr->im.w * fr->im.h;
				if (!(fr->im.px = malloc(n * 4)) || fread(fr->im.px, 4, n, f) != n) goto fail;
				for (size_t k = 0; k < n; k++) fr->im.px[k] = be32((uint8_t *)&fr->im.px[k]);
			}
		}
	fclose(f);
	return 1;
fail:
	if (f) fclose(f);
	free_scene(s);
	return 0;
}
/* Previa do menu: carrega apenas idle; animacoes de canto ficam para a partida.
   Evita manter todos os frames de todos os personagens na RAM durante a navegacao. */
static int load_scene_preview(Scene *s, const char *dir, int number)
{
	char name[32], path[128];
	uint8_t h[16];
	free_scene(s);
	if (number < 0) return 0;
	snprintf(name, sizeof name, "s%d.bg", number);
	if (!load_image(&s->bg, dir, name)) return 0;
	snprintf(path, sizeof path, "%ss%d.spr", dir, number);
	FILE *f = fopen(path, "rb");
	if (!f) goto fail;
	for (int c = 0; c < 3; c++)
		for (int a = 0; a < 5; a++) {
			Anim *an = &s->anim[c][a];
			if (fread(h, 1, 8, f) != 8) goto fail;
			const uint32_t count = be32(h);
			an->fps = be32(h + 4);
			if (count > 64) goto fail;
			if (a != 0) {
				for (uint32_t i = 0; i < count; i++) {
					if (fread(h, 1, 16, f) != 16) goto fail;
					const uint32_t w = be32(h + 8), height = be32(h + 12);
					if (!w || w > W || !height || height > H) goto fail;
					const uint64_t bytes = (uint64_t)w * height * 4;
					if (bytes > 4u * W * H || fseek(f, (long)bytes, SEEK_CUR)) goto fail;
				}
				continue;
			}
			if (!(an->f = calloc(count + 1, sizeof *an->f))) goto fail;
			an->n = (int)count;
			for (uint32_t i = 0; i < count; i++) {
				Frame *fr = &an->f[i];
				if (fread(h, 1, 16, f) != 16) goto fail;
				fr->x = (int32_t)be32(h);
				fr->y = (int32_t)be32(h + 4);
				fr->im.w = be32(h + 8);
				fr->im.h = be32(h + 12);
				if (!fr->im.w || fr->im.w > W || !fr->im.h || fr->im.h > H) goto fail;
				const size_t pixels = (size_t)fr->im.w * fr->im.h;
				if (!(fr->im.px = malloc(pixels * 4)) || fread(fr->im.px, 4, pixels, f) != pixels) goto fail;
				for (size_t k = 0; k < pixels; k++) fr->im.px[k] = be32((uint8_t *)&fr->im.px[k]);
			}
		}
	fclose(f);
	return 1;
fail:
	fclose(f);
	free_scene(s);
	return 0;
}
static void sing(Scene *s, int c, int lane, int now, int len)
{
	s->lane[c] = lane + 1;
	s->start[c] = now;
	s->until[c] = now + 350 + len;
}
static Note *load_chart(const char *path, int *count)
{
	uint8_t h[12];
	Note *n = 0;
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	if (fread(h, 1, 8, f) != 8 || memcmp(h, "CHR1", 4)) goto end;
	int c = be32(h + 4);
	if (c < 1 || c > 20000 || !(n = calloc(c, sizeof *n))) goto end;
	for (int i = 0; i < c; i++) {
		if (fread(h, 1, 12, f) != 12 || h[6] > 3 || h[7] > NOTE_NO_ANIM || h[8] > 1) {
			free(n); n = 0; goto end;
		}
		n[i] = (Note){ be32(h), h[4] << 8 | h[5], h[6], h[7], h[8], 0 };
		// O runtime usa busca binaria e cursores; chart fora de ordem e arquivo corrompido nao podem travar a fase.
		if (i && n[i].t < n[i - 1].t) { free(n); n = 0; goto end; }
	}
	*count = c;
end:
	fclose(f);
	return n;
}
/* Ativado somente ao desenhar a camada 2D transparente da partida. */
static int transparent_canvas;
static void rect(uint32_t *c, int x, int y, int w, int h, uint32_t color)
{
	for (int j = y < 0 ? 0 : y; j < y + h && j < H; j++)
		for (int i = x < 0 ? 0 : x; i < x + w && i < W; i++) c[j * W + i] = color;
}
static void sprite(uint32_t *c, const Image *im, int sx, int sy, int w, int h, int x, int y, uint32_t tint)
{
	for (int j = 0; j < h; j++) {
		if (y + j < 0 || y + j >= H) continue;
		for (int i = 0; i < w; i++) {
			if (x + i < 0 || x + i >= W) continue;
			uint32_t s = im->px[(sy + j) * im->w + sx + i], a = (s >> 24) * (tint >> 24) / 255;
			if (!a) continue;
			uint32_t *d = &c[(y + j) * W + x + i];
			if (a == 255) { *d = (s & 0x00FFFFFF) | 0xFF000000; continue; }
			if (transparent_canvas) {
				const uint32_t da = *d >> 24;
				const uint32_t oa = a + (da * (255 - a) + 127) / 255;
				uint32_t out = oa << 24;
				for (int k = 0; k < 24; k += 8) {
					const uint32_t sc = (s >> k & 255) * (tint >> k & 255) / 255;
					const uint32_t dc = *d >> k & 255;
					const uint32_t premul = sc * a + (dc * da * (255 - a) + 127) / 255;
					out |= (oa ? (premul + oa / 2) / oa : 0) << k;
				}
				*d = out;
			} else {
				uint32_t out = 0xFF000000;
				for (int k = 0; k < 24; k += 8) {
					uint32_t v = (s >> k & 255) * (tint >> k & 255) / 255;
					out |= (v * a + (*d >> k & 255) * (255 - a)) / 255 << k;
				}
				*d = out;
			}
		}
	}
}
static void draw_chars(uint32_t *out, const Scene *s, int now)
{
	for (int c = 0; c < 3; c++) {
		int singing = s->lane[c] && now < s->until[c];
		const Anim *a = &s->anim[c][singing ? s->lane[c] : 0];
		if (!a->n) continue;
		int i = (singing ? now - s->start[c] : now) * a->fps / 1000;
		i = i < 0 ? 0 : singing ? (i < a->n ? i : a->n - 1) : i % a->n;
		sprite(out, &a->f[i].im, 0, 0, a->f[i].im.w, a->f[i].im.h, a->f[i].x, a->f[i].y, 0xFFFFFFFF);
	}
}
static void center(uint32_t *c, const Image *im, int cx, int cy, uint32_t tint)
{
	sprite(c, im, 0, 0, im->w, im->h, cx - im->w / 2, cy - im->h / 2, tint);
}
static void text(uint32_t *c, const Assets *a, int x, int y, uint32_t color, const char *s)
{
	for (; *s; s++, x += 18) {
		int g = (unsigned char)*s - 32;
		if (g > 0 && g < 96) sprite(c, &a->font, g % 16 * 20, g / 16 * 32, 20, 32, x, y, color);
	}
}
static void big_text(uint32_t *c, const Assets *a, int y, uint32_t color, int k, const char *s)
{
	int x = (W - (int)strlen(s) * 18 * k) / 2;
	for (; *s; s++, x += 18 * k) {
		int g = (unsigned char)*s - 32;
		if (g <= 0 || g >= 96) continue;
		for (int j = 0; j < 32 * k; j++)
			for (int i = 0; i < 20 * k; i++)
				if (x + i >= 0 && x + i < W && y + j >= 0 && y + j < H
					&& a->font.px[(g / 16 * 32 + j / k) * a->font.w + g % 16 * 20 + i / k] >> 24 > 127)
					c[(y + j) * W + x + i] = color;
	}
}
// Caixa vermelha com opcoes; a escolhida ganha a barra.
static void draw_box(uint32_t *c, const Assets *a, const char *title, const char *const *opt, int n, int sel, int y)
{
	rect(c, 396, y - 4, 488, 90 + n * 44, 0xFF9A0C0C);
	rect(c, 400, y, 480, 82 + n * 44, 0xFF140406);
	big_text(c, a, y + 12, 0xFFFF2A2A, 2, title);
	for (int i = 0; i < n; i++) {
		if (i == sel) rect(c, 420, y + 80 + i * 44 - 3, 440, 38, 0xFFC0101A);
		big_text(c, a, y + 80 + i * 44, 0xFFFFFFFF, 1, opt[i]);
	}
}
static const char *rank_of(int acc) { return acc >= 95 ? "S" : acc >= 85 ? "A" : acc >= 70 ? "B" : acc >= 50 ? "C" : "D"; }
static void draw_results(uint32_t *c, const Assets *a, const char *name, const Play *p, int won, int record, int training)
{
	memcpy(c, a->stage.px, W * H * 4);
	rect(c, 236, 36, 808, 648, 0xFF9A0C0C);
	rect(c, 240, 40, 800, 640, 0xFF140406);
	big_text(c, a, 60, 0xFFFF2A2A, 3, won ? "FASE COMPLETA" : "VOCE PERDEU");
	big_text(c, a, 170, 0xFFC8A8A8, 1, name);
	big_text(c, a, 220, 0xFFFFD040, 6, rank_of(accuracy(p)));
	char s[64];
	snprintf(s, sizeof s, "PONTOS: %d", p->score);
	big_text(c, a, 430, 0xFFFFFFFF, 2, s);
	snprintf(s, sizeof s, "PRECISAO: %d%%   MAIOR COMBO: %d", accuracy(p), p->best);
	big_text(c, a, 505, 0xFFFFFFFF, 1, s);
	snprintf(s, sizeof s, "ACERTOS: %d   ERROS: %d", p->hits, p->misses);
	big_text(c, a, 545, 0xFFFFFFFF, 1, s);
	big_text(c, a, 590, 0xFF60FF60, 1, training ? "MODO TREINO (sem recorde)" : record ? "NOVO RECORDE!" : "");
	big_text(c, a, 635, 0xFFA0A0A0, 1, "A: voltar   Y: jogar de novo");
}
// worlds != 0 mostra a lista de cenarios e modelos 3D no lugar das musicas.
typedef struct { int gfx, opt, offset, player_only; } Config; // player_only centraliza as notas do jogador
static const char *const gfx_name[3] = { "ALTO", "ULTRA", "EXTREMO" };
static const char *const opt_name[4] = { "DESLIGADA", "EQUILIBRADA", "OTIMIZADA", "MAXIMA" };
// Fundo do menu animado: respiracao (zoom), falhas de TV e brilho pulsando nos olhos.
static void glow_dot(uint32_t *c, int cx, int cy, int radius, int power)
{
	for (int y = cy - radius; y <= cy + radius; y++)
		for (int x = cx - radius; x <= cx + radius; x++) {
			const int d = (x - cx) * (x - cx) + (y - cy) * (y - cy);
			if (x < 0 || x >= W || y < 0 || y >= H || d >= radius * radius) continue;
			const uint32_t v = c[y * W + x];
			const int r = (v >> 16 & 255) + power * (radius * radius - d) / (radius * radius);
			c[y * W + x] = (v & 0xFF00FFFF) | (uint32_t)(r > 255 ? 255 : r) << 16;
		}
}
static void draw_video(uint32_t *c, const Assets *a, int ms)
{
	if (!a->video_frames) { memcpy(c, a->bg.px, W * H * 4); return; }
	const uint16_t *s = a->video + (size_t)(ms / 66 % a->video_frames) * 640 * 360;
	const int wave = ms / 8 % 512, breathe = wave < 256 ? wave : 511 - wave; // 0..255 em ~4 s
	const int zoom = 256 + breathe / 6;                                       // ate 1,17x
	const int ox = 310, oy = 167; // centro entre os olhos no video
	const int glitch = ms % 2600 < 140 ? (ms / 33 * 97) % 330 : -100;
	static int sx[640];
	for (int x = 0; x < 640; x++) sx[x] = ox + ((x + 120 - ox) * 256) / zoom;
	for (int y = 0; y < 360; y++) {
		const int sy = oy + ((y - oy) * 256) / zoom;
		const uint16_t *row = s + (sy < 0 ? 0 : sy > 359 ? 359 : sy) * 640;
		const int shift = y >= glitch && y < glitch + 26 ? 18 : 0;
		uint32_t *d = c + y * 2 * W;
		for (int x = 0; x < 640; x++) {
			const int from = sx[x] + shift;
			const uint32_t v = from >= 0 && from < 640 ? row[from] : 0, r = v >> 11, g = v >> 5 & 63, b = v & 31;
			d[x * 2] = d[x * 2 + 1] = 0xFF000000 | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
		}
		memcpy(d + W, d, W * 4);
	}
	// olhos (no video: 272,170 e 348,164) acompanhando o zoom
	const int eye[2][2] = { { 272, 170 }, { 348, 164 } };
	for (int i = 0; i < 2; i++)
		glow_dot(c, ((eye[i][0] - ox) * zoom / 256 + ox - 120) * 2, ((eye[i][1] - oy) * zoom / 256 + oy) * 2,
			26 + breathe / 6, 70 + breathe / 2);
}
static void draw_library_menu(uint32_t *c, const Assets *a, const LibraryEntry *entries, int total, int selected, int ms)
{
    draw_video(c, a, ms);
    rect(c, 220, 42, 840, 636, 0xFF9A0C0C);
    rect(c, 224, 46, 832, 628, 0xFF140406);
    big_text(c, a, 68, 0xFFFF4040, 2, "GERENCIAR FASES");
    text(c, a, 270, 116, 0xFFFFD040, "X: OCULTAR/RESTAURAR   Y: MOSTRAR TODAS");
    int visible = 0;
    for (int i = 0; i < total; ++i) if (!entries[i].hidden) ++visible;
    int first = selected / 12 * 12;
    int last = first + 12 < total ? first + 12 : total;
    for (int i = first; i < last; ++i) {
        int y = 158 + (i - first) * 36;
        if (i == selected) { rect(c, 250, y - 3, 780, 32, 0xFFC0101A); rect(c, 250, y - 3, 8, 32, 0xFFFF5050); }
        text(c, a, 274, y, entries[i].hidden ? 0xFF777777 : 0xFFFFFFFF, entries[i].hidden ? "[OCULTA]" : "[VISIVEL]");
        text(c, a, 430, y, i == selected ? 0xFFFFD0D0 : 0xFFC8A8A8, entries[i].name);
    }
    char line[64]; snprintf(line, sizeof line, "FASES VISIVEIS: %d / %d", visible, total);
    text(c, a, 270, 612, 0xFFFFD040, line);
    text(c, a, 270, 646, 0xFFFFFFFF, "B: FECHAR");
}
static void draw_menu(uint32_t *c, const Assets *a, int worlds, int sel, const Config *cfg, int ms, const char *info, const char *message)
{
	draw_video(c, a, ms);
	rect(c, 672, 56, 568, 656, 0xFF9A0C0C);
	rect(c, 676, 60, 560, 648, 0xFF140406);
	text(c, a, 706, 80, 0xFFFF2A2A, worlds ? "CENARIOS E MODELOS 3D" : "GABS HORROR 3D  UPDATE 2.0");
	text(c, a, 706, 108, 0xFFFFD040, info);
	const int count = worlds ? a->nworlds : a->count;
	for (int i = sel / 12 * 12; i < count && i < sel / 12 * 12 + 12; i++)
	{
		const int is_mod = !worlds && !strncmp(a->songs[i].audio, "fnf-", 4);
		char name[29];
		snprintf(name, sizeof name, "%s", worlds ? a->worlds[i].name : a->songs[i].name);
		const int y = 140 + i % 12 * 38;
		if (i == sel) {
			rect(c, 684, y - 3, 544, 36, is_mod ? 0xFF39204F : 0xFFC0101A);
			rect(c, 684, y - 3, 10, 36, is_mod ? 0xFFFF70D0 : 0xFFFF5050);
		}
		if (is_mod) {
			// Identidade visual exclusiva dos mods FNF: selo, sombra e tipografia reforcada.
			rect(c, 698, y + 2, 66, 27, i == sel ? 0xFFB52A83 : 0xFF542044);
			text(c, a, 706, y + 1, 0xFFFFFFFF, "FNF");
			text(c, a, 780, y + 2, 0xFF4A1738, name);
			text(c, a, 779, y + 1, i == sel ? 0xFFFFD8F2 : 0xFFFF91D8, name);
		} else {
			text(c, a, 706, y, i == sel ? 0xFFFFFFFF : 0xFFC8A8A8, name);
		}
	}
	char help[30];
	snprintf(help, sizeof help, "%s", message);
	char line[48];
	text(c, a, 696, 596, 0xFFA0A0A0, help);
	snprintf(line, sizeof line, "X GRAFICOS: %s", gfx_name[cfg->gfx]);
	text(c, a, 696, 626, 0xFFFF6060, line);
	snprintf(line, sizeof line, "<> OTIMIZACAO: %s", opt_name[cfg->opt]);
	text(c, a, 696, 652, 0xFFFF6060, line);
	snprintf(line, sizeof line, "R3 ATRASO DO AUDIO: %d ms", cfg->offset);
	text(c, a, 40, 670, 0xFFC0C0C0, line);
}
static void blend(uint32_t *c, int x, int y, int w, int h, uint32_t color, unsigned a);
/* Selecao cinematografica inspirada em hubs de console: palco grande + carrossel. */
static void draw_selection_menu(uint32_t *c, const Assets *a, int worlds, int sel,
                                const Config *cfg, int ms, const char *info,
                                const char *message, const Scene *preview)
{
    const Image *back = preview && preview->bg.px ? &preview->bg : &a->stage;
    memcpy(c, back->px, (size_t)W * H * 4);
    if (preview && preview->bg.px) draw_chars(c, preview, ms);
    const int count = worlds ? a->nworlds : a->count;

    /* A troca de fase desliza o carrossel como um hub de console. */
    static int last_mode = -1, last_sel = -1, slide_start, slide_dir;
    if (last_mode != worlds || last_sel < 0) {
        last_mode = worlds; last_sel = sel; slide_start = ms; slide_dir = 0;
    } else if (sel != last_sel) {
        int delta = sel - last_sel;
        if (count > 1) {
            if (delta > count / 2) delta -= count;
            else if (delta < -count / 2) delta += count;
        }
        slide_dir = delta >= 0 ? 1 : -1;
        slide_start = ms; last_sel = sel;
    }
    int elapsed = ms - slide_start;
    if (elapsed < 0) elapsed = 0;
    if (elapsed > 240) elapsed = 240;
    const int remaining = 240 - elapsed;
    const int slide = slide_dir * 252 * remaining * remaining / (240 * 240);
    if (remaining) blend(c, 0, 0, W, H, 0xFF000000, (unsigned)(remaining * 72 / 240));

    blend(c, 0, 0, W, H, 0xFF050208, 118);
    blend(c, 0, 0, 690, H, 0xFF080408, 112);
    blend(c, 0, 500, W, 220, 0xFF050208, 185);
    rect(c, 48, 38, 8, 62, 0xFFFF3038);
    text(c, a, 76, 42, 0xFFFF5A60, worlds ? "EXPLORAR CENARIOS 3D" : "GABS HORROR 3D  /  SELECAO");
    text(c, a, 76, 78, 0xFFC8B8C8, info ? info : "");
    if (count > 0 && sel >= 0 && sel < count) {
        char title[48];
        snprintf(title, sizeof title, "%s", worlds ? a->worlds[sel].name : a->songs[sel].name);
        big_text(c, a, 205, 0xFFFFFFFF, 2, title);
        text(c, a, 78, 275, 0xFFFF6A70, worlds ? "CENARIO 3D" :
             (!strncmp(a->songs[sel].audio, "fnf-", 4) ? "MOD  /  FRIDAY NIGHT FUNKIN" : "FASE  /  MUSICA"));
        text(c, a, 78, 315, 0xFFE0D6E0, worlds ? "A: EXPLORAR ESTE CENARIO" : "A: INICIAR FASE");
        if (!worlds && a->songs[sel].scene >= 0 && preview && preview->bg.px)
            text(c, a, 78, 350, 0xFFB8FFCA, "CENARIO E PERSONAGENS CARREGADOS");
        else if (!worlds)
            text(c, a, 78, 350, 0xFFB8B0B8, "PREVIA VISUAL INDISPONIVEL  /  CENARIO PADRAO");
    } else big_text(c, a, 220, 0xFFFFFFFF, 2, "NENHUMA FASE");

    const int phase = ms % 1200;
    const int pulse = phase < 600 ? phase : 1200 - phase;
    const int breathe = pulse * 3 / 100;
    for (int slot = -1; slot <= 1; ++slot) {
        if (count == 1 && slot != 0) continue;
        if (count == 2 && slot == -1) continue;
        const int idx = count ? (sel + slot + count) % count : -1;
        const int drift_phase = (ms / 16 + (slot + 1) * 37) % 120;
        const int drift = drift_phase < 60 ? drift_phase / 3 - 10 : 10 - (drift_phase - 60) / 3;
        const int x = 270 + (slot + 1) * 252 + slide + (slot == 0 ? 0 : drift);
        const int y = (slot == 0 ? 520 : 542) + (slot == 0 ? -breathe / 6 : drift / 3);
        const int w = slot == 0 ? 238 + breathe / 9 : 218, h = slot == 0 ? 132 + breathe / 9 : 108;
        if (idx < 0) continue;
        const int mod = !worlds && !strncmp(a->songs[idx].audio, "fnf-", 4);
        rect(c, x - 5 - (slot == 0 ? breathe / 9 : 0), y - 5 - (slot == 0 ? breathe / 9 : 0),
             w + 10 + (slot == 0 ? breathe / 4 : 0), h + 10 + (slot == 0 ? breathe / 4 : 0),
             slot == 0 ? (mod ? 0xFFFF70D0 : 0xFFFF4048) : 0xFF62535F);
        rect(c, x, y, w, h, slot == 0 ? 0xFF25121B : 0xFF100C14);
        if (slot == 0) rect(c, x + 8, y + 8, 5, h - 16, mod ? 0xFFFF70D0 : 0xFFFF4048);
        char label[28];
        snprintf(label, sizeof label, "%.24s", worlds ? a->worlds[idx].name : a->songs[idx].name);
        text(c, a, x + 18, y + h / 2 - 12, slot == 0 ? 0xFFFFFFFF : 0xFFB7AAB7, label);
        if (slot == 0) text(c, a, x + 18, y + h - 26, mod ? 0xFFFF91D8 : 0xFFFF7378, "SELECIONADA");
    }
    const int sweep = (ms / 7) % (W + 240) - 120;
    blend(c, sweep, 0, 3, 470, 0xFFFF6870, 72);
    blend(c, sweep + 5, 0, 1, 470, 0xFFFFD0D0, 95);
    text(c, a, 70, 690, 0xFFE4DCE4, "ESQ/DIR: FASES  LB/RB: PAGINA  A: JOGAR  B: BIBLIOTECA  Y: 3D");
    if (message && *message) text(c, a, 850, 42, 0xFFFFD060, message);
    char settings[64];
    snprintf(settings, sizeof settings, "X GRAFICOS:%s   START:TREINO", gfx_name[cfg->gfx]);
    text(c, a, 850, 78, 0xFFFF777D, settings);
}

// Tela de abertura Caos Coringa: video vivo, pulso vermelho, aneis e scanlines.
static void menu_ring(uint32_t *c, int cx, int cy, int radius, int phase)
{
    int x = radius, y = 0, err = 1 - radius, step = 0;
    while (x >= y) {
        const int px[8] = { cx+x, cx+y, cx-y, cx-x, cx-x, cx-y, cx+y, cx+x };
        const int py[8] = { cy+y, cy+x, cy+x, cy+y, cy-y, cy-x, cy-x, cy-y };
        for (int i = 0; i < 8; i++, step++)
            if ((step + phase) % 5 != 0 && px[i] >= 0 && px[i] < W && py[i] >= 0 && py[i] < H)
                c[py[i] * W + px[i]] = 0xFFFF9A18;
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x) + 1; }
    }
}
static void draw_title_menu(uint32_t *c, const Assets *a, int ms, int selected, int page, const Config *cfg)
{
    draw_video(c, a, ms);
    blend(c, 0, 0, W, H, 0xFF07030B, 112);
    blend(c, 0, 0, 650, H, 0xFF050208, 155);
    blend(c, 0, 500, W, 220, 0xFF050208, 145);

    /* Abertura em formato de hub: destaque cinematografico e cards animados. */
    const int pulse = 70 + (ms / 8 % 90);
    const int drift = (ms / 28) % 18;
    rect(c, 54, 42, 7, 74, 0xFFFF3038);
    text(c, a, 82, 48, 0xFFFF6870, "GABS HORROR 3D  /  XBOX 360");
    big_text(c, a, 82, 0xFFFFFFFF, 3, "GABS HORROR 3D");
    big_text(c, a, 174, 0xFFE8DCE8, 1, "SOBREVIVA AO PESADELO");
    text(c, a, 84, 236, 0xFFFF777D, "UM MUNDO DE FASES, MUSICA E TERROR");
    glow_dot(c, 1030 + drift, 185, 90 + pulse / 3, 45 + pulse / 2);
    menu_ring(c, 1050 + drift, 190, 118 + ms / 55 % 16, ms / 32);
    menu_ring(c, 1050 + drift, 190, 74 + ms / 60 % 10, ms / 24);

    if (page == 0) {
        static const char *const options[4] = { "JOGAR", "OPCOES", "CREDITOS", "SAIR" };
        static const char *const hints[4] = {
            "ENTRE NA SELECAO DE FASES",
            "AJUSTE GRAFICOS E JOGABILIDADE",
            "EQUIPE E AGRADECIMENTOS",
            "ENCERRAR O JOGO"
        };
        for (int i = 0; i < 4; i++) {
            const int x = 54 + i * 296;
            const int active = i == selected;
            const int bob = active ? (ms / 22 % 7) : (ms / 35 + i * 3) % 5;
            const int y = 386 - (active ? 12 + bob : bob);
            const uint32_t edge = active ? 0xFFFF454D : 0xFF55434F;
            const uint32_t fill = active ? 0xFF321019 : 0xDD100B14;
            rect(c, x - 3, y - 3, 274, 178, edge);
            rect(c, x, y, 268, 172, fill);
            blend(c, x + 8, y + 8, 252, 92, active ? 0xFF8D1828 : 0xFF34202D, active ? 95 : 55);
            if (active) {
                rect(c, x + 12, y + 12, 5, 84, 0xFFFF555D);
                glow_dot(c, x + 226, y + 54, 28 + pulse / 9, 40 + pulse / 3);
            }
            char number[8];
            snprintf(number, sizeof number, "0%d", i + 1);
            big_text(c, a, y + 24, active ? 0xFFFFD6D8 : 0xFF8F7D8A, 2, number);
            big_text(c, a, y + 112, active ? 0xFFFFFFFF : 0xFFC8B8C8, 1, options[i]);
        }
        text(c, a, 58, 590, 0xFFFFD0D0, hints[selected >= 0 && selected < 4 ? selected : 0]);
        text(c, a, 58, 646, 0xFFFFFFFF, "A: ABRIR   DIRECIONAL: NAVEGAR   B: SAIR");
        text(c, a, 58, 682, 0xFFB8A8B8, "MENU CINEMATOGRAFICO  /  GABS HORROR 3D");
    } else {
        rect(c, 56, 326, 1168, 330, 0xFF8D2028);
        rect(c, 60, 330, 1160, 322, 0xEE100810);
        if (page == 1) {
            big_text(c, a, 360, 0xFFFF555D, 2, "OPCOES");
            text(c, a, 390, 430, 0xFFFFFFFF, "X: GRAFICOS");
            text(c, a, 390, 470, 0xFFFFFFFF, "ESQ/DIR: EFEITOS");
            text(c, a, 390, 510, 0xFFFFFFFF, "Y: NOTAS DO JOGADOR SOZINHO");
            text(c, a, 550, 430, 0xFFFF777D, gfx_name[cfg->gfx]);
            text(c, a, 550, 470, 0xFFFF777D, opt_name[cfg->opt]);
            text(c, a, 550, 510, cfg->player_only ? 0xFF60FF90 : 0xFFFFB8B8,
                cfg->player_only ? "SO JOGADOR" : "DOIS LADOS");
            text(c, a, 390, 590, 0xFFFFFFFF, "B/START: VOLTAR");
        } else {
            big_text(c, a, 360, 0xFFFF555D, 2, "CREDITOS");
            text(c, a, 390, 440, 0xFFFFFFFF, "CRIADO PARA SR CAOS CORINGA");
            text(c, a, 390, 490, 0xFFFFFFFF, "DESENVOLVIDO POR CARLOSDELOP");
            text(c, a, 390, 590, 0xFFFFFFFF, "B: VOLTAR");
        }
    }
    if (ms % 2400 < 100) {
        const int y = 270 + ms / 8 % 360;
        blend(c, 0, y, W, 3, 0xFFFF2028, 95);
    }
    for (int y = 0; y < H; y += 4) blend(c, 0, y, W, 1, 0xFF000000, 24);
}

static const int lane_x[4] = { 0, 125, 250, 375 };
// Efeitos: quantidade depende da otimizacao (fx_opt 0..3).
static int fx_opt;
static struct { int t, lane, big; } fx_hits[16];
static int fx_next, fx_miss_at, fx_misses;
static void fx_reset(void) { memset(fx_hits, 0, sizeof fx_hits); fx_next = 0; fx_miss_at = -1000; fx_misses = 0; }
static void fx_hit(int lane, int now, int big)
{
	fx_hits[fx_next].t = now; fx_hits[fx_next].lane = lane; fx_hits[fx_next].big = big + 1;
	fx_next = (fx_next + 1) % 16;
}
static void blend(uint32_t *c, int x, int y, int w, int h, uint32_t color, unsigned a)
{
	if (a > 255) a = 255;
	for (int j = y < 0 ? 0 : y; j < y + h && j < H; j++)
		for (int i = x < 0 ? 0 : x; i < x + w && i < W; i++) {
			uint32_t *d = &c[j * W + i];
			if (transparent_canvas) {
				const uint32_t da = *d >> 24;
				const uint32_t oa = a + (da * (255 - a) + 127) / 255;
				uint32_t out = oa << 24;
				for (int k = 0; k < 24; k += 8) {
					const uint32_t sc = color >> k & 255, dc = *d >> k & 255;
					const uint32_t premul = sc * a + (dc * da * (255 - a) + 127) / 255;
					out |= (oa ? (premul + oa / 2) / oa : 0) << k;
				}
				*d = out;
			} else {
				const uint32_t rb = (color & 0xFF00FF) * a, g = (color & 0x00FF00) * a;
				*d = 0xFF000000 | (((*d & 0xFF00FF) * (256 - a) + rb) >> 8 & 0xFF00FF) | (((*d & 0x00FF00) * (256 - a) + g) >> 8 & 0x00FF00);
			}
		}
}
static void draw_background(uint32_t *c, const uint32_t *bg, int now)
{
	// balanco lento da camera (desligado na otimizacao maxima)
	int k = now / 12 % 1024;
	const int shift = fx_opt < 3 ? (k < 512 ? k : 1023 - k) / 32 - 8 : 0;
	for (int y = 0; y < H; y++) {
		uint32_t *d = c + y * W;
		const uint32_t *s = bg + y * W;
		const int n = shift < 0 ? -shift : shift;
		memcpy(d + (shift > 0 ? n : 0), s + (shift < 0 ? n : 0), (W - n) * 4);
		for (int x = 0; x < n; x++) d[shift > 0 ? x : W - 1 - x] = s[shift > 0 ? 0 : W - 1];
	}
}
static void draw_play_layer(uint32_t *c, const Assets *a, const Note *n, int count, const Play *p, int now, unsigned held, const char *message, const Scene *scene, int player_only, int with_background)
{
	static const uint32_t color[4] = { 0xFFC24B99, 0xFF00C0FF, 0xFF12FA05, 0xFFF9393F };
	if (with_background) draw_background(c, scene && scene->bg.px ? scene->bg.px : a->stage.px, now);
	else memset(c, 0, W * H * sizeof *c);
	if (scene) draw_chars(c, scene, now);
	if (p->misses > fx_misses) fx_miss_at = now;
	fx_misses = p->misses;
	// Layout solo: quatro colunas centralizadas, sem o campo do oponente.
	const int player_x = player_only ? 452 : 785;
	if (player_only) blend(c, 400, 0, 480, H, 0xFF000000, 92);
	else blend(c, 720, 0, 505, H, 0xFF000000, 100);
	for (int l = 0; l < 4; l++) {
		if (held >> l & 1) {
			blend(c, player_x + lane_x[l] - 55, 110, 110, 460, color[l], 36);
			if (fx_opt < 2) center(c, &a->glow[l], player_x + lane_x[l], 110, 0xFFFFFFFF);
		}
		if (!player_only) center(c, &a->rec[l], 120 + lane_x[l], 110, 0xFF808080);
		center(c, &a->rec[l], player_x + lane_x[l], 110, held >> l & 1 ? 0xFFFFFFFF : now - fx_miss_at < 180 ? 0xFFFF4040 : 0xFF909090);
	}
	// O chart e ordenado por tempo: pula notas antigas fora da janela visivel.
	for (int i = note_lower_bound(n, count, now - p->max_hold_ms - 200); i < count; i++) {
		int dt = (int)n[i].t - now;
		if (dt > 1100) break;
		if (dt + n[i].len < -200) continue;
		const int l = n[i].lane, player = n[i].player;
		if (player_only && !player) continue;
		int x = (player ? player_x : 120) + lane_x[l], y = 110 + dt * 6 / 10;
		if (n[i].len && !avoid(&n[i])) {
			const int top = y < 110 ? 110 : y, end = 110 + (dt + n[i].len) * 6 / 10;
			if (end > top) { // cauda com borda, miolo claro e ponta
				const unsigned alpha = player && n[i].done == 1 ? 80 : 210;
				blend(c, x - 20, top, 40, end - top, color[l], alpha);
				blend(c, x - 6, top, 12, end - top, 0xFFFFFFFF, alpha / 2);
				blend(c, x - 14, end, 28, 10, color[l], alpha);
			}
		}
		if (n[i].done || (!player && dt <= 0)) continue;
		const int kind = n[i].kind;
		if (kind >= NOTE_HURT && kind <= NOTE_MAJIN) { // especiais nativos pulsam; muddle tambem balanca
			const int k = now / 4 % 128, pulse = k < 64 ? k : 127 - k;
			if (kind == NOTE_MUDDLE) x += pulse / 6 - 5;
			if (fx_opt < 3) center(c, &a->glow[kind == NOTE_MAJIN ? 1 : kind == NOTE_MUDDLE ? 2 : 3], x, y, 0xFF808080 + pulse * 0x010101);
			center(c, &a->special[kind - 1 > 3 ? 3 : kind - 1][l], x, y, 0xFFFFFFFF);
		} else { // notas normais e eventos visuais sem sprite proprio usam a seta da faixa
			if (fx_opt == 0 && player) center(c, &a->glow[l], x, y, 0xFF909090);
			center(c, &a->note[l], x, y, 0xFFFFFFFF);
		}
	}
	// explosoes de acerto: clarao e particulas
	static const int sparks[4] = { 16, 12, 6, 0 };
	static const int8_t dir[16][2] = { { 10, 0 }, { -10, 0 }, { 0, 10 }, { 0, -10 }, { 7, 7 }, { -7, 7 }, { 7, -7 }, { -7, -7 },
		{ 9, 4 }, { -9, 4 }, { 9, -4 }, { -9, -4 }, { 4, 9 }, { -4, 9 }, { 4, -9 }, { -4, -9 } };
	for (int e = 0; e < 16; e++) {
		const int age = now - fx_hits[e].t, big = fx_hits[e].big, l = fx_hits[e].lane;
		if (!big || age < 0 || age > 260) continue;
		const int cx = player_x + lane_x[l], fade = 255 - age * 255 / 260;
		if (age < 110 && fx_opt < 3) center(c, &a->glow[l], cx, 110, 0xFFFFFFFF);
		for (int k = 0; k < sparks[fx_opt]; k++) {
			const int r = 40 + age * (big > 1 ? 9 : 6) / 20, size = 4 + fade / 40;
			blend(c, cx + dir[k][0] * r / 10, 110 + dir[k][1] * r / 10 + age * age / 1500, size, size, k & 1 ? 0xFFFFFFFF : color[l], fade);
		}
	}
	char s[64];
	snprintf(s, sizeof s, "PONTOS %d  COMBO %d  ERROS %d", p->score, p->combo, p->misses);
	blend(c, 340, 632, 600, 70, 0xFF000000, 150);
	text(c, a, 360, 670, 0xFFFFFFFF, s);
	rect(c, 340, 640, 600, 18, 0xFFB02020);
	rect(c, 340, 640, (int)(600 * p->health), 18, 0xFF30D030);
	big_text(c, a, 300, now - fx_miss_at < 180 ? 0xFFFF4040 : 0xFFFFFF40, 3, message);
	if (dodge_active(p, now)) {
		blend(c, 930, 48, 150, 42, 0xFF9A0C0C, 210);
		text(c, a, 944, 54, 0xFFFFFFFF, "ESQUIVA");
	}
}

/* Camada transparente para composicao futura sobre o cenario 3D. */
static void draw_play_overlay(uint32_t *c, const Assets *a, const Note *n, int count, const Play *p, int now, unsigned held, const char *message, const Scene *scene, int player_only)
{
	transparent_canvas = 1;
	draw_play_layer(c, a, n, count, p, now, held, message, scene, player_only, 0);
	transparent_canvas = 0;
}

static void draw_play(uint32_t *c, const Assets *a, const Note *n, int count, const Play *p, int now, unsigned held, const char *message, const Scene *scene, int player_only)
{
	draw_play_layer(c, a, n, count, p, now, held, message, scene, player_only, 1);
}
