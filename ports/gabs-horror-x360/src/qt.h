#ifndef GABS_QT_H
#define GABS_QT_H
/* Ataques de serra do Termination: agenda, dano e mistura dos sons. Portavel (qt_test.c). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rhythm.h"

enum { QT_ALERT = 1, QT_PREPARE, QT_FIRE, QT_SOUNDS = 9, QT_DODGE_SOUND = 8, QT_MAX_EVENTS = 4000 };
#define QT_IMPACT_MS 90 /* Due = disparo + 0,09 s no original */
typedef struct { uint32_t t; uint8_t type, count; } QtEvent;
typedef struct { int16_t *pcm; uint32_t len; } QtSound; /* estereo intercalado, 48 kHz */
typedef struct {
	QtEvent *ev;
	int count, impact, prepare, audio;
	QtSound sound[QT_SOUNDS];
	uint32_t dodge_pos; /* amostra atual do som de esquiva */
	unsigned dodge_seen;
} Qt;

static uint32_t qt_be32(const uint8_t *b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }

static void qt_free(Qt *q)
{
	free(q->ev);
	for (int i = 0; i < QT_SOUNDS; i++) free(q->sound[i].pcm);
	memset(q, 0, sizeof *q);
}

static int qt_load_events(Qt *q, const char *path)
{
	uint8_t h[8];
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	uint32_t n = 0;
	if (fread(h, 1, 8, f) != 8 || memcmp(h, "ATK1", 4)) goto fail;
	n = qt_be32(h + 4);
	if (n < 1 || n > QT_MAX_EVENTS || !(q->ev = calloc(n, sizeof *q->ev))) goto fail;
	for (uint32_t i = 0; i < n; i++) {
		if (fread(h, 1, 8, f) != 8 || h[4] < QT_ALERT || h[4] > QT_FIRE || h[5] < 1 || h[5] > 4) goto fail;
		q->ev[i] = (QtEvent){ qt_be32(h), h[4], h[5] };
		if (i && q->ev[i].t < q->ev[i - 1].t) goto fail;
	}
	fclose(f);
	q->count = (int)n;
	q->dodge_pos = UINT32_MAX;
	return 1;
fail:
	fclose(f);
	free(q->ev);
	q->ev = 0;
	return 0;
}

static int qt_load_sound(QtSound *s, const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	fseek(f, 0, SEEK_END);
	const long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *raw = size >= 4 && size <= 4 * 48000 * 10 ? malloc((size_t)size) : 0;
	if (raw && fread(raw, 1, (size_t)size, f) == (size_t)size && (s->pcm = malloc((size_t)size))) {
		s->len = (uint32_t)size / 4;
		for (uint32_t i = 0; i < s->len * 2; i++) s->pcm[i] = (int16_t)(raw[2 * i] << 8 | raw[2 * i + 1]);
	}
	free(raw);
	fclose(f);
	return s->pcm != 0;
}

/* Aplica os impactos vencidos. No original, serra sem esquiva zera a vida. Devolve quantas acertaram. */
static int qt_update(Qt *q, Play *p, int now)
{
	int hits = 0;
	while (q->prepare < q->count && (int)q->ev[q->prepare].t <= now) {
		if (q->ev[q->prepare++].type == QT_PREPARE) {
			/* uma nova serra libera a recarga, como no original */
			const int free_at = now > p->dodge_until ? now : p->dodge_until;
			if (free_at < p->dodge_cooldown_until) p->dodge_cooldown_until = free_at;
		}
	}
	for (; q->impact < q->count; q->impact++) {
		const QtEvent *e = &q->ev[q->impact];
		if (e->type != QT_FIRE) continue;
		const int due = (int)e->t + QT_IMPACT_MS;
		if (due > now) break;
		if (!dodge_covers_impact(p, due)) { p->health = 0.0f; hits++; }
	}
	return hits;
}

static void qt_add(const QtSound *s, int64_t from, float *left, float *right, int n)
{
	for (int i = 0; i < n; i++) {
		const int64_t k = from + i;
		if (k < 0 || k >= s->len) continue;
		float l = left[i] + s->pcm[2 * k] / 32768.0f, r = right[i] + s->pcm[2 * k + 1] / 32768.0f;
		left[i] = l > 1.0f ? 1.0f : l < -1.0f ? -1.0f : l;
		right[i] = r > 1.0f ? 1.0f : r < -1.0f ? -1.0f : r;
	}
}

/* Mistura os sons no bloco que comeca na amostra pos da musica (sincronia por amostra). */
static void qt_mix(Qt *q, uint32_t pos, unsigned dodges, float *left, float *right, int n)
{
	const uint32_t longest = 48000 * 10;
	while (q->audio < q->count && (uint64_t)q->ev[q->audio].t * 48 + longest < pos) q->audio++;
	for (int i = q->audio; i < q->count && (uint64_t)q->ev[i].t * 48 < (uint64_t)pos + n; i++) {
		const QtEvent *e = &q->ev[i];
		if (e->type == QT_PREPARE) continue;
		const int sound = (e->type == QT_ALERT ? 0 : 4) + e->count - 1;
		qt_add(&q->sound[sound], (int64_t)pos - (int64_t)e->t * 48, left, right, n);
	}
	if (dodges != q->dodge_seen) { q->dodge_seen = dodges; q->dodge_pos = 0; }
	if (q->dodge_pos < q->sound[QT_DODGE_SOUND].len) {
		qt_add(&q->sound[QT_DODGE_SOUND], q->dodge_pos, left, right, n);
		q->dodge_pos += n;
	}
}

/* Ultimo evento do tipo dado que ainda esta na tela: devolve o quadro (24 fps) ou -1. */
static int qt_visible(const Qt *q, int type, int now, int ms, int frames, const QtEvent **ev)
{
	int lo = 0, hi = q->count;
	while (lo < hi) { const int mid = (lo + hi) / 2; if ((int)q->ev[mid].t <= now) lo = mid + 1; else hi = mid; }
	for (int i = lo - 1; i >= 0 && now - (int)q->ev[i].t < ms; i--) {
		if (q->ev[i].type != type) continue;
		const int frame = (now - (int)q->ev[i].t) * 24 / 1000;
		if (ev) *ev = &q->ev[i];
		return frame < frames ? frame : frames - 1;
	}
	return -1;
}
#endif
