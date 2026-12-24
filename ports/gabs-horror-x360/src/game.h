// Desenho do jogo, portavel. Pixels uint32 0xAARRGGBB na ordem da CPU.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rhythm.h"
#define W 1280
#define H 720
typedef struct { int w, h; uint32_t *px; } Image;
typedef struct { char name[48], audio[32]; int scene; } Song;
typedef struct { int x, y; Image im; } Frame;
typedef struct { int n, fps; Frame *f; } Anim;
typedef struct { Image bg; Anim anim[3][5]; int lane[3], start[3], until[3]; } Scene; // gf, oponente, jogador
typedef struct { char name[48], file[16]; } World;
typedef struct { Image bg, stage, note[4], rec[4], font; Song songs[64]; int count; World worlds[64]; int nworlds; } Assets;

static uint32_t be32(const uint8_t *b) { return (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
static char load_missing[64]; // ultimo arquivo que nao abriu ou veio cortado
static int load_image(Image *im, const char *dir, const char *name)
{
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
	}
	if (!ok) return 0;
	snprintf(load_missing, sizeof load_missing, "songs.txt");
	snprintf(line, sizeof line, "%ssongs.txt", dir);
	FILE *f = fopen(line, "rb");
	if (!f) return 0;
	while (a->count < 64 && fgets(line, sizeof line, f))
		if (sscanf(line, "%47[^|]|%31[^|]|%d", a->songs[a->count].name, a->songs[a->count].audio, &a->songs[a->count].scene) == 3) a->count++;
	fclose(f);
	snprintf(line, sizeof line, "%sworlds.txt", dir);
	f = fopen(line, "rb");
	while (f && a->nworlds < 64 && fgets(line, sizeof line, f))
		if (sscanf(line, "%47[^|]|%15[^\r\n]", a->worlds[a->nworlds].name, a->worlds[a->nworlds].file) == 2) a->nworlds++;
	if (f) fclose(f);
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
		if (fread(h, 1, 12, f) != 12 || h[6] > 3) { free(n); n = 0; goto end; }
		n[i] = (Note){ be32(h), h[4] << 8 | h[5], h[6], h[7], h[8], 0 };
	}
	*count = c;
end:
	fclose(f);
	return n;
}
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
			uint32_t s = im->px[(sy + j) * im->w + sx + i], a = s >> 24;
			if (!a) continue;
			if (a == 255 && tint == 0xFFFFFFFF) { c[(y + j) * W + x + i] = s; continue; }
			uint32_t *d = &c[(y + j) * W + x + i], out = 0xFF000000;
			for (int k = 0; k < 24; k += 8) {
				uint32_t v = (s >> k & 255) * (tint >> k & 255) / 255;
				out |= (v * a + (*d >> k & 255) * (255 - a)) / 255 << k;
			}
			*d = out;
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
static void draw_menu(uint32_t *c, const Assets *a, int worlds, int sel, int ultra, const char *info, const char *message)
{
	memcpy(c, a->bg.px, W * H * 4);
	rect(c, 36, 56, 568, 628, 0xFF9A0C0C);
	rect(c, 40, 60, 560, 620, 0xFF140406);
	text(c, a, 70, 80, 0xFFFF2A2A, worlds ? "CENARIOS E MODELOS 3D" : "GABS HORROR 3D  v13");
	text(c, a, 70, 108, 0xFFFFD040, info);
	const int count = worlds ? a->nworlds : a->count;
	for (int i = sel / 12 * 12; i < count && i < sel / 12 * 12 + 12; i++)
	{
		char name[29];
		snprintf(name, sizeof name, "%s", worlds ? a->worlds[i].name : a->songs[i].name);
		const int y = 140 + i % 12 * 38;
		if (i == sel) { // barra vermelha no item escolhido
			rect(c, 48, y - 3, 544, 36, 0xFFC0101A);
			rect(c, 48, y - 3, 10, 36, 0xFFFF5050);
		}
		text(c, a, 70, y, i == sel ? 0xFFFFFFFF : 0xFFC8A8A8, name);
	}
	char help[30];
	snprintf(help, sizeof help, "%s", message);
	text(c, a, 60, 606, 0xFFA0A0A0, help);
	text(c, a, 60, 644, 0xFFFF6060, ultra ? "X: GRAFICOS 3D: ULTRA" : "X: GRAFICOS 3D: ALTO");
}
static const int lane_x[4] = { 0, 125, 250, 375 };
static void draw_play(uint32_t *c, const Assets *a, const Note *n, int count, const Play *p, int now, unsigned held, const char *message, const Scene *scene)
{
	static const uint32_t color[4] = { 0xFFC24B99, 0xFF00C0FF, 0xFF12FA05, 0xFFF9393F };
	memcpy(c, scene && scene->bg.px ? scene->bg.px : a->stage.px, W * H * 4);
	if (scene) draw_chars(c, scene, now);
	for (int l = 0; l < 4; l++) {
		center(c, &a->rec[l], 120 + lane_x[l], 110, 0xFF808080);
		center(c, &a->rec[l], 785 + lane_x[l], 110, held >> l & 1 ? 0xFFFFFFFF : 0xFF909090);
	}
	for (int i = 0; i < count; i++) {
		int dt = (int)n[i].t - now;
		if (dt > 1100) break;
		if (dt + n[i].len < -200) continue;
		int x = (n[i].player ? 785 : 120) + lane_x[n[i].lane], y = 110 + dt * 6 / 10;
		if (n[i].len && !avoid(&n[i])) {
			int top = y < 110 ? 110 : y, end = 110 + (dt + n[i].len) * 6 / 10;
			rect(c, x - 12, top, 24, end - top, color[n[i].lane]);
		}
		if (!n[i].done && (n[i].player || dt > 0))
			center(c, &a->note[n[i].lane], x, y, n[i].kind == NOTE_HURT ? 0xFF502020 : color[n[i].lane]);
	}
	char s[64];
	snprintf(s, sizeof s, "PONTOS %d  COMBO %d  ERROS %d", p->score, p->combo, p->misses);
	text(c, a, 360, 670, 0xFFFFFFFF, s);
	rect(c, 340, 640, 600, 18, 0xFFB02020);
	rect(c, 340, 640, (int)(600 * p->health), 18, 0xFF30D030);
	big_text(c, a, 300, 0xFFFFFF40, 3, message);
}
