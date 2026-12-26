#ifndef GABS_QT_DRAW_H
#define GABS_QT_DRAW_H
/* Triangulos de alerta e serra. Incluir depois de game.h. */
#include "qt.h"
typedef struct { Image im; int x, y; } QtFrame;
typedef struct { QtFrame warning[4][6], prepare[12], fire[20]; } QtArt;

static void qt_art_free(QtArt *a)
{
	QtFrame *f = &a->warning[0][0];
	for (int i = 0; i < 4 * 6; i++) free(f[i].im.px);
	for (int i = 0; i < 12; i++) free(a->prepare[i].im.px);
	for (int i = 0; i < 20; i++) free(a->fire[i].im.px);
	memset(a, 0, sizeof *a);
}

static int qt_art_load(QtArt *a, const char *dir)
{
	char path[192], name[32];
	snprintf(path, sizeof path, "%sqt.lay", dir);
	FILE *lay = fopen(path, "rb");
	if (!lay) return 0;
	int ok = 1;
	for (int g = 0; g < 6 && ok; g++) {
		QtFrame *f = g < 4 ? a->warning[g] : g == 4 ? a->prepare : a->fire;
		const int frames = g < 4 ? 6 : g == 4 ? 12 : 20;
		for (int i = 0; i < frames && ok; i++) {
			uint8_t xy[8];
			if (g < 4) snprintf(name, sizeof name, "qw%d_%d.raw", g, i);
			else snprintf(name, sizeof name, "%s_%d.raw", g == 4 ? "qp" : "qf", i);
			ok = fread(xy, 1, 8, lay) == 8 && load_image(&f[i].im, dir, name);
			if (ok) { f[i].x = (int32_t)be32(xy); f[i].y = (int32_t)be32(xy + 4); }
		}
	}
	fclose(lay);
	if (!ok) qt_art_free(a);
	return ok;
}

static void qt_blit(uint32_t *c, const QtFrame *f)
{
	sprite(c, &f->im, 0, 0, f->im.w, f->im.h, f->x, f->y, 0xFFFFFFFF);
}

static void qt_draw(uint32_t *c, const Assets *assets, const Qt *q, const QtArt *art, int now)
{
	const QtEvent *e = 0;
	int frame = qt_visible(q, QT_FIRE, now, 860, 20, 0);
	if (frame >= 0) qt_blit(c, &art->fire[frame]);
	else if ((frame = qt_visible(q, QT_PREPARE, now, 520, 12, 0)) >= 0) qt_blit(c, &art->prepare[frame]);
	if ((frame = qt_visible(q, QT_ALERT, now, 380, 6, &e)) >= 0) {
		qt_blit(c, &art->warning[e->count - 1][frame]);
		text(c, assets, 505, 590, 0xFFFF4040, "ESQUIVE: LB / RB");
	}
}
#endif
