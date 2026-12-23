// Desenho do jogo, portavel. Pixels uint32 0xAARRGGBB na ordem da CPU.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rhythm.h"
#define W 1280
#define H 720
typedef struct { int w, h; uint32_t *px; } Image;
typedef struct { char name[48], audio[32]; } Song;
typedef struct { Image bg, stage, note[4], rec[4], font; Song songs[64]; int count; } Assets;

static uint32_t be32(const uint8_t *b) { return (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
static int load_image(Image *im, const char *dir, const char *name)
{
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
	snprintf(line, sizeof line, "%ssongs.txt", dir);
	FILE *f = fopen(line, "rb");
	if (!f) return 0;
	while (a->count < 64 && fgets(line, sizeof line, f))
		if (sscanf(line, "%47[^|]|%31[^\r\n]", a->songs[a->count].name, a->songs[a->count].audio) == 2) a->count++;
	fclose(f);
	return ok && a->count;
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
			uint32_t *d = &c[(y + j) * W + x + i], out = 0xFF000000;
			for (int k = 0; k < 24; k += 8) {
				uint32_t v = (s >> k & 255) * (tint >> k & 255) / 255;
				out |= (v * a + (*d >> k & 255) * (255 - a)) / 255 << k;
			}
			*d = out;
		}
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
static void draw_menu(uint32_t *c, const Assets *a, int sel, const char *message)
{
	memcpy(c, a->bg.px, W * H * 4);
	rect(c, 340, 60, 600, 600, 0xFF101018);
	text(c, a, 500, 80, 0xFFFFD040, "GABS HORROR 3D");
	for (int i = sel / 12 * 12; i < a->count && i < sel / 12 * 12 + 12; i++)
		text(c, a, 380, 140 + i % 12 * 38, i == sel ? 0xFFFFFF00 : 0xFFFFFFFF, a->songs[i].name);
	text(c, a, 380, 610, 0xFFA0A0A0, message);
}
static const int lane_x[4] = { 0, 125, 250, 375 };
static void draw_play(uint32_t *c, const Assets *a, const Note *n, int count, const Play *p, int now, unsigned held, const char *message)
{
	static const uint32_t color[4] = { 0xFFC24B99, 0xFF00C0FF, 0xFF12FA05, 0xFFF9393F };
	memcpy(c, a->stage.px, W * H * 4);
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
	text(c, a, 420, 340, 0xFFFFFF40, message);
}
