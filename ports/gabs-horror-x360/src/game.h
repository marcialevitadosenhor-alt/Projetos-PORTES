// Desenho do jogo, portavel. Pixels uint32 0xAARRGGBB na ordem da CPU.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rhythm.h"
#include "library.h"
#include "world_name.h"
#include "manifest.h"
#define W 1280
#define H 720
typedef struct { int w, h; uint32_t *px; } Image;
#ifndef PAR_ROWS /* no console o trabalho de tela cheia e dividido entre threads (par.h) */
#define PAR_ROWS(fn, arg) fn(0, H, arg)
#endif
#define MAX_SONGS 300
typedef struct { char name[48], audio[48], chart[48], world_file[16]; int scene; char dir[128]; int psych; char folder[48]; } Song;
typedef struct { int x, y; Image im; int half; } Frame; // half: desenhado em dobro
typedef struct { int n, fps; Frame *f; } Anim;
typedef struct { Image bg; Anim anim[3][5]; int lane[3], start[3], until[3]; } Scene; // gf, oponente, jogador
typedef struct { char name[48], file[16]; } World;
typedef struct { Image title, load, bg, stage, note[4], rec[4], glow[4], special[4][4], press[4], hit[4], piece[4], tail[4], font; uint16_t *video; int video_frames; Song songs[MAX_SONGS]; int count; World worlds[64]; int nworlds; } Assets;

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
	if (!f) { snprintf(load_missing, sizeof load_missing, "%s (nao abriu)", name); return 0; }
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
	snprintf(load_missing, sizeof load_missing, "%s (incompleto ou sem memoria)", name);
	fclose(f);
	free(im->px);
	im->px = 0;
	im->w = im->h = 0;
	return 0;
}
static int load_assets(Assets *a, const char *dir)
{
	char name[32], line[128];
	int ok = load_image(&a->title, dir, "title.raw") && load_image(&a->load, dir, "load.raw") && load_image(&a->bg, dir, "bg.raw") && load_image(&a->font, dir, "font.raw");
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
	// arte estilo FNF (opcional): sem os arquivos, o desenho antigo continua
	for (int i = 0; i < 4; i++) {
		snprintf(name, sizeof name, "press%d.raw", i); load_image(&a->press[i], dir, name);
		snprintf(name, sizeof name, "hit%d.raw", i); load_image(&a->hit[i], dir, name);
		snprintf(name, sizeof name, "piece%d.raw", i); load_image(&a->piece[i], dir, name);
		snprintf(name, sizeof name, "tail%d.raw", i); load_image(&a->tail[i], dir, name);
	}
	// palco padrao: fundo escurecido calculado aqui (nao le mais stage.raw)
	a->stage = a->bg;
	a->stage.px = malloc((size_t)a->bg.w * a->bg.h * 4);
	if (!a->stage.px) { snprintf(load_missing, sizeof load_missing, "palco (sem memoria)"); return 0; }
	for (size_t i = 0; i < (size_t)a->bg.w * a->bg.h; i++) {
		const uint32_t v = a->bg.px[i];
		a->stage.px[i] = 0xFF000000 | ((v >> 16 & 255) * 2 / 5) << 16 | ((v >> 8 & 255) * 2 / 5) << 8 | (v & 255) * 2 / 5;
	}
	snprintf(load_missing, sizeof load_missing, "songs.txt");
	snprintf(line, sizeof line, "%ssongs.txt", dir);
	FILE *f = fopen(line, "rb");
	if (!f) return 0;
	while (a->count < MAX_SONGS && fgets(line, sizeof line, f)) {
		Song *s = &a->songs[a->count];
		char world_file[17] = {0};
		if (parse_song_line(line, s->name, s->audio, &s->scene, s->chart, world_file)) {
			if (world_file[0]) snprintf(s->world_file, sizeof s->world_file, "%s", world_file);
			snprintf(s->dir, sizeof s->dir, "%s", dir);
			a->count++;
		}
	}
	fclose(f);
	snprintf(line, sizeof line, "%sworlds.txt", dir);
	f = fopen(line, "rb");
	while (f && a->nworlds < 64 && fgets(line, sizeof line, f)) {
		World candidate = { 0 };
		/* le num buffer maior para rejeitar (e nao truncar) nomes longos */
		char file[17] = {0};
		if (parse_world_line(line, candidate.name, file)) {
			snprintf(candidate.file, sizeof candidate.file, "%s", file);
			a->worlds[a->nworlds++] = candidate;
		}
	}
	if (f) fclose(f);
	// fundo animado do menu inteiro na RAM (opcional)
	f = NULL; // menu agora usa imagem fixa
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
	snprintf(name, sizeof name, "s%d.thm", number); // miniatura pronta: sem travar o menu
	if (load_image(&s->bg, dir, name)) return 1;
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
// Fase com anel (Sonic.EXE): coluna 4, no meio das setas, tocada no X.
static int ring_lanes;
static void sing(Scene *s, int c, int lane, int now, int len)
{
	if (lane > 3) return; // o anel nao tem pose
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
		if (fread(h, 1, 12, f) != 12 || h[6] > 4 || (h[6] == 4 && !h[8]) || h[7] > NOTE_NO_ANIM || h[8] > 1) {
			free(n); n = 0; goto end;
		}
		n[i] = (Note){ be32(h), h[4] << 8 | h[5], h[6], h[7], h[8], 0 };
		// O runtime usa busca binaria e cursores; chart fora de ordem e arquivo corrompido nao podem travar a fase.
		if (i && n[i].t < n[i - 1].t) { free(n); n = 0; goto end; }
		if (n[i].lane == 4) ring_lanes = 1;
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
/* Recorta uma vez e mistura sem divisoes: e o que mais pesa em cada quadro (notas e personagens). */
static void sprite(uint32_t *c, const Image *im, int sx, int sy, int w, int h, int x, int y, uint32_t tint)
{
	const int i0 = x < 0 ? -x : 0, i1 = x + w > W ? W - x : w;
	const int j0 = y < 0 ? -y : 0, j1 = y + h > H ? H - y : h;
	const uint32_t ta = tint >> 24, tr = (tint >> 16 & 255) + 1, tg = (tint >> 8 & 255) + 1, tb = (tint & 255) + 1;
	const int plain = tint == 0xFFFFFFFF;
	for (int j = j0; j < j1; j++) {
		const uint32_t *src = im->px + (size_t)(sy + j) * im->w + sx;
		uint32_t *dst = c + (y + j) * W + x;
		for (int i = i0; i < i1; i++) {
			uint32_t s = src[i], a = s >> 24;
			if (!a) continue;
			if (!plain) {
				a = a * (ta + 1) >> 8;
				s = ((s >> 16 & 255) * tr >> 8) << 16 | ((s >> 8 & 255) * tg >> 8) << 8 | (s & 255) * tb >> 8;
				if (!a) continue;
			}
			if (a == 255) { dst[i] = s | 0xFF000000; continue; }
			const uint32_t d = dst[i];
			if (transparent_canvas) {
				const uint32_t da = d >> 24, oa = a + (da * (255 - a) + 127) / 255;
				uint32_t out = oa << 24;
				for (int k = 0; k < 24; k += 8) {
					const uint32_t premul = (s >> k & 255) * a + ((d >> k & 255) * da * (255 - a) + 127) / 255;
					out |= (oa ? (premul + oa / 2) / oa : 0) << k;
				}
				dst[i] = out;
			} else {
				const uint32_t f = a + (a >> 7), r = 256 - f;
				dst[i] = 0xFF000000 | ((((s & 0xFF00FF) * f + (d & 0xFF00FF) * r) >> 8) & 0xFF00FF)
					| ((((s & 0x00FF00) * f + (d & 0x00FF00) * r) >> 8) & 0x00FF00);
			}
		}
	}
}
static int stage_beat_ms; // fases com .fx: animacao parada no tempo da musica
static inline uint32_t *out_row(uint32_t *c, int y) { return c + (size_t)y * W; }
/* Quadro em meia resolucao (personagens de troca dos mods): dobra linha a linha. */
static void sprite_double(uint32_t *c, const Image *im, int x, int y)
{
	if (!transparent_canvas) { // caminho rapido: uma leitura por pixel de origem, escreve o bloco 2x2
		for (int j = 0; j < im->h; j++) {
			const uint32_t *src = im->px + (size_t)j * im->w;
			const int y0 = y + 2 * j;
			if (y0 + 1 < 0 || y0 >= H) continue;
			for (int i = 0; i < im->w; i++) {
				const uint32_t s = src[i], a = s >> 24;
				if (!a) continue;
				const uint32_t f = a + (a >> 7), r = 256 - f;
				for (int dy = 0; dy < 2; dy++) {
					if (y0 + dy < 0 || y0 + dy >= H) continue;
					for (int dx = 0; dx < 2; dx++) {
						const int px = x + 2 * i + dx;
						if (px < 0 || px >= W) continue;
						uint32_t *d = out_row(c, y0 + dy) + px;
						*d = a == 255 ? s : 0xFF000000 | ((((s & 0xFF00FF) * f + (*d & 0xFF00FF) * r) >> 8) & 0xFF00FF)
							| ((((s & 0x00FF00) * f + (*d & 0x00FF00) * r) >> 8) & 0x00FF00);
					}
				}
			}
		}
		return;
	}
	uint32_t row[W];
	const Image line = { im->w * 2, 1, row };
	if (im->w * 2 > W) return;
	for (int j = 0; j < im->h; j++) {
		for (int i = 0; i < im->w; i++) row[2 * i] = row[2 * i + 1] = im->px[(size_t)j * im->w + i];
		sprite(c, &line, 0, 0, line.w, 1, x, y + 2 * j, 0xFFFFFFFF);
		sprite(c, &line, 0, 0, line.w, 1, x, y + 2 * j + 1, 0xFFFFFFFF);
	}
}
static void draw_chars(uint32_t *out, const Scene *s, int now)
{
	for (int c = 0; c < 3; c++) {
		int singing = s->lane[c] && now < s->until[c];
		const Anim *a = &s->anim[c][singing ? s->lane[c] : 0];
		if (!a->n) continue;
		int i = (singing ? now - s->start[c] : now) * a->fps / 1000;
		if (!singing && stage_beat_ms && now > 0) { // Coringa: um ciclo a cada 2 batidas; os outros, a cada batida
			const int cycle = stage_beat_ms * (c == 1 ? 2 : 1);
			i = now % cycle * a->n / cycle;
		}
		i = i < 0 ? 0 : singing ? (i < a->n ? i : a->n - 1) : i % a->n;
		if (a->f[i].half) sprite_double(out, &a->f[i].im, a->f[i].x, a->f[i].y);
		else sprite(out, &a->f[i].im, 0, 0, a->f[i].im.w, a->f[i].im.h, a->f[i].x, a->f[i].y, 0xFFFFFFFF);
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
static int down_scroll; // 1 = setas embaixo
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
// Menu Pennywise: fundo pronto (copia rapida) + olho pulsando, balao subindo e falha de TV.
static void draw_balloon(uint32_t *c, int cx, int cy)
{
	for (int y = -44; y <= 44; y++)
		for (int x = -34; x <= 34; x++) {
			const int d = x * x * 44 * 44 + y * y * 34 * 34, px = cx + x, py = cy + y;
			if (d > 34 * 34 * 44 * 44 || px < 0 || px >= W || py < 0 || py >= H) continue;
			const int light = (x + 12) * (x + 12) + (y + 18) * (y + 18) < 60;
			c[py * W + px] = light ? 0xFFFFB0B0 : d > 34 * 34 * 44 * 44 / 10 * 7 ? 0xFF700808 : 0xFFC01018;
		}
	for (int y = 45; y < 140; y++) {
		const int px = cx + ((y / 16) & 1 ? 2 : -2), py = cy + y;
		if (px >= 0 && px < W && py >= 0 && py < H) c[py * W + px] = 0xFFB0B0B0;
	}
}
static void draw_video(uint32_t *c, const Assets *a, int ms)
{
	memcpy(c, a->bg.px, W * H * 4);
	const int wave = ms / 8 % 512, pulse = wave < 256 ? wave : 511 - wave;
	glow_dot(c, 155, 295, 30 + pulse / 12, 60 + pulse / 2);
	draw_balloon(c, 600 + (wave < 256 ? wave : 511 - wave) / 12, H + 60 - ms / 14 % (H + 220));
	if (ms % 3100 < 120)
		for (int y = ms / 7 % 600, end = y + 24; y < end; y++) {
			memmove(c + y * W + 20, c + y * W, (W - 20) * 4);
		}
}
static void big_text_at(uint32_t *c, const Assets *a, int x, int y, uint32_t color, int k, const char *s)
{
    for (; *s; s++, x += 18 * k) {
        const int ch = (unsigned char)*s - 32;
        if (ch <= 0 || ch >= 96) continue;
        for (int j = 0; j < 32 * k; j++)
            for (int i = 0; i < 20 * k; i++)
                if (x + i >= 0 && x + i < W && y + j >= 0 && y + j < H
                    && a->font.px[(ch / 16 * 32 + j / k) * a->font.w + ch % 16 * 20 + i / k] >> 24 > 127)
                    c[(y + j) * W + x + i] = color;
    }
}
// Menu inicial: chuva caindo nas laterais e olhos pulsando.
static void draw_title_back(uint32_t *c, const Assets *a, int ms)
{
	memcpy(c, a->title.px, W * H * 4);
	const int wave = ms / 8 % 512, pulse = wave < 256 ? wave : 511 - wave;
	glow_dot(c, 475, 209, 9 + pulse / 40, 40 + pulse / 3);
	glow_dot(c, 543, 203, 9 + pulse / 40, 40 + pulse / 3);
	for (int i = 0; i < 70; i++) {
		const int x = (i * 197) % W, y = (i * 311 + ms * (5 + i % 4) / 8) % (H + 40) - 20;
		if (x > 260 && x < 760) continue; // nao risca o personagem
		for (int j = 0; j < 14; j++)
			if (y + j >= 0 && y + j < H) c[(y + j) * W + x] = 0xFF5C7C86;
	}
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
static void blend(uint32_t *c, int x, int y, int w, int h, uint32_t color, unsigned a);
/* Menu no estilo de console atual: degrade azul, fileira de cartoes e foco ciano.
   O fundo e calculado uma vez; por quadro so os cartoes e textos sao desenhados. */
static uint32_t mix(uint32_t a, uint32_t b, int t) // t: 0..256
{
    uint32_t out = 0xFF000000;
    for (int k = 0; k < 24; k += 8) out |= ((((a >> k & 255) * (256 - t) + (b >> k & 255) * t) >> 8) << k);
    return out;
}
static void hub_background(uint32_t *c)
{
    static uint32_t bg[W * H];
    static int ready;
    if (!ready) {
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                uint32_t p = mix(0xFF0A6CE0, 0xFF0A2A9A, x * 256 / W);
                p = mix(p, 0xFF12104A, y * 200 / H);
                const int dx = x - 1500, dy = y - 900; // onda roxa no canto
                const int d = (dx * dx + dy * dy) / 4096;
                if (d < 220) p = mix(p, 0xFF4A1678, (220 - d) * 256 / 260);
                bg[y * W + x] = p;
            }
        ready = 1;
    }
    memcpy(c, bg, sizeof bg);
}
// Retangulo de cantos arredondados; alpha 0..255.
static void card(uint32_t *c, int x, int y, int w, int h, int r, uint32_t top, uint32_t bottom, unsigned alpha)
{
    for (int j = 0; j < h; j++) {
        int inset = 0;
        const int dy = j < r ? r - j : j >= h - r ? j - (h - r - 1) : 0;
        if (dy) while (inset < r && (r - inset) * (r - inset) + dy * dy > r * r) inset++;
        const uint32_t color = mix(top, bottom, j * 256 / h);
        if (alpha < 255) { blend(c, x + inset, y + j, w - 2 * inset, 1, color, alpha); continue; }
        if (y + j < 0 || y + j >= H) continue; // opaco: escreve direto, sem misturar
        const int x0 = x + inset < 0 ? 0 : x + inset, x1 = x + w - inset > W ? W : x + w - inset;
        for (int i = x0; i < x1; i++) c[(y + j) * W + i] = color;
    }
}
static void focus_card(uint32_t *c, int x, int y, int w, int h, int ms)
{
    const int phase = ms % 1600, pulse = phase < 800 ? phase : 1600 - phase; // 0..800
    for (int g = 4; g >= 1; g--)
        card(c, x - g * 3, y - g * 3, w + g * 6, h + g * 6, 14 + g * 3, 0xFF38E0FF, 0xFF38E0FF, (unsigned)(20 + pulse / 40));
    card(c, x - 5, y - 5, w + 10, h + 10, 16, 0xFF7AF0FF, 0xFF20C8F0, 255);
}
// Escreve um nome em ate 3 linhas de `cols` letras, quebrando nos espacos.
static void wrapped(uint32_t *c, const Assets *a, int x, int y, int cols, uint32_t color, const char *s)
{
    for (int line = 0; *s && line < 3; line++) {
        int n = 0, cut = 0;
        while (s[n] && n < cols) { if (s[n] == ' ') cut = n; n++; }
        if (s[n] && s[n] != ' ' && cut) n = cut;
        char part[32];
        snprintf(part, sizeof part, "%.*s", n, s);
        text(c, a, x, y + line * 32, color, part);
        s += n;
        while (*s == ' ') s++;
    }
}
static void draw_loading(uint32_t *c, const Assets *a, const char *name)
{
    memcpy(c, a->load.px, W * H * 4);
    text(c, a, 640 - 13 * 9, 630, 0xFFFF2A2A, "CARREGANDO...");
    text(c, a, 640 - (int)strlen(name) * 9, 668, 0xFFFFFFFF, name);
}

static void draw_selection_menu(uint32_t *c, const Assets *a, int worlds, int sel,
                                const Config *cfg, int ms, const char *info,
                                const char *message, const Scene *preview)
{
    draw_video(c, a, ms);
    const int count = worlds ? a->nworlds : a->count;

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
    if (elapsed > 200) elapsed = 200;
    const int remaining = 200 - elapsed;
    const int slide = slide_dir * 160 * remaining * remaining / (200 * 200);

    text(c, a, 66, 34, 0xFFFFFFFF, worlds ? "FRIDAY CORIGAMES CAOS  /  CENARIOS" : "FRIDAY CORIGAMES CAOS  /  MUSICAS");
    char position[24];
    snprintf(position, sizeof position, "%d / %d", count ? sel + 1 : 0, count);
    text(c, a, 1214 - (int)strlen(position) * 18, 34, 0xFFFFFFFF, position);

    // Fileira: o selecionado fica sempre na segunda posicao, como no console.
    for (int slot = -1; slot <= 7 && count > 0; slot++) {
        if (slot >= count - 1 || (slot == -1 && count < 3)) continue;
        const int idx = ((sel + slot) % count + count) % count;
        const int focus = slot == 0;
        const int x = (slot < 0 ? 66 : focus ? 226 : 414 + (slot - 1) * 154) + slide;
        const int y = focus ? 100 : 122, w = focus ? 168 : 140, h = focus ? 250 : 206;
        const char *name = worlds ? a->worlds[idx].name : a->songs[idx].name;
        const int mod = !worlds && !strncmp(a->songs[idx].audio, "fnf-", 4);
        static const uint32_t tones[5] = { 0xFF8A1830, 0xFF1D3FA0, 0xFF54228C, 0xFF0F6E78, 0xFF8C4A14 };
        if (focus) focus_card(c, x, y, w, h, ms);
        card(c, x, y, w, h, 12, mod ? 0xFFB02884 : tones[idx % 5], 0xFF100C24, 255);
        char number[16];
        snprintf(number, sizeof number, "%02d", idx + 1);
        text(c, a, x + 12, y + 12, 0xFFFFFFFF, number);
        if (mod) text(c, a, x + w - 64, y + 12, 0xFFFFD8F2, "FNF");
        wrapped(c, a, x + 8, y + h - 108, (w - 14) / 18, 0xFFFFFFFF, name);
    }

    if (count > 0 && sel >= 0 && sel < count) {
        const char *name = worlds ? a->worlds[sel].name : a->songs[sel].name;
        text(c, a, 230, 366, 0xFFFFFFFF, name);

        // Previa do cenario reduzida a 1/3, dentro de um painel.
        card(c, 66, 418, 436, 250, 16, 0xFF000000, 0xFF000000, 120);
        if (preview && preview->bg.px && preview->bg.w == 426 && preview->bg.h == 240) {
            for (int y = 0; y < 240; y++) memcpy(c + (423 + y) * W + 71, preview->bg.px + y * 426, 426 * 4);
        } else if (preview && preview->bg.px) {
            // A miniatura so e refeita quando a previa muda.
            static uint32_t full[W * H], thumb[426 * 240];
            static const uint32_t *shown;
            static int shown_sel = -1, shown_mode = -1;
            if (shown != preview->bg.px || shown_sel != sel || shown_mode != worlds) {
                memcpy(full, preview->bg.px, sizeof full);
                draw_chars(full, preview, ms);
                for (int y = 0; y < 240; y++)
                    for (int x = 0; x < 426; x++) thumb[y * 426 + x] = full[y * 3 * W + x * 3] | 0xFF000000;
                shown = preview->bg.px; shown_sel = sel; shown_mode = worlds;
            }
            for (int y = 0; y < 240; y++) memcpy(c + (423 + y) * W + 71, thumb + y * 426, 426 * 4);
        } else text(c, a, 122, 527, 0xFFB8C8F0, "SEM PREVIA VISUAL");

        card(c, 534, 418, 680, 64, 30, 0xFFFFFFFF, 0xFFFFFFFF, 46);
        text(c, a, 566, 434, 0xFFFFFFFF, worlds ? "A: EXPLORAR ESTE CENARIO" : "A: JOGAR ESTA MUSICA");
        card(c, 534, 496, 680, 172, 18, 0xFFFFFFFF, 0xFFFFFFFF, 30);
        text(c, a, 566, 512, 0xFFB8E8FF, info ? info : "");
        char settings[64];
        snprintf(settings, sizeof settings, "X GRAFICOS: %s", gfx_name[cfg->gfx]);
        text(c, a, 566, 552, 0xFFFFFFFF, settings);
        text(c, a, 566, 592, 0xFFD0D8FF, "LB/RB: PAGINA");
        text(c, a, 566, 628, 0xFFD0D8FF, "B: GERENCIAR    BACK: MENU");
    } else text(c, a, 226, 366, 0xFFFFFFFF, "NENHUMA FASE");
    if (message && *message) text(c, a, 66, 682, 0xFFFFE070, message);
}

static void draw_title_menu(uint32_t *c, const Assets *a, int ms, int selected, int page, const Config *cfg)
{
    // Video original ao fundo, coberto pelo azul do hub.
    draw_title_back(c, a, ms);
    text(c, a, 66, 34, 0xFFFFFFFF, "FRIDAY CORIGAMES CAOS");
    text(c, a, 1124, 34, 0xFFFFFFFF, "X360");

    if (page == 0) {
        static const char *const options[4] = { "JOGAR", "OPCOES", "CREDITOS", "SAIR" };
        static const char *const hints[4] = {
            "ENTRE NA SELECAO DE FASES", "AJUSTE GRAFICOS E JOGABILIDADE",
            "EQUIPE E AGRADECIMENTOS", "ENCERRAR O JOGO"
        };
        const int active = selected >= 0 && selected < 4 ? selected : 0;
        big_text_at(c, a, 871, 126, 0xFFFF2A2A, 1, "FRIDAY CORIGAMES CAOS");
        for (int i = 0; i < 4; i++) {
            const int y = 200 + i * 100;
            if (i == active) rect(c, 874, y - 6, 372, 84, 0xFFFF5050);
            rect(c, 880, y, 360, 72, i == active ? 0xFFC0101A : 0xFF200608);
            text(c, a, 1060 - (int)strlen(options[i]) * 9, y + 20, 0xFFFFFFFF, options[i]);
        }
        text(c, a, 1246 - (int)strlen(hints[active]) * 18, 610, 0xFFFFD040, hints[active]);
        text(c, a, 66, 676, 0xFFD0D8FF, "A: ABRIR   DIRECIONAL: NAVEGAR   B: SAIR");
    } else {
        card(c, 140, 120, 1000, 500, 24, 0xFF101850, 0xFF0C0C30, 225);
        if (page == 1) {
            big_text(c, a, 160, 0xFFFFFFFF, 2, "OPCOES");
            text(c, a, 230, 290, 0xFFFFFFFF, "X: GRAFICOS");
            text(c, a, 230, 350, 0xFFFFFFFF, "ESQ/DIR: EFEITOS");
            text(c, a, 230, 410, 0xFFFFFFFF, "Y: NOTAS");
            text(c, a, 660, 290, 0xFF7AF0FF, gfx_name[cfg->gfx]);
            text(c, a, 660, 350, 0xFF7AF0FF, opt_name[cfg->opt]);
            text(c, a, 660, 410, 0xFF7AF0FF, cfg->player_only ? "SO JOGADOR" : "DOIS LADOS");
            text(c, a, 230, 470, 0xFFFFFFFF, "A: SETAS");
            text(c, a, 660, 470, 0xFF7AF0FF, down_scroll ? "EMBAIXO" : "EM CIMA");
            text(c, a, 230, 550, 0xFFD0D8FF, "B/START: VOLTAR");
        } else {
            big_text(c, a, 160, 0xFFFFFFFF, 2, "CREDITOS");
            text(c, a, 230, 310, 0xFFFFFFFF, "CRIADO PARA SR CAOS CORINGA");
            text(c, a, 230, 370, 0xFFFFFFFF, "DESENVOLVIDO POR CARLOSDELOP");
            text(c, a, 230, 550, 0xFFD0D8FF, "B: VOLTAR");
        }
    }
}

static const int lane_x[4] = { 0, 125, 250, 375 };
// Cinco colunas do jogador: esquerda, baixo, (anel), cima, direita.
static const int ring_x[5] = { -32, 78, 298, 408, 188 };
static int player_lane_x(int l) { return ring_lanes ? ring_x[l] : lane_x[l]; }
// Anel desenhado por codigo: duas faixas por linha, sem textura.
static void ring_art(uint32_t *c, int cx, int cy, int outer, int inner, uint32_t color)
{
	int o = outer, i = inner;
	for (int dy = 0; dy <= outer; dy++) {
		while (o > 0 && o * o + dy * dy > outer * outer) o--;
		while (i > 0 && i * i + dy * dy > inner * inner) i--;
		const int in = dy <= inner ? i : 0;
		for (int side = 0; side < (dy ? 2 : 1); side++) {
			const int y = side ? cy - dy : cy + dy;
			if (!in) blend(c, cx - o, y, 2 * o + 1, 1, color, 255);
			else {
				blend(c, cx - o, y, o - in, 1, color, 255);
				blend(c, cx + in + 1, y, o - in, 1, color, 255);
			}
		}
	}
}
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
#include "stagefx.h"
typedef struct { uint32_t *c; const uint32_t *bg; int shift; } BgJob;
static void background_rows(int y0, int y1, void *arg)
{
	const BgJob *job = arg;
	const int shift = job->shift, n = shift < 0 ? -shift : shift;
	for (int y = y0; y < y1; y++) {
		uint32_t *d = job->c + y * W;
		const uint32_t *s = job->bg + y * W;
		memcpy(d + (shift > 0 ? n : 0), s + (shift < 0 ? n : 0), (W - n) * 4);
		for (int x = 0; x < n; x++) d[shift > 0 ? x : W - 1 - x] = s[shift > 0 ? 0 : W - 1];
	}
}
static void zoom_rows(int y0, int y1, void *arg)
{
	const BgJob *job = arg;
	const int cut = job->shift, cy = cut * H / W;
	const unsigned step = ((unsigned)(W - 2 * cut) << 16) / W;
	for (int y = y0; y < y1; y++) {
		uint32_t *d = job->c + y * W;
		const uint32_t *s = job->bg + (cy + y * (H - 2 * cy) / H) * W + cut;
		for (unsigned x = 0, u = 0; x < W; x++, u += step) d[x] = s[u >> 16];
	}
}
static void draw_background(uint32_t *c, const uint32_t *bg, int now)
{
	BgJob zoom = { c, bg, fx_opt < 2 ? stagefx_zoom(now) : 0 };
	if (zoom.shift > 0) { PAR_ROWS(zoom_rows, &zoom); return; }
	// balanco lento da camera (desligado na otimizacao maxima)
	int k = now / 12 % 1024;
	BgJob job = { c, bg, fx_opt < 3 && !stagefx.on ? (k < 512 ? k : 1023 - k) / 32 - 8 : 0 };
	PAR_ROWS(background_rows, &job);
}
#define SY(y) (down_scroll ? H - (y) : (y))
// escurece a faixa das notas so com deslocamento de bits (muito mais barato que blend)
typedef struct { uint32_t *c; int x0, width; } ShadeJob;
static void shade_rows(int y0, int y1, void *arg)
{
	const ShadeJob *job = arg;
	for (int y = y0; y < y1; y++)
		for (uint32_t *p = job->c + y * W + job->x0, *e = p + job->width; p < e; p++)
			*p = 0xFF000000 | (((*p >> 1) & 0x7F7F7F) + ((*p >> 3) & 0x1F1F1F));
}
static void shade(uint32_t *c, int x0, int width)
{
	ShadeJob job = { c, x0, width };
	PAR_ROWS(shade_rows, &job);
}
static float note_px = 0.6f; // pixels por ms; mods usam 0,45 x "speed" do chart, como o FNF
// cauda com as texturas do FNF, linha a linha (espelha sozinha no downscroll)
static void hold_art(uint32_t *c, const Image *piece, const Image *tail, int x, int top, int end, uint32_t alpha)
{
	const uint32_t tint = alpha << 24 | 0xFFFFFF;
	for (int y = top < 0 ? 0 : top; y < end && y < H; y++) {
		const int left = end - y;
		const Image *im = left <= tail->h ? tail : piece;
		const int sy = im == tail ? tail->h - left : y % piece->h;
		sprite(c, im, 0, sy, im->w, 1, x - im->w / 2, down_scroll ? H - 1 - y : y, tint);
	}
}
static void draw_play_layer(uint32_t *c, const Assets *a, const Note *n, int count, const Play *p, int now, unsigned held, const char *message, const Scene *scene, int player_only, int with_background)
{
	static const uint32_t color[5] = { 0xFFC24B99, 0xFF00C0FF, 0xFF12FA05, 0xFFF9393F, 0xFFFFD020 };
	if (with_background) draw_background(c, scene && scene->bg.px ? scene->bg.px : a->stage.px, now);
	else memset(c, 0, W * H * sizeof *c);
	if (with_background) stagefx_weather(c, now, fx_opt);
	if (scene) draw_chars(c, scene, now);
	if (with_background) stagefx_scare(c, now);
	// com legenda, as setas do Coringa nao sao desenhadas: o espaco embaixo dele fica livre
	const int subtitled = stagefx.on && stagefx.nsubs > 0; // letras dos mods nao escondem setas
	if (subtitled) player_only = 0;
	if (p->misses > fx_misses) fx_miss_at = now;
	fx_misses = p->misses;
	// Layout solo: quatro colunas centralizadas, sem o campo do oponente.
	const int player_x = player_only ? 452 : 785;
	if (player_only) blend(c, ring_lanes ? 365 : 400, 0, ring_lanes ? 550 : 480, H, 0xFF000000, 92);
	else shade(c, ring_lanes ? 690 : 720, ring_lanes ? 565 : 505);
	for (int l = 0; l < 4; l++) {
		if (held >> l & 1) {
			blend(c, player_x + player_lane_x(l) - 55, down_scroll ? H - 570 : 110, 110, 460, color[l], 36);
			if (fx_opt < 2) center(c, &a->glow[l], player_x + player_lane_x(l), SY(110), 0xFFFFFFFF);
		}
		if (!player_only && !subtitled) center(c, &a->rec[l], 120 + lane_x[l], SY(110), 0xFF808080);
		if (a->press[l].px && a->hit[l].px) { // parada, apertada ou acerto
			int confirm = 0;
			for (int e = 0; e < 16; e++)
				if (fx_hits[e].big && fx_hits[e].lane == l && now >= fx_hits[e].t && now - fx_hits[e].t < 130) confirm = 1;
			const Image *im = confirm ? &a->hit[l] : held >> l & 1 ? &a->press[l] : &a->rec[l];
			center(c, im, player_x + player_lane_x(l), SY(110), 0xFFFFFFFF);
		} else
			center(c, &a->rec[l], player_x + player_lane_x(l), SY(110), held >> l & 1 ? 0xFFFFFFFF : now - fx_miss_at < 180 ? 0xFFFF4040 : 0xFF909090);
	}
	if (ring_lanes) { // receptor do anel, no meio
		const int rx = player_x + player_lane_x(4);
		const int down = held >> 4 & 1;
		if (down) blend(c, rx - 55, down_scroll ? H - 570 : 110, 110, 460, color[4], 36);
		ring_art(c, rx, SY(110), down ? 50 : 46, down ? 28 : 30, down ? 0xFFFFFFFF : now - fx_miss_at < 180 ? 0xFFFF4040 : 0xFF909090);
		text(c, a, rx - 9, SY(110) - 16, 0xFFFFFFFF, "X");
		int rings = 0; // contador: aneis pegos nesta tentativa
		for (int i = 0; i < count; i++) rings += n[i].lane == 4 && n[i].player && n[i].done == 2;
		char ring_label[24];
		snprintf(ring_label, sizeof ring_label, "ANEIS %d", rings);
		text(c, a, rx - 9 * (int)strlen(ring_label), SY(182) - 16, 0xFFFFD040, ring_label);
	}
	// trecho com muitas notas na tela: sem o brilho por nota, que e a mistura mais cara
	const int dense = note_lower_bound(n, count, now + (int)(720 / note_px)) - note_lower_bound(n, count, now) > 8;
	// O chart e ordenado por tempo: pula notas antigas fora da janela visivel.
	for (int i = note_lower_bound(n, count, now - p->max_hold_ms - 200); i < count; i++) {
		int dt = (int)n[i].t - now;
		if (dt > (int)(720 / note_px)) break;
		if (dt + n[i].len < -200) continue;
		const int l = n[i].lane, player = n[i].player;
		if ((player_only || subtitled) && !player) continue;
		int x = player ? player_x + player_lane_x(l) : 120 + lane_x[l], y = 110 + (int)(dt * note_px);
		if (n[i].len && !avoid(&n[i])) {
			const int top = y < 110 ? 110 : y, end = 110 + (int)((dt + n[i].len) * note_px);
			if (end > top) { // cauda com borda, miolo claro e ponta
				const unsigned alpha = player && n[i].done == 1 ? 80 : 210;
				if (a->piece[l].px && a->tail[l].px) hold_art(c, &a->piece[l], &a->tail[l], x, top, end, alpha);
				else {
				blend(c, x - 20, down_scroll ? H - end : top, 40, end - top, color[l], alpha);
				blend(c, x - 6, down_scroll ? H - end : top, 12, end - top, 0xFFFFFFFF, alpha / 2);
				blend(c, x - 14, down_scroll ? H - end - 10 : end, 28, 10, color[l], alpha);
				}
			}
		}
		if (n[i].done || (!player && dt <= 0)) continue;
		y = SY(y);
		const int kind = n[i].kind;
		if (l == 4) {
			ring_art(c, x, y, 46, 26, 0xFF8A5A00);
			ring_art(c, x, y, 42, 30, color[4]);
			continue;
		}
		if (kind >= NOTE_HURT && kind <= NOTE_MAJIN) { // especiais nativos pulsam; muddle tambem balanca
			const int k = now / 4 % 128, pulse = k < 64 ? k : 127 - k;
			if (kind == NOTE_MUDDLE) x += pulse / 6 - 5;
			if (fx_opt < 3) center(c, &a->glow[kind == NOTE_MAJIN ? 1 : kind == NOTE_MUDDLE ? 2 : 3], x, y, 0xFF808080 + pulse * 0x010101);
			center(c, &a->special[kind - 1 > 3 ? 3 : kind - 1][l], x, y, 0xFFFFFFFF);
		} else { // notas normais e eventos visuais sem sprite proprio usam a seta da faixa
			if (fx_opt == 0 && player && !dense) center(c, &a->glow[l], x, y, 0xFF909090);
			center(c, player && stagefx.note[l].px ? &stagefx.note[l] : &a->note[l], x, y, 0xFFFFFFFF);
		}
	}
	// explosoes de acerto: clarao e particulas
	static const int sparks[4] = { 16, 12, 6, 0 };
	static const int8_t dir[16][2] = { { 10, 0 }, { -10, 0 }, { 0, 10 }, { 0, -10 }, { 7, 7 }, { -7, 7 }, { 7, -7 }, { -7, -7 },
		{ 9, 4 }, { -9, 4 }, { 9, -4 }, { -9, -4 }, { 4, 9 }, { -4, 9 }, { 4, -9 }, { -4, -9 } };
	for (int e = 0; e < 16; e++) {
		const int age = now - fx_hits[e].t, big = fx_hits[e].big, l = fx_hits[e].lane;
		if (!big || age < 0 || age > 260) continue;
		const int cx = player_x + player_lane_x(l), fade = 255 - age * 255 / 260;
		if (l < 4 && age < 110 && fx_opt < 3) center(c, &a->glow[l], cx, SY(110), 0xFFFFFFFF);
		for (int k = 0; k < sparks[fx_opt]; k++) {
			const int r = 40 + age * (big > 1 ? 9 : 6) / 20, size = 4 + fade / 40;
			blend(c, cx + dir[k][0] * r / 10, SY(110) + dir[k][1] * r / 10 + age * age / 1500, size, size, k & 1 ? 0xFFFFFFFF : color[l], fade);
		}
	}
	stagefx_events(c, a, n, count, p, now);
	stagefx_subtitle(c, now);
	char s[64];
	snprintf(s, sizeof s, "PONTOS %d  COMBO %d  ERROS %d", p->score, p->combo, p->misses);
	const int hud = down_scroll ? -610 : 0, hx = subtitled ? 55 : 340; // com legenda, o placar sai de cima das notas
	blend(c, hx, 632 + hud, 600, 70, 0xFF000000, 150);
	text(c, a, hx + 20, 670 + hud, 0xFFFFFFFF, s);
	rect(c, hx, 640 + hud, 600, 18, 0xFFB02020);
	rect(c, hx, 640 + hud, (int)(600 * p->health), 18, 0xFF30D030);
	big_text(c, a, 300, now - fx_miss_at < 180 ? 0xFFFF4040 : 0xFFFFFF40, 3, message);
	if (dodge_active(p, now)) {
		blend(c, 1100, 340, 150, 42, 0xFF9A0C0C, 210);
		text(c, a, 1114, 346, 0xFFFFFFFF, "ESQUIVA");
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
